/* Engine glue of the extra options that the host tests do not run (audio_duck.c needs the BGM engine). */
#include "options_ext.h"
void Audio_UpdateBgmVolume(void) {}
void Audio_VoiceStarted(void) {}
void Audio_DuckTick(void) {}
void Audio_DuckRelease(void) {}
