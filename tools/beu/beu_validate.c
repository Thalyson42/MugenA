/*
 * beu_validate: checks beat 'em up packs without starting the game.
 *
 *   beu_validate <game folder> [pack folder name]
 *
 * Reads <game folder>/beatemup/<pack>/pack.def (every pack when no name is given), prints each problem as
 * "file:line: error: text" and exits with 1 if any pack has errors. Same code as the game (src/beu).
 */
#include "beu_pack.h"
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

int main(int argc, char **argv)
{
    BeuFs fs;
    BeuDiag *diag;
    BeuPack *packs;
    int n, i, errors = 0;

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
    for (i = 0; i < n; ++i)
        printf("pacote \"%s\": %d heroi(s), %d fase(s), %d cinematica(s)\n", packs[i].name, packs[i].player_count, packs[i].level_count, packs[i].cinematic_count);
    printf("%d erro(s), %d aviso(s)\n", diag->errors, diag->warnings);
    free(packs);
    free(diag);
    return errors ? 1 : 0;
}
