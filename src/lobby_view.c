/* One focus model for touch controls, gamepads and keyboard. Both the
 * member list and team rows target the same verified transport member. */
#include "mugen.h"
#include "motif_ui.h"
#include "lobby_view.h"
#include <stdio.h>
#include <stdlib.h>

enum { JOIN_LEFT = 1, JOIN_RIGHT, ADD_LEFT, ADD_RIGHT, SWITCH, MODE, START_MATCH,
       PLAYER = 10, BOT = 20 };
enum { ASK_EXIT = 1, ASK_KICK, ASK_MODE, ASK_REMOVE };
typedef struct Action {
    int id, x, y;
} Action;

static const int centers[] = {525, 1055};
static int Slot(int mode, int side, int k)
{
    return mode >= NP_ARCADE_2 ? k : 2*k + side;
}

static int SeatY(int mode, int k)
{
    return 278 + (4-Np_TeamSize(mode))*26 + k*52;
}

static int Actions(const NpLobby *l, Action *a)
{
    int n = 0, row = 0, mine = Lobby_Team(l, l->me);
    for (int id = 0; id < 8; ++id) {
        if (!l->name[id][0] || Lobby_Team(l, id) >= 0) continue;
        if (l->host && id) a[n++] = (Action){PLAYER+id, 160, 261+row*38};
        ++row;
    }
    for (int side = 0; side < (l->mode >= NP_ARCADE_2 ? 1 : 2); ++side) {
        int x = centers[side];
        for (int k = 0; k < Np_TeamSize(l->mode); ++k) {
            int slot = Slot(l->mode, side, k), v = l->slots[slot];
            if (l->host && v > 1)
                a[n++] = (Action){v == LOBBY_CPU ? BOT+slot : PLAYER+v-1, x, SeatY(l->mode,k)};
        }
        if (Lobby_Free(l, side) < 0) continue;
        if (mine < 0) a[n++] = (Action){JOIN_LEFT+side, x, 485};
        if (l->host) a[n++] = (Action){ADD_LEFT+side, x, 531};
    }
    if (mine >= 0 && Lobby_Free(l, 1-mine) >= 0) a[n++] = (Action){SWITCH, 790, 363};
    if (l->host) {
        a[n++] = (Action){MODE, centers[0], 612};
        a[n++] = (Action){START_MATCH, centers[1], 612};
    }
    return n;
}

static int Focus(const Action *a, int n, int id)
{
    for (int i = 0; i < n; ++i) if (a[i].id == id) return i;
    for (int i = 0; i < n; ++i) if (a[i].id == JOIN_LEFT || a[i].id == JOIN_RIGHT) return i;
    return 0;
}

static void Notice(LobbyView *v, const char *message, uint32_t now)
{
    v->note = message;
    v->note_until = now + 2400;
}

static void PromptInput(LobbyView *v, NpLobby *l, unsigned in, uint32_t now)
{
    int delta = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    if (v->prompt == ASK_KICK && v->target_nonce != l->nonce[v->target]) {
        v->prompt = 0;
        return;
    }
    if (in & SCREEN_IN_BACK) { v->prompt = 0; return; }
    if (v->prompt == ASK_MODE) {
        if (delta) {
            do v->proposed = 1 + (v->proposed-1+delta+NP_LAST_MODE)%NP_LAST_MODE;
            while (Np_Seats(v->proposed) < Lobby_Count(l));
        }
        if (in & SCREEN_IN_CONFIRM) {
            if (Lobby_Mode(l, v->proposed)) v->focus = JOIN_LEFT;
            else Notice(v, "NOT ENOUGH SEATS", now);
            v->prompt = 0;
        }
        return;
    }
    if (delta) v->yes = delta > 0;
    if (!(in & SCREEN_IN_CONFIRM)) return;
    if (v->yes) {
        if (v->prompt == ASK_KICK) Lobby_Kick(l, v->target);
        else if (v->prompt == ASK_REMOVE) Lobby_Remove(l, v->target);
        else Lobby_Leave(l);
    }
    v->prompt = 0;
}

void LobbyView_Input(LobbyView *v, NpLobby *l, unsigned in, uint32_t now)
{
    if (l->phase != LOBBY_OPEN || l->me < 0) return;
    if (v->prompt) { PromptInput(v, l, in, now); return; }
    int mine = Lobby_Team(l, l->me);
    if (in & SCREEN_IN_BACK) {
        if (mine >= 0) {
            Lobby_Join(l, -1);
            v->focus = JOIN_LEFT+mine;
        } else {
            v->prompt = ASK_EXIT;
            v->yes = 0;
        }
        return;
    }
    Action a[24];
    int n = Actions(l, a);
    if (!n) return;
    int index = Focus(a, n, v->focus);
    int dx = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    int dy = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
    int next = index, best = 100000;
    for (int i = 0; i < n; ++i) {
        int x = a[i].x - a[index].x, y = a[i].y - a[index].y;
        if (dx ? x*dx <= 0 : y*dy <= 0) continue;
        int score = dx ? abs(x)+2*abs(y) : abs(y)+3*abs(x);
        if (score < best) { best = score; next = i; }
    }
    if (in & SCREEN_IN_C) next = (index+n-1)%n;
    if (in & SCREEN_IN_Z) next = (index+1)%n;
    int id = v->focus = a[next].id;
    if (!(in & SCREEN_IN_CONFIRM)) return;
    v->yes = 0;
    v->note = NULL;
    if (id == MODE) {
        v->prompt = ASK_MODE;
        v->proposed = l->mode;
    } else if (id == START_MATCH) {
        if (!Lobby_Start(l)) Notice(v, "SEAT ALL PLAYERS AND FILL EMPTY SLOTS", now);
    } else if (id == SWITCH) Lobby_Join(l, 1-mine);
    else if (id == JOIN_LEFT || id == JOIN_RIGHT) {
        Lobby_Join(l, id-JOIN_LEFT);
        v->focus = ADD_LEFT+id-JOIN_LEFT;
    } else if (id == ADD_LEFT || id == ADD_RIGHT) {
        Lobby_Bot(l, id-ADD_LEFT);
        if (Lobby_Ready(l)) v->focus = START_MATCH;
    } else if (id >= BOT) {
        v->target = id-BOT;
        v->prompt = ASK_REMOVE;
    } else if (id >= PLAYER) {
        v->target = id-PLAYER;
        v->target_nonce = l->nonce[v->target];
        v->prompt = ASK_KICK;
    }
}

static void Button(const char *label, int x, int y, int active, float scale)
{
    if (g_motifOptions.enabled) MotifUI_Row(active ? 2 : 3, x-286*scale, y-50*scale, scale);
    LobbyText(label, x, y, (int)(385*scale), (int)(40*scale), active ? 1 : 0);
}

static void Prompt(const LobbyView *v, const NpLobby *l)
{
    if (g_motifOptions.enabled) MotifUI_Art(35, 1, 300, 220);
    else g_gfxFillRect(g_targetWidth/4, g_targetHeight/3, 3*g_targetWidth/4,
                       2*g_targetHeight/3, Video_MapRGB(6,14,36));
    if (v->prompt == ASK_MODE) {
        LobbyText("CHANGE MODE", 640, 291, 438, 33, 1);
        char mode[64];
        snprintf(mode, sizeof(mode), "<  %s  >", Lobby_ModeName(v->proposed));
        LobbyText(mode, 640, 351, 463, 36, 0);
        LobbyText("CHANGING MODE CLEARS TEAMS", 640, 410, 455, 23, 2);
    } else {
        const char *question = v->prompt == ASK_KICK ? "KICK PLAYER?" :
            v->prompt == ASK_REMOVE ? "REMOVE BOT?" : l->host ? "CLOSE LOBBY?" : "LEAVE LOBBY?";
        LobbyText(question, 640, 301, 433, 37, 1);
        if (v->prompt == ASK_KICK) LobbyText(l->name[v->target], 640, 350, 425, 32, 0);
        LobbyText("NO", 530, 399, 120, 34, v->yes ? 0 : 1);
        LobbyText("YES", 750, 399, 120, 34, v->yes ? 1 : 0);
    }
}

void LobbyView_Draw(const LobbyView *v, const NpLobby *l, uint32_t now)
{
    char text[80], players[16];
    Action a[24];
    int n = Actions(l, a), active = n ? a[Focus(a, n, v->focus)].id : 0;
    int mine = Lobby_Team(l, l->me), coop = l->mode >= NP_ARCADE_2;
    LobbyText("LOBBY", 640, 44, 440, 60, 1);
    snprintf(players, sizeof(players), "%d / %d", Lobby_Count(l), l->capacity);
    const char *titles[] = {"HOST", "MODE", "PLAYERS", "LOBBY CODE"};
    const char *values[] = {l->name[0], Lobby_ModeName(l->mode), players, v->code};
    for (int i = 0; i < 4; ++i) {
        int x = 172+312*i;
        if (g_motifOptions.enabled) MotifUI_LobbyPane(3, x-152, 82);
        LobbyText(titles[i], x, 108, 218, 19, 2);
        LobbyText(values[i], x, 136, 247, 29, i == 3 ? 1 : 0);
    }
    if (g_motifOptions.enabled) MotifUI_LobbyPane(0, 15, 175);
    LobbyText("IN LOBBY", 145, 210, 176, 30, 0);
    int row = 0;
    for (int i = 0; i < 8; ++i) {
        if (!l->name[i][0] || Lobby_Team(l, i) >= 0) continue;
        int y = 261 + row++*38;
        if (g_motifOptions.enabled && active == PLAYER+i) MotifUI_Row(2, 160-286*.45f, y-23, .45f);
        LobbyText(l->name[i], 160, y, 211, 23, active == PLAYER+i ? 1 : i == l->me ? 2 : 0);
    }
    if (!row) LobbyText("EMPTY", 160, 271, 184, 23, 2);
    for (int side = 0; side < 2; ++side) {
        int x = centers[side], auto_cpu = coop && side;
        if (g_motifOptions.enabled) MotifUI_LobbyPane(1+side, x-203, 175);
        LobbyText(side ? "TEAM 2" : "TEAM 1", x, 210, 222, 34, side+1);
        for (int k = 0; k < Np_TeamSize(l->mode); ++k) {
            int slot = Slot(l->mode, side, k);
            int id = auto_cpu ? LOBBY_CPU : l->slots[slot], y = SeatY(l->mode,k);
            int bot = id == LOBBY_CPU;
            int selected = !auto_cpu && id && active == (bot ? BOT+slot : PLAYER+id-1);
            if (id && g_motifOptions.enabled) MotifUI_Row(selected ? 2 : 3, x-286*.66f, y-33, .66f);
            if (bot) snprintf(text, sizeof(text), "CPU  %d", k+1);
            else if (id) snprintf(text, sizeof(text), "%s", l->name[id-1]);
            else snprintf(text, sizeof(text), "%s", Np_Turns(l->mode) && k ? "NEXT FIGHTER" : "OPEN");
            LobbyText(text, x, y, 231, id ? 25 : 21, selected ? 1 : id && id != l->me+1 ? 0 : 2);
            if (l->host && id > 1 && !auto_cpu) LobbyText("X", x-138, y, 24, 24, 1);
        }
        if (auto_cpu) LobbyText("CAMPAIGN CPU", x, 510, 266, 24, 2);
        if (Lobby_Free(l, side) < 0) continue;
        if (mine < 0) Button("JOIN TEAM", x, 485, active == JOIN_LEFT+side, .58f);
        if (l->host) Button("ADD BOT", x, 531, active == ADD_LEFT+side, .58f);
    }
    if (mine >= 0 && Lobby_Free(l,1-mine) >= 0) {
        if (g_motifOptions.enabled) MotifUI_LobbyPane(4+(active == SWITCH), 732, 317);
        LobbyText("SWITCH", 790, 426, 109, 22, active == SWITCH ? 1 : 0);
    }
    LobbyText(v->address, 160, 606, 285, 23, 2);
    if (l->host) {
        Button("CHANGE MODE", centers[0], 612, active == MODE, .76f);
        Button("START MATCH", centers[1], 612, active == START_MATCH, .76f);
    } else LobbyText("WAITING FOR HOST", 790, 608, 476, 29, 2);
    const char *note = l->phase == LOBBY_STARTING ? "SYNCING TEAMS" :
        v->note && (int32_t)(v->note_until-now) > 0 ? v->note :
        mine < 0 ? "C / Z  NAVIGATE     B  LEAVE LOBBY" : "C / Z  NAVIGATE     B  LEAVE TEAM";
    LobbyText(note, 640, 680, 716, 26, 0);
    if (g_motifOptions.enabled) MotifUI_MenuHints();
    if (v->prompt) {
        g_gfxBlendRect(0, 0, g_targetWidth-1, g_targetHeight-1, Video_MapRGB(4, 12, 30), 144, 112);
        Prompt(v,l);
    }
}
