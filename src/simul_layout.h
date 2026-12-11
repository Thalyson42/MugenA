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
/* Minimum centre distance between two same-side fighters n and j: half a step, or their half widths if larger. */
SIMUL_INLINE double Simul_MinGap(double step, const double *halfw, int n, int j)
{
    double gap = fabs(step) * 0.5;

    if (halfw != 0 && halfw[n] + halfw[j] > gap) {
        gap = halfw[n] + halfw[j];
    }
    return gap;
}

/* Whether x collides with a same-side fighter already placed (indices side+1, side+3, ... below n). */
SIMUL_INLINE int Simul_Collides(const double *x, const double *halfw, double step, int side, int n, double cand)
{
    int j;

    for (j = side + 1; j < n; j += 2) {
        if (fabs(cand - x[j]) < Simul_MinGap(step, halfw, n, j)) {
            return 1;
        }
    }
    return 0;
}

/*
 * Same as above, with the half widths (stage units, index 1..8; halfw may be NULL = ignore widths): a candidate
 * also needs hw[n] + hw[j] of room to each teammate, and when the bounded clamp would put a fighter on a teammate,
 * the nearest free spot of the stage (searched in steps of 1 unit) is used instead. A stage too narrow to hold the
 * whole team keeps the clamped spot (the characters overlap, which the pushing resolves, as in 2v2 on tiny stages).
 */
SIMUL_INLINE void Simul_StartPositionsW(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                         const double *halfw, double x[MUGEN_MAIN_PLAYERS + 1],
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
        double cand;
        int tries, bounded = leftbound < rightbound;

        if (step == 0.0) {
            step = side == 0 ? -25.0 : 25.0;            /* the stage default: away from the centre */
        }
        cand = x[n - 2] + step;
        for (tries = 0;; tries++) {
            int ok = !bounded || (cand >= leftbound && cand <= rightbound);
            if (ok && Simul_Collides(x, halfw, step, side, n, cand)) {
                ok = 0;
            }
            if (ok || tries >= 6) {
                break;
            }
            cand = x[side + 1] - step * (tries + 1);
        }
        if (bounded && cand < leftbound) {
            cand = leftbound;
        } else if (bounded && cand > rightbound) {
            cand = rightbound;
        }
        if (bounded && Simul_Collides(x, halfw, step, side, n, cand)) {
            double best = cand;
            int d, found = 0;
            int span = rightbound - leftbound;

            for (d = 1; d <= span && !found; d++) {
                if (cand - d >= leftbound && !Simul_Collides(x, halfw, step, side, n, cand - d)) {
                    best = cand - d;
                    found = 1;
                } else if (cand + d <= rightbound && !Simul_Collides(x, halfw, step, side, n, cand + d)) {
                    best = cand + d;
                    found = 1;
                }
            }
            cand = best;
        }
        x[n] = cand;
        y[n] = starty[side + 2];
    }
}

SIMUL_INLINE void Simul_StartPositions(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                        double x[MUGEN_MAIN_PLAYERS + 1], double y[MUGEN_MAIN_PLAYERS + 1])
{
    Simul_StartPositionsW(startx, starty, leftbound, rightbound, 0, x, y);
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
