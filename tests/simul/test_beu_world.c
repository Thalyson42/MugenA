/*
 * Host tests of src/beu/beu_world.c (compiled unchanged) over Player/GameVars objects in memory, with the engine's player
 * functions replaced by the stand-ins of beu_stubs.c: items and props are loaded once per kind and live in reserved slots just
 * below the enemies'; heroes pick items up, hold and lose weapons, a thrown weapon flies and lands, a broken prop releases its
 * drop, and everything goes back to the helper allocator when the level ends.
 */
#include "beu_stubs.h"
#include "beu/beu.h"
#include "beu/beu_actor.h"
#include "beu/beu_engine.h"
#include "beu/beu_run.h"
#include "beu/beu_world.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static CharData cd;

static const char *LEVEL =
    "[Level]\nstage = s.def\n"
    "[Section 1]\nbound = 0, 1000\n"
    "[Prop 1]\ndef = barrel\npos = 200, 0, 10\n"
    "[Item 1]\nitem = apple\npos = 100, 0, 5\n"
    "[Item 2]\nitem = sword\npos = 300, 0, 5\n"
    "[Item 3]\nitem = bottle\npos = 40, 0, 5\n";

static Player *Hero(int index, double x)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    p->data = &cd;
    p->index = index;
    p->team_side = 1;
    p->active = 1;
    p->alive = 1;
    p->life = 500;
    p->life_max = 1000;
    p->power_ref = &p->power;
    p->pos.x = x;
    p->facing = 1;
    p->statetype = STATETYPE_STAND;
    p->movetype = MOVETYPE_IDLE;
    g_game->players[index] = p;
    if (g_game->players_first == 0 || index < g_game->players_first) g_game->players_first = index;
    if (index > g_game->players_last) g_game->players_last = index;
    g_game->players_active++;
    return p;
}

static void Frames(int n) { for (int i = 0; i < n; ++i) Beu_Run_Tick(); }

static int Active(int lo, int hi)
{
    int n = 0;
    for (int i = lo; i <= hi; ++i) if (g_game->players[i]->active) ++n;
    return n;
}

int main(void)
{
    GameVars *g;
    Player *hero, *barrel = NULL, *thrown = NULL;
    int i, lo = 0;

    Stubs_Reset();
    g = g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g->stage.unit = 640.0;                 /* authored x 100 = game x 50 */
    g->player_slots = 40;
    g->font_medium = (Font *)&cd; g->font_small = (Font *)&cd;
    g->fight.snd = (Snd *)&cd;
    Stubs_InstallPlaceholders(9, 40);
    {
        BeuDepthCfg depth;
        BeuDepth_Default(&depth);
        depth.zmin = 0; depth.zmax = 60;
        Beu_SetDepth(&depth);
    }
    hero = Hero(1, 400);
    g->screen_left = 0; g->screen_right = 320;
    Beu_SetActive(1);

    /* a missing item stops the level, naming the file and what was searched */
    Stubs_AddFile("beatemup/demo/levels/1/level.def", LEVEL);
    Stubs_AddFile("beatemup/demo/props/barrel/barrel.def", "[Info]\nname = barrel\n[BeatEmUp]\ntype = prop\nscore = 10\ndrop = apple, 100\n");
    CHECK(!Beu_Run_Start("beatemup/demo/levels/1/level.def") && !Beu_Run_Active());
    CHECK(strstr(g_stub_log, "item \"apple\" nao encontrado") && strstr(g_stub_log, "beatemup/demo/items/apple.item"));
    CHECK(!Beu_World_Ready() && g_stub_chars_loaded == g_stub_chars_freed);

    Stubs_AddFile("beatemup/demo/items/apple.item", "[Item]\nname = Apple\nlifetime = 120\nsound = 3, 0\n[Effect]\nlife = 30\nscore = 50\nlives = 1\n");
    Stubs_AddFile("beatemup/demo/items/sword.item", "[Item]\nname = Sword\npickup.range = 20, 10\n[Weapon]\ntype = melee\nstatebase = 6000\nbreak.state = 6090\ndurability = 2\n");
    Stubs_AddFile("beatemup/demo/items/bottle.item", "[Item]\nname = Bottle\npickup = auto\nlifetime = 0\n[Weapon]\ntype = throwable\nthrow.vel = 6, -3\n");
    Stubs_AddFile("beatemup/demo/props/apple/apple.def", "[Info]\nname = apple\n");
    Stubs_AddFile("beatemup/demo/props/sword/sword.def", "[Info]\nname = sword\n");
    Stubs_AddFile("beatemup/demo/props/bottle/bottle.def", "[Info]\nname = bottle\n");
    g_stub_log[0] = 0;
    g_stub_chars_loaded = g_stub_chars_freed = 0;
    CHECK(Beu_Run_Start("beatemup/demo/levels/1/level.def") && Beu_World_Ready());
    CHECK(g_stub_chars_loaded == 4);                       /* barrel, apple, sword, bottle: once each */
    CHECK(strstr(g_stub_log, "1 tipo(s) de prop e 3 de item, 13 objeto(s) reservados nos slots 28 a 40"));
    CHECK(Beu_World_Reserved(28) && Beu_World_Reserved(40) && !Beu_World_Reserved(27) && !Beu_World_Reserved(41));
    CHECK(Beu_World_IsObject(g->players[40]) && !Beu_World_IsObject(hero));
    CHECK(Active(28, 40) == 0);

    /* the first tick puts the level's props and items on the floor: items are neutral, the barrel is side 2 */
    Frames(1);
    CHECK(Active(28, 40) == 4);
    {
        int items = 0, props = 0;
        for (i = 28; i <= 40; ++i) {
            Player *p = g->players[i];
            if (!p->active) continue;
            if (p->team_side == 0) ++items;
            if (p->team_side == 2) { ++props; barrel = p; }
        }
        CHECK(items == 3 && props == 1);
        CHECK(barrel && fabs(barrel->pos.x - 100.0) < 0.01 && fabs(barrel->pos.z - 5.0) < 0.01);   /* authored 200,10 x 0.5 */
    }
    /* the level does not count props as enemies */
    CHECK(Beu_Actors_NumEnemy(NULL) == 0);

    /* far from everything nothing is taken; at the apple (game x 50) it is: life, points, a life, the sound */
    Frames(5);
    CHECK(Active(28, 40) == 4 && hero->life == 500);
    hero->pos.x = 52; hero->pos.z = 0;
    Frames(1);
    CHECK(hero->life == 530 && Beu_World_Score() == 50 && Beu_World_HeroLives(hero) == 1 && Beu_World_HeroScore(hero) == 50);
    CHECK(Active(28, 40) == 3 && g_stub_sounds == 1 && g_stub_last_sound_group == 3 && g_stub_last_sound_no == 0);
    Frames(3);
    CHECK(hero->life == 530);                             /* it was taken once */

    /* a hero in the air does not take a walk item; in a hit neither */
    hero->pos.x = 150; hero->statetype = STATETYPE_AIR;
    Frames(2);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    hero->statetype = STATETYPE_STAND; hero->movetype = MOVETYPE_HIT;
    Frames(2);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    hero->movetype = MOVETYPE_IDLE;
    /* wrong lane: the sword is at z 2.5, range 10 */
    hero->pos.z = 40;
    Frames(2);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    hero->pos.z = 0;
    g_stub_changes = 0;
    Frames(1);
    CHECK(Beu_World_HeroWeaponId(hero) == 2 && Beu_World_HeroWeaponType(hero) == 1 && Beu_World_HeroWeaponDurability(hero) == 2);
    CHECK(g_stub_changes == 1 && g_stub_last_state == 6000 && g_stub_last_changed == hero);       /* the pickup state */
    CHECK(Active(28, 40) == 2);

    /* the weapon wears down with each hit; helpers count as their root; the second hit breaks it and enters the break state */
    Beu_Weapon_OnHit(hero);
    CHECK(Beu_World_HeroWeaponDurability(hero) == 1);
    {
        Player helper; memset(&helper, 0, sizeof helper);
        helper.root = hero; helper.helper = 1;
        CHECK(Beu_World_HeroWeaponId(&helper) == 2);
        Beu_Weapon_OnHit(&helper);
    }
    CHECK(Beu_World_HeroWeaponId(hero) == 0 && g_stub_last_state == 6090 && Beu_World_HeroWeaponDurability(hero) == 0);
    Beu_Weapon_OnHit(hero);                               /* nothing held: nothing happens */
    CHECK(g_stub_changes == 2);

    /* drop the weapon: it lies at the hero's feet and is not picked up again until the hero steps away; the wear is kept */
    hero->pos.x = 300;
    Frames(1);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);             /* the level's sword was taken already: only the spare slots remain */
    CHECK(Active(28, 40) == 2);

    /* the bottle (auto pickup, infinite) is taken from the air too; throw it: it flies forward and lands as an item again */
    hero->pos.x = 22; hero->statetype = STATETYPE_AIR;
    Frames(1);
    CHECK(Beu_World_HeroWeaponId(hero) == 3 && Beu_World_HeroWeaponType(hero) == 2);
    hero->statetype = STATETYPE_STAND;
    hero->pos.y = 0;
    Beu_Weapon_Throw(hero);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    for (i = 28; i <= 40; ++i) {
        Player *p = g->players[i];
        if (p->active && p->team_side == 1) thrown = p;
    }
    CHECK(thrown != NULL && thrown->facing == 1 && thrown->pos.y < 0);                 /* flying: it hits enemies, so side 1 */
    {
        double x0 = thrown->pos.x;
        Frames(5);
        CHECK(thrown->pos.x > x0 + 20 && thrown->team_side == 1);
        Frames(120);
        CHECK(thrown->team_side == 0 && thrown->pos.y == 0 && thrown->active && thrown->pos.x > x0 + 60);     /* landed, neutral again */
        CHECK(g_stub_last_state == 0 && g_stub_last_changed == thrown);
    }
    CHECK(Beu_World_HeroWeaponId(hero) == 0);             /* far away: not taken back by itself */
    hero->pos.x = thrown->pos.x;
    Frames(1);
    CHECK(Beu_World_HeroWeaponId(hero) == 3);

    /* drop it at the feet: blocked until the hero steps away */
    Beu_Weapon_Drop(hero);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    Frames(10);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    hero->pos.x += 200;
    Frames(2);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);             /* out of range: the block is lifted */
    hero->pos.x -= 200;
    Frames(1);
    CHECK(Beu_World_HeroWeaponId(hero) == 3);             /* back in range: taken again */
    Beu_World_GiveItem("ghost");                          /* unknown: nothing */
    g_stub_sounds = 0;
    hero->life = 100;
    Beu_World_GiveItem("apple");
    CHECK(hero->life == 130 && g_stub_sounds == 1 && Beu_World_HeroLives(hero) == 2);

    /* the barrel: broken by a hit, it gives its points and releases an apple, then goes away */
    barrel->life = 0; barrel->alive = 0;
    {
        int before = Active(28, 40);
        Frames(1);
        CHECK(Beu_World_Score() == 50 + 10 + 50 && Active(28, 40) == before + 1);
        Frames(1);
        CHECK(Beu_World_Score() == 110);                   /* the points are counted once */
        Frames(70);
        CHECK(!barrel->active);
    }
    for (i = 28; i <= 40; ++i) if (g->players[i]->active && g->players[i]->team_side == 0 && g->players[i]->pos.x > 90 && g->players[i]->pos.x < 110) lo = i;
    CHECK(lo != 0);                                       /* the apple fell where the barrel was */
    hero->pos.x = 400;
    Frames(130);
    CHECK(!g->players[lo]->active);                       /* an apple with lifetime = 120 goes away if nobody takes it */

    /* chance and unknown names */
    {
        int n0 = Active(28, 40);
        CHECK(!Beu_World_Drop("apple", 0, 10, 0, 0) && !Beu_World_Drop("nothing", 100, 10, 0, 0) && Active(28, 40) == n0);
        CHECK(Beu_World_Drop("apple", 100, 10, 0, 0) && Active(28, 40) == n0 + 1);
        for (i = 0; i < 6; ++i) Beu_World_Drop("apple", 100, 10 + i, 0, 0);
        CHECK(Active(28, 40) <= n0 + 4);                  /* only the kind's spare slots: the oldest one is reused, never more */
    }

    /* the level ends: everything goes back to the helper allocator */
    {
        int created_before = g_stub_created;
        Beu_Run_Stop();
        CHECK(!Beu_World_Ready() && !Beu_World_Reserved(40) && g_stub_chars_freed >= 4);
        CHECK(g_stub_created == created_before + 13);
        CHECK(g->players[40]->data == NULL && g->players[40]->helper == 1 && g->players[40]->index == 40 && !g->players[40]->active);
        CHECK(Beu_World_HeroWeaponId(hero) == 0 && Beu_World_HeroLives(hero) == 0);
    }

    /* not enough room: the level does not run and says why */
    g->player_slots = 15;
    Stubs_InstallPlaceholders(9, 15);
    g_stub_log[0] = 0;
    CHECK(!Beu_Run_Start("beatemup/demo/levels/1/level.def") && strstr(g_stub_log, "so cabem"));

    /* a level without props and items builds nothing */
    g->player_slots = 40;
    Stubs_InstallPlaceholders(9, 40);
    g_stub_default_text = "[Level]\nstage = s.def\n[Section 1]\nbound = 0, 100\n";
    CHECK(Beu_Run_Start("other.def") && Beu_World_Ready() && !Beu_World_Reserved(40));
    Frames(3);
    Beu_Run_Stop();

    /* outside the mode the weapon triggers answer 0 */
    Beu_SetActive(0);
    CHECK(Beu_World_HeroWeaponId(hero) == 0);
    printf("beu_world: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
