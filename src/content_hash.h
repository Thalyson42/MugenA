#ifndef MUGEN_CONTENT_HASH_H
#define MUGEN_CONTENT_HASH_H
/* Content hashes of fighters, stages and the shared files used by online compatibility checks (see content_diag.h). */
#include "content_diag.h"

/* Resolved fightfx.air of the loaded fight.def, recorded by Fight_Load (system.c). */
extern char g_fightfxAirPath[0x200];

/* Directory of the motif's system.def and the resolved fightfx.air, searched like the loaders do. */
void Content_Configure(const char *motif_dir, const char *fightfx_air);
/* Each returns the aggregate hash (never 0) or 0 when a required file is missing or unreadable. The manifest is
 * always filled, including every missing file, so the caller can report them. `m` may be NULL. */
uint32_t Content_Shared(CdManifest *m);
uint32_t Content_Character(const char *dir, const char *def_file, int is_zip, CdManifest *m);
uint32_t Content_Stage(const char *stage_relative_path, CdManifest *m);

/* Beat 'em up pack ("beatemup/<pack>", as the game finds it): every file of the pack that the simulation reads -- pack.def,
 * levels, enemy, item and prop definitions with their scripts and animations -- one entry each, so a mismatch names the file.
 * Music, cinematics' media and sprite sheets are not part of it (they do not change what happens). Also 0 when the pack is
 * missing or has no pack.def. */
uint32_t Content_Pack(const char *pack_dir, CdManifest *m);

#endif
