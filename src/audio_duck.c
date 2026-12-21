/* MUGEN-UNLEASHED: BGM ducking while a voice plays. The state machine is in options_ext.c (host tested). */
#include "mugen.h"
#include "game.h"
#include "bgm.h"
#include "options_ext.h"

/* The BGM level the options ask for, as Options_Save computes it. */
static double Duck_Base(void)
{
    return g_game->master_volume * g_game->bgm_volume / 100.0;
}

static void Duck_Apply(double gain)
{
    static double applied = 1.0;
    if (gain == applied) return;
    applied = gain;
    Bgm_SetVolume(Duck_Base() * gain);
}

void Audio_VoiceStarted(void)
{
    Duck_Trigger(&g_duck, g_optExt.audio_ducking);
}

void Audio_DuckTick(void)
{
    if (g_duck.gain >= 1.0 && g_duck.hold == 0) return;
    Duck_Apply(Duck_Step(&g_duck, g_optExt.audio_ducking));
}

void Audio_DuckRelease(void)
{
    Duck_Reset(&g_duck);
    Duck_Apply(1.0);
}
