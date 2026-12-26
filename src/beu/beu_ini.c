#include <stdio.h>
#include "beu_ini.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define BEU_INI_MAX_LINE 1024

int Beu_Stricmp(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y) return x < y ? -1 : 1;
        if (!x) return 0;
    }
}

static char *Dup(const char *s, size_t n)
{
    char *p = (char *)malloc(n + 1);
    if (!p) return NULL;
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

/* Trims in place and returns the start; the end is cut with a NUL. */
static char *Trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s)) ++s;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
    return s;
}

/* A ';' outside double quotes starts a comment. */
static void StripComment(char *s)
{
    int quoted = 0;
    for (; *s; ++s) {
        if (*s == '"') quoted = !quoted;
        else if (*s == ';' && !quoted) { *s = '\0'; return; }
    }
}

static void Unquote(char *s)
{
    size_t n = strlen(s);
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
}

static BeuGroup *AddGroup(BeuIni *ini, const char *name, int line)
{
    BeuGroup *g;
    if (ini->count == ini->cap) {
        int cap = ini->cap ? ini->cap * 2 : 8;
        BeuGroup *n = (BeuGroup *)realloc(ini->g, (size_t)cap * sizeof *n);
        if (!n) return NULL;
        ini->g = n;
        ini->cap = cap;
    }
    g = &ini->g[ini->count++];
    memset(g, 0, sizeof *g);
    g->name = Dup(name, strlen(name));
    g->line = line;
    return g->name ? g : NULL;
}

static int AddEntry(BeuGroup *g, int line, const char *raw)
{
    BeuEntry *e;
    const char *eq = strchr(raw, '=');
    char *k, *v;
    if (g->count == g->cap) {
        int cap = g->cap ? g->cap * 2 : 8;
        BeuEntry *n = (BeuEntry *)realloc(g->e, (size_t)cap * sizeof *n);
        if (!n) return 0;
        g->e = n;
        g->cap = cap;
    }
    e = &g->e[g->count++];
    memset(e, 0, sizeof *e);
    e->line = line;
    e->raw = Dup(raw, strlen(raw));
    e->has_eq = eq != NULL;
    if (eq) {
        k = Dup(raw, (size_t)(eq - raw));
        v = Dup(eq + 1, strlen(eq + 1));
        if (k && v) {
            char *kt = Trim(k), *vt = Trim(v);
            memmove(k, kt, strlen(kt) + 1);
            memmove(v, vt, strlen(vt) + 1);
            Unquote(v);
        }
    } else {
        k = Dup(raw, strlen(raw));
        v = Dup("", 0);
    }
    e->key = k;
    e->value = v;
    return e->raw && e->key && e->value;
}

void BeuIni_Parse(BeuIni *ini, const char *text, size_t len, const char *file, BeuDiag *diag)
{
    size_t pos = 0;
    int line = 0;
    BeuGroup *cur = NULL;

    memset(ini, 0, sizeof *ini);
    snprintf(ini->file, sizeof ini->file, "%s", file ? file : "");
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) pos = 3;
    while (pos < len) {
        char buf[BEU_INI_MAX_LINE];
        size_t n = 0;
        char *s;
        ++line;
        while (pos < len && text[pos] != '\n') {
            if (n + 1 < sizeof buf) buf[n++] = text[pos];
            ++pos;
        }
        if (pos < len) ++pos;
        buf[n] = '\0';
        if (memchr(buf, '\0', n) != NULL && strlen(buf) != n) continue;
        StripComment(buf);
        s = Trim(buf);
        if (!*s) continue;
        if (*s == '[') {
            char *close = strchr(s, ']');
            if (!close) {
                BeuDiag_Add(diag, BEU_ERROR, file, line, "grupo sem ']': \"%s\"", s);
                cur = NULL;
                continue;
            }
            *close = '\0';
            cur = AddGroup(ini, Trim(s + 1), line);
            if (*Trim(close + 1)) BeuDiag_Add(diag, BEU_WARNING, file, line, "texto depois de ']' foi ignorado");
            continue;
        }
        if (!cur) {
            BeuDiag_Add(diag, BEU_ERROR, file, line, "linha fora de um grupo [..]: \"%s\"", s);
            continue;
        }
        if (!AddEntry(cur, line, s)) BeuDiag_Add(diag, BEU_ERROR, file, line, "sem memoria");
    }
}

void BeuIni_Free(BeuIni *ini)
{
    int i, j;
    for (i = 0; i < ini->count; ++i) {
        BeuGroup *g = &ini->g[i];
        for (j = 0; j < g->count; ++j) {
            free(g->e[j].raw);
            free(g->e[j].key);
            free(g->e[j].value);
        }
        free(g->e);
        free(g->name);
    }
    free(ini->g);
    memset(ini, 0, sizeof *ini);
}

int BeuIni_FindGroup(const BeuIni *ini, const char *name, int from)
{
    int i;
    for (i = from + 1; i < ini->count; ++i)
        if (Beu_Stricmp(ini->g[i].name, name) == 0) return i;
    return -1;
}

int BeuIni_Next(const BeuIni *ini, int group, const char *key, int from)
{
    const BeuGroup *g;
    int i;
    if (group < 0 || group >= ini->count) return -1;
    g = &ini->g[group];
    for (i = from + 1; i < g->count; ++i)
        if (g->e[i].has_eq && Beu_Stricmp(g->e[i].key, key) == 0) return i;
    return -1;
}

const BeuEntry *BeuIni_Get(BeuIni *ini, int group, const char *key)
{
    int i = BeuIni_Next(ini, group, key, -1);
    if (i < 0) return NULL;
    ini->g[group].e[i].used = 1;
    return &ini->g[group].e[i];
}

int Beu_ParseInt(const char *s, int *out)
{
    char *end;
    long v;
    if (!s || !*s) return 0;
    v = strtol(s, &end, 10);
    while (*end && isspace((unsigned char)*end)) ++end;
    if (*end || v < -2147483647L || v > 2147483647L) return 0;
    *out = (int)v;
    return 1;
}

int Beu_ParseFloat(const char *s, double *out)
{
    char *end;
    double v;
    if (!s || !*s) return 0;
    v = strtod(s, &end);
    while (*end && isspace((unsigned char)*end)) ++end;
    if (*end) return 0;
    *out = v;
    return 1;
}

static int EditDistance(const char *a, const char *b)
{
    int la = (int)strlen(a), lb = (int)strlen(b), i, j;
    int prev[64], cur[64];
    if (la > 40 || lb > 40) return 99;
    for (j = 0; j <= lb; ++j) prev[j] = j;
    for (i = 1; i <= la; ++i) {
        cur[0] = i;
        for (j = 1; j <= lb; ++j) {
            int c = tolower((unsigned char)a[i - 1]) == tolower((unsigned char)b[j - 1]) ? 0 : 1;
            int m = prev[j - 1] + c;
            if (prev[j] + 1 < m) m = prev[j] + 1;
            if (cur[j - 1] + 1 < m) m = cur[j - 1] + 1;
            cur[j] = m;
        }
        memcpy(prev, cur, sizeof(int) * (size_t)(lb + 1));
    }
    return prev[lb];
}

const char *Beu_Suggest(const char *name, const char *const *known)
{
    const char *best = NULL;
    int bestd = 3, i;
    for (i = 0; known[i]; ++i) {
        int d = EditDistance(name, known[i]);
        if (d < bestd) { bestd = d; best = known[i]; }
    }
    return best;
}

int Beu_SplitList(char *s, char **out, int max)
{
    int n = 0;
    while (n < max) {
        char *comma = strchr(s, ',');
        if (comma) *comma = '\0';
        out[n++] = Trim(s);
        if (!comma) break;
        s = comma + 1;
    }
    return n;
}
