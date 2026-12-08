/*
 * MUGEN-UNLEASHED: showcase mode (P13, phase S1). See showcase.h.
 *
 * S1: the mode, the title item, both fighters idle and deaf to the players and the AI, and a panel (Start opens
 * and closes it) that already picks which fighter is the actor. The move list, the director and the scene
 * entries come in the next phases (docs/android-port/07-showcase.md).
 */
#include "mugen.h"

#define SHOWCASE_NAME_SIZE  0x20

typedef struct Showcase {
    int active;                         /* the mode was chosen (Charsel_SetupMode) */
    int panel_open;                     /* the panel is drawn */
    int actor;                          /* 0: player 1 is the actor, 1: player 2 */
    char title_name[SHOWCASE_NAME_SIZE];/* the title menu text */
} Showcase;

static Showcase g_showcase = { 0, 1, 0, "Showcase" };

void Showcase_SetTitleName(const char *name)
{
    g_showcase.title_name[0] = '\0';
    strncat(g_showcase.title_name, name != NULL ? name : "Showcase", SHOWCASE_NAME_SIZE - 1);
}

const char *Showcase_TitleName(void)
{
    return g_showcase.title_name[0] != '\0' ? g_showcase.title_name : NULL;
}

void Showcase_SetActive(int on)
{
    if (on && !g_showcase.active) {
        g_showcase.panel_open = 1;
        g_showcase.actor = 0;
    }
    g_showcase.active = on != 0;
}

int Showcase_IsActive(void)
{
    return g_showcase.active && g_game != NULL && g_game->team_variant == 3;
}

/* The fighter of a side (0 or 1): player slots 1 and 2 are the main characters. */
static Player *Showcase_Fighter(int side)
{
    Player *p = g_game->players[side + 1];

    return p != NULL && p->active && !p->helper ? p : NULL;
}

void Showcase_Tick(void)
{
    int side;

    if (!Showcase_IsActive()) {
        return;
    }
    for (side = 0; side < 2; side++) {
        Player *p = Showcase_Fighter(side);

        if (p == NULL) {
            continue;
        }
        /* No AI (the training dummy would act) and no keys: the director (next phases) is the only input. */
        p->ai = 0;
        p->input.locked = 1;
    }
}

int Showcase_HandleKey(int code)
{
    GameVars *g = g_game;
    int side;

    if (!Showcase_IsActive() || g->screen_kind != 4 || code == 0) {
        return 0;
    }
    for (side = 0; side < 2; side++) {
        const int *keys = g->input_keys[side];

        if (code == Input_TranslateKey(keys[KEY_START])) {
            g_showcase.panel_open = g_showcase.panel_open == 0;
            return 1;
        }
        if (!g_showcase.panel_open) {
            continue;
        }
        if (code == Input_TranslateKey(keys[KEY_LEFT]) || code == Input_TranslateKey(keys[KEY_RIGHT]) ||
            code == Input_TranslateKey(keys[KEY_JUMP]) || code == Input_TranslateKey(keys[KEY_CROUCH]) ||
            code == Input_TranslateKey(keys[KEY_A])) {
            g_showcase.actor = g_showcase.actor == 0;
            return 1;
        }
    }
    return 0;
}

void Showcase_Draw(void)
{
    int cx = g_targetWidth / 2;
    int left = cx - 120;
    int right = cx + 120;
    GfxRectFn frame = (GfxRectFn)g_gfxDrawRect;
    Player *actor, *target;
    char line[0x40];

    if (!Showcase_IsActive() || g_game->screen_kind != 4 || !g_showcase.panel_open) {
        return;
    }
    actor = Showcase_Fighter(g_showcase.actor);
    target = Showcase_Fighter(g_showcase.actor == 0);
    g_gfxBlendRect(left, 30, right, 120, Video_MapRGB(0, 0, 0x18), 0x100, 0x80);
    frame(left - 1, 29, right + 1, 121, Video_MapRGB(0x50, 0x50, 0x80));
    frame(left, 30, right, 120, Video_MapRGB(0xC0, 0xC0, 0xF0));
    Font_DrawText("Showcase", g_game->font_medium, cx, 41, FONT_ALIGN_CENTER, 0, 0, 0, 0);
    Font_DrawText("Showcase", g_game->font_medium, cx - 1, 40, FONT_ALIGN_CENTER, 0, 0x100, 0x100, 0x100);
    snprintf(line, sizeof(line), "Actor: %s", actor != NULL ? actor->name : "-");
    Font_DrawText(line, g_game->font_medium, left + 10, 61, FONT_ALIGN_LEFT, 0, 0, 0, 0);
    Font_DrawText(line, g_game->font_medium, left + 9, 60, FONT_ALIGN_LEFT, 0, 0x100, 0x100, 0xC8);
    snprintf(line, sizeof(line), "Target: %s", target != NULL ? target->name : "-");
    Font_DrawText(line, g_game->font_medium, left + 10, 81, FONT_ALIGN_LEFT, 0, 0, 0, 0);
    Font_DrawText(line, g_game->font_medium, left + 9, 80, FONT_ALIGN_LEFT, 0, 0x80, 0x80, 0x80);
    Font_DrawText("Dir/A: swap  Start: hide", g_game->font_medium, cx, 106, FONT_ALIGN_CENTER, 0, 0x80, 0x80, 0x80);
}
