#ifndef MUGEN_ONLINE_TEAMS_H
#define MUGEN_ONLINE_TEAMS_H

#include "mugen.h"
#include "netplay.h"
#include <string.h>

/* Use the Options ranges for the wire values. Older cfg files can omit Team.1VS2Life. */
static inline NpTeamRules Online_HostRules(const GameVars *g)
{
    int d = g->difficulty, life = g->team_1vs2_life;
    return (NpTeamRules){d >= 1 && d <= 8 ? d : 4, !!g->team_lose_on_ko,
                         life >= 100 && life <= 300 ? life : 200};
}

typedef struct OnlineRuleBackup {
    int active, difficulty, ko, life;
} OnlineRuleBackup;

static inline void Online_ApplyRules(GameVars *g, OnlineRuleBackup *old, const NpMatchConfig *cfg)
{
    if (cfg->mode <= NP_SINGLE || old->active) return;
    *old = (OnlineRuleBackup){1, g->difficulty, g->team_lose_on_ko, g->team_1vs2_life};
    g->difficulty = cfg->team.difficulty;
    g->team_lose_on_ko = cfg->team.lose_on_ko;
    g->team_1vs2_life = cfg->team.life_1vs2;
}

static inline void Online_RestoreRules(GameVars *g, OnlineRuleBackup *old)
{
    if (!old->active) return;
    g->difficulty = old->difficulty;
    g->team_lose_on_ko = old->ko;
    g->team_1vs2_life = old->life;
    old->active = 0;
}

/* The arrays alternate host and guest selections, in picking order. */
static inline void Online_BuildLineupTeams(TeamSel teams[2], int mode, int devices,
                                           const NpLineup *lineup, const int online_fighters[8],
                                           const int online_palettes[8])
{
    int allies = lineup->active ? lineup->size[0] : Np_TeamSize(mode);
    int turns = Np_Turns(mode), coop = mode >= NP_ARCADE_2;
    memset(teams, 0, 2 * sizeof(*teams));
    for (int side = 0; side < 2; ++side) {
        int count = lineup->active ? lineup->size[side] : Np_TeamSize(mode);
        TeamSel *team = &teams[side];
        team->member_count = turns ? count : 1;
        team->char_count = count;
        for (int i = 0; i < count; ++i) {
            int index = coop ? side * allies + i : 2*i + side;
            TeamMember *member = &team->members[turns ? i : 0];
            member->count = turns ? 1 : count;
            member->mode = member->count > 1 ? TEAM_SIMUL : TEAM_SINGLE;
            member->simul_mode = coop ? (side ? 2 : 1) : 0;
            int k = turns ? 0 : i;
            TeamSlot *slot = &member->slots[k];
            slot->player = side + 1 + 2*k;
            slot->side = coop && !side && k == 1 ? 1 : side;
            slot->ai = lineup->active ? (coop && side) || lineup->control[index] < 0 :
                       coop ? side || k >= devices : !turns && index >= devices;
            slot->char_index = online_fighters[index];
            slot->pal = online_palettes[index];
        }
    }
}

static inline void Online_BuildTeams(TeamSel teams[2], int mode, int devices,
                                     const int fighters[8], const int palettes[8])
{
    const NpLineup fallback = {0};
    Online_BuildLineupTeams(teams, mode, devices, &fallback, fighters, palettes);
}

/* Simul uses interleaved engine slots. Co-op uses the odd slots only.
 * Turns loads the next member into the same active player slot. */
static inline int Online_CommandSeat(int mode, int devices, int slot, int member)
{
    int seat = Np_Turns(mode) ? 2*member + slot : slot;
    return seat < devices ? seat : slot;
}

#endif
