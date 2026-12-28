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
int Select_OnlinePalette(int index, int palette, int direction);
void Select_OnlineSlot(CharselState *st, int side, int slot, int cell, int preview, int palette, int locked);
void Select_OnlineBox(CharselState *st, int side, int cell, int preview, int palette, int locked);
const SelectColor *Select_GetColor(int team, int slot);

enum { SELECT_PAGE_COLUMNS = 8, SELECT_DUAL_SIZE = 24, SELECT_SOLO_SIZE = 64 };
typedef struct SelectPages {
    int slots;       /* Total number of selectable entries, zero for a fixed grid. */
    int size;        /* Visible slots per player, zero for a fixed grid. */
    int cursor[2];   /* Absolute positions, also retained between co-op picks. */
} SelectPages;

int Select_IconForCell(int index, int ticks);
int Select_PageMove(const SelectPages *pages, int index, unsigned int input);

typedef struct SelectExtras {
    SelectPages pages;
    SelectColor colors[2][MUGEN_OFFLINE_SIMUL_SLOTS];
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
