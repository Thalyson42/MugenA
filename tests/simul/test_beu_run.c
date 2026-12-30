/*
 * Host tests of src/beu/beu_run.c (compiled unchanged) over Player / GameVars objects built in memory: a level read through the
 * engine's stream functions, the director fed from the heroes and enemies, camera limits (bounds, frozen view on locked
 * sections), hero limits, the placeholder HUD, and that everything is neutral while the beat 'em up mode is off.
 */
#include "mugen.h"
#include "beu/beu.h"
#include "beu/beu_run.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beu_stubs.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) (fabs((double)(a) - (b)) < 1e-4)

static CharData cd;
static Player *mk(int idx, int side, double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = &cd;
    p->index = idx;
    p->team_side = side;
    p->active = 1;
    p->alive = 1;
    p->pos.x = x;
    g_game->players[idx] = p;
    return p;
}

/* stage units are twice the game's: authored x * 0.5 = game x */
static const char *LEVEL =
    "[Level]\nstage = stages/street.def\n"
    "[Section 1]\nlock = 0\nbound = 0, 1000\n"
    "[Section 2]\nlock = 1\nbound = 1000, 1800\n"
    "[Wave 2.1]\nevent = other\n"
    "[Event other]\ndo = lock, 1\n"
    "[Event hello]\nwhen = Section = 2 && SectionTime = 3\ndo = message, 30, Cuidado\ndo = cinematic, c.def\n"
    "[Section 3]\nlock = 0\nbound = 1800, 2600\nnext = 0\n";

static void Tick(int n) { while (n-- > 0) Beu_Run_Tick(); }

int main(void)
{
    float ll, rl;
    Player *h, *e;
    static Font fm, fs;

    Stubs_Reset();
    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g_game->stage.unit = 640.0;
    g_game->players_first = 1;
    g_game->players_last = 9;
    g_game->font_medium = &fm;
    g_game->font_small = &fs;
    h = mk(1, 1, 100);
    g_stub_default_text = LEVEL;

    /* mode off: nothing starts, nothing changes */
    Beu_SetActive(0);
    CHECK(!Beu_Run_Start("level.def") && !Beu_Run_Active());
    ll = -1000; rl = 1000;
    Beu_Run_CameraLimits(&ll, &rl, 320);
    CHECK(ll == -1000 && rl == 1000);
    h->pos.x = -500;
    Beu_Run_ClampHero(h);
    CHECK(h->pos.x == -500);
    Beu_Run_DrawHud();
    CHECK(g_stub_drawn_n == 0);
    h->pos.x = 100;

    /* a missing file and a file with errors do not run, and the log says where */
    Beu_SetActive(1);
    CHECK(!Beu_Run_Start("missing.def") && strstr(g_stub_log, "nao foi possivel abrir"));
    g_stub_log[0] = 0;
    g_stub_default_text = "[Level]\nstage = s.def\n[Section 1]\nlock = 1\nnext = 9\n";
    CHECK(!Beu_Run_Start("bad.def") && !Beu_Run_Active());
    CHECK(strstr(g_stub_log, "bad.def:5: error: next: a [Section 9] nao existe") && strstr(g_stub_log, "nao vai rodar"));

    /* a good level */
    g_stub_default_text = LEVEL;
    g_stub_log[0] = 0;
    CHECK(Beu_Run_Start("level.def") && Beu_Run_Active() && !strcmp(Beu_Run_StagePath(), "stages/street.def"));
    CHECK(strstr(g_stub_log, "3 secao(oes), 1 onda(s), 2 evento(s)"));

    /* section 1: free; the camera may use game x 0..500 (authored 0..1000 * 0.5) */
    g_game->screen_left = 0; g_game->screen_right = 320;
    Tick(1);
    ll = -1000; rl = 1000;
    Beu_Run_CameraLimits(&ll, &rl, 320);
    CHECK(NEAR(ll, 0) && NEAR(rl, 500));
    ll = 100; rl = 300;                                 /* the stage's own limits are never widened */
    Beu_Run_CameraLimits(&ll, &rl, 160);
    CHECK(NEAR(ll, 100) && NEAR(rl, 300));
    ll = 100; rl = 150;                                 /* narrower than the view: the view stays cam_w wide */
    Beu_Run_CameraLimits(&ll, &rl, 160);
    CHECK(NEAR(rl - ll, 160) && NEAR((ll + rl) / 2, 125));

    /* heroes: the left edge of the screen, and as far right as the camera can go */
    h->pos.x = -50;
    Beu_Run_ClampHero(h);
    CHECK(NEAR(h->pos.x, 10));
    h->pos.x = 9999;
    Beu_Run_ClampHero(h);
    CHECK(NEAR(h->pos.x, 500 - 10));
    e = mk(9, 2, 9999);
    Beu_Run_ClampHero(e);
    CHECK(e->pos.x == 9999);                            /* enemies are not limited here */
    e->active = 0;
    h->helper = 1; h->pos.x = 9999;
    Beu_Run_ClampHero(h);
    CHECK(h->pos.x == 9999);                            /* nor helpers */
    h->helper = 0;
    h->pos.x = 100;

    /* HUD: GO blinks while nothing blocks the way */
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Stubs_Drew("GO >>"));
    Tick(20);
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Stubs_Drew("GO >>"));                              /* off phase of the blink */

    /* the hero reaches x1 (authored 1000 = game 500): section 2 begins, the camera freezes where it stands */
    h->pos.x = 500;
    g_game->screen_left = 200; g_game->screen_right = 520;
    Tick(1);
    ll = -1000; rl = 2000;
    Beu_Run_CameraLimits(&ll, &rl, 320);                /* bound 500..900; the view is pinned at its left limit */
    CHECK(NEAR(ll, 500) && NEAR(rl, 820));
    g_game->screen_left = 700; g_game->screen_right = 1020;   /* even if the camera were pushed elsewhere... */
    ll = -1000; rl = 2000;
    Beu_Run_CameraLimits(&ll, &rl, 320);
    CHECK(NEAR(ll, 500) && NEAR(rl, 820));              /* ...the frozen view holds */
    h->pos.x = 9999;
    Beu_Run_ClampHero(h);
    CHECK(NEAR(h->pos.x, 1020 - 10));                   /* locked: the hero stays within the screen as it is */
    h->pos.x = 600;
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Stubs_Drew("GO >>"));                              /* locked: no arrow */

    /* the wave spawns, an enemy exists: the section cannot end; the event at SectionTime = 3 shows its message */
    e->active = 1; e->pos.x = 550;
    g_stub_log[0] = 0;
    Tick(5);
    CHECK(strstr(g_stub_log, "\"cinematic\" ainda nao e executado"));
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Stubs_Drew("Cuidado"));
    Tick(40);
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Stubs_Drew("Cuidado"));                            /* the message times out */
    CHECK(!Beu_Run_LevelDone());

    /* the enemy dies: section 3 (free), then the hero reaches its x1 and the level ends */
    e->alive = 0;
    Tick(1);
    ll = -1000; rl = 2000;
    Beu_Run_CameraLimits(&ll, &rl, 320);
    CHECK(NEAR(ll, 900) && NEAR(rl, 1300));            /* bound 1800..2600 authored */
    h->pos.x = 1300;
    Tick(1);
    CHECK(Beu_Run_LevelDone() && !Beu_Run_GameOver());
    g_stub_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Stubs_Drew("LEVEL CLEAR"));
    CHECK(Stubs_Drew("LIVES 0   SCORE 0"));                         /* the campaign line */

    /* the match's inert opponent (a main slot on team 2) is switched off; the level's result decides the round */
    {
        Player *d = mk(2, 2, 0);
        int ko[3];
        Tick(1);
        CHECK(!d->active);
        ko[0] = 0; ko[1] = -1; ko[2] = -1;
        CHECK(Beu_Run_Result() == BEU_RESULT_NONE);
        Beu_Run_RoundKo(ko);
        CHECK(Beu_Run_Result() == BEU_RESULT_WON && ko[2] == 1 && ko[1] == 0);
    }

    /* no pending level: the next match runs without one */
    Beu_Run_SetPending(NULL, NULL);
    Beu_Run_StartPending();
    CHECK(!Beu_Run_Active());
    Beu_Run_SetPending("level.def", NULL);
    Beu_Run_StartPending();
    CHECK(Beu_Run_Active() && !Beu_Run_LevelDone());

    /* local co-op: four heroes (main players 1, 3, 5, 7), drop-in, friendly fire */
    {
        static int pad2[16];
        Player *p3, *p5, *p7;
        int ff_before;
        g_game->player_slots = 20;
        p3 = mk(3, 1, 100); p5 = mk(5, 1, 100); p7 = mk(7, 1, 100);
        h->facing = 1;
        h->pos.z = 7;
        g_stub_pads[2] = pad2;
        g_stub_pads[3] = NULL;                          /* no fourth gamepad */
        Beu_Run_Stop();
        Beu_Run_SetCoop(4, 1, 1);
        Beu_Run_SetPending("level.def", NULL);
        Beu_Run_StartPending();
        CHECK(Beu_Run_Active());
        Tick(1);
        CHECK(h->input_keys == g_game->input_keys[0] && p3->input_keys == g_game->input_keys[1] && p5->input_keys == pad2);
        CHECK(h->active && !p3->active && !p5->active && !p7->active);      /* drop-in: only the first hero is there */
        g_stub_drawn_n = 0;
        Beu_Run_DrawHud();
        CHECK(Stubs_Drew("P2 PRESS A") && Stubs_Drew("P4 PRESS A"));
        g_stub_held_keys = g_game->input_keys[1];
        g_stub_held_mask = 1u << KEY_A;
        Tick(1);
        CHECK(p3->active && p3->pos.z == 7 && p3->pos.x == h->pos.x - 12 && p3->facing == 1);
        Tick(3);                                        /* still held: nothing more happens */
        CHECK(p3->active && !p5->active);
        g_stub_held_keys = pad2;
        Tick(1);
        CHECK(p5->active);
        g_stub_held_keys = NULL;
        g_stub_held_mask = 1u << KEY_A;
        Tick(2);
        CHECK(!p7->active);                             /* its pad is not there: it never joins */
        g_stub_drawn_n = 0;
        Beu_Run_DrawHud();
        CHECK(!Stubs_Drew("P2 PRESS A") && Stubs_Drew("P4 PRESS A"));

        /* friendly fire: only between heroes, and only when the pack allows it */
        CHECK(Beu_Run_FriendlyFire(h, p3) && !Beu_Run_FriendlyFire(h, h));
        e = mk(9, 2, 200);
        CHECK(!Beu_Run_FriendlyFire(h, e));
        Beu_Run_SetCoop(4, 1, 0);
        ff_before = Beu_Run_FriendlyFire(h, p3);
        CHECK(!ff_before);
        Beu_Run_SetCoop(1, 0, 0);
        g_game->player_slots = 0;
    }

    Beu_SetActive(0);
    CHECK(!Beu_Run_Active());

    printf("beu_run: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
