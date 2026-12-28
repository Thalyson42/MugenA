#ifndef MUGEN_BEU_ENEMY_H
#define MUGEN_BEU_ENEMY_H
/*
 * Beat 'em up mode: the optional [BeatEmUp] section in the .def of an enemy, boss or prop (docs/beatemup/FORMAT.md).
 * An enemy is an ordinary MUGEN character; this section only adds what the mode needs. Without it every value below has
 * its default and the character works as a basic enemy. Pure C.
 */
#include "beu_fs.h"
#include "beu_pack.h"

enum { BEU_TYPE_ENEMY = 0, BEU_TYPE_BOSS, BEU_TYPE_PLAYER, BEU_TYPE_PROP };
enum { BEU_LIFEBAR_SMALL = 0, BEU_LIFEBAR_BOSS, BEU_LIFEBAR_NONE };

typedef struct BeuEnemyDef {
    int declared;                   /* the file has a [BeatEmUp] section */
    int type;                       /* BEU_TYPE_* */
    char display[BEU_NAME];         /* shown name; "" = the character's name */
    int score;                      /* points when defeated */
    int aggression;                 /* 0..100: how soon it attacks, how often */
    int range_x, range_z;           /* distance (game units at 320 wide) at which it attacks */
    int token;                      /* 1: needs an attack token to attack (default 1 for enemies and bosses) */
    char drop_item[BEU_NAME];
    int drop_chance;                /* 0..100 */
    int lifebar;                    /* BEU_LIFEBAR_* */
    int spawn_anim;                 /* animation played on arrival, -1 = none */
    int attack_btn;                 /* button of its normal attack: 0..5 = a, b, c, x, y, z (default a) */
    int grab_btn;                   /* button of its grab, same numbering (default b) */
    int grab_chance;                /* 0..100: percent of its attacks that are grabs (default 0) */
} BeuEnemyDef;

void BeuEnemy_Default(BeuEnemyDef *e);
/* Reads the [BeatEmUp] group of a .def (text, len bytes). Unknown keys are warnings, bad values errors. 1 = no errors. */
int BeuEnemy_Parse(BeuEnemyDef *e, const char *text, size_t len, const char *file, BeuDiag *diag);
int BeuEnemy_Load(BeuEnemyDef *e, const BeuFs *fs, const char *path, BeuDiag *diag);

#endif
