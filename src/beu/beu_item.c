#include "beu_item.h"
#include "beu_ini.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void BeuItem_Default(BeuItemDef *d)
{
    memset(d, 0, sizeof *d);
    d->pickup = BEU_PICK_WALK;
    d->button = 1;
    d->range_x = 24;
    d->range_z = 12;
    d->sound_group = -1;
    d->sound_no = -1;
    d->w_statebase = -1;
    d->w_break_state = -1;
    d->w_throw_state = -1;
    d->w_throw_vx = 6;
    d->w_throw_vy = -3;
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

static int ReadChoice(BeuIni *ini, int g, const char *key, const char *const *names, int *dst, const char *file, BeuDiag *diag)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    int i;
    if (!e) return 1;
    for (i = 0; names[i] && Beu_Stricmp(e->value, names[i]); ++i) {}
    if (names[i]) { *dst = i; return 1; }
    BeuDiag_Add(diag, BEU_ERROR, file, e->line, "%s: \"%s\" nao reconhecido (%s%s%s%s%s)", key, e->value,
                names[0], names[1] ? ", " : "", names[1] ? names[1] : "", names[2] ? ", " : "", names[2] ? names[2] : "");
    return 0;
}

/* "a, b" or "a, b, c" of integers in [lo, hi]; the count must be one of n1 or n2. */
static int ReadList(BeuIni *ini, int g, const char *key, int n1, int n2, int lo, int hi, int *out, const char *file, BeuDiag *diag)
{
    const BeuEntry *e = BeuIni_Get(ini, g, key);
    char buf[96];
    char *part[4];
    int n, i;
    if (!e) return 0;
    snprintf(buf, sizeof buf, "%s", e->value);
    n = Beu_SplitList(buf, part, 4);
    if (n != n1 && n != n2) goto bad;
    for (i = 0; i < n; ++i)
        if (!Beu_ParseInt(part[i], &out[i]) || out[i] < lo || out[i] > hi) goto bad;
    return n;
bad:
    BeuDiag_Add(diag, BEU_ERROR, file, e->line, "%s: use %d ou %d inteiros de %d a %d (achei \"%s\")", key, n1, n2, lo, hi, e->value);
    return 0;
}

static void ReportUnused(BeuIni *ini, int g, const char *group, const char *const *known, const char *file, BeuDiag *diag)
{
    int i;
    for (i = 0; i < ini->g[g].count; ++i) {
        const BeuEntry *k = &ini->g[g].e[i];
        const char *hint;
        if (k->used) continue;
        hint = Beu_Suggest(k->key, known);
        if (hint) BeuDiag_Add(diag, BEU_WARNING, file, k->line, "chave desconhecida \"%s\" em [%s] (quis dizer \"%s\"?)", k->key, group, hint);
        else BeuDiag_Add(diag, BEU_WARNING, file, k->line, "chave desconhecida \"%s\" em [%s]", k->key, group);
    }
}

int BeuItem_Parse(BeuItemDef *d, const char *text, size_t len, const char *file, BeuDiag *diag)
{
    static const char *const known_item[] = { "name", "prop", "pickup", "pickup.button", "pickup.range", "sound", "lifetime", NULL };
    static const char *const known_eff[] = { "life", "score", "power", "lives", NULL };
    static const char *const known_wpn[] = { "type", "id", "statebase", "break.state", "durability", "throw.vel", "throw.state", NULL };
    static const char *const picks[] = { "walk", "button", "auto", NULL };
    static const char *const types[] = { "none", "melee", "throwable", "ranged", NULL };
    static const char *const buttons[] = { "a", "b", "c", "x", "y", "z", NULL };
    BeuIni ini;
    int g, before = diag->errors, v[4], n;
    const BeuEntry *en;

    BeuItem_Default(d);
    BeuIni_Parse(&ini, text, len, file, diag);
    g = BeuIni_FindGroup(&ini, "Item", -1);
    if (g < 0) {
        BeuDiag_Add(diag, BEU_ERROR, file, 1, "falta o grupo [Item]");
        BeuIni_Free(&ini);
        return 0;
    }
    d->declared = 1;
    if ((en = BeuIni_Get(&ini, g, "name")) != NULL) snprintf(d->display, sizeof d->display, "%s", en->value);
    if ((en = BeuIni_Get(&ini, g, "prop")) != NULL) {
        if (!en->value[0] || strlen(en->value) >= sizeof d->prop) BeuDiag_Add(diag, BEU_ERROR, file, en->line, "prop: caminho invalido");
        else snprintf(d->prop, sizeof d->prop, "%s", en->value);
    }
    ReadChoice(&ini, g, "pickup", picks, &d->pickup, file, diag);
    ReadChoice(&ini, g, "pickup.button", buttons, &d->button, file, diag);
    if ((n = ReadList(&ini, g, "pickup.range", 2, 2, 1, 400, v, file, diag)) == 2) { d->range_x = v[0]; d->range_z = v[1]; }
    if ((n = ReadList(&ini, g, "sound", 2, 2, 0, 99999, v, file, diag)) == 2) { d->sound_group = v[0]; d->sound_no = v[1]; }
    ReadInt(&ini, g, "lifetime", 0, 36000, &d->lifetime, file, diag);
    ReportUnused(&ini, g, "Item", known_item, file, diag);

    g = BeuIni_FindGroup(&ini, "Effect", -1);
    if (g >= 0) {
        ReadInt(&ini, g, "life", -10000, 10000, &d->life, file, diag);
        ReadInt(&ini, g, "power", -10000, 10000, &d->power, file, diag);
        ReadInt(&ini, g, "score", 0, 1000000, &d->score, file, diag);
        ReadInt(&ini, g, "lives", 0, 9, &d->lives, file, diag);
        ReportUnused(&ini, g, "Effect", known_eff, file, diag);
    }

    g = BeuIni_FindGroup(&ini, "Weapon", -1);
    if (g >= 0) {
        d->has_weapon = 1;
        {
            int t = 0;              /* index in types + 1: melee, throwable, ranged */
            ReadChoice(&ini, g, "type", types + 1, &t, file, diag);
            d->w_type = BEU_WEAPON_MELEE + t;
        }
        ReadInt(&ini, g, "id", 0, 9999, &d->w_id, file, diag);
        ReadInt(&ini, g, "statebase", 0, 59999, &d->w_statebase, file, diag);
        ReadInt(&ini, g, "break.state", 0, 59999, &d->w_break_state, file, diag);
        ReadInt(&ini, g, "durability", 0, 9999, &d->w_durability, file, diag);
        ReadInt(&ini, g, "throw.state", 0, 59999, &d->w_throw_state, file, diag);
        if ((n = ReadList(&ini, g, "throw.vel", 2, 3, -100, 100, v, file, diag)) >= 2) {
            d->w_throw_vx = v[0]; d->w_throw_vy = v[1]; d->w_throw_vz = n == 3 ? v[2] : 0;
        }
        ReportUnused(&ini, g, "Weapon", known_wpn, file, diag);
    }
    BeuIni_Free(&ini);
    return diag->errors == before;
}

int BeuItem_Load(BeuItemDef *d, const BeuFs *fs, const char *path, BeuDiag *diag)
{
    char *data = NULL;
    size_t len = 0;
    int ok;
    BeuItem_Default(d);
    if (!fs->read(fs->user, path, &data, &len)) {
        BeuDiag_Add(diag, BEU_ERROR, path, 0, "nao foi possivel ler o arquivo");
        return 0;
    }
    ok = BeuItem_Parse(d, data, len, path, diag);
    free(data);
    return ok;
}

int BeuItem_Resolve(const BeuFs *fs, const char *pack_dir, const char *name, char *out, size_t n)
{
    return Beu_ResolveRef(fs, pack_dir, name, BEU_REF_ITEM, out, n);
}

int BeuItem_ResolveProp(const BeuFs *fs, const char *pack_dir, const char *item_name, const BeuItemDef *d, char *out, size_t n)
{
    if (d->prop[0]) {
        if (Beu_ResolveRef(fs, pack_dir, d->prop, BEU_REF_FILE, out, n)) return 1;
        return Beu_ResolveRef(fs, pack_dir, d->prop, BEU_REF_PROP, out, n);
    }
    return Beu_ResolveRef(fs, pack_dir, item_name, BEU_REF_PROP, out, n);
}

/* ---- rules ---- */

int BeuItem_CanPickup(const BeuItemDef *d, const BeuPickView *v, double scale)
{
    int rx = (int)(d->range_x * scale), rz = (int)(d->range_z * scale);
    int dx = v->dx < 0 ? -v->dx : v->dx, dz = v->dz < 0 ? -v->dz : v->dz;
    if (!v->hero_can_take || !v->item_grounded) return 0;
    if (dx > rx || dz > rz) return 0;
    switch (d->pickup) {
    case BEU_PICK_AUTO: return 1;
    case BEU_PICK_BUTTON: return v->hero_grounded && v->button_pressed;
    default: return v->hero_grounded;
    }
}

void BeuGear_Init(BeuGear *g)
{
    memset(g, 0, sizeof *g);
    BeuGear_Clear(g);
}

void BeuGear_Clear(BeuGear *g)
{
    g->kind = -1;
    g->id = 0;
    g->type = BEU_WEAPON_NONE;
    g->durability = 0;
    g->infinite = 0;
    g->statebase = -1;
    g->break_state = -1;
}

void BeuItem_Take(const BeuItemDef *d, int kind, int default_id, int dur, BeuGear *g, BeuTake *out)
{
    memset(out, 0, sizeof *out);
    out->dropped_kind = -1;
    out->enter_state = -1;
    out->life_add = d->life;
    out->power_add = d->power;
    out->score_add = d->score;
    out->lives_add = d->lives;
    g->score += d->score;
    g->lives += d->lives;
    if (g->lives > 99) g->lives = 99;
    if (!d->has_weapon) return;
    if (g->kind >= 0) {                     /* swap: what was held goes back on the floor */
        out->dropped_kind = g->kind;
        out->dropped_durability = g->infinite ? 0 : g->durability;
    }
    g->kind = kind;
    g->id = d->w_id > 0 ? d->w_id : default_id;
    g->type = d->w_type;
    g->infinite = d->w_durability == 0;
    g->durability = g->infinite ? 0 : (dur >= 0 ? dur : d->w_durability);
    if (!g->infinite && g->durability < 1) g->durability = 1;
    g->statebase = d->w_statebase;
    g->break_state = d->w_break_state;
    out->took_weapon = 1;
    out->enter_state = d->w_statebase;
}

int BeuGear_Wear(BeuGear *g, int n)
{
    if (g->kind < 0 || g->infinite || n <= 0) return 0;
    g->durability -= n;
    if (g->durability > 0) return 0;
    BeuGear_Clear(g);
    return 1;
}

int BeuGear_Release(BeuGear *g, int *kind, int *durability)
{
    if (g->kind < 0) return 0;
    *kind = g->kind;
    *durability = g->infinite ? 0 : g->durability;
    BeuGear_Clear(g);
    return 1;
}

/* ---- the world ---- */

#define BLINK_TICKS 90

void BeuWorld_Init(BeuWorld *w, unsigned seed)
{
    memset(w, 0, sizeof *w);
    w->rng = seed ? seed : 1u;
}

int BeuWorld_AddSlot(BeuWorld *w, int type, int kind)
{
    BeuWorldSlot *s;
    if (w->slot_count >= BEU_WORLD_SLOTS) return -1;
    s = &w->slot[w->slot_count];
    memset(s, 0, sizeof *s);
    s->type = type;
    s->kind = kind;
    s->durability = -1;
    s->drop_kind = -1;
    return w->slot_count++;
}

int BeuWorld_Acquire(BeuWorld *w, int type, int kind)
{
    int i, oldest = -1;
    for (i = 0; i < w->slot_count; ++i) {
        const BeuWorldSlot *s = &w->slot[i];
        if (s->type != type || s->kind != kind) continue;
        if (s->state == BEU_WS_FREE) return i;
        if (type == 0 && (oldest < 0 || s->age > w->slot[oldest].age) && s->state == BEU_WS_ITEM) oldest = i;
    }
    return oldest;                          /* props never recycle: -1 */
}

void BeuWorld_Release(BeuWorld *w, int slot)
{
    BeuWorldSlot *s;
    if (slot < 0 || slot >= w->slot_count) return;
    s = &w->slot[slot];
    s->state = BEU_WS_FREE;
    s->age = 0;
    s->lifetime = 0;
    s->owner = 0;
    s->broken_ticks = 0;
    s->durability = -1;
    s->drop_kind = -1;
    s->drop_chance = 0;
}

int BeuWorld_Tick(BeuWorld *w, int *expired, int max)
{
    int i, n = 0;
    for (i = 0; i < w->slot_count; ++i) {
        BeuWorldSlot *s = &w->slot[i];
        if (s->state == BEU_WS_FREE) continue;
        s->age++;
        if (s->type == 0 && s->state == BEU_WS_ITEM && s->lifetime > 0 && s->age >= s->lifetime) {
            if (n < max) expired[n] = i;
            ++n;
            BeuWorld_Release(w, i);
        }
    }
    return n < max ? n : max;
}

int BeuWorld_Blinking(const BeuWorldSlot *s)
{
    return s->state == BEU_WS_ITEM && s->lifetime > 0 && s->lifetime - s->age <= BLINK_TICKS && ((s->age / 4) & 1);
}

int BeuWorld_Roll(BeuWorld *w, int chance)
{
    unsigned r;
    if (chance <= 0) return 0;
    w->rng = w->rng * 1103515245u + 12345u;
    r = (w->rng >> 16) & 0x7FFF;
    return (int)(r % 100u) < chance;
}
