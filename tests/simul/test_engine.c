/*
 * Host tests that run REAL engine code (src/playerrel.c, compiled unchanged) over Player / GameVars objects built in
 * memory: Player_FindEnemy (the "smallest distance" fix), Player_GetNearEnemy, Player_GetNextTeammate,
 * Player_HasSimulPartner, Players_ExtendedLayout and the helper slot range (players[9..64]).
 * Only the symbols playerrel.c reaches outside itself are stubbed.
 */
#include "mugen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameVars *g_game;
double g_gameCoord[4] = { 320.0, 240.0, 1.0, 1.0 };

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

/* stubs for what playerrel.c calls outside itself (none of them is reached by the tested functions' paths) */
void *KeyedArray_First(KeyedArray *l) { (void)l; return NULL; }
void *KeyedArray_Next(KeyedArray *l) { (void)l; return NULL; }
int KeyedArray_Find(KeyedArray *l, int k1, int k2) { (void)l; (void)k1; (void)k2; return 0; }
DrawParams *Player_UpdateDrawParams(Player *p, int bound) { (void)p; (void)bound; return NULL; }
void Players_SetActive(int index, int active)
{
    if (g_game->players[index] != NULL) {
        g_game->players[index]->active = active;
    }
}

static Player *mk(int idx, int side, double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    static CharData cd;

    cd.localcoord[0] = 320;
    cd.localcoord[1] = 240;
    p->data = &cd;
    p->index = idx;
    p->team_side = side;
    p->active = 1;
    p->facing = side == 1 ? 1 : -1;
    p->pos.x = x;
    p->consts.ground_front = 10;
    p->consts.ground_back = 10;
    p->state_no = 0;
    g_game->players[idx] = p;
    return p;
}

static void reset(void)
{
    int i;

    for (i = 0; i < MUGEN_PLAYERS_ARRAY; i++) {
        if (g_game->players[i] != NULL) {
            free(g_game->players[i]);
            g_game->players[i] = NULL;
        }
    }
    g_game->helper_slots = MUGEN_HELPER_MAX_LIMIT;
    g_game->player_slots = MUGEN_MAIN_PLAYERS + g_game->helper_slots;
    g_game->players_first = 1;
    g_game->players_last = g_game->player_slots;
}

/* P1 at 0 against P2 (x=120), P4 (x=100) and P6 (x=40): the nearest is P6; the original keeps the first one found
 * whenever the second is farther than the first, so the order of the candidates decides. */
static void test_find_enemy(void)
{
    Player *p1;

    reset();
    p1 = mk(1, 1, 0);
    mk(2, 2, 120);
    mk(4, 2, 100);
    mk(6, 2, 40);
    CHECK(Players_ExtendedLayout() == 1);
    CHECK(Player_FindEnemy(p1) == g_game->players[6]);      /* nearest of three (needs best = d) */

    /* a far candidate between two near ones: P2 (120) -> P4 (30) -> P6 (50): P4 is the nearest */
    reset();
    p1 = mk(1, 1, 0);
    mk(2, 2, 120);
    mk(4, 2, 30);
    mk(6, 2, 50);
    CHECK(Player_FindEnemy(p1) == g_game->players[4]);

    /* 2v2 (no P5..P8): the original comparison is kept: P2 (50), P4 (30) -> P4 */
    reset();
    p1 = mk(1, 1, 0);
    mk(3, 1, -20);
    mk(2, 2, 50);
    mk(4, 2, 30);
    CHECK(Players_ExtendedLayout() == 0);
    CHECK(Player_FindEnemy(p1) == g_game->players[4]);

    /* same team and inactive players are not enemies */
    reset();
    p1 = mk(1, 1, 0);
    mk(3, 1, 5);
    mk(2, 2, 90);
    mk(6, 2, 10);
    g_game->players[6]->active = 0;
    mk(7, 1, 20);
    CHECK(Player_FindEnemy(p1) == g_game->players[2]);
    g_game->players[2]->active = 0;
    CHECK(Player_FindEnemy(p1) == NULL);
}

static void test_near_enemy(void)
{
    Player *p1;

    reset();
    p1 = mk(1, 1, 0);
    mk(2, 2, 100);
    mk(4, 2, 30);
    mk(6, 2, 60);
    mk(8, 2, 10);
    CHECK(Player_GetNearEnemy(p1, 0) == g_game->players[8]);
    CHECK(Player_GetNearEnemy(p1, 1) == g_game->players[4]);
    CHECK(Player_GetNearEnemy(p1, 2) == g_game->players[6]);
    CHECK(Player_GetNearEnemy(p1, 3) == g_game->players[2]);
    CHECK(Player_GetNearEnemy(p1, 4) == NULL);
    CHECK(Player_GetNearEnemy(p1, -1) == NULL);
    /* the other side sees team 1 */
    mk(3, 1, -50);
    CHECK(Player_GetNearEnemy(g_game->players[2], 0) == g_game->players[1]);
}

static void test_teammates(void)
{
    int sizes, side, k;

    for (side = 1; side <= 2; side++) {
        for (sizes = 1; sizes <= 4; sizes++) {
            reset();
            for (k = 0; k < sizes; k++) {
                mk(side + 2 * k, side, k * 10);
            }
            for (k = 0; k < sizes; k++) {
                Player *p = g_game->players[side + 2 * k];
                Player *nx = Player_GetNextTeammate(p);
                if (sizes == 1) {
                    CHECK(nx == NULL && Player_HasSimulPartner(p) == 0);
                } else {
                    CHECK(nx == g_game->players[side + 2 * ((k + 1) % sizes)]);
                    CHECK(Player_HasSimulPartner(p) == 1);
                }
            }
            CHECK(Players_ExtendedLayout() == (sizes > 2));
        }
    }
}

/* Players_DeactivateExtra leaves P1..P4 alone and deactivates P5..P8 */
static void test_deactivate(void)
{
    int i;

    reset();
    for (i = 1; i <= 8; i++) {
        mk(i, (i & 1) ? 1 : 2, i);
    }
    Players_DeactivateExtra();
    for (i = 1; i <= 4; i++) {
        CHECK(g_game->players[i]->active == 1);
    }
    for (i = 5; i <= 8; i++) {
        CHECK(g_game->players[i]->active == 0);
    }
}

/* Slot range: with 8 main players and HelperMax 56 the last helper index is 64 and must not alias any flag */
static void test_helper_range(void)
{
    CHECK(MUGEN_FIRST_HELPER + MUGEN_HELPER_MAX_LIMIT - 1 == 64);
    CHECK(sizeof(((GameVars *)0)->players) / sizeof(Player *) >= MUGEN_PLAYERS_ARRAY);
    CHECK(sizeof(((GameVars *)0)->player_tick) / sizeof(int) >= MUGEN_PLAYERS_ARRAY);
    CHECK(sizeof(((GameVars *)0)->hit_players) / sizeof(Player *) >= MUGEN_PLAYERS_ARRAY);
}

int main(void)
{
    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    test_find_enemy();
    test_near_enemy();
    test_teammates();
    test_deactivate();
    test_helper_range();
    printf("%d engine checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
