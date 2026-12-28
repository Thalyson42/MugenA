/*
 * Host tests of src/beu/beu_engine.c (compiled unchanged) over Player / GameVars objects built in memory: the belt loaded from
 * a stage file, z clamping, ground friction on z, attack depth, push depth, projectile depth, draw order, start depth, and
 * that every one of them is a no-op while the beat 'em up mode is off.
 */
#include "mugen.h"
#include "beu/beu.h"
#include "beu/beu_engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameVars *g_game;
double g_gameCoord[4] = { 320.0, 240.0, 1.0, 1.0 };

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-6)

/* a stage file in memory */
static const char *s_text;
static size_t s_pos;
void Log_Printf(const char *fmt, ...) { (void)fmt; }
Stream *Stream_OpenFile(const char *path, const char *mode) { (void)path; (void)mode; s_pos = 0; return (Stream *)&s_text; }
int Stream_Seek(Stream *s, long off, int origin) { (void)s; s_pos = origin == SEEK_END ? strlen(s_text) : (size_t)off; return 0; }
long Stream_Tell(Stream *s) { (void)s; return (long)s_pos; }
size_t Stream_Read(void *buf, size_t size, size_t count, Stream *s)
{
    size_t n = size * count, left = strlen(s_text) - s_pos;
    (void)s;
    if (n > left) n = left;
    memcpy(buf, s_text + s_pos, n);
    s_pos += n;
    return n;
}
int Stream_Close(Stream *s) { (void)s; return 0; }

static CharData cd;

static Player *mk(int idx, int side, double x, double z)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    cd.localcoord[0] = 320;
    cd.localcoord[1] = 240;
    p->data = &cd;
    p->index = idx;
    p->team_side = side;
    p->active = 1;
    p->pos.x = x;
    p->pos.z = z;
    p->consts.attack_z_width[0] = 6;
    p->consts.attack_z_width[1] = 2;
    g_game->players[idx] = p;
    return p;
}

static const char *STREET =
    "[StageInfo]\nlocalcoord = 640,480\n"
    "[BeatEmUp]\nzmin = -60\nzmax = 40\nzscale = 0.5\nscale.far = 0.8\nscale.near = 1.2\nbodydepth = 10\n"
    "[Walk 1]\nx0 = 0\nx1 = 1000\nzmin = -60\nzmax = 40\n"
    "[Walk 2]\nx0 = 400\nx1 = 600\nzmin = -10\nzmax = 10\n";

int main(void)
{
    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g_game->stage.unit = 640.0;                       /* stage units are twice the game's 320 */
    strcpy(g_game->stage.path, "stages/street.def");
    s_text = STREET;

    /* mode off: the stage's group is ignored and every hook is neutral */
    Beu_SetActive(0);
    Beu_LoadStageDepth(&g_game->stage);
    CHECK(!Beu_Depth()->declared);
    Player *a = mk(1, 1, 100, 30), *b = mk(2, 2, 100, -50);
    Beu_ClampZ(a);
    CHECK(a->pos.z == 30);
    CHECK(Beu_HitZOk(a, b) && Beu_PushZOk(a, b) && Beu_ProjZOk(a, 0, b) && Beu_ProjProjZOk(0, 999));
    CHECK(Beu_ScreenYOf(a) == 0.0 && Beu_ScaleOf(a) == 1.0);

    /* mode on: the belt is read and converted (stage units -> game units, x0.5) */
    Beu_SetActive(1);
    Beu_LoadStageDepth(&g_game->stage);
    const BeuDepthCfg *c = Beu_Depth();
    CHECK(c->declared && NEAR(c->zmin, -30) && NEAR(c->zmax, 20) && NEAR(c->zscale, 0.5) && NEAR(c->body_depth, 5));
    CHECK(c->walk_count == 2);

    a->pos.x = 100; a->pos.z = 30;
    Beu_ClampZ(a);
    CHECK(NEAR(a->pos.z, 20));
    a->pos.z = -99; Beu_ClampZ(a);
    CHECK(NEAR(a->pos.z, -30));
    a->pos.x = 250; a->pos.z = 15; Beu_ClampZ(a);          /* x = 250 is stage x 500: the narrow passage (-10..10 stage = -5..5) */
    CHECK(NEAR(a->pos.z, 5));

    /* screen shift and perspective */
    a->pos.z = 20;
    CHECK(NEAR(Beu_ScreenYOf(a), 10.0) && NEAR(Beu_ScaleOf(a), 1.2));
    a->pos.z = -30;
    CHECK(NEAR(Beu_ScreenYOf(a), -15.0) && NEAR(Beu_ScaleOf(a), 0.8));

    /* ground friction also stops depth movement (physics S), but not in the air */
    a->consts.stand_friction = 0.85;
    a->consts.crouch_friction = 0.82;
    a->physics = 1; a->vel.z = 2.0;
    Beu_FrictionZ(a);
    CHECK(NEAR(a->vel.z, 1.7));
    a->vel.z = 0.5;                                          /* below the engine's stop limit */
    Beu_FrictionZ(a);
    CHECK(a->vel.z == 0.0);
    a->physics = 2; a->vel.z = 2.0;
    Beu_FrictionZ(a);
    CHECK(NEAR(a->vel.z, 1.64));
    a->physics = 3; a->vel.z = 2.0;
    Beu_FrictionZ(a);
    CHECK(a->vel.z == 2.0);

    /* attack depth: [z - back, z + front] = [8, 16] for an attacker at 10 (front 6, back 2) */
    a->pos.z = 10;
    b->pos.z = 16; CHECK(Beu_HitZOk(a, b));
    b->pos.z = 8;  CHECK(Beu_HitZOk(a, b));
    b->pos.z = 16.5; CHECK(!Beu_HitZOk(a, b));
    b->pos.z = 7.5;  CHECK(!Beu_HitZOk(a, b));
    CHECK(Beu_ProjZOk(a, 10, b) == Beu_HitZOk(a, b));
    b->pos.z = 14;   CHECK(Beu_ProjZOk(a, 10, b) && !Beu_ProjZOk(a, -20, b));
    /* a character whose localcoord is 640 has its widths halved in game units */
    {
        static CharData big;
        big.localcoord[0] = 640; big.localcoord[1] = 480;
        a->data = &big;
        b->pos.z = 14; CHECK(NEAR(10 + 6 * 0.5, 13) && !Beu_HitZOk(a, b));
        a->data = &cd;
    }

    /* push depth: body half depth 5 each, so lanes up to 10 apart push */
    a->pos.z = 0; b->pos.z = 10;  CHECK(Beu_PushZOk(a, b));
    b->pos.z = 10.5;              CHECK(!Beu_PushZOk(a, b));
    CHECK(Beu_ProjProjZOk(0, 10) && !Beu_ProjProjZOk(0, 11));

    /* a grab (throw attribute) needs the bodies in the same lane as well: half depth 5 each, so up to 10 apart */
    a->pos.z = 10;
    b->pos.z = 14; CHECK(Beu_ThrowZOk(a, b));              /* in the attack range (8..16) and the lanes overlap */
    b->pos.z = 16; CHECK(Beu_ThrowZOk(a, b));
    b->pos.z = 20.5; CHECK(!Beu_HitZOk(a, b) && !Beu_ThrowZOk(a, b));
    {
        Player *w = mk(3, 1, 100, 0);
        w->data = &cd;
        w->pos.z = 0;
        b->pos.z = 11;                                     /* the target is 11 lanes away: out of the bodies' reach */
        CHECK(!Beu_PushZOk(w, b) && !Beu_ThrowZOk(w, b));
    }
    Beu_SetActive(0);
    CHECK(Beu_ThrowZOk(a, b));                             /* the mode off: nothing is checked */
    Beu_SetActive(1);

    /* draw order, far to near; ties by index */
    Player *p3 = mk(3, 1, 0, 5), *p4 = mk(4, 2, 0, -5);
    a->pos.z = 5; b->pos.z = 20;
    g_game->players_first = 1; g_game->players_last = 4;
    int idx[8];
    int n = Beu_DrawOrder(idx, 8);
    CHECK(n == 4 && idx[0] == 4 && idx[1] == 1 && idx[2] == 3 && idx[3] == 2);
    CHECK(Beu_DrawOrder(idx, 2) == 2);                      /* never past the caller's room */
    (void)p3; (void)p4;

    /* start depth from the native [PlayerInfo] p<n>startz, in stage units, clamped to the belt */
    g_game->stage.startz[0] = 10;    /* 5 game units */
    g_game->stage.startz[1] = -400;  /* beyond the belt */
    a->pos.x = 100; b->pos.x = 100;
    Beu_PlaceStartZ();
    CHECK(NEAR(a->pos.z, 5) && NEAR(b->pos.z, -30));
    Beu_SetActive(0);
    a->pos.z = 77; Beu_PlaceStartZ();
    CHECK(a->pos.z == 77);

    /* a stage without the group: a single plane */
    Beu_SetActive(1);
    s_text = "[StageInfo]\nlocalcoord = 640,480\n";
    Beu_LoadStageDepth(&g_game->stage);
    CHECK(!Beu_Depth()->declared);
    a->pos.z = 50; Beu_ClampZ(a);
    CHECK(a->pos.z == 0.0);
    Beu_SetActive(0);

    printf("beu_engine: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
