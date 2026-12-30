/*
 * Host tests of src/beu/beu_actor.c and beu_run.c (compiled unchanged) over Player/GameVars objects in memory, with the engine's
 * player functions replaced by the stand-ins of beu_stubs.c: enemies are loaded once per kind, live in reserved slots at the top
 * of the helper range, appear when the pool says so, are driven through the input buffer, are removed after they are defeated,
 * and the slots go back to the helper allocator when the level ends.
 */
#include "beu_stubs.h"
#include "beu/beu.h"
#include "beu/beu_actor.h"
#include "beu/beu_run.h"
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
    "[Section 2]\nlock = 0\nbound = 0, 1000\nnext = 0\n";

static Player *Hero(double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = &cd;
    p->index = 1;
    p->team_side = 1;
    p->active = 1;
    p->alive = 1;
    p->life = 1000;
    p->pos.x = x;
    p->facing = 1;
    g_game->players[1] = p;
    g_game->players_first = g_game->players_last = 1;
    g_game->players_active = 1;
    return p;
}

static void Frame(void)
{
    GameVars *g = g_game;
    Beu_Run_Tick();
    for (int i = g->players_first; i <= g->players_last; ++i)
        if (g->players[i] && g->players[i]->active) Beu_Actor_Tick(g->players[i]);
}

static int ActiveActors(void)
{
    int n = 0;
    for (int i = 9; i <= g_game->player_slots; ++i) if (g_game->players[i]->active && Beu_Actor_IsActor(g_game->players[i])) ++n;
    return n;
}

int main(void)
{
    GameVars *g;
    Player *hero;

    Stubs_Reset();
    g = g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g->stage.unit = 640.0;
    g->player_slots = 20;
    g->font_medium = (Font *)&cd; g->font_small = (Font *)&cd;
    Stubs_InstallPlaceholders(9, 20);
    hero = Hero(100);
    g->screen_left = 0; g->screen_right = 320;
    Beu_SetActive(1);
    Beu_Run_SetMaxEnemies(2);

    /* an enemy the pack and chars/ do not have: the level does not run, the log names the level line */
    Stubs_AddFile("beatemup/demo/levels/1/level.def", LEVEL);
    CHECK(!Beu_Run_Start("beatemup/demo/levels/1/level.def") && !Beu_Run_Active());
    CHECK(strstr(g_stub_log, "beatemup/demo/levels/1/level.def:6: error: inimigo \"thug\" nao encontrado"));
    CHECK(!Beu_Actors_Ready() && g_stub_chars_loaded == 0);

    /* A level in a differently named directory still loads enemies and items from the selected pack. */
    Stubs_AddFile("beatemup/demo/enemies/thug/thug.def", THUG);
    Stubs_AddFile("beatemup/demo/items/apple.item", "[Item]\nname = Apple\n[Effect]\nlife = 30\n");
    Stubs_AddFile("beatemup/demo/props/apple/apple.def", "[Info]\nname = apple\n");
    g_stub_log[0] = 0;
    Stubs_AddFile("beatemup/demo/campaign/1/level.def", LEVEL);
    Beu_Run_SetPending("beatemup/demo/campaign/1/level.def", "beatemup/demo");
    Beu_Run_StartPending();
    CHECK(Beu_Run_Active() && Beu_Actors_Ready());
    CHECK(g_stub_chars_loaded == 2 && Beu_World_Ready());   /* the thug, and the apple its drop needs */
    CHECK(strstr(g_stub_log, "1 tipo(s) de inimigo, 2 ator(es) reservados nos slots 19 a 20"));
    CHECK(g_stub_created == 5);                          /* max 2 enemies at once although the level spawns 3, and 3 apple slots */
    CHECK(Beu_Actor_Reserved(19) && Beu_Actor_Reserved(20) && !Beu_Actor_Reserved(18) && !Beu_Actor_Reserved(9));
    CHECK(Beu_Actor_IsActor(g->players[20]) && Beu_Actor_IsActor(g->players[19]) && !Beu_Actor_IsActor(hero));
    CHECK(g->players[20]->team_side == 2 && g->players[20]->ai == 1 && !g->players[20]->active && g->players[20]->index == 20);
    CHECK(ActiveActors() == 0);

    /* tick 1: wave 1.1 starts, one of its two enemies appears at once, outside the right edge, facing the hero */
    Frame();
    CHECK(ActiveActors() == 1 && g->players[19]->active == 0 && g->players[20]->active == 1);
    {
        Player *e = g->players[20];
        CHECK(e->pos.x > 320 && e->pos.x < 400 && e->facing == -1 && e->life == 1000 && e->ctrl == 1);
        CHECK(e->team_side == 2 && e->movecamera_x == 0 && e->movecamera_y == 0);
        CHECK(Beu_Actors_NumEnemy(NULL) == 2 && Beu_Actors_NumEnemy("thug") == 2 && Beu_Actors_NumEnemy("knife") == 0);   /* 1 on the field + 1 waiting */
        /* the brain: far from the hero it walks toward it; facing left, "forward" is the buffer's right key */
        Frame();
        CHECK(e->input.keys[KEY_RIGHT] && !e->input.keys[KEY_LEFT] && !e->input.keys[KEY_A]);
        /* the section cannot clear while enemies live or wait (the director counted this tick's spawn too) */
        CHECK(!Beu_Run_LevelDone());
    }

    /* 20 ticks after the first, the second appears; a limit of 2 holds the third (wave 1.2, at SectionTime 50) back */
    for (int t = 0; t < 60; ++t) Frame();
    CHECK(ActiveActors() == 2 && g->players[19]->active && g->players[19]->team_side == 2);
    CHECK(Beu_Actors_NumEnemy(NULL) == 3);
    CHECK(g->players[19]->pos.x > 320 && g->players[20]->pos.x > 320);   /* both from wave 1.1, on the right; wave 1.2's (left) waits for a slot */

    /* the enemy hit last gets a small bar; a boss bar is only for bosses */
    g->players[19]->life = 400;
    Frame();
    {
        BeuBar bar[4];
        int n = Beu_Actors_Bars(bar, 4);
        CHECK(n == 1 && !bar[0].boss && bar[0].life == 400 && bar[0].max == 1000 && !strcmp(bar[0].name, "Thug"));
    }
    g->players[19]->life = 1000;

    /* the hero reaches one: kill it. Its score counts, it lies on the floor, then leaves and its slot is reused */
    g->players[20]->life = 0;
    g->players[20]->alive = 0;
    Frame();
    CHECK(Beu_Actors_Score() == 100 && g->players[18]->active && g->players[18]->team_side == 0);   /* the drop lies in the world's first slot */
    CHECK(Beu_Actors_NumEnemy(NULL) == 2);              /* a defeated enemy no longer counts */
    CHECK(g->players[20]->active);
    for (int t = 0; t < 100; ++t) Frame();
    CHECK(Beu_Actors_NumEnemy("thug") == 2 && ActiveActors() == 2);        /* the waiting third one took the freed slot */
    CHECK(g->players[20]->active && g->players[20]->life == 1000 && g->players[20]->pos.x < 0);

    /* the rest die: the section clears and section 2 begins */
    for (int i = 19; i <= 20; ++i) { g->players[i]->life = 0; g->players[i]->alive = 0; }
    CHECK(!Beu_Run_LevelDone());
    for (int t = 0; t < 100; ++t) Frame();
    CHECK(Beu_Actors_Score() == 300 && Beu_Actors_NumEnemy(NULL) == 0 && ActiveActors() == 0);
    hero->pos.x = 500;                                  /* section 2: reach x1 (authored 1000 = game 500) */
    Frame();
    CHECK(Beu_Run_LevelDone());

    /* the level ends: slots go back to the helper allocator, the enemy character is freed */
    {
        int created_before = g_stub_created;
        Beu_Run_Stop();
        CHECK(!Beu_Actors_Ready() && !Beu_Actor_Reserved(20) && g_stub_chars_freed == 2);         /* the thug and the apple */
        CHECK(g_stub_created == created_before + 5);    /* two enemy slots and three apple slots made helper placeholders again */
        CHECK(g->players[20]->data == NULL && g->players[20]->helper == 1 && g->players[20]->index == 20 && !g->players[20]->active);
    }

    /* not enough room: the level does not run, and says why */
    g->player_slots = 13;
    Stubs_InstallPlaceholders(9, 13);
    g_stub_log[0] = 0;
    CHECK(!Beu_Run_Start("beatemup/demo/levels/1/level.def") && strstr(g_stub_log, "so cabem"));
    CHECK(g_stub_chars_freed == 3);                     /* what was loaded is freed on failure */

    /* a character that does not load */
    g->player_slots = 20;
    Stubs_InstallPlaceholders(9, 20);
    g_stub_char_fail = 1;
    g_stub_log[0] = 0;
    CHECK(!Beu_Run_Start("beatemup/demo/levels/1/level.def") && strstr(g_stub_log, "nao carregou"));
    g_stub_char_fail = 0;

    /* a level that spawns nothing needs no actors */
    g_stub_default_text = "[Level]\nstage = s.def\n[Section 1]\nbound = 0, 100\n";
    CHECK(Beu_Run_Start("other.def") && Beu_Actors_Ready() && Beu_Actors_NumEnemy(NULL) == 0 && !Beu_Actor_Reserved(20));
    Beu_Run_Stop();

    /* a boss: its own bar from the moment it is there, its own buttons for attack and grab */
    Stubs_AddFile("beatemup/demo/enemies/chief/chief.def",
                  "[Info]\nname = Chief\n[Files]\ncmd = chief.cmd\n[BeatEmUp]\ntype = boss\nname = \"Big Boss\"\nattack = x\ngrab = c, 100\n"
                  "token = 0\naggression = 100\nattack.range = 30, 12\n");
    g_stub_default_text = "[Level]\nstage = s.def\n[Section 1]\nlock = 1\n[Wave 1.1]\nspawn = chief, 1, 1\nfrom = right\n"
                          "[Section 2]\nlock = 0\nbound = 0, 1000\nnext = 0\n";
    CHECK(Beu_Run_Start("beatemup/demo/levels/boss.def") && Beu_Actors_Ready());
    Frame();
    {
        BeuBar bar[4];
        Player *boss = NULL;
        int i, n, grabs = 0, attacks = 0;
        for (i = 9; i <= 20; ++i) if (g->players[i]->active && Beu_Actor_IsActor(g->players[i])) boss = g->players[i];
        CHECK(boss != NULL);
        n = Beu_Actors_Bars(bar, 4);
        CHECK(n == 1 && bar[0].boss && !strcmp(bar[0].name, "Big Boss") && bar[0].life == 1000 && bar[0].max == 1000);
        boss->life = 250;
        n = Beu_Actors_Bars(bar, 4);
        CHECK(n == 1 && bar[0].life == 250);
        g_stub_rects = 0;
        Beu_Run_DrawHud();
        CHECK(g_stub_rects >= 2);                       /* the bar's frame and its fill */
        boss->life = 1000;
        hero->pos.x = boss->pos.x - 12;                 /* next to it: a grab is allowed */
        hero->pos.z = boss->pos.z;
        for (i = 0; i < 400; ++i) {
            Frame();
            hero->pos.x = boss->pos.x - 12;
            if (boss->input.keys[KEY_C]) ++grabs;
            if (boss->input.keys[KEY_X]) ++attacks;
            CHECK(!boss->input.keys[KEY_A] && !boss->input.keys[KEY_B]);
        }
        CHECK(grabs > 0 && attacks == 0);               /* grab chance 100: the grab button, never the attack button */
        boss->life = 0; boss->alive = 0;
        Frame();
        CHECK(Beu_Actors_Bars(bar, 4) == 1);            /* still lying there */
    }
    Beu_Run_Stop();

    Beu_SetActive(0);
    printf("beu_actor: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
