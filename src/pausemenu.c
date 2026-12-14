/*
 * MUGEN-UNLEASHED (P18, D-097): the pause menu inside the engine. See pausemenu.h.
 *
 * It is drawn like the training menu (a translucent dark blue pane with a double frame, font_medium, white
 * selected line) and driven with the keys of the fight: up / down, left / right, A B Start (or Return) to choose,
 * Escape or C to go back, of both players, so the keyboard, the touch controls and the gamepads (which the app
 * turns into those keys) all work.
 */
#include "platform/platform.h"
#include <SDL.h>

#include "mugen.h"
#include "pausemenu.h"

int g_pmExitTarget;
int g_pmDebugGrant;

enum { PM_MAIN = 0, PM_CONFIRM = 1, PM_DEBUG = 2 };
enum { PMA_NONE = 0, PMA_UP, PMA_DOWN, PMA_LEFT, PMA_RIGHT, PMA_OK, PMA_BACK };

static struct {
    int screen;        /* PM_* */
    int cursor;        /* main menu row */
    int target;        /* confirm: 1 character select, 2 main menu */
    int yes;           /* confirm: the cursor is on "Yes" */
    int page;          /* debug window page */
    int row;           /* debug window row */
} pm;

/* ---- the debug window: the shortcuts of the original debug keys, as commands of the console or the key handler */

enum { DBG_CMD = 0, DBG_SPEED, DBG_SKIP, DBG_VSYNC, DBG_INFO, DBG_SHOT };

typedef struct PmDebugItem {
    const char *label;
    const char *shortcut;
    int kind;
    const char *cmd;
} PmDebugItem;

#define PM_DEBUG_PAGES 5
#define PM_DEBUG_MAX_ROWS 8

static const PmDebugItem dbg_life[] = {
    { "Restore life", "Space", DBG_CMD, "lifereset" },
    { "P1 life to 0", "Ctrl+F1", DBG_CMD, "setlife 1 0" },
    { "P2 life to 0", "F1", DBG_CMD, "setlife 2 0" },
    { "P1 life to 1", "Ctrl+F2", DBG_CMD, "setlife 1 1" },
    { "P2 life to 1", "F2", DBG_CMD, "setlife 2 1" },
    { "Max power", "F3", DBG_CMD, "maxpower" },
    { "Infinite power", "Ctrl+Shift+F3", DBG_CMD, "maxpowermode" },
};
static const PmDebugItem dbg_round[] = {
    { "Restart round", "F4", DBG_CMD, "roundreset" },
    { "Restart match", "Shift+F4", DBG_CMD, "matchreset" },
    { "One second left", "F5", DBG_CMD, "setroundtime 1" },
    { "Force standing", "Ctrl+I", DBG_CMD, "forcestand" },
};
static const PmDebugItem dbg_view[] = {
    { "Collision boxes", "Ctrl+C", DBG_CMD, "showclsn" },
    { "Toggle lifebars", "Ctrl+L", DBG_CMD, "togglelifebars" },
    { "Debug info", "Ctrl+D", DBG_INFO, NULL },
    { "Clear debug text", "F8", DBG_CMD, "clearclipboard" },
    { "Screenshot", "F12", DBG_SHOT, NULL },
};
static const PmDebugItem dbg_speed[] = {
    { "Speed up", "Ctrl+S", DBG_SPEED, NULL },
    { "Frame skip", "Ctrl+F", DBG_SKIP, NULL },
    { "VSync", "Ctrl+V", DBG_VSYNC, NULL },
    { "Frame step", "Scroll Lock", DBG_CMD, "framestep" },
    { "Debug console", "Ctrl+`", DBG_CMD, "consoletoggle" },
};
static const PmDebugItem dbg_ai[] = {
    { "Toggle AI P1", "Ctrl+1", DBG_CMD, "toggleai 1" },
    { "Toggle AI P2", "Ctrl+2", DBG_CMD, "toggleai 2" },
    { "Toggle AI P3", "Ctrl+3", DBG_CMD, "toggleai 3" },
    { "Toggle AI P4", "Ctrl+4", DBG_CMD, "toggleai 4" },
    { "Toggle player 1", "Ctrl+Alt+1", DBG_CMD, "toggleplayer 1" },
    { "Toggle player 2", "Ctrl+Alt+2", DBG_CMD, "toggleplayer 2" },
    { "Toggle player 3", "Ctrl+Alt+3", DBG_CMD, "toggleplayer 3" },
    { "Toggle player 4", "Ctrl+Alt+4", DBG_CMD, "toggleplayer 4" },
};

typedef struct PmDebugPage {
    const char *name;
    const PmDebugItem *items;
    int count;
} PmDebugPage;

static const PmDebugPage dbg_pages[PM_DEBUG_PAGES] = {
    { "Life and power", dbg_life, 7 },
    { "Round and match", dbg_round, 4 },
    { "Display", dbg_view, 5 },
    { "Speed and console", dbg_speed, 5 },
    { "AI and players", dbg_ai, 8 },
};

/* ---- state */

static int Pm_IsTraining(void)
{
    GameVars *g = g_game;

    return g->team_variant == 3 && g->screen_kind == 4;
}

int PauseMenu_Eligible(void)
{
    GameVars *g = g_game;

    return g->screen_kind == 4 && g->team_variant != 3 && g->demo_mode == 0 && g->quick_vs == 0;
}

int PauseMenu_DebugOpen(void)
{
    return pm.screen == PM_DEBUG;
}

int PauseMenu_CapturesEsc(void)
{
    GameVars *g = g_game;

    if (g->defocus_paused == 0) {
        return 0;
    }
    if (Pm_IsTraining()) {
        return pm.screen == PM_DEBUG;
    }
    return PauseMenu_Eligible();
}

static void Pm_Reset(void)
{
    memset(&pm, 0, sizeof(pm));
    g_pmDebugGrant = 0;
}

void PauseMenu_Tick(void)
{
    GameVars *g = g_game;

    /* a frame step runs one frame unpaused and pauses again: the window stays */
    if (g->defocus_paused == 0 && g->frame_step == 0) {
        Pm_Reset();
    }
}

void PauseMenu_OpenDebug(void)
{
    pm.screen = PM_DEBUG;
    pm.page = 0;
    pm.row = 0;
    g_pmDebugGrant = 1;
}

/* ---- input */

static int Pm_Action(int code)
{
    GameVars *g = g_game;
    int p;

    if (code == 0) {
        return PMA_NONE;
    }
    if (code == SDLK_ESCAPE) {
        return PMA_BACK;
    }
    if (code == SDLK_RETURN) {
        return PMA_OK;
    }
    for (p = 0; p < 2; p++) {
        const int *keys = g->input_keys[p];

        if (keys[KEY_JUMP] != KEY_NONE && code == Input_TranslateKey(keys[KEY_JUMP])) {
            return PMA_UP;
        }
        if (keys[KEY_CROUCH] != KEY_NONE && code == Input_TranslateKey(keys[KEY_CROUCH])) {
            return PMA_DOWN;
        }
        if (keys[KEY_LEFT] != KEY_NONE && code == Input_TranslateKey(keys[KEY_LEFT])) {
            return PMA_LEFT;
        }
        if (keys[KEY_RIGHT] != KEY_NONE && code == Input_TranslateKey(keys[KEY_RIGHT])) {
            return PMA_RIGHT;
        }
        if ((keys[KEY_A] != KEY_NONE && code == Input_TranslateKey(keys[KEY_A])) ||
            (keys[KEY_B] != KEY_NONE && code == Input_TranslateKey(keys[KEY_B])) ||
            (keys[KEY_START] != KEY_NONE && code == Input_TranslateKey(keys[KEY_START]))) {
            return PMA_OK;
        }
        if (keys[KEY_C] != KEY_NONE && code == Input_TranslateKey(keys[KEY_C])) {
            return PMA_BACK;
        }
    }
    return PMA_NONE;
}

static void Pm_RunItem(const PmDebugItem *it)
{
    GameVars *g = g_game;

    switch (it->kind) {
    case DBG_CMD:
        if (g_console != NULL && g_console->commands != NULL) {
            CmdTable_Exec(it->cmd, g_console->commands);
        }
        break;
    case DBG_SPEED:
        Game_DebugCtrl('s');
        break;
    case DBG_SKIP:
        Game_DebugCtrl('f');
        break;
    case DBG_VSYNC:
        Game_DebugCtrl('v');
        break;
    case DBG_INFO:
        Game_DebugCtrl('d');
        break;
    case DBG_SHOT:
        g->screenshot_requested = 1;
        g->skip_draw = 0;
        break;
    }
}

int PauseMenu_Update(ScreenLoop *screen)
{
    GameVars *g = g_game;
    int act;

    if (g->defocus_paused == 0) {
        return 0;
    }
    if (Pm_IsTraining()) {
        const PmDebugPage *page;

        if (pm.screen != PM_DEBUG) {
            return 0;
        }
        act = Pm_Action(screen->key_code);
        page = &dbg_pages[pm.page];
        switch (act) {
        case PMA_UP:
            pm.row = (pm.row + page->count - 1) % page->count;
            break;
        case PMA_DOWN:
            pm.row = (pm.row + 1) % page->count;
            break;
        case PMA_LEFT:
            pm.page = (pm.page + PM_DEBUG_PAGES - 1) % PM_DEBUG_PAGES;
            pm.row = 0;
            break;
        case PMA_RIGHT:
            pm.page = (pm.page + 1) % PM_DEBUG_PAGES;
            pm.row = 0;
            break;
        case PMA_OK:
            Pm_RunItem(&page->items[pm.row]);
            break;
        case PMA_BACK:
            pm.screen = PM_MAIN;
            g_pmDebugGrant = 0;
            break;
        }
        return 1;
    }
    if (!PauseMenu_Eligible()) {
        return 0;
    }
    act = Pm_Action(screen->key_code);
    if (pm.screen == PM_CONFIRM) {
        switch (act) {
        case PMA_UP:
        case PMA_DOWN:
        case PMA_LEFT:
        case PMA_RIGHT:
            pm.yes = pm.yes == 0;
            break;
        case PMA_OK:
            if (pm.yes) {
                g_pmExitTarget = pm.target;
                g->defocus_paused = 0;
                g_pauseToggled = 0;
                screen->done = 1;
                Pm_Reset();
                return 2;
            }
            pm.screen = PM_MAIN;
            break;
        case PMA_BACK:
            pm.screen = PM_MAIN;
            break;
        }
        return 1;
    }
    switch (act) {
    case PMA_UP:
        pm.cursor = (pm.cursor + 2) % 3;
        break;
    case PMA_DOWN:
        pm.cursor = (pm.cursor + 1) % 3;
        break;
    case PMA_OK:
        if (pm.cursor == 0) {
            return 2;
        }
        pm.screen = PM_CONFIRM;
        pm.target = pm.cursor;
        pm.yes = 0;
        break;
    case PMA_BACK:
        return 2;
    }
    return 1;
}

/* ---- drawing (the look of Training_Draw) */

static void Pm_Pane(int left, int top, int right, int bottom)
{
    GfxRectFn frame = (GfxRectFn)g_gfxDrawRect;

    g_gfxBlendRect(left, top, right, bottom, Video_MapRGB(0, 0, 0x18), 0x100, 0x80);
    frame(left - 1, top - 1, right + 1, bottom + 1, Video_MapRGB(0x50, 0x50, 0x80));
    frame(left, top, right, bottom, Video_MapRGB(0xC0, 0xC0, 0xF0));
}

/* Text with the shadow of the training menu; the colour is a 0..0x100 triple. */
static void Pm_Text(const char *s, Font *font, int x, int y, int align, int r, int gr, int b)
{
    Font_DrawText(s, font, x + 1, y + 1, align, 0, 0, 0, 0);
    Font_DrawText(s, font, x, y, align, 0, r, gr, b);
}

static void Pm_Title(int cx, int y, const char *s)
{
    Font_DrawText(s, g_game->font_medium, cx, y + 1, FONT_ALIGN_CENTER, 0, 0, 0, 0);
    Font_DrawText(s, g_game->font_medium, cx - 1, y, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
}

static void Pm_DrawMain(void)
{
    static const char *const items[3] = { "Resume", "Character Select", "Main Menu" };
    Font *f = g_game->font_medium;
    int cx = g_targetWidth / 2;
    int i, y;

    Pm_Pane(cx - 90, 30, cx + 90, 140);
    Pm_Title(cx, 40, "Pause");
    for (i = 0, y = 66; i < 3; i++, y += 20) {
        if (i == pm.cursor) {
            Pm_Text(items[i], f, cx, y, FONT_ALIGN_CENTER, 0x100, 0x100, 0xC8);
        } else {
            Pm_Text(items[i], f, cx, y, FONT_ALIGN_CENTER, 0x80, 0x80, 0x80);
        }
    }
}

static void Pm_DrawConfirm(void)
{
    Font *f = g_game->font_medium;
    int cx = g_targetWidth / 2;
    const char *what = pm.target == 1 ? "Character Select" : "Main Menu";

    Pm_Pane(cx - 90, 40, cx + 90, 130);
    Pm_Title(cx, 50, "Leave the fight?");
    Pm_Text(what, f, cx, 72, FONT_ALIGN_CENTER, 0x100, 0x100, 0xC8);
    Pm_Text("No", f, cx - 35, 98, FONT_ALIGN_CENTER, pm.yes ? 0x80 : 0x100, pm.yes ? 0x80 : 0x100,
            pm.yes ? 0x80 : 0xC8);
    Pm_Text("Yes", f, cx + 35, 98, FONT_ALIGN_CENTER, pm.yes ? 0x100 : 0x80, pm.yes ? 0x100 : 0x80,
            pm.yes ? 0xC8 : 0x80);
}

static void Pm_DrawDebug(void)
{
    Font *f = g_game->font_medium;
    Font *small = g_game->font_small;
    const PmDebugPage *page = &dbg_pages[pm.page];
    int cx = g_targetWidth / 2;
    int left = cx - 110, right = cx + 110;
    int i, y;
    char head[64];

    Pm_Pane(left, 30, right, 56 + 22 + PM_DEBUG_MAX_ROWS * 14 + 8);
    Pm_Title(cx, 40, "Debug");
    _snprintf(head, sizeof(head), "< %s >", page->name);
    head[sizeof(head) - 1] = '\0';
    Pm_Text(head, f, cx, 58, FONT_ALIGN_CENTER, 0x100, 0x100, 0xC8);
    for (i = 0, y = 78; i < page->count; i++, y += 14) {
        const PmDebugItem *it = &page->items[i];

        if (i == pm.row) {
            Pm_Text(it->label, f, left + 12, y, FONT_ALIGN_LEFT, 0x100, 0x100, 0x100);
            Pm_Text(it->shortcut, small, right - 10, y, FONT_ALIGN_RIGHT, 0x100, 0x100, 0xC8);
        } else {
            Pm_Text(it->label, f, left + 12, y, FONT_ALIGN_LEFT, 0x80, 0x80, 0x80);
            Pm_Text(it->shortcut, small, right - 10, y, FONT_ALIGN_RIGHT, 0x70, 0x70, 0x90);
        }
    }
}

void PauseMenu_Draw(void)
{
    if (Pm_IsTraining()) {
        if (pm.screen == PM_DEBUG) {
            Pm_DrawDebug();
        }
        return;
    }
    if (!PauseMenu_Eligible()) {
        return;
    }
    if (pm.screen == PM_CONFIRM) {
        Pm_DrawConfirm();
    } else {
        Pm_DrawMain();
    }
}
