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
SIMUL_INLINE void Simul_StartPositions(const int startx[4], const int starty[4], int leftbound, int rightbound,
                                        double x[MUGEN_MAIN_PLAYERS + 1], double y[MUGEN_MAIN_PLAYERS + 1])
{
    int n, j;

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
            for (j = side + 1; j < n && ok; j += 2) {
                if (fabs(cand - x[j]) < fabs(step) * 0.5) {
                    ok = 0;
                }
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
        x[n] = cand;
        y[n] = starty[side + 2];
    }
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
