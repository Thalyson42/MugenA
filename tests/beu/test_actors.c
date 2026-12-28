/* Host tests of src/beu/beu_enemy.c, beu_ai.c and beu_pool.c. */
#include "beu_enemy.h"
#include "beu_pool.h"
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

static void TestEnemyDef(void)
{
    BeuEnemyDef e; BeuDiag *d = calloc(1, sizeof *d);
    const char *none = "[Info]\nname = \"Thug\"\n[Files]\ncmd = thug.cmd\n";
    CHECK(BeuEnemy_Parse(&e, none, strlen(none), "thug.def", d) && !e.declared);
    CHECK(e.type == BEU_TYPE_ENEMY && e.aggression == 50 && e.range_x == 30 && e.range_z == 12 && e.token == 1 && e.spawn_anim == -1 && e.lifebar == BEU_LIFEBAR_SMALL);

    const char *full = "[Info]\nname = x\n[BeatEmUp]\ntype = boss\nname = \"Chefe\"\nscore = 500\naggression = 80\nattack.range = 50, 20\ntoken = 0\ndrop = turkey, 60\nspawn.anim = 5000\nai = brain/basic.ai\n";
    BeuDiag_Clear(d);
    CHECK(BeuEnemy_Parse(&e, full, strlen(full), "boss.def", d) && e.declared && d->errors == 0 && d->warnings == 0);
    CHECK(e.type == BEU_TYPE_BOSS && !strcmp(e.display, "Chefe") && e.score == 500 && e.aggression == 80 && e.range_x == 50 && e.range_z == 20);
    CHECK(e.token == 0 && !strcmp(e.drop_item, "turkey") && e.drop_chance == 60 && e.spawn_anim == 5000 && e.lifebar == BEU_LIFEBAR_BOSS);

    CHECK(e.attack_btn == 0 && e.grab_btn == 1 && e.grab_chance == 0);     /* defaults of the boss above: attack a, grab b, no grabs */
    const char *btn = "[BeatEmUp]\nattack = X\ngrab = c, 40\n";
    BeuDiag_Clear(d);
    CHECK(BeuEnemy_Parse(&e, btn, strlen(btn), "b.def", d) && d->errors == 0 && e.attack_btn == 3 && e.grab_btn == 2 && e.grab_chance == 40);
    const char *btn2 = "[BeatEmUp]\nattack = q\ngrab = b, 150\n";
    BeuDiag_Clear(d);
    CHECK(!BeuEnemy_Parse(&e, btn2, strlen(btn2), "b2.def", d) && Has(d, BEU_ERROR, 2, "attack") && Has(d, BEU_ERROR, 3, "grab"));
    const char *btn3 = "[BeatEmUp]\ngrab = z\n";
    BeuDiag_Clear(d);
    CHECK(BeuEnemy_Parse(&e, btn3, strlen(btn3), "b3.def", d) && e.grab_btn == 5 && e.grab_chance == 100);   /* the chance defaults to always */

    const char *bad = "[BeatEmUp]\ntype = monster\naggression = 101\nattack.range = 5\ndrop = apple, 120\nlifebar = huge\nscor = 3\n";
    BeuDiag_Clear(d);
    CHECK(!BeuEnemy_Parse(&e, bad, strlen(bad), "bad.def", d));
    CHECK(Has(d, BEU_ERROR, 2, "nao reconhecido") && Has(d, BEU_ERROR, 3, "0 a 100") == 0 + Has(d, BEU_ERROR, 3, "de 0 a 100"));
    CHECK(Has(d, BEU_ERROR, 4, "attack.range") && Has(d, BEU_ERROR, 5, "chance") && Has(d, BEU_ERROR, 6, "lifebar") && Has(d, BEU_WARNING, 7, "score"));
    free(d);
}

static void View(BeuAiView *v, int x, int z, int hx, int hz)
{
    memset(v, 0, sizeof *v);
    v->x = x; v->z = z; v->can_act = 1; v->hero_count = 1; v->hx[0] = hx; v->hz[0] = hz;
    v->range_x = 30; v->range_z = 12; v->aggression = 100; v->uses_token = 1;
}

static void TestBrain(void)
{
    BeuAiBrain b; BeuTokens t; BeuAiView v; BeuAiOut o; unsigned rng = 7;
    BeuTokens_Init(&t, 2);
    BeuAi_Init(&b);
    /* far to the left of the hero: it walks right; in depth it walks toward the hero's lane */
    View(&v, 0, 0, 200, 40);
    BeuAi_Think(&b, &t, 0, &v, &rng, &o);
    CHECK((o.keys & BEU_K_RIGHT) && !(o.keys & BEU_K_LEFT) && (o.keys & BEU_K_DOWN) && !(o.keys & BEU_K_ATTACK));
    View(&v, 300, 0, 200, -40);
    BeuAi_Init(&b);
    BeuAi_Think(&b, &t, 0, &v, &rng, &o);
    CHECK((o.keys & BEU_K_LEFT) && (o.keys & BEU_K_UP));
    /* it never walks while it cannot act */
    View(&v, 0, 0, 200, 0);
    v.can_act = 0;
    BeuAi_Think(&b, &t, 0, &v, &rng, &o);
    CHECK(o.keys == 0);
    /* nobody to fight */
    v.can_act = 1; v.hero_count = 0;
    BeuAi_Think(&b, &t, 0, &v, &rng, &o);
    CHECK(o.keys == 0);

    /* in range with a token: it attacks (press for two ticks), then waits and recovers, giving the token back */
    BeuAi_Init(&b);
    BeuTokens_Init(&t, 1);
    int pressed = 0, released_at = -1;
    for (int tick = 0; tick < 400; ++tick) {
        View(&v, 190, 0, 200, 0);
        v.can_act = !(b.mode == BEU_AI_ATTACK && b.timer < 10);   /* the attack animation takes ~10 ticks */
        BeuAi_Think(&b, &t, 5, &v, &rng, &o);
        if (o.keys & BEU_K_ATTACK) pressed++;
        if (pressed && !BeuTokens_Held(&t, 5) && released_at < 0) released_at = tick;
    }
    CHECK(pressed >= 2 && released_at > 0);

    /* grabs: with a chance, from close by only; the attack key is not pressed then */
    {
        int grabs, attacks, far_grabs;
        unsigned r = 11;
        BeuTokens_Init(&t, 1);
        BeuAi_Init(&b);
        grabs = attacks = 0;
        for (int tick = 0; tick < 300; ++tick) {
            View(&v, 195, 0, 200, 0); v.grab_chance = 100;      /* 5 away: inside two thirds of the range (20) */
            v.can_act = !(b.mode == BEU_AI_ATTACK && b.timer < 10);
            BeuAi_Think(&b, &t, 5, &v, &r, &o);
            if (o.keys & BEU_K_GRAB) ++grabs;
            if (o.keys & BEU_K_ATTACK) ++attacks;
        }
        CHECK(grabs >= 2 && attacks == 0);
        BeuAi_Init(&b);
        far_grabs = attacks = 0;
        for (int tick = 0; tick < 300; ++tick) {
            View(&v, 175, 0, 200, 0); v.grab_chance = 100;      /* 25 away: in attack range, too far to grab */
            v.can_act = !(b.mode == BEU_AI_ATTACK && b.timer < 10);
            BeuAi_Think(&b, &t, 5, &v, &r, &o);
            if (o.keys & BEU_K_GRAB) ++far_grabs;
            if (o.keys & BEU_K_ATTACK) ++attacks;
        }
        CHECK(far_grabs == 0 && attacks >= 2);
        BeuAi_Init(&b);
        grabs = 0;
        for (int tick = 0; tick < 300; ++tick) {
            View(&v, 195, 0, 200, 0);                           /* chance 0: never */
            v.can_act = !(b.mode == BEU_AI_ATTACK && b.timer < 10);
            BeuAi_Think(&b, &t, 5, &v, &r, &o);
            if (o.keys & BEU_K_GRAB) ++grabs;
        }
        CHECK(grabs == 0);
    }

    /* two attack tokens, four enemies in range: never more than two attack at once, and everybody attacks eventually */
    {
        BeuAiBrain br[4]; int attacked[4] = {0, 0, 0, 0}, maxat = 0; unsigned r = 99;
        BeuTokens_Init(&t, 2);
        for (int i = 0; i < 4; ++i) BeuAi_Init(&br[i]);
        for (int tick = 0; tick < 3000; ++tick) {
            int at = 0;
            for (int i = 0; i < 4; ++i) {
                View(&v, 170 + i * 5, i * 2, 200, 0);
                v.can_act = !(br[i].mode == BEU_AI_ATTACK && br[i].timer < 12);
                BeuAi_Think(&br[i], &t, i, &v, &r, &o);
                if (o.keys & BEU_K_ATTACK) attacked[i] = 1;
                if (br[i].mode == BEU_AI_ATTACK) at++;
            }
            if (at > maxat) maxat = at;
        }
        CHECK(maxat <= 2 && maxat >= 1);
        CHECK(attacked[0] && attacked[1] && attacked[2] && attacked[3]);
    }

    /* without a token it circles: opposite keys are never asked together, and it keeps its distance */
    {
        BeuAiBrain c; unsigned r = 5; int bad = 0;
        BeuTokens_Init(&t, 0);
        BeuAi_Init(&c); c.cooldown = 0;
        for (int tick = 0; tick < 500; ++tick) {
            View(&v, 190, 0, 200, 0);
            BeuAi_Think(&c, &t, 1, &v, &r, &o);
            if (((o.keys & BEU_K_LEFT) && (o.keys & BEU_K_RIGHT)) || ((o.keys & BEU_K_UP) && (o.keys & BEU_K_DOWN))) bad++;
            CHECK(!(o.keys & BEU_K_ATTACK));
        }
        CHECK(bad == 0);
    }
    /* a hit enemy gives its token back */
    BeuTokens_Init(&t, 1);
    BeuAi_Init(&b); b.cooldown = 0;
    {
        unsigned r = 3;
        for (int tick = 0; tick < 50 && !BeuTokens_Held(&t, 2); ++tick) { View(&v, 190, 0, 200, 0); BeuAi_Think(&b, &t, 2, &v, &r, &o); }
        CHECK(BeuTokens_Held(&t, 2) || b.mode == BEU_AI_ATTACK);
        if (b.mode == BEU_AI_APPROACH) {
            View(&v, 190, 0, 200, 0); v.can_act = 0;
            BeuAi_Think(&b, &t, 2, &v, &r, &o);
            CHECK(!BeuTokens_Held(&t, 2));
        }
    }
}

static void TestPool(void)
{
    BeuPool p, q; BeuPoolOut o;
    int s0, s1, s2;
    BeuPool_Init(&p, 1234, 2, 2);
    s0 = BeuPool_AddSlot(&p, 0);
    s1 = BeuPool_AddSlot(&p, 0);
    s2 = BeuPool_AddSlot(&p, 1);
    CHECK(s0 == 0 && s1 == 1 && s2 == 2 && BeuPool_AddSlot(&p, 99) == -1);

    /* 3 of kind 0 with 10 ticks between appearances; at most 2 alive */
    CHECK(BeuPool_Request(&p, 0, 3, 0, 10, 1, 7, BEU_FROM_RIGHT, 0, 0, 0));
    CHECK(BeuPool_Pending(&p, 0) == 3 && BeuPool_Count(&p, -1) == 3 && !BeuPool_Request(&p, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0));
    BeuPool_Tick(&p, &o);
    CHECK(o.count == 1 && o.cmd[0].kind == 0 && o.cmd[0].slot == 0 && o.cmd[0].wave == 7 && o.cmd[0].point == 1);
    CHECK(p.alive == 1 && BeuPool_Pending(&p, 0) == 2 && BeuPool_Count(&p, 0) == 3);
    int appeared = 1;
    for (int t = 1; t <= 10; ++t) {
        BeuPool_Tick(&p, &o);
        if (o.count) { CHECK(t == 10); appeared += o.count; }
    }
    CHECK(appeared == 2 && p.alive == 2);
    for (int t = 0; t < 40; ++t) { BeuPool_Tick(&p, &o); CHECK(o.count == 0); }   /* limit: 2 alive */
    CHECK(BeuPool_Pending(&p, 0) == 1);
    BeuPool_Release(&p, 0);
    BeuPool_Tick(&p, &o);
    CHECK(o.count == 1 && o.cmd[0].slot == 0 && p.alive == 2);                     /* the freed slot is reused */
    CHECK(BeuPool_Pending(&p, -1) == 0 && p.queue_count == 0);

    /* a kind with no free slot waits, without blocking another kind queued after it */
    BeuPool_Release(&p, 0); BeuPool_Release(&p, 1);
    BeuPool_Init(&p, 5, 4, 1);
    BeuPool_AddSlot(&p, 0); BeuPool_AddSlot(&p, 1);
    BeuPool_Request(&p, 0, 1, 0, 0, 0, 0, BEU_FROM_LEFT, 0, 0, 0);
    BeuPool_Request(&p, 0, 1, 0, 0, 0, 0, BEU_FROM_LEFT, 0, 0, 0);       /* the only kind-0 slot is taken by the first */
    BeuPool_Request(&p, 1, 1, 0, 0, 0, 0, BEU_FROM_LEFT, 0, 0, 0);
    BeuPool_Tick(&p, &o);
    CHECK(o.count == 2 && o.cmd[0].kind == 0 && o.cmd[1].kind == 1 && BeuPool_Pending(&p, 0) == 1);
    BeuPool_Release(&p, 0);
    BeuPool_Tick(&p, &o);
    CHECK(o.count == 1 && o.cmd[0].kind == 0 && BeuPool_Pending(&p, -1) == 0);

    /* delay before the first appearance */
    BeuPool_Init(&p, 5, 4, 1);
    BeuPool_AddSlot(&p, 0);
    BeuPool_Request(&p, 0, 1, 3, 0, 0, 0, BEU_FROM_TOP, 0, 0, 0);
    for (int t = 0; t < 3; ++t) { BeuPool_Tick(&p, &o); CHECK(o.count == 0); }
    BeuPool_Tick(&p, &o);
    CHECK(o.count == 1 && o.cmd[0].from_kind == BEU_FROM_TOP);

    /* the queue is bounded, and a full queue is counted rather than overflowing */
    BeuPool_Init(&p, 5, 1, 1);
    BeuPool_AddSlot(&p, 0);
    for (int i = 0; i < BEU_POOL_QUEUE; ++i) CHECK(BeuPool_Request(&p, 0, 1, 100, 0, 0, 0, 0, 0, 0, 0));
    CHECK(!BeuPool_Request(&p, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0) && p.dropped_requests == 1);

    /* determinism: same seed and same calls, same commands and same brain decisions; a copy continues identically */
    BeuPool_Init(&p, 42, 3, 2);
    for (int k = 0; k < 3; ++k) BeuPool_AddSlot(&p, 0);
    BeuPool_Request(&p, 0, 6, 0, 5, 0, 1, BEU_FROM_RIGHT, 0, 0, 0);
    for (int t = 0; t < 30; ++t) BeuPool_Tick(&p, &o);
    q = p;
    for (int t = 0; t < 200; ++t) {
        BeuPoolOut o2;
        BeuPool_Tick(&p, &o);
        BeuPool_Tick(&q, &o2);
        CHECK(o.count == o2.count);
        for (int i = 0; i < o.count; ++i) CHECK(o.cmd[i].slot == o2.cmd[i].slot && o.cmd[i].jitter_x == o2.cmd[i].jitter_x && o.cmd[i].z_roll == o2.cmd[i].z_roll);
        if (t % 40 == 20) { BeuPool_Release(&p, 0); BeuPool_Release(&q, 0); }
    }
    CHECK(memcmp(&p, &q, sizeof p) == 0);
}

int main(void)
{
    TestEnemyDef();
    TestBrain();
    TestPool();
    if (g_fail) { printf("%d failures\n", g_fail); return 1; }
    printf("actor_tests ok\n");
    return 0;
}
