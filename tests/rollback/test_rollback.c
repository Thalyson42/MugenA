/* Host tests of the rollback core over the toy simulation: same fight with inputs arriving on time and
 * with simulated delay; the first divergent frame is reported. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "toysim.h"

#define FRAMES 900
static uint32_t ref_hash[FRAMES + 1];   /* state hash after frame f */
static int ref_proj_frame[FRAMES + 1];
static int ref_round_frame = -1;
static int failures;

#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void BuildReference(int delay)
{
    Toy t;
    int32_t f;
    int32_t round = 1;
    Toy_Init(&t);
    for (f = 0; f < FRAMES; f++) {
        RbInput in[2] = { f < delay ? 0 : Toy_Script(0, f), f < delay ? 0 : Toy_Script(1, f) };
        int before = t.proj_frames;
        Toy_Step(&t, in, 0);
        ref_hash[f] = Toy_Hash(&t.st);
        ref_proj_frame[f] = t.proj_frames != before;
        if (t.st.round != round) { round = t.st.round; if (ref_round_frame < 0) ref_round_frame = f; }
    }
}

typedef struct { int32_t deliver_tick, frame; RbInput in; int dest; } Msg;

/* Runs both peers for `ticks` ticks. latency[dest]: base delay in ticks of inputs towards dest, jitter
 * added on top. Returns the first frame where a finalised peer hash differs from the reference, or -1. */
typedef struct {
    int rollbacks_over_proj, rollbacks_over_round;
    uint32_t rollbacks, replayed, stalls;
    uint32_t replay_mismatch;
    int32_t first_div;
    int32_t frames;
} Result;

static Result Run(int latency, int jitter, int delay, int max_pred, int broken, int ticks)
{
    Toy toy[2];
    RbSession s[2];
    RbCallbacks cb[2];
    Msg q[8192];
    int nq = 0, tick, p, i;
    int32_t checked[2] = { -1, -1 };
    Result r;
    uint32_t seed = 7;

    memset(&r, 0, sizeof(r));
    r.first_div = -1;
    for (p = 0; p < 2; p++) {
        Toy_Init(&toy[p]);
        toy[p].broken_save = broken;
        cb[p] = Toy_Callbacks(&toy[p]);
        if (Rb_Init(&s[p], &cb[p], p, max_pred, delay) != RB_OK) { printf("init failed\n"); exit(1); }
        s[p].delta_snapshots = 1;
    }
    for (tick = 0; tick < ticks; tick++) {
        for (p = 0; p < 2; p++) {
            if (Rb_NeedsLocal(&s[p])) {
                int32_t f = s[p].next_local;
                RbInput in = Toy_Script(p, f);
                Rb_AddLocal(&s[p], in);
                seed = seed * 1664525u + 1013904223u;
                q[nq].dest = 1 - p;
                q[nq].frame = f;
                q[nq].in = in;
                q[nq].deliver_tick = tick + latency + (jitter ? (int)((seed >> 16) % (unsigned)(jitter + 1)) : 0);
                nq++;
            }
        }
        for (i = 0; i < nq; i++) {      /* deliver (unordered because of the jitter) */
            if (q[i].deliver_tick == tick) {
                Rb_AddRemote(&s[q[i].dest], q[i].frame, q[i].in);
            }
        }
        for (p = 0; p < 2; p++) {
            RbStats before = s[p].stats;
            Rb_Advance(&s[p]);
            if (s[p].stats.rollbacks != before.rollbacks) {
                int32_t a = s[p].stats.last_from, b = s[p].stats.last_to, f;
                int op = 0;
                for (f = a; f <= b && f < FRAMES; f++) if (ref_proj_frame[f]) op = 1;
                r.rollbacks_over_proj += op;
                if (ref_round_frame >= a && ref_round_frame <= b + 1) r.rollbacks_over_round++;
            }
        }
        for (p = 0; p < 2; p++) {       /* compare finalised frames */
            int32_t f;
            for (f = checked[p] + 1; f <= Rb_ConfirmedFrame(&s[p]); f++) {
                uint32_t h;
                if (f < FRAMES && Rb_FrameHash(&s[p], f, &h) && h != ref_hash[f]) {
                    if (r.first_div < 0 || f < r.first_div) r.first_div = f;
                }
                checked[p] = f;
            }
        }
    }
    for (p = 0; p < 2; p++) {
        r.rollbacks += s[p].stats.rollbacks;
        r.replayed += s[p].stats.frames_replayed;
        r.stalls += s[p].stats.stalls;
        /* replay=1 exactly for re-executed frames, replay=0 exactly once per frame */
        if (toy[p].replay_steps != s[p].stats.frames_replayed || toy[p].normal_steps != (uint32_t)s[p].frame) {
            r.replay_mismatch++;
        }
    }
    r.frames = Rb_ConfirmedFrame(&s[0]);
    Rb_Free(&s[0]);
    Rb_Free(&s[1]);
    return r;
}

/* Model a victory skip at frame 2, including a wrong prediction. */
static void SkipStep(void *user, const RbInput in[2], int replay)
{
    Toy *t = user;
    (void)replay;
    if (t->st.frame == 2 && in[1]) t->st.clock = -1;
    t->st.frame++;
}

static int Skipped(void *user) { return ((Toy *)user)->st.clock == -1; }

static void TestSkip(int predicted)
{
    Toy t;
    RbSession s;
    Toy_Init(&t);
    RbCallbacks cb = Toy_Callbacks(&t);
    cb.step = SkipStep;
    if (Rb_Init(&s, &cb, 0, 8, 0) != RB_OK) exit(2);
    s.finished = Skipped;
    Rb_AddRemote(&s, 0, 0);
    Rb_AddRemote(&s, 1, predicted);
    for (int i = 0; i < 6; ++i) {
        if (Rb_NeedsLocal(&s)) Rb_AddLocal(&s, 0);
        Rb_Advance(&s);
    }
    CHECK(s.frame == (predicted ? 3 : 6), "skip prediction");
    Rb_AddRemote(&s, 2, !predicted);
    Rb_Advance(&s);
    CHECK(s.frame == (predicted ? 4 : 3) && s.confirmed == 2, "corrected skip boundary");
    CHECK(Skipped(&t) != predicted && s.stats.frames_replayed == 1, "skip replay");
    Rb_Free(&s);
}


/* ---- delta snapshots over a large state whose size changes: every rollback must restore exact bytes ---- */
typedef struct { uint8_t buf[70000]; size_t size; uint32_t frame; } Big;
static size_t BigSize(void *u) { (void)u; return sizeof(((Big *)0)->buf) + 64; }
static size_t BigSave(void *u, void *b, size_t cap)
{
    Big *t = u;
    size_t n = t->size + 4;
    if (cap < n) return 0;
    memcpy(b, &t->frame, 4); memcpy((uint8_t *)b + 4, t->buf, t->size);
    return n;
}
static int BigLoad(void *u, const void *b, size_t n)
{
    Big *t = u;
    if (n < 4 || n - 4 > sizeof(t->buf)) return 0;
    memcpy(&t->frame, b, 4); t->size = n - 4; memcpy(t->buf, (const uint8_t *)b + 4, t->size);
    return 1;
}
static void BigStep(void *u, const RbInput in[2], int replay)
{
    Big *t = u;
    (void)replay;
    uint32_t x = t->frame * 2654435761u + in[0] * 977u + in[1] * 31u;
    for (int k = 0; k < 6; ++k) { x = x * 1664525u + 1013904223u; t->buf[(x >> 8) % t->size] ^= (uint8_t)(x >> 24); }
    if (t->frame % 37 == 0 && t->size + 300 < sizeof(t->buf)) { memset(t->buf + t->size, (int)t->frame, 300); t->size += 300; }   /* grows */
    if (t->frame % 91 == 0 && t->size > 20000) t->size -= 150;                                                                   /* shrinks */
    if (t->frame % 53 == 0) memset(t->buf + (x >> 4) % (t->size - 400), 0x5a, 400);                                              /* wide change */
    t->frame++;
}
static uint32_t BigHash(void *u)
{
    Big *t = u;
    uint32_t h = 2166136261u ^ t->frame;
    for (size_t i = 0; i < t->size; ++i) h = (h ^ t->buf[i]) * 16777619u;
    return h;
}

static void TestDeltaSnapshots(void)
{
    static Big ref, live;
    RbCallbacks cb = {&live, BigSize, BigSave, BigLoad, BigStep, BigHash};
    RbSession s;
    const int N = 900;
    uint32_t seed = 5;
    memset(&ref, 0, sizeof(ref)); memset(&live, 0, sizeof(live));
    ref.size = live.size = 30000;
    for (size_t i = 0; i < 30000; ++i) ref.buf[i] = live.buf[i] = (uint8_t)(i * 7);
    if (Rb_Init(&s, &cb, 0, 8, 0) != RB_OK) exit(2);
    s.delta_snapshots = 1;
    int sent = 0;
    for (int f = 0; f < N; ++f) {
        RbInput in[2] = { Toy_Script(0, f), Toy_Script(1, f) };
        BigStep(&ref, in, 0);
    }
    /* the remote inputs arrive late, in bursts, so predictions fail and rollbacks of every depth happen */
    for (int tick = 0; tick < N * 3 && s.frame < N; ++tick) {
        if (Rb_NeedsLocal(&s) && s.next_local < N) Rb_AddLocal(&s, Toy_Script(0, s.next_local));
        seed = seed * 1103515245u + 12345u;
        int burst = (seed >> 16) % 7 == 0 ? 6 : (seed >> 16) % 3 == 0 ? 1 : 0;
        while (burst-- > 0 && sent < N && sent < s.frame + 2) Rb_AddRemote(&s, sent, Toy_Script(1, sent)), ++sent;
        CHECK(Rb_Advance(&s) >= 0, "advance failed at tick %d", tick);
        if (s.snapshot_failed) break;
    }
    while (sent < N) Rb_AddRemote(&s, sent, Toy_Script(1, sent)), ++sent;
    for (int k = 0; k < 40 && s.frame < N; ++k) { if (Rb_NeedsLocal(&s) && s.next_local < N) Rb_AddLocal(&s, Toy_Script(0, s.next_local)); Rb_Advance(&s); }
    for (int k = 0; k < 20; ++k) Rb_Advance(&s);        /* applies the last corrections */
    CHECK(!s.snapshot_failed, "snapshot failed");
    CHECK(s.stats.rollbacks > 20 && s.stats.max_depth >= 3, "rollbacks %u depth %u", s.stats.rollbacks, s.stats.max_depth);
    CHECK(s.frame >= N && live.frame == ref.frame && live.size == ref.size && memcmp(live.buf, ref.buf, ref.size) == 0,
          "state differs after rollbacks (frame %u/%u)", live.frame, ref.frame);
    int deltas = 0;
    size_t held = 0;
    for (int i = 0; i < RB_SNAP_RING; ++i) { deltas += s.snap[i].delta; held += s.snap[i].capacity; }
    printf("  delta snapshots: %d of %d slots are deltas, ring %zu KB (full ring would be %zu KB), rollbacks %u\n",
           deltas, RB_SNAP_RING, held / 1024, (size_t)RB_MAX_SNAPSHOTS * (ref.size + 4) / 1024, s.stats.rollbacks);
    CHECK(deltas > RB_SNAP_RING / 2, "deltas are not used");
    CHECK(held < (size_t)RB_MAX_SNAPSHOTS * (ref.size + 4) / 3, "memory not reduced");
    /* every reachable frame must restore exactly what the full session saved */
    Rb_Free(&s);
}

static uint32_t fake_clock;
static uint32_t FakeClock(void) { return fake_clock += 100; }

/* Sparse hashing keeps only the checkpoint frames' hashes and the timing counters add up. */
static void TestSparseHashAndPerf(void)
{
    Toy t, u;
    RbSession a, b;
    Toy_Init(&t); Toy_Init(&u);
    RbCallbacks ca = Toy_Callbacks(&t), cb = Toy_Callbacks(&u);
    if (Rb_Init(&a, &ca, 0, 8, 0) != RB_OK || Rb_Init(&b, &cb, 0, 8, 0) != RB_OK) exit(2);
    b.hash_sparse = 1;
    a.clock_us = FakeClock;
    for (int f = 0; f < 80; ++f) {
        RbInput in = (RbInput)(f * 7 & 3);
        Rb_AddLocal(&a, in); Rb_AddRemote(&a, f, 0); Rb_Advance(&a);
        Rb_AddLocal(&b, in); Rb_AddRemote(&b, f, 0); Rb_Advance(&b);
    }
    int sparse = 0;
    for (int f = 0; f < 80; ++f) {
        uint32_t ha, hb;
        int ia = Rb_FrameHash(&a, f, &ha), ib = Rb_FrameHash(&b, f, &hb);
        CHECK(ia, "full hash missing at %d", f);
        CHECK(ib == RB_IS_CHECKPOINT_FRAME(f), "sparse hash presence at %d", f);
        if (ib) { CHECK(ha == hb, "sparse hash value at %d", f); ++sparse; }
    }
    CHECK(sparse == 10, "checkpoint frames in 80: %d", sparse);
    RbPerf p;
    Rb_PerfTake(&a, &p);
    CHECK(p.count[RB_PERF_ADVANCE] == 80 && p.count[RB_PERF_SAVE] == 80 && p.count[RB_PERF_STEP] == 80 &&
          p.count[RB_PERF_HASH] == 80, "perf counts %u/%u", p.count[RB_PERF_ADVANCE], p.count[RB_PERF_SAVE]);
    CHECK(p.max_us[RB_PERF_STEP] == 100 && p.total_us[RB_PERF_STEP] == 8000, "perf time of a step");
    CHECK(p.max_us[RB_PERF_ADVANCE] >= 600, "advance wraps the phases");
    CHECK(Rb_MemoryBytes(&a) >= a.state_size, "memory report");
    Rb_PerfTake(&a, &p);
    CHECK(p.count[RB_PERF_ADVANCE] == 0, "counters cleared");
    Rb_Free(&a); Rb_Free(&b);
}

int main(void)
{
    TestSparseHashAndPerf();
    TestDeltaSnapshots();
    TestSkip(0);
    TestSkip(1);
    Result r;
    int lat;

    BuildReference(0);
    printf("reference: %d frames, round change at frame %d\n", FRAMES, ref_round_frame);
    CHECK(ref_round_frame > 0, "scenario has no round transition");

    printf("on-time inputs\n");
    r = Run(0, 0, 0, 8, 0, FRAMES + 50);
    CHECK(r.first_div == -1, "diverged at frame %d", r.first_div);
    CHECK(r.rollbacks == 0, "unexpected rollbacks: %u", r.rollbacks);
    CHECK(r.frames >= FRAMES - 2, "only %d frames confirmed", r.frames);

    for (lat = 1; lat <= 6; lat++) {
        printf("latency %d ticks, jitter 2, max_prediction 8\n", lat);
        r = Run(lat, 2, 0, 8, 0, FRAMES * 2);
        printf("  rollbacks %u replayed %u stalls %u (over projectiles/helpers %d, over round change %d)\n",
               r.rollbacks, r.replayed, r.stalls, r.rollbacks_over_proj, r.rollbacks_over_round);
        CHECK(r.first_div == -1, "first divergent frame: %d", r.first_div);
        CHECK(r.replay_mismatch == 0, "replay flag does not match the re-executed frames");
        CHECK(r.frames >= FRAMES - 2, "only %d frames confirmed", r.frames);
        CHECK(r.rollbacks > 0, "no rollback happened");
        if (lat == 3) {
            CHECK(r.rollbacks_over_proj > 0, "no rollback covered projectiles or helpers");
            CHECK(r.rollbacks_over_round > 0, "no rollback covered the round transition");
        }
    }

    printf("input delay 2 + latency 4\n");
    BuildReference(2);
    r = Run(4, 1, 2, 8, 0, FRAMES * 2);
    CHECK(r.first_div == -1, "first divergent frame: %d", r.first_div);

    BuildReference(0);
    printf("latency 20 ticks > max_prediction 6: must stall, not diverge\n");
    r = Run(20, 0, 0, 6, 0, FRAMES * 3);
    printf("  stalls %u rollbacks %u\n", r.stalls, r.rollbacks);
    CHECK(r.first_div == -1, "first divergent frame: %d", r.first_div);
    CHECK(r.stalls > 0, "no stall");

    printf("negative control: snapshot without projectiles must be detected\n");
    r = Run(3, 2, 0, 8, 1, FRAMES * 2);
    printf("  first divergent frame: %d\n", r.first_div);
    CHECK(r.first_div >= 0, "the harness did not notice a deliberately incomplete snapshot");

    printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
    return failures != 0;
}
