/* Real loopback datagrams, including sparse routes, late joins and lost
 * room snapshots. No Android or Epic service required. */
#include "net_lobby.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static NpLobby room[9];
static NpSession np[9];
static NpUdp *sock[9];
static uint32_t now = 222;
static unsigned seq;

static int Send(void *u, int id, const void *buf, int len)
{
    if (++seq % 11 == 0) return 0;
    return NpUdp_Routes().send(u, id, buf, len);
}

static int Probe(void *u, const NpMatchConfig *host, NpMatchConfig *local)
{
    (void)u;
    *local = *host;
    return 1;
}

static void Open(int i, int mode, int cap)
{
    NpMatchConfig cfg = {.mode = mode, .rounds = 2, .logical_width = NP_VIEW_16_9,
        .max_prediction = 8, .delay = 3, .seed = 11, .team = {4,0,200}};
    NpTransport tr;
    NpRoutes routes = NpUdp_Routes();
    routes.send = Send;
    if (i) CHECK(!NpUdp_Join(&sock[i], "127.0.0.1", NpUdp_LocalPort(sock[0]), &tr));
    else CHECK(!NpUdp_Host(&sock[i], 0, &tr));
    Np_Init(&np[i], &tr, !i);
    if (i) Np_GuestInit(&np[i], &cfg, Probe, NULL, now);
    else Np_HostStart(&np[i], &cfg, 778);
    char name[17];
    snprintf(name, sizeof(name), "P%d", i);
    Lobby_Init(&room[i], &np[i], routes, name, cap, now+i, now);
}

static void Pump(int frames)
{
    while (frames--) {
        now += 17;
        for (int i = 0; i < 9; ++i) {
            if (!sock[i]) continue;
            if (room[i].phase == LOBBY_PLAY) Np_Update(&np[i], now);
            else Lobby_Update(&room[i], &np[i], now);
        }
    }
}

static void Close(void)
{
    for (int i = 0; i < 9; ++i) {
        NpUdp_Close(sock[i]);
        sock[i] = NULL;
    }
}

static RbSession rb[9];
typedef struct { int players; uint32_t hash; } Fight;
static Fight sim[9];
static size_t Size(void *u) { (void)u; return sizeof(Fight); }
static size_t Save(void *u, void *b, size_t n)
{
    CHECK(n >= sizeof(Fight));
    memcpy(b, u, sizeof(Fight));
    return sizeof(Fight);
}
static int Load(void *u, const void *b, size_t n)
{
    CHECK(n == sizeof(Fight));
    memcpy(u,b,n);
    return 1;
}
static uint32_t Hash(void *u) { return ((Fight *)u)->hash; }
static void Step(void *u, const RbInput *keys, int replay)
{
    Fight *f = u;
    (void)replay;
    for (int i = 0; i < f->players; ++i) f->hash = f->hash*31u + keys[i];
}

static void Inputs(int humans)
{
    for (int i = 0; i < 9; ++i) {
        if (!sock[i] || room[i].phase != LOBBY_PLAY) continue;
        sim[i] = (Fight){humans,0};
        RbCallbacks cb = {&sim[i],Size,Save,Load,Step,Hash};
        int seat = np[i].group.count ? np[i].group.seat : !!i;
        CHECK(!Rb_InitGroup(&rb[i],&cb,seat,humans,8,np[i].cfg.delay));
        rb[i].delta_snapshots = 1; rb[i].hash_sparse = 1;
        Np_Attach(&np[i], &rb[i], now);
    }
    for (int t = 0; t < 165; ++t) {
        for (int i = 0; i < 9; ++i) {
            if (!sock[i] || room[i].phase != LOBBY_PLAY) continue;
            if (Rb_NeedsLocal(&rb[i])) Rb_AddLocal(&rb[i], 133*rb[i].local+rb[i].next_local);
        }
        Pump(1);
        for (int i = 0; i < 9; ++i) {
            if (!sock[i] || room[i].phase != LOBBY_PLAY) continue;
            CHECK(np[i].state == NP_PLAYING);
            if (np[i].peer_ts_valid) CHECK(Rb_Advance(&rb[i]) >= 0);
        }
    }
    uint32_t reference;
    CHECK(Rb_FrameHash(&rb[0],95,&reference));
    for (int i = 0; i < 9; ++i) {
        if (!sock[i] || room[i].phase != LOBBY_PLAY) continue;
        uint32_t hash;
        CHECK(rb[i].confirmed >= 95 && Rb_FrameHash(&rb[i],95,&hash) && hash == reference);
        Rb_Free(&rb[i]);
        np[i].rb = NULL;
    }
}

static void CommitPicks(void)
{
    Pump(50);
    CHECK(np->group.count ? NpGroup_Assemble(np) : Np_CanCommitSelection(np));
    Np_CommitSelection(np, now);
    Pump(60);
    for (int i = 0; i < 9; ++i)
        if (sock[i] && room[i].phase == LOBBY_PLAY) CHECK(np[i].state == NP_PLAYING);
    Inputs(Lobby_Count(room));
}

static void Play(void)
{
    CHECK(Lobby_Start(room));
    CHECK(!Lobby_SetFormat(room, NP_VIEW_4_3) && !Lobby_SetDelay(room, 0) &&
          !Lobby_SetLimit(room, room->capacity));
    Pump(60);
    int humans = Lobby_Count(room);
    for (int i = 0; i < 9; ++i) {
        if (!sock[i] || room[i].phase > LOBBY_PLAY) continue;
        NpSession *s = &np[i];
        CHECK(room[i].phase == LOBBY_PLAY && s->state == NP_SELECT);
        CHECK(!memcmp(&s->lineup, &np[0].lineup, sizeof(s->lineup)));
        CHECK(s->cfg.mode == room->mode && s->cfg.logical_width == room->width);
        CHECK(s->auto_delay == (!i && room->delay < 0));
        if (room->delay >= 0) CHECK(s->cfg.delay == room->delay);
        int seat = s->group.count ? s->group.seat : !!i;
        for (int j = seat; j <= (humans == 1 ? 1 : seat); ++j) {
            NpPick *p = s->group.count ? &s->group.picks[j] : &s->picks[j];
            int count = NpGroup_PickCount(s, j);
            if (humans == 1 && j == 1 && !count) continue;
            CHECK(count >= 1 && count <= 4);
            p->selected = count-1;
            for (int k = 0; k < count-1; ++k) {
                p->previous[k] = 100+j+10*k;
                p->colors[k] = 1;
            }
            p->fighter = 100+j+10*(count-1);
            p->palette = p->locked = 1;
            if (Np_VotesForStage(s->cfg.mode)) p->vote = 33;
        }
    }
    CommitPicks();
}

static void Settings(void)
{
    Open(0, NP_SINGLE, 2);
    Open(1, NP_SINGLE, 2);
    Pump(25);
    CHECK(!Lobby_SetFormat(room+1, NP_VIEW_4_3) && !Lobby_SetLimit(room+1, 2));
    CHECK(!Lobby_SetDelay(room+1, 0) && !Lobby_SetDelay(room, -2) && !Lobby_SetDelay(room, 9));
    CHECK(!Lobby_SetFormat(room, 123) && !Lobby_SetLimit(room, 1) && !Lobby_SetLimit(room, 3));
    CHECK(Lobby_Mode(room, NP_SIMUL_2) && Lobby_SetLimit(room, 4));
    CHECK(Lobby_SetFormat(room, NP_VIEW_4_3) && Lobby_SetDelay(room, -1));
    Pump(25);
    CHECK(room[1].capacity == 4 && room[1].width == NP_VIEW_4_3 && room[1].delay == -1);
    Open(2, NP_SINGLE, 2);
    Pump(25);
    CHECK(room[2].capacity == 4 && room[2].delay == -1 && room[2].mode == NP_SIMUL_2);
    CHECK(!Lobby_SetLimit(room, 2) && Lobby_SetLimit(room, 3));
    CHECK(Lobby_SetDelay(room, 8));
    Pump(25);
    CHECK(room[2].capacity == 3 && room[1].delay == 8);
    Open(3, NP_SINGLE, 2);
    Pump(25);
    CHECK(room[3].phase == LOBBY_FULL);
    CHECK(Lobby_Join(room, 0) && Lobby_Join(room+1, 1) && Lobby_Join(room+2, 0));
    Pump(25);
    CHECK(Lobby_Join(room+2, -1));
    Pump(25);
    CHECK(Lobby_Team(room, 2) == -1 && Lobby_Count(room) == 3);
    CHECK(Lobby_Join(room+2, 0) && Lobby_Bot(room, 1));
    CHECK(Lobby_SetFormat(room, NP_VIEW_19_5_9) && Lobby_SetDelay(room, 0));
    Pump(25);
    CHECK(room[1].width == NP_VIEW_19_5_9 && room[2].delay == 0);
    Play();
    Close();

    Open(0, NP_SINGLE, 2);
    Open(1, NP_SINGLE, 2);
    Pump(25);
    CHECK(Lobby_Join(room, 1) && Lobby_Join(room+1, 0));
    Pump(25);
    CHECK(Lobby_SetFormat(room, NP_VIEW_4_3) && Lobby_SetDelay(room, -1));
    Play();
    Close();
}

static void Membership(void)
{
    for (int i = 0; i < 4; ++i) Open(i, NP_SIMUL_4, 3);
    Pump(40);
    CHECK(Lobby_Count(room) == 3 && room[3].phase == LOBBY_FULL);
    CHECK(!Lobby_Mode(room, NP_SINGLE));
    CHECK(!Lobby_Mode(room+1, NP_SIMUL_2) && !Lobby_Bot(room+1, 1) && !Lobby_Start(room+1));
    CHECK(Lobby_Join(room, 0) && Lobby_Join(room+1, 1) && Lobby_Join(room+2, 0));
    Pump(25);
    CHECK(Lobby_Team(room, 2) == 0 && Lobby_Team(room+2, 1) == 1);
    CHECK(Lobby_Join(room+2, 1));
    Pump(25);
    CHECK(Lobby_Team(room, 2) == 1);
    CHECK(Lobby_Mode(room, NP_SIMUL_2));
    Pump(25);
    CHECK(room[2].mode == NP_SIMUL_2 && Lobby_Team(room+2,2) == -1);
    Lobby_Kick(room, 1);
    Pump(20);
    CHECK(room[1].phase == LOBBY_KICKED && Lobby_Count(room) == 2);
    Open(4, NP_SINGLE, 2);
    Pump(25);
    CHECK(room[4].me == 1 && !strcmp(room->name[1], "P4"));
    Lobby_Leave(room+4);
    Pump(20);
    CHECK(Lobby_Count(room) == 2 && !room->name[1][0]);
    CHECK(Lobby_Join(room, 1) && Lobby_Join(room+2, 0));
    Pump(25);
    CHECK(Lobby_Bot(room, 1) && Lobby_Bot(room, 0) && !Lobby_Bot(room, 1));
    CHECK(Lobby_Remove(room, 3) && Lobby_Ready(room) && Lobby_Bot(room, 1));
    Play();
    CHECK(np->lineup.control[0] == 1 && np->lineup.control[1] == 0 && np->lineup.control[2] == -1);
    Close();
}

static void Match(int mode, int n)
{
    int coop = mode >= NP_ARCADE_2;
    for (int i = 0; i < n; ++i) Open(i,mode,Np_LobbySeats(mode));
    Pump(90);
    CHECK(Lobby_Count(room) == n && !Lobby_Start(room));
    for (int i = 0; i < n; ++i) CHECK(Lobby_Join(&room[i],coop ? 0 : !(i&1)));
    Pump(30);
    for (int t = 0; t < 2; ++t) while (Lobby_Bot(room,t)) {}
    Play();
    CHECK(np->lineup.control[!coop] == 0);
    Close();
}

static void Uneven(int mode, int humans, int left, int right)
{
    const int coop = !Np_VotesForStage(mode);
    for (int i = 0; i < humans; ++i) Open(i, mode, Np_LobbySeats(mode));
    Pump(40);
    for (int i = 0; i < humans; ++i) CHECK(Lobby_Join(room+i, coop ? 0 : (i >= left)));
    Pump(30);
    while (Lobby_Fighters(room, 0) < left) CHECK(Lobby_Bot(room, 0));
    while (Lobby_Fighters(room, 1) < right) CHECK(Lobby_Bot(room, 1));
    CHECK(Lobby_SetFormat(room, NP_VIEW_20_9));
    if (coop) {
        CHECK(!Lobby_SetCpuCount(room, 1) && !Lobby_SetCpuCount(room, 5));
        if (humans > 1) CHECK(!Lobby_SetCpuCount(room+1, 4));
        CHECK(Lobby_SetCpuCount(room, right == 2 ? 3 : 2) && Lobby_Fighters(room, 0) == left);
        CHECK(Lobby_Fighters(room, 1) != right);
        CHECK(Lobby_SetCpuCount(room, right) && Lobby_Fighters(room, 0) == left);
    }
    Pump(25);
    Play();
    CHECK(Np_RosterSize(np, 0) == left && Np_RosterSize(np, 1) == right);
    CHECK(np->cfg.logical_width == NP_VIEW_20_9);
    for (int i = 0; i < humans; ++i) {
        CHECK(!memcmp(&np[i].lineup, &np->lineup, sizeof(np->lineup)));
        if (humans != 2) {
            for (int side = 0; side < 2; ++side) {
                int n = Np_GroupRosterCount(&np[i], side);
                CHECK(!n || (np[i].picks[side].locked && np[i].picks[side].selected + 1 == n));
            }
        }
    }
    Close();
}

static void BotPicks(void)
{
    Open(0, NP_SIMUL, 8);
    Open(1, NP_SIMUL, 8);
    Pump(40);
    CHECK(Lobby_Join(room, 0) && Lobby_Join(room+1, 0));
    Pump(30);
    for (int i = 0; i < 2; ++i) CHECK(Lobby_Bot(room, 0) && Lobby_Bot(room, 1));
    Play();
    CHECK(np->lineup.picker[4] == 0 && np->lineup.picker[6] == 1);
    CHECK(np->lineup.picker[1] == 0 && np->lineup.picker[3] == 1);
    CHECK(np->lineup.ordinal[4] == 1 && np->lineup.ordinal[6] == 1);
    CHECK(np->lineup.ordinal[1] == 2 && np->lineup.ordinal[3] == 2);
    CHECK(Np_PickerCount(np, NP_SIMUL, 0) == 3 && Np_PickerCount(np, NP_SIMUL, 1) == 3);
    /* An earlier pick also reserves its color for the same player's bot. */
    CHECK(Np_UsedPalettes(np, 0, 1, np->picks[0].previous[0], 0) == 1);
    Close();
}

static NpPick *OwnPick(int i)
{
    NpSession *s = &np[i];
    return s->group.count ? &s->group.picks[s->group.seat] : &s->picks[!!i];
}

static void Vote(int i, int choice)
{
    NpSession *s = &np[i];
    int seat = s->group.count ? s->group.seat : !!i;
    Np_RecordResultVote(s, seat, choice, s->next_match_hash);
    s->accepted = 1;
}

static void Results(int count)
{
    for (int i = 0; i < count; ++i) {
        CHECK(Np_BeginRematch(&np[i], now));
        if (!Np_VotesForStage(np[i].cfg.mode)) np[i].next_match_hash = 123;
    }
}

static void FinishReturn(int count)
{
    CHECK(np->state == NP_DISCONNECTED);
    Lobby_Reopen(room, np, now);
    for (int k = 0; k < 60; ++k) {
        Pump(1);
        for (int i = 1; i < count; ++i) {
            if (sock[i] && np[i].state != NP_IDLE && Lobby_WaitForReturn(&room[i], now))
                Lobby_Reopen(&room[i], &np[i], now);
        }
    }
}

static void RematchChoices(int count)
{
    int mode = count == 2 ? NP_SINGLE : NP_SIMUL;
    for (int i = 0; i < count; ++i) Open(i, mode, Np_LobbySeats(mode));
    Pump(40);
    for (int i = 0; i < count; ++i) CHECK(Lobby_Join(&room[i], i & 1));
    if (count == 1) CHECK(Lobby_Bot(room, 1));
    Pump(30);
    Play();

    uint32_t id = np->session_id, code = room->session, keys[8];
    int changer = count - 1;
    for (int i = 0; i < count; ++i) keys[i] = OwnPick(i)->fighter;
    Results(count);
    for (int i = 0; i < changer; ++i) Vote(i, NP_RESULT_CONTINUE);
    Pump(60);
    CHECK(np->state == NP_REMATCH);
    Vote(changer, NP_RESULT_CHARACTERS);
    Pump(60);
    for (int i = 0; i < count; ++i) {
        CHECK(np[i].state == NP_SELECT && np[i].session_id == id + 1);
        CHECK(np[i].reselect_mask == (1u << changer));
        CHECK(OwnPick(i)->locked && OwnPick(i)->fighter == keys[i] && !OwnPick(i)->vote);
        OwnPick(i)->vote = 33;
    }

    /* An identical character/color lock cannot commit, even if both sides
       voted for a stage before observing the other's lock. */
    if (count > 1) {
        NpPick *own = OwnPick(changer);
        own->fighter = keys[0];
        CHECK(!OwnPick(0)->selected && !own->selected);
        Pump(50);
        CHECK(!Np_SelectionColorsValid(np));
        CHECK(!(np->group.count ? NpGroup_Assemble(np) : Np_CanCommitSelection(np)));
        CHECK(Np_UsedPalettes(np, changer, 0, keys[0], 1) == 1);
        own->palette = 2;
        Pump(50);
        CHECK(Np_SelectionColorsValid(np));
    }
    CommitPicks();
    Results(count);
    Vote(changer, NP_RESULT_LOBBY);
    Pump(35);
    FinishReturn(count);
    for (int i = 0; i < count; ++i)
        CHECK(room[i].phase == LOBBY_OPEN && room[i].session == code && Lobby_Count(&room[i]) == count);
    Play();
    CHECK(np->session_id != id && np->session_id != id + 1);

    if (count == 2) {
        /* Drop the open state entirely and let the new launch tell the
           guest the room returned. The previous match ID stays retired. */
        Results(count);
        Vote(0, NP_RESULT_LOBBY);
        Pump(10);
        CHECK(np->state == NP_DISCONNECTED);
        Lobby_Reopen(room, np, now);
        CHECK(Lobby_Start(room));
        Pump(60);
        CHECK(room[1].phase == LOBBY_PLAY && np[1].state == NP_SELECT);
        for (int i = 0; i < 2; ++i)
            *OwnPick(i) = (NpPick){ .fighter = 100+i, .palette = 1, .locked = 1, .vote = 33 };
        CommitPicks();
    }

    if (count > 1) {
        Results(count);
        Vote(changer, NP_RESULT_MENU);
        Pump(35);
        FinishReturn(count);
        CHECK(Lobby_Count(room) == count-1);
        CHECK(room[changer].phase == LOBBY_CLOSED);
        if (count > 2) {
            NpUdp_Close(sock[changer]);
            sock[changer] = NULL;
            Play();
            Results(count - 1);
            Vote(0, NP_RESULT_MENU);
            Pump(35);
            FinishReturn(count - 1);
            CHECK(Lobby_Team(room, 0) == -1 && Lobby_Count(room) == count-1);
            CHECK(room[1].phase == LOBBY_OPEN && room[1].session == code);
        }
    }
    Close();
}

static void CoopResultDisconnect(void)
{
    for (int i = 0; i < 3; ++i) Open(i, NP_SURVIVAL_2, 4);
    Pump(40);
    for (int i = 0; i < 3; ++i) CHECK(Lobby_Join(&room[i], 0));
    Pump(30);
    Play();
    Results(3);
    Vote(0, NP_RESULT_CONTINUE);
    Vote(1, NP_RESULT_CONTINUE);
    Pump(60);
    CHECK(np->state == NP_REMATCH);
    Vote(2, NP_RESULT_CONTINUE);
    Pump(60);
    for (int i = 0; i < 3; ++i) CHECK(np[i].state == NP_PLAYING);
    Inputs(3);
    Results(3);
    NpUdp_Close(sock[2]);
    sock[2] = NULL;
    Pump(210);
    FinishReturn(3);
    CHECK(Lobby_Count(room) == 2 && Lobby_Count(room+1) == 2 && room[1].phase == LOBBY_OPEN);
    Close();
}

int main(void)
{
    CHECK(Lobby_NameValid("Player 01") && !Lobby_NameValid("   ") &&
          !Lobby_NameValid("01234567890123456") && !Lobby_NameValid("P1\nP2"));
    for (int i = 0; i < 9; ++i) Open(i,NP_SIMUL_4,8);
    Pump(70);
    CHECK(Lobby_Count(room) == 8 && room[8].phase == LOBBY_FULL);
    Close();
    Settings();
    Membership();
    BotPicks();
    RematchChoices(1);
    RematchChoices(2);
    RematchChoices(3);
    CoopResultDisconnect();
    Uneven(NP_SIMUL, 2, 1, 2);
    Uneven(NP_TURNS, 3, 2, 4);
    Uneven(NP_TURNS, 2, 1, 4);
    Uneven(NP_SIMUL, 1, 1, 4);
    Uneven(NP_ARCADE_4, 2, 2, 4);
    Uneven(NP_SURVIVAL_2, 3, 3, 2);
    Uneven(NP_ARCADE_3, 1, 1, 3);
    for (int mode = 1; mode <= NP_LAST_MODE; ++mode)
        for (int i = 1; i <= Np_LobbySeats(mode); ++i) Match(mode, i);
    puts("Lobby membership, CPU slots, team assignment and match launch OK");
    return 0;
}
