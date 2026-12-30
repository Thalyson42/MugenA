/* Capture / restore / hash of the fight state, see online_state.h. */
#include "mugen.h"
#include "online_state.h"
#include "afterimage_frame.h"
#include "helper_record.h"
#include <stddef.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAGIC 0x4F53544Eu   /* "NTSO" */

/* GameVars ranges that belong to the fight: [first field, end of last field). */
typedef struct { size_t from, to; } Range;
#define RANGE(a, b) { offsetof(GameVars, a), offsetof(GameVars, b) + sizeof(((GameVars *)0)->b) }
static const Range g_ranges[] = {
    RANGE(bg_palfx_def, palgroup_200_palfx),            /* PalFX definitions of the stage / screen */
    RANGE(frames, frames),
    RANGE(teams, match_members),
    RANGE(draw_offset_y, stage_zoffset),
    RANGE(fade, fade),  /* Round_RunState waits for the intro fade to finish */
    RANGE(round_reset_pending, round_reset_pending),
    RANGE(session_rng, session_rng_mul),
    RANGE(camera_offset_x, envshake),                    /* camera, zoom, shake, EnvShake */
    RANGE(envcolor_under, envcolor_time),
    RANGE(players_active, players_active),
    RANGE(players_first, players_last),
    RANGE(hit_players, hitdef_serial),                   /* hit list, ids, player_tick, input / hit enables */
    RANGE(assert_intro, assert_nofg),
    RANGE(pause_kind, combo),                            /* pauses, rounds, slow motion, win state, match RNG, combos */
};
#define RANGE_COUNT (sizeof(g_ranges) / sizeof(g_ranges[0]))

static const OnlineModeHooks *s_mode;
void OnlineState_SetModeHooks(const OnlineModeHooks *hooks) { s_mode = hooks; }
static int ModeOn(void) { return s_mode != NULL && s_mode->active != NULL && s_mode->active(); }

static ScreenLoop *s_screen;
void OnlineState_SetScreen(ScreenLoop *screen) { s_screen = screen; }

/* ---------------------------------------------------------------- writer / reader */

typedef struct { uint8_t *p; size_t cap, used; int err; } W;
typedef struct { const uint8_t *p; size_t len, pos; int err; } R;

static void Wput(W *w, const void *d, size_t n)
{
    if (w->err) return;
    if (w->used + n > w->cap) { w->err = ONLINE_STATE_OVERFLOW; return; }
    memcpy(w->p + w->used, d, n);
    w->used += n;
}
static void Wu32(W *w, uint32_t v) { Wput(w, &v, 4); }
static const void *Rget(R *r, size_t n)
{
    const void *d;
    if (r->err) return NULL;
    if (r->pos + n > r->len) { r->err = ONLINE_STATE_CORRUPT; return NULL; }
    d = r->p + r->pos;
    r->pos += n;
    return d;
}
static uint32_t Ru32(R *r) { const void *d = Rget(r, 4); uint32_t v = 0; if (d) memcpy(&v, d, 4); return v; }

/* ---------------------------------------------------------------- keyed arrays */

static size_t KaSlotBytes(const KeyedArray *a) { return (size_t)(a->capacity + 1) * sizeof(KeyedArraySlot); }
static size_t KaDataBytes(const KeyedArray *a) { return (size_t)a->capacity * (size_t)a->elem_size; }

static void KaSave(W *w, const KeyedArray *a)
{
    if (a == NULL) { Wu32(w, 0); return; }
    Wu32(w, 1);
    Wput(w, a, sizeof(*a));
    Wput(w, a->slots, KaSlotBytes(a));
    for (int i = 0, remaining = a->count; i < a->capacity && remaining > 0; ++i)
        if (a->slots[i].used) {
            Wput(w, a->data + (size_t)i * a->elem_size, a->elem_size);
            --remaining;
        }
}

/* Restores into the live array: keeps its identity (the owner points to it). The blocks are only
 * re-allocated when the capacity differs (KeyedArray_Grow was called since); then *old_base / *bytes
 * tell where the saved elements lived, so pointers into them can be moved. */
static int KaLoad(R *r, KeyedArray *a, const unsigned char **old_base, size_t *bytes)
{
    uint32_t present = Ru32(r);
    const void *h;
    KeyedArray saved;
    const void *sl;

    *old_base = NULL; *bytes = 0;
    if (r->err) return r->err;
    if (!present) { if (a) r->err = ONLINE_STATE_MISMATCH; return r->err; }
    if (a == NULL) { r->err = ONLINE_STATE_MISMATCH; return r->err; }
    h = Rget(r, sizeof(*a));
    if (h == NULL) return r->err;
    memcpy(&saved, h, sizeof(saved)); /* packed snapshot may be unaligned */
    if (saved.capacity < 0 || saved.elem_size <= 0 || saved.elem_size != a->elem_size) { r->err = ONLINE_STATE_CORRUPT; return r->err; }
    sl = Rget(r, KaSlotBytes(&saved));
    if (r->err) return r->err;
    *old_base = saved.data;
    *bytes = KaDataBytes(&saved);
    if (saved.capacity != a->capacity) {
        KeyedArraySlot *slots = (KeyedArraySlot *)realloc(a->slots, KaSlotBytes(&saved));
        unsigned char *data;
        if (!slots) { r->err = ONLINE_STATE_CORRUPT; return r->err; }
        a->slots = slots;
        data = (unsigned char *)realloc(a->data, KaDataBytes(&saved) ? KaDataBytes(&saved) : 1);
        if (data == NULL) { r->err = ONLINE_STATE_CORRUPT; return r->err; }
        a->data = data;
    }
    memcpy(a->slots, sl, KaSlotBytes(&saved));
    for (int i = 0, remaining = saved.count; i < saved.capacity && remaining > 0; ++i) {
        if (!a->slots[i].used) continue;
        const void *item = Rget(r, saved.elem_size);
        if (!item) return r->err;
        memcpy(a->data + (size_t)i * a->elem_size, item, a->elem_size);
        --remaining;
    }
    saved.slots = a->slots;
    saved.data = a->data;
    *a = saved;
    return ONLINE_STATE_OK;
}

/* A pointer into the saved block (a projectile's own palette remap) follows the block to where it is now. */
static void Reloc(void **ptr, const unsigned char *old_base, size_t bytes, const unsigned char *new_base)
{
    uintptr_t offset = (uintptr_t)*ptr - (uintptr_t)old_base;
    if (old_base && offset < bytes) *ptr = (void *)(new_base + offset);
}

static void FixProjectiles(KeyedArray *a, const unsigned char *old_base, size_t bytes)
{
    int i;
    if (a == NULL || old_base == NULL || old_base == a->data) return;
    for (i = 0; i < a->capacity; i++) {
        if (a->slots[i].used) {
            Projectile *pr = (Projectile *)(a->data + (size_t)i * (size_t)a->elem_size);
            Reloc((void **)&pr->palfx, old_base, bytes, a->data);
            Reloc((void **)&pr->remap, old_base, bytes, a->data);
            if (pr->afterimage) pr->afterimage->anim = &pr->anim;
        }
    }
}

static KeyedArray *ProjList(Player *p)
{
    ProjectileList *pl = (ProjectileList *)p->projectiles;
    return pl != NULL ? pl->list : NULL;
}

/* ---------------------------------------------------------------- save / load */

/* The engine allocates the trail pool once. Only the owners and the
 * contents of their rings change. Free slots reset both indices on reuse. */
static AfterImage *Trail(KeyedArray *pool, int i)
{
    return (AfterImage *)(pool->data + (size_t)i * pool->elem_size);
}

static void SaveVisuals(W *w, GameVars *g)
{
    KeyedArray *pool = g->afterimages;
    Wput(w, &g_palFx, sizeof(g_palFx));
    if (s_screen) Wput(w, s_screen->palgroup_masks, sizeof(s_screen->palgroup_masks));
    Wu32(w, pool ? pool->capacity : 0);
    for (int i = 0; pool && i < pool->capacity; ++i) {
        if (!pool->slots[i].used) continue;
        AfterImage *ai = Trail(pool, i);
        Wput(w, ai, sizeof(*ai));
        if (ai->anim) Wput(w, ai->frames, sizeof(AfterImageFrame) * ai->max_length);
    }
}

static void ReadInto(R *r, void *dst, size_t size)
{
    const void *data = Rget(r, size);
    if (data) memcpy(dst, data, size);
}

static void LoadVisuals(R *r, GameVars *g)
{
    KeyedArray *pool = g->afterimages;
    /* PalGroups_Build binds the group effects to Player and GameVars
     * fields already in the snapshot. Keep renderer serial allocation monotonic. */
    ReadInto(r, &g_palFx, sizeof(g_palFx));
    if (s_screen) ReadInto(r, s_screen->palgroup_masks, sizeof(s_screen->palgroup_masks));
    uint32_t capacity = Ru32(r);
    if (r->err) return;
    if (capacity != (uint32_t)(pool ? pool->capacity : 0)) {
        r->err = ONLINE_STATE_MISMATCH;
        return;
    }
    for (int i = 0; pool && i < pool->capacity && !r->err; ++i) {
        if (!pool->slots[i].used) continue;
        AfterImage *ai = Trail(pool, i);
        AfterImage saved;
        ReadInto(r, &saved, sizeof(saved));
        if (r->err) return;
        if (saved.frames != ai->frames || saved.max_length != ai->max_length) {
            r->err = ONLINE_STATE_MISMATCH;
            return;
        }
        *ai = saved;
        if (ai->anim) ReadInto(r, ai->frames, sizeof(AfterImageFrame) * ai->max_length);
    }
}

static void SaveDrawList(W *w, const SysDrawList *list)
{
    Wu32(w, list ? (uint32_t)list->capacity + 1 : 0);
    if (!list) return;
    Wu32(w, list->count);
    for (int i = 0; i < list->capacity; ++i) {
        const SysDrawItem *item = &list->items[i];
        Wu32(w, item->used != 0);
        if (!item->used) continue;
        Wput(w, item, sizeof(*item));
        Wput(w, item->anim, sizeof(AnimState));
    }
}

static void LoadDrawList(R *r, SysDrawList *list)
{
    uint32_t cap = Ru32(r);
    if (r->err) return;
    if (cap != (list ? (uint32_t)list->capacity + 1 : 0)) {
        r->err = ONLINE_STATE_MISMATCH;
        return;
    }
    if (!list) return;
    list->count = (int)Ru32(r);
    for (int i = 0; i < list->capacity && !r->err; ++i) {
        SysDrawItem *item = &list->items[i];
        if (!Ru32(r)) {
            item->used = 0;
            continue;
        }
        /* Keep the slot's local allocations even when an Explod was removed. */
        SpriteSet *sprites = item->sprites;
        AnimState *anim = item->anim;
        ReadInto(r, item, sizeof(*item));
        item->sprites = sprites;
        item->anim = anim;
        ReadInto(r, anim, sizeof(*anim));
    }
}

/* Background assets and layout live for the match. Only playback and controller
 * state are rewound; render caches and GPU resources retain their live ownership. */
#define BG_RUNTIME_FROM offsetof(BgElem, enabled)
#define BG_RUNTIME_SIZE (offsetof(BgElem, anim) - BG_RUNTIME_FROM)

static void SaveBackground(W *w, const Bg *bg)
{
    Wu32(w, bg != NULL);
    if (!bg) return;
    Wput(w, &bg->ticks, sizeof(bg->ticks));
    Wu32(w, bg->ctrl_count);
    for (int i = 0; i < bg->ctrl_count; ++i) Wu32(w, bg->ctrls[i].timer);
    KeyedArray *a = bg->elems;
    Wu32(w, a ? a->capacity : 0);
    for (int i = 0; a && i < a->capacity; ++i) {
        Wu32(w, a->slots[i].used);
        if (!a->slots[i].used) continue;
        BgElem *e = (BgElem *)(a->data + (size_t)i * a->elem_size);
        Wput(w, (char *)e + BG_RUNTIME_FROM, BG_RUNTIME_SIZE);
        Wput(w, &e->action, sizeof(e->action));
        Wu32(w, e->anim != NULL);
        if (e->anim) Wput(w, e->anim, sizeof(*e->anim));
    }
}

static void LoadBackground(R *r, Bg *bg)
{
    if (Ru32(r) != (uint32_t)(bg != NULL)) { r->err = ONLINE_STATE_MISMATCH; return; }
    if (!bg || r->err) return;
    ReadInto(r, &bg->ticks, sizeof(bg->ticks));
    if (Ru32(r) != (uint32_t)bg->ctrl_count) { r->err = ONLINE_STATE_MISMATCH; return; }
    for (int i = 0; i < bg->ctrl_count; ++i) bg->ctrls[i].timer = (int)Ru32(r);
    KeyedArray *a = bg->elems;
    if (Ru32(r) != (uint32_t)(a ? a->capacity : 0)) { r->err = ONLINE_STATE_MISMATCH; return; }
    for (int i = 0; a && i < a->capacity && !r->err; ++i) {
        if (Ru32(r) != (uint32_t)a->slots[i].used) { r->err = ONLINE_STATE_MISMATCH; return; }
        if (!a->slots[i].used) continue;
        BgElem *e = (BgElem *)(a->data + (size_t)i * a->elem_size);
        ReadInto(r, (char *)e + BG_RUNTIME_FROM, BG_RUNTIME_SIZE);
        ReadInto(r, &e->action, sizeof(e->action));
        if (Ru32(r) != (uint32_t)(e->anim != NULL)) { r->err = ONLINE_STATE_MISMATCH; return; }
        if (e->anim) ReadInto(r, e->anim, sizeof(*e->anim));
    }
}

/* glTF playback also runs during Stage_UpdateBgCamera. Float channels can
 * animate materials/lights outside the node array; preserve those targets too. */
static void SaveModel(W *w)
{
    Model *m = g_stage3d.model;
    Wu32(w, m != NULL);
    if (!m) return;
    Wu32(w, g_stage3d.time);
    Wu32(w, m->anim_count); Wu32(w, m->node_count);
    for (int i = 0; i < m->anim_count; ++i) {
        ModelAnim *a = &m->anims[i];
        Wput(w, &a->time, sizeof(a->time)); Wu32(w, a->loop); Wu32(w, a->enabled);
        for (int k = 0; k < a->channel_count; ++k) {
            ModelChannel *c = &a->channels[k];
            if (c->path == MODEL_PATH_FLOATS) Wput(w, c->target, c->comps * sizeof(float));
        }
    }
    for (int i = 0; i < m->node_count; ++i) {
        ModelNode *n = &m->nodes[i];
        Wput(w, n, sizeof(*n));
        if (n->anim_weights) Wput(w, n->anim_weights, n->weight_count * sizeof(float));
    }
}

static void LoadModel(R *r)
{
    Model *m = g_stage3d.model;
    if (Ru32(r) != (uint32_t)(m != NULL)) { r->err = ONLINE_STATE_MISMATCH; return; }
    if (!m || r->err) return;
    g_stage3d.time = (int)Ru32(r);
    uint32_t anims = Ru32(r), nodes = Ru32(r);
    if (anims != (uint32_t)m->anim_count || nodes != (uint32_t)m->node_count) { r->err = ONLINE_STATE_MISMATCH; return; }
    for (int i = 0; i < m->anim_count; ++i) {
        ModelAnim *a = &m->anims[i];
        ReadInto(r, &a->time, sizeof(a->time)); a->loop = (int)Ru32(r); a->enabled = (int)Ru32(r);
        for (int k = 0; k < a->channel_count; ++k) {
            ModelChannel *c = &a->channels[k];
            if (c->path == MODEL_PATH_FLOATS) ReadInto(r, c->target, c->comps * sizeof(float));
        }
    }
    for (int i = 0; i < m->node_count && !r->err; ++i) {
        ModelNode *n = &m->nodes[i];
        ReadInto(r, n, sizeof(*n));
        if (n->anim_weights) ReadInto(r, n->anim_weights, n->weight_count * sizeof(float));
        n->changed = 1;
    }
    /* Morph buffers may still contain a later predicted pose. */
    for (int i = 0; i < m->prim_count; ++i) m->prims[i].applied_count = -1;
}

static size_t KaReserve(const KeyedArray *a)
{
    return 4 + (a ? sizeof(*a) + KaSlotBytes(a) + KaDataBytes(a) : 0);
}

size_t OnlineState_Reserve(void)
{
    GameVars *g = g_game;
    size_t n = 64, i;

    if (ModeOn()) n += 16 + s_mode->size();
    for (i = 0; i < RANGE_COUNT; i++) n += g_ranges[i].to - g_ranges[i].from;
    Bg *bg = g->stage_bg;
    if (bg) n += 16 + bg->ctrl_count * 4 + (bg->elems ? bg->elems->capacity : 0) *
        (12 + BG_RUNTIME_SIZE + sizeof(AnimState));
    Model *m = g_stage3d.model;
    if (m) {
        n += 16 + m->anim_count * 12;
        for (int j = 0; j < m->anim_count; ++j)
            for (int k = 0; k < m->anims[j].channel_count; ++k) {
                ModelChannel *c = &m->anims[j].channels[k];
                if (c->path == MODEL_PATH_FLOATS) n += c->comps * sizeof(float);
            }
        for (int j = 0; j < m->node_count; ++j)
            n += sizeof(ModelNode) + m->nodes[j].weight_count * sizeof(float);
    }
    n += 16 * sizeof(int) + sizeof(g_palFx) + sizeof(s_screen->palgroup_masks);
    KeyedArray *pool = g->afterimages;
    for (int k = 0; pool && k < pool->capacity; ++k) {
        if (pool->slots[k].used)
            n += sizeof(AfterImage) + sizeof(AfterImageFrame) * Trail(pool, k)->max_length;
    }
    for (i = 0; i <= (size_t)g->player_slots && i < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        if (p == NULL) { n += 8; continue; }
        n += sizeof(Player) + sizeof(AnimState) + sizeof(ProjectileList) + 64;
        n += 2 * ((size_t)g->player_slots + 1) * sizeof(int);
        n += KaReserve(p->ai_data.tables[0]) + KaReserve(p->ai_data.tables[1]);
        if (p->targets) {
            int cap = p->targets->capacity > 32 ? p->targets->capacity : 32;
            n += sizeof(KeyedArray) + (size_t)(cap + 1) * (sizeof(KeyedArraySlot) + sizeof(TargetEntry));
        }
        if (ProjList(p)) {
            int cap = g->player_projectile_max > 0 ? g->player_projectile_max : 8;
            if (cap < ProjList(p)->capacity) cap = ProjList(p)->capacity;
            n += sizeof(KeyedArray) + (size_t)(cap + 1) * (sizeof(KeyedArraySlot) + sizeof(Projectile));
        }
    }
    if (g->explods != NULL) n += 16 + (size_t)g->explods->capacity * (4 + sizeof(SysDrawItem) + sizeof(AnimState));
    if (g->sysexplods != NULL) n += 16 + (size_t)g->sysexplods->capacity * (4 + sizeof(SysDrawItem) + sizeof(AnimState));
    n += KaReserve(g->anims ? g->anims->list : NULL);
    return n + n / 4;
}

int OnlineState_SaveSized(void *buf, size_t cap, size_t *written)
{
    GameVars *g = g_game;
    W w;
    size_t i;
    int slots = g->player_slots;

    w.p = (uint8_t *)buf; w.cap = cap; w.used = 0; w.err = 0;
    Wu32(&w, MAGIC);
    Wu32(&w, (uint32_t)slots);
    for (i = 0; i < RANGE_COUNT; i++) Wput(&w, (const uint8_t *)g + g_ranges[i].from, g_ranges[i].to - g_ranges[i].from);
    if (s_screen != NULL) {
        int sc[5] = { s_screen->done, s_screen->fade_out, s_screen->fade_ticks, s_screen->ticks, s_screen->idle_ticks };
        Wput(&w, sc, sizeof(sc));
    }
    Wu32(&w, (uint32_t)g_nokoLatch);
    Wu32(&w, (uint32_t)g_helperCreatedFlag);
    SaveVisuals(&w, g);
    SaveBackground(&w, g->stage_bg);
    SaveModel(&w);
    for (i = 0; i <= (size_t)slots && i < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        if (p == NULL) { Wu32(&w, 0); continue; }
        Wu32(&w, 1);
        Wput(&w, p, sizeof(Player));
        /* These arrays are separate allocations. A predicted collision must
         * not leave its HitDef serial on the target after rollback. */
        size_t hit_bytes = ((size_t)slots + 1) * sizeof(int);
        if (p->hit_ids) Wput(&w, p->hit_ids, hit_bytes);
        if (p->hit_pending) Wput(&w, p->hit_pending, hit_bytes);
        Wu32(&w, p->anim != NULL);
        if (p->anim) Wput(&w, p->anim, sizeof(AnimState));
        if (p->projectiles) Wput(&w, p->projectiles, sizeof(ProjectileList));
        KaSave(&w, p->targets);
        KaSave(&w, ProjList(p));
        for (int t = 0; t < 2; ++t) KaSave(&w, p->ai_data.tables[t]);
    }
    SaveDrawList(&w, g->explods);
    SaveDrawList(&w, g->sysexplods);
    KaSave(&w, g->anims ? g->anims->list : NULL);
    /* The mode's block: a flag, and when set the length and the bytes. */
    Wu32(&w, ModeOn());
    if (ModeOn() && !w.err) {
        size_t n = 0;
        if (w.used + 4 > w.cap) w.err = ONLINE_STATE_OVERFLOW;
        else if (s_mode->save(w.p + w.used + 4, w.cap - w.used - 4, &n) != 0) w.err = ONLINE_STATE_OVERFLOW;
        else { uint32_t len = (uint32_t)n; memcpy(w.p + w.used, &len, 4); w.used += 4 + n; }
    }
    Wu32(&w, MAGIC);
    if (written) *written = w.err ? 0 : w.used;
    return w.err;
}

int OnlineState_Save(void *buf, size_t cap)
{
    return OnlineState_SaveSized(buf, cap, NULL);
}

int OnlineState_Load(const void *buf, size_t len)
{
    GameVars *g = g_game;
    R r;
    size_t i;
    int slots;

    r.p = (const uint8_t *)buf; r.len = len; r.pos = 0; r.err = 0;
    if (Ru32(&r) != MAGIC) return ONLINE_STATE_CORRUPT;
    slots = (int)Ru32(&r);
    if (r.err) return r.err;
    if (slots != g->player_slots) return ONLINE_STATE_MISMATCH;
    for (i = 0; i < RANGE_COUNT; i++) {
        size_t n = g_ranges[i].to - g_ranges[i].from;
        const void *d = Rget(&r, n);
        if (d == NULL) return r.err;
        memcpy((uint8_t *)g + g_ranges[i].from, d, n);
    }
    if (s_screen != NULL) {
        int sc[5];
        ReadInto(&r, sc, sizeof(sc));
        if (r.err) return r.err;
        s_screen->done = sc[0]; s_screen->fade_out = sc[1]; s_screen->fade_ticks = sc[2]; s_screen->ticks = sc[3]; s_screen->idle_ticks = sc[4];
    }
    g_nokoLatch = (int)Ru32(&r);
    g_helperCreatedFlag = (int)Ru32(&r);
    LoadVisuals(&r, g);
    LoadBackground(&r, g->stage_bg);
    LoadModel(&r);
    for (i = 0; i <= (size_t)slots && i < MUGEN_PLAYERS_ARRAY && !r.err; i++) {
        Player *p = g->players[i];
        uint32_t present = Ru32(&r);
        const void *d;
        if (r.err) break;
        if (!present) { if (p != NULL) r.err = ONLINE_STATE_MISMATCH; continue; }
        if (p == NULL) { r.err = ONLINE_STATE_MISMATCH; break; }
        d = Rget(&r, sizeof(Player));
        if (d == NULL) break;
        memcpy(p, d, sizeof(Player));       /* pointers to match-long objects are restored as they were */
        size_t hit_bytes = ((size_t)slots + 1) * sizeof(int);
        if (p->hit_ids) {
            d = Rget(&r, hit_bytes);
            if (!d) break;
            memcpy(p->hit_ids, d, hit_bytes);
        }
        if (p->hit_pending) {
            d = Rget(&r, hit_bytes);
            if (!d) break;
            memcpy(p->hit_pending, d, hit_bytes);
        }
        if (Ru32(&r)) {
            d = Rget(&r, sizeof(AnimState));
            if (d && p->anim) memcpy(p->anim, d, sizeof(AnimState));
        }
        {
            const unsigned char *ob; size_t nb;
            if (p->projectiles) ReadInto(&r, p->projectiles, sizeof(ProjectileList));
            KaLoad(&r, p->targets, &ob, &nb);
            KaLoad(&r, ProjList(p), &ob, &nb);
            if (!r.err) FixProjectiles(ProjList(p), ob, nb);
            const unsigned char *bases[2]; size_t sizes[2];
            for (int t = 0; t < 2; ++t) KaLoad(&r, p->ai_data.tables[t], &bases[t], &sizes[t]);
            if (!r.err) {
                AiMove **refs[52] = { &p->ai_state.move, &p->ai_state.current };
                for (int c = 0; c < 50; ++c) refs[c + 2] = &p->ai_state.candidates[c];
                for (int c = 0; c < 52; ++c) {
                    for (int t = 0; t < 2; ++t) {
                        KeyedArray *a = p->ai_data.tables[t];
                        if (a && bases[t] && (uintptr_t)*refs[c] - (uintptr_t)bases[t] < sizes[t]) {
                            Reloc((void **)refs[c], bases[t], sizes[t], a->data);
                            break;
                        }
                    }
                }
            }
        }
    }
    LoadDrawList(&r, g->explods);
    LoadDrawList(&r, g->sysexplods);
    {
        const unsigned char *ob; size_t nb;
        KaLoad(&r, g->anims ? g->anims->list : NULL, &ob, &nb);
    }
    {
        uint32_t has = Ru32(&r);
        if (!r.err && has != (uint32_t)ModeOn()) r.err = ONLINE_STATE_MISMATCH;
        if (!r.err && has) {
            uint32_t len = Ru32(&r);
            const void *d = r.err ? NULL : Rget(&r, len);
            if (d == NULL) { if (!r.err) r.err = ONLINE_STATE_CORRUPT; }
            else if (s_mode->load(d, len, 0) != 0 || s_mode->load(d, len, 1) != 0) r.err = ONLINE_STATE_CORRUPT;
        }
    }
    if (!r.err && Ru32(&r) != MAGIC) r.err = ONLINE_STATE_CORRUPT;
    return r.err;
}

/* ---------------------------------------------------------------- hash */

typedef struct { uint32_t h; } Hs;
/* Four bytes per multiply (the byte-wise FNV it replaces spent most of a 4v4 frame's hashing time on the
 * multiplier's latency). Words are read little-endian so every supported device agrees. */
static inline void H(Hs *s, const void *d, size_t n)
{
    const uint8_t *b = (const uint8_t *)d;
    uint32_t h = s->h;
    for (; n >= 4; n -= 4, b += 4) {
        uint32_t w = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
        h = (h ^ w) * 0x9E3779B1u;
        h ^= h >> 15;
    }
    for (; n; --n, ++b) { h ^= *b; h *= 16777619u; }
    s->h = h;
}
#ifdef ONLINE_STATE_DEBUG
#include <stdio.h>
#define DBGH(s, label) printf("    hash %s %08x\n", label, (s)->h)
#else
#define DBGH(s, label) ((void)0)
#endif
#define HV(s, v) do { __typeof__(v) t_ = (v); H(s, &t_, sizeof(t_)); } while (0)

static void HashMember(Hs *s, const TeamMember *m)
{
    HV(s, m->mode); HV(s, m->simul_mode); HV(s, m->count);
    for (int i = 0; i < m->count && i < 4; ++i) {
        const TeamSlot *slot = &m->slots[i];
        /* select.def order is local; the handshake verifies character content. */
        HV(s, slot->player); HV(s, slot->pal); HV(s, slot->side); HV(s, slot->ai);
    }
}

static void HashAi(Hs *s, const Player *p)
{
    const AiState *a = &p->ai_state;
    H(s, a, offsetof(AiState, move));
    HV(s, a->move ? a->move->state_no : -1);
    HV(s, a->move_statetype); HV(s, a->move_started);
    HV(s, a->current ? a->current->state_no : -1);
    HV(s, a->threat_owner ? a->threat_owner->id : -1);
    H(s, &a->threat, sizeof(a->threat));
    HV(s, a->threat_valid); HV(s, a->threat_ticks); HV(s, a->no_threat_ticks);
    HV(s, a->cooldown); HV(s, a->guard_crouch); HV(s, a->candidate_count);
    for (int i = 0; i < a->candidate_count && i < 50; ++i) HV(s, a->candidates[i] ? a->candidates[i]->state_no : -1);
    HV(s, a->msg_count); HV(s, a->state_msg_sent);
    for (int i = 0; i < a->msg_count && i < 10; ++i) {
        HV(s, a->msgs[i].from ? a->msgs[i].from->id : -1);
        HV(s, a->msgs[i].type); HV(s, a->msgs[i].value);
    }
    H(s, &p->ai_record, sizeof(p->ai_record));
}

static void HashProjectile(Hs *s, const Projectile *pr)
{
    HV(s, pr->id); HV(s, pr->state); HV(s, pr->team_side); HV(s, pr->hits); HV(s, pr->ticks); HV(s, pr->time);
    HV(s, pr->hitpause_time); HV(s, pr->miss_time); HV(s, pr->facing); HV(s, pr->removetime);
    HV(s, pr->pos.x); HV(s, pr->pos.y); HV(s, pr->vel.x); HV(s, pr->vel.y); HV(s, pr->accel.x); HV(s, pr->accel.y);
    HV(s, pr->anim.action); HV(s, pr->anim.elem_index); HV(s, pr->anim.time); HV(s, pr->anim.ticks);
}

/* Host correction can repair values for objects that both peers rebuilt
 * during replay. Require matching local identity, state and animation links.
 * Validate the entire stream before mutating any object. */
typedef struct RecoveryValues {
    uint32_t *out;
    const uint32_t *in;
    int count, pos, apply, error;
} RecoveryValues;

static uint32_t RecoveryWord(RecoveryValues *v, uint32_t value)
{
    if (v->error || v->pos >= v->count) {
        v->error = 1;
        return 0;
    }
    int i = v->pos++;
    if (v->out) v->out[i] = value;
    return v->in ? v->in[i] : value;
}

#define REC_MATCH(value) do { if (RecoveryWord(v, (uint32_t)(value)) != (uint32_t)(value)) v->error = 1; } while (0)
#define REC_INT(value) do { int32_t next_ = (int32_t)RecoveryWord(v, (uint32_t)(value)); \
    if (v->apply) (value) = next_; } while (0)
#define REC_RANGE(value, lo, hi) do { int32_t next_ = (int32_t)RecoveryWord(v, (uint32_t)(value)); \
    if (next_ < (lo) || next_ > (hi)) v->error = 1; else if (v->apply) (value) = next_; } while (0)

static void RecoveryDouble(RecoveryValues *v, double *value)
{
    uint64_t bits;
    memcpy(&bits, value, sizeof(bits));
    uint32_t lo = RecoveryWord(v, (uint32_t)bits);
    uint32_t hi = RecoveryWord(v, (uint32_t)(bits >> 32));
    bits = lo | ((uint64_t)hi << 32);
    double next;
    memcpy(&next, &bits, sizeof(next));
    if (!isfinite(next) || fabs(next) > 1000000.0) v->error = 1;
    else if (v->apply) *value = next;
}

static void RecoveryFloat(RecoveryValues *v, float *value)
{
    uint32_t bits;
    memcpy(&bits, value, sizeof(bits));
    bits = RecoveryWord(v, bits);
    float next;
    memcpy(&next, &bits, sizeof(next));
    if (!isfinite(next)) v->error = 1;
    else if (v->apply) *value = next;
}

static void RecoveryAnim(RecoveryValues *v, AnimState *a)
{
    REC_MATCH(a->action); REC_MATCH(a->elem_index);
    REC_INT(a->time); REC_INT(a->ticks);
}

static void RecoveryProjectile(RecoveryValues *v, Projectile *p)
{
    REC_MATCH(p->id); REC_MATCH(p->state); REC_MATCH(p->team_side);
    REC_INT(p->hits); REC_INT(p->time); REC_INT(p->ticks);
    REC_INT(p->hitpause_time); REC_INT(p->miss_time); REC_INT(p->removetime);
    REC_MATCH(p->facing);
    RecoveryDouble(v, &p->pos.x); RecoveryDouble(v, &p->pos.y);
    RecoveryDouble(v, &p->vel.x); RecoveryDouble(v, &p->vel.y);
    RecoveryDouble(v, &p->accel.x); RecoveryDouble(v, &p->accel.y);
    RecoveryAnim(v, &p->anim);
}

/* Use one bitmap per 32 entries, then only the nonzero hit serials. */
static void RecoveryHits(RecoveryValues *v, int *table, int count)
{
    REC_MATCH(table != NULL);
    if (!table) return;
    for (int first = 0; first < count && !v->error; first += 32) {
        int n = count - first < 32 ? count - first : 32;
        uint32_t mask = 0;
        if (!v->in)
            for (int i = 0; i < n; ++i)
                if (table[first+i]) mask |= 1u << i;
        mask = RecoveryWord(v, mask);
        if (n < 32 && mask >> n) v->error = 1;
        for (int i = 0; i < n && !v->error; ++i) {
            if (mask & (1u << i)) {
                REC_INT(table[first+i]);
            } else if (v->apply) {
                table[first+i] = 0;
            }
        }
    }
}

static void RecoveryPlayer(RecoveryValues *v, Player *p, int slots)
{
    REC_MATCH(p->id); REC_MATCH(p->state_no); REC_MATCH(p->prev_state_no);
    REC_MATCH(p->facing); REC_MATCH(p->alive);
    REC_RANGE(p->life, 0, p->life_max);
    REC_RANGE(p->power, 0, p->power_max);
    RecoveryDouble(v, &p->pos.x); RecoveryDouble(v, &p->pos.y);
    RecoveryDouble(v, &p->vel.x); RecoveryDouble(v, &p->vel.y);
    if (ModeOn()) { RecoveryDouble(v, &p->pos.z); RecoveryDouble(v, &p->vel.z); }
    REC_INT(p->state_time); REC_INT(p->hitpause_time); REC_INT(p->move_contact);
    REC_INT(p->pause_movetime[0]); REC_INT(p->pause_movetime[1]);
    REC_INT(p->gethit_damage); REC_INT(p->gethit_hitcount);
    REC_INT(p->gethit_shaketime); REC_INT(p->gethit_hittime);
    REC_INT(p->gethit_fall);
    RecoveryFloat(v, &p->gethit_vel_x); RecoveryFloat(v, &p->gethit_vel_y);
    REC_INT(p->ko_time); REC_INT(p->nohit_time);
    REC_INT(p->hitby_attr); REC_INT(p->nothitby_attr);
    REC_MATCH(p->statetype); REC_MATCH(p->movetype); REC_MATCH(p->physics);
    REC_MATCH(p->ctrl);
    REC_MATCH(p->anim != NULL);
    if (p->anim) RecoveryAnim(v, p->anim);
    for (int i = 0; i < PLAYER_VAR_COUNT && !v->error; ++i) REC_INT(p->var[i]);
    for (int i = 0; i < PLAYER_FVAR_COUNT && !v->error; ++i) RecoveryFloat(v, &p->fvar[i]);
    for (int i = 0; i < 5 && !v->error; ++i) {
        REC_INT(p->sysvar[i]); RecoveryFloat(v, &p->sysfvar[i]);
    }
    /* Hit tables are usually sparse. Differences in the hit serial itself
     * indicate a different event history and require local replay. */
    RecoveryHits(v, p->hit_ids, slots + 1);
    RecoveryHits(v, p->hit_pending, slots + 1);
    KeyedArray *a = ProjList(p);
    REC_MATCH(a ? a->count : 0);
    for (int i = 0; a && i < a->capacity && !v->error; ++i) {
        if (!a->slots[i].used) continue;
        REC_MATCH(i); REC_MATCH(a->slots[i].serial);
        RecoveryProjectile(v, (Projectile *)(a->data + (size_t)i * a->elem_size));
    }
}

static void RecoveryBackground(RecoveryValues *v, Bg *bg)
{
    REC_MATCH(bg != NULL);
    if (!bg || v->error) return;
    REC_RANGE(bg->ticks, 0, INT32_MAX);
    REC_MATCH(bg->ctrl_count);
    for (int i = 0; i < bg->ctrl_count && !v->error; ++i) REC_INT(bg->ctrls[i].timer);
    KeyedArray *layers = bg->elems;
    REC_MATCH(layers ? layers->count : 0);
    for (int i = 0; layers && i < layers->capacity && !v->error; ++i) {
        if (!layers->slots[i].used) continue;
        BgElem *e = (BgElem *)(layers->data + (size_t)i * layers->elem_size);
        REC_MATCH(i); REC_MATCH(e->id); REC_MATCH(e->action);
        REC_MATCH(e->anim != NULL);
        REC_INT(e->enabled); REC_INT(e->visible);
        RecoveryFloat(v, &e->pos_x); RecoveryFloat(v, &e->pos_y);
        RecoveryFloat(v, &e->vel_x); RecoveryFloat(v, &e->vel_y);
        RecoveryFloat(v, &e->sinx_amp); RecoveryFloat(v, &e->siny_amp);
        RecoveryFloat(v, &e->sinx_period); RecoveryFloat(v, &e->siny_period);
        RecoveryFloat(v, &e->sinx_offset); RecoveryFloat(v, &e->siny_offset);
        RecoveryFloat(v, &e->sinx_time); RecoveryFloat(v, &e->siny_time);
        if (e->anim) RecoveryAnim(v, e->anim);
    }
}

static void RecoveryExplods(RecoveryValues *v, SysDrawList *list)
{
    REC_MATCH(list ? list->count : 0);
    for (int i = 0; list && i < list->capacity && !v->error; ++i) {
        SysDrawItem *e = &list->items[i];
        if (!e->used) continue;
        REC_MATCH(i); REC_MATCH(e->kind); REC_MATCH(e->owner_id); REC_MATCH(e->id);
        RecoveryDouble(v, &e->pos.x); RecoveryDouble(v, &e->pos.y);
        RecoveryDouble(v, &e->vel.x); RecoveryDouble(v, &e->vel.y);
        RecoveryDouble(v, &e->accel.x); RecoveryDouble(v, &e->accel.y);
        REC_INT(e->started); REC_INT(e->time); REC_INT(e->bindtime);
        REC_INT(e->pause_movetime[0]); REC_INT(e->pause_movetime[1]);
        REC_MATCH(e->anim != NULL);
        if (e->anim) RecoveryAnim(v, e->anim);
    }
}

/* Structural part of a host correction: which helper slots are alive and what they are. A helper that exists
 * only on one device is created or removed before the values are compared, so object identity can differ. */
typedef struct HelperPlan {
    unsigned char host[MUGEN_PLAYERS_ARRAY];
    HelperRecord rec[MUGEN_PLAYERS_ARRAY];
} HelperPlan;

static void RecoveryHelperRecord(RecoveryValues *v, HelperRecord *r)
{
    int *f[] = {&r->parent, &r->id, &r->helper_id, &r->helper_player, &r->pal_no, &r->team_side, &r->ownpal,
                &r->no_keyctrl, &r->state_no, &r->prev_state_no, &r->facing, &r->alive, &r->statetype,
                &r->movetype, &r->physics, &r->ctrl, &r->anim_action, &r->anim_elem, &r->ground_back,
                &r->ground_front, &r->air_back, &r->air_front, &r->height, &r->proj_doscale, &r->head_pos[0],
                &r->head_pos[1], &r->mid_pos[0], &r->mid_pos[1], &r->shadowoffset};
    for (size_t i = 0; i < sizeof(f) / sizeof(f[0]); ++i) *f[i] = (int32_t)RecoveryWord(v, (uint32_t)*f[i]);
    uint32_t bits;
    memcpy(&bits, &r->xscale, 4); bits = RecoveryWord(v, bits); memcpy(&r->xscale, &bits, 4);
    memcpy(&bits, &r->yscale, 4); bits = RecoveryWord(v, bits); memcpy(&r->yscale, &bits, 4);
    for (int i = 0; i < HELPER_RECORD_NAME_WORDS; ++i) {
        memcpy(&bits, r->name + i * 4, 4); bits = RecoveryWord(v, bits); memcpy(r->name + i * 4, &bits, 4);
    }
    r->name[sizeof(r->name) - 1] = '\0';
    if (!isfinite(r->xscale) || !isfinite(r->yscale) || r->parent < 0 || r->parent >= MUGEN_PLAYERS_ARRAY ||
        r->state_no < 0 || r->anim_action < 0 || r->anim_elem < 0) v->error = 1;
}

static void RecoveryManifest(RecoveryValues *v, HelperPlan *plan)
{
    GameVars *g = g_game;
    for (int i = MUGEN_FIRST_HELPER; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY && !v->error; ++i) {
        Player *h = g->players[i];
        int local = h && h->active;
        HelperRecord r;
        if (local) Helper_Describe(h, &r); else memset(&r, 0, sizeof(r));
        int host = (int)RecoveryWord(v, (uint32_t)local);
        if (host > 1) { v->error = 1; break; }
        if (host) RecoveryHelperRecord(v, &r);
        if (plan) { plan->host[i] = (unsigned char)host; plan->rec[i] = r; }
    }
}

/* Creates the helpers only the host has and removes the ones only this device has. */
static int ApplyHelperPlan(const HelperPlan *plan)
{
    GameVars *g = g_game;
    int pending = 0, progress = 1;
    for (int i = MUGEN_FIRST_HELPER; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY; ++i) {
        Player *h = g->players[i];
        int local = h && h->active;
        if (plan->host[i] && !local && g->players[i] == NULL) return 0;
        if (local && !plan->host[i]) Helper_Remove(h, 0, 1);
        else if (local && plan->host[i] && h->id != plan->rec[i].id) return 0;
    }
    for (int i = MUGEN_FIRST_HELPER; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY; ++i)
        if (plan->host[i] && !(g->players[i] && g->players[i]->active)) ++pending;
    while (pending > 0 && progress) {      /* parents first: a helper can be the parent of another */
        progress = 0;
        for (int i = MUGEN_FIRST_HELPER; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY; ++i) {
            if (!plan->host[i] || (g->players[i] && g->players[i]->active)) continue;
            Player *parent = g->players[plan->rec[i].parent];
            if (!parent || !parent->active || plan->rec[i].parent == i) continue;
            if (!Helper_Materialize(parent, i, &plan->rec[i])) return 0;
            --pending; progress = 1;
        }
    }
    return pending == 0;
}

#define RECOVERY_MODE_MAX 24576u    /* bytes of mode state a resync can carry */

/* The mode's bytes as words: a flag, the byte length, then the bytes packed four to a word (the last one zero padded). The
 * checking pass (apply = 0) only validates; the applying pass loads. */
static void RecoveryMode(RecoveryValues *v)
{
    static uint8_t bytes[RECOVERY_MODE_MAX];
    int on = ModeOn();
    REC_MATCH(on);
    if (!on || v->error) return;
    size_t n = 0;
    if (v->out != NULL) {
        if (s_mode->size() > sizeof(bytes) || s_mode->save(bytes, sizeof(bytes), &n) != 0) { v->error = 1; return; }
    }
    uint32_t len = RecoveryWord(v, (uint32_t)n);
    if (v->error || len > sizeof(bytes)) { v->error = 1; return; }
    n = len;
    for (size_t i = 0; i < n; i += 4) {
        uint32_t w = 0;
        if (v->out != NULL) for (size_t k = 0; k < 4 && i + k < n; ++k) w |= (uint32_t)bytes[i + k] << (8 * k);
        w = RecoveryWord(v, w);
        if (v->in != NULL) for (size_t k = 0; k < 4 && i + k < n; ++k) bytes[i + k] = (uint8_t)(w >> (8 * k));
    }
    if (v->error) return;
    if (v->in != NULL && s_mode->load(bytes, n, v->apply) != 0) v->error = 1;
}

static int RecoveryWalk(RecoveryValues *v)
{
    GameVars *g = g_game;
    RecoveryManifest(v, NULL);
    REC_MATCH(g->frames); REC_MATCH(g->round_no); REC_MATCH(g->round_state);
    REC_MATCH(g->player_slots); REC_MATCH(g->hitdef_serial); REC_INT(g->player_id_next);
    REC_RANGE(g->match_rng, 0, 0x7ffffffe);
    REC_RANGE(g->session_rng, 0, 0x7ffffffe);
    REC_RANGE(g->round_time, g->round_time == -1 ? -1 : 0, g->round_time == -1 ? -1 : INT32_MAX);
    REC_RANGE(g->round_state_time, 0, INT32_MAX);
    REC_RANGE(g->round_ticks, 0, INT32_MAX);
    for (int i = 0; i < 2; ++i) {
        REC_INT(g->combo[i].hits); REC_INT(g->combo[i].timer);
    }
    RecoveryBackground(v, g->stage_bg);
    int bodies = 0;
    for (int i = 1; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY && !v->error; ++i) {
        Player *p = g->players[i];
        int active = p && p->active;
        REC_MATCH(active);
        if (!active || v->error) continue;
        RecoveryPlayer(v, p, g->player_slots);
        ++bodies;
    }
    RecoveryExplods(v, g->explods);
    RecoveryMode(v);
    return !v->error && bodies >= 2;
}

int OnlineState_Export(void *user, uint32_t *words, int capacity)
{
    (void)user;
    RecoveryValues v = {.out = words, .count = capacity};
    return RecoveryWalk(&v) ? v.pos : 0;
}

int OnlineState_Import(void *user, const uint32_t *words, int count)
{
    (void)user;
    static HelperPlan plan;
    RecoveryValues m = {.in = words, .count = count};
    memset(&plan, 0, sizeof(plan));
    RecoveryManifest(&m, &plan);
    if (m.error || !ApplyHelperPlan(&plan)) return 0;
    RecoveryValues v = {.in = words, .count = count};
    if (!RecoveryWalk(&v) || v.pos != count) return 0;
    v.pos = 0;
    v.apply = 1;
    return RecoveryWalk(&v);
}

#undef REC_MATCH
#undef REC_INT
#undef REC_RANGE

uint32_t OnlineState_Hash(void)
{
    GameVars *g = g_game;
    Hs s;
    int i, k;

    int mode = ModeOn();
    s.h = 2166136261u;
    HV(&s, g->frames); HV(&s, g->round_no); HV(&s, g->round_state); HV(&s, g->round_state_time); HV(&s, g->round_time);
    HV(&s, g->round_ticks); HV(&s, g->round_winner); HV(&s, g->win_type); HV(&s, g->rounds_won[0]); HV(&s, g->rounds_won[1]);
    HV(&s, g->draws); HV(&s, g->match_rng); HV(&s, g->session_rng); HV(&s, g->slow_counter); HV(&s, g->pause_kind);
    for (k = 0; k < 2; k++) { HV(&s, g->pauses[k][6]); HV(&s, g->pauses[k][5]); }
    HV(&s, g->camera_x); HV(&s, g->camera_y); HV(&s, g->screen_left); HV(&s, g->screen_right); HV(&s, g->camera_zoom);
    for (int t = 0; t < 2; ++t) {
        const TeamSel *team = &g->teams[t];
        HV(&s, team->cur_member); HV(&s, team->member_count); HV(&s, team->char_count);
        for (int m = 0; m < team->member_count && m < 4; ++m) HashMember(&s, &team->members[m]);
        H(&s, team->member_data, sizeof(team->member_data));
        H(&s, &team->recovery_base, sizeof(*team) - offsetof(TeamSel, recovery_base));
        HashMember(&s, &g->match_members[t]);
    }
    HV(&s, g->draw_offset_y);
    /* Do not hash background draw coordinates, textures, mapped colours or GPU caches. */
    Bg *bg = g->stage_bg;
    if (bg) {
        HV(&s, bg->ticks);
        for (int c = 0; c < bg->ctrl_count; ++c) HV(&s, bg->ctrls[c].timer);
        KeyedArray *a = bg->elems;
        for (int c = 0; a && c < a->capacity; ++c) if (a->slots[c].used) {
            BgElem *e = (BgElem *)(a->data + (size_t)c * a->elem_size);
            H(&s, (char *)e + BG_RUNTIME_FROM, BG_RUNTIME_SIZE); HV(&s, e->action);
            if (e->anim) { HV(&s, e->anim->action); HV(&s, e->anim->elem_index); HV(&s, e->anim->time); HV(&s, e->anim->ticks); }
        }
    }
    HV(&s, g->hitdef_serial); HV(&s, g->player_id_next);
    for (k = 0; k < 2; k++) { HV(&s, g->combo[k].hits); HV(&s, g->combo[k].timer); }
    DBGH(&s, "game");
    for (i = 0; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        KeyedArray *pl;
        if (p == NULL || !p->active) { int z = 0; HV(&s, z); continue; }
        HV(&s, p->id); HV(&s, p->index); HV(&s, p->life); HV(&s, p->power); HV(&s, p->facing);
        HV(&s, p->pos.x); HV(&s, p->pos.y); HV(&s, p->vel.x); HV(&s, p->vel.y);
        if (mode) { HV(&s, p->pos.z); HV(&s, p->vel.z); }     /* depth only exists in the beat 'em up mode */
        HV(&s, p->state_no); HV(&s, p->prev_state_no); HV(&s, p->state_time); HV(&s, p->statetype); HV(&s, p->movetype);
        HV(&s, p->physics); HV(&s, p->ctrl); HV(&s, p->hitpause_time); HV(&s, p->alive); HV(&s, p->ko_time);
        HV(&s, p->pause_movetime[0]); HV(&s, p->pause_movetime[1]);
        HV(&s, p->nohit_time); HV(&s, p->hitby_attr); HV(&s, p->nothitby_attr); HV(&s, p->move_contact);
        HV(&s, p->gethit_damage); HV(&s, p->gethit_hitcount); HV(&s, p->gethit_shaketime); HV(&s, p->gethit_hittime);
        HV(&s, p->gethit_fall); HV(&s, p->gethit_vel_x); HV(&s, p->gethit_vel_y);
        for (k = 0; k < PLAYER_VAR_COUNT; k++) HV(&s, p->var[k]);
        for (k = 0; k < PLAYER_FVAR_COUNT; k++) HV(&s, p->fvar[k]);
        for (k = 0; k < 5; k++) { HV(&s, p->sysvar[k]); HV(&s, p->sysfvar[k]); }
        if (p->anim) { HV(&s, p->anim->action); HV(&s, p->anim->elem_index); HV(&s, p->anim->time); HV(&s, p->anim->ticks); }
        size_t hit_bytes = ((size_t)g->player_slots + 1) * sizeof(int);
        if (p->hit_ids) H(&s, p->hit_ids, hit_bytes);
        if (p->hit_pending) H(&s, p->hit_pending, hit_bytes);
        H(&s, p->sctrl_wait, sizeof(p->sctrl_wait));
        HashAi(&s, p);
        H(&s, p->ai_data.bounds, sizeof(p->ai_data.bounds));
        for (int t = 0; t < 2; ++t) {
            KeyedArray *a = p->ai_data.tables[t];
            HV(&s, a ? a->count : 0);
            for (int c = 0, seen = 0; a && c < a->capacity && seen < a->count; ++c) if (a->slots[c].used) {
                ++seen;
                HV(&s, a->slots[c].key1); HV(&s, a->slots[c].key2);
                H(&s, a->data + (size_t)c * a->elem_size, sizeof(AiMove));
            }
        }
        DBGH(&s, "player scalars");
        pl = ProjList(p);
        if (pl) {
            for (k = 0; k < pl->capacity; k++) {
                if (pl->slots[k].used) HashProjectile(&s, (const Projectile *)(pl->data + (size_t)k * (size_t)pl->elem_size));
            }
        }
        DBGH(&s, "projectiles");
        if (p->targets) {
            KeyedArray *t = p->targets;
            for (k = 0; k < t->capacity; k++) {
                if (t->slots[k].used) {
                    const TargetEntry *te = (const TargetEntry *)(t->data + (size_t)k * (size_t)t->elem_size);
                    HV(&s, te->player ? te->player->id : -1); HV(&s, te->juggle); HV(&s, te->hit_id); HV(&s, te->bind_time);
                }
            }
        }
    }
    if (g->explods != NULL) {
        SysDrawList *l = g->explods;
        for (i = 0; i < l->capacity; i++) {
            const SysDrawItem *e = &l->items[i];
            if (!e->used) continue;
            HV(&s, i); HV(&s, e->kind); HV(&s, e->owner_id); HV(&s, e->id); HV(&s, e->pos.x); HV(&s, e->pos.y);
            HV(&s, e->vel.x); HV(&s, e->vel.y); HV(&s, e->accel.x); HV(&s, e->accel.y); HV(&s, e->started);
            HV(&s, e->time); HV(&s, e->bindtime); HV(&s, e->pause_movetime[0]); HV(&s, e->pause_movetime[1]);
            if (e->anim) { HV(&s, e->anim->action); HV(&s, e->anim->elem_index); HV(&s, e->anim->time); HV(&s, e->anim->ticks); }
        }
    }
    if (mode) { uint32_t mh = s_mode->hash(); HV(&s, mh); }
    DBGH(&s, "end");
    return s.h;
}
