/* MUGEN-UNLEASHED: BGM ducking while a voice plays. The state machine is in options_ext.c (host tested). */
#include "mugen.h"
#include "game.h"
#include "bgm.h"
#include "options_ext.h"

void Audio_UpdateBgmVolume(void)
{
    Bgm_SetVolume(g_game->master_volume * g_game->bgm_volume * g_duck.gain / 100.0);
}

void Audio_VoiceStarted(void)
{
    Duck_Trigger(&g_duck, g_optExt.audio_ducking);
}

void Audio_DuckTick(void)
{
    if (g_duck.gain >= 1.0 && g_duck.hold == 0) return;
    Duck_Step(&g_duck, g_optExt.audio_ducking);
    Audio_UpdateBgmVolume();
}

void Audio_DuckRelease(void)
{
    Duck_Reset(&g_duck);
    Audio_UpdateBgmVolume();
}
