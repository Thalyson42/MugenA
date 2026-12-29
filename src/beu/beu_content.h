#ifndef MUGEN_BEU_CONTENT_H
#define MUGEN_BEU_CONTENT_H
/*
 * Beat 'em up mode: the manifest of a pack's simulation files for the online compatibility check (content_diag.h).
 *
 * Walks the pack folder (to a few levels deep), takes every file whose extension can change what the simulation does
 * (.def .item .cns .cmd .air .st .level .txt) and records one entry per file: label = path inside the pack, lower case,
 * hash of the bytes. Entries are sorted by that path, so two devices with the same files build the same list whatever the
 * order the file system returns them. A pack without pack.def is reported missing. Pure C (stdio and dirent).
 */
#include "../content_diag.h"

/* `root` is the pack folder as a real path. `m` is cleared first (NULL = only the value). Returns the aggregate (0 when pack.def is missing). */
uint32_t BeuContent_Pack(const char *root, CdManifest *m);

#endif
