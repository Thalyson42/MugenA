#ifndef MUGEN_BEU_PACK_H
#define MUGEN_BEU_PACK_H
/*
 * Beat 'em up mode: content packs (docs/beatemup/FORMAT.md). A pack is the folder beatemup/<name>/ with a pack.def manifest.
 * This module reads the manifest, validates what it refers to and lists the packs found in a game folder. Pure C.
 */
#include "beu_diag.h"
#include "beu_fs.h"

#define BEU_FORMAT_VERSION 1        /* the highest pack.def "beuversion" this build understands */
#define BEU_MAX_PLAYERS 32
#define BEU_MAX_LEVELS 99
#define BEU_MAX_CINEMATICS 16
#define BEU_MAX_PACKS 32
#define BEU_PATH 128
#define BEU_NAME 48

typedef struct BeuPackPlayer {
    char ref[BEU_PATH];             /* as written: a name or a .def path */
    char stage[BEU_PATH];           /* optional preferred stage */
    int line;
} BeuPackPlayer;

typedef struct BeuPackLevel {
    int number;                     /* 1-based, consecutive */
    char path[BEU_PATH];
    int line;
} BeuPackLevel;

typedef struct BeuPackCinematic {
    char name[BEU_NAME];            /* the part after "cinematic." */
    char path[BEU_PATH];
    int line;
} BeuPackCinematic;

typedef struct BeuPackRules {
    int lives;                      /* 1..99, default 3 */
    int continues;                  /* 0..99, default 3 */
    int friendlyfire;               /* 0/1, default 0 */
    int dropin;                     /* 0/1, default 1 */
    int maxenemies;                 /* 1..32, default 8 */
    int life_mul;                   /* percent of enemy life, 10..1000, default 100 */
} BeuPackRules;

typedef struct BeuPack {
    char dir[BEU_PATH];             /* "beatemup/<name>" */
    char file[BEU_PATH];            /* "beatemup/<name>/pack.def" */
    char name[BEU_NAME];
    char author[BEU_NAME];
    char version[BEU_NAME];
    char mugenversion[BEU_NAME];
    int beuversion;
    BeuPackRules rules;
    char hud[BEU_PATH];             /* optional; "" = use the fight.def HUD */
    int hud_line;
    int player_count;
    BeuPackPlayer players[BEU_MAX_PLAYERS];
    int level_count;
    BeuPackLevel levels[BEU_MAX_LEVELS];
    int cinematic_count;
    BeuPackCinematic cinematics[BEU_MAX_CINEMATICS];
} BeuPack;

/* Parses pack.def text. `dir` is the pack folder ("beatemup/x"). Fills what it can; errors are in diag.
 * Returns 1 when there were no errors (warnings allowed). */
int Beu_Pack_Parse(BeuPack *pack, const char *text, size_t len, const char *dir, BeuDiag *diag);

/* Reads <dir>/pack.def through fs and parses it. */
int Beu_Pack_Load(BeuPack *pack, const BeuFs *fs, const char *dir, BeuDiag *diag);

/* Resolves a reference to an existing file. kind: BEU_REF_*. Order: the pack folder, then the game folder
 * (chars/ for players, stages/ for stages: BEU_REF_STAGE). Returns 1 and writes the path (relative to the game folder), or 0. */
enum { BEU_REF_PLAYER = 0, BEU_REF_FILE = 1, BEU_REF_STAGE = 2, BEU_REF_ENEMY = 3, BEU_REF_PROP = 4, BEU_REF_ITEM = 5 };
/* ENEMY: enemies/<n>/<n>.def of the pack, then chars/. PROP: props/<n>/<n>.def, then chars/. ITEM: items/<n>.item of the pack. */
int Beu_ResolveRef(const BeuFs *fs, const char *pack_dir, const char *ref, int kind, char *out, size_t n);

/* A reference that could escape the game folder: absolute, drive letter, backslash tricks or ".." */
int Beu_PathIsUnsafe(const char *ref);

/* Checks that every file the manifest names exists. Adds errors for missing ones. Returns 1 when all were found. */
int Beu_Pack_Validate(const BeuPack *pack, const BeuFs *fs, BeuDiag *diag);

/* Lists beatemup/<name>/pack.def folders of a game folder. Packs that do not parse are still listed, with their errors in
 * diag (name falls back to the folder). Returns the count; `out` must hold BEU_MAX_PACKS. */
int Beu_Pack_Scan(BeuPack *out, const BeuFs *fs, BeuDiag *diag);

#endif
