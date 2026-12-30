/*
 * Host test of src/online_state.c (REAL engine structs: GameVars, Player, KeyedArray, Projectile) driven through
 * the rollback core: snapshots restore exactly (incl. arrays that grew and projectiles' self pointers) and a fight
 * with delayed remote inputs ends in the same state, frame by frame, as one without rollback.
 */
#include "mugen.h"
#include "online_state.h"
#include "afterimage_frame.h"
#include "rollback.h"
#include "helper_record.h"
#include "render/render_scale.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

GameVars *g_game;
PalFx g_palFx;
Stage3D g_stage3d;
/* BG controller/update code is real; artwork is replaced with a playback clock. */
int Anim_Step(AnimState *a) { a->ticks++; a->time++; return 1; }
int Anim_SetAction(AnimState *a, int action) { a->action = action; return 1; }
void Anim_Reset(AnimState *a) { a->ticks = a->time = 0; }
void Bg3D_Tick(const Bg *bg) { (void)bg; }

double g_gameCoord[4] = { 320.0, 240.0, 1.0, 1.0 };
int g_nokoLatch = 1;
int g_helperCreatedFlag;
unsigned char g_inputState[INPUT_CODE_COUNT];
static int online;
int Online_Active(void) { return online; }

static int g_helper_made, g_helper_removed;
static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

/* Structural recovery stubs: the real helper.c needs the whole expression engine; these keep its contract. */
void Helper_Describe(const Player *h, HelperRecord *r)
{
    memset(r, 0, sizeof(*r));
    r->parent = h->parent ? h->parent->index : 0; r->id = h->id; r->helper_id = h->helper_id;
    r->team_side = h->team_side; r->state_no = h->state_no; r->prev_state_no = h->prev_state_no;
    r->facing = h->facing; r->alive = h->alive; r->statetype = h->statetype; r->movetype = h->movetype;
    r->physics = h->physics; r->ctrl = h->ctrl; r->anim_action = h->anim->action; r->anim_elem = h->anim->elem_index;
    memcpy(r->name, h->name, sizeof(r->name));
}
Player *Helper_Materialize(Player *p, int index, const HelperRecord *r)
{
    Player *h = g_game->players[index];
    if (!h || h->active) return NULL;
    h->active = 1; h->helper = 1; h->parent = p; h->parent_id = p->id;
    h->id = r->id; h->helper_id = r->helper_id; h->team_side = r->team_side; h->state_no = r->state_no;
    h->prev_state_no = r->prev_state_no; h->facing = r->facing; h->alive = r->alive; h->statetype = r->statetype;
    h->movetype = r->movetype; h->physics = r->physics; h->ctrl = r->ctrl;
    h->anim->action = r->anim_action; h->anim->elem_index = r->anim_elem;
    memcpy(h->name, r->name, sizeof(h->name));
    g_helper_made++;
    return h;
}
void Helper_Remove(Player *p, int recursive, int remove_explods)
{
    (void)recursive; (void)remove_explods;
    p->active = 0;
    g_helper_removed++;
}

/* ---- a minimal KeyedArray: first free slot, grows by one element like the engine's (grow_step 1) ---- */
static KeyedArray *KaNew(int elem)
{
    KeyedArray *a = (KeyedArray *)calloc(1, sizeof(*a));
    a->elem_size = elem; a->grow_step = 1; a->capacity = 6; a->first = 0; a->last = -1;
    a->data = (unsigned char *)calloc(6, (size_t)elem);
    a->slots = (KeyedArraySlot *)calloc(7, sizeof(KeyedArraySlot));
    a->cache_size = KEYED_CACHE_SIZE;
    return a;
}
static void KaGrow(KeyedArray *a, int capacity)    /* like KeyedArray_Grow: the blocks move */
{
    int old = a->capacity;
    unsigned char *nd = (unsigned char *)malloc((size_t)capacity * (size_t)a->elem_size);
    KeyedArraySlot *ns = (KeyedArraySlot *)malloc((size_t)(capacity + 1) * sizeof(KeyedArraySlot));
    memcpy(nd, a->data, (size_t)old * (size_t)a->elem_size);
    memset(nd + (size_t)old * (size_t)a->elem_size, 0, (size_t)(capacity - old) * (size_t)a->elem_size);
    memcpy(ns, a->slots, (size_t)(old + 1) * sizeof(KeyedArraySlot));
    memset(&ns[old], 0, (size_t)(capacity - old + 1) * sizeof(KeyedArraySlot));
    free(a->data); free(a->slots);
    a->data = nd; a->slots = ns; a->capacity = capacity;
}
static void *KaAdd(KeyedArray *a)               /* NULL when full, like KeyedArray_Add returning -1 */
{
    int i;
    for (i = 0; i < a->capacity; i++) if (!a->slots[i].used) break;
    if (i == a->capacity) return NULL;
    a->slots[i].used = 1; a->slots[i].serial = a->serial++;
    a->count++;
    return a->data + (size_t)i * (size_t)a->elem_size;
}
static void KaDel(KeyedArray *a, int i) { a->slots[i].used = 0; a->count--; }

/* ---- a small fight over the real structs ---- */
static Player *mk(int idx, int side)
{
    Player *p = (Player *)calloc(1, sizeof(Player));
    ProjectileList *pl = (ProjectileList *)calloc(1, sizeof(*pl));
    p->index = idx; p->id = idx; p->team_side = side; p->active = 1; p->facing = side == 1 ? 1 : -1;
    p->pos.x = side == 1 ? -100 : 100; p->life = p->life_max = 1000;
    p->anim = (AnimState *)calloc(1, sizeof(AnimState));
    p->targets = KaNew(sizeof(TargetEntry));
    pl->list = KaNew(sizeof(Projectile));
    p->projectiles = pl;
    g_game->players[idx] = p;
    return p;
}

static SysDrawList *MkExplods(int n)
{
    SysDrawList *l = (SysDrawList *)calloc(1, sizeof(*l));
    int i;
    l->capacity = n; l->items = (SysDrawItem *)calloc((size_t)n, sizeof(SysDrawItem));
    for (i = 0; i < n; i++) { l->items[i].anim = (AnimState *)calloc(1, sizeof(AnimState)); l->items[i].sprites = (SpriteSet *)calloc(1, sizeof(SpriteSet)); l->items[i].palfx = NULL; l->items[i].remap = &l->items[i].remap_own; }
    return l;
}

enum { IN_L = 1, IN_R = 2, IN_SHOOT = 4, IN_HIT = 8 };

static void Fix(Projectile *pr) { pr->palfx = NULL; pr->remap = &pr->remap_own; }   /* as Projectile controller: own remap, no palfx */

static void Step(void *u, const RbInput in[2], int replay)
{
    GameVars *g = g_game;
    int i, k;
    (void)u; (void)replay;
    for (k = 0; k < g->explods->capacity; k++) {
        SysDrawItem *e = &g->explods->items[k];
        if (e->used) { e->pos.x += e->vel.x; e->started++; e->anim->ticks++; if (--e->time <= 0) { e->used = 0; g->explods->count--; } }
    }
    if (g->stage_bg) Bg_Tick(g->stage_bg);
    g->frames++;
    g->match_rng = g->match_rng * g->match_rng_mul % g->match_rng_mod;
    g->camera_x += 0.25f;
    g->round_time--;
    for (i = 1; i <= 2; i++) {
        Player *p = g->players[i];
        KeyedArray *pl = ((ProjectileList *)p->projectiles)->list;
        if (in[i - 1] & IN_L) p->pos.x -= 2.5;
        if (in[i - 1] & IN_R) p->pos.x += 2.5;
        p->var[(g->frames + i) % PLAYER_VAR_COUNT] += (int)(g->match_rng & 7);
        p->state_time++;
        p->anim->ticks++;
        if ((in[i - 1] & IN_SHOOT) && pl->count < 6) {
            Projectile *pr = (Projectile *)KaAdd(pl);
            if (pr == NULL) continue;
            memset(pr, 0, sizeof(*pr));
            Fix(pr);
            pr->id = (int)g->frames; pr->state = PROJ_STATE_LIVE; pr->pos.x = p->pos.x; pr->vel.x = p->facing * 4.0;
            pr->time = 0; pr->removetime = 40;
        }
        if (in[i - 1] & IN_HIT) {
            /* Same serial cannot connect twice, as in Players_CheckHits.
             * A predicted hit must be undone before replaying the attack. */
            Player *target = g->players[3 - i];
            int serial = 1 + (int)g->frames / 3;
            if (target->hit_ids[i] != serial) {
                target->hit_ids[i] = serial;
                target->life -= 7;
            }
            for (k = 0; k < g->explods->capacity; k++) if (!g->explods->items[k].used) {
                SysDrawItem *e = &g->explods->items[k];
                memset(&e->pos, 0, sizeof(e->pos)); e->used = 1; e->owner_id = i; e->id = (int)g->frames; e->pos.x = p->pos.x; e->vel.x = p->facing * 1.5; e->time = 12 + (int)(g->match_rng & 7); e->started = 0; e->anim->ticks = 0; g->explods->count++; break;
            }
            TargetEntry *t = (TargetEntry *)KaAdd(p->targets);
            if (t == NULL) continue;
            t->player = g->players[3 - i]; t->juggle = (int)(g->match_rng & 15); t->hit_id = (int)g->frames;
            if (p->targets->count > 3) { for (k = 0; k < p->targets->capacity; k++) if (p->targets->slots[k].used) { KaDel(p->targets, k); break; } }
        }
        for (k = 0; k < pl->capacity; k++) {
            if (pl->slots[k].used) {
                Projectile *pr = (Projectile *)(pl->data + (size_t)k * (size_t)pl->elem_size);
                pr->pos.x += pr->vel.x; pr->time++;
                if (pr->remap == &pr->remap_own) pr->hits++;       /* only counts while the self pointer is right */
                if (pr->time >= pr->removetime) KaDel(pl, k);
                else if (fabs(pr->pos.x - g->players[3 - i]->pos.x) < 6) { g->players[3 - i]->life -= 25; KaDel(pl, k); }
            }
        }
    }
    if (g->players[1]->life <= 0 || g->players[2]->life <= 0) { g->round_no++; g->players[1]->life = g->players[2]->life = 1000; }
}

static void Setup(void)
{
    int i;
    memset(g_game, 0, sizeof(GameVars));
    for (i = 0; i < 65; i++) g_game->players[i] = NULL;
    g_game->player_slots = 3;
    g_game->players_first = 1; g_game->players_last = 3;
    g_game->match_rng = 12345; g_game->match_rng_mul = 16807; g_game->match_rng_mod = 0x7FFFFFFF;
    g_game->player_projectile_max = 8;
    g_game->round_time = 5999;
    g_game->explods = MkExplods(6);
    mk(1, 1); mk(2, 2);
    for (i = 1; i <= 2; ++i) {
        g_game->players[i]->hit_ids = calloc(4, sizeof(int));
        g_game->players[i]->hit_pending = calloc(4, sizeof(int));
    }
    {   /* an inactive helper slot, as the engine has */
        Player *h = mk(3, 1);
        h->active = 0;
    }
}

static RbInput Script(int p, int32_t f)
{
    uint32_t x = (uint32_t)f / 5u * 2654435761u + (uint32_t)p * 40503u;
    RbInput in = 0;
    x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15;
    if ((x & 3) == 0) in |= IN_L; else if ((x & 3) == 1) in |= IN_R;
    if (((x >> 4) & 3) == 0) in |= IN_SHOOT;
    if (((x >> 7) & 7) == 0) in |= IN_HIT;
    return in;
}

static size_t g_cap;
static size_t SzCb(void *u) { (void)u; return g_cap; }
static int g_restore_bad;
static size_t SaveCb(void *u, void *b, size_t capacity)
{
    (void)u;
    size_t size;
    uint32_t hash = OnlineState_Hash();
    if (capacity < sizeof(hash) ||
        OnlineState_SaveSized(b, capacity - sizeof(hash), &size) != ONLINE_STATE_OK) return 0;
    memcpy((char *)b + size, &hash, sizeof(hash));
    return size + sizeof(hash);
}
static int LoadCb(void *u, const void *b, size_t size)
{
    (void)u;
    uint32_t hash;
    if (size < sizeof(hash) || OnlineState_Load(b, size - sizeof(hash)) != ONLINE_STATE_OK) return 0;
    memcpy(&hash, (const char *)b + size - sizeof(hash), sizeof(hash));
    if (hash != OnlineState_Hash()) g_restore_bad++;
    return 1;
}
static uint32_t HashCb(void *u) { (void)u; return OnlineState_Hash(); }

Console *g_console;
int g_outOfMemory;
static int commands, freed_sets;
int CmdTable_Exec(const char *line, CmdTable *table)
{
    (void)table;
    commands++;
    return !strcmp(line, "offline");
}
int SpriteSet_Free(SpriteSet *set)
{
    if (set) { freed_sets++; free(set); }
    return 1;
}

static void test_console_isolation(void)
{
    Console console = {0};
    void *lines[4];
    DynArray queue = {lines, sizeof(void *), 4, 0};
    console.pending = &queue;
    g_console = &console;
    Console_QueueCommand("lexec pending");
    CHECK(queue.count == 1);
    online = 1;
    console.lua_mode = 1;
    Console_QueueCommand("local_only()");
    CHECK(queue.count == 1);
    CHECK(Console_Tick() && Console_Tick() && commands == 0 && queue.count == 0);
    online = console.lua_mode = 0;
    Console_QueueCommand("offline");
    CHECK(Console_Tick() && commands == 1);
    g_console = NULL;
}

static void test_explod_reuse(void)
{
    Setup();
    online = 1;
    SysDrawList *list = g_game->explods;
    SysDrawItem *e = list->items;
    SpriteSet *owned = e->sprites;
    SpriteSet source = {0};
    SysDrawItem_Reset(e);
    list->count = 1;
    e->owner_id = 7;
    e->removeongethit = 1;
    e->draw_sprites = e->anim->sprites = &source;
    e->remap = &e->remap_own;
    e->remap_own.count = 1;
    e->remap_own.entries[0].dst_index = 12;
    e->palfx = &e->palfx_own;
    e->palfx_own.color = 123;
    size_t cap = OnlineState_Reserve();
    void *buf = malloc(cap);
    CHECK(OnlineState_Save(buf, cap) == ONLINE_STATE_OK);
    for (int mode = 0; mode < 4; ++mode) {
        if (mode == 0) Explods_RemoveOwner(list, 7, -1);
        if (mode == 1) Explods_RemoveOnHit(list, 7);
        if (mode == 2) SysDraw_Clear(list);
        if (mode == 3) SysDraw_Remove(0, list);
        CHECK(!list->count && !e->used && !e->draw_sprites && e->sprites == owned);
        SysDrawItem_Reset(e);
        list->count = 1;
        e->remap = &g_game->players[1]->remap_own;
        CHECK(OnlineState_Load(buf, cap) == ONLINE_STATE_OK);
        CHECK(e->used && list->count == 1 && e->sprites == owned && !freed_sets);
        CHECK(e->draw_sprites == &source && e->anim->sprites == &source);
        CHECK(e->remap == &e->remap_own && e->remap->entries[0].dst_index == 12);
        CHECK(e->palfx == &e->palfx_own && e->palfx->color == 123);
    }
    free(buf);
    online = 0;
    SysDraw_Clear(list);
    CHECK(freed_sets == 1 && !e->sprites);
    Explods_Free(list);
    CHECK(freed_sets == 6);
    g_game->explods = NULL;
}

static void test_roundtrip(void)
{
    static uint8_t buf[1 << 20];
    RbInput in[2];
    uint32_t h0, h1;
    int i;
    KeyedArray *pl;

    Setup();
    Bg bg = {.elems = KaNew(sizeof(BgElem))};
    g_game->stage_bg = &bg;
    ScreenLoop screen = {0};
    OnlineState_SetScreen(&screen);
    screen.palgroup_masks[2] = 17;
    g_palFx.add[1] = 72;
    g_game->afterimages = KaNew(sizeof(AfterImage));
    AfterImage *trail = KaAdd(g_game->afterimages);
    AfterImage *unused = KaAdd(g_game->afterimages);
    AfterImageFrame frames[AFTERIMAGE_FRAMES] = {0}, spare[AFTERIMAGE_FRAMES] = {0};
    trail->frames = frames;
    unused->frames = spare;
    unused->max_length = trail->max_length = AFTERIMAGE_FRAMES;
    g_cap = OnlineState_Reserve();
    CHECK(g_cap < sizeof(buf));
    in[0] = IN_SHOOT | IN_HIT; in[1] = IN_SHOOT;
    for (i = 0; i < 30; i++) Step(NULL, in, 0);
    g_game->players[1]->hit_pending[3] = 1;
    g_game->fade.ticks = 7;
    g_game->round_reset_pending = 1;
    pl = ((ProjectileList *)g_game->players[1]->projectiles)->list;
    int slot = 0;
    while (slot < pl->capacity && !pl->slots[slot].used) ++slot;
    CHECK(slot < pl->capacity);
    if (slot == pl->capacity) return;
    Projectile *shot = (Projectile *)(pl->data + (size_t)slot * pl->elem_size);
    shot->afterimage = trail;
    trail->anim = &shot->anim;
    trail->running = 1;
    trail->oldest = 58;
    trail->next = 1;
    frames[59].sprite = 125;
    frames[0].dp.x = -74;
    frames[0].palfx.add[2] = 42;
    g_game->explods->items[0].palfx_own.color = 99;
    h0 = OnlineState_Hash();
    uint32_t words[RB_RECOVERY_WORDS];
    Player *helper = g_game->players[3];
    static Player extras[6];
    int *old_hit_ids[2], *old_hit_pending[2];
    int hits[8][9] = {{0}}, pending[8][9] = {{0}};
    g_game->player_slots = 8;
    for (int i = 1; i <= 8; ++i) {
        if (i >= 3) {
            g_game->players[i] = &extras[i-3];
            extras[i-3] = *g_game->players[1];
            extras[i-3].id = i;
            extras[i-3].pos.x = i * 10;
            extras[i-3].projectiles = NULL;
        } else {
            old_hit_ids[i-1] = g_game->players[i]->hit_ids;
            old_hit_pending[i-1] = g_game->players[i]->hit_pending;
        }
        g_game->players[i]->hit_ids = hits[i-1];
        g_game->players[i]->hit_pending = pending[i-1];
    }
    CHECK(!OnlineState_Export(NULL, words, 100));
    int count = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    CHECK(count > 121);
    extras[5].pos.x = 0;
    CHECK(OnlineState_Import(NULL, words, count));
    CHECK(extras[5].pos.x == 80);
    for (int i = 1; i <= 2; ++i) {
        g_game->players[i]->hit_ids = old_hit_ids[i-1];
        g_game->players[i]->hit_pending = old_hit_pending[i-1];
    }
    for (int i = 4; i <= 8; ++i) g_game->players[i] = NULL;
    g_game->players[3] = helper;
    g_game->player_slots = 3;
    helper->active = 1;
    uint32_t active_hash = OnlineState_Hash();
    count = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    CHECK(count > 0);
    g_game->match_rng ^= 1;
    g_game->players[1]->pos.x += 1;
    helper->var[10]++;
    shot->pos.x += 42;
    g_game->players[2]->hit_pending[3] = 3;
    g_game->players[1]->hit_pending[3] = 0;
    g_game->explods->items[0].pos.y += 32;
    g_game->stage_bg->ticks++;
    uint32_t divergent_hash = OnlineState_Hash();
    CHECK(divergent_hash != active_hash);
    CHECK(!OnlineState_Import(NULL, words, count - 1));
    CHECK(OnlineState_Hash() == divergent_hash);
    CHECK(OnlineState_Import(NULL, words, count));
    CHECK(OnlineState_Hash() == active_hash);
    words[0] ^= 1;
    CHECK(!OnlineState_Import(NULL, words, count));
    CHECK(OnlineState_Hash() == active_hash);
    helper->active = 0;
    CHECK(OnlineState_Hash() == h0);
    size_t used = 0;
    CHECK(OnlineState_SaveSized(buf, g_cap, &used) == ONLINE_STATE_OK);
    CHECK(used > 0 && used < g_cap);
    CHECK(OnlineState_Save(buf, g_cap) == ONLINE_STATE_OK);
    screen.palgroup_masks[2] = 0;
    g_palFx.add[1] = 0;
    trail->anim = NULL;
    trail->running = trail->oldest = trail->next = 0;
    unused->anim = g_game->players[1]->anim;
    memset(frames, 0, sizeof(frames));
    free(g_game->explods->items[0].sprites);
    g_game->explods->items[0].sprites = NULL;
    g_game->explods->items[0].palfx_own.color = 0;
    g_game->players[1]->hit_pending[3] = 0;
    g_game->fade.ticks = 0;
    g_game->round_reset_pending = 0;
    pl = ((ProjectileList *)g_game->players[1]->projectiles)->list;
    CHECK(pl->count > 0);
    CHECK(g_game->explods->count > 0);
    {   /* mutate a lot: more projectiles (the arrays grow and move), different rng, different vars */
        int cap_before = pl->capacity;
        KaGrow(pl, pl->capacity + 3);                  /* the block moves, as KeyedArray_Grow would */
        { KeyedArray *tg = g_game->players[1]->targets; KaGrow(tg, tg->capacity + 2); }
        in[0] = IN_SHOOT | IN_L; in[1] = IN_SHOOT | IN_HIT | IN_R;
        for (i = 0; i < 25; i++) Step(NULL, in, 0);
        CHECK(OnlineState_Hash() != h0);
        CHECK(pl->capacity == cap_before + 3);
    }
    CHECK(OnlineState_Load(buf, g_cap) == ONLINE_STATE_OK);
    CHECK(g_game->players[1]->hit_pending[3] == 1);
    CHECK(screen.palgroup_masks[2] == 17 && g_palFx.add[1] == 72);
    CHECK(g_game->explods->items[0].sprites == NULL);
    CHECK(g_game->explods->items[0].palfx_own.color == 99);
    shot = (Projectile *)(pl->data + (size_t)slot * pl->elem_size);
    CHECK(shot->afterimage == trail && trail->anim == &shot->anim);
    CHECK(trail->running && trail->oldest == 58 && trail->next == 1 && unused->anim == NULL);
    CHECK(frames[59].sprite == 125 && frames[0].dp.x == -74 && frames[0].palfx.add[2] == 42);
    CHECK(g_game->fade.ticks == 7 && g_game->round_reset_pending == 1);
    CHECK(pl->capacity == 6);                    /* the capacity of the snapshot, not the grown one */
    h1 = OnlineState_Hash();
    CHECK(h1 == h0);
    for (i = 0; i < pl->capacity; i++) {        /* self pointers point into the (possibly moved) block */
        if (pl->slots[i].used) {
            Projectile *pr = (Projectile *)(pl->data + (size_t)i * pl->elem_size);
            CHECK(pr->remap == &pr->remap_own);
        }
    }
    {   /* after restoring, the simulation continues exactly as it did the first time */
        uint32_t a, b;
        in[0] = IN_SHOOT; in[1] = IN_R;
        for (i = 0; i < 20; i++) Step(NULL, in, 0);
        a = OnlineState_Hash();
        CHECK(OnlineState_Load(buf, g_cap) == ONLINE_STATE_OK);
        for (i = 0; i < 20; i++) Step(NULL, in, 0);
        b = OnlineState_Hash();
        CHECK(a == b);
    }
    {   /* a buffer that is too small is reported, not truncated silently */
        CHECK(OnlineState_Save(buf, 100) == ONLINE_STATE_OVERFLOW);
        CHECK(OnlineState_Load(buf, 50) != ONLINE_STATE_OK);
    }
    OnlineState_SetScreen(NULL);
    g_game->stage_bg = NULL;
    free(bg.elems->data);
    free(bg.elems->slots);
    free(bg.elems);
}

#define FRAMES 3600
static uint32_t ref[FRAMES];

/* ---- a game mode's own state (the beat 'em up director, pool and items) rides along through hooks ---- */

typedef struct { int counter; int arr[4]; } FakeMode;
static FakeMode g_fake;
static int g_fake_on;
static int FakeActive(void) { return g_fake_on; }
static size_t FakeSize(void) { return sizeof(FakeMode); }
static int FakeSave(void *b, size_t cap, size_t *w) { if (cap < sizeof(g_fake)) return -1; memcpy(b, &g_fake, sizeof(g_fake)); *w = sizeof(g_fake); return 0; }
static int FakeLoad(const void *b, size_t len, int apply)
{
    FakeMode m;
    if (len != sizeof(m)) return -1;
    memcpy(&m, b, sizeof(m));
    if ((unsigned)m.counter == 0xDEADBEEFu) return -1;     /* an out-of-range field: refused before anything changes */
    if (apply) g_fake = m;
    return 0;
}
static uint32_t FakeHash(void) { uint32_t h = 2166136261u; const uint8_t *p = (const uint8_t *)&g_fake; for (size_t i = 0; i < sizeof(g_fake); ++i) h = (h ^ p[i]) * 16777619u; return h; }
static const OnlineModeHooks fake_hooks = { FakeActive, FakeSize, FakeSave, FakeLoad, FakeHash };

static void test_mode_hooks(void)
{
    static uint8_t buf[1 << 20], other[1 << 20];
    static uint32_t words[RB_RECOVERY_WORDS], plain_words[RB_RECOVERY_WORDS];
    size_t cap_plain, cap_mode;
    uint32_t h_plain, h_mode, h_z;
    int n_plain, n, i;

    Setup();
    g_fake_on = 0;
    OnlineState_SetModeHooks(&fake_hooks);
    /* hooks installed but the mode idle: exactly the plain game */
    cap_plain = OnlineState_Reserve();
    h_plain = OnlineState_Hash();
    n_plain = OnlineState_Export(NULL, plain_words, RB_RECOVERY_WORDS);
    CHECK(n_plain > 0);
    g_game->players[1]->pos.z = 7;
    CHECK(OnlineState_Hash() == h_plain);                    /* depth is not hashed outside the mode */
    g_game->players[1]->pos.z = 0;

    g_fake_on = 1;
    g_fake.counter = 0x5A5A1234; g_fake.arr[2] = 9;
    cap_mode = OnlineState_Reserve();
    CHECK(cap_mode >= cap_plain + sizeof(FakeMode));
    h_mode = OnlineState_Hash();
    CHECK(h_mode != h_plain);
    g_fake.arr[2] = 10;
    CHECK(OnlineState_Hash() != h_mode);                     /* the mode's own state is in the hash */
    g_fake.arr[2] = 9;
    CHECK(OnlineState_Hash() == h_mode);
    g_game->players[1]->pos.z = 7;
    h_z = OnlineState_Hash();
    CHECK(h_z != h_mode);                                    /* and so is every player's depth */
    g_game->players[2]->vel.z = 1;
    CHECK(OnlineState_Hash() != h_z);
    g_game->players[1]->pos.z = 0; g_game->players[2]->vel.z = 0;

    /* snapshot: the mode's block is saved and restored with the players */
    CHECK(OnlineState_Save(buf, cap_mode) == ONLINE_STATE_OK);
    g_fake.counter = 1; g_fake.arr[0] = 77;
    g_game->players[1]->pos.z = 5;
    CHECK(OnlineState_Load(buf, cap_mode) == ONLINE_STATE_OK);
    CHECK(g_fake.counter == 0x5A5A1234 && g_fake.arr[0] == 0 && g_fake.arr[2] == 9 && g_game->players[1]->pos.z == 0);
    CHECK(OnlineState_Hash() == h_mode);
    {   /* too small a buffer reports overflow */
        size_t used = 0;
        CHECK(OnlineState_SaveSized(other, cap_mode, &used) == ONLINE_STATE_OK && used > 0);
        CHECK(OnlineState_SaveSized(other, used - 1, &used) == ONLINE_STATE_OVERFLOW);
    }
    /* a snapshot of the plain game does not load into the mode, and the reverse */
    g_fake_on = 0;
    CHECK(OnlineState_Save(other, cap_plain) == ONLINE_STATE_OK);
    g_fake_on = 1;
    CHECK(OnlineState_Load(other, cap_plain) != ONLINE_STATE_OK && OnlineState_Hash() == h_mode);
    g_fake_on = 0;
    CHECK(OnlineState_Load(buf, cap_mode) != ONLINE_STATE_OK);
    g_fake_on = 1;
    /* a block the mode refuses leaves the mode's state alone */
    {
        FakeMode bad = g_fake;
        bad.counter = (int)0xDEADBEEFu;
        g_fake = bad;
        CHECK(OnlineState_Save(other, cap_mode) == ONLINE_STATE_OK);
        g_fake.counter = 0x5A5A1234;
        CHECK(OnlineState_Load(other, cap_mode) == ONLINE_STATE_CORRUPT && g_fake.counter == 0x5A5A1234);
    }

    /* resync: the mode's bytes travel in the recovery words; depth too */
    g_game->players[1]->pos.z = 3;
    h_z = OnlineState_Hash();
    n = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    CHECK(n > n_plain);
    g_fake.arr[3] = 4; g_fake.counter = 5; g_game->players[1]->pos.z = 9;
    CHECK(OnlineState_Hash() != h_z);
    CHECK(OnlineState_Import(NULL, words, n));
    CHECK(OnlineState_Hash() == h_z && g_fake.counter == 0x5A5A1234 && g_fake.arr[3] == 0 && g_game->players[1]->pos.z == 3);
    for (i = 0; i < n && words[i] != 0x5A5A1234u; ++i) {}
    CHECK(i < n);
    if (i < n) {
        uint32_t keep = words[i];
        g_fake.counter = 6;
        words[i] = 0xDEADBEEFu;                              /* the mode refuses it: nothing is applied, not even the players */
        g_game->players[1]->pos.z = 8;
        CHECK(!OnlineState_Import(NULL, words, n) && g_fake.counter == 6 && g_game->players[1]->pos.z == 8);
        words[i] = keep;
    }
    CHECK(!OnlineState_Import(NULL, words, n - 1));          /* short */
    CHECK(!OnlineState_Import(NULL, plain_words, n_plain));  /* words of the plain game do not fit the mode */
    g_fake_on = 0;
    CHECK(!OnlineState_Import(NULL, words, n));              /* and the mode's words do not fit the plain game */
    g_fake_on = 0;
    OnlineState_SetModeHooks(NULL);
}

static void test_rollback_over_real_structs(void)
{
    RbSession s[2];
    RbCallbacks cb;
    int32_t f;
    int tick, lat, bad;
    RbInput queue_in[4096]; int32_t queue_f[4096], queue_at[4096], queue_dest[4096]; int nq = 0, i, p;

    Setup();
    for (f = 0; f < FRAMES; f++) {      /* reference: no rollback */
        RbInput in[2] = { Script(0, f), Script(1, f) };
        Step(NULL, in, 0);
        ref[f] = OnlineState_Hash();
    }
    for (lat = -1; lat <= 5; lat += 2) {
        uint32_t checked = 0, rolled = 0;
        bad = -1; g_restore_bad = 0;
        /* one process hosts both peers' states in turn: peer 0 only (the other side's inputs arrive late) */
        Setup();
        g_cap = OnlineState_Reserve();
        cb.user = NULL; cb.state_size = SzCb; cb.save = SaveCb; cb.load = LoadCb; cb.step = Step; cb.hash = HashCb;
        if (Rb_Init(&s[0], &cb, 0, 8, 0) != RB_OK) { CHECK(0); return; }
        s[0].delta_snapshots = 1;
        nq = 0;
        for (tick = 0; tick < FRAMES + 40; tick++) {
            if (Rb_NeedsLocal(&s[0])) Rb_AddLocal(&s[0], Script(0, s[0].next_local));
            /* the remote player's input for frame f is generated now but arrives `lat` ticks later (jitter by f) */
            if (tick < FRAMES + 20) {
                queue_f[nq] = tick; queue_in[nq] = Script(1, tick); queue_at[nq] = tick + (lat < 0 ? 0 : lat + (tick % 3)); queue_dest[nq] = 0; nq++;
            }
            for (i = 0; i < nq; i++) if (queue_at[i] == tick) Rb_AddRemote(&s[0], queue_f[i], queue_in[i]);
            Rb_Advance(&s[0]);
            if (tick == 120) {
                uint32_t before = OnlineState_Hash();
                g_game->players[1]->life++;
                CHECK(OnlineState_Hash() != before);
                s[0].history_start = 101;
                CHECK(!Rb_Recover(&s[0], 96, 112));
                s[0].history_start = 0;
                CHECK(Rb_Recover(&s[0], 96, 112));
                uint32_t recovered;
                CHECK(Rb_FrameHash(&s[0], 112, &recovered) && recovered == ref[112]);
                CHECK(OnlineState_Hash() == before);
            }
            for (p = (int)checked; p <= Rb_ConfirmedFrame(&s[0]); p++) {
                uint32_t h;
                if (p < FRAMES && Rb_FrameHash(&s[0], p, &h) && h != ref[p] && bad < 0) { bad = p; printf("  DBG tick %d frame %d next_remote %d next_local %d last_rb %d..%d confirmed %d\n", tick, s[0].frame, s[0].next_remote, s[0].next_local, s[0].stats.last_from, s[0].stats.last_to, s[0].confirmed); }
                checked = (uint32_t)p + 1;
            }
        }
        rolled = s[0].stats.rollbacks;
        printf("  restores whose hash differed from the saved one: %d\n", g_restore_bad);
        printf("  latency %d: rollbacks %u, replayed %u, first divergent frame %d, confirmed %d\n", lat, rolled, s[0].stats.frames_replayed, bad, s[0].confirmed);
        CHECK(bad == -1);
        CHECK(lat < 0 || rolled > 0);
        CHECK(g_restore_bad == 0);
        CHECK(s[0].confirmed >= FRAMES - 5);
        Rb_Free(&s[0]);
    }
    (void)queue_dest;
}

static void FreeTestArray(KeyedArray *a)
{
    free(a->slots);
    free(a->data);
    free(a);
}

static void test_simul_4_history(void)
{
    Setup();
    g_game->player_slots = 8;
    g_game->players[3]->active = 1;
    for (int i = 1; i <= 8; ++i) {
        Player *p = i <= 3 ? g_game->players[i] : mk(i, i % 2 ? 1 : 2);
        free(p->hit_ids);
        free(p->hit_pending);
        p->hit_ids = calloc(9, sizeof(int));
        p->hit_pending = calloc(9, sizeof(int));
        for (int j = 0; j < 2; ++j) {
            p->ai_data.tables[j] = KaNew(sizeof(AiMove));
            KaGrow(p->ai_data.tables[j], j ? 40 : 80);
        }
    }
    g_cap = OnlineState_Reserve();
    RbCallbacks cb = {.state_size=SzCb,.save=SaveCb,.load=LoadCb,.step=Step,.hash=HashCb};
    RbSession rb;
    CHECK(Rb_Init(&rb, &cb, 0, 8, 0) == RB_OK);
    rb.delta_snapshots = 1;
    for (int f = 0; f < 64; ++f) {
        Rb_AddLocal(&rb, Script(0, f));
        Rb_AddRemote(&rb, f, Script(1, f));
        CHECK(Rb_Advance(&rb) == RB_OK);
    }
    size_t budget = g_cap * RB_MAX_SNAPSHOTS;
    size_t allocated = g_cap;
    for (int i = 0; i < RB_MAX_SNAPSHOTS; ++i) {
        CHECK(rb.snap[i].size > 0 && rb.snap[i].size <= rb.snap[i].capacity);
        allocated += rb.snap[i].capacity;
    }
    printf("  4v4 history + scratch: %zu bytes, full-slot budget: %zu bytes\n", allocated, budget);
    CHECK(allocated < budget / 2);
    uint32_t hash = OnlineState_Hash();
    CHECK(Rb_Recover(&rb, 32, 48));
    CHECK(OnlineState_Hash() == hash);
    Rb_Free(&rb);
    Explods_Free(g_game->explods);
    for (int i = 1; i <= 8; ++i) {
        Player *p = g_game->players[i];
        ProjectileList *pr = p->projectiles;
        FreeTestArray(pr->list);
        free(pr);
        FreeTestArray(p->targets);
        FreeTestArray(p->ai_data.tables[0]);
        FreeTestArray(p->ai_data.tables[1]);
        free(p->hit_ids);
        free(p->hit_pending);
        free(p->anim);
        free(p);
    }
}

/* Raster operations use local pixels, while a fight over real engine structs
 * must produce the same per-frame hashes at every selected resolution. */
SpriteSet *g_renderTarget;
int g_renderTargetSprite,g_targetWidth,g_targetHeight,g_targetPixels;
int g_clipX1,g_clipY1,g_clipX2,g_clipY2,g_clipW,g_clipH,g_clipRowSkip;
static int raster_height;
static DrawParams raster_draw;
static void raster_sprite(SpriteSet *set,int sprite,const DrawParams *dp)
{
    double scale=raster_height/720.0;
    CHECK(g_targetHeight==raster_height && g_targetWidth==raster_height*1560/720);
    CHECK(fabs(dp->x-780*scale)<.001 && fabs(dp->y-360*scale)<.001);
    CHECK(fabs(dp->scale2_x-2*scale)<.001 && fabs(dp->scale2_y-3*scale)<.001);
    CHECK(dp->scale_x==1 && dp->angle==35 && dp->shear_x==.25 && dp->flip==DRAW_FLIP_H);
    CHECK(g_clipX1==(int)floor(100*scale+.5) && g_clipY2==(int)floor(600*scale+.5));
    raster_draw=*dp;
}
static void raster_fill(int x1,int y1,int x2,int y2,unsigned color)
{
    double scale=raster_height/720.0;
    CHECK(x1==(int)floor(100*scale+.5) && y1==(int)floor(50*scale+.5));
    CHECK(x2==(int)floor(200*scale+.5)-1 && y2==(int)floor(100*scale+.5)-1);
    CHECK(g_clipRowSkip==g_targetWidth-g_clipW);
}
static void *raster_capture(void)
{
    CHECK(g_targetHeight==raster_height && g_targetWidth==raster_height*1560/720);
    return calloc((size_t)g_targetWidth*g_targetHeight,4);
}
void __wrap_BgElem_DrawParallaxSoftMasked(Bg *bg,BgElem *element,float sx,float sy)
{
    double scale=raster_height/720.0;
    CHECK(g_targetHeight==raster_height && g_targetWidth==raster_height*1560/720);
    CHECK(fabs(element->scale_x-2*scale)<.001 && fabs(element->scale_y-3*scale)<.001);
    CHECK(element->x==12 && element->y==34 && sx==1 && sy==1);
}
void __wrap_BgElem_DrawParallaxSoft(Bg *bg,BgElem *element,float sx,float sy)
{
    BgElem_DrawParallaxSoftMasked(bg,element,sx,sy);
}
static void raster_clip(void) { CHECK(g_targetHeight==raster_height); }
static void test_render_resolution_isolation(void)
{
    uint32_t reference[90];
    Setup();
    for(int f=0;f<90;++f) {
        RbInput in[]={Script(0,f),Script(1,f)};
        Step(NULL,in,0); reference[f]=OnlineState_Hash();
    }
    Renderer mock={.draw_sprite=raster_sprite,.fill_rect=raster_fill,.clip_changed=raster_clip,.capture=raster_capture};
    const Renderer *render=RenderScale_Wrap(&mock);
    SpriteSet target={0}, other={0};
    const int heights[]={540,720,900,1080};
    for(unsigned r=0;r<sizeof(heights)/sizeof(heights[0]);++r) {
        Setup(); raster_height=heights[r];
        RenderScale_SetTarget(&target,1560,720,raster_height*1560/720,raster_height);
        g_renderTarget=&target; g_renderTargetSprite=0;
        g_targetWidth=1560; g_targetHeight=720; g_targetPixels=1560*720;
        g_clipX1=100;g_clipY1=50;g_clipX2=1400;g_clipY2=600;
        g_clipW=1300;g_clipH=550;g_clipRowSkip=260;
        for(int f=0;f<90;++f) {
            RbInput in[]={Script(0,f),Script(1,f)};
            Step(NULL,in,0);
            DrawParams draw={.x=780,.y=360,.scale_x=1,.scale_y=1,.scale2_x=2,.scale2_y=3,
                             .angle=35,.shear_x=.25,.flip=DRAW_FLIP_H};
            DrawParams saved=draw;
            GameVars untouched=*g_game;
            double coords[4]; memcpy(coords,g_gameCoord,sizeof(coords));
            render->draw_sprite(NULL,0,&draw);
            render->fill_rect(100,50,199,99,255);
            render->clip_changed();
            BgElem floor={.scale_x=2,.scale_y=3,.x=12,.y=34};
            BgElem saved_floor=floor;
            RenderScale_DrawParallax(NULL,&floor,1,1,f%2);
            CHECK(!memcmp(&floor,&saved_floor,sizeof(floor)));
            CHECK(!memcmp(&saved,&draw,sizeof(draw)));
            CHECK(!memcmp(&untouched,g_game,sizeof(untouched)) && !memcmp(coords,g_gameCoord,sizeof(coords)));
            CHECK(g_targetWidth==1560 && g_targetHeight==720 && g_targetPixels==1560*720);
            CHECK(g_clipX1==100 && g_clipY2==600 && g_clipRowSkip==260);
            CHECK(OnlineState_Hash()==reference[f]);
        }
        void *capture=render->capture(); CHECK(capture!=NULL); free(capture);
        CHECK(g_targetWidth==1560 && g_targetHeight==720);
        g_renderTarget=&other;
        CHECK(RenderScale_X(100)==100 && RenderScale_PixelWidth()==1560);
        g_renderTarget=&target; RenderScale_Reset();
        CHECK(RenderScale_Y(100)==100);
    }
    g_renderTarget=NULL;
}

static void test_remaining_state(void)
{
    Setup();
    Bg bg = {0};
    BgCtrl ctrl = {0};
    ctrl.ids[0] = -1; ctrl.type = BGCTRL_VELADD; ctrl.start = 0; ctrl.end = 100;
    ctrl.looptime = -1; ctrl.x = 0.25f; ctrl.y = BGCTRL_UNSET;
    bg.ctrls = &ctrl; bg.ctrl_count = 1; bg.elems = KaNew(sizeof(BgElem));
    BgElem *e = KaAdd(bg.elems);
    AnimState anim = {0}; e->anim = &anim; e->enabled = e->visible = 1;
    e->siny_period = 120; e->siny_amp = 20;
    g_game->stage_bg = &bg; g_game->draw_offset_y = 200;
    Player *p = g_game->players[1];
    for (int t = 0; t < 2; ++t) p->ai_data.tables[t] = KaNew(sizeof(AiMove));
    AiMove *move = KaAdd(p->ai_data.tables[0]);
    move->state_no = 200; move->damage.avg = 13.0f;
    p->ai_state.move = p->ai_state.current = p->ai_state.candidates[0] = move;
    p->ai_state.candidate_count = 1;
    p->sctrl_wait[17] = 8;
    Anim projectile_anim = {0}; SpriteSet projectile_sprites = {0};
    ProjectileList *projectiles = p->projectiles;
    projectiles->anim = &projectile_anim; projectiles->sprites = &projectile_sprites;
    g_game->sysexplods = MkExplods(2);
    SysDrawItem *announcement = &g_game->sysexplods->items[0];
    announcement->used = 1; announcement->time = 42; announcement->anim->ticks = 5;
    g_game->sysexplods->count = 1;
    AnimSet animset = {0}; animset.list = KaNew(sizeof(AnimInstance));
    AnimInstance *spark = KaAdd(animset.list); spark->state.ticks = 7;
    g_game->anims = &animset;
    g_game->teams[0].member_data[2][1].vars.var[19] = 42;
    g_game->teams[0].life_ratio = 0.625f;
    g_game->match_members[1].count = 3;

    /* Model_Step is real; one running animation without GPU dependencies. */
    ModelAnim ma = {0}; ma.enabled = 1; ma.duration = 1; ma.loop_count = -1;
    ModelNode node = {0}; node.visible = 1; float weights[2] = {0.25f, 0.75f};
    node.anim_weights = weights; node.weight_count = 2;
    ModelPrim prim = {0}; prim.applied_count = 2;
    float material = 0.4f;
    ModelChannel channel = {0}; channel.path = MODEL_PATH_FLOATS; channel.target = &material; channel.comps = 1;
    /* Target restoration is separate from animation evaluation in this fixture. */
    Model model = {0}; model.anims = &ma; model.anim_count = 1;
    model.nodes = &node; model.node_count = 1; model.prims = &prim; model.prim_count = 1;
    g_stage3d.model = &model; g_stage3d.time = 7;
    Bg_Tick(&bg); Model_Step(&model);
    ma.channels = &channel; ma.channel_count = 1;
    size_t cap = OnlineState_Reserve(); void *saved = calloc(1, cap);
    CHECK(OnlineState_Save(saved, cap) == ONLINE_STATE_OK);
    CHECK(OnlineState_Save(saved, 4) == ONLINE_STATE_OVERFLOW);
    CHECK(OnlineState_Save(saved, cap) == ONLINE_STATE_OK);
    uint32_t hash = OnlineState_Hash();
    move->damage.avg = 99; CHECK(OnlineState_Hash() != hash); move->damage.avg = 13;
    CHECK(OnlineState_Hash() == hash);
    g_game->match_members[1].slots[0].char_index = 99;
    CHECK(OnlineState_Hash() == hash); /* roster order is local */
    p->ai_state.cooldown++;
    CHECK(OnlineState_Hash() != hash); p->ai_state.cooldown--;
    e->pos_y++; CHECK(OnlineState_Hash() != hash); e->pos_y--;
    /* Drawing and physical raster caches must never produce a peer mismatch. */
    e->x = 999; e->draw_scale_y = 3; node.world[0] = 9;
    CHECK(OnlineState_Hash() == hash);
    for (int i = 0; i < 11; ++i) Bg_Tick(&bg);
    KaGrow(p->ai_data.tables[0], 9);
    KaAdd(p->ai_data.tables[0]);
    ((AiMove *)p->ai_data.tables[0]->data)->damage.avg = 999;
    g_game->teams[0].life_ratio = 0.1f;
    g_game->teams[0].member_data[2][1].vars.var[19] = -1;
    g_game->match_members[1].count = 1;
    g_game->draw_offset_y = 1; p->sctrl_wait[17] = 0;
    projectiles->anim = NULL; projectiles->sprites = NULL;
    announcement->used = 0; announcement->time = 0; announcement->anim->ticks = 90;
    g_game->sysexplods->count = 0;
    spark->state.ticks = 99; KaDel(animset.list, 0);
    ma.time = 0.8f; ma.enabled = 0; ma.loop = 3;
    node.visible = 0; weights[0] = 99; material = 8; g_stage3d.time = 99;
    CHECK(OnlineState_Load(saved, cap) == ONLINE_STATE_OK);
    CHECK(OnlineState_Hash() == hash);
    CHECK(bg.ticks == 1 && ctrl.timer == 1 && e->pos_x == 0.25f && e->siny_time == 1 && anim.ticks == 1);
    CHECK(g_game->draw_offset_y == 200 && p->sctrl_wait[17] == 8);
    CHECK(projectiles->anim == &projectile_anim && projectiles->sprites == &projectile_sprites);
    CHECK(announcement->used == 1 && announcement->time == 42 && announcement->anim->ticks == 5 && g_game->sysexplods->count == 1);
    CHECK(animset.list->count == 1 && animset.list->slots[0].used == 1 && spark->state.ticks == 7);
    CHECK(g_game->teams[0].life_ratio == 0.625f && g_game->teams[0].member_data[2][1].vars.var[19] == 42);
    CHECK(g_game->match_members[1].count == 3);
    move = (AiMove *)p->ai_data.tables[0]->data;
    CHECK(p->ai_data.tables[0]->capacity == 6 && p->ai_data.tables[0]->count == 1 && move->damage.avg == 13);
    CHECK(p->ai_state.move == move && p->ai_state.current == move && p->ai_state.candidates[0] == move);
    CHECK(g_stage3d.time == 7 && ma.time > 0 && ma.time < 0.02f && ma.enabled == 1 && ma.loop == 0);
    CHECK(node.visible == 1 && weights[0] == 0.25f && material == 0.4f && node.changed == 1 && prim.applied_count == -1);
    /* Restoring the same checkpoint twice must replay the actual BG controllers identically. */
    for (int i = 0; i < 20; ++i) Bg_Tick(&bg);
    uint32_t future = OnlineState_Hash();
    CHECK(OnlineState_Load(saved, cap) == ONLINE_STATE_OK);
    for (int i = 0; i < 20; ++i) Bg_Tick(&bg);
    CHECK(OnlineState_Hash() == future);
    /* Asset replacement must be rejected instead of reading the wrong layout. */
    bg.ctrl_count = 0;
    CHECK(OnlineState_Load(saved, cap) == ONLINE_STATE_MISMATCH);
    free(saved); g_game->stage_bg = NULL; memset(&g_stage3d, 0, sizeof(g_stage3d));
}

/* A helper alive on one device only is created or removed by the host state; the hash then agrees. */
static void HelperWorld(int with_helper, int id_next)
{
    Setup();
    g_game->player_slots = 10;
    g_game->players_last = 10;
    g_game->player_id_next = id_next;
    for (int i = 1; i <= 10; ++i) {
        if (i >= 4 && i <= 8) continue;
        if (i >= 9) { Player *h = mk(i, 1); h->active = 0; h->helper = 1; }
        g_game->players[i]->hit_ids = (int *)calloc(11, sizeof(int));
        g_game->players[i]->hit_pending = (int *)calloc(11, sizeof(int));
    }
    if (with_helper) {
        Player *h = g_game->players[9];
        h->active = 1; h->id = 5; h->helper_id = 3; h->parent = g_game->players[1]; h->parent_id = 1;
        h->state_no = 200; h->prev_state_no = 0; h->alive = 1; h->pos.x = 33; h->var[0] = 7;
        h->life = h->life_max = 1000;
        h->pause_movetime[0] = 12; h->pause_movetime[1] = 9;
    }
}

static void test_helper_structure(void)
{
    static uint32_t words[RB_RECOVERY_WORDS];
    int count;
    uint32_t host_hash;

    HelperWorld(1, 6);
    host_hash = OnlineState_Hash();
    count = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    CHECK(count > 0);
    HelperWorld(0, 5);
    CHECK(OnlineState_Hash() != host_hash);
    g_helper_made = 0;
    CHECK(OnlineState_Import(NULL, words, count));
    CHECK(g_helper_made == 1);
    CHECK(g_game->players[9]->active && g_game->players[9]->id == 5 && g_game->players[9]->var[0] == 7);
    CHECK(g_game->players[9]->pause_movetime[0] == 12 && g_game->players[9]->pause_movetime[1] == 9);
    CHECK(g_game->player_id_next == 6);
    CHECK(OnlineState_Hash() == host_hash);
    --g_game->players[9]->pause_movetime[1];
    CHECK(OnlineState_Hash() != host_hash);

    HelperWorld(0, 5);
    host_hash = OnlineState_Hash();
    count = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    HelperWorld(1, 6);
    g_helper_removed = 0;
    CHECK(OnlineState_Import(NULL, words, count));
    CHECK(g_helper_removed == 1 && !g_game->players[9]->active);
    CHECK(OnlineState_Hash() == host_hash);

    /* a stream whose helper has an impossible parent is refused before anything changes */
    HelperWorld(1, 6);
    count = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    HelperWorld(0, 5);
    words[1] = 9999;                      /* slot 9: parent index out of range */
    g_helper_made = 0;
    CHECK(!OnlineState_Import(NULL, words, count));
    CHECK(g_helper_made == 0 && !g_game->players[9]->active);
}

/* ---- 4v4 cost benchmark (ONLINE_STATE_BENCH=1): eight fighters, many helpers, projectiles and explods ---- */
#include <time.h>
static double NowUs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }

static void HeavyStep(void *u, const RbInput in[2], int replay)
{
    GameVars *g = g_game;
    (void)u; (void)replay;
    g->frames++; g->round_time--;
    g->match_rng = g->match_rng * g->match_rng_mul % g->match_rng_mod;
    for (int i = 1; i <= g->player_slots; ++i) {
        Player *p = g->players[i];
        if (!p || !p->active) continue;
        p->pos.x += (in[i & 1] & IN_L) ? -1.5 : 1.5;
        p->state_time++; p->anim->ticks++;
        p->var[g->frames % PLAYER_VAR_COUNT] += (int)(g->match_rng & 3);
        KeyedArray *pl = ((ProjectileList *)p->projectiles)->list;
        for (int k = 0; k < pl->capacity; ++k)
            if (pl->slots[k].used) ((Projectile *)(pl->data + (size_t)k * pl->elem_size))->pos.x += 3;
    }
}

static size_t CbSaveOnly(void *u, void *b, size_t capacity)
{
    size_t size;
    (void)u;
    return OnlineState_SaveSized(b, capacity, &size) == ONLINE_STATE_OK ? size : 0;
}
static int LoadCbBench(void *u, const void *b, size_t size) { (void)u; return OnlineState_Load(b, size) == ONLINE_STATE_OK; }

static void test_bench_4v4(void)
{
    enum { HELPERS = 40, PROJ = 6, FIRST = MUGEN_FIRST_HELPER };
    int last = FIRST + HELPERS - 1;
    Setup();
    g_game->player_slots = last;
    g_game->players_last = last;
    g_game->explods = MkExplods(40);
    for (int k = 0; k < 30; ++k) { SysDrawItem *e = &g_game->explods->items[k]; e->used = 1; e->time = 1000; e->id = k; e->owner_id = 1 + k % 8; }
    g_game->explods->count = 30;
    for (int i = 1; i <= last; ++i) {
        if (i > 8 && i < FIRST) continue;
        Player *p = (i <= 3) ? g_game->players[i] : mk(i, i % 2 ? 1 : 2);
        p->active = 1; p->id = i;
        free(p->hit_ids); free(p->hit_pending);
        p->hit_ids = calloc((size_t)last + 1, sizeof(int)); p->hit_pending = calloc((size_t)last + 1, sizeof(int));
        for (int j = 0; j < 2; ++j) { p->ai_data.tables[j] = KaNew(sizeof(AiMove)); KaGrow(p->ai_data.tables[j], j ? 40 : 80); }
        KeyedArray *pl = ((ProjectileList *)p->projectiles)->list;
        for (int k = 0; k < PROJ; ++k) {
            Projectile *pr = (Projectile *)KaAdd(pl);
            if (!pr) break;
            memset(pr, 0, sizeof(*pr)); Fix(pr);
            pr->id = k + 1; pr->state = PROJ_STATE_LIVE; pr->pos.x = i * 5 + k; pr->removetime = 1000;
        }
    }
    g_cap = OnlineState_Reserve();
    static uint8_t buf[16 << 20];
    size_t size = 0;
    const int N = 300;
    double t0 = NowUs();
    for (int n = 0; n < N; ++n) OnlineState_SaveSized(buf, sizeof(buf), &size);
    double save = (NowUs() - t0) / N;
    t0 = NowUs();
    for (int n = 0; n < N; ++n) OnlineState_Load(buf, size);
    double load = (NowUs() - t0) / N;
    volatile uint32_t sink = 0;
    t0 = NowUs();
    for (int n = 0; n < N; ++n) sink ^= OnlineState_Hash();
    double hash = (NowUs() - t0) / N;
    static uint32_t words[RB_RECOVERY_WORDS];
    t0 = NowUs();
    int wc = 0;
    for (int n = 0; n < N; ++n) wc = OnlineState_Export(NULL, words, RB_RECOVERY_WORDS);
    double exp = (NowUs() - t0) / N;
    CHECK(wc > 0);
    RbCallbacks cb = {.state_size=SzCb,.save=CbSaveOnly,.load=LoadCbBench,.step=HeavyStep,.hash=HashCb};
    double frame_us[3] = {0, 0, 0};
    size_t memory[3] = {0, 0, 0};
    for (int mode = 0; mode < 3; ++mode) {
        int sparse = mode >= 1;
        RbSession *rb = (RbSession *)calloc(1, sizeof(*rb));
        Rb_Init(rb, &cb, 0, 8, 0);
        rb->hash_sparse = sparse;
        rb->delta_snapshots = mode == 2;
        t0 = NowUs();
        int frames = 0;
        for (int f = 0; f < 600; ++f) {
            Rb_AddLocal(rb, Script(0, f));
            Rb_AddRemote(rb, f, Script(1, f));
            if (Rb_Advance(rb) == RB_OK) ++frames;
        }
        frame_us[mode] = (NowUs() - t0) / frames;
        memory[mode] = Rb_MemoryBytes(rb);
        Rb_Free(rb); free(rb);
    }
    printf("bench 4v4 (%d players+helpers, snapshot %zu bytes, %d export words):\n"
           "  save %.1f us  load %.1f us  hash %.1f us  export %.1f us\n"
           "  netcode per frame, no engine step (budget 16667 us) and snapshot memory:\n"
           "    hash every frame:        %7.1f us  %6zu KB\n"
           "    sparse hash:             %7.1f us  %6zu KB\n"
           "    sparse hash + deltas:    %7.1f us  %6zu KB\n",
           last, size, wc, save, load, hash, exp, frame_us[0], memory[0] / 1024, frame_us[1], memory[1] / 1024,
           frame_us[2], memory[2] / 1024);
    (void)sink;
}

int main(void)
{
    g_game = (GameVars *)calloc(1, sizeof(GameVars));
    InputBuf buf = {0};
    int keys[KEY_COUNT] = {0};
    keys[KEY_LEFT] = 42;
    g_inputState[42] = 1;
    online = 1;
    Input_Resync(&buf, keys);
    CHECK(buf.read == buf.write && !buf.keys[KEY_LEFT]);
    online = 0;
    Input_Resync(&buf, keys);
    CHECK(buf.read != buf.write && buf.keys[KEY_LEFT]);
    test_console_isolation();
    test_explod_reuse();
    test_roundtrip();
    test_mode_hooks();
    test_remaining_state();
    test_rollback_over_real_structs();
    test_simul_4_history();
    test_render_resolution_isolation();
    test_helper_structure();
    if (getenv("ONLINE_STATE_BENCH")) test_bench_4v4();
    printf("online_state_tests: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
