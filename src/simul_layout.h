#ifndef MUGEN_SIMUL_LAYOUT_H
#define MUGEN_SIMUL_LAYOUT_H

/*
 * MUGEN-UNLEASHED (P16, D-081..D-086): the pure rules of the expanded simul (up to 4 characters per team, 8 players).
 * No engine types here, so the host tests (tests/simul) run the very code the engine uses.
 *
 * Team side 0 plays P1, P3, P5, P7 and side 1 plays P2, P4, P6, P8 (TeamSlot.player = side + 1 + 2 * slot). The
 * helpers follow the last main player.
 */
#include <math.h>

#ifdef _MSC_VER
#define SIMUL_INLINE static __inline      /* MSVC 2008 C has no "inline" */
#else
#define SIMUL_INLINE static inline
#endif

#define MUGEN_TEAM_MAX_SLOTS    4                                   /* characters of one team member (simul) */
#define MUGEN_MAIN_PLAYERS      (2 * MUGEN_TEAM_MAX_SLOTS)          /* P1..P8: players[1..8] */
#define MUGEN_FIRST_HELPER      (MUGEN_MAIN_PLAYERS + 1)            /* players[9..]: helpers (was 5) */
#define MUGEN_PLAYERS_ARRAY     65                                  /* GameVars.players[]: highest index 64 */
#define MUGEN_HELPER_MAX_LIMIT  (MUGEN_PLAYERS_ARRAY - MUGEN_FIRST_HELPER)   /* 56: the HelperMax limit, unchanged */

/*
 * The n-th nearest (n = 0: nearest) of `count` candidates given in player index order, or -1. A tie, or an
 * unordered comparison, makes the candidate with the higher index the nearer one: the rule of the original
 * two-enemy EnemyNear, which this gives for count == 2.
 */
SIMUL_INLINE int Simul_NearestIndex(const double *dist, int count, int n)
{
    int i, j;

    if (n < 0) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        int nearer = 0;
        for (j = 0; j < count; j++) {
            if (j == i) {
                continue;
            }
            if (j > i ? !(dist[j] > dist[i]) : (dist[j] < dist[i])) {
                nearer++;
            }
        }
        if (nearer == n) {
            return i;
        }
    }
    return -1;
}

/* The player index (1..8) of the next teammate of main player `index` in the ring P1 P3 P5 P7 (P2 P4 P6 P8), among
 * the present ones (present[1..8]); 0 for none. */
SIMUL_INLINE int Simul_NextTeammate(int index, const int *present)
{
    int k;

    if (index < 1 || index > MUGEN_MAIN_PLAYERS) {
        return 0;
    }
    for (k = 1; k < MUGEN_TEAM_MAX_SLOTS; k++) {
        int idx = (index - 1 + 2 * k) % MUGEN_MAIN_PLAYERS + 1;
        if (present[idx] && idx != index) {
            return idx;
        }
    }
    return 0;
}

/*
 * The start x / y (stage units) of the main players. P1..P4: the stage values. P5..P8: next to their nearest
 * teammate, one step (the stage's P3 - P1 / P4 - P2 distance, 25 away from the centre when 0) further out; a spot
 * outside [leftbound, rightbound] or closer than half a step to a teammate is replaced by the next free one towards
 * the centre from the leader, and the result is clamped. A stage with leftbound >= rightbound is not clamped.
 */
/*
 * Same as below, with the half widths (stage units, index 1..8; halfw may be NULL = ignore widths).
 *
 * P5..P8 always stand BEHIND their team (away from the centre), one gap further than the previous teammate of the
 * side (P3 -> P5 -> P7). The gap is the stage's own P3-P1 step (the default 25 scaled by stepscale = localcoord / 320;
 * or the sum of the two half widths, if larger), but
 * when the stage's bound does not leave room for it the remaining room behind P3 is shared evenly by the extras;
 * a fighter is never moved in front of a teammate (toward the enemy) to find room. If P3 is already at or past
 * the bound the extras stack on it (the pushing between teammates separates them). 1v1 / 2v2 are never touched.
 */
SIMUL_INLINE void Simul_StartPositionsW(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                         const double *halfw, double stepscale, double x[MUGEN_MAIN_PLAYERS + 1],
                                         double y[MUGEN_MAIN_PLAYERS + 1])
{
    int n;

    for (n = 1; n <= 4; n++) {
        x[n] = startx[n - 1];
        y[n] = starty[n - 1];
    }
    for (n = 5; n <= MUGEN_MAIN_PLAYERS; n++) {
        int side = (n - 1) & 1;                         /* 0: P1 P3 P5 P7, 1: P2 P4 P6 P8 */
        double step = (double)(startx[side + 2] - startx[side]);
        double dir, gap, room, back;
        int bounded = leftbound < rightbound, left;

        if (step == 0.0) {
            step = side == 0 ? -25.0 : 25.0;            /* the stage default: away from the centre */
        }
        if (fabs(step) == 25.0 && stepscale > 0.0) {
            /* the engine's default P3 / P4 offset (25) is in stage units: scale it with the stage's localcoord so a
             * 640-wide stage spaces the extras like a 320-wide one does (a stage that sets p3startx is respected) */
            step *= stepscale;
        }
        dir = step < 0.0 ? -1.0 : 1.0;
        gap = fabs(step);
        if (halfw != 0 && halfw[n] + halfw[n - 2] > gap) {
            gap = halfw[n] + halfw[n - 2];
        }
        if (bounded) {
            back = dir < 0.0 ? (double)leftbound : (double)rightbound;
            room = dir * (back - x[n - 2]);
            if (room < 0.0) {
                room = 0.0;
            }
            left = n < 7 ? 2 : 1;                       /* extras of this side still to place, this one included */
            if (gap > room / left) {
                gap = room / left;
            }
        }
        x[n] = x[n - 2] + dir * gap;
        y[n] = starty[side + 2];
    }
}

SIMUL_INLINE void Simul_StartPositions(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                        double x[MUGEN_MAIN_PLAYERS + 1], double y[MUGEN_MAIN_PLAYERS + 1])
{
    Simul_StartPositionsW(startx, starty, leftbound, rightbound, 0, 1.0, x, y);
}

/*
 * HUD fallback for the P5..P8 elements a screenpack does not define (D-086): the position follows the previous
 * teammate's by the P3-P1 delta (dx, dy). A zero delta would stack the element exactly on its neighbour, so it is
 * stacked down by 'stack'; an element that would leave the screen [0,w] x [0,h] (its extent ext = bar width or 0,
 * anchored towards 'dir' = +1 right / -1 left) is moved back inside with the row kept apart on the other axis.
 * screen_w <= 0 means unknown: no clamp. out[0] = x, out[1] = y.
 */
SIMUL_INLINE void Simul_HudFallbackPos(int prev_x, int prev_y, int dx, int dy, int ext, int dir, int stack,
                                        int screen_w, int screen_h, int out[2])
{
    int x, y, lo, hi;

    if (dx == 0 && dy == 0) {
        dy = stack;
    }
    x = prev_x + dx;
    y = prev_y + dy;
    if (screen_w > 0) {
        lo = dir >= 0 ? 0 : ext;
        hi = dir >= 0 ? screen_w - ext : screen_w;
        if (x < lo || x > hi) {
            /* does not fit sideways: same column as the previous one, one row further down (or up) */
            x = prev_x;
            y = prev_y + (dy != 0 ? dy : stack);
        }
        if (x < lo) {
            x = lo;
        } else if (x > hi) {
            x = hi;
        }
        if (y > screen_h && screen_h > 0) {
            y = prev_y - (dy != 0 ? dy : stack);
        }
        if (screen_h > 0) {
            if (y < 0) {
                y = 0;
            } else if (y > screen_h) {
                y = screen_h;
            }
        }
    }
    out[0] = x;
    out[1] = y;
}

/* Whether the computer character in slot k (k >= 1) of a simul team counts for the KO of its team: not when a human
 * played an earlier slot (ai[j] == 0 for some j < k), unless Team.LoseOnKO. */
SIMUL_INLINE int Simul_AiPartnerCounts(const int *ai, int k, int lose_on_ko)
{
    int j;

    if (lose_on_ko || k < 1 || ai[k] == 0) {
        return 1;
    }
    for (j = 0; j < k; j++) {
        if (ai[j] == 0) {
            return 0;
        }
    }
    return 1;
}

#endif /* MUGEN_SIMUL_LAYOUT_H */
