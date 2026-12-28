#include "beu_ai.h"
#include <string.h>

int BeuRand(unsigned *state, int n)
{
    unsigned s = *state;
    s = s * 1664525u + 1013904223u;
    *state = s;
    if (n <= 1) return 0;
    return (int)((s >> 8) % (unsigned)n);
}

void BeuTokens_Init(BeuTokens *t, int max)
{
    int i;
    if (max < 0) max = 0;
    if (max > BEU_TOKEN_MAX) max = BEU_TOKEN_MAX;
    t->max = max;
    for (i = 0; i < BEU_TOKEN_MAX; ++i) t->holder[i] = -1;
}

int BeuTokens_Held(const BeuTokens *t, int slot)
{
    int i;
    for (i = 0; i < t->max; ++i) if (t->holder[i] == slot) return 1;
    return 0;
}

int BeuTokens_Take(BeuTokens *t, int slot)
{
    int i;
    if (BeuTokens_Held(t, slot)) return 1;
    for (i = 0; i < t->max; ++i) {
        if (t->holder[i] < 0) { t->holder[i] = slot; return 1; }
    }
    return 0;
}

void BeuTokens_Release(BeuTokens *t, int slot)
{
    int i;
    for (i = 0; i < BEU_TOKEN_MAX; ++i) if (t->holder[i] == slot) t->holder[i] = -1;
}

void BeuAi_Init(BeuAiBrain *b)
{
    memset(b, 0, sizeof *b);
    b->mode = BEU_AI_APPROACH;
    b->target = -1;
    b->cooldown = 30;               /* a short breath after arriving */
}

void BeuAi_Drop(BeuAiBrain *b, BeuTokens *tokens, int slot)
{
    BeuTokens_Release(tokens, slot);
    b->has_token = 0;
}

static int Abs(int v) { return v < 0 ? -v : v; }

static int Nearest(const BeuAiView *v)
{
    int i, best = -1, bd = 0;
    for (i = 0; i < v->hero_count && i < BEU_AI_MAX_HEROES; ++i) {
        int d = Abs(v->hx[i] - v->x) + 2 * Abs(v->hz[i] - v->z);
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}

static void SetMode(BeuAiBrain *b, int mode)
{
    b->mode = mode;
    b->timer = 0;
}

/* keys that move toward (tx, tz) until inside the box (rx, rz); `away` flips the direction */
static unsigned Steer(const BeuAiView *v, int tx, int tz, int rx, int rz, int away)
{
    unsigned k = 0;
    int dx = tx - v->x, dz = tz - v->z;
    if (Abs(dx) > rx) k |= dx > 0 ? BEU_K_RIGHT : BEU_K_LEFT;
    if (Abs(dz) > rz) k |= dz > 0 ? BEU_K_DOWN : BEU_K_UP;
    if (away) {
        unsigned f = 0;
        if (k & BEU_K_RIGHT) f |= BEU_K_LEFT;
        if (k & BEU_K_LEFT) f |= BEU_K_RIGHT;
        if (k & BEU_K_UP) f |= BEU_K_DOWN;
        if (k & BEU_K_DOWN) f |= BEU_K_UP;
        k = f;
    }
    return k;
}

void BeuAi_Think(BeuAiBrain *b, BeuTokens *tokens, int slot, const BeuAiView *v, unsigned *rng, BeuAiOut *out)
{
    int tx, tz, dx, dz, in_range;
    int aggr = v->aggression < 0 ? 0 : (v->aggression > 100 ? 100 : v->aggression);

    out->keys = 0;
    b->timer++;
    if (b->cooldown > 0) b->cooldown--;
    if (v->hero_count <= 0) {                       /* nobody to fight: stand still, keep nothing */
        BeuAi_Drop(b, tokens, slot);
        SetMode(b, BEU_AI_APPROACH);
        return;
    }
    if (b->retarget > 0) b->retarget--;
    if (b->target < 0 || b->target >= v->hero_count || b->retarget == 0) {
        b->target = Nearest(v);
        b->retarget = 20;
    }
    tx = v->hx[b->target];
    tz = v->hz[b->target];
    dx = tx - v->x;
    dz = tz - v->z;
    in_range = Abs(dx) <= v->range_x && Abs(dz) <= v->range_z;

    switch (b->mode) {
    case BEU_AI_APPROACH:
        if (!v->can_act) {                          /* hit or busy: a token held for nothing would starve the others */
            if (b->has_token) BeuAi_Drop(b, tokens, slot);
            break;
        }
        if (in_range && b->cooldown == 0) {
            int want = 1;
            if (v->uses_token) want = BeuTokens_Take(tokens, slot);
            b->has_token = want;
            if (want && BeuRand(rng, 100) < 30 + aggr * 70 / 100) {
                /* a grab only from close by: inside two thirds of the attack range in x */
                b->grab = v->grab_chance > 0 && Abs(dx) <= v->range_x * 2 / 3 && BeuRand(rng, 100) < v->grab_chance;
                SetMode(b, BEU_AI_ATTACK);
                break;
            }
            if (!want) { SetMode(b, BEU_AI_CIRCLE); break; }
            /* has the token but chose to wait a moment */
            b->cooldown = 6 + BeuRand(rng, 20);
            break;
        }
        out->keys = Steer(v, tx, tz, v->range_x * 8 / 10, v->range_z / 2, 0);
        if (in_range && b->cooldown > 0) out->keys = 0;
        break;
    case BEU_AI_CIRCLE:
        /* no token: stay a little further than the attack range and drift in depth, then look again */
        if (!v->can_act) break;
        if (Abs(dx) < v->range_x * 3 / 2) out->keys |= Steer(v, tx, tz, 0, 1000, 1) & (BEU_K_RIGHT | BEU_K_LEFT);
        else if (Abs(dx) > v->range_x * 2) out->keys |= Steer(v, tx, tz, v->range_x * 2, 1000, 0) & (BEU_K_RIGHT | BEU_K_LEFT);
        if (b->strafe_left <= 0) {
            b->strafe_dir = BeuRand(rng, 3) - 1;
            b->strafe_left = 25 + BeuRand(rng, 35);
        }
        b->strafe_left--;
        if (b->strafe_dir < 0) out->keys |= BEU_K_UP;
        else if (b->strafe_dir > 0) out->keys |= BEU_K_DOWN;
        if (b->timer > 20 && BeuTokens_Take(tokens, slot)) { b->has_token = 1; SetMode(b, BEU_AI_APPROACH); }
        else if (b->timer > 120) SetMode(b, BEU_AI_APPROACH);
        break;
    case BEU_AI_ATTACK:
        /* press the attack key for two ticks, then wait for the character to be able to act again */
        if (b->timer <= 2) out->keys = b->grab ? BEU_K_GRAB : BEU_K_ATTACK;
        else if (v->can_act && b->timer > 8) {
            BeuAi_Drop(b, tokens, slot);
            b->cooldown = 90 - aggr * 60 / 100 + BeuRand(rng, 30);
            SetMode(b, BEU_AI_RECOVER);
        } else if (b->timer > 240) {                 /* it never got back control: do not hold the token forever */
            BeuAi_Drop(b, tokens, slot);
            b->cooldown = 60;
            SetMode(b, BEU_AI_RECOVER);
        }
        break;
    case BEU_AI_RECOVER:
        if (v->can_act && b->timer < 25) out->keys = Steer(v, tx, tz, 0, 1000, 1) & (BEU_K_RIGHT | BEU_K_LEFT);
        if (b->timer >= 25) SetMode(b, BEU_AI_APPROACH);
        break;
    default:
        SetMode(b, BEU_AI_APPROACH);
        break;
    }
    /* never ask for opposite directions at once */
    if ((out->keys & (BEU_K_RIGHT | BEU_K_LEFT)) == (BEU_K_RIGHT | BEU_K_LEFT)) out->keys &= ~(unsigned)(BEU_K_RIGHT | BEU_K_LEFT);
    if ((out->keys & (BEU_K_UP | BEU_K_DOWN)) == (BEU_K_UP | BEU_K_DOWN)) out->keys &= ~(unsigned)(BEU_K_UP | BEU_K_DOWN);
}
