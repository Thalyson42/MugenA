/*
 * MUGEN-UNLEASHED (P18, D-097): the pause menu drawn and handled by the engine itself.
 *
 *  - fights outside training: Resume / Character Select / Main Menu (the last two ask first);
 *  - training: the training menu (src/title.c) has a "Debug" row that opens the debug window.
 *
 * Nothing of it is an Android view: it is drawn over the paused fight by Game_PrePresent like the training menu.
 */
#ifndef MUGEN_PAUSEMENU_H
#define MUGEN_PAUSEMENU_H

struct ScreenLoop;

/* Layout shared by the optional Espelho HUD and the built-in renderer. */
enum { PANEL_PAUSE, PANEL_TRAINING, PANEL_DEBUG, PANEL_EXIT };
enum { PM_MAX_ROWS = 8 };
typedef struct PausePanel {
    int kind, count, cursor;
    const char *caption;
    const char *labels[PM_MAX_ROWS];
    const char *values[PM_MAX_ROWS];
} PausePanel;

/* Shared input and drawing for the diagnostic online panel. */
enum { PMA_NONE = 0, PMA_UP, PMA_DOWN, PMA_LEFT, PMA_RIGHT, PMA_OK, PMA_BACK };
int PauseMenu_Action(int code);
void PauseMenu_DrawPanel(const PausePanel *panel);

/* Where the fight goes when the menu ends it: 0 nothing, 1 character select, 2 main menu (read by Match_Run). */
extern int g_pmExitTarget;
/* 1 while the debug window of the training is open: the debug commands are allowed (Game_DebugKeysAllowed). */
extern int g_pmDebugGrant;

/* The fight is outside training / demo / quick VS and so has this menu. */
int PauseMenu_Eligible(void);
/* Once per tick of a fight: forgets the menu state when the game is not paused. */
void PauseMenu_Tick(void);
/*
 * Key of the paused fight. 0: not for this module (the training menu or nothing); 1: handled; 2: handled and the
 * fight continues.
 */
int PauseMenu_Update(struct ScreenLoop *screen);
/* Draws the menu or window that applies (called while the fight is paused and the training menu is not). */
void PauseMenu_Draw(void);
/* The training menu: the "Debug" row was chosen. */
void PauseMenu_OpenDebug(void);
/* The Ctrl + key debug actions (v vertical retrace, s speed up, f frame skip, d debug display), as Game_DebugKeys. */
void Game_DebugCtrl(int key);
/* Training has the same confirmation and destinations as the regular pause menu. */
enum { PM_SELECT = 1, PM_TITLE = 2 };
void PauseMenu_ConfirmExit(int target);
int PauseMenu_SubmenuOpen(void);
void PauseMenu_DrawTraining(int count, const char *const *labels, const char *const *values, int cursor);

#endif
