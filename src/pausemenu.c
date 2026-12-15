/* In-fight menus. Input is expressed in the players' mapped A/B buttons. */
#include "platform/platform.h"
#include <SDL.h>

#include "mugen.h"
#include "pausemenu.h"
#ifdef MUGEN_GLASS_HUD
#include "glass_hud.h"
#endif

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
    { "Speed", dbg_speed, 4 },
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

int PauseMenu_SubmenuOpen(void)
{
    return pm.screen != PM_MAIN;
}

void PauseMenu_ConfirmExit(int target)
{
    pm.screen = PM_CONFIRM;
    pm.target = target;
    pm.yes = 0;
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

    if (code == 0 || code == SDLK_ESCAPE) {
        return PMA_NONE;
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
        if (keys[KEY_A] != KEY_NONE && code == Input_TranslateKey(keys[KEY_A])) {
            return PMA_OK;
        }
        if (keys[KEY_B] != KEY_NONE && code == Input_TranslateKey(keys[KEY_B])) {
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
    if (Pm_IsTraining() && pm.screen != PM_CONFIRM) {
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
    if (!Pm_IsTraining() && !PauseMenu_Eligible()) {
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
        PauseMenu_ConfirmExit(pm.cursor);
        break;
    case PMA_BACK:
        return 2;
    }
    return 1;
}

/* The built-in pane remains available for other motifs and older HUDs. */
static void Pm_Text(const char *s, Font *font, int x, int y, int align, int selected)
{
    Font_DrawText(s, font, x + 1, y + 1, align, 0, 0, 0, 0);
    Font_DrawText(s, font, x, y, align, 0, selected ? 256 : 180, selected ? 218 : 210, selected ? 110 : 256);
}

static void Pm_Draw(const PausePanel *panel)
{
#ifdef MUGEN_GLASS_HUD
    if (GlassHud_DrawPause(panel)) return;
#endif
    static const char *const headings[] = { "Pause", "Training", "Debug", "Leave fight?" };
    int cx = g_targetWidth / 2, half = panel->kind == PANEL_PAUSE ? 90 : 115;
    int step = panel->count > 5 ? 16 : 20;
    int top = 25, y = top + 32 + (panel->caption ? 18 : 0);
    int bottom = y + panel->count * step;
    Font *f = g_game->font_medium;
    g_gfxBlendRect(cx - half, top, cx + half, bottom, Video_MapRGB(0, 0, 24), 192, 96);
    ((GfxRectFn)g_gfxDrawRect)(cx - half, top, cx + half, bottom, Video_MapRGB(192, 192, 240));
    Pm_Text(headings[panel->kind], f, cx, top + 12, FONT_ALIGN_CENTER, 1);
    if (panel->caption) Pm_Text(panel->caption, f, cx, y - 18, FONT_ALIGN_CENTER, 0);
    for (int i = 0; i < panel->count; i++, y += step) {
        int selected = i == panel->cursor;
        if (panel->values[i]) {
            Pm_Text(panel->labels[i], f, cx - half + 10, y, FONT_ALIGN_LEFT, selected);
            Pm_Text(panel->values[i], g_game->font_small, cx + half - 10, y, FONT_ALIGN_RIGHT, selected);
        } else {
            Pm_Text(panel->labels[i], f, cx, y, FONT_ALIGN_CENTER, selected);
        }
    }
}

static const char *const destinations[] = { "Resume", "Character Select", "Main Menu" };

void PauseMenu_DrawTraining(int count, const char *const *labels, const char *const *values, int cursor)
{
    PausePanel panel = { PANEL_TRAINING, count + 3, cursor };
    for (int i = 0; i < count; i++) {
        panel.labels[i] = labels[i];
        panel.values[i] = values[i];
    }
    panel.labels[count] = "Debug";
    panel.labels[count + 1] = destinations[PM_SELECT];
    panel.labels[count + 2] = destinations[PM_TITLE];
    Pm_Draw(&panel);
}

void PauseMenu_Draw(void)
{
    if (!Pm_IsTraining() && !PauseMenu_Eligible()) return;
    if (pm.screen == PM_CONFIRM) {
        PausePanel panel = { PANEL_EXIT, 2, pm.yes, destinations[pm.target], { "No", "Yes" } };
        Pm_Draw(&panel);
    } else if (pm.screen == PM_DEBUG) {
        const PmDebugPage *page = &dbg_pages[pm.page];
        PausePanel panel = { PANEL_DEBUG, page->count, pm.row, page->name };
        for (int i = 0; i < page->count; i++) {
            panel.labels[i] = page->items[i].label;
            panel.values[i] = page->items[i].shortcut;
        }
        Pm_Draw(&panel);
    } else if (!Pm_IsTraining()) {
        PausePanel panel = { PANEL_PAUSE, 3, pm.cursor };
        for (int i = 0; i < panel.count; i++) panel.labels[i] = destinations[i];
        Pm_Draw(&panel);
    }
}
