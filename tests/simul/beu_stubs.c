#include "beu_stubs.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

GameVars *g_game;
int g_stub_sounds, g_stub_last_sound_group, g_stub_last_sound_no;   /* items, weapons and props */
int g_stub_changes, g_stub_last_state;
Player *g_stub_last_changed;
double g_gameCoord[4] = { 320.0, 240.0, 1.0, 1.0 };
int g_targetWidth = 320, g_targetHeight = 240;

char g_stub_log[8192];
const char *g_stub_default_text;
char g_stub_drawn[8][64];
int g_stub_drawn_n;
int g_stub_created, g_stub_freed, g_stub_chars_loaded, g_stub_chars_freed, g_stub_resets, g_stub_pushes;
char g_stub_char_dir[256], g_stub_char_def[256];
int g_stub_char_fail;

#define MAX_FILES 40
static struct { char path[160]; const char *text; } s_files[MAX_FILES];
static int s_file_count;
typedef struct VFile { const char *text; size_t pos; } VFile;

void Stubs_Reset(void)
{
    g_stub_log[0] = 0;
    g_stub_drawn_n = 0;
    g_stub_created = g_stub_freed = g_stub_chars_loaded = g_stub_chars_freed = g_stub_resets = g_stub_pushes = 0;
    g_stub_char_fail = 0;
    s_file_count = 0;
    g_stub_default_text = NULL;
    g_stub_sounds = g_stub_changes = 0;
    g_stub_last_changed = NULL;
}

void Stubs_AddFile(const char *path, const char *text)
{
    snprintf(s_files[s_file_count].path, sizeof s_files[0].path, "%s", path);
    s_files[s_file_count++].text = text;
}

void Log_Printf(const char *fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (strlen(g_stub_log) + strlen(line) < sizeof g_stub_log) strcat(g_stub_log, line);
}

Stream *Stream_OpenFile(const char *path, const char *mode)
{
    VFile *f;
    const char *text = NULL;
    int i;
    (void)mode;
    for (i = 0; i < s_file_count; ++i) if (!strcmp(s_files[i].path, path)) text = s_files[i].text;
    if (text == NULL) {
        size_t n = strlen(path);
        if (!strcmp(path, "missing.def") || n < 4 || strcmp(path + n - 4, ".def") != 0 || g_stub_default_text == NULL) return NULL;
        text = g_stub_default_text;
    }
    f = (VFile *)calloc(1, sizeof *f);
    f->text = text;
    return (Stream *)f;
}
int Stream_Seek(Stream *s, long off, int origin) { VFile *f = (VFile *)s; f->pos = origin == SEEK_END ? strlen(f->text) : (size_t)off; return 0; }
long Stream_Tell(Stream *s) { return (long)((VFile *)s)->pos; }
size_t Stream_Read(void *buf, size_t size, size_t count, Stream *s)
{
    VFile *f = (VFile *)s;
    size_t n = size * count, left = strlen(f->text) - f->pos;
    if (n > left) n = left;
    memcpy(buf, f->text + f->pos, n);
    f->pos += n;
    return n;
}
int Stream_Close(Stream *s) { free(s); return 0; }

void Font_DrawText(const char *text, Font *font, int x, int y, int align, int bank, int r, int g, int b)
{
    (void)font; (void)x; (void)y; (void)align; (void)bank; (void)r; (void)g; (void)b;
    if (g_stub_drawn_n < 8) snprintf(g_stub_drawn[g_stub_drawn_n++], sizeof g_stub_drawn[0], "%s", text);
}
int Stubs_Drew(const char *text) { for (int i = 0; i < g_stub_drawn_n; ++i) if (!strcmp(g_stub_drawn[i], text)) return 1; return 0; }

/* ---- the engine's player functions, reduced to what the glue relies on ---- */

Player *Player_Create(CharData *c)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = c;
    p->helper = c == NULL;
    g_stub_created++;
    return p;
}
void Player_Free(Player *p) { g_stub_freed++; free(p); }
void Player_Reset(Player *p)
{
    g_stub_resets++;
    p->life = p->life_max = 1000;
    p->alive = 1;
    p->state_no = 0;
    p->ctrl = 1;
    p->movetype = MOVETYPE_IDLE;
    p->statetype = STATETYPE_STAND;
    p->facing = 1;
    memset(&p->pos, 0, sizeof p->pos);
    memset(&p->vel, 0, sizeof p->vel);
}
int Player_CheckRequired(Player *p) { (void)p; return 1; }

void Players_SetActive(int index, int active)
{
    GameVars *g = g_game;
    int i, first = 0, last = -1, count = 0;
    if (g->players[index]->active == active) return;
    g->players[index]->active = active;
    for (i = 1; i < MUGEN_PLAYERS_ARRAY; ++i) {
        if (g->players[i] && g->players[i]->active) { if (count == 0) first = i; last = i; count++; }
    }
    g->players_first = first; g->players_last = last; g->players_active = count;
}

void Stubs_InstallPlaceholders(int first, int last)
{
    for (int i = first; i <= last; ++i) {
        if (g_game->players[i]) free(g_game->players[i]);
        g_game->players[i] = Player_Create(NULL);
        g_game->players[i]->index = i;
    }
    g_stub_created = 0;
}

static CharData s_chars[8];
CharData *Char_Load(const char *dir, const char *def)
{
    if (g_stub_char_fail) return NULL;
    snprintf(g_stub_char_dir, sizeof g_stub_char_dir, "%s", dir);
    snprintf(g_stub_char_def, sizeof g_stub_char_def, "%s", def);
    return &s_chars[g_stub_chars_loaded++ % 8];
}
void Char_Free(CharData *c) { (void)c; g_stub_chars_freed++; }

void Input_Clear(InputBuf *buf) { for (int i = 1; i < KEY_COUNT; ++i) buf->keys[i] = 0; }
void PlayerInput_Push(InputBuf *in, int code)
{
    unsigned c = (unsigned)code;
    g_stub_pushes++;
    if ((c & 0xF) == 0) return;
    in->keys[c & 0xF] = ~(c >> 4) & 1;       /* as the engine does */
}

void Sound_PlaySystem(Snd *snd, int group, int channel, int number, double volume)
{
    (void)snd; (void)channel; (void)volume;
    g_stub_sounds++; g_stub_last_sound_group = group; g_stub_last_sound_no = number;
}
void Player_SetLife(Player *p, int life) { p->life = life; }
void Player_SetPower(Player *p, int power) { p->power = power; }
int Player_ChangeState(int state, Player *p)
{
    g_stub_changes++; g_stub_last_state = state; g_stub_last_changed = p;
    p->state_no = state;
    p->state_time = 0;
    return 0;
}

/* the pack scan lists folders through the engine's path resolver; the tests do not scan */
int Mugen_ResolvePath(const char *path, char *out, size_t size)
{
    snprintf(out, size, "%s", path ? path : "");
    return 1;
}

/* the HUD's life bars: the rectangles they fill are counted */
int g_stub_rects;
unsigned Video_MapRGB(int r, int g, int b) { return (unsigned)((r << 16) | (g << 8) | b); }
static void StubFillRect(int x1, int y1, int x2, int y2, unsigned c) { (void)x1; (void)y1; (void)x2; (void)y2; (void)c; ++g_stub_rects; }
GfxRectFn g_gfxFillRect = StubFillRect;

/* the held buttons of an input row: the test sets the row and the mask */
const int *g_stub_held_keys;
unsigned g_stub_held_mask;
unsigned Input_HeldMask(const int *keys) { return keys != NULL && keys == g_stub_held_keys ? g_stub_held_mask : 0; }

/* gamepads of players 3.. (NULL = not connected) */
const int *g_stub_pads[8];
const int *AndroidPad_ExtraKeys(int player) { return player >= 2 && player < 8 ? g_stub_pads[player] : NULL; }

/* Online glue: the tests choose whether a session is running and keep the hooks the mode installs. */
int g_stub_online;
const OnlineModeHooks *g_stub_mode_hooks;
int Online_Active(void) { return g_stub_online; }
void OnlineState_SetModeHooks(const OnlineModeHooks *hooks) { g_stub_mode_hooks = hooks; }
