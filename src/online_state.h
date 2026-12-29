#ifndef MUGEN_ONLINE_STATE_H
#define MUGEN_ONLINE_STATE_H

/*
 * Capture / restore / hash of the mutable state of a running fight (GameVars, Player slots, their
 * allocated parts), for the rollback core (rollback.h).
 *
 * Save / Load work on the same device: pointers to objects that live for the whole match (characters,
 * animations, other players) are kept as they are; allocated parts that change during the fight
 * (targets, projectiles, AI tables and stage/effect playback) are copied and restored. The hash covers values only (no pointers), so it
 * is identical on both devices when the simulations agree.
 *
 * Active afterimage rings and screen PalFX are restored locally. Explods keep their live
 * sprite allocation and restore inline PalFX and remaps. Character Lua constants are
 * load-time data. Local console commands are excluded from the online simulation.
 */

#include <stddef.h>
#include <stdint.h>

enum {
    ONLINE_STATE_OK = 0,
    ONLINE_STATE_OVERFLOW = -1,    /* the buffer is too small: state grew past OnlineState_Reserve() */
    ONLINE_STATE_CORRUPT = -2,
    ONLINE_STATE_MISMATCH = -3     /* the match layout changed since the snapshot (player slots) */
};

struct ScreenLoop;
/* State a game mode keeps outside GameVars and the Player slots (the beat 'em up director, enemy pool and items). While
 * active() is non-zero the mode's bytes go into every snapshot, its hash is mixed into OnlineState_Hash, the players'
 * depth (pos.z, vel.z) is hashed and recovered, and the resync export carries the bytes. Without hooks, or while inactive,
 * nothing changes: snapshots, hashes and recovery words are exactly the ones of the plain fighting game. */
typedef struct OnlineModeHooks {
    int (*active)(void);
    size_t (*size)(void);                                           /* upper bound of save() */
    int (*save)(void *buf, size_t cap, size_t *written);            /* 0 ok */
    int (*load)(const void *buf, size_t len, int apply);            /* 0 ok; apply = 0 only checks the bytes */
    uint32_t (*hash)(void);
} OnlineModeHooks;
void OnlineState_SetModeHooks(const OnlineModeHooks *hooks);

/* The screen whose done / fade / tick counters the fight changes (they go into the snapshot too). */
void OnlineState_SetScreen(struct ScreenLoop *screen);

/* Upper bound for one snapshot of the current match, with room to grow. Call once the match is loaded. */
size_t OnlineState_Reserve(void);
/* Writes the snapshot into buf (cap bytes). Returns ONLINE_STATE_OK or a negative code. */
int OnlineState_Save(void *buf, size_t cap);
int OnlineState_SaveSized(void *buf, size_t cap, size_t *written);
int OnlineState_Load(const void *buf, size_t len);
/* Pointer-free recovery fields for the current protocol. The packet layer encodes each word. */
int OnlineState_Export(void *user, uint32_t *words, int capacity);
int OnlineState_Import(void *user, const uint32_t *words, int count);

/* Value-only diagnostics of the covered simulation fields; see docs/online/STATE_AUDIT.md. */
uint32_t OnlineState_Hash(void);

#endif
