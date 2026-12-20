#include "toysim.h"
#include <string.h>

static uint32_t Rnd(ToyState *s)
{
    uint64_t v = ((uint64_t)s->rng_hi << 32) | s->rng_lo;
    v = (v * 1103515245ull + 12345ull) % 2147483648ull;
    s->rng_lo = (uint32_t)v;
    s->rng_hi = (uint32_t)(v >> 32);
    return (uint32_t)(v >> 8);
}

static void StartRound(ToyState *s)
{
    int i;
    for (i = 0; i < 2; i++) {
        ToyFighter *f = &s->f[i];
        f->x = i == 0 ? -100 : 100;
        f->y = 0;
        f->vx = f->vy = 0;
        f->life = 300;
        f->state = 0;
        f->state_time = 0;
        f->cooldown = 0;
        f->combo = 0;
    }
    memset(s->pr, 0, sizeof(s->pr));
    memset(s->hp, 0, sizeof(s->hp));
    s->round_state = 0;
    s->round_timer = 0;
}

void Toy_Init(Toy *t)
{
    memset(t, 0, sizeof(*t));
    t->st.rng_lo = 12345;
    t->st.round = 1;
    StartRound(&t->st);
}

void Toy_Step(Toy *t, const RbInput in[2], int replay)
{
    ToyState *s = &t->st;
    int i, j;
    int had_proj = 0;

    if (replay) {
        t->replay_steps++;
    } else {
        t->normal_steps++;
    }
#define EFFECT() do { if (replay) t->effects_suppressed++; else t->effects++; } while (0)
    s->frame++;
    s->clock++;
    if (s->round_state == 1) {          /* KO: wait, then next round */
        if (++s->round_timer >= 40) {
            s->round++;
            StartRound(s);
            t->round_changes++;
        }
        return;
    }
    for (i = 0; i < 2; i++) {
        ToyFighter *f = &s->f[i];
        int dir = i == 0 ? 1 : -1;
        f->vx = 0;
        if (in[i] & IN_LEFT) f->vx = -3;
        if (in[i] & IN_RIGHT) f->vx = 3;
        if ((in[i] & IN_JUMP) && f->y == 0) { f->vy = 9; EFFECT(); }
        if ((in[i] & IN_ATTACK) && f->cooldown == 0) {
            for (j = 0; j < TOY_MAX_PROJ; j++) {
                if (!s->pr[j].active) {
                    s->pr[j].active = 1; s->pr[j].owner = i; s->pr[j].x = f->x + dir * 20;
                    s->pr[j].vx = dir * (4 + (int32_t)(Rnd(s) % 3)); s->pr[j].life = 80;
                    f->cooldown = 18; EFFECT();
                    break;
                }
            }
        }
        if ((in[i] & IN_HELPER) && f->cooldown == 0) {
            for (j = 0; j < TOY_MAX_HELPER; j++) {
                if (!s->hp[j].active) {
                    s->hp[j].active = 1; s->hp[j].owner = i; s->hp[j].x = f->x + dir * 30; s->hp[j].timer = 25;
                    f->cooldown = 30;
                    break;
                }
            }
        }
        if (f->cooldown > 0) f->cooldown--;
        f->x += f->vx;
        if (f->x < -200) f->x = -200;
        if (f->x > 200) f->x = 200;
        if (f->y > 0 || f->vy > 0) { f->y += f->vy; f->vy -= 1; if (f->y <= 0) { f->y = 0; f->vy = 0; } }
        f->state_time++;
    }
    for (j = 0; j < TOY_MAX_PROJ; j++) {
        ToyProj *p = &s->pr[j];
        if (!p->active) continue;
        had_proj = 1;
        p->x += p->vx;
        if (--p->life <= 0) { p->active = 0; continue; }
        ToyFighter *tg = &s->f[1 - p->owner];
        if (p->x > tg->x - 12 && p->x < tg->x + 12 && tg->y < 20) {
            tg->life -= 20 + (int32_t)(Rnd(s) % 8);
            s->f[p->owner].combo++;
            p->active = 0;
            EFFECT();
        }
    }
    for (j = 0; j < TOY_MAX_HELPER; j++) {
        ToyHelper *h = &s->hp[j];
        if (!h->active) continue;
        had_proj = 1;
        h->x += s->f[h->owner].x < s->f[1 - h->owner].x ? 1 : -1;
        ToyFighter *tg = &s->f[1 - h->owner];
        if (h->x > tg->x - 10 && h->x < tg->x + 10 && tg->y < 15) { tg->life -= 7; h->active = 0; EFFECT(); }
        else if (--h->timer <= 0) h->active = 0;
    }
    t->proj_frames += had_proj;
    s->cam_x = (s->f[0].x + s->f[1].x) / 2;
    for (i = 0; i < 2; i++) {
        if (s->f[i].life <= 0) {
            s->wins[1 - i]++;
            s->round_state = 1;
            s->round_timer = 0;
            EFFECT();
            break;
        }
    }
}

uint32_t Toy_Hash(const ToyState *s)
{
    const uint8_t *b = (const uint8_t *)s;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < sizeof(*s); i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

/* Scripted controls: held directions with changes every few frames, and attacks. */
RbInput Toy_Script(int player, int32_t frame)
{
    uint32_t x = (uint32_t)frame / 7u * 2654435761u + (uint32_t)player * 40503u;
    RbInput in = 0;
    x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15;
    if ((x & 3) == 0) in |= IN_LEFT;
    else if ((x & 3) == 1) in |= IN_RIGHT;
    if (((x >> 4) & 7) == 0 || (player == 0 && frame % 23 == 5)) in |= IN_ATTACK;
    if (((x >> 8) & 15) == 0) in |= IN_JUMP;
    if (((x >> 12) & 15) == 1) in |= IN_HELPER;
    if (frame % 9 == 3) in |= IN_ATTACK;
    return in;
}

static size_t Sz(void *u) { (void)u; return sizeof(ToyState); }
static size_t Sv(void *u, void *b, size_t capacity)
{
    Toy *t = (Toy *)u;
    if (capacity < sizeof(ToyState)) return 0;
    memcpy(b, &t->st, sizeof(ToyState));
    if (t->broken_save) memset(((ToyState *)b)->pr, 0, sizeof(((ToyState *)b)->pr));
    return sizeof(ToyState);
}
static int Ld(void *u, const void *b, size_t size)
{
    if (size != sizeof(ToyState)) return 0;
    memcpy(&((Toy *)u)->st, b, sizeof(ToyState));
    return 1;
}
static void St(void *u, const RbInput in[2], int r) { Toy_Step((Toy *)u, in, r); }
static uint32_t Hs(void *u) { return Toy_Hash(&((Toy *)u)->st); }

RbCallbacks Toy_Callbacks(Toy *t)
{
    RbCallbacks cb;
    cb.user = t; cb.state_size = Sz; cb.save = Sv; cb.load = Ld; cb.step = St; cb.hash = Hs;
    return cb;
}
