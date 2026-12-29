/* One focus model for touch controls, gamepads and keyboard. Both the
 * member list and team rows target the same verified transport member. */
#include "mugen.h"
#include "motif_ui.h"
#include "lobby_view.h"
#include <stdio.h>
#include <stdlib.h>

enum { JOIN_LEFT = 1, JOIN_RIGHT, ADD_LEFT, ADD_RIGHT, SWITCH, START_MATCH,
       HOST_NAME, MODE, FORMAT, DELAY, CODE, PLAYERS, WAITING, TEAM_ONE, TEAM_TWO, CPU_NUMBER, SEAT };
enum { ASK_EXIT = 1, ASK_KICK, ASK_REMOVE, EDIT };
typedef struct Action {
    int id, x, y;
} Action;

const LobbyFormat lobby_formats[] = {
    {NP_VIEW_4_3, "4:3"},
    {NP_VIEW_16_9, "16:9"},
    {NP_VIEW_19_5_9, "19.5:9"},
    {NP_VIEW_20_9, "20:9"}
};

static const struct {
    const char *title;
    int x, y;
} cards[] = {
    [HOST_NAME] = {"HOST", 640, 64},
    [MODE] = {"MODE", 165, 154},
    [FORMAT] = {"SCREEN FORMAT", 480, 154},
    [DELAY] = {"DELAY", 795, 154},
    [CODE] = {"LOBBY CODE", 1110, 154},
    [PLAYERS] = {"PLAYERS", 165, 244}
};

enum { JOIN_Y = 515, BOT_Y = 562, START_Y = 647, MID = 790, TEAM_Y = 204, LIST_Y = 291 };
static const int centers[] = {525, 1055};
static int Slot(int mode, int side, int k)
{
    return mode >= NP_ARCADE_2 ? k : 2*k + side;
}

static int SeatY(int slots, int k)
{
    return TEAM_Y + 103 + (4-slots)*26 + k*52;
}

static int TeamCapacity(int mode)
{
    return mode >= NP_ARCADE_2 ? Np_LobbySeats(mode) : Np_TeamSize(mode);
}

static const int modes[] = {NP_SINGLE, NP_SIMUL, NP_TURNS, NP_ARCADE_2, NP_SURVIVAL_2};
enum { MODE_COUNT = sizeof(modes) / sizeof(*modes) };

static int ModeIndex(int mode)
{
    if (mode >= NP_SURVIVAL_2) return 4;
    if (mode >= NP_ARCADE_2) return 3;
    if (Np_Turns(mode)) return 2;
    return mode == NP_SINGLE ? 0 : 1;
}

/* Everyone can focus the same cards, headers and occupied seats. Authority
 * is checked on activation and again when committing a change. */
static int Actions(const NpLobby *l, Action *a)
{
    int n = 0, mine = Lobby_Team(l, l->me);
    for (int id = HOST_NAME; id <= PLAYERS; ++id)
        a[n++] = (Action){id, cards[id].x, cards[id].y};
    a[n++] = (Action){WAITING, 165, LIST_Y+157};
    for (int side = 0; side < 2; ++side) {
        int x = centers[side];
        a[n++] = (Action){TEAM_ONE+side, x, TEAM_Y+35};
        if (side && l->mode >= NP_ARCADE_2) {
            a[n++] = (Action){CPU_NUMBER, x, BOT_Y};
            continue;
        }
        int slots = TeamCapacity(l->mode);
        for (int k = 0; k < slots; ++k) {
            int slot = Slot(l->mode, side, k);
            if (l->slots[slot]) a[n++] = (Action){SEAT+slot, x, SeatY(slots,k)};
        }
        if (Lobby_Free(l, side) < 0) continue;
        if (mine < 0) a[n++] = (Action){JOIN_LEFT+side, x, JOIN_Y};
        if (l->host) a[n++] = (Action){ADD_LEFT+side, x, BOT_Y};
    }
    if (mine >= 0 && Lobby_Free(l, 1-mine) >= 0) a[n++] = (Action){SWITCH, MID, 392};
    a[n++] = (Action){START_MATCH, MID, START_Y};
    return n;
}

static int Focus(const Action *a, int n, int id)
{
    for (int i = 0; i < n; ++i) if (a[i].id == id) return i;
    for (int i = 0; i < n; ++i) if (a[i].id == JOIN_LEFT || a[i].id == JOIN_RIGHT) return i;
    return 0;
}

static int Navigate(const Action *a, int n, int index, unsigned in)
{
    if (in & SCREEN_IN_C) return a[(index+n-1)%n].id;
    if (in & SCREEN_IN_Z) return a[(index+1)%n].id;
    int dx = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    int dy = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
    int id = a[index].id;
    if (id >= MODE && id <= CODE) {
        if (dx) return id+dx < MODE ? CODE : id+dx > CODE ? MODE : id+dx;
        if (dy < 0) return HOST_NAME;
        if (dy > 0) return id == MODE ? PLAYERS : id == CODE ? TEAM_TWO : TEAM_ONE;
    }
    if (id == HOST_NAME) return (dy > 0 || dx) ? (dx > 0 ? DELAY : FORMAT) : id;
    if (id == WAITING && dy > 0) return START_MATCH;
    if (id == START_MATCH && (dx || dy > 0)) {
        if (!dx) return id;
        int side = dx > 0;
        for (int i = n-1; i >= 0; --i) if (a[i].x == centers[side]) return a[i].id;
    }
    int next = id, best = 100000;
    for (int i = 0; i < n; ++i) {
        int x = a[i].x - a[index].x, y = a[i].y - a[index].y;
        if (dx ? x*dx <= 0 : y*dy <= 0) continue;
        if (dx && a[i].y < TEAM_Y) continue;
        if (!dx && a[index].x == centers[0] && a[i].x == centers[1]) continue;
        if (!dx && a[index].x == centers[1] && a[i].x == centers[0]) continue;
        int score = dx ? abs(x)+2*abs(y) : abs(y)+3*abs(x);
        if (score < best) { best = score; next = a[i].id; }
    }
    return next;
}

static void Notice(LobbyView *v, const char *message, uint32_t now)
{
    v->note = message;
    v->note_until = now + 2400;
}

static int SettingValue(const NpLobby *l, int id)
{
    if (id == MODE) return ModeIndex(l->mode);
    if (id == CPU_NUMBER) return Np_TeamSize(l->mode);
    if (id == PLAYERS) return l->capacity;
    if (id == DELAY) return l->delay;
    for (int i = 0; i < HOST_FORMAT_COUNT; ++i)
        if (lobby_formats[i].width == l->width) return i;
    return 0;
}

static const char *SettingText(int id, int value, char *text, size_t size)
{
    if (id == MODE) return Lobby_ModeName(modes[value]);
    if (id == FORMAT) return lobby_formats[value].label;
    if (id == DELAY && value < 0) return "AUTO";
    snprintf(text, size, id == DELAY ? "%dF" : "%d", value);
    return text;
}

static void Edit(LobbyView *v, NpLobby *l, int delta, unsigned in, uint32_t now)
{
    int count = Lobby_Count(l), min = 0, max = HOST_FORMAT_COUNT-1;
    if (v->focus == MODE) max = MODE_COUNT - 1;
    if (v->focus == CPU_NUMBER) { min = 2; max = 4; }
    if (v->focus == PLAYERS) { min = count < 2 ? 2 : count; max = Np_LobbySeats(l->mode); }
    if (v->focus == DELAY) { min = -1; max = LOBBY_MAX_DELAY; }
    if (delta) {
        do {
            v->proposed += delta;
            if (v->proposed < min) v->proposed = max;
            if (v->proposed > max) v->proposed = min;
        } while (v->focus == MODE && Np_LobbySeats(modes[v->proposed]) < count);
    }
    if (!(in & SCREEN_IN_CONFIRM)) return;
    int value = v->proposed;
    int ok = v->focus == MODE ? Lobby_Mode(l, ModeIndex(l->mode) == value ? l->mode : modes[value]) :
             v->focus == CPU_NUMBER ? Lobby_SetCpuCount(l, value) :
             v->focus == PLAYERS ? Lobby_SetLimit(l, value) :
             v->focus == DELAY ? Lobby_SetDelay(l, value) :
             Lobby_SetFormat(l, lobby_formats[value].width);
    if (!ok) Notice(v, "NOT ENOUGH SEATS", now);
    v->prompt = 0;
}

static void PromptInput(LobbyView *v, NpLobby *l, unsigned in, uint32_t now)
{
    int delta = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    if ((in & SCREEN_IN_BACK) || (v->prompt == ASK_KICK && v->target_nonce != l->nonce[v->target])) {
        v->prompt = 0;
        return;
    }
    if (v->prompt == EDIT) { Edit(v, l, delta, in, now); return; }
    if (delta) v->yes = delta > 0;
    if (!(in & SCREEN_IN_CONFIRM)) return;
    if (v->yes) {
        if (v->prompt == ASK_KICK) Lobby_Kick(l, v->target);
        else if (v->prompt == ASK_REMOVE) Lobby_Remove(l, v->target);
        else Lobby_Leave(l);
    }
    v->prompt = 0;
}

static void AskKick(LobbyView *v, const NpLobby *l, int id)
{
    if (!l->host || id == l->me) return;
    v->target = id;
    v->target_nonce = l->nonce[id];
    v->yes = 0;
    v->prompt = ASK_KICK;
}

/* -1 is the local action to leave a team. It fits in the last row because
 * a seated player cannot also appear in the waiting list. */
static int WaitingRows(const NpLobby *l, int *rows)
{
    int n = 0;
    for (int i = 0; i < RB_MAX_PLAYERS; ++i)
        if (l->name[i][0] && Lobby_Team(l, i) < 0) rows[n++] = i;
    if (Lobby_Team(l, l->me) >= 0) rows[n++] = -1;
    return n;
}

static void Browse(LobbyView *v, NpLobby *l, unsigned in)
{
    int rows[RB_MAX_PLAYERS], n = WaitingRows(l, rows);
    if (!n || (in & SCREEN_IN_BACK)) { v->browsing = 0; return; }
    if (v->list_index >= n) v->list_index = n-1;
    if (in & (SCREEN_IN_UP | SCREEN_IN_C)) v->list_index = (v->list_index+n-1)%n;
    if (in & (SCREEN_IN_DOWN | SCREEN_IN_Z)) v->list_index = (v->list_index+1)%n;
    if (!(in & SCREEN_IN_CONFIRM)) return;
    int id = rows[v->list_index];
    if (id < 0) {
        Lobby_Join(l, -1);
        v->browsing = 0;
    } else AskKick(v, l, id);
}

void LobbyView_Input(LobbyView *v, NpLobby *l, unsigned in, uint32_t now)
{
    if (l->phase != LOBBY_OPEN || l->me < 0) return;
    if (v->prompt) { PromptInput(v, l, in, now); return; }
    if (v->browsing) { Browse(v, l, in); return; }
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
    int id = v->focus = Navigate(a, n, Focus(a, n, v->focus), in);
    if (!(in & SCREEN_IN_CONFIRM)) return;
    v->yes = 0;
    v->note = NULL;
    if (id == WAITING) {
        int rows[RB_MAX_PLAYERS];
        v->browsing = 1;
        v->list_index = mine < 0 ? 0 : WaitingRows(l, rows)-1;
    } else if (id == SWITCH) Lobby_Join(l, 1-mine);
    else if (id == JOIN_LEFT || id == JOIN_RIGHT) {
        Lobby_Join(l, id-JOIN_LEFT);
        v->focus = TEAM_ONE+id-JOIN_LEFT;
    } else if (!l->host) return;
    else if (id == MODE || id == FORMAT || id == DELAY || id == PLAYERS || id == CPU_NUMBER) {
        v->prompt = EDIT;
        v->proposed = SettingValue(l, id);
    } else if (id == START_MATCH) {
        if (!Lobby_Start(l)) Notice(v, "SEAT ALL PLAYERS AND FORM BOTH TEAMS", now);
    } else if (id == ADD_LEFT || id == ADD_RIGHT) {
        Lobby_Bot(l, id-ADD_LEFT);
        if (Lobby_Ready(l)) v->focus = START_MATCH;
    } else if (id >= SEAT) {
        int slot = id-SEAT;
        if (l->slots[slot] == LOBBY_CPU) {
            v->target = slot;
            v->prompt = ASK_REMOVE;
        } else AskKick(v, l, l->slots[slot]-1);
    }
}

static void Button(const char *label, int x, int y, int active, float scale)
{
    if (g_motifOptions.enabled) MotifUI_OnlineRow(active, x, y, scale);
    LobbyText(label, x, y, (int)(385*scale), (int)(40*scale), active ? 1 : 0);
}

static void Prompt(const LobbyView *v, const NpLobby *l)
{
    if (g_motifOptions.enabled) MotifUI_Art(35, 1, 300, 220);
    else g_gfxFillRect(g_targetWidth/4, g_targetHeight/3, 3*g_targetWidth/4,
                       2*g_targetHeight/3, Video_MapRGB(6,14,36));
    if (v->prompt == EDIT) {
        char value[32], label[64];
        const char *title = v->focus == PLAYERS ? "PLAYER LIMIT" :
                            v->focus == CPU_NUMBER ? "CPU NUMBER" : cards[v->focus].title;
        LobbyText(title, 640, 291, 438, 33, 1);
        snprintf(label, sizeof(label), "<  %s  >", SettingText(v->focus, v->proposed, value, sizeof(value)));
        LobbyText(label, 640, 351, 463, 36, 0);
        const char *hint = v->focus == CPU_NUMBER ? "CPU FIGHTERS ON THE OPPOSING TEAM" :
                           v->focus == MODE ? "CHOOSE THE MATCH MODE" :
                           v->focus == PLAYERS ? "CONNECTED PLAYERS KEEP THEIR SLOTS" :
                           v->focus == DELAY ? "INPUT DELAY IN FRAMES" : "APPLIES TO ALL PLAYERS";
        LobbyText(hint, 640, 410, 455, 23, 2);
    } else {
        const char *question = v->prompt == ASK_KICK ? "KICK PLAYER?" :
            v->prompt == ASK_REMOVE ? "REMOVE BOT?" : l->host ? "CLOSE LOBBY?" : "LEAVE LOBBY?";
        LobbyText(question, 640, 301, 433, 37, 1);
        if (v->prompt == ASK_KICK) LobbyText(l->name[v->target], 640, 350, 425, 32, 0);
        LobbyText("NO", 530, 399, 120, 34, v->yes ? 0 : 1);
        LobbyText("YES", 750, 399, 120, 34, v->yes ? 1 : 0);
    }
}

static void Pane(int type, int x, int y, int selected)
{
    if (!g_motifOptions.enabled) return;
    MotifUI_LobbyPane(type, x, y);
    if (selected) MotifUI_LobbyPane(6+type, x, y);
}

static void DrawCards(const LobbyView *v, const NpLobby *l, int active)
{
    for (int id = HOST_NAME; id <= PLAYERS; ++id) {
        int x = cards[id].x, y = cards[id].y;
        char text[32];
        const char *value;
        if (id == HOST_NAME) value = l->name[0];
        else if (id == CODE) value = v->code;
        else if (id == PLAYERS) {
            snprintf(text, sizeof(text), "%d / %d", Lobby_Count(l), l->capacity);
            value = text;
        } else value = SettingText(id, SettingValue(l, id), text, sizeof(text));
        Pane(3, x-152, y-43, active == id);
        LobbyText(cards[id].title, x, y-17, 218, 19, active == id ? 1 : 2);
        LobbyText(value, x, y+11, 247, 29, active == id || id == CODE ? 1 : 0);
    }
}

static void DrawWaiting(const LobbyView *v, const NpLobby *l, int active)
{
    int rows[RB_MAX_PLAYERS], n = WaitingRows(l, rows);
    Pane(0, 20, LIST_Y, active == WAITING);
    LobbyText("IN LOBBY", 150, LIST_Y+35, 176, 30, active == WAITING ? 1 : 0);
    for (int i = 0; i < n; ++i) {
        int id = rows[i], y = LIST_Y+84+i*38;
        int selected = v->browsing && i == v->list_index;
        if (id < 0) {
            Button("JOIN LOBBY", 165, START_Y, selected, .46f);
            continue;
        }
        if (selected && g_motifOptions.enabled) MotifUI_OnlineRow(1, 165, y, .45f);
        int removable = v->browsing && l->host && id != l->me;
        int width = removable ? (selected ? 142 : 172) : (selected ? 174 : 203);
        LobbyText(l->name[id], removable ? 177 : 165, y, width, 23,
                  selected ? 1 : id == l->me ? 2 : 0);
        if (removable) LobbyText("X", selected ? 85 : 76, y, 16, 17, 1);
    }
    if (!n || rows[0] < 0) LobbyText("EMPTY", 165, LIST_Y+94, 184, 23, 2);
}

void LobbyView_Draw(const LobbyView *v, const NpLobby *l, uint32_t now)
{
    char text[80];
    Action a[24];
    int n = Actions(l, a), active = a[Focus(a, n, v->focus)].id;
    int mine = Lobby_Team(l, l->me), coop = l->mode >= NP_ARCADE_2;
    DrawCards(v, l, active);
    DrawWaiting(v, l, active);
    for (int side = 0; side < 2; ++side) {
        int x = centers[side], auto_cpu = coop && side;
        Pane(1+side, x-203, TEAM_Y, active == TEAM_ONE+side);
        int slots = auto_cpu ? Np_TeamSize(l->mode) : TeamCapacity(l->mode);
        if (auto_cpu) snprintf(text, sizeof(text), "CPU TEAM  %d", slots);
        else snprintf(text, sizeof(text), "TEAM %d  %d/%d", side + 1, Lobby_Fighters(l, side), slots);
        LobbyText(text, x, TEAM_Y+35, 260, 32, active == TEAM_ONE+side ? 1 : side+1);
        for (int k = 0; k < slots; ++k) {
            int slot = Slot(l->mode, side, k);
            int id = auto_cpu ? LOBBY_CPU : l->slots[slot], y = SeatY(slots,k);
            int selected = !auto_cpu && active == SEAT+slot;
            if (id && g_motifOptions.enabled) MotifUI_OnlineRow(selected, x, y, .66f);
            if (id == LOBBY_CPU) snprintf(text, sizeof(text), "CPU  %d", k+1);
            else if (id) snprintf(text, sizeof(text), "%s", l->name[id-1]);
            else snprintf(text, sizeof(text), "OPEN");
            int removable = l->host && id > 1 && !auto_cpu;
            int width = selected && removable ? 200 : 231;
            LobbyText(text, x, y, width, id ? 25 : 21, selected ? 1 : id && id != l->me+1 ? 0 : 2);
            if (removable) LobbyText("X", x - (selected ? 117 : 138), y, 24, 24, 1);
        }
        if (auto_cpu) {
            snprintf(text, sizeof(text), "CPU NUMBER  %d", slots);
            Button(text, x, BOT_Y, active == CPU_NUMBER, .62f);
        }
        if (Lobby_Free(l, side) < 0) continue;
        if (mine < 0) Button("JOIN TEAM", x, JOIN_Y, active == JOIN_LEFT+side, .58f);
        if (l->host) Button("ADD BOT", x, BOT_Y, active == ADD_LEFT+side, .58f);
    }
    if (mine >= 0 && Lobby_Free(l,1-mine) >= 0) {
        if (g_motifOptions.enabled) MotifUI_LobbyPane(4+(active == SWITCH), MID-58, 346);
        LobbyText("SWITCH", MID, 455, 109, 22, active == SWITCH ? 1 : 0);
    }
    if (l->host) Button("START MATCH", MID, START_Y, active == START_MATCH, .76f);
    else LobbyText("WAITING FOR HOST", MID, START_Y, 388, 29, active == START_MATCH ? 1 : 2);
    const char *note = l->phase == LOBBY_STARTING ? "SYNCING TEAMS" :
        v->note && (int32_t)(v->note_until-now) > 0 ? v->note : v->address;
    if (*note) LobbyText(note, 640, 699, 695, 22, 2);
    if (g_motifOptions.enabled) MotifUI_MenuHints();
    if (v->prompt) {
        g_gfxBlendRect(0, 0, g_targetWidth-1, g_targetHeight-1, Video_MapRGB(4, 12, 30), 144, 112);
        Prompt(v,l);
    }
}
