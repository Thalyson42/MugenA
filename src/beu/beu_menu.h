#ifndef MUGEN_BEU_MENU_H
#define MUGEN_BEU_MENU_H
/*
 * Beat 'em up mode: the screens and the glue to the game flow (docs/beatemup/FORMAT.md, "Fluxo do modo"). The title item
 * "Beat Em Up" leads to BEU_FLOW_MENU: pick a pack, pick a hero, then each level is a normal match (BEU_FLOW_LEVEL sets it up,
 * the match runs as state 11) and Beu_Menu_AfterMatch decides what comes next with the campaign (beu_flow.c).
 */

enum {
    BEU_FLOW_MENU = 22,     /* pack and hero menus; returns BEU_FLOW_LEVEL, or 4 (title) */
    BEU_FLOW_LEVEL = 23     /* prepares the match of the current level; returns 11, or BEU_FLOW_MENU when it cannot */
};

int Beu_Menu_Run(void);
int Beu_Menu_StartLevel(void);
/* Called with the state Match_Run returned, while the mode is on. Returns the state to go to. */
int Beu_Menu_AfterMatch(int next);

#endif
