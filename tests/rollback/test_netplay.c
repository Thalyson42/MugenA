/* Host tests of the netplay layer: handshake, compatibility messages, loss / duplication / reordering,
 * disconnects, desync detection and a real UDP loopback match. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "netplay.h"
#include "simul_camera.h"
#include "rollback_audio.h"
#include "toysim.h"

#define FRAMES 2000
#define TICK_MS 16
static uint32_t ref_hash[FRAMES + 8];
static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int hash_sparse_mode = 1;
static uint32_t now_ms;
static uint32_t rnd_state = 99;
static uint32_t Rnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u; return rnd_state >> 8; }

/* ---------------------------------------------------------------- lossy in-memory channel */
typedef struct { uint32_t at; int len; uint8_t d[NP_MAX_PACKET]; int used; } Pkt;
typedef struct { Pkt q[512]; } Line;
typedef struct { Line line[2]; int me; int drop_recovery, drop_state; int loss_pct, dup_pct, base_ms, jitter_ms, blackhole; uint32_t sent, dropped; } Chan;
typedef struct { Chan *c; int me; } End;

static void Put(Line *l, uint32_t at, const void *d, int len)
{
    int i;
    for (i = 0; i < 512; i++) if (!l->q[i].used) { l->q[i].used = 1; l->q[i].at = at; l->q[i].len = len; memcpy(l->q[i].d, d, (size_t)len); return; }
}
static int ChSend(void *u, const void *d, int len)
{
    End *e = (End *)u; Chan *c = e->c;
    c->sent++;
    /* Protocol packet type 16 carries a host state chunk. */
    if (len > 28 && ((const uint8_t *)d)[3] == 16 && c->drop_state) {
        c->drop_state--;
        return 0;
    }
    if (len == 24 && c->drop_recovery) {
        c->drop_recovery--;
        return 0;
    }
    if (c->blackhole || (int)(Rnd() % 100) < c->loss_pct) { c->dropped++; return 0; }
    Put(&c->line[1 - e->me], now_ms + (uint32_t)c->base_ms + (c->jitter_ms ? Rnd() % (uint32_t)(c->jitter_ms + 1) : 0), d, len);
    if ((int)(Rnd() % 100) < c->dup_pct) Put(&c->line[1 - e->me], now_ms + (uint32_t)c->base_ms + (c->jitter_ms ? Rnd() % (uint32_t)(c->jitter_ms + 1) : 0), d, len);
    return 0;
}
static int ChRecv(void *u, void *buf, int max)
{
    End *e = (End *)u; Line *l = &e->c->line[e->me];
    int i, best = -1;
    for (i = 0; i < 512; i++) if (l->q[i].used && l->q[i].at <= now_ms && (best < 0 || l->q[i].at < l->q[best].at)) best = i;
    if (best < 0) return 0;
    if (l->q[best].len > max) { l->q[best].used = 0; return 0; }
    memcpy(buf, l->q[best].d, (size_t)l->q[best].len);
    l->q[best].used = 0;
    return l->q[best].len;
}

/* ---------------------------------------------------------------- a peer = session + toy fight */
typedef struct {
    NpSession np; RbSession rb; Toy toy; RbCallbacks cb; End end; NpTransport tr;
    int rb_ready, player; int32_t checked; int32_t first_div;
    NpMatchConfig local; int probe_ok;
    CdManifest world[4]; char fault[CD_TEXT]; int asked;   /* shared, stage, fighter of side 0, fighter of side 1 */
} Peer;

static NpMatchConfig BaseCfg(void)
{
    NpMatchConfig c;
    memset(&c, 0, sizeof(c));
    c.engine_version = 7; c.rules_hash = 0xAAAA; c.seed = 12345; c.hash_shared = 0x1111; c.hash_stage = 0x2222;
    c.hash_char[0] = 0x3333; c.hash_char[1] = 0x4444; c.logical_width = NP_VIEW_19_5_9; c.delay = 1; c.max_prediction = 8; c.rounds = 3;
    strcpy(c.char_name[0], "kfm"); strcpy(c.char_name[1], "kfm720"); strcpy(c.stage, "stages/kfm.def");
    return c;
}

static int Probe(void *u, const NpMatchConfig *host, NpMatchConfig *local)
{
    Peer *p = (Peer *)u;
    *local = p->local;
    if (p->np.selection) local->logical_width = host->logical_width;
    return p->probe_ok;
}

static void Setup(Peer *h, Peer *g, Chan *ch, const NpMatchConfig *host_cfg, const NpMatchConfig *guest_local)
{
    Peer *ps[2] = { h, g };
    int i;
    memset(ch, 0, sizeof(*ch));
    for (i = 0; i < 2; i++) {
        memset(ps[i], 0, sizeof(Peer));
        ps[i]->end.c = ch; ps[i]->end.me = i; ps[i]->player = i;
        ps[i]->tr.user = &ps[i]->end; ps[i]->tr.send = ChSend; ps[i]->tr.recv = ChRecv;
        ps[i]->first_div = -1; ps[i]->checked = -1;
        Np_Init(&ps[i]->np, &ps[i]->tr, i == 0);
    }
    g->local = *guest_local;
    g->probe_ok = 1;
    Np_HostStart(&h->np, host_cfg, 0xC0FFEE);
    Np_GuestStart(&g->np, guest_local, Probe, g, now_ms);
}

static void Release(Peer *p) { if (p->rb_ready) Rb_Free(&p->rb); }

/* One tick of a peer, as the engine adapter would do it. */
static void PeerTick(Peer *p)
{
    if (p->np.state == NP_PLAYING && !p->rb_ready) {
        Toy_Init(&p->toy);
        p->toy.st.rng_lo = p->np.cfg.seed;
        p->cb = Toy_Callbacks(&p->toy);
        if (Rb_Init(&p->rb, &p->cb, p->player, p->np.cfg.max_prediction, p->np.cfg.delay) != RB_OK) exit(2);
        p->rb.hash_sparse = hash_sparse_mode;
        p->rb.delta_snapshots = 1;
        Np_Attach(&p->np, &p->rb, now_ms);
        p->rb_ready = 1;
    }
    if (p->rb_ready && p->np.state == NP_PLAYING && Rb_NeedsLocal(&p->rb)) {
        Rb_AddLocal(&p->rb, Toy_Script(p->player, p->rb.next_local));
    }
    Np_Update(&p->np, now_ms);
    if (p->rb_ready && p->np.state == NP_PLAYING && !p->np.resyncing && p->np.peer_ts_valid) {
        int32_t f;
        if (!p->np.stats.connection || !Np_ShouldPace(&p->np)) Rb_Advance(&p->rb);
        for (f = p->checked + 1; f <= Rb_ConfirmedFrame(&p->rb); f++) {
            uint32_t h;
            if (f < FRAMES && Rb_FrameHash(&p->rb, f, &h) && h != ref_hash[f] && p->first_div < 0) p->first_div = f;
            p->checked = f;
        }
    }
}

static void Reference(int delay, uint32_t seed)
{
    Toy t; int32_t f;
    Toy_Init(&t);
    t.st.rng_lo = seed;
    for (f = 0; f < FRAMES + 8; f++) {
        RbInput in[2] = { f < delay ? 0 : Toy_Script(0, f), f < delay ? 0 : Toy_Script(1, f) };
        Toy_Step(&t, in, 0);
        ref_hash[f] = Toy_Hash(&t.st);
    }
}

static void Run(Peer *h, Peer *g, int ticks)
{
    int i;
    for (i = 0; i < ticks; i++) { now_ms += TICK_MS; PeerTick(h); PeerTick(g); }
}

#ifdef MUGEN_ANDROID_DIAG
static void TestDiagnosticNetwork(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 60);

    int rtt = h.np.stats.rtt_ms;
    g.np.diag_latency_ms = 150;
    Run(&h, &g, 450);
    CHECK(h.np.stats.rtt_ms >= rtt + 150, "diagnostic delay missing");
    CHECK(g.np.diag_count > 0, "diagnostic queue never filled");

    g.np.diag_latency_ms = 0;
    g.np.diag_loss_pct = 20;
    Run(&h, &g, 300);
    CHECK(!g.np.diag_count, "disabling delay did not flush the queue");
    CHECK(h.np.stats.loss_pct > 0 && !g.np.stats.loss_pct, "diagnostic loss should be one-way");

    CHECK(g.np.stats.outbound_loss_pct > 0 && h.np.stats.outbound_loss_pct == 0,
          "remote loss not reported in the correct direction");
    CHECK(g.np.stats.peer_rtt_ms >= 0 && h.np.stats.peer_rtt_ms >= 0, "peer ping missing");
    g.np.diag_loss_pct = 0;
    h.np.diag_jitter = 1;
    Run(&h, &g, 240);
    CHECK(g.np.stats.inbound_jitter_ms > 0 && h.np.stats.outbound_jitter_ms > 0,
          "jitter not reported in both views");
    CHECK(h.np.stats.inbound_jitter_ms == 0 && g.np.stats.outbound_jitter_ms == 0,
          "jitter appeared on clean direction");
    h.np.diag_loss_pct = 20;
    Run(&h, &g, 200);
    CHECK(g.np.stats.inbound_jitter_ms > 0 && g.np.stats.loss_pct > 0 &&
          h.np.stats.outbound_jitter_ms > 0 && h.np.stats.outbound_loss_pct > 0,
          "simultaneous jitter and loss not detected");
    h.np.diag_loss_pct = 0;
    h.np.diag_jitter = 0;
    int32_t confirmed = h.rb.confirmed;
    Run(&h, &g, 120);
    /* The RTT is smoothed and can differ by up to one simulated tick. */
    CHECK(!h.np.stats.loss_pct && h.np.stats.rtt_ms <= rtt + TICK_MS,
          "diagnostic effects did not clear (loss %d, RTT %d, baseline %d)",
          h.np.stats.loss_pct, h.np.stats.rtt_ms, rtt);
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING && h.rb.confirmed >= confirmed + 100,
          "match did not advance after disabling diagnostics");
    CHECK(!g.np.stats.inbound_jitter_ms && !h.np.stats.outbound_jitter_ms,
          "jitter did not settle after disabling simulation");
    CHECK(h.first_div < 0 && g.first_div < 0, "network diagnostics diverged");
    ch.blackhole = 1;
    Run(&h, &g, 110);
    CHECK(h.np.stats.peer_rtt_ms == -1 && h.np.stats.outbound_loss_pct == -1 &&
          g.np.stats.outbound_jitter_ms == -1, "stale peer metrics");
    ch.blackhole = 0;
    Run(&h, &g, 100);
    CHECK(h.np.stats.peer_rtt_ms >= 0 && g.np.stats.outbound_loss_pct == 0,
          "reports did not resume");
    Release(&h); Release(&g);
}
#endif

static void TestMatch(const char *name, int loss, int dup, int base, int jitter)
{
    Peer h, g; Chan ch; NpMatchConfig c = BaseCfg(); char buf[200];
    printf("%s (loss %d%%, dup %d%%, latency %d+%dms)\n", name, loss, dup, base, jitter);
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    h.np.tx_sequence = UINT32_MAX - 40; /* wrap during the match */
    CHECK(g.np.stats.loss_pct == -1, "premature loss estimate");
    ch.loss_pct = loss; ch.dup_pct = dup; ch.base_ms = base; ch.jitter_ms = jitter;
    Run(&h, &g, 1800);
    printf("  states: host '%s' guest '%s'; confirmed %d/%d; rtt %d/%d ms; rollbacks %u/%u; dup inputs %u/%u; sent %u dropped %u\n",
           Np_StateText(&h.np), Np_StateText(&g.np), h.rb.confirmed, g.rb.confirmed, h.np.stats.rtt_ms, g.np.stats.rtt_ms,
           h.rb.stats.rollbacks, g.rb.stats.rollbacks, h.np.stats.duplicated_inputs, g.np.stats.duplicated_inputs, ch.sent, ch.dropped);
    printf("  recent loss %d/%d percent\n", h.np.stats.loss_pct, g.np.stats.loss_pct);
    CHECK(h.np.last_cp_checked >= 1600 && g.np.last_cp_checked >= 1600, "missing checkpoints");
    CHECK(h.np.stats.loss_pct >= 0 && g.np.stats.loss_pct >= 0, "missing loss estimate");
    if (!loss) CHECK(!h.np.stats.loss_pct && !g.np.stats.loss_pct, "false loss");
    if (loss >= 15) CHECK(h.np.stats.loss_pct + g.np.stats.loss_pct > 0, "loss not detected");
    (void)buf;
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "not both playing");
    CHECK(h.first_div == -1 && g.first_div == -1, "first divergent frame host %d guest %d", h.first_div, g.first_div);
    CHECK(h.rb.confirmed >= 1700 && g.rb.confirmed >= 1700, "match did not progress");
    CHECK(h.np.cfg.seed == g.np.cfg.seed, "seeds differ");
    Release(&h); Release(&g);
}

static void TestMismatch(const char *name, void (*mut)(NpMatchConfig *), uint32_t expect, int probe_ok, int host_engine_differs)
{
    Peer h, g; Chan ch; NpMatchConfig c = BaseCfg(), l = BaseCfg(); char buf[200];
    mut(&l);
    if (host_engine_differs) l.engine_version = 8;
    now_ms = 5000;
    Setup(&h, &g, &ch, &c, &l);
    g.probe_ok = probe_ok;
    ch.loss_pct = 20; ch.base_ms = 10;
    Run(&h, &g, 200);
    Np_ReasonText(g.np.mismatch, buf, sizeof(buf));
    printf("%s -> host '%s', guest '%s' (%s)\n", name, Np_StateText(&h.np), Np_StateText(&g.np), buf);
    CHECK(g.np.state == NP_MISMATCH, "guest state %d", g.np.state);
    CHECK((g.np.mismatch & expect) == expect, "mask %x expected %x", g.np.mismatch, expect);
    if (!host_engine_differs) CHECK(h.np.state == NP_MISMATCH && h.np.mismatch == g.np.mismatch, "host did not learn the reason");
    Release(&h); Release(&g);
}

/* ---- content mismatch naming: each peer owns a small "file system" (one manifest per entity) ---- */
static const int world_kind[4] = { CD_ENTITY_SHARED, CD_ENTITY_STAGE, CD_ENTITY_CHAR, CD_ENTITY_CHAR };
static const uint32_t world_bit[4] = { NP_MM_SHARED, NP_MM_STAGE, NP_MM_CHAR0, NP_MM_CHAR1 };
static const char *const world_name[4] = { "shared", "stage kfm", "kfm", "kfm720" };

static int WorldEnumerate(void *user, uint32_t mask, int index, int *kind, uint32_t *key, CdManifest *out, char *name)
{
    Peer *p = user;
    for (int i = 0, n = 0; i < 4; ++i) {
        if (!(mask & world_bit[i]) && !(mask & NP_MM_MISSING)) continue;
        if (n++ != index) continue;
        *kind = world_kind[i]; *key = 100 + i; *out = p->world[i];
        snprintf(name, 40, "%s", world_name[i]);
        p->asked++;
        return 1;
    }
    return 0;
}

static int WorldBuild(void *user, int kind, uint32_t key, CdManifest *out, char *name)
{
    Peer *p = user;
    int i = (int)key - 100;
    if (i < 0 || i > 3 || world_kind[i] != kind) return 0;
    *out = p->world[i];
    snprintf(name, 40, "%s", world_name[i]);
    return 1;
}

static const char *WorldFault(void *user) { return ((Peer *)user)->fault; }

static void FillWorld(Peer *p)
{
    static const char *const files[4][3] = {
        {"data/common1.cns", "fightfx.air", ""}, {"stages/kfm.def", "stages/kfm.sff", ""},
        {"chars/kfm/kfm.def", "chars/kfm/kfm.cmd", "chars/kfm/kfm.cns"},
        {"chars/kfm720/kfm720.def", "chars/kfm720/kfm720.cmd", "chars/kfm720/kfm720.cns"} };
    static const char *const labels[4][3] = {{"common1", "fightfx.air", ""}, {"def", "spr", ""}, {"def", "cmd", "cns"}, {"def", "cmd", "cns"}};
    for (int i = 0; i < 4; ++i) {
        Cd_Clear(&p->world[i]);
        for (int k = 0; k < 3; ++k)
            if (files[i][k][0]) Cd_Add(&p->world[i], labels[i][k], files[i][k], 0x1000u * (unsigned)(i + 1) + (unsigned)k, 1, 1);
    }
}

static void SetWorld(Peer *h, Peer *g)
{
    Peer *ps[2] = { h, g };
    for (int i = 0; i < 2; ++i) {
        FillWorld(ps[i]);
        NpContentHooks hooks = { WorldEnumerate, WorldBuild, WorldFault, ps[i] };
        Np_SetContentHooks(&ps[i]->np, &hooks);
    }
}

static void TestContentNaming(const char *name, int entity, int file, int missing_on_guest, int loss, const char *expect)
{
    Peer h, g; Chan ch; NpMatchConfig c = BaseCfg(), l = BaseCfg();
    now_ms = 5000;
    if (!missing_on_guest) {
        if (entity == 0) l.hash_shared ^= 1;
        else if (entity == 1) l.hash_stage ^= 1;
        else l.hash_char[entity - 2] ^= 1;
    }
    Setup(&h, &g, &ch, &c, &l);
    SetWorld(&h, &g);
    if (missing_on_guest) {
        g.world[entity].e[file].present = 0; g.world[entity].e[file].hash = 0;
        snprintf(g.fault, sizeof(g.fault), "%s: falta %s", world_name[entity], g.world[entity].e[file].file);
        g.probe_ok = 0;
    } else {
        g.world[entity].e[file].hash ^= 0x55;
    }
    ch.loss_pct = loss; ch.base_ms = 15;
    Run(&h, &g, 500);
    printf("%s -> host '%s' / guest '%s'\n", name, h.np.content_detail, g.np.content_detail);
    CHECK(g.np.state == NP_MISMATCH && h.np.state == NP_MISMATCH, "both sides must report the mismatch");
    CHECK(strstr(h.np.content_detail, expect) != NULL, "host detail '%s' lacks '%s'", h.np.content_detail, expect);
    CHECK(strstr(g.np.content_detail, expect) != NULL, "guest detail '%s' lacks '%s'", g.np.content_detail, expect);
    Release(&h); Release(&g);
}
static void MutNone(NpMatchConfig *c) { (void)c; }
static void MutChar1(NpMatchConfig *c) { c->hash_char[1] ^= 1; }
static void MutStage(NpMatchConfig *c) { c->hash_stage ^= 1; }
static void MutRules(NpMatchConfig *c) { c->rules_hash ^= 1; }
static void MutWidth(NpMatchConfig *c) { c->logical_width = NP_VIEW_16_9; }
static void MutShared(NpMatchConfig *c) { c->hash_shared ^= 1; }

static void TestDisconnect(void)
{
    Peer h, g; Chan ch; NpMatchConfig c = BaseCfg(); int i;
    printf("disconnects\n");
    Reference(c.delay, c.seed);
    now_ms = 1000; Setup(&h, &g, &ch, &c, &c); ch.base_ms = 10;
    Run(&h, &g, 100);
    /* Only the host polls while Android suspends the guest. */
    ch.blackhole = 1;
    for (i = 0; i < 4500; i++) {
        now_ms += TICK_MS;
        PeerTick(&h);
    }
    CHECK(h.np.state == NP_PLAYING && h.np.stalled, "host abandoned suspended guest");
    CHECK(h.rb.frame - h.rb.next_remote == h.rb.max_prediction, "prediction overran history");
    ch.blackhole = 0;
    Run(&h, &g, 180);
    CHECK(!h.np.stalled && !g.np.stalled && h.rb.confirmed > 240 && g.rb.confirmed > 240,
          "match did not resume after 72 seconds");
    CHECK(h.first_div == -1 && g.first_div == -1, "resume diverged");

    /* Both sides can keep polling through a complete network outage. */
    ch.blackhole = 1;
    Run(&h, &g, 700);
    CHECK(h.np.stalled && g.np.stalled, "missing waiting state");
    ch.blackhole = 0;
    Run(&h, &g, 180);
    CHECK(h.rb.confirmed > 400 && g.rb.confirmed > 400 && h.first_div < 0 && g.first_div < 0,
          "network restoration failed");
    ch.blackhole = 1;
    Run(&h, &g, 80);
    ch.blackhole = 0;
    Np_Close(&g.np);
    Run(&h, &g, 10);
    printf("  guest quits: host -> '%s'\n", Np_StateText(&h.np));
    CHECK(h.np.state == NP_DISCONNECTED && h.np.disc_reason == NP_DISC_PEER_LEFT, "peer left not noticed");
    Release(&h); Release(&g);
}

static void TestSlowLoad(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    for (int i = 0; i < 20; ++i) {
        now_ms += TICK_MS;
        Np_Update(&h.np, now_ms);
        Np_Update(&g.np, now_ms);
    }
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "handshake before loading");

    /* The guest spends eight seconds loading assets and cannot poll. */
    for (int i = 0; i < 500; ++i) {
        now_ms += TICK_MS;
        PeerTick(&h);
    }
    CHECK(h.rb_ready && h.rb.frame == 0 && h.np.state == NP_PLAYING,
          "host left the session or simulated before the guest loaded");
    Run(&h, &g, 120);
    CHECK(h.rb.confirmed >= 100 && g.rb.confirmed >= 100, "match did not start after loading");
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "load delay ended the match");
    CHECK(h.first_div == -1 && g.first_div == -1, "slow load caused desync");
    Release(&h); Release(&g);
}

static void TestHighLatency(void)
{
    Peer h, g; Chan ch; NpMatchConfig c = BaseCfg(); int i, saw_stall = 0;
    printf("latency above the rollback history (700 ms): wait, do not diverge\n");
    Reference(c.delay, c.seed);
    now_ms = 1000; Setup(&h, &g, &ch, &c, &c); ch.base_ms = 700;
    for (i = 0; i < 700; i++) { Run(&h, &g, 1); if (h.np.stalled) saw_stall = 1; }
    printf("  stall shown: %d, frames confirmed %d, stalls %u\n", saw_stall, h.rb.confirmed, h.rb.stats.stalls);
    CHECK(saw_stall, "stall was not reported");
    CHECK(h.first_div == -1 && g.first_div == -1, "divergence under stall");
    Release(&h); Release(&g);
}

static void DivergentStep(void *user, const RbInput in[2], int replay)
{
    Toy *toy = user;
    Toy_Step(toy, in, replay);
    if (toy->st.frame == 101) toy->st.f[0].life++;
}

static void TestDesync(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    Reference(c.delay, c.seed);
    for (int persistent = 0; persistent <= 1; ++persistent) {
        now_ms = 1000;
        Setup(&h, &g, &ch, &c, &c);
        Run(&h, &g, 70);
        if (persistent) g.rb.cb.step = DivergentStep;
        while (g.rb.frame < 100 && now_ms < 4000) Run(&h, &g, 1);
        CHECK(g.rb.frame == 100, "missed injection frame");
        if (!persistent) {
            g.toy.st.f[0].life++;
            ch.drop_recovery = 2;
            ch.dup_pct = 20;
        }
        Run(&h, &g, 245);
        if (persistent) {
            CHECK(h.np.state == NP_DESYNC && g.np.state == NP_DESYNC, "persistent divergence accepted");
            CHECK(h.np.desync_frame == 112 && h.np.desync_after == 96, "wrong desync window");
        } else {
            CHECK(!ch.drop_recovery, "recovery loss not exercised");
            CHECK(!Rb_Recover(&h.rb, 96, 112), "expired checkpoint accepted");
            CHECK(h.np.resync_successes == 1 && g.np.resync_successes == 1, "missing recovery");
            CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "recovery ended match");
            CHECK(h.np.last_cp_checked >= 320 && g.np.last_cp_checked >= 320, "checkpoints stopped at %d/%d", h.np.last_cp_checked, g.np.last_cp_checked);
            for (int f = 100; f <= 320; ++f) {
                uint32_t hh, gh;
                if (!RB_IS_CHECKPOINT_FRAME(f)) continue;
                CHECK(Rb_FrameHash(&h.rb, f, &hh) && Rb_FrameHash(&g.rb, f, &gh) &&
                      hh == ref_hash[f] && gh == hh, "recovered state differs at %d", f);
            }
        }
        Release(&h);
        Release(&g);
    }
}

static int test_state_words = 243;

static int ExportLife(void *user, uint32_t *words, int capacity)
{
    if (capacity < test_state_words) return 0;
    words[0] = ((Toy *)user)->st.f[0].life;
    for (int i = 1; i < test_state_words; ++i) words[i] = (uint32_t)i ^ words[0];
    return test_state_words;
}

static int ImportLife(void *user, const uint32_t *words, int count)
{
    if (count != test_state_words) return 0;
    for (int i = 1; i < count; ++i) if (words[i] != ((uint32_t)i ^ words[0])) return 0;
    ((Toy *)user)->st.f[0].life = (int32_t)words[0];
    return 1;
}

static int ImportWrongLife(void *user, const uint32_t *words, int count)
{
    if (!ImportLife(user, words, count)) return 0;
    ((Toy *)user)->st.f[0].life++;
    return 1;
}

static void TestHostState(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    for (int side = 0; side < 3; side++) {
        test_state_words = side == 1 ? 20000 : 243;
        now_ms = 1000;
        Setup(&h, &g, &ch, &c, &c);
        ch.base_ms = 32;
        Run(&h, &g, 70);
        h.rb.export_state = ExportLife;
        g.rb.import_state = side == 2 ? ImportWrongLife : ImportLife;
        (side ? &h : &g)->rb.cb.step = DivergentStep;
        ch.drop_state = 2;
        ch.loss_pct = side == 1 ? 10 : 0;
        ch.dup_pct = 15;
        ch.jitter_ms = 20;
        Run(&h, &g, 320);
        CHECK(!ch.drop_state, "host state retries missing");
        if (side == 2) {
            CHECK(h.np.state == NP_DESYNC && g.np.state == NP_DESYNC, "incorrect correction accepted");
            CHECK(!h.np.resync_successes && !g.np.resync_successes, "false resync success");
            Release(&h); Release(&g);
            continue;
        }
        CHECK(h.np.host_recoveries == 1 && g.np.host_recoveries == 1, "host recovery count");
        CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING &&
              h.np.last_cp_checked >= 300 && g.np.last_cp_checked >= 300, "no progress after transfer");
        uint32_t a, b;
        CHECK(Rb_FrameHash(&h.rb, 304, &a) && Rb_FrameHash(&g.rb, 304, &b) && a == b, "state diverged");
        Release(&h); Release(&g);
    }
}

/* A Turns fighter change drops the snapshots before it: the divergence that started earlier cannot be replayed,
 * so the host state at the checkpoint is installed directly. */
static void TestHostStateWithoutHistory(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    ch.base_ms = 32;
    Run(&h, &g, 70);
    h.rb.export_state = ExportLife;
    g.rb.import_state = ImportLife;
    g.rb.cb.step = DivergentStep;
    while (g.rb.frame < 105 && now_ms < 6000) Run(&h, &g, 1);
    CHECK(g.rb.frame >= 105, "missed the change frame");
    h.rb.history_start = h.rb.frame;
    g.rb.history_start = g.rb.frame;
    CHECK(!Rb_Recover(&h.rb, 96, 112), "the replay across the change must be unavailable");
    ch.drop_state = 1;
    Run(&h, &g, 320);
    CHECK(!ch.drop_state, "host state retries missing");
    CHECK(h.np.resync_successes >= 1 && g.np.resync_successes >= 1, "no recovery across the change");
    CHECK(h.np.host_recoveries == 1 && g.np.host_recoveries == 1, "host recovery count");
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING && h.np.last_cp_checked >= 300, "no progress");
    uint32_t a, b;
    CHECK(Rb_FrameHash(&h.rb, 304, &a) && Rb_FrameHash(&g.rb, 304, &b) && a == b, "state diverged");
    Release(&h); Release(&g);
}

static void TestRecoveryLimits(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.delay = 3;
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 100);
    g.toy.st.clock++;
    ch.drop_recovery = 1000;
    Run(&h, &g, 260);
    CHECK(h.np.state == NP_DESYNC && g.np.state == NP_DESYNC, "lost recovery packets %d %d recoveries %u %u",h.np.state,g.np.state,h.np.resync_attempts,g.np.resync_attempts);
    Release(&h);
    Release(&g);

    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 100);
    for (int i = 0; i < 3; ++i) {
        g.toy.st.clock++;
        Run(&h, &g, 50);
    }
    CHECK(h.np.resync_successes == 3 && g.np.resync_successes == 3, "missing third recovery");
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "recovered match ended");
    Release(&h);
    Release(&g);
}

static void TestCrossedRecovery(int guest_behind)
{
    Peer host, guest;
    Chan ch;
    NpMatchConfig cfg = BaseCfg();
    cfg.delay = 3;
    Reference(cfg.delay, cfg.seed);
    now_ms = 1000;
    Setup(&host, &guest, &ch, &cfg, &cfg);
    Run(&host, &guest, 90);
    Peer *peers[] = { &host, &guest };
    int guest_frame = guest_behind ? 124 : 128;
    for (int i = 0; i < 2; ++i) {
        RbSession *rb = &peers[i]->rb;
        int goal = i ? guest_frame : 128;
        while (rb->frame <= goal) {
            Rb_AddPeer(rb, 1-i, rb->frame, Toy_Script(1-i, rb->frame));
            if (Rb_NeedsLocal(rb)) Rb_AddLocal(rb, Toy_Script(i, rb->next_local));
            if (Rb_Advance(rb) != RB_OK) break;
        }
    }
    CHECK(host.rb.confirmed == 128 && guest.rb.confirmed == guest_frame, "missed recovery setup");
    if (host.rb.confirmed == 128 && guest.rb.confirmed == guest_frame) {
        /* Two mismatching reports arrive at different checkpoints before
         * either device receives the other's recovery proposal. */
        memset(ch.line, 0, sizeof(ch.line));
        ch.base_ms = 32;
        host.np.last_cp_checked = 112;
        guest.np.last_cp_checked = 96;
        host.np.peer_cp_frame = 128;
        guest.np.peer_cp_frame = 112;
        host.np.peer_cp_hash = ref_hash[128] ^ 1;
        guest.np.peer_cp_hash = ref_hash[112] ^ 1;
        Np_Update(&host.np, now_ms);
        Np_Update(&guest.np, now_ms);
        CHECK(host.np.resyncing && guest.np.resyncing, "expected simultaneous recovery proposals");
        ch.loss_pct = 15;
        ch.jitter_ms = 25;
        Run(&host, &guest, 180);
        CHECK(host.np.state == NP_PLAYING && guest.np.state == NP_PLAYING,
              "crossed recovery abandoned match (%d/%d)", host.np.state, guest.np.state);
        CHECK(host.np.resync_successes == 1 && guest.np.resync_successes == 1 &&
              host.np.last_cp_checked >= 256 && guest.np.last_cp_checked >= 256,
              "crossed recovery did not converge");
    }
    Release(&host);
    Release(&guest);
}

static void FinishFight(Peer *p)
{
    Release(p);
    p->rb_ready = 0;
    p->np.rb = NULL;
    p->checked = -1;
    CHECK(Np_BeginRematch(&p->np, now_ms), "rematch not available");
}

static int EndAt180(void *user)
{
    return ((Toy *)user)->st.frame >= 180;
}

/* One direction loses the last inputs. The peer already in the lobby
 * can only resend its final input packet, never inputs for later frames. */
static void TestUnevenFinish(int hostFirst)
{
    Peer h, g;
    Peer *first = hostFirst ? &h : &g, *late = hostFirst ? &g : &h;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.delay = 2;
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 130);
    h.rb.finished = g.rb.finished = EndAt180;
    for (int i = 0; i < 100 && first->rb.frame < 180; ++i) {
        now_ms += TICK_MS;
        PeerTick(late);
        ch.blackhole = first->rb.frame >= 175;
        PeerTick(first);
        ch.blackhole = 0;
    }
    CHECK(first->rb.confirmed == 179 && late->rb.confirmed < 179, "uneven finish setup");
    FinishFight(first);
    ch.blackhole = 1;
    Run(&h, &g, 15);
    CHECK(late->rb.frame == 180 && late->rb.confirmed < 179, "predicted past match end");
    ch.blackhole = 0;
    Run(&h, &g, 25);
    CHECK(late->rb.frame == 180 && late->rb.confirmed == 179 && late->first_div < 0,
          "final retransmission did not confirm ending");
    FinishFight(late);
    Run(&h, &g, 15);
    CHECK(h.np.peer_present && g.np.peer_present, "both peers must reach rematch");
}

static void TestRematch(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 150);
    for (int n = 0; n < 3; n++) {
        uint32_t id = h.np.session_id;
        FinishFight(&h);
        FinishFight(&g);
        Peer *first = n % 2 ? &h : &g, *second = n % 2 ? &g : &h;
        first->np.accepted = 1;
        ch.loss_pct = 20;
        ch.dup_pct = 25;
        ch.jitter_ms = 30;
        Run(&h, &g, 120);
        CHECK(second->np.peer_accepted && h.np.state == NP_REMATCH && g.np.state == NP_REMATCH,
              "one vote must wait");
        second->np.accepted = 1;
        c.seed = c.seed * 1664525u + 1013904223u;
        Reference(c.delay, c.seed);
        Run(&h, &g, 250);
        CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "restart failed");
        CHECK(h.np.session_id != id && h.np.session_id == g.np.session_id, "stale session");
        CHECK(h.np.cfg.seed == c.seed && g.np.cfg.seed == c.seed, "wrong seed");
        CHECK(h.np.last_cp_checked > 100 && g.np.last_cp_checked > 100, "no new checkpoints");
        CHECK(h.first_div < 0 && g.first_div < 0, "rematch diverged");
    }
    FinishFight(&h);
    FinishFight(&g);
    ch.loss_pct = 0;
    h.np.accepted = 1;
    Run(&h, &g, 20);
    Np_Close(&g.np);
    Run(&h, &g, 10);
    CHECK(h.np.disc_reason == NP_DISC_PEER_LEFT, "cancel not received");

    c = BaseCfg();
    Reference(c.delay, c.seed);
    Setup(&h, &g, &ch, &c, &c);
    Run(&h, &g, 100);
    FinishFight(&h);
    FinishFight(&g);
    Run(&h, &g, NP_REMATCH_MS / TICK_MS + 1);
    CHECK(h.np.state == NP_DISCONNECTED && g.np.state == NP_DISCONNECTED, "vote timeout");
}

static void TestTeamSelection(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    for (int mode = NP_SINGLE; mode <= NP_LAST_MODE; ++mode) {
        Reference(c.delay, c.seed);
        now_ms = 1000;
        const int views[] = {NP_VIEW_4_3, NP_VIEW_16_9, NP_VIEW_19_5_9};
        NpMatchConfig host = c;
        host.logical_width = views[(mode - 1) % 3];
        Setup(&h, &g, &ch, &host, &c);
        h.np.selection = g.np.selection = 1;
        ch.loss_pct = 10;
        ch.jitter_ms = 25;
        Run(&h, &g, 60);
        h.np.cfg.mode = g.local.mode = mode;
        if (mode > NP_SINGLE) h.np.cfg.team = (NpTeamRules){7, 1, 280};
        Run(&h, &g, 50);
        CHECK(g.np.cfg.mode == mode, "mode not synchronized");
        CHECK(g.np.cfg.logical_width == host.logical_width, "guest did not inherit the host view during selection");
        for (int side = 0; side < 2; ++side) {
            int prior = Np_PickCount(mode, side)-1;
            NpPick *pick = side ? &g.np.picks[1] : &h.np.picks[0];
            *pick = (NpPick){.fighter=700+side, .palette=12, .locked=1, .selected=prior};
            if (Np_VotesForStage(mode)) pick->vote = 91;
            for (int i = 0; i < prior; ++i) {
                pick->previous[i] = 100+2*i+side;
                pick->colors[i] = 1+2*i+side;
            }
        }
        CHECK(!Np_CanCommitSelection(&h.np), "unacknowledged picks can start a match");
        Run(&h, &g, 80);
        for (int side = 0; side < 2; ++side) {
            int prior = Np_PickCount(mode, side)-1;
            NpPick *remote = side ? &h.np.picks[1] : &g.np.picks[0];
            CHECK(remote->selected == prior && remote->locked, "incomplete roster");
            for (unsigned i = 0; i < remote->selected; ++i)
                CHECK(remote->previous[i] == 100+2*i+side && remote->colors[i] == 1+2*i+side, "wrong team");
        }
        if (!Np_VotesForStage(mode)) {
            CHECK(!h.np.picks[0].vote && !h.np.picks[1].vote, "co-op selection requires no stage votes");
        }
        CHECK(Np_CanCommitSelection(&h.np), "confirmed team picks cannot start selection handshake");
        Np_CommitSelection(&h.np, now_ms);
        Run(&h, &g, 180);
        CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "team handshake");
        if (mode > NP_SINGLE)
            CHECK(g.np.cfg.team.difficulty == 7 && g.np.cfg.team.lose_on_ko == 1 &&
                  g.np.cfg.team.life_1vs2 == 280, "guest lost host team rules");
        CHECK(h.rb.confirmed > 60 && g.rb.confirmed > 60, "team progress");
        FinishFight(&h);
        FinishFight(&g);
        h.np.next_match_hash = g.np.next_match_hash = 321;
        h.np.accepted = g.np.accepted = 1;
        Reference(c.delay, c.seed * 1664525u + 1013904223u);
        Run(&h, &g, 250);
        CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "team rematch");
        CHECK(h.np.cfg.mode == mode && g.np.cfg.mode == mode, "rematch changed mode");
        CHECK(h.np.cfg.logical_width == host.logical_width && g.np.cfg.logical_width == host.logical_width,
              "rematch changed host view");
        CHECK(g.np.cfg.team.difficulty == h.np.cfg.team.difficulty &&
              g.np.cfg.team.life_1vs2 == h.np.cfg.team.life_1vs2 &&
              g.np.cfg.team.lose_on_ko == h.np.cfg.team.lose_on_ko, "rematch changed team rules");
        CHECK(h.first_div < 0 && g.first_div < 0, "team rematch diverged");
        if (mode >= NP_ARCADE_2) {
            FinishFight(&h);
            FinishFight(&g);
            h.np.next_match_hash = 321;
            g.np.next_match_hash = 322;
            h.np.accepted = g.np.accepted = 1;
            Run(&h, &g, 60);
            CHECK(h.np.state != NP_PLAYING && g.np.state != NP_PLAYING, "campaign mismatch started");
        }
        Release(&h); Release(&g);
    }
}

/* A campaign loss sends both players back through the picker on the same
 * transport. Recheck the new fighters through the original guest probe. */
static void TestCampaignReselect(int mode)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.mode = mode;
    c.logical_width = NP_VIEW_16_9;
    c.team = (NpTeamRules){4, 0, 200};
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    Reference(c.delay, c.seed);
    Run(&h, &g, 200);
    FinishFight(&h);
    FinishFight(&g);
    uint32_t old_id = h.np.session_id;
    h.np.reselect = g.np.reselect = 1;
    h.np.next_match_hash = g.np.next_match_hash = 1234;
    h.np.accepted = 1;
    ch.loss_pct = 20;
    ch.dup_pct = 25;
    ch.jitter_ms = 50;
    Run(&h, &g, 40);
    CHECK(h.np.state == NP_REMATCH && g.np.state == NP_REMATCH, "one player restarted the campaign");
    g.np.accepted = 1;
    Run(&h, &g, 150);
    CHECK(h.np.state == NP_SELECT && g.np.state == NP_SELECT, "campaign did not return to selection");
    CHECK(h.np.session_id != old_id && h.np.session_id == g.np.session_id, "picker reused the old fight ID");
    CHECK(h.np.cfg.mode == mode && g.np.cfg.mode == mode, "campaign mode lost after defeat");
    CHECK(h.np.cfg.logical_width == NP_VIEW_16_9 && g.np.cfg.logical_width == NP_VIEW_16_9,
          "campaign changed host view after defeat");
    CHECK(!h.np.picks[0].locked && !g.np.picks[1].locked, "old team was kept");
    for (int side = 0; side < 2; ++side) {
        NpPick *pick = side ? &g.np.picks[1] : &h.np.picks[0];
        *pick = (NpPick){.fighter=801+side, .palette=4, .locked=1,
                        .vote=Np_VotesForStage(mode) ? 71 : 0};
    }
    h.np.cfg.hash_char[0] = g.local.hash_char[0] = 999;
    Run(&h, &g, 75);
    Np_CommitSelection(&h.np, now_ms);
    Reference(c.delay, h.np.cfg.seed);
    Run(&h, &g, 220);
    CHECK(h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "reselected campaign did not start");
    CHECK(g.np.cfg.hash_char[0] == 999 && g.np.probe == Probe, "new roster was not checked");
    CHECK(h.rb.confirmed > 100 && g.rb.confirmed > 100, "campaign stalled after new roster");
    Release(&h);
    Release(&g);
}

static void TestSelection(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.mode = NP_SINGLE;
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    h.np.selection = g.np.selection = 1;
    ch.loss_pct = 20;
    ch.dup_pct = 25;
    ch.jitter_ms = 90;
    Run(&h, &g, 140);
    CHECK(h.np.state == NP_SELECT && g.np.state == NP_SELECT, "selection did not open");
    CHECK(!strcmp(c.stage, g.np.cfg.stage), "guest did not receive stage");
    h.np.picks[0] = (NpPick){.fighter=123, .palette=4, .locked=1, .vote=0};
    g.np.picks[1] = (NpPick){.fighter=456, .palette=12, .locked=0, .vote=0};
    Run(&h, &g, 1100); /* longer than the inactivity timeout */
    Np_CommitSelection(&h.np, now_ms);
    CHECK(h.np.state == NP_SELECT && g.np.state == NP_SELECT, "one lock started the match");
    CHECK(h.np.picks[1].palette == 12 && g.np.picks[0].fighter == 123, "remote preview missing");
    h.np.picks[0] = (NpPick){.fighter=456, .palette=1, .locked=0, .vote=0};
    Run(&h, &g, 90);
    CHECK(!g.np.picks[0].locked && g.np.picks[0].fighter == 456, "undo lost");
    g.np.picks[1].locked = 1;
    Run(&h, &g, 60);
    h.np.picks[0].locked = 1;
    Np_CommitSelection(&h.np, now_ms);
    CHECK(h.np.state == NP_SELECT, "stale vote accepted");
    Run(&h, &g, 100);
    Np_CommitSelection(&h.np, now_ms);
    CHECK(h.np.state == NP_SELECT, "fighters alone started match");
    h.np.picks[0].vote = 91;
    Run(&h, &g, 90);
    Np_CommitSelection(&h.np, now_ms);
    CHECK(h.np.state == NP_SELECT && g.np.picks[0].vote == 91, "one stage vote");
    g.np.picks[1].vote = 91;
    CHECK(Np_StageWinner(&g.np, 0) == 91 && Np_StageWinner(&g.np, ~0u) == 91, "same stage");
    g.np.picks[1].vote = 32;
    Run(&h, &g, 90);
    CHECK(Np_StageWinner(&h.np, 0) == 91 && Np_StageWinner(&h.np, ~0u) == 32, "stage draw");
    h.np.cfg.pal[1] = 12;
    Np_CommitSelection(&h.np, now_ms);
    Run(&h, &g, 300);
    CHECK(g.np.cfg.pal[1] == 12 && h.np.state == NP_PLAYING && g.np.state == NP_PLAYING, "selection handshake");
    CHECK(h.rb.confirmed > 100 && g.rb.confirmed > 100 && h.first_div < 0 && g.first_div < 0, "fight after selection");
    Release(&h); Release(&g);
    Setup(&h, &g, &ch, &c, &c);
    h.np.selection = g.np.selection = 1;
    Run(&h, &g, 30);
    Np_Close(&g.np);
    Run(&h, &g, 10);
    CHECK(h.np.disc_reason == NP_DISC_PEER_LEFT, "selection exit");
}

static void TestUdp(void)
{
    NpUdp *uh = NULL, *ug = NULL; NpTransport th, tg; NpSession nh, ng; NpMatchConfig c = BaseCfg();
    Peer ph, pg; int i;
    char local[16];
    uint8_t ip[4];
    CHECK(NpUdp_ParseIPv4("192.168.0.255", ip) && ip[0] == 192 && ip[1] == 168 &&
          ip[2] == 0 && ip[3] == 255, "editor octets");
    CHECK(!NpUdp_ParseIPv4("10.0.0.256", ip) && !NpUdp_ParseIPv4("10.0.0", ip) &&
          !NpUdp_ParseIPv4("", ip), "invalid editor address");
    if (NpUdp_LocalIPv4(local))
        CHECK(NpUdp_ParseIPv4(local, ip) && ip[0] != 127, "invalid LAN address");
    else CHECK(!local[0], "unavailable LAN address");
    printf("real UDP loopback\n");
    Reference(c.delay, c.seed);
    if (NpUdp_Host(&uh, 0, &th) != 0) { CHECK(0, "bind"); return; }
    CHECK(NpUdp_Join(&ug, "999.1.1.1", 1, &tg) == -2, "invalid ip not rejected");
    if (NpUdp_Join(&ug, "127.0.0.1", NpUdp_LocalPort(uh), &tg) != 0) { CHECK(0, "join"); return; }
    memset(&ph, 0, sizeof(ph)); memset(&pg, 0, sizeof(pg));
    ph.player = 0; pg.player = 1; ph.first_div = pg.first_div = -1; ph.checked = pg.checked = -1;
    Np_Init(&nh, &th, 1); Np_Init(&ng, &tg, 0);
    ph.np = nh; pg.np = ng; pg.local = c; pg.probe_ok = 1;
    now_ms = 1000;
    Np_HostStart(&ph.np, &c, 777);
    Np_GuestStart(&pg.np, &c, Probe, &pg, now_ms);
    for (i = 0; i < 1800; i++) { now_ms += TICK_MS; PeerTick(&ph); PeerTick(&pg); usleep(200); }
    printf("  host '%s', guest '%s', confirmed %d, rtt %d ms, divergence %d/%d\n", Np_StateText(&ph.np), Np_StateText(&pg.np), ph.rb.confirmed, ph.np.stats.rtt_ms, ph.first_div, pg.first_div);
    CHECK(ph.np.state == NP_PLAYING && pg.np.state == NP_PLAYING, "udp match did not start");
    CHECK(ph.first_div == -1 && pg.first_div == -1, "udp divergence");
    CHECK(ph.rb.confirmed >= 1700, "udp match did not progress");
    Release(&ph); Release(&pg);
    NpUdp_Close(uh); NpUdp_Close(ug);
}

static void TestAdaptiveDelay(int latency, int jitter, int expected)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.mode = NP_SINGLE;
    c.delay = 2;
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    h.np.selection = g.np.selection = 1;
    h.np.auto_delay = 1;
    ch.base_ms = latency;
    ch.jitter_ms = jitter;
    ch.dup_pct = 20;
    Run(&h, &g, 260);
    CHECK(h.np.sample_count >= 16, "not enough selection probes");
    h.np.picks[0] = (NpPick){.fighter=123, .palette=1, .locked=1, .vote=91};
    g.np.picks[1] = (NpPick){.fighter=456, .palette=2, .locked=1, .vote=91};
    Run(&h, &g, 40);
    Np_CommitSelection(&h.np, now_ms);
    Reference(expected, c.seed);
    Run(&h, &g, 320);
    CHECK(h.np.cfg.delay == expected && g.np.cfg.delay == expected,
          "delay mismatch %d vs %d, expected %d", h.np.cfg.delay, g.np.cfg.delay, expected);
    CHECK(h.rb.confirmed > 200 && g.rb.confirmed > 200 && h.first_div < 0 && g.first_div < 0,
          "adaptive delay divergence");
    printf("  RTT %d ms, jitter %d ms, delay %d frames, peak rollback %u/%u\n",
           h.np.stats.rtt_ms, h.np.stats.jitter_ms, h.np.cfg.delay,
           h.rb.stats.max_depth, g.rb.stats.max_depth);
    Release(&h);
    Release(&g);
}

static void TestManualDelay(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.mode = NP_SINGLE;
    for (int delay = 0; delay <= c.max_prediction; ++delay) {
        now_ms = 1000;
        c.delay = 2;
        Setup(&h, &g, &ch, &c, &c);
        h.np.selection = g.np.selection = 1;
        h.np.cfg.delay = (uint8_t)delay;
        ch.base_ms = 27;
        Run(&h, &g, 40);
        h.np.picks[0] = (NpPick){.fighter=123, .palette=1, .locked=1, .vote=91};
        g.np.picks[1] = (NpPick){.fighter=456, .palette=2, .locked=1, .vote=91};
        Run(&h, &g, 40);
        Np_CommitSelection(&h.np, now_ms);
        Reference(delay, c.seed);
        Run(&h, &g, 600);
        CHECK(h.rb_ready && g.rb_ready && h.rb.delay == delay && g.rb.delay == delay,
              "manual delay %d not negotiated", delay);
        FinishFight(&h);
        FinishFight(&g);
        h.np.accepted = g.np.accepted = 1;
        ch.base_ms = 3;
        Reference(delay, c.seed * 1664525u + 1013904223u);
        Run(&h, &g, 180);
        CHECK(h.rb_ready && g.rb_ready && h.rb.delay == delay && g.rb.delay == delay,
              "manual delay %d changed on rematch", delay);
        CHECK(h.first_div < 0 && g.first_div < 0 && h.rb.confirmed > 100 && g.rb.confirmed > 100,
              "manual delay %d divergence or stall", delay);
        Release(&h);
        Release(&g);
    }
}

static void TestRematchDelay(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.delay = 3;
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    h.np.auto_delay = 1;
    Reference(c.delay, c.seed);
    Run(&h, &g, 100);
    /* Short fight, isolated spike, sustained congestion, recovery, legacy guest. */
    const int latency[] = {55, 27, 55, 3, 3, 55};
    const int expected[] = {3, 3, 4, 3, 2, 2};
    for (int n = 0; n < 6; ++n) {
        ch.base_ms = latency[n];
        Run(&h, &g, n ? 600 : 100);
        if (n == 1) {
            ch.base_ms = 55;
            Run(&h, &g, 40);
        }
        CHECK(h.rb.delay == c.delay && g.rb.delay == c.delay, "mid-fight delay changed");
        if (n == 5) h.np.peer_rematch_delay = 0;
        FinishFight(&h);
        FinishFight(&g);
        h.np.accepted = g.np.accepted = 1;
        c.seed = c.seed * 1664525u + 1013904223u;
        c.delay = expected[n];
        Reference(c.delay, c.seed);
        ch.loss_pct = 15;
        ch.dup_pct = 20;
        Run(&h, &g, 180);
        ch.loss_pct = ch.dup_pct = 0;
        CHECK(h.rb_ready && g.rb_ready && h.rb.delay == c.delay && g.rb.delay == c.delay,
              "rematch %d delay %d/%d expected %d", n, h.rb.delay, g.rb.delay, c.delay);
        CHECK(h.first_div < 0 && g.first_div < 0 && h.rb.confirmed > 50 && g.rb.confirmed > 50,
              "rematch %d divergence or stall", n);
    }
    Release(&h);
    Release(&g);
}

static void TestFrameLead(void)
{
    Peer h, g;
    Chan ch;
    NpMatchConfig c = BaseCfg();
    c.delay = 3;
    Reference(c.delay, c.seed);
    now_ms = 1000;
    Setup(&h, &g, &ch, &c, &c);
    ch.base_ms = 30;
    Run(&h, &g, 80);
    h.np.stats.connection = g.np.stats.connection = 1;
    for (int i = 0; i < 5; ++i) {
        now_ms += TICK_MS;
        PeerTick(&g);
    }
    int before = g.rb.frame - h.rb.frame;
    Run(&h, &g, 450);
    printf("  guest lead %d -> %d frames, holds %u/%u\n", before,
           g.rb.frame - h.rb.frame, h.np.pace_holds, g.np.pace_holds);
    CHECK(before >= 4 && abs(g.rb.frame - h.rb.frame) <= 2, "skew persisted");
    CHECK(!h.np.pace_holds && g.np.pace_holds > 0, "wrong side waited");
    CHECK(h.first_div < 0 && g.first_div < 0 && h.rb.confirmed > 400, "pacing divergence");
    Release(&h);
    Release(&g);
}

static void TestReplayAudio(void)
{
    RbAudio audio = {0};
    int bank = 0;
    RbAudio_Begin(&audio, 10, 0);
    CHECK(RbAudio_Allow(&audio, &bank, 1, -1, 5, 3), "original sound");
    RbAudio_Begin(&audio, 10, 1);
    CHECK(!RbAudio_Allow(&audio, &bank, 1, -1, 5, 3), "repeated original sound");
    CHECK(RbAudio_Allow(&audio, &bank, 2, -1, 5, 3), "missing other fighter");
    CHECK(RbAudio_Allow(&audio, &bank, 1, -1, 5, 3), "missing second impact");
    RbAudio_Begin(&audio, 10, 1);
    CHECK(!RbAudio_Allow(&audio, &bank, 2, -1, 5, 3), "repeated late sound");
    RbAudio_Begin(&audio, 11, 0);
    CHECK(RbAudio_Allow(&audio, &bank, 1, -1, 5, 3), "suppressed next frame");
    CHECK(audio.recovered == 2, "incorrect replay sound count");
}

int main(void)
{
    NpMatchConfig c = BaseCfg(), d; uint8_t b[NP_MAX_PACKET]; int n;

    c.simul_camera = SIMUL_CAMERA_DYNAMIC;
    n = Np_PackConfig(&c, b);
    CHECK(Np_UnpackConfig(&d, b, n) == n && memcmp(&c, &d, sizeof(c)) == 0, "config serialisation round trip");
    CHECK(Np_UnpackConfig(&d, b, n - 1) < 0, "truncated config accepted");
    b[n - 1] = SIMUL_CAMERA_COUNT;
    CHECK(Np_UnpackConfig(&d, b, n) < 0, "invalid Simul camera accepted");

    c.logical_width = 1;
    n = Np_PackConfig(&c, b);
    CHECK(Np_UnpackConfig(&d, b, n) < 0, "invalid host view accepted");
    c.logical_width = NP_VIEW_19_5_9;
    c.mode = NP_SIMUL_2;
    NpTeamRules invalid[] = {{0, 0, 200}, {9, 0, 200}, {4, 2, 200}, {4, 1, 99}, {4, 1, 301}};
    for (unsigned i = 0; i < sizeof(invalid)/sizeof(invalid[0]); ++i) {
        c.team = invalid[i];
        n = Np_PackConfig(&c, b);
        CHECK(Np_UnpackConfig(&d, b, n) < 0, "invalid host team rule accepted");
    }

#ifdef MUGEN_ANDROID_DIAG
    TestDiagnosticNetwork();
#endif
    TestMatch("clean LAN", 0, 0, 2, 0);
    TestMatch("reordering only", 0, 35, 10, 40);
    TestMatch("lossy LAN", 15, 0, 8, 6);
    TestMatch("duplicated and reordered", 5, 30, 10, 40);
    TestMatch("bad Wi-Fi", 30, 20, 30, 50);
    TestMismatch("engine version", MutNone, NP_MM_ENGINE, 1, 1);
    TestMismatch("character 2 differs", MutChar1, NP_MM_CHAR1, 1, 0);
    TestMismatch("stage differs", MutStage, NP_MM_STAGE, 1, 0);
    TestMismatch("rules differ", MutRules, NP_MM_RULES, 1, 0);
    TestMismatch("shared files differ", MutShared, NP_MM_SHARED, 1, 0);
    TestMismatch("logical width differs (Fit device)", MutWidth, NP_MM_WIDTH, 1, 0);
    TestMismatch("content missing on the guest", MutNone, NP_MM_MISSING, 0, 0);
    printf("naming the file of a content mismatch\n");
    TestContentNaming("fighter command file differs", 3, 1, 0, 0, "kfm720.cmd");
    TestContentNaming("same, with 25 percent packet loss", 3, 1, 0, 25, "kfm720.cmd");
    TestContentNaming("player 1 fighter state file differs", 2, 2, 0, 0, "kfm.cns");
    TestContentNaming("stage sprites differ", 1, 1, 0, 0, "kfm.sff");
    TestContentNaming("fightfx.air differs", 0, 1, 0, 10, "fightfx.air");
    TestContentNaming("stage sprites missing on the guest", 1, 1, 1, 0, "kfm.sff");
    TestContentNaming("fighter file missing on the guest", 2, 1, 1, 15, "kfm.cmd");
    TestDisconnect();
    TestHighLatency();
    TestSlowLoad();
    TestDesync();
    TestRecoveryLimits();
    TestCrossedRecovery(0);
    TestCrossedRecovery(1);
    TestHostState();
    TestHostStateWithoutHistory();
    TestRematch();
    TestUnevenFinish(0);
    TestUnevenFinish(1);
    TestSelection();
    TestTeamSelection();
    TestCampaignReselect(NP_ARCADE_2);
    TestCampaignReselect(NP_SURVIVAL_2);
    TestUdp();
    TestReplayAudio();
    TestFrameLead();
    TestRematchDelay();
    TestManualDelay();
    TestAdaptiveDelay(3, 0, 2);
    TestAdaptiveDelay(27, 3, 3);
    TestAdaptiveDelay(50, 12, 4);
    printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
    return failures != 0;
}
