#ifndef MUGEN_ROLLBACK_H
#define MUGEN_ROLLBACK_H

/*
 * Rollback core for the online modes.
 *
 * Pure C, no engine dependency: the fight is reached through RbCallbacks, so the same code
 * runs over the real engine (adapter) and over the host test simulation (tests/rollback).
 *
 * Model
 *  - frame N is the Nth simulation step. snapshot[N] is the state BEFORE step N runs.
 *  - Every player has an input per frame, either confirmed (real) or predicted (the remote
 *    player's last confirmed input repeated).
 *  - When a confirmed remote input differs from what was predicted for an already simulated
 *    frame, the session restores the snapshot of the first wrong frame and re-runs up to the
 *    current frame (step called with replay = 1 so sounds / external effects are skipped).
 *  - The simulation never gets more than max_prediction frames ahead of the last confirmed
 *    remote frame (it stalls instead), so the history can always repair a misprediction.
 */

#include <stddef.h>
#include <stdint.h>

#define RB_PLAYERS 2
#define RB_MAX_PLAYERS 8
#define RB_INPUT_CAP 256        /* input history per player (frames) */
#define RB_RECOVERY_WORDS 32768   /* portable host state, with 16-bit counts and offsets on the wire */
#define RB_MAX_SNAPSHOTS 32     /* snapshots that can be reached (frames of history) */
#define RB_DELTA_KEY 8          /* delta snapshots: a full snapshot every 8 frames, the others store only the changes */
#define RB_SNAP_RING (RB_MAX_SNAPSHOTS + RB_DELTA_KEY) /* ring size with deltas: keeps the full snapshot of the oldest frame */
#define RB_HASH_CAP 256         /* per-frame hash history */
#define RB_HASH_PERIOD 16       /* sparse hashing: checkpoints are frames f with f % 16 == 0 or == 15 */
#define RB_IS_CHECKPOINT_FRAME(f) (((f) & (RB_HASH_PERIOD - 1)) == 0 || ((f) & (RB_HASH_PERIOD - 1)) == RB_HASH_PERIOD - 1)

typedef uint16_t RbInput;       /* bit mask, meaning is up to the adapter */

enum RbStatus {
    RB_OK = 0,
    RB_STALL = 1,               /* waiting for remote input: do not advance this tick */
    RB_ERR_ARGS = -1,
    RB_ERR_TOO_OLD = -2,        /* remote input older than the input history: ignored */
    RB_ERR_TOO_NEW = -3,        /* input too far in the future: ignored */
    RB_ERR_ALLOC = -4,
    RB_ERR_SNAPSHOT = -5
};

typedef struct RbCallbacks {
    void *user;
    /* Maximum snapshot size in bytes for this match. */
    size_t (*state_size)(void *user);
    /* Save returns the bytes used. A short buffer may be retried with the
     * maximum capacity, so saving must leave the live state untouched. */
    size_t (*save)(void *user, void *buf, size_t capacity); /* 0 on failure */
    int (*load)(void *user, const void *buf, size_t size); /* nonzero on success */
    /* Advance exactly one frame. replay != 0: re-execution after a rollback, so the adapter must
     * not start sounds or other external effects. */
    void (*step)(void *user, const RbInput inputs[RB_PLAYERS], int replay);
    /* Hash of the whole simulated state (used to find the first divergent frame). */
    uint32_t (*hash)(void *user);
} RbCallbacks;

typedef struct RbStats {
    uint32_t rollbacks;         /* number of times a rollback happened */
    uint32_t frames_replayed;   /* frames re-executed in total */
    uint32_t max_depth;         /* deepest rollback, in frames */
    uint32_t stalls;            /* ticks in which the session waited for the remote */
    int32_t last_from;          /* first / last frame re-executed by the latest rollback */
    int32_t last_to;
} RbStats;

/* Optional timing of the phases of a frame (set RbSession.clock_us), for measuring on real devices. */
enum { RB_PERF_SAVE, RB_PERF_LOAD, RB_PERF_STEP, RB_PERF_HASH, RB_PERF_ADVANCE, RB_PERF_COUNT };
typedef struct RbPerf {
    uint32_t count[RB_PERF_COUNT];
    uint64_t total_us[RB_PERF_COUNT];
    uint32_t max_us[RB_PERF_COUNT];
    uint32_t over_budget;       /* Rb_Advance calls (including their rollback) that took more than 16.6 ms */
} RbPerf;

typedef struct RbSession {
    RbCallbacks cb;
    /* Optional predicate on snapshot state. A late correction can undo
     * a predicted ending, or move it earlier during replay. */
    int (*finished)(void *user);
    /* Turns unloads defeated fighters. Wait for actual inputs at round
     * boundaries and reject snapshots from the previous allocation. */
    int (*needs_confirmed)(void *user);
    int32_t history_start;
    /* Nonzero: hash only RB_IS_CHECKPOINT_FRAME frames (the only ones the protocols compare), which is 1/8 of the
     * hashing work, and replays hash the same frames. Rb_FrameHash then fails for the other frames. */
    int hash_sparse;
    uint32_t (*clock_us)(void);     /* monotonic microseconds; NULL disables timing */
    RbPerf perf;
    /* Optional portable values at a replayed checkpoint. Native snapshots
     * never leave the process. Only the host installs the export hook. */
    int (*export_state)(void *user, uint32_t *words, int capacity);
    int (*import_state)(void *user, const uint32_t *words, int count);
    int32_t export_frame;
    uint32_t exported[RB_RECOVERY_WORDS]; /* portable fields, reused for receive on the guest */
    int exported_count;
    int local, players;
    int32_t received[RB_MAX_PLAYERS]; /* first missing frame per remote seat */
    int max_prediction;         /* frames the simulation may run ahead of the remote */
    int delay;                  /* local input delay in frames */
    size_t state_size;
    uint8_t *scratch;
    struct {
        uint8_t *data;
        size_t size, capacity;
        int32_t frame;
        size_t raw_size;        /* bytes of the state once decoded */
        int delta;              /* 1: only the changes since frame - 1 are stored */
    } snap[RB_SNAP_RING];
    /* Delta snapshots (set right after init, before the first frame). A frame is stored as the byte differences
     * from the previous frame, with a full copy every RB_DELTA_KEY frames. Memory drops by an order of magnitude
     * for fights with many fighters and helpers, where almost every byte is unchanged between frames. */
    int delta_snapshots;
    uint8_t *prev, *work;
    size_t prev_size;
    int32_t prev_frame;
    size_t peak_used;           /* largest state saved so far (the working buffers are only touched up to this size) */
    int snapshot_failed;
    int32_t frame;              /* next frame to simulate */
    int32_t first_bad;          /* earliest simulated frame with a wrong prediction, -1 none */
    int32_t next_local;         /* first frame without local input */
    int32_t next_remote;        /* first frame without confirmed remote input (contiguous) */
    RbInput input[RB_MAX_PLAYERS][RB_INPUT_CAP];
    uint8_t known[RB_MAX_PLAYERS][RB_INPUT_CAP];    /* 1 confirmed */
    int32_t tag[RB_MAX_PLAYERS][RB_INPUT_CAP];      /* frame stored in the slot, -1 empty */
    RbInput used[RB_MAX_PLAYERS][RB_INPUT_CAP];     /* input the simulation used for the frame */
    int32_t hash_tag[RB_HASH_CAP];
    uint32_t hash_val[RB_HASH_CAP];             /* state hash AFTER the frame ran */
    int32_t confirmed;          /* last frame whose inputs are all confirmed and hash final, -1 none */
    RbStats stats;
} RbSession;

/* local = index of the player controlled here. delay = local input delay (0..max_prediction),
 * must be the same on both peers. Returns RB_OK or RB_ERR_*. */
int Rb_Init(RbSession *s, const RbCallbacks *cb, int local, int max_prediction, int delay);
int Rb_InitGroup(RbSession *s, const RbCallbacks *cb, int local, int players, int max_prediction, int delay);
int Rb_AddPeer(RbSession *s, int player, int32_t frame, RbInput in);
void Rb_Free(RbSession *s);

/* 1 when the session wants the local input of this tick. Then read the controls once and call
 * Rb_AddLocal(s, in): it is stored for frame next_local (= the current frame + delay). */
int Rb_NeedsLocal(const RbSession *s);
int Rb_AddLocal(RbSession *s, RbInput in);

/* A remote input arrived (duplicates, reordering and late arrival are fine). */
int Rb_AddRemote(RbSession *s, int32_t frame, RbInput in);

/* Run one tick: roll back and re-run if needed, then simulate one new frame.
 * Returns RB_OK, RB_STALL or RB_ERR_SNAPSHOT. */
int Rb_Advance(RbSession *s);

/* Restore the state after a matched checkpoint and replay to the current
 * horizon. The comparison target must have confirmed inputs on both sides. */
int Rb_ApplyHostState(RbSession *s, int32_t frame, uint32_t expected, const uint32_t *words, int count);
int Rb_Recover(RbSession *s, int32_t checkpoint, int32_t target);
int Rb_ExportFrame(RbSession *s, int32_t frame);

/* Local inputs [from, next_local) available for sending, and the next remote frame wanted. */
int Rb_GetLocal(const RbSession *s, int32_t frame, RbInput *out);
static inline int32_t Rb_NextRemote(const RbSession *s) { return s->next_remote; }

/* Hash of the state after `frame` finished, valid only if it is still in the hash history. */
int Rb_FrameHash(const RbSession *s, int32_t frame, uint32_t *hash);
/* Bytes held by the snapshot ring and its scratch buffer. */
size_t Rb_MemoryBytes(const RbSession *s);
/* Copies the timing counters and clears them. */
void Rb_PerfTake(RbSession *s, RbPerf *out);
/* Newest frame whose hash can be compared with the remote peer's (all inputs confirmed). */
static inline int32_t Rb_ConfirmedFrame(const RbSession *s) { return s->confirmed; }

#endif
