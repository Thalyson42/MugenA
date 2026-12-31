/* Online 1v1 glue, see online.h. */
#include "mugen.h"
#include <time.h>
#include "online.h"
#include "online_teams.h"
#ifdef MUGEN_EOS
#include "net_eos.h"
#endif
#include "glass_hud.h"
#include "online_state.h"
#include "online_input.h"
#include "rollback.h"
#include "rollback_audio.h"
#include <SDL.h>
#include "pausemenu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ONLINE_MAX_PREDICTION 8
#define ONLINE_DEFAULT_DELAY 1

/* A replay overwrites its predicted entries. Keep only game commands and
 * scalar fight data, and write them to disk only after a desync. */
typedef struct {
    unsigned frame, hash, rng;
    int round, phase, clock, fade;
    struct { unsigned input; int state, time, life, power, last_hit; } side[2];
} FightTrace;

static struct {
    FightTrace trace[RB_HASH_CAP];
    uint32_t perf_log_at;
    int active;                 /* fight phase running with rollback */
    NpUdp *udp;
    NpTransport tr;
    NpSession np;
    int np_ready;
    RbSession rb;
    int rb_ready;
    ScreenLoop *screen;
    OnlineInputQueue input_queue;
    RbInput cur[RB_MAX_PLAYERS];    /* commands of the frame being simulated */
    size_t state_cap;
    int local_side;             /* 0 host = P1, 1 guest = P2 */
    OnlineRuleBackup previous_rules;
    int prepared;
    unsigned int menu_frames;
    unsigned long long menu_rng;
    int previous_seed_arg;
    int snapshot_error;
    unsigned recent_depth;
    uint32_t depth_since, exit_hold_since;
    int pause_open, pause_cursor, quit_requested;
    RbInput menu_blocked;
    char status[256];
#ifdef MUGEN_ANDROID_DIAG
    int diag_open, diag_cursor;
    int diag_fault_frame, diag_persistent, diag_advancing;
    uint32_t diag_recovered_at;
#endif
} s_on;

/* Survive Online_Cancel so a desync remains readable on the title screen. */
static char last_error[80];
static uint32_t error_time;

/* Netplay deadlines and ping are in milliseconds. */
static uint32_t Now(void) { return (uint32_t)timeGetTime(); }
static uint32_t NowUs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000000u + (uint32_t)(ts.tv_nsec / 1000));
}

#ifdef MUGEN_ANDROID_DIAG
enum { DIAG_DESYNC, DIAG_PERSISTENT, DIAG_LOSS, DIAG_LATENCY, DIAG_JITTER, DIAG_ROWS };

static void DebugMenu_Input(const ScreenLoop *screen)
{
    if (screen->key == SDLK_PAUSE) {
        s_on.diag_open = !s_on.diag_open;
    } else {
        switch (PauseMenu_Action(screen->key_code)) {
        case PMA_UP:
            s_on.diag_cursor = (s_on.diag_cursor + DIAG_ROWS - 1) % DIAG_ROWS;
            break;
        case PMA_DOWN:
            s_on.diag_cursor = (s_on.diag_cursor + 1) % DIAG_ROWS;
            break;
        case PMA_BACK:
            s_on.diag_open = 0;
            break;
        case PMA_OK:
            if (s_on.diag_cursor == DIAG_LOSS) {
                s_on.np.diag_loss_pct = s_on.np.diag_loss_pct ? 0 : 20;
            } else if (s_on.diag_cursor == DIAG_LATENCY) {
                s_on.np.diag_latency_ms = s_on.np.diag_latency_ms ? 0 : 150;
            } else if (s_on.diag_cursor == DIAG_JITTER) {
                s_on.np.diag_jitter = !s_on.np.diag_jitter;
                s_on.np.diag_jitter_step = 0;
            } else if (s_on.np.last_cp_checked >= 0 && !s_on.np.resyncing &&
                       s_on.diag_fault_frame < 0) {
                /* Change the state at a frame the peers will compare. An
                 * earlier shared checkpoint is already available to replay. */
                int frame = s_on.rb.frame;
                s_on.diag_fault_frame =
                    (frame + NP_CHECKPOINT_EVERY - 1) / NP_CHECKPOINT_EVERY * NP_CHECKPOINT_EVERY;
                s_on.diag_persistent = s_on.diag_cursor == DIAG_PERSISTENT;
                s_on.diag_open = 0;
                Log_Printf("Online debug: armed %s desync at frame %d.\n",
                           s_on.diag_persistent ? "persistent" : "one-shot", s_on.diag_fault_frame);
            }
            break;
        }
    }
}

static void MetricPair(char out[32], int first, int second)
{
    char left[12] = "--", right[12] = "--";
    if (first >= 0) snprintf(left, sizeof(left), "%d", first);
    if (second >= 0) snprintf(right, sizeof(right), "%d", second);
    snprintf(out, 32, "%s - %s", left, right);
}

static void Online_DrawDebugMenu(void)
{
    if (!s_on.diag_open || s_on.np.state != NP_PLAYING) return;
    PausePanel panel = {
        PANEL_DEBUG, DIAG_ROWS + 3, s_on.diag_cursor, "Online Debug",
        { "Force Desync", "Force Persistent Desync", "Simulate Packet Loss", "Simulate Latency",
          "Simulate Jitter", "Ping Local - Peer MS", "Jitter In - Out MS", "Loss In - Out PCT" }
    };
    if (s_on.np.last_cp_checked < 0 || s_on.np.resyncing) panel.caption = "Waiting for Sync";
    else if (s_on.diag_fault_frame >= 0) panel.caption = "Desync Armed";
    panel.values[DIAG_LOSS] = s_on.np.diag_loss_pct ? "20 PCT" : "Off";
    panel.values[DIAG_LATENCY] = s_on.np.diag_latency_ms ? "+150 ms" : "Off";
    panel.values[DIAG_JITTER] = s_on.np.diag_jitter ? "0-80 ms" : "Off";
    const NpStats *stats = &s_on.np.stats;
    char ping[32], jitter[32], loss[32];
    MetricPair(ping, stats->rtt_ms, stats->peer_rtt_ms);
    MetricPair(jitter, stats->inbound_jitter_ms, stats->outbound_jitter_ms);
    MetricPair(loss, stats->loss_pct, stats->outbound_loss_pct);
    panel.values[DIAG_ROWS] = ping;
    panel.values[DIAG_ROWS + 1] = jitter;
    panel.values[DIAG_ROWS + 2] = loss;
    PauseMenu_DrawPanel(&panel);
}
#endif

/* ---------------------------------------------------------------- menu phase */

static int StartSession(int host, const NpMatchConfig *cfg, NpProbeFn probe, void *user)
{
    Np_Init(&s_on.np, &s_on.tr, host);
    {
        NpContentHooks hooks;
        Online_ContentHooks(&hooks);
        Np_SetContentHooks(&s_on.np, &hooks);
    }
    if (host) Np_HostStart(&s_on.np, cfg, (uint32_t)Now() | 1u);
    else Np_GuestInit(&s_on.np, cfg, probe, user, Now());
    s_on.np_ready = 1;
    s_on.local_side = !host;
    return 0;
}

int Online_LanHost(uint16_t port, const NpMatchConfig *cfg)
{
    Online_Cancel();
    if (NpUdp_Host(&s_on.udp, port, &s_on.tr) != 0) return -1;
    return StartSession(1, cfg, NULL, NULL);
}

int Online_LanJoin(const char *ip, uint16_t port, const NpMatchConfig *local, NpProbeFn probe, void *probe_user)
{
    Online_Cancel();
    int r = NpUdp_Join(&s_on.udp, ip, port, &s_on.tr);
    if (r != 0) return r;
    return StartSession(0, local, probe, probe_user);
}

#ifdef MUGEN_EOS
int Online_Internet(int host, const NpMatchConfig *cfg, NpProbeFn probe, const NpTransport *tr)
{
    s_on.tr = *tr;
    int result = StartSession(host, cfg, probe, NULL);
    s_on.np.auto_delay = host;
    return result;
}
#endif

NpSession *Online_Selection(void) { return &s_on.np; }

int Online_Poll(void)
{
    if (!s_on.np_ready) return NP_IDLE;
    Np_Update(&s_on.np, Now());
    return (int)s_on.np.state;
}

int Online_Ready(OnlineMatchInfo *out)
{
    const NpMatchConfig *c;
    if (!s_on.np_ready || s_on.np.state != NP_PLAYING) return 0;
    c = &s_on.np.cfg;
    memcpy(out->char_name, c->char_name, sizeof(out->char_name));
    memcpy(out->stage, c->stage, sizeof(out->stage));
    out->pal[0] = c->pal[0]; out->pal[1] = c->pal[1];
    out->seed = c->seed; out->rounds = c->rounds; out->is_host = (uint8_t)s_on.np.is_host;
    return 1;
}

void Online_Cancel(void)
{
    if (s_on.np_ready) Np_Close(&s_on.np);
    Online_MatchEnded();
    if (s_on.udp) NpUdp_Close(s_on.udp);
#ifdef MUGEN_EOS
    EosRoom_Close(Now());
#endif
    memset(&s_on, 0, sizeof(s_on));
}

/* ---------------------------------------------------------------- fight phase */

static size_t CbSize(void *u) { (void)u; return s_on.state_cap; }
static size_t CbSave(void *u, void *b, size_t capacity)
{
    (void)u;
    size_t written = 0;
    if (s_on.snapshot_error) return 0;
    int result = OnlineState_SaveSized(b, capacity, &written);
    if (result != ONLINE_STATE_OVERFLOW || capacity == s_on.state_cap)
        s_on.snapshot_error = result;
    return written;
}
static int CbLoad(void *u, const void *b, size_t size)
{
    (void)u;
    if (!s_on.snapshot_error) s_on.snapshot_error = OnlineState_Load(b, size);
    return s_on.snapshot_error == ONLINE_STATE_OK;
}
/* Per-frame record for the desync log. The hash is filled only on the frames that are hashed. */
static FightTrace *TraceFrame(void)
{
    GameVars *g = g_game;
    unsigned frame = g->frames - 1; /* CbStep has already advanced the counter */
    FightTrace *t = &s_on.trace[frame % RB_HASH_CAP];
    *t = (FightTrace){.frame = frame, .rng = (unsigned)g->match_rng,
                      .round = g->round_no, .phase = g->round_state, .clock = g->round_state_time,
                      .fade = g->fade.ticks};
    for (int i = 0; i < 2; i++) {
        Player *p = g->players[i + 1];
        if (!p) continue;
        t->side[i].input = s_on.cur[i];
        t->side[i].state = p->state_no;
        t->side[i].time = p->state_time;
        t->side[i].life = p->life;
        t->side[i].power = p->power;
        t->side[i].last_hit = p->hit_ids ? p->hit_ids[2 - i] : -1;
    }
    return t;
}

static uint32_t CbHash(void *u)
{
    (void)u;
    FightTrace *t = TraceFrame();
    t->hash = OnlineState_Hash();
    return t->hash;
}

/* Every five seconds of a fight: how long the netcode phases take on this device. Look for "Online perf" in the log.
 * step includes replays; advance is one whole tick (save + step + hash, plus the rollback when there is one). */
static void LogPerf(uint32_t now)
{
    RbPerf p;
    static const char *names[RB_PERF_COUNT] = {"save", "load", "step", "hash", "advance"};
    char line[320];
    int n = 0;
    s_on.perf_log_at = now;
    Rb_PerfTake(&s_on.rb, &p);
    if (!p.count[RB_PERF_ADVANCE]) return;
    for (int i = 0; i < RB_PERF_COUNT && n < (int)sizeof(line); ++i) {
        if (!p.count[i]) continue;
        n += snprintf(line + n, sizeof(line) - (size_t)n, " %s=%u/%u/%ux", names[i],
                      (unsigned)(p.total_us[i] / p.count[i]), p.max_us[i], p.count[i]);
    }
    Log_Printf("Online perf (avg/max us, calls):%s over16ms=%u snapshots=%zuKB players=%d rollbacks=%u replayed=%u\n",
               line, p.over_budget, Rb_MemoryBytes(&s_on.rb) / 1024, g_game->player_slots,
               s_on.rb.stats.rollbacks, s_on.rb.stats.frames_replayed);
}

static void LogDesync(void)
{
    const NpSession *np = &s_on.np;
    if (np->state != NP_DESYNC || np->desync_frame < 0) return;
    unsigned end = (unsigned)np->desync_frame;
    Log_Printf("Online: %s session=%u desync=%u last_match=%d reason=%s (input/state/time/life/power/last_hit)\n",
               np->is_host ? "host" : "guest", np->session_id, end, np->desync_after,
               np->desync_reason ? np->desync_reason : "checkpoint mismatch");
    for (unsigned age = NP_CHECKPOINT_EVERY; age > 0; age--) {
        if (age > end + 1) continue;
        unsigned frame = end + 1 - age;
        const FightTrace *t = &s_on.trace[frame % RB_HASH_CAP];
        if (t->frame != frame) continue;
        Log_Printf("Online trace: f=%u hash=%08x rng=%08x round=%d phase=%d time=%d fade=%d "
                   "P1=%x/%d/%d/%d/%d/%d P2=%x/%d/%d/%d/%d/%d\n",
                   frame, t->hash, t->rng, t->round, t->phase, t->clock, t->fade,
                   t->side[0].input, t->side[0].state, t->side[0].time, t->side[0].life,
                   t->side[0].power, t->side[0].last_hit,
                   t->side[1].input, t->side[1].state, t->side[1].time, t->side[1].life,
                   t->side[1].power, t->side[1].last_hit);
    }
}

static int TurnsChangingRound(void *user)
{
    (void)user;
    return g_game->round_state >= 3;
}

static int FightFinished(void *user)
{
    (void)user;
    return g_game->match_has_result && s_on.screen->fade_out && s_on.screen->fade_ticks <= 0;
}

static void CbStep(void *u, const RbInput in[RB_PLAYERS], int replay)
{
    GameVars *g = g_game;
    ScreenLoop *sc = s_on.screen;
    (void)u;
    if (s_on.snapshot_error) return;
    memcpy(s_on.cur, in, sizeof(*in) * s_on.rb.players);
    RbAudio_Begin(&g_onlineAudio, g->frames, replay);
    g->no_sounds = replay; /* Keep system and round announcements muted on replay. */
    if (g->round_reset_pending != 0) {
        Round_Reset();
        g = g_game;
        g->round_reset_pending = 0;
    }
    Fade_Update(&g->fade, g->defocus_paused == 0);
    int round = g->round_no;
    Game_Tick(sc);
    g = g_game;
    if (Np_Turns(s_on.np.cfg.mode) && g->round_no != round) {
        /* Team_ReloadMember replaced player objects. Never load an old
         * snapshot with pointers to a fighter that has been released. */
        s_on.rb.history_start = g->frames + 1;
    }
    if (!g->defocus_paused && !g->slow_counter) {
        Combo_Tick(1);
        Combo_Tick(2);
    }
#ifdef MUGEN_ANDROID_DIAG
    /* Reapply on ordinary rollback. For resync, replay the transient fault
     * away and keep the persistent one so a genuine mismatch remains. */
    if (s_on.diag_fault_frame >= 0 && g->frames == (unsigned)s_on.diag_fault_frame &&
        (s_on.diag_advancing || s_on.diag_persistent)) {
        g->match_rng ^= 1u;
    }
#endif
    g->frames++;
    sc->ticks++;
    sc->idle_ticks++;
    g_onlineAudio.current = NULL;
    g->no_sounds = 0;
    if (s_on.rb.hash_sparse && !RB_IS_CHECKPOINT_FRAME((int32_t)(g->frames - 1))) TraceFrame();
}

/* Run before Match_LoadAssets. Round_Reset enters the characters' state
 * 5900, which can already consume randomness and depend on frame parity. */
void Online_PrepareMatch(void)
{
    if (!s_on.active || s_on.prepared) return;
    GameVars *g = g_game;
    unsigned int seed = s_on.np.cfg.seed % 0x7ffffffeu + 1u;
    last_error[0] = 0;
    s_on.recent_depth = 0;
    s_on.input_queue = (OnlineInputQueue){0};
    s_on.depth_since = Now();
    s_on.pause_open = s_on.pause_cursor = s_on.quit_requested = 0;
    s_on.menu_blocked = 0;
    s_on.exit_hold_since = 0;
    /* Pause/SuperPause includes background flags as well as the timer.
     * Round_Reset clears the timer but the flags affect the checkpoint. */
    memset(g->pauses, 0, sizeof(g->pauses));
    g->pause_kind = -1;
    g->defocus_paused = 0;
    g->round_reset_pending = 0;
    g_pauseToggled = 0;
#ifdef MUGEN_ANDROID_DIAG
    s_on.diag_open = s_on.diag_cursor = 0;
    s_on.diag_fault_frame = -1;
    s_on.diag_persistent = s_on.diag_advancing = 0;
    s_on.diag_recovered_at = 0;
#endif
    memset(s_on.cur, 0, sizeof(s_on.cur));
    memset(s_on.trace, 0, sizeof(s_on.trace));
    s_on.menu_frames = g->frames;
    s_on.menu_rng = g->session_rng;
    s_on.previous_seed_arg = g->match_seed_arg;
    s_on.prepared = 1;
    g->frames = 0;
    g->session_rng = seed;
    g->match_seed_arg = (int)seed;
}

int Online_MatchLoaded(ScreenLoop *screen)
{
    RbCallbacks cb;
    GameVars *g = g_game;
    int i;

    if (!s_on.prepared || !s_on.np_ready || s_on.np.state != NP_PLAYING || !g->match_loaded) {
        Log_Printf("Online: could not start the match (network state %d, assets loaded %d).\n",
                   s_on.np.state, g->match_loaded);
        return 0;
    }
    Online_CampaignLife(0);
    s_on.screen = screen;
    for (i = 1; i <= MUGEN_MAIN_PLAYERS; i++) {          /* clear previous match inputs */
        Player *p = g->players[i];
        if (p != NULL) { memset(p->input.keys, 0, sizeof(p->input.keys)); }
    }
    OnlineState_SetScreen(screen);
    s_on.state_cap = OnlineState_Reserve();
    cb.user = NULL; cb.state_size = CbSize; cb.save = CbSave; cb.load = CbLoad; cb.step = CbStep; cb.hash = CbHash;
    if (Rb_InitGroup(&s_on.rb, &cb, s_on.np.group.count ? s_on.np.group.seat : s_on.local_side,
                     s_on.np.group.count ? s_on.np.group.count : 2, s_on.np.cfg.max_prediction ? s_on.np.cfg.max_prediction : ONLINE_MAX_PREDICTION,
                s_on.np.cfg.delay) != RB_OK) {
        Log_Printf("Online: could not allocate rollback history (%zu bytes per snapshot).\n", s_on.state_cap);
        return 0;
    }
    memset(&g_onlineAudio, 0, sizeof(g_onlineAudio));
    s_on.rb.finished = FightFinished;
    if (Np_Turns(s_on.np.cfg.mode)) s_on.rb.needs_confirmed = TurnsChangingRound;
    s_on.rb.hash_sparse = 1;
    s_on.rb.delta_snapshots = 1;
    s_on.rb.clock_us = NowUs;
    s_on.perf_log_at = Now();
    if (s_on.np.is_host) s_on.rb.export_state = OnlineState_Export;
    else s_on.rb.import_state = OnlineState_Import;
    Np_Attach(&s_on.np, &s_on.rb, Now());
    s_on.rb_ready = 1;
    g_androidFightFlags = 1;
    return 1;
}

static int OnlineMenuInput(ScreenLoop *screen, RbInput *held)
{
    int was_open = s_on.pause_open;
#ifdef MUGEN_ANDROID_DIAG
    was_open |= s_on.diag_open;
    if (s_on.diag_open) DebugMenu_Input(screen);
    else
#endif
    if (screen->key == SDLK_PAUSE) {
        s_on.pause_open = !s_on.pause_open;
        s_on.pause_cursor = 0;
        g_pauseToggled = 0;
    } else if (s_on.pause_open) {
        int action = PauseMenu_Action(screen->key_code);
        if (action == PMA_UP || action == PMA_DOWN) s_on.pause_cursor ^= 1;
        else if (action == PMA_BACK || screen->key == SDLK_ESCAPE) s_on.pause_open = 0;
        else if (action == PMA_OK) {
            s_on.pause_open = 0;
            if (s_on.pause_cursor) {
                s_on.quit_requested = 1;
                Np_Close(&s_on.np);
                screen->done = 1;
                return 0;
            }
        }
#ifdef MUGEN_ANDROID_DIAG
        else if ((screen->input & SCREEN_IN_Z) || screen->key == SDLK_F7) {
            s_on.pause_open = 0;
            s_on.diag_open = 1;
        }
#endif
    }
    int open = s_on.pause_open;
#ifdef MUGEN_ANDROID_DIAG
    open |= s_on.diag_open;
#endif
    g_androidFightFlags = 1 | (open ? 16 : 0);
    s_on.menu_blocked &= *held;
    if (was_open || open) {
        s_on.menu_blocked |= *held;
        s_on.input_queue = (OnlineInputQueue){0};
    }
    *held &= ~s_on.menu_blocked;
    return 1;
}

int Online_QuitRequested(void) { return s_on.quit_requested; }

void Online_DrawPauseMenu(void)
{
    if (s_on.np.state != NP_PLAYING) return;
#ifdef MUGEN_ANDROID_DIAG
    if (s_on.diag_open) { Online_DrawDebugMenu(); return; }
#endif
    if (!s_on.pause_open) return;
    PausePanel panel = { PANEL_PAUSE, 2, s_on.pause_cursor, NULL, { "Resume", "Quit" } };
    PauseMenu_DrawPanel(&panel);
}

void Online_Frame(ScreenLoop *screen)
{
    if (!s_on.rb_ready) return;
    s_on.screen = screen;
    RbInput held = (RbInput)Input_HeldMask(g_game->input_keys[0]);
    if (s_on.np.state == NP_PLAYING) {
        if (!OnlineMenuInput(screen, &held)) return;
        int ready = Rb_NeedsLocal(&s_on.rb);
        if (!s_on.np.peer_ts_valid || s_on.np.stalled || s_on.np.resyncing) {
            s_on.input_queue = (OnlineInputQueue){.last = held};
            if (ready) Rb_AddLocal(&s_on.rb, held);
        } else {
            RbInput sampled = OnlineInput_Sample(&s_on.input_queue, held, ready);
            if (ready) Rb_AddLocal(&s_on.rb, sampled);
        }
    }
    uint32_t now = Now();
    unsigned attempts = s_on.np.resync_attempts;
    unsigned recovered = s_on.np.resync_successes;
    Np_Update(&s_on.np, now);
#ifdef MUGEN_ANDROID_DIAG
    if (s_on.np.resync_successes != recovered) {
        s_on.diag_recovered_at = now;
        if (s_on.diag_fault_frame <= s_on.np.recovery_frame) s_on.diag_fault_frame = -1;
    }
#endif
    if (s_on.np.resync_attempts != attempts || s_on.np.resync_successes != recovered)
        Log_Printf("Online: resync base=%d frame=%d attempts=%u recovered=%u host=%u.\n",
                   s_on.np.recovery_base, s_on.np.recovery_frame,
                   s_on.np.resync_attempts, s_on.np.resync_successes, s_on.np.host_recoveries);
    if (s_on.np.resyncing && s_on.np.state == NP_PLAYING && !s_on.snapshot_error) return;
    if (s_on.np.state == NP_PLAYING && !s_on.snapshot_error) {
        if (s_on.np.stalled && (held & (1u << KEY_START))) {
            if (!s_on.exit_hold_since) s_on.exit_hold_since = now;
            if (now - s_on.exit_hold_since >= 2000u) {
                Np_Close(&s_on.np);
                screen->done = 1;
                return;
            }
        } else {
            s_on.exit_hold_since = 0;
        }
        unsigned before = s_on.rb.stats.frames_replayed;
        /* The first input packet confirms the peer finished loading. */
        int pace = !s_on.np.group.count && s_on.np.stats.connection && Np_ShouldPace(&s_on.np);
        if (s_on.np.peer_ts_valid && !pace) {
#ifdef MUGEN_ANDROID_DIAG
            s_on.diag_advancing = 1;
#endif
            if (Rb_Advance(&s_on.rb) == RB_ERR_SNAPSHOT && !s_on.snapshot_error)
                s_on.snapshot_error = RB_ERR_SNAPSHOT;
#ifdef MUGEN_ANDROID_DIAG
            s_on.diag_advancing = 0;
#endif
        }
        if (now - s_on.perf_log_at >= 5000u) LogPerf(now);
        unsigned depth = s_on.rb.stats.frames_replayed - before;
        if (now - s_on.depth_since >= 1000) {
            s_on.depth_since = now;
            s_on.recent_depth = 0;
        }
        if (depth > s_on.recent_depth) s_on.recent_depth = depth;
        if (!s_on.snapshot_error) return;
    }
    if (!screen->done) {
        error_time = now;
        if (s_on.np.state == NP_DESYNC)
            snprintf(last_error, sizeof(last_error), "ONLINE DESYNC - FRAME %d", s_on.np.desync_frame);
        else if (s_on.snapshot_error)
            snprintf(last_error, sizeof(last_error), "ONLINE - ROLLBACK STATE ERROR");
        else if (s_on.np.disc_reason != NP_DISC_PEER_LEFT)
            snprintf(last_error, sizeof(last_error), "ONLINE - CONNECTION LOST");
        Log_Printf("Online: match stopped at frame %d (%s, reason %d, checkpoint %d, snapshot error %d).\n",
                   s_on.rb.frame, Np_StateText(&s_on.np), s_on.np.disc_reason,
                   s_on.np.desync_frame, s_on.snapshot_error);
    }
    screen->done = 1;
}

int Online_WaitingForPeer(void)
{
    return s_on.rb_ready && s_on.np.state == NP_PLAYING &&
           !s_on.np.peer_ts_valid && !s_on.snapshot_error;
}

int Online_CanLeave(void)
{
    if (!s_on.active || !s_on.rb_ready || s_on.np.state != NP_PLAYING || s_on.snapshot_error) return 1;
    return !s_on.np.resyncing && !s_on.np.recovery_wait_frame && NpGroup_Delivered(&s_on.np) && s_on.rb.confirmed >= s_on.rb.frame - 1;
}

void Online_FeedPlayers(void)
{
    GameVars *g = g_game;
    int mode = s_on.np.cfg.mode;
    int turns = Np_Turns(mode);
    int coop = mode >= NP_ARCADE_2;
    const NpLineup *layout = &s_on.np.lineup;
    int count = layout->active ? (coop ? Np_RosterSize(&s_on.np, 0) : 8) : s_on.rb.players;
    int controller[MUGEN_MAIN_PLAYERS + 1];
    for (int i = 0; i <= MUGEN_MAIN_PLAYERS; ++i) controller[i] = -1;
    for (int side = 0; side < (turns ? 2 : count); ++side) {
        int player = coop ? 1 + 2*side : 1 + side;
        int member = turns ? g->teams[side].cur_member : 0;
        int seat = Online_CommandSeat(mode, s_on.rb.players, side, member);
        if (layout->active) {
            int slot = turns ? 2*member + side : side;
            if (!Np_LineupHasSlot(&s_on.np, slot)) continue;
            seat = layout->control[slot];
        }
        if (player <= MUGEN_MAIN_PLAYERS && seat >= 0 && seat < s_on.rb.players)
            controller[player] = seat;
    }
    for (int i = g->players_first; i <= g->players_last; ++i) {
        Player *p = g->players[i];
        if (!p || !p->active || p->ai || p->no_keyctrl) continue;
        /* KeyCtrl helpers share the controller of their own root, just as
         * they share its keyboard bindings in a local fight. */
        int root = p->helper ? (p->root ? p->root->index : -1) : i;
        if (root < 1 || root > MUGEN_MAIN_PLAYERS || controller[root] < 0) continue;
        unsigned int want = s_on.cur[controller[root]];
        unsigned int diff = want ^ Input_BufHeldMask(&p->input);
        for (unsigned int key = KEY_JUMP; key <= KEY_START; ++key) {
            if (diff & (1u << key)) Round_FeedKey(p, key | ((want & (1u << key)) ? 0u : 0x10u));
        }
    }
}

void Online_ApplyMatchRules(void)
{
    Online_ApplyRules(g_game, &s_on.previous_rules, &s_on.np.cfg);
}

void Online_Arm(void)
{
    if (s_on.np_ready && s_on.np.state == NP_PLAYING) s_on.active = 1;
}

int Online_Active(void) { return s_on.active; }

void Online_MatchEnded(void)
{
    if (s_on.active) g_pauseToggled = 0;
    s_on.active = 0;
    if (s_on.rb_ready) {
        Online_CampaignLife(1);
        LogDesync();
        const NpStats *stats = &s_on.np.stats;
        Log_Printf("Online: peer_ping_ms=%d jitter_in_ms=%d jitter_out_ms=%d loss_in_pct=%d loss_out_pct=%d.\n",
                   stats->peer_rtt_ms, stats->inbound_jitter_ms, stats->outbound_jitter_ms,
                   stats->loss_pct, stats->outbound_loss_pct);
        Log_Printf("Online: %s frame=%d confirmed=%d checkpoint=%d desync=%d ping_ms=%d recent_loss_pct=%d rollbacks=%u replayed=%u peak_depth=%u stalls=%u delay=%d jitter_ms=%d recovered_sounds=%u pace_holds=%u.\n",
                   s_on.np.is_host ? "host" : "guest", s_on.rb.frame, s_on.rb.confirmed,
                   s_on.np.last_cp_checked, s_on.np.desync_frame, s_on.np.stats.rtt_ms,
                   s_on.np.stats.loss_pct, s_on.rb.stats.rollbacks, s_on.rb.stats.frames_replayed,
                   s_on.rb.stats.max_depth, s_on.rb.stats.stalls, s_on.rb.delay, s_on.np.stats.jitter_ms,
                   g_onlineAudio.recovered, s_on.np.pace_holds);
        size_t history = 0, payload = 0;
        for (int i = 0; i < RB_SNAP_RING; ++i) {
            history += s_on.rb.snap[i].capacity;
            payload += s_on.rb.snap[i].size;
        }
        Log_Printf("Online: rollback history=%zu bytes, saved=%zu bytes, scratch=%zu bytes, total=%zu bytes, delta=%d.\n",
                   history, payload, s_on.rb.state_size, Rb_MemoryBytes(&s_on.rb), s_on.rb.delta_snapshots);
        s_on.np.rb = NULL;
        Rb_Free(&s_on.rb);
        s_on.rb_ready = 0;
    }
    Online_RestoreRules(g_game, &s_on.previous_rules);
    OnlineState_SetScreen(NULL);
    if (s_on.prepared) {
        g_game->frames += s_on.menu_frames;
        g_game->session_rng = s_on.menu_rng;
        g_game->match_seed_arg = s_on.previous_seed_arg;
        s_on.prepared = 0;
    }
}

void Online_GetStats(int *rtt, unsigned *rb, unsigned *rp, int *conn, int *desync)
{
    if (rtt) *rtt = s_on.np.stats.rtt_ms;
    if (rb) *rb = s_on.rb_ready ? s_on.rb.stats.rollbacks : 0;
    if (rp) *rp = s_on.rb_ready ? s_on.rb.stats.frames_replayed : 0;
    if (conn) *conn = s_on.np.stats.connection;
    if (desync) *desync = s_on.np.state == NP_DESYNC ? s_on.np.desync_frame : -1;
}

const char *Online_StatusText(void)
{
    if (!s_on.np_ready) return "";
    if (s_on.np.state == NP_MISMATCH) {
        Np_ReasonText(s_on.np.mismatch, s_on.status, sizeof(s_on.status));
        size_t used = strlen(s_on.status);
        if (s_on.np.content_detail[0] && used + 4 < sizeof(s_on.status))
            snprintf(s_on.status + used, sizeof(s_on.status) - used, " [%s]", s_on.np.content_detail);
        return s_on.status;
    }
    return Np_StateText(&s_on.np);
}

/* The file that made the two devices incompatible, once known ("" until then). It is also logged once. */
const char *Online_ContentDetail(void)
{
    static char logged[CD_TEXT];
    if (!s_on.np_ready || s_on.np.state != NP_MISMATCH || !s_on.np.content_detail[0]) return "";
    if (strcmp(logged, s_on.np.content_detail)) {
        snprintf(logged, sizeof(logged), "%s", s_on.np.content_detail);
        Log_Printf("Online: content mismatch (mask 0x%x): %s\n", s_on.np.mismatch, logged);
    }
    return s_on.np.content_detail;
}

void Online_DrawDiagnostics(void)
{
    const NpSession *np = &s_on.np;
    if (!s_on.rb_ready || !np->peer_ts_valid) return;
    char ping[32] = "PING --", loss[32] = "LOSS --", rollback[32];
    const char *route = np->stats.connection == 1 ? "DIRECT" : np->stats.connection == 2 ? "RELAY" : "PING";
    if (np->stats.rtt_ms >= 0) snprintf(ping, sizeof(ping), "%s %d MS", route, np->stats.rtt_ms);
    if (np->stats.loss_pct >= 0) snprintf(loss, sizeof(loss), "LOSS %d PCT", np->stats.loss_pct);
    if (np->stats.connection)
        snprintf(rollback, sizeof(rollback), "RB %u  DLY %d", s_on.recent_depth, s_on.rb.delay);
    else
        snprintf(rollback, sizeof(rollback), "RB %u F", s_on.recent_depth);
    const char *sync = np->state == NP_DESYNC ? "DESYNC" :
                       np->state != NP_PLAYING || s_on.snapshot_error ? "ERROR" :
                       (np->resyncing || np->recovery_wait_frame) ? "RESYNCING" :
                       np->stalled || Now() - np->last_recv_ms > NP_STALL_WARN_MS ? "WAITING" :
                       np->last_cp_checked < 0 ? "CHECKING" : "SYNC OK";
    int warning = strcmp(sync, "SYNC OK") != 0;
#ifdef MUGEN_ANDROID_DIAG
    char totals[48];
    if (!warning && np->resync_successes) {
        int recent = Now() - s_on.diag_recovered_at < 2500u;
        snprintf(totals, sizeof(totals), recent ? "RESYNC OK %u" : "SYNC %u HOST %u",
                 np->resync_successes, np->host_recoveries);
        sync = totals;
    }
#endif
    if (np->stalled && np->state == NP_PLAYING && !np->resyncing)
        Font_DrawText("OPEN PAUSE MENU TO QUIT", g_game->font_medium, g_targetWidth / 2,
                      g_targetHeight / 3, FONT_ALIGN_CENTER, 0, 256, 256, 256);
    if (GlassHud_DrawNetwork(ping, loss, rollback, sync, warning)) return;
    int y = g_targetHeight / 5;
    Font_Printf(g_game->font_medium, g_targetWidth / 2, y, FONT_ALIGN_CENTER, 0,
                256, 256, 256, "%s  %s  %s  %s", ping, loss, rollback, sync);
}

void Online_DrawLastError(void)
{
    if (!last_error[0]) return;
    if (Now() - error_time > 8000) {
        last_error[0] = 0;
        return;
    }
    int x = g_targetWidth / 2, y = g_targetHeight - 24;
    g_gfxBlendRect(x - 160, y - 19, x + 160, y + 4, Video_MapRGB(6, 14, 36), 220, 36);
    Font_DrawText(last_error, g_game->font_medium, x, y, FONT_ALIGN_CENTER, 0, 256, 178, 72);
}

int Online_BeginRematch(void)
{
    return s_on.np_ready && !s_on.snapshot_error && Np_BeginRematch(&s_on.np, Now());
}

int Online_CoopActive(void)
{
    return Online_Active() && !Np_VotesForStage(s_on.np.cfg.mode);
}

int Online_RematchPoll(int choice)
{
    NpSession *np = &s_on.np;
    uint32_t now = Now();
    if (np->state == NP_REMATCH && choice) {
        int seat = np->group.count ? np->group.seat : !np->is_host;
        Np_RecordResultVote(np, seat, choice, np->next_match_hash);
        np->accepted = np->result_votes[seat] != NP_RESULT_WAIT;
    }
    Np_Update(np, now);
    if (np->state == NP_DESYNC) {
        LogDesync();
        error_time = now;
        snprintf(last_error, sizeof(last_error), "ONLINE DESYNC - FRAME %d", np->desync_frame);
    }
    return np->state;
}
