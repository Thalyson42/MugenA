#include "beu_pack.h"
#include "beu_ini.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void Copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
}

static int EndsWithDef(const char *s)
{
    size_t n = strlen(s);
    return n >= 4 && Beu_Stricmp(s + n - 4, ".def") == 0;
}

int Beu_PathIsUnsafe(const char *ref)
{
    const char *p = ref;
    if (!*ref || ref[0] == '/' || ref[0] == '\\' || (ref[0] && ref[1] == ':')) return 1;
    if (strchr(ref, '\\')) return 1;
    while (*p) {
        const char *e = strchr(p, '/');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n == 2 && p[0] == '.' && p[1] == '.') return 1;
        if (!e) break;
        p = e + 1;
    }
    return 0;
}

int Beu_ResolveRef(const BeuFs *fs, const char *pack_dir, const char *ref, int kind, char *out, size_t n)
{
    char c[6][320];
    int count = 0, i;

    if (Beu_PathIsUnsafe(ref)) return 0;
    if (kind == BEU_REF_PLAYER && !EndsWithDef(ref)) {
        snprintf(c[count++], sizeof c[0], "%s/players/%s/%s.def", pack_dir, ref, ref);
        snprintf(c[count++], sizeof c[0], "%s/players/%s.def", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s/%s.def", ref, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s.def", ref);
    } else if (kind == BEU_REF_ENEMY && !EndsWithDef(ref)) {
        snprintf(c[count++], sizeof c[0], "%s/enemies/%s/%s.def", pack_dir, ref, ref);
        snprintf(c[count++], sizeof c[0], "%s/enemies/%s.def", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s/%s.def", ref, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s.def", ref);
    } else if (kind == BEU_REF_PROP && !EndsWithDef(ref)) {
        snprintf(c[count++], sizeof c[0], "%s/props/%s/%s.def", pack_dir, ref, ref);
        snprintf(c[count++], sizeof c[0], "%s/props/%s.def", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s/%s.def", ref, ref);
        snprintf(c[count++], sizeof c[0], "chars/%s.def", ref);
    } else if (kind == BEU_REF_ITEM) {
        size_t l = strlen(ref);
        if (l > 5 && !Beu_Stricmp(ref + l - 5, ".item")) {
            snprintf(c[count++], sizeof c[0], "%s/%s", pack_dir, ref);
        } else {
            snprintf(c[count++], sizeof c[0], "%s/items/%s.item", pack_dir, ref);
            snprintf(c[count++], sizeof c[0], "%s/items/%s/%s.item", pack_dir, ref, ref);
        }
    } else if (kind == BEU_REF_STAGE) {
        snprintf(c[count++], sizeof c[0], "%s/%s", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "%s/stages/%s", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "stages/%s", ref);
        snprintf(c[count++], sizeof c[0], "%s", ref);
    } else {
        snprintf(c[count++], sizeof c[0], "%s/%s", pack_dir, ref);
        snprintf(c[count++], sizeof c[0], "%s", ref);
    }
    for (i = 0; i < count; ++i) {
        if (fs->exists(fs->user, c[i])) {
            if (out) Copy(out, n, c[i]);
            return 1;
        }
    }
    return 0;
}

/* ---- reading helpers ---- */

static void ReadString(BeuIni *ini, int g, const char *key, char *dst, size_t n, int *line)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    if (!e) return;
    Copy(dst, n, e->value);
    if (line) *line = e->line;
}

static void ReadInt(BeuIni *ini, int g, const char *key, int *dst, int lo, int hi, BeuDiag *diag)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    int v;
    if (!e) return;
    if (!Beu_ParseInt(e->value, &v)) {
        BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "%s: esperava um numero inteiro, achei \"%s\"", key, e->value);
        return;
    }
    if (v < lo || v > hi) {
        BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "%s: %d fora do intervalo %d a %d", key, v, lo, hi);
        return;
    }
    *dst = v;
}

static void WarnUnused(BeuIni *ini, int g, const char *const *known, BeuDiag *diag)
{
    const BeuGroup *gr = &ini->g[g];
    int i;
    for (i = 0; i < gr->count; ++i) {
        const BeuEntry *e = &gr->e[i];
        const char *hint;
        if (e->used) continue;
        hint = Beu_Suggest(e->key, known);
        if (hint) BeuDiag_Add(diag, BEU_WARNING, ini->file, e->line, "chave desconhecida \"%s\" em [%s] (quis dizer \"%s\"?)", e->key, gr->name, hint);
        else BeuDiag_Add(diag, BEU_WARNING, ini->file, e->line, "chave desconhecida \"%s\" em [%s]", e->key, gr->name);
    }
}

static int HasPrefixI(const char *s, const char *prefix)
{
    for (; *prefix; ++s, ++prefix)
        if (*s == '\0' || (*s | 0x20) != (*prefix | 0x20)) return 0;
    return 1;
}

static int CmpLevel(const void *a, const void *b)
{
    return ((const BeuPackLevel *)a)->number - ((const BeuPackLevel *)b)->number;
}

static void ReadPlayers(BeuPack *pack, BeuIni *ini, int g, BeuDiag *diag)
{
    const BeuGroup *gr = &ini->g[g];
    int i, j;
    for (i = 0; i < gr->count; ++i) {
        const BeuEntry *e = &gr->e[i];
        char buf[BEU_PATH * 2];
        char *part[8];
        int n;
        BeuPackPlayer *pl;
        Copy(buf, sizeof buf, e->raw);
        n = Beu_SplitList(buf, part, 8);
        if (!part[0][0] || strchr(part[0], '=')) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "linha de heroi sem nome: \"%s\"", e->raw);
            continue;
        }
        if (strlen(part[0]) >= BEU_PATH) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "nome de heroi longo demais (limite %d)", BEU_PATH - 1);
            continue;
        }
        if (Beu_PathIsUnsafe(part[0])) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "caminho nao permitido: \"%s\" (use caminhos relativos, sem \"..\")", part[0]);
            continue;
        }
        for (j = 0; j < pack->player_count; ++j) {
            if (Beu_Stricmp(pack->players[j].ref, part[0]) == 0) {
                BeuDiag_Add(diag, BEU_WARNING, ini->file, e->line, "heroi \"%s\" repetido (primeira vez na linha %d)", part[0], pack->players[j].line);
                break;
            }
        }
        if (j < pack->player_count) continue;
        if (pack->player_count >= BEU_MAX_PLAYERS) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "herois demais (limite %d)", BEU_MAX_PLAYERS);
            break;
        }
        pl = &pack->players[pack->player_count++];
        memset(pl, 0, sizeof *pl);
        Copy(pl->ref, sizeof pl->ref, part[0]);
        pl->line = e->line;
        for (j = 1; j < n; ++j) {
            char *eq = strchr(part[j], '=');
            char name[16];
            size_t kl = eq ? (size_t)(eq - part[j]) : 0;
            while (kl && (part[j][kl - 1] == ' ' || part[j][kl - 1] == '\t')) --kl;
            snprintf(name, sizeof name, "%.*s", (int)(kl < sizeof name - 1 ? kl : sizeof name - 1), part[j]);
            if (eq && Beu_Stricmp(name, "stage") == 0) {
                const char *v = eq + 1;
                while (*v == ' ' || *v == '\t') ++v;
                if (Beu_PathIsUnsafe(v)) BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "stage: caminho nao permitido: \"%s\"", v);
                else Copy(pl->stage, sizeof pl->stage, v);
            } else if (part[j][0]) {
                BeuDiag_Add(diag, BEU_WARNING, ini->file, e->line, "opcao desconhecida \"%s\" na linha do heroi \"%s\"", part[j], pl->ref);
            }
        }
    }
}

static void ReadLevels(BeuPack *pack, BeuIni *ini, int g, BeuDiag *diag)
{
    const BeuGroup *gr = &ini->g[g];
    int i, j, max = 0;
    for (i = 0; i < gr->count; ++i) {
        BeuEntry *e = &ini->g[g].e[i];
        int num;
        if (!e->has_eq) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "esperava \"N = caminho\" ou \"cinematic.nome = caminho\", achei \"%s\"", e->raw);
            continue;
        }
        e->used = 1;
        if (!e->value[0]) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "\"%s\" sem caminho", e->key);
            continue;
        }
        if (Beu_PathIsUnsafe(e->value)) {
            BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "caminho nao permitido: \"%s\" (use caminhos relativos, sem \"..\")", e->value);
            continue;
        }
        if (Beu_ParseInt(e->key, &num)) {
            if (num < 1 || num > BEU_MAX_LEVELS) {
                BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "numero de fase %d fora do intervalo 1 a %d", num, BEU_MAX_LEVELS);
                continue;
            }
            for (j = 0; j < pack->level_count; ++j) {
                if (pack->levels[j].number == num) break;
            }
            if (j < pack->level_count) {
                BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "fase %d repetida (primeira vez na linha %d)", num, pack->levels[j].line);
                continue;
            }
            pack->levels[pack->level_count].number = num;
            Copy(pack->levels[pack->level_count].path, BEU_PATH, e->value);
            pack->levels[pack->level_count].line = e->line;
            pack->level_count++;
            if (num > max) max = num;
        } else if (HasPrefixI(e->key, "cinematic.") && e->key[10]) {
            BeuPackCinematic *c;
            if (pack->cinematic_count >= BEU_MAX_CINEMATICS) {
                BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "cinematicas demais (limite %d)", BEU_MAX_CINEMATICS);
                continue;
            }
            c = &pack->cinematics[pack->cinematic_count++];
            Copy(c->name, sizeof c->name, e->key + 10);
            Copy(c->path, sizeof c->path, e->value);
            c->line = e->line;
        } else {
            BeuDiag_Add(diag, BEU_WARNING, ini->file, e->line, "chave \"%s\" em [Levels] nao e um numero nem \"cinematic.nome\"", e->key);
        }
    }
    qsort(pack->levels, (size_t)pack->level_count, sizeof pack->levels[0], CmpLevel);
    for (i = 1; i <= max; ++i) {
        int found = 0;
        for (j = 0; j < pack->level_count; ++j) found |= pack->levels[j].number == i;
        if (!found) BeuDiag_Add(diag, BEU_ERROR, ini->file, ini->g[g].line, "falta a fase %d (as fases devem ser consecutivas a partir de 1)", i);
    }
}

int Beu_Pack_Parse(BeuPack *pack, const char *text, size_t len, const char *dir, BeuDiag *diag)
{
    static const char *const known_groups[] = { "Info", "Players", "Levels", "Rules", "Hud", NULL };
    static const char *const info_keys[] = { "name", "author", "version", "mugenversion", "beuversion", NULL };
    static const char *const rules_keys[] = { "lives", "continues", "friendlyfire", "dropin", "maxenemies", "life.mul", NULL };
    static const char *const hud_keys[] = { "def", NULL };
    BeuIni ini;
    int g, i, errors_before = diag ? diag->errors : 0;
    char file[BEU_PATH];

    memset(pack, 0, sizeof *pack);
    Copy(pack->dir, sizeof pack->dir, dir);
    snprintf(pack->file, sizeof pack->file, "%s/pack.def", dir);
    Copy(file, sizeof file, pack->file);
    pack->beuversion = 1;
    pack->rules.lives = 3;
    pack->rules.continues = 3;
    pack->rules.dropin = 1;
    pack->rules.maxenemies = 8;
    pack->rules.life_mul = 100;

    BeuIni_Parse(&ini, text, len, file, diag);

    g = BeuIni_FindGroup(&ini, "Info", -1);
    if (g < 0) {
        BeuDiag_Add(diag, BEU_ERROR, file, 0, "falta o grupo [Info]");
    } else {
        const BeuEntry *v = BeuIni_Get(&ini, g, "beuversion");
        ReadString(&ini, g, "name", pack->name, sizeof pack->name, NULL);
        ReadString(&ini, g, "author", pack->author, sizeof pack->author, NULL);
        ReadString(&ini, g, "version", pack->version, sizeof pack->version, NULL);
        ReadString(&ini, g, "mugenversion", pack->mugenversion, sizeof pack->mugenversion, NULL);
        if (v) {
            int n;
            if (!Beu_ParseInt(v->value, &n) || n < 1) {
                BeuDiag_Add(diag, BEU_ERROR, file, v->line, "beuversion: esperava um inteiro a partir de 1, achei \"%s\"", v->value);
            } else if (n > BEU_FORMAT_VERSION) {
                BeuDiag_Add(diag, BEU_ERROR, file, v->line, "este pacote exige a versao %d do formato; este app entende ate a %d. Atualize o app", n, BEU_FORMAT_VERSION);
            } else {
                pack->beuversion = n;
            }
        } else {
            BeuDiag_Add(diag, BEU_WARNING, file, ini.g[g].line, "falta \"beuversion\" em [Info]; assumindo %d", pack->beuversion);
        }
        if (!pack->name[0]) BeuDiag_Add(diag, BEU_ERROR, file, ini.g[g].line, "falta \"name\" em [Info]");
        WarnUnused(&ini, g, info_keys, diag);
    }

    g = BeuIni_FindGroup(&ini, "Players", -1);
    if (g < 0) BeuDiag_Add(diag, BEU_ERROR, file, 0, "falta o grupo [Players]");
    else ReadPlayers(pack, &ini, g, diag);
    if (g >= 0 && pack->player_count == 0) BeuDiag_Add(diag, BEU_ERROR, file, ini.g[g].line, "[Players] precisa de ao menos um heroi");

    g = BeuIni_FindGroup(&ini, "Levels", -1);
    if (g < 0) BeuDiag_Add(diag, BEU_ERROR, file, 0, "falta o grupo [Levels]");
    else ReadLevels(pack, &ini, g, diag);
    if (g >= 0 && pack->level_count == 0) BeuDiag_Add(diag, BEU_ERROR, file, ini.g[g].line, "[Levels] precisa de ao menos uma fase (\"1 = levels/1/level.def\")");

    g = BeuIni_FindGroup(&ini, "Rules", -1);
    if (g >= 0) {
        BeuPackRules *r = &pack->rules;
        ReadInt(&ini, g, "lives", &r->lives, 1, 99, diag);
        ReadInt(&ini, g, "continues", &r->continues, 0, 99, diag);
        ReadInt(&ini, g, "friendlyfire", &r->friendlyfire, 0, 1, diag);
        ReadInt(&ini, g, "dropin", &r->dropin, 0, 1, diag);
        ReadInt(&ini, g, "maxenemies", &r->maxenemies, 1, 32, diag);
        ReadInt(&ini, g, "life.mul", &r->life_mul, 10, 1000, diag);
        WarnUnused(&ini, g, rules_keys, diag);
    }

    g = BeuIni_FindGroup(&ini, "Hud", -1);
    if (g >= 0) {
        ReadString(&ini, g, "def", pack->hud, sizeof pack->hud, &pack->hud_line);
        if (pack->hud[0] && Beu_PathIsUnsafe(pack->hud)) {
            BeuDiag_Add(diag, BEU_ERROR, file, pack->hud_line, "caminho nao permitido: \"%s\"", pack->hud);
            pack->hud[0] = '\0';
        }
        WarnUnused(&ini, g, hud_keys, diag);
    }

    for (i = 0; i < ini.count; ++i) {
        int k, known = 0;
        for (k = 0; known_groups[k]; ++k) known |= Beu_Stricmp(ini.g[i].name, known_groups[k]) == 0;
        if (!known) {
            const char *hint = Beu_Suggest(ini.g[i].name, known_groups);
            if (hint) BeuDiag_Add(diag, BEU_WARNING, file, ini.g[i].line, "grupo desconhecido [%s] (quis dizer [%s]?)", ini.g[i].name, hint);
            else BeuDiag_Add(diag, BEU_WARNING, file, ini.g[i].line, "grupo desconhecido [%s]", ini.g[i].name);
        }
    }
    BeuIni_Free(&ini);
    return diag ? diag->errors == errors_before : 1;
}

int Beu_Pack_Load(BeuPack *pack, const BeuFs *fs, const char *dir, BeuDiag *diag)
{
    char path[BEU_PATH + 16];
    char *data = NULL;
    size_t len = 0;
    int ok;
    snprintf(path, sizeof path, "%s/pack.def", dir);
    if (!fs->read(fs->user, path, &data, &len)) {
        memset(pack, 0, sizeof *pack);
        Copy(pack->dir, sizeof pack->dir, dir);
        Copy(pack->file, sizeof pack->file, path);
        BeuDiag_Add(diag, BEU_ERROR, path, 0, "nao foi possivel ler o arquivo");
        return 0;
    }
    ok = Beu_Pack_Parse(pack, data, len, dir, diag);
    free(data);
    return ok;
}

static void CheckRef(const BeuFs *fs, const BeuPack *p, const char *what, const char *ref, int line, int kind, int *ok, BeuDiag *diag)
{
    char found[BEU_PATH + 64];
    if (Beu_ResolveRef(fs, p->dir, ref, kind, found, sizeof found)) return;
    *ok = 0;
    if (kind == BEU_REF_PLAYER && !EndsWithDef(ref))
        BeuDiag_Add(diag, BEU_ERROR, p->file, line, "%s \"%s\" nao encontrado (procurei em %s/players/%s/%s.def e chars/%s/%s.def)", what, ref, p->dir, ref, ref, ref, ref);
    else
        BeuDiag_Add(diag, BEU_ERROR, p->file, line, "%s \"%s\" nao encontrado (procurei em %s/%s e na pasta do jogo)", what, ref, p->dir, ref);
}

int Beu_Pack_Validate(const BeuPack *pack, const BeuFs *fs, BeuDiag *diag)
{
    int ok = 1, i;
    for (i = 0; i < pack->player_count; ++i) {
        const BeuPackPlayer *pl = &pack->players[i];
        CheckRef(fs, pack, "heroi", pl->ref, pl->line, BEU_REF_PLAYER, &ok, diag);
        if (pl->stage[0] && Beu_Stricmp(pl->stage, "default") != 0) CheckRef(fs, pack, "stage", pl->stage, pl->line, BEU_REF_STAGE, &ok, diag);
    }
    for (i = 0; i < pack->level_count; ++i) CheckRef(fs, pack, "fase", pack->levels[i].path, pack->levels[i].line, BEU_REF_FILE, &ok, diag);
    for (i = 0; i < pack->cinematic_count; ++i) CheckRef(fs, pack, "cinematica", pack->cinematics[i].path, pack->cinematics[i].line, BEU_REF_FILE, &ok, diag);
    if (pack->hud[0]) CheckRef(fs, pack, "hud", pack->hud, pack->hud_line, BEU_REF_FILE, &ok, diag);
    return ok;
}

typedef struct ScanNames {
    char name[BEU_MAX_PACKS + 1][BEU_NAME];
    int count;
} ScanNames;

static void ScanCb(void *user, const char *name)
{
    ScanNames *s = (ScanNames *)user;
    if (s->count <= BEU_MAX_PACKS && strlen(name) < BEU_NAME) Copy(s->name[s->count++], BEU_NAME, name);
}

static int CmpName(const void *a, const void *b)
{
    return Beu_Stricmp((const char *)a, (const char *)b);
}

int Beu_Pack_Scan(BeuPack *out, const BeuFs *fs, BeuDiag *diag)
{
    ScanNames *names = (ScanNames *)calloc(1, sizeof *names);
    int i, n = 0;
    if (!names) return 0;
    if (fs->list_dirs(fs->user, "beatemup", ScanCb, names)) {
        qsort(names->name, (size_t)names->count, sizeof names->name[0], CmpName);
        for (i = 0; i < names->count && n < BEU_MAX_PACKS; ++i) {
            char dir[BEU_PATH], def[BEU_PATH + 16];
            snprintf(dir, sizeof dir, "beatemup/%s", names->name[i]);
            snprintf(def, sizeof def, "%s/pack.def", dir);
            if (!fs->exists(fs->user, def)) continue;
            Beu_Pack_Load(&out[n], fs, dir, diag);
            if (!out[n].name[0]) Copy(out[n].name, sizeof out[n].name, names->name[i]);
            ++n;
        }
    }
    free(names);
    return n;
}
