#ifndef TOYSIM_H
#define TOYSIM_H
/* A small deterministic two-fighter simulation with the same kinds of state the real fight has:
 * projectiles, helpers, round transition, clock, camera and a random generator. */
#include <stdint.h>
#include <stddef.h>
#include "rollback.h"

enum { IN_LEFT = 1, IN_RIGHT = 2, IN_ATTACK = 4, IN_JUMP = 8, IN_HELPER = 16 };
#define TOY_MAX_PROJ 8
#define TOY_MAX_HELPER 4

typedef struct { int32_t x, y, vx, vy, life, state, state_time, cooldown, combo; } ToyFighter;
typedef struct { int32_t active, owner, x, vx, life; } ToyProj;
typedef struct { int32_t active, owner, x, timer; } ToyHelper;
typedef struct {
    ToyFighter f[2];
    ToyProj pr[TOY_MAX_PROJ];
    ToyHelper hp[TOY_MAX_HELPER];
    int32_t round, wins[2], round_state, round_timer, clock, cam_x, frame;
    uint32_t rng_lo, rng_hi;
} ToyState;

typedef struct {
    ToyState st;
    uint32_t effects;           /* "sounds" started */
    uint32_t effects_suppressed; /* effects the sim skipped because replay != 0 */
    uint32_t normal_steps;
    uint32_t replay_steps;
    int broken_save;            /* test hook: leave the projectiles out of the snapshot */
    int round_changes;          /* frames where the round number changed (reference run info) */
    int proj_frames;            /* frames that had a live projectile */
} Toy;

void Toy_Init(Toy *t);
void Toy_Step(Toy *t, const RbInput in[2], int replay);
uint32_t Toy_Hash(const ToyState *s);
RbInput Toy_Script(int player, int32_t frame);
RbCallbacks Toy_Callbacks(Toy *t);
#endif
