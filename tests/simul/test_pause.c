/* Exercise the real match input path, without a window or a loaded fight. */
#include "mugen.h"
#include "pausemenu.h"
#include "pad_menu.h"
#include "online_input.h"
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
static Player players[2];
static ScreenLoop screen;
static int online_active;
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

unsigned char g_inputState[INPUT_CODE_COUNT];
int g_padsActive, g_keyboardActive, *g_keyMap;
IntArray g_keyQueue;

static void pad_input(void)
{
    static int codes[INPUT_QUEUE_SIZE];
    g_keyQueue.data = codes;
    g_keyQueue.capacity = INPUT_QUEUE_SIZE;
    g_keyboardActive = 1;
    CHECK(!AndroidPad_ExtraKeys(2));
    for (int action = 0; action < KEY_START; ++action) {
        static const int commands[] = {KEY_JUMP, KEY_CROUCH, KEY_LEFT, KEY_RIGHT,
            KEY_A, KEY_B, KEY_C, KEY_X, KEY_Y, KEY_Z, KEY_START};
        int cmd = commands[action];
        /* P1 has no configured keyboard key, and P2 does not press the pad. */
        int keyboard = game.input_keys[0][cmd];
        game.input_keys[0][cmd] = KEY_NONE;
        AndroidPad_Publish(0, 1 << action);
        AndroidPad_Poll();
        int code = AndroidPad_Keys(0)[cmd];
        CHECK(g_keyQueue.write == 1 && codes[0] == code);
        CHECK(Input_HeldMask(game.input_keys[0]) == (1u << cmd));
        CHECK(!Input_HeldMask(game.input_keys[1]));
        CHECK(Keys_FindCode(code, game.input_keys[0]) == (unsigned)cmd);
        CHECK(!Keys_FindCode(code, game.input_keys[1]));
        AndroidPad_Publish(0, 0);
        AndroidPad_Poll();
        CHECK(g_keyQueue.write == 2 && codes[1] == (code | INPUT_RELEASE));
        CHECK(Keys_FindCode(codes[1], game.input_keys[0]) == (unsigned)(cmd | 0x10));
        game.input_keys[0][cmd] = keyboard;
        g_keyQueue.write = 0;
    }

    for (int i = 0; i < 8; i++) AndroidPad_Publish(i, 1 << (4 + i % 6));
    AndroidPad_Poll();
    CHECK(g_keyQueue.write == 8);
    for (int i = 0; i < 8; i++) {
        const int *keys = i < 2 ? AndroidPad_Keys(i) : AndroidPad_ExtraKeys(i);
        CHECK(keys && codes[i] == keys[KEY_A + i % 6]);
        for (int j = 0; j < i; j++) CHECK(codes[i] != codes[j]);
    }
    for (int i = 0; i < 8; i++) AndroidPad_Publish(i, -1);
    AndroidPad_Poll();
    CHECK(g_keyQueue.write == 16 && !AndroidPad_ExtraKeys(7));

    /* Keyboard and pad can both hold the same command. */
    Input_OnKey(game.input_keys[0][KEY_A], 1);
    AndroidPad_Publish(0, 1 << 4);
    AndroidPad_Poll();
    AndroidPad_Publish(0, 0);
    AndroidPad_Poll();
    CHECK(Input_HeldMask(game.input_keys[0]) & (1u << KEY_A));
    CHECK(!Keys_FindCode(codes[18], game.input_keys[0]));
    Input_OnKey(game.input_keys[0][KEY_A], 0);

    /* Tap between frame polls, including the Android-to-engine direction order. */
    AndroidPad_Publish(0, 2);
    AndroidPad_Publish(0, 0);
    AndroidPad_Poll();
    CHECK(codes[20] == AndroidPad_Keys(0)[KEY_CROUCH]);
    CHECK(PauseMenu_Action(codes[20]) == PMA_DOWN);
    AndroidPad_Poll();
    CHECK(codes[21] == (codes[20] | INPUT_RELEASE));
}

/* Replay the same samples through the Android bridge and the command
 * parser. The last direction and B arrive together after a pacing hold. */
static void online_combinations(void)
{
    enum { B = 1 << 5, DOWN = 1 << 1, RIGHT = 1 << 3 };
    CmdStep low[] = {{CMD_KEY_D | CMD_ANY_DIR, 0}, {CMD_KEY_B, 0}};
    CmdStep motion[] = {{CMD_KEY_D, 0}, {CMD_KEY_DF, 0}, {CMD_KEY_F, 0}, {CMD_KEY_B, 0}};
    CmdEntry low_cmd = {.steps = low, .step_count = 2, .time = 15};
    CmdEntry motion_cmd = {.steps = motion, .step_count = 4, .time = 15};

    online_active = 1;
    for (int touch = 0; touch < 2; ++touch) {
        void (*publish)(int, int) = touch ? AndroidTouch_Publish : AndroidPad_Publish;
        unsigned int samples[] = {DOWN | B, 0, DOWN, DOWN | RIGHT, RIGHT | B, 0};
        OnlineInputQueue queue = {0};
        InputBuf buffer = {0};
        CmdState commands = {0};
        int saw_special = 0;
        for (unsigned int frame = 0; frame < 10; ++frame) {
            if (frame < sizeof(samples) / sizeof(samples[0])) publish(touch, samples[frame]);
            AndroidPad_Poll();
            unsigned int held = Input_HeldMask(game.input_keys[0]);
            CHECK(!Input_HeldMask(game.input_keys[1]));
            int wait = frame == 0 || frame == 3 || frame == 4;
            unsigned int sampled = OnlineInput_Sample(&queue, held, !wait);
            if (wait) continue;
            unsigned int changed = sampled ^ Input_BufHeldMask(&buffer);
            for (int key = KEY_JUMP; key <= KEY_START; ++key) {
                if (changed & (1u << key))
                    PlayerInput_Push(&buffer, key | (sampled & (1u << key) ? 0 : 0x10));
            }
            commands.held = Input_GetHeld(&buffer);
            CmdState_AddFrame(Input_Pop(&buffer), &commands, &buffer, frame+1);
            commands.pos = commands.write;
            if (frame == 1) CHECK(Cmd_Match(&low_cmd, &commands, NULL));
            if (sampled == ((1u << KEY_RIGHT) | (1u << KEY_B))) {
                CHECK(Cmd_Match(&motion_cmd, &commands, NULL));
                saw_special = 1;
            }
        }
        CHECK(saw_special);
        publish(touch, -1);
        AndroidPad_Poll();
    }
    online_active = 0;

    AndroidTouch_Publish(0, DOWN);
    AndroidPad_Publish(0, B);
    AndroidPad_Poll();
    CHECK(Input_HeldMask(game.input_keys[0]) == ((1u << KEY_CROUCH) | (1u << KEY_B)));
    AndroidTouch_Publish(0, 0);
    AndroidPad_Poll();
    CHECK(Input_HeldMask(game.input_keys[0]) == (1u << KEY_B));
    AndroidPad_Publish(0, -1);
    AndroidPad_Poll();
}

static int debug_key;
void Game_DebugCtrl(int key) { debug_key = key; }
int Online_Active(void) { return online_active; }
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
    pad_input();
    online_combinations();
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
