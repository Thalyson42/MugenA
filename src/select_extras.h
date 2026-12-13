#ifndef MUGEN_SELECT_EXTRAS_H
#define MUGEN_SELECT_EXTRAS_H

#define VARIANT_LIMIT 16
typedef struct CellExtras {
    int variants[VARIANT_LIMIT], count, interval, voice[2], icon_id;
    SysElem icon, face, done, cursor;
} CellExtras;

/* Physical palette (1..12) survives confirmation. The consecutive display
 * number is nonzero only while the player is picking a color. */
typedef struct SelectColor {
    int palette, number;
} SelectColor;
const SelectColor *Select_GetColor(int team, int slot);

enum { SELECT_PAGE_SIZE = 24, SELECT_DUAL_COLUMNS = 4, SELECT_SOLO_COLUMNS = 6 };
typedef struct SelectPages {
    int slots;       /* Zero for a fixed grid. */
    int columns;
    int current[2];
} SelectPages;

static inline int Select_PageCount(const SelectPages *pages)
{
    return (pages->slots - 1) / SELECT_PAGE_SIZE + 1;
}

int Select_IconForCell(int index, int ticks);
int Select_PageMove(const SelectPages *pages, int index, unsigned int input);

typedef struct SelectExtras {
    SelectPages pages;
    SelectColor colors[2][MUGEN_TEAM_MAX_SLOTS];
    CellExtras **cells;
    int size, slide, distance, timer, hold, stage_group;
    int variant[2], last_face[2], since[2], face_id[2], cursor_id[2];
} SelectExtras;

/* The base cell is always first. No recursion, even for cyclic references. */
static inline int SelectVariant(const CellExtras *cell, int base, int ticks, int manual, const SelectCell *grid)
{
    if (!cell || grid[base].char_index < 0) {
        return base;
    }
    int valid[VARIANT_LIMIT + 1], count = 1;
    valid[0] = base;
    for (int i = 0; i < cell->count; i++) {
        int idx = cell->variants[i];
        if (grid[idx].char_index >= 0) {
            valid[count++] = idx;
        }
    }
    int timed = cell->interval > 0 ? ticks / cell->interval : 0;
    return valid[(timed % count + manual % count) % count];
}

static inline int SelectDeadline(int seconds, int ticks, int automatic)
{
    return !automatic && seconds > 0 && ticks / 60 >= seconds;
}

#endif
