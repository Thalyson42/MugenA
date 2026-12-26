#ifndef MUGEN_BEU_FS_H
#define MUGEN_BEU_FS_H
/*
 * Beat 'em up mode: file access behind a small interface, so the readers do not depend on the engine. The game supplies an
 * implementation on top of its own streams (later stage); the validator tool and the tests use plain stdio (Beu_StdioFs).
 * Paths are relative to the game folder ("beatemup/pack/pack.def"), with '/' separators.
 */
#include <stddef.h>

typedef struct BeuFs {
    void *user;
    /* Reads a whole file into a malloc'd, NUL-terminated buffer. Returns 1 on success. The caller frees *data. */
    int (*read)(void *user, const char *path, char **data, size_t *len);
    int (*exists)(void *user, const char *path);
    /* Calls cb(name) for every entry of a directory, directories only. Returns 1 when the directory could be read. */
    int (*list_dirs)(void *user, const char *dir, void (*cb)(void *cb_user, const char *name), void *cb_user);
} BeuFs;

/* stdio implementation rooted at `root` (the game folder). `root` must outlive the BeuFs. */
BeuFs Beu_StdioFs(const char *root);

#endif
