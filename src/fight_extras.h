#ifndef MUGEN_FIGHT_EXTRAS_H
#define MUGEN_FIGHT_EXTRAS_H

#define FIGHT_OVERLAYS 16
typedef struct FightOverlay {
    SysElem elem;
    int player, members;
    enum { HUD_STATIC, HUD_LIFE, HUD_POWER } value;
} FightOverlay;

/* Optional extensions kept outside FightDef to preserve its binary layout. */
typedef struct SimulLayout {
    FightBar life[MUGEN_MAIN_PLAYERS];
    FightFace faces[2];
    FightName names[2];
    int has_life[MUGEN_MAIN_PLAYERS], has_face[MUGEN_MAIN_PLAYERS], has_name[MUGEN_MAIN_PLAYERS];
} SimulLayout;

typedef struct FightExtras {
    SimulLayout layout[2]; /* 3 and 4 simultaneous fighters on this side */
    int individual;
    FightBar power[MUGEN_MAIN_PLAYERS];
    SysElem counter[MUGEN_MAIN_PLAYERS];
    FightOverlay overlays[FIGHT_OVERLAYS];
    int count;
} FightExtras;
extern FightExtras g_fightExtras;

void Fight_LoadExtras(Ini *ini, FightDef *fd);

/* Individual helpers inherit the creating player's references after Player_Reset. */
static inline Player *Player_PowerOwner(Player *p)
{
    if (!g_fightExtras.individual && (p->team_side == 1 || p->team_side == 2)) {
        return g_game->players[p->team_side];
    }
    return p;
}

static inline int Fight_SideSize(int side)
{
    int members = 0;
    for (int n = 1 + side; n <= MUGEN_MAIN_PLAYERS; n += 2) {
        members += g_game->players[n] != NULL;
    }
    return members;
}

static inline SimulLayout *Fight_LayoutFor(int index)
{
    int size = Fight_SideSize(index % 2);
    return size >= 3 ? &g_fightExtras.layout[size - 3] : NULL;
}
#endif
