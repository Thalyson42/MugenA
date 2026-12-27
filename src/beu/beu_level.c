#include "beu_level.h"
#include "beu_enemy.h"
#include "beu_item.h"
#include "beu_ini.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void Copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
}

/* "Section 3" -> "3" when the group is named `word`; NULL otherwise. */
static const char *GroupRest(const char *name, const char *word)
{
    size_t n = strlen(word);
    if (strlen(name) < n) return NULL;
    {
        char head[16];
        if (n >= sizeof head) return NULL;
        memcpy(head, name, n);
        head[n] = 0;
        if (Beu_Stricmp(head, word) != 0) return NULL;
    }
    name += n;
    if (*name && *name != ' ' && *name != '\t') return NULL;
    while (*name == ' ' || *name == '\t') ++name;
    return name;
}

typedef struct Ctx {
    BeuLevel *lv;
    BeuIni *ini;
    BeuDiag *diag;
} Ctx;

static void Warn(Ctx *c, int g, const char *label, const char *const *known)
{
    const BeuGroup *gr = &c->ini->g[g];
    int i;
    for (i = 0; i < gr->count; ++i) {
        const BeuEntry *e = &gr->e[i];
        const char *hint;
        if (e->used) continue;
        hint = Beu_Suggest(e->key, known);
        if (hint) BeuDiag_Add(c->diag, BEU_WARNING, c->lv->file, e->line, "chave desconhecida \"%s\" em [%s] (quis dizer \"%s\"?)", e->key, label, hint);
        else BeuDiag_Add(c->diag, BEU_WARNING, c->lv->file, e->line, "chave desconhecida \"%s\" em [%s]", e->key, label);
    }
}

#define ERR(c, line, ...) BeuDiag_Add((c)->diag, BEU_ERROR, (c)->lv->file, (line), __VA_ARGS__)
#define WRN(c, line, ...) BeuDiag_Add((c)->diag, BEU_WARNING, (c)->lv->file, (line), __VA_ARGS__)

/* Splits at most `max` pieces on commas; the last piece keeps the rest (commas included). Trims each. */
static int SplitN(char *s, char **out, int max)
{
    int n = 0;
    while (n < max) {
        char *p;
        while (*s == ' ' || *s == '\t') ++s;
        out[n++] = s;
        if (n == max) break;
        p = strchr(s, ',');
        if (!p) break;
        *p = 0;
        s = p + 1;
    }
    for (max = 0; max < n; ++max) {
        char *e = out[max] + strlen(out[max]);
        while (e > out[max] && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
    }
    return n;
}

/* "a, b, c" of numbers. Returns how many were read, or -1 after reporting an error. */
static int Nums(Ctx *c, const BeuEntry *e, const char *key, double *out, int min, int max)
{
    char buf[BEU_PATH];
    char *part[8];
    int n, i;
    Copy(buf, sizeof buf, e->value);
    n = Beu_SplitList(buf, part, max > 8 ? 8 : max);
    if (n < min) {
        ERR(c, e->line, "%s: esperava %d numeros separados por virgula, achei \"%s\"", key, min, e->value);
        return -1;
    }
    for (i = 0; i < n; ++i) {
        if (!Beu_ParseFloat(part[i], &out[i])) {
            ERR(c, e->line, "%s: \"%s\" nao e um numero", key, part[i]);
            return -1;
        }
    }
    return n;
}

static int Flag(Ctx *c, BeuIni *ini, int g, const char *key, int def)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    int v;
    if (!e) return def;
    if (!Beu_ParseInt(e->value, &v) || (v != 0 && v != 1)) {
        ERR(c, e->line, "%s: use 0 ou 1, achei \"%s\"", key, e->value);
        return def;
    }
    return v;
}

static int Path(Ctx *c, const BeuEntry *e, const char *key, char *dst, size_t n, int *line)
{
    if (!e->value[0]) { ERR(c, e->line, "%s: caminho vazio", key); return 0; }
    if (Beu_PathIsUnsafe(e->value)) { ERR(c, e->line, "%s: caminho nao permitido \"%s\" (use caminhos relativos, sem \"..\")", key, e->value); return 0; }
    if (strlen(e->value) >= n) { ERR(c, e->line, "%s: caminho longo demais", key); return 0; }
    Copy(dst, n, e->value);
    if (line) *line = e->line;
    return 1;
}

static int ParseFrom(Ctx *c, int line, const char *text, BeuLvlFrom *f)
{
    memset(f, 0, sizeof *f);
    if (!Beu_Stricmp(text, "right")) f->kind = BEU_FROM_RIGHT;
    else if (!Beu_Stricmp(text, "left")) f->kind = BEU_FROM_LEFT;
    else if (!Beu_Stricmp(text, "top")) f->kind = BEU_FROM_TOP;
    else if (!strncmp(text, "door:", 5) || !strncmp(text, "DOOR:", 5) || !strncmp(text, "Door:", 5)) {
        f->kind = BEU_FROM_DOOR;
        if (!text[5] || strlen(text + 5) >= BEU_LVL_ID) { ERR(c, line, "from: door precisa de um nome curto (door:<id>)"); return 0; }
        Copy(f->door, sizeof f->door, text + 5);
    } else if (!strncmp(text, "pos:", 4) || !strncmp(text, "POS:", 4) || !strncmp(text, "Pos:", 4)) {
        char buf[BEU_PATH];
        char *part[4];
        int n, ok = 1;
        double v[3] = {0, 0, 0};
        f->kind = BEU_FROM_POS;
        Copy(buf, sizeof buf, text + 4);
        n = Beu_SplitList(buf, part, 4);
        if (n < 2 || n > 3) ok = 0;
        else {
            int i;
            for (i = 0; i < n; ++i) if (!Beu_ParseFloat(part[i], &v[i])) ok = 0;
        }
        if (!ok) { ERR(c, line, "from: use pos:x,y ou pos:x,y,z (achei \"%s\")", text); return 0; }
        f->x = v[0]; f->y = v[1]; f->z = v[2];
    } else {
        ERR(c, line, "from: \"%s\" nao reconhecido (right, left, top, door:<id>, pos:x,y,z)", text);
        return 0;
    }
    return 1;
}

static int CompileEntry(Ctx *c, const BeuEntry *e, BeuExpr *x)
{
    return BeuExpr_Compile(x, e->value, c->lv->file, e->line, c->diag);
}

static int ParseDrop(Ctx *c, const BeuEntry *e, char *item, size_t n, int *chance)
{
    char buf[BEU_PATH];
    char *part[3];
    int k, v = 100;
    Copy(buf, sizeof buf, e->value);
    k = Beu_SplitList(buf, part, 3);
    if (k < 1 || k > 2 || !part[0][0] || strlen(part[0]) >= n) { ERR(c, e->line, "drop: use \"item, chance\" (achei \"%s\")", e->value); return 0; }
    if (k == 2 && (!Beu_ParseInt(part[1], &v) || v < 0 || v > 100)) { ERR(c, e->line, "drop: chance deve ir de 0 a 100 (achei \"%s\")", part[1]); return 0; }
    Copy(item, n, part[0]);
    *chance = v;
    return 1;
}

static void ParseLevelGroup(Ctx *c, int g)
{
    static const char *const known[] = { "name", "stage", "bgm", "bgmvolume", "intro", "outro", "start.pos", "scrollback", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    const BeuEntry *e;
    int v;
    double d[3];

    if ((e = BeuIni_Get(ini, g, "name")) != NULL) Copy(lv->name, sizeof lv->name, e->value);
    if ((e = BeuIni_Get(ini, g, "stage")) == NULL) ERR(c, ini->g[g].line, "[Level] sem \"stage\" (o cenario da fase)");
    else Path(c, e, "stage", lv->stage, sizeof lv->stage, &lv->stage_line);
    if ((e = BeuIni_Get(ini, g, "bgm")) != NULL) Path(c, e, "bgm", lv->bgm, sizeof lv->bgm, &lv->bgm_line);
    lv->bgmvolume = 100;
    if ((e = BeuIni_Get(ini, g, "bgmvolume")) != NULL) {
        if (!Beu_ParseInt(e->value, &v) || v < 0 || v > 100) ERR(c, e->line, "bgmvolume: use um inteiro de 0 a 100 (achei \"%s\")", e->value);
        else lv->bgmvolume = v;
    }
    if ((e = BeuIni_Get(ini, g, "intro")) != NULL) Path(c, e, "intro", lv->intro, sizeof lv->intro, &lv->intro_line);
    if ((e = BeuIni_Get(ini, g, "outro")) != NULL) Path(c, e, "outro", lv->outro, sizeof lv->outro, &lv->outro_line);
    if ((e = BeuIni_Get(ini, g, "start.pos")) != NULL) {
        d[2] = 0;
        if (Nums(c, e, "start.pos", d, 2, 3) > 0) {
            lv->has_start = 1;
            lv->start_x = d[0]; lv->start_y = d[1]; lv->start_z = d[2];
        }
    }
    lv->scrollback = Flag(c, ini, g, "scrollback", 1);
    Warn(c, g, "Level", known);
}

static void ParseSection(Ctx *c, int g, const char *rest)
{
    static const char *const known[] = { "lock", "bound", "belt", "clear", "next", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    BeuLvlSection *s;
    const BeuEntry *e;
    int num, i;
    double d[2];

    if (!Beu_ParseInt(rest, &num) || num < 1 || num > 99) {
        ERR(c, ini->g[g].line, "[Section %s]: o numero da secao vai de 1 a 99", rest);
        return;
    }
    for (i = 0; i < lv->section_count; ++i) {
        if (lv->section[i].number == num) { ERR(c, ini->g[g].line, "[Section %d] repetida (a primeira esta na linha %d)", num, lv->section[i].line); return; }
    }
    if (lv->section_count >= BEU_LVL_SECTIONS) { ERR(c, ini->g[g].line, "secoes demais (maximo %d)", BEU_LVL_SECTIONS); return; }
    s = &lv->section[lv->section_count++];
    memset(s, 0, sizeof *s);
    s->number = num;
    s->line = ini->g[g].line;
    s->next = -1;                       /* -1: the next one in the file, resolved after parsing */
    s->lock = Flag(c, ini, g, "lock", 0);
    if ((e = BeuIni_Get(ini, g, "bound")) != NULL) {
        if (Nums(c, e, "bound", d, 2, 2) == 2) {
            if (d[0] >= d[1]) ERR(c, e->line, "bound: x0 (%g) deve ser menor que x1 (%g)", d[0], d[1]);
            else { s->has_bound = 1; s->bound_x0 = d[0]; s->bound_x1 = d[1]; }
        }
    }
    if ((e = BeuIni_Get(ini, g, "belt")) != NULL) {
        if (Nums(c, e, "belt", d, 2, 2) == 2) {
            if (d[0] > d[1]) ERR(c, e->line, "belt: zmin (%g) maior que zmax (%g)", d[0], d[1]);
            else { s->has_belt = 1; s->belt_zmin = d[0]; s->belt_zmax = d[1]; }
        }
    }
    if ((e = BeuIni_Get(ini, g, "clear")) != NULL) s->has_clear = CompileEntry(c, e, &s->clear);
    if ((e = BeuIni_Get(ini, g, "next")) != NULL) {
        int v;
        if (!Beu_ParseInt(e->value, &v) || v < 0 || v > 99) ERR(c, e->line, "next: numero de secao de 1 a 99, ou 0 para terminar a fase (achei \"%s\")", e->value);
        else { s->next = v; s->next_line = e->line; }
    }
    if (!s->lock && !s->has_clear && !s->has_bound)
        ERR(c, s->line, "[Section %d] sem trava precisa de \"bound\" (termina quando os herois chegam a x1) ou de \"clear\"", num);
    Warn(c, g, "Section", known);
}

static int ParseWaveName(const char *rest, int *section)
{
    char *dot = strchr(rest, '.');
    char head[8];
    size_t n;
    if (!dot || dot == rest || !dot[1]) return 0;
    n = (size_t)(dot - rest);
    if (n >= sizeof head) return 0;
    memcpy(head, rest, n);
    head[n] = 0;
    return Beu_ParseInt(head, section) && *section >= 1 && *section <= 99;
}

static void ParseWave(Ctx *c, int g, const char *rest)
{
    static const char *const known[] = { "section", "when", "spawn", "delay", "from", "drop", "event", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    BeuLvlWave *w;
    const BeuEntry *e;
    int sec = 0, idx, v;

    if (!ParseWaveName(rest, &sec) || strlen(rest) >= BEU_LVL_ID) {
        ERR(c, ini->g[g].line, "[Wave %s]: o nome deve ser <secao>.<n>, como [Wave 1.1]", rest);
        return;
    }
    if (lv->wave_count >= BEU_LVL_WAVES) { ERR(c, ini->g[g].line, "ondas demais (maximo %d)", BEU_LVL_WAVES); return; }
    {
        int i;
        for (i = 0; i < lv->wave_count; ++i)
            if (!Beu_Stricmp(lv->wave[i].name, rest)) { ERR(c, ini->g[g].line, "[Wave %s] repetida (a primeira esta na linha %d)", rest, lv->wave[i].line); return; }
    }
    w = &lv->wave[lv->wave_count++];
    memset(w, 0, sizeof *w);
    Copy(w->name, sizeof w->name, rest);
    w->section = sec;
    w->line = ini->g[g].line;
    w->from.kind = BEU_FROM_RIGHT;
    if ((e = BeuIni_Get(ini, g, "section")) != NULL) {
        if (!Beu_ParseInt(e->value, &v) || v != sec) ERR(c, e->line, "section: %s nao combina com o nome [Wave %s] (secao %d)", e->value, rest, sec);
    }
    if ((e = BeuIni_Get(ini, g, "when")) != NULL) w->has_when = CompileEntry(c, e, &w->when);
    idx = -1;
    while ((idx = BeuIni_Next(ini, g, "spawn", idx)) >= 0) {
        char buf[BEU_PATH];
        char *part[4];
        int k, cnt = 1, pt = 0;
        BeuLvlSpawn *sp;
        e = &ini->g[g].e[idx];
        ini->g[g].e[idx].used = 1;
        Copy(buf, sizeof buf, e->value);
        k = Beu_SplitList(buf, part, 4);
        if (k < 1 || k > 3 || !part[0][0] || strlen(part[0]) >= BEU_NAME) { ERR(c, e->line, "spawn: use \"inimigo, quantidade, ponto\" (achei \"%s\")", e->value); continue; }
        if (k >= 2 && (!Beu_ParseInt(part[1], &cnt) || cnt < 1 || cnt > 32)) { ERR(c, e->line, "spawn: quantidade de 1 a 32 (achei \"%s\")", part[1]); continue; }
        if (k >= 3 && (!Beu_ParseInt(part[2], &pt) || pt < 0 || pt > 15)) { ERR(c, e->line, "spawn: ponto de 0 a 15 (achei \"%s\")", part[2]); continue; }
        if (w->spawn_count >= BEU_LVL_SPAWNS) { ERR(c, e->line, "spawn: mais de %d linhas na mesma onda", BEU_LVL_SPAWNS); continue; }
        sp = &w->spawn[w->spawn_count++];
        Copy(sp->enemy, sizeof sp->enemy, part[0]);
        sp->count = cnt;
        sp->point = pt;
        sp->line = e->line;
    }
    if (w->spawn_count == 0 && !BeuIni_Get(ini, g, "event")) WRN(c, w->line, "[Wave %s] nao tem \"spawn\" nem \"event\": nao faz nada", rest);
    if ((e = BeuIni_Get(ini, g, "delay")) != NULL) {
        if (!Beu_ParseInt(e->value, &v) || v < 0 || v > 3600) ERR(c, e->line, "delay: quadros de 0 a 3600 (achei \"%s\")", e->value);
        else w->delay = v;
    }
    if ((e = BeuIni_Get(ini, g, "from")) != NULL) ParseFrom(c, e->line, e->value, &w->from);
    if ((e = BeuIni_Get(ini, g, "drop")) != NULL) ParseDrop(c, e, w->drop_item, sizeof w->drop_item, &w->drop_chance);
    if ((e = BeuIni_Get(ini, g, "event")) != NULL) {
        if (!e->value[0] || strlen(e->value) >= BEU_LVL_ID) ERR(c, e->line, "event: nome de evento invalido");
        else Copy(w->event, sizeof w->event, e->value);
    }
    Warn(c, g, "Wave", known);
}

static void ParseAction(Ctx *c, BeuLvlEvent *ev, const BeuEntry *e)
{
    static const char *const kinds[] = { "cinematic", "lock", "bound", "spawn", "setvar", "bgm", "message", "endlevel", "gameover",
        "giveitem", "shake", "palfx", NULL };
    char buf[BEU_PATH * 2];
    char *part[5];
    int n, v;
    BeuLvlAction *a;
    double d[4];

    {
        /* the number of pieces depends on the action: the last one keeps its commas (pos:x,y,z, min(a,b), free text) */
        char *kind[2];
        int max = 5;
        Copy(buf, sizeof buf, e->value);
        SplitN(buf, kind, 2);
        if (!Beu_Stricmp(kind[0], "spawn")) max = 4;
        else if (!Beu_Stricmp(kind[0], "setvar") || !Beu_Stricmp(kind[0], "message")) max = 3;
        Copy(buf, sizeof buf, e->value);
        n = SplitN(buf, part, max);
    }
    if (ev->action_count >= BEU_LVL_ACTIONS) { ERR(c, e->line, "do: mais de %d acoes no mesmo evento", BEU_LVL_ACTIONS); return; }
    a = &ev->action[ev->action_count];
    memset(a, 0, sizeof *a);
    a->line = e->line;
    memset(d, 0, sizeof d);

#define NEED(count, usage) do { if (n != (count)) { ERR(c, e->line, "do = %s: use \"%s\"", part[0], usage); return; } } while (0)
    if (!Beu_Stricmp(part[0], "cinematic")) {
        NEED(2, "cinematic, caminho.def");
        a->kind = BEU_ACT_CINEMATIC;
        if (Beu_PathIsUnsafe(part[1]) || strlen(part[1]) >= BEU_PATH) { ERR(c, e->line, "do = cinematic: caminho nao permitido \"%s\"", part[1]); return; }
        Copy(a->text, sizeof a->text, part[1]);
    } else if (!Beu_Stricmp(part[0], "lock")) {
        NEED(2, "lock, 0 ou 1");
        a->kind = BEU_ACT_LOCK;
        if (!Beu_ParseInt(part[1], &v) || (v != 0 && v != 1)) { ERR(c, e->line, "do = lock: use 0 ou 1 (achei \"%s\")", part[1]); return; }
        a->d[0] = v;
    } else if (!Beu_Stricmp(part[0], "bound")) {
        NEED(3, "bound, x0, x1");
        a->kind = BEU_ACT_BOUND;
        if (!Beu_ParseFloat(part[1], &d[0]) || !Beu_ParseFloat(part[2], &d[1]) || d[0] >= d[1]) { ERR(c, e->line, "do = bound: x0 e x1 numericos com x0 < x1"); return; }
        a->d[0] = d[0]; a->d[1] = d[1];
    } else if (!Beu_Stricmp(part[0], "spawn")) {
        a->kind = BEU_ACT_SPAWN;
        if (n < 3) { ERR(c, e->line, "do = spawn: use \"spawn, inimigo, quantidade[, from]\""); return; }
        if (!part[1][0] || strlen(part[1]) >= BEU_PATH) { ERR(c, e->line, "do = spawn: nome de inimigo invalido"); return; }
        Copy(a->text, sizeof a->text, part[1]);
        if (!Beu_ParseInt(part[2], &v) || v < 1 || v > 32) { ERR(c, e->line, "do = spawn: quantidade de 1 a 32 (achei \"%s\")", part[2]); return; }
        a->d[0] = v;
        a->from.kind = BEU_FROM_RIGHT;
        if (n >= 4 && !ParseFrom(c, e->line, part[3], &a->from)) return;
    } else if (!Beu_Stricmp(part[0], "setvar")) {
        a->kind = BEU_ACT_SETVAR;
        if (n < 3) { ERR(c, e->line, "do = setvar: use \"setvar, n, expressao\""); return; }
        if (!Beu_ParseInt(part[1], &v) || v < 0 || v >= BEU_LEVEL_VARS) { ERR(c, e->line, "do = setvar: n vai de 0 a 15 (achei \"%s\")", part[1]); return; }
        a->d[0] = v;
        if (!BeuExpr_Compile(&a->expr, part[2], c->lv->file, e->line, c->diag)) return;
    } else if (!Beu_Stricmp(part[0], "bgm")) {
        a->kind = BEU_ACT_BGM;
        if (n < 2 || n > 3) { ERR(c, e->line, "do = bgm: use \"bgm, caminho[, volume]\""); return; }
        if (Beu_PathIsUnsafe(part[1]) || strlen(part[1]) >= BEU_PATH) { ERR(c, e->line, "do = bgm: caminho nao permitido \"%s\"", part[1]); return; }
        Copy(a->text, sizeof a->text, part[1]);
        a->d[0] = 100;
        if (n == 3 && (!Beu_ParseInt(part[2], &v) || v < 0 || v > 100)) { ERR(c, e->line, "do = bgm: volume de 0 a 100"); return; }
        if (n == 3) a->d[0] = v;
    } else if (!Beu_Stricmp(part[0], "message")) {
        a->kind = BEU_ACT_MESSAGE;
        if (n < 3) { ERR(c, e->line, "do = message: use \"message, quadros, texto\""); return; }
        if (!Beu_ParseInt(part[1], &v) || v < 1 || v > 3600) { ERR(c, e->line, "do = message: quadros de 1 a 3600 (achei \"%s\")", part[1]); return; }
        a->d[0] = v;
        Copy(a->text, sizeof a->text, part[2]);
        if (!a->text[0]) { ERR(c, e->line, "do = message: texto vazio"); return; }
    } else if (!Beu_Stricmp(part[0], "endlevel")) {
        NEED(1, "endlevel");
        a->kind = BEU_ACT_ENDLEVEL;
    } else if (!Beu_Stricmp(part[0], "gameover")) {
        NEED(1, "gameover");
        a->kind = BEU_ACT_GAMEOVER;
    } else if (!Beu_Stricmp(part[0], "giveitem")) {
        NEED(2, "giveitem, item");
        a->kind = BEU_ACT_GIVEITEM;
        if (!part[1][0] || strlen(part[1]) >= BEU_NAME) { ERR(c, e->line, "do = giveitem: nome de item invalido"); return; }
        Copy(a->text, sizeof a->text, part[1]);
    } else if (!Beu_Stricmp(part[0], "shake")) {
        NEED(3, "shake, amplitude, quadros");
        a->kind = BEU_ACT_SHAKE;
        if (!Beu_ParseFloat(part[1], &d[0]) || !Beu_ParseInt(part[2], &v) || d[0] < 0 || d[0] > 100 || v < 1 || v > 600) { ERR(c, e->line, "do = shake: amplitude 0 a 100, quadros 1 a 600"); return; }
        a->d[0] = d[0]; a->d[1] = v;
    } else if (!Beu_Stricmp(part[0], "palfx")) {
        a->kind = BEU_ACT_PALFX;
        if (n != 5) { ERR(c, e->line, "do = palfx: use \"palfx, quadros, r, g, b\""); return; }
        if (!Beu_ParseInt(part[1], &v) || v < 1 || v > 600) { ERR(c, e->line, "do = palfx: quadros de 1 a 600"); return; }
        a->d[0] = v;
        {
            int i, rv;
            for (i = 0; i < 3; ++i) {
                if (!Beu_ParseInt(part[2 + i], &rv) || rv < -255 || rv > 255) { ERR(c, e->line, "do = palfx: r, g, b vao de -255 a 255"); return; }
                a->d[1 + i] = rv;
            }
        }
    } else {
        const char *hint = Beu_Suggest(part[0], kinds);
        if (hint) ERR(c, e->line, "do: acao desconhecida \"%s\" (quis dizer \"%s\"?)", part[0], hint);
        else ERR(c, e->line, "do: acao desconhecida \"%s\" (acoes: cinematic, lock, bound, spawn, setvar, bgm, message, endlevel, gameover, giveitem, shake, palfx)", part[0]);
        return;
    }
#undef NEED
    ++ev->action_count;
}

static void ParseEvent(Ctx *c, int g, const char *rest)
{
    static const char *const known[] = { "when", "do", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    BeuLvlEvent *ev;
    const BeuEntry *e;
    int idx, i;

    if (!rest[0] || strlen(rest) >= BEU_LVL_ID) { ERR(c, ini->g[g].line, "[Event]: precisa de um nome curto, como [Event boss_die]"); return; }
    for (i = 0; i < lv->event_count; ++i)
        if (!Beu_Stricmp(lv->event[i].name, rest)) { ERR(c, ini->g[g].line, "[Event %s] repetido (o primeiro esta na linha %d)", rest, lv->event[i].line); return; }
    if (lv->event_count >= BEU_LVL_EVENTS) { ERR(c, ini->g[g].line, "eventos demais (maximo %d)", BEU_LVL_EVENTS); return; }
    ev = &lv->event[lv->event_count++];
    memset(ev, 0, sizeof *ev);
    Copy(ev->name, sizeof ev->name, rest);
    ev->line = ini->g[g].line;
    if ((e = BeuIni_Get(ini, g, "when")) != NULL) ev->has_when = CompileEntry(c, e, &ev->when);
    idx = -1;
    while ((idx = BeuIni_Next(ini, g, "do", idx)) >= 0) {
        ini->g[g].e[idx].used = 1;
        ParseAction(c, ev, &ini->g[g].e[idx]);
    }
    if (ev->action_count == 0) WRN(c, ev->line, "[Event %s] sem \"do\": nao faz nada", rest);
    Warn(c, g, "Event", known);
}

static void ParseProp(Ctx *c, int g)
{
    static const char *const known[] = { "def", "pos", "drop", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    BeuLvlProp *p;
    const BeuEntry *e;
    double d[3];

    if (lv->prop_count >= BEU_LVL_PROPS) { ERR(c, ini->g[g].line, "props demais (maximo %d)", BEU_LVL_PROPS); return; }
    p = &lv->prop[lv->prop_count];
    memset(p, 0, sizeof *p);
    p->line = ini->g[g].line;
    if ((e = BeuIni_Get(ini, g, "def")) == NULL) { ERR(c, p->line, "[Prop] sem \"def\""); return; }
    if (!Path(c, e, "def", p->def, sizeof p->def, NULL)) return;
    if ((e = BeuIni_Get(ini, g, "pos")) == NULL) { ERR(c, p->line, "[Prop] sem \"pos\" (x, y, z)"); return; }
    d[2] = 0;
    if (Nums(c, e, "pos", d, 2, 3) < 0) return;
    p->x = d[0]; p->y = d[1]; p->z = d[2];
    if ((e = BeuIni_Get(ini, g, "drop")) != NULL) ParseDrop(c, e, p->drop_item, sizeof p->drop_item, &p->drop_chance);
    ++lv->prop_count;
    Warn(c, g, "Prop", known);
}

static void ParseItem(Ctx *c, int g)
{
    static const char *const known[] = { "item", "pos", NULL };
    BeuLevel *lv = c->lv;
    BeuIni *ini = c->ini;
    BeuLvlItem *it;
    const BeuEntry *e;
    double d[3];

    if (lv->item_count >= BEU_LVL_ITEMS) { ERR(c, ini->g[g].line, "itens demais (maximo %d)", BEU_LVL_ITEMS); return; }
    it = &lv->item[lv->item_count];
    memset(it, 0, sizeof *it);
    it->line = ini->g[g].line;
    if ((e = BeuIni_Get(ini, g, "item")) == NULL) { ERR(c, it->line, "[Item] sem \"item\""); return; }
    if (!e->value[0] || strlen(e->value) >= BEU_NAME) { ERR(c, e->line, "item: nome invalido"); return; }
    Copy(it->item, sizeof it->item, e->value);
    if ((e = BeuIni_Get(ini, g, "pos")) == NULL) { ERR(c, it->line, "[Item] sem \"pos\" (x, y, z)"); return; }
    d[2] = 0;
    if (Nums(c, e, "pos", d, 2, 3) < 0) return;
    it->x = d[0]; it->y = d[1]; it->z = d[2];
    ++lv->item_count;
    Warn(c, g, "Item", known);
}

static void Finish(Ctx *c)
{
    BeuLevel *lv = c->lv;
    int i, j;

    if (lv->section_count == 0) ERR(c, 0, "a fase nao tem nenhuma [Section]");
    for (i = 0; i < lv->section_count; ++i) {
        BeuLvlSection *s = &lv->section[i];
        if (s->next < 0) s->next = i + 1 < lv->section_count ? lv->section[i + 1].number : 0;
        else if (s->next > 0 && Beu_Level_FindSection(lv, s->next) < 0) ERR(c, s->next_line, "next: a [Section %d] nao existe", s->next);
        else if (s->next > 0 && s->next <= s->number) WRN(c, s->next_line, "next: volta para a secao %d (a fase pode nunca terminar)", s->next);
        if (s->lock && !s->has_clear) {
            int waves = 0;
            for (j = 0; j < lv->wave_count; ++j) if (lv->wave[j].section == s->number) ++waves;
            if (waves == 0) WRN(c, s->line, "[Section %d] trava a camera, nao tem ondas nem \"clear\": termina no primeiro quadro", s->number);
        }
    }
    for (i = 0; i < lv->wave_count; ++i) {
        BeuLvlWave *w = &lv->wave[i];
        if (Beu_Level_FindSection(lv, w->section) < 0) ERR(c, w->line, "[Wave %s] pertence a [Section %d], que nao existe", w->name, w->section);
        if (w->event[0] && Beu_Level_FindEvent(lv, w->event) < 0) ERR(c, w->line, "[Wave %s]: o evento \"%s\" nao existe", w->name, w->event);
    }
}

int Beu_Level_Parse(BeuLevel *lv, const char *text, size_t len, const char *file, BeuDiag *diag)
{
    BeuIni ini;
    Ctx c;
    int errors_before = diag->errors, i, have_level = 0;
    static const char *const groups[] = { "Level", "Section", "Wave", "Prop", "Item", "Event", NULL };

    memset(lv, 0, sizeof *lv);
    Copy(lv->file, sizeof lv->file, file);
    lv->bgmvolume = 100;
    lv->scrollback = 1;
    BeuIni_Parse(&ini, text, len, file, diag);
    c.lv = lv; c.ini = &ini; c.diag = diag;
    /* sections and events first: waves refer to both, and clear/when are only checked once everything is known */
    for (i = 0; i < ini.count; ++i) {
        const BeuGroup *gr = &ini.g[i];
        const char *rest;
        if (!Beu_Stricmp(gr->name, "Level")) {
            if (have_level) ERR(&c, gr->line, "[Level] repetido");
            else { have_level = 1; ParseLevelGroup(&c, i); }
        } else if ((rest = GroupRest(gr->name, "Section")) != NULL) ParseSection(&c, i, rest);
        else if ((rest = GroupRest(gr->name, "Event")) != NULL) ParseEvent(&c, i, rest);
    }
    for (i = 0; i < ini.count; ++i) {
        const BeuGroup *gr = &ini.g[i];
        const char *rest;
        if ((rest = GroupRest(gr->name, "Wave")) != NULL) ParseWave(&c, i, rest);
        else if (GroupRest(gr->name, "Prop")) ParseProp(&c, i);
        else if (GroupRest(gr->name, "Item")) ParseItem(&c, i);
        else if (!Beu_Stricmp(gr->name, "Level") || GroupRest(gr->name, "Section") || GroupRest(gr->name, "Event")) continue;
        else {
            const char *hint = Beu_Suggest(gr->name, groups);
            if (hint) WRN(&c, gr->line, "grupo desconhecido [%s] (quis dizer [%s]?)", gr->name, hint);
            else WRN(&c, gr->line, "grupo desconhecido [%s]", gr->name);
        }
    }
    if (!have_level) ERR(&c, 0, "falta o grupo [Level]");
    Finish(&c);
    BeuIni_Free(&ini);
    return diag->errors == errors_before;
}

int Beu_Level_Load(BeuLevel *lv, const BeuFs *fs, const char *path, BeuDiag *diag)
{
    char *data = NULL;
    size_t len = 0;
    int ok;
    if (!fs->read(fs->user, path, &data, &len)) {
        memset(lv, 0, sizeof *lv);
        Copy(lv->file, sizeof lv->file, path);
        BeuDiag_Add(diag, BEU_ERROR, path, 0, "nao foi possivel ler o arquivo");
        return 0;
    }
    ok = Beu_Level_Parse(lv, data, len, path, diag);
    free(data);
    return ok;
}

int Beu_Level_FindSection(const BeuLevel *lv, int number)
{
    int i;
    for (i = 0; i < lv->section_count; ++i) if (lv->section[i].number == number) return i;
    return -1;
}

int Beu_Level_FindEvent(const BeuLevel *lv, const char *name)
{
    int i;
    for (i = 0; i < lv->event_count; ++i) if (!Beu_Stricmp(lv->event[i].name, name)) return i;
    return -1;
}

static void CheckFile(const BeuFs *fs, const BeuLevel *lv, const char *pack_dir, const char *what, const char *ref, int line, int kind, int *ok, BeuDiag *diag)
{
    char out[320];
    if (!ref[0]) return;
    if (!Beu_ResolveRef(fs, pack_dir, ref, kind, out, sizeof out)) {
        BeuDiag_Add(diag, BEU_ERROR, lv->file, line, "%s nao encontrado: \"%s\"", what, ref);
        *ok = 0;
    }
}

typedef struct Seen {
    char enemy[BEU_LVL_SPAWN_NAMES][BEU_NAME];
    int enemies;
    char item[BEU_LVL_SPAWN_NAMES][BEU_NAME];
    int items;
    char prop[BEU_LVL_SPAWN_NAMES][BEU_NAME];
    int props;
} Seen;

static int WasSeen(char list[][BEU_NAME], int *count, const char *name)
{
    int i;
    for (i = 0; i < *count; ++i) if (!Beu_Stricmp(list[i], name)) return 1;
    if (*count < BEU_LVL_SPAWN_NAMES) snprintf(list[(*count)++], BEU_NAME, "%s", name);
    return 0;
}

/* An item named anywhere (level list, drop, giveitem): the .item must read and its prop must exist. Each name is checked once. */
static void CheckItem(const BeuFs *fs, const BeuLevel *lv, const char *pack_dir, const char *name, int line, Seen *seen, int *ok, BeuDiag *diag)
{
    char path[320], prop[320];
    BeuItemDef def;
    if (!name[0] || WasSeen(seen->item, &seen->items, name)) return;
    if (!BeuItem_Resolve(fs, pack_dir, name, path, sizeof path)) {
        BeuDiag_Add(diag, BEU_ERROR, lv->file, line, "item nao encontrado: \"%s\" (procurei em %s/items/%s.item)", name, pack_dir, name);
        *ok = 0;
        return;
    }
    if (fs->read && !BeuItem_Load(&def, fs, path, diag)) { *ok = 0; return; }
    if (fs->read && !BeuItem_ResolveProp(fs, pack_dir, name, &def, prop, sizeof prop)) {
        BeuDiag_Add(diag, BEU_ERROR, path, 1, "o objeto do item \"%s\" nao foi encontrado (%s)", name, def.prop[0] ? def.prop : "props/<nome>/<nome>.def");
        *ok = 0;
    }
}

/* An enemy named in a spawn: its .def must exist and its [BeatEmUp] section must read; so must the item it drops. Each name is checked once. */
static void CheckEnemy(const BeuFs *fs, const BeuLevel *lv, const char *pack_dir, const char *name, int line, Seen *seen, int *ok, BeuDiag *diag)
{
    char path[320];
    BeuEnemyDef def;
    if (WasSeen(seen->enemy, &seen->enemies, name)) return;
    if (!Beu_ResolveRef(fs, pack_dir, name, BEU_REF_ENEMY, path, sizeof path)) {
        BeuDiag_Add(diag, BEU_ERROR, lv->file, line, "inimigo nao encontrado: \"%s\" (procurei em %s/enemies/%s/%s.def e chars/%s/%s.def)", name, pack_dir, name, name, name, name);
        *ok = 0;
        return;
    }
    if (fs->read && !BeuEnemy_Load(&def, fs, path, diag)) *ok = 0;
    else if (fs->read) CheckItem(fs, lv, pack_dir, def.drop_item, line, seen, ok, diag);
}

/* A prop placed in the level: its .def must exist and read, and so must the item it releases (its own drop or its [BeatEmUp] one). */
static void CheckProp(const BeuFs *fs, const BeuLevel *lv, const char *pack_dir, const BeuLvlProp *pr, Seen *seen, int *ok, BeuDiag *diag)
{
    char path[320];
    BeuEnemyDef def;
    if (!Beu_ResolveRef(fs, pack_dir, pr->def, BEU_REF_PROP, path, sizeof path)) {
        BeuDiag_Add(diag, BEU_ERROR, lv->file, pr->line, "prop nao encontrado: \"%s\" (procurei em %s/props/%s/%s.def e chars/%s/%s.def)", pr->def, pack_dir, pr->def, pr->def, pr->def, pr->def);
        *ok = 0;
        return;
    }
    CheckItem(fs, lv, pack_dir, pr->drop_item, pr->line, seen, ok, diag);
    if (WasSeen(seen->prop, &seen->props, pr->def) || !fs->read) return;
    if (!BeuEnemy_Load(&def, fs, path, diag)) *ok = 0;
    else CheckItem(fs, lv, pack_dir, def.drop_item, pr->line, seen, ok, diag);
}

int Beu_Level_Validate(const BeuLevel *lv, const BeuFs *fs, const char *pack_dir, BeuDiag *diag)
{
    Seen *seen = (Seen *)calloc(1, sizeof *seen);
    int ok = 1, i, j;
    if (seen == NULL) return 0;
    CheckFile(fs, lv, pack_dir, "cenario", lv->stage, lv->stage_line, BEU_REF_STAGE, &ok, diag);
    CheckFile(fs, lv, pack_dir, "musica", lv->bgm, lv->bgm_line, BEU_REF_FILE, &ok, diag);
    CheckFile(fs, lv, pack_dir, "cinematica de abertura", lv->intro, lv->intro_line, BEU_REF_FILE, &ok, diag);
    CheckFile(fs, lv, pack_dir, "cinematica final", lv->outro, lv->outro_line, BEU_REF_FILE, &ok, diag);
    for (i = 0; i < lv->prop_count; ++i) CheckProp(fs, lv, pack_dir, &lv->prop[i], seen, &ok, diag);
    for (i = 0; i < lv->item_count; ++i) CheckItem(fs, lv, pack_dir, lv->item[i].item, lv->item[i].line, seen, &ok, diag);
    for (i = 0; i < lv->wave_count; ++i) {
        for (j = 0; j < lv->wave[i].spawn_count; ++j)
            CheckEnemy(fs, lv, pack_dir, lv->wave[i].spawn[j].enemy, lv->wave[i].spawn[j].line, seen, &ok, diag);
        CheckItem(fs, lv, pack_dir, lv->wave[i].drop_item, lv->wave[i].line, seen, &ok, diag);
    }
    for (i = 0; i < lv->event_count; ++i) {
        const BeuLvlEvent *ev = &lv->event[i];
        for (j = 0; j < ev->action_count; ++j) {
            const BeuLvlAction *a = &ev->action[j];
            if (a->kind == BEU_ACT_SPAWN) CheckEnemy(fs, lv, pack_dir, a->text, a->line, seen, &ok, diag);
            if (a->kind == BEU_ACT_GIVEITEM) CheckItem(fs, lv, pack_dir, a->text, a->line, seen, &ok, diag);
            if (a->kind == BEU_ACT_CINEMATIC) CheckFile(fs, lv, pack_dir, "cinematica", a->text, a->line, BEU_REF_FILE, &ok, diag);
            else if (a->kind == BEU_ACT_BGM) CheckFile(fs, lv, pack_dir, "musica", a->text, a->line, BEU_REF_FILE, &ok, diag);
        }
    }
    free(seen);
    return ok;
}
