/* Online session layer, see netplay.h. */
#include "netplay.h"
#include "simul_camera.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define MAGIC 0x414D
enum { T_HELLO = 1, T_CONFIG, T_READY, T_START, T_INPUT, T_BYE, T_ACK, T_REJECT, T_DESYNC, T_VOTE, T_PICK, T_PING, T_PONG, T_RECOVER, T_RECOVERED, T_HOST_STATE, T_STATS, T_RESELECT, T_CONTENT, T_CONTENT_R };
#define HDR 8

static void P16(uint8_t **p, uint16_t v) { (*p)[0] = (uint8_t)v; (*p)[1] = (uint8_t)(v >> 8); *p += 2; }
static void P32(uint8_t **p, uint32_t v) { P16(p, (uint16_t)v); P16(p, (uint16_t)(v >> 16)); }
static void P8(uint8_t **p, uint8_t v) { *(*p)++ = v; }
static uint16_t G16(const uint8_t **p) { uint16_t v = (uint16_t)((*p)[0] | ((*p)[1] << 8)); *p += 2; return v; }
static uint32_t G32(const uint8_t **p) { uint32_t lo = G16(p); return lo | ((uint32_t)G16(p) << 16); }
static uint8_t G8(const uint8_t **p) { return *(*p)++; }

int Np_PackConfig(const NpMatchConfig *c, uint8_t *out)
{
    uint8_t *p = out;
    P32(&p, c->proto_version); P32(&p, c->engine_version); P32(&p, c->rules_hash); P32(&p, c->seed);
    P32(&p, c->hash_shared); P32(&p, c->hash_stage); P32(&p, c->hash_char[0]); P32(&p, c->hash_char[1]);
    P16(&p, c->logical_width); P8(&p, c->delay); P8(&p, c->max_prediction);
    P8(&p, c->pal[0]); P8(&p, c->pal[1]); P8(&p, c->rounds); P8(&p, c->mode);
    P8(&p, c->team.difficulty); P8(&p, c->team.lose_on_ko); P16(&p, c->team.life_1vs2);
    memcpy(p, c->char_name, sizeof(c->char_name)); p += sizeof(c->char_name);
    memcpy(p, c->stage, sizeof(c->stage)); p += sizeof(c->stage);
    P8(&p, c->simul_camera);
    return (int)(p - out);
}

int Np_UnpackConfig(NpMatchConfig *c, const uint8_t *in, int len)
{
    const uint8_t *p = in;
    int need = 8 * 4 + 2 + 2 + 4 + 4 + (int)sizeof(c->char_name) + (int)sizeof(c->stage) + 1;
    if (len < need) return -1;
    memset(c, 0, sizeof(*c));
    c->proto_version = G32(&p); c->engine_version = G32(&p); c->rules_hash = G32(&p); c->seed = G32(&p);
    c->hash_shared = G32(&p); c->hash_stage = G32(&p); c->hash_char[0] = G32(&p); c->hash_char[1] = G32(&p);
    c->logical_width = G16(&p); c->delay = G8(&p); c->max_prediction = G8(&p);
    c->pal[0] = G8(&p); c->pal[1] = G8(&p); c->rounds = G8(&p); c->mode = G8(&p);
    c->team.difficulty = G8(&p); c->team.lose_on_ko = G8(&p); c->team.life_1vs2 = G16(&p);
    if (c->mode > NP_LAST_MODE || !Np_RenderWidth(c->logical_width)) return -1;
    if (c->mode > NP_SINGLE && (c->team.difficulty < 1 || c->team.difficulty > 8 ||
        c->team.lose_on_ko > 1 || c->team.life_1vs2 < 100 || c->team.life_1vs2 > 300)) return -1;
    memcpy(c->char_name, p, sizeof(c->char_name)); p += sizeof(c->char_name);
    memcpy(c->stage, p, sizeof(c->stage)); p += sizeof(c->stage);
    c->simul_camera = G8(&p);
    if (c->simul_camera >= SIMUL_CAMERA_COUNT) return -1;
    c->char_name[0][NP_NAME_LEN - 1] = c->char_name[1][NP_NAME_LEN - 1] = 0;
    c->stage[sizeof(c->stage) - 1] = 0;
    return need;
}

uint32_t Np_CompareConfig(const NpMatchConfig *h, const NpMatchConfig *l)
{
    uint32_t m = 0;
    if (h->proto_version != l->proto_version) m |= NP_MM_PROTO;
    if (h->engine_version != l->engine_version) m |= NP_MM_ENGINE;
    if (h->mode != l->mode || h->rules_hash != l->rules_hash) m |= NP_MM_RULES;
    if (h->hash_shared != l->hash_shared) m |= NP_MM_SHARED;
    if (h->hash_stage != l->hash_stage) m |= NP_MM_STAGE;
    if (h->hash_char[0] != l->hash_char[0]) m |= NP_MM_CHAR0;
    if (h->hash_char[1] != l->hash_char[1]) m |= NP_MM_CHAR1;
    if (h->logical_width != l->logical_width) m |= NP_MM_WIDTH;
    return m;
}

void Np_ReasonText(uint32_t m, char *out, size_t n)
{
    static const struct { uint32_t bit; const char *text; } t[] = {
        { NP_MM_PROTO, "versao do protocolo online diferente" },
        { NP_MM_ENGINE, "versao do MugenA diferente" },
        { NP_MM_RULES, "regras da partida diferentes" },
        { NP_MM_SHARED, "arquivos compartilhados diferentes" },
        { NP_MM_STAGE, "cenario ausente ou diferente" },
        { NP_MM_CHAR0, "personagem do jogador 1 ausente ou diferente" },
        { NP_MM_CHAR1, "personagem do jogador 2 ausente ou diferente" },
        { NP_MM_WIDTH, "largura logica de luta diferente" },
        { NP_MM_MISSING, "conteudo ausente neste aparelho" },
        { NP_MM_PAL, "paleta invalida" },
    };
    size_t i, used = 0;
    if (n == 0) return;
    out[0] = 0;
    for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        if (m & t[i].bit) {
            int w = snprintf(out + used, n - used, "%s%s", used ? "; " : "Incompativel: ", t[i].text);
            if (w < 0 || (size_t)w >= n - used) break;
            used += (size_t)w;
        }
    }
    if (!used) snprintf(out, n, "Incompativel");
}

const char *Np_StateText(const NpSession *s)
{
    switch (s->state) {
    case NP_HOST_WAITING: return "Aguardando jogador";
    case NP_CONNECTING: return "Conectando";
    case NP_SELECT: return "PLAYER SELECT";
    case NP_PLAYING: return s->resyncing ? "RESYNCING" : s->stalled ? "Aguardando o outro jogador" : "Em partida";
    case NP_MISMATCH: return "Conteudo incompativel";
    case NP_DESYNC: return "Partidas dessincronizadas";
    case NP_DISCONNECTED:
        switch (s->disc_reason) {
        case NP_DISC_PEER_LEFT: return "O outro jogador saiu";
        case NP_DISC_LOCAL: return "Desconectado";
        default: return "Conexao perdida";
        }
    default: return "";
    }
}

/* -------------------------------------------------------------- packets */

static int Header(NpSession *s, uint8_t *buf, int type)
{
    uint8_t *p = buf;
    P16(&p, MAGIC); P8(&p, NP_PROTO_VERSION); P8(&p, (uint8_t)type); P32(&p, s->session_id);
    return (int)(p - buf);
}

static void Send(NpSession *s, const uint8_t *buf, int len)
{
    if (s->tr.send(s->tr.user, buf, len) >= 0) s->stats.sent++;
}

#ifdef MUGEN_ANDROID_DIAG
static void FlushDelayedInputs(NpSession *s, uint32_t now)
{
    while (s->diag_count) {
        const NpDiagPacket *packet = &s->diag_packets[s->diag_read];
        if ((s->diag_latency_ms || s->diag_jitter) && (int32_t)(now - packet->due) < 0) break;
        Send(s, packet->data, packet->len);
        s->diag_read = (s->diag_read + 1) % NP_DIAG_QUEUE_CAP;
        s->diag_count--;
    }
}

/* Simulate a one-way impairment after numbering the input datagram. Keep
 * handshake, recovery and exit traffic on the real connection. */
static void SendDiagnosticInput(NpSession *s, const uint8_t *data, int len, uint32_t now)
{
    if (s->diag_loss_pct) {
        s->diag_rng = s->diag_rng * 1664525u + 1013904223u;
        if ((s->diag_rng >> 16) % 100u < (unsigned)s->diag_loss_pct) return;
    }
    /* Repeat the same delay pattern on each activation. FIFO delivery
     * produces short bursts when the simulated delay falls. */
    static const unsigned delay_ms[] = { 0, 16, 48, 80, 32, 0, 64, 16 };
    unsigned delay = s->diag_latency_ms;
    if (s->diag_jitter) delay += delay_ms[s->diag_jitter_step++ % 8];
    if (!delay && !s->diag_count) {
        Send(s, data, len);
        return;
    }
    if (s->diag_count == NP_DIAG_QUEUE_CAP) return;
    NpDiagPacket *packet = &s->diag_packets[(s->diag_read + s->diag_count) % NP_DIAG_QUEUE_CAP];
    memcpy(packet->data, data, len);
    packet->len = len;
    packet->due = now + delay;
    s->diag_count++;
}
#endif

static void Queue(NpSession *s, int type, const uint8_t *payload, int plen, uint32_t now)
{
    uint8_t *p = s->out_buf;
    p += Header(s, s->out_buf, type);
    s->out_seq++;
    P16(&p, s->out_seq);
    if (plen > 0) { memcpy(p, payload, (size_t)plen); p += plen; }
    s->out_len = (int)(p - s->out_buf);
    s->out_type = (uint8_t)type;
    s->out_pending = 1;
    s->out_sent_ms = now;
    Send(s, s->out_buf, s->out_len);
}

static void SendAck(NpSession *s, uint16_t seq)
{
    uint8_t b[16], *p = b;
    p += Header(s, b, T_ACK);
    P16(&p, seq);
    Send(s, b, (int)(p - b));
}

static void Fail(NpSession *s, NpState st, NpDiscReason why)
{
    s->state = st;
    s->disc_reason = why;
}

/* -------------------------------------------------------------- API */

void Np_Init(NpSession *s, const NpTransport *tr, int is_host)
{
    NpContentHooks hooks = s->content;      /* installed by the owner of the session, kept across restarts */
    memset(s, 0, sizeof(*s));
    s->content = hooks;
    s->tr = *tr;
    s->is_host = is_host;
    s->stats.rtt_ms = -1;
    s->stats.loss_pct = -1;
    s->stats.inbound_jitter_ms = -1;
    s->stats.peer_rtt_ms = s->stats.outbound_jitter_ms = s->stats.outbound_loss_pct = -1;
    s->desync_frame = -1;
    s->desync_after = -1;
    s->peer_cp_frame = -1;
    s->last_cp_checked = -1;
    s->my_cp_frame = -1;
}

void Np_HostStart(NpSession *s, const NpMatchConfig *cfg, uint32_t session_id)
{
    s->cfg = *cfg;
    s->cfg.proto_version = NP_PROTO_VERSION;
    s->session_id = session_id ? session_id : 1;
    s->state = NP_HOST_WAITING;
    s->content_detail[0] = 0;
}

void Np_GuestInit(NpSession *s, const NpMatchConfig *local, NpProbeFn probe, void *probe_user, uint32_t now)
{
    s->local = *local;
    s->local.proto_version = NP_PROTO_VERSION;
    s->probe = probe;
    s->probe_user = probe_user;
    s->state = NP_CONNECTING;
    s->clock_init = 1;
    s->start_ms = s->last_recv_ms = now;
}

void Np_GuestStart(NpSession *s, const NpMatchConfig *local, NpProbeFn probe, void *probe_user, uint32_t now)
{
    uint8_t pl[5], *p = pl;
    Np_GuestInit(s, local, probe, probe_user, now);
    P32(&p, local->engine_version);
    P8(&p, 1); /* optional capabilities, bit 0 = delay in rematch START */
    Queue(s, T_HELLO, pl, sizeof(pl), now);
}

void Np_Attach(NpSession *s, RbSession *rb, uint32_t now)
{
    s->sample_count = 0; /* exclude selection and loading from rematch estimates */
    s->fight_sample_ms = now;
    s->rb = rb;
    s->peer_ack = rb->delay;
    for (int i = 0; i < s->group.count; ++i) s->group.last[i] = now;
    s->last_recv_ms = now;
#ifdef MUGEN_ANDROID_DIAG
    s->diag_rng = s->session_id ^ (uint32_t)s->is_host;
    s->diag_loss_pct = s->diag_latency_ms = 0;
    s->diag_jitter = 0;
    s->diag_jitter_step = 0;
    s->diag_read = s->diag_count = 0;
#endif
}

static void StartPlaying(NpSession *s)
{
    s->state = NP_PLAYING;
}

/* Bit zero is the newest packet. Ignore the newest eight positions
 * when measuring gaps, so ordinary reordering does not count as loss.
 * Start at the first observed sequence (the peer may load earlier). */
static void TrackInputPacket(NpSession *s, uint32_t seq, uint32_t stamp, uint32_t now)
{
    uint32_t delta = seq - s->rx_latest;
    if (!s->rx_span || (delta && delta < 0x80000000u)) {
        /* Differences of intervals cancel clock offsets. Late packets
         * still repair the loss window but cannot rewind this sample. */
        uint32_t sent = stamp - s->rx_stamp, arrived = now - s->rx_time;
        if (s->rx_span && sent < 1000 && arrived < 1000) {
            uint32_t change = sent > arrived ? sent - arrived : arrived - sent;
            s->jitter_q8 = (15 * s->jitter_q8 + change * 256 + 8) / 16;
            s->stats.inbound_jitter_ms = (int)((s->jitter_q8 + 128) / 256);
        } else {
            s->jitter_q8 = 0;
            s->stats.inbound_jitter_ms = -1;
        }
        s->rx_time = now;
        s->rx_stamp = stamp;
        if (!s->rx_span || delta >= 64) {
            s->rx_mask = 1;
            s->rx_span = s->rx_span ? 64 : 1;
        } else {
            s->rx_mask = (s->rx_mask << delta) | 1;
            s->rx_span += delta;
            if (s->rx_span > 64) s->rx_span = 64;
        }
        s->rx_latest = seq;
    } else {
        unsigned age = s->rx_latest - seq;
        if (age >= s->rx_span) return;
        s->rx_mask |= UINT64_C(1) << age;
    }
    if (s->rx_span >= 24) {
        unsigned count = s->rx_span - 8, received = 0;
        for (uint64_t bits = s->rx_mask >> 8; bits; bits &= bits - 1) received++;
        s->stats.loss_pct = (int)(((count - received) * 100 + count / 2) / count);
    }
}

int Np_BeginRematch(NpSession *s, uint32_t now)
{
    if (s->resyncing || s->state != NP_PLAYING || s->rb || !s->peer_ts_valid) return 0;
    s->state = NP_REMATCH;
    s->accepted = s->peer_accepted = s->peer_present = s->reselect = 0;
    memset(s->result_votes, 0, sizeof(s->result_votes));
    s->result_depart = s->reselect_mask = s->result_mismatch = 0;
    s->next_match_hash = 0;
    if (s->group.count) {
        s->group.votes = 0;
        for (int i = 0; i < s->group.count; ++i) s->group.last[i] = now;
    }
    s->vote_begin = s->last_recv_ms = now;
    s->vote_sent = now - NP_RESEND_MS;
    return 1;
}

/* A vote is final for this match. Only the host runs the collective decision. */
void Np_RecordResultVote(NpSession *s, int seat, int choice, uint32_t hash)
{
    if (seat < 0 || seat >= 8 || choice < NP_RESULT_CONTINUE || choice > NP_RESULT_MENU ||
        s->result_votes[seat]) return;
    if (choice == NP_RESULT_CHARACTERS && !Np_VotesForStage(s->cfg.mode)) return;
    s->result_votes[seat] = choice;
    if (choice == NP_RESULT_CONTINUE && !Np_VotesForStage(s->cfg.mode) &&
        (!hash || hash != s->next_match_hash)) s->result_mismatch = 1;
}

int Np_ResultDecision(NpSession *s, int seats)
{
    int ready = 0, leave = 0;
    unsigned change = 0;
    for (int i = 0; i < seats; ++i) {
        int vote = s->result_votes[i];
        ready += vote != NP_RESULT_WAIT;
        leave |= vote >= NP_RESULT_LOBBY;
        if (vote == NP_RESULT_CHARACTERS) change |= 1u << i;
        if (vote == NP_RESULT_MENU && i) s->result_depart |= 1u << i;
    }
    if (leave || s->result_depart) return NP_RESULT_LOBBY;
    if (ready != seats) return NP_RESULT_WAIT;
    s->reselect_mask = change;
    return change ? NP_RESULT_CHARACTERS : NP_RESULT_CONTINUE;
}

static uint32_t NextId(uint32_t id) { return id == UINT32_MAX ? 1 : id + 1; }

/* Keep the socket and agreed content. A fresh session ID isolates late
 * input, checkpoints and votes from the previous match. */
static void Restart(NpSession *s, uint32_t now)
{
    NpLineup lineup = s->lineup;
    NpTransport tr = s->tr;
    NpMatchConfig cfg = s->cfg, local = s->local;
    uint32_t old = s->session_id;
    int auto_delay = s->auto_delay, capable = s->peer_rematch_delay;
    NpProbeFn probe = s->probe;
    void *probe_user = s->probe_user;
    Np_Init(s, &tr, s->is_host);
    s->lineup = lineup;
    s->auto_delay = auto_delay;
    s->peer_rematch_delay = capable;
    s->probe = probe;
    s->probe_user = probe_user;
    s->previous_id = old;
    s->session_id = NextId(old);
    s->cfg = cfg;
    s->local = local;
    s->cfg.seed = cfg.seed * 1664525u + 1013904223u;
    s->state = NP_CONNECTING;
    s->clock_init = 1;
    s->start_ms = s->last_recv_ms = now;
}

static void RestartPicker(NpSession *s, unsigned change, uint32_t now)
{
    NpPick picks[2] = { s->picks[0], s->picks[1] };
    Restart(s, now);
    s->selection = 1;
    s->state = NP_SELECT;
    s->reselect_mask = change;
    if (change) {
        for (int i = 0; i < 2; ++i) {
            s->picks[i] = picks[i];
            s->picks[i].vote = 0;
        }
    }
}

/* Selection uses p80. Require a sustained change before adjusting a rematch. */
static void ChooseDelay(NpSession *s, int rematch)
{
    if (!s->auto_delay || s->sample_count < (rematch ? 16u : 5u)) return;
    uint16_t sorted[16];
    unsigned count = s->sample_count < 16 ? s->sample_count : 16;
    for (unsigned i = 0; i < count; ++i) {
        unsigned j = i;
        while (j && sorted[j - 1] > s->samples[i]) {
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = s->samples[i];
    }
    int rtt = sorted[(count * 4 - 1) / 5];
    int delay = rtt <= 45 ? 2 : rtt <= 85 ? 3 : 4;
    if (rematch) {
        int current = s->cfg.delay;
        int median = (sorted[7] + sorted[8]) / 2;
        delay = current;
        if (current < 4 && median > (current == 2 ? 50 : 90)) delay++;
        if (current > 2 && rtt <= (current == 4 ? 80 : 40)) delay--;
    }
    if (delay <= s->cfg.max_prediction) s->cfg.delay = (uint8_t)delay;
}

static void RematchTick(NpSession *s, uint32_t now)
{
    if ((!s->lineup.active && now - s->vote_begin >= NP_REMATCH_MS) ||
        now - s->last_recv_ms > NP_VOTE_TIMEOUT_MS) {
        if (s->lineup.active && s->is_host && now - s->last_recv_ms > NP_VOTE_TIMEOUT_MS)
            s->result_depart |= 2;
        Fail(s, NP_DISCONNECTED, NP_DISC_TIMEOUT);
        return;
    }
    int decision = NP_RESULT_WAIT;
    if (s->lineup.active && s->is_host) {
        decision = Np_ResultDecision(s, 2);
        if (decision == NP_RESULT_LOBBY || (decision == NP_RESULT_CONTINUE && s->result_mismatch)) {
            Fail(s, NP_DISCONNECTED, NP_DISC_NONE);
            return;
        }
    } else if (!s->lineup.active && s->is_host && s->accepted && s->peer_accepted) {
        decision = s->reselect ? NP_RESULT_CHARACTERS : NP_RESULT_CONTINUE;
    }
    if (decision != NP_RESULT_WAIT) {
        if (decision == NP_RESULT_CHARACTERS) {
            uint8_t change = s->reselect_mask;
            RestartPicker(s, change, now);
            Queue(s, T_RESELECT, &change, 1, now);
            return;
        }
        int negotiate = s->auto_delay && s->peer_rematch_delay;
        if (negotiate) ChooseDelay(s, 1);
        Restart(s, now);
        Queue(s, T_START, &s->cfg.delay, negotiate ? 1 : 0, now);
        return;
    }
    if (now - s->vote_sent >= NP_RESEND_MS) {
        uint8_t b[HDR + 5], *p = b + HDR;
        Header(s, b, T_VOTE);
        P8(&p, s->lineup.active ? s->result_votes[!s->is_host] :
               s->accepted ? (s->reselect ? 2 : 1) : 0);
        if (s->cfg.mode >= NP_ARCADE_2) P32(&p, s->next_match_hash);
        Send(s, b, (int)(p - b));
        /* The peer may still need our last inputs to confirm its result. */
        if (!s->peer_present && s->final_len) Send(s, s->final_input, s->final_len);
        s->vote_sent = now;
    }
}

static void OfferConfig(NpSession *s, uint32_t now)
{
    uint8_t cb[NP_MAX_PACKET];
    int n = Np_PackConfig(&s->cfg, cb);
    s->state = NP_CONNECTING;
    s->last_recv_ms = now;
    Queue(s, T_CONFIG, cb, n, now);
}

/* A random cursor resolves locally before voting. Use the shared match
 * seed for the tie break without advancing the simulation RNG. */
uint32_t Np_StageWinner(const NpSession *s, uint32_t seed)
{
    if (!s->picks[0].vote || !s->picks[1].vote) return 0;
    return s->picks[seed >> 31].vote;
}

/* Probe during selection so the 50 ms cursor update interval is not
 * counted as network latency. Older guests can ignore these datagrams. */
static void SendProbe(NpSession *s, int type, uint32_t stamp)
{
    uint8_t packet[HDR + 4], *p = packet;
    p += Header(s, packet, type);
    P32(&p, stamp);
    Send(s, packet, sizeof(packet));
}

static void MeasureRtt(NpSession *s, int sample)
{
    if (s->stats.rtt_ms < 0) {
        s->stats.rtt_ms = sample;
    } else {
        int change = sample - s->last_rtt;
        if (change < 0) change = -change;
        s->stats.jitter_ms = (7 * s->stats.jitter_ms + change + 4) / 8;
        s->stats.rtt_ms = (7 * s->stats.rtt_ms + sample + 4) / 8;
    }
    s->last_rtt = sample;
}

static const NpPick *SelectionPick(const NpSession *s, int seat)
{
    return s->group.count ? &s->group.picks[seat] : &s->picks[seat];
}

unsigned Np_UsedPalettes(const NpSession *s, int seat, int ordinal, uint32_t fighter, int earlier_only)
{
    unsigned used = 0;
    int seats = s->group.count > 2 ? s->group.count : 2;
    for (int i = 0; i < seats && (!earlier_only || i <= seat); ++i) {
        const NpPick *pick = SelectionPick(s, i);
        int count = pick->selected + (pick->locked != 0);
        for (int j = 0; j < count; ++j) {
            if (i == seat && (j == ordinal || (earlier_only && j > ordinal))) continue;
            uint32_t key = j < pick->selected ? pick->previous[j] : pick->fighter;
            int color = j < pick->selected ? pick->colors[j] : pick->palette;
            if (key == fighter && color >= 1 && color <= 12) used |= 1u << (color - 1);
        }
    }
    return used;
}

int Np_SelectionColorsValid(const NpSession *s)
{
    if (!s->lineup.active) return 1;
    int seats = s->group.count > 2 ? s->group.count : 2;
    for (int i = 0; i < seats; ++i) {
        const NpPick *pick = SelectionPick(s, i);
        for (int j = 0; j < pick->selected + (pick->locked != 0); ++j) {
            uint32_t key = j < pick->selected ? pick->previous[j] : pick->fighter;
            int color = j < pick->selected ? pick->colors[j] : pick->palette;
            if (color >= 1 && color <= 12 &&
                (Np_UsedPalettes(s, i, j, key, 1) & (1u << (color - 1)))) return 0;
        }
    }
    return 1;
}

static int SelectionLocked(const NpSession *s)
{
    return s->cfg.mode != NP_PENDING && s->picks[0].locked && s->picks[1].locked &&
           Np_SelectionColorsValid(s) && (!Np_VotesForStage(s->cfg.mode) || Np_StageWinner(s, s->cfg.seed));
}

int Np_CanCommitSelection(const NpSession *s)
{
    return s->is_host && s->state == NP_SELECT && SelectionLocked(s) &&
           s->lock_tx && s->pick_ack >= s->lock_tx;
}

void Np_CommitSelection(NpSession *s, uint32_t now)
{
    if (s->group.count && s->is_host && s->state == NP_SELECT) {
        s->state = NP_CONNECTING;
        s->start_ms = now;
        s->group.sent = now - NP_RESEND_MS;
        return;
    }
    if (Np_CanCommitSelection(s)) {
        ChooseDelay(s, 0);
        OfferConfig(s, now);
    }
}

/* Absolute cursor updates double as keepalives. Repeat locks until CONFIG.
 * Echo the last seen sequence so a previous lock cannot commit a new pick. */
static void SendPick(NpSession *s, uint32_t now)
{
    uint8_t b[NP_MAX_PACKET], *p = b;
    NpPick pick = s->picks[!s->is_host];
    p += Header(s, b, T_PICK);
    P32(&p, ++s->pick_tx);
    P32(&p, s->pick_rx);
    int ready = !Np_VotesForStage(s->cfg.mode) ? pick.locked : pick.vote != 0;
    if (!ready) s->lock_tx = 0;
    else if (!s->lock_tx) s->lock_tx = s->pick_tx;
    P32(&p, pick.fighter);
    P8(&p, pick.palette);
    P8(&p, pick.locked);
    P32(&p, pick.vote);
    P8(&p, s->cfg.mode);
    P8(&p, pick.selected);
    for (int i = 0; i < 3; ++i) {
        P32(&p, pick.previous[i]);
        P8(&p, pick.colors[i]);
    }
    if (s->is_host) {
        P16(&p, s->cfg.logical_width);
        memcpy(p, s->cfg.stage, sizeof(s->cfg.stage));
        p += sizeof(s->cfg.stage);
    }
    Send(s, b, (int)(p - b));
    s->pick_sent = now;
}

/* Both sides replay their own snapshots. Only checkpoint numbers and hashes
 * cross the network until replay fails. Repeated requests get the cached answer. */
static void EndDesync(NpSession *s, int32_t base, int32_t frame, const char *reason)
{
    uint8_t packet[HDR + 8], *p = packet;
    s->desync_reason = reason;
    s->desync_after = base;
    s->desync_frame = frame;
    s->resyncing = 0;
    s->state = NP_DESYNC;
    p += Header(s, packet, T_DESYNC);
    P32(&p, (uint32_t)frame);
    P32(&p, (uint32_t)base);
    for (int i = 0; i < 3; ++i) Send(s, packet, sizeof(packet));
}

static void SendRecovery(NpSession *s, int reply, uint32_t now)
{
    uint8_t packet[NP_MAX_PACKET], *p = packet;
    int transfer = !reply && s->transferring && s->is_host;
    p += Header(s, packet, reply ? T_RECOVERED : transfer ? T_HOST_STATE : T_RECOVER);
    P32(&p, (uint32_t)s->recovery_base);
    P32(&p, (uint32_t)s->recovery_frame);
    P32(&p, s->recovery_base_hash);
    P32(&p, s->recovery_hash);
    if (transfer) {
        int total = s->rb->exported_count;
        if (total <= 0 || total > RB_RECOVERY_WORDS) return;
        for (int sent = 0; sent < NP_STATE_BURST; ++sent) {
            int offset = s->transfer_next;
            uint8_t *chunk = p;
            int end = total - offset > NP_STATE_CHUNK_WORDS ? offset + NP_STATE_CHUNK_WORDS : total;
            P16(&chunk, (uint16_t)total);
            P16(&chunk, (uint16_t)offset);
            for (int i = offset; i < end; ++i) P32(&chunk, s->rb->exported[i]);
            Send(s, packet, (int)(chunk - packet));
            s->transfer_next = end < total ? end : 0;
            if (!s->transfer_next) break;
        }
    } else {
        Send(s, packet, (int)(p - packet));
    }
    s->recovery_sent = now;
}

/* Replay from the common checkpoint. When that is impossible (none yet, the history is too short, or a Turns
 * fighter change dropped the snapshots before it) the state is compared and corrected at `frame` itself: the
 * host exports it from its snapshot and the guest installs it. A proposal with base == frame asks for that. */
static int StartRecovery(NpSession *s, int32_t base, int32_t frame, uint32_t now)
{
    int replay = base >= 0 && base < frame && Rb_FrameHash(s->rb, base, &s->recovery_base_hash) &&
                 Rb_Recover(s->rb, base, frame);
    s->recovery_direct = !replay;
    if (!replay) {
        s->recovery_base_hash = 0;
        if (base < 0 || base > frame) base = frame;
        if (s->is_host && !Rb_ExportFrame(s->rb, frame)) {
            EndDesync(s, base, frame, "host state unavailable");
            return 0;
        }
    }
    if (!Rb_FrameHash(s->rb, frame, &s->recovery_hash)) {
        EndDesync(s, base, frame, "local replay unavailable");
        return 0;
    }
    if (s->recovery_direct && !s->is_host) s->recovery_hash = ~s->recovery_hash;   /* the guest has nothing to offer */
    s->transferring = 0;
    s->transfer_words = s->transfer_chunks = s->transfer_next = 0;
    memset(s->transfer_seen, 0, sizeof(s->transfer_seen));
    s->resync_attempts++;
    s->resyncing = 1;
    s->recovery_wait_frame = 0;
    s->recovery_base = base;
    s->recovery_frame = frame;
    s->recovery_started = now;
    s->my_cp_frame = frame;
    s->my_cp_hash = s->recovery_hash;
    return 1;
}

/* Chunks are independently retransmitted by the host. Apply only a complete
 * set for this checkpoint and fingerprint. No peer pointer is ever received. */
static int CollectHostState(NpSession *s, const uint8_t *p, int count, uint32_t hash)
{
    unsigned total = G16(&p), offset = G16(&p);
    if (!total || total > RB_RECOVERY_WORDS || offset >= total || offset % NP_STATE_CHUNK_WORDS) return 0;
    unsigned words = total - offset;
    if (words > NP_STATE_CHUNK_WORDS) words = NP_STATE_CHUNK_WORDS;
    if ((unsigned)count != words) return 0;
    if (!s->transfer_words) {
        s->transfer_words = total;
        s->transfer_hash = hash;
    }
    if (s->transfer_words != total || s->transfer_hash != hash) return 0;
    unsigned chunk = offset / NP_STATE_CHUNK_WORDS;
    if (!s->transfer_seen[chunk]) {
        for (unsigned i = 0; i < words; ++i) s->rb->exported[offset + i] = G32(&p);
        s->transfer_seen[chunk] = 1;
        ++s->transfer_chunks;
    }
    return s->transfer_chunks == (total + NP_STATE_CHUNK_WORDS - 1) / NP_STATE_CHUNK_WORDS;
}

static void ReceiveRecovery(NpSession *s, const uint8_t *p, int type, int count, uint32_t now)
{
    int reply = type == T_RECOVERED;
    if (type == T_HOST_STATE && s->is_host) return;
    int32_t base = (int32_t)G32(&p);
    int32_t frame = (int32_t)G32(&p);
    uint32_t base_hash = G32(&p);
    uint32_t result = G32(&p);
    if (frame <= 0 || frame % NP_CHECKPOINT_EVERY || base < 0 ||
        base > frame || base % NP_CHECKPOINT_EVERY) return;
    if (s->resync_successes && frame <= s->last_cp_checked && frame == s->recovery_frame &&
        base == s->recovery_base && base_hash == s->recovery_base_hash && !s->resyncing) {
        /* One acknowledgement covers the whole retransmitted burst. */
        if (!reply && (type != T_HOST_STATE || now - s->recovery_sent >= NP_RESEND_MS / 2))
            SendRecovery(s, 1, now);
        return;
    }
    if (s->state != NP_PLAYING || !s->rb || frame <= s->last_cp_checked) return;
    int same = frame == s->recovery_frame && base == s->recovery_base;
    if (reply && (!same || !s->resyncing)) return;
    if (s->resyncing && !same) {
        /* Reordered checkpoints can make both sides start recovery with
         * different frames. The host keeps its proposal and the guest
         * follows it, ignoring replies to the abandoned proposal. */
        if (s->is_host || reply) return;
        s->resyncing = 0;
        s->recovery_wait_frame = frame;
    }
    if (!s->resyncing) {
        if (reply || frame > s->rb->confirmed) return;
        if (!StartRecovery(s, base, frame, now)) return;
    }
    if (!s->recovery_direct && base < frame && s->recovery_base_hash != base_hash) {
        EndDesync(s, base, frame, "recovery base hash differs");
        return;
    }
    if (s->recovery_hash != result) {
        /* One local replay, then one authoritative correction per incident.
         * Lost packets resend the same result without restarting the timer. */
        if (s->is_host && (s->rb->exported_count <= 0 ||
            s->rb->exported_count > RB_RECOVERY_WORDS)) {
            EndDesync(s, base, frame, "host state unavailable");
            return;
        }
        if (!s->transferring) {
            s->transferring = 1;
            s->recovery_started = now;
            s->resync_attempts++;
            SendRecovery(s, 0, now);
        }
        if (type != T_HOST_STATE) return;
        if (!CollectHostState(s, p, count, result)) return;
        if (!Rb_ApplyHostState(s->rb, frame, result, s->rb->exported, s->transfer_words)) {
            EndDesync(s, base, frame, "host state could not be applied");
            return;
        }
        s->my_cp_hash = s->recovery_hash = result;
    }
    if (s->transferring) s->host_recoveries++;
    if (!reply) SendRecovery(s, 1, now);
    s->last_cp_checked = frame;
    s->resyncing = 0;
    s->resync_successes++;
}

/* Optional protocol 7 telemetry. Keep it outside the input and keepalive
 * paths so a lost report cannot stall a match or affect adaptive delay. */
static void ExchangeStats(NpSession *s, uint32_t now)
{
    if (s->report_valid && now - s->report_received >= 1500) {
        s->stats.peer_rtt_ms = s->stats.outbound_jitter_ms = s->stats.outbound_loss_pct = -1;
    }
    if (now - s->report_sent < 250 || !s->peer_ts_valid) return;
    uint8_t buf[HDR + 9], *p = buf;
    p += Header(s, buf, T_STATS);
    P32(&p, s->tx_sequence);
    P16(&p, (uint16_t)s->stats.rtt_ms);
    P16(&p, (uint16_t)s->stats.inbound_jitter_ms);
    P8(&p, (uint8_t)s->stats.loss_pct);
    Send(s, buf, sizeof(buf));
    s->report_sent = now;
}


/* ---- Naming the file behind a content mismatch ------------------------------------------------------------
 * Request: step, kind, key(4), then the manifest of the entity (kind 0: text length and the local fault text).
 * Reply:   step, found, then the host's manifest. The guest asks one entity per step until a difference shows up.
 * Both sides keep the text in content_detail. Requests are repeated until answered, so no reliable slot is needed. */
void Np_SetContentHooks(NpSession *s, const NpContentHooks *hooks)
{
    s->content = *hooks;
}

static void ContentDetail(NpSession *s, const char *name, const char *text)
{
    if (s->content_detail[0]) return;
    snprintf(s->content_detail, sizeof(s->content_detail), "%.39s: %.78s", name && *name ? name : "arquivo", text);
}

int NpContent_Request(NpSession *s, uint32_t now, uint8_t *out, int cap)
{
    if (!s->content_local || s->content_done || !s->content.enumerate || cap < 8) return 0;
    if (!s->content_started) s->content_started = now ? now : 1;
    if (now - s->content_started > 6000u) { s->content_done = 1; return 0; }
    if (s->content_sent && now - s->content_sent < 150u) return 0;
    for (;;) {
        if (!s->content_built) {
            if (s->content_step == 0) {
                const char *fault = (s->mismatch & NP_MM_MISSING) && s->content.fault ? s->content.fault(s->content.user) : NULL;
                if (!fault || !*fault) { s->content_step = 1; continue; }
                s->content_kind = 0;
                snprintf(s->content_name, sizeof(s->content_name), "%s", "arquivo");
                snprintf(s->content_detail, sizeof(s->content_detail), "%s", fault);
            } else if (!s->content.enumerate(s->content.user, s->mismatch, s->content_step - 1, &s->content_kind,
                                             &s->content_key, &s->content_mine, s->content_name)) {
                s->content_done = 1;
                if (!s->content_detail[0])
                    snprintf(s->content_detail, sizeof(s->content_detail), "nenhum arquivo difere; confira ordem, paleta ou elenco");
                return 0;
            }
            s->content_built = 1;
        }
        break;
    }
    int n = 0;
    out[n++] = (uint8_t)s->content_step;
    out[n++] = (uint8_t)s->content_kind;
    out[n++] = (uint8_t)s->content_key; out[n++] = (uint8_t)(s->content_key >> 8);
    out[n++] = (uint8_t)(s->content_key >> 16); out[n++] = (uint8_t)(s->content_key >> 24);
    if (s->content_kind == 0) {
        int len = (int)strlen(s->content_detail);
        if (len > 100) len = 100;
        out[n++] = (uint8_t)len;
        memcpy(out + n, s->content_detail, (size_t)len);
        n += len;
    } else {
        int packed = Cd_Pack(&s->content_mine, out + n, cap - n);
        if (packed < 0) { s->content_done = 1; return 0; }
        n += packed;
    }
    s->content_sent = now ? now : 1;
    return n;
}

void NpContent_Reply(NpSession *s, const uint8_t *p, int n)
{
    if (n < 2 || !s->content_local || s->content_done || p[0] != s->content_step || !s->content_built) return;
    if (s->content_step == 0) { s->content_done = 1; return; }
    if (!p[1]) {
        s->content_detail[0] = 0;
        ContentDetail(s, s->content_name, "nao existe no outro aparelho");
        s->content_done = 1;
        return;
    }
    CdManifest *theirs = malloc(sizeof(*theirs));
    if (!theirs) return;
    char text[CD_TEXT];
    if (Cd_Unpack(theirs, p + 2, n - 2) >= 0 && Cd_Describe(&s->content_mine, theirs, text, sizeof(text))) {
        s->content_detail[0] = 0;
        ContentDetail(s, s->content_name, text);
        s->content_done = 1;
    } else {
        s->content_step++;
        s->content_built = 0;
        s->content_sent = 0;
    }
    free(theirs);
}

/* Host: compares the guest's entity with its own files. Returns the reply body (0: ignore the request). */
int NpContent_Answer(NpSession *s, const uint8_t *req, int n, uint8_t *out, int cap)
{
    if (n < 6 || cap < 2 || !s->content.build) return 0;
    int step = req[0], kind = req[1];
    uint32_t key = (uint32_t)req[2] | (uint32_t)req[3] << 8 | (uint32_t)req[4] << 16 | (uint32_t)req[5] << 24;
    out[0] = (uint8_t)step; out[1] = 0;
    if (kind == 0) {                       /* the guest could not read one of its own files */
        if (n >= 7 && req[6] <= n - 7 && !s->content_detail[0]) {
            char text[100];
            int len = req[6] < (int)sizeof(text) - 1 ? req[6] : (int)sizeof(text) - 1;
            memcpy(text, req + 7, (size_t)len); text[len] = 0;
            snprintf(s->content_detail, sizeof(s->content_detail), "outro aparelho: %s", text);
        }
        return 2;
    }
    CdManifest *remote = malloc(sizeof(*remote)), *local = malloc(sizeof(*local));
    int len = 2;
    char name[40] = "", text[CD_TEXT];
    if (remote && local && Cd_Unpack(remote, req + 6, n - 6) >= 0) {
        if (s->content.build(s->content.user, kind, key, local, name)) {
            if (Cd_Describe(local, remote, text, sizeof(text))) ContentDetail(s, name[0] ? name : Cd_EntityName(kind), text);
            int packed = Cd_Pack(local, out + 2, cap - 2);
            if (packed >= 0) { out[1] = 1; len = 2 + packed; }
        } else {
            ContentDetail(s, Cd_EntityName(kind), "ausente neste aparelho");
        }
    }
    free(remote); free(local);
    return len;
}

static void ContentSend(NpSession *s, int type, const uint8_t *body, int len)
{
    uint8_t b[NP_MAX_PACKET], *p = b;
    p += Header(s, b, type);
    if (len > NP_MAX_PACKET - (int)(p - b)) return;
    memcpy(p, body, (size_t)len);
    Send(s, b, (int)(p - b) + len);
}

static void ContentTick(NpSession *s, uint32_t now)
{
    uint8_t body[NP_MAX_PACKET];
    int n = NpContent_Request(s, now, body, (int)sizeof(body) - HDR);
    if (n > 0) ContentSend(s, T_CONTENT, body, n);
}

static void OnPacket(NpSession *s, const uint8_t *d, int len, uint32_t now)
{
    const uint8_t *p = d;
    uint16_t magic;
    uint8_t proto, type;
    uint32_t sid;

    if (len < HDR) { s->stats.bad_packets++; return; }
    magic = G16(&p); proto = G8(&p); type = G8(&p); sid = G32(&p);
    if (magic != MAGIC) { s->stats.bad_packets++; return; }
    s->stats.received++;
    if (type == T_REJECT && !s->is_host) {
        if (len >= HDR + 6) { p += 2; s->mismatch = G32(&p); }
        s->state = NP_MISMATCH;
        return;
    }
    if (type == T_HELLO) {
        uint32_t eng;
        uint16_t sq;
        if (!s->is_host || len < HDR + 6) { s->stats.bad_packets++; return; }
        sq = G16(&p);
        eng = G32(&p);
        SendAck(s, sq);
        if (s->state != NP_HOST_WAITING) return;        /* retransmitted HELLO: the CONFIG resend handles it */
        s->last_recv_ms = now;
        if (proto != NP_PROTO_VERSION || eng != s->cfg.engine_version) {
            uint8_t pl[4], *q = pl;
            uint32_t mm = (proto != NP_PROTO_VERSION ? NP_MM_PROTO : 0) | (eng != s->cfg.engine_version ? NP_MM_ENGINE : 0);
            P32(&q, mm);
            Queue(s, T_REJECT, pl, 4, now);
            return;
        }
        s->peer_rematch_delay = len >= HDR + 7 && (G8(&p) & 1);
        if (s->selection) s->state = NP_SELECT;
        else OfferConfig(s, now);
        return;
    }
    if (type == T_PING || type == T_PONG) {
        if (len != HDR + 4 || proto != NP_PROTO_VERSION || sid != s->session_id ||
            s->state != NP_SELECT) return;
        uint32_t stamp = G32(&p);
        if (type == T_PING && !s->is_host) {
            SendProbe(s, T_PONG, stamp);
        } else if (type == T_PONG && s->is_host && s->probe_pending && stamp == s->probe_sent) {
            s->probe_pending = 0;
            uint32_t elapsed = now - stamp;
            if (elapsed < 1000) {
                MeasureRtt(s, (int)elapsed);
                s->samples[s->sample_count++ % 16] = (uint16_t)elapsed;
            }
        }
        return;
    }
    if (type == T_PICK) {
        int first = !s->is_host && !s->session_id && s->state == NP_CONNECTING;
        if (!s->selection || proto != NP_PROTO_VERSION || !sid ||
            (!first && (s->state != NP_SELECT || sid != s->session_id)) ||
            len != HDR + 35 + (s->is_host ? 0 : 2 + (int)sizeof(s->cfg.stage))) return;
        uint32_t seq = G32(&p);
        uint32_t ack = G32(&p);
        NpPick pick;
        pick.fighter = G32(&p);
        pick.palette = G8(&p);
        pick.locked = G8(&p);
        pick.vote = G32(&p);
        unsigned mode = G8(&p);
        pick.selected = G8(&p);
        if (mode > NP_LAST_MODE || pick.selected >= Np_PickerCount(s, mode, s->is_host) ||
            (pick.locked && pick.selected + 1 != Np_PickerCount(s, mode, s->is_host)) ||
            (s->is_host && mode != s->cfg.mode) ||
            (!s->is_host && s->cfg.mode && mode != s->cfg.mode)) return;
        for (int i = 0; i < 3; ++i) {
            pick.previous[i] = G32(&p);
            pick.colors[i] = G8(&p);
            if (i < pick.selected && (!pick.previous[i] || !pick.colors[i] || pick.colors[i] > 12)) return;
        }
        if (pick.vote && !pick.locked) return;
        if (ack > s->pick_tx || seq <= s->pick_rx || pick.palette > 12 || pick.locked > 1 ||
            (pick.locked && (!pick.fighter || !pick.palette))) return;
        if (!s->is_host) {
            uint16_t width = G16(&p);
            if (!Np_RenderWidth(width) || (!first && width != s->cfg.logical_width)) return;
            s->cfg.logical_width = width;
        }
        if (first) {
            s->session_id = sid;
            s->out_pending = 0;
            s->state = NP_SELECT;
        }
        if (!s->is_host && (first || !s->pick_rx)) {
            memcpy(s->cfg.stage, p, sizeof(s->cfg.stage));
            s->cfg.stage[sizeof(s->cfg.stage)-1] = 0;
        }
        s->last_recv_ms = now;
        s->cfg.mode = mode;
        s->pick_rx = seq;
        s->pick_ack = ack;
        s->picks[s->is_host] = pick;
        return;
    }
    if (type == T_CONFIG && s->selection) {
        if (s->is_host || !s->session_id || sid != s->session_id || !SelectionLocked(s)) return;
        if (s->state == NP_SELECT) s->state = NP_CONNECTING;
    }
    if (type == T_RESELECT) {
        if (proto != NP_PROTO_VERSION || s->is_host || len != HDR + 3) return;
        if (s->state == NP_REMATCH && s->accepted &&
            (s->lineup.active ? p[2] && p[2] <= 3 &&
                 s->result_votes[1] <= NP_RESULT_CHARACTERS : s->reselect) &&
            sid == NextId(s->session_id)) {
            RestartPicker(s, p[2], now);
        }
        /* Retransmissions can arrive after the guest enters selection. */
        if (sid == s->session_id && s->selection) SendAck(s, G16(&p));
        return;
    }
    if (s->state == NP_REMATCH && !s->is_host && s->accepted &&
        (s->lineup.active ? s->result_votes[1] == NP_RESULT_CONTINUE : !s->reselect) &&
        type == T_START && sid == NextId(s->session_id)) {
        if (len == HDR + 3) {
            uint8_t delay = p[2];
            if (delay < 2 || delay > 4 || delay > s->cfg.max_prediction) {
                s->stats.bad_packets++;
                return;
            }
            s->cfg.delay = delay;
        } else if (len != HDR + 2) return;
        Restart(s, now);
    }
    if (type == T_BYE && (((s->state == NP_CONNECTING || s->state == NP_SELECT) && s->previous_id && sid == s->previous_id) ||
                          (s->state == NP_REMATCH && s->accepted && sid == NextId(s->session_id)))) {
        Fail(s, NP_DISCONNECTED, NP_DISC_PEER_LEFT);
        return;
    }
    if (type != T_CONFIG && !(type == T_ACK && !s->is_host && s->session_id == 0) && sid != s->session_id) { s->stats.bad_packets++; return; }
    if (type == T_STATS) {
        if (proto != NP_PROTO_VERSION || len != HDR + 9 || s->state != NP_PLAYING || !s->rb) return;
        uint32_t seq = G32(&p);
        if (s->report_valid && (int32_t)(seq - s->report_seq) <= 0) return;
        unsigned rtt = G16(&p), jitter = G16(&p), loss = G8(&p);
        s->stats.peer_rtt_ms = rtt < 5000 ? (int)rtt : -1;
        s->stats.outbound_jitter_ms = jitter < 1000 ? (int)jitter : -1;
        s->stats.outbound_loss_pct = loss <= 100 ? (int)loss : -1;
        s->report_valid = 1;
        s->report_seq = seq;
        s->report_received = now;
        return;
    }
    s->last_recv_ms = now;
    switch (type) {
    case T_VOTE:
        if (s->state == NP_REMATCH && len == HDR + (s->cfg.mode >= NP_ARCADE_2 ? 5 : 1)) {
            int accepted = G8(&p);
            if (s->lineup.active) {
                Np_RecordResultVote(s, s->is_host ? 1 : 0, accepted,
                                    Np_VotesForStage(s->cfg.mode) ? 0 : G32(&p));
                s->peer_present = 1;
                s->peer_accepted = s->result_votes[s->is_host ? 1 : 0] != NP_RESULT_WAIT;
                break;
            }
            if (s->cfg.mode >= NP_ARCADE_2 &&
                (!s->next_match_hash || G32(&p) != s->next_match_hash ||
                 (accepted != 0 && accepted != (s->reselect ? 2 : 1)))) {
                s->mismatch = NP_MM_RULES;
                s->state = NP_MISMATCH;
                return;
            }
            s->peer_present = 1;
            if (accepted == (s->reselect ? 2 : 1)) s->peer_accepted = 1;
        }
        break;
    case T_CONFIG: {
        uint16_t sq;
        uint8_t pl[8], *q = pl;
        if (s->is_host || len < HDR + 2) return;
        sq = G16(&p);
        SendAck(s, sq);
        if (s->state != NP_CONNECTING || s->in_seq_valid) return;       /* duplicate */
        s->in_seq_valid = 1; s->in_seq_seen = sq;
        NpMatchConfig offered;
        if (Np_UnpackConfig(&offered, p, len - HDR - 2) < 0 ||
            (s->selection && (offered.mode != s->cfg.mode ||
                              offered.logical_width != s->cfg.logical_width))) { s->stats.bad_packets++; return; }
        s->cfg = offered;
        s->session_id = sid;
        if (s->out_type == T_HELLO) s->out_pending = 0;
        s->local.seed = s->cfg.seed;
        if (s->probe && !s->probe(s->probe_user, &s->cfg, &s->local)) {
            s->mismatch = NP_MM_MISSING;
        } else {
            s->local.proto_version = NP_PROTO_VERSION;   /* never taken from the probe */
            s->mismatch = Np_CompareConfig(&s->cfg, &s->local);
        }
        P8(&q, s->mismatch == 0); P32(&q, s->mismatch);
        Queue(s, T_READY, pl, 5, now);
        if (s->mismatch) {
            s->state = NP_MISMATCH;
            s->content_step = s->content_done = s->content_built = 0;
            s->content_sent = s->content_started = 0;
            s->content_detail[0] = 0;
            s->content_local = (s->mismatch & (NP_MM_SHARED | NP_MM_STAGE | NP_MM_CHAR0 | NP_MM_CHAR1 | NP_MM_MISSING)) != 0;
        }
        break;
    }
    case T_CONTENT: {
        uint8_t reply[NP_MAX_PACKET];
        int n = s->is_host ? NpContent_Answer(s, p, len - HDR, reply, (int)sizeof(reply) - HDR) : 0;
        if (n > 0) ContentSend(s, T_CONTENT_R, reply, n);
        break;
    }
    case T_CONTENT_R:
        if (!s->is_host) NpContent_Reply(s, p, len - HDR);
        break;
    case T_READY: {
        uint16_t sq; uint8_t ok;
        if (!s->is_host || len < HDR + 7) return;
        sq = G16(&p); ok = G8(&p);
        SendAck(s, sq);
        if (s->state != NP_CONNECTING) return;
        if (s->out_type == T_CONFIG) s->out_pending = 0;
        if (!ok) {
            /* content_detail is not cleared here: the guest's question can arrive before this READY */
            s->mismatch = G32(&p); s->state = NP_MISMATCH;
            return;
        }
        Queue(s, T_START, NULL, 0, now);
        StartPlaying(s);
        break;
    }
    case T_START: {
        uint16_t sq;
        if (s->is_host || len < HDR + 2) return;
        sq = G16(&p);
        SendAck(s, sq);
        if (s->state == NP_CONNECTING && s->mismatch == 0 && (!s->selection || s->in_seq_valid)) {
            if (s->out_type == T_READY) s->out_pending = 0;
            StartPlaying(s);
        }
        break;
    }
    case T_ACK: {
        uint16_t sq;
        if (len < HDR + 2) return;
        sq = G16(&p);
        if (s->out_pending && sq == s->out_seq) {
            s->out_pending = 0;
            if (s->state == NP_CONNECTING && s->is_host && s->out_type == T_START)
                StartPlaying(s);
        }
        break;
    }
    case T_RECOVER:
    case T_RECOVERED:
    case T_HOST_STATE:
        if (proto != NP_PROTO_VERSION || (s->state != NP_PLAYING && s->state != NP_REMATCH)) return;
        if (type == T_HOST_STATE) {
            if (len <= HDR + 20 || len > NP_MAX_PACKET || (len - HDR - 20) % 4) return;
        } else if (len != HDR + 16) return;
        ReceiveRecovery(s, p, type, type == T_HOST_STATE ? (len - HDR - 20) / 4 : 0, now);
        break;
    case T_DESYNC:
        if (len >= HDR + 8 && (s->state == NP_PLAYING || s->state == NP_REMATCH)) {
            s->desync_frame = (int32_t)G32(&p);
            s->desync_after = (int32_t)G32(&p);
            s->desync_reason = "peer ended recovery";
            s->state = NP_DESYNC;
        }
        break;
    case T_BYE:
        if (s->state == NP_REMATCH && s->lineup.active && s->is_host) s->result_depart |= 2;
        if (s->state == NP_PLAYING || s->state == NP_CONNECTING || s->state == NP_REMATCH || s->state == NP_SELECT) Fail(s, NP_DISCONNECTED, NP_DISC_PEER_LEFT);
        break;
    case T_INPUT: {
        uint32_t ts, echo; uint16_t hold; int32_t start, ack, cpf, i; uint32_t cph; uint8_t cnt;
        if (len < HDR + 4 + 4 + 2 + 4 + 4 + 4 + 4 + 1) { s->stats.bad_packets++; return; }
        if (s->state != NP_PLAYING || s->rb == NULL) return;
        if (!s->is_host && s->out_type == T_READY) s->out_pending = 0;
        if (s->is_host && s->out_type == T_START) s->out_pending = 0;
        ts = G32(&p); echo = G32(&p); hold = G16(&p);
        start = (int32_t)G32(&p); ack = (int32_t)G32(&p); cpf = (int32_t)G32(&p); cph = G32(&p); cnt = G8(&p);
        if (cnt > NP_MAX_REDUNDANCY || len < HDR + 27 + 2 * cnt) { s->stats.bad_packets++; return; }
        /* A reordered input can fill a gap, but an old timestamp must not
         * replace a newer echo or bias the RTT used for rematches. */
        if (!s->peer_ts_valid || (int32_t)(ts - s->peer_ts) > 0) {
            s->peer_ts = ts; s->peer_ts_rx_ms = now; s->peer_ts_valid = 1;
            if (echo != 0) {
                int sample = (int)(now + 1 - echo) - (int)hold;
                if (sample >= 0 && sample < 5000) {
                    MeasureRtt(s, sample);
                    if (s->auto_delay && s->is_host && now - s->fight_sample_ms >= 500) {
                        s->samples[s->sample_count++ % 16] = (uint16_t)sample;
                        s->fight_sample_ms = now;
                    }
                }
            }
        }
        for (i = 0; i < cnt; i++) {
            RbInput in = G16(&p);
            if (start + i < s->rb->next_remote) s->stats.duplicated_inputs++;
            Rb_AddRemote(s->rb, start + i, in);
        }
        /* Optional v2 trailer. Older peers send only the inputs. */
        if (len == HDR + 27 + 2 * cnt + 4) TrackInputPacket(s, G32(&p), ts, now);
        if (ack > s->peer_ack) s->peer_ack = ack;
        if (cpf > s->peer_cp_frame) { s->peer_cp_frame = cpf; s->peer_cp_hash = cph; }
        break;
    }
    default:
        s->stats.bad_packets++;
    }
}

static void SendInputs(NpSession *s, uint32_t now)
{
    uint8_t b[NP_MAX_PACKET], *p = b;
    int32_t start = s->peer_ack, end = s->rb->next_local, i, cnt;
    uint32_t hold = s->peer_ts_valid ? now - s->peer_ts_rx_ms : 0;

    if (start < s->rb->delay) start = s->rb->delay;
    if (end - start > NP_MAX_REDUNDANCY) start = end - NP_MAX_REDUNDANCY;
    cnt = end > start ? end - start : 0;
    p += Header(s, b, T_INPUT);
    P32(&p, now + 1);
    P32(&p, s->peer_ts_valid ? s->peer_ts : 0);
    P16(&p, (uint16_t)(hold > 65535 ? 65535 : hold));
    P32(&p, (uint32_t)start);
    P32(&p, (uint32_t)s->rb->next_remote);
    P32(&p, (uint32_t)s->my_cp_frame);
    P32(&p, s->my_cp_hash);
    P8(&p, (uint8_t)cnt);
    for (i = 0; i < cnt; i++) {
        RbInput in = 0;
        Rb_GetLocal(s->rb, start + i, &in);
        P16(&p, in);
    }
    P32(&p, s->tx_sequence++);
    s->final_len = (int)(p - b);
    memcpy(s->final_input, b, s->final_len);
#ifdef MUGEN_ANDROID_DIAG
    SendDiagnosticInput(s, b, s->final_len, now);
#else
    Send(s, b, s->final_len);
#endif
}

static void Checkpoints(NpSession *s, uint32_t now)
{
    RbSession *rb = s->rb;
    int32_t cp = rb->confirmed >= 0 ? rb->confirmed / NP_CHECKPOINT_EVERY * NP_CHECKPOINT_EVERY : -1;
    uint32_t h;

    if (cp > s->my_cp_frame && Rb_FrameHash(rb, cp, &h)) { s->my_cp_frame = cp; s->my_cp_hash = h; }
    if (s->peer_cp_frame > s->last_cp_checked && s->peer_cp_frame <= rb->confirmed) {
        if (!Rb_FrameHash(rb, s->peer_cp_frame, &h)) return;
        if (h != s->peer_cp_hash) {
            if (StartRecovery(s, s->last_cp_checked, s->peer_cp_frame, now))
                SendRecovery(s, 0, now);
            return;
        }
        s->last_cp_checked = s->peer_cp_frame;
    }
}

/* Compare how far each player is ahead of the last input received from
 * the other. Equal transmission delays cancel out. Only count fresh input
 * frontiers, never duplicate packets or the same sample during a stall. */
int Np_ShouldPace(NpSession *s)
{
    RbSession *rb = s->rb;
    if (!rb || rb->next_remote == s->measured_remote) return 0;
    s->measured_remote = rb->next_remote;
    int local = rb->next_local - rb->next_remote;
    /* A slower peer can already have received inputs for its future frames. */
    int remote = rb->next_remote - s->peer_ack;
    if (local < 2 || s->peer_ack > rb->next_local || local - remote < 4) {
        s->lead_samples = 0;
        return 0;
    }
    if (++s->lead_samples < 20 || rb->first_bad >= 0) return 0;
    s->lead_samples = 0;
    s->pace_holds++;
    return 1;
}

void Np_Update(NpSession *s, uint32_t now)
{
    uint8_t buf[NP_MAX_PACKET];
    int n, guard = 0;
    if (s->group.count) { NpGroup_Update(s, now); return; }

    if (s->state == NP_IDLE || s->state == NP_DISCONNECTED || s->state == NP_MISMATCH || s->state == NP_DESYNC) {
        /* keep acking so the peer learns about the mismatch / we do not leave its reliable message hanging */
        if (s->state == NP_MISMATCH) {
            while (guard++ < 64 && (n = s->tr.recv(s->tr.user, buf, sizeof(buf))) > 0) OnPacket(s, buf, n, now);
            ContentTick(s, now);
            if (s->out_pending && now - s->out_sent_ms >= NP_RESEND_MS) { s->out_sent_ms = now; Send(s, s->out_buf, s->out_len); }
        }
        return;
    }
    if (!s->clock_init) { s->clock_init = 1; s->start_ms = s->last_recv_ms = now; }
    while (guard++ < 64 && (n = s->tr.recv(s->tr.user, buf, sizeof(buf))) > 0) {
        if (NpGroup_Welcome(s, buf, n, now)) return;
        OnPacket(s, buf, n, now);
    }
    if (s->out_pending && now - s->out_sent_ms >= NP_RESEND_MS) {
        s->out_sent_ms = now;
        Send(s, s->out_buf, s->out_len);
    }
    if (s->state == NP_SELECT) {
        if (now - s->last_recv_ms > 15000) Fail(s, NP_DISCONNECTED, NP_DISC_TIMEOUT);
        else {
            if (!s->pick_tx || now - s->pick_sent >= 50) SendPick(s, now);
            if (s->auto_delay && s->is_host && now - s->probe_sent >= 200) {
                s->probe_sent = now;
                s->probe_pending = 1;
                SendProbe(s, T_PING, now);
            }
        }
        return;
    }
    if (s->state == NP_REMATCH) { RematchTick(s, now); return; }
    if (s->state == NP_HOST_WAITING) return;
    if (s->tr.connection_type) s->stats.connection = s->tr.connection_type(s->tr.user);
    /* A guest that already accepted CONFIG may be waiting on a START
     * retransmission while the host loads. */
    uint32_t connect_timeout = s->selection && s->session_id ? 15000 : 5000;
    if (s->previous_id || (!s->is_host && s->in_seq_valid)) connect_timeout = NP_LOAD_TIMEOUT_MS;
    if (s->state == NP_CONNECTING && now - s->last_recv_ms > connect_timeout) {
        Fail(s, NP_DISCONNECTED, NP_DISC_TIMEOUT);
        return;
    }
    if (s->state != NP_PLAYING || s->rb == NULL) return;
#ifdef MUGEN_ANDROID_DIAG
    FlushDelayedInputs(s, now);
#endif
    /* After the first input, Android may suspend either player indefinitely.
     * Keep sending unacknowledged inputs until the peer returns or quits. */
    if (!s->peer_ts_valid && now - s->last_recv_ms > NP_LOAD_TIMEOUT_MS) {
        Fail(s, NP_DISCONNECTED, NP_DISC_TIMEOUT);
        return;
    }
    if (s->resyncing) {
        uint32_t timeout = s->transferring ? NP_STATE_TIMEOUT_MS : NP_RECOVERY_TIMEOUT_MS;
        if (now - s->recovery_started >= timeout)
            EndDesync(s, s->recovery_base, s->recovery_frame,
                      s->transferring ? "host state timed out" : "replay agreement timed out");
        else {
            /* The other device may still need inputs to confirm the
             * proposed frame before it can enter recovery. */
            SendInputs(s, now);
            uint32_t interval = s->transferring && s->is_host && s->transfer_next ? NP_STATE_SEND_MS : NP_RESEND_MS;
            if (now - s->recovery_sent >= interval) SendRecovery(s, 0, now);
        }
        return;
    }
    if (s->recovery_wait_frame && now - s->recovery_started >= NP_RECOVERY_TIMEOUT_MS) {
        EndDesync(s, s->recovery_base, s->recovery_wait_frame, "host proposal not confirmed in time");
        return;
    }
    if (!s->recovery_wait_frame) Checkpoints(s, now);
    if (s->resyncing) return;
    if (s->state != NP_PLAYING) return;
    SendInputs(s, now);
    ExchangeStats(s, now);
    s->stats.rollbacks = s->rb->stats.rollbacks;
    s->stats.frames_replayed = s->rb->stats.frames_replayed;
    if (s->rb->stats.stalls != s->last_stalls) {
        s->last_stalls = s->rb->stats.stalls;
        if (s->stall_since_ms == 0) s->stall_since_ms = now ? now : 1;
        if (now - s->stall_since_ms > NP_STALL_WARN_MS) s->stalled = 1;
    } else {
        s->stall_since_ms = 0;
        s->stalled = 0;
    }
}

void Np_Close(NpSession *s)
{
    uint8_t b[16];
    if (s->group.count) { NpGroup_Close(s); return; }
    int i, n = Header(s, b, T_BYE);
    if (s->state != NP_IDLE) for (i = 0; i < 3; i++) Send(s, b, n);
    Fail(s, NP_DISCONNECTED, NP_DISC_LOCAL);
}
