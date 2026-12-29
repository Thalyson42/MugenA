#ifndef MUGEN_BEU_RUN_H
#define MUGEN_BEU_RUN_H
/*
 * Beat 'em up mode: a level running inside the game. Glue between the pure level/director code (beu_level.c, beu_director.c)
 * and the engine: it reads the level file, gives the director the state of the heroes and the camera each tick, and turns what
 * the director says into camera limits, hero limits and a placeholder HUD. Hooks in the engine call it only when Beu_IsActive().
 *
 * Convention: the heroes are the main (non-helper) characters of team side 1; everything of side 2 counts as an enemy.
 *
 * Etapa 2: sections, locks, bounds, GO, end of the level. Etapa 3: enemy spawns (beu_actor.c). Cinematics, music changes, shake,
 * PalFX and items come out of the director as requests that are logged once instead of run (stages 4 and 5).
 */
struct Player;

/* Reads the level.def at `path` (game-relative, through the engine's file search), checks it and starts the director.
 * Call after the stage is loaded: authored units are the stage's units. Returns 1 when the level runs; on errors the log
 * says why (file:line: error: text) and the level does not run. */
int Beu_Run_Start(const char *path);
void Beu_Run_Stop(void);
int Beu_Run_Active(void);

/* The level the next match loads (set by the mode's menu, etapa 5; "" = none). matchload starts it after the stage is loaded. */
void Beu_Run_SetPending(const char *path);
void Beu_Run_StartPending(void);

/* Limit of living enemies at once for the next level (pack rule maxenemies; default 6, 1 to 16). */
void Beu_Run_SetMaxEnemies(int n);

/* Once per game tick, before the round state machine. */
void Beu_Run_Tick(void);
/* The level has ended / a "gameover" action ran. The match flow (etapa 5) consumes these. */
int Beu_Run_LevelDone(void);
int Beu_Run_GameOver(void);
/* How the last level ended, kept until the next one starts (the level is freed with the match, before the flow looks). */
enum { BEU_RESULT_NONE = 0, BEU_RESULT_WON, BEU_RESULT_LOST };
int Beu_Run_Result(void);
int Beu_Run_AttemptScore(void);         /* points earned in that attempt (enemies, props, items) */
int Beu_Run_AttemptLives(void);         /* extra lives picked up in that attempt */
/* The campaign's lives and points before this level, for the HUD line. */
void Beu_Run_SetCampaign(int lives, int score_before);
/* Local co-op: how many heroes (1..4: main players 1, 3, 5, 7), whether the later ones join with a button, whether heroes hit each other. */
void Beu_Run_SetCoop(int players, int dropin, int friendlyfire);
/* Whether the pack's rule lets att hit tgt although they are on the same side (a hero hitting a hero). */
int Beu_Run_FriendlyFire(const struct Player *att, const struct Player *tgt);
/* Round_RunState: decides the round from the level: won (level done), lost (heroes down or "gameover"), or going on.
 * ko[side] as the engine computed it (1 all down, 0 someone standing, -1 nobody); the mode overrides side 2 and may side 1. */
void Beu_Run_RoundKo(int ko[3]);
/* The stage the level asks for ("" when no level runs). */
const char *Beu_Run_StagePath(void);

/* Camera: narrows the visible-range limits [*ll, *rl] (game units) to the section's, freezes the view on locked sections and
 * keeps the view at least cam_w wide. */
void Beu_Run_CameraLimits(float *ll, float *rl, float cam_w);
/* Keeps a hero inside the part of the scene it may walk in. */
void Beu_Run_ClampHero(struct Player *p);
/* Placeholder HUD: the blinking "GO" arrow and level messages, drawn with the engine's fonts. */
void Beu_Run_DrawHud(void);

struct BeuIO;
/* Visits the run counters, the director and the co-op join state for the rollback snapshot (beu_io.h). */
void Beu_Run_Visit(struct BeuIO *io);

#endif
