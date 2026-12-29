#include "beu_io.h"
#include "beu_director.h"
#include "beu_pool.h"
#include "beu_item.h"
#include <string.h>

void BeuIO_Count(BeuIO *io) { memset(io, 0, sizeof(*io)); io->mode = BEU_IO_COUNT; io->ok = 1; }
void BeuIO_Save(BeuIO *io, void *buf, size_t cap)
{
    memset(io, 0, sizeof(*io));
    io->mode = BEU_IO_SAVE; io->ok = 1; io->buf = (unsigned char *)buf; io->cap = cap;
}
void BeuIO_Load(BeuIO *io, const void *buf, size_t len, int apply)
{
    memset(io, 0, sizeof(*io));
    io->mode = BEU_IO_LOAD; io->ok = 1; io->apply = apply; io->buf = (unsigned char *)buf; io->cap = len;
}
void BeuIO_Hash(BeuIO *io) { memset(io, 0, sizeof(*io)); io->mode = BEU_IO_HASH; io->ok = 1; io->hash = 2166136261u; }

/* The single place bytes move. SAVE/HASH read p, LOAD fills p (only when applying). */
static void Move(BeuIO *io, unsigned char *p, size_t n)
{
    size_t i;
    if (!io->ok) return;
    switch (io->mode) {
    case BEU_IO_COUNT: io->pos += n; break;
    case BEU_IO_HASH:
        for (i = 0; i < n; ++i) io->hash = (io->hash ^ p[i]) * 16777619u;
        io->pos += n;
        break;
    case BEU_IO_SAVE:
        if (io->pos + n > io->cap) { io->ok = 0; return; }
        memcpy(io->buf + io->pos, p, n);
        io->pos += n;
        break;
    default:
        if (io->pos + n > io->cap) { io->ok = 0; return; }
        if (io->apply) memcpy(p, io->buf + io->pos, n);
        io->pos += n;
        break;
    }
}

/* Integers are 4 little-endian bytes whatever the host. LOAD returns the value read (0 after a failure). */
static uint32_t Get32(BeuIO *io, uint32_t v)
{
    unsigned char b[4];
    if (io->mode == BEU_IO_LOAD) {
        if (!io->ok) return 0;
        if (io->pos + 4 > io->cap) { io->ok = 0; return 0; }
        memcpy(b, io->buf + io->pos, 4);
        io->pos += 4;
        return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    }
    b[0] = (unsigned char)v; b[1] = (unsigned char)(v >> 8); b[2] = (unsigned char)(v >> 16); b[3] = (unsigned char)(v >> 24);
    Move(io, b, 4);
    return v;
}

void BeuIO_Layout(BeuIO *io, int local)
{
    uint32_t r = Get32(io, (uint32_t)local);
    if (io->mode == BEU_IO_LOAD && io->ok && (int)r != local) io->ok = 0;
}
void BeuIO_Uint(BeuIO *io, unsigned *v)
{
    uint32_t r = Get32(io, (uint32_t)*v);
    if (io->mode == BEU_IO_LOAD && io->ok && io->apply) *v = r;
}
void BeuIO_Int(BeuIO *io, int *v)
{
    uint32_t r = Get32(io, (uint32_t)*v);
    if (io->mode == BEU_IO_LOAD && io->ok && io->apply) *v = (int)r;
}
void BeuIO_IntR(BeuIO *io, int *v, int lo, int hi)
{
    uint32_t r = Get32(io, (uint32_t)*v);
    if (io->mode == BEU_IO_LOAD) {
        int x = (int)r;
        if (!io->ok) return;
        if (x < lo || x > hi) { io->ok = 0; return; }
        if (io->apply) *v = x;
    } else if (*v < lo || *v > hi) {
        /* A value outside its own limit while saving or hashing is a bug elsewhere; keep the bytes, do not hide it. */
    }
}
void BeuIO_Byte(BeuIO *io, unsigned char *v)
{
    unsigned char b = *v;
    if (io->mode == BEU_IO_LOAD) {
        if (!io->ok) return;
        if (io->pos + 1 > io->cap) { io->ok = 0; return; }
        b = io->buf[io->pos++];
        if (io->apply) *v = b;
    } else Move(io, &b, 1);
}
void BeuIO_Double(BeuIO *io, double *v)
{
    uint64_t bits = 0;
    uint32_t lo, hi;
    if (io->mode != BEU_IO_LOAD) memcpy(&bits, v, 8);
    lo = Get32(io, (uint32_t)bits);
    hi = Get32(io, (uint32_t)(bits >> 32));
    if (io->mode == BEU_IO_LOAD && io->ok && io->apply) {
        bits = (uint64_t)lo | (uint64_t)hi << 32;
        memcpy(v, &bits, 8);
    }
}
void BeuIO_Float(BeuIO *io, float *v)
{
    uint32_t bits = 0, r;
    if (io->mode != BEU_IO_LOAD) memcpy(&bits, v, 4);
    r = Get32(io, bits);
    if (io->mode == BEU_IO_LOAD && io->ok && io->apply) memcpy(v, &r, 4);
}
void BeuIO_Bytes(BeuIO *io, void *p, size_t n)
{
    Move(io, (unsigned char *)p, n);
}

/* ---- structures ---- */

void BeuIO_Director(BeuIO *io, BeuDirector *d)
{
    int i;
    BeuIO_Int(io, &d->started);
    BeuIO_IntR(io, &d->section, 0, 1 << 20);
    BeuIO_Int(io, &d->section_time);
    BeuIO_Int(io, &d->level_time);
    BeuIO_Int(io, &d->lock);
    BeuIO_Int(io, &d->has_bound);
    BeuIO_Int(io, &d->bound_x0);
    BeuIO_Int(io, &d->bound_x1);
    BeuIO_Int(io, &d->cam_floor);
    for (i = 0; i < BEU_LEVEL_VARS; ++i) BeuIO_Int(io, &d->var[i]);
    BeuIO_Int(io, &d->done);
    BeuIO_Int(io, &d->game_over);
    for (i = 0; i < BEU_LVL_WAVES; ++i) BeuIO_Byte(io, &d->wave_fired[i]);
    for (i = 0; i < BEU_LVL_EVENTS; ++i) BeuIO_Byte(io, &d->event_fired[i]);
}

void BeuIO_DirOut(BeuIO *io, BeuDirOut *o)
{
    BeuIO_Int(io, &o->lock);
    BeuIO_Int(io, &o->has_bound);
    BeuIO_Int(io, &o->bound_x0);
    BeuIO_Int(io, &o->bound_x1);
    BeuIO_Int(io, &o->go);
    BeuIO_Int(io, &o->section_changed);
    BeuIO_Int(io, &o->level_done);
    BeuIO_Int(io, &o->game_over);
    BeuIO_Int(io, &o->spawn_requested);
    BeuIO_Int(io, &o->actions_dropped);
    /* The action list points into the level and is rebuilt at the next tick: it is not part of the state. */
    if (io->mode == BEU_IO_LOAD && io->ok && io->apply) o->action_count = 0;
}

static void Brain(BeuIO *io, BeuAiBrain *b)
{
    BeuIO_IntR(io, &b->mode, 0, 3);
    BeuIO_Int(io, &b->timer);
    BeuIO_Int(io, &b->cooldown);
    BeuIO_IntR(io, &b->target, -1, BEU_AI_MAX_HEROES - 1);
    BeuIO_Int(io, &b->retarget);
    BeuIO_IntR(io, &b->strafe_dir, -1, 1);
    BeuIO_Int(io, &b->strafe_left);
    BeuIO_IntR(io, &b->has_token, 0, 1);
    BeuIO_IntR(io, &b->grab, 0, 1);
}

void BeuIO_Pool(BeuIO *io, BeuPool *p)
{
    int i;
    BeuIO_Uint(io, &p->rng);
    BeuIO_IntR(io, &p->max_alive, 1, 64);
    BeuIO_Layout(io, p->slot_count);              /* the slots are built when the level starts: not state */
    BeuIO_IntR(io, &p->alive, 0, BEU_POOL_SLOTS);
    BeuIO_Int(io, &p->dropped_requests);
    for (i = 0; i < BEU_POOL_SLOTS; ++i) {
        BeuPoolSlot *s = &p->slot[i];
        BeuIO_IntR(io, &s->state, BEU_SLOT_FREE, BEU_SLOT_ALIVE);
        BeuIO_IntR(io, &s->kind, -1, BEU_POOL_KINDS - 1);
        BeuIO_IntR(io, &s->wave, -1, BEU_LVL_WAVES - 1);
        BeuIO_Int(io, &s->dead_ticks);
        Brain(io, &s->brain);
    }
    BeuIO_IntR(io, &p->queue_count, 0, BEU_POOL_QUEUE);
    for (i = 0; i < BEU_POOL_QUEUE; ++i) {
        BeuSpawnReq *q = &p->queue[i];
        BeuIO_IntR(io, &q->kind, -1, BEU_POOL_KINDS - 1);
        BeuIO_Int(io, &q->left);
        BeuIO_Int(io, &q->wait);
        BeuIO_Int(io, &q->interval);
        BeuIO_IntR(io, &q->point, 0, 15);
        BeuIO_IntR(io, &q->wave, -1, BEU_LVL_WAVES - 1);
        BeuIO_Int(io, &q->from_kind);
        BeuIO_Double(io, &q->fx);
        BeuIO_Double(io, &q->fy);
        BeuIO_Double(io, &q->fz);
    }
    BeuIO_IntR(io, &p->tokens.max, 0, BEU_TOKEN_MAX);
    for (i = 0; i < BEU_TOKEN_MAX; ++i) BeuIO_IntR(io, &p->tokens.holder[i], -1, BEU_POOL_SLOTS - 1);
}

void BeuIO_Gear(BeuIO *io, BeuGear *g)
{
    BeuIO_Int(io, &g->kind);
    BeuIO_Int(io, &g->id);
    BeuIO_Int(io, &g->type);
    BeuIO_Int(io, &g->durability);
    BeuIO_Int(io, &g->infinite);
    BeuIO_Int(io, &g->statebase);
    BeuIO_Int(io, &g->break_state);
    BeuIO_Int(io, &g->lives);
    BeuIO_Int(io, &g->score);
}

void BeuIO_World(BeuIO *io, BeuWorld *w)
{
    int i;
    BeuIO_Uint(io, &w->rng);
    BeuIO_Layout(io, w->slot_count);
    for (i = 0; i < BEU_WORLD_SLOTS; ++i) {
        BeuWorldSlot *s = &w->slot[i];
        BeuIO_IntR(io, &s->state, BEU_WS_FREE, BEU_WS_FLYING);
        BeuIO_IntR(io, &s->type, 0, 1);
        BeuIO_Int(io, &s->kind);
        BeuIO_Int(io, &s->durability);
        BeuIO_Int(io, &s->age);
        BeuIO_Int(io, &s->lifetime);
        BeuIO_Int(io, &s->owner);
        BeuIO_Int(io, &s->broken_ticks);
        BeuIO_Int(io, &s->drop_kind);
        BeuIO_Int(io, &s->drop_chance);
    }
}
