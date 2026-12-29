#include "mugen.h"
#include "beu.h"
#include "beu_actor.h"
#include "beu_io.h"
#include "beu_engine.h"
#include "beu_enemy.h"
#include "beu_pool.h"
#include "beu_world.h"
#include "beu_fs.h"
#include <dirent.h>
#include <sys/stat.h>

#define MAX_KINDS BEU_POOL_KINDS
#define KEEP_HELPER_SLOTS 4         /* slots that stay available to helpers */
#define DEAD_LINGER 90              /* ticks a defeated enemy stays on the floor */
#define MAX_PER_KIND 8

typedef struct Kind {
    char name[BEU_NAME];
    char path[BEU_PATH];
    CharData *cd;
    BeuEnemyDef def;
    int total;                      /* enemies of this kind the level spawns, all waves and events */
    int slots;
    int line;
} Kind;

static struct {
    int built;
    int kind_count;
    Kind kind[MAX_KINDS];
    BeuPool pool;
    int hi;                         /* player index of slot 0; slot s lives at hi - s */
    int lo;                         /* lowest reserved player index */
    Player *pl[BEU_POOL_SLOTS];
    int score;
    int logged_door;
    const BeuLevel *lv;
    int tick;
    int last_life[BEU_POOL_SLOTS];  /* life at the previous tick, to notice who was hit */
    int hit_slot, hit_tick;         /* the enemy hit most recently (-1 none) and when */
} S;

void Beu_Actors_Visit(BeuIO *io)
{
    int i;
    BeuIO_Layout(io, S.kind_count);
    BeuIO_Pool(io, &S.pool);
    BeuIO_Int(io, &S.score);
    BeuIO_Int(io, &S.tick);
    for (i = 0; i < BEU_POOL_SLOTS; ++i) BeuIO_Int(io, &S.last_life[i]);
    BeuIO_IntR(io, &S.hit_slot, -1, BEU_POOL_SLOTS - 1);
    BeuIO_Int(io, &S.hit_tick);
}

static int s_no_keys[KEY_COUNT];
static int s_life_mul = 100;            /* percent of the enemies' life (pack rule life.mul) */

void Beu_Actors_SetLifeMul(int percent)
{
    s_life_mul = percent < 10 ? 10 : (percent > 1000 ? 1000 : percent);
}

/* ---- files through the engine ---- */

static int FsExists(void *user, const char *path)
{
    Stream *s;
    (void)user;
    s = Stream_OpenFile(path, "rb");
    if (s == NULL) return 0;
    Stream_Close(s);
    return 1;
}

/* Folders of a folder, found the way the engine opens files (case-insensitive names). Used by the pack scan. */
static int FsListDirs(void *user, const char *dir, void (*cb)(void *, const char *), void *cb_user)
{
    char real[512], full[1024];
    DIR *d;
    struct dirent *e;
    struct stat st;
    (void)user;
    Mugen_ResolvePath(dir, real, sizeof real);
    d = opendir(real[0] ? real : ".");
    if (d == NULL) return 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        snprintf(full, sizeof full, "%s/%s", real, e->d_name);
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) cb(cb_user, e->d_name);
    }
    closedir(d);
    return 1;
}

static int FsRead(void *user, const char *path, char **data, size_t *len)
{
    Stream *s;
    long size;
    char *buf;
    (void)user;
    s = Stream_OpenFile(path, "rb");
    if (s == NULL) return 0;
    Stream_Seek(s, 0, SEEK_END);
    size = Stream_Tell(s);
    Stream_Seek(s, 0, SEEK_SET);
    if (size < 0 || size > 4L * 1024 * 1024) { Stream_Close(s); return 0; }
    buf = (char *)malloc((size_t)size + 1);
    if (buf == NULL) { Stream_Close(s); return 0; }
    *len = Stream_Read(buf, 1, (size_t)size, s);
    buf[*len] = 0;
    Stream_Close(s);
    *data = buf;
    return 1;
}

static void LogDiag(const BeuDiag *d)
{
    int i;
    for (i = 0; i < d->count; ++i) {
        char line[BEU_DIAG_FILE + BEU_DIAG_TEXT + 32];
        BeuDiag_Format(&d->item[i], line, sizeof line);
        Log_Printf("BeatEmUp: %s\n", line);
    }
}

/* ---- kinds ---- */

static int KindOf(const char *name)
{
    int i;
    for (i = 0; i < S.kind_count; ++i) if (!Beu_Stricmp(S.kind[i].name, name)) return i;
    return -1;
}

static int AddKind(const char *name, int count, int line)
{
    int k = KindOf(name);
    if (k < 0) {
        if (S.kind_count >= MAX_KINDS) return -1;
        k = S.kind_count++;
        memset(&S.kind[k], 0, sizeof S.kind[k]);
        snprintf(S.kind[k].name, sizeof S.kind[k].name, "%s", name);
        S.kind[k].line = line;
    }
    S.kind[k].total += count;
    return k;
}

static void SplitDefPath(const char *path, char *dir, size_t dn, char *def, size_t fn)
{
    const char *slash = strrchr(path, '/');
    if (slash == NULL) { snprintf(dir, dn, "."); snprintf(def, fn, "%s", path); return; }
    snprintf(dir, dn, "%.*s", (int)(slash - path), path);
    snprintf(def, fn, "%s", slash + 1);
}

/* ---- slots ---- */

void Beu_Actor_SetMask(Player *p, int n)
{
    int bit = n - 1;
    p->pal_groups[0] = 0;
    if (bit < 32) { p->pal_groups[1] = 1u << bit; p->pal_groups[2] = 0; }
    else { p->pal_groups[1] = 0; p->pal_groups[2] = 1u << (n - 33); }
    p->pal_groups[3] = 0;
    p->pal_groups[4] = 0;
}

/* A slot as the helper allocator makes it (matchload.c): a player with no character. */
void Beu_Actor_RestoreSlot(int idx)
{
    GameVars *g = g_game;
    Player *p = Player_Create(NULL);
    if (p == NULL) return;
    g->players[idx] = p;
    p->index = idx;
    Beu_Actor_SetMask(p, idx);
}

int Beu_Actors_Ready(void) { return S.built; }

int Beu_Actors_LowSlot(void)
{
    GameVars *g = g_game;
    return S.built && S.hi >= S.lo ? S.lo : g->player_slots + 1;
}

int Beu_Actor_Reserved(int index)
{
    return S.built && index >= S.lo && index <= S.hi;
}

static int SlotOf(const Player *p)
{
    int s;
    if (!S.built || p == NULL || p->index < S.lo || p->index > S.hi) return -1;
    s = S.hi - p->index;
    return s < S.pool.slot_count && S.pl[s] == p ? s : -1;
}

int Beu_Actor_IsActor(const Player *p) { return SlotOf(p) >= 0; }

void Beu_Actors_Free(void)
{
    GameVars *g = g_game;
    int s, k;
    if (!S.built) { memset(&S, 0, sizeof S); return; }
    for (s = 0; s < S.pool.slot_count; ++s) {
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
    for (k = 0; k < S.kind_count; ++k) if (S.kind[k].cd != NULL) Char_Free(S.kind[k].cd);
    memset(&S, 0, sizeof S);
}

int Beu_Actors_Build(const BeuLevel *lv, const char *pack_dir, int max_alive)
{
    GameVars *g = g_game;
    BeuFs fs;
    BeuDiag *diag;
    int i, j, k, s, slots_total = 0, room;
    unsigned seed = 0x2545F491u;

    Beu_Actors_Free();
    if (g == NULL) return 0;
    memset(&fs, 0, sizeof fs);
    fs.exists = FsExists;
    fs.read = FsRead;
    S.lv = lv;
    for (i = 0; i < lv->wave_count; ++i)
        for (j = 0; j < lv->wave[i].spawn_count; ++j) {
            if (AddKind(lv->wave[i].spawn[j].enemy, lv->wave[i].spawn[j].count, lv->wave[i].spawn[j].line) < 0) goto too_many;
        }
    for (i = 0; i < lv->event_count; ++i)
        for (j = 0; j < lv->event[i].action_count; ++j) {
            const BeuLvlAction *a = &lv->event[i].action[j];
            if (a->kind == BEU_ACT_SPAWN && AddKind(a->text, (int)a->d[0], a->line) < 0) goto too_many;
        }
    if (S.kind_count == 0) { S.built = 1; S.lo = 1; S.hi = 0; BeuPool_Init(&S.pool, seed, 1, 2); return 1; }

    diag = (BeuDiag *)calloc(1, sizeof *diag);
    if (diag == NULL) { memset(&S, 0, sizeof S); return 0; }
    for (k = 0; k < S.kind_count; ++k) {
        Kind *kd = &S.kind[k];
        char dir[BEU_PATH], def[BEU_NAME + 8];
        if (!Beu_ResolveRef(&fs, pack_dir, kd->name, BEU_REF_ENEMY, kd->path, sizeof kd->path)) {
            Log_Printf("BeatEmUp: %s:%d: error: inimigo \"%s\" nao encontrado (procurei em %s/enemies/%s/%s.def e chars/%s/%s.def)\n",
                       lv->file, kd->line, kd->name, pack_dir, kd->name, kd->name, kd->name, kd->name);
            free(diag);
            Beu_Actors_Free();
            return 0;
        }
        BeuDiag_Clear(diag);
        BeuEnemy_Load(&kd->def, &fs, kd->path, diag);
        LogDiag(diag);
        if (diag->errors > 0) { free(diag); Beu_Actors_Free(); return 0; }
        SplitDefPath(kd->path, dir, sizeof dir, def, sizeof def);
        kd->cd = Char_Load(dir, def);
        if (kd->cd == NULL) {
            Log_Printf("BeatEmUp: %s: error: o personagem do inimigo \"%s\" nao carregou\n", kd->path, kd->name);
            free(diag);
            S.kind_count = k;          /* only the ones loaded so far are freed */
            Beu_Actors_Free();
            return 0;
        }
        kd->cd->char_index = -1;       /* not in the select list: never released through the player cache */
        kd->slots = kd->total < max_alive ? kd->total : max_alive;
        if (kd->slots > MAX_PER_KIND) kd->slots = MAX_PER_KIND;
        if (kd->slots < 1) kd->slots = 1;
        slots_total += kd->slots;
    }
    free(diag);

    room = g->player_slots - MUGEN_FIRST_HELPER + 1 - KEEP_HELPER_SLOTS;
    if (slots_total > BEU_POOL_SLOTS || slots_total > room) {
        Log_Printf("BeatEmUp: %s: error: a fase precisa de %d inimigos ao mesmo tempo e so cabem %d (reduza maxenemies ou aumente HelperMax)\n",
                   lv->file, slots_total, room < BEU_POOL_SLOTS ? room : BEU_POOL_SLOTS);
        S.built = 0;
        for (k = 0; k < S.kind_count; ++k) if (S.kind[k].cd) Char_Free(S.kind[k].cd);
        memset(&S, 0, sizeof S);
        return 0;
    }
    S.hi = g->player_slots;
    S.lo = S.hi - slots_total + 1;
    BeuPool_Init(&S.pool, seed, max_alive, 2);
    s = 0;
    for (k = 0; k < S.kind_count; ++k) {
        for (j = 0; j < S.kind[k].slots; ++j, ++s) {
            int idx = S.hi - s;
            Player *old = g->players[idx], *p;
            if (old != NULL && old->active) {
                Log_Printf("BeatEmUp: aviso: o slot %d estava em uso; inimigo \"%s\" nao criado\n", idx, S.kind[k].name);
                continue;
            }
            p = Player_Create(S.kind[k].cd);
            if (p == NULL) {
                Log_Printf("BeatEmUp: error: sem memoria para o inimigo \"%s\"\n", S.kind[k].name);
                S.pool.slot_count = s;
                S.built = 1;
                Beu_Actors_Free();
                return 0;
            }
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
            BeuPool_AddSlot(&S.pool, k);
        }
    }
    S.built = 1;
    S.hit_slot = -1;
    Log_Printf("BeatEmUp: %d tipo(s) de inimigo, %d ator(es) reservados nos slots %d a %d\n", S.kind_count, S.pool.slot_count, S.lo, S.hi);
    return 1;
too_many:
    Log_Printf("BeatEmUp: %s: error: mais de %d tipos de inimigo na mesma fase\n", lv->file, MAX_KINDS);
    memset(&S, 0, sizeof S);
    return 0;
}

/* ---- requests and spawning ---- */

void Beu_Actors_Request(const BeuLvlWave *wave, const BeuLvlSpawn *spawn, const BeuLvlAction *action)
{
    int k, wave_idx = -1;
    const char *name;
    int count, point, interval, from_kind;
    double fx = 0, fy = 0, fz = 0;
    if (!S.built) return;
    if (spawn != NULL && wave != NULL) {
        name = spawn->enemy; count = spawn->count; point = spawn->point; interval = wave->delay;
        from_kind = wave->from.kind; fx = wave->from.x; fy = wave->from.y; fz = wave->from.z;
        if (S.lv) wave_idx = (int)(wave - S.lv->wave);
    } else if (action != NULL) {
        name = action->text; count = (int)action->d[0]; point = 0; interval = 0;
        from_kind = action->from.kind; fx = action->from.x; fy = action->from.y; fz = action->from.z;
    } else return;
    k = KindOf(name);
    if (k < 0) return;
    if (!BeuPool_Request(&S.pool, k, count, 0, interval, point, wave_idx, from_kind, fx, fy, fz))
        Log_Printf("BeatEmUp: aviso: pedido de nascimento de \"%s\" descartado (fila cheia)\n", name);
}

static double Scale(void) { return g_gameCoord[0] / 320.0; }

static double StageFactor(void)
{
    GameVars *g = g_game;
    return g->stage.unit > 0.0 ? g_gameCoord[0] / g->stage.unit : 1.0;
}

static void Place(Player *p, const BeuSpawnCmd *c)
{
    GameVars *g = g_game;
    const BeuDepthCfg *d = Beu_Depth();
    double sc = Scale(), x, y = 0.0, z, span = d->zmax - d->zmin;

    switch (c->from_kind) {
    case BEU_FROM_LEFT: x = g->screen_left - 30.0 * sc - c->jitter_x * sc; break;
    case BEU_FROM_TOP: x = (g->screen_left + g->screen_right) * 0.5 + c->jitter_x * 4 * sc; y = -(double)g_targetHeight * 0.6; break;
    case BEU_FROM_POS: x = c->fx * StageFactor(); y = c->fy * StageFactor(); break;
    case BEU_FROM_DOOR:
        if (!S.logged_door) { S.logged_door = 1; Log_Printf("BeatEmUp: from = door:<id> ainda nao e executado (usa right)\n"); }
        /* fall through */
    default: x = g->screen_right + 30.0 * sc + c->jitter_x * sc; break;
    }
    if (c->from_kind == BEU_FROM_POS) z = c->fz * StageFactor();
    else if (c->point == 0) z = d->zmin + span * c->z_roll / 100.0;
    else z = d->zmin + span * ((c->point - 1) % 15) / 14.0;
    z += c->jitter_z * sc;
    p->pos.x = x;
    p->pos.y = y;
    p->pos.z = z;
    p->prev_pos = p->pos;
    Beu_ClampZ(p);
}

static void Spawn(const BeuSpawnCmd *c)
{
    GameVars *g = g_game;
    Player *p = S.pl[c->slot];
    int idx = S.hi - c->slot;
    int i, best = -1;
    double bd = 0;

    if (p == NULL || g->players[idx] != p) { BeuPool_Release(&S.pool, c->slot); return; }
    if (p->active) Players_SetActive(idx, 0);
    Player_Reset(p);                    /* state 0, full life, in control */
    if (s_life_mul != 100) {
        p->life_max = (int)((long long)p->life_max * s_life_mul / 100);
        if (p->life_max < 1) p->life_max = 1;
        p->life = p->life_max;
    }
    p->team_side = 2;
    p->team_index = 1;
    p->ai = 1;
    p->ai_cmds_out[0] = -1;
    p->input_keys = s_no_keys;
    Input_Clear(&p->input);
    p->movecamera_x = 0;
    p->movecamera_y = 0;
    Place(p, c);
    for (i = g->players_first; i <= g->players_last; i++) {
        Player *h = g->players[i];
        double d;
        if (h == NULL || !h->active || h->helper != 0 || h->team_side != 1) continue;
        d = fabs(h->pos.x - p->pos.x);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    p->facing = 1;
    if (best >= 0) p->facing = g->players[best]->pos.x >= p->pos.x ? 1 : -1;
    else p->facing = p->pos.x > (g->screen_left + g->screen_right) * 0.5 ? -1 : 1;
    Players_SetActive(idx, 1);
    S.last_life[c->slot] = p->life;
}

/* ---- per tick ---- */

static int IsDown(const Player *p) { return p->life <= 0 || p->alive == 0; }

void Beu_Actors_Tick(void)
{
    BeuPoolOut out;
    int s, i;
    if (!S.built || S.pool.slot_count == 0) return;
    S.tick++;
    for (s = 0; s < S.pool.slot_count; ++s) {
        BeuPoolSlot *sl = &S.pool.slot[s];
        Player *p = S.pl[s];
        if (sl->state != BEU_SLOT_ALIVE || p == NULL) continue;
        if (p->life < S.last_life[s]) { S.hit_slot = s; S.hit_tick = S.tick; }
        S.last_life[s] = p->life;
        if (IsDown(p)) {
            if (sl->dead_ticks == 0) {
                const BeuEnemyDef *def = &S.kind[sl->kind].def;
                S.score += def->score;
                BeuAi_Drop(&sl->brain, &S.pool.tokens, s);
                {
                    /* the wave's drop wins over the enemy's own */
                    const BeuLvlWave *w = S.lv && sl->wave >= 0 && sl->wave < S.lv->wave_count ? &S.lv->wave[sl->wave] : NULL;
                    if (w && w->drop_item[0]) Beu_World_Drop(w->drop_item, w->drop_chance, p->pos.x, 0.0, p->pos.z);
                    else if (def->drop_item[0]) Beu_World_Drop(def->drop_item, def->drop_chance, p->pos.x, 0.0, p->pos.z);
                }
            }
            sl->dead_ticks++;
            if (sl->dead_ticks >= DEAD_LINGER) {
                if (p->active) Players_SetActive(p->index, 0);
                BeuPool_Release(&S.pool, s);
            }
        }
    }
    BeuPool_Tick(&S.pool, &out);
    for (i = 0; i < out.count; ++i) Spawn(&out.cmd[i]);
}

int Beu_Actors_NumEnemy(const char *name)
{
    int k = -1, s, n = 0;
    if (!S.built) return 0;
    if (name != NULL) { k = KindOf(name); if (k < 0) return 0; }
    for (s = 0; s < S.pool.slot_count; ++s) {
        const BeuPoolSlot *sl = &S.pool.slot[s];
        if (sl->state == BEU_SLOT_ALIVE && (k < 0 || sl->kind == k) && sl->dead_ticks == 0 && S.pl[s] != NULL && !IsDown(S.pl[s])) ++n;
    }
    return n + BeuPool_Pending(&S.pool, k);
}

int Beu_Actors_Score(void) { return S.score; }

#define BAR_SHOW_TICKS 180

int Beu_Actors_Bars(BeuBar *out, int max)
{
    int s, n = 0;
    if (!S.built) return 0;
    for (s = 0; s < S.pool.slot_count && n < max; ++s) {
        const BeuPoolSlot *sl = &S.pool.slot[s];
        const Player *p = S.pl[s];
        const BeuEnemyDef *def;
        int boss;
        if (sl->state != BEU_SLOT_ALIVE || p == NULL || !p->active) continue;
        def = &S.kind[sl->kind].def;
        boss = def->lifebar == BEU_LIFEBAR_BOSS;
        if (def->lifebar == BEU_LIFEBAR_NONE) continue;
        if (!boss && !(S.hit_slot == s && S.tick - S.hit_tick < BAR_SHOW_TICKS)) continue;
        snprintf(out[n].name, sizeof out[n].name, "%s", def->display[0] ? def->display : p->data->displayname);
        out[n].life = p->life < 0 ? 0 : p->life;
        out[n].max = p->life_max < 1 ? 1 : p->life_max;
        out[n].boss = boss;
        ++n;
    }
    return n;
}

/* ---- the brain feeding the input ---- */

static void Hold(InputBuf *in, int key, int want)
{
    int held = in->keys[key] != 0;
    if (want && !held) PlayerInput_Push(in, key);
    else if (!want && held) PlayerInput_Push(in, key | 0x10);
}

int Beu_Actor_Tick(Player *p)
{
    GameVars *g = g_game;
    BeuAiView v;
    BeuAiOut o;
    const Kind *kd;
    int s = SlotOf(p), i;
    unsigned keys, fwd;

    if (s < 0) return 0;
    p->ai_cmds_out[0] = -1;
    p->movecamera_x = 0;
    p->movecamera_y = 0;
    if (!p->active || S.pool.slot[s].state != BEU_SLOT_ALIVE) return 1;
    if (IsDown(p)) { Hold(&p->input, KEY_RIGHT, 0); Hold(&p->input, KEY_LEFT, 0); Hold(&p->input, KEY_JUMP, 0); Hold(&p->input, KEY_CROUCH, 0); Hold(&p->input, KEY_A, 0); Hold(&p->input, KEY_B, 0); Hold(&p->input, KEY_C, 0); Hold(&p->input, KEY_X, 0); Hold(&p->input, KEY_Y, 0); Hold(&p->input, KEY_Z, 0); return 1; }
    kd = &S.kind[S.pool.slot[s].kind];
    memset(&v, 0, sizeof v);
    v.x = (int)p->pos.x;
    v.z = (int)p->pos.z;
    v.can_act = p->movetype == MOVETYPE_IDLE && p->ctrl != 0 && p->statetype != STATETYPE_AIR;
    for (i = g->players_first; i <= g->players_last && v.hero_count < BEU_AI_MAX_HEROES; i++) {
        Player *h = g->players[i];
        if (h == NULL || !h->active || h->helper != 0 || h->team_side != 1 || IsDown(h)) continue;
        v.hx[v.hero_count] = (int)h->pos.x;
        v.hz[v.hero_count] = (int)h->pos.z;
        v.hero_count++;
    }
    v.range_x = (int)(kd->def.range_x * Scale());
    v.range_z = (int)(kd->def.range_z * Scale());
    v.aggression = kd->def.aggression;
    v.uses_token = kd->def.token;
    v.grab_chance = kd->def.grab_chance;
    BeuAi_Think(&S.pool.slot[s].brain, &S.pool.tokens, s, &v, &S.pool.rng, &o);
    keys = o.keys;
    /* the buffer holds directions relative to the facing: RIGHT = forward, LEFT = back */
    fwd = p->facing >= 0 ? BEU_K_RIGHT : BEU_K_LEFT;
    Hold(&p->input, KEY_RIGHT, (keys & fwd) != 0);
    Hold(&p->input, KEY_LEFT, (keys & (BEU_K_RIGHT | BEU_K_LEFT) & ~fwd) != 0);
    Hold(&p->input, KEY_JUMP, (keys & BEU_K_UP) != 0);        /* up = away from the camera */
    Hold(&p->input, KEY_CROUCH, (keys & BEU_K_DOWN) != 0);
    {
        /* the attack and grab keys are buttons of the author's choosing; each one is held or released, never left over */
        static const int button[6] = { KEY_A, KEY_B, KEY_C, KEY_X, KEY_Y, KEY_Z };
        int b;
        for (b = 0; b < 6; ++b) {
            int want = (b == kd->def.attack_btn && (keys & BEU_K_ATTACK) != 0) || (b == kd->def.grab_btn && (keys & BEU_K_GRAB) != 0);
            Hold(&p->input, button[b], want);
        }
    }
    return 1;
}

/* ---- shared with beu_world.c ---- */

void Beu_EngineFs(BeuFs *fs)
{
    memset(fs, 0, sizeof *fs);
    fs->exists = FsExists;
    fs->read = FsRead;
    fs->list_dirs = FsListDirs;
}

void Beu_LogDiag(const BeuDiag *d) { LogDiag(d); }

int Beu_Actors_DropNames(char names[][BEU_NAME], int max)
{
    int k, n = 0, i;
    if (!S.built) return 0;
    for (k = 0; k < S.kind_count && n < max; ++k) {
        const char *d = S.kind[k].def.drop_item;
        if (!d[0]) continue;
        for (i = 0; i < n; ++i) if (!Beu_Stricmp(names[i], d)) break;
        if (i == n) snprintf(names[n++], BEU_NAME, "%s", d);
    }
    return n;
}
