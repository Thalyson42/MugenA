#include "beu_director.h"
#include <string.h>

static int WavesLeft(const BeuDirector *d, const BeuLevel *lv)
{
    int i, n = 0;
    int number = lv->section[d->section].number;
    for (i = 0; i < lv->wave_count; ++i) if (lv->wave[i].section == number && !d->wave_fired[i]) ++n;
    return n;
}

static void EnterSection(BeuDirector *d, const BeuLevel *lv, int index)
{
    const BeuLvlSection *s = &lv->section[index];
    d->section = index;
    d->section_time = 0;
    d->lock = s->lock;
    d->has_bound = s->has_bound;
    d->bound_x0 = (int)s->bound_x0;
    d->bound_x1 = (int)s->bound_x1;
}

void BeuDirector_Init(BeuDirector *d, const BeuLevel *lv)
{
    memset(d, 0, sizeof *d);
    d->started = 1;
    if (lv->section_count > 0) EnterSection(d, lv, 0);
    else d->done = 1;
}

static void Push(BeuDirOut *out, int kind, const BeuLvlAction *a, const BeuLvlWave *w, const BeuLvlSpawn *sp, int n)
{
    BeuDirAction *x;
    if (out->action_count >= BEU_DIR_ACTIONS) { ++out->actions_dropped; return; }
    x = &out->action[out->action_count++];
    x->kind = kind;
    x->action = a;
    x->wave = w;
    x->spawn = sp;
    x->a = n;
    if (kind == BEU_ACT_SPAWN) out->spawn_requested += n;
}

static void ApplyAction(BeuDirector *d, const BeuLevel *lv, const BeuLvlAction *a, const BeuExprCtx *ctx, BeuDirOut *out)
{
    switch (a->kind) {
    case BEU_ACT_LOCK: d->lock = a->d[0] != 0; break;
    case BEU_ACT_BOUND: d->has_bound = 1; d->bound_x0 = (int)a->d[0]; d->bound_x1 = (int)a->d[1]; break;
    case BEU_ACT_SETVAR: d->var[(int)a->d[0] & (BEU_LEVEL_VARS - 1)] = BeuExpr_Eval(&a->expr, ctx); break;
    case BEU_ACT_ENDLEVEL: d->done = 1; break;
    case BEU_ACT_GAMEOVER: d->game_over = 1; break;
    case BEU_ACT_SPAWN: Push(out, BEU_ACT_SPAWN, a, NULL, NULL, (int)a->d[0]); break;
    default: Push(out, a->kind, a, NULL, NULL, 0); break;
    }
    (void)lv;
}

static void FireEvent(BeuDirector *d, const BeuLevel *lv, int index, const BeuExprCtx *ctx, BeuDirOut *out)
{
    const BeuLvlEvent *ev = &lv->event[index];
    int i;
    if (d->event_fired[index]) return;
    d->event_fired[index] = 1;
    for (i = 0; i < ev->action_count; ++i) ApplyAction(d, lv, &ev->action[i], ctx, out);
}

static void FillCtx(const BeuDirector *d, const BeuLevel *lv, const BeuDirIn *in, BeuExprCtx *c)
{
    memset(c, 0, sizeof *c);
    c->section_time = d->section_time;
    c->level_time = d->level_time;
    c->section = lv->section[d->section].number;
    c->waves_left = WavesLeft(d, lv);
    c->num_enemy = in->num_enemy;
    c->hero_count = in->hero_count;
    c->hero_x_max = in->hero_count > 0 ? in->hero_x_max : 0;
    c->hero_x_min = in->hero_count > 0 ? in->hero_x_min : 0;
    c->camera_x = in->camera_x;
    memcpy(c->var, d->var, sizeof c->var);
    c->named_enemies = in->named_enemies;
    c->user = in->user;
}

static void Publish(const BeuDirector *d, BeuDirOut *out)
{
    out->lock = d->lock;
    out->has_bound = d->has_bound;
    out->bound_x0 = d->bound_x0;
    out->bound_x1 = d->bound_x1;
    out->level_done = d->done;
    out->game_over = d->game_over;
}

void BeuDirector_Tick(BeuDirector *d, const BeuLevel *lv, const BeuDirIn *in, BeuDirOut *out)
{
    BeuExprCtx c;
    const BeuLvlSection *s;
    int i, number, cleared;

    memset(out, 0, sizeof *out);
    if (!d->started) BeuDirector_Init(d, lv);
    if (d->done || d->game_over || lv->section_count == 0) { Publish(d, out); return; }

    s = &lv->section[d->section];
    number = s->number;
    FillCtx(d, lv, in, &c);

    /* waves of this section: each starts once, when its condition is true (no condition = the first tick of the section) */
    for (i = 0; i < lv->wave_count; ++i) {
        const BeuLvlWave *w = &lv->wave[i];
        int j, go;
        if (w->section != number || d->wave_fired[i]) continue;
        go = w->has_when ? BeuExpr_Eval(&w->when, &c) != 0 : 1;
        if (!go) continue;
        d->wave_fired[i] = 1;
        for (j = 0; j < w->spawn_count; ++j) Push(out, BEU_ACT_SPAWN, NULL, w, &w->spawn[j], w->spawn[j].count);
        if (w->event[0]) {
            int ev = Beu_Level_FindEvent(lv, w->event);
            if (ev >= 0) FireEvent(d, lv, ev, &c, out);
        }
        c.waves_left = WavesLeft(d, lv);
        c.num_enemy = in->num_enemy + out->spawn_requested;
    }

    /* events with a condition */
    for (i = 0; i < lv->event_count; ++i) {
        const BeuLvlEvent *ev = &lv->event[i];
        if (d->event_fired[i] || !ev->has_when) continue;
        if (BeuExpr_Eval(&ev->when, &c)) { FireEvent(d, lv, i, &c, out); c.waves_left = WavesLeft(d, lv); c.num_enemy = in->num_enemy + out->spawn_requested; }
    }

    /* the section ends */
    if (d->done || d->game_over) { Publish(d, out); return; }
    if (s->has_clear) cleared = BeuExpr_Eval(&s->clear, &c) != 0;
    else if (s->lock) cleared = c.num_enemy == 0 && c.waves_left == 0;
    else cleared = in->hero_count > 0 && in->hero_x_max >= (int)s->bound_x1;
    if (cleared) {
        if (s->next == 0) d->done = 1;
        else {
            int ni = Beu_Level_FindSection(lv, s->next);
            if (ni < 0) d->done = 1;
            else { EnterSection(d, lv, ni); out->section_changed = 1; }
        }
    } else {
        d->section_time++;
    }
    d->level_time++;

    Publish(d, out);
    /* a level without scrollback never lets the camera go back */
    if (!lv->scrollback) {
        if (in->camera_x > d->cam_floor) d->cam_floor = in->camera_x;
        if (!out->has_bound) { out->has_bound = 1; out->bound_x0 = d->cam_floor; out->bound_x1 = 0x3fffffff; }
        else if (out->bound_x0 < d->cam_floor) out->bound_x0 = d->cam_floor < out->bound_x1 ? d->cam_floor : out->bound_x1 - 1;
    }
    out->go = !d->lock && !d->done && in->num_enemy + out->spawn_requested == 0 && WavesLeft(d, lv) == 0;
}
