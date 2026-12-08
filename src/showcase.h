#ifndef MUGEN_SHOWCASE_H
#define MUGEN_SHOWCASE_H

/*
 * MUGEN-UNLEASHED: showcase (P13, docs/android-port/07-showcase.md).
 *
 * A game mode that is not in the original: two characters and a stage, a fight where nobody is driven by a
 * player or by the AI, and a panel to pick what the "actor" does. It rides on training mode (team_variant == 3:
 * no time limit, no KO, life and power refill), so everything here is inert unless Showcase_IsActive().
 *
 * The state lives in showcase.c, not in GameVars or Player, whose layouts are checked against the original.
 */

/* Title menu name of the mode ([Title Info] menu.itemname.showcase; NULL: the default). */
void Showcase_SetTitleName(const char *name);
const char *Showcase_TitleName(void);

/* Charsel_SetupMode: turns the mode on (1) or off (0). */
void Showcase_SetActive(int on);

/* 1 while a showcase fight runs (the mode was chosen and team_variant is still training's). */
int Showcase_IsActive(void);

/* Round_Tick, before the input of the frame: keeps both fighters out of the players' and the AI's hands. */
void Showcase_Tick(void);

/* Match_Update: the input code of the frame (key_code). Returns 1 when the panel used it. */
int Showcase_HandleKey(int code);

/* Game_PrePresent: the panel over the fight. */
void Showcase_Draw(void);

#endif /* MUGEN_SHOWCASE_H */
