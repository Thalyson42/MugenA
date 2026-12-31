/* Host-authoritative staging over the same P2P/UDP routes as the fight.
 * Requests are idempotent, snapshots absolute. No network seat is trusted
 * from a client. Only the owner freezes the lineup. */
#include "net_lobby.h"
#include <string.h>

enum { JOIN = 1, UPDATE, LEFT, SNAPSHOT, REJECT, SNAP_BYTES = 36 + 8*LOBBY_NAME };
_Static_assert(SNAP_BYTES <= NP_MAX_PACKET, "lobby snapshot");

static void Put(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8*i));
}

static uint32_t Get(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

int Lobby_NameValid(const char *name)
{
    int letters = 0;
    for (int i = 0; i < LOBBY_NAME; ++i) {
        unsigned char c = name[i];
        if (!c) return letters;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9')) letters = 1;
        else if (c != ' ' && c != '-' && c != '.') return 0;
    }
    return 0;
}

void Lobby_Init(NpLobby *l, NpSession *s, NpRoutes routes, const char *name,
                int capacity, uint32_t token, uint32_t now)
{
    *l = (NpLobby){ .host = s->is_host, .me = s->is_host ? 0 : -1, .routes = routes,
        .tr = s->tr, .capacity = capacity, .limit = capacity, .mode = s->cfg.mode, .width = s->cfg.logical_width,
        .delay = s->auto_delay ? -1 : s->cfg.delay,
        .session = s->session_id, .engine = s->is_host ? s->cfg.engine_version : s->local.engine_version,
        .sent = now - 100, .target = -1 };
    l->last[0] = now;
    l->nonce[0] = token ? token : 1;
    strcpy(l->local, Lobby_NameValid(name) ? name : LOBBY_DEFAULT_NAME);
    if (l->host) strcpy(l->name[0], l->local);
    s->selection = 1;
}

int Lobby_Count(const NpLobby *l)
{
    int n = 0;
    for (int i = 0; i < 8; ++i) n += !!l->name[i][0];
    return n;
}

static int Side(int mode, int slot) { return mode >= NP_ARCADE_2 ? 0 : slot & 1; }

int Lobby_Team(const NpLobby *l, int id)
{
    if (id >= 0 && id < 8)
        for (int i = 0; i < Np_LobbySeats(l->mode); ++i)
            if (l->slots[i] == id+1) return Side(l->mode, i);
    return -1;
}

int Lobby_Fighters(const NpLobby *l, int team)
{
    if (!Np_VotesForStage(l->mode) && team == 1) return Np_TeamSize(l->mode);
    int count = 0;
    for (int i = 0; i < Np_LobbySeats(l->mode); ++i)
        if (Side(l->mode, i) == team && l->slots[i]) ++count;
    return count;
}

int Lobby_Free(const NpLobby *l, int team)
{
    for (int i = 0; i < Np_LobbySeats(l->mode); ++i)
        if (Side(l->mode, i) == team && !l->slots[i]) return i;
    return -1;
}

static int Move(NpLobby *l, int id, int team)
{
    if (team < -1 || team > 1 || id < 0 || id >= 8 || !l->name[id][0]) return 0;
    if (team == Lobby_Team(l, id)) return 1;
    int slot = Lobby_Free(l, team);
    if (team != -1 && slot < 0) return 0;
    for (int i = 0; i < 8; ++i)
        if (l->slots[i] == id+1) l->slots[i] = 0;
    if (slot >= 0) l->slots[slot] = id+1;
    return 1;
}

int Lobby_Join(NpLobby *l, int team)
{
    if (l->phase || l->me < 0 || team < -1 || team > 1 ||
        (team >= 0 && Lobby_Free(l, team) < 0)) return 0;
    if (l->host) return Move(l, 0, team);
    l->target = team;
    ++l->action;
    l->sent -= 100;
    return 1;
}

int Lobby_Bot(NpLobby *l, int team)
{
    int slot = Lobby_Free(l, team);
    if (!l->host || l->phase || slot < 0) return 0;
    l->slots[slot] = LOBBY_CPU;
    return 1;
}

int Lobby_Remove(NpLobby *l, int slot)
{
    if (!l->host || l->phase || slot < 0 || slot >= 8 || l->slots[slot] != LOBBY_CPU) return 0;
    l->slots[slot] = 0;
    return 1;
}

int Lobby_Mode(NpLobby *l, int mode)
{
    if (!l->host || l->phase || mode < NP_SINGLE || mode > NP_LAST_MODE ||
        Lobby_Count(l) > Np_LobbySeats(mode)) return 0;
    if (mode == l->mode) return 1;
    /* Never silently convert a human into an opponent or evict them. */
    int keep = Np_VotesForStage(mode) == Np_VotesForStage(l->mode) &&
               Np_LobbySeats(mode) == Np_LobbySeats(l->mode);
    l->mode = mode;
    l->capacity = l->limit < Np_LobbySeats(mode) ? l->limit : Np_LobbySeats(mode);
    if (!keep) memset(l->slots, 0, sizeof(l->slots));
    return 1;
}

int Lobby_SetCpuCount(NpLobby *l, int count)
{
    if (Np_VotesForStage(l->mode) || count < 2 || count > 4) return 0;
    return Lobby_Mode(l, l->mode - Np_TeamSize(l->mode) + count);
}

int Lobby_SetLimit(NpLobby *l, int capacity)
{
    if (!l->host || l->phase || capacity < 2 || capacity < Lobby_Count(l) ||
        capacity > Np_LobbySeats(l->mode)) return 0;
    l->limit = l->capacity = capacity;
    return 1;
}

int Lobby_SetDelay(NpLobby *l, int frames)
{
    if (!l->host || l->phase || frames < -1 || frames > LOBBY_MAX_DELAY) return 0;
    l->delay = frames;
    return 1;
}

int Lobby_SetFormat(NpLobby *l, int width)
{
    if (!l->host || l->phase || !Np_RenderWidth(width)) return 0;
    l->width = width;
    return 1;
}

int Lobby_Ready(const NpLobby *l)
{
    if (!l->name[0][0]) return 0;
    for (int i = 0; i < 8; ++i)
        if (l->name[i][0] && Lobby_Team(l, i) < 0) return 0;
    return Lobby_Fighters(l, 0) > 0 && Lobby_Fighters(l, 1) > 0;
}

int Lobby_Start(NpLobby *l)
{
    if (!l->host || l->phase || !Lobby_Ready(l)) return 0;
    l->phase = LOBBY_STARTING;
    l->launch = ++l->sequence;
    l->sent -= 100;
    return 1;
}

static void Reject(NpLobby *l, int id, uint32_t nonce, int reason)
{
    uint8_t b[13] = {'M','L',NP_PROTO_VERSION,REJECT};
    Put(b+4, nonce);
    Put(b+8, l->session);
    b[12] = reason;
    for (int i = 0; i < 3; ++i) l->routes.send(l->tr.user, id, b, sizeof(b));
}

void Lobby_Depart(NpLobby *l, int id)
{
    if (!l->host || id < 1 || id >= 8) return;
    Move(l, id, -1);
    /* A delayed copy of the initial JOIN must not revive a kicked member. */
    if (l->nonce[id]) l->retired[l->retired_next++ % 8] = l->nonce[id];
    memset(l->name[id], 0, LOBBY_NAME);
    l->nonce[id] = l->seen[id] = l->applied[id] = l->ack[id] = 0;
    if (l->routes.forget) l->routes.forget(l->tr.user, id);
    l->phase = LOBBY_OPEN;
    l->launch = 0;
}

void Lobby_Kick(NpLobby *l, int id)
{
    if (!l->host || l->phase || id < 1 || id >= 8 || !l->name[id][0]) return;
    Reject(l, id, l->nonce[id], LOBBY_KICKED);
    if (l->kick) l->kick(id);
    Lobby_Depart(l, id);
}

static void Request(NpLobby *l, int kind)
{
    uint8_t b[LOBBY_REQUEST_BYTES] = {'M','L',NP_PROTO_VERSION,kind};
    Put(b+4, l->nonce[0]); Put(b+8, l->session); Put(b+12, l->engine);
    Put(b+16, l->action); Put(b+20, l->launch);
    b[24] = l->target+1;
    memcpy(b+26, l->local, LOBBY_NAME);
    l->tr.send(l->tr.user, b, sizeof(b));
}

void Lobby_Leave(NpLobby *l)
{
    for (int i = 1; i < 8; ++i)
        if (l->host && l->name[i][0]) Reject(l, i, l->nonce[i], LOBBY_CLOSED);
    if (!l->host && l->me >= 0)
        for (int i = 0; i < 3; ++i) Request(l, LEFT);
    l->phase = LOBBY_CLOSED;
}

static void Snapshot(NpLobby *l, int id)
{
    uint8_t b[SNAP_BYTES] = {'M','L',NP_PROTO_VERSION,SNAPSHOT};
    Put(b+4, l->nonce[id]); Put(b+8, l->session); Put(b+12, ++l->sequence);
    Put(b+16, l->launch); Put(b+20, l->width);
    b[24] = id; b[25] = l->capacity; b[26] = l->mode;
    b[27] = l->delay + 1; /* formerly reserved, zero means auto */
    memcpy(b+28, l->slots, 8);
    memcpy(b+36, l->name, sizeof(l->name));
    l->routes.send(l->tr.user, id, b, sizeof(b));
}

static void ReceiveRequest(NpLobby *l, int id, const uint8_t *b, int n, uint32_t now)
{
    if (id < 1 || id >= 8 || n != LOBBY_REQUEST_BYTES || b[3] < JOIN || b[3] > LEFT) return;
    uint32_t nonce = Get(b+4);
    if (b[3] == JOIN && !l->name[id][0]) {
        int reason = 0;
        if (!nonce || Get(b+12) != l->engine || !Lobby_NameValid((const char *)b+26)) reason = LOBBY_VERSION;
        else if (l->phase || Lobby_Count(l) >= l->capacity) reason = LOBBY_FULL;
        for (int i = 0; i < 8; ++i)
            if (nonce && l->retired[i] == nonce) reason = LOBBY_CLOSED;
        if (reason) {
            Reject(l, id, nonce, reason);
            if (l->routes.forget) l->routes.forget(l->tr.user, id);
            return;
        }
        l->nonce[id] = nonce;
        strcpy(l->name[id], (const char *)b+26);
        l->sent -= 100;
    }
    if (!nonce || l->nonce[id] != nonce || (b[3] != JOIN && Get(b+8) != l->session)) return;
    l->last[id] = now;
    if (b[3] == LEFT) { Lobby_Depart(l, id); return; }
    if (b[3] == UPDATE) {
        if (!l->phase && Get(b+16) > l->applied[id]) {
            Move(l, id, b[24]-1);
            l->applied[id] = Get(b+16);
        }
        if (Get(b+20) == l->launch) l->ack[id] = l->launch;
    }
}

static void ReceiveSnapshot(NpLobby *l, const uint8_t *b, int n, uint32_t now)
{
    if (n < 13 || Get(b+4) != l->nonce[0] || !Get(b+8) ||
        (l->session && Get(b+8) != l->session)) return;
    if (b[3] == REJECT && b[12] >= LOBBY_KICKED && b[12] <= LOBBY_VERSION) {
        l->phase = b[12];
        return;
    }
    if (n != SNAP_BYTES || b[3] != SNAPSHOT || Get(b+12) <= l->seen[0] ||
        !Np_RenderWidth(Get(b+20)) || !b[24] || b[24] >= 8 || b[25] < 2 ||
        !b[26] || b[26] > NP_LAST_MODE || b[25] > Np_LobbySeats(b[26]) ||
        b[27] > LOBBY_MAX_DELAY + 1) return;
    NpLobby next = *l;
    next.session = Get(b+8); next.seen[0] = Get(b+12);
    next.launch = Get(b+16); next.width = Get(b+20);
    next.me = b[24]; next.capacity = b[25]; next.mode = b[26]; next.delay = b[27]-1;
    memcpy(next.slots, b+28, 8);
    memcpy(next.name, b+36, sizeof(next.name));
    unsigned used = 0;
    for (int i = 0; i < 8; ++i) {
        if (next.name[i][0] && !Lobby_NameValid(next.name[i])) return;
        int v = next.slots[i];
        if (!v) continue;
        if (i >= Np_LobbySeats(next.mode) || v > LOBBY_CPU) return;
        if (v == LOBBY_CPU) continue;
        if (!next.name[v-1][0] || (used & (1u << v))) return;
        used |= 1u << v;
    }
    if (!next.name[0][0] || !next.name[next.me][0] || Lobby_Count(&next) > next.capacity ||
        (next.launch && !Lobby_Ready(&next))) return;
    next.phase = next.launch ? LOBBY_STARTING : LOBBY_OPEN;
    next.last[0] = now;
    *l = next;
}

static int GuestSend(void *user, const void *buf, int n)
{
    NpLobby *l = user;
    return l->tr.send(l->tr.user, buf, n);
}

static int GuestRecv(void *user, void *buf, int max)
{
    NpLobby *l = user;
    for (int k = 0; k < 32; ++k) {
        int n = l->tr.recv(l->tr.user, buf, max);
        if (n <= 0) return n;
        const uint8_t *p = buf;
        if (n < 13 || p[0] != 'M' || p[1] != 'L' || p[2] != NP_PROTO_VERSION) return n;
        /* The next lobby snapshot can already contain a new launch if the
         * open snapshot was lost. The old launch is never accepted here. */
        if (l->phase == LOBBY_PLAY &&
            (p[3] == REJECT || (n == SNAP_BYTES && p[3] == SNAPSHOT && Get(p+16) != l->launch))) {
            ReceiveSnapshot(l, p, n, l->last[0]);
            if (l->phase != LOBBY_PLAY) return 0;
        }
    }
    return 0;
}

int Lobby_WaitForReturn(NpLobby *l, uint32_t now)
{
    uint8_t buf[NP_MAX_PACKET];
    if (l->host) return l->phase == LOBBY_OPEN;
    for (int i = 0; i < 32 && l->phase == LOBBY_PLAY; ++i)
        if (GuestRecv(l, buf, sizeof(buf)) <= 0) break;
    if (l->phase >= LOBBY_PLAY) return 0;
    l->last[0] = now;
    l->sent = now - 100;
    return 1;
}

void Lobby_Reopen(NpLobby *l, NpSession *s, uint32_t now)
{
    if (l->host) {
        for (int i = 1; i < 8 && l->route[i]; ++i) {
            if (!(s->result_depart & (1u << i))) continue;
            int id = l->route[i];
            if (s->result_votes[i] == NP_RESULT_MENU)
                Reject(l, id, l->nonce[id], LOBBY_CLOSED);
            else if (l->kick) l->kick(id);
            Lobby_Depart(l, id);
        }
        l->phase = LOBBY_OPEN;
        l->launch = 0;
        if (s->result_votes[0] == NP_RESULT_MENU) Lobby_Join(l, -1);
        memset(l->ack, 0, sizeof(l->ack));
    }
    memset(l->route, 0, sizeof(l->route));
    for (int i = 0; i < 8; ++i) l->last[i] = now;
    l->sent = now - 100;
    s->state = NP_IDLE;
}

static uint32_t MatchId(const NpLobby *l)
{
    uint32_t id = l->session + 0x9e3779b9u * l->launch;
    return id ? id : 1;
}

/* Compact sparse transport routes once, without reassigning the host or
 * disturbing sockets. The normal two-peer protocol retains resync and DLY. */
static int RoutedSend(void *user, int seat, const void *buf, int n)
{
    NpLobby *l = user;
    return l->routes.send(l->tr.user, l->route[seat], buf, n);
}

static int RoutedRecv(void *user, int *seat, void *buf, int max)
{
    NpLobby *l = user;
    int id;
    for (int k = 0; k < 32; ++k) {
        int n = l->routes.recv(l->tr.user, &id, buf, max);
        if (n <= 0) return n;
        const uint8_t *packet = buf;
        if (n == LOBBY_REQUEST_BYTES && packet[0] == 'M' && packet[1] == 'L' && packet[3] == JOIN) {
            if (id > 0 && (id == RB_MAX_PLAYERS || (id < 8 && !l->name[id][0]))) {
                Reject(l, id, Get(packet+4), LOBBY_FULL);
                if (l->routes.forget) l->routes.forget(l->tr.user, id);
            }
            continue;
        }
        for (int i = 1; i < 8 && l->route[i]; ++i)
            if (id == l->route[i]) { *seat = i; return n; }
    }
    return 0;
}
static int PairSend(void *u, const void *b, int n) { return RoutedSend(u, 1, b, n); }
static int PairRecv(void *u, void *b, int max) { int seat; return RoutedRecv(u, &seat, b, max); }
static int Network(void *u)
{
    NpLobby *l = u;
    return l->tr.connection_type ? l->tr.connection_type(l->tr.user) : 0;
}

static void Begin(NpLobby *l, NpSession *s, uint32_t now)
{
    NpMatchConfig cfg = s->cfg, local = s->local;
    NpProbeFn probe = s->probe;
    void *probe_user = s->probe_user;
    NpTransport transport = l->host ?
        (NpTransport){l, PairSend, PairRecv, l->tr.connection_type ? Network : NULL} :
        (NpTransport){l, GuestSend, GuestRecv, l->tr.connection_type ? Network : NULL};
    Np_Init(s, &transport, l->host);
    s->cfg = cfg;
    s->local = local;
    s->probe = probe;
    s->probe_user = probe_user;
    s->selection = 1;
    int dense[8] = {0}, count = 0, used[8] = {0};
    for (int i = 0; i < 8; ++i) {
        if (!l->name[i][0]) continue;
        dense[i] = count;
        l->route[count++] = i;
    }
    NpLineup *a = &s->lineup;
    *a = (NpLineup){.active = 1};
    memset(a->control, -1, sizeof(a->control));
    memset(a->picker, -1, sizeof(a->picker));
    int packed[8] = {0};
    int vs = Np_VotesForStage(l->mode);
    for (int i = 0; i < Np_LobbySeats(l->mode); ++i) {
        if (!l->slots[i]) continue;
        int side = Side(l->mode, i), k = a->size[side]++;
        packed[vs ? 2*k + side : k] = l->slots[i];
    }
    if (!vs) a->size[1] = Np_TeamSize(l->mode);

    int team[8], humans[2] = {0};
    for (int seat = 0; seat < 8; ++seat) team[seat] = -1;
    for (int i = 0; i < 8; ++i) {
        int id = packed[i];
        if (!id || id == LOBBY_CPU) continue;
        int seat = dense[id-1];
        a->control[i] = a->picker[i] = seat;
        team[seat] = Side(l->mode, i);
        humans[team[seat]]++;
        used[seat] = 1;
    }
    /* Each player picks their own fighter first, then shares the team's bots
     * with teammates. An all-CPU side uses players on the opposite side. */
    for (int away = 0; away <= 1; ++away) {
        for (int i = 0; i < 8; ++i) {
            int side = Side(l->mode, i);
            if (packed[i] != LOBBY_CPU || (humans[side] == 0) != away) continue;
            int owner = -1;
            for (int seat = 0; seat < count; ++seat) {
                if ((team[seat] != side) != away || used[seat] >= 4) continue;
                if (owner < 0 || used[seat] < used[owner]) owner = seat;
            }
            /* A solo lobby may have more picks than fit in one wire roster. */
            if (owner < 0) owner = 1;
            a->picker[i] = owner;
            a->ordinal[i] = used[owner]++;
        }
    }
    s->session_id = MatchId(l);
    if (l->host) s->cfg.seed = s->session_id;
    s->cfg.mode = l->mode;
    s->cfg.logical_width = l->width;
    s->auto_delay = l->host && l->delay < 0;
    if (l->delay >= 0) s->cfg.delay = l->delay;
    s->state = NP_SELECT;
    s->peer_rematch_delay = s->clock_init = 1;
    s->last_recv_ms = s->start_ms = now;
    if (count != 2) {
        s->group = (NpGroup){ .count = count, .seat = dense[l->me],
            .members = (1u << count)-1, .routes = { RoutedSend, RoutedRecv, NULL } };
        for (int i = 0; i < count; ++i) s->group.last[i] = now;
    }
    l->phase = LOBBY_PLAY;
}

void Lobby_Update(NpLobby *l, NpSession *s, uint32_t now)
{
    uint8_t b[NP_MAX_PACKET];
    for (int j = 0; j < 64 && l->phase < LOBBY_PLAY; ++j) {
        int from = 0;
        int n = l->host ? l->routes.recv(l->tr.user, &from, b, sizeof(b)) :
                          l->tr.recv(l->tr.user, b, sizeof(b));
        if (n <= 0) break;
        if (n < 8 || b[0] != 'M' || b[2] != NP_PROTO_VERSION) continue;
        /* A repeated selection packet is the commit after all clients
         * acknowledged the same frozen lineup. The next carries live picks. */
        if (!l->host && l->launch && Get(b+4) == MatchId(l) &&
            (b[1] == 'G' || b[1] == 'A')) { Begin(l, s, now); return; }
        if (b[1] != 'L') continue;
        if (l->host && from == RB_MAX_PLAYERS && n == LOBBY_REQUEST_BYTES && b[3] == JOIN)
            Reject(l, from, Get(b+4), LOBBY_FULL);
        else if (l->host) ReceiveRequest(l, from, b, n, now);
        else ReceiveSnapshot(l, b, n, now);
    }
    if (l->phase >= LOBBY_PLAY) return;
    int send = now-l->sent >= 100;
    if (send) l->sent = now;
    if (!l->host) {
        if (now-l->last[0] > 15000) l->phase = LOBBY_TIMEOUT;
        else if (send) Request(l, l->me < 0 ? JOIN : UPDATE);
        return;
    }
    int all = 1;
    for (int i = 1; i < 8; ++i) {
        if (!l->name[i][0]) continue;
        if (now-l->last[i] > 10000) {
            if (l->kick) l->kick(i);
            Lobby_Depart(l, i);
            continue;
        }
        if (send) Snapshot(l, i);
        if (l->ack[i] != l->launch) all = 0;
    }
    if (l->launch && all) Begin(l, s, now);
}
