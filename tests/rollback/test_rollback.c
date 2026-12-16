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

int main(void)
{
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
