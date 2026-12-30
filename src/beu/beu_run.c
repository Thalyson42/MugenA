#include "mugen.h"
#include "beu.h"
#include "beu_run.h"
#include "beu_director.h"
#include "beu_actor.h"
#include "beu_world.h"
#include "beu_io.h"
#include "beu_state.h"
#include <string.h>
#include "online.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include "pad_menu.h"
#endif

#define RUN_MAX_LOGGED 8

static BeuLevel *s_lv;
static BeuDirector s_dir;
static BeuDirOut s_out;
static double s_factor = 1.0;           /* game units per authored unit */
static int s_frozen;
static float s_frozen_l, s_frozen_r;
static char s_message[BEU_PATH];
static int s_message_left;
static int s_logged;
static unsigned s_tick;
static int s_result;                    /* BEU_RESULT_*: how the level ended; kept after Beu_Run_Stop until the next start */
static int s_snap_score, s_snap_lives;  /* what the attempt earned, kept for the flow after the level is freed */
static int s_hud_lives, s_hud_score;    /* the campaign's lives and points before this level (HUD) */
static int s_max_enemies = 6;           /* living enemies at once; the pack rule "maxenemies" (etapa 5) sets it */

/* ---- local co-op (etapa 7) ---- */

#define COOP_MAX 4
static int s_players = 1;               /* heroes of this match (1..4): main players 1, 3, 5, 7 */
static int s_dropin;                    /* the heroes after the first wait for their button */
static int s_friendly;                  /* heroes hit each other */
static int s_coop_ready;                /* the first tick has assigned the inputs */
static unsigned char s_wait[COOP_MAX];  /* hero k is waiting for its player to join */
static unsigned char s_prev_a[COOP_MAX];/* its join button was down at the previous tick */
static const int *s_keys[COOP_MAX];     /* the input row of each hero */

void Beu_Run_SetCoop(int players, int dropin, int friendlyfire)
{
    s_players = players < 1 ? 1 : players > COOP_MAX ? COOP_MAX : players;
    s_dropin = dropin != 0;
    s_friendly = friendlyfire != 0;
}

int Beu_Run_FriendlyFire(const Player *att, const Player *tgt)
{
    if (!s_friendly || !Beu_Run_Active() || att == tgt) return 0;
    return att->helper == 0 && tgt->helper == 0 && att->team_side == 1 && tgt->team_side == 1 &&
           att->index >= 1 && att->index <= 8 && tgt->index >= 1 && tgt->index <= 8;
}

/* The input row of hero k: the first two use the two rows of the engine, the others the gamepads (none: NULL). */
static const int *KeysOfHero(int k)
{
    GameVars *g = g_game;
    if (k < 2) return g->input_keys[k];
#ifdef MUGEN_PLATFORM_ANDROID
    return AndroidPad_ExtraKeys(k);
#else
    return g->input_keys[k & 1];
#endif
}

static Player *HeroOf(int k)
{
    GameVars *g = g_game;
    int idx = 1 + 2 * k;
    Player *p = idx <= g->player_slots ? g->players[idx] : NULL;
    return p != NULL && p->helper == 0 && p->team_side == 1 ? p : NULL;
}

void Beu_Run_Visit(BeuIO *io)
{
    int i;
    BeuIO_Layout(io, s_lv != NULL ? s_lv->section_count : 0);
    BeuIO_Layout(io, s_players);
    BeuIO_Director(io, &s_dir);
    BeuIO_DirOut(io, &s_out);
    BeuIO_Int(io, &s_frozen);
    BeuIO_Float(io, &s_frozen_l);
    BeuIO_Float(io, &s_frozen_r);
    if (io->mode == BEU_IO_LOAD) {
        BeuIO_Bytes(io, s_message, sizeof(s_message));
        if (io->ok && io->apply) s_message[sizeof(s_message) - 1] = 0;
    } else {
        /* Only the text up to its end counts: what an older, longer message left behind is not state. */
        char text[sizeof(s_message)];
        size_t n = strnlen(s_message, sizeof(s_message) - 1);
        memset(text, 0, sizeof(text));
        memcpy(text, s_message, n);
        BeuIO_Bytes(io, text, sizeof(text));
    }
    BeuIO_Int(io, &s_message_left);
    BeuIO_Uint(io, &s_tick);
    BeuIO_IntR(io, &s_result, BEU_RESULT_NONE, BEU_RESULT_LOST);
    BeuIO_Int(io, &s_snap_score);
    BeuIO_Int(io, &s_snap_lives);
    BeuIO_IntR(io, &s_coop_ready, 0, 1);
    for (i = 0; i < COOP_MAX; ++i) { BeuIO_Byte(io, &s_wait[i]); BeuIO_Byte(io, &s_prev_a[i]); }
}

/* First tick: every hero gets its input row; with drop-in the heroes after the first wait to be joined. */
static void CoopStart(void)
{
    int k;
    /* Online, the session decides who drives which hero and everyone starts in: a local button press (drop-in) is not
     * something both devices see, so it cannot be part of the simulation. */
    if (Online_Active()) {
        for (k = 0; k < COOP_MAX; ++k) { s_wait[k] = 0; s_prev_a[k] = 0; s_keys[k] = NULL; }
        s_coop_ready = 1;
        return;
    }
    for (k = 0; k < COOP_MAX; ++k) {
        Player *p = k < s_players ? HeroOf(k) : NULL;
        s_wait[k] = 0;
        s_prev_a[k] = 0;
        s_keys[k] = NULL;
        if (p == NULL) continue;
        s_keys[k] = KeysOfHero(k);
        if (s_keys[k] != NULL) { p->input_keys = s_keys[k]; p->ai = 0; }
        if (k > 0 && (s_dropin || s_keys[k] == NULL)) {
            s_wait[k] = 1;
            if (p->active) Players_SetActive(p->index, 0);
        }
    }
    s_coop_ready = 1;
}

/* A waiting hero comes in beside the first one still standing, at full life, when its player presses A. */
static void CoopJoin(Player *p, int k)
{
    GameVars *g = g_game;
    Player *lead = NULL;
    int i;
    for (i = 0; i < COOP_MAX && lead == NULL; ++i) {
        Player *h = HeroOf(i);
        if (h != NULL && h->active && h->alive && !s_wait[i]) lead = h;
    }
    Player_Reset(p);
    p->team_side = 1;
    p->ai = 0;
    p->input_keys = s_keys[k];
    Input_Clear(&p->input);
    p->pos.x = lead != NULL ? lead->pos.x - 12.0 * lead->facing : g->screen_left + g_gameCoord[0] / 320.0 * 40.0;
    p->pos.y = 0;
    p->pos.z = lead != NULL ? lead->pos.z : 0;
    p->facing = lead != NULL ? lead->facing : 1;
    Players_SetActive(p->index, 1);
    s_wait[k] = 0;
}

static void CoopTick(void)
{
    int k;
    if (!s_coop_ready) CoopStart();
    for (k = 1; k < s_players; ++k) {
        Player *p = HeroOf(k);
        int down;
        if (!s_wait[k] || p == NULL || s_keys[k] == NULL) continue;
        down = (Input_HeldMask(s_keys[k]) & (1u << KEY_A)) != 0;
        if (down && !s_prev_a[k]) CoopJoin(p, k);
        s_prev_a[k] = (unsigned char)down;
    }
}

void Beu_Run_SetCampaign(int lives, int score_before)
{
    s_hud_lives = lives;
    s_hud_score = score_before;
}

int Beu_Run_Result(void) { return s_result; }
int Beu_Run_AttemptScore(void) { return s_snap_score; }
int Beu_Run_AttemptLives(void) { return s_snap_lives; }

void Beu_Run_SetMaxEnemies(int n)
{
    s_max_enemies = n < 1 ? 1 : (n > 16 ? 16 : n);
}

/* "beatemup/<pack>/levels/1/level.def" -> "beatemup/<pack>"; without a "/levels/" part, the folder of the file. */
static void PackDirOf(const char *path, char *out, size_t n)
{
    const char *p = NULL, *q = path;
    while ((q = strstr(q, "/levels/")) != NULL) { p = q; q += 1; }
    if (p == NULL) p = strrchr(path, '/');
    if (p == NULL) { snprintf(out, n, "."); return; }
    snprintf(out, n, "%.*s", (int)(p - path), path);
}

int Beu_Run_Active(void)
{
    return s_lv != NULL && Beu_IsActive();
}

void Beu_Run_Stop(void)
{
    Beu_World_Free();                   /* before the level goes, and before the enemies: the world sits below them */
    Beu_Actors_Free();                  /* the actors point into the level */
    free(s_lv);
    s_lv = NULL;
    memset(&s_dir, 0, sizeof s_dir);
    memset(&s_out, 0, sizeof s_out);
    s_frozen = 0;
    s_message[0] = 0;
    s_message_left = 0;
}

static void LogDiag(const BeuDiag *d)
{
    int i;
    for (i = 0; i < d->count; ++i) {
        char line[BEU_DIAG_FILE + BEU_DIAG_TEXT + 32];
        BeuDiag_Format(&d->item[i], line, sizeof line);
        Log_Printf("BeatEmUp: %s\n", line);
    }
    if (d->dropped > 0) Log_Printf("BeatEmUp: ... mais %d aviso(s) omitido(s)\n", d->dropped);
}

static int StartLevel(const char *path, const char *pack)
{
    Stream *s;
    long size;
    char *text;
    BeuDiag *diag;
    BeuLevel *lv;
    int ok;
    GameVars *g = g_game;

    Beu_Run_Stop();
    Beu_State_Register();
    if (!Beu_IsActive() || path == NULL || path[0] == '\0' || g == NULL || g->stage.unit == 0.0) return 0;
    s = Stream_OpenFile(path, "rb");
    if (s == NULL) {
        Log_Printf("BeatEmUp: %s: error: nao foi possivel abrir o arquivo da fase\n", path);
        return 0;
    }
    Stream_Seek(s, 0, SEEK_END);
    size = Stream_Tell(s);
    Stream_Seek(s, 0, SEEK_SET);
    if (size <= 0 || size > 1024L * 1024) {
        Stream_Close(s);
        Log_Printf("BeatEmUp: %s: error: arquivo vazio ou grande demais\n", path);
        return 0;
    }
    text = (char *)malloc((size_t)size + 1);
    diag = (BeuDiag *)calloc(1, sizeof *diag);
    lv = (BeuLevel *)calloc(1, sizeof *lv);
    if (text == NULL || diag == NULL || lv == NULL) {
        free(text); free(diag); free(lv);
        Stream_Close(s);
        return 0;
    }
    size = (long)Stream_Read(text, 1, (size_t)size, s);
    Stream_Close(s);
    ok = Beu_Level_Parse(lv, text, (size_t)size, path, diag);
    LogDiag(diag);
    free(text);
    free(diag);
    if (!ok) {
        Log_Printf("BeatEmUp: %s: a fase tem erros e nao vai rodar\n", path);
        free(lv);
        return 0;
    }
    s_lv = lv;
    s_factor = g_gameCoord[0] / g->stage.unit;
    if (s_factor <= 0.0) s_factor = 1.0;
    BeuDirector_Init(&s_dir, s_lv);
    {
        char pack_dir[BEU_PATH];
        if (pack == NULL) {
            PackDirOf(path, pack_dir, sizeof pack_dir);
            pack = pack_dir;
        }
        if (!Beu_Actors_Build(s_lv, pack, s_max_enemies)) {
            Log_Printf("BeatEmUp: %s: os inimigos da fase nao puderam ser preparados; a fase nao vai rodar\n", path);
            Beu_Run_Stop();
            return 0;
        }
        if (!Beu_World_Build(s_lv, pack)) {
            Log_Printf("BeatEmUp: %s: os itens e props da fase nao puderam ser preparados; a fase nao vai rodar\n", path);
            Beu_Run_Stop();
            return 0;
        }
    }
    memset(&s_out, 0, sizeof s_out);
    s_frozen = 0;
    s_logged = 0;
    s_tick = 0;
    s_result = BEU_RESULT_NONE;
    s_snap_score = s_snap_lives = 0;
    s_coop_ready = 0;
    Log_Printf("BeatEmUp: fase \"%s\" iniciada: %d secao(oes), %d onda(s), %d evento(s)\n", lv->name, lv->section_count, lv->wave_count, lv->event_count);
    return 1;
}

int Beu_Run_Start(const char *path)
{
    return StartLevel(path, NULL);
}

static char s_pending[BEU_PATH];
static char s_pending_pack[BEU_PATH];

void Beu_Run_SetPending(const char *path, const char *pack)
{
    snprintf(s_pending, sizeof s_pending, "%s", path ? path : "");
    snprintf(s_pending_pack, sizeof s_pending_pack, "%s", pack ? pack : "");
}

void Beu_Run_StartPending(void)
{
    if (Beu_IsActive() && s_pending[0]) {
        StartLevel(s_pending, s_pending_pack[0] ? s_pending_pack : NULL);
    } else {
        Beu_Run_Stop();
    }
}

int Beu_Run_LevelDone(void) { return Beu_Run_Active() && s_dir.done; }
int Beu_Run_GameOver(void) { return Beu_Run_Active() && s_dir.game_over; }
const char *Beu_Run_StagePath(void) { return s_lv ? s_lv->stage : ""; }

static int ToAuthored(double v)
{
    double r = v / s_factor;
    if (r > 1e9) r = 1e9;
    if (r < -1e9) r = -1e9;
    return (int)floor(r + 0.5);
}

static void LogOnce(const char *what, int line)
{
    if (s_logged >= RUN_MAX_LOGGED) return;
    ++s_logged;
    Log_Printf("BeatEmUp: %s:%d: \"%s\" ainda nao e executado (etapas seguintes)\n", s_lv->file, line, what);
}

static int NamedEnemies(void *user, const char *name)
{
    (void)user;
    return Beu_Actors_NumEnemy(name);
}

void Beu_Run_Tick(void)
{
    GameVars *g = g_game;
    BeuDirIn in;
    int i;
    int have = 0;

    if (!Beu_Run_Active() || g == NULL) return;
    CoopTick();
    memset(&in, 0, sizeof in);
    for (i = g->players_first; i <= g->players_last; i++) {
        Player *p = g->players[i];
        if (p == NULL || !p->active || p->helper != 0 || p->alive == 0) continue;
        if (p->team_side == 2 && p->index >= 1 && p->index <= 8) {
            /* the opponent the match needs to exist (a copy of the hero, see beu_menu.c): the mode has no team 2 */
            Players_SetActive(p->index, 0);
            continue;
        }
        if (p->team_side == 1) {
            int x = ToAuthored(p->pos.x);
            if (!have) { in.hero_x_min = in.hero_x_max = x; have = 1; }
            else { if (x < in.hero_x_min) in.hero_x_min = x; if (x > in.hero_x_max) in.hero_x_max = x; }
            ++in.hero_count;
        } else if (p->team_side == 2 && !Beu_Actor_IsActor(p) && !Beu_World_IsObject(p)) {
            ++in.num_enemy;             /* enemies placed by other means count too */
        }
    }
    in.num_enemy += Beu_Actors_NumEnemy(NULL);     /* the pool's: living and queued */
    s_snap_score = Beu_Actors_Score() + Beu_World_Score();
    s_snap_lives = 0;
    for (i = g->players_first; i <= g->players_last; i++) {
        Player *p = g->players[i];
        if (p != NULL && p->active && p->helper == 0 && p->team_side == 1 && p->index <= 8) s_snap_lives += Beu_World_HeroLives(p);
    }
    in.named_enemies = NamedEnemies;
    in.camera_x = ToAuthored(g->screen_left);
    BeuDirector_Tick(&s_dir, s_lv, &in, &s_out);
    ++s_tick;
    if (s_out.section_changed) s_frozen = 0;
    if (!s_out.lock) s_frozen = 0;
    for (i = 0; i < s_out.action_count; ++i) {
        const BeuDirAction *a = &s_out.action[i];
        if (a->kind == BEU_ACT_MESSAGE && a->action) {
            snprintf(s_message, sizeof s_message, "%s", a->action->text);
            s_message_left = (int)a->action->d[0];
        } else if (a->kind == BEU_ACT_SPAWN) {
            if (Beu_Actors_Ready()) Beu_Actors_Request(a->wave, a->spawn, a->action);
        } else if (a->action) {
            switch (a->kind) {
            case BEU_ACT_CINEMATIC: LogOnce("cinematic", a->action->line); break;
            case BEU_ACT_BGM: LogOnce("bgm", a->action->line); break;
            case BEU_ACT_GIVEITEM: Beu_World_GiveItem(a->action->text); break;
            case BEU_ACT_SHAKE: LogOnce("shake", a->action->line); break;
            case BEU_ACT_PALFX: LogOnce("palfx", a->action->line); break;
            default: break;
            }
        }
    }
    if (s_message_left > 0) --s_message_left;
    Beu_Actors_Tick();                  /* starts what was requested (this tick's too), removes the defeated */
    Beu_World_Tick();                   /* items and props: placing, pickups, thrown weapons, broken props */
}

void Beu_Run_CameraLimits(float *ll, float *rl, float cam_w)
{
    GameVars *g = g_game;
    double lo, hi;

    if (!Beu_Run_Active() || g == NULL) return;
    lo = *ll;
    hi = *rl;
    if (s_out.has_bound) {
        double blo = s_out.bound_x0 * s_factor, bhi = s_out.bound_x1 * s_factor;
        if (blo > lo) lo = blo;
        if (bhi < hi) hi = bhi;
    }
    if (s_out.lock) {
        double width = (double)g->screen_right - g->screen_left;
        if (width < cam_w) width = cam_w;
        if (!s_frozen) {
            double l = g->screen_left;
            double top = hi - width;
            if (top < lo) top = lo;
            if (l < lo) l = lo;
            if (l > top) l = top;
            s_frozen_l = (float)l;
            s_frozen_r = (float)(l + width);
            s_frozen = 1;
        }
        lo = s_frozen_l;
        hi = s_frozen_r;
    }
    if (hi - lo < cam_w) {
        double mid = (lo + hi) * 0.5;
        lo = mid - cam_w * 0.5;
        hi = mid + cam_w * 0.5;
    }
    *ll = (float)lo;
    *rl = (float)hi;
}

void Beu_Run_ClampHero(Player *p)
{
    GameVars *g = g_game;
    double lo, hi, margin;

    if (!Beu_Run_Active() || g == NULL || p->helper != 0 || p->team_side != 1) return;
    margin = g_gameCoord[0] / 320.0 * 10.0;
    lo = g->screen_left + margin;
    hi = g->screen_right - margin;
    if (!s_out.lock && s_out.has_bound) {
        /* free section: the camera follows, so the hero may go as far as the camera can */
        double far_x = s_out.bound_x1 * s_factor - margin;
        if (far_x > hi) hi = far_x;
    }
    if (hi < lo) hi = lo;
    if (p->pos.x < lo) p->pos.x = lo;
    if (p->pos.x > hi) p->pos.x = hi;
}

void Beu_Run_RoundKo(int ko[3])
{
    if (!Beu_Run_Active()) return;
    if (s_result == BEU_RESULT_NONE) {
        if (s_dir.game_over || ko[1] == 1) s_result = BEU_RESULT_LOST;
        else if (s_dir.done) s_result = BEU_RESULT_WON;
    }
    if (s_result == BEU_RESULT_WON) { ko[2] = 1; if (ko[1] == -1) ko[1] = 0; }
    else if (s_result == BEU_RESULT_LOST) { ko[1] = 1; ko[2] = 0; }
    else ko[2] = 0;                     /* the level goes on: somebody is always standing on the other side */
}

/* Placeholder bars for the enemies (docs/beatemup/FORMAT.md, "Chefes"): bosses on top, the last enemy hit under them. */
static void DrawBars(void)
{
    BeuBar bar[8];
    int n = Beu_Actors_Bars(bar, 8), i, pass, y = 8;
    GameVars *g = g_game;
    for (pass = 1; pass >= 0; --pass) {         /* bosses first, then the last enemy hit */
        for (i = 0; i < n; ++i) {
            int w, h, x0, fill, top;
            if (bar[i].boss != pass) continue;
            w = pass ? g_targetWidth / 2 : g_targetWidth / 4;
            h = pass ? 7 : 4;
            x0 = (g_targetWidth - w) / 2;
            fill = (int)((long long)(w - 2) * bar[i].life / bar[i].max);
            top = y + 10;
            y += pass ? 24 : 20;
            Font_DrawText(bar[i].name, g->font_small, g_targetWidth / 2, top - 2, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
            g_gfxFillRect(x0, top, x0 + w - 1, top + h - 1, Video_MapRGB(0, 0, 0));
            if (fill > 0) g_gfxFillRect(x0 + 1, top + 1, x0 + fill, top + h - 2, pass ? Video_MapRGB(220, 40, 40) : Video_MapRGB(240, 170, 40));
        }
    }
}

void Beu_Run_DrawHud(void)
{
    GameVars *g = g_game;
    if (!Beu_Run_Active() || g == NULL || g->font_medium == NULL) return;
    if (s_out.go && !s_dir.done && ((s_tick / 20) & 1) == 0)
        Font_DrawText("GO >>", g->font_medium, g_targetWidth - 40, g_targetHeight / 3, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
    if (s_message_left > 0 && s_message[0])
        Font_DrawText(s_message, g->font_small, g_targetWidth / 2, g_targetHeight / 4, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
    DrawBars();
    {
        char line[64];
        snprintf(line, sizeof line, "LIVES %d   SCORE %d", s_hud_lives, s_hud_score + s_snap_score);
        Font_DrawText(line, g->font_small, 8, g_targetHeight - 8, FONT_ALIGN_LEFT, 0, 0x100, 0x100, 0x100);
    }
    {
        int k;
        for (k = 1; k < s_players; ++k) {
            char line[32];
            if (!s_wait[k]) continue;
            snprintf(line, sizeof line, "P%d PRESS A", k + 1);
            Font_DrawText(line, g->font_small, g_targetWidth * k / (s_players + 1) + 20, g_targetHeight - 24, FONT_ALIGN_CENTER, 0, 0xC0, 0xC0, 0x40);
        }
    }
    if (s_dir.done)
        Font_DrawText("LEVEL CLEAR", g->font_medium, g_targetWidth / 2, g_targetHeight / 2, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
}
