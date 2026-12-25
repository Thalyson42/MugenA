/* Host tests of src/content_diag.c: manifests, aggregate hash, wire format and the naming of the differing file. */
#include "content_diag.h"
#include <stdio.h>
#include <string.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static void Fighter(CdManifest *m, uint32_t cmd, int has_cns, uint32_t spr)
{
    Cd_Clear(m);
    Cd_Add(m, "def", "chars/kfm/kfm.def", 11, 1, 1);
    Cd_Add(m, "cmd", "chars/kfm/kfm.cmd", cmd, 1, 1);
    Cd_Add(m, "cns", "chars/kfm/kfm.cns", has_cns ? 33 : 0, has_cns, 1);
    Cd_Add(m, "sprite", "chars/kfm/kfm.sff", spr, 1, 1);
    Cd_Add(m, "pal3", "chars/kfm/kfm3.act", 0, 0, 0);   /* optional and absent on both sides */
}

int main(void)
{
    CdManifest a, b, c, u;
    char text[CD_TEXT];
    uint8_t wire[CD_MAX_ENTRIES * CD_WIRE_ENTRY + 8];

    Fighter(&a, 22, 1, 44); Fighter(&b, 22, 1, 44);
    CHECK(Cd_Aggregate(&a) == Cd_Aggregate(&b));
    CHECK(Cd_Describe(&a, &b, text, sizeof text) == 0);

    Fighter(&b, 23, 1, 44);
    CHECK(Cd_Aggregate(&a) != Cd_Aggregate(&b));
    CHECK(Cd_Describe(&a, &b, text, sizeof text) == 1);
    CHECK(strstr(text, "kfm.cmd") && strstr(text, "conteudo diferente"));

    Fighter(&b, 22, 0, 44);                    /* required cns missing on the other side */
    CHECK(Cd_Aggregate(&a) != Cd_Aggregate(&b));
    CHECK(b.missing == 1);
    CHECK(Cd_Describe(&a, &b, text, sizeof text) >= 1);
    CHECK(strstr(text, "kfm.cns") && strstr(text, "ausente no outro"));
    CHECK(Cd_Describe(&b, &a, text, sizeof text) >= 1);
    CHECK(strstr(text, "kfm.cns") && strstr(text, "ausente neste"));

    Fighter(&b, 23, 1, 45);                    /* two differences: first is named, the count is reported */
    CHECK(Cd_Describe(&a, &b, text, sizeof text) == 2);
    CHECK(strstr(text, "(+1)"));

    /* A file that exists on only one device. */
    Fighter(&b, 22, 1, 44);
    Cd_Add(&b, "st5", "chars/kfm/extra.st", 9, 1, 0);
    CHECK(Cd_Aggregate(&a) != Cd_Aggregate(&b));
    CHECK(Cd_Describe(&a, &b, text, sizeof text) == 1);
    CHECK(strstr(text, "so existe no outro") != NULL);       /* only ids travel: no name for it */
    CHECK(Cd_Describe(&b, &a, text, sizeof text) == 1);
    CHECK(strstr(text, "extra.st") && strstr(text, "so existe neste"));

    /* Wire round trip keeps the aggregate and the diagnosis. */
    Fighter(&b, 23, 1, 44);
    int n = Cd_Pack(&b, wire, (int)sizeof wire);
    CHECK(n > 0 && n <= (int)sizeof wire);
    memset(&u, 0, sizeof u);
    CHECK(Cd_Unpack(&u, wire, n) != 0);
    CHECK(u.count == b.count);
    CHECK(Cd_Aggregate(&u) == Cd_Aggregate(&b));
    CHECK(Cd_Describe(&a, &u, text, sizeof text) == 1);
    CHECK(strstr(text, "cmd") != NULL);
    CHECK(Cd_Unpack(&u, wire, n - 3) == 0 || u.count < b.count);   /* truncated packet never over-reads */
    CHECK(Cd_Unpack(&u, wire, 0) == 0 || u.count == 0);

    /* More files than fit: the extra ones fold into the last entry, so a change in any of them is still seen. */
    Cd_Clear(&a); Cd_Clear(&c);
    for (int i = 0; i < CD_MAX_ENTRIES + 30; i++) {
        char lb[CD_LABEL], fl[CD_FILE];
        snprintf(lb, sizeof lb, "model.img%d", i);
        snprintf(fl, sizeof fl, "stages/m/tex%d.png", i);
        Cd_Add(&a, lb, fl, 1000u + (uint32_t)i, 1, 0);
        Cd_Add(&c, lb, fl, 1000u + (uint32_t)i + (i == CD_MAX_ENTRIES + 20 ? 1u : 0u), 1, 0);
    }
    CHECK(a.count == CD_MAX_ENTRIES && a.overflow > 0);
    CHECK(Cd_Aggregate(&a) != Cd_Aggregate(&c));
    CHECK(Cd_Aggregate(&a) == Cd_Aggregate(&a));

    CHECK(strlen(Cd_EntityName(CD_ENTITY_CHAR)) > 0 && strlen(Cd_EntityName(CD_ENTITY_STAGE)) > 0);

    if (g_fail) { printf("content_diag: %d failure(s)\n", g_fail); return 1; }
    printf("content_diag: ok\n");
    return 0;
}
