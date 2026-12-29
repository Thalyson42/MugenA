#include "mugen.h"
#include "beu.h"
#include "beu_world.h"
#include "beu_actor.h"
#include "beu_engine.h"
#include "beu_enemy.h"
#include "beu_item.h"
#include "beu_io.h"

#define MAX_IKINDS 16
#define MAX_PKINDS 8
#define EXTRA_ITEM_SLOTS 3          /* spare slots per item kind for drops and thrown weapons */
#define KEEP_HELPER_SLOTS 4
#define BROKEN_LINGER 60            /* ticks a broken prop stays before it goes */
#define MAX_FLIGHT 150              /* ticks a thrown weapon flies at most */
#define MAX_HEROES 9                /* indexes 1..8 */

typedef struct IKind {
    char name[BEU_NAME];
    char item_path[BEU_PATH];
    char prop_path[BEU_PATH];
    BeuItemDef def;
    CharData *cd;
    int placed;                     /* level items of this kind */
    int slots;
} IKind;

typedef struct PKind {
    char ref[BEU_PATH];
    char path[BEU_PATH];
    BeuEnemyDef def;
    CharData *cd;
    int count;
    int slots;
} PKind;

static struct {
    int built;
    int ikind_count, pkind_count;
    IKind ik[MAX_IKINDS];
    PKind pk[MAX_PKINDS];
    BeuWorld w;
    int hi, lo;                     /* player index of slot 0 is hi; slot s lives at hi - s */
    Player *pl[BEU_WORLD_SLOTS];
    int pidx[BEU_WORLD_SLOTS];      /* props: index in the level's prop list */
    int block[BEU_WORLD_SLOTS];     /* hero that may not take this item until it steps away, 0 none */
    double fvx[BEU_WORLD_SLOTS], fvy[BEU_WORLD_SLOTS], fvz[BEU_WORLD_SLOTS];
    BeuGear gear[MAX_HEROES];
    unsigned held[MAX_HEROES];      /* buttons down last tick, bit 0..5 = a..z */
    int placed_level;
    int score;
    const BeuLevel *lv;
} S;

void Beu_World_Visit(BeuIO *io)
{
    int i;
    BeuIO_Layout(io, S.ikind_count);
    BeuIO_Layout(io, S.pkind_count);
    BeuIO_World(io, &S.w);
    for (i = 0; i < BEU_WORLD_SLOTS; ++i) {
        BeuIO_Int(io, &S.pidx[i]);
        BeuIO_Int(io, &S.block[i]);
        BeuIO_Double(io, &S.fvx[i]);
        BeuIO_Double(io, &S.fvy[i]);
        BeuIO_Double(io, &S.fvz[i]);
    }
    for (i = 0; i < MAX_HEROES; ++i) {
        BeuIO_Gear(io, &S.gear[i]);
        BeuIO_Uint(io, &S.held[i]);
    }
    BeuIO_Int(io, &S.placed_level);
    BeuIO_Int(io, &S.score);
}

static int s_no_keys[KEY_COUNT];

static double Scale(void) { return g_gameCoord[0] / 320.0; }

static double StageFactor(void)
{
    GameVars *g = g_game;
    return g->stage.unit > 0.0 ? g_gameCoord[0] / g->stage.unit : 1.0;
}

static int IsDown(const Player *p) { return p->life <= 0 || p->alive == 0; }

/* ---- kinds ---- */

static int IKindOf(const char *name)
{
    int i;
    for (i = 0; i < S.ikind_count; ++i) if (!Beu_Stricmp(S.ik[i].name, name)) return i;
    return -1;
}

static int AddIKind(const char *name, int placed)
{
    int k;
    if (!name[0]) return -1;
    k = IKindOf(name);
    if (k < 0) {
        if (S.ikind_count >= MAX_IKINDS) return -2;
        k = S.ikind_count++;
        memset(&S.ik[k], 0, sizeof S.ik[k]);
        snprintf(S.ik[k].name, sizeof S.ik[k].name, "%s", name);
    }
    S.ik[k].placed += placed;
    return k;
}

static int PKindOf(const char *ref)
{
    int i;
    for (i = 0; i < S.pkind_count; ++i) if (!Beu_Stricmp(S.pk[i].ref, ref)) return i;
    return -1;
}

static void SplitDefPath(const char *path, char *dir, size_t dn, char *def, size_t fn)
{
    const char *slash = strrchr(path, '/');
    if (slash == NULL) { snprintf(dir, dn, "."); snprintf(def, fn, "%s", path); return; }
    snprintf(dir, dn, "%.*s", (int)(slash - path), path);
    snprintf(def, fn, "%s", slash + 1);
}

/* ---- slots ---- */

int Beu_World_Ready(void) { return S.built; }
int Beu_World_Reserved(int index) { return S.built && index >= S.lo && index <= S.hi; }
int Beu_World_Score(void) { return S.score; }

static int SlotOf(const Player *p)
{
    int s;
    if (!S.built || p == NULL || p->index < S.lo || p->index > S.hi) return -1;
    s = S.hi - p->index;
    return s < S.w.slot_count && S.pl[s] == p ? s : -1;
}

int Beu_World_IsObject(const Player *p) { return SlotOf(p) >= 0; }

void Beu_World_Free(void)
{
    GameVars *g = g_game;
    int s, k;
    for (s = 0; s < S.w.slot_count; ++s) {
        int idx = S.hi - s;
        Player *p = S.pl[s];
        if (p == NULL || g == NULL) continue;
        if (g->players[idx] == p) {
            if (p->active) Players_SetActive(idx, 0);
            Player_Free(p);
            g->players[idx] = NULL;
            Beu_Actor_RestoreSlot(idx);
        }
    }
    for (k = 0; k < S.ikind_count; ++k) if (S.ik[k].cd != NULL) Char_Free(S.ik[k].cd);
    for (k = 0; k < S.pkind_count; ++k) if (S.pk[k].cd != NULL) Char_Free(S.pk[k].cd);
    memset(&S, 0, sizeof S);
}

static void Fail(void)
{
    /* nothing created yet that Free would not undo */
    Beu_World_Free();
}

static int LoadChar(const char *path, CharData **out, const char *what, const char *name)
{
    char dir[BEU_PATH], def[BEU_NAME + 8];
    SplitDefPath(path, dir, sizeof dir, def, sizeof def);
    *out = Char_Load(dir, def);
    if (*out == NULL) {
        Log_Printf("BeatEmUp: %s: error: o personagem do %s \"%s\" nao carregou\n", path, what, name);
        return 0;
    }
    (*out)->char_index = -1;
    return 1;
}

int Beu_World_Build(const BeuLevel *lv, const char *pack_dir)
{
    GameVars *g = g_game;
    BeuFs fs;
    BeuDiag *diag;
    char enemy_drops[MAX_IKINDS][BEU_NAME];
    int i, j, k, s, nd, room, total = 0, top;
    unsigned seed = 0x1B873593u;

    Beu_World_Free();
    if (g == NULL) return 0;
    Beu_EngineFs(&fs);
    S.lv = lv;
    BeuWorld_Init(&S.w, seed);
    for (i = 0; i < MAX_HEROES; ++i) BeuGear_Init(&S.gear[i]);

    /* which kinds: the level's props (and what they drop), items, drops, giveitem, and what the enemies drop */
    for (i = 0; i < lv->prop_count; ++i) {
        const BeuLvlProp *pr = &lv->prop[i];
        k = PKindOf(pr->def);
        if (k < 0) {
            if (S.pkind_count >= MAX_PKINDS) { Log_Printf("BeatEmUp: %s:%d: error: mais de %d tipos de prop na mesma fase\n", lv->file, pr->line, MAX_PKINDS); Fail(); return 0; }
            k = S.pkind_count++;
            memset(&S.pk[k], 0, sizeof S.pk[k]);
            snprintf(S.pk[k].ref, sizeof S.pk[k].ref, "%s", pr->def);
        }
        S.pk[k].count++;
        if (pr->drop_item[0] && AddIKind(pr->drop_item, 0) == -2) goto too_many_items;
    }
    for (i = 0; i < lv->item_count; ++i) if (AddIKind(lv->item[i].item, 1) == -2) goto too_many_items;
    for (i = 0; i < lv->wave_count; ++i) if (lv->wave[i].drop_item[0] && AddIKind(lv->wave[i].drop_item, 0) == -2) goto too_many_items;
    for (i = 0; i < lv->event_count; ++i)
        for (j = 0; j < lv->event[i].action_count; ++j)
            if (lv->event[i].action[j].kind == BEU_ACT_GIVEITEM && AddIKind(lv->event[i].action[j].text, 0) == -2) goto too_many_items;
    nd = Beu_Actors_DropNames(enemy_drops, MAX_IKINDS);
    for (i = 0; i < nd; ++i) if (AddIKind(enemy_drops[i], 0) == -2) goto too_many_items;

    diag = (BeuDiag *)calloc(1, sizeof *diag);
    if (diag == NULL) { Fail(); return 0; }
    for (k = 0; k < S.pkind_count; ++k) {
        PKind *pk = &S.pk[k];
        if (!Beu_ResolveRef(&fs, pack_dir, pk->ref, BEU_REF_PROP, pk->path, sizeof pk->path)) {
            Log_Printf("BeatEmUp: %s: error: prop \"%s\" nao encontrado (procurei em %s/props/%s/%s.def e chars/%s/%s.def)\n", lv->file, pk->ref, pack_dir, pk->ref, pk->ref, pk->ref, pk->ref);
            free(diag); Fail(); return 0;
        }
        BeuDiag_Clear(diag);
        BeuEnemy_Load(&pk->def, &fs, pk->path, diag);
        Beu_LogDiag(diag);
        if (diag->errors > 0) { free(diag); Fail(); return 0; }
        if (!LoadChar(pk->path, &pk->cd, "prop", pk->ref)) { free(diag); Fail(); return 0; }
        pk->slots = pk->count;
        if (pk->def.drop_item[0] && AddIKind(pk->def.drop_item, 0) == -2) { free(diag); goto too_many_items; }
        total += pk->slots;
    }
    for (k = 0; k < S.ikind_count; ++k) {
        IKind *ik = &S.ik[k];
        if (!BeuItem_Resolve(&fs, pack_dir, ik->name, ik->item_path, sizeof ik->item_path)) {
            Log_Printf("BeatEmUp: %s: error: item \"%s\" nao encontrado (procurei em %s/items/%s.item)\n", lv->file, ik->name, pack_dir, ik->name);
            free(diag); Fail(); return 0;
        }
        BeuDiag_Clear(diag);
        BeuItem_Load(&ik->def, &fs, ik->item_path, diag);
        Beu_LogDiag(diag);
        if (diag->errors > 0) { free(diag); Fail(); return 0; }
        if (!BeuItem_ResolveProp(&fs, pack_dir, ik->name, &ik->def, ik->prop_path, sizeof ik->prop_path)) {
            Log_Printf("BeatEmUp: %s: error: o objeto do item \"%s\" nao foi encontrado (%s)\n", ik->item_path, ik->name, ik->def.prop[0] ? ik->def.prop : "props/<nome>/<nome>.def");
            free(diag); Fail(); return 0;
        }
        if (!LoadChar(ik->prop_path, &ik->cd, "item", ik->name)) { free(diag); Fail(); return 0; }
        ik->slots = ik->placed + EXTRA_ITEM_SLOTS;
        if (ik->slots > 6) ik->slots = 6 > ik->placed ? 6 : ik->placed;
        total += ik->slots;
    }
    free(diag);

    top = Beu_Actors_LowSlot() - 1;
    if (total == 0) { S.hi = top; S.lo = top + 1; S.built = 1; return 1; }
    room = top - MUGEN_FIRST_HELPER + 1 - KEEP_HELPER_SLOTS;
    if (total > BEU_WORLD_SLOTS || total > room) {
        /* spare slots first, then give up */
        for (k = 0; k < S.ikind_count && (total > BEU_WORLD_SLOTS || total > room); ++k)
            while (S.ik[k].slots > S.ik[k].placed + 1 && (total > BEU_WORLD_SLOTS || total > room)) { S.ik[k].slots--; total--; }
    }
    if (total > BEU_WORLD_SLOTS || total > room) {
        Log_Printf("BeatEmUp: %s: error: a fase precisa de %d itens e props ao mesmo tempo e so cabem %d (reduza props e itens da fase ou aumente HelperMax)\n",
                   lv->file, total, room < BEU_WORLD_SLOTS ? room : BEU_WORLD_SLOTS);
        Fail();
        return 0;
    }
    S.hi = top;
    S.lo = top - total + 1;
    if (total == 0) { S.lo = top + 1; }
    s = 0;
    for (k = 0; k < S.pkind_count; ++k)
        for (j = 0; j < S.pk[k].slots; ++j, ++s) {
            int idx = S.hi - s;
            Player *old = g->players[idx], *p;
            if (old != NULL && old->active) { Log_Printf("BeatEmUp: error: o slot %d estava em uso; prop \"%s\" nao criado\n", idx, S.pk[k].ref); S.built = 1; Fail(); return 0; }
            p = Player_Create(S.pk[k].cd);
            if (p == NULL) { Log_Printf("BeatEmUp: error: sem memoria para o prop \"%s\"\n", S.pk[k].ref); S.built = 1; Fail(); return 0; }
            if (old != NULL) Player_Free(old);
            g->players[idx] = p;
            p->index = idx;
            Beu_Actor_SetMask(p, idx);
            p->team_side = 2;
            p->team_index = 1;
            p->team_member = 0;
            p->team_slot = 0;
            p->ai = 1;
            p->input_keys = s_no_keys;
            Player_CheckRequired(p);
            S.pl[s] = p;
            S.pidx[s] = -1;
            BeuWorld_AddSlot(&S.w, 1, k);
        }
    for (k = 0; k < S.ikind_count; ++k)
        for (j = 0; j < S.ik[k].slots; ++j, ++s) {
            int idx = S.hi - s;
            Player *old = g->players[idx], *p;
            if (old != NULL && old->active) { Log_Printf("BeatEmUp: error: o slot %d estava em uso; item \"%s\" nao criado\n", idx, S.ik[k].name); S.built = 1; Fail(); return 0; }
            p = Player_Create(S.ik[k].cd);
            if (p == NULL) { Log_Printf("BeatEmUp: error: sem memoria para o item \"%s\"\n", S.ik[k].name); S.built = 1; Fail(); return 0; }
            if (old != NULL) Player_Free(old);
            g->players[idx] = p;
            p->index = idx;
            Beu_Actor_SetMask(p, idx);
            p->team_side = 0;           /* neutral: not hit, not pushed, not an enemy */
            p->team_index = 0;
            p->team_member = 0;
            p->team_slot = 0;
            p->ai = 1;
            p->input_keys = s_no_keys;
            Player_CheckRequired(p);
            S.pl[s] = p;
            S.pidx[s] = -1;
            BeuWorld_AddSlot(&S.w, 0, k);
        }
    S.built = 1;
    if (total > 0)
        Log_Printf("BeatEmUp: %d tipo(s) de prop e %d de item, %d objeto(s) reservados nos slots %d a %d\n", S.pkind_count, S.ikind_count, S.w.slot_count, S.lo, S.hi);
    return 1;
too_many_items:
    Log_Printf("BeatEmUp: %s: error: mais de %d tipos de item na mesma fase\n", lv->file, MAX_IKINDS);
    Fail();
    return 0;
}

/* ---- putting things on the floor ---- */

static void Face(Player *p, int facing) { p->facing = facing >= 0 ? 1 : -1; }

/* A slot's player starts over at (x, y, z) as an item (side 0) or as a prop. */
static Player *Start(int slot, double x, double y, double z, int facing)
{
    GameVars *g = g_game;
    Player *p = S.pl[slot];
    int idx = S.hi - slot;
    if (p == NULL || g->players[idx] != p) return NULL;
    if (p->active) Players_SetActive(idx, 0);
    Player_Reset(p);
    p->ai = 1;
    p->ai_cmds_out[0] = -1;
    p->input_keys = s_no_keys;
    Input_Clear(&p->input);
    p->movecamera_x = 0;
    p->movecamera_y = 0;
    p->pos.x = x;
    p->pos.y = y;
    p->pos.z = z;
    p->prev_pos = p->pos;
    p->vel.x = p->vel.y = p->vel.z = 0.0;
    Face(p, facing);
    Beu_ClampZ(p);
    Players_SetActive(idx, 1);
    return p;
}

static void Neutral(Player *p) { p->team_side = 0; p->team_index = 0; }

/* An item of `kind` appears. fly: thrown by `hero` with the weapon's throw velocity. */
/* Returns the slot used, -1 when there was none. */
static int PutItem(int kind, int durability, double x, double y, double z, int facing, int block_hero, int fly, int hero)
{
    const IKind *ik = &S.ik[kind];
    int slot = BeuWorld_Acquire(&S.w, 0, kind);
    BeuWorldSlot *ws;
    Player *p;
    double sc = Scale();
    if (slot < 0) return -1;
    p = Start(slot, x, y, z, facing);
    if (p == NULL) return -1;
    ws = &S.w.slot[slot];
    BeuWorld_Release(&S.w, slot);       /* start from a clean slot, then fill it */
    ws->state = fly ? BEU_WS_FLYING : BEU_WS_ITEM;
    ws->durability = durability;
    ws->lifetime = ik->def.lifetime;
    ws->owner = fly ? hero : 0;
    S.block[slot] = block_hero;
    Neutral(p);
    if (fly) {
        p->team_side = 1;               /* the flying weapon hits enemies with its own HitDef */
        p->team_index = 0;
        S.fvx[slot] = ik->def.w_throw_vx * sc * facing;
        S.fvy[slot] = ik->def.w_throw_vy * sc;
        S.fvz[slot] = ik->def.w_throw_vz * sc;
        if (ik->def.w_throw_state >= 0) Player_ChangeState(ik->def.w_throw_state, p);
    }
    return slot;
}

int Beu_World_Drop(const char *item, int chance, double x, double y, double z)
{
    int k;
    if (!S.built || !item || !item[0]) return 0;
    k = IKindOf(item);
    if (k < 0) return 0;
    if (!BeuWorld_Roll(&S.w, chance)) return 0;
    return PutItem(k, -1, x, y, z, 1, 0, 0, 0) >= 0;
}

static void PlaceLevel(void)
{
    const BeuLevel *lv = S.lv;
    double f = StageFactor();
    int i, k, s;
    if (lv == NULL) return;
    for (i = 0; i < lv->item_count; ++i) {
        k = IKindOf(lv->item[i].item);
        if (k < 0) continue;
        s = PutItem(k, -1, lv->item[i].x * f, lv->item[i].y * f, lv->item[i].z * f, 1, 0, 0, 0);
        if (s >= 0) S.w.slot[s].lifetime = 0;          /* the level's own items do not expire */
    }
    for (i = 0; i < lv->prop_count; ++i) {
        const BeuLvlProp *pr = &lv->prop[i];
        k = PKindOf(pr->def);
        if (k < 0) continue;
        for (s = 0; s < S.w.slot_count; ++s) {
            BeuWorldSlot *ws = &S.w.slot[s];
            Player *p;
            if (ws->type != 1 || ws->kind != k || ws->state != BEU_WS_FREE) continue;
            p = Start(s, pr->x * f, pr->y * f, pr->z * f, 1);
            if (p == NULL) break;
            p->team_side = 2;
            p->team_index = 1;
            ws->state = BEU_WS_PROP;
            ws->broken_ticks = 0;
            S.pidx[s] = i;
            break;
        }
    }
}

/* ---- effects on heroes ---- */

static int IsHero(const Player *p)
{
    return p != NULL && p->active && p->helper == 0 && p->team_side == 1 && p->index >= 1 && p->index < MAX_HEROES;
}

static void ApplyTake(Player *hero, int kind, int durability)
{
    GameVars *g = g_game;
    const IKind *ik = &S.ik[kind];
    BeuTake t;
    BeuGear *gear = &S.gear[hero->index];
    double sc = Scale();

    BeuItem_Take(&ik->def, kind, kind + 1, durability, gear, &t);
    if (t.life_add) {
        int life = hero->life + t.life_add;
        if (life > hero->life_max) life = hero->life_max;
        if (life < 1) life = 1;                 /* an item never defeats a hero */
        if (life != hero->life) Player_SetLife(hero, life);
    }
    if (t.power_add) Player_SetPower(hero, *hero->power_ref + t.power_add);
    S.score += t.score_add;
    if (ik->def.sound_group >= 0 && g->fight.snd != NULL) Sound_PlaySystem(g->fight.snd, ik->def.sound_group, -1, ik->def.sound_no, 100.0);
    if (t.dropped_kind >= 0)
        PutItem(t.dropped_kind, t.dropped_durability == 0 ? -1 : t.dropped_durability, hero->pos.x + hero->facing * 14.0 * sc, 0.0, hero->pos.z, hero->facing, hero->index, 0, 0);
    if (t.enter_state >= 0) Player_ChangeState(t.enter_state, hero);
}

void Beu_World_GiveItem(const char *item)
{
    GameVars *g = g_game;
    int k, i;
    if (!S.built || !item || !item[0]) return;
    k = IKindOf(item);
    if (k < 0) return;
    for (i = g->players_first; i <= g->players_last; i++) {
        Player *h = g->players[i];
        if (IsHero(h) && !IsDown(h)) ApplyTake(h, k, -1);
    }
}

/* ---- weapons held by heroes ---- */

static const BeuGear *GearOf(const Player *p)
{
    const Player *r = p;
    if (!Beu_IsActive() || !S.built || p == NULL) return NULL;
    if (p->root != NULL) r = p->root;
    if (r->index < 1 || r->index >= MAX_HEROES || r->team_side != 1) return NULL;
    return &S.gear[r->index];
}

int Beu_World_HeroWeaponId(const Player *p) { const BeuGear *g = GearOf(p); return g && g->kind >= 0 ? g->id : 0; }
int Beu_World_HeroWeaponType(const Player *p) { const BeuGear *g = GearOf(p); return g && g->kind >= 0 ? g->type : 0; }
int Beu_World_HeroWeaponDurability(const Player *p) { const BeuGear *g = GearOf(p); return g && g->kind >= 0 ? g->durability : 0; }
int Beu_World_HeroLives(const Player *p) { const BeuGear *g = GearOf(p); return g ? g->lives : 0; }
int Beu_World_HeroScore(const Player *p) { const BeuGear *g = GearOf(p); return g ? g->score : 0; }

static Player *RootOf(Player *p)
{
    Player *r = p->root != NULL ? p->root : p;
    if (!Beu_IsActive() || !S.built) return NULL;
    if (r->index < 1 || r->index >= MAX_HEROES || r->team_side != 1) return NULL;
    return r;
}

void Beu_Weapon_Drop(Player *p)
{
    Player *h = RootOf(p);
    int kind, dur;
    double sc = Scale();
    if (h == NULL || !BeuGear_Release(&S.gear[h->index], &kind, &dur)) return;
    PutItem(kind, dur == 0 ? -1 : dur, h->pos.x + h->facing * 14.0 * sc, 0.0, h->pos.z, h->facing, h->index, 0, 0);
}

void Beu_Weapon_Throw(Player *p)
{
    Player *h = RootOf(p);
    int kind, dur;
    double sc = Scale();
    if (h == NULL || !BeuGear_Release(&S.gear[h->index], &kind, &dur)) return;
    PutItem(kind, dur == 0 ? -1 : dur, h->pos.x + h->facing * 12.0 * sc, h->pos.y - 30.0 * sc, h->pos.z, h->facing, h->index, 1, h->index);
}

void Beu_Weapon_Break(Player *p)
{
    Player *h = RootOf(p);
    BeuGear *g;
    int state;
    if (h == NULL) return;
    g = &S.gear[h->index];
    if (g->kind < 0) return;
    state = g->break_state;
    BeuGear_Clear(g);
    if (state >= 0) Player_ChangeState(state, h);
}

void Beu_Weapon_OnHit(Player *att)
{
    Player *h = RootOf(att);
    BeuGear *g;
    int state;
    if (h == NULL) return;
    g = &S.gear[h->index];
    if (g->kind < 0) return;
    state = g->break_state;
    if (BeuGear_Wear(g, 1) && state >= 0) Player_ChangeState(state, h);
}

/* ---- per tick ---- */

int Beu_World_Tick1(Player *p)
{
    int s = SlotOf(p);
    if (s < 0) return 0;
    p->ai_cmds_out[0] = -1;
    p->movecamera_x = 0;
    p->movecamera_y = 0;
    return 1;
}

static void Remove(int slot)
{
    Player *p = S.pl[slot];
    if (p != NULL && p->active) Players_SetActive(p->index, 0);
    BeuWorld_Release(&S.w, slot);
}

static void Land(int slot)
{
    Player *p = S.pl[slot];
    BeuWorldSlot *ws = &S.w.slot[slot];
    if (p == NULL) return;
    Neutral(p);
    p->vel.x = p->vel.y = p->vel.z = 0.0;
    p->pos.y = 0.0;
    Player_ChangeState(0, p);
    ws->state = BEU_WS_ITEM;
    ws->age = 0;
    ws->owner = 0;
    S.block[slot] = 0;
}

static void TickFlying(int slot)
{
    Player *p = S.pl[slot];
    BeuWorldSlot *ws = &S.w.slot[slot];
    const IKind *ik = &S.ik[ws->kind];
    double sc = Scale();
    if (p == NULL) { Remove(slot); return; }
    if (ik->def.w_throw_state < 0) {            /* no state of its own: a plain arc */
        p->pos.x += S.fvx[slot];
        p->pos.y += S.fvy[slot];
        p->pos.z += S.fvz[slot];
        S.fvy[slot] += 0.45 * sc;
        Beu_ClampZ(p);
    }
    if ((p->pos.y >= 0.0 && ws->age > 2) || ws->age > MAX_FLIGHT) Land(slot);
}

static void TickProp(int slot)
{
    Player *p = S.pl[slot];
    BeuWorldSlot *ws = &S.w.slot[slot];
    const BeuLevel *lv = S.lv;
    const PKind *pk = &S.pk[ws->kind];
    int pi = S.pidx[slot];
    if (p == NULL) return;
    if (!IsDown(p)) return;
    if (ws->broken_ticks == 0) {
        const char *item = pk->def.drop_item;
        int chance = pk->def.drop_chance;
        S.score += pk->def.score;
        if (lv && pi >= 0 && pi < lv->prop_count && lv->prop[pi].drop_item[0]) { item = lv->prop[pi].drop_item; chance = lv->prop[pi].drop_chance; }
        if (item[0]) Beu_World_Drop(item, chance, p->pos.x, 0.0, p->pos.z);
    }
    ws->broken_ticks++;
    if (ws->broken_ticks >= BROKEN_LINGER) Remove(slot);
}

static void TickPickups(void)
{
    GameVars *g = g_game;
    double sc = Scale();
    int s, i;
    unsigned now[MAX_HEROES];

    memset(now, 0, sizeof now);
    for (i = 1; i < MAX_HEROES; ++i) {
        Player *h = g->players[i];
        int b;
        if (!IsHero(h)) continue;
        for (b = 0; b < 6; ++b) if (h->input.keys[KEY_A + b]) now[i] |= 1u << b;
    }
    for (s = 0; s < S.w.slot_count; ++s) {
        BeuWorldSlot *ws = &S.w.slot[s];
        const IKind *ik;
        Player *item = S.pl[s];
        if (ws->type != 0 || ws->state != BEU_WS_ITEM || item == NULL) continue;
        ik = &S.ik[ws->kind];
        for (i = 1; i < MAX_HEROES; ++i) {
            Player *h = g->players[i];
            BeuPickView v;
            if (!IsHero(h)) continue;
            memset(&v, 0, sizeof v);
            v.dx = (int)(item->pos.x - h->pos.x);
            v.dz = (int)(item->pos.z - h->pos.z);
            v.hero_grounded = h->statetype != STATETYPE_AIR;
            v.hero_can_take = !IsDown(h) && h->movetype != MOVETYPE_HIT;
            v.item_grounded = 1;
            v.button_pressed = (now[i] & ~S.held[i] & (1u << ik->def.button)) != 0;
            if (S.block[s] == i) {
                /* it was just dropped at this hero's feet: only after stepping away */
                int ax = v.dx < 0 ? -v.dx : v.dx, az = v.dz < 0 ? -v.dz : v.dz;
                if (ax > (int)(ik->def.range_x * sc) || az > (int)(ik->def.range_z * sc)) S.block[s] = 0;
                continue;
            }
            if (!BeuItem_CanPickup(&ik->def, &v, sc)) continue;
            ApplyTake(h, ws->kind, ws->durability);
            Remove(s);
            break;
        }
    }
    for (i = 1; i < MAX_HEROES; ++i) S.held[i] = now[i];
}

void Beu_World_Tick(void)
{
    int expired[BEU_WORLD_SLOTS], n, s;
    if (!S.built) return;
    if (!S.placed_level) { S.placed_level = 1; PlaceLevel(); }
    n = BeuWorld_Tick(&S.w, expired, BEU_WORLD_SLOTS);
    for (s = 0; s < n; ++s) {
        Player *p = S.pl[expired[s]];
        if (p != NULL && p->active) Players_SetActive(p->index, 0);
    }
    for (s = 0; s < S.w.slot_count; ++s) {
        const BeuWorldSlot *ws = &S.w.slot[s];
        if (ws->state == BEU_WS_FLYING) TickFlying(s);
        else if (ws->state == BEU_WS_PROP) TickProp(s);
    }
    TickPickups();
}
