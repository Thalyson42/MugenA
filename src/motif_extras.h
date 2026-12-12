#ifndef MUGEN_MOTIF_EXTRAS_H
#define MUGEN_MOTIF_EXTRAS_H

typedef struct TitleExtras {
    int horizontal, slide, distance, item, since;
    SysElem preview[TITLE_ITEM_COUNT];
    int voice[TITLE_ITEM_COUNT][2];
} TitleExtras;

extern TitleExtras g_titleExtras;

static inline float Motif_Slide(int elapsed, int frames, int distance)
{
    if (frames <= 0 || elapsed >= frames) {
        return 0.0f;
    }
    float remaining = 1.0f - (float)elapsed / frames;
    return distance * remaining * remaining;
}

static inline int Motif_HasArt(const SysElem *elem)
{
    GameVars *g = g_game;
    if (elem->type == SYSELEM_ANIM) {
        return g->motif_anims && KeyedArray_Find(g->motif_anims->actions, 0, elem->group) >= 0;
    }
    return elem->type == SYSELEM_SPRITE && g->motif_sprites &&
           KeyedArray_Find(g->motif_sprites->sprites, elem->group, elem->number) >= 0;
}

/* Stop infinite AIR actions when their slot switches to a different preview. */
static inline void Motif_StopArt(int id, int owner)
{
    if (id >= 0) {
        SysDrawList *list = g_game->sysexplods;
        int slot = SysDraw_Find(list, id, owner);
        if (slot >= 0) {
            SysDraw_Remove(slot, list);
        }
    }
}

int SelectExtras_AnimationSlots(void);
void SelectExtras_Free(void);
#endif
