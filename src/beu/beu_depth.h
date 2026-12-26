#ifndef MUGEN_BEU_DEPTH_H
#define MUGEN_BEU_DEPTH_H
/*
 * Beat 'em up mode: the depth axis ("belt"). Pure rules, no engine dependency (tests/beu/test_depth.c); the engine hooks
 * that apply them live in beu_engine.c and are guarded by Beu_IsActive().
 *
 * Convention: z grows toward the camera. z = 0 is the stage's ground line (zoffset). The belt is the band of z a character can
 * walk on, [zmin, zmax]; zmin is the far edge (higher on the screen), zmax the near edge. A point at depth z is drawn
 * z * zscale below the ground line. All values here are in game units (the stage file gives stage units; the loader converts).
 *
 * A stage without [BeatEmUp] keeps the whole fight on one plane (zmin = zmax = 0): nothing changes for 2D stages. The z of
 * a character is clamped to the belt, so a single-plane stage is a belt of zero width.
 */
#include "beu_ini.h"

#define BEU_MAX_WALK 16

/* Narrower or shifted belt along x: stairs, doors, a street that opens up. The last region containing x wins. */
typedef struct BeuWalk {
    double x0, x1;                  /* inclusive */
    double zmin, zmax;
} BeuWalk;

typedef struct BeuDepthCfg {
    int declared;                   /* the stage has a [BeatEmUp] group */
    double zmin, zmax;
    double zscale;                  /* screen pixels (game units) per unit of z; default 1 */
    double scale_far, scale_near;   /* sprite scale at zmin and at zmax (perspective); default 1, 1 */
    double body_depth;              /* default half depth of a body, for pushing; default 12 */
    int walk_count;
    BeuWalk walk[BEU_MAX_WALK];
} BeuDepthCfg;

void BeuDepth_Default(BeuDepthCfg *c);

/* Reads the [BeatEmUp] group of a stage .def (text already read). `factor` converts stage units to game units.
 * Without the group the config stays at its defaults (a single plane). Returns 1 when there were no errors. */
int BeuDepth_Parse(BeuDepthCfg *c, const char *text, size_t len, const char *file, double factor, BeuDiag *diag);

/* The belt at this x. */
void BeuDepth_RangeAt(const BeuDepthCfg *c, double x, double *zmin, double *zmax);
double BeuDepth_ClampZ(const BeuDepthCfg *c, double x, double z);
/* Vertical screen offset of depth z, in game units (positive = down). */
double BeuDepth_ScreenY(const BeuDepthCfg *c, double z);
/* Sprite scale factor at depth z (linear between the far and near scale; 1 when the belt has no width). */
double BeuDepth_Scale(const BeuDepthCfg *c, double z);

/* An attack at depth az reaches targets within [az - back, az + front] (front = toward the camera). */
int BeuDepth_InAttackRange(double az, double front, double back, double tz);
/* Two bodies of half depths a and b overlap when their centers are no farther than a + b. */
int BeuDepth_BodiesOverlap(double za, double zb, double a, double b);

/* Draw order: fills order[0..n) with indexes sorted far to near (ascending z), ties keeping index order. */
void BeuDepth_Order(const double *z, int n, int *order);

#endif
