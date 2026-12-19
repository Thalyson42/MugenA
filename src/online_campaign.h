#ifndef MUGEN_ONLINE_CAMPAIGN_H
#define MUGEN_ONLINE_CAMPAIGN_H

#include "netplay.h"
#include <stdlib.h>

/* Rank by stable content key so different select.def layouts give the same draw. */
typedef struct {
    int index, order;
    uint32_t key, rank;
} CampaignEntry;

static inline uint32_t CampaignRank(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

static inline int CampaignCompare(const void *a, const void *b)
{
    const CampaignEntry *x = a, *y = b;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    if (x->rank != y->rank) return x->rank < y->rank ? -1 : 1;
    return (x->key > y->key) - (x->key < y->key);
}

/* Return the Arcade length, or -1 for endless Survival. Pad short teams
 * with opponents from their own order, as in local Team Arcade. */
static inline int CampaignDraw(CampaignEntry *pool, int n, const int limits[30],
                               int mode, uint32_t seed, int wave, int cpu[4])
{
    if (!n || wave < 0) return 0;
    int size = Np_TeamSize(mode), survival = mode >= NP_SURVIVAL_2;
    if (survival) seed ^= CampaignRank((uint32_t)wave);
    for (int i = 0; i < n; ++i) {
        pool[i].rank = CampaignRank(pool[i].key ^ seed);
        if (survival) pool[i].order = 0;
    }
    qsort(pool, n, sizeof(*pool), CampaignCompare);
    if (survival) {
        for (int i = 0; i < size; ++i) cpu[i] = pool[i % n].index;
        return -1;
    }
    int total = 0, configured = 0;
    for (int i = 0; i < 30; ++i) configured |= limits[i] > 0;
    for (int start = 0; start < n;) {
        int order = pool[start].order, end = start + 1;
        while (end < n && pool[end].order == order) ++end;
        if (order >= 0 && order < 30) {
            int count = end - start, matches = (count + size - 1) / size;
            if (configured && matches > limits[order]) matches = limits[order];
            if (matches > 0) {
                if (wave >= total && wave - total < matches)
                    for (int i = 0; i < size; ++i)
                        cpu[i] = pool[start + ((wave - total) * size + i) % count].index;
                total += matches;
            }
        }
        start = end;
    }
    return wave < total ? total : 0;
}

static inline int CampaignRecover(int life, int maximum)
{
    int heal = maximum / 5;
    if (heal < 1) heal = 1;
    if (life < 0) life = 0;
    return life >= maximum - heal ? maximum : life + heal;
}

#endif
