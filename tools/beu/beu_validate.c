/*
 * beu_validate: checks beat 'em up packs without starting the game.
 *
 *   beu_validate <game folder> [pack folder name]
 *
 * Reads <game folder>/beatemup/<pack>/pack.def (every pack when no name is given), prints each problem as
 * "file:line: error: text" and exits with 1 if any pack has errors. Same code as the game (src/beu).
 */
#include "beu_level.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Report(const BeuDiag *d)
{
    char line[BEU_DIAG_FILE + BEU_DIAG_TEXT + 32];
    int i;
    for (i = 0; i < d->count; ++i) {
        BeuDiag_Format(&d->item[i], line, sizeof line);
        puts(line);
    }
    if (d->dropped) printf("... e mais %d mensagens\n", d->dropped);
    return d->errors;
}

/* Reads and checks every level.def of a pack. Returns the number of errors found. */
static int CheckLevels(const BeuPack *pack, const BeuFs *fs, int *warnings)
{
    BeuDiag *d = (BeuDiag *)calloc(1, sizeof *d);
    BeuLevel *lv = (BeuLevel *)calloc(1, sizeof *lv);
    int i, errors = 0;
    if (!d || !lv) { free(d); free(lv); return 1; }
    for (i = 0; i < pack->level_count; ++i) {
        char path[320];
        if (!Beu_ResolveRef(fs, pack->dir, pack->levels[i].path, BEU_REF_FILE, path, sizeof path)) continue;   /* the pack check already said so */
        BeuDiag_Clear(d);
        if (Beu_Level_Load(lv, fs, path, d)) Beu_Level_Validate(lv, fs, pack->dir, d);
        errors += Report(d);
        printf("fase %d (%s): %d secao(oes), %d onda(s), %d evento(s), %d prop(s), %d item(ns)\n", pack->levels[i].number, path,
               lv->section_count, lv->wave_count, lv->event_count, lv->prop_count, lv->item_count);
        *warnings += d->warnings;
    }
    free(d);
    free(lv);
    return errors;
}

int main(int argc, char **argv)
{
    BeuFs fs;
    BeuDiag *diag;
    BeuPack *packs;
    int n, i, errors = 0, level_warnings = 0;

    if (argc < 2 || argc > 3) {
        fprintf(stderr, "uso: %s <pasta do jogo> [nome da pasta do pacote]\n", argv[0]);
        return 2;
    }
    fs = Beu_StdioFs(argv[1]);
    diag = (BeuDiag *)calloc(1, sizeof *diag);
    packs = (BeuPack *)calloc(BEU_MAX_PACKS, sizeof *packs);
    if (!diag || !packs) return 2;
    if (argc == 3) {
        char dir[BEU_PATH];
        snprintf(dir, sizeof dir, "beatemup/%s", argv[2]);
        if (Beu_Pack_Load(&packs[0], &fs, dir, diag)) Beu_Pack_Validate(&packs[0], &fs, diag);
        n = 1;
    } else {
        n = Beu_Pack_Scan(packs, &fs, diag);
        for (i = 0; i < n; ++i) Beu_Pack_Validate(&packs[i], &fs, diag);
        if (n == 0) printf("nenhum pacote em %s/beatemup\n", argv[1]);
    }
    errors = Report(diag);
    for (i = 0; i < n; ++i) errors += CheckLevels(&packs[i], &fs, &level_warnings);
    for (i = 0; i < n; ++i)
        printf("pacote \"%s\": %d heroi(s), %d fase(s), %d cinematica(s)\n", packs[i].name, packs[i].player_count, packs[i].level_count, packs[i].cinematic_count);
    printf("%d erro(s), %d aviso(s)\n", errors, diag->warnings + level_warnings);
    free(packs);
    free(diag);
    return errors ? 1 : 0;
}
