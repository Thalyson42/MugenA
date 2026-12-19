/* Capture / restore / hash of the fight state, see online_state.h. */
#include "mugen.h"
#include "online_state.h"
#include "afterimage_frame.h"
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
    Wput(w, a->data, KaDataBytes(a));
}

/* Restores into the live array: keeps its identity (the owner points to it). The blocks are only
 * re-allocated when the capacity differs (KeyedArray_Grow was called since); then *old_base / *bytes
 * tell where the saved elements lived, so pointers into them can be moved. */
static int KaLoad(R *r, KeyedArray *a, const unsigned char **old_base, size_t *bytes)
{
    uint32_t present = Ru32(r);
    const void *h;
    KeyedArray saved;
    const void *sl, *dt;

    *old_base = NULL; *bytes = 0;
    if (r->err) return r->err;
    if (!present) return ONLINE_STATE_OK;
    if (a == NULL) { r->err = ONLINE_STATE_MISMATCH; return r->err; }
    h = Rget(r, sizeof(*a));
    if (h == NULL) return r->err;
    memcpy(&saved, h, sizeof(saved)); /* packed snapshot may be unaligned */
    if (saved.capacity < 0 || saved.elem_size <= 0 || saved.elem_size != a->elem_size) { r->err = ONLINE_STATE_CORRUPT; return r->err; }
    sl = Rget(r, KaSlotBytes(&saved));
    dt = Rget(r, KaDataBytes(&saved));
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
    memcpy(a->data, dt, KaDataBytes(&saved));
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

size_t OnlineState_Reserve(void)
{
    GameVars *g = g_game;
    size_t n = 64, i;

    for (i = 0; i < RANGE_COUNT; i++) n += g_ranges[i].to - g_ranges[i].from;
    n += 16 * sizeof(int) + sizeof(g_palFx) + sizeof(s_screen->palgroup_masks);
    KeyedArray *pool = g->afterimages;
    for (int k = 0; pool && k < pool->capacity; ++k) {
        if (pool->slots[k].used)
            n += sizeof(AfterImage) + sizeof(AfterImageFrame) * Trail(pool, k)->max_length;
    }
    for (i = 0; i <= (size_t)g->player_slots && i < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        if (p == NULL) { n += 8; continue; }
        n += sizeof(Player) + sizeof(AnimState) + 64;
        n += 2 * ((size_t)g->player_slots + 1) * sizeof(int);
        if (p->targets) n += sizeof(KeyedArray) + 4 * (sizeof(KeyedArraySlot) + sizeof(TargetEntry)) * 8;
        if (ProjList(p)) {
            int cap = g->player_projectile_max > 0 ? g->player_projectile_max : 8;
            n += sizeof(KeyedArray) + (size_t)(cap + 1) * (sizeof(KeyedArraySlot) + sizeof(Projectile));
        }
    }
    if (g->explods != NULL) n += 16 + (size_t)g->explods->capacity * (sizeof(SysDrawItem) + sizeof(AnimState));
    return n + n / 4;
}

int OnlineState_Save(void *buf, size_t cap)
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
        KaSave(&w, p->targets);
        KaSave(&w, ProjList(p));
    }
    if (g->explods == NULL) {
        Wu32(&w, 0);
    } else {
        SysDrawList *l = g->explods;
        Wu32(&w, (uint32_t)l->capacity + 1);
        Wu32(&w, (uint32_t)l->count);
        Wput(&w, l->items, (size_t)l->capacity * sizeof(SysDrawItem));
        for (i = 0; i < (size_t)l->capacity; i++) Wput(&w, l->items[i].anim, sizeof(AnimState));
    }
    Wu32(&w, MAGIC);
    return w.err;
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
            KaLoad(&r, p->targets, &ob, &nb);
            KaLoad(&r, ProjList(p), &ob, &nb);
            if (!r.err) FixProjectiles(ProjList(p), ob, nb);
        }
    }
    if (!r.err) {
        uint32_t cap = Ru32(&r);
        SysDrawList *l = g->explods;
        if (!r.err && cap == 0) {
            if (l != NULL) r.err = ONLINE_STATE_MISMATCH;
        } else if (!r.err) {
            if (l == NULL || (uint32_t)l->capacity + 1 != cap) {
                r.err = ONLINE_STATE_MISMATCH;
            } else {
                /* Keep live slot ownership. Online removal retains the private
                 * SpriteSet, but an earlier offline match may have released it. */
                l->count = (int)Ru32(&r);
                for (i = 0; i < (size_t)l->capacity && !r.err; i++) {
                    SysDrawItem *item = &l->items[i];
                    SpriteSet *owned = item->sprites;
                    AnimState *anim = item->anim;
                    ReadInto(&r, item, sizeof(*item));
                    item->sprites = owned;
                    item->anim = anim;
                }
                for (i = 0; i < (size_t)l->capacity && !r.err; i++)
                    ReadInto(&r, l->items[i].anim, sizeof(AnimState));
            }
        }
    }
    if (!r.err && Ru32(&r) != MAGIC) r.err = ONLINE_STATE_CORRUPT;
    return r.err;
}

/* ---------------------------------------------------------------- hash */

typedef struct { uint32_t h; } Hs;
static void H(Hs *s, const void *d, size_t n)
{
    const uint8_t *b = (const uint8_t *)d;
    while (n--) { s->h ^= *b++; s->h *= 16777619u; }
}
#ifdef ONLINE_STATE_DEBUG
#include <stdio.h>
#define DBGH(s, label) printf("    hash %s %08x\n", label, (s)->h)
#else
#define DBGH(s, label) ((void)0)
#endif
#define HV(s, v) do { __typeof__(v) t_ = (v); H(s, &t_, sizeof(t_)); } while (0)

static void HashProjectile(Hs *s, const Projectile *pr)
{
    HV(s, pr->id); HV(s, pr->state); HV(s, pr->team_side); HV(s, pr->hits); HV(s, pr->ticks); HV(s, pr->time);
    HV(s, pr->hitpause_time); HV(s, pr->miss_time); HV(s, pr->facing); HV(s, pr->removetime);
    HV(s, pr->pos.x); HV(s, pr->pos.y); HV(s, pr->vel.x); HV(s, pr->vel.y); HV(s, pr->accel.x); HV(s, pr->accel.y);
    HV(s, pr->anim.action); HV(s, pr->anim.elem_index); HV(s, pr->anim.time); HV(s, pr->anim.ticks);
}

/* All active main players. Preserve the exact IEEE-754 bits of coordinates.
 * Object identity, allocation, animations and script pointers stay local. */
enum { PLAYER_WORDS = 12 };

static int MainFighters(const GameVars *g)
{
    /* Symmetric online teams use consecutive slots, starting at P1. */
    int n = 0;
    while (n < MUGEN_MAIN_PLAYERS && n < g->player_slots &&
           g->players[n+1] && g->players[n+1]->active) ++n;
    return n;
}

int OnlineState_Export(void *user, uint32_t *words, int capacity)
{
    (void)user;
    GameVars *g = g_game;
    int players = MainFighters(g);
    int size = 5 + players * PLAYER_WORDS;
    if (players < 2 || capacity < size || g->match_rng > UINT32_MAX || g->session_rng > UINT32_MAX) return 0;
    words[0] = g->frames;
    words[1] = g->round_no;
    words[2] = g->match_rng;
    words[3] = g->session_rng;
    words[4] = g->round_time;
    for (int i = 0; i < players; ++i) {
        Player *p = g->players[i + 1];
        if (!p || !p->active) return 0;
        uint32_t *w = words + 5 + i * PLAYER_WORDS;
        w[0] = p->id;
        w[1] = p->state_no;
        w[2] = p->life;
        w[3] = p->power;
        double motion[] = { p->pos.x, p->pos.y, p->vel.x, p->vel.y };
        for (int k = 0; k < 4; ++k) {
            uint64_t bits;
            memcpy(&bits, &motion[k], sizeof(bits));
            w[4 + 2*k] = (uint32_t)bits;
            w[5 + 2*k] = (uint32_t)(bits >> 32);
        }
    }
    return size;
}

int OnlineState_Import(void *user, const uint32_t *words, int count)
{
    (void)user;
    GameVars *g = g_game;
    double motion[MUGEN_MAIN_PLAYERS][4];
    int players = MainFighters(g);
    if (players < 2 || count != 5 + players * PLAYER_WORDS || words[0] != g->frames || words[1] != (uint32_t)g->round_no ||
        words[2] >= 0x7fffffffu || words[3] >= 0x7fffffffu ||
        (int32_t)words[4] < -1 || ((int32_t)words[4] == -1) != (g->round_time == -1)) return 0;
    for (int i = 0; i < players; ++i) {
        Player *p = g->players[i + 1];
        const uint32_t *w = words + 5 + i * PLAYER_WORDS;
        if (!p || !p->active || w[0] != (uint32_t)p->id || w[1] != (uint32_t)p->state_no ||
            (int32_t)w[2] < 0 || (int32_t)w[2] > p->life_max ||
            (int32_t)w[3] < 0 || (int32_t)w[3] > p->power_max) return 0;
        for (int k = 0; k < 4; ++k) {
            uint64_t bits = w[4 + 2*k] | ((uint64_t)w[5 + 2*k] << 32);
            memcpy(&motion[i][k], &bits, sizeof(bits));
            if (!isfinite(motion[i][k]) || fabs(motion[i][k]) > 1000000.0) return 0;
        }
    }
    g->match_rng = words[2];
    g->session_rng = words[3];
    g->round_time = (int32_t)words[4];
    for (int i = 0; i < players; ++i) {
        Player *p = g->players[i + 1];
        const uint32_t *w = words + 5 + i * PLAYER_WORDS;
        p->life = (int32_t)w[2];
        p->power = (int32_t)w[3];
        p->pos.x = motion[i][0];
        p->pos.y = motion[i][1];
        p->vel.x = motion[i][2];
        p->vel.y = motion[i][3];
    }
    return 1;
}

uint32_t OnlineState_Hash(void)
{
    GameVars *g = g_game;
    Hs s;
    int i, k;

    s.h = 2166136261u;
    HV(&s, g->frames); HV(&s, g->round_no); HV(&s, g->round_state); HV(&s, g->round_state_time); HV(&s, g->round_time);
    HV(&s, g->round_ticks); HV(&s, g->round_winner); HV(&s, g->win_type); HV(&s, g->rounds_won[0]); HV(&s, g->rounds_won[1]);
    HV(&s, g->draws); HV(&s, g->match_rng); HV(&s, g->session_rng); HV(&s, g->slow_counter); HV(&s, g->pause_kind);
    for (k = 0; k < 2; k++) { HV(&s, g->pauses[k][6]); HV(&s, g->pauses[k][5]); }
    HV(&s, g->camera_x); HV(&s, g->camera_y); HV(&s, g->screen_left); HV(&s, g->screen_right); HV(&s, g->camera_zoom);
    HV(&s, g->hitdef_serial); HV(&s, g->player_id_next);
    for (k = 0; k < 2; k++) { HV(&s, g->combo[k].hits); HV(&s, g->combo[k].timer); }
    DBGH(&s, "game");
    for (i = 0; i <= g->player_slots && i < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        KeyedArray *pl;
        if (p == NULL || !p->active) { int z = 0; HV(&s, z); continue; }
        HV(&s, p->id); HV(&s, p->index); HV(&s, p->life); HV(&s, p->power); HV(&s, p->facing);
        HV(&s, p->pos.x); HV(&s, p->pos.y); HV(&s, p->vel.x); HV(&s, p->vel.y);
        HV(&s, p->state_no); HV(&s, p->prev_state_no); HV(&s, p->state_time); HV(&s, p->statetype); HV(&s, p->movetype);
        HV(&s, p->physics); HV(&s, p->ctrl); HV(&s, p->hitpause_time); HV(&s, p->alive); HV(&s, p->ko_time);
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
    DBGH(&s, "end");
    return s.h;
}
