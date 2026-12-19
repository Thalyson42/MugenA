#ifndef MUGEN_ONLINE_TEAMS_H
#define MUGEN_ONLINE_TEAMS_H

#include "mugen.h"
#include "netplay.h"
#include <string.h>

/* The arrays alternate host and guest selections, in picking order. */
static inline void Online_BuildTeams(TeamSel teams[2], int mode,
                                     const int online_fighters[8], const int online_palettes[8])
{
    int count = Np_TeamSize(mode);
    int turns = Np_Turns(mode), coop = mode >= NP_COOP_2;
    memset(teams, 0, 2 * sizeof(*teams));
    for (int side = 0; side < 2; ++side) {
        TeamSel *team = &teams[side];
        team->member_count = turns ? count : 1;
        team->char_count = count;
        for (int i = 0; i < count; ++i) {
            int index = Np_RosterIndex(mode, side, i);
            TeamMember *member = &team->members[turns ? i : 0];
            member->count = turns ? 1 : count;
            member->mode = member->count > 1 ? TEAM_SIMUL : TEAM_SINGLE;
            member->simul_mode = coop ? (side ? 2 : 1) : 0;
            int k = turns ? 0 : i;
            TeamSlot *slot = &member->slots[k];
            slot->player = side + 1 + 2*k;
            slot->side = coop && !side && k == 1 ? 1 : side;
            slot->ai = coop ? side || k >= 2 : k > 0;
            slot->char_index = online_fighters[index];
            slot->pal = online_palettes[index];
        }
    }
}

#endif
