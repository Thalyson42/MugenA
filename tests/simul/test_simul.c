/* Host tests of src/simul_layout.h: slots, relations, start positions and KO rules of the expanded simul. */
#include "simul_layout.h"

#include <stdio.h>
#include <string.h>

static int g_fail, g_checks;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- constants: the helper slots are not reduced ---------------------------------------------------------------- */
static void test_constants(void)
{
    CHECK(MUGEN_MAIN_PLAYERS == 8);
    CHECK(MUGEN_FIRST_HELPER == 9);
    CHECK(MUGEN_HELPER_MAX_LIMIT == 56);                          /* HelperMax keeps its limit */
    CHECK(MUGEN_FIRST_HELPER + MUGEN_HELPER_MAX_LIMIT - 1 == 64); /* the last helper is players[64] of players[65] */
    CHECK(MUGEN_FIRST_HELPER + MUGEN_HELPER_MAX_LIMIT == MUGEN_PLAYERS_ARRAY);
}

/* ---- the player numbers of a team: side + 1 + 2 * slot ------------------------------------------------------------ */
static void test_team_numbers(void)
{
    int side, slot;
    for (side = 0; side < 2; side++) {
        for (slot = 0; slot < MUGEN_TEAM_MAX_SLOTS; slot++) {
            int player = side + 1 + 2 * slot;
            CHECK(player >= 1 && player <= MUGEN_MAIN_PLAYERS);
            CHECK(((player - 1) & 1) == side);          /* odd players: side 0 (P1 P3 P5 P7) */
        }
    }
}

/* ---- EnemyNear: the original two-enemy rule, then up to 4 ---------------------------------------------------------- */
static void test_nearest(void)
{
    double two[2] = { 30.0, 50.0 };
    double tie[2] = { 40.0, 40.0 };
    double four[4] = { 90.0, 10.0, 50.0, 70.0 };
    double nan2[2];
    double d3[3] = { 20.0, 20.0, 5.0 };

    CHECK(Simul_NearestIndex(two, 2, 0) == 0);
    CHECK(Simul_NearestIndex(two, 2, 1) == 1);
    CHECK(Simul_NearestIndex(two, 2, 2) == -1);
    CHECK(Simul_NearestIndex(tie, 2, 0) == 1);          /* the original: the higher index is the nearer on a tie */
    CHECK(Simul_NearestIndex(tie, 2, 1) == 0);
    nan2[0] = 10.0; nan2[1] = 0.0 / 0.0 * 0.0;
    nan2[1] = nan2[0] - nan2[0]; nan2[1] = nan2[1] / nan2[1];  /* NaN */
    CHECK(Simul_NearestIndex(nan2, 2, 0) == 1);         /* the original: an unordered comparison picks the second */
    CHECK(Simul_NearestIndex(four, 4, 0) == 1);
    CHECK(Simul_NearestIndex(four, 4, 1) == 2);
    CHECK(Simul_NearestIndex(four, 4, 2) == 3);
    CHECK(Simul_NearestIndex(four, 4, 3) == 0);
    CHECK(Simul_NearestIndex(four, 4, 4) == -1);
    CHECK(Simul_NearestIndex(d3, 3, 0) == 2);
    CHECK(Simul_NearestIndex(d3, 3, 1) == 1);           /* ties: higher index nearer */
    CHECK(Simul_NearestIndex(d3, 3, 2) == 0);
    CHECK(Simul_NearestIndex(four, 0, 0) == -1);
    CHECK(Simul_NearestIndex(four, 4, -1) == -1);
}

/* the original two-enemy EnemyNear (Player_GetNearEnemy before P16), kept here to prove the generalisation is identical */
static int original_near2(double da, double db, int n)
{
    if (n == 0) {
        return (db <= da || (da != da) || (db != db)) ? 1 : 0;      /* b when |b| <= |a| or unordered, else a */
    }
    if (n == 1) {
        return (db <= da || (da != da) || (db != db)) ? 0 : 1;
    }
    return -1;
}

static void test_nearest_matches_original(void)
{
    double vals[5] = { 0.0, 3.5, 3.5, 100.0, 0.0 };
    int i, j, n;
    for (i = 0; i < 5; i++) for (j = 0; j < 5; j++) for (n = 0; n < 3; n++) {
        double d[2];
        d[0] = vals[i]; d[1] = vals[j];
        CHECK(Simul_NearestIndex(d, 2, n) == original_near2(d[0], d[1], n));
    }
}

/* every candidate gets a different rank (a permutation) for any distances, ties included */
static void test_nearest_permutation(void)
{
    int a, b, c, d;
    for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) for (c = 0; c < 3; c++) for (d = 0; d < 3; d++) {
        double dist[4];
        int seen[4] = { 0, 0, 0, 0 }, n;
        dist[0] = a; dist[1] = b; dist[2] = c; dist[3] = d;
        for (n = 0; n < 4; n++) {
            int i = Simul_NearestIndex(dist, 4, n);
            CHECK(i >= 0 && i < 4);
            if (i >= 0 && i < 4) {
                seen[i]++;
            }
        }
        CHECK(seen[0] == 1 && seen[1] == 1 && seen[2] == 1 && seen[3] == 1);
    }
}

/* ---- partner ring, for every team size on both sides ------------------------------------------------------------- */
static void test_ring(void)
{
    int side, size;
    for (side = 0; side < 2; side++) {
        for (size = 1; size <= MUGEN_TEAM_MAX_SLOTS; size++) {
            int present[MUGEN_MAIN_PLAYERS + 1];
            int slot, visited[MUGEN_MAIN_PLAYERS + 1];
            int cur, steps;
            memset(present, 0, sizeof(present));
            for (slot = 0; slot < size; slot++) {
                present[side + 1 + 2 * slot] = 1;
            }
            cur = side + 1;
            memset(visited, 0, sizeof(visited));
            for (steps = 0; steps < size; steps++) {
                int nx = Simul_NextTeammate(cur, present);
                if (size == 1) {
                    CHECK(nx == 0);                     /* no partner */
                    break;
                }
                CHECK(nx != 0 && ((nx - 1) & 1) == side && nx != cur);
                visited[cur]++;
                cur = nx;
            }
            if (size > 1) {
                CHECK(cur == side + 1);                 /* the ring closes after `size` steps */
            }
        }
    }
    /* two per team: the original partner (index + 2, minus 4 past 4) */
    {
        int present[MUGEN_MAIN_PLAYERS + 1] = { 0, 1, 1, 1, 1, 0, 0, 0, 0 };
        CHECK(Simul_NextTeammate(1, present) == 3);
        CHECK(Simul_NextTeammate(3, present) == 1);
        CHECK(Simul_NextTeammate(2, present) == 4);
        CHECK(Simul_NextTeammate(4, present) == 2);
        CHECK(Simul_NextTeammate(9, present) == 0);     /* helpers have none of their own */
        CHECK(Simul_NextTeammate(0, present) == 0);
    }
}

/* ---- start positions --------------------------------------------------------------------------------------------- */
static int distinct_by(const double *x, int a, int b, double min)
{
    return fabs(x[a] - x[b]) >= min;
}

static void test_positions(void)
{
    const int sx[4] = { -70, 70, -95, 95 };      /* the stage defaults: p3 = p1 - 25, p4 = p2 + 25 */
    const int sy[4] = { 0, 0, 0, 0 };
    double x[MUGEN_MAIN_PLAYERS + 1], y[MUGEN_MAIN_PLAYERS + 1];
    int i, j;

    Simul_StartPositions(sx, sy, -1000, 1000, x, y);
    CHECK(x[1] == -70 && x[2] == 70 && x[3] == -95 && x[4] == 95);   /* 1v1 and 2v2 keep the stage values */
    CHECK(x[5] == -120 && x[7] == -145);                             /* one step further from the centre */
    CHECK(x[6] == 120 && x[8] == 145);
    for (i = 1; i <= MUGEN_MAIN_PLAYERS; i++) {
        for (j = i + 1; j <= MUGEN_MAIN_PLAYERS; j++) {
            CHECK(x[i] != x[j]);                                     /* nobody on the same spot */
        }
    }
    for (i = 1; i <= 8; i++) { CHECK(y[i] == 0); }

    /* a stage whose bounds are tight: P5..P8 share the room behind P3 / P4, inside, never in front of the team */
    Simul_StartPositions(sx, sy, -130, 130, x, y);
    for (i = 1; i <= MUGEN_MAIN_PLAYERS; i++) {
        CHECK(x[i] >= -130 && x[i] <= 130);
    }
    CHECK(x[5] <= x[3] && x[7] <= x[5] && x[6] >= x[4] && x[8] >= x[6]);    /* behind, in order */
    for (i = 1; i <= MUGEN_MAIN_PLAYERS; i += 2) {                   /* side 0 members do not overlap */
        for (j = i + 2; j <= MUGEN_MAIN_PLAYERS; j += 2) {
            CHECK(distinct_by(x, i, j, 12.0));
        }
    }
    for (i = 2; i <= MUGEN_MAIN_PLAYERS; i += 2) {
        for (j = i + 2; j <= MUGEN_MAIN_PLAYERS; j += 2) {
            CHECK(distinct_by(x, i, j, 12.0));
        }
    }

    /* a stage that places P3 on P1 (step 0): the default step is used */
    {
        const int sx0[4] = { -70, 70, -70, 70 };
        Simul_StartPositions(sx0, sy, -1000, 1000, x, y);
        CHECK(x[5] == -95 && x[6] == 95);
    }
    /* a stage without bounds is not clamped */
    Simul_StartPositions(sx, sy, 0, 0, x, y);
    CHECK(x[7] == -145 && x[8] == 145);
    /* the P5..P8 y values follow P3 / P4 */
    {
        const int sy2[4] = { 0, 0, 7, 9 };
        Simul_StartPositions(sx, sy2, -1000, 1000, x, y);
        CHECK(y[5] == 7 && y[7] == 7 && y[6] == 9 && y[8] == 9);
    }
}

/* ---- KO rules ----------------------------------------------------------------------------------------------------- */
static void test_ko(void)
{
    /* one human + computer partners: no computer character counts (Team.LoseOnKO = 0) */
    int ai3[4] = { 0, 1, 1, 0 };
    int ai4[4] = { 0, 1, 1, 1 };
    int co3[4] = { 0, 0, 1, 1 };    /* co-op: two humans, then computers */
    int all[4] = { 1, 1, 1, 1 };    /* watch: nobody is human */

    CHECK(Simul_AiPartnerCounts(ai3, 1, 0) == 0);
    CHECK(Simul_AiPartnerCounts(ai3, 2, 0) == 0);
    CHECK(Simul_AiPartnerCounts(ai4, 3, 0) == 0);
    CHECK(Simul_AiPartnerCounts(ai4, 3, 1) == 1);       /* Team.LoseOnKO: all of them count */
    CHECK(Simul_AiPartnerCounts(co3, 1, 0) == 1);       /* the second human counts */
    CHECK(Simul_AiPartnerCounts(co3, 2, 0) == 0);
    CHECK(Simul_AiPartnerCounts(co3, 3, 0) == 0);
    CHECK(Simul_AiPartnerCounts(all, 1, 0) == 1);       /* computer against computer: all count */
    CHECK(Simul_AiPartnerCounts(all, 3, 0) == 1);
    CHECK(Simul_AiPartnerCounts(ai3, 0, 0) == 1);
}

/* ---- every combination, both ways round ------------------------------------------------------------------------- */
static void test_all_team_sizes(void)
{
    int a, b, combos = 0;
    for (a = 1; a <= 4; a++) {
        for (b = 1; b <= 4; b++) {
            int present[MUGEN_MAIN_PLAYERS + 1];
            int s, slot, owner[MUGEN_MAIN_PLAYERS + 1];
            int size[2];
            double x[MUGEN_MAIN_PLAYERS + 1], y[MUGEN_MAIN_PLAYERS + 1];
            const int sx[4] = { -70, 70, -95, 95 }, sy[4] = { 0, 0, 0, 0 };
            int seen_pos = 0, i, j;

            size[0] = a; size[1] = b;
            memset(present, 0, sizeof(present));
            memset(owner, 0, sizeof(owner));
            for (s = 0; s < 2; s++) {
                for (slot = 0; slot < size[s]; slot++) {
                    int player = s + 1 + 2 * slot;
                    CHECK(!present[player]);              /* no identifier shared by two characters */
                    present[player] = 1;
                    owner[player] = s;
                }
            }
            Simul_StartPositions(sx, sy, -1000, 1000, x, y);
            for (i = 1; i <= 8; i++) {
                if (!present[i]) { continue; }
                seen_pos++;
                CHECK(owner[i] == ((i - 1) & 1));
                /* sides keep apart: team 0 is left of the centre, team 1 right of it, in every combination */
                CHECK(owner[i] == 0 ? x[i] < 0 : x[i] > 0);
                for (j = i + 1; j <= 8; j++) {
                    if (present[j]) { CHECK(x[i] != x[j]); }
                }
            }
            CHECK(seen_pos == a + b);
            /* the partners of each present player are on its own team */
            for (i = 1; i <= 8; i++) {
                int nx;
                if (!present[i]) { continue; }
                nx = Simul_NextTeammate(i, present);
                if (size[owner[i]] == 1) { CHECK(nx == 0); } else { CHECK(nx != 0 && owner[nx] == owner[i]); }
            }
            /* the enemies of each present player: the other team, all of them */
            for (i = 1; i <= 8; i++) {
                double dist[MUGEN_MAIN_PLAYERS];
                int count = 0, n;
                if (!present[i]) { continue; }
                for (j = 1; j <= 8; j++) {
                    if (present[j] && owner[j] != owner[i]) { dist[count++] = fabs(x[i] - x[j]); }
                }
                CHECK(count == size[1 - owner[i]]);
                for (n = 0; n < count; n++) { CHECK(Simul_NearestIndex(dist, count, n) >= 0); }
                CHECK(Simul_NearestIndex(dist, count, count) == -1);
            }
            combos++;
        }
    }
    CHECK(combos == 16);        /* 1v1 .. 4v4: 3v4 and 4v3, 1v4 and 4v1... both ways round */
}

/* Narrow stage with wide characters: same-side fighters keep hw+hw apart while the stage can hold them. */
static void test_positions_widths(void)
{
    int sx[4] = { -70, 70, -95, 95 }, sy[4] = { 0, 0, 0, 0 };
    double hw[9] = { 0, 20, 20, 20, 20, 20, 20, 20, 20 };
    double x[9], y[9];
    int n, j, side;

    Simul_StartPositionsW(sx, sy, -150, 150, hw, 1.0, 3, 0, x, y);
    for (side = 0; side < 2; side++) {
        double dir = side == 0 ? -1.0 : 1.0;
        for (n = side + 5; n <= 8; n += 2) {
            CHECK(x[n] >= -150 && x[n] <= 150);
            CHECK(dir * (x[n] - x[n - 2]) >= 0.0);          /* never in front of the previous teammate */
            CHECK(dir * (x[n] - x[side + 1]) >= 0.0);       /* never in front of the leader (the BUG reported) */
        }
    }
    (void)j;
    /* no widths: identical to the old function */
    {
        double a[9], b[9], ay[9], by[9];
        Simul_StartPositions(sx, sy, -150, 150, a, ay);
        Simul_StartPositionsW(sx, sy, -150, 150, 0, 1.0, 3, 0, b, by);
        for (n = 1; n <= 8; n++) {
            CHECK(a[n] == b[n] && ay[n] == by[n]);
        }
    }
    /* a stage too narrow (P3 past the bound): extras stack behind P3, never in front of the team */
    Simul_StartPositionsW(sx, sy, -60, 60, hw, 1.0, 3, 0, x, y);
    for (n = 5; n <= 8; n++) {
        CHECK(fabs(x[n]) >= fabs(x[n - 2]) - 1e-9);
        CHECK(fabs(x[n]) >= 70.0 - 1e-9);                   /* behind the leaders P1 / P2 (|x| = 70) */
    }
    /* the reported case: bounds +-150, p3 = p1 - 35: P7 is no longer thrown to the front */
    {
        int sx2[4] = { -70, 70, -105, 105 };
        Simul_StartPositionsW(sx2, sy, -150, 150, 0, 1.0, 3, 0, x, y);
        CHECK(x[5] <= -105 && x[7] <= x[5] && x[7] >= -150);
        CHECK(x[6] >= 105 && x[8] >= x[6] && x[8] <= 150);
    }
}

/* A 640-wide stage (AH2 Above Tokyo: p1startx -128, no p3startx, bounds +-1000): extras spaced like on 320 */
static void test_positions_wide_stage(void)
{
    int w[4] = { -128, 128, -153, 153 }, n[4] = { -70, 70, -95, 95 }, sy[4] = { 0, 0, 0, 0 };
    double xw[9], xn[9], y[9];

    Simul_StartPositionsW(w, sy, -1000, 1000, 0, 2.0, 0, 0, xw, y);
    Simul_StartPositionsW(n, sy, -1000, 1000, 0, 1.0, 0, 0, xn, y);
    CHECK(xw[5] == -203 && xw[7] == -253 && xw[6] == 203 && xw[8] == 253);     /* step 50 = 25 px of 320 */
    CHECK(xn[5] == -120 && xn[7] == -145);                                       /* 320 stage unchanged */
    /* a stage that sets its own p3startx (step not 25) is not scaled */
    {
        int c[4] = { -128, 128, -168, 168 };
        Simul_StartPositionsW(c, sy, -1000, 1000, 0, 2.0, 3, 0, xw, y);
        CHECK(xw[5] == -208 && xw[7] == -248);
    }
}

/* P5..P8 start positions: explicit p3startx, partner ahead of the leader, teams of three, inverted sides */
static void test_positions_audit3(void)
{
    int sy[4] = { 0, 0, 0, 0 };
    double x[9], y[9];
    int present3[9] = { 0, 1, 1, 1, 1, 1, 1, 0, 0 };    /* 3v3: P1..P6 */

    /* default (p3startx absent) is scaled by the stage's localcoord; the same 25 set by the stage is not */
    {
        int sx[4] = { -128, 128, -153, 153 };
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 2.0, 0, 0, x, y);
        CHECK(x[5] == -203 && x[6] == 203);
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 2.0, 1, 0, x, y);     /* P3 explicit only: P5 side unscaled */
        CHECK(x[5] == -178 && x[6] == 203);
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 2.0, 3, 0, x, y);
        CHECK(x[5] == -178 && x[6] == 178 && x[7] == -203 && x[8] == 203);
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 2.0, 2, 0, x, y);     /* P4 explicit only */
        CHECK(x[5] == -203 && x[6] == 178);
    }
    /* the partner starts IN FRONT of the leader (p3startx -40 vs p1startx -70): extras still go behind the leader */
    {
        int sx[4] = { -70, 70, -40, 40 };
        int side, n;
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 1.0, 3, 0, x, y);
        CHECK(x[5] == -100 && x[7] == -130 && x[6] == 100 && x[8] == 130);
        for (side = 0; side < 2; side++) {
            for (n = side + 5; n <= 8; n += 2) {
                CHECK(fabs(x[n]) > fabs(x[side + 1]));          /* behind the leader, never toward the enemy */
            }
        }
        /* with bounds as well */
        Simul_StartPositionsW(sx, sy, -90, 90, 0, 1.0, 3, 0, x, y);
        CHECK(x[5] <= -70 && x[7] <= x[5] && x[5] >= -90 && x[7] >= -90);
    }
    /* a team of three: the room behind the team is for ONE extra, not shared with an absent P7 / P8 */
    {
        int sx[4] = { -70, 70, -95, 95 };
        Simul_StartPositionsW(sx, sy, -120, 120, 0, 1.0, 3, 0, x, y);           /* all present: shared */
        CHECK(x[5] == -107.5 && x[7] == -120);
        Simul_StartPositionsW(sx, sy, -120, 120, 0, 1.0, 3, present3, x, y);    /* P7 / P8 absent */
        CHECK(x[5] == -120 && x[6] == 120);
    }
    /* a stage with the sides inverted (p1startx > p2startx): "behind" follows the leaders */
    {
        int sx[4] = { 70, -70, 95, -95 };
        Simul_StartPositionsW(sx, sy, -1000, 1000, 0, 1.0, 3, 0, x, y);
        CHECK(x[5] == 120 && x[7] == 145 && x[6] == -120 && x[8] == -145);
    }
}

static SimulBox bx(int l, int t, int r, int b)
{
    SimulBox v;
    v.l = l; v.t = t; v.r = r; v.b = b;
    return v;
}

/* The HUD fallback, in the screenpack's own units (320x240 and 640x480 screens) */
static void test_hud_place(void)
{
    int o[2];
    SimulBox occ[4];
    long left;

    /* plain continuation: previous + the P3-P1 spacing */
    occ[0] = bx(100, 10, 120, 22);
    left = Simul_HudPlace(100, 10, -20, 0, 0, 0, 20, 12, 12, 320, 240, occ, 1, o);
    CHECK(left == 0 && o[0] == 80 && o[1] == 10);
    /* a zero spacing stacks instead of overlapping */
    left = Simul_HudPlace(100, 10, 0, 0, 0, 0, 20, 12, 12, 320, 240, occ, 1, o);
    CHECK(left == 0 && o[0] == 100 && o[1] == 22);
    /* off the left edge: back inside, one row down */
    occ[0] = bx(10, 10, 30, 22);
    left = Simul_HudPlace(10, 10, -40, 0, 0, 0, 20, 12, 12, 320, 240, occ, 1, o);
    CHECK(left == 0 && o[0] >= 0 && o[0] + 20 <= 320 && o[1] >= 0);
    /* a bar that fills toward the left (ox = -80) near the right edge stays inside */
    occ[0] = bx(200, 10, 280, 22);
    left = Simul_HudPlace(300, 10, 60, 0, -80, 0, 80, 12, 12, 320, 240, occ, 1, o);
    CHECK(left == 0 && o[0] - 80 >= 0 && o[0] <= 320);
    /* the continuation would cover another element: another place, no overlap */
    occ[0] = bx(80, 10, 100, 22);
    occ[1] = bx(100, 10, 120, 22);
    left = Simul_HudPlace(100, 10, -20, 0, 0, 0, 20, 12, 12, 320, 240, occ, 2, o);
    CHECK(left == 0);
    {
        SimulBox e = bx(o[0], o[1], o[0] + 20, o[1] + 12);
        CHECK(Simul_BoxOverlap(&e, &occ[0]) == 0 && Simul_BoxOverlap(&e, &occ[1]) == 0);
    }
    /* the nearby rows are taken as well: the whole screen is searched */
    occ[0] = bx(0, 0, 100, 30);
    left = Simul_HudPlace(0, 0, 20, 0, 0, 0, 20, 10, 10, 100, 40, occ, 1, o);
    CHECK(left == 0 && o[1] >= 30 && o[1] + 10 <= 40 && o[0] >= 0 && o[0] + 20 <= 100);
    /* no free place on a screen too small: the least overlap, still on screen */
    occ[0] = bx(0, 0, 40, 24);
    left = Simul_HudPlace(0, 0, 20, 0, 0, 0, 20, 12, 12, 40, 24, occ, 1, o);
    CHECK(left > 0 && o[0] >= 0 && o[1] >= 0 && o[0] + 20 <= 40 && o[1] + 12 <= 24);
    /* unknown screen: the plain continuation only */
    left = Simul_HudPlace(100, 10, -20, 0, 0, 0, 20, 12, 12, 0, 0, occ, 1, o);
    CHECK(left == 0 && o[0] == 80 && o[1] == 10);
    /* a 640x480 screenpack: 300 + 40 + an 80-wide bar is on screen, no move */
    occ[0] = bx(240, 10, 320, 22);
    left = Simul_HudPlace(300, 10, 40, 0, 0, 0, 40, 12, 24, 640, 480, occ, 1, o);
    CHECK(left == 0 && o[0] == 340 && o[1] == 10);
    /* the same x on a 320 screen would not fit and must move */
    left = Simul_HudPlace(300, 10, 40, 0, 0, 0, 40, 12, 12, 320, 240, occ, 1, o);
    CHECK(left == 0 && o[0] + 40 <= 320);
}

int main(void)
{
    test_hud_place();
    test_positions_audit3();
    test_positions_wide_stage();
    test_positions_widths();
    test_constants();
    test_team_numbers();
    test_nearest();
    test_nearest_matches_original();
    test_nearest_permutation();
    test_ring();
    test_positions();
    test_ko();
    test_all_team_sizes();
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
