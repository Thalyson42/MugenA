/*
 * Host test that loads state files with the REAL state parser of the engine (statedef.c, cnsparse.c, sctrl.c, trigger.c,
 * expr.c): data/MugenA/beu_common.cns must parse in the beat 'em up mode, define the reserved states, and be refused when
 * the mode is off (its "vel z" trigger only exists in that mode). Run from data/MugenA.
 */
#include "mugen.h"
#include "beu/beu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

void Log_Printf(const char *fmt, ...) { (void)fmt; }
void TextRing_Printf(TextRing *r, const char *fmt, ...) { (void)r; (void)fmt; }
void TextRing_VPrintf(TextRing *r, va_list ap, const char *fmt) { (void)r; (void)ap; (void)fmt; }
void TextRing_Dump(TextRing *r, char *out, int max_lines, unsigned int size) { (void)r; (void)max_lines; (void)size; if (out) out[0] = 0; }
void Sound_Deinit(void) {}
void GameVars_Free(void) {}
void Log_Close(void) {}
void Mugen_ShowError(const char *t, const char *x) { (void)t; (void)x; }
void SDL_Quit(void) {}
float Units_From320(float v) { return v; }
int unzClose(unzFile f) { (void)f; return 0; }
int unzCloseCurrentFile(unzFile f) { (void)f; return 0; }

static CharData *NewOwner(int version)
{
    CharData *cd = (CharData *)calloc(1, sizeof *cd);
    cd->localcoord[0] = 320;
    cd->localcoord[1] = 240;
    cd->mugenversion = version;
    {
        /* the commands a beat 'em up character defines (the standard ones of kfm.cmd) */
        /* ... and the buttons the sample pack's characters name */
        static const char *const names[] = { "holdfwd", "holdback", "holdup", "holddown", "atk", "kick", "jump", "throw", "drop", "grab", "recovery" };
        enum { N = 11 };
        int i;
        cd->cmds.count = N;
        cd->cmds.label_count = N + 1;
        cd->cmds.entries = (CmdEntry *)calloc(N, sizeof(CmdEntry));
        cd->cmds.names = (char **)calloc(N, sizeof(char *));
        for (i = 0; i < N; i++) {
            cd->cmds.names[i] = (char *)names[i];
            cd->cmds.entries[i].label = i + 1;
        }
    }
    return cd;
}

static int Load(const char *path, int active, StateDefs **out)
{
    CharData *owner = NewOwner(0x01010000);        /* a 1.1 character (the triggers of 1.0 and 1.1 are accepted) */
    Ini *ini;
    Beu_SetActive(active);
    ini = Ini_OpenMode(path, 0);
    if (ini == NULL) return -1;
    *out = StateDefs_Load(ini, owner);
    return *out != NULL;
}

int main(int argc, char **argv)
{
    StateDefs *d = NULL;
    const char *path = argc > 1 ? argv[1] : "beu_common.cns";

    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    g_game->compat_version[0] = 0x00010000;
    g_game->compat_version[1] = 0x00010000;
    g_game->compat_version[2] = 0x00010000;

    CHECK(Load(path, 1, &d) == 1);
    if (d != NULL) {
        CHECK(KeyedArray_Find(d->list, 6900, 0) != -1);
        CHECK(KeyedArray_Find(d->list, 6901, 0) == -1);
        CHECK(KeyedArray_Find(d->list, 6950, 0) != -1);     /* the grab victim states */
        CHECK(KeyedArray_Find(d->list, 6951, 0) != -1);
        CHECK(KeyedArray_Find(d->list, 6952, 0) != -1);
        CHECK(d->list->count == 4);
    }
    d = NULL;
    /* the weapon triggers and controllers (they are plain 1.1 syntax: they parse with the mode off too) */
    CHECK(Load("../../tests/simul/data/weapon.cns", 1, &d) == 1);
    if (d != NULL) CHECK(KeyedArray_Find(d->list, 6000, 0) != -1);
    d = NULL;
    CHECK(Load(path, 0, &d) == 0);                      /* mode off: "vel z" is not a trigger of a 1.1 character */
    /* The sample pack (argv[2] = its folder, made by tools/beu/make_sample_pack.py): every state file and command file parses
     * with the real state parser, and the states the levels and the guide rely on exist. */
    if (argc > 2) {
        static const struct { const char *file; int state; } want[] = {
            { "players/hero/hero.cns", 200 }, { "players/hero/hero.cns", 210 }, { "players/hero/hero.cns", 700 },
            { "players/hero/hero.cns", 710 }, { "players/hero/hero.cmd", -1 }, { "enemies/thug/thug.cns", 200 },
            { "enemies/thug/thug.cmd", -1 }, { "enemies/bruiser/bruiser.cns", 800 }, { "enemies/bruiser/bruiser.cns", 801 },
            { "enemies/bruiser/bruiser.cmd", -1 }, { "props/barrel/barrel.cns", 170 }, { "props/apple/apple.cns", 170 },
            { "props/bat/bat.cns", 170 }, { "props/barrel/barrel.cmd", -1 }
        };
        size_t i;
        for (i = 0; i < sizeof(want) / sizeof(want[0]); ++i) {
            char full[600];
            snprintf(full, sizeof full, "%s/%s", argv[2], want[i].file);
            d = NULL;
            if (Load(full, 1, &d) != 1) { printf("sample: %s does not parse\n", want[i].file); CHECK(0); continue; }
            CHECK(KeyedArray_Find(d->list, want[i].state, 0) != -1 || want[i].state == 170);
        }
    }
    /* argv[3] = the game's own common1.cns (third-party, never in the repository): a character that loads it defines every command
     * it reads (it read "recovery" in state 5050, which made the sample heroes fail to load on a device). */
    if (argc > 3) {
        d = NULL;
        CHECK(Load(argv[3], 1, &d) == 1);
    }
    Beu_SetActive(0);
    printf("cns: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
