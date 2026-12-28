#ifndef MUGEN_BEU_ENGINE_H
#define MUGEN_BEU_ENGINE_H
/*
 * Beat 'em up mode: glue between the pure rules of beu_depth.c and the engine (Player, Stage, GameVars). Hooks in the
 * engine call these only when Beu_IsActive(); each function also does nothing useful when it is off, so a missed guard
 * cannot change the other modes.
 */
#include "beu_depth.h"

struct Player;
struct Stage;

/* The belt of the loaded stage (defaults while no stage with [BeatEmUp] is loaded). */
const BeuDepthCfg *Beu_Depth(void);
/* Reads the [BeatEmUp] and [Walk] groups of the stage's .def (st->path) and installs them. Call after Stage_Load. */
void Beu_LoadStageDepth(const struct Stage *st);
/* Installs a config directly (tests, scripted stages). */
void Beu_SetDepth(const BeuDepthCfg *c);

/* Keeps p->pos.z inside the belt at its x. */
void Beu_ClampZ(struct Player *p);
/* Ground friction of the player's physics also stops depth movement (physics S and C only). */
void Beu_FrictionZ(struct Player *p);
/* Vertical screen shift of p, in game units (already scaled by zscale) and sprite scale from the perspective. */
double Beu_ScreenYOf(const struct Player *p);
double Beu_ScaleOf(const struct Player *p);
/* The same for a bare depth (projectiles, effects). */
double Beu_ScreenYAt(double z);
double Beu_ScaleAt(double z);
/* Attack depth of a HitDef owner: [Size] attack.z.width (front, back) in game units. */
void Beu_AttackZWidth(const struct Player *att, double *front, double *back);
/* An attack by att can reach tgt in depth. */
int Beu_HitZOk(const struct Player *att, const struct Player *tgt);
/* An attack by att at its own depth reaches depth tz (a projectile, say). */
int Beu_HitZAt(const struct Player *att, double tz);
/* A projectile of `owner` at depth pz can reach tgt. */
int Beu_ProjZOk(const struct Player *owner, double pz, const struct Player *tgt);
/* Two bodies are close enough in depth to push each other. */
/* A grab (a HitDef with a throw attribute): the usual attack range and also overlapping bodies in depth. */
int Beu_ThrowZOk(const struct Player *att, const struct Player *tgt);
int Beu_PushZOk(const struct Player *a, const struct Player *b);
/* Two projectiles (depths za, zb) can collide. */
int Beu_ProjProjZOk(double za, double zb);
/* Players p1..p4 start at the stage's p<n>startz. */
void Beu_PlaceStartZ(void);
/* Draw order of the players first..last, far to near: fills idx[] with player indexes, returns the count. */
int Beu_DrawOrder(int *idx, int max);

#endif
