/* Exercise the real match input path, without a window or a loaded fight. */
#include "mugen.h"
#include "pausemenu.h"
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
static Player players[2];
static ScreenLoop screen;
GameVars *g_game = &game;
Console *g_console;
char g_pauseToggled;
/* Press, release, then regain focus while Escape is held. */
Uint32 g_videoSdlFlags;
int g_quitRequested, g_keyboardQueueRead, g_keyboardQueueWrite, g_keyModState, g_keyboardNoReleases;
int g_keyboardQueue[INPUT_RING_SIZE];
unsigned char g_keyState[0x201];
InputHandlerFn g_keyHandler;
KeyEventFn g_keyEventHandler;
ActivateFn g_onActivate;
void Pads_HandleEvent(const SDL_Event *ev) { abort(); }
void Video_OnResize(int width, int height) { abort(); }
SDLMod SDL_GetModState(void) { return KMOD_NONE; }
int SDL_ShowCursor(int toggle) { abort(); }
int SDL_PollEvent(SDL_Event *ev)
{
    static int index;
    if (index == 2) return 0;
    ev->type = index++ ? SDL_KEYUP : SDL_KEYDOWN;
    ev->key.keysym.sym = SDLK_ESCAPE;
    return 1;
}
Uint8 *SDL_GetKeyState(int *count)
{
    static Uint8 state[128];
    *count = sizeof(state);
    state[SDLK_ESCAPE] = state[SDLK_a] = 1;
    return state;
}

static int debug_key;
void Game_DebugCtrl(int key) { debug_key = key; }
void PlayerInput_Push(InputBuf *in, int code) { abort(); }
int CmdTable_Exec(const char *cmd, CmdTable *table) { abort(); }

static void press(int side, int key)
{
    screen.key_code = game.input_keys[side][key];
    Match_Update(&screen, NULL);
}

static void start(int training)
{
    game.defocus_paused = 0;
    PauseMenu_Tick();
    screen.done = g_pmExitTarget = 0;
    game.training_cursor = game.training_page = 0;
    game.training_menu = training;
    game.team_variant = training ? 3 : 0;
    game.defocus_paused = g_pauseToggled = 1;
}

int main(void)
{
    Events_Poll();
    CHECK(g_keyboardQueueWrite == 0 && !g_keyState[SDLK_ESCAPE]);
    Keyboard_SyncState();
    CHECK(!g_keyState[SDLK_ESCAPE] && g_keyState[SDLK_a]);
    game.screen_kind = screen.kind = 4;
    game.players[1] = &players[0];
    game.players[2] = &players[1];
    for (int k = 0; k < KEY_COUNT; k++) {
        game.input_keys[0][k] = 40 + k;
        game.input_keys[1][k] = 80 + k;
    }
    for (int side = 0; side < 2; side++) {
        start(0);
        screen.key_code = SDLK_ESCAPE;
        Match_Update(&screen, NULL);
        press(side, KEY_C);
        press(side, KEY_START);
        CHECK(game.defocus_paused && !screen.done);
        press(side, KEY_CROUCH);
        press(side, KEY_A);
        CHECK(PauseMenu_SubmenuOpen());
        press(side, KEY_B);
        CHECK(!PauseMenu_SubmenuOpen() && game.defocus_paused && !screen.done);
        press(side, KEY_B);
        CHECK(!game.defocus_paused && !g_pauseToggled && !screen.done);

        start(0);
        press(side, KEY_CROUCH);
        press(side, KEY_A);
        press(side, KEY_A);  /* No by default */
        CHECK(game.defocus_paused && !screen.done && !PauseMenu_SubmenuOpen());
        press(side, KEY_A);
        press(side, KEY_RIGHT);
        press(side, KEY_A);
        CHECK(screen.done && g_pmExitTarget == PM_SELECT);

        start(1);
        game.game_mode_side = side;
        press(side, KEY_CROUCH);
        press(side, KEY_RIGHT);
        CHECK(players[1 - side].dummy_guard == 1);
        for (int i = 0; i < 4; i++) press(side, KEY_CROUCH);
        press(side, KEY_A);
        CHECK(g_pmDebugGrant && PauseMenu_SubmenuOpen());
        for (int i = 0; i < 3; i++) press(side, KEY_RIGHT);
        debug_key = 0;
        press(side, KEY_A);
        CHECK(debug_key == 's');
        press(side, KEY_B);
        CHECK(!g_pmDebugGrant && !PauseMenu_SubmenuOpen() && game.defocus_paused);
        press(side, KEY_B);  /* B on the debug row resumes without reopening it */
        CHECK(!game.defocus_paused && !screen.done && !g_pmDebugGrant);

        start(1);
        press(side, KEY_RIGHT);
        CHECK(game.training_page == TRAINING_AI);
        press(side, KEY_RIGHT);
        CHECK(game.training_page == TRAINING_MANUAL);
        press(side, KEY_JUMP);
        press(side, KEY_A);
        CHECK(PauseMenu_SubmenuOpen() && !g_pmDebugGrant);
        press(side, KEY_RIGHT);
        press(side, KEY_A);
        CHECK(screen.done && g_pmExitTarget == PM_TITLE);
    }
    return 0;
}
