#include "beu_pool.h"
#include <string.h>

void BeuPool_Init(BeuPool *p, unsigned seed, int max_alive, int tokens)
{
    memset(p, 0, sizeof *p);
    p->rng = seed ? seed : 1u;
    p->max_alive = max_alive < 1 ? 1 : max_alive;
    BeuTokens_Init(&p->tokens, tokens);
}

int BeuPool_AddSlot(BeuPool *p, int kind)
{
    BeuPoolSlot *s;
    if (p->slot_count >= BEU_POOL_SLOTS || kind < 0 || kind >= BEU_POOL_KINDS) return -1;
    s = &p->slot[p->slot_count];
    memset(s, 0, sizeof *s);
    s->kind = kind;
    s->wave = -1;
    BeuAi_Init(&s->brain);
    return p->slot_count++;
}

int BeuPool_Request(BeuPool *p, int kind, int count, int delay, int interval, int point, int wave, int from_kind, double fx, double fy, double fz)
{
    BeuSpawnReq *r;
    if (count < 1 || kind < 0 || kind >= BEU_POOL_KINDS) return 0;
    if (p->queue_count >= BEU_POOL_QUEUE) { p->dropped_requests++; return 0; }
    r = &p->queue[p->queue_count++];
    r->kind = kind;
    r->left = count;
    r->wait = delay < 0 ? 0 : delay;
    r->interval = interval < 0 ? 0 : interval;
    r->point = point;
    r->wave = wave;
    r->from_kind = from_kind;
    r->fx = fx; r->fy = fy; r->fz = fz;
    return 1;
}

static int FreeSlotOfKind(const BeuPool *p, int kind)
{
    int i;
    for (i = 0; i < p->slot_count; ++i) if (p->slot[i].kind == kind && p->slot[i].state == BEU_SLOT_FREE) return i;
    return -1;
}

void BeuPool_Tick(BeuPool *p, BeuPoolOut *out)
{
    int i;
    out->count = 0;
    /* requests are served in the order they were made; one that cannot start yet does not block the others */
    for (i = 0; i < p->queue_count; ++i) {
        BeuSpawnReq *r = &p->queue[i];
        if (r->wait > 0) { r->wait--; continue; }
        while (r->left > 0 && out->count < BEU_POOL_CMDS) {
            BeuSpawnCmd *c;
            int slot;
            if (p->alive >= p->max_alive) break;
            slot = FreeSlotOfKind(p, r->kind);
            if (slot < 0) break;
            c = &out->cmd[out->count++];
            c->slot = slot;
            c->kind = r->kind;
            c->point = r->point;
            c->wave = r->wave;
            c->from_kind = r->from_kind;
            c->fx = r->fx; c->fy = r->fy; c->fz = r->fz;
            c->jitter_x = BeuRand(&p->rng, 41) - 20;
            c->jitter_z = BeuRand(&p->rng, 9) - 4;
            c->z_roll = BeuRand(&p->rng, 100);
            p->slot[slot].state = BEU_SLOT_ALIVE;
            p->slot[slot].wave = r->wave;
            p->slot[slot].dead_ticks = 0;
            BeuAi_Init(&p->slot[slot].brain);
            p->alive++;
            r->left--;
            if (r->interval > 0) { r->wait = r->interval - 1; break; }      /* `interval` ticks between appearances */
        }
    }
    /* drop the finished requests, keeping the order of the rest */
    {
        int w = 0;
        for (i = 0; i < p->queue_count; ++i) if (p->queue[i].left > 0) p->queue[w++] = p->queue[i];
        p->queue_count = w;
    }
}

void BeuPool_Release(BeuPool *p, int slot)
{
    if (slot < 0 || slot >= p->slot_count || p->slot[slot].state != BEU_SLOT_ALIVE) return;
    BeuAi_Drop(&p->slot[slot].brain, &p->tokens, slot);
    p->slot[slot].state = BEU_SLOT_FREE;
    p->slot[slot].dead_ticks = 0;
    p->slot[slot].wave = -1;
    if (p->alive > 0) p->alive--;
}

int BeuPool_Count(const BeuPool *p, int kind)
{
    int i, n = 0;
    for (i = 0; i < p->slot_count; ++i) if (p->slot[i].state == BEU_SLOT_ALIVE && (kind < 0 || p->slot[i].kind == kind)) ++n;
    return n + BeuPool_Pending(p, kind);
}

int BeuPool_Pending(const BeuPool *p, int kind)
{
    int i, n = 0;
    for (i = 0; i < p->queue_count; ++i) if (kind < 0 || p->queue[i].kind == kind) n += p->queue[i].left;
    return n;
}
