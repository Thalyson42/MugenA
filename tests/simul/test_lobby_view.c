/* Drive the same screen inputs as the Android pad, without the renderer. */
#include "mugen.h"
#include "lobby_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed at %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static int rejected;
static int Send(void *u, int id, const void *p, int len)
{
    CHECK(id == 1);
    rejected = id;
    return len;
}

static void Press(LobbyView *v, NpLobby *l, unsigned key)
{
    LobbyView_Input(v, l, key, 123);
}

/* Every stop in the C/Z cycle must also be reachable by D-pad alone. */
static void Reachable(NpLobby *l)
{
    unsigned keys[] = {SCREEN_IN_UP, SCREEN_IN_DOWN, SCREEN_IN_LEFT, SCREEN_IN_RIGHT};
    LobbyView v = {0};
    Press(&v, l, 0);
    int queue[32] = {v.focus}, n = 1;
    for (int i = 0; i < n; ++i) {
        for (int k = 0; k < 4; ++k) {
            LobbyView next = {.focus=queue[i]};
            Press(&next, l, keys[k]);
            int j = 0;
            while (j < n && next.focus != queue[j]) ++j;
            if (j == n) { CHECK(n < 32); queue[n++] = next.focus; }
        }
    }
    for (int i = 0; i < n; ++i) {
        Press(&v, l, SCREEN_IN_Z);
        int j = 0;
        while (j < n && v.focus != queue[j]) ++j;
        if (j == n) fprintf(stderr, "mode %d me %d unreachable focus %d\n",l->mode,l->me,v.focus);
        CHECK(j < n);
    }
    CHECK(v.focus == queue[0]);
}

static void EditCard(LobbyView *v, NpLobby *l)
{
    Press(v, l, SCREEN_IN_CONFIRM);
    CHECK(!!v->prompt == l->host);
    if (!l->host) return;
    Press(v, l, SCREEN_IN_RIGHT);
    Press(v, l, SCREEN_IN_CONFIRM);
    CHECK(!v->prompt);
}

static void Permissions(int host)
{
    NpLobby l = {.host=host, .me=!host, .mode=NP_SIMUL_2, .width=NP_VIEW_16_9,
                 .capacity=2, .limit=2, .delay=-1, .name={"HOST","GUEST"}, .nonce={11,22},
                 .routes.send=Send};
    LobbyView v = {0};
    Press(&v,&l,SCREEN_IN_UP); /* team header */
    Press(&v,&l,SCREEN_IN_UP); /* screen format */
    EditCard(&v,&l);
    CHECK(l.width == (host ? NP_VIEW_19_5_9 : NP_VIEW_16_9));
    Press(&v,&l,SCREEN_IN_RIGHT);
    EditCard(&v,&l);
    CHECK(l.delay == (host ? 0 : -1));
    Press(&v,&l,SCREEN_IN_LEFT);
    Press(&v,&l,SCREEN_IN_LEFT);
    EditCard(&v,&l);
    CHECK(l.mode == (host ? NP_TURNS : NP_SIMUL_2));
    Press(&v,&l,SCREEN_IN_DOWN);
    EditCard(&v,&l);
    CHECK(l.capacity == (host ? 3 : 2));
    Press(&v,&l,SCREEN_IN_DOWN);
    Press(&v,&l,SCREEN_IN_CONFIRM);
    CHECK(v.browsing);
    if (host) Press(&v,&l,SCREEN_IN_DOWN);
    Press(&v,&l,SCREEN_IN_CONFIRM);
    CHECK(!!v.prompt == host && !v.yes);
    if (host) {
        Press(&v,&l,SCREEN_IN_CONFIRM); /* NO */
        CHECK(!rejected && Lobby_Count(&l) == 2);
        Press(&v,&l,SCREEN_IN_CONFIRM);
        ++l.nonce[1]; /* a new occupant took the same route */
        Press(&v,&l,SCREEN_IN_RIGHT);
        CHECK(!v.prompt && !rejected);
        Press(&v,&l,SCREEN_IN_CONFIRM);
        Press(&v,&l,SCREEN_IN_RIGHT);
        Press(&v,&l,SCREEN_IN_CONFIRM);
        CHECK(rejected && Lobby_Count(&l) == 1);
    }
    Press(&v,&l,SCREEN_IN_BACK);
    CHECK(!v.browsing);
    l.slots[0] = l.me+1;
    Press(&v,&l,SCREEN_IN_CONFIRM);
    Press(&v,&l,SCREEN_IN_CONFIRM); /* JOIN LOBBY */
    CHECK(!v.browsing && l.phase == LOBBY_OPEN);
    if (host) CHECK(Lobby_Team(&l,0) < 0);
    else CHECK(l.action == 1 && l.target == -1);
}

int main(void)
{
    for (int mode = NP_SINGLE; mode <= NP_LAST_MODE; ++mode) {
        for (int me = 0; me < 2; ++me) {
            NpLobby l = {.host=!me, .me=me, .mode=mode, .name={"HOST","GUEST"}};
            /* Include gaps left by kicks and switches. */
            for (unsigned mask = 0; mask < (1u << Np_LobbySeats(mode)); ++mask) {
                int first = -1;
                for (int i = 0; i < Np_LobbySeats(mode); ++i) {
                    l.slots[i] = mask & (1u << i) ? LOBBY_CPU : 0;
                    if (l.slots[i] && first < 0) first = i;
                }
                Reachable(&l);
                if (first >= 0) {
                    l.slots[first] = me+1;
                    Reachable(&l);
                }
            }
        }
    }
    Permissions(0);
    Permissions(1);
    return 0;
}
