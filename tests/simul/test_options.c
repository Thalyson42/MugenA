/* Host tests of the extra Options values (src/options_ext.c): ranges, steps, texts, win rounds and the ducking curve. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "options_ext.h"
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static void defaults_and_clamp(void)
{
    OptionsExt o;
    OptionsExt_SetDefaults(&o);
    CHECK(o.vs_loading && o.turns_loading && !o.shaders && o.vsync);
    CHECK(!o.audio_ducking && o.msaa == 0 && o.win_rounds == 0);
    o.win_rounds = 99; o.win_rounds_simul = -4; o.win_rounds_turns = 5; o.msaa = 3; o.vsync = 7; o.audio_ducking = -1;
    OptionsExt_Clamp(&o);
    CHECK(o.win_rounds == OPT_WIN_ROUNDS_MAX && o.win_rounds_simul == 0 && o.win_rounds_turns == 5);
    CHECK(o.msaa == 2 && o.vsync == 1 && o.audio_ducking == 0);
    o.msaa = 100;
    OptionsExt_Clamp(&o);
    CHECK(o.msaa == 8);
}

static void steps(void)
{
    OptionsExt o;
    int stereo = 1, pan = 160, v;
    OptionsExt_SetDefaults(&o);
    CHECK(OptionsExt_Step(&o, OPT_WIN_ROUNDS, -1, &stereo, &pan) == 0);      /* stops at Default */
    for (int i = 0; i < 20; i++) v = OptionsExt_Step(&o, OPT_WIN_ROUNDS, 1, &stereo, &pan);
    CHECK(v == OPT_WIN_ROUNDS_MAX);
    CHECK(OptionsExt_Step(&o, OPT_MSAA, 1, &stereo, &pan) == 2);
    CHECK(OptionsExt_Step(&o, OPT_MSAA, 1, &stereo, &pan) == 4);
    CHECK(OptionsExt_Step(&o, OPT_MSAA, 1, &stereo, &pan) == 8);
    CHECK(OptionsExt_Step(&o, OPT_MSAA, 1, &stereo, &pan) == 8);
    CHECK(OptionsExt_Step(&o, OPT_MSAA, -1, &stereo, &pan) == 4);
    CHECK(OptionsExt_Step(&o, OPT_VSYNC, -1, &stereo, &pan) == 0 && o.vsync == 0);
    CHECK(OptionsExt_Step(&o, OPT_VSYNC, 1, &stereo, &pan) == 1);
    CHECK(OptionsExt_Step(&o, OPT_STEREO_EFFECTS, -1, &stereo, &pan) == 0 && stereo == 0);
    pan = OPT_PANNING_MAX;
    CHECK(OptionsExt_Step(&o, OPT_PANNING_RANGE, 1, &stereo, &pan) == OPT_PANNING_MAX);
    CHECK(OptionsExt_Step(&o, OPT_PANNING_RANGE, -1, &stereo, &pan) == OPT_PANNING_MAX - OPT_PANNING_STEP);
    pan = OPT_PANNING_MIN;
    CHECK(OptionsExt_Step(&o, OPT_PANNING_RANGE, -1, &stereo, &pan) == OPT_PANNING_MIN);
    CHECK(OptionsExt_Get(&o, OPT_PANNING_RANGE, 0, 5) == OPT_PANNING_MIN);     /* out-of-range GameVars values are clamped */
}

static void texts(void)
{
    char t[32];
    CHECK(!strcmp(OptionsExt_Text(OPT_WIN_ROUNDS, 0, t, sizeof t), "Default"));
    CHECK(!strcmp(OptionsExt_Text(OPT_WIN_ROUNDS, 3, t, sizeof t), "3"));
    CHECK(!strcmp(OptionsExt_Text(OPT_WIN_ROUNDS_TURNS, 0, t, sizeof t), "Auto"));
    CHECK(!strcmp(OptionsExt_Text(OPT_MSAA, 4, t, sizeof t), "4x"));
    CHECK(!strcmp(OptionsExt_Text(OPT_MSAA, 0, t, sizeof t), "Off"));
    CHECK(!strcmp(OptionsExt_Text(OPT_SHADERS, 2, t, sizeof t), "Scale2x"));
    for (int id = 0; id < OPT_COUNT; id++) {
        int l = OptionsExt_Level(id, id == OPT_PANNING_RANGE ? OPT_PANNING_MAX : OPT_WIN_ROUNDS_MAX);
        CHECK(l >= 0 && l <= 20);
    }
}

static void rounds(void)
{
    OptionsExt o;
    OptionsExt_SetDefaults(&o);
    CHECK(OptionsExt_RoundsFor(&o, 0, 2, 0) == 2);          /* untouched: fight.def decides */
    o.win_rounds = 3; o.win_rounds_simul = 1; o.win_rounds_turns = 4;
    CHECK(OptionsExt_RoundsFor(&o, 0, 2, 0) == 3);
    CHECK(OptionsExt_RoundsFor(&o, 1, 2, 0) == 1);
    CHECK(OptionsExt_RoundsFor(&o, 2, 3, 0) == 4);
    CHECK(OptionsExt_RoundsFor(&o, 0, 2, 1) == 2);          /* online: both peers keep the engine's number */
    CHECK(OptionsExt_RoundsFor(&o, 2, 3, 1) == 3);
}

static void ducking(void)
{
    DuckState d;
    Duck_Reset(&d);
    CHECK(Duck_Step(&d, 65) == 1.0 && d.hold == 0);          /* nothing played: BGM untouched */
    Duck_Trigger(&d, 0);
    CHECK(d.hold == 0);                                     /* off: a voice does not duck */
    Duck_Trigger(&d, 65);
    double g = 1.0;
    for (int i = 0; i < 10; i++) g = Duck_Step(&d, 65);
    CHECK(g == DUCK_GAIN);                                  /* reached the floor, never below */
    for (int i = 0; i < DUCK_HOLD_TICKS; i++) g = Duck_Step(&d, 65);
    CHECK(d.hold == 0 && g > DUCK_GAIN);                    /* released: the BGM comes back */
    for (int i = 0; i < 200; i++) g = Duck_Step(&d, 65);
    CHECK(g == 1.0);
    Duck_Trigger(&d, 65);
    Duck_Step(&d, 65);
    Duck_Step(&d, 0);                                       /* option turned off mid-voice */
    CHECK(d.hold == 0);
    Duck_Reset(&d);
    Duck_Trigger(&d, 25);
    for (int i = 0; i < 10; i++) g = Duck_Step(&d, 25);
    CHECK(g == .75);
    Duck_Reset(&d);
    CHECK(d.gain == 1.0);
}

int main(void)
{
    defaults_and_clamp();
    steps();
    texts();
    rounds();
    ducking();
    puts("options tests passed");
    return 0;
}
