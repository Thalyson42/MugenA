#ifndef MUGEN_BEU_EXPR_H
#define MUGEN_BEU_EXPR_H
/*
 * Beat 'em up mode: conditions of level.def ("clear = NumEnemy = 0 && SectionTime > 60").
 *
 * The engine's own expression compiler (Expr_Compile) needs a character and its data to resolve names. A level has no character,
 * so this module has its own small evaluator with the same operators and the same single "=" for equality. Pure C, integer
 * arithmetic only (positions are the stage's authored units), deterministic: no Random, no clock, so it is safe for rollback.
 *
 * Operators, from the loosest: ||  &&  = != == (equality)  < > <= >=  + -  * / %  unary ! and -. Parentheses; abs(a), min(a,b), max(a,b).
 * Division and modulo by zero give 0. Names (case-insensitive), all resolved when the text is compiled; an unknown one is an error:
 *   SectionTime  frames since the section began (0 on its first tick)     LevelTime   frames since the level began
 *   Section      number of the current section                            WavesLeft   waves of this section not started yet
 *   NumEnemy     living enemies; NumEnemy(name) counts one kind           HeroCount   living heroes
 *   HeroX        x of the hero that is furthest right; HeroXMin the one furthest left; HeroXMax = HeroX
 *   CameraX      x of the left edge of the screen                         Var(n)      level variable n, 0..15
 */
#include "beu_diag.h"

#define BEU_EXPR_NODES 40
#define BEU_EXPR_NAMES 48
#define BEU_LEVEL_VARS 16

typedef struct BeuExprNode {
    short op;
    short a, b;                     /* children (node index, -1 none) */
    int v;                          /* literal, variable index or offset in the name pool */
} BeuExprNode;

typedef struct BeuExpr {
    int count;                      /* 0 = empty (never valid once compiled) */
    int root;
    char names[BEU_EXPR_NAMES];     /* NumEnemy(name) arguments */
    BeuExprNode n[BEU_EXPR_NODES];
} BeuExpr;

typedef struct BeuExprCtx {
    int section_time, level_time, section, waves_left;
    int num_enemy, hero_count;
    int hero_x_max, hero_x_min, camera_x;
    int var[BEU_LEVEL_VARS];
    int (*named_enemies)(void *user, const char *name);   /* optional; NULL counts 0 */
    void *user;
} BeuExprCtx;

/* Compiles text. On a syntax error adds an error at `line` of `file` to diag and returns 0 (the expression is then empty). */
int BeuExpr_Compile(BeuExpr *e, const char *text, const char *file, int line, BeuDiag *diag);
int BeuExpr_Eval(const BeuExpr *e, const BeuExprCtx *ctx);

#endif
