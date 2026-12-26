#include "beu_expr.h"
#include "beu_ini.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>

enum {
    X_NUM, X_SECTIME, X_LVLTIME, X_SECTION, X_WAVES, X_ENEMY, X_ENEMYN, X_HEROES, X_HEROX, X_HEROXMIN, X_CAMX, X_VAR,
    X_NEG, X_NOT, X_ABS,
    X_OR, X_AND, X_EQ, X_NE, X_LT, X_GT, X_LE, X_GE, X_ADD, X_SUB, X_MUL, X_DIV, X_MOD, X_MIN, X_MAX
};

typedef struct Parser {
    BeuExpr *e;
    const char *s;                  /* cursor */
    const char *file;
    int line;
    BeuDiag *diag;
    int failed;
    int names_used;
} Parser;

static void Fail(Parser *p, const char *msg, const char *near_)
{
    if (!p->failed) {
        char frag[24];
        size_t i = 0;
        while (near_ && near_[i] && i < sizeof frag - 1) { frag[i] = near_[i]; ++i; }
        frag[i] = 0;
        if (frag[0]) BeuDiag_Add(p->diag, BEU_ERROR, p->file, p->line, "condicao: %s perto de \"%s\"", msg, frag);
        else BeuDiag_Add(p->diag, BEU_ERROR, p->file, p->line, "condicao: %s no fim do texto", msg);
    }
    p->failed = 1;
}

static int Node(Parser *p, int op, int a, int b, int v)
{
    BeuExpr *e = p->e;
    if (e->count >= BEU_EXPR_NODES) { Fail(p, "expressao grande demais (maximo 40 partes)", p->s); return 0; }
    e->n[e->count].op = (short)op;
    e->n[e->count].a = (short)a;
    e->n[e->count].b = (short)b;
    e->n[e->count].v = v;
    return e->count++;
}

static void Skip(Parser *p) { while (*p->s == ' ' || *p->s == '\t') ++p->s; }

static int ParseOr(Parser *p);

static int Accept(Parser *p, const char *tok)
{
    size_t n = strlen(tok);
    Skip(p);
    if (strncmp(p->s, tok, n) == 0) { p->s += n; return 1; }
    return 0;
}

static int IdentLen(const char *s)
{
    int n = 0;
    while (isalnum((unsigned char)s[n]) || s[n] == '_' || s[n] == '.') ++n;
    return n;
}

static int Ident(const char *s, int n, const char *name)
{
    char tmp[40];
    if ((int)strlen(name) != n || n >= (int)sizeof tmp) return 0;
    memcpy(tmp, s, (size_t)n);
    tmp[n] = 0;
    return Beu_Stricmp(tmp, name) == 0;
}

static int Expect(Parser *p, char c)
{
    Skip(p);
    if (*p->s == c) { ++p->s; return 1; }
    { char m[24]; m[0] = '"'; m[1] = c; m[2] = '"'; m[3] = ' '; strcpy(m + 4, "esperado"); Fail(p, m, p->s); }
    return 0;
}

static int ParseArgsConst(Parser *p, int *out)
{
    /* "(" integer ")" */
    char *end;
    long v;
    if (!Expect(p, '(')) return 0;
    Skip(p);
    v = strtol(p->s, &end, 10);
    if (end == p->s) { Fail(p, "numero esperado", p->s); return 0; }
    p->s = end;
    *out = (int)v;
    return Expect(p, ')');
}

static int ParsePrimary(Parser *p)
{
    int n, a, b;
    Skip(p);
    if (p->failed) return 0;
    if (*p->s == '(') {
        ++p->s;
        a = ParseOr(p);
        Expect(p, ')');
        return a;
    }
    if (isdigit((unsigned char)*p->s)) {
        char *end;
        double d = strtod(p->s, &end);          /* decimals are truncated: authored units are whole numbers */
        p->s = end;
        return Node(p, X_NUM, -1, -1, (int)d);
    }
    n = IdentLen(p->s);
    if (n == 0) { Fail(p, "valor esperado", p->s); return 0; }
    {
        const char *id = p->s;
        p->s += n;
        if (Ident(id, n, "SectionTime")) return Node(p, X_SECTIME, -1, -1, 0);
        if (Ident(id, n, "LevelTime")) return Node(p, X_LVLTIME, -1, -1, 0);
        if (Ident(id, n, "Section")) return Node(p, X_SECTION, -1, -1, 0);
        if (Ident(id, n, "WavesLeft")) return Node(p, X_WAVES, -1, -1, 0);
        if (Ident(id, n, "HeroCount")) return Node(p, X_HEROES, -1, -1, 0);
        if (Ident(id, n, "HeroX") || Ident(id, n, "HeroXMax")) return Node(p, X_HEROX, -1, -1, 0);
        if (Ident(id, n, "HeroXMin")) return Node(p, X_HEROXMIN, -1, -1, 0);
        if (Ident(id, n, "CameraX")) return Node(p, X_CAMX, -1, -1, 0);
        if (Ident(id, n, "NumEnemy")) {
            Skip(p);
            if (*p->s == '(') {
                char name[BEU_EXPR_NAMES];
                size_t k = 0, len;
                ++p->s;
                Skip(p);
                while (*p->s && *p->s != ')' && k < sizeof name - 1) name[k++] = *p->s++;
                while (k > 0 && (name[k - 1] == ' ' || name[k - 1] == '\t')) --k;
                name[k] = 0;
                if (k == 0) { Fail(p, "nome de inimigo esperado", p->s); return 0; }
                if (!Expect(p, ')')) return 0;
                len = k + 1;
                if ((size_t)p->names_used + len > BEU_EXPR_NAMES) { Fail(p, "nomes de inimigos demais na condicao", p->s); return 0; }
                memcpy(p->e->names + p->names_used, name, len);
                a = p->names_used;
                p->names_used += (int)len;
                return Node(p, X_ENEMYN, -1, -1, a);
            }
            return Node(p, X_ENEMY, -1, -1, 0);
        }
        if (Ident(id, n, "Var")) {
            int idx = 0;
            if (!ParseArgsConst(p, &idx)) return 0;
            if (idx < 0 || idx >= BEU_LEVEL_VARS) { Fail(p, "Var(n) vai de 0 a 15", id); return 0; }
            return Node(p, X_VAR, -1, -1, idx);
        }
        if (Ident(id, n, "abs")) {
            if (!Expect(p, '(')) return 0;
            a = ParseOr(p);
            Expect(p, ')');
            return Node(p, X_ABS, a, -1, 0);
        }
        if (Ident(id, n, "min") || Ident(id, n, "max")) {
            int op = Ident(id, n, "min") ? X_MIN : X_MAX;
            if (!Expect(p, '(')) return 0;
            a = ParseOr(p);
            if (!Expect(p, ',')) return 0;
            b = ParseOr(p);
            Expect(p, ')');
            return Node(p, op, a, b, 0);
        }
        {
            static const char *const known[] = { "SectionTime", "LevelTime", "Section", "WavesLeft", "HeroCount", "HeroX",
                "HeroXMin", "HeroXMax", "CameraX", "NumEnemy", "Var", "abs", "min", "max", NULL };
            char word[40];
            const char *hint;
            int k = n < (int)sizeof word - 1 ? n : (int)sizeof word - 1;
            memcpy(word, id, (size_t)k);
            word[k] = 0;
            hint = Beu_Suggest(word, known);
            if (!p->failed) {
                if (hint) BeuDiag_Add(p->diag, BEU_ERROR, p->file, p->line, "condicao: nome desconhecido \"%s\" (quis dizer \"%s\"?)", word, hint);
                else BeuDiag_Add(p->diag, BEU_ERROR, p->file, p->line, "condicao: nome desconhecido \"%s\"", word);
            }
            p->failed = 1;
        }
        return 0;
    }
}

static int ParseUnary(Parser *p)
{
    Skip(p);
    if (*p->s == '!' && p->s[1] != '=') { int a; ++p->s; a = ParseUnary(p); return Node(p, X_NOT, a, -1, 0); }
    if (*p->s == '-') { int a; ++p->s; a = ParseUnary(p); return Node(p, X_NEG, a, -1, 0); }
    return ParsePrimary(p);
}

static int ParseMul(Parser *p)
{
    int a = ParseUnary(p);
    for (;;) {
        int op;
        Skip(p);
        if (p->failed) return a;
        if (*p->s == '*') op = X_MUL;
        else if (*p->s == '/') op = X_DIV;
        else if (*p->s == '%') op = X_MOD;
        else return a;
        ++p->s;
        a = Node(p, op, a, ParseUnary(p), 0);
    }
}

static int ParseAdd(Parser *p)
{
    int a = ParseMul(p);
    for (;;) {
        int op;
        Skip(p);
        if (p->failed) return a;
        if (*p->s == '+') op = X_ADD;
        else if (*p->s == '-') op = X_SUB;
        else return a;
        ++p->s;
        a = Node(p, op, a, ParseMul(p), 0);
    }
}

static int ParseRel(Parser *p)
{
    int a = ParseAdd(p);
    for (;;) {
        int op;
        Skip(p);
        if (p->failed) return a;
        if (p->s[0] == '<' && p->s[1] == '=') { op = X_LE; p->s += 2; }
        else if (p->s[0] == '>' && p->s[1] == '=') { op = X_GE; p->s += 2; }
        else if (p->s[0] == '<') { op = X_LT; ++p->s; }
        else if (p->s[0] == '>') { op = X_GT; ++p->s; }
        else return a;
        a = Node(p, op, a, ParseAdd(p), 0);
    }
}

static int ParseEq(Parser *p)
{
    int a = ParseRel(p);
    for (;;) {
        int op;
        Skip(p);
        if (p->failed) return a;
        if (p->s[0] == '!' && p->s[1] == '=') { op = X_NE; p->s += 2; }
        else if (p->s[0] == '=' && p->s[1] == '=') { op = X_EQ; p->s += 2; }
        else if (p->s[0] == '=') { op = X_EQ; ++p->s; }
        else return a;
        a = Node(p, op, a, ParseRel(p), 0);
    }
}

static int ParseAnd(Parser *p)
{
    int a = ParseEq(p);
    while (!p->failed && Accept(p, "&&")) a = Node(p, X_AND, a, ParseEq(p), 0);
    return a;
}

static int ParseOr(Parser *p)
{
    int a = ParseAnd(p);
    while (!p->failed && Accept(p, "||")) a = Node(p, X_OR, a, ParseAnd(p), 0);
    return a;
}

int BeuExpr_Compile(BeuExpr *e, const char *text, const char *file, int line, BeuDiag *diag)
{
    Parser p;
    int root;
    memset(e, 0, sizeof *e);
    p.e = e;
    p.s = text ? text : "";
    p.file = file;
    p.line = line;
    p.diag = diag;
    p.failed = 0;
    p.names_used = 0;
    Skip(&p);
    if (!*p.s) { BeuDiag_Add(diag, BEU_ERROR, file, line, "condicao vazia"); return 0; }
    root = ParseOr(&p);
    Skip(&p);
    if (!p.failed && *p.s) Fail(&p, "texto inesperado", p.s);
    if (p.failed) { memset(e, 0, sizeof *e); return 0; }
    e->root = root;
    return 1;
}

static int Ev(const BeuExpr *e, const BeuExprCtx *c, int i, int depth)
{
    const BeuExprNode *n;
    int a, b;
    if (i < 0 || i >= e->count || depth > 64) return 0;
    n = &e->n[i];
    switch (n->op) {
    case X_NUM: return n->v;
    case X_SECTIME: return c->section_time;
    case X_LVLTIME: return c->level_time;
    case X_SECTION: return c->section;
    case X_WAVES: return c->waves_left;
    case X_ENEMY: return c->num_enemy;
    case X_ENEMYN: return c->named_enemies ? c->named_enemies(c->user, e->names + n->v) : 0;
    case X_HEROES: return c->hero_count;
    case X_HEROX: return c->hero_x_max;
    case X_HEROXMIN: return c->hero_x_min;
    case X_CAMX: return c->camera_x;
    case X_VAR: return c->var[n->v & (BEU_LEVEL_VARS - 1)];
    case X_NEG: return -Ev(e, c, n->a, depth + 1);
    case X_NOT: return !Ev(e, c, n->a, depth + 1);
    case X_ABS: a = Ev(e, c, n->a, depth + 1); return a < 0 ? -a : a;
    default: break;
    }
    /* binary; || and && short-circuit */
    a = Ev(e, c, n->a, depth + 1);
    if (n->op == X_OR) return a ? 1 : (Ev(e, c, n->b, depth + 1) != 0);
    if (n->op == X_AND) return a ? (Ev(e, c, n->b, depth + 1) != 0) : 0;
    b = Ev(e, c, n->b, depth + 1);
    switch (n->op) {
    case X_EQ: return a == b;
    case X_NE: return a != b;
    case X_LT: return a < b;
    case X_GT: return a > b;
    case X_LE: return a <= b;
    case X_GE: return a >= b;
    case X_ADD: return (int)((unsigned)a + (unsigned)b);
    case X_SUB: return (int)((unsigned)a - (unsigned)b);
    case X_MUL: return (int)((unsigned)a * (unsigned)b);
    case X_DIV: return (b == 0 || (a == -2147483647 - 1 && b == -1)) ? 0 : a / b;
    case X_MOD: return (b == 0 || b == -1) ? 0 : a % b;
    case X_MIN: return a < b ? a : b;
    case X_MAX: return a > b ? a : b;
    default: return 0;
    }
}

int BeuExpr_Eval(const BeuExpr *e, const BeuExprCtx *ctx)
{
    if (!e || e->count <= 0) return 0;
    return Ev(e, ctx, e->root, 0);
}
