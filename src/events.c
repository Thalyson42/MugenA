/*
 * SDL event pump and input state (original module 0x46B210-0x46B79F).
 *
 * Key and joystick button changes reach Input_OnKey / Input_OnPadButton
 * through g_keyHandler / g_padHandler (installed by Events_Init), which keep
 * g_inputState and queue the changes in g_keyQueue for menus and key
 * configuration (Input_CodePending, Input_Translate*).
 */
#include "platform/platform.h"
#include <SDL.h>

#include "mugen.h"
#include "pad_menu.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include "online.h"
#endif

/* 0x0046B210: handles every pending SDL event. */
void Events_Poll(void)
{
    SDL_Event ev;

    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_ACTIVEEVENT:
            if (ev.active.state & SDL_APPINPUTFOCUS) {
                int gain = ev.active.gain;
                if (gain) {
                    g_keyModState = SDL_GetModState();
                }
                SDL_ShowCursor((g_videoSdlFlags & SDL_FULLSCREEN) && gain ? SDL_DISABLE : SDL_ENABLE);
                if (g_onActivate != NULL) {
                    g_onActivate(gain);
                }
            }
            break;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
#ifdef MUGEN_PLATFORM_ANDROID
            /* Drop physical Escape before either queue or the console sees it.
             * B still synthesizes Back inside non-fight menus. */
            if (ev.key.keysym.sym == SDLK_ESCAPE) break;
#endif
            Keyboard_HandleKey(ev.key.keysym.sym, ev.type == SDL_KEYDOWN);
            if (g_keyEventHandler != NULL) {
                /* The original passes the dword at the unicode field, padding included. */
                unsigned int unicode;
                memcpy(&unicode, &ev.key.keysym.unicode, sizeof(unicode));
                g_keyEventHandler(unicode, ev.key.keysym.sym, ev.type == SDL_KEYDOWN);
            }
            break;
        case SDL_JOYAXISMOTION:
        case SDL_JOYHATMOTION:
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYBUTTONUP:
            Pads_HandleEvent(&ev);
            break;
        case SDL_QUIT:
            g_quitRequested = 1;
            break;
        case SDL_VIDEORESIZE:
            Video_OnResize(ev.resize.w, ev.resize.h);
            break;
        }
    }
}

/* Queues the code of an input that went from released to held (or back). */
static void Input_Changed(int code, int old_state)
{
    if ((g_inputState[code] == 0) != (old_state == 0)) {
        if (g_inputState[code] == 0) {
            code |= INPUT_RELEASE;
        }
        Input_QueueCode(code);
    }
}

#ifdef MUGEN_PLATFORM_ANDROID
/* The Android UI thread owns the devices. Keep a tap until the game thread
 * has sampled it, even if press and release land in the same video frame. */
enum { PAD_HELD = 0x7ff, PAD_EDGE = 16, PAD_PRESENT = 1 << 12, INPUT_STATE_ANDROID = 4 };
static unsigned int android_pads[MUGEN_MAIN_PLAYERS];
static unsigned int android_touch[2];

static void AndroidInput_Publish(unsigned int *state, int mask)
{
    if (mask < 0) {
        __atomic_store_n(state, 0, __ATOMIC_RELEASE);
        return;
    }
    unsigned int old = __atomic_load_n(state, __ATOMIC_RELAXED);
    unsigned int held = mask & PAD_HELD;
    unsigned int next;
    do {
        next = PAD_PRESENT | held | (old & (PAD_HELD << PAD_EDGE)) | ((held & ~old) << PAD_EDGE);
    } while (!__atomic_compare_exchange_n(state, &old, next, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED));
}

void AndroidPad_Publish(int player, int mask)
{
    if ((unsigned)player < MUGEN_MAIN_PLAYERS) AndroidInput_Publish(&android_pads[player], mask);
}

void AndroidTouch_Publish(int player, int mask)
{
    if ((unsigned)player < 2) AndroidInput_Publish(&android_touch[player], mask);
}

static unsigned int AndroidInput_Sample(unsigned int *state)
{
    unsigned int bits = __atomic_load_n(state, __ATOMIC_ACQUIRE);
    if (bits >> PAD_EDGE)
        bits = __atomic_fetch_and(state, PAD_PRESENT | PAD_HELD, __ATOMIC_ACQ_REL);
    return (bits | (bits >> PAD_EDGE)) & PAD_HELD;
}

/* Virtual SDL codes reserved for logical pad inputs, independent of the
 * keyboard bindings. Each player has a separate row in the unused range. */
enum { ANDROID_PAD_BASE = 0x180 };
_Static_assert(ANDROID_PAD_BASE + MUGEN_MAIN_PLAYERS * KEY_COUNT <= INPUT_KEY_COUNT,
               "Android pad codes must fit in the input state");

const int *AndroidPad_Keys(int player)
{
    static int rows[MUGEN_MAIN_PLAYERS][KEY_COUNT];
    int *row = rows[player];
    if (!row[KEY_JUMP]) {
        for (int key = KEY_JUMP; key <= KEY_START; ++key)
            row[key] = ANDROID_PAD_BASE + player * KEY_COUNT + key;
    }
    return row;
}

int AndroidPad_Command(const int *keys, unsigned int code)
{
    int player = keys == g_game->input_keys[0] ? 0 : keys == g_game->input_keys[1] ? 1 : -1;
    if (player < 0) return 0;
    unsigned int key = (code & ~INPUT_RELEASE) - (ANDROID_PAD_BASE + player * KEY_COUNT);
    return key >= KEY_JUMP && key <= KEY_START ? (int)key : 0;
}

const int *AndroidPad_ExtraKeys(int player)
{
    if (player < 2 || player >= MUGEN_MAIN_PLAYERS ||
        !(__atomic_load_n(&android_pads[player], __ATOMIC_ACQUIRE) & PAD_PRESENT)) return NULL;
    return AndroidPad_Keys(player);
}

void AndroidPad_Poll(void)
{
    /* Act order in KeyMap.kt differs from the engine's clockwise D-pad. */
    static const int actions[] = {KEY_JUMP, KEY_CROUCH, KEY_LEFT, KEY_RIGHT,
                                  KEY_A, KEY_B, KEY_C, KEY_X, KEY_Y, KEY_Z, KEY_START};
    unsigned int touch[] = {AndroidInput_Sample(&android_touch[0]),
                            AndroidInput_Sample(&android_touch[1])};
    /* Online has one local input stream per device, even for the guest. */
    if (Online_Active()) {
        touch[0] |= touch[1];
        touch[1] = 0;
    }
    for (int player = 0; player < MUGEN_MAIN_PLAYERS; ++player) {
        unsigned int held = AndroidInput_Sample(&android_pads[player]);
        if (player < 2) held |= touch[player];
        const int *keys = AndroidPad_Keys(player);
        for (int i = 0; i < (int)(sizeof(actions) / sizeof(actions[0])); ++i) {
            int code = keys[actions[i]];
            if (code <= 0 || code >= INPUT_KEY_COUNT) continue;
            int old = g_inputState[code];
            if (held & (1u << i)) g_inputState[code] |= INPUT_STATE_ANDROID;
            else g_inputState[code] &= ~INPUT_STATE_ANDROID;
            if (old != g_inputState[code]) Input_Changed(code, old);
        }
    }
}
#endif

/* 0x0046B350: g_keyHandler. Keys remapped to 0 are ignored. */
void Input_OnKey(int key, int pressed)
{
    int code = g_keyMap != NULL ? g_keyMap[key] : key;
    int old;

    if (code == 0) {
        return;
    }
    old = (signed char)g_inputState[code];
    if (pressed) {
        g_inputState[code] |= INPUT_STATE_KEY;
    } else {
        g_inputState[code] &= ~INPUT_STATE_KEY;
    }
    Input_Changed(code, old);
}

/* 0x0046B3D0: g_padHandler. */
void Input_OnPadButton(int button, int pressed)
{
    int code = button + INPUT_PAD_BASE;
    int old;

    if (g_keyMap != NULL) {
        code = g_keyMap[code];
    }
    old = (signed char)g_inputState[code];
    if (pressed) {
        g_inputState[code] |= INPUT_STATE_PAD;
    } else {
        g_inputState[code] &= ~INPUT_STATE_PAD;
    }
    Input_Changed(code, old);
}

/*
 * 0x0046B450: creates the key queue and installs the input handlers. Fails
 * (0) when a handler is already installed, after installing the key handler
 * if only the pad handler was there.
 */
int Events_Init(void)
{
    if (g_keyQueue.data == NULL && !IntArray_Init(&g_keyQueue, INPUT_QUEUE_SIZE)) {
        return 0;
    }
    if (g_keyHandler != NULL) {
        return 0;
    }
    g_keyHandler = Input_OnKey;
    if (g_padHandler != NULL) {
        return 0;
    }
    g_padHandler = Input_OnPadButton;
    memset(g_inputState, 0, sizeof(g_inputState));
    g_keyQueue.write = 0;
    g_keyQueue.read = 0;
    Input_ResetState();
    return 1;
}

/* 0x0046B500: removes the handlers and frees the key map and the key queue. */
void Events_Deinit(void)
{
    int *map = g_keyMap;

    g_keyHandler = NULL;
    g_padHandler = NULL;
    if (map != NULL) {
        g_keyMap = NULL;
        free(map);
    }
    if (g_keyQueue.data != NULL) {
        free(g_keyQueue.data);
    }
    g_keyQueue.data = NULL;
    g_keyQueue.read = 0;
    g_keyQueue.write = 0;
    g_keyQueue.capacity = 0;
}

/* 0x0046B560: rebuilds g_inputState from the held keys and buttons (focus regained, remapping). */
void Input_ResetState(void)
{
    int i;

    memset(g_inputState, 0, sizeof(g_inputState));
    if (g_keyMap == NULL) {
        for (i = 1; i < INPUT_KEY_COUNT; i++) {
            g_inputState[i] |= g_keyState[i] != 0;
        }
        for (i = 0; i < INPUT_PAD_COUNT; i++) {
            g_inputState[INPUT_PAD_BASE + i] |= g_padButtonState[i] != 0 ? INPUT_STATE_PAD : 0;
        }
        return;
    }
    for (i = 1; i < INPUT_KEY_COUNT; i++) {
        g_inputState[g_keyMap[i]] |= g_keyState[i] != 0;
    }
    for (i = 0; i < INPUT_PAD_COUNT; i++) {
        g_inputState[g_keyMap[INPUT_PAD_BASE + i]] |= g_padButtonState[i] != 0 ? INPUT_STATE_PAD : 0;
    }
}

/*
 * 0x0046B670: appends an input code to g_keyQueue (only while the keyboard
 * or the pads are active); when full, the oldest code is dropped.
 */
void Input_QueueCode(int code)
{
    if (!g_padsActive && !g_keyboardActive) {
        return;
    }
    if (code == 0) {
        return;
    }
    g_keyQueue.data[g_keyQueue.write] = code;
    g_keyQueue.write++;
    if (g_keyQueue.write >= g_keyQueue.capacity) {
        g_keyQueue.write = 0;
    }
    if (g_keyQueue.write == g_keyQueue.read) {
        g_keyQueue.read++;
        if (g_keyQueue.read >= g_keyQueue.capacity) {
            g_keyQueue.read = 0;
        }
    }
}

/* 0x0046B6E0: 1 if g_keyQueue holds a code. */
int Input_CodePending(void)
{
    if (!g_padsActive && !g_keyboardActive) {
        return 0;
    }
    return g_keyQueue.read != g_keyQueue.write;
}

/*
 * 0x0046B710: keyboard code with release bit 0x200 to an input code:
 * INPUT_NONE for no key, INPUT_RELEASE for a release.
 */
int Input_TranslateKey(int key)
{
    int code = key & ~0x200;

    if (code == 0x200 || code == 0) {   /* the first test can never hold */
        return INPUT_NONE;
    }
    if (key & 0x200) {
        return code | INPUT_RELEASE;
    }
    return code;
}

/* 0x0046B740: joystick button with release bit 0x100 (JOY_NONE = none) to an input code. */
int Input_TranslateJoy(int button)
{
    int code = button & ~0x100;

    if (code == JOY_NONE) {
        return INPUT_NONE;
    }
    if (code != 0) {
        code += INPUT_PAD_BASE;
        if (button & 0x100) {
            code |= INPUT_RELEASE;
        }
    }
    return code;
}

/* 0x0046B770: an empty array with room for capacity ints; 0 when out of memory. */
int IntArray_Init(IntArray *a, int capacity)
{
    a->data = NULL;
    a->read = 0;
    a->write = 0;
    a->capacity = 0;
    a->data = calloc(1, capacity * sizeof(int));
    if (a->data == NULL) {
        return 0;
    }
    a->capacity = capacity;
    return 1;
}
