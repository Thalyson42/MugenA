/* Host tests of src/beu: diagnostics, INI reader, pack.def reader, reference resolution, validation and scanning. */
#include "beu.h"
#include "beu_ini.h"
#include "beu_pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

/* ---- an in-memory game folder ---- */
typedef struct Mem { const char *path[32]; const char *text[32]; int n; } Mem;

static void MemAdd(Mem *m, const char *path, const char *text) { m->path[m->n] = path; m->text[m->n++] = text; }

static int MemRead(void *u, const char *path, char **data, size_t *len)
{
    Mem *m = (Mem *)u;
    for (int i = 0; i < m->n; ++i)
        if (!strcmp(m->path[i], path)) { *data = strdup(m->text[i]); *len = strlen(m->text[i]); return 1; }
    return 0;
}
static int MemExists(void *u, const char *path)
{
    Mem *m = (Mem *)u;
    for (int i = 0; i < m->n; ++i) if (!strcmp(m->path[i], path)) return 1;
    return 0;
}
static int MemList(void *u, const char *dir, void (*cb)(void *, const char *), void *cbu)
{
    Mem *m = (Mem *)u;
    size_t dl = strlen(dir);
    char seen[64][48]; int ns = 0;
    for (int i = 0; i < m->n; ++i) {
        if (strncmp(m->path[i], dir, dl) || m->path[i][dl] != '/') continue;
        const char *rest = m->path[i] + dl + 1;
        const char *slash = strchr(rest, '/');
        if (!slash) continue;
        char name[48]; snprintf(name, sizeof name, "%.*s", (int)(slash - rest), rest);
        int dup = 0; for (int k = 0; k < ns; ++k) dup |= !strcmp(seen[k], name);
        if (!dup) { strcpy(seen[ns++], name); cb(cbu, name); }
    }
    return 1;
}
static BeuFs MemFs(Mem *m) { BeuFs f = { m, MemRead, MemExists, MemList }; return f; }

static int Has(const BeuDiag *d, int sev, int line, const char *needle)
{
    for (int i = 0; i < d->count; ++i)
        if (d->item[i].severity == sev && (line < 0 || d->item[i].line == line) && strstr(d->item[i].text, needle)) return 1;
    return 0;
}

static const char *GOOD =
    "; manifest\n"
    "[Info]\nname = \"Meu Pacote\"\nauthor = Fulano ; quem fez\nversion = 1.0\nmugenversion = 1.1\nbeuversion = 1\n"
    "[Players]\nhero1, stage=stages/rua.def\nkfm\nchars/kfm/kfm.def\n"
    "[Levels]\n2 = levels/2/level.def\n1 = levels/1/level.def\ncinematic.intro = cinematics/intro.def\n"
    "[Rules]\nlives = 5\ncontinues = 2\nfriendlyfire = 1\ndropin = 0\nmaxenemies = 12\nlife.mul = 150\n"
    "[Hud]\ndef = hud/hud.def\n";

static void TestIni(void)
{
    BeuDiag d; BeuIni ini;
    BeuDiag_Clear(&d);
    const char *t = "\xEF\xBB\xBF[A]\r\nk = \"a ; b\" ; c\r\nspawn = 1\r\nspawn = 2\r\nbare line\r\n\r\n[a]\nx=1\n";
    BeuIni_Parse(&ini, t, strlen(t), "t.def", &d);
    CHECK(d.errors == 0 && ini.count == 2);
    int g = BeuIni_FindGroup(&ini, "a", -1);
    CHECK(g == 0 && BeuIni_FindGroup(&ini, "A", g) == 1);          /* same name twice, case-insensitive */
    const BeuEntry *e = BeuIni_Get(&ini, 0, "K");
    CHECK(e && !strcmp(e->value, "a ; b") && e->line == 2);        /* ';' inside quotes stays */
    int i = BeuIni_Next(&ini, 0, "spawn", -1);
    CHECK(i == 1 && BeuIni_Next(&ini, 0, "spawn", i) == 2 && BeuIni_Next(&ini, 0, "spawn", 2) == -1);
    CHECK(ini.g[0].e[3].has_eq == 0 && !strcmp(ini.g[0].e[3].raw, "bare line") && ini.g[0].e[3].line == 5);
    BeuIni_Free(&ini);

    BeuDiag_Clear(&d);
    t = "orphan = 1\n[Broken\nk=v\n[Ok]\n";
    BeuIni_Parse(&ini, t, strlen(t), "t.def", &d);
    CHECK(Has(&d, BEU_ERROR, 1, "fora de um grupo") && Has(&d, BEU_ERROR, 2, "sem ']'"));
    CHECK(Has(&d, BEU_ERROR, 3, "fora de um grupo"));               /* after a broken header nothing belongs to a group */
    BeuIni_Free(&ini);

    int v; double f;
    CHECK(Beu_ParseInt(" 12 ", &v) && v == 12 && Beu_ParseInt("-3", &v) && v == -3);
    CHECK(!Beu_ParseInt("12x", &v) && !Beu_ParseInt("", &v) && !Beu_ParseInt("99999999999", &v));
    CHECK(Beu_ParseFloat("1.5", &f) && f == 1.5 && !Beu_ParseFloat("1.5.2", &f));
    static const char *const known[] = { "lives", "continues", NULL };
    CHECK(Beu_Suggest("live", known) && !strcmp(Beu_Suggest("contiunes", known), "continues"));
    CHECK(Beu_Suggest("zzzzzz", known) == NULL);
    char list[] = " a , b,c "; char *part[4];
    CHECK(Beu_SplitList(list, part, 4) == 3 && !strcmp(part[0], "a") && !strcmp(part[2], "c"));
}

static void TestParse(void)
{
    BeuDiag *d = calloc(1, sizeof *d); BeuPack *p = calloc(1, sizeof *p);
    CHECK(Beu_Pack_Parse(p, GOOD, strlen(GOOD), "beatemup/meu", d));
    CHECK(d->errors == 0 && d->warnings == 0);
    CHECK(!strcmp(p->name, "Meu Pacote") && !strcmp(p->author, "Fulano") && !strcmp(p->mugenversion, "1.1") && p->beuversion == 1);
    CHECK(p->player_count == 3 && !strcmp(p->players[0].ref, "hero1") && !strcmp(p->players[0].stage, "stages/rua.def"));
    CHECK(p->level_count == 2 && p->levels[0].number == 1 && p->levels[1].number == 2);   /* sorted by number */
    CHECK(!strcmp(p->levels[0].path, "levels/1/level.def"));
    CHECK(p->cinematic_count == 1 && !strcmp(p->cinematics[0].name, "intro"));
    CHECK(p->rules.lives == 5 && p->rules.continues == 2 && p->rules.friendlyfire == 1 && p->rules.dropin == 0 &&
          p->rules.maxenemies == 12 && p->rules.life_mul == 150);
    CHECK(!strcmp(p->hud, "hud/hud.def"));

    /* defaults */
    const char *min = "[Info]\nname=X\nbeuversion=1\n[Players]\nkfm\n[Levels]\n1=a.def\n";
    BeuDiag_Clear(d);
    CHECK(Beu_Pack_Parse(p, min, strlen(min), "beatemup/x", d) && d->errors == 0);
    CHECK(p->rules.lives == 3 && p->rules.continues == 3 && p->rules.dropin == 1 && p->rules.maxenemies == 8 && p->rules.life_mul == 100);

    /* a pile of mistakes, each one with its line */
    const char *bad =
        "[Info]\n"                           /* 1 */
        "author = A\n"                       /* 2: no name */
        "beuversion = 9\n"                   /* 3: too new */
        "[Players]\n"                        /* 4 */
        "stage=x\n"                          /* 5: no name */
        "../evil\n"                          /* 6: unsafe */
        "kfm\n"                              /* 7 */
        "KFM\n"                              /* 8: repeated */
        "[Levels]\n"                         /* 9 */
        "1 = a.def\n"                        /* 10 */
        "3 = c.def\n"                        /* 11: 2 missing */
        "1 = again.def\n"                    /* 12: repeated */
        "x = what.def\n"                     /* 13: not a number */
        "100 = z.def\n"                      /* 14: range */
        "[Rules]\n"                          /* 15 */
        "lives = 0\n"                        /* 16: range */
        "continues = many\n"                 /* 17: not a number */
        "frendlyfire = 1\n"                  /* 18: typo */
        "[Plyers]\n";                        /* 19: typo of a group */
    BeuDiag_Clear(d);
    CHECK(!Beu_Pack_Parse(p, bad, strlen(bad), "beatemup/bad", d));
    CHECK(Has(d, BEU_ERROR, 1, "falta \"name\""));
    CHECK(Has(d, BEU_ERROR, 3, "exige a versao 9"));
    CHECK(Has(d, BEU_ERROR, 5, "sem nome"));
    CHECK(Has(d, BEU_ERROR, 6, "nao permitido"));
    CHECK(Has(d, BEU_WARNING, 8, "repetido") && p->player_count == 1);
    CHECK(Has(d, BEU_ERROR, 9, "falta a fase 2"));
    CHECK(Has(d, BEU_ERROR, 12, "fase 1 repetida"));
    CHECK(Has(d, BEU_WARNING, 13, "nem \"cinematic.nome\""));
    CHECK(Has(d, BEU_ERROR, 14, "fora do intervalo"));
    CHECK(Has(d, BEU_ERROR, 16, "lives") && Has(d, BEU_ERROR, 17, "inteiro"));
    CHECK(Has(d, BEU_WARNING, 18, "friendlyfire"));
    CHECK(Has(d, BEU_WARNING, 19, "[Players]"));
    char msg[400];
    int fmt_ok = 0;
    for (int i = 0; i < d->count; ++i) {
        BeuDiag_Format(&d->item[i], msg, sizeof msg);
        fmt_ok |= !strcmp(msg, "beatemup/bad/pack.def:1: error: falta \"name\" em [Info]");
    }
    CHECK(fmt_ok);

    /* missing groups */
    BeuDiag_Clear(d);
    CHECK(!Beu_Pack_Parse(p, "", 0, "beatemup/e", d));
    CHECK(Has(d, BEU_ERROR, 0, "[Info]") && Has(d, BEU_ERROR, 0, "[Players]") && Has(d, BEU_ERROR, 0, "[Levels]"));

    /* an old pack without beuversion: warning only */
    const char *old = "[Info]\nname=X\n[Players]\nkfm\n[Levels]\n1=a.def\n";
    BeuDiag_Clear(d);
    CHECK(Beu_Pack_Parse(p, old, strlen(old), "beatemup/o", d) && d->warnings == 1 && Has(d, BEU_WARNING, -1, "beuversion"));
    free(d); free(p);
}

static void TestPaths(void)
{
    CHECK(Beu_PathIsUnsafe("../x") && Beu_PathIsUnsafe("a/../b") && Beu_PathIsUnsafe("/etc/x") && Beu_PathIsUnsafe("C:/x") &&
          Beu_PathIsUnsafe("a\\b") && Beu_PathIsUnsafe(""));
    CHECK(!Beu_PathIsUnsafe("a/b.def") && !Beu_PathIsUnsafe("a..b/c") && !Beu_PathIsUnsafe("..."));

    Mem m = { {0}, {0}, 0 };
    MemAdd(&m, "beatemup/p/players/hero1/hero1.def", "");
    MemAdd(&m, "beatemup/p/players/solo.def", "");
    MemAdd(&m, "chars/kfm/kfm.def", "");
    MemAdd(&m, "chars/flat.def", "");
    MemAdd(&m, "stages/rua.def", "");
    MemAdd(&m, "beatemup/p/stages/loc.def", "");
    MemAdd(&m, "beatemup/p/levels/1/level.def", "");
    BeuFs fs = MemFs(&m);
    char out[200];
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "hero1", BEU_REF_PLAYER, out, sizeof out) && !strcmp(out, "beatemup/p/players/hero1/hero1.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "solo", BEU_REF_PLAYER, out, sizeof out) && !strcmp(out, "beatemup/p/players/solo.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "kfm", BEU_REF_PLAYER, out, sizeof out) && !strcmp(out, "chars/kfm/kfm.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "flat", BEU_REF_PLAYER, out, sizeof out) && !strcmp(out, "chars/flat.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "chars/kfm/kfm.def", BEU_REF_PLAYER, out, sizeof out) && !strcmp(out, "chars/kfm/kfm.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "rua.def", BEU_REF_STAGE, out, sizeof out) && !strcmp(out, "stages/rua.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "loc.def", BEU_REF_STAGE, out, sizeof out) && !strcmp(out, "beatemup/p/stages/loc.def"));
    CHECK(Beu_ResolveRef(&fs, "beatemup/p", "levels/1/level.def", BEU_REF_FILE, out, sizeof out));
    CHECK(!Beu_ResolveRef(&fs, "beatemup/p", "nobody", BEU_REF_PLAYER, out, sizeof out));
    CHECK(!Beu_ResolveRef(&fs, "beatemup/p", "../chars/kfm/kfm.def", BEU_REF_FILE, out, sizeof out));
}

static void TestValidateAndScan(void)
{
    Mem m = { {0}, {0}, 0 };
    MemAdd(&m, "beatemup/ok/pack.def", GOOD);
    MemAdd(&m, "beatemup/ok/players/hero1/hero1.def", "");
    MemAdd(&m, "beatemup/ok/stages/rua.def", "");
    MemAdd(&m, "chars/kfm/kfm.def", "");
    MemAdd(&m, "beatemup/ok/levels/1/level.def", "");
    MemAdd(&m, "beatemup/ok/levels/2/level.def", "");
    MemAdd(&m, "beatemup/ok/cinematics/intro.def", "");
    MemAdd(&m, "beatemup/ok/hud/hud.def", "");
    MemAdd(&m, "beatemup/zzz/pack.def", "[Info]\nname=Zeta\nbeuversion=1\n[Players]\nkfm\n[Levels]\n1=missing.def\n");
    MemAdd(&m, "beatemup/empty/readme.txt", "");          /* a folder without pack.def is not a pack */
    BeuFs fs = MemFs(&m);
    BeuDiag *d = calloc(1, sizeof *d); BeuPack *packs = calloc(BEU_MAX_PACKS, sizeof *packs);

    /* the good pack validates clean ("stage=stages/rua.def" is found under the pack's stages/) */
    BeuPack *one = calloc(1, sizeof *one);
    CHECK(Beu_Pack_Load(one, &fs, "beatemup/ok", d) && d->errors == 0);
    CHECK(Beu_Pack_Validate(one, &fs, d) && d->errors == 0);
    /* removing a referenced file names it, with the manifest line */
    m.path[3] = "chars/other/other.def";                  /* kfm is gone */
    CHECK(!Beu_Pack_Validate(one, &fs, d));
    CHECK(Has(d, BEU_ERROR, 10, "heroi \"kfm\" nao encontrado"));
    m.path[3] = "chars/kfm/kfm.def";

    BeuDiag_Clear(d);
    int n = Beu_Pack_Scan(packs, &fs, d);
    CHECK(n == 2 && !strcmp(packs[0].name, "Meu Pacote") && !strcmp(packs[1].name, "Zeta"));   /* sorted by folder */
    for (int i = 0; i < n; ++i) Beu_Pack_Validate(&packs[i], &fs, d);
    CHECK(d->errors == 1 && Has(d, BEU_ERROR, 7, "fase \"missing.def\" nao encontrado"));
    char msg[400]; int found = 0;
    for (int i = 0; i < d->count; ++i) if (d->item[i].severity == BEU_ERROR) { BeuDiag_Format(&d->item[i], msg, sizeof msg); found = strstr(msg, "beatemup/zzz/pack.def:7: error:") != NULL; }
    CHECK(found);

    /* unreadable manifest */
    BeuDiag_Clear(d);
    CHECK(!Beu_Pack_Load(one, &fs, "beatemup/none", d) && Has(d, BEU_ERROR, 0, "nao foi possivel ler"));

    /* diagnostics keep counting past their capacity */
    BeuDiag_Clear(d);
    for (int i = 0; i < BEU_DIAG_MAX + 10; ++i) BeuDiag_Add(d, BEU_ERROR, "f", i, "x%d", i);
    CHECK(d->count == BEU_DIAG_MAX && d->dropped == 10 && d->errors == BEU_DIAG_MAX + 10);
    free(d); free(packs); free(one);
}

static void TestStdio(void)
{
    char root[] = "/tmp/beu-test-XXXXXX";
    if (!mkdtemp(root)) { printf("skip stdio test\n"); return; }
    char cmd[400], path[400];
    snprintf(cmd, sizeof cmd, "mkdir -p %s/beatemup/real/players/hero %s/chars/kfm %s/beatemup/real/levels/1", root, root, root);
    CHECK(system(cmd) == 0);
    const char *files[][2] = {
        { "beatemup/real/pack.def", "[Info]\nname=Real\nbeuversion=1\n[Players]\nhero\nkfm\n[Levels]\n1=levels/1/level.def\n" },
        { "beatemup/real/players/hero/hero.def", "x" }, { "chars/kfm/kfm.def", "x" }, { "beatemup/real/levels/1/level.def", "x" } };
    for (int i = 0; i < 4; ++i) {
        snprintf(path, sizeof path, "%s/%s", root, files[i][0]);
        FILE *f = fopen(path, "wb"); CHECK(f != NULL);
        if (f) { fputs(files[i][1], f); fclose(f); }
    }
    BeuFs fs = Beu_StdioFs(root);
    BeuDiag *d = calloc(1, sizeof *d); BeuPack *packs = calloc(BEU_MAX_PACKS, sizeof *packs);
    int n = Beu_Pack_Scan(packs, &fs, d);
    CHECK(n == 1 && !strcmp(packs[0].name, "Real") && Beu_Pack_Validate(&packs[0], &fs, d) && d->errors == 0);
    free(d); free(packs);
    snprintf(cmd, sizeof cmd, "rm -rf %s", root);
    CHECK(system(cmd) == 0);
}

int main(void)
{
    CHECK(!Beu_IsActive());
    Beu_SetActive(5); CHECK(Beu_IsActive() == 1);
    Beu_SetActive(0); CHECK(!Beu_IsActive());
    TestIni();
    TestParse();
    TestPaths();
    TestValidateAndScan();
    TestStdio();
    if (g_fail) { printf("beu: %d failure(s)\n", g_fail); return 1; }
    printf("beu: ok\n");
    return 0;
}
