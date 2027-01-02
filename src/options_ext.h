#ifndef OPTIONS_EXT_H
#define OPTIONS_EXT_H
/*
 * MUGEN-UNLEASHED: extra options of the Options screen (docs/online/README.md, "Melhorias futuras" > Options).
 * The values live here, not in GameVars, so the original layout stays intact. config.c reads and writes them in
 * mugen.cfg; the screens (title.c) change them through OptionsExt_Step; the engine reads g_optExt.
 *
 * Online: every field that changes the match rules (win rounds, loading screens) is ignored while an online match
 * runs, because both peers must simulate the same match. Use OptionsExt_RoundsFor, which already handles it.
 */

typedef struct {
    int vs_loading;         /* 1: the VS screen (with the loading meter) is shown while the match loads */
    int turns_loading;      /* 1: the loading screen is shown when a fighter changes in Turns mode */
    int win_rounds;         /* Single matches (Arcade, VS): 0 = use fight.def, 1..OPT_WIN_ROUNDS_MAX */
    int win_rounds_simul;   /* Team Simul (Arcade, Versus, Co-op): 0 = automatic (one win per opposing member) */
    int win_rounds_turns;   /* Team Turns: 0 = automatic */
    int audio_ducking;      /* BGM attenuation in percent while a voice plays, 0 = off */
    int msaa;               /* 0 (off), 2, 4 or 8 samples for the render target */
    int shaders;            /* 0 (off), Scale2x or Scale4x */
    int vsync;              /* 1: the presentation waits for the vertical sync */
} OptionsExt;

#define OPT_WIN_ROUNDS_MAX 9
#define OPT_PANNING_MIN 20
#define OPT_PANNING_MAX 320
#define OPT_PANNING_STEP 20

/* Identifiers of the editable values. */
enum {
    OPT_WIN_ROUNDS, OPT_VS_LOADING, OPT_TURNS_LOADING,
    OPT_WIN_ROUNDS_SIMUL, OPT_WIN_ROUNDS_TURNS,
    OPT_AUDIO_DUCKING, OPT_STEREO_EFFECTS, OPT_PANNING_RANGE,
    OPT_MSAA, OPT_SHADERS, OPT_VSYNC,
    OPT_COUNT
};

extern OptionsExt g_optExt;

void OptionsExt_SetDefaults(OptionsExt *o);
/* Puts every field in its valid range (a hand-edited mugen.cfg can hold anything). */
void OptionsExt_Clamp(OptionsExt *o);
/* Reads value `id`. Stereo effects and panning range live in GameVars: they are passed in. */
int OptionsExt_Get(const OptionsExt *o, int id, int stereo_effects, int panning_width);
/* Moves value `id` one step (dir -1 or +1). Returns the new value; stereo/panning use *stereo, *panning. */
int OptionsExt_Step(OptionsExt *o, int id, int dir, int *stereo, int *panning);
/* Text of a value ("Off", "On", "4x", "Auto", "2"...); returns `text`. */
const char *OptionsExt_Text(int id, int value, char *text, int size);
/* Slider fill 0..20 for the glass screen. */
int OptionsExt_Level(int id, int value);

/*
 * Wins needed to take the match, or `fallback` when the setting leaves the engine's own number.
 * mode: 0 single, 1 simul, 2 turns. Always `fallback` online.
 */
int OptionsExt_RoundsFor(const OptionsExt *o, int mode, int fallback, int online);

/* Audio ducking. Pure state machine, stepped once per game tick by Round_Tick. */
#define DUCK_GAIN 0.35
#define DUCK_HOLD_TICKS 90      /* how long a voice keeps the BGM down */
#define DUCK_FADE_DOWN 0.12     /* gain lost per tick while ducking */
#define DUCK_FADE_UP 0.02       /* gain regained per tick when released */
typedef struct { double gain; int hold; } DuckState;
void Duck_Reset(DuckState *d);
void Duck_Trigger(DuckState *d, int enabled);
/* Returns the new gain (1.0 = untouched BGM). */
double Duck_Step(DuckState *d, int percent);

extern DuckState g_duck;
/* Engine glue (options_ext.c): voice started / per tick / match end. */
void Audio_VoiceStarted(void);
void Options_ApplyVolumes(void);
void Audio_UpdateBgmVolume(void);
void Audio_DuckTick(void);
void Audio_DuckRelease(void);

#endif
