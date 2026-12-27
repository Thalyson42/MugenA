#ifndef MUGEN_BEU_LEVEL_H
#define MUGEN_BEU_LEVEL_H
/*
 * Beat 'em up mode: level.def (docs/beatemup/FORMAT.md). A level is a list of sections; each has waves that spawn enemies, and
 * named events that run a short, closed list of actions. This module only reads and checks the file. Pure C.
 *
 * Positions and bounds stay in the units the author wrote (the level's stage units, like the stage's own .def); the engine
 * converts them when it runs the level.
 */
#include "beu_expr.h"
#include "beu_fs.h"
#include "beu_pack.h"

#define BEU_LVL_SECTIONS 32
#define BEU_LVL_WAVES 96
#define BEU_LVL_SPAWNS 8
#define BEU_LVL_EVENTS 32
#define BEU_LVL_ACTIONS 8
#define BEU_LVL_PROPS 64
#define BEU_LVL_ITEMS 64
#define BEU_LVL_ID 32
#define BEU_LVL_SPAWN_NAMES 32      /* distinct enemy, item and prop names the validator remembers, each */

enum { BEU_FROM_RIGHT = 0, BEU_FROM_LEFT, BEU_FROM_TOP, BEU_FROM_DOOR, BEU_FROM_POS };

typedef struct BeuLvlFrom {
    int kind;                       /* BEU_FROM_* */
    char door[BEU_LVL_ID];          /* BEU_FROM_DOOR */
    double x, y, z;                 /* BEU_FROM_POS */
} BeuLvlFrom;

typedef struct BeuLvlSection {
    int number;
    int line;
    int lock;
    int has_bound;
    double bound_x0, bound_x1;
    int has_belt;                   /* optional z range for this section, replaces the stage's */
    double belt_zmin, belt_zmax;
    int has_clear;
    BeuExpr clear;
    int next;                       /* section number, 0 = the level ends */
    int next_line;
} BeuLvlSection;

typedef struct BeuLvlSpawn {
    char enemy[BEU_NAME];
    int count;
    int point;                      /* spawn point index, used by pack/stage rules in stage 3 */
    int line;
} BeuLvlSpawn;

typedef struct BeuLvlWave {
    char name[BEU_LVL_ID];          /* "1.2" */
    int section;                    /* number of the section it belongs to */
    int line;
    int has_when;
    BeuExpr when;                   /* default: on the first tick of the section */
    int spawn_count;
    BeuLvlSpawn spawn[BEU_LVL_SPAWNS];
    int delay;                      /* frames between appearances */
    BeuLvlFrom from;
    char drop_item[BEU_NAME];
    int drop_chance;
    char event[BEU_LVL_ID];         /* named [Event] fired when the wave starts */
} BeuLvlWave;

enum {
    BEU_ACT_CINEMATIC = 1, BEU_ACT_LOCK, BEU_ACT_BOUND, BEU_ACT_SPAWN, BEU_ACT_SETVAR, BEU_ACT_BGM, BEU_ACT_MESSAGE,
    BEU_ACT_ENDLEVEL, BEU_ACT_GAMEOVER, BEU_ACT_GIVEITEM, BEU_ACT_SHAKE, BEU_ACT_PALFX
};

typedef struct BeuLvlAction {
    int kind;                       /* BEU_ACT_* */
    int line;
    char text[BEU_PATH];            /* cinematic/bgm path, message text, item, enemy name */
    double d[4];                    /* numbers, per kind (see FORMAT.md) */
    BeuLvlFrom from;                /* BEU_ACT_SPAWN */
    BeuExpr expr;                   /* BEU_ACT_SETVAR value */
} BeuLvlAction;

typedef struct BeuLvlEvent {
    char name[BEU_LVL_ID];
    int line;
    int has_when;
    BeuExpr when;                   /* without it the event only runs when a wave names it */
    int action_count;
    BeuLvlAction action[BEU_LVL_ACTIONS];
} BeuLvlEvent;

typedef struct BeuLvlProp {
    char def[BEU_PATH];
    double x, y, z;
    char drop_item[BEU_NAME];
    int drop_chance;
    int line;
} BeuLvlProp;

typedef struct BeuLvlItem {
    char item[BEU_NAME];
    double x, y, z;
    int line;
} BeuLvlItem;

typedef struct BeuLevel {
    char file[BEU_PATH];
    char name[BEU_NAME];
    char stage[BEU_PATH];
    int stage_line;
    char bgm[BEU_PATH];
    int bgm_line;
    int bgmvolume;                  /* 0..100 */
    char intro[BEU_PATH];
    int intro_line;
    char outro[BEU_PATH];
    int outro_line;
    int has_start;
    double start_x, start_y, start_z;
    int scrollback;                 /* 1 (default): the camera may go back; 0: it never moves left */
    int section_count;
    BeuLvlSection section[BEU_LVL_SECTIONS];
    int wave_count;
    BeuLvlWave wave[BEU_LVL_WAVES];
    int event_count;
    BeuLvlEvent event[BEU_LVL_EVENTS];
    int prop_count;
    BeuLvlProp prop[BEU_LVL_PROPS];
    int item_count;
    BeuLvlItem item[BEU_LVL_ITEMS];
} BeuLevel;

/* Parses level.def text. Fills what it can; errors in diag. Returns 1 when there were no errors (warnings allowed). */
int Beu_Level_Parse(BeuLevel *lv, const char *text, size_t len, const char *file, BeuDiag *diag);
/* Reads `path` through fs and parses it. */
int Beu_Level_Load(BeuLevel *lv, const BeuFs *fs, const char *path, BeuDiag *diag);
/* Checks that the files the level names exist (stage, bgm, intro/outro, cinematics, props, enemies and their [BeatEmUp] section). `pack_dir` as in Beu_ResolveRef. */
int Beu_Level_Validate(const BeuLevel *lv, const BeuFs *fs, const char *pack_dir, BeuDiag *diag);

/* The index of the section with this number, or -1. */
int Beu_Level_FindSection(const BeuLevel *lv, int number);
int Beu_Level_FindEvent(const BeuLevel *lv, const char *name);

#endif
