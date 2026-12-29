#ifndef BEU_STUBS_H
#define BEU_STUBS_H
/* Stand-ins for the engine functions the beat 'em up glue calls, for host tests (see beu_stubs.c). */
#include "mugen.h"
#include "online_state.h"

extern char g_stub_log[8192];
extern const char *g_stub_default_text;      /* served for any unknown *.def (except "missing.def") */
extern char g_stub_drawn[8][64];
extern int g_stub_drawn_n;
extern int g_stub_rects;
extern const int *g_stub_held_keys;
extern unsigned g_stub_held_mask;
extern const int *g_stub_pads[8];
extern int g_stub_created, g_stub_freed, g_stub_chars_loaded, g_stub_chars_freed, g_stub_resets;
extern char g_stub_char_dir[256], g_stub_char_def[256];
extern int g_stub_char_fail;
extern int g_stub_sounds, g_stub_last_sound_group, g_stub_last_sound_no;
extern int g_stub_changes, g_stub_last_state;
extern Player *g_stub_last_changed;
extern int g_stub_pushes;                    /* PlayerInput_Push calls */

extern int g_stub_online;                     /* what Online_Active() answers */
extern const OnlineModeHooks *g_stub_mode_hooks;   /* what Beu_Run_Start registered */

void Stubs_Reset(void);
void Stubs_AddFile(const char *path, const char *text);
int Stubs_Drew(const char *text);
void Stubs_InstallPlaceholders(int first, int last);   /* players[first..last] = idle helper-style slots */

#endif
