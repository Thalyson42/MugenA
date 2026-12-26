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

GameVars *g_game;
double g_gameCoord[4] = { 320.0, 240.0, 1.0, 1.0 };
int g_targetWidth = 320, g_targetHeight = 240;

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) (fabs((double)(a) - (b)) < 1e-4)

static const char *s_text;
static size_t s_pos;
static char s_log[4096];
void Log_Printf(const char *fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (strlen(s_log) + strlen(line) < sizeof s_log) strcat(s_log, line);
}
Stream *Stream_OpenFile(const char *path, const char *mode) { (void)mode; if (!strcmp(path, "missing.def")) return NULL; s_pos = 0; return (Stream *)&s_text; }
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

static char s_drawn[8][64];
static int s_drawn_n;
void Font_DrawText(const char *text, Font *font, int x, int y, int align, int bank, int r, int g, int b)
{
    (void)font; (void)x; (void)y; (void)align; (void)bank; (void)r; (void)g; (void)b;
    if (s_drawn_n < 8) snprintf(s_drawn[s_drawn_n++], sizeof s_drawn[0], "%s", text);
}
static int Drew(const char *t) { for (int i = 0; i < s_drawn_n; ++i) if (!strcmp(s_drawn[i], t)) return 1; return 0; }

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
    "[Wave 2.1]\nspawn = thug, 2, 0\n"
    "[Event hello]\nwhen = Section = 2 && SectionTime = 3\ndo = message, 30, Cuidado\ndo = cinematic, c.def\n"
    "[Section 3]\nlock = 0\nbound = 1800, 2600\nnext = 0\n";

static void Tick(int n) { while (n-- > 0) Beu_Run_Tick(); }

int main(void)
{
    float ll, rl;
    Player *h, *e;
    static Font fm, fs;

    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g_game->stage.unit = 640.0;
    g_game->players_first = 1;
    g_game->players_last = 4;
    g_game->font_medium = &fm;
    g_game->font_small = &fs;
    h = mk(1, 1, 100);
    s_text = LEVEL;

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
    CHECK(s_drawn_n == 0);
    h->pos.x = 100;

    /* a missing file and a file with errors do not run, and the log says where */
    Beu_SetActive(1);
    CHECK(!Beu_Run_Start("missing.def") && strstr(s_log, "nao foi possivel abrir"));
    s_log[0] = 0;
    s_text = "[Level]\nstage = s.def\n[Section 1]\nlock = 1\nnext = 9\n";
    CHECK(!Beu_Run_Start("bad.def") && !Beu_Run_Active());
    CHECK(strstr(s_log, "bad.def:5: error: next: a [Section 9] nao existe") && strstr(s_log, "nao vai rodar"));

    /* a good level */
    s_text = LEVEL;
    s_log[0] = 0;
    CHECK(Beu_Run_Start("level.def") && Beu_Run_Active() && !strcmp(Beu_Run_StagePath(), "stages/street.def"));
    CHECK(strstr(s_log, "3 secao(oes), 1 onda(s), 1 evento(s)"));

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
    e = mk(2, 2, 9999);
    Beu_Run_ClampHero(e);
    CHECK(e->pos.x == 9999);                            /* enemies are not limited here */
    e->active = 0;
    h->helper = 1; h->pos.x = 9999;
    Beu_Run_ClampHero(h);
    CHECK(h->pos.x == 9999);                            /* nor helpers */
    h->helper = 0;
    h->pos.x = 100;

    /* HUD: GO blinks while nothing blocks the way */
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Drew("GO >>"));
    Tick(20);
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Drew("GO >>"));                              /* off phase of the blink */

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
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Drew("GO >>"));                              /* locked: no arrow */

    /* the wave spawns, an enemy exists: the section cannot end; the event at SectionTime = 3 shows its message */
    e->active = 1; e->pos.x = 550;
    s_log[0] = 0;
    Tick(5);
    CHECK(strstr(s_log, "\"spawn\" ainda nao e executado"));   /* enemies come in stage 3: the request is logged */
    CHECK(strstr(s_log, "\"cinematic\" ainda nao e executado"));
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Drew("Cuidado"));
    Tick(40);
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(!Drew("Cuidado"));                            /* the message times out */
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
    s_drawn_n = 0;
    Beu_Run_DrawHud();
    CHECK(Drew("LEVEL CLEAR"));

    /* no pending level: the next match runs without one */
    Beu_Run_SetPending("");
    Beu_Run_StartPending();
    CHECK(!Beu_Run_Active());
    Beu_Run_SetPending("level.def");
    Beu_Run_StartPending();
    CHECK(Beu_Run_Active() && !Beu_Run_LevelDone());
    Beu_SetActive(0);
    CHECK(!Beu_Run_Active());

    printf("beu_run: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
