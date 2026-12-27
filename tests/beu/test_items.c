/* Host tests of src/beu/beu_item.c: .item reader, pickup rules, effects, weapon wear, the world's book-keeping. */
#include "beu_item.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static int Has(const BeuDiag *d, int sev, int line, const char *needle)
{
    for (int i = 0; i < d->count; ++i)
        if (d->item[i].severity == sev && (line < 0 || d->item[i].line == line) && strstr(d->item[i].text, needle)) return 1;
    return 0;
}

static void TestParse(void)
{
    BeuItemDef it; BeuDiag *d = calloc(1, sizeof *d);
    const char *apple = "[Item]\nname = \"Maca\"\nprop = props/apple/apple.def\npickup = walk\nsound = 3, 0\nlifetime = 600\n[Effect]\nlife = +30\nscore = 50\n";
    CHECK(BeuItem_Parse(&it, apple, strlen(apple), "apple.item", d) && d->errors == 0 && d->warnings == 0);
    CHECK(!strcmp(it.display, "Maca") && !strcmp(it.prop, "props/apple/apple.def") && it.pickup == BEU_PICK_WALK);
    CHECK(it.sound_group == 3 && it.sound_no == 0 && it.lifetime == 600 && it.life == 30 && it.score == 50 && it.power == 0 && !it.has_weapon);
    CHECK(it.range_x == 24 && it.range_z == 12 && it.button == 1);

    const char *bat = "[Item]\nname = Taco\npickup = button\npickup.button = x\npickup.range = 30, 14\n[Weapon]\ntype = throwable\nid = 7\nstatebase = 6000\nbreak.state = 6090\ndurability = 12\nthrow.vel = 6, -3, 1\nthrow.state = 100\n";
    BeuDiag_Clear(d);
    CHECK(BeuItem_Parse(&it, bat, strlen(bat), "bat.item", d) && d->errors == 0 && d->warnings == 0);
    CHECK(it.pickup == BEU_PICK_BUTTON && it.button == 3 && it.range_x == 30 && it.range_z == 14);
    CHECK(it.has_weapon && it.w_type == BEU_WEAPON_THROWABLE && it.w_id == 7 && it.w_statebase == 6000 && it.w_break_state == 6090 && it.w_durability == 12);
    CHECK(it.w_throw_vx == 6 && it.w_throw_vy == -3 && it.w_throw_vz == 1 && it.w_throw_state == 100);

    const char *mel = "[Item]\n[Weapon]\n";
    BeuDiag_Clear(d);
    CHECK(BeuItem_Parse(&it, mel, strlen(mel), "m.item", d) && it.has_weapon && it.w_type == BEU_WEAPON_MELEE && it.w_statebase == -1 && it.w_durability == 0);
    const char *rng = "[Item]\n[Weapon]\ntype = ranged\n";
    BeuDiag_Clear(d);
    CHECK(BeuItem_Parse(&it, rng, strlen(rng), "r.item", d) && it.w_type == BEU_WEAPON_RANGED);

    const char *bad = "[Item]\npickup = touch\npickup.range = 5\nlifetime = -4\n[Effect]\nlife = lots\nlives = 12\nscor = 1\n[Weapon]\ntype = laser\nthrow.vel = 1\ndurabilty = 3\n";
    BeuDiag_Clear(d);
    CHECK(!BeuItem_Parse(&it, bad, strlen(bad), "bad.item", d));
    CHECK(Has(d, BEU_ERROR, 2, "pickup") && Has(d, BEU_ERROR, 3, "pickup.range") && Has(d, BEU_ERROR, 4, "lifetime"));
    CHECK(Has(d, BEU_ERROR, 6, "life") && Has(d, BEU_ERROR, 7, "lives") && Has(d, BEU_WARNING, 8, "score"));
    CHECK(Has(d, BEU_ERROR, 10, "type") && Has(d, BEU_ERROR, 11, "throw.vel") && Has(d, BEU_WARNING, 12, "durability"));

    const char *none = "[Weapon]\ntype = melee\n";
    BeuDiag_Clear(d);
    CHECK(!BeuItem_Parse(&it, none, strlen(none), "none.item", d) && Has(d, BEU_ERROR, 1, "[Item]"));
    free(d);
}

static void TestPickup(void)
{
    BeuItemDef it; BeuPickView v;
    BeuItem_Default(&it);
    memset(&v, 0, sizeof v);
    v.hero_can_take = 1; v.hero_grounded = 1; v.item_grounded = 1; v.dx = 20; v.dz = -10;
    CHECK(BeuItem_CanPickup(&it, &v, 1.0));
    v.dz = 13;  CHECK(!BeuItem_CanPickup(&it, &v, 1.0));      /* another lane */
    CHECK(BeuItem_CanPickup(&it, &v, 2.0));                    /* wider screen, wider range */
    v.dz = 0; v.dx = -25; CHECK(!BeuItem_CanPickup(&it, &v, 1.0));
    v.dx = 5; v.hero_grounded = 0; CHECK(!BeuItem_CanPickup(&it, &v, 1.0));   /* walk: not in the air */
    it.pickup = BEU_PICK_AUTO; CHECK(BeuItem_CanPickup(&it, &v, 1.0));
    v.hero_can_take = 0; CHECK(!BeuItem_CanPickup(&it, &v, 1.0));            /* in a hit */
    v.hero_can_take = 1; v.item_grounded = 0; CHECK(!BeuItem_CanPickup(&it, &v, 1.0)); /* flying */
    it.pickup = BEU_PICK_BUTTON; v.item_grounded = 1; v.hero_grounded = 1;
    CHECK(!BeuItem_CanPickup(&it, &v, 1.0));
    v.button_pressed = 1; CHECK(BeuItem_CanPickup(&it, &v, 1.0));
}

static void TestTake(void)
{
    BeuItemDef food, sword, axe; BeuGear g; BeuTake t;
    BeuItem_Default(&food); food.life = 30; food.score = 50; food.lives = 1; food.power = -5;
    BeuItem_Default(&sword); sword.has_weapon = 1; sword.w_type = BEU_WEAPON_MELEE; sword.w_durability = 3; sword.w_statebase = 6000; sword.w_break_state = 6090;
    BeuItem_Default(&axe); axe.has_weapon = 1; axe.w_type = BEU_WEAPON_MELEE; axe.w_id = 9;
    BeuGear_Init(&g);
    CHECK(g.kind == -1 && g.type == BEU_WEAPON_NONE);

    BeuItem_Take(&food, 0, 1, -1, &g, &t);
    CHECK(t.life_add == 30 && t.score_add == 50 && t.lives_add == 1 && t.power_add == -5 && !t.took_weapon && t.dropped_kind == -1 && t.enter_state == -1);
    CHECK(g.score == 50 && g.lives == 1 && g.kind == -1);

    BeuItem_Take(&sword, 2, 3, -1, &g, &t);
    CHECK(t.took_weapon && t.enter_state == 6000 && t.dropped_kind == -1);
    CHECK(g.kind == 2 && g.id == 3 && g.type == BEU_WEAPON_MELEE && g.durability == 3 && !g.infinite && g.break_state == 6090);

    CHECK(BeuGear_Wear(&g, 1) == 0 && g.durability == 2);
    BeuItem_Take(&axe, 4, 5, -1, &g, &t);            /* swap */
    CHECK(t.took_weapon && t.dropped_kind == 2 && t.dropped_durability == 2 && g.kind == 4 && g.id == 9 && g.infinite);
    CHECK(BeuGear_Wear(&g, 5) == 0 && g.kind == 4);                      /* never breaks */

    BeuItem_Take(&sword, 2, 3, 1, &g, &t);                               /* picked up with 1 use left */
    CHECK(t.dropped_kind == 4 && t.dropped_durability == 0 && g.durability == 1);
    CHECK(BeuGear_Wear(&g, 1) == 1 && g.kind == -1 && g.id == 0 && g.type == BEU_WEAPON_NONE);   /* broke */
    CHECK(BeuGear_Wear(&g, 1) == 0);

    BeuItem_Take(&sword, 2, 3, -1, &g, &t);
    int kind = -9, dur = -9;
    CHECK(BeuGear_Release(&g, &kind, &dur) == 1 && kind == 2 && dur == 3 && g.kind == -1);
    CHECK(BeuGear_Release(&g, &kind, &dur) == 0);
    for (int i = 0; i < 120; ++i) BeuItem_Take(&food, 0, 1, -1, &g, &t);
    CHECK(g.lives == 99);
}

static void TestWorld(void)
{
    BeuWorld w; int ex[4], n;
    BeuWorld_Init(&w, 7);
    int a0 = BeuWorld_AddSlot(&w, 0, 1), a1 = BeuWorld_AddSlot(&w, 0, 1), b0 = BeuWorld_AddSlot(&w, 0, 2), p0 = BeuWorld_AddSlot(&w, 1, 0);
    CHECK(a0 == 0 && a1 == 1 && b0 == 2 && p0 == 3);
    CHECK(BeuWorld_Acquire(&w, 0, 1) == 0);
    w.slot[0].state = BEU_WS_ITEM; w.slot[0].lifetime = 200; w.slot[0].age = 10;
    CHECK(BeuWorld_Acquire(&w, 0, 1) == 1);
    w.slot[1].state = BEU_WS_ITEM; w.slot[1].lifetime = 0; w.slot[1].age = 50;
    CHECK(BeuWorld_Acquire(&w, 0, 1) == 1);                  /* full: the oldest is recycled */
    CHECK(BeuWorld_Acquire(&w, 0, 3) == -1 && BeuWorld_Acquire(&w, 0, 2) == 2);
    w.slot[3].state = BEU_WS_PROP;
    CHECK(BeuWorld_Acquire(&w, 1, 0) == -1);                 /* props are never recycled */
    w.slot[0].age = 190;
    n = BeuWorld_Tick(&w, ex, 4);
    CHECK(n == 0 && w.slot[0].age == 191 && BeuWorld_Blinking(&w.slot[0]) == (((191 / 4) & 1) != 0));
    for (int i = 0; i < 9; ++i) n = BeuWorld_Tick(&w, ex, 4);
    CHECK(n == 1 && ex[0] == 0 && w.slot[0].state == BEU_WS_FREE);
    CHECK(w.slot[1].state == BEU_WS_ITEM && w.slot[1].lifetime == 0 && w.slot[3].state == BEU_WS_PROP);
    CHECK(!BeuWorld_Blinking(&w.slot[1]));
    for (int i = 0; i < BEU_WORLD_SLOTS; ++i) BeuWorld_AddSlot(&w, 0, 9);
    CHECK(BeuWorld_AddSlot(&w, 0, 9) == -1);

    int hits0 = 0, hits100 = 0, hits50 = 0;
    for (int i = 0; i < 1000; ++i) { hits0 += BeuWorld_Roll(&w, 0); hits100 += BeuWorld_Roll(&w, 100); hits50 += BeuWorld_Roll(&w, 50); }
    CHECK(hits0 == 0 && hits100 == 1000 && hits50 > 400 && hits50 < 600);
    BeuWorld a, b;
    BeuWorld_Init(&a, 5); BeuWorld_Init(&b, 5);
    int same = 1;
    for (int i = 0; i < 200; ++i) if (BeuWorld_Roll(&a, 37) != BeuWorld_Roll(&b, 37)) same = 0;
    CHECK(same);
}

int main(void)
{
    TestParse();
    TestPickup();
    TestTake();
    TestWorld();
    if (g_fail) { printf("%d check(s) failed\n", g_fail); return 1; }
    printf("item_tests: ok\n");
    return 0;
}
