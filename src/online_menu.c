/* LAN lobby, independent character selection and rematch. The host supplies
 * the initial stage cursor and round rules. Only local roster entries can enter quick VS. */
#include "mugen.h"
#include "online.h"
#include "simul_camera.h"
#include "lobby_view.h"
#include "online_entry.h"
#include "online_teams.h"
#include "online_campaign.h"
#ifdef MUGEN_EOS
#include "net_eos.h"
#endif
#include "motif_ui.h"
#include "select_extras.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "content_hash.h"

int g_onlineQuickVs;
static int online_fighters[8], online_palettes[8];
int g_onlineStage = -1;
static char match_stage[sizeof(((NpMatchConfig *)0)->stage)];
static uint32_t match_stage_hash;

#define ONLINE_PORT_DEFAULT 7777
#define ONLINE_DELAY 2

typedef struct OnlineSetup {
    char ip[48];
    int port;
    char stage[NP_NAME_LEN * 2];
    int rounds;
} OnlineSetup;

typedef struct OnlineMenuState {
    int sel;            /* 0 host, 1 join, 2 back */
    int in_session;     /* 0: list, 1: waiting / connecting / result */
    int ready;          /* both sides agreed: start the match */
    int status;         /* last NpState */
    int rematch, choice, winner, advance_campaign;
    int finished, total, cleared, campaign_error;
    int resume_lobby;
    uint32_t return_wait;
    int editing, field;
    int host_format, mode, seats;
    int network_menu, internet, direct;
    LobbyView view;
    int entry;
    const char *message;
    char player[LOBBY_NAME];
#ifdef MUGEN_EOS
    int connecting, browsing, room_index;
    int host_delay; /* -1 AUTO, otherwise fixed frames */
    char code[ROOM_DIGITS+1];
#endif
    uint8_t octets[4];
    char local_ip[16], last_ip[16];
    OnlineSetup setup;
    OnlineMatchInfo info;
} OnlineMenuState;

/* ---------------------------------------------------------------- hashing (FNV-1a 32) */

static uint32_t Fnv(uint32_t h, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

/* Resolve remote cursors against the local select.def, even if its order differs. */
static uint32_t FighterKey(int index)
{
    const CharInfo *ci = &g_game->char_info[index];
    uint32_t h = 2166136261u;
    const char *parts[] = {ci->dir, ci->def_file};
    for (int i = 0; i < 2; i++) {
        for (const unsigned char *p = (const unsigned char *)parts[i]; *p; ++p) {
            unsigned char c = *p == '\\' ? '/' : tolower(*p);
            h = Fnv(h, &c, 1);
        }
    }
    return h ? h : 1;
}

static int FindFighterByKey(uint32_t key, int include_hidden)
{
    for (int i = 0; key && i < g_game->char_count; i++)
        if ((include_hidden || !g_game->char_info[i].hidden) && FighterKey(i) == key) return i;
    return -1;
}

static int FindFighter(uint32_t key) { return FindFighterByKey(key, 0); }

static int HasPalette(int index, unsigned pal)
{
    if (index < 0 || !pal || pal > 12) return 0;
    unsigned mask = g_game->char_info[index].pal_mask & 0xfff;
    return ((mask ? mask : 1) >> (pal - 1)) & 1;
}

static int AvailablePalette(int index, unsigned used, int current, int direction)
{
    int pal = current;
    for (int i = 0; i < 12; ++i) {
        pal = (pal - 1 + direction + 12) % 12 + 1;
        if (HasPalette(index, pal) && !(used & (1u << (pal - 1)))) return pal;
    }
    return 0;
}

/* Content hashes (content_hash.c). A failed hash records which local file is missing for the mismatch report. */
static char probe_fault[CD_TEXT];

static void RecordFault(const char *what, const CdManifest *m)
{
    if (!probe_fault[0] && m->missing)
        snprintf(probe_fault, sizeof(probe_fault), "%.40s: falta %.60s", what, m->first_missing);
}

static uint32_t CharManifest(int index, CdManifest *m)
{
    const CharInfo *ci = &g_game->char_info[index];
    Content_Configure(g_game->motif_dir, g_fightfxAirPath);
    uint32_t hash = Content_Character(ci->dir, ci->def_file, g_selectCells[ci->cell].is_zip, m);
    if (!hash) RecordFault(ci->def_file, m);
    return hash;
}

static uint32_t CharHash(int index)
{
    CdManifest *m = malloc(sizeof(*m));
    uint32_t hash = m ? CharManifest(index, m) : 0;
    free(m);
    return hash;
}

/* Only resolve peer votes against local entries. Keep the relative DEF
 * path in CONFIG for QuickVs, regardless of select.def ordering. */
static const char *StageRelativePath(const char *path)
{
    if (_strnicmp(path, "stages/", 7) && _strnicmp(path, "stages\\", 7)) return NULL;
    path += 7;
    size_t n = strlen(path);
    if (n <= 4 || n >= sizeof(((NpMatchConfig *)0)->stage) || _stricmp(path+n-4, ".def") ||
        strstr(path, "..") || strchr(path, ':') || *path == '/' || *path == '\\') return NULL;
    return path;
}

static const char *StageName(int i)
{
    return i >= 0 && i < g_game->stage_count ? StageRelativePath(g_game->select_screen[i].path) : NULL;
}

static uint32_t StageKey(const char *path)
{
    uint32_t h = 2166136261u;
    for (; *path; ++path) {
        unsigned char c = *path == '\\' ? '/' : tolower((unsigned char)*path);
        h = Fnv(h, &c, 1);
    }
    return h ? h : 1;
}

static int FindStage(uint32_t key)
{
    for (int i = 0; i < g_game->stage_count; i++) {
        const char *name = StageName(i);
        if (name && StageKey(name) == key) return i;
    }
    return -1;
}

static int StepStage(int i, int dir)
{
    int count = g_game->stage_count;
    do {
        i += dir;
        if (i >= count) i = -1;
        if (i < -1) i = count - 1;
    } while (i >= 0 && !StageName(i));
    return i;
}

static int RandomStage(void)
{
    int count = 0;
    for (int i = 0; i < g_game->stage_count; i++) if (StageName(i)) count++;
    if (!count) return -1;
    int choice = Random_Next() % count;
    for (int i = 0; i < g_game->stage_count; i++)
        if (StageName(i) && choice-- == 0) return i;
    return -1;
}

static uint32_t StageManifest(const char *stage, CdManifest *m)
{
    Content_Configure(g_game->motif_dir, g_fightfxAirPath);
    uint32_t hash = Content_Stage(stage, m);
    if (!hash) RecordFault(stage, m);
    return hash;
}

static uint32_t StageHash(const char *stage)
{
    CdManifest *m = malloc(sizeof(*m));
    uint32_t hash = m ? StageManifest(stage, m) : 0;
    free(m);
    return hash;
}

static uint32_t SharedManifest(CdManifest *m)
{
    Content_Configure(g_game->motif_dir, g_fightfxAirPath);
    uint32_t hash = Content_Shared(m);
    if (!hash) RecordFault("arquivos compartilhados", m);
    return hash;
}

static uint32_t SharedHash(void)
{
    CdManifest *m = malloc(sizeof(*m));
    uint32_t hash = m ? SharedManifest(m) : 0;
    free(m);
    return hash;
}

static uint32_t RulesHash(int rounds, int mode, NpTeamRules rules, int logical_width, const NpLineup *lineup)
{
    const GameVars *g = g_game;
    const FightRound *round = &g->fight.round;
    int v[] = {rounds, g->life, g->time, g->game_speed, g->option_game_speed, logical_width,
               g->input_dir_mode, g->player_slots, g->player_projectile_max,
               round->match_maxdrawgames, round->start_waittime, round->intro_time,
               round->round_time, round->fight_time, round->ko_time, round->win_time,
               round->ctrl_time, round->slow_time, round->over_waittime, round->over_hittime,
               round->over_wintime, round->over_time, g->fight.time.frames_per_count};
    uint32_t hash = Fnv(2166136261u, v, sizeof(v));
    if (mode > NP_SINGLE) {
        int team[] = {mode, rules.difficulty, rules.lose_on_ko, rules.life_1vs2};
        hash = Fnv(hash, team, sizeof(team));
    }
    if (lineup && lineup->active) {
        hash = Fnv(hash, lineup->size, sizeof(lineup->size));
        hash = Fnv(hash, lineup->control, sizeof(lineup->control));
        hash = Fnv(hash, lineup->picker, sizeof(lineup->picker));
        hash = Fnv(hash, lineup->ordinal, sizeof(lineup->ordinal));
    }
    return hash;
}

static uint32_t EngineVersion(void)
{
    return ((uint32_t)MUGEN_VERSION_MAJOR << 16) | ((uint32_t)MUGEN_VERSION_MINOR << 8) | (uint32_t)MUGEN_VERSION_PATCH;
}

/* ---------------------------------------------------------------- online.cfg */

static void LoadSetup(OnlineSetup *s)
{
    GameVars *g = g_game;
    char line[200];
    FILE *f;

    memset(s, 0, sizeof(*s));
    s->port = ONLINE_PORT_DEFAULT;
    s->rounds = 2;
    if (strncmp(g->start_stage, "stages/", 7) == 0) snprintf(s->stage, sizeof(s->stage), "%s", g->start_stage + 7);
    f = fopen("online.cfg", "rb");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '='), *k = line, *v, *e;
        if (!eq || line[0] == ';' || line[0] == '#') continue;
        char *comment = strchr(eq + 1, ';');
        if (comment) *comment = 0;
        *eq = 0; v = eq + 1;
        while (isspace((unsigned char)*k)) k++;
        e = k + strlen(k); while (e > k && isspace((unsigned char)e[-1])) *--e = 0;
        while (isspace((unsigned char)*v)) v++;
        e = v + strlen(v); while (e > v && isspace((unsigned char)e[-1])) *--e = 0;
        if (!_stricmp(k, "ip")) snprintf(s->ip, sizeof(s->ip), "%s", v);
        else if (!_stricmp(k, "port")) { int p = atoi(v); if (p > 0 && p < 65536) s->port = p; }
        else if (!_stricmp(k, "stage")) snprintf(s->stage, sizeof(s->stage), "%s", v);
        else if (!_stricmp(k, "rounds")) { int r = atoi(v); if (r > 0 && r < 10) s->rounds = r; }
    }
    fclose(f);
}

/* ---------------------------------------------------------------- session setup */

static void FillCommon(NpMatchConfig *c, int rounds, int logical_width)
{
    memset(c, 0, sizeof(*c));
    c->proto_version = NP_PROTO_VERSION;
    c->engine_version = EngineVersion();
    c->rules_hash = RulesHash(rounds, NP_SINGLE, c->team, logical_width, NULL);
    c->hash_shared = SharedHash();
    c->logical_width = logical_width;
    c->simul_camera = (uint8_t)g_simulCameraMode;
    c->delay = ONLINE_DELAY;
    c->max_prediction = LOBBY_MAX_DELAY;
    c->rounds = (uint8_t)rounds;
    c->pal[0] = 1; c->pal[1] = 2;
}

/* Campaign state survives the transport restart between fights. It is
 * initialized on both peers when validating a new selection. */
static struct {
    uint32_t seed;
    int wave, length, life[4];
} campaign;

void Online_CampaignLife(int save)
{
    int mode = Online_Selection()->cfg.mode;
    if (mode < NP_SURVIVAL_2) return;
    int size = Np_RosterSize(Online_Selection(), 0);
    double ratio = 0;
    for (int i = 0; i < size; ++i) {
        Player *p = g_game->players[1 + 2*i];
        if (!p || p->life_max <= 0) continue;
        if (save) campaign.life[i] = CampaignRecover(p->life, p->life_max);
        else if (campaign.wave && campaign.life[i] > 0) {
            p->life = campaign.life[i] < p->life_max ? campaign.life[i] : p->life_max;
            p->lifebar_red = p->lifebar_life = p->life;
            ratio += (double)p->life / p->life_max;
        }
    }
    if (!save && campaign.wave) g_game->teams[0].life_ratio = (float)(ratio / size);
}

/* The last opponent has stage priority, as in local Team Arcade. An
 * opponent's stage can be valid even with includestage=0. */
static const char *CampaignStage(const int *cpu, int size, uint32_t *hash)
{
    for (int k = size - 1; k >= 0; --k) {
        const char *name = StageRelativePath(g_game->char_info[cpu[k]].stage);
        if (name && (*hash = StageHash(name))) return name;
    }

    /* Rank by path and shared seed so changing the stage list order on one
     * phone does not change the draw. Each fight gets its own draw. */
    const char *best = NULL;
    uint32_t best_rank = 0;
    uint32_t seed = campaign.seed ^ CampaignRank((uint32_t)campaign.wave);
    for (int i = 0; i < g_game->stage_count; ++i) {
        const char *name = StageName(i);
        if (!name) continue;
        uint32_t rank = CampaignRank(StageKey(name) ^ seed);
        if (!best || rank < best_rank) {
            uint32_t candidate = StageHash(name);
            if (candidate) {
                best = name;
                best_rank = rank;
                *hash = candidate;
            }
        }
    }
    if (!best) {
        const char *fallback = StageRelativePath(g_game->start_stage);
        if (fallback && (*hash = StageHash(fallback))) return fallback;
    }
    return best;
}

static uint32_t SetMatchStage(const char *name, uint32_t hash)
{
    if (!name || !hash) return 0;
    g_onlineStage = FindStage(StageKey(name));
    snprintf(match_stage, sizeof(match_stage), "%s", name);
    match_stage_hash = hash;
    return hash;
}

/* Reserve team colors and earlier CPU picks before choosing the next opponent. */
static unsigned CampaignColors(const NpSession *np, int index, int opponents)
{
    uint32_t key = FighterKey(index);
    unsigned used = 0;
    for (int side = 0; side < 2; ++side) {
        int count = side ? opponents : Np_RosterSize(np, 0);
        for (int k = 0; k < count; ++k) {
            int slot = Np_FighterSlot(np, side, k);
            if (FighterKey(online_fighters[slot]) == key)
                used |= 1u << online_palettes[slot];
        }
    }
    return used;
}

static int CampaignCpuPalette(const NpSession *np, int index, int opponents)
{
    int preferred = g_game->char_info[index].pal_defaults[0];
    unsigned used = CampaignColors(np, index, opponents);
    if (HasPalette(index, preferred) && !(used & (1u << (preferred - 1)))) return preferred;
    return AvailablePalette(index, used, 0, 1);
}

static uint32_t CampaignPrepare(int mode)
{
    int n = g_game->char_count, size = Np_TeamSize(mode), cpu[4];
    CampaignEntry *pool = calloc(n, sizeof(*pool));
    if (!pool) return 0;
    for (int i = 0; i < n; ++i)
        pool[i] = (CampaignEntry){i, g_game->char_info[i].order, FighterKey(i), 0};
    campaign.length = CampaignDraw(pool, n, g_game->team_maxmatches, mode,
                                   campaign.seed, campaign.wave, cpu);
    free(pool);
    if (!campaign.length) {
        Log_Printf("Online campaign: no opponents for wave %d. Check order and team.maxmatches.\n", campaign.wave);
        return 0;
    }
    uint32_t meta[] = {mode, campaign.seed, campaign.wave, campaign.length};
    uint32_t h = Fnv(2166136261u, meta, sizeof(meta));
    h = Fnv(h, campaign.life, sizeof(campaign.life));
    for (int k = 0; k < size; ++k) {
        const NpSession *np = Online_Selection();
        int index = cpu[k], pal = CampaignCpuPalette(np, index, k);
        if (!pal) {
            /* A repeat with an exhausted palette set needs another fighter. */
            uint32_t best = 0, key_best = 0;
            for (int i = 0; i < n; ++i) {
                uint32_t key = FighterKey(i);
                uint32_t rank = CampaignRank(key ^ campaign.seed ^ CampaignRank(campaign.wave + k));
                int color = CampaignCpuPalette(np, i, k);
                if (color && (!pal || rank < best || (rank == best && key < key_best))) {
                    index = i;
                    pal = color;
                    best = rank;
                    key_best = key;
                }
            }
            if (!pal) {
                Log_Printf("Online campaign: not enough distinct fighter palettes for this roster.\n");
                return 0;
            }
            cpu[k] = index;
        }
        uint32_t content = CharHash(index);
        if (!content) {
            Log_Printf("Online campaign: cannot verify CPU fighter %s%s.\n",
                       g_game->char_info[index].dir, g_game->char_info[index].def_file);
            return 0;
        }
        uint32_t entry[] = {FighterKey(index), pal, content};
        h = Fnv(h, entry, sizeof(entry));
        online_fighters[Np_FighterSlot(Online_Selection(), 1, k)] = index;
        online_palettes[Np_FighterSlot(Online_Selection(), 1, k)] = pal - 1;
    }
    uint32_t stage_hash = 0;
    const char *name = CampaignStage(cpu, size, &stage_hash);
    if (!SetMatchStage(name, stage_hash)) {
        Log_Printf("Online campaign: no stage with readable assets for wave %d.\n", campaign.wave);
        return 0;
    }
    uint32_t stage[] = {StageKey(name), stage_hash};
    h = Fnv(h, stage, sizeof(stage));
    return h ? h : 1;
}

static int CampaignStart(NpMatchConfig *cfg)
{
    if (cfg->mode < NP_ARCADE_2) return 1;
    memset(&campaign, 0, sizeof(campaign));
    campaign.seed = cfg->seed;
    uint32_t hash = CampaignPrepare(cfg->mode);
    if (!hash) return 0;
    cfg->hash_char[1] = Fnv(cfg->hash_char[1], &hash, sizeof(hash));
    return 1;
}

static void CampaignResult(OnlineMenuState *st)
{
    NpSession *np = Online_Selection();
    if (np->cfg.mode < NP_ARCADE_2) return;
    st->finished = campaign.wave + (st->winner == 1);
    st->total = campaign.length;
    st->cleared = st->winner == 1 && st->finished == st->total;
    if (st->cleared || (np->cfg.mode >= NP_SURVIVAL_2 && st->winner != 1)) {
        campaign.wave = 0;
        campaign.seed = np->cfg.seed * 1664525u + 1013904223u;
    } else if (st->winner == 1) {
        ++campaign.wave;
        st->advance_campaign = 1;
    }
    if (st->cleared || st->winner != 1) memset(campaign.life, 0, sizeof(campaign.life));
    np->next_match_hash = CampaignPrepare(np->cfg.mode);
    st->campaign_error = !np->next_match_hash;
    if (st->advance_campaign && !st->campaign_error) st->choice = NP_RESULT_CONTINUE;
}

/* A repeated fighter needs one read per roster, even with different pal
 * selections. The handshake still binds each individual slot and palette. */
static uint32_t RosterContent(int index, int ids[8], uint32_t hashes[8], int *count)
{
    for (int i = 0; i < *count; ++i)
        if (ids[i] == index) return hashes[i];
    uint32_t hash = CharHash(index);
    ids[*count] = index;
    hashes[(*count)++] = hash;
    return hash;
}

/* The pair protocol sends one pick list per device. Group matches
 * already send the assembled, interleaved roster. */
static int PickSlot(const NpSession *np, int seat, int k)
{
    if (np->lineup.active)
        for (int i = 0; i < 8; ++i)
            if (np->lineup.picker[i] == seat && np->lineup.ordinal[i] == k) return i;
    return 2*k + seat;
}

/* The guest computes the hashes of what the host named, with its own files. */
static int ResolveRoster(const NpSession *np, NpMatchConfig *cfg)
{
    if (!cfg->mode || cfg->mode > NP_LAST_MODE) return 0;
    int ids[8], count = 0;
    uint32_t hashes[8];
    for (int side = 0; side < 2; ++side) {
        const NpPick *pick = &np->picks[side];
        int picks = np->group.count ? Np_GroupRosterCount(np, side) : Np_PickerCount(np, cfg->mode, side);
        if (picks && (!pick->locked || pick->selected + 1 != picks)) return 0;
        uint32_t hash = 2166136261u;
        for (int k = 0; k < picks; ++k) {
            uint32_t key = k < pick->selected ? pick->previous[k] : pick->fighter;
            int palette = k < pick->selected ? pick->colors[k] : pick->palette;
            int index = FindFighter(key);
            if (index < 0) {
                snprintf(probe_fault, sizeof(probe_fault), "personagem %d do time %d: nao esta no select.def deste aparelho", k + 1, side + 1);
                return 0;
            }
            if (!HasPalette(index, palette)) {
                snprintf(probe_fault, sizeof(probe_fault), "%.40s: paleta %d nao existe neste aparelho", g_game->char_info[index].def_file, palette);
                return 0;
            }
            uint32_t content = RosterContent(index, ids, hashes, &count);
            if (!content) return 0;
            uint32_t entry[] = { key, palette, content };
            hash = Fnv(hash, entry, sizeof(entry));
            int slot = np->group.count ? 2*k + side : PickSlot(np, side, k);
            online_fighters[slot] = index;
            online_palettes[slot] = palette - 1;
        }
        cfg->hash_char[side] = hash;
    }
    for (int i = 0; i < 8; ++i) {
        if (!Np_LineupHasSlot(np, i)) continue;
        uint32_t key = FighterKey(online_fighters[i]);
        for (int j = 0; j < i; ++j) {
            if (Np_LineupHasSlot(np, j) && online_palettes[i] == online_palettes[j] &&
                key == FighterKey(online_fighters[j])) {
                snprintf(probe_fault, sizeof(probe_fault), "same fighter and palette used twice");
                return 0;
            }
        }
    }
    return 1;
}

/* Campaigns pick their opponents and stage together. Competitive modes
 * resolve the shared vote against the local stage list. */
static uint32_t PrepareSelectionStage(const NpSession *np, NpMatchConfig *cfg)
{
    if (!Np_VotesForStage(cfg->mode))
        return CampaignStart(cfg) ? match_stage_hash : 0;
    const char *name = StageName(FindStage(Np_StageWinner(np, cfg->seed)));
    return name ? SetMatchStage(name, StageHash(name)) : 0;
}

static int GuestProbe(void *user, const NpMatchConfig *host, NpMatchConfig *local)
{
    (void)user;
    probe_fault[0] = 0;
    *local = *host;
    local->engine_version = EngineVersion();
    local->rules_hash = RulesHash(host->rounds, host->mode, host->team, host->logical_width,
                                  &Online_Selection()->lineup);
    local->hash_shared = SharedHash();
    if (!ResolveRoster(Online_Selection(), local)) return 0;
    local->hash_stage = PrepareSelectionStage(Online_Selection(), local);
    /* Let the config comparison report a stage mismatch if the two draws
     * land on different paths, even when the files have identical bytes. */
    if (local->hash_stage && StageKey(host->stage) != StageKey(match_stage))
        local->hash_stage = 0;
    return local->hash_char[0] && local->hash_char[1] && local->hash_shared;
}


/* ---------------------------------------------------------------- naming the file behind a mismatch */

static const char *ContentFault(void *user) { (void)user; return probe_fault; }

static const char *FighterName(int index) { return g_game->char_info[index].def_file; }

/* Candidate entities of a mismatch, in the order they are asked: shared files, the stage, then the roster. */
static int ContentEntity(uint32_t mismatch, int index, int *kind, uint32_t *key, const char **stage, int *fighter)
{
    NpSession *np = Online_Selection();
    int mode = np->cfg.mode, n = 0;
    int campaign_mode = !Np_VotesForStage(mode);
    uint32_t seen[8];
    int seen_count = 0;
    if (mismatch & NP_MM_SHARED) {
        if (n++ == index) { *kind = CD_ENTITY_SHARED; *key = 0; return 1; }
    }
    if ((mismatch & NP_MM_STAGE) || (campaign_mode && (mismatch & NP_MM_CHAR1))) {
        const char *name = np->cfg.stage[0] ? np->cfg.stage : match_stage;
        if (name[0] && n++ == index) { *kind = CD_ENTITY_STAGE; *key = StageKey(name); *stage = name; return 1; }
    }
    for (int team = 0; team < 2; ++team) {
        for (int k = 0; k < Np_RosterSize(np, team); ++k) {
            int slot = Np_FighterSlot(np, team, k);
            int hash_side = campaign_mode && team == 0 ? k % 2 : team;
            if (np->lineup.active && !np->group.count && !(campaign_mode && team == 1))
                hash_side = np->lineup.picker[slot];
            if (!(mismatch & (hash_side ? NP_MM_CHAR1 : NP_MM_CHAR0))) continue;
            int f = online_fighters[slot];
            if (f < 0 || f >= g_game->char_count) continue;
            uint32_t fighter_key = FighterKey(f);
            int dup = 0;
            for (int i = 0; i < seen_count; ++i) dup |= seen[i] == fighter_key;
            if (dup) continue;
            seen[seen_count++] = fighter_key;
            if (n++ == index) { *kind = CD_ENTITY_CHAR; *fighter = f; *key = fighter_key; return 1; }
        }
    }
    return 0;
}

static int ContentEnumerate(void *user, uint32_t mismatch, int index, int *kind, uint32_t *key, CdManifest *out, char *name)
{
    const char *stage = NULL;
    int fighter = -1;
    (void)user;
    if (!ContentEntity(mismatch, index, kind, key, &stage, &fighter)) return 0;
    name[0] = 0;
    if (*kind == CD_ENTITY_SHARED) { SharedManifest(out); snprintf(name, 40, "%s", Cd_EntityName(*kind)); }
    else if (*kind == CD_ENTITY_STAGE) { StageManifest(stage, out); snprintf(name, 40, "cenario %.30s", stage); }
    else { CharManifest(fighter, out); snprintf(name, 40, "%s", FighterName(fighter)); }
    return 1;
}

static int ContentBuild(void *user, int kind, uint32_t key, CdManifest *out, char *name)
{
    (void)user;
    name[0] = 0;
    if (kind == CD_ENTITY_SHARED) { SharedManifest(out); snprintf(name, 40, "%s", Cd_EntityName(kind)); return 1; }
    if (kind == CD_ENTITY_STAGE) {
        const char *stage = match_stage[0] && StageKey(match_stage) == key ? match_stage : StageName(FindStage(key));
        if (!stage) return 0;
        StageManifest(stage, out);
        snprintf(name, 40, "cenario %.30s", stage);
        return 1;
    }
    if (kind == CD_ENTITY_CHAR) {
        int f = FindFighterByKey(key, 1);
        if (f < 0) return 0;
        CharManifest(f, out);
        snprintf(name, 40, "%s", FighterName(f));
        return 1;
    }
    return 0;
}

void Online_ContentHooks(NpContentHooks *hooks)
{
    *hooks = (NpContentHooks){ContentEnumerate, ContentBuild, ContentFault, NULL};
}

static int StartHost(OnlineSetup *s, int logical_width, const NpTransport *internet)
{
    NpMatchConfig c;
    FillCommon(&c, s->rounds, logical_width);
    snprintf(c.stage, sizeof(c.stage), "%s", s->stage);
    if (!g_game->char_count || !c.hash_shared) return -10;
    c.seed = ((uint32_t)Timer_GetTicks() * 2654435761u) ^ (uint32_t)rand() ^ 0x5bd1e995u;
#ifdef MUGEN_EOS
    if (internet) return Online_Internet(1, &c, NULL, internet);
#endif
    return Online_LanHost((uint16_t)s->port, &c);
}

static int StartJoin(OnlineSetup *s, const NpTransport *internet)
{
    NpMatchConfig c;
    if (!g_game->char_count) return -10;
    FillCommon(&c, s->rounds, NP_VIEW_19_5_9);
#ifdef MUGEN_EOS
    if (internet) return Online_Internet(0, &c, GuestProbe, internet);
#endif
    return Online_LanJoin(s->ip, (uint16_t)s->port, &c, GuestProbe, NULL);
}

/* Build directly from the verified roster. The command line has only four
 * player slots, whereas Simul can place eight fighters on the stage. */
void Online_SetupTeams(void)
{
    GameVars *g = g_game;
    const NpSession *np = Online_Selection();
    int mode = np->cfg.mode;
    g->team_variant = g->arcade_side = g->survival_side = 0;
    Online_BuildLineupTeams(g->teams, mode, np->group.count ? np->group.count : 2,
                            &np->lineup, online_fighters, online_palettes);
    for (int side = 0; side < 2; ++side) {
        g->match_members[side] = g->teams[side].members[0];
        g->player_sides[side] = mode >= NP_ARCADE_2 ? 0 : side;
    }
    snprintf(g->select_stage, sizeof(g->select_stage), "stages/%s", g_cmdline->stage);
}


static void ArmMatch(const OnlineMatchInfo *m)
{
    CmdLineArgs *cl = g_cmdline;
    GameVars *g = g_game;
    int i;

    Online_ApplyMatchRules();
    /* The roster remains available for the entire rematch session. */
    g->teams[0].char_count = g->teams[1].char_count = 0;
    memset(cl->player, 0, sizeof(cl->player));
    snprintf(cl->player[0], sizeof(cl->player[0]), "%s", m->char_name[0]);
    snprintf(cl->player[1], sizeof(cl->player[1]), "%s", m->char_name[1]);
    snprintf(cl->stage, sizeof(cl->stage), "%s", match_stage);
    cl->rounds = Online_Selection()->cfg.mode >= NP_SURVIVAL_2 ? 1 : (m->rounds ? m->rounds : 2);
    g = g_game;
    for (i = 0; i < 4; i++) g->override_color[i] = -1;
    g->override_color[0] = m->pal[0] > 0 ? m->pal[0] - 1 : 0;
    g->override_color[1] = m->pal[1] > 0 ? m->pal[1] - 1 : 1;
    g->select_stage[0] = '\0';
    g->quick_vs = 1;
    g_onlineSimulCameraMode = Online_Selection()->cfg.simul_camera;
    g_onlineQuickVs = 1;
}

/* ---------------------------------------------------------------- screen */

static void EditAddress(OnlineMenuState *st)
{
    const char *configured = st->last_ip[0] ? st->last_ip : st->setup.ip;
    if (!NpUdp_ParseIPv4(configured, st->octets)) {
        if (!NpUdp_ParseIPv4(st->local_ip, st->octets))
            NpUdp_ParseIPv4("192.168.1.1", st->octets);
        st->octets[3] = 1;
    }
    st->field = 3;
    st->editing = 1;
    st->status = NP_IDLE;
}

static void ChangeHostFormat(OnlineMenuState *st, int direction)
{
    st->host_format = (st->host_format + direction + HOST_FORMAT_COUNT) % HOST_FORMAT_COUNT;
}

const char *Lobby_ModeName(int mode)
{
    if (mode == NP_PENDING) return "WAITING FOR HOST";
    if (mode == NP_SINGLE) return "VS MODE";
    if (Np_Turns(mode)) return "TEAM VS - TURNS";
    if (Np_ArcadeCoop(mode)) return "TEAM CO-OP";
    if (mode >= NP_SURVIVAL_2) return "SURVIVAL CO-OP";
    return "TEAM VS - SIMUL";
}

static const char *const networks[] = {
    "LOCAL NETWORK",
#ifdef MUGEN_EOS
    "INTERNET",
#endif
    "DIRECT IPV4", LOBBY_DEFAULT_NAME
};
enum { NETWORK_COUNT = sizeof(networks)/sizeof(networks[0]) };

static int Family(int mode)
{
    return mode == NP_SINGLE ? 0 : mode < NP_ARCADE_2 ? 1 : mode < NP_SURVIVAL_2 ? 2 : 3;
}

static void ChangePort(OnlineMenuState *st, int delta, unsigned in)
{
    delta += 100 * (!!(in & SCREEN_IN_Z) - !!(in & SCREEN_IN_C));
    st->setup.port = 1 + (st->setup.port - 1 + delta + 65535) % 65535;
}

static void HostSettings(OnlineMenuState *st, unsigned in)
{
    int family = Family(st->mode), rows = 4 + !!(st->direct || st->internet);
    int delta = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    int dir = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
    st->field = (st->field + dir + rows) % rows;
    if (in) st->status = NP_IDLE;
    if (!family && dir && (st->field == 1 || st->field == 2)) st->field = dir > 0 ? 3 : 0;
    if (st->field == 0 && delta) {
        static const int bases[] = { NP_SINGLE, NP_SIMUL, NP_ARCADE_2, NP_SURVIVAL_2 };
        st->mode = bases[(family+delta+4)%4];
        st->seats = 2;
    } else if (st->field == 1 && family) {
        if (family == 1) {
            if (delta) st->mode = Np_Turns(st->mode) ? NP_SIMUL : NP_TURNS;
        } else {
            int base = family == 2 ? NP_ARCADE_2 : NP_SURVIVAL_2;
            st->mode = base + (st->mode-base+delta+3)%3;
        }
    } else if (st->field == 2) {
        int variants = Np_LobbySeats(st->mode)-1;
        st->seats = 2 + (st->seats-2+delta+variants)%variants;
    } else if (st->field == 3) ChangeHostFormat(st, delta);
    else if (st->field == 4 && st->direct) ChangePort(st, delta, in);
#ifdef MUGEN_EOS
    else if (st->field == 4 && st->internet) {
        st->host_delay += delta;
        if (st->host_delay > LOBBY_MAX_DELAY) st->host_delay = -1;
        if (st->host_delay < -1) st->host_delay = LOBBY_MAX_DELAY;
    }
#endif
}

/* Transport adapters keep this object alive through selection, rollback
 * and rematches, beyond the lifetime of OnlineMenuState. */
static NpLobby lobby;
static LobbyView room_view;
static int room_internet, room_direct, room_suspended;

static void SyncLobby(uint32_t now)
{
#ifdef MUGEN_EOS
    if (room_internet) EosRoom_Sync(&lobby, now);
#else
    (void)now;
#endif
}

/* Keep the original host and room reachable if the host chooses Main Menu. */
void Online_LobbyBackground(void)
{
    if (!room_suspended || !lobby.host || lobby.phase != LOBBY_OPEN) return;
    uint32_t now = timeGetTime();
    SyncLobby(now);
    Lobby_Update(&lobby, Online_Selection(), now);
}

static void OpenLobby(OnlineMenuState *st)
{
    NpSession *np = Online_Selection();
    NpRoutes routes = NpUdp_Routes();
    st->view = (LobbyView){0};
    room_internet = st->internet;
    room_direct = st->direct;
    room_suspended = 0;
    if (np->is_host) np->cfg.mode = st->mode;
#ifdef MUGEN_EOS
    if (st->internet) {
        routes = EosRoom_Routes();
        if (np->is_host && st->host_delay >= 0) {
            np->auto_delay = 0;
            np->cfg.delay = st->host_delay;
        }
        strcpy(st->view.code, st->code);
    } else
#endif
    {
        const char *ip = np->is_host ? st->local_ip : st->setup.ip;
        snprintf(st->view.address, sizeof(st->view.address), "%s  /  %d",
                 np->is_host && st->direct ? "PUBLIC IPV4" : ip, st->setup.port);
    }
    room_view = st->view;
    uint32_t now = timeGetTime();
    Lobby_Init(&lobby, np, routes, st->player, st->seats, now ^ (uint32_t)rand(), now);
    st->editing = 0;
    st->in_session = 1;
    st->status = NP_HOST_WAITING;
}

static void UpdateLobby(ScreenLoop *screen, OnlineMenuState *st, unsigned in)
{
    uint32_t now = timeGetTime();
#ifdef MUGEN_EOS
    if (st->internet) EosRoom_Sync(&lobby, now);
#endif
    if (lobby.phase < LOBBY_PLAY) {
        if (lobby.me < 0 && (in & SCREEN_IN_BACK)) Lobby_Leave(&lobby);
        else LobbyView_Input(&st->view, &lobby, in, now);
        Lobby_Update(&lobby, Online_Selection(), now);
    }
    if (!st->internet)
        snprintf(st->view.code, sizeof(st->view.code), "%08u", lobby.session%100000000u);
    if (lobby.phase == LOBBY_PLAY) {
#ifdef MUGEN_EOS
        if (st->internet) EosRoom_Sync(&lobby, now);
#endif
        st->status = NP_SELECT;
        screen->done = 1;
    } else if (lobby.phase > LOBBY_PLAY) {
        Online_Cancel();
        st->in_session = 0;
        st->status = NP_IDLE;
        st->message = lobby.phase == LOBBY_KICKED ? "REMOVED BY HOST" :
            lobby.phase == LOBBY_FULL ? "LOBBY FULL" : lobby.phase == LOBBY_TIMEOUT ?
            "CONNECTION LOST" : lobby.phase == LOBBY_VERSION ? "VERSION MISMATCH" : "LOBBY CLOSED";
    }
}

static void Keyboard(OnlineMenuState *st, int kind)
{
    char text[48] = "", unused[48];
    if (kind == ENTRY_NAME) strcpy(text, st->player);
    else if (kind == ENTRY_PORT) snprintf(text, sizeof(text), "%d", st->setup.port);
    else if (kind == ENTRY_IP) {
        const uint8_t *ip = st->octets;
        snprintf(text, sizeof(text), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    }
#ifdef MUGEN_EOS
    else if (kind == ENTRY_CODE && strcmp(st->code, "00000000")) strcpy(text, st->code);
#endif
    if (!Mugen_OnlineEntry(kind, text, unused, sizeof(unused))) st->entry = kind;
}

static void PollKeyboard(OnlineMenuState *st)
{
    char text[48];
    int ok = Mugen_OnlineEntry(ENTRY_POLL, "", text, sizeof(text));
    if (!ok) return;
    int kind = st->entry;
    st->entry = 0;
    if (ok < 0) return;
    if (kind == ENTRY_NAME && Lobby_NameValid(text)) strcpy(st->player, text);
    else if (kind == ENTRY_PORT) {
        int port = atoi(text);
        if (port > 0 && port <= 65535) {
            st->setup.port = port;
            st->status = NP_IDLE;
        }
        if (st->sel == 0) st->field = 0;
    } else if (kind == ENTRY_IP) {
        if (!NpUdp_ParseIPv4(text, st->octets)) { st->status = -2; return; }
        if (st->direct) Keyboard(st, ENTRY_PORT);
    }
#ifdef MUGEN_EOS
    else if (kind == ENTRY_CODE && strlen(text) == ROOM_DIGITS) strcpy(st->code, text);
#endif
}

static void ConnectLobby(OnlineMenuState *st)
{
    int r;
    if (st->sel == 0) {
        r = StartHost(&st->setup, lobby_formats[st->host_format].width, NULL);
    } else {
        uint8_t *ip = st->octets;
        if (!ip[0] || ip[0] >= 224) { st->status = -2; return; }
        snprintf(st->last_ip, sizeof(st->last_ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        snprintf(st->setup.ip, sizeof(st->setup.ip), "%s", st->last_ip);
        r = StartJoin(&st->setup, NULL);
    }
    if (r) {
        Online_Cancel();
        st->status = r;
        return;
    }
    OpenLobby(st);
}

static int Menu_Init(ScreenLoop *screen, OnlineMenuState *st)
{
    st->network_menu = 1;
    if (Mugen_OnlineEntry(ENTRY_LOAD, "", st->player, sizeof(st->player)) < 1 ||
        !Lobby_NameValid(st->player)) strcpy(st->player, LOBBY_DEFAULT_NAME);
    st->mode = NP_SINGLE;
    st->seats = 2;
#ifdef MUGEN_EOS
    st->host_delay = -1;
    strcpy(st->code, "00000000");
#endif
    st->host_format = 2; /* keep 19.5:9 as the initial room format */
    if (!st->rematch) {
        LoadSetup(&st->setup);
        if (room_suspended) {
            room_suspended = 0;
            st->in_session = 1;
            st->network_menu = 0;
            st->internet = room_internet;
            st->direct = room_direct;
            st->view = room_view;
        }
    }
    if (g_motifOptions.enabled) {
        screen->bg = MotifUI_Background(g_game->option_bg);
        screen->scale = (float)g_game->motif_scale;
    }
    return 1;
}
static int Menu_End(ScreenLoop *screen, OnlineMenuState *st) { (void)screen; (void)st; return 1; }
static int Menu_Tick(ScreenLoop *screen, void *st)
{
    (void)st;
    /* Screen_Run exits on fade_out, not on the menu result alone. */
    if (screen->done) {
        screen->fade_out = 1;
        screen->fade_ticks = 0;
    }
    return 1;
}

#ifdef MUGEN_EOS
static void InternetUpdate(ScreenLoop *screen, OnlineMenuState *st, unsigned in)
{
    if (in & SCREEN_IN_BACK) {
        if (st->browsing) {
            Online_Cancel();
            st->browsing = 0;
        } else if (st->connecting) {
            Online_Cancel();
            st->connecting = 0;
            st->editing = st->sel == 1;
        } else if (st->editing) st->editing = 0;
        else { st->network_menu = 1; st->sel = 1; }
        st->status = NP_IDLE;
        return;
    }
    if (st->browsing) {
        int n = EosRoom_Count();
        int dir = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
        if (n > 0) st->room_index = (st->room_index + n + dir) % n;
        if (in & SCREEN_IN_Z) {
            st->room_index = 0;
            EosRoom_Refresh(timeGetTime());
        } else if ((in & SCREEN_IN_CONFIRM) && EosRoom_Choose(st->room_index, st->code, timeGetTime())) {
            st->browsing = 0;
            st->connecting = 1;
        }
        return;
    }
    if (st->connecting) {
        NpTransport tr;
        if (!EosRoom_Transport(&tr)) return;
        st->connecting = 0;
        st->status = st->sel ? StartJoin(&st->setup, &tr) : StartHost(&st->setup, lobby_formats[st->host_format].width, &tr);
        if (st->status < 0) { Online_Cancel(); return; }
        OpenLobby(st);
        return;
    }
    if (st->editing && st->sel == 0) {
        HostSettings(st, in);
    } else if (st->editing) {
        if (in & SCREEN_IN_Z) { Keyboard(st, ENTRY_CODE); return; }
        if (in & SCREEN_IN_LEFT) st->field = (st->field + ROOM_DIGITS - 1) % ROOM_DIGITS;
        if (in & SCREEN_IN_RIGHT) st->field = (st->field + 1) % ROOM_DIGITS;
        int delta = !!(in & SCREEN_IN_UP) - !!(in & SCREEN_IN_DOWN);
        st->code[st->field] = '0' + (st->code[st->field] - '0' + delta + 10) % 10;
    } else {
        if (in & (SCREEN_IN_UP | SCREEN_IN_DOWN)) st->sel = (st->sel + (in & SCREEN_IN_UP ? 3 : 1)) % 4;
        if (in & SCREEN_IN_CONFIRM) {
            if (st->sel == 3) { st->network_menu = 1; st->sel = 1; return; }
            if (st->sel == 2) {
                Online_Cancel();
                st->room_index = 0;
                st->browsing = 1;
                EosRoom_Start(0, NULL, 0, 0, timeGetTime());
                return;
            }
            st->editing = 1;
            st->field = 0;
            if (!st->sel) st->host_delay = -1;
            else Keyboard(st, ENTRY_CODE);
            return;
        }
    }
    if (in & SCREEN_IN_CONFIRM) {
        Online_Cancel();
        LoadSetup(&st->setup);
        st->status = NP_IDLE;
        st->editing = 0;
        st->connecting = 1;
        EosRoom_Start(!st->sel, st->code, st->mode, st->seats, timeGetTime());
    }
}
#endif

static void OnlineMenuSound(unsigned input)
{
    const TitleInfo *title = &g_game->title_info;
    const int *sound = input & SCREEN_IN_BACK ? title->cancel_snd :
                       input & (SCREEN_IN_CONFIRM | SCREEN_IN_Y) ? title->done_snd : title->move_snd;
    if (input) Sound_PlaySystem(g_game->motif_snd, sound[0], -1, sound[1], 100.0);
}

static int ResultRows(void) { return Np_VotesForStage(Online_Selection()->cfg.mode) ? 4 : 3; }

static int ResultChoice(int row)
{
    return NP_RESULT_CONTINUE + row + (ResultRows() == 3 && row > 0);
}

static int ResultUpdate(ScreenLoop *screen, OnlineMenuState *st, unsigned in)
{
    NpSession *np = Online_Selection();
    if (screen->done) return 1;
    if (!st->choice && screen->ticks >= 15) {
        int rows = ResultRows();
        int dir = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
        st->sel = (st->sel + dir + rows) % rows;
        OnlineMenuSound(in & (SCREEN_IN_UP | SCREEN_IN_DOWN));
        if (in & SCREEN_IN_CONFIRM) {
            int choice = ResultChoice(st->sel);
            if (choice != NP_RESULT_CONTINUE || !st->campaign_error) {
                st->choice = choice;
                OnlineMenuSound(SCREEN_IN_CONFIRM);
            }
        }
    }

    st->status = Online_RematchPoll(st->choice);
    if (!np->is_host && lobby.phase != LOBBY_PLAY) st->status = NP_DISCONNECTED;
    if (st->status == NP_SELECT || st->status == NP_PLAYING) {
        st->ready = Online_Ready(&st->info);
        screen->done = 1;
    } else if (st->status != NP_REMATCH && st->status != NP_CONNECTING) {
        uint32_t now = timeGetTime();
        if (!st->return_wait) st->return_wait = now ? now : 1;
        if (np->is_host || Lobby_WaitForReturn(&lobby, now)) {
            if (np->is_host || st->choice != NP_RESULT_MENU) {
                Lobby_Reopen(&lobby, np, now);
                SyncLobby(now);
                st->resume_lobby = 1;
            } else {
                Lobby_Leave(&lobby);
            }
            screen->done = 1;
        } else if (lobby.phase > LOBBY_PLAY || now - st->return_wait > 6000u) {
            screen->done = 1;
        }
    }
    return 1;
}

static int Menu_Update(ScreenLoop *screen, OnlineMenuState *st)
{
    unsigned in = screen->input;

    if (st->rematch) return ResultUpdate(screen, st, in);
    if (st->entry) { PollKeyboard(st); return 1; }
    OnlineMenuSound(in);
    if (st->in_session) { UpdateLobby(screen, st, in); return 1; }
    if (in) st->message = NULL;
    if (st->network_menu) {
        int dir = !!(in & SCREEN_IN_DOWN) - !!(in & SCREEN_IN_UP);
        st->sel = (st->sel + dir + NETWORK_COUNT) % NETWORK_COUNT;
        if (in & SCREEN_IN_BACK) screen->done = 1;
        else if ((in & SCREEN_IN_CONFIRM) && st->sel == NETWORK_COUNT-1) Keyboard(st, ENTRY_NAME);
        else if (in & SCREEN_IN_CONFIRM) {
            st->direct = st->sel == NETWORK_COUNT-2;
            st->internet = !st->direct && st->sel == 1;
            st->sel = st->network_menu = st->status = 0;
        }
        return 1;
    }
#ifdef MUGEN_EOS
    if (st->internet) { InternetUpdate(screen, st, in); return 1; }
#endif
    if (!st->editing &&
        ((in & SCREEN_IN_BACK) || ((in & SCREEN_IN_CONFIRM) && st->sel == 2))) {
        st->network_menu = 1;
        st->sel = st->direct ? NETWORK_COUNT-2 : 0;
        return 1;
    }
    if (st->editing) {
        if (in & SCREEN_IN_BACK) { st->editing = 0; st->status = NP_IDLE; return 1; }
        if (st->sel == 0) {
            HostSettings(st, in);
            if ((in & SCREEN_IN_CONFIRM) && st->direct && st->field == 4) Keyboard(st, ENTRY_PORT);
            else if (in & SCREEN_IN_CONFIRM) ConnectLobby(st);
            return 1;
        }
        if (in & SCREEN_IN_Z) { Keyboard(st, st->field == 4 ? ENTRY_PORT : ENTRY_IP); return 1; }
        const int fields = 5;
        if (in & SCREEN_IN_LEFT) st->field = (st->field + fields-1) % fields;
        if (in & SCREEN_IN_RIGHT) st->field = (st->field + 1) % fields;
        int delta = !!(in & SCREEN_IN_UP) - !!(in & SCREEN_IN_DOWN) -
                    10 * !!(in & SCREEN_IN_C);
        if (st->field == 4) {
            int port = st->setup.port;
            ChangePort(st, !!(in & SCREEN_IN_UP) - !!(in & SCREEN_IN_DOWN), in);
            if (st->setup.port != port) st->status = NP_IDLE;
        } else if (delta) {
            st->octets[st->field] = (uint8_t)(st->octets[st->field] + delta);
            st->status = NP_IDLE;
        }
        if (in & SCREEN_IN_CONFIRM) ConnectLobby(st);
        return 1;
    }
    if (in & (SCREEN_IN_UP | SCREEN_IN_DOWN)) {
        st->sel = (st->sel + (in & SCREEN_IN_UP ? 2 : 1)) % 3;
        st->status = NP_IDLE;
    }
    if (in & SCREEN_IN_BACK) { screen->done = 1; return 1; }
    if (in & SCREEN_IN_CONFIRM) {
        if (st->sel == 2) { screen->done = 1; return 1; }
        LoadSetup(&st->setup);
        NpUdp_LocalIPv4(st->local_ip);
        if (st->sel == 1) { EditAddress(st); Keyboard(st, ENTRY_IP); }
        else {
            st->field = 0;
            st->editing = 1;
            st->status = NP_IDLE;
        }
    }
    return 1;
}

/* The fallback uses the same positions without requiring Espelho assets. */
void LobbyText(const char *s, int x, int y, int width, int height, int bank)
{
    if (g_motifOptions.enabled) MotifUI_OnlineText(s, x, y, width, height, bank);
    else Font_DrawText(s, height < 32 ? g_game->font_small : g_game->font_medium,
                       x * g_targetWidth / 1280, y * g_targetHeight / 720, FONT_ALIGN_CENTER,
                       0, bank == 2 ? 90 : 256, bank == 1 ? 196 : 242, bank == 1 ? 66 : 256);
}

static void LobbyRow(const char *s, int y, int active, int arrows)
{
    float k = active ? 1.f : .9f;
    if (g_motifOptions.enabled) MotifUI_OnlineRow(active, arrows, 640, y, k);
    LobbyText(s, 640, y, 395, active ? 38 : 33, active ? 1 : 0);
}

static int CenteredRowY(int row, int count, int center, int spacing)
{
    return center + (2 * row - count + 1) * spacing / 2;
}

static void DrawOnlineTitle(void)
{
    if (!g_motifOptions.enabled || !MotifUI_OnlineTitle())
        LobbyText("ONLINE", 640, 54, 295, 52, 1);
}

typedef struct {
    OnlineIcon icon;
    int width;
    const char *label;
} OnlineHint;

static void DrawHintIcon(OnlineIcon icon, int x, int y)
{
    static const char *const fallback[] = { "A", "B", "Z", "<", ">", "^", "V" };
    if (!g_motifOptions.enabled || !MotifUI_OnlineIcon(icon, x, y))
        LobbyText(fallback[icon], x, y, 25, 24, icon == ONLINE_ICON_A ? 1 : 2);
}

static int HintIconCount(OnlineIcon icon)
{
    return icon == ONLINE_ICON_LEFT || icon == ONLINE_ICON_UP ? 2 : 1;
}

static void DrawHints(int y, const OnlineHint *hints, int count)
{
    const int icon_width = 29, label_gap = 6, hint_gap = 25;
    int total = (count - 1) * hint_gap;
    for (int i = 0; i < count; i++)
        total += HintIconCount(hints[i].icon) * icon_width + label_gap + hints[i].width;
    int x = 640 - total / 2;
    for (int i = 0; i < count; i++) {
        const OnlineHint *hint = &hints[i];
        for (int j = 0; j < HintIconCount(hint->icon); j++) {
            DrawHintIcon(hint->icon + j, x + icon_width / 2, y);
            x += icon_width;
        }
        x += label_gap;
        LobbyText(hint->label, x + hint->width / 2, y, hint->width, 24, 0);
        x += hint->width + hint_gap;
    }
}

#define ONLINE_HINTS(y, ...) do { \
    const OnlineHint hints[] = { __VA_ARGS__ }; \
    DrawHints(y, hints, sizeof(hints) / sizeof(hints[0])); \
} while (0)

static void DrawRematch(const OnlineMenuState *st)
{
    const char *winner = st->winner == 1 ? "TEAM 1 WINS" : st->winner == 2 ? "TEAM 2 WINS" : "DRAW";
    const char *status = st->status == NP_CONNECTING ? "STARTING MATCH" :
        st->return_wait ? "RETURNING TO LOBBY" :
        st->campaign_error ? "CHECK TEAM AND STAGE FILES" :
        st->choice ? "WAITING FOR PLAYERS" : "CHOOSE AN OPTION";
    char summary[64];
    if (st->total < 0) snprintf(summary, sizeof(summary), "%d WINS  /  %s", st->finished, status);
    else if (st->total > 0)
        snprintf(summary, sizeof(summary), "%d / %d  %s", st->finished, st->total, status);
    else snprintf(summary, sizeof(summary), "%s", status);

    if (g_motifOptions.enabled) MotifUI_Art(1, 0, 0, 0);
    else g_gfxFillRect(0, 0, g_targetWidth - 1, g_targetHeight - 1, Video_MapRGB(6, 14, 36));
    LobbyText(winner, 640, 151, 414, 58, 1);
    LobbyText(summary, 640, 214, 452, 27, 2);
    int rows = ResultRows();
    static const char *const labels[] = { "CHARACTER SELECT", "RETURN TO LOBBY", "MAIN MENU" };
    for (int i = 0; i < rows; ++i) {
        int choice = ResultChoice(i);
        const char *label = choice == NP_RESULT_CONTINUE ? (rows == 4 ? "REMATCH" : "CONTINUE") :
                            labels[choice - NP_RESULT_CHARACTERS];
        LobbyRow(label, CenteredRowY(i, rows, 396, 76), i == st->sel, 0);
    }
    ONLINE_HINTS(665, {ONLINE_ICON_UP, 79, "SELECT"}, {ONLINE_ICON_A, 110, "CONFIRM"});
}

static void DrawHostSettings(const OnlineMenuState *st, int internet)
{
    static const char *const families[] = { "VS MODE", "TEAM VS", "TEAM CO-OP", "SURVIVAL CO-OP" };
    char rows[5][48];
    snprintf(rows[0], 48, "%s", families[Family(st->mode)]);
    if (Family(st->mode) == 1) snprintf(rows[1], 48, "%s", Np_Turns(st->mode) ? "TURNS" : "SIMUL");
    else if (Family(st->mode) >= 2) snprintf(rows[1], 48, "CPU NUMBER  %d", Np_TeamSize(st->mode));
    else snprintf(rows[1], 48, "SINGLE 1V1");
    snprintf(rows[2], 48, "PLAYER LIMIT  %d / %d", st->seats, Np_LobbySeats(st->mode));
    snprintf(rows[3], 48, "SCREEN FORMAT   %s", lobby_formats[st->host_format].label);
    snprintf(rows[4], 48, "UDP PORT   %d", st->setup.port);
#ifdef MUGEN_EOS
    if (internet) {
        if (st->host_delay < 0) strcpy(rows[4], "INPUT DELAY   AUTO");
        else snprintf(rows[4], 48, "INPUT DELAY   %dF", st->host_delay);
    }
#endif
    int fields = 4 + !!(internet || st->direct);
    int single = st->mode == NP_SINGLE;
    int visible = fields - 2 * single;
    for (int row = 0; row < visible; ++row) {
        int field = row + 2 * (single && row > 0);
        LobbyRow(rows[field], CenteredRowY(row, visible, 340, 81), field == st->field, 1);
    }
    if (st->status < 0)
        LobbyText(st->status == -1 ? "CANNOT OPEN PORT" : "CHECK GAME FILES", 640, 603, 440, 24, 1);
    int edit_port = st->direct && st->field == 4;
    ONLINE_HINTS(660, {ONLINE_ICON_A, edit_port ? 109 : 148, edit_port ? "EDIT PORT" : "CREATE ROOM"},
                 {ONLINE_ICON_B, 57, "BACK"});
    ONLINE_HINTS(698, {ONLINE_ICON_UP, 79, "SELECT"}, {ONLINE_ICON_LEFT, 88, "CHANGE"});
}

static int Menu_Draw(ScreenLoop *screen, OnlineMenuState *st)
{
    (void)screen;
    if (g_game->skip_draw) return 1;
    if (st->rematch) {
        if (st->advance_campaign && !st->campaign_error) {
            g_gfxFillRect(0, 0, g_targetWidth - 1, g_targetHeight - 1, Video_MapRGB(6, 14, 36));
            LobbyText("LOADING NEXT MATCH", 640, 360, 460, 38, 0);
        } else DrawRematch(st);
        return 1;
    }
    if (g_motifOptions.enabled) {
        if (!st->in_session || lobby.me < 0) MotifUI_Art(1, 0, 0, 0);
    } else g_gfxFillRect(0, 0, g_targetWidth - 1, g_targetHeight - 1, Video_MapRGB(6, 14, 36));

    if (st->in_session) {
        if (lobby.me >= 0) LobbyView_Draw(&st->view, &lobby, timeGetTime());
        else {
            DrawOnlineTitle();
            LobbyRow("CONNECTING", 340, 0, 1);
            ONLINE_HINTS(665, {ONLINE_ICON_B, 57, "BACK"});
        }
        return 1;
    }
    char detail[80];
    DrawOnlineTitle();
    if (st->network_menu) {
        for (int i = 0; i < NETWORK_COUNT; ++i)
            LobbyRow(i == NETWORK_COUNT-1 ? st->player : networks[i],
                     CenteredRowY(i, NETWORK_COUNT, 345, 94), i == st->sel, 0);
        return 1;
    }
#ifdef MUGEN_EOS
    if (st->internet) {
        if (!st->editing || st->sel != 0) LobbyText("INTERNET", 640, 135, 382, 28, 2);
        if (st->browsing) {
            int n = EosRoom_Count();
            int selected = n > 0 && st->room_index >= n ? n - 1 : st->room_index;
            int first = selected / 4 * 4;
            int visible = n - first > 4 ? 4 : n - first;
            if (n <= 0) LobbyRow(EosRoom_Status(), 340, 0, 1);
            for (int i = 0; i < visible; ++i) {
                int index = first + i;
                const EosListing *r = EosRoom_Result(index);
                if (!r) break;
                snprintf(detail, sizeof(detail), "%s  %d/%d  %s", Lobby_ModeName(r->mode), r->members, r->capacity, r->code);
                LobbyRow(detail, CenteredRowY(i, visible, 345, 86), index == selected, 1);
            }
            ONLINE_HINTS(670, {ONLINE_ICON_A, 53, "JOIN"}, {ONLINE_ICON_Z, 99, "REFRESH"},
                         {ONLINE_ICON_B, 57, "BACK"});
            return 1;
        }
        if (st->editing && st->sel == 0) {
            DrawHostSettings(st, 1);
        } else if (st->editing) {
            LobbyText("ROOM CODE", 640, 234, 350, 32, 0);
            if (g_motifOptions.enabled) MotifUI_OnlineRow(1, 1, 640, 340, 1);
            for (int i = 0; i < ROOM_DIGITS; i++) {
                char digit[] = { st->code[i], 0 };
                int active = st->field == i;
                LobbyText(digit, 472 + i*48, 340, 44, active ? 48 : 34, active ? 1 : 0);
            }
            ONLINE_HINTS(657, {ONLINE_ICON_A, 53, "JOIN"}, {ONLINE_ICON_B, 57, "BACK"});
            ONLINE_HINTS(696, {ONLINE_ICON_LEFT, 79, "SELECT"}, {ONLINE_ICON_UP, 88, "CHANGE"},
                         {ONLINE_ICON_Z, 119, "KEYBOARD"});
        } else if (st->connecting) {
            const char *msg = st->status == NP_MISMATCH ? "VERSION MISMATCH" :
                st->status == NP_DISCONNECTED ? "CONNECTION LOST" : EosRoom_Status();
            LobbyRow(msg, 252, 0, 1);
            LobbyText("ROOM CODE", 640, 339, 315, 26, 2);
            LobbyRow(st->code, 409, 0, 1);
            ONLINE_HINTS(665, {ONLINE_ICON_B, 57, "BACK"});
        } else {
            static const char *const entries[] = { "HOST MATCH", "JOIN BY CODE", "BROWSE ROOMS", "BACK" };
            for (int i = 0; i < 4; ++i)
                LobbyRow(entries[i], CenteredRowY(i, 4, 345, 86), st->sel == i, 0);
            LobbyText(st->message ? st->message : st->status < 0 ? "CHECK GAME FILES" : "VERSUS AND CO-OP", 640, 540, 380, 28, 2);
        }
        return 1;
    }
#endif
    if (st->editing && st->sel == 0) {
        DrawHostSettings(st, 0);
        return 1;
    }
    if (st->editing) {
        const int address_y = 294;
        LobbyText("HOST IP", 640, address_y - 98, 356, 36, 2);
        if (g_motifOptions.enabled) MotifUI_OnlineRow(st->field != 4, 1, 640, address_y, 1);
        for (int i = 0; i < 4; ++i) {
            int x = 496 + i * 96;
            int active = st->field == i;
            char part[4];
            snprintf(part, sizeof(part), "%u", st->octets[i]);
            LobbyText(part, x, address_y, 72, active ? 42 : 33, active ? 1 : 0);
            if (i < 3) LobbyText(".", x + 48, address_y + 4, 24, 37, 2);
        }
        snprintf(detail, sizeof(detail), "UDP PORT  %d", st->setup.port);
        LobbyRow(detail, 394, st->field == 4, 1);
        ONLINE_HINTS(655, {ONLINE_ICON_Z, st->field == 4 ? 109 : 80, st->field == 4 ? "EDIT PORT" : "EDIT IP"});
        ONLINE_HINTS(695, {ONLINE_ICON_LEFT, 79, "SELECT"}, {ONLINE_ICON_UP, 148, "CHANGE BY 1"});
    } else {
        LobbyText(st->direct ? "DIRECT IPV4" : "LOCAL NETWORK", 640, 143, 382, 28, 2);
        static const char *const entries[] = { "HOST MATCH", "JOIN BY IP", "BACK" };
        for (int i = 0; i < 3; ++i)
            LobbyRow(entries[i], CenteredRowY(i, 3, 350, 94), st->sel == i, 0);
        snprintf(detail, sizeof(detail), st->direct ? "FORWARD UDP PORT  %d" : "VERSUS AND CO-OP     PORT  %d", st->setup.port);
    }
    const char *note = st->message ? st->message : st->status == -1 ? "CANNOT OPEN PORT" :
        st->status == -2 ? "INVALID HOST IP" : st->status < 0 ? "CHECK GAME FILES" : st->editing ? NULL : detail;
    if (note) LobbyText(note, 640, st->editing ? 490 : 666, 440, 27, st->status < 0 ? 1 : 2);
    if (g_motifOptions.enabled) MotifUI_MenuHints();
    else ONLINE_HINTS(610, {ONLINE_ICON_A, 99, "CONFIRM"}, {ONLINE_ICON_B, 57, "BACK"});
    return 1;
}

typedef struct {
    CharselState view;
    int cursor, preview, remote, stage;
    uint32_t remote_key;
    uint32_t shown_keys[2][4];
    int shown_cells[2][4];
    int ready, error, replacing, no_color;
    NpPick replacement;
    OnlineMatchInfo info;
} OnlinePicker;

static int PickerSeat(const NpSession *np)
{
    if (!np->group.count) return !np->is_host;
    if (np->group.count == 1 && np->group.picks[0].locked &&
        NpGroup_PickCount(np, 1) && !np->group.picks[1].locked) return 1;
    return np->group.seat;
}

static NpPick *LocalPick(NpSession *np, int seat)
{
    return np->group.count ? &np->group.picks[seat] : &np->picks[seat];
}

static void ReplaceFighter(OnlinePicker *p, NpSession *np, NpPick *pick)
{
    p->replacing = 1;
    p->replacement = (NpPick){0};
    pick->vote = 0;
    np->lock_tx = 0;
    int index = FindFighter(pick->selected ? pick->previous[0] : pick->fighter);
    if (index >= 0) p->cursor = p->preview = g_game->char_info[index].cell;
}

static int PickerInit(ScreenLoop *screen, OnlinePicker *p)
{
    NpSession *np = Online_Selection();
    Charsel_Init(screen, &p->view);
    int seat = PickerSeat(np);
    int side = Np_VotesForStage(np->cfg.mode) ? PickSlot(np, seat, 0) & 1 : 0;
    int start = g_selectInfo->start_row[side] * g_selectColumns + g_selectInfo->start_col[side];
    int count = g_selectRows * g_selectColumns;
    p->cursor = start >= 0 && start < count && g_selectCells[start].char_index >= 0 ?
                start : g_game->char_info[Select_PlayableChar(side && Select_PlayableTotal() > 1)].cell;
    p->preview = p->cursor;
    if (np->reselect_mask & (1u << seat)) ReplaceFighter(p, np, LocalPick(np, seat));
    p->remote = p->stage = -1;
    char initial[sizeof(np->cfg.stage) + 4];
    size_t len = strlen(np->cfg.stage);
    snprintf(initial, sizeof(initial), "%s%s", np->cfg.stage,
             len >= 4 && !_stricmp(np->cfg.stage + len - 4, ".def") ? "" : ".def");
    p->stage = FindStage(StageKey(initial));
    p->view.stage = p->stage;
    p->view.stage_select_shown = 0;
    return 1;
}

static int OfferFighters(NpSession *np)
{
    if (!ResolveRoster(np, &np->cfg)) {
        Log_Printf("Online selection: cannot verify the locked fighter roster.\n");
        return 0;
    }
    if (np->cfg.mode > NP_SINGLE) np->cfg.team = Online_HostRules(g_game);
    np->cfg.rules_hash = RulesHash(np->cfg.rounds, np->cfg.mode, np->cfg.team, np->cfg.logical_width, &np->lineup);
    for (int i = 0; i < 2; ++i) {
        snprintf(np->cfg.char_name[i], NP_NAME_LEN, "%08x", np->picks[i].fighter);
        np->cfg.pal[i] = np->picks[i].palette;
    }
    np->cfg.hash_stage = PrepareSelectionStage(np, &np->cfg);
    if (!np->cfg.hash_stage) return 0;
    snprintf(np->cfg.stage, sizeof(np->cfg.stage), "%s", match_stage);
    Np_CommitSelection(np, (uint32_t)timeGetTime());
    return 1;
}

/* Render the two columns of a group roster. Write the local cursor last
 * so an ally on a different page cannot move the player's grid. */
static void ShowGroup(OnlinePicker *p, const NpSession *np)
{
    const NpPick *picks = np->group.count ? np->group.picks : np->picks;
    int seat = PickerSeat(np);
    int local = -1;
    for (int i = 0; i < 8; ++i) {
        int coop = !Np_VotesForStage(np->cfg.mode);
        if (coop && i >= 4) break;
        int side = coop ? 0 : i & 1, k = coop ? i : i/2;
        int owner = np->lineup.picker[i];
        int j = np->lineup.ordinal[i];
        if (!Np_LineupHasSlot(np, i) || owner < 0 || j > picks[owner].selected) {
            Select_OnlineSlot(&p->view, side, k, -1, -1, 0, 0);
            continue;
        }
        const NpPick *pick = &picks[owner];
        int current = j == pick->selected;
        if (owner == seat && (p->replacing ? j == 0 : current && !pick->locked)) {
            local = i;
            continue;
        }
        uint32_t key = current ? pick->fighter : pick->previous[j];
        if (p->shown_keys[side][k] != key) {
            int index = key ? FindFighter(key) : -1;
            p->shown_keys[side][k] = key;
            p->shown_cells[side][k] = index >= 0 ? g_game->char_info[index].cell : -1;
        }
        int cell = key ? p->shown_cells[side][k] : -1;
        Select_OnlineSlot(&p->view, side, k, cell, cell, current ? pick->palette : pick->colors[j],
                          !current || pick->locked);
    }
    if (local >= 0) {
        const NpPick *me = p->replacing ? &p->replacement : &picks[seat];
        int coop = !Np_VotesForStage(np->cfg.mode);
        Select_OnlineSlot(&p->view, coop ? 0 : local & 1, coop ? local : local/2,
                          p->cursor, p->preview, me->palette, me->locked);
    }
}

static int PickerPalette(const NpSession *np, int seat, int ordinal, int index, int current, int dir)
{
    if (index < 0) return 0;
    unsigned used = Np_UsedPalettes(np, seat, ordinal, FighterKey(index), 0);
    return AvailablePalette(index, used, current, dir);
}

static void BrowseFighter(ScreenLoop *screen, OnlinePicker *p, const NpSession *np,
                         unsigned in, int side, int seat, int ordinal, NpPick *pick)
{
    int col = p->cursor % g_selectColumns, row = p->cursor / g_selectColumns;
    Charsel_MoveCursor(in, side, &col, &row, side);
    int cell = row * g_selectColumns + col;
    if (cell >= 0 && cell < g_selectRows * g_selectColumns) p->cursor = cell;
    p->preview = Select_IconForCell(p->cursor, screen->ticks);
    int index = g_selectCells[p->preview].char_index;
    int total = Select_PlayableTotal();
    if (total && ((in & SCREEN_IN_Y) || (index == SELECT_CELL_RANDOM && (in & SCREEN_IN_CONFIRM)))) {
        int start = rand() % total;
        for (int i = 0; i < total; ++i) {
            int candidate = Select_PlayableChar((start + i) % total);
            if (PickerPalette(np, seat, ordinal, candidate, 0, 1)) {
                index = candidate;
                p->cursor = p->preview = g_game->char_info[index].cell;
                break;
            }
        }
    } else if (total && index == SELECT_CELL_RANDOM) {
        index = Select_PlayableChar((screen->ticks / 6) % total);
        p->preview = g_game->char_info[index].cell;
    }
    pick->fighter = index >= 0 ? FighterKey(index) : 0;
    if (index >= 0 && (in & (SCREEN_IN_CONFIRM | SCREEN_IN_Y))) {
        pick->palette = PickerPalette(np, seat, ordinal, index, 0, 1);
        p->no_color = !pick->palette;
    } else if (in) p->no_color = 0;
}

static int UpdatePalette(OnlinePicker *p, const NpSession *np, unsigned in,
                         int seat, int ordinal, NpPick *pick)
{
    int dir = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
    int index = FindFighter(pick->fighter);
    unsigned used = Np_UsedPalettes(np, seat, ordinal, pick->fighter, 0);
    if (dir || (used & (1u << (pick->palette - 1)))) {
        pick->palette = PickerPalette(np, seat, ordinal, index, pick->palette, dir ? dir : 1);
        p->no_color = !pick->palette;
        /* An availability change must be seen before the new color is confirmed. */
        if (!dir) return 0;
    }
    return pick->palette && (in & SCREEN_IN_CONFIRM);
}

static void ResolvePaletteRace(OnlinePicker *p, NpSession *np, int seat, NpPick *pick)
{
    for (int k = 0; k < pick->selected + (pick->locked != 0); ++k) {
        uint32_t key = k < pick->selected ? pick->previous[k] : pick->fighter;
        int pal = k < pick->selected ? pick->colors[k] : pick->palette;
        if (pal < 1 || pal > 12 ||
            !(Np_UsedPalettes(np, seat, k, key, 1) & (1u << (pal - 1)))) continue;
        pick->selected = k;
        pick->locked = pick->vote = 0;
        pick->fighter = key;
        int index = FindFighter(key);
        pick->palette = PickerPalette(np, seat, k, index, pal, 1);
        if (index >= 0) p->cursor = p->preview = g_game->char_info[index].cell;
        p->no_color = !pick->palette;
        p->replacing = 0;
        np->lock_tx = 0;
        return;
    }
}

static int PickerUpdate(ScreenLoop *screen, OnlinePicker *p)
{
    NpSession *np = Online_Selection();
    unsigned in = screen->input;
    int state = Online_Poll();
    int seat = PickerSeat(np);
    NpPick *me = LocalPick(np, seat);
    NpPick *other = LocalPick(np, seat ? 0 : 1);
    if (state == NP_PLAYING) {
        p->ready = Online_Ready(&p->info);
        screen->done = 1;
        return 1;
    }
    if (state != NP_SELECT || p->error) {
        p->view.exit_choice = 0;
        if (in & SCREEN_IN_BACK) screen->done = 1;
        return 1;
    }
    if (!np->cfg.mode && !p->view.exit_choice) {
        if (in & SCREEN_IN_BACK) p->view.exit_choice = 1;
        return 1;
    }
    OnlineMenuSound(in);
    ResolvePaletteRace(p, np, seat, me);
    int side = Np_VotesForStage(np->cfg.mode) ? PickSlot(np, seat, p->replacing ? 0 : me->selected) & 1 : 0;
    if (p->view.exit_choice) {
        if (in & SCREEN_IN_LEFT) p->view.exit_choice = 1;
        if (in & SCREEN_IN_RIGHT) p->view.exit_choice = 2;
        if (in & SCREEN_IN_BACK) p->view.exit_choice = 0;
        else if (in & SCREEN_IN_CONFIRM) {
            screen->done = p->view.exit_choice == 2;
            p->view.exit_choice = 0;
        }
        in = 0;
    } else if (in & SCREEN_IN_BACK) {
        p->no_color = 0;
        if (p->replacing) {
            if (p->replacement.palette) p->replacement.palette = 0;
            else p->replacing = 0;
        } else if (np->reselect_mask && me->locked) {
            ReplaceFighter(p, np, me);
            side = PickSlot(np, seat, 0) & 1;
        } else if (!me->palette && me->selected) {
            int prev = --me->selected;
            me->fighter = me->previous[prev];
            me->palette = me->colors[prev];
            int index = FindFighter(me->fighter);
            if (index >= 0) p->cursor = p->preview = g_game->char_info[index].cell;
        } else if (!me->palette || me->vote || (!Np_VotesForStage(np->cfg.mode) && me->locked))
            p->view.exit_choice = 1;
        else if (!me->locked) me->palette = 0;
        else {
            me->locked = 0;
            np->lock_tx = 0;
        }
        in = 0;
    }
    if (!np->cfg.mode) return 1;
    int vote_stage = Np_VotesForStage(np->cfg.mode);
    if (vote_stage && !screen->done && p->stage < 0 && StepStage(-1, 1) < 0) {
        p->error = 1;
        Np_Close(np);
        return 1;
    }
    if (p->replacing) {
        NpPick *edit = &p->replacement;
        if (!edit->palette) BrowseFighter(screen, p, np, in, side, seat, 0, edit);
        else if (UpdatePalette(p, np, in, seat, 0, edit)) {
            if (me->selected) {
                me->previous[0] = edit->fighter;
                me->colors[0] = edit->palette;
            } else {
                me->fighter = edit->fighter;
                me->palette = edit->palette;
            }
            p->replacing = 0;
        }
    } else if (vote_stage && me->locked && !me->vote) {
        int dir = !!(in & SCREEN_IN_RIGHT) - !!(in & SCREEN_IN_LEFT);
        if (dir) p->stage = StepStage(p->stage, dir);
        if (in & (SCREEN_IN_CONFIRM | SCREEN_IN_Y)) {
            if (p->stage < 0 || (in & SCREEN_IN_Y)) p->stage = RandomStage();
            if (p->stage >= 0) me->vote = StageKey(StageName(p->stage));
        }
        p->view.stage = p->stage;
    } else if (!me->palette) {
        BrowseFighter(screen, p, np, in, side, seat, me->selected, me);
    } else if (!me->locked) {
        if (UpdatePalette(p, np, in, seat, me->selected, me)) {
            if (me->selected + 1 == (np->group.count ? NpGroup_PickCount(np, seat) : Np_PickerCount(np, np->cfg.mode, seat))) me->locked = 1;
            else {
                me->previous[me->selected] = me->fighter;
                me->colors[me->selected++] = me->palette;
                me->palette = 0;
            }
        }
    }
    if (p->remote_key != other->fighter) {
        p->remote_key = other->fighter;
        p->remote = FindFighter(other->fighter);
    }
    ShowGroup(p, np);
    int commit = np->group.count ? np->is_host && NpGroup_Assemble(np) : Np_CanCommitSelection(np);
    if (!p->view.exit_choice && commit && !OfferFighters(np)) {
        p->error = 1;
        Np_Close(np);
    }
    return 1;
}

static const char *PickerMismatch(uint32_t flags)
{
    if (flags & NP_MM_RULES) return "MATCH RULES DIFFER - B EXIT";
    if (flags & NP_MM_SHARED) return "COMMON FILES DIFFER - B EXIT";
    if (flags & NP_MM_STAGE) return "STAGE DIFFERS - B EXIT";
    if (flags & NP_MM_CHAR0) return "P1 PICKS DIFFER - B EXIT";
    if (flags & NP_MM_CHAR1) return "P2 PICKS DIFFER - B EXIT";
    if (flags & NP_MM_MISSING) return "CHECK ROSTER AND STAGE - B EXIT";
    return "CONTENT MISMATCH - B EXIT";
}

static int PickerDraw(ScreenLoop *screen, OnlinePicker *p)
{
    if (g_game->skip_draw) return 1;
    NpSession *np = Online_Selection();
    int seat = PickerSeat(np);
    NpPick me = np->group.count ? np->group.picks[seat] : np->picks[seat];
    int slot = PickSlot(np, seat, p->replacing ? 0 : me.selected);
    int side = Np_VotesForStage(np->cfg.mode) ? slot & 1 : 0;
    NpPick other = np->group.count ? np->group.picks[seat ? 0 : 1] : np->picks[1-seat];
    if (np->group.count) other.locked = NpGroup_Locked(np);
    if (!np->cfg.mode && np->state == NP_SELECT && !p->view.exit_choice && !p->error) {
        if (g_motifOptions.enabled) MotifUI_Art(1, 0, 0, 0);
        else g_gfxFillRect(0, 0, g_targetWidth-1, g_targetHeight-1, Video_MapRGB(6, 14, 36));
        DrawOnlineTitle();
        LobbyText("MATCH MODE", 640, 153, 432, 40, 1);
        LobbyRow(Lobby_ModeName(NP_PENDING), 340, 0, 1);
        for (int i = 0; i < HOST_FORMAT_COUNT; ++i) {
            if (lobby_formats[i].width != np->cfg.logical_width) continue;
            char label[48];
            snprintf(label, sizeof(label), "SCREEN FORMAT   %s", lobby_formats[i].label);
            LobbyText(label, 640, 453, 400, 25, 2);
            break;
        }
        ONLINE_HINTS(665, {ONLINE_ICON_B, 57, "BACK"});
        return 1;
    }
    /* Only this device needs to be ready to vote. Match assembly
     * still waits for everyone's confirmed picks and votes. */
    p->view.stage_select_shown = np->state == NP_SELECT && !p->error &&
        Np_VotesForStage(np->cfg.mode) && me.locked && !me.vote && !p->replacing;
    Charsel_Draw(screen, &p->view);
    char label[96];
    const char *status = p->error ? "CONTENT MISSING - B EXIT" :
        np->state == NP_MISMATCH ? PickerMismatch(np->mismatch) :
        np->state == NP_DISCONNECTED ? "DISCONNECTED - B EXIT" :
        np->state != NP_SELECT ? "CHECKING MATCH" :
        p->no_color ? "NO FREE COLORS - SELECT ANOTHER FIGHTER" :
        p->replacing ? (p->replacement.palette ? "SELECT COLOR" : "SELECT FIGHTER") :
        other.fighter && p->remote < 0 ? "OPPONENT CHARACTER MISSING" :
        me.vote ? (np->reselect_mask ? "VOTED  /  B CHANGE FIGHTER" : "VOTED - WAITING") :
        p->view.stage_select_shown ? (np->reselect_mask ? "SELECT STAGE  /  B CHANGE FIGHTER" : "SELECT STAGE") :
        me.locked && other.locked ? "PREPARING MATCH" :
        me.locked ? "READY - WAITING" : me.palette ? "SELECT COLOR" :
        other.locked ? "OPPONENT READY" : "SELECT FIGHTER";
    int mode = np->cfg.mode;
    int count = np->group.count ? NpGroup_PickCount(np, seat) : Np_PickerCount(np, mode, seat);
    if (np->group.count) {
        int ready = 0;
        for (int i = 0; i < np->group.count; ++i) ready += np->group.picks[i].locked;
        snprintf(label, sizeof(label), "P%d  %s  %d/%d", slot+1,
                 !me.locked && np->lineup.control[slot] < 0 ?
                    (me.palette ? "CPU COLOR" : "SELECT CPU FIGHTER") : status,
                 ready, np->group.count);
    } else if (mode >= NP_ARCADE_2 && !me.locked && np->state == NP_SELECT && !p->error) {
        const char *role = me.selected ? "ALLY CPU" : "YOU";
        snprintf(label, sizeof(label), "%s  %s  %s", Lobby_ModeName(mode), role,
                 me.palette ? "COLOR" : "FIGHTER");
    } else if (count > 1 && !me.locked)
        snprintf(label, sizeof(label), "P%d  %d OF %d  %s", slot+1, me.selected+1, count,
                 np->lineup.control[slot] < 0 ? (me.palette ? "CPU COLOR" : "SELECT CPU FIGHTER") : status);
    else snprintf(label, sizeof(label), "P%d  %s", slot + 1, status);
    const char *detail = np->state == NP_MISMATCH ? Online_ContentDetail() : "";
    if (MotifUI_SelectionEnabled()) {
        MotifUI_OnlineRow(0, 1, 640, 657.5f, .67f);
        MotifUI_OnlineText(label, 640, 656, 328, 23, side + 1);
        if (*detail) {
            char line[56];
            snprintf(line, sizeof(line), "%.52s", detail);
            MotifUI_OnlineText(line, 640, 690, 520, 18, side + 1);
        }
    } else {
        if (*detail)
            Font_Printf(g_game->font_medium, g_targetWidth/2, g_targetHeight-34,
                        FONT_ALIGN_CENTER, 0, 256, 160, 128, "%.60s", detail);
        if (p->view.stage_select_shown)
            Font_Printf(g_game->font_medium, g_targetWidth/2, g_targetHeight-12,
                        FONT_ALIGN_CENTER, 0, 256, 220, 128, "%s  %s", label,
                        p->stage < 0 ? "RANDOM" : g_game->select_screen[p->stage].name);
        else
            Font_Printf(g_game->font_medium, g_targetWidth/2, g_targetHeight-12,
                        FONT_ALIGN_CENTER, 0, 256, 220, 128, "%s  %d", label, me.palette);
    }
    return 1;
}

static int RunPicker(OnlineMatchInfo *info)
{
    if (!g_game->char_count || !g_selectCells || !g_selectColumns || !g_selectRows) return 0;
    OnlinePicker *p = calloc(1, sizeof(*p));
    if (!p) return 0;
    int mode = g_game->game_mode, side = g_game->game_mode_side;
    g_game->game_mode = GAME_MODE_VERSUS;
    g_game->game_mode_side = 0;
    ScreenLoop screen = {0};
    screen.kind = 2;
    screen.scale = 1;
    screen.fps = 60;
    screen.reload_motif = 1;
    screen.start_frame = g_game->frames;
    screen.state = p;
    screen.init = (ScreenFn)PickerInit;
    screen.update = (ScreenFn)PickerUpdate;
    screen.tick = (ScreenFn)Menu_Tick;
    screen.draw = (ScreenFn)PickerDraw;
    Screen_Run(&screen);
    MotifUI_ClearStage();
    PalFx_ResetGlobal();
    g_game->game_mode = mode;
    g_game->game_mode_side = side;
    int ready = p->ready;
    if (ready) *info = p->info;
    free(p);
    return ready;
}

/* Returns the next gameflow state: 4 (title) or 6 (the online match starts). */
static int RunMenu(int rematch)
{
    ScreenLoop screen;
    OnlineMenuState *st = (OnlineMenuState *)calloc(1, sizeof(*st));
    int next = 4;

    if (!st) { Online_Cancel(); return 4; }
    st->rematch = rematch;
    if (rematch) {
        st->winner = g_game->match_winner;
        if (!g_game->round_winner && g_game->rounds_won[0] == g_game->rounds_won[1]) st->winner = 0;
        CampaignResult(st);
    }
    memset(&screen, 0, sizeof(screen));
    screen.scale = 1.0f;
    screen.fadein_time = 10;
    screen.fadeout_time = 10;
    screen.kind = SCREEN_KIND_ONLINE;
    screen.fps = 60;
    screen.reload_motif = 1;
    screen.start_frame = g_game->frames;
    screen.state = st;
    screen.init = (ScreenFn)Menu_Init;
    screen.end = (ScreenFn)Menu_End;
    screen.update = (ScreenFn)Menu_Update;
    screen.tick = (ScreenFn)Menu_Tick;
    screen.draw = (ScreenFn)Menu_Draw;
    Screen_Run(&screen);
    if (st->status == NP_SELECT && (st->in_session || st->rematch))
        st->ready = RunPicker(&st->info);
    if (st->ready) {
        ArmMatch(&st->info);
        next = 6;
    } else if (st->resume_lobby) {
        room_suspended = 1;
        next = st->choice == NP_RESULT_MENU ? 4 : GAMEFLOW_ONLINE;
    } else {
        Online_Cancel();
    }
    free(st);
    return next;
}


int OnlineMenu_Run(void) { return RunMenu(0); }
int OnlineRematch_Run(void) { return RunMenu(1); }
