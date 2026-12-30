#include "mugen.h"
#include "beu.h"
#include "beu_menu.h"
#include "beu_pack.h"
#include "beu_ini.h"
#include "beu_level.h"
#include "beu_flow.h"
#include "beu_run.h"
#include "beu_actor.h"
#include "beu_world.h"
#include "title.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include "pad_menu.h"
#endif

/* ---- a generic text screen: a title, some lines, and optionally a list to choose from ---- */

#define MENU_VISIBLE 8
#define MENU_TEXT 56

typedef struct MenuScreen {
    const char *title;
    const char *const *line;        /* information lines under the title */
    int line_count;
    const char *const *item;        /* choices; item_count == 0: a message, any button goes on */
    int item_count;
    int allow_back;
    int sel;
    int result;                     /* chosen index, -1 when backed out */
} MenuScreen;

#ifdef MUGEN_PLATFORM_ANDROID
#define BEU_SCREEN_KIND SCREEN_KIND_ONLINE      /* the screen handles B itself */
#else
#define BEU_SCREEN_KIND 3
#endif

static int Menu_Init(ScreenLoop *screen, void *st) { (void)screen; (void)st; return 1; }
static int Menu_End(ScreenLoop *screen, void *st) { (void)screen; (void)st; return 1; }

static int Menu_Update(ScreenLoop *screen, void *vst)
{
    MenuScreen *st = (MenuScreen *)vst;
    unsigned in = screen->input;
    if (screen->done) return 1;
    if (st->item_count > 1) {
        if (in & SCREEN_IN_DOWN) st->sel = (st->sel + 1) % st->item_count;
        if (in & SCREEN_IN_UP) st->sel = (st->sel + st->item_count - 1) % st->item_count;
    }
    if (in & SCREEN_IN_CONFIRM) {
        st->result = st->item_count > 0 ? st->sel : 0;
        screen->done = 1;
    } else if ((in & SCREEN_IN_BACK) && (st->allow_back || st->item_count == 0)) {
        st->result = -1;
        screen->done = 1;
    }
    return 1;
}

static int Menu_Tick(ScreenLoop *screen, void *st)
{
    (void)st;
    /* Screen_Run exits on fade_out, not on done alone (as the online menu does). */
    if (screen->done) {
        screen->fade_out = 1;
        screen->fade_ticks = 0;
    }
    return 1;
}

static int Menu_Draw(ScreenLoop *screen, void *vst)
{
    MenuScreen *st = (MenuScreen *)vst;
    GameVars *g = g_game;
    int y, i, first;
    (void)screen;
    if (g->skip_draw) return 1;
    g_gfxFillRect(0, 0, g_targetWidth - 1, g_targetHeight - 1, Video_MapRGB(6, 14, 36));
    Font_DrawText(st->title, g->font_medium, g_targetWidth / 2, 28, FONT_ALIGN_CENTER, 0, 0x100, 0xC0, 0x40);
    y = 52;
    for (i = 0; i < st->line_count; ++i, y += 12)
        Font_DrawText(st->line[i], g->font_small, g_targetWidth / 2, y, FONT_ALIGN_CENTER, 0, 0xD0, 0xD0, 0xD0);
    y += 8;
    first = st->sel - MENU_VISIBLE + 1;
    if (first < 0) first = 0;
    for (i = first; i < st->item_count && i < first + MENU_VISIBLE; ++i, y += 14) {
        int on = i == st->sel;
        Font_DrawText(st->item[i], g->font_small, g_targetWidth / 2, y, FONT_ALIGN_CENTER, 0,
                      on ? 0x100 : 0x90, on ? 0x100 : 0x90, on ? 0x40 : 0x90);
    }
    if (st->item_count == 0)
        Font_DrawText("Press a button", g->font_small, g_targetWidth / 2, g_targetHeight - 14, FONT_ALIGN_CENTER, 0, 0x90, 0x90, 0x90);
    return 1;
}

/* Runs the screen. Returns the chosen index, or -1 for back (also when the window was closed). */
static int RunMenu(MenuScreen *st)
{
    ScreenLoop screen;
    memset(&screen, 0, sizeof screen);
    screen.scale = 1.0f;
    screen.fadein_time = 10;
    screen.fadeout_time = 10;
    screen.kind = BEU_SCREEN_KIND;
    screen.fps = 60;
    screen.reload_motif = 1;
    screen.start_frame = g_game->frames;
    screen.state = st;
    screen.init = (ScreenFn)Menu_Init;
    screen.end = (ScreenFn)Menu_End;
    screen.update = (ScreenFn)Menu_Update;
    screen.tick = (ScreenFn)Menu_Tick;
    screen.draw = (ScreenFn)Menu_Draw;
    st->result = -1;
    Screen_Run(&screen);
    return st->result;
}

static void Message(const char *title, const char *const *line, int n)
{
    MenuScreen st;
    memset(&st, 0, sizeof st);
    st.title = title;
    st.line = line;
    st.line_count = n;
    RunMenu(&st);
}

static void Message1(const char *title, const char *text)
{
    const char *line[1];
    line[0] = text;
    Message(title, line, 1);
}

/* ---- the campaign being played ---- */

static BeuPack *s_pack;                 /* the pack picked (heap) */
static BeuCampaign s_camp;
static char s_hero[4][BEU_PATH];        /* the heroes' .def, relative to the game folder (one per local player) */
static int s_nplayers = 1;              /* local players, 1..4 */
static int s_playing;                   /* a campaign is on */
static int s_base_chars;                /* GameVars.char_count before the campaign added its characters */

static void Finish(void)
{
    GameVars *g = g_game;
    if (s_playing && g != NULL) {
        PlayerCache_ClearFrom(s_base_chars);
        g->char_count = s_base_chars;
    }
    free(s_pack);
    s_pack = NULL;
    s_playing = 0;
    Beu_Run_SetPending(NULL, NULL);
#ifdef MUGEN_PLATFORM_ANDROID
    if (g != NULL) g->game_mode = TITLE_ITEM_BEATEMUP;     /* the title cursor comes back on this row */
#endif
    Beu_SetActive(0);
    Beu_Run_Stop();
}

static const char *BaseName(const char *ref, char *out, size_t n)
{
    const char *s = ref, *p;
    size_t len;
    for (p = ref; *p; ++p) if (*p == '/' || *p == '\\') s = p + 1;
    snprintf(out, n, "%s", s);
    len = strlen(out);
    if (len > 4 && !Beu_Stricmp(out + len - 4, ".def")) out[len - 4] = '\0';
    return out;
}

static void ShowFirstError(const char *title, const BeuDiag *diag)
{
    char text[BEU_DIAG_FILE + BEU_DIAG_TEXT + 32];
    const char *line[2];
    int i;
    text[0] = '\0';
    for (i = 0; i < diag->count; ++i)
        if (diag->item[i].severity == BEU_ERROR) { BeuDiag_Format(&diag->item[i], text, sizeof text); break; }
    if (!text[0]) snprintf(text, sizeof text, "see the log for details");
    line[0] = text;
    line[1] = "(all messages are in the game log)";
    Message(title, line, 2);
}

/* ---- state 22: pack and hero ---- */

typedef struct PackChoice {
    BeuPack pack[BEU_MAX_PACKS];
    BeuDiag diag;
    char label[BEU_MAX_PACKS][MENU_TEXT];
    const char *item[BEU_MAX_PACKS];
} PackChoice;

static int PickPack(PackChoice *pc, const BeuFs *fs, int *chosen)
{
    MenuScreen st;
    int i, n;
    BeuDiag_Clear(&pc->diag);
    n = Beu_Pack_Scan(pc->pack, fs, &pc->diag);
    Beu_LogDiag(&pc->diag);
    if (n == 0) {
        static const char *const help[] = {
            "Put a pack in the game folder:",
            "beatemup/<name>/pack.def",
            "(see docs/beatemup/FORMAT.md)"
        };
        Message("Beat Em Up", help, 3);
        return 0;
    }
    for (i = 0; i < n; ++i) {
        snprintf(pc->label[i], MENU_TEXT, "%s  (%d level%s)", pc->pack[i].name, pc->pack[i].level_count, pc->pack[i].level_count == 1 ? "" : "s");
        pc->item[i] = pc->label[i];
    }
    memset(&st, 0, sizeof st);
    st.title = "Beat Em Up - Pack";
    st.item = pc->item;
    st.item_count = n;
    st.allow_back = 1;
    *chosen = RunMenu(&st);
    return *chosen >= 0;
}

/* Lists the pack's heroes that can be found. Returns the index into pack->players, or -1 for back. */
static int PickHero(const BeuPack *pack, const BeuFs *fs, const char *title, char *path, size_t path_n)
{
    char label[BEU_MAX_PLAYERS][MENU_TEXT];
    const char *item[BEU_MAX_PLAYERS];
    int map[BEU_MAX_PLAYERS];
    char found[BEU_PATH];
    MenuScreen st;
    int i, n = 0, pick;
    for (i = 0; i < pack->player_count; ++i) {
        if (!Beu_ResolveRef(fs, pack->dir, pack->players[i].ref, BEU_REF_PLAYER, found, sizeof found)) continue;
        BaseName(pack->players[i].ref, label[n], MENU_TEXT);
        item[n] = label[n];
        map[n++] = i;
    }
    if (n == 0) {
        Message1("Beat Em Up", "This pack has no playable hero that could be found");
        return -1;
    }
    memset(&st, 0, sizeof st);
    st.title = title;
    st.item = item;
    st.item_count = n;
    st.allow_back = 1;
    pick = RunMenu(&st);
    if (pick < 0) return -1;
    Beu_ResolveRef(fs, pack->dir, pack->players[map[pick]].ref, BEU_REF_PLAYER, path, path_n);
    return map[pick];
}

/* Whether player k (0-based) has a device: the first two always do, the others need a gamepad. */
static int HasDevice(int k)
{
#ifdef MUGEN_PLATFORM_ANDROID
    return k < 2 || AndroidPad_ExtraKeys(k) != NULL;
#else
    (void)k;
    return 1;
#endif
}

/* How many players: 1 to 4. Returns the count, or 0 for back. Players past the second need a gamepad each. */
static int PickPlayers(void)
{
    static const char *const item[] = { "1 player", "2 players", "3 players", "4 players" };
    for (;;) {
        MenuScreen st;
        int pick, k, missing = -1;
        memset(&st, 0, sizeof st);
        st.title = "Beat Em Up - Players";
        st.item = item;
        st.item_count = 4;
        st.allow_back = 1;
        pick = RunMenu(&st);
        if (pick < 0) return 0;
        for (k = 2; k <= pick; ++k) if (!HasDevice(k)) { missing = k; break; }
        if (missing < 0) return pick + 1;
        {
            char text[MENU_TEXT];
            snprintf(text, sizeof text, "Player %d needs a gamepad connected", missing + 1);
            Message1("Beat Em Up", text);
        }
    }
}

/* The index in GameVars.char_info of a hero, added when it is new (as QuickVs_SetupTeams does). -1: the file is missing. */
static int CharInfoFor(const char *path)
{
    GameVars *g = g_game;
    char dir[0x200], file[0x204], full[0x400];
    CharInfo *info;
    Ini *ini;
    int i, k;

    Path_Split(path, dir, file);
    for (i = s_base_chars; i < g->char_count; ++i)
        if (!_stricmp(g->char_info[i].dir, dir) && !_stricmp(g->char_info[i].def_file, file)) return i;
    snprintf(full, sizeof full, "%s%s", dir, file);
    ini = Ini_Open(full);
    if (ini == NULL) return -1;
    info = &g->char_info[g->char_count];
    memset(info, 0, sizeof(*info));
    Ini_SelectGroup(ini, "Info");
    Ini_Scanf(ini, "pal.defaults", "%i,%i,%i,%i", &info->pal_defaults[0], &info->pal_defaults[1], &info->pal_defaults[2], &info->pal_defaults[3]);
    for (k = 0; k < 4; ++k)
        if (info->pal_defaults[k] < 1 || info->pal_defaults[k] > 12) info->pal_defaults[k] = k + 1;
    Ini_Free(ini);
    snprintf(g->char_info[g->char_count].dir, sizeof g->char_info[0].dir, "%s", dir);
    snprintf(g->char_info[g->char_count].def_file, sizeof g->char_info[0].def_file, "%s", file);
    return g->char_count++;
}

/*
 * The teams of the match: the heroes as one simul team on side 1 (main players 1, 3, 5, 7: the engine's own numbering for
 * a team of up to four) and, as the match needs two sides, one copy of the first hero as the opponent (player 2), which
 * the mode switches off (Beu_Run_Tick). Returns 0 when a hero's file cannot be read.
 */
static int BuildTeams(void)
{
    GameVars *g = g_game;
    TeamMember *hm = &g->teams[0].members[0], *dm = &g->teams[1].members[0];
    int ci[4], k;

    for (k = 0; k < s_nplayers; ++k) {
        ci[k] = CharInfoFor(s_hero[k]);
        if (ci[k] < 0) return 0;
    }
    g->teams[0].member_count = g->teams[1].member_count = 1;
    hm->mode = s_nplayers > 1 ? TEAM_SIMUL : TEAM_SINGLE;
    hm->simul_mode = 1;
    hm->count = s_nplayers;
    for (k = 0; k < s_nplayers; ++k) {
        TeamSlot *slot = &hm->slots[k];
        slot->player = 1 + 2 * k;
        slot->char_index = ci[k];
        slot->pal = g->char_info[ci[k]].pal_defaults[k] - 1;
        slot->side = k == 1 ? 1 : 0;
        slot->ai = 0;
    }
    dm->mode = TEAM_SINGLE;
    dm->simul_mode = 0;
    dm->count = 1;
    dm->slots[0].player = 2;
    dm->slots[0].char_index = ci[0];
    dm->slots[0].pal = g->char_info[ci[0]].pal_defaults[1] - 1;
    dm->slots[0].side = 1;
    dm->slots[0].ai = 0;
    g->teams[0].char_count = s_nplayers;
    g->teams[1].char_count = 1;
    for (k = 0; k < 4; ++k) {
        g->player_sides[k] = k & 1;
        g->unused_12378[k] = 1;
    }
    memcpy(&g->match_members[0], hm, sizeof(TeamMember));
    memcpy(&g->match_members[1], dm, sizeof(TeamMember));
    g->team_variant = 0;
    return 1;
}

/* Engine state that the level setup (BEU_FLOW_LEVEL) and the results rely on. */
static void ApplyRules(const BeuPackRules *r)
{
    Beu_Run_SetMaxEnemies(r->maxenemies);
    Beu_Actors_SetLifeMul(r->life_mul);
}

int Beu_Menu_Run(void)
{
    BeuFs fs;
    PackChoice *pc;
    BeuDiag *diag;
    int next = 4;

    Finish();
    Beu_EngineFs(&fs);
    pc = (PackChoice *)calloc(1, sizeof *pc);
    diag = (BeuDiag *)calloc(1, sizeof *diag);
    if (pc == NULL || diag == NULL) { free(pc); free(diag); return 4; }
    for (;;) {
        int chosen = -1;
        char hero[BEU_PATH];
        const BeuPack *pack;
        if (!PickPack(pc, &fs, &chosen)) break;
        pack = &pc->pack[chosen];
        BeuDiag_Clear(diag);
        Beu_Pack_Validate(pack, &fs, diag);
        Beu_LogDiag(diag);
        if (diag->errors > 0) { ShowFirstError("This pack has errors", diag); continue; }
        if (pack->level_count == 0) { Message1("Beat Em Up", "This pack has no levels"); continue; }
        {
            char title[32];
            int n, k, back = 0;
            if (PickHero(pack, &fs, "Beat Em Up - Player 1", hero, sizeof hero) < 0) continue;
            n = PickPlayers();
            if (n == 0) continue;
            snprintf(s_hero[0], sizeof s_hero[0], "%s", hero);
            for (k = 1; k < n && !back; ++k) {
                snprintf(title, sizeof title, "Beat Em Up - Player %d", k + 1);
                if (PickHero(pack, &fs, title, hero, sizeof hero) < 0) back = 1;
                else snprintf(s_hero[k], sizeof s_hero[k], "%s", hero);
            }
            if (back) continue;
            s_nplayers = n;
        }

        if (!Select_ReserveCharInfo(g_game->char_count + s_nplayers)) {
            Message1("Beat Em Up", "Out of memory");
            break;
        }
        s_pack = (BeuPack *)malloc(sizeof *s_pack);
        if (s_pack == NULL) break;
        *s_pack = *pack;
        BeuCampaign_Init(&s_camp, &s_pack->rules, s_pack->level_count);
        s_base_chars = g_game->char_count;
        s_playing = 1;
        Beu_SetActive(1);
        PersistVars_Reset(0);
        PersistVars_Reset(1);
        ApplyRules(&s_pack->rules);
        next = BEU_FLOW_LEVEL;
        break;
    }
    free(pc);
    free(diag);
    return next;
}

/* ---- state 23: one level ---- */

static int LevelFail(const char *title, const char *text)
{
    Message1(title, text);
    Finish();
    return BEU_FLOW_MENU;
}

int Beu_Menu_StartLevel(void)
{
    GameVars *g = g_game;
    BeuFs fs;
    BeuLevel *lv;
    BeuDiag *diag;
    char stage[BEU_PATH];
    char level_path[BEU_PATH];
    char title[48];
    int ok;

    if (!s_playing || s_pack == NULL || g == NULL) return BEU_FLOW_MENU;
    if (s_camp.level < 0 || s_camp.level >= s_pack->level_count) return LevelFail("Beat Em Up", "No such level");
    Beu_EngineFs(&fs);
    lv = (BeuLevel *)calloc(1, sizeof *lv);
    diag = (BeuDiag *)calloc(1, sizeof *diag);
    if (lv == NULL || diag == NULL) { free(lv); free(diag); return LevelFail("Beat Em Up", "Out of memory"); }
    /* pack.def writes the level as "levels/1/level.def": resolve it against the pack folder like the validator does */
    if (!Beu_ResolveRef(&fs, s_pack->dir, s_pack->levels[s_camp.level].path, BEU_REF_FILE, level_path, sizeof level_path))
        snprintf(level_path, sizeof level_path, "%s/%s", s_pack->dir, s_pack->levels[s_camp.level].path);
    ok = Beu_Level_Load(lv, &fs, level_path, diag);
    if (ok) ok = Beu_Level_Validate(lv, &fs, s_pack->dir, diag);
    if (ok) ok = Beu_ResolveRef(&fs, s_pack->dir, lv->stage, BEU_REF_STAGE, stage, sizeof stage);
    Beu_LogDiag(diag);
    snprintf(title, sizeof title, "Level %d has errors", s_camp.level + 1);
    if (!ok || diag->errors > 0) {
        if (diag->errors > 0) {
            ShowFirstError(title, diag);
            free(lv); free(diag);
            Finish();
            return BEU_FLOW_MENU;
        }
        free(lv); free(diag);
        return LevelFail(title, "The stage could not be found");
    }
    free(lv);
    free(diag);

    /* the match: the heroes against a copy of the first one that the mode switches off (Beu_Run_Tick), one round, no versus screen */
    if (!BuildTeams()) {
        Message1("Beat Em Up", "A hero's character file could not be read");
        Finish();
        return BEU_FLOW_MENU;
    }
    g->game_mode = GAME_MODE_BEATEMUP;
    g->arcade_side = 0;
    g->survival_side = 0;
    g->demo_mode = 0;
    g->continued = 0;
    g->match_reload = 0;
    g->arcade_match++;
    g->matches_picked++;
    g->arcade_music[0] = '\0';
    snprintf(g->select_stage, sizeof g->select_stage, "%s", stage);
    ApplyRules(&s_pack->rules);
    Beu_Run_SetCampaign(s_camp.lives, s_camp.score);
    Beu_Run_SetCoop(s_nplayers, s_pack->rules.dropin, s_pack->rules.friendlyfire);
    Beu_Run_SetPending(level_path, s_pack->dir);
    return 11;
}

/* ---- after the match ---- */

static void ShowLevelClear(void)
{
    char a[MENU_TEXT], b[MENU_TEXT], c[MENU_TEXT];
    const char *line[3];
    char title[MENU_TEXT];
    snprintf(title, sizeof title, "Level %d clear", s_camp.cleared);
    snprintf(a, sizeof a, "Score: %d", s_camp.score);
    snprintf(b, sizeof b, "Lives: %d", s_camp.lives);
    snprintf(c, sizeof c, "Continues: %d", s_camp.continues);
    line[0] = a; line[1] = b; line[2] = c;
    Message(title, line, 3);
}

static int AskContinue(void)
{
    static const char *const item[] = { "Continue", "Give up" };
    char a[MENU_TEXT], b[MENU_TEXT];
    const char *line[2];
    MenuScreen st;
    snprintf(a, sizeof a, "Score: %d", s_camp.score);
    snprintf(b, sizeof b, "Continues left: %d", s_camp.continues);
    line[0] = a; line[1] = b;
    memset(&st, 0, sizeof st);
    st.title = "Continue?";
    st.line = line;
    st.line_count = 2;
    st.item = item;
    st.item_count = 2;
    st.allow_back = 0;
    return RunMenu(&st) == 0;
}

static void ShowEnd(const char *title)
{
    char a[MENU_TEXT];
    const char *line[1];
    snprintf(a, sizeof a, "Final score: %d", s_camp.score);
    line[0] = a;
    Message(title, line, 1);
}

int Beu_Menu_AfterMatch(int next)
{
    int act, res;

    if (!s_playing) { Finish(); return next; }
    if (!g_game->match_loaded)
        return LevelFail("Beat Em Up", "The level could not start. Check the game log.");
    if (next == 11) return 11;                  /* the pause menu restarted the match: the same level again */
    res = Beu_Run_Result();
    if (res == BEU_RESULT_NONE) {               /* left from the pause menu */
        Finish();
        return next == 3 ? 3 : BEU_FLOW_MENU;
    }
    if (res == BEU_RESULT_WON) act = BeuCampaign_Event(&s_camp, BEU_EV_LEVEL_WON, Beu_Run_AttemptScore(), Beu_Run_AttemptLives());
    else act = BeuCampaign_Event(&s_camp, BEU_EV_HEROES_DOWN, Beu_Run_AttemptScore(), Beu_Run_AttemptLives());
    for (;;) {
        switch (act) {
        case BEU_FA_PLAY:
            if (res == BEU_RESULT_LOST) {
                char a[MENU_TEXT];
                snprintf(a, sizeof a, "Lives left: %d", s_camp.lives);
                Message1("Try again", a);
                res = BEU_RESULT_NONE;
            }
            return BEU_FLOW_LEVEL;
        case BEU_FA_LEVEL_CLEAR:
            ShowLevelClear();
            act = BeuCampaign_Event(&s_camp, BEU_EV_SCREEN_DONE, 0, 0);
            break;
        case BEU_FA_ASK_CONTINUE:
            act = BeuCampaign_Event(&s_camp, AskContinue() ? BEU_EV_CONTINUE_YES : BEU_EV_CONTINUE_NO, 0, 0);
            break;
        case BEU_FA_GAME_OVER:
            ShowEnd("Game over");
            act = BeuCampaign_Event(&s_camp, BEU_EV_SCREEN_DONE, 0, 0);
            break;
        case BEU_FA_CAMPAIGN_END:
            ShowEnd("The end");
            act = BeuCampaign_Event(&s_camp, BEU_EV_SCREEN_DONE, 0, 0);
            break;
        default:
            Finish();
            return BEU_FLOW_MENU;
        }
    }
}
