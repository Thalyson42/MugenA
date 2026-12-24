/* Rollback core, see rollback.h. */
#include "rollback.h"
#include <stdlib.h>
#include <string.h>

#define SLOT(f) ((f) % RB_INPUT_CAP)

int Rb_Init(RbSession *s, const RbCallbacks *cb, int local, int max_prediction, int delay)
{
    return Rb_InitGroup(s, cb, local, RB_PLAYERS, max_prediction, delay);
}

int Rb_InitGroup(RbSession *s, const RbCallbacks *cb, int local, int players, int max_prediction, int delay)
{
    int p, f;

    if (s == NULL || cb == NULL || cb->state_size == NULL || cb->save == NULL || cb->load == NULL ||
        cb->step == NULL || cb->hash == NULL || local < 0 || players < 1 || players > RB_MAX_PLAYERS || local >= players || max_prediction < 1 ||
        max_prediction > RB_MAX_SNAPSHOTS - 2 || delay < 0 || delay > max_prediction) {
        return RB_ERR_ARGS;
    }
    memset(s, 0, sizeof(*s));
    s->cb = *cb;
    s->local = local;
    s->players = players;
    s->max_prediction = max_prediction;
    s->delay = delay;
    s->state_size = cb->state_size(cb->user);
    s->scratch = s->state_size ? malloc(s->state_size) : NULL;
    if (!s->scratch) {
        return RB_ERR_ALLOC;
    }
    s->first_bad = -1;
    s->confirmed = -1;
    for (p = 0; p < s->players; p++) {
        s->received[p] = delay;
        for (f = 0; f < RB_INPUT_CAP; f++) {
            s->tag[p][f] = -1;
        }
    }
    for (f = 0; f < RB_HASH_CAP; f++) {
        s->hash_tag[f] = -1;
    }
    /* the first `delay` frames have no input for anybody: both peers use 0 */
    for (f = 0; f < delay; f++) {
        for (p = 0; p < s->players; p++) {
            s->input[p][SLOT(f)] = 0;
            s->known[p][SLOT(f)] = 1;
            s->tag[p][SLOT(f)] = f;
        }
    }
    s->next_local = delay;
    s->next_remote = delay;
    return RB_OK;
}

void Rb_Free(RbSession *s)
{
    if (s != NULL) {
        free(s->scratch);
        s->scratch = NULL;
        for (int i = 0; i < RB_MAX_SNAPSHOTS; ++i) {
            free(s->snap[i].data);
            s->snap[i].data = NULL;
        }
    }
}

int Rb_NeedsLocal(const RbSession *s)
{
    return s->next_local - s->frame <= s->delay;
}

int Rb_AddLocal(RbSession *s, RbInput in)
{
    int p = s->local;
    int32_t f = s->next_local;

    s->input[p][SLOT(f)] = in;
    s->known[p][SLOT(f)] = 1;
    s->tag[p][SLOT(f)] = f;
    s->next_local++;
    if (s->players == 1) s->next_remote = s->next_local; /* host vs CPU */
    return RB_OK;
}

int Rb_AddRemote(RbSession *s, int32_t frame, RbInput in)
{
    return Rb_AddPeer(s, 1 - s->local, frame, in);
}

int Rb_AddPeer(RbSession *s, int p, int32_t frame, RbInput in)
{
    if (p < 0 || p >= s->players || p == s->local || frame < 0) return RB_ERR_ARGS;
    int slot;

    if (frame < s->received[p]) {
        return RB_OK;   /* duplicate of an input already confirmed */
    }
    if (frame >= s->next_remote + RB_INPUT_CAP / 2) {
        return RB_ERR_TOO_NEW;
    }
    slot = SLOT(frame);
    if (s->known[p][slot] && s->tag[p][slot] == frame) {
        return RB_OK;   /* duplicate, out of order but already stored */
    }
    s->input[p][slot] = in;
    s->known[p][slot] = 1;
    s->tag[p][slot] = frame;
    if (frame < s->frame && s->used[p][slot] != in) {
        if (s->first_bad < 0 || frame < s->first_bad) {
            s->first_bad = frame;
        }
    }
    while (s->tag[p][SLOT(s->received[p])] == s->received[p] && s->known[p][SLOT(s->received[p])])
        ++s->received[p];
    s->next_remote = s->received[p];
    for (int i = 0; i < s->players; ++i)
        if (i != s->local && s->received[i] < s->next_remote) s->next_remote = s->received[i];
    return RB_OK;
}

int Rb_GetLocal(const RbSession *s, int32_t frame, RbInput *out)
{
    int p = s->local;
    int slot = SLOT(frame);

    if (frame < 0 || frame >= s->next_local || s->tag[p][slot] != frame || !s->known[p][slot]) {
        return 0;
    }
    *out = s->input[p][slot];
    return 1;
}

static void Rb_Collect(RbSession *s, int32_t f, RbInput out[RB_MAX_PLAYERS])
{
    int p;

    for (p = 0; p < s->players; p++) {
        int slot = SLOT(f);
        if (s->known[p][slot] && s->tag[p][slot] == f) {
            out[p] = s->input[p][slot];
        } else {
            /* prediction: the newest confirmed input of that player repeated */
            int32_t last = s->received[p] - 1;
            out[p] = (last >= 0 && s->known[p][SLOT(last)] && s->tag[p][SLOT(last)] == last) ? s->input[p][SLOT(last)] : 0;
        }
        s->used[p][slot] = out[p];
    }
}

static int Rb_SaveFrame(RbSession *s, int32_t frame)
{
    int slot = frame % RB_MAX_SNAPSHOTS;
    size_t used = 0;
    if (s->snap[slot].capacity) {
        used = s->cb.save(s->cb.user, s->snap[slot].data, s->snap[slot].capacity);
        if (used && used <= s->snap[slot].capacity) {
            s->snap[slot].size = used;
            s->snap[slot].frame = frame;
            return 1;
        }
        if (s->snap[slot].capacity == s->state_size) return 0;
    }
    used = s->cb.save(s->cb.user, s->scratch, s->state_size);
    if (!used || used > s->state_size) return 0;
    if (used > s->snap[slot].capacity) {
        size_t headroom = used / 4;
        size_t capacity = headroom < s->state_size - used ? used + headroom : s->state_size;
        uint8_t *data = realloc(s->snap[slot].data, capacity);
        if (!data) return 0;
        s->snap[slot].data = data;
        s->snap[slot].capacity = capacity;
    }
    memcpy(s->snap[slot].data, s->scratch, used);
    s->snap[slot].size = used;
    s->snap[slot].frame = frame;
    return 1;
}

static int Rb_LoadFrame(RbSession *s, int32_t frame)
{
    int slot = frame % RB_MAX_SNAPSHOTS;
    if (s->snap[slot].frame == frame && s->snap[slot].size &&
        s->cb.load(s->cb.user, s->snap[slot].data, s->snap[slot].size)) return 1;
    s->snapshot_failed = 1;
    return 0;
}

static int Rb_RunFrame(RbSession *s, int32_t f, int replay)
{
    RbInput in[RB_MAX_PLAYERS];
    int h = f % RB_HASH_CAP;

    if (!Rb_SaveFrame(s, f)) {
        s->snapshot_failed = 1;
        return 0;
    }
    Rb_Collect(s, f, in);
    s->cb.step(s->cb.user, in, replay);
    if (s->export_state && replay && f == s->export_frame)
        s->exported_count = s->export_state(s->cb.user, s->exported, sizeof(s->exported) / sizeof(s->exported[0]));
    s->hash_tag[h] = f;
    s->hash_val[h] = s->cb.hash(s->cb.user);
    return 1;
}

static void Rb_UpdateConfirmed(RbSession *s)
{
    int32_t c = s->next_remote;

    if (s->next_local < c) {
        c = s->next_local;
    }
    if (s->frame < c) {
        c = s->frame;
    }
    if (s->first_bad < 0 && c - 1 > s->confirmed) {
        s->confirmed = c - 1;
    }
}

static int ReplayFrom(RbSession *s, int32_t first)
{
    int32_t f, depth = s->frame - first;

    for (f = first; f < s->frame; f++) {
        if (!Rb_RunFrame(s, f, 1)) return 0;
        if ((s->finished && s->finished(s->cb.user)) ||
            (f + 1 >= s->next_remote && s->needs_confirmed && s->needs_confirmed(s->cb.user))) {
            /* Discard speculative frames after the corrected ending. */
            for (int32_t i = f + 1; i < s->frame; ++i)
                s->hash_tag[i % RB_HASH_CAP] = -1;
            s->frame = f + 1;
            depth = s->frame - first;
            break;
        }
    }
    s->stats.rollbacks++;
    s->stats.last_from = first;
    s->stats.last_to = s->frame - 1;
    s->stats.frames_replayed += (uint32_t)depth;
    if ((uint32_t)depth > s->stats.max_depth) {
        s->stats.max_depth = (uint32_t)depth;
    }
    s->first_bad = -1;
    return 1;
}

int Rb_Recover(RbSession *s, int32_t checkpoint, int32_t target)
{
    if (checkpoint < s->history_start - 1 || checkpoint < 0 || checkpoint >= target || target > s->confirmed) return 0;
    int32_t first = checkpoint + 1;
    if (s->frame - first > RB_MAX_SNAPSHOTS) return 0;
    for (int32_t f = first; f <= target; ++f) {
        for (int player = 0; player < s->players; ++player) {
            if (s->tag[player][SLOT(f)] != f || !s->known[player][SLOT(f)]) return 0;
        }
    }
    uint32_t expected;
    if (!Rb_FrameHash(s, checkpoint, &expected)) return 0;
    if (!Rb_LoadFrame(s, first)) return 0;
    if (s->cb.hash(s->cb.user) != expected) return 0;
    s->export_frame = target;
    s->exported_count = 0;
    int replayed = ReplayFrom(s, first);
    s->export_frame = -1;
    if (!replayed) return 0;
    if (s->frame <= s->confirmed) return 0;
    Rb_UpdateConfirmed(s);
    return 1;
}

/* Host: the portable state after `frame`, taken from the snapshot instead of from a replay, so it also works
 * when the checkpoint before it is gone (a Turns fighter change drops the older snapshots). The simulation
 * is replayed back to the present afterwards. Returns 1 with exported_count set. */
int Rb_ExportFrame(RbSession *s, int32_t frame)
{
    if (!s->export_state || frame < s->history_start - 1 || frame < 0 || frame > s->confirmed || frame >= s->frame ||
        s->frame - frame - 1 > RB_MAX_SNAPSHOTS) return 0;
    int32_t next = frame + 1;
    s->exported_count = 0;
    if (next < s->frame && !Rb_LoadFrame(s, next)) return 0;
    int count = s->export_state(s->cb.user, s->exported, sizeof(s->exported) / sizeof(s->exported[0]));
    if (next < s->frame && !ReplayFrom(s, next)) return 0;
    if (s->frame <= s->confirmed) return 0;
    Rb_UpdateConfirmed(s);
    s->exported_count = count;
    return count > 0;
}

/* Called only while simulation is stopped for recovery. On failure the
 * session ends, so a partially corrected timeline can never resume. */
int Rb_ApplyHostState(RbSession *s, int32_t frame, uint32_t expected, const uint32_t *words, int count)
{
    if (!s->import_state || frame < s->history_start - 1 || frame < 0 || frame > s->confirmed || frame >= s->frame ||
        s->frame - frame - 1 > RB_MAX_SNAPSHOTS || !words || count <= 0) return 0;
    int32_t next = frame + 1;
    if (next < s->frame && !Rb_LoadFrame(s, next)) return 0;
    if (!s->import_state(s->cb.user, words, count) || s->cb.hash(s->cb.user) != expected) return 0;
    s->hash_val[frame % RB_HASH_CAP] = expected;
    if (next < s->frame && !ReplayFrom(s, next)) return 0;
    if (s->frame <= s->confirmed) return 0;
    Rb_UpdateConfirmed(s);
    return 1;
}

int Rb_Advance(RbSession *s)
{
    if (s->snapshot_failed) return RB_ERR_SNAPSHOT;
    if (s->first_bad >= 0 &&
        (!Rb_LoadFrame(s, s->first_bad) || !ReplayFrom(s, s->first_bad))) return RB_ERR_SNAPSHOT;
    /* Process corrections first. While the last frame is speculative,
     * keep receiving inputs without moving the confirmation target. */
    if ((s->finished && s->finished(s->cb.user)) ||
        (s->frame >= s->next_remote && s->needs_confirmed && s->needs_confirmed(s->cb.user)) ||
        s->frame - s->next_remote >= s->max_prediction || s->frame >= s->next_local) {
        s->stats.stalls++;
        Rb_UpdateConfirmed(s);
        return RB_STALL;
    }
    if (!Rb_RunFrame(s, s->frame, 0)) return RB_ERR_SNAPSHOT;
    s->frame++;
    Rb_UpdateConfirmed(s);
    return RB_OK;
}

int Rb_FrameHash(const RbSession *s, int32_t frame, uint32_t *hash)
{
    int h = frame % RB_HASH_CAP;

    if (frame < 0 || s->hash_tag[h] != frame) {
        return 0;
    }
    *hash = s->hash_val[h];
    return 1;
}
