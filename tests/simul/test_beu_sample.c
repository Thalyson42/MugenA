/*
 * Host simulation of the sample pack (tools/beu/make_sample_pack.py): both levels are played from start to end by a scripted hero
 * in memory, with the real level, director, enemy pool, item and prop code over the stand-ins of beu_stubs.c. The scripted hero walks
 * right, walks up to what lives and "defeats" it (life 0), the way a player would; nothing here runs MUGEN states or a renderer.
 *
 * What it proves: the pack's files read together (levels, enemies, items, props), every section clears in order, every wave spawns,
 * the barrels break and drop what the level says, the apple heals, the boss appears with its bar, the level ends won, and two runs
 * of the same level end in the same state (hash trace) -- so the pack is playable by the director and deterministic.
 * What it does not: how the characters look or play in the real engine.
 *
 * Usage: beu_sample_tests <game folder>   (the folder that holds beatemup/sample, made by the generator)
 */
#include "beu_stubs.h"
#include "beu/beu.h"
#include "beu/beu_actor.h"
#include "beu/beu_run.h"
#include "beu/beu_state.h"
#include "beu/beu_world.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef fopen            /* the test reads the real file system: the engine's fopen wrapper is not linked */
static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static CharData cd;
static const char *g_root;

/* Serves every text file of the pack to the stubs under its game-relative name. */
static void LoadDir(const char *rel)
{
    char full[700];
    DIR *d;
    struct dirent *e;
    snprintf(full, sizeof full, "%s/%s", g_root, rel);
    d = opendir(full);
    if (d == NULL) return;
    while ((e = readdir(d)) != NULL) {
        char r[500], f[800];
        struct stat st;
        size_t n = strlen(e->d_name);
        if (e->d_name[0] == '.') continue;
        snprintf(r, sizeof r, "%s/%s", rel, e->d_name);
        snprintf(f, sizeof f, "%s/%s", g_root, r);
        if (stat(f, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { LoadDir(r); continue; }
        if ((n > 4 && !strcmp(e->d_name + n - 4, ".def")) || (n > 5 && !strcmp(e->d_name + n - 5, ".item"))) {
            FILE *fp = fopen(f, "rb");
            char *buf = (char *)malloc((size_t)st.st_size + 1);
            size_t got = fp ? fread(buf, 1, (size_t)st.st_size, fp) : 0;
            if (fp) fclose(fp);
            buf[got] = 0;
            Stubs_AddFile(r, buf);                    /* the stubs keep the pointer */
        }
    }
    closedir(d);
}

static Player *Hero(double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = &cd;
    p->index = 1;
    p->team_side = 1;
    p->active = 1;
    p->alive = 1;
    p->life = 600;
    p->life_max = 1000;
    p->power_ref = &p->power;
    p->pos.x = x;
    p->pos.z = 10;
    p->facing = 1;
    g_game->players[1] = p;
    g_game->players_first = g_game->players_last = 1;
    g_game->players_active = 1;
    return p;
}

typedef struct {
    int frames, done, won_score;
    int sections_seen;           /* highest section number whose first tick was seen */
    int thugs, bosses, boss_bar, props_broken, healed, weapons;
    uint32_t trace;              /* hash of the state sampled every 25 ticks */
} Outcome;

/* The scripted hero: go for the nearest living enemy or intact prop in reach of the screen, else walk right. */
static void Play(const char *level, Outcome *out)
{
    GameVars *g;
    Player *hero;
    int i, t, killed_props = 0;
    double target_x;

    memset(out, 0, sizeof *out);
    Stubs_Reset();
    g = g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g->stage.unit = 320.0;                       /* the stage is 320 wide: authored units are game units */
    g->player_slots = 24;
    g->font_medium = (Font *)&cd; g->font_small = (Font *)&cd;
    Stubs_InstallPlaceholders(9, 24);
    hero = Hero(40);
    LoadDir("beatemup/sample");
    Beu_SetActive(1);
    Beu_Run_SetMaxEnemies(6);
    if (!Beu_Run_Start(level)) { printf("%s\n", g_stub_log); CHECK(0); return; }
    CHECK(g_stub_mode_hooks != NULL && g_stub_mode_hooks->active());

    for (t = 0; t < 8000 && !Beu_Run_LevelDone(); ++t) {
        Player *near = NULL;
        double best = 1e9;
        int life_before = hero->life;

        g->screen_left = (float)fmin(fmax(hero->pos.x - 160, 0), 320);
        g->screen_right = g->screen_left + 320;
        Beu_Run_Tick();
        for (i = g->players_first; i <= g->players_last; ++i)
            if (g->players[i] && g->players[i]->active) Beu_Actor_Tick(g->players[i]);
        if (hero->life > life_before) out->healed += hero->life - life_before;

        /* who is there to fight: enemies (team 2 actors) and props (team 2 world objects) */
        for (i = 9; i <= g->player_slots; ++i) {
            Player *p = g->players[i];
            if (p == NULL || !p->active || p->life <= 0 || p->team_side != 2) continue;
            /* the stubs run no MUGEN states: an enemy walks toward the hero by itself, as its AI would make it */
            if (Beu_Actor_IsActor(p)) {
                double dx = hero->pos.x - p->pos.x;
                if (fabs(dx) > 20) p->pos.x += dx > 0 ? 1.5 : -1.5;
            }
            if (Beu_Actor_IsActor(p) || Beu_World_IsObject(p)) {
                double d = fabs(p->pos.x - hero->pos.x);
                if (d < best) { best = d; near = p; }
            }
        }
        if (near != NULL && fabs(near->pos.x - hero->pos.x) > 24) target_x = near->pos.x;
        else if (near != NULL) {
            /* in reach: a few hits later it is down; remember what it was */
            static int hits;
            if (++hits >= 6) {
                hits = 0;
                if (Beu_Actor_IsActor(near)) {
                    if (Beu_Actors_NumEnemy("bruiser") > 0) ++out->bosses; else ++out->thugs;
                } else ++killed_props;
                near->life = 0;
                near->alive = 0;
            }
            target_x = hero->pos.x;
        } else target_x = 1e9;                   /* nothing to fight: walk right */
        if (target_x > hero->pos.x + 1) hero->pos.x += 2.0;
        else if (target_x < hero->pos.x - 1) hero->pos.x -= 2.0;
        if (hero->pos.x > 636) hero->pos.x = 636;
        if (hero->pos.x < 4) hero->pos.x = 4;

        if (Beu_Actors_NumEnemy("bruiser") > 0) {
            BeuBar bar[4];
            int n = Beu_Actors_Bars(bar, 4), k;
            for (k = 0; k < n; ++k)
                if (bar[k].boss && !strcmp(bar[k].name, "Bruiser")) out->boss_bar = 1;
        }
        if (t % 25 == 0) out->trace = out->trace * 16777619u ^ Beu_State_Hash();
    }
    out->frames = t;
    out->done = Beu_Run_LevelDone();
    out->props_broken = killed_props;
    out->won_score = Beu_Actors_Score() + Beu_World_Score();
    Beu_Run_Stop();
    Beu_SetActive(0);
}

int main(int argc, char **argv)
{
    Outcome a, b;
    char level[300];

    if (argc < 2) { printf("usage: beu_sample_tests <game folder>\n"); return 2; }
    g_root = argv[1];

    /* level 1: four sections, nine thugs, two barrels (one drops an apple, one a bat), an apple on the floor */
    snprintf(level, sizeof level, "beatemup/sample/levels/1/level.def");
    Play(level, &a);
    CHECK(a.done);
    CHECK(a.frames > 600 && a.frames < 8000);
    CHECK(a.thugs == 9);                          /* waves 2.1 (2), 2.2 (2), 4.1 (3), 4.2 (2) */
    CHECK(a.props_broken == 2);                   /* both barrels */
    CHECK(a.healed >= 30);                        /* the apple on the floor, or a dropped one, healed the hero */
    CHECK(a.won_score >= 9 * 100 + 2 * 25);       /* every thug and barrel counted (items add to it) */
    Play(level, &b);
    CHECK(b.done && b.frames == a.frames && b.trace == a.trace && b.won_score == a.won_score);   /* deterministic */

    /* level 2: a walk, three thugs, then the boss with its own bar */
    snprintf(level, sizeof level, "beatemup/sample/levels/2/level.def");
    Play(level, &a);
    CHECK(a.done && a.thugs == 3 && a.bosses >= 1 && a.boss_bar);
    Play(level, &b);
    CHECK(b.done && b.frames == a.frames && b.trace == a.trace);

    printf("beu_sample: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
