/* Host tests of src/beu/beu_expr.c, beu_level.c and beu_director.c. */
#include "beu_director.h"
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

static int Named(void *user, const char *name)
{
    (void)user;
    return strcmp(name, "boss") == 0 ? 1 : 0;
}

static int Eval(const char *text, const BeuExprCtx *c)
{
    BeuExpr e; BeuDiag *d = calloc(1, sizeof *d);
    int ok = BeuExpr_Compile(&e, text, "t.def", 1, d);
    int r = ok ? BeuExpr_Eval(&e, c) : -9999;
    free(d);
    return r;
}

static void TestExpr(void)
{
    BeuExprCtx c; BeuExpr e; BeuDiag *d = calloc(1, sizeof *d);
    memset(&c, 0, sizeof c);
    c.section_time = 70; c.level_time = 500; c.section = 2; c.waves_left = 1; c.num_enemy = 0; c.hero_count = 2;
    c.hero_x_max = 400; c.hero_x_min = 300; c.camera_x = 250; c.var[3] = 7;
    c.named_enemies = Named;
    CHECK(Eval("NumEnemy = 0 && SectionTime > 60", &c) == 1);
    CHECK(Eval("NumEnemy = 0 && SectionTime > 80", &c) == 0);
    CHECK(Eval("sectiontime >= 70 || 1 / 0", &c) == 1);            /* case-insensitive, short circuit */
    CHECK(Eval("1 + 2 * 3 - 4 / 2", &c) == 5);
    CHECK(Eval("(1 + 2) * 3 % 5", &c) == 4);
    CHECK(Eval("-3 + abs(-4) + min(5, 2) + max(1, 9)", &c) == 12);
    CHECK(Eval("!0 && !(1 = 2) && 3 != 4 && 3 == 3", &c) == 1);
    CHECK(Eval("10 / 0 + 10 % 0", &c) == 0);
    CHECK(Eval("HeroX - HeroXMin", &c) == 100 && Eval("HeroXMax", &c) == 400 && Eval("CameraX", &c) == 250);
    CHECK(Eval("Var(3) * 2", &c) == 14 && Eval("Section = 2 && WavesLeft = 1 && HeroCount = 2 && LevelTime = 500", &c) == 1);
    CHECK(Eval("NumEnemy(boss) = 1 && NumEnemy(thug) = 0 && NumEnemy( boss ) > 0", &c) == 1);
    CHECK(Eval("1.9 = 1", &c) == 1);                              /* decimals are truncated */
    CHECK(Eval("1 < 2 < 3", &c) == 1);

    /* errors name the file, the line and the problem */
    CHECK(!BeuExpr_Compile(&e, "NumEnemy =", "lvl.def", 12, d) && Has(d, BEU_ERROR, 12, "valor esperado"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "SectionTim > 3", "lvl.def", 13, d) && Has(d, BEU_ERROR, 13, "SectionTime"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "(1 + 2", "lvl.def", 14, d) && Has(d, BEU_ERROR, 14, "\")\" esperado"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "1 2", "lvl.def", 15, d) && Has(d, BEU_ERROR, 15, "inesperado"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "Var(16)", "lvl.def", 16, d) && Has(d, BEU_ERROR, 16, "0 a 15"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "   ", "lvl.def", 17, d) && Has(d, BEU_ERROR, 17, "vazia"));
    BeuDiag_Clear(d);
    CHECK(!BeuExpr_Compile(&e, "1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1", "lvl.def", 18, d) && Has(d, BEU_ERROR, 18, "grande demais"));
    CHECK(BeuExpr_Eval(&e, &c) == 0);                              /* an empty expression is never true */
    free(d);
}

static const char *LEVEL =
    "; fase de teste\n"
    "[Level]\n"                                                  /* 2 */
    "name = \"Rua\"\n"
    "stage = stages/rua.def\n"
    "bgm = music/rua.ogg\n"
    "bgmvolume = 80\n"
    "start.pos = 40, 0, 20\n"
    "[Section 1]\n"                                              /* 8 */
    "lock = 0\n"
    "bound = 0, 640\n"
    "[Section 2]\n"                                              /* 11 */
    "lock = 1\n"
    "bound = 640, 960\n"
    "belt = -20, 20\n"
    "clear = NumEnemy = 0 && WavesLeft = 0\n"
    "next = 3\n"
    "[Section 3]\n"                                              /* 17 */
    "lock = 1\n"
    "next = 0\n"
    "[Wave 2.1]\n"                                               /* 20 */
    "when = SectionTime = 0\n"
    "spawn = thug, 2, 0\n"
    "spawn = knife, 1, 1\n"
    "delay = 30\n"
    "from = right\n"
    "drop = apple, 25\n"
    "[Wave 2.2]\n"                                               /* 27 */
    "when = SectionTime > 120\n"
    "spawn = boss, 1\n"
    "from = pos:900,0,10\n"
    "event = warn\n"
    "[Wave 3.1]\n"                                               /* 32 */
    "spawn = thug, 1, 0\n"
    "[Prop 1]\n"                                                 /* 34 */
    "def = props/barrel/barrel.def\n"
    "pos = 300, 0, 10\n"
    "drop = apple, 50\n"
    "[Item 1]\n"                                                 /* 38 */
    "item = turkey\n"
    "pos = 500, 0, 5\n"
    "[Event warn]\n"                                             /* 41 */
    "do = message, 90, Cuidado, o chefe chegou\n"
    "do = bgm, music/boss.ogg, 90\n"
    "do = setvar, 1, min(HeroX, 500) + 1\n"
    "do = spawn, thug, 2, pos:910,0,0\n"
    "do = shake, 4, 30\n"
    "do = palfx, 20, 40, 0, 0\n"
    "[Event end]\n"
    "when = Var(1) = 99\n"
    "do = cinematic, cinematics/fim.def\n"
    "do = lock, 0\n"
    "do = bound, 0, 100\n"
    "do = giveitem, turkey\n"
    "do = endlevel\n";

static void TestLevelParse(void)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    CHECK(Beu_Level_Parse(lv, LEVEL, strlen(LEVEL), "lvl.def", d));
    CHECK(d->errors == 0 && d->warnings == 0);
    if (d->errors || d->warnings) for (int i = 0; i < d->count; ++i) { char b[300]; BeuDiag_Format(&d->item[i], b, sizeof b); printf("  %s\n", b); }
    CHECK(!strcmp(lv->name, "Rua") && !strcmp(lv->stage, "stages/rua.def") && lv->bgmvolume == 80 && lv->scrollback == 1);
    CHECK(lv->has_start && lv->start_x == 40 && lv->start_z == 20);
    CHECK(lv->section_count == 3 && lv->section[0].number == 1 && lv->section[0].has_bound && lv->section[0].bound_x1 == 640);
    CHECK(lv->section[0].next == 2);                           /* default: next in the file */
    CHECK(lv->section[1].lock && lv->section[1].has_belt && lv->section[1].belt_zmin == -20 && lv->section[1].has_clear && lv->section[1].next == 3);
    CHECK(lv->section[2].next == 0 && !lv->section[2].has_clear);
    CHECK(lv->wave_count == 3 && lv->wave[0].section == 2 && lv->wave[0].spawn_count == 2 && lv->wave[0].spawn[0].count == 2);
    CHECK(lv->wave[0].delay == 30 && lv->wave[0].from.kind == BEU_FROM_RIGHT && !strcmp(lv->wave[0].drop_item, "apple") && lv->wave[0].drop_chance == 25);
    CHECK(lv->wave[1].spawn[0].count == 1 && lv->wave[1].from.kind == BEU_FROM_POS && lv->wave[1].from.x == 900 && lv->wave[1].from.z == 10);
    CHECK(!strcmp(lv->wave[1].event, "warn") && !lv->wave[2].has_when);
    CHECK(lv->prop_count == 1 && lv->prop[0].x == 300 && lv->prop[0].drop_chance == 50 && lv->item_count == 1 && lv->item[0].x == 500);
    CHECK(lv->event_count == 2 && lv->event[0].action_count == 6 && lv->event[1].action_count == 5 && lv->event[1].has_when);
    CHECK(lv->event[0].action[0].kind == BEU_ACT_MESSAGE && lv->event[0].action[0].d[0] == 90 && !strcmp(lv->event[0].action[0].text, "Cuidado, o chefe chegou"));
    CHECK(lv->event[0].action[3].kind == BEU_ACT_SPAWN && lv->event[0].action[3].from.kind == BEU_FROM_POS && lv->event[0].action[3].from.x == 910);
    CHECK(lv->event[0].action[2].kind == BEU_ACT_SETVAR && lv->event[0].action[2].expr.count > 0);
    free(lv); free(d);
}

/* One bad line per case: the error must carry that line number and say what is wrong. */
static void Bad(const char *body, int line, const char *needle)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    char text[2048];
    snprintf(text, sizeof text, "[Level]\nstage = stages/rua.def\n%s", body);
    CHECK(!Beu_Level_Parse(lv, text, strlen(text), "bad.def", d));
    if (!Has(d, BEU_ERROR, line, needle)) {
        printf("  esperava erro na linha %d com \"%s\" para:\n%s\n", line, needle, body);
        for (int i = 0; i < d->count; ++i) { char b[300]; BeuDiag_Format(&d->item[i], b, sizeof b); printf("    %s\n", b); }
        g_fail++;
    }
    free(lv); free(d);
}

static void TestLevelErrors(void)
{
    /* lines: the two header lines above take 1 and 2, the body starts on line 3 */
    Bad("[Section 1]\nlock = 2\nclear = 1\n", 4, "0 ou 1");
    Bad("[Section 1]\nlock = 1\n[Section 1]\nlock = 1\n", 5, "repetida");
    Bad("[Section 1]\nlock = 0\n", 3, "precisa de \"bound\"");
    Bad("[Section 1]\nbound = 100, 50\n", 4, "menor que x1");
    Bad("[Section 1]\nlock = 1\nclear = NumEnemy = = 0\n", 5, "condicao");
    Bad("[Section 1]\nlock = 1\nclear = Numenemi = 0\n", 5, "NumEnemy");
    Bad("[Section 1]\nlock = 1\nnext = 7\n", 5, "nao existe");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 2.1]\nspawn = a, 1\n", 6, "Section 2");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave one]\nspawn = a, 1\n", 6, "<secao>.<n>");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 1.1]\nspawn = a, 0\n", 7, "quantidade");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 1.1]\nspawn = a, 1\nfrom = middle\n", 8, "nao reconhecido");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 1.1]\nspawn = a, 1\nfrom = pos:1\n", 8, "pos:x,y");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 1.1]\nspawn = a, 1\nevent = nope\n", 6, "nope");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Wave 1.1]\nspawn = a, 1\ndrop = x, 150\n", 8, "0 a 100");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Event e]\ndo = explode\n", 7, "desconhecida");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Event e]\ndo = lokc, 1\n", 7, "lock");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Event e]\ndo = bound, 5, 1\n", 7, "x0 < x1");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Event e]\ndo = setvar, 20, 1\n", 7, "0 a 15");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Event e]\ndo = cinematic, ../x.def\n", 7, "nao permitido");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Prop 1]\ndef = a.def\n", 6, "pos");
    Bad("[Section 1]\nlock = 1\nclear = 1\n[Item 1]\nitem = apple\npos = a, 3\n", 8, "nao e um numero");
    {
        /* the file as a whole: no [Level], no sections */
        BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
        const char *t = "[Prop 1]\ndef = a.def\npos = 1,2\n";
        CHECK(!Beu_Level_Parse(lv, t, strlen(t), "empty.def", d) && Has(d, BEU_ERROR, 0, "[Level]") && Has(d, BEU_ERROR, 0, "[Section]"));
        free(lv); free(d);
    }
    {
        /* warnings do not fail the parse */
        BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
        const char *t = "[Level]\nstage = s.def\nbgmvolum = 3\n[Section 1]\nlock = 1\n[Extra]\nx = 1\n";
        CHECK(Beu_Level_Parse(lv, t, strlen(t), "w.def", d) && d->errors == 0);
        CHECK(Has(d, BEU_WARNING, 3, "bgmvolume") && Has(d, BEU_WARNING, 6, "grupo desconhecido") && Has(d, BEU_WARNING, 4, "primeiro quadro"));
        free(lv); free(d);
    }
}

typedef struct World { int heroes, xmin, xmax, cam, enemies; } World;

static void Tick(BeuDirector *dir, const BeuLevel *lv, const World *w, BeuDirOut *out)
{
    BeuDirIn in;
    memset(&in, 0, sizeof in);
    in.hero_count = w->heroes; in.hero_x_min = w->xmin; in.hero_x_max = w->xmax; in.camera_x = w->cam; in.num_enemy = w->enemies;
    BeuDirector_Tick(dir, lv, &in, out);
}

static int CountSpawns(const BeuDirOut *o, const char *enemy)
{
    int n = 0;
    for (int i = 0; i < o->action_count; ++i) {
        const BeuDirAction *a = &o->action[i];
        if (a->kind != BEU_ACT_SPAWN) continue;
        if (a->spawn && !strcmp(a->spawn->enemy, enemy)) n += a->a;
        if (a->action && !strcmp(a->action->text, enemy)) n += a->a;
    }
    return n;
}

static void TestDirector(void)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    BeuDirector dir; BeuDirOut out; World w = { 1, 40, 40, 0, 0 };
    int t, spawned_thug = 0, saw_msg = 0, changed = 0;
    CHECK(Beu_Level_Parse(lv, LEVEL, strlen(LEVEL), "lvl.def", d));
    BeuDirector_Init(&dir, lv);

    /* section 1: free scrolling, ends when the hero reaches x1 = 640; the arrow shows while nothing blocks */
    Tick(&dir, lv, &w, &out);
    CHECK(!out.lock && out.has_bound && out.bound_x0 == 0 && out.bound_x1 == 640 && out.go && !out.level_done);
    w.xmin = w.xmax = 639;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.section == 0 && !out.section_changed);
    w.xmin = w.xmax = 640;
    Tick(&dir, lv, &w, &out);
    CHECK(out.section_changed && dir.section == 1 && out.lock && out.bound_x0 == 640 && out.bound_x1 == 960 && !out.go);

    /* section 2: wave 2.1 starts on its first tick (SectionTime = 0), wave 2.2 after 120 frames; clear needs both and no enemies */
    w.enemies = 0;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.section_time == 1 && CountSpawns(&out, "thug") == 2 && CountSpawns(&out, "knife") == 1);
    spawned_thug += CountSpawns(&out, "thug");
    w.enemies = 3;
    for (t = 0; t < 130; ++t) {
        Tick(&dir, lv, &w, &out);
        spawned_thug += CountSpawns(&out, "thug");
        for (int i = 0; i < out.action_count; ++i) if (out.action[i].kind == BEU_ACT_MESSAGE) saw_msg++;
        if (out.section_changed) changed = 1;
    }
    CHECK(spawned_thug == 4);                                   /* 2 from wave 2.1 + 2 from the "warn" event spawn, nothing twice */
    CHECK(saw_msg == 1 && !changed && dir.var[1] == 501);       /* the event ran once; setvar saw HeroX = 640 -> min(640,500)+1 */
    CHECK(dir.section == 1 && dir.event_fired[0] && dir.wave_fired[0] && dir.wave_fired[1]);

    /* the last enemy dies: the section clears and section 3 begins (it starts locked, no bound) */
    w.enemies = 0;
    Tick(&dir, lv, &w, &out);
    CHECK(out.section_changed && dir.section == 2 && out.lock && !out.has_bound);
    /* section 3 has one wave without a condition: it starts at once, then NumEnemy = 0 && WavesLeft = 0 ends the level */
    w.enemies = 1;
    Tick(&dir, lv, &w, &out);
    CHECK(CountSpawns(&out, "thug") == 1 && !out.level_done);
    w.enemies = 0;
    Tick(&dir, lv, &w, &out);
    CHECK(out.level_done && dir.done);
    Tick(&dir, lv, &w, &out);                                   /* final state is stable */
    CHECK(out.level_done && out.action_count == 0);

    /* an event with a condition and an endlevel action */
    BeuDirector_Init(&dir, lv);
    dir.var[1] = 99;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.event_fired[1] && out.level_done);
    {
        int cin = 0, give = 0;
        for (int i = 0; i < out.action_count; ++i) { cin += out.action[i].kind == BEU_ACT_CINEMATIC; give += out.action[i].kind == BEU_ACT_GIVEITEM; }
        CHECK(cin == 1 && give == 1);
    }
    free(lv); free(d);
}

static void TestDirectorDefaultsAndScrollback(void)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    const char *t = "[Level]\nstage = s.def\nscrollback = 0\n[Section 1]\nbound = 0, 400\n[Section 2]\nlock = 1\n";
    BeuDirector dir; BeuDirOut out; World w = { 1, 100, 100, 0, 0 };
    CHECK(Beu_Level_Parse(lv, t, strlen(t), "s.def", d) && lv->scrollback == 0);
    BeuDirector_Init(&dir, lv);
    Tick(&dir, lv, &w, &out);
    CHECK(out.bound_x0 == 0);
    w.cam = 150;
    Tick(&dir, lv, &w, &out);
    CHECK(out.bound_x0 == 150 && out.bound_x1 == 400);         /* the left limit never goes back */
    w.cam = 100;
    Tick(&dir, lv, &w, &out);
    CHECK(out.bound_x0 == 150);
    /* no heroes: the "reach x1" clear cannot be true */
    w.heroes = 0; w.xmax = 9999;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.section == 0);
    /* a stream of ticks gives the same result twice: the director holds all of its state in its own struct */
    {
        BeuDirector a, b; BeuDirOut oa, ob; World v = { 1, 0, 0, 0, 0 };
        BeuDirector_Init(&a, lv);
        for (int i = 0; i < 50; ++i) { v.xmax = i * 10; Tick(&a, lv, &v, &oa); }
        b = a;
        for (int i = 50; i < 90; ++i) { v.xmax = i * 10; Tick(&a, lv, &v, &oa); Tick(&b, lv, &v, &ob); }
        CHECK(memcmp(&a, &b, sizeof a) == 0 && oa.level_done == ob.level_done && oa.go == ob.go);
    }
    free(lv); free(d);
}

static int FakeExists(void *user, const char *path)
{
    (void)user;
    return !strcmp(path, "stages/rua.def") || !strcmp(path, "beatemup/demo/music/rua.ogg") || !strcmp(path, "beatemup/demo/cinematics/fim.def")
        || !strcmp(path, "beatemup/demo/props/barrel/barrel.def")
        || !strcmp(path, "beatemup/demo/enemies/thug/thug.def") || !strcmp(path, "beatemup/demo/enemies/boss/boss.def")
        || !strcmp(path, "chars/knife/knife.def")
        || !strcmp(path, "beatemup/demo/items/apple.item") || !strcmp(path, "beatemup/demo/items/turkey.item")
        || !strcmp(path, "beatemup/demo/items/crooked.item") || !strcmp(path, "beatemup/demo/items/orphan.item")
        || !strcmp(path, "beatemup/demo/props/apple/apple.def") || !strcmp(path, "beatemup/demo/props/turkey/turkey.def");
}

static int FakeRead(void *user, const char *path, char **data, size_t *len)
{
    const char *text = strstr(path, "boss") ? "[BeatEmUp]\ntype = boss\nscor = 1\n" : "[Info]\nname = x\n";
    if (strstr(path, "crooked.item")) text = "[Item]\nname = x\n[Effect]\nlife = many\n";
    else if (strstr(path, "orphan.item")) text = "[Item]\nprop = props/nowhere/nowhere.def\n";
    else if (strstr(path, ".item")) text = "[Item]\nname = x\n[Effect]\nlife = 30\n";
    (void)user;
    *data = malloc(strlen(text) + 1);
    strcpy(*data, text);
    *len = strlen(text);
    return 1;
}

static void TestValidate(void)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    BeuFs fs;
    memset(&fs, 0, sizeof fs);
    fs.exists = FakeExists;
    fs.read = FakeRead;
    CHECK(Beu_Level_Parse(lv, LEVEL, strlen(LEVEL), "beatemup/demo/level.def", d));
    /* the stage, the music, the prop, the first cinematic, the pack's thug, the boss and chars/knife exist; "music/boss.ogg" (line 43) does not */
    CHECK(!Beu_Level_Validate(lv, &fs, "beatemup/demo", d));
    CHECK(Has(d, BEU_ERROR, 43, "musica nao encontrado") && d->errors == 1);
    CHECK(Has(d, BEU_WARNING, 3, "score") && d->warnings == 1);           /* the boss's [BeatEmUp] has a misspelled key (line 3 of its file) */
    /* a name that exists nowhere is an error on the line of its spawn */
    BeuDiag_Clear(d);
    {
        const char *t = "[Level]\nstage = stages/rua.def\n[Section 1]\nlock = 1\n[Wave 1.1]\nspawn = ghost, 1\n";
        CHECK(Beu_Level_Parse(lv, t, strlen(t), "g.def", d));
        CHECK(!Beu_Level_Validate(lv, &fs, "beatemup/demo", d) && Has(d, BEU_ERROR, 6, "inimigo nao encontrado: \"ghost\""));
    }
    /* items: a drop, a level item and a giveitem that exist pass; a missing one, a broken one and one without its prop do not */
    BeuDiag_Clear(d);
    {
        const char *t = "[Level]\nstage = stages/rua.def\n[Section 1]\nlock = 1\n[Wave 1.1]\nspawn = thug, 1\ndrop = ghostfood, 50\n"
                        "[Item 1]\nitem = crooked\npos = 1,0,0\n[Item 2]\nitem = orphan\npos = 2,0,0\n[Item 3]\nitem = apple\npos = 3,0,0\n"
                        "[Prop 1]\ndef = nobarrel\npos = 4,0,0\n[Prop 2]\ndef = props/barrel/barrel.def\npos = 5,0,0\ndrop = turkey, 10\n";
        CHECK(Beu_Level_Parse(lv, t, strlen(t), "i.def", d));
        CHECK(!Beu_Level_Validate(lv, &fs, "beatemup/demo", d));
        CHECK(Has(d, BEU_ERROR, 5, "item nao encontrado: \"ghostfood\""));
        CHECK(Has(d, BEU_ERROR, 4, "life") && d->item[0].line >= 0);          /* crooked.item line 4: life = many */
        CHECK(Has(d, BEU_ERROR, 1, "orphan") && Has(d, BEU_ERROR, 17, "prop nao encontrado: \"nobarrel\""));
        CHECK(d->errors == 4);
    }
    free(lv); free(d);
}

/* Enemies requested in a tick count as alive when the section is judged in that same tick (the engine only sees them next tick). */
static void TestSpawnCountsAtOnce(void)
{
    BeuLevel *lv = calloc(1, sizeof *lv); BeuDiag *d = calloc(1, sizeof *d);
    const char *t = "[Level]\nstage = s.def\n[Section 1]\nlock = 1\n[Wave 1.1]\nspawn = thug, 2\n[Section 2]\nlock = 1\nnext = 0\n";
    BeuDirector dir; BeuDirOut out; World w = { 1, 0, 0, 0, 0 };
    CHECK(Beu_Level_Parse(lv, t, strlen(t), "s.def", d));
    BeuDirector_Init(&dir, lv);
    Tick(&dir, lv, &w, &out);                      /* the engine reports 0 enemies: the 2 just requested are not in the world yet */
    CHECK(out.spawn_requested == 2 && dir.section == 0 && !out.section_changed && !out.go);
    w.enemies = 2;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.section == 0);
    w.enemies = 0;
    Tick(&dir, lv, &w, &out);
    CHECK(dir.section == 1 && out.section_changed);
    free(lv); free(d);
}

int main(void)
{
    TestExpr();
    TestSpawnCountsAtOnce();
    TestLevelParse();
    TestLevelErrors();
    TestValidate();
    TestDirector();
    TestDirectorDefaultsAndScrollback();
    if (g_fail) { printf("%d failures\n", g_fail); return 1; }
    printf("level_tests ok\n");
    return 0;
}
