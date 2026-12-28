#ifndef MUGEN_BEU_FLOW_H
#define MUGEN_BEU_FLOW_H
/*
 * Beat 'em up mode: the campaign (docs/beatemup/FORMAT.md, "Fluxo do modo"). A pack is played level after level; the heroes
 * have lives, and when the lives run out the player may spend a continue. This is the pure state machine: it says what the game
 * should do next given what just happened. The engine glue (beu_menu.c) shows the screens and starts the matches. Plain
 * integers, no pointers.
 */
#include "beu_pack.h"

enum BeuFlowAction {
    BEU_FA_NONE = 0,
    BEU_FA_PLAY,            /* start level `level` (0-based) */
    BEU_FA_LEVEL_CLEAR,     /* show the level result; the next step is BEU_EV_SCREEN_DONE */
    BEU_FA_ASK_CONTINUE,    /* ask the player; the answer is BEU_EV_CONTINUE_YES or BEU_EV_CONTINUE_NO */
    BEU_FA_GAME_OVER,       /* show game over; then BEU_EV_SCREEN_DONE */
    BEU_FA_CAMPAIGN_END,    /* every level was cleared; then BEU_EV_SCREEN_DONE */
    BEU_FA_EXIT             /* back to the title */
};

enum BeuFlowEvent {
    BEU_EV_START = 0,
    BEU_EV_LEVEL_WON,       /* arg: points earned in the level; extra: extra lives picked up */
    BEU_EV_HEROES_DOWN,     /* arg: points earned (lost with the attempt); extra: extra lives picked up */
    BEU_EV_CONTINUE_YES,
    BEU_EV_CONTINUE_NO,
    BEU_EV_SCREEN_DONE,
    BEU_EV_ABORT            /* the player left the level from the pause menu */
};

typedef struct BeuCampaign {
    int level_count;
    int level;              /* 0-based level being played */
    int lives, lives_start;
    int continues, continues_start;
    int score;              /* points of the cleared levels */
    int last_action;
    int cleared;            /* levels cleared so far */
    int continues_used;
} BeuCampaign;

void BeuCampaign_Init(BeuCampaign *c, const BeuPackRules *rules, int level_count);
/* Advances the campaign. Returns the next BEU_FA_*. */
int BeuCampaign_Event(BeuCampaign *c, int event, int arg, int extra);

#endif
