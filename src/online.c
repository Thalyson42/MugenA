/* Online 1v1 glue, see online.h. */
#include "mugen.h"
#include "online.h"
#include "online_state.h"
#include "rollback.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ONLINE_MAX_PREDICTION 8
#define ONLINE_DEFAULT_DELAY 1

static struct {
    int active;                 /* fight phase running with rollback */
    NpUdp *udp;
    NpTransport tr;
    NpSession np;
    int np_ready;
    RbSession rb;
    int rb_ready;
    ScreenLoop *screen;
    RbInput cur[RB_PLAYERS];    /* commands of the frame being simulated */
    size_t state_cap;
    int local_side;             /* 0 host = P1, 1 guest = P2 */
    int prepared;
    unsigned int menu_frames;
    unsigned long long menu_rng;
    int previous_seed_arg;
    int snapshot_error;
    char status[96];
} s_on;

/* Netplay deadlines and ping are in milliseconds. */
static uint32_t Now(void) { return (uint32_t)timeGetTime(); }

/* ---------------------------------------------------------------- menu phase */

int Online_LanHost(uint16_t port, const NpMatchConfig *cfg)
{
    Online_Cancel();
    if (NpUdp_Host(&s_on.udp, port, &s_on.tr) != 0) return -1;
    Np_Init(&s_on.np, &s_on.tr, 1);
    Np_HostStart(&s_on.np, cfg, (uint32_t)Now() | 1u);
    s_on.np_ready = 1;
    s_on.local_side = 0;
    return 0;
}

int Online_LanJoin(const char *ip, uint16_t port, const NpMatchConfig *local, NpProbeFn probe, void *probe_user)
{
    int r;
    Online_Cancel();
    r = NpUdp_Join(&s_on.udp, ip, port, &s_on.tr);
    if (r != 0) return r;
    Np_Init(&s_on.np, &s_on.tr, 0);
    Np_GuestStart(&s_on.np, local, probe, probe_user, Now());
    s_on.np_ready = 1;
    s_on.local_side = 1;
    return 0;
}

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
    memset(&s_on, 0, sizeof(s_on));
}

/* ---------------------------------------------------------------- fight phase */

static size_t CbSize(void *u) { (void)u; return s_on.state_cap; }
static void CbSave(void *u, void *b)
{
    (void)u;
    if (!s_on.snapshot_error) s_on.snapshot_error = OnlineState_Save(b, s_on.state_cap);
}
static void CbLoad(void *u, const void *b)
{
    (void)u;
    if (!s_on.snapshot_error) s_on.snapshot_error = OnlineState_Load(b, s_on.state_cap);
}
static uint32_t CbHash(void *u) { (void)u; return OnlineState_Hash(); }

static void CbStep(void *u, const RbInput in[RB_PLAYERS], int replay)
{
    GameVars *g = g_game;
    ScreenLoop *sc = s_on.screen;
    (void)u;
    if (s_on.snapshot_error) return;
    s_on.cur[0] = in[0];
    s_on.cur[1] = in[1];
    g->no_sounds = replay ? 1 : 0;      /* no sounds or other external effects while re-running frames */
    if (g->round_reset_pending != 0) {
        Round_Reset();
        g = g_game;
        g->round_reset_pending = 0;
    }
    Game_Tick(sc);
    g = g_game;
    if (!g->defocus_paused && !g->slow_counter) {
        Combo_Tick(1);
        Combo_Tick(2);
    }
    g->frames++;
    sc->ticks++;
    sc->idle_ticks++;
    g->no_sounds = 0;
}

/* Run before Match_LoadAssets. Round_Reset enters the characters' state
 * 5900, which can already consume randomness and depend on frame parity. */
void Online_PrepareMatch(void)
{
    if (!s_on.active || s_on.prepared) return;
    GameVars *g = g_game;
    unsigned int seed = s_on.np.cfg.seed % 0x7ffffffeu + 1u;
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
    s_on.screen = screen;
    for (i = 1; i <= 2; i++) {          /* start from an idle input on both sides */
        Player *p = g->players[i];
        if (p != NULL) { memset(p->input.keys, 0, sizeof(p->input.keys)); }
    }
    OnlineState_SetScreen(screen);
    s_on.state_cap = OnlineState_Reserve();
    cb.user = NULL; cb.state_size = CbSize; cb.save = CbSave; cb.load = CbLoad; cb.step = CbStep; cb.hash = CbHash;
    if (Rb_Init(&s_on.rb, &cb, s_on.local_side, s_on.np.cfg.max_prediction ? s_on.np.cfg.max_prediction : ONLINE_MAX_PREDICTION,
                s_on.np.cfg.delay) != RB_OK) {
        Log_Printf("Online: could not allocate rollback history (%zu bytes per snapshot).\n", s_on.state_cap);
        return 0;
    }
    Np_Attach(&s_on.np, &s_on.rb, Now());
    s_on.rb_ready = 1;
    return 1;
}

void Online_Frame(ScreenLoop *screen)
{
    if (!s_on.rb_ready) return;
    s_on.screen = screen;
    if (s_on.np.state == NP_PLAYING && Rb_NeedsLocal(&s_on.rb)) {
        Rb_AddLocal(&s_on.rb, (RbInput)Input_HeldMask(g_game->input_keys[0]));
    }
    Np_Update(&s_on.np, Now());
    if (s_on.np.state == NP_PLAYING && !s_on.snapshot_error) {
        /* The first input packet confirms the peer finished loading. */
        if (s_on.np.peer_ts_valid) Rb_Advance(&s_on.rb);
        if (!s_on.snapshot_error) return;
    }
    if (!screen->done) {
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
    return s_on.rb.confirmed >= s_on.rb.frame - 1;
}

void Online_FeedPlayers(void)
{
    GameVars *g = g_game;
    int side;

    for (side = 0; side < 2; side++) {
        Player *p = g->players[1 + side];
        unsigned int want, held, diff, i;
        if (p == NULL || !p->active) continue;
        want = s_on.cur[side];
        held = Input_BufHeldMask(&p->input);
        diff = want ^ held;
        for (i = 1; i < KEY_COUNT; i++) {
            if (diff & (1u << i)) {
                Round_FeedKey(p, i | ((want & (1u << i)) ? 0u : 0x10u));
            }
        }
    }
}

void Online_Arm(void)
{
    if (s_on.np_ready && s_on.np.state == NP_PLAYING) s_on.active = 1;
}

int Online_Active(void) { return s_on.active; }

void Online_MatchEnded(void)
{
    s_on.active = 0;
    if (s_on.rb_ready) {
        s_on.np.rb = NULL;
        Rb_Free(&s_on.rb);
        s_on.rb_ready = 0;
    }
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
        return s_on.status;
    }
    return Np_StateText(&s_on.np);
}
