#ifndef MUGEN_HELPER_RECORD_H
#define MUGEN_HELPER_RECORD_H
/*
 * Portable description of one live helper, used by structural online recovery (online_state.c) to create a
 * helper that exists on the host but not on this device. Only deterministic, expression-free values are kept.
 */
#include "mugen.h"

typedef struct HelperRecord {
    int parent;                 /* Player.index of the parent (a main player or another helper) */
    int id, helper_id, helper_player, pal_no, team_side, ownpal, no_keyctrl;
    int state_no, prev_state_no, facing, alive, statetype, movetype, physics, ctrl;
    int anim_action, anim_elem; /* action NUMBER (not the slot) and element */
    float xscale, yscale;
    int ground_back, ground_front, air_back, air_front, height, proj_doscale;
    int head_pos[2], mid_pos[2], shadowoffset;
    char name[0x30];
} HelperRecord;

#define HELPER_RECORD_NAME_WORDS (0x30 / 4)
#define HELPER_RECORD_WORDS (31 + HELPER_RECORD_NAME_WORDS)

/* Fills `r` from a live helper. */
void Helper_Describe(const Player *h, HelperRecord *r);
/* Activates players[index] as a helper of `parent` from a record; returns NULL when it cannot. */
Player *Helper_Materialize(Player *parent, int index, const HelperRecord *r);

#endif
