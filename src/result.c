/*
 * Survival result screen (original module 0x444450-0x444A9F; string literals
 * "Result screen init" to "Entering result screen.").
 *
 * After a survival run the human team's players are put back on the stage in
 * a win (180) or lose (170) state, and the motif's [Survival Results Screen]
 * winstext is drawn with the number of matches won. The player may start
 * a new run from character select or return to the title. The other team's players are
 * deactivated and every palette group is darkened (mul halved) each tick.
 *
 * Quirk kept from the original: the second player is placed relative to the
 * first one's facing even when there is no first player.
 */
#include "mugen.h"
#include "motif_ui.h"


/* x offset of a player from the centre: 50 in 320-wide units. */
static float result_offset(void)
{
    return (float)((int)g_game->game_coord[0] * 50.0 / 320.0);
}

/* 0x00444450 */
int Result_Init(ScreenLoop *screen, ResultState *st)
{
    GameVars *g = g_game;
    Player *other;
    int state;

    st->p1 = NULL;
    st->p2 = NULL;
    if (g->survival_side == 2) {
        st->p1 = g->players[2];
        st->p2 = g->players[4];
        if (g->players[1] != NULL && g->players[1]->active) {
            Players_SetActive(g->players[1]->index, 0);
        }
        other = g->players[3];
    } else {
        st->p1 = g->players[1];
        st->p2 = g->players[3];
        if (g->players[2] != NULL && g->players[2]->active) {
            Players_SetActive(g->players[2]->index, 0);
        }
        other = g->players[4];
    }
    if (other != NULL && other->active) {
        Players_SetActive(other->index, 0);
    }
    Players_DeactivateExtra();     /* MUGEN-UNLEASHED (P16): P5..P8 are not part of these scenes */
    state = st->wins < g->survival_results.roundstowin ? RESULT_STATE_LOSE : RESULT_STATE_WIN;
    if (st->p1 != NULL) {
        Player *p = st->p1;
        Players_SetActive(p->index, 1);
        Player_Reset(p);
        Player_ChangeState(state, p);
        p->pos.x = g_game->camera_offset_x;
        if (st->p2 != NULL) {
            float off = result_offset();
            p->pos.x = p->pos.x - off * p->facing;
        }
        p->no_keyctrl = 1;
    }
    if (st->p2 != NULL) {
        Player *p = st->p2;
        float off;
        Players_SetActive(p->index, 1);
        Player_Reset(p);
        Player_ChangeState(state, p);
        off = result_offset();
        p->pos.x = off * st->p1->facing + g_game->camera_offset_x;
        if (p->facing == st->p1->facing) {
            p->facing = -p->facing;
            Player_UpdateInputFacing(p);
        }
        p->no_keyctrl = 1;
    }
    Log_Printf("Result screen init\n");
    return 1;
}

/* 0x00444710 */
int Result_End(ScreenLoop *screen, ResultState *st)
{
    Log_Printf("End of result screen loop\n");
    st->p1 = NULL;
    st->p2 = NULL;
    st->wins = 0;
    return 1;
}

/* Starts the fade out of the screen. */
static void result_fade_out(ScreenLoop *screen)
{
    GameVars *g = g_game;
    int time = screen->fadeout_time;

    screen->fade_out = 1;
    screen->fade_ticks = time;
    g->fade.type = 1;
    g->fade.ticks = 0;
    g->fade.time = time;
    g->fade.out = 1;
}

int Result_Update(ScreenLoop *screen, ResultState *st)
{
    if (screen->fade_out) return 1;
    if (screen->done || (screen->input & SCREEN_IN_BACK)) {
        st->main_menu = 1;
        result_fade_out(screen);
        return 1;
    }

    GameVars *g = g_game;
    if (screen->input_side + 1 != g->survival_side &&
        g->player_sides[0] != g->player_sides[1]) return 1;
    if (screen->input & (SCREEN_IN_UP | SCREEN_IN_DOWN | SCREEN_IN_LEFT | SCREEN_IN_RIGHT))
        st->main_menu = !st->main_menu;
    if (screen->input & SCREEN_IN_CONFIRM) result_fade_out(screen);
    return 1;
}

int Result_Tick(ScreenLoop *screen, ResultState *st)
{
    (void)screen;
    (void)st;
    if (g_game->survival_results.enabled)
        PalGroups_MulColor(0xFFFFFFFFu, 0, 0, 0, 0, 0x80, 0x80, 0x80);
    return 1;
}

/* 0x004448F0: winstext with the number of wins put in its text (as a printf format) for one frame. */
int Result_Draw(ScreenLoop *screen, ResultState *st)
{
    GameVars *g = g_game;
    SysElem *text = &g->survival_results.winstext;
    char format[0x100];

    if (!g->skip_draw && g->survival_results.enabled) {
        format[0] = '\0';
        strncat(format, text->text, sizeof(format) - 1);
        _snprintf(text->text, sizeof(text->text), format, st->wins);
        SysElem_AddMotif(text, 0.0f, 0.0f);
        text->text[0] = '\0';
        strncat(text->text, format, sizeof(text->text) - 1);
    }
    return 1;
}

/* The menu sits over the result screen, including motifs without a pose. */
static int Result_Choices(ScreenLoop *screen, void *state)
{
    ResultState *st = state;
    if (g_game->skip_draw) return 1;
    char wins[32];
    snprintf(wins, sizeof(wins), "%d WINS", st->wins);
    if (g_motifOptions.enabled) {
        MotifUI_Art(35, 1, 300, 220);
        MotifUI_OnlineText("SURVIVAL OVER", 640, 274, 370, 36, 1);
        MotifUI_OnlineText(wins, 640, 319, 310, 24, 2);
        MotifUI_OnlineText("SELECT CHARACTER", 640, 371, 342, 29, st->main_menu ? 0 : 1);
        MotifUI_OnlineText("MAIN MENU", 640, 421, 342, 29, st->main_menu ? 1 : 0);
    } else {
        int x = g_targetWidth / 2, y = g_targetHeight / 2;
        Font *font = g_game->font_medium;
        Font_DrawText(wins, font, x, y - 32, FONT_ALIGN_CENTER, 0, 256, 256, 256);
        Font_DrawText(st->main_menu ? "Select Character" : "> Select Character", font,
                      x, y, FONT_ALIGN_CENTER, 0, 256, 256, 256);
        Font_DrawText(st->main_menu ? "> Main Menu" : "Main Menu", font,
                      x, y + 24, FONT_ALIGN_CENTER, 0, 256, 256, 256);
    }
    return 1;
}

/* 0x00444980: the result screen loop; returns 0 when the state cannot be allocated. */
int Result_Setup(ScreenLoop *screen)
{
    GameVars *g = g_game;

    memset(screen, 0, sizeof(*screen));
    screen->scale = 1.0f;
    screen->kind = 7;
    screen->fps = 60;
    screen->fadein_time = 10;
    screen->fadeout_time = 10;
    screen->reload_motif = 1;
    screen->start_frame = g->frames;
    screen->state = calloc(1, sizeof(ResultState));
    if (screen->state == NULL) {
        return 0;
    }
    ((ResultState *)screen->state)->wins = g->rounds_won[g->survival_side == 2];
    if (g->survival_results.enabled) {
        screen->init = (ScreenFn)Result_Init;
        screen->end = (ScreenFn)Result_End;
        screen->loads_match = 1;
        screen->fadein_time = g->survival_results.fadein_time;
        screen->fadeout_time = g->survival_results.fadeout_time;
    } else {
        screen->inner = 1;
    }
    screen->update = (ScreenFn)Result_Update;
    screen->tick = (ScreenFn)Result_Tick;
    screen->draw = (ScreenFn)Result_Draw;
    screen->overlay = Result_Choices;
    return 1;
}

/* Select Character goes through match setup to clear the ended run. */
int Result_Run(void)
{
    ScreenLoop screen;
    if (!Result_Setup(&screen)) return 4;
    int ok = Screen_Run(&screen);
    ResultState *st = screen.state;
    int next = ok && !st->main_menu && !g_quitRequested ? 6 : 4;
    free(st);
    return next;
}
