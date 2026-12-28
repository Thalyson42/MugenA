#include "beu_enemy.h"
#include "beu_ini.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void BeuEnemy_Default(BeuEnemyDef *e)
{
    memset(e, 0, sizeof *e);
    e->type = BEU_TYPE_ENEMY;
    e->aggression = 50;
    e->range_x = 30;
    e->range_z = 12;
    e->token = 1;
    e->lifebar = BEU_LIFEBAR_SMALL;
    e->spawn_anim = -1;
    e->attack_btn = 0;
    e->grab_btn = 1;
    e->grab_chance = 0;
}

/* "a".."c", "x".."z" (any case) -> 0..5, or -1 */
static int ButtonIndex(const char *s)
{
    static const char names[] = "abcxyz";
    const char *f;
    if (!s[0] || s[1]) return -1;
    f = strchr(names, s[0] | 0x20);
    return f && *f ? (int)(f - names) : -1;
}

static int ReadInt(BeuIni *ini, int g, const char *key, int lo, int hi, int *dst, const char *file, BeuDiag *diag)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    int v;
    if (!e) return 1;
    if (!Beu_ParseInt(e->value, &v) || v < lo || v > hi) {
        BeuDiag_Add(diag, BEU_ERROR, file, e->line, "%s: use um inteiro de %d a %d (achei \"%s\")", key, lo, hi, e->value);
        return 0;
    }
    *dst = v;
    return 1;
}

int BeuEnemy_Parse(BeuEnemyDef *e, const char *text, size_t len, const char *file, BeuDiag *diag)
{
    static const char *const known[] = { "type", "name", "score", "ai", "aggression", "attack.range", "token", "drop", "lifebar", "spawn.anim", "attack", "grab", NULL };
    static const char *const types[] = { "enemy", "boss", "player", "prop", NULL };
    static const char *const bars[] = { "small", "boss", "none", NULL };
    BeuIni ini;
    int g, i, before = diag->errors;
    const BeuEntry *en;

    BeuEnemy_Default(e);
    BeuIni_Parse(&ini, text, len, file, diag);
    g = BeuIni_FindGroup(&ini, "BeatEmUp", -1);
    if (g < 0) { BeuIni_Free(&ini); return diag->errors == before; }
    e->declared = 1;
    if ((en = BeuIni_Get(&ini, g, "type")) != NULL) {
        for (i = 0; types[i] && Beu_Stricmp(en->value, types[i]); ++i) {}
        if (types[i]) e->type = i;
        else BeuDiag_Add(diag, BEU_ERROR, file, en->line, "type: \"%s\" nao reconhecido (enemy, boss, player, prop)", en->value);
        if (e->type == BEU_TYPE_BOSS) e->lifebar = BEU_LIFEBAR_BOSS;
        if (e->type == BEU_TYPE_PROP) e->token = 0;
    }
    if ((en = BeuIni_Get(&ini, g, "name")) != NULL) snprintf(e->display, sizeof e->display, "%s", en->value);
    ReadInt(&ini, g, "score", 0, 1000000, &e->score, file, diag);
    ReadInt(&ini, g, "aggression", 0, 100, &e->aggression, file, diag);
    ReadInt(&ini, g, "token", 0, 1, &e->token, file, diag);
    ReadInt(&ini, g, "spawn.anim", 0, 99999, &e->spawn_anim, file, diag);
    if ((en = BeuIni_Get(&ini, g, "attack.range")) != NULL) {
        char buf[64];
        char *part[3];
        int n, x = 0, z = 0;
        snprintf(buf, sizeof buf, "%s", en->value);
        n = Beu_SplitList(buf, part, 3);
        if (n != 2 || !Beu_ParseInt(part[0], &x) || !Beu_ParseInt(part[1], &z) || x < 1 || x > 400 || z < 0 || z > 200)
            BeuDiag_Add(diag, BEU_ERROR, file, en->line, "attack.range: use \"x, z\" (x de 1 a 400, z de 0 a 200), achei \"%s\"", en->value);
        else { e->range_x = x; e->range_z = z; }
    }
    if ((en = BeuIni_Get(&ini, g, "attack")) != NULL) {
        int b = ButtonIndex(en->value);
        if (b < 0) BeuDiag_Add(diag, BEU_ERROR, file, en->line, "attack: use um botao (a, b, c, x, y ou z), achei \"%s\"", en->value);
        else e->attack_btn = b;
    }
    if ((en = BeuIni_Get(&ini, g, "grab")) != NULL) {
        char buf[32];
        char *part[3];
        int n, b = -1, chance = 100;
        snprintf(buf, sizeof buf, "%s", en->value);
        n = Beu_SplitList(buf, part, 3);
        if (n >= 1 && n <= 2) b = ButtonIndex(part[0]);
        if (b < 0 || (n == 2 && (!Beu_ParseInt(part[1], &chance) || chance < 0 || chance > 100)))
            BeuDiag_Add(diag, BEU_ERROR, file, en->line, "grab: use \"botao, chance\" (botao a, b, c, x, y ou z; chance de 0 a 100), achei \"%s\"", en->value);
        else { e->grab_btn = b; e->grab_chance = chance; }
    }
    if ((en = BeuIni_Get(&ini, g, "drop")) != NULL) {
        char buf[BEU_PATH];
        char *part[3];
        int n, chance = 100;
        snprintf(buf, sizeof buf, "%s", en->value);
        n = Beu_SplitList(buf, part, 3);
        if (n < 1 || n > 2 || !part[0][0] || strlen(part[0]) >= BEU_NAME || (n == 2 && (!Beu_ParseInt(part[1], &chance) || chance < 0 || chance > 100)))
            BeuDiag_Add(diag, BEU_ERROR, file, en->line, "drop: use \"item, chance\" com chance de 0 a 100 (achei \"%s\")", en->value);
        else { snprintf(e->drop_item, sizeof e->drop_item, "%s", part[0]); e->drop_chance = chance; }
    }
    if ((en = BeuIni_Get(&ini, g, "lifebar")) != NULL) {
        for (i = 0; bars[i] && Beu_Stricmp(en->value, bars[i]); ++i) {}
        if (bars[i]) e->lifebar = i;
        else BeuDiag_Add(diag, BEU_ERROR, file, en->line, "lifebar: \"%s\" nao reconhecido (small, boss, none)", en->value);
    }
    BeuIni_Get(&ini, g, "ai");          /* profile name: the built-in brain is the only one so far; accepted, not an error */
    for (i = 0; i < ini.g[g].count; ++i) {
        const BeuEntry *k = &ini.g[g].e[i];
        const char *hint;
        if (k->used) continue;
        hint = Beu_Suggest(k->key, known);
        if (hint) BeuDiag_Add(diag, BEU_WARNING, file, k->line, "chave desconhecida \"%s\" em [BeatEmUp] (quis dizer \"%s\"?)", k->key, hint);
        else BeuDiag_Add(diag, BEU_WARNING, file, k->line, "chave desconhecida \"%s\" em [BeatEmUp]", k->key);
    }
    BeuIni_Free(&ini);
    return diag->errors == before;
}

int BeuEnemy_Load(BeuEnemyDef *e, const BeuFs *fs, const char *path, BeuDiag *diag)
{
    char *data = NULL;
    size_t len = 0;
    int ok;
    BeuEnemy_Default(e);
    if (!fs->read(fs->user, path, &data, &len)) {
        BeuDiag_Add(diag, BEU_ERROR, path, 0, "nao foi possivel ler o arquivo");
        return 0;
    }
    ok = BeuEnemy_Parse(e, data, len, path, diag);
    free(data);
    return ok;
}
