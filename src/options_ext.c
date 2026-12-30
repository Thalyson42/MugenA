/* MUGEN-UNLEASHED: extra Options values and the BGM ducking state. See options_ext.h. */
#include <stdio.h>
#include <string.h>
#include "options_ext.h"

OptionsExt g_optExt = { 1, 1, 0, 0, 0, 0, 0, 0, 1 };
DuckState g_duck = { 1.0, 0 };

void OptionsExt_SetDefaults(OptionsExt *o)
{
    o->vs_loading = 1;
    o->turns_loading = 1;
    o->win_rounds = 0;
    o->win_rounds_simul = 0;
    o->win_rounds_turns = 0;
    o->audio_ducking = 0;
    o->msaa = 0;
    o->shaders = 0;
    o->vsync = 1;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void OptionsExt_Clamp(OptionsExt *o)
{
    o->vs_loading = o->vs_loading != 0;
    o->turns_loading = o->turns_loading != 0;
    o->win_rounds = clampi(o->win_rounds, 0, OPT_WIN_ROUNDS_MAX);
    o->win_rounds_simul = clampi(o->win_rounds_simul, 0, OPT_WIN_ROUNDS_MAX);
    o->win_rounds_turns = clampi(o->win_rounds_turns, 0, OPT_WIN_ROUNDS_MAX);
    o->audio_ducking = clampi(o->audio_ducking == 1 ? 65 : o->audio_ducking, 0, 100);
    o->msaa = o->msaa >= 8 ? 8 : o->msaa >= 4 ? 4 : o->msaa >= 2 ? 2 : 0;
    o->shaders = o->shaders == 2 || o->shaders == 4 ? o->shaders : 0;
    o->vsync = o->vsync != 0;
}

int OptionsExt_Get(const OptionsExt *o, int id, int stereo_effects, int panning_width)
{
    switch (id) {
    case OPT_WIN_ROUNDS: return o->win_rounds;
    case OPT_VS_LOADING: return o->vs_loading;
    case OPT_TURNS_LOADING: return o->turns_loading;
    case OPT_WIN_ROUNDS_SIMUL: return o->win_rounds_simul;
    case OPT_WIN_ROUNDS_TURNS: return o->win_rounds_turns;
    case OPT_AUDIO_DUCKING: return o->audio_ducking;
    case OPT_STEREO_EFFECTS: return stereo_effects != 0;
    case OPT_PANNING_RANGE: return clampi(panning_width, OPT_PANNING_MIN, OPT_PANNING_MAX);
    case OPT_MSAA: return o->msaa;
    case OPT_SHADERS: return o->shaders;
    case OPT_VSYNC: return o->vsync;
    }
    return 0;
}

static int step_toggle(int v, int dir)
{
    return dir > 0 ? 1 : dir < 0 ? 0 : v;
}

int OptionsExt_Step(OptionsExt *o, int id, int dir, int *stereo, int *panning)
{
    switch (id) {
    case OPT_WIN_ROUNDS: return o->win_rounds = clampi(o->win_rounds + dir, 0, OPT_WIN_ROUNDS_MAX);
    case OPT_WIN_ROUNDS_SIMUL: return o->win_rounds_simul = clampi(o->win_rounds_simul + dir, 0, OPT_WIN_ROUNDS_MAX);
    case OPT_WIN_ROUNDS_TURNS: return o->win_rounds_turns = clampi(o->win_rounds_turns + dir, 0, OPT_WIN_ROUNDS_MAX);
    case OPT_VS_LOADING: return o->vs_loading = step_toggle(o->vs_loading, dir);
    case OPT_TURNS_LOADING: return o->turns_loading = step_toggle(o->turns_loading, dir);
    case OPT_AUDIO_DUCKING: return o->audio_ducking = clampi(o->audio_ducking + 5*dir, 0, 100);
    case OPT_SHADERS: return o->shaders = 2 * clampi(o->shaders / 2 + dir, 0, 2);
    case OPT_VSYNC: return o->vsync = step_toggle(o->vsync, dir);
    case OPT_STEREO_EFFECTS:
        *stereo = step_toggle(*stereo != 0, dir);
        return *stereo;
    case OPT_PANNING_RANGE:
        *panning = clampi(clampi(*panning, OPT_PANNING_MIN, OPT_PANNING_MAX) + dir * OPT_PANNING_STEP,
                          OPT_PANNING_MIN, OPT_PANNING_MAX);
        return *panning;
    case OPT_MSAA: {
        static const int steps[] = { 0, 2, 4, 8 };
        int i = o->msaa >= 8 ? 3 : o->msaa >= 4 ? 2 : o->msaa >= 2 ? 1 : 0;
        i = clampi(i + dir, 0, 3);
        return o->msaa = steps[i];
    }
    }
    return 0;
}

const char *OptionsExt_Text(int id, int value, char *text, int size)
{
    switch (id) {
    case OPT_WIN_ROUNDS:
        if (value == 0) snprintf(text, size, "Default");
        else snprintf(text, size, "%d", value);
        break;
    case OPT_WIN_ROUNDS_SIMUL:
    case OPT_WIN_ROUNDS_TURNS:
        if (value == 0) snprintf(text, size, "Auto");
        else snprintf(text, size, "%d", value);
        break;
    case OPT_SHADERS:
        snprintf(text, size, "%s", value == 4 ? "Scale4x" : value == 2 ? "Scale2x" : "Off");
        break;
    case OPT_MSAA:
        if (value == 0) snprintf(text, size, "Off");
        else snprintf(text, size, "%dx", value);
        break;
    case OPT_AUDIO_DUCKING:
        if (value) snprintf(text, size, "%d%%", value);
        else snprintf(text, size, "Off");
        break;
    case OPT_PANNING_RANGE:
        snprintf(text, size, "%d", value);
        break;
    default:
        snprintf(text, size, "%s", value ? "On" : "Off");
        break;
    }
    return text;
}

int OptionsExt_Level(int id, int value)
{
    switch (id) {
    case OPT_WIN_ROUNDS:
    case OPT_WIN_ROUNDS_SIMUL:
    case OPT_WIN_ROUNDS_TURNS: return value * 20 / OPT_WIN_ROUNDS_MAX;
    case OPT_AUDIO_DUCKING: return value / 5;
    case OPT_PANNING_RANGE: return (value - OPT_PANNING_MIN) * 20 / (OPT_PANNING_MAX - OPT_PANNING_MIN);
    case OPT_SHADERS: return clampi(value, 0, 4) * 5;
    case OPT_MSAA: return value >= 8 ? 20 : value >= 4 ? 13 : value >= 2 ? 7 : 0;
    default: return value ? 20 : 0;
    }
}

int OptionsExt_RoundsFor(const OptionsExt *o, int mode, int fallback, int online)
{
    int v = mode == 1 ? o->win_rounds_simul : mode == 2 ? o->win_rounds_turns : o->win_rounds;
    if (online || v <= 0) return fallback;
    return clampi(v, 1, OPT_WIN_ROUNDS_MAX);
}

void Duck_Reset(DuckState *d)
{
    d->gain = 1.0;
    d->hold = 0;
}

void Duck_Trigger(DuckState *d, int enabled)
{
    if (enabled) d->hold = DUCK_HOLD_TICKS;
}

double Duck_Step(DuckState *d, int percent)
{
    double floor = (100 - clampi(percent, 0, 100)) / 100.0;
    if (!percent) d->hold = 0;
    if (d->hold > 0) {
        d->hold--;
        d->gain -= DUCK_FADE_DOWN;
        if (d->gain < floor) d->gain = floor;
    } else {
        d->gain += DUCK_FADE_UP;
        if (d->gain > 1.0) d->gain = 1.0;
    }
    return d->gain;
}
