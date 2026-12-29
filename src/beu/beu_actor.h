#ifndef MUGEN_BEU_ACTOR_H
#define MUGEN_BEU_ACTOR_H
/*
 * Beat 'em up mode: enemy actors in the running game. Glue between the pool/brain (beu_pool.c, beu_ai.c, pure) and the engine:
 * loads the enemy characters a level needs, keeps a Player for each possible simultaneous enemy in reserved slots at the top
 * of the helper range, puts them on the field when the pool says so, feeds the brain's keys to their input, and takes them
 * out when they have been defeated.
 *
 * Enemies are side 2 players (team index 1). They are not part of the round's team bookkeeping, so the round's KO rules do
 * not apply to them: the level director decides when the fight is over (stage 5 connects it to the match flow).
 */
#include "beu_level.h"

struct Player;

/* Reads and loads every enemy the level spawns (waves and events) and creates the pool actors. `pack_dir` as in Beu_ResolveRef.
 * Returns 1 when ready (also when the level spawns nothing). On failure the log says which file and why. */
int Beu_Actors_Build(const BeuLevel *lv, const char *pack_dir, int max_alive);
/* Gives the slots back to the helper range and frees the enemy characters. Safe to call at any time. */
void Beu_Actors_Free(void);
int Beu_Actors_Ready(void);

/* A spawn asked for by the director: by enemy name. wave may be NULL (event action). */
void Beu_Actors_Request(const BeuLvlWave *wave, const BeuLvlSpawn *spawn, const BeuLvlAction *action);
/* Once per tick: starts spawns, removes defeated enemies. */
void Beu_Actors_Tick(void);
/* Living enemies, including the ones queued to appear; all kinds when name is NULL. */
int Beu_Actors_NumEnemy(const char *name);
/* Points earned so far. */
int Beu_Actors_Score(void);

/* The life bars to draw: every living boss (lifebar = boss) and, for a few seconds, the enemy hit last (lifebar = small). */
typedef struct BeuBar {
    char name[BEU_NAME];
    int life, max;
    int boss;
} BeuBar;
int Beu_Actors_Bars(BeuBar *out, int max);

/* The lowest player index the enemies took; player_slots + 1 when there are none. The world objects (beu_world.c) go below it. */
int Beu_Actors_LowSlot(void);
/* Slot helpers shared with beu_world.c: the palette mask of a slot, and a slot given back to the helper range. */
void Beu_Actor_SetMask(struct Player *p, int n);
void Beu_Actor_RestoreSlot(int idx);
/* Percent of life the enemies spawn with (the pack rule life.mul, 10 to 1000; default 100). */
void Beu_Actors_SetLifeMul(int percent);
/* The engine's file access as a BeuFs, and the log of a diagnostics list (both used by beu_world.c). */
void Beu_EngineFs(BeuFs *fs);
void Beu_LogDiag(const BeuDiag *d);
/* Distinct item names the enemies of the level drop (filled up to max). */
int Beu_Actors_DropNames(char names[][BEU_NAME], int max);

/* Engine hooks. */
int Beu_Actor_Tick(struct Player *p);       /* Ai_Tick: runs the brain of an enemy actor; 1 when p is one */
int Beu_Actor_IsActor(const struct Player *p);
int Beu_Actor_Reserved(int index);          /* Helper_Create: this slot belongs to an enemy */

struct BeuIO;
/* Visits the enemy pool and the actors' bookkeeping for the rollback snapshot (beu_io.h). */
void Beu_Actors_Visit(struct BeuIO *io);

#endif
