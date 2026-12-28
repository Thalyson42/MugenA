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
#ifdef MUGEN_PLATFORM_ANDROID
#define MUGEN_OFFLINE_SIMUL_SLOTS 7
#else
#define MUGEN_OFFLINE_SIMUL_SLOTS MUGEN_TEAM_MAX_SLOTS
#endif
#define MUGEN_OFFLINE_MAIN_PLAYERS (2 * MUGEN_OFFLINE_SIMUL_SLOTS)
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
SIMUL_INLINE int Simul_NextTeammateForLimit(int index, const int *present, int main_limit)
{
    int k;

    if (index < 1 || index > main_limit) {
        return 0;
    }
    for (k = 1; k < main_limit / 2; k++) {
        int idx = (index - 1 + 2 * k) % main_limit + 1;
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
 * P5..P8 always stand BEHIND the rearmost fighter of their team, away from the enemy team (the direction comes from
 * which side the leaders start on, NOT from the sign of P3 - P1: a stage whose p3startx is in front of p1startx would
 * otherwise send the extras to the enemy). The gap between them is the stage's P3-P1 spacing (or the sum of the two
 * half widths if larger). When that spacing is the ENGINE DEFAULT (25 stage units, p3startx / p4startx absent), it is
 * scaled by stepscale = localcoord / 320 so a 640-wide stage spaces the extras like a 320-wide one; a stage that sets
 * p3startx / p4startx itself (explicit_mask bit 0 = P3, bit 1 = P4) is never scaled, even when it picks 25. When the
 * bound does not leave room for the gap, the room behind the team is shared by the extras actually present on the
 * side (present[1..8] != 0; NULL = all), never moving anyone in front of a teammate. 1v1 / 2v2 are never touched.
 */
SIMUL_INLINE void Simul_StartPositionsForLimit(int main_limit, const int startx[4], const int starty[4], int leftbound, int rightbound,
                                         const double *halfw, double stepscale, int explicit_mask,
                                         const int *present, double *x, double *y)
{
    int n, j;
    double enemy_dir = startx[0] <= startx[1] ? -1.0 : 1.0;     /* the way away from the enemy for side 0 */

    for (n = 1; n <= 4; n++) {
        x[n] = startx[n - 1];
        y[n] = starty[n - 1];
    }
    for (n = 5; n <= main_limit; n++) {
        int side = (n - 1) & 1;                         /* 0: P1 P3 P5 P7, 1: P2 P4 P6 P8 */
        double step = fabs((double)(startx[side + 2] - startx[side]));
        double dir = side == 0 ? enemy_dir : -enemy_dir;
        double gap, room, back, rear;
        int bounded = leftbound < rightbound, left = 0;

        if (!((explicit_mask >> side) & 1) || step == 0.0) {
            /* the engine default (or an unusable explicit 0): 25 stage units, scaled with the stage's localcoord */
            step = 25.0 * (stepscale > 0.0 ? stepscale : 1.0);
        }
        gap = step;
        if (halfw != 0 && halfw[n] + halfw[n - 2] > gap) {
            gap = halfw[n] + halfw[n - 2];
        }
        rear = x[side + 1];                             /* the fighter of this side farthest from the enemy */
        for (j = side + 3; j < n; j += 2) {
            if (dir * x[j] > dir * rear) {
                rear = x[j];
            }
        }
        if (bounded) {
            back = dir < 0.0 ? (double)leftbound : (double)rightbound;
            room = dir * (back - rear);
            if (room < 0.0) {
                room = 0.0;
            }
            for (j = n; j <= main_limit; j += 2) {
                if (present == 0 || present[j]) {
                    left++;
                }
            }
            if (left < 1) {
                left = 1;
            }
            if (gap > room / left) {
                gap = room / left;
            }
        }
        x[n] = rear + dir * gap;
        y[n] = starty[side + 2];
    }
}

SIMUL_INLINE int Simul_NextTeammate(int index, const int *present)
{
    return Simul_NextTeammateForLimit(index, present, MUGEN_MAIN_PLAYERS);
}

SIMUL_INLINE void Simul_StartPositionsW(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                        const double *halfw, double stepscale, int explicit_mask,
                                        const int *present, double *x, double *y)
{
    Simul_StartPositionsForLimit(MUGEN_MAIN_PLAYERS, startx, starty, leftbound, rightbound,
                                 halfw, stepscale, explicit_mask, present, x, y);
}

SIMUL_INLINE void Simul_StartPositions(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                        double x[MUGEN_MAIN_PLAYERS + 1], double y[MUGEN_MAIN_PLAYERS + 1])
{
    Simul_StartPositionsW(startx, starty, leftbound, rightbound, 0, 1.0, 3, 0, x, y);
}

/* A rectangle of the HUD in screenpack (motif localcoord) units: [l, r) x [t, b). */
typedef struct SimulBox {
    int l, t, r, b;
} SimulBox;

/* The area of the overlap of two boxes (0 when they do not meet). */
SIMUL_INLINE long Simul_BoxOverlap(const SimulBox *a, const SimulBox *c)
{
    long w = (long)(a->r < c->r ? a->r : c->r) - (long)(a->l > c->l ? a->l : c->l);
    long h = (long)(a->b < c->b ? a->b : c->b) - (long)(a->t > c->t ? a->t : c->t);

    return w > 0 && h > 0 ? w * h : 0;
}

/* The overlap of the element (anchor x, y; extent ox, oy offsets of its box from the anchor, w x h) with the
 * occupied boxes; the penalty is large when it leaves the screen [0, sw] x [0, sh] (sw <= 0: unknown screen). */
SIMUL_INLINE long Simul_HudCost(int x, int y, int ox, int oy, int w, int h, int sw, int sh, const SimulBox *occ,
                                int nocc)
{
    SimulBox e;
    long cost = 0;
    int i;

    e.l = x + ox;
    e.t = y + oy;
    e.r = e.l + w;
    e.b = e.t + h;
    if (sw > 0 && sh > 0 && w <= sw && h <= sh) {
        if (e.l < 0) { cost += 1000000L + (long)(-e.l); }
        if (e.t < 0) { cost += 1000000L + (long)(-e.t); }
        if (e.r > sw) { cost += 1000000L + (long)(e.r - sw); }
        if (e.b > sh) { cost += 1000000L + (long)(e.b - sh); }
    }
    for (i = 0; i < nocc; i++) {
        cost += Simul_BoxOverlap(&e, &occ[i]);
    }
    return cost;
}

/*
 * HUD fallback (D-086, D-093) for a P5..P8 element (lifebar, face or name) the screenpack does not define: the place
 * is the previous teammate's element (prev) moved by the P3 - P1 spacing (dx, dy), which keeps the screenpack's own
 * arrangement. When that spot leaves the screen or covers an already occupied box (occ[0..nocc-1]: the elements of the
 * same kind already placed, in the same units), the next row/column candidates are tried (same column one row down or
 * up, spacing-step rows), and then the whole screen is searched for the free place nearest to the original one. A zero
 * spacing stacks by 'stack'. With no free place (a screen too small for the whole HUD) the place with the least overlap
 * that is still on screen is used. Units: the screenpack's localcoord (motif_coord), NOT the game's. sw <= 0: unknown
 * screen, only the plain continuation (no clamping). Returns the overlap area left at out[0..1] (0: clean).
 */
SIMUL_INLINE long Simul_HudPlace(int prev_x, int prev_y, int dx, int dy, int ox, int oy, int w, int h, int stack,
                                 int sw, int sh, const SimulBox *occ, int nocc, int out[2])
{
    int cx[6], cy[6], i, rs;
    long best, c;

    if (dx == 0 && dy == 0) {
        dy = stack > 0 ? stack : 1;
    }
    rs = dy != 0 ? (dy < 0 ? -dy : dy) : (stack > 0 ? stack : 1);
    cx[0] = prev_x + dx;  cy[0] = prev_y + dy;
    cx[1] = prev_x;       cy[1] = prev_y + rs;
    cx[2] = prev_x;       cy[2] = prev_y - rs;
    cx[3] = prev_x + dx;  cy[3] = prev_y + rs;
    cx[4] = prev_x + dx;  cy[4] = prev_y - rs;
    cx[5] = prev_x + dx;  cy[5] = prev_y + 2 * rs;
    out[0] = cx[0];
    out[1] = cy[0];
    if (sw <= 0 || sh <= 0) {
        return 0;
    }
    best = Simul_HudCost(cx[0], cy[0], ox, oy, w, h, sw, sh, occ, nocc);
    if (best == 0) {
        return 0;
    }
    for (i = 1; i < 6; i++) {
        c = Simul_HudCost(cx[i], cy[i], ox, oy, w, h, sw, sh, occ, nocc);
        if (c == 0) {
            out[0] = cx[i];
            out[1] = cy[i];
            return 0;
        }
        if (c < best) {
            best = c;
            out[0] = cx[i];
            out[1] = cy[i];
        }
    }
    if (w <= sw && h <= sh) {
        /* search the whole screen for the free place nearest to the plain continuation */
        long bestd = -1;
        int x, y, fx = out[0], fy = out[1];
        long bestc = best;

        for (y = -oy; y <= sh - h - oy; y++) {
            for (x = -ox; x <= sw - w - ox; x++) {
                long d;
                c = Simul_HudCost(x, y, ox, oy, w, h, sw, sh, occ, nocc);
                if (c > bestc) {
                    continue;
                }
                d = (long)(x - cx[0]) * (x - cx[0]) + (long)(y - cy[0]) * (y - cy[0]);
                if (c < bestc || bestd < 0 || d < bestd) {
                    bestc = c;
                    bestd = d;
                    fx = x;
                    fy = y;
                }
            }
        }
        out[0] = fx;
        out[1] = fy;
        best = bestc;
    }
    return best;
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
