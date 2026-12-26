/* Host tests of src/beu/beu_depth.c: belt parsing, clamping per x, screen offset, perspective, hit ranges and draw order. */
#include "beu_depth.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)
#define NEAR(a, b) (fabs((a) - (b)) < 1e-9)

static int Has(const BeuDiag *d, int sev, int line, const char *needle)
{
    for (int i = 0; i < d->count; ++i)
        if (d->item[i].severity == sev && (line < 0 || d->item[i].line == line) && strstr(d->item[i].text, needle)) return 1;
    return 0;
}

static const char *STREET =
    "[Info]\nname = Rua\n"
        "[BeatEmUp]\n"
    "zmin = -60\nzmax = 40\nzscale = 0.5\nscale.far = 0.8\nscale.near = 1.1\nbodydepth = 10\n"
    "[Walk 1]\nx0 = 0\nx1 = 400\nzmin = -60\nzmax = 40\n"
    "[Walk narrow]\nx0 = 300\nx1 = 700\nzmin = -20\nzmax = 20\n"
    "[Walk 3]\nx0 = 650\nx1 = 2000\nzmin = -60\nzmax = 40\n";

static void TestDefaultsAndPlain(void)
{
    BeuDepthCfg c; BeuDiag *d = calloc(1, sizeof *d);
    /* a plain 2D stage: no group, one plane */
    const char *plain = "[Info]\nname = Training\n[StageInfo]\nzoffset = 660\n";
    CHECK(BeuDepth_Parse(&c, plain, strlen(plain), "stage.def", 1.0, d) && d->errors == 0);
    CHECK(!c.declared && c.zmin == 0 && c.zmax == 0 && c.zscale == 1.0);
    CHECK(BeuDepth_ClampZ(&c, 123, 50.0) == 0.0 && BeuDepth_ClampZ(&c, 0, -50.0) == 0.0);   /* belt of zero width */
    CHECK(BeuDepth_Scale(&c, 0.0) == 1.0 && BeuDepth_ScreenY(&c, 0.0) == 0.0);
    free(d);
}

static void TestBelt(void)
{
    BeuDepthCfg c; BeuDiag *d = calloc(1, sizeof *d);
    CHECK(BeuDepth_Parse(&c, STREET, strlen(STREET), "street.def", 2.0, d));      /* stage units are 2x game units here */
    CHECK(d->errors == 0 && d->warnings == 0);
    CHECK(c.declared && NEAR(c.zmin, -120) && NEAR(c.zmax, 80) && NEAR(c.zscale, 0.5) && NEAR(c.body_depth, 20));
    CHECK(NEAR(c.scale_far, 0.8) && NEAR(c.scale_near, 1.1));
    CHECK(c.walk_count == 3);

    /* the belt at several x: the last matching region wins */
    double lo, hi;
    BeuDepth_RangeAt(&c, 100 * 2, &lo, &hi);   CHECK(NEAR(lo, -120) && NEAR(hi, 80));
    BeuDepth_RangeAt(&c, 500 * 2, &lo, &hi);   CHECK(NEAR(lo, -40) && NEAR(hi, 40));    /* narrow passage */
    BeuDepth_RangeAt(&c, 350 * 2, &lo, &hi);   CHECK(NEAR(lo, -40) && NEAR(hi, 40));    /* overlap of 1 and narrow: narrow */
    BeuDepth_RangeAt(&c, 680 * 2, &lo, &hi);   CHECK(NEAR(lo, -120) && NEAR(hi, 80));    /* 3 after narrow */
    BeuDepth_RangeAt(&c, 5000 * 2, &lo, &hi);  CHECK(NEAR(lo, -120) && NEAR(hi, 80));    /* outside every region: the stage belt */
    CHECK(NEAR(BeuDepth_ClampZ(&c, 1000, 70), 40) && NEAR(BeuDepth_ClampZ(&c, 1000, -90), -40) && NEAR(BeuDepth_ClampZ(&c, 1000, 5), 5));
    CHECK(NEAR(BeuDepth_ClampZ(&c, 100, 70), 70));

    CHECK(NEAR(BeuDepth_ScreenY(&c, 80), 40) && NEAR(BeuDepth_ScreenY(&c, -120), -60));
    CHECK(NEAR(BeuDepth_Scale(&c, -120), 0.8) && NEAR(BeuDepth_Scale(&c, 80), 1.1) && NEAR(BeuDepth_Scale(&c, -20), 0.95));
    CHECK(NEAR(BeuDepth_Scale(&c, -999), 0.8) && NEAR(BeuDepth_Scale(&c, 999), 1.1));     /* clamped */
    free(d);
}

static void TestErrors(void)
{
    BeuDepthCfg c; BeuDiag *d = calloc(1, sizeof *d);
    const char *bad =
        "[BeatEmUp]\n"                   /* 1 */
        "zmin = 50\n"                    /* 2 */
        "zmax = 10\n"                    /* 3 */
        "zscale = lots\n"                /* 4 */
        "scale.far = 0\n"                /* 5 */
        "zmx = 3\n"                      /* 6 */
        "[Walk]\n"                       /* 7 */
        "x0 = 100\nx1 = 50\nzmin = 0\nzmax = 1\n"   /* 8-11 */
        "[Walk b]\nx0 = 0\n"             /* 12-13 */
        "[Walk c]\nx0 = 0\nx1 = 10\nzmin = 0\nzmax = 5\n"
        "[Walk d]\nx0 = 5\nx1 = 20\nzmin = 50\nzmax = 60\n";
    CHECK(!BeuDepth_Parse(&c, bad, strlen(bad), "bad.def", 1.0, d));
    CHECK(Has(d, BEU_ERROR, 2, "maior que zmax"));
    CHECK(Has(d, BEU_ERROR, 4, "esperava um numero"));
    CHECK(Has(d, BEU_ERROR, 5, "fora do intervalo"));
    CHECK(Has(d, BEU_WARNING, 6, "zmax"));
    CHECK(Has(d, BEU_ERROR, 7, "x0 deve ser <= x1"));
    CHECK(Has(d, BEU_ERROR, 12, "falta \"x1\"") && Has(d, BEU_ERROR, 12, "falta \"zmin\""));
    CHECK(c.walk_count == 2);
    CHECK(Has(d, BEU_WARNING, 0, "sem faixa de z em comum"));
    free(d);
}

static void TestHitsAndOrder(void)
{
    /* attack at z = 10 with 6 in front and 2 behind reaches z in [8, 16] */
    CHECK(BeuDepth_InAttackRange(10, 6, 2, 8) && BeuDepth_InAttackRange(10, 6, 2, 16) && BeuDepth_InAttackRange(10, 6, 2, 10));
    CHECK(!BeuDepth_InAttackRange(10, 6, 2, 7.9) && !BeuDepth_InAttackRange(10, 6, 2, 16.1));
    CHECK(BeuDepth_BodiesOverlap(0, 20, 10, 10) && !BeuDepth_BodiesOverlap(0, 21, 10, 10) && BeuDepth_BodiesOverlap(5, 5, 0, 0));

    double z[6] = { 10, -5, 10, 30, -5, 0 };
    int order[6];
    BeuDepth_Order(z, 6, order);
    CHECK(order[0] == 1 && order[1] == 4 && order[2] == 5 && order[3] == 0 && order[4] == 2 && order[5] == 3);   /* stable on ties */
    BeuDepth_Order(z, 0, order);
}

int main(void)
{
    TestDefaultsAndPlain();
    TestBelt();
    TestErrors();
    TestHitsAndOrder();
    if (g_fail) { printf("depth: %d failure(s)\n", g_fail); return 1; }
    printf("depth: ok\n");
    return 0;
}
