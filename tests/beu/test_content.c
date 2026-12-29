/* Host tests of the pack manifest (src/beu/beu_content.c): which files count, stable order, names the file that differs. */
#include "beu_content.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void Put(const char *root, const char *rel, const char *text)
{
    char path[512], *slash;
    FILE *f;
    size_t i;
    snprintf(path, sizeof path, "%s/%s", root, rel);
    for (i = strlen(root) + 1; path[i]; ++i)
        if (path[i] == '/') { path[i] = 0; mkdir(path, 0755); path[i] = '/'; }
    (void)slash;
    f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

int main(void)
{
    char a[] = "/tmp/beu-content-a-XXXXXX", b[] = "/tmp/beu-content-b-XXXXXX", c[] = "/tmp/beu-content-c-XXXXXX";
    CdManifest ma, mb, mc;
    uint32_t ha, hb, hc, h2;
    char text[256];

    CHECK(mkdtemp(a) && mkdtemp(b) && mkdtemp(c));
    Put(a, "pack.def", "[Pack]\nname = Demo\n");
    Put(a, "levels/1/level.def", "[Level]\nstage = s.def\n");
    Put(a, "enemies/thug/thug.def", "[Info]\nname = Thug\n");
    Put(a, "enemies/thug/thug.cns", "[Statedef 0]\n");
    Put(a, "enemies/thug/thug.air", "[Begin Action 0]\n");
    Put(a, "Items/Apple.ITEM", "[Item]\nname = Apple\n");
    Put(a, "music/theme.ogg", "OggS....");
    Put(a, "enemies/thug/thug.sff", "ElecbyteSpr");
    Put(a, ".hidden/x.def", "ignored");

    ha = BeuContent_Pack(a, &ma);
    CHECK(ha != 0 && ma.count == 6 && ma.missing == 0 && ma.overflow == 0);   /* pack, level, def, cns, air, item */
    CHECK(BeuContent_Pack(a, NULL) == ha);

    /* the same files made in another order, in another folder: the same manifest */
    Put(b, "Items/Apple.ITEM", "[Item]\nname = Apple\n");
    Put(b, "enemies/thug/thug.air", "[Begin Action 0]\n");
    Put(b, "enemies/thug/thug.cns", "[Statedef 0]\n");
    Put(b, "enemies/thug/thug.def", "[Info]\nname = Thug\n");
    Put(b, "levels/1/level.def", "[Level]\nstage = s.def\n");
    Put(b, "pack.def", "[Pack]\nname = Demo\n");
    Put(b, "music/other.mp3", "different media does not matter");
    hb = BeuContent_Pack(b, &mb);
    CHECK(hb == ha && mb.count == ma.count);
    CHECK(Cd_Describe(&ma, &mb, text, sizeof text) == 0);

    /* a changed script: the aggregate changes and the message names the file */
    Put(b, "enemies/thug/thug.cns", "[Statedef 0]\nvel = 1\n");
    hb = BeuContent_Pack(b, &mb);
    CHECK(hb != ha);
    CHECK(Cd_Describe(&ma, &mb, text, sizeof text) == 1 && strstr(text, "thug.cns"));

    /* a missing file: named as absent on that device */
    Put(c, "pack.def", "[Pack]\nname = Demo\n");
    Put(c, "levels/1/level.def", "[Level]\nstage = s.def\n");
    Put(c, "enemies/thug/thug.def", "[Info]\nname = Thug\n");
    Put(c, "enemies/thug/thug.cns", "[Statedef 0]\n");
    Put(c, "Items/Apple.ITEM", "[Item]\nname = Apple\n");
    hc = BeuContent_Pack(c, &mc);
    CHECK(hc != ha && Cd_Describe(&ma, &mc, text, sizeof text) >= 1 && strstr(text, "thug.air"));

    /* no pack.def: unusable, and it says which */
    unlink("/tmp/x");
    {
        char d[] = "/tmp/beu-content-d-XXXXXX";
        CdManifest md;
        CHECK(mkdtemp(d));
        Put(d, "levels/1/level.def", "[Level]\n");
        h2 = BeuContent_Pack(d, &md);
        CHECK(h2 == 0 && md.missing == 1 && strstr(md.first_missing, "pack.def"));
        CHECK(BeuContent_Pack("/tmp/does-not-exist-beu", &md) == 0 && md.missing == 1);
        snprintf(text, sizeof text, "rm -rf %s", d);
        if (system(text)) {}
    }
    /* a pack bigger than the manifest: still one value, the extra files folded into the last entry */
    {
        char e[] = "/tmp/beu-content-e-XXXXXX";
        CdManifest me;
        uint32_t h3, h4;
        int i;
        CHECK(mkdtemp(e));
        Put(e, "pack.def", "[Pack]\n");
        for (i = 0; i < 60; ++i) { snprintf(text, sizeof text, "enemies/e%02d/e%02d.def", i, i); Put(e, text, "[Info]\n"); }
        h3 = BeuContent_Pack(e, &me);
        CHECK(h3 != 0 && me.count == CD_MAX_ENTRIES && me.overflow);
        Put(e, "enemies/e59/e59.def", "[Info]\nname = changed\n");
        h4 = BeuContent_Pack(e, NULL);
        CHECK(h4 != h3);                                    /* a change in a folded file still changes the aggregate */
        snprintf(text, sizeof text, "rm -rf %s", e);
        if (system(text)) {}
    }
    snprintf(text, sizeof text, "rm -rf %s %s %s", a, b, c);
    if (system(text)) {}
    printf("content: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
