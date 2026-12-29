/*
 * Host tests of the mode's rollback state (src/beu/beu_state.c, beu_io.c and the Visit functions of beu_run.c, beu_actor.c and
 * beu_world.c, compiled unchanged) over Player/GameVars objects in memory with the stand-ins of beu_stubs.c:
 *  - the hooks reach online_state.c only while a level runs;
 *  - a snapshot taken mid-level, restored together with the player bodies, replays to the same state and the same hash;
 *  - a forced desync (one byte of the director, pool, brains, items or run counters changed) always changes the hash or is
 *    refused by the loader; nothing is silently ignored;
 *  - a damaged, truncated or foreign snapshot is refused and, as a dry run, changes nothing;
 *  - online, drop-in waiting is off, so both devices start with every hero in.
 */
#include "beu_stubs.h"
#include "beu/beu.h"
#include "beu/beu_actor.h"
#include "beu/beu_io.h"
#include "beu/beu_pack.h"
#include "beu/beu_run.h"
#include "beu/beu_state.h"
#include "beu/beu_world.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static CharData cd;

static const char *THUG =
    "[Info]\nname = \"Thug\"\n[Files]\ncmd = thug.cmd\n"
    "[BeatEmUp]\ntype = enemy\nname = \"Thug\"\nscore = 100\naggression = 100\nattack.range = 30, 12\ndrop = apple, 100\n";

static const char *LEVEL =
    "[Level]\nstage = s.def\n"
    "[Section 1]\nlock = 1\n"
    "[Wave 1.1]\nspawn = thug, 2, 1\ndelay = 20\nfrom = right\n"
    "[Wave 1.2]\nwhen = SectionTime = 50\nspawn = thug, 1, 2\nfrom = left\n"
    "[Section 2]\nlock = 0\nbound = 0, 1000\nnext = 0\n"
    "[Item 1]\nitem = apple\npos = 100, 0, 5\n";

static Player *Hero(int index, double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = &cd;
    p->index = index;
    p->team_side = 1;
    p->active = 1;
    p->alive = 1;
    p->life = 1000;
    p->life_max = 1000;
    p->power_ref = &p->power;
    p->pos.x = x;
    p->facing = 1;
    g_game->players[index] = p;
    if (g_game->players_first == 0 || index < g_game->players_first) g_game->players_first = index;
    if (index > g_game->players_last) g_game->players_last = index;
    g_game->players_active++;
    return p;
}

static void Frame(void)
{
    GameVars *g = g_game;
    Beu_Run_Tick();
    for (int i = g->players_first; i <= g->players_last; ++i)
        if (g->players[i] && g->players[i]->active) Beu_Actor_Tick(g->players[i]);
}

/* What the rollback layer keeps of the bodies: the Player structs themselves (pointers stay valid on one device). */
typedef struct { Player body[24]; GameVars game; } Bodies;
static void SaveBodies(Bodies *b)
{
    b->game = *g_game;
    for (int i = 1; i <= g_game->player_slots; ++i) if (g_game->players[i]) b->body[i] = *g_game->players[i];
}
static void LoadBodies(const Bodies *b)
{
    Player *keep[24];
    for (int i = 1; i <= g_game->player_slots; ++i) keep[i] = g_game->players[i];
    *g_game = b->game;
    for (int i = 1; i <= g_game->player_slots; ++i) { g_game->players[i] = keep[i]; if (keep[i]) *keep[i] = b->body[i]; }
}

static unsigned char snap[32768];
static unsigned char bent[32768];

int main(void)
{
    GameVars *g;
    Player *hero;
    static Bodies bodies;
    size_t n = 0, size;
    uint32_t h0, h1, h2;
    int i;

    Stubs_Reset();
    g = g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g->stage.unit = 640.0;
    g->player_slots = 20;
    g->font_medium = (Font *)&cd; g->font_small = (Font *)&cd;
    Stubs_InstallPlaceholders(9, 20);
    hero = Hero(1, 100);
    g->screen_left = 0; g->screen_right = 320;
    Beu_SetActive(1);
    Beu_Run_SetMaxEnemies(2);
    Stubs_AddFile("beatemup/demo/enemies/thug/thug.def", THUG);
    Stubs_AddFile("beatemup/demo/items/apple.item", "[Item]\nname = Apple\nlifetime = 300\n[Effect]\nlife = 30\n");
    Stubs_AddFile("beatemup/demo/props/apple/apple.def", "[Info]\nname = apple\n");
    Stubs_AddFile("beatemup/demo/levels/1/level.def", LEVEL);

    /* the hooks are installed when a level starts and report the mode only while it runs */
    CHECK(g_stub_mode_hooks == NULL);
    CHECK(Beu_Run_Start("beatemup/demo/levels/1/level.def") && Beu_Run_Active());
    CHECK(g_stub_mode_hooks != NULL && g_stub_mode_hooks->active() == 1);
    CHECK(g_stub_mode_hooks->size() == Beu_State_Size() && Beu_State_Size() > 1000 && Beu_State_Size() < 24000);

    /* the very first snapshot (nothing has happened yet: free slots, idle brains, empty queue) loads too */
    CHECK(Beu_State_Save(snap, sizeof(snap), &n) == 0 && Beu_State_Load(snap, n, 0) == 0 && Beu_State_Load(snap, n, 1) == 0);

    for (i = 0; i < 70; ++i) Frame();
    CHECK(Beu_Actors_NumEnemy(NULL) >= 2);

    /* the size is an upper bound and a snapshot fits in it exactly (same fields counted and written) */
    size = Beu_State_Size();
    printf("beu_state: block of %zu bytes\n", size);
    CHECK(Beu_State_Save(snap, sizeof(snap), &n) == 0 && n == size);
    CHECK(Beu_State_Save(snap, size - 1, &n) != 0);                      /* too small: refused, not truncated */
    CHECK(Beu_State_Save(snap, size, &n) == 0);
    h0 = Beu_State_Hash();
    CHECK(h0 == Beu_State_Hash());                                       /* reading the hash changes nothing */
    SaveBodies(&bodies);

    /* play on; the state moves; going back restores the hash; the same inputs replay to the same state */
    for (i = 0; i < 40; ++i) Frame();
    h1 = Beu_State_Hash();
    CHECK(h1 != h0);
    {
        unsigned char again[32768];
        size_t n1 = 0;
        Beu_State_Save(again, sizeof(again), &n1);
        CHECK(Beu_State_Load(snap, n, 1) == 0 && Beu_State_Hash() == h0);
        LoadBodies(&bodies);
        for (i = 0; i < 40; ++i) Frame();
        h2 = Beu_State_Hash();
        CHECK(h2 == h1);
        {
            unsigned char replay[32768];
            size_t n2 = 0;
            Beu_State_Save(replay, sizeof(replay), &n2);
            CHECK(n2 == n1 && memcmp(replay, again, n1) == 0);
        }
    }

    /* back at the snapshot for the forced desync sweep */
    CHECK(Beu_State_Load(snap, n, 1) == 0 && Beu_State_Hash() == h0);
    LoadBodies(&bodies);
    {
        size_t k, rejected = 0, same_first = (size_t)-1, same_last = 0, same = 0;
        for (k = 0; k < n; ++k) {
            memcpy(bent, snap, n);
            bent[k] ^= 1;
            if (Beu_State_Load(bent, n, 0) != 0) { ++rejected; continue; }
            CHECK(Beu_State_Hash() == h0);                               /* the dry run changed nothing */
            CHECK(Beu_State_Load(bent, n, 1) == 0);                    /* a snapshot the dry run accepts always applies */
            if (Beu_State_Hash() == h0) { if (same_first == (size_t)-1) same_first = k; same_last = k; ++same; }
            CHECK(Beu_State_Load(snap, n, 1) == 0 && Beu_State_Hash() == h0);
        }
        /* Every byte feeds the hash, except the unused tail of the message text, which is one contiguous run. */
        CHECK(same == 0 || (same_last - same_first + 1 == same && same < BEU_PATH));
        CHECK(rejected > 0 && rejected < n);                              /* ranged fields and layout words refuse some */
    }

    /* a damaged, short or longer snapshot is refused and applies nothing */
    CHECK(Beu_State_Load(snap, n - 1, 1) != 0 && Beu_State_Hash() == h0);
    CHECK(Beu_State_Load(snap, 0, 1) != 0 && Beu_State_Hash() == h0);
    memcpy(bent, snap, n);
    bent[n] = 0;
    CHECK(Beu_State_Load(bent, n + 1, 1) != 0 && Beu_State_Hash() == h0);
    memcpy(bent, snap, n);
    bent[0] ^= 0x40;                                                      /* another version of the block */
    CHECK(Beu_State_Load(bent, n, 1) != 0 && Beu_State_Hash() == h0);

    /* a fresh hero count in the layout (another match setup) refuses the snapshot */
    Beu_Run_SetCoop(2, 0, 0);
    CHECK(Beu_State_Load(snap, n, 1) != 0);
    Beu_Run_SetCoop(1, 0, 0);
    CHECK(Beu_State_Load(snap, n, 1) == 0);

    /* the hooks go quiet when the level ends: the plain game's snapshot is the plain game's */
    Beu_Run_Stop();
    CHECK(g_stub_mode_hooks->active() == 0);

    /* online, the heroes after the first do not wait for a local button: everyone is in from the first tick */
    {
        Player *two;
        Stubs_InstallPlaceholders(9, 20);
        two = Hero(3, 120);
        Beu_Run_SetCoop(2, 1, 0);
        g_stub_online = 0;
        CHECK(Beu_Run_Start("beatemup/demo/levels/1/level.def"));
        Frame();
        CHECK(two->active == 0);                                          /* offline: it waits for its button */
        Beu_Run_Stop();
        two->active = 1;
        g_stub_online = 1;
        CHECK(Beu_Run_Start("beatemup/demo/levels/1/level.def"));
        Frame();
        CHECK(two->active == 1);                                          /* online: in, no drop-in */
        Beu_Run_Stop();
        g_stub_online = 0;
        (void)hero;
    }

    Beu_SetActive(0);
    printf("beu_state: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
