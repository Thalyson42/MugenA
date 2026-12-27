#ifndef MUGEN_BEU_ITEM_H
#define MUGEN_BEU_ITEM_H
/*
 * Beat 'em up mode: items and weapons (docs/beatemup/FORMAT.md, "Itens, armas e props"). An item is a text file
 * items/<name>.item that points to a prop (the thing seen on the floor) and says what picking it up does: life, points, power,
 * extra lives and, for weapons, what the hero holds afterwards. This module reads that file and holds the rules: who may pick an
 * item up, what the effects are, how a weapon wears out, and the book-keeping of the things lying in the level. Pure C, plain
 * integers, no pointers in the state structures (ready for the rollback snapshot).
 */
#include "beu_fs.h"
#include "beu_pack.h"

enum { BEU_PICK_WALK = 0, BEU_PICK_BUTTON, BEU_PICK_AUTO };
enum { BEU_WEAPON_NONE = 0, BEU_WEAPON_MELEE, BEU_WEAPON_THROWABLE, BEU_WEAPON_RANGED };

typedef struct BeuItemDef {
    int declared;                   /* the file has an [Item] group */
    char display[BEU_NAME];
    char prop[BEU_PATH];            /* prop .def (relative to the pack, or a name); "" = same name as the item */
    int pickup;                     /* BEU_PICK_* */
    int button;                     /* 0..5 = a, b, c, x, y, z; used by BEU_PICK_BUTTON */
    int range_x, range_z;           /* distance (game units at 320 wide) within which it can be taken */
    int sound_group, sound_no;      /* -1 = none */
    int lifetime;                   /* ticks a dropped item stays on the floor; 0 = forever */
    int life, power, score, lives;  /* effects (life and power may be negative) */
    int has_weapon;
    int w_type;                     /* BEU_WEAPON_* */
    int w_id;                       /* WeaponID the hero's .cns sees; 0 = the item's number in the level */
    int w_statebase;                /* hero state entered when the weapon is taken, -1 = none */
    int w_break_state;              /* hero state entered when the weapon breaks, -1 = none */
    int w_durability;               /* hits it survives; 0 = never breaks */
    int w_throw_vx, w_throw_vy, w_throw_vz;   /* thrown velocity in game units at 320 wide x 1000 per tick (x forward) */
    int w_throw_state;              /* state of the item's own character while it flies (its HitDef is there), -1 = none */
} BeuItemDef;

void BeuItem_Default(BeuItemDef *d);
/* Reads an .item text. Unknown keys are warnings, bad values errors. 1 = no errors. */
int BeuItem_Parse(BeuItemDef *d, const char *text, size_t len, const char *file, BeuDiag *diag);
int BeuItem_Load(BeuItemDef *d, const BeuFs *fs, const char *path, BeuDiag *diag);

/* Where an item lives: items/<name>.item of the pack. Returns 1 and writes the path. */
int BeuItem_Resolve(const BeuFs *fs, const char *pack_dir, const char *name, char *out, size_t n);
/* The prop (the picture on the floor) of an item: its "prop" key as a path under the pack or the game folder, or a prop named like
 * the item. Returns 1 and writes the .def path. */
int BeuItem_ResolveProp(const BeuFs *fs, const char *pack_dir, const char *item_name, const BeuItemDef *d, char *out, size_t n);

/* ---- rules ---- */

typedef struct BeuPickView {
    int dx, dz;                     /* item minus hero, game units */
    int hero_grounded;              /* the hero is not in the air */
    int hero_can_take;              /* alive and not locked in a hit or throw */
    int button_pressed;             /* the pickup button went down this tick (edge) */
    int item_grounded;              /* the item lies still (not flying after a throw) */
} BeuPickView;

/* 1 when the hero may take the item now. range scaled by `scale` (game width / 320). */
int BeuItem_CanPickup(const BeuItemDef *d, const BeuPickView *v, double scale);

/* What a hero holds. durability counts down; infinite = never breaks. kind < 0 = nothing. */
typedef struct BeuGear {
    int kind;                       /* item kind (index in the level's item table), -1 none */
    int id;                         /* WeaponID */
    int type;                       /* BEU_WEAPON_* */
    int durability;
    int infinite;
    int statebase;
    int break_state;
    int lives;                      /* extra lives picked up (the flow of stage 5 spends them) */
    int score;                      /* points from items */
} BeuGear;

/* Everything to zero (no weapon, no lives, no points). BeuGear_Clear only lets the weapon go. */
void BeuGear_Init(BeuGear *g);
void BeuGear_Clear(BeuGear *g);
/* What a pickup did, for the engine to apply. */
typedef struct BeuTake {
    int life_add, power_add, score_add, lives_add;
    int took_weapon;
    int dropped_kind;               /* the weapon the hero was holding, put back on the floor; -1 none */
    int dropped_durability;         /* 0 = infinite */
    int enter_state;                /* hero state to enter, -1 none */
} BeuTake;

/* Applies the effects of item `kind` to the hero. dur < 0: a fresh item; otherwise the durability left on a used weapon. */
void BeuItem_Take(const BeuItemDef *d, int kind, int default_id, int dur, BeuGear *g, BeuTake *out);
/* The hero hit something with the weapon: durability goes down by n. Returns 1 when the weapon broke (gear cleared). */
int BeuGear_Wear(BeuGear *g, int n);
/* The hero lets the weapon go (drop, throw): gear cleared; kind/durability for the item that appears. */
int BeuGear_Release(BeuGear *g, int *kind, int *durability);

/* ---- what lies in the level ---- */

#define BEU_WORLD_SLOTS 24

enum { BEU_WS_FREE = 0, BEU_WS_ITEM, BEU_WS_PROP, BEU_WS_FLYING };

typedef struct BeuWorldSlot {
    int state;                      /* BEU_WS_* */
    int type;                       /* 0 item, 1 prop: fixed when the slot is added */
    int kind;                       /* item kind or prop kind, fixed when the slot is added */
    int durability;                 /* of a dropped weapon: -1 fresh */
    int age;                        /* ticks since it appeared */
    int lifetime;                   /* 0 = forever */
    int owner;                      /* hero index that threw it (flying), 0 none */
    int broken_ticks;               /* props: ticks since broken (0 = intact) */
    int drop_kind;                  /* props: what it releases, -1 none */
    int drop_chance;
} BeuWorldSlot;

typedef struct BeuWorld {
    unsigned rng;
    int slot_count;
    BeuWorldSlot slot[BEU_WORLD_SLOTS];
} BeuWorld;

void BeuWorld_Init(BeuWorld *w, unsigned seed);
int BeuWorld_AddSlot(BeuWorld *w, int type, int kind);          /* slot index, -1 when full */
/* A free slot of this type and kind, or (items only) the oldest one in use so a drop is never lost. -1 when there is no slot. */
int BeuWorld_Acquire(BeuWorld *w, int type, int kind);
void BeuWorld_Release(BeuWorld *w, int slot);
/* One tick: ages the items; slots whose lifetime ran out are listed in expired (up to max) and released. */
int BeuWorld_Tick(BeuWorld *w, int *expired, int max);
/* The item is in its last second: the engine makes it blink. */
int BeuWorld_Blinking(const BeuWorldSlot *s);
/* A percent roll with the world's generator. chance 0..100. */
int BeuWorld_Roll(BeuWorld *w, int chance);

#endif
