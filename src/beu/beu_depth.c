#include "beu_depth.h"
#include <math.h>
#include <string.h>

void BeuDepth_Default(BeuDepthCfg *c)
{
    memset(c, 0, sizeof *c);
    c->zscale = 1.0;
    c->scale_far = 1.0;
    c->scale_near = 1.0;
    c->body_depth = 12.0;
}

/* "Walk", "walk 2": case-insensitive, optionally followed by a space and a label. */
static int IsWalkGroup(const char *name)
{
    static const char w[] = "walk";
    int i;
    for (i = 0; i < 4; ++i)
        if (!name[i] || (name[i] | 0x20) != w[i]) return 0;
    return name[4] == '\0' || name[4] == ' ' || name[4] == '\t';
}

static void ReadNum(BeuIni *ini, int g, const char *key, double factor, int scaled, double lo, double hi, double *dst, BeuDiag *diag)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    double v;
    if (!e) return;
    if (!Beu_ParseFloat(e->value, &v)) {
        BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "%s: esperava um numero, achei \"%s\"", key, e->value);
        return;
    }
    if (v < lo || v > hi) {
        BeuDiag_Add(diag, BEU_ERROR, ini->file, e->line, "%s: %g fora do intervalo %g a %g", key, v, lo, hi);
        return;
    }
    *dst = scaled ? v * factor : v;
}

int BeuDepth_Parse(BeuDepthCfg *c, const char *text, size_t len, const char *file, double factor, BeuDiag *diag)
{
    static const char *const keys[] = { "zmin", "zmax", "zscale", "scale.far", "scale.near", "bodydepth", NULL };
    BeuIni ini;
    int g, i, errors = diag ? diag->errors : 0;

    BeuDepth_Default(c);
    BeuIni_Parse(&ini, text, len, file, diag);
    g = BeuIni_FindGroup(&ini, "BeatEmUp", -1);
    if (g >= 0) {
        const BeuGroup *gr = &ini.g[g];
        c->declared = 1;
        ReadNum(&ini, g, "zmin", factor, 1, -100000.0, 100000.0, &c->zmin, diag);
        ReadNum(&ini, g, "zmax", factor, 1, -100000.0, 100000.0, &c->zmax, diag);
        ReadNum(&ini, g, "zscale", factor, 0, 0.0, 10.0, &c->zscale, diag);
        ReadNum(&ini, g, "scale.far", factor, 0, 0.05, 10.0, &c->scale_far, diag);
        ReadNum(&ini, g, "scale.near", factor, 0, 0.05, 10.0, &c->scale_near, diag);
        ReadNum(&ini, g, "bodydepth", factor, 1, 0.0, 100000.0, &c->body_depth, diag);
        if (c->zmin > c->zmax) {
            const BeuEntry *e = BeuIni_Get(&ini, g, "zmin");
            BeuDiag_Add(diag, BEU_ERROR, file, e ? e->line : gr->line, "zmin (%g) maior que zmax (%g)", c->zmin / factor, c->zmax / factor);
            c->zmax = c->zmin;
        }
        for (i = 0; i < gr->count; ++i) {
            const BeuEntry *e = &gr->e[i];
            if (e->used) continue;
            {
                const char *hint = Beu_Suggest(e->key, keys);
                if (hint) BeuDiag_Add(diag, BEU_WARNING, file, e->line, "chave desconhecida \"%s\" em [BeatEmUp] (quis dizer \"%s\"?)", e->key, hint);
                else BeuDiag_Add(diag, BEU_WARNING, file, e->line, "chave desconhecida \"%s\" em [BeatEmUp]", e->key);
            }
        }
    }
    /* [Walk] groups: x0, x1, zmin, zmax; "[Walk 2]" and so on, in file order. */
    for (i = 0; i < ini.count; ++i) {
        const BeuGroup *gr = &ini.g[i];
        BeuWalk w;
        double v[4];
        static const char *const wk[] = { "x0", "x1", "zmin", "zmax" };
        int k, ok = 1;
        if (!IsWalkGroup(gr->name)) continue;
        if (c->walk_count >= BEU_MAX_WALK) {
            BeuDiag_Add(diag, BEU_ERROR, file, gr->line, "regioes [Walk] demais (limite %d)", BEU_MAX_WALK);
            break;
        }
        for (k = 0; k < 4; ++k) {
            const BeuEntry *e = BeuIni_Get(&ini, i, wk[k]);
            if (!e) { BeuDiag_Add(diag, BEU_ERROR, file, gr->line, "[%s]: falta \"%s\"", gr->name, wk[k]); ok = 0; continue; }
            if (!Beu_ParseFloat(e->value, &v[k])) { BeuDiag_Add(diag, BEU_ERROR, file, e->line, "%s: esperava um numero, achei \"%s\"", wk[k], e->value); ok = 0; }
        }
        if (!ok) continue;
        if (v[0] > v[1] || v[2] > v[3]) {
            BeuDiag_Add(diag, BEU_ERROR, file, gr->line, "[%s]: x0 deve ser <= x1 e zmin <= zmax", gr->name);
            continue;
        }
        w.x0 = v[0] * factor; w.x1 = v[1] * factor; w.zmin = v[2] * factor; w.zmax = v[3] * factor;
        c->walk[c->walk_count++] = w;
    }
    for (i = 0; i + 1 < c->walk_count; ++i) {
        const BeuWalk *a = &c->walk[i], *b = &c->walk[i + 1];
        if (a->x1 >= b->x0 && b->x1 >= a->x0 && (a->zmax < b->zmin || b->zmax < a->zmin))
            BeuDiag_Add(diag, BEU_WARNING, file, 0, "regioes [Walk] vizinhas sem faixa de z em comum: quem passa de uma para a outra e empurrado de repente");
    }
    BeuIni_Free(&ini);
    return diag ? diag->errors == errors : 1;
}

void BeuDepth_RangeAt(const BeuDepthCfg *c, double x, double *zmin, double *zmax)
{
    int i;
    *zmin = c->zmin;
    *zmax = c->zmax;
    for (i = c->walk_count - 1; i >= 0; --i) {
        if (x >= c->walk[i].x0 && x <= c->walk[i].x1) {
            *zmin = c->walk[i].zmin;
            *zmax = c->walk[i].zmax;
            return;
        }
    }
}

double BeuDepth_ClampZ(const BeuDepthCfg *c, double x, double z)
{
    double lo, hi;
    BeuDepth_RangeAt(c, x, &lo, &hi);
    return z < lo ? lo : z > hi ? hi : z;
}

double BeuDepth_ScreenY(const BeuDepthCfg *c, double z)
{
    return z * c->zscale;
}

double BeuDepth_Scale(const BeuDepthCfg *c, double z)
{
    double t;
    if (c->scale_far == 1.0 && c->scale_near == 1.0) return 1.0;
    if (c->zmax <= c->zmin) return 1.0;
    t = (z - c->zmin) / (c->zmax - c->zmin);
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    return c->scale_far + (c->scale_near - c->scale_far) * t;
}

int BeuDepth_InAttackRange(double az, double front, double back, double tz)
{
    return tz >= az - back && tz <= az + front;
}

int BeuDepth_BodiesOverlap(double za, double zb, double a, double b)
{
    return fabs(za - zb) <= a + b;
}

void BeuDepth_Order(const double *z, int n, int *order)
{
    int i, j;
    for (i = 0; i < n; ++i) {
        int v = i;
        for (j = i - 1; j >= 0 && z[order[j]] > z[v]; --j) order[j + 1] = order[j];
        order[j + 1] = v;
    }
}
