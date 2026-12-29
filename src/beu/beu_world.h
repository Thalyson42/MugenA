#ifndef MUGEN_BEU_WORLD_H
#define MUGEN_BEU_WORLD_H
/*
 * Beat 'em up mode: the things that lie in the level (items, weapons) and the props that break (barrels, crates), plus the
 * weapon a hero holds. Glue between the pure rules of beu_item.c and the engine.
 *
 * Items and props are characters like everything else: each one is a Player in a reserved slot at the top of the helper range,
 * just below the enemies' slots (beu_actor.c). Items are team side 0: nothing hits them and nothing pushes them. Props are team
 * side 2 so the heroes' attacks hit them; they are not counted as enemies by the level. Hooks in the engine call this only
 * when Beu_IsActive().
 */
#include "beu_level.h"

struct Player;

/* Loads the items and props the level needs (its lists, drops, giveitem actions and the enemies' drops) and creates their
 * players. Call after Beu_Actors_Build. 1 = ready (also when there is nothing), 0 = failed (the log says which file and why). */
int Beu_World_Build(const BeuLevel *lv, const char *pack_dir);
/* Gives the slots back and frees the characters. Safe at any time. */
void Beu_World_Free(void);
int Beu_World_Ready(void);

/* Once per tick: puts the level's own items and props on the floor (first tick), ages items, lets heroes pick them up,
 * moves thrown weapons, removes broken props and releases what they hold. */
void Beu_World_Tick(void);

/* An item appears where an enemy fell, with a percent chance. Returns 1 when it appeared. */
int Beu_World_Drop(const char *item, int chance, double x, double y, double z);
/* "giveitem": every living hero takes the item at once. */
void Beu_World_GiveItem(const char *item);
/* Points earned from props and items. */
int Beu_World_Score(void);

/* What a hero holds: for the HUD (stage 5) and the triggers. `hero` is the player index of a main character. */
int Beu_World_HeroWeaponId(const struct Player *p);
int Beu_World_HeroWeaponType(const struct Player *p);
int Beu_World_HeroWeaponDurability(const struct Player *p);
int Beu_World_HeroLives(const struct Player *p);
int Beu_World_HeroScore(const struct Player *p);

/* Engine hooks. */
int Beu_World_Tick1(struct Player *p);          /* Ai_Tick: 1 when p is an item or a prop (they take no input) */
int Beu_World_IsObject(const struct Player *p);
int Beu_World_Reserved(int index);              /* Helper_Create: this slot belongs to an item or a prop */
void Beu_Weapon_OnHit(struct Player *attacker); /* the attacker's HitDef connected */
/* WeaponDrop, WeaponThrow, WeaponBreak controllers of the hero's .cns. */
void Beu_Weapon_Drop(struct Player *p);
void Beu_Weapon_Throw(struct Player *p);
void Beu_Weapon_Break(struct Player *p);

struct BeuIO;
/* Visits the items, props, thrown weapons and what every hero holds for the rollback snapshot (beu_io.h). */
void Beu_World_Visit(struct BeuIO *io);

#endif
