/* Exercise the real UDP lobby and protocol over loopback, using a tiny
 * deterministic simulation whose hash depends on every device's controls. */
#include "netplay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { END = 320 };
typedef struct Sim { int players, frame; uint32_t hash; } Sim;
static NpSession peer[8];
static NpUdp *sock[8];
static RbSession rb[8];
static Sim sim[8];
static int dropped;
/* Resync scenarios, applied to guest 1: 0 none, 1 a one-off corruption (the replay repairs it), 2 a rule that
 * differs on every replay (the host sends its state), 3 the same, but the guest installs a wrong state,
 * 4 as 2 after a fighter change drops the old snapshots, 5 with reordered fragments,
 * 6 with a large, lossy 4v4 transfer. */
static int fault;
enum { GROUP_STATE = 12 };
static int state_words, state_batch, held_len, reordered;
static uint8_t held_state[NP_MAX_PACKET];
static unsigned packets;
static int Lose(void *user, int dest, const void *buf, int n)
{
    const uint8_t *bytes = buf;
    int state = fault >= 5 && n > 44 && bytes[3] == GROUP_STATE;
    if (state) CHECK(++state_batch <= NP_STATE_BURST);
    if (!(fault == 5 && state) && ++packets % 11 == 0) { ++dropped; return 0; }
    if (state && (held_len || (bytes[42] == 0 && bytes[43] == 0))) {
        if (!held_len) {
            memcpy(held_state, buf, (size_t)n);
            held_len = n;
            return 1;
        }
        int sent = NpUdp_Routes().send(user, dest, buf, n);
        NpUdp_Routes().send(user, dest, held_state, held_len);
        held_len = 0;
        ++reordered;
        return sent;
    }
    return NpUdp_Routes().send(user, dest, buf, n);
}

/* Naming the stage file that differs: guest 2 has another sprite file than the host. */
static CdManifest stage_files[8];
static int Enumerate(void *u, uint32_t mask, int index, int *kind, uint32_t *key, CdManifest *out, char *name)
{
    if (!(mask & NP_MM_STAGE) || index) return 0;
    *kind = CD_ENTITY_STAGE; *key = 7; *out = stage_files[*(int *)u];
    snprintf(name, 40, "stage kfm");
    return 1;
}
static int Build(void *u, int kind, uint32_t key, CdManifest *out, char *name)
{
    if (kind != CD_ENTITY_STAGE || key != 7) return 0;
    *out = stage_files[*(int *)u];
    snprintf(name, 40, "stage kfm");
    return 1;
}
static int hook_id[8];
static int Probe(void *u, const NpMatchConfig *cfg, NpMatchConfig *local)
{
    *local = *cfg;
    if (u) ++local->hash_stage;
    return 1;
}
static size_t Size(void *u) { (void)u; return sizeof(Sim); }
static size_t Save(void *u, void *p, size_t n)
{
    if (n < sizeof(Sim)) return 0;
    memcpy(p, u, sizeof(Sim));
    return sizeof(Sim);
}
static int Load(void *u, const void *p, size_t n)
{
    if (n != sizeof(Sim)) return 0;
    memcpy(u, p, n);
    return 1;
}
static uint32_t Hash(void *u) { return ((Sim *)u)->hash; }
static int Finished(void *u) { return ((Sim *)u)->frame >= END; }
static void Step(void *u, const RbInput *keys, int replay)
{
    (void)replay;
    Sim *v = u;
    for (int i = 0; i < v->players; ++i) v->hash = v->hash*16777619u ^ keys[i];
    ++v->frame;
    if (fault >= 2 && v == &sim[1] && v->frame == 101) v->hash ^= 0x77;
}
static int Export(void *u, uint32_t *w, int capacity)
{
    const Sim *v = u;
    if (capacity < state_words) return 0;
    w[0] = v->hash; w[1] = (uint32_t)v->frame;
    for (int i = 2; i < state_words; ++i) w[i] = (uint32_t)i ^ v->hash;
    return state_words;
}
static int Import(void *u, const uint32_t *w, int count)
{
    Sim *v = u;
    if (count != state_words) return 0;
    for (int i = 2; i < count; ++i) if (w[i] != ((uint32_t)i ^ w[0])) return 0;
    v->hash = w[0] + (fault == 3);      /* 3: a corrupt installation, which the hash check must catch */
    v->frame = (int)w[1];
    return 1;
}
static RbInput Key(int seat, int frame) { return 1 + 97*seat + 13*frame; }
static void Run(int mode, int players, int mismatch)
{
    state_words = fault == 6 ? 20000 : 300;
    state_batch = held_len = reordered = 0;
    uint32_t now = 100;
    NpMatchConfig cfg = { .mode = mode, .logical_width = NP_VIEW_19_5_9, .rounds = 2,
        .delay = players % 4, .max_prediction = 8, .team = {4,0,200}, .seed = 45 };
    for (int i = 0; i < players; ++i) {
        NpTransport tr;
        if (!i) CHECK(!NpUdp_Host(&sock[0], 0, &tr));
        else CHECK(!NpUdp_Join(&sock[i], "127.0.0.1", NpUdp_LocalPort(sock[0]), &tr));
        Np_Init(&peer[i], &tr, !i);
        peer[i].selection = 1;
        hook_id[i] = i;
        Cd_Clear(&stage_files[i]);
        Cd_Add(&stage_files[i], "def", "stages/kfm.def", 1, 1, 1);
        Cd_Add(&stage_files[i], "spr", "stages/kfm.sff", mismatch && i == 2 ? 99 : 2, 1, 1);
        Np_SetContentHooks(&peer[i], &(NpContentHooks){ Enumerate, Build, NULL, &hook_id[i] });
        if (!i) {
            Np_HostStart(&peer[0], &cfg, 999);
            NpRoutes routes = NpUdp_Routes();
            routes.send = Lose;
            NpGroup_Host(&peer[0], players, routes);
        } else Np_GuestStart(&peer[i], &cfg, Probe, mismatch && i == 2 ? &cfg : NULL, now);
    }
    for (int tick = 0; tick < 220; ++tick) {
        now += 17;
        for (int i = 0; i < players; ++i) {
            NpSession *s = &peer[i];
            Np_Update(s, now);
            if (s->state != NP_SELECT) continue;
            int seat = s->group.seat;
            CHECK(s->group.count == players && s->cfg.mode == mode && seat == i);
            NpPick *p = &s->group.picks[seat];
            p->selected = NpGroup_PickCount(s, seat)-1;
            for (int j = 0; j < p->selected; ++j) {
                p->previous[j] = 100+seat+j*10;
                p->colors[j] = 1;
            }
            p->fighter = 100+seat+p->selected*10;
            p->palette = p->locked = 1;
            if (Np_VotesForStage(mode)) p->vote = 20+seat;
            if (!i && NpGroup_Assemble(s)) Np_CommitSelection(s, now);
        }
        if (peer[0].state == NP_MISMATCH || peer[0].state == NP_PLAYING) break;
    }
    if (mismatch) {
        CHECK(peer[0].state == NP_MISMATCH && peer[0].mismatch == NP_MM_STAGE);
        for (int tick = 0; tick < 200; ++tick) {       /* the guest asks the host which file differs */
            now += 17;
            for (int i = 0; i < players; ++i) Np_Update(&peer[i], now);
        }
        printf("  group mismatch: host '%s' / guest 2 '%s'\n", peer[0].content_detail, peer[2].content_detail);
        CHECK(strstr(peer[0].content_detail, "kfm.sff") && strstr(peer[2].content_detail, "kfm.sff"));
        CHECK(!peer[1].content_detail[0]);
    } else {
        CHECK(peer[0].state == NP_PLAYING);
        for (int i = 0; i < players; ++i) {
            for (int j = 0; j < 2; ++j) {
                CHECK(peer[i].picks[j].selected+1 == Np_PickCount(mode,j));
                CHECK(peer[i].picks[j].fighter == peer[0].picks[j].fighter);
            }
            sim[i] = (Sim){ .players = players };
        }
        Sim expected = { .players = players };
        for (int f = 0; f < END; ++f) {
            RbInput keys[8] = {0};
            if (f >= cfg.delay)
                for (int j = 0; j < players; ++j) keys[j] = Key(j,f);
            Step(&expected, keys, 0);
        }
        int reselect = mode == NP_ARCADE_3, injected = 0, ended = 0, cut = 0;
        for (int tick = 0; tick < 1100; ++tick) {
            if (fault == 3 && ended) break;
            now += 17;
            state_batch = 0;
            int restarted = 0;
            for (int i = 0; i < players; ++i) {
                NpSession *s = &peer[i];
                if (i == 2 && tick >= 100 && tick < 130) continue;
                if (s->session_id == 1000) {
                    CHECK(s->state == (reselect ? NP_SELECT : NP_PLAYING));
                    ++restarted;
                    if (!i && !reselect) {
                        /* Host continues announcing START after loading. */
                        s->rb = &rb[0];
                    }
                    Np_Update(s, now);
                    continue;
                }
                if (s->state == NP_PLAYING && !s->rb) {
                    RbCallbacks cb = { &sim[i], Size, Save, Load, Step, Hash };
                    CHECK(!Rb_InitGroup(&rb[i], &cb, i, players, 8, cfg.delay));
                    rb[i].hash_sparse = 1;
                    rb[i].delta_snapshots = 1;
                    rb[i].finished = Finished;
                    if (fault) {
                        if (!i) rb[i].export_state = Export;
                        else rb[i].import_state = Import;
                    }
                    Np_Attach(s, &rb[i], now);
                }
                if (fault == 4 && !(cut & (1 << i)) && rb[i].frame >= 105) {
                    rb[i].history_start = rb[i].frame;      /* what a Turns fighter change does */
                    cut |= 1 << i;
                }
                if (fault == 1 && i == 1 && !injected && sim[1].frame == 100) {
                    sim[1].hash ^= 0x1234;      /* corrupt the live state once */
                    injected = 1;
                }
                if (s->rb && Rb_NeedsLocal(s->rb)) Rb_AddLocal(s->rb, Key(i, s->rb->next_local));
                Np_Update(s, now);
                if (fault == 3 && s->state == NP_DESYNC) { ++ended; continue; }
                CHECK(s->state != NP_DESYNC && s->state != NP_DISCONNECTED && s->state != NP_MISMATCH);
                if (!s->rb || !s->peer_ts_valid || s->resyncing) continue;
                CHECK(Rb_Advance(s->rb) >= 0);
                if (rb[i].confirmed+1 < END || !NpGroup_Delivered(s)) continue;
                CHECK(sim[i].hash == expected.hash && sim[i].frame == END);
                s->rb = NULL;
                CHECK(Np_BeginRematch(s, now));
                s->next_match_hash = 44;
                s->accepted = 1;
                s->reselect = reselect;
            }
            if (restarted == players) break;
        }
        if (fault == 3) {
            /* the wrong installation was refused: the match ends for the guest and the host */
            CHECK(peer[1].state == NP_DESYNC && !peer[1].resync_successes);
        } else {
            for (int i = 0; i < players; ++i) CHECK(peer[i].session_id == 1000);
        }
        if (fault >= 1 && fault != 3) {
            /* the host and the faulty guest recovered; the others never took part */
            CHECK(peer[0].resync_successes >= 1 && peer[1].resync_successes >= 1);
            CHECK(peer[0].host_recoveries == (fault >= 2) && peer[1].host_recoveries == (fault >= 2));
            for (int i = 2; i < players; ++i) CHECK(!peer[i].resync_attempts && !peer[i].resync_successes);
        }
        for (int i = 0; i < players; ++i) Rb_Free(&rb[i]);
    }
    for (int i = 0; i < players; ++i) NpUdp_Close(sock[i]);
}

/* A guest can back out before the room fills. A new endpoint must
 * reclaim that seat and the first guest must not remain in the mask. */
static void Waiting(void)
{
    uint32_t now = 1;
    NpMatchConfig cfg = { .mode = NP_SIMUL_2 };
    for (int i = 0; i < 3; ++i) {
        NpTransport tr;
        if (!i) {
            CHECK(!NpUdp_Host(&sock[i], 0, &tr));
            Np_Init(&peer[i], &tr, 1);
            Np_HostStart(&peer[i], &cfg, 555);
            NpGroup_Host(&peer[i], 4, NpUdp_Routes());
            continue;
        }
        CHECK(!NpUdp_Join(&sock[i], "127.0.0.1", NpUdp_LocalPort(sock[0]), &tr));
        Np_Init(&peer[i], &tr, 0);
        peer[i].selection = 1;
        Np_GuestStart(&peer[i], &cfg, Probe, NULL, now);
        for (int t = 0; t < 10; ++t) {
            now += 50;
            Np_Update(&peer[0], now);
            Np_Update(&peer[i], now);
        }
        CHECK(peer[i].group.seat == 1 && peer[0].group.members == 3);
        Np_Close(&peer[i]);
        Np_Update(&peer[0], now+1);
        CHECK(peer[0].group.members == 1 && peer[0].state == NP_HOST_WAITING);
    }
    for (int i = 0; i < 3; ++i) NpUdp_Close(sock[i]);
}

int main(void)
{
    Waiting();
    Run(NP_ARCADE_3,3,0);
    Run(NP_SURVIVAL_4,4,0);
    Run(NP_SIMUL_3,5,0);
    Run(NP_TURNS_3,6,0);
    Run(NP_TURNS_4,7,0);
    Run(NP_SIMUL_4,8,0);
    Run(NP_SIMUL_2,4,1);
    for (fault = 1; fault <= 4; ++fault) Run(NP_SIMUL_3, 5, 0);
    for (; fault <= 6; ++fault) {
        Run(NP_SIMUL_4, 8, 0);
        CHECK(reordered > 0);
    }
    fault = 0;
    CHECK(dropped > 0);
    puts("Group UDP, selection, rollback, rematch, reselect, mismatch OK");
    return 0;
}
