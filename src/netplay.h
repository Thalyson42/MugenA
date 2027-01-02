#ifndef MUGEN_NETPLAY_H
#define MUGEN_NETPLAY_H

/*
 * Online session layer: handshake (versions, rules, content, seed), per-frame input exchange with
 * redundancy, desync checkpoints, ping and disconnect handling. It talks to the network only through
 * NpTransport (UDP for LAN here; EOS P2P implements the same interface), and drives a RbSession.
 *
 * Reliable messages (HELLO, CONFIG, READY, REJECT, START) are stop-and-wait with a resend timer.
 * Input packets are unreliable datagrams that repeat every input the peer has not acknowledged, so
 * a lost / duplicated / reordered packet never makes the game wait for the retransmission of an old one.
 */

#include <stddef.h>
#include <stdint.h>
#include "rollback.h"

#define NP_PROTO_VERSION 28
#define NP_RENDER_HEIGHT 720
#define NP_RENDER_SCALE 960

/* Width in the original 240-high coordinate space, rounded to an integer
 * on the wire. Map it back to the exact aspect ratio for the match target. */
enum { NP_VIEW_4_3 = 320, NP_VIEW_16_9 = 427, NP_VIEW_19_5_9 = 520, NP_VIEW_20_9 = 533 };

static inline int Np_RenderWidth(int logical_width)
{
    switch (logical_width) {
    case NP_VIEW_4_3: return 960;
    case NP_VIEW_16_9: return 1280;
    case NP_VIEW_19_5_9: return 1560;
    case NP_VIEW_20_9: return 1600;
    default: return 0;
    }
}

enum { NP_PENDING, NP_SINGLE, NP_SIMUL_2, NP_SIMUL_3, NP_SIMUL_4,
       NP_TURNS_2, NP_TURNS_3, NP_TURNS_4,
       NP_ARCADE_2, NP_ARCADE_3, NP_ARCADE_4, NP_SURVIVAL_2, NP_SURVIVAL_3, NP_SURVIVAL_4,
       NP_LAST_MODE = NP_SURVIVAL_4, NP_SIMUL = NP_SIMUL_4, NP_TURNS = NP_TURNS_4 };

static inline int Np_TeamSize(int mode)
{
    return mode < NP_SIMUL_2 ? 1 : 2 + (mode - NP_SIMUL_2) % 3;
}

/* Campaign picks alternate between the two devices and only fill allies. */
static inline int Np_PickCount(int mode, int side)
{
    int n = Np_TeamSize(mode);
    return mode >= NP_ARCADE_2 ? (n + 1 - side) / 2 : n;
}

static inline int Np_Turns(int mode)
{
    return mode >= NP_TURNS_2 && mode <= NP_TURNS_4;
}

static inline int Np_ArcadeCoop(int mode)
{
    return mode >= NP_ARCADE_2 && mode <= NP_ARCADE_4;
}

static inline int Np_VotesForStage(int mode)
{
    return mode < NP_ARCADE_2;
}

#define NP_NAME_LEN 32
#include "content_diag.h"

#define NP_MAX_PACKET 512
#define NP_STATE_CHUNK_WORDS ((NP_MAX_PACKET - 28) / 4)
/* Group packets carry a 24-byte header and 20 bytes of recovery fields, so their chunks are slightly smaller. */
#define NP_GROUP_CHUNK_WORDS ((NP_MAX_PACKET - 44) / 4)
#define NP_STATE_CHUNKS ((RB_RECOVERY_WORDS + NP_GROUP_CHUNK_WORDS - 1) / NP_GROUP_CHUNK_WORDS)
#define NP_STATE_BURST 12
#define NP_STATE_SEND_MS 16u
#define NP_STATE_TIMEOUT_MS 4000u
#define NP_MAX_REDUNDANCY 32            /* inputs repeated in each packet */
#define NP_REMATCH_MS 30000u
#define NP_RESEND_MS 100
#define NP_LOAD_TIMEOUT_MS 60000        /* allow the other device to finish loading */
#define NP_RECOVERY_TIMEOUT_MS 2000u    /* bound hash recovery only */
#define NP_VOTE_TIMEOUT_MS 3000u       /* silence during rematch voting */
#define NP_STALL_WARN_MS 500            /* waiting for the remote this long: show "waiting" */
#define NP_CHECKPOINT_EVERY 16          /* frames between state hash checkpoints */

typedef struct NpTransport {
    void *user;
    int (*send)(void *user, const void *data, int len);     /* >=0 ok, <0 error; may drop silently */
    int (*recv)(void *user, void *buf, int max);            /* >0 datagram, 0 none, <0 error */
    /* optional: 0 unknown, 1 direct, 2 relayed (EOS reports it); NULL for LAN */
    int (*connection_type)(void *user);
} NpTransport;

typedef struct NpTeamRules {
    uint8_t difficulty, lose_on_ko;
    uint16_t life_1vs2;
} NpTeamRules;

typedef struct NpMatchConfig {
    uint32_t proto_version;
    uint32_t engine_version;
    uint32_t rules_hash;        /* life, round time, round count, mugen version flags, ... */
    uint32_t seed;              /* initial RNG seed, chosen by the host */
    uint32_t hash_shared;       /* common cns/air/snd/fonts/system files that affect the simulation */
    uint32_t hash_stage;
    uint32_t hash_char[2];      /* files of each fighter (cns/cmd/air/def), palette excluded */
    uint16_t logical_width;     /* fixed combat width, identical on both devices */
    uint8_t delay;
    uint8_t max_prediction;
    uint8_t pal[2];
    uint8_t rounds, mode;
    uint8_t simul_camera;       /* host choice, shared by both simulations */
    NpTeamRules team;
    char char_name[2][NP_NAME_LEN];
    char stage[NP_NAME_LEN * 2];
} NpMatchConfig;

enum {
    NP_MM_PROTO = 1, NP_MM_ENGINE = 2, NP_MM_RULES = 4, NP_MM_SHARED = 8, NP_MM_STAGE = 16,
    NP_MM_CHAR0 = 32, NP_MM_CHAR1 = 64, NP_MM_WIDTH = 128, NP_MM_MISSING = 256, NP_MM_PAL = 512
};

typedef enum NpState {
    NP_IDLE = 0,
    NP_HOST_WAITING,        /* "Waiting for player" */
    NP_CONNECTING,          /* "Connecting" (handshake in progress) */
    NP_SELECT,
    NP_PLAYING,
    NP_MISMATCH,            /* content / version incompatible, see mismatch */
    NP_DISCONNECTED,        /* see disc_reason */
    NP_REMATCH,             /* waiting for votes after a completed match */
    NP_DESYNC               /* state hashes differ, see desync_frame */
} NpState;

typedef enum NpResultChoice {
    NP_RESULT_WAIT = 0, NP_RESULT_CONTINUE, NP_RESULT_CHARACTERS, NP_RESULT_LOBBY, NP_RESULT_MENU
} NpResultChoice;

typedef enum NpDiscReason {
    NP_DISC_NONE = 0, NP_DISC_TIMEOUT, NP_DISC_PEER_LEFT, NP_DISC_LOCAL
} NpDiscReason;

typedef struct NpStats {
    int rtt_ms;                 /* smoothed round trip, -1 unknown */
    int jitter_ms;              /* smoothed absolute change in successive RTT samples */
    int loss_pct;               /* recent inbound input datagrams, -1 unknown */
    int inbound_jitter_ms;      /* variation in delivery time of input packets */
    int peer_rtt_ms, outbound_jitter_ms, outbound_loss_pct; /* reported by the peer */
    uint32_t sent, received, duplicated_inputs, bad_packets;
    int connection;             /* 0 unknown, 1 direct, 2 relayed */
    uint32_t rollbacks, frames_replayed;    /* copied from the RbSession */
} NpStats;

/* Fills the local-side comparison: the guest computes hashes of the characters / stage the host named. */
typedef int (*NpProbeFn)(void *user, const NpMatchConfig *host, NpMatchConfig *local);

/* Naming the file behind a content mismatch (see content_diag.h). The guest enumerates the entities that may have
 * failed (shared files, stage, fighters) and sends each one's manifest; the host builds the same entity from its own
 * files, compares, and answers with its manifest. `name` is a display name of 40 bytes. */
typedef struct NpContentHooks {
    int (*enumerate)(void *user, uint32_t mismatch, int index, int *kind, uint32_t *key, CdManifest *out, char *name);
    int (*build)(void *user, int kind, uint32_t key, CdManifest *out, char *name);
    const char *(*fault)(void *user);   /* guest: the local file that could not be read, or NULL */
    void *user;
} NpContentHooks;

typedef struct NpPick {
    uint32_t fighter; /* local roster key, never a peer-supplied file path */
    uint8_t palette;  /* 0 browsing, 1..12 preview or locked */
    uint8_t locked;
    uint32_t vote;    /* normalized local stage key, zero until confirmed */
    uint8_t selected; /* completed picks before the current preview */
    uint32_t previous[3];
    uint8_t colors[3];
} NpPick;

#ifdef MUGEN_ANDROID_DIAG
#define NP_DIAG_QUEUE_CAP 32
typedef struct NpDiagPacket {
    uint8_t data[NP_MAX_PACKET];
    int len;
    uint32_t due;
} NpDiagPacket;
#endif

/* A multi-device host addresses each route separately. Guests only have
 * the original single transport to the host. Seat numbers come from the
 * transport (pinned endpoint or lobby member), never from a client claim. */
typedef struct NpRoutes {
    int (*send)(void *, int, const void *, int);
    int (*recv)(void *, int *, void *, int);
    void (*forget)(void *, int);
} NpRoutes;

typedef struct NpGroup {
    NpRoutes routes;
    int count, seat, host_waiting;
    unsigned members, ready, loaded, votes;
    uint32_t sent, sequence, seen[8], last[8], echo[8];
    int32_t ack[8], checkpoint[8];
    uint32_t hash[8];
    int ping[8];
    NpPick picks[8];
    /* Host: the hash of a guest that differs from the host's own starts one recovery at a time for that seat
     * (rec_seat, 0 = none). good[] is the last checkpoint frame verified equal for each guest (0 = none yet). */
    int32_t good[8];
    int rec_seat;
    uint32_t rec_sent;
} NpGroup;

static inline int Np_Seats(int mode)
{
    return Np_TeamSize(mode) * (mode >= NP_ARCADE_2 ? 1 : 2);
}

static inline int Np_LobbySeats(int mode)
{
    return mode >= NP_ARCADE_2 ? 4 : Np_Seats(mode);
}

/* Physical fighter order is independent from transport order. The first
 * pick of each device is always its own fighter, then its CPU/Turns picks. */
typedef struct NpLineup {
    int active;
    uint8_t size[2];             /* actual fighters per side, frozen at lobby launch */
    int8_t control[8], picker[8], ordinal[8];
} NpLineup;

typedef struct NpSession {
    NpLineup lineup;
    NpGroup group;
    int selection;
    NpPick picks[2];
    uint32_t pick_tx, pick_rx, pick_sent, lock_tx, pick_ack;
    NpTransport tr;
    int is_host;
    NpState state;
    NpDiscReason disc_reason;
    uint32_t mismatch;          /* NP_MM_* mask when state == NP_MISMATCH */
    NpContentHooks content;
    char content_detail[CD_TEXT];   /* "Kung Fu Man: kfm.cmd (cmd): conteudo diferente", empty until known */
    int content_local;              /* this device detected the mismatch and asks the host which file differs */
    int content_step, content_done, content_built;
    uint32_t content_sent, content_started;
    int content_kind;
    uint32_t content_key;
    char content_name[40];
    CdManifest content_mine;
    int resyncing;
    int transferring;
    int recovery_direct;        /* no local replay (history gone): the host state is taken as it is */
    unsigned host_recoveries;
    unsigned resync_attempts, resync_successes;
    int32_t recovery_base, recovery_frame, recovery_wait_frame;
    uint32_t recovery_base_hash, recovery_hash, recovery_started, recovery_sent;
    uint32_t transfer_hash;
    uint16_t transfer_words, transfer_chunks, transfer_next;
    uint8_t transfer_seen[NP_STATE_CHUNKS];
    const char *desync_reason;  /* local diagnostic, never sent over the network */
    int32_t desync_frame;       /* first checkpoint whose hash differed */
    int32_t desync_after;       /* last checkpoint that still matched: the divergence is in (desync_after, desync_frame] */
    NpMatchConfig cfg;          /* host: what it offers; guest: what it received */
    NpMatchConfig local;        /* what this device computed locally (for the comparison) */
    RbSession *rb;
    uint32_t session_id;
    /* reliable channel (one message in flight) */
    uint8_t out_type; uint8_t out_pending; uint8_t out_buf[NP_MAX_PACKET]; int out_len; uint16_t out_seq;
    uint32_t out_sent_ms;
    uint16_t in_seq_seen; uint8_t in_seq_valid;
    NpProbeFn probe; void *probe_user;
    /* timing */
    uint32_t last_recv_ms, stall_since_ms, start_ms; int clock_init; int stalled; uint32_t last_stalls;
    int lead_samples;
    int32_t measured_remote;
    unsigned pace_holds;
    int auto_delay;             /* host opts in before selection */
    int peer_rematch_delay;     /* guest advertised support in HELLO */
    uint32_t probe_sent, fight_sample_ms;
    int probe_pending, last_rtt;
    unsigned sample_count;
    uint16_t samples[16];
    uint32_t peer_ts, peer_ts_rx_ms; uint8_t peer_ts_valid;
    int32_t peer_cp_frame; uint32_t peer_cp_hash; int32_t last_cp_checked;
    int32_t my_cp_frame; uint32_t my_cp_hash;
    int32_t peer_ack;           /* next frame of ours the peer wants */
    uint32_t tx_sequence, rx_latest;
    uint64_t rx_mask;
    unsigned rx_span;
    uint32_t rx_stamp, rx_time, jitter_q8;
    uint32_t report_sent, report_received, report_seq;
    int report_valid;
    uint32_t vote_begin, vote_sent, previous_id;
    int accepted, peer_present, peer_accepted;
    int reselect;               /* restart in the picker */
    uint8_t result_votes[8], result_mismatch;
    unsigned result_depart, reselect_mask; /* dense seats leaving the room or changing fighters */
    uint32_t next_match_hash; /* campaign opponents, progress, stage and remaining life */
    uint8_t final_input[NP_MAX_PACKET];
    int final_len;
    NpStats stats;
#ifdef MUGEN_ANDROID_DIAG
    int diag_loss_pct, diag_latency_ms;
    unsigned diag_jitter_step;
    int diag_jitter;
    uint32_t diag_rng;
    unsigned diag_read, diag_count;
    NpDiagPacket diag_packets[NP_DIAG_QUEUE_CAP];
#endif
} NpSession;

static inline int Np_RosterSize(const NpSession *s, int team)
{
    return s->lineup.active ? s->lineup.size[team] : Np_TeamSize(s->cfg.mode);
}

static inline int Np_FighterSlot(const NpSession *s, int team, int k)
{
    return Np_VotesForStage(s->cfg.mode) ? 2*k + team : (team ? Np_RosterSize(s, 0) : 0) + k;
}

static inline int Np_LineupHasSlot(const NpSession *s, int slot)
{
    if (!s->lineup.active) return slot < Np_Seats(s->cfg.mode);
    if (!Np_VotesForStage(s->cfg.mode)) return slot < Np_RosterSize(s, 0);
    return slot / 2 < Np_RosterSize(s, slot & 1);
}

static inline int Np_PickerCount(const NpSession *s, int mode, int seat)
{
    if (!s->lineup.active) return Np_PickCount(mode, seat);
    int n = 0;
    for (int slot = 0; slot < 8; ++slot) n += s->lineup.picker[slot] == seat;
    return n;
}

/* Group CONFIG carries the assembled lists, by team in VS and alternating
 * allied picks in campaigns. Pair CONFIG retains the two device lists. */
static inline int Np_GroupRosterCount(const NpSession *s, int side)
{
    if (Np_VotesForStage(s->cfg.mode)) return Np_RosterSize(s, side);
    return (Np_RosterSize(s, 0) + 1 - side) / 2;
}

NpRoutes NpUdp_Routes(void);
void NpGroup_Host(NpSession *s, int count, NpRoutes routes);
int NpGroup_Welcome(NpSession *s, const uint8_t *b, int n, uint32_t now);
void NpGroup_Update(NpSession *s, uint32_t now);
void NpGroup_Close(NpSession *s);
int NpGroup_PickCount(const NpSession *s, int seat);
int NpGroup_Locked(const NpSession *s);
int NpGroup_Assemble(NpSession *s);
int NpGroup_Delivered(const NpSession *s);

void Np_Init(NpSession *s, const NpTransport *tr, int is_host);
/* host: offer cfg (seed, delay... already filled); waits for a guest. guest: starts the handshake with local. */
void Np_HostStart(NpSession *s, const NpMatchConfig *cfg, uint32_t session_id);
void Np_GuestInit(NpSession *s, const NpMatchConfig *local, NpProbeFn probe, void *probe_user, uint32_t now);
void Np_GuestStart(NpSession *s, const NpMatchConfig *local_defaults, NpProbeFn probe, void *probe_user, uint32_t now_ms);
/* Bind the loaded fight and start the wait for the peer’s first input. */
void Np_Attach(NpSession *s, RbSession *rb, uint32_t now_ms);
/* Pump the network: receive, resend, send this tick's inputs. Call once per frame (and while waiting in menus). */
uint32_t Np_StageWinner(const NpSession *s, uint32_t seed);
int Np_CanCommitSelection(const NpSession *s);
void Np_CommitSelection(NpSession *s, uint32_t now);
void Np_Update(NpSession *s, uint32_t now_ms);
int Np_ShouldPace(NpSession *s);
int Np_BeginRematch(NpSession *s, uint32_t now);
void Np_RecordResultVote(NpSession *s, int seat, int choice, uint32_t hash);
int Np_ResultDecision(NpSession *s, int seats);
unsigned Np_UsedPalettes(const NpSession *s, int seat, int ordinal, uint32_t fighter, int earlier_only);
int Np_SelectionColorsValid(const NpSession *s);
void Np_Close(NpSession *s);

uint32_t Np_CompareConfig(const NpMatchConfig *host, const NpMatchConfig *local);
void Np_ReasonText(uint32_t mismatch, char *out, size_t n);
void Np_SetContentHooks(NpSession *s, const NpContentHooks *hooks);
/* Request body for the next content question (0 when nothing is due), reply handling, and the host's answer. */
int NpContent_Request(NpSession *s, uint32_t now, uint8_t *out, int cap);
void NpContent_Reply(NpSession *s, const uint8_t *p, int n);
int NpContent_Answer(NpSession *s, const uint8_t *req, int n, uint8_t *out, int cap);
const char *Np_StateText(const NpSession *s);

/* serialisation, exposed for tests */
int Np_PackConfig(const NpMatchConfig *c, uint8_t *out);
int Np_UnpackConfig(NpMatchConfig *c, const uint8_t *in, int len);

/* UDP transport for LAN (net_udp.c). host: bind port, peer learned from the first datagram.
 * guest: peer = ip:port. Returns 0 on success. */
typedef struct NpUdp NpUdp;
int NpUdp_LocalIPv4(char address[16]);
int NpUdp_ParseIPv4(const char *address, uint8_t octets[4]);
int NpUdp_Host(NpUdp **out, uint16_t port, NpTransport *tr);
int NpUdp_Join(NpUdp **out, const char *ip, uint16_t port, NpTransport *tr);
uint16_t NpUdp_LocalPort(const NpUdp *u);
void NpUdp_Close(NpUdp *u);

#endif
