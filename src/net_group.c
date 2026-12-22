/* Star session for 3..8 devices. A normal HELLO gets a directed room
 * announcement. Two-device hosts continue to use netplay.c throughout.
 * Only the host receives from multiple endpoints. All messages are
 * absolute, repeated snapshots, ordered per sender and match generation. */
#include "netplay.h"
#include <string.h>

enum { WAIT = 1, PICK, CONFIG, READY, START, INPUT, VOTE, ERROR, LEAVE };
enum { HEADER = 24, PICK_BYTES = 26, ROWS = 24 };
_Static_assert(HEADER + 16 + ROWS*RB_MAX_PLAYERS*2 <= NP_MAX_PACKET, "group input packet");
_Static_assert(HEADER + PICK_BYTES*RB_MAX_PLAYERS <= NP_MAX_PACKET, "group selection packet");

static void Put(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8*i));
}
static uint32_t Get(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}
static unsigned Full(const NpGroup *g) { return (1u << g->count) - 1; }
static uint32_t Next(uint32_t id) { return id == UINT32_MAX ? 1 : id + 1; }

void NpGroup_Host(NpSession *s, int count, NpRoutes routes)
{
    if (count == 2) return;
    if (!s->is_host || count < 3 || count > Np_Seats(s->cfg.mode) || !routes.send || !routes.recv) {
        s->state = NP_DISCONNECTED;
        return;
    }
    s->group = (NpGroup){ .count = count, .routes = routes, .members = 1 };
}

int NpGroup_Welcome(NpSession *s, const uint8_t *b, int n, uint32_t now)
{
    if (s->is_host || !s->selection || s->session_id || s->state != NP_CONNECTING ||
        n < HEADER || b[0] != 'M' || b[1] != 'G' || b[2] != NP_PROTO_VERSION ||
        (b[3] != WAIT && b[3] != PICK) || !Get(b+4) || !b[8] || b[8] >= b[9] ||
        b[9] < 3 || b[10] > NP_LAST_MODE || b[9] > Np_Seats(b[10])) return 0;
    s->group = (NpGroup){ .count = b[9], .seat = b[8], .members = b[11] };
    s->cfg.mode = b[10];
    s->session_id = Get(b+4);
    s->out_pending = 0;
    s->last_recv_ms = s->group.last[0] = now;
    s->state = NP_HOST_WAITING;
    return 1;
}

/* The first players on each side choose the remaining unoccupied slots.
 * In Turns their device takes control again for those later rounds. */
int NpGroup_PickCount(const NpSession *s, int seat)
{
    if (s->lineup.active) {
        int picks = 0;
        for (int i = 0; i < Np_Seats(s->cfg.mode); ++i)
            picks += s->lineup.picker[i] == seat;
        return picks;
    }
    int count = 1;
    if (seat < 2)
        for (int i = s->group.count; i < Np_Seats(s->cfg.mode); ++i)
            count += (i & 1) == seat;
    return count;
}

int NpGroup_Locked(const NpSession *s)
{
    for (int i = 0; i < s->group.count; ++i)
        if (!s->group.picks[i].locked) return 0;
    return 1;
}

static void Encode(uint8_t *b, const NpPick *p)
{
    Put(b, p->fighter);
    b[4] = p->palette; b[5] = p->locked; b[6] = p->selected;
    Put(b+7, p->vote);
    for (int j = 0; j < 3; ++j) {
        Put(b+11+5*j, p->previous[j]);
        b[15+5*j] = p->colors[j];
    }
}

static int Decode(NpPick *p, const uint8_t *b, int count)
{
    NpPick v = { .fighter = Get(b), .palette = b[4], .locked = b[5],
                 .selected = b[6], .vote = Get(b+7) };
    if (v.selected >= count || v.palette > 12 || v.locked > 1 || (v.vote && !v.locked) ||
        (v.locked && (!v.palette || !v.fighter || v.selected+1 != count))) return 0;
    for (int j = 0; j < v.selected; ++j) {
        v.previous[j] = Get(b+11+5*j);
        v.colors[j] = b[15+5*j];
        if (!v.previous[j] || !v.colors[j] || v.colors[j] > 12) return 0;
    }
    *p = v;
    return 1;
}

/* Reconstruct the two team lists used by the engine's content verifier. */
int NpGroup_Assemble(NpSession *s)
{
    NpGroup *g = &s->group;
    if (!g->count || !NpGroup_Locked(s)) return 0;
    for (int i = 0; i < g->count; ++i)
        if ((Np_VotesForStage(s->cfg.mode) && !g->picks[i].vote) ||
            g->picks[i].selected + 1 != NpGroup_PickCount(s, i)) return 0;
    int used[8] = {0};
    uint32_t vote = g->picks[s->cfg.seed % g->count].vote;
    memset(s->picks, 0, sizeof(s->picks));
    for (int i = 0; i < Np_Seats(s->cfg.mode); ++i) {
        int owner = s->lineup.active ? s->lineup.picker[i] : (i < g->count ? i : i & 1);
        NpPick *src = &g->picks[owner], *dst = &s->picks[i & 1];
        int k = s->lineup.active ? s->lineup.ordinal[i] : used[owner]++;
        if (i >= 2) {
            dst->previous[dst->selected] = dst->fighter;
            dst->colors[dst->selected++] = dst->palette;
        }
        dst->fighter = k < src->selected ? src->previous[k] : src->fighter;
        dst->palette = k < src->selected ? src->colors[k] : src->palette;
        dst->locked = 1;
        dst->vote = vote;
    }
    if (s->is_host && s->auto_delay && s->cfg.max_prediction >= 4)
        s->cfg.delay = s->stats.rtt_ms <= 45 ? 2 : s->stats.rtt_ms <= 85 ? 3 : 4;
    return 1;
}

static void Restart(NpSession *s, uint32_t now)
{
    NpGroup *g = &s->group;
    int select = s->reselect;
    *g = (NpGroup){ .routes = g->routes, .count = g->count, .seat = g->seat,
                    .members = Full(g), .sent = now - 100 };
    for (int i = 0; i < g->count; ++i) g->last[i] = now;
    s->session_id = Next(s->session_id);
    s->cfg.seed = s->cfg.seed * 1664525u + 1013904223u;
    s->accepted = s->peer_accepted = s->peer_ts_valid = s->reselect = s->stalled = 0;
    s->last_cp_checked = -1;
    s->next_match_hash = 0;
    s->state = select ? NP_SELECT : NP_PLAYING;
}

/* A client repeats its own unacknowledged commands. The host forwards
 * complete rows only, independently from the oldest row each guest needs. */
static int WriteInputs(NpSession *s, int dest, uint8_t *p)
{
    RbSession *rb = s->rb;
    int begin = s->group.ack[dest], end = rb->next_local;
    if (s->is_host && end > rb->next_remote) end = rb->next_remote;
    if (begin < rb->delay) begin = rb->delay;
    if (begin > end) begin = end;
    if (end > begin + ROWS) end = begin + ROWS;
    Put(p, s->is_host ? rb->received[dest] : rb->next_remote);
    Put(p+4, begin);
    int cp = (rb->confirmed + 1) / NP_CHECKPOINT_EVERY * NP_CHECKPOINT_EVERY - 1;
    uint32_t hash = 0;
    if (cp >= 0 && !Rb_FrameHash(rb, cp, &hash)) cp = -1;
    Put(p+8, cp+1); Put(p+12, hash);
    int len = 16;
    for (int f = begin; f < end; ++f)
        for (int i = 0; i < rb->players; ++i) {
            if (!s->is_host && i != rb->local) continue;
            RbInput v = rb->input[i][f % RB_INPUT_CAP];
            p[len++] = (uint8_t)v; p[len++] = (uint8_t)(v >> 8);
        }
    return len;
}

static int ReadInputs(NpSession *s, int from, const uint8_t *p, int n)
{
    RbSession *rb = s->rb;
    NpGroup *g = &s->group;
    int stride = s->is_host ? 2 : 2*g->count;
    if (!rb || n < 16 || (n-16) % stride || n > 16 + ROWS*stride) return 0;
    int32_t ack = Get(p), begin = Get(p+4), cp = Get(p+8);
    if (ack < 0 || ack > rb->next_local || begin < 0 || begin > rb->next_remote + RB_INPUT_CAP/2) return 0;
    if (ack > g->ack[from]) g->ack[from] = ack;
    if (cp > 0 && cp <= rb->frame + RB_INPUT_CAP/2 && cp > g->checkpoint[from] &&
        g->checkpoint[from] <= rb->confirmed + 1) {
        g->checkpoint[from] = cp;
        g->hash[from] = Get(p+12);
    }
    for (int j = 16; j < n; j += stride, ++begin) {
        for (int k = 0; k < stride; k += 2) {
            int seat = s->is_host ? from : k/2;
            if (seat != g->seat) Rb_AddPeer(rb, seat, begin, p[j+k] | (p[j+k+1] << 8));
        }
    }
    g->loaded |= 1u << from;
    return 1;
}

int NpGroup_Delivered(const NpSession *s)
{
    if (s->is_host && s->rb)
        for (int i = 1; i < s->group.count; ++i)
            if (s->group.ack[i] < s->rb->frame) return 0;
    return 1;
}

static void SendTo(NpSession *s, int dest, int kind, uint32_t now)
{
    NpGroup *g = &s->group;
    uint8_t b[NP_MAX_PACKET] = {'M','G',NP_PROTO_VERSION,kind};
    Put(b+4, s->session_id);
    b[8] = s->is_host ? dest : g->seat; b[9] = g->count;
    b[10] = s->cfg.mode; b[11] = kind == INPUT ? (unsigned)s->stalled : g->members;
    Put(b+12, ++g->sequence); Put(b+16, now); Put(b+20, g->echo[dest]);
    int n = HEADER;
    if (kind == PICK) {
        if (s->is_host) {
            for (int i = 0; i < g->count; ++i, n += PICK_BYTES) Encode(b+n, &g->picks[i]);
        } else { Encode(b+n, &g->picks[g->seat]); n += PICK_BYTES; }
    } else if (kind == CONFIG) {
        for (int i = 0; i < 2; ++i, n += PICK_BYTES) Encode(b+n, &s->picks[i]);
        n += Np_PackConfig(&s->cfg, b+n);
    } else if (kind == INPUT) n += WriteInputs(s, dest, b+n);
    else if (kind == VOTE) {
        b[n++] = s->accepted;
        b[n++] = s->reselect;
        Put(b+n, s->next_match_hash); n += 4;
    } else if (kind == ERROR) {
        Put(b+n, s->mismatch); n += 4;
        Put(b+n, s->desync_frame); n += 4;
    }
    if (s->is_host) g->routes.send(s->tr.user, dest, b, n);
    else s->tr.send(s->tr.user, b, n);
    ++s->stats.sent;
}

static void ReadConfig(NpSession *s, const uint8_t *p, int n)
{
    NpMatchConfig cfg;
    if (n < 2*PICK_BYTES || Np_UnpackConfig(&cfg, p+2*PICK_BYTES, n-2*PICK_BYTES) < 0 ||
        cfg.mode != s->cfg.mode || cfg.proto_version != NP_PROTO_VERSION ||
        cfg.max_prediction < 1 || cfg.max_prediction > RB_MAX_SNAPSHOTS-2 ||
        cfg.delay > cfg.max_prediction || !cfg.rounds || cfg.rounds > 10) return;
    for (int i = 0; i < 2; ++i)
        if (!Decode(&s->picks[i], p+i*PICK_BYTES, Np_PickCount(cfg.mode, i)) || !s->picks[i].locked) return;
    s->cfg = cfg;
    s->mismatch = !s->probe || !s->probe(s->probe_user, &cfg, &s->local) ?
                  NP_MM_MISSING : Np_CompareConfig(&cfg, &s->local);
    s->state = s->mismatch ? NP_MISMATCH : NP_CONNECTING;
}

static void Packet(NpSession *s, int from, const uint8_t *b, int n, uint32_t now)
{
    NpGroup *g = &s->group;
    if (from < 0 || from >= g->count || s->is_host != (from != 0)) return;
    unsigned bit = 1u << from;
    if (s->is_host && s->state == NP_HOST_WAITING && n == 15 &&
        b[0] == 'M' && b[1] == 'A' && b[2] == NP_PROTO_VERSION && b[3] == 1) {
        g->members |= bit;
        g->last[from] = now;
        return;
    }
    if (n < HEADER || b[0] != 'M' || b[1] != 'G' || b[2] != NP_PROTO_VERSION ||
        b[8] != (s->is_host ? from : g->seat) || b[9] != g->count || b[10] != s->cfg.mode ||
        (s->is_host && !(g->members & bit))) return;
    int kind = b[3];
    if (!s->is_host && s->state == NP_REMATCH && s->accepted && Get(b+4) == Next(s->session_id) &&
        kind == (s->reselect ? PICK : START)) Restart(s, now);
    if (Get(b+4) != s->session_id || Get(b+12) <= g->seen[from]) return;
    const uint8_t *p = b+HEADER;
    n -= HEADER;
    if (kind == LEAVE) {
        if (s->is_host && s->state == NP_HOST_WAITING && g->routes.forget) {
            g->routes.forget(s->tr.user, from);
            g->members &= ~bit;
            g->seen[from] = 0;
            return;
        }
        s->state = NP_DISCONNECTED;
        s->disc_reason = NP_DISC_PEER_LEFT;
    } else if (kind == ERROR && n == 8) {
        s->mismatch = Get(p);
        s->desync_frame = Get(p+4);
        s->state = s->mismatch ? NP_MISMATCH : NP_DESYNC;
    } else if (kind == WAIT && s->state == NP_HOST_WAITING) {
        if (!s->is_host) g->members = b[11];
    } else if (kind == PICK && (s->state == NP_SELECT || (!s->is_host && s->state == NP_HOST_WAITING))) {
        if (n != PICK_BYTES * (s->is_host ? 1 : g->count)) return;
        for (int i = 0; i < g->count; ++i) {
            if (i == g->seat || (s->is_host && i != from)) continue;
            if (!Decode(&g->picks[i], p+(s->is_host ? 0 : i*PICK_BYTES), NpGroup_PickCount(s,i))) return;
        }
        g->members = Full(g);
        s->state = NP_SELECT;
    } else if (kind == CONFIG && !s->is_host && s->state == NP_SELECT) {
        ReadConfig(s, p, n);
    } else if (kind == READY && s->is_host && s->state == NP_CONNECTING) {
        g->ready |= bit;
    } else if (kind == START && !s->is_host && s->state == NP_CONNECTING) {
        s->state = NP_PLAYING;
    } else if (kind == INPUT && s->state == NP_PLAYING) {
        if (!ReadInputs(s, from, p, n)) return;
        if (!s->is_host) s->group.host_waiting = b[11] != 0;
    } else if (kind == VOTE && n == 6) {
        if (s->state == NP_PLAYING && s->is_host && s->rb && s->rb->finished &&
            s->rb->finished(s->rb->cb.user)) g->ack[from] = s->rb->frame;
        if (s->state == NP_REMATCH) {
            if (p[1] != s->reselect || Get(p+2) != s->next_match_hash) {
                s->mismatch = NP_MM_RULES;
                s->state = NP_MISMATCH;
            } else if (p[0]) g->votes |= bit;
        }
    } else return;
    g->seen[from] = Get(b+12);
    g->last[from] = s->last_recv_ms = now;
    g->echo[from] = Get(b+16);
    uint32_t echo = Get(b+20);
    if (echo && now-echo < 3000) {
        int ms = (int)(now-echo);
        g->ping[from] = g->ping[from] ? (7*g->ping[from]+ms)/8 : ms;
    }
    ++s->stats.received;
}

static void Broadcast(NpSession *s, int kind, uint32_t now)
{
    NpGroup *g = &s->group;
    if (!s->is_host) { SendTo(s, 0, kind, now); return; }
    for (int i = 1; i < g->count; ++i) {
        if (!(g->members & (1u << i))) continue;
        SendTo(s, i, kind == INPUT && !(g->loaded & (1u << i)) ? START : kind, now);
    }
}

void NpGroup_Update(NpSession *s, uint32_t now)
{
    NpGroup *g = &s->group;
    uint8_t b[NP_MAX_PACKET];
    for (int j = 0; j < 128; ++j) {
        int from = 0;
        int n = s->is_host ? g->routes.recv(s->tr.user, &from, b, sizeof(b)) :
                             s->tr.recv(s->tr.user, b, sizeof(b));
        if (n <= 0) break;
        Packet(s, from, b, n, now);
    }
    uint32_t silence = 0;
    s->stats.rtt_ms = -1;
    for (int i = 0; i < g->count; ++i) {
        if (i == g->seat || (!s->is_host && i) || !(g->members & (1u << i))) continue;
        uint32_t elapsed = now - g->last[i];
        if (s->state == NP_HOST_WAITING && s->is_host && elapsed > 5000 && g->routes.forget) {
            g->members &= ~(1u << i);
            g->seen[i] = 0;
            g->routes.forget(s->tr.user, i);
            continue;
        }
        if (elapsed > silence) silence = elapsed;
        if (g->ping[i] > s->stats.rtt_ms) s->stats.rtt_ms = g->ping[i];
        if (s->state == NP_PLAYING && s->rb && g->checkpoint[i] > 0 &&
            g->checkpoint[i] <= s->rb->confirmed+1) {
            int cp = g->checkpoint[i]-1;
            uint32_t hash;
            if (Rb_FrameHash(s->rb, cp, &hash) && hash != g->hash[i]) {
                s->state = NP_DESYNC;
                s->desync_frame = cp;
            } else s->last_cp_checked = cp;
        }
    }
    if (s->tr.connection_type) s->stats.connection = s->tr.connection_type(s->tr.user);
    unsigned others = s->is_host ? Full(g)-1 : 1;
    if (s->state == NP_HOST_WAITING && s->is_host && g->members == Full(g)) s->state = NP_SELECT;
    if (s->state == NP_CONNECTING && s->is_host && g->ready == others) s->state = NP_PLAYING;
    if (s->state == NP_REMATCH) {
        s->peer_accepted = g->votes == others;
        if (s->is_host && s->peer_accepted && s->accepted) Restart(s, now);
        else if (now - s->vote_begin >= NP_REMATCH_MS) s->state = NP_DISCONNECTED;
    }
    if ((s->state == NP_SELECT || s->state == NP_CONNECTING || s->state == NP_HOST_WAITING) &&
        silence > NP_LOAD_TIMEOUT_MS) s->state = NP_DISCONNECTED;
    int kind;
    switch (s->state) {
    case NP_HOST_WAITING: kind = WAIT; break;
    case NP_SELECT: kind = PICK; break;
    case NP_CONNECTING: kind = s->is_host ? CONFIG : READY; break;
    case NP_PLAYING:
        if (!s->rb) {
            /* Let everyone load in parallel. A lost START is repeated
             * until we receive the first input from that endpoint. */
            if (s->is_host) Broadcast(s, START, now);
            return;
        }
        s->peer_ts_valid = g->loaded == others;
        s->stalled = g->host_waiting || silence > NP_STALL_WARN_MS;
        s->stats.rollbacks = s->rb->stats.rollbacks;
        s->stats.frames_replayed = s->rb->stats.frames_replayed;
        kind = INPUT;
        break;
    case NP_REMATCH: kind = VOTE; break;
    case NP_MISMATCH: case NP_DESYNC: kind = ERROR; break;
    default: kind = LEAVE; break;
    }
    if (kind != INPUT && kind != ERROR && kind != LEAVE && now-g->sent < 32) return;
    g->sent = now;
    Broadcast(s, kind, now);
}

void NpGroup_Close(NpSession *s)
{
    for (int i = 0; i < 3; ++i)
        Broadcast(s, s->state == NP_MISMATCH || s->state == NP_DESYNC ? ERROR : LEAVE, 0);
    s->state = NP_DISCONNECTED;
}
