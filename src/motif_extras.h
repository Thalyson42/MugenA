#ifndef MUGEN_MOTIF_EXTRAS_H
#define MUGEN_MOTIF_EXTRAS_H

typedef struct TitleExtras {
    int horizontal, slide, distance, item, since, prefer_preview, mirror_preview;
    SysElem transition;
    int spin_ticks, transition_ticks, departure;
    int transition_crack[3], transition_break[3]; /* frame, sound group, sound number */
    unsigned transition_sounds_played;
    SysElem roll;
    int roll_offset;
    /* The wheel is exported in visible row order, including legacy 11-row packs. */
    int row_count, row_item[TITLE_ITEM_COUNT], item_row[TITLE_ITEM_COUNT];
    SysElem preview[TITLE_ITEM_COUNT];
    int voice[TITLE_ITEM_COUNT][2];
} TitleExtras;

extern TitleExtras g_titleExtras;

/* Optional reference dimensions in 320-wide character units. Fitting
 * respects both the sprite axis and the mirrored right-hand anchor. */
static inline void Motif_FitSprite(SysElem *face, const Sprite *spr, float width, float height)
{
    float sx = width / spr->w, sy = height / spr->h;
    float scale = sx < sy ? sx : sy;
    float dx = (width - spr->w * scale) * 0.5f + spr->x * scale;
    face->x += face->facing == -1 ? -dx : dx;
    face->y += (height - spr->h * scale) * 0.5f + spr->y * scale;
    face->scale_x = face->scale_y = scale;
}
float Motif_SizePortrait(SysElem *face, const SelectCell *cell);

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
