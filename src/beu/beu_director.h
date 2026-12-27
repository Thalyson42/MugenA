#ifndef MUGEN_BEU_DIRECTOR_H
#define MUGEN_BEU_DIRECTOR_H
/*
 * Beat 'em up mode: the director runs a level. Once per game tick the engine gives it the state of the world (heroes, camera,
 * living enemies) and it answers with the camera rules for this tick and a short list of things the engine must do (spawn
 * enemies, play a cinematic, change the music, ...). It never touches the game itself.
 *
 * Pure C. BeuDirector holds only integers and flags (no pointers, no strings), so it can be saved and restored whole by the
 * rollback code later; the level it follows is given at every call and is read-only. Everything is deterministic.
 *
 * Positions are in the level's authored units. The engine converts game units to authored units before calling Tick.
 */
#include "beu_level.h"

#define BEU_DIR_ACTIONS 24

typedef struct BeuDirector {
    int started;
    int section;                    /* index in level->section */
    int section_time;               /* frames; 0 on the first tick of a section */
    int level_time;
    int lock;                       /* effective lock (a "lock" action may change it) */
    int has_bound;
    int bound_x0, bound_x1;         /* effective camera limits */
    int cam_floor;                  /* highest left edge seen, used when the level has scrollback = 0 */
    int var[BEU_LEVEL_VARS];
    int done;                       /* the level has ended */
    int game_over;
    unsigned char wave_fired[BEU_LVL_WAVES];
    unsigned char event_fired[BEU_LVL_EVENTS];
} BeuDirector;

typedef struct BeuDirIn {
    int hero_count;
    int hero_x_min, hero_x_max;     /* authored units; ignored when hero_count = 0 */
    int camera_x;                   /* left edge of the screen */
    int num_enemy;                  /* living enemies */
    int (*named_enemies)(void *user, const char *name);
    void *user;
} BeuDirIn;

typedef struct BeuDirAction {
    int kind;                       /* BEU_ACT_*; BEU_ACT_SPAWN carries a wave or event spawn request */
    const BeuLvlAction *action;     /* the event action, or NULL for a wave spawn */
    const BeuLvlWave *wave;         /* the wave a spawn comes from, else NULL */
    const BeuLvlSpawn *spawn;       /* wave spawn line */
    int a;                          /* BEU_ACT_SETVAR/GIVEITEM... not used; BEU_ACT_SPAWN: count */
} BeuDirAction;

typedef struct BeuDirOut {
    int lock;
    int has_bound;
    int bound_x0, bound_x1;
    int go;                         /* show the "GO" arrow: free to advance, nothing left to fight */
    int section_changed;            /* the section changed this tick (the engine may freeze or free the camera) */
    int level_done;
    int game_over;
    int action_count;
    BeuDirAction action[BEU_DIR_ACTIONS];
    int spawn_requested;            /* enemies requested this tick (they count as alive when the section is judged) */
    int actions_dropped;            /* requests lost because the list was full (never expected) */
} BeuDirOut;

void BeuDirector_Init(BeuDirector *d, const BeuLevel *lv);
/* One tick. `out` is cleared first. After level_done / game_over, Tick keeps returning the same final state. */
void BeuDirector_Tick(BeuDirector *d, const BeuLevel *lv, const BeuDirIn *in, BeuDirOut *out);

#endif
