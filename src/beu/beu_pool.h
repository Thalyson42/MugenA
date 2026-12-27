#ifndef MUGEN_BEU_POOL_H
#define MUGEN_BEU_POOL_H
/*
 * Beat 'em up mode: the enemy pool. Keeps the books of the enemy actors of a level: which slots exist (and of which enemy
 * kind), which are alive, the spawn requests waiting for their turn, the attack tokens and the random generator.
 *
 * The director (or an event) asks for spawns; the pool decides *when* an enemy may appear (delays between appearances,
 * the limit of living enemies, a free slot of that kind) and returns spawn commands; the engine glue turns a command into a
 * character in a slot. Pure C. The whole structure is plain integers with no pointers (ready for the rollback snapshot).
 */
#include "beu_ai.h"
#include "beu_level.h"

#define BEU_POOL_SLOTS 28
#define BEU_POOL_QUEUE 32
#define BEU_POOL_KINDS 16

enum { BEU_SLOT_FREE = 0, BEU_SLOT_ALIVE = 1 };

typedef struct BeuPoolSlot {
    int state;                      /* BEU_SLOT_* */
    int kind;                       /* enemy kind index, fixed when the slot is added */
    int wave;                       /* index of the wave that spawned it, -1 none */
    int dead_ticks;                 /* ticks since the engine reported it dead (0 = alive) */
    BeuAiBrain brain;
} BeuPoolSlot;

typedef struct BeuSpawnReq {
    int kind;
    int left;                       /* enemies still to appear */
    int wait;                       /* ticks until the next one */
    int interval;                   /* ticks between appearances */
    int point;                      /* spawn point 0..15 */
    int wave;                       /* wave index, -1 for an event */
    int from_kind;                  /* BEU_FROM_* */
    double fx, fy, fz;              /* BEU_FROM_POS, authored units */
} BeuSpawnReq;

typedef struct BeuSpawnCmd {
    int slot;
    int kind;
    int point;
    int wave;
    int from_kind;
    double fx, fy, fz;
    int jitter_x, jitter_z;         /* deterministic small offsets so a group does not stack */
    int z_roll;                     /* 0..99, for point 0 (random lane) */
} BeuSpawnCmd;

typedef struct BeuPool {
    unsigned rng;
    int max_alive;                  /* limit of living enemies at once (>= 1) */
    int slot_count;
    int alive;
    int dropped_requests;           /* requests refused because the queue was full (never expected) */
    BeuPoolSlot slot[BEU_POOL_SLOTS];
    int queue_count;
    BeuSpawnReq queue[BEU_POOL_QUEUE];
    BeuTokens tokens;
} BeuPool;

#define BEU_POOL_CMDS 8

typedef struct BeuPoolOut {
    int count;
    BeuSpawnCmd cmd[BEU_POOL_CMDS];
} BeuPoolOut;

void BeuPool_Init(BeuPool *p, unsigned seed, int max_alive, int tokens);
/* A new actor slot for enemy `kind`. Returns the slot index, -1 when the pool is full. */
int BeuPool_AddSlot(BeuPool *p, int kind);
/* Queues a spawn. count >= 1, interval in ticks between appearances, delay before the first. 1 = queued, 0 = queue full. */
int BeuPool_Request(BeuPool *p, int kind, int count, int delay, int interval, int point, int wave, int from_kind, double fx, double fy, double fz);
/* Advances one tick: may start spawns (written to out). Slots marked alive here stay so until Release. */
void BeuPool_Tick(BeuPool *p, BeuPoolOut *out);
/* The engine reports a slot's actor as defeated or gone. */
void BeuPool_Release(BeuPool *p, int slot);
/* Enemies not yet released + enemies still queued, overall and of one kind (-1 = all kinds). */
int BeuPool_Count(const BeuPool *p, int kind);
int BeuPool_Pending(const BeuPool *p, int kind);

#endif
