#ifndef MUGEN_MOTIF_UI_H
#define MUGEN_MOTIF_UI_H

/* Extra pairs reserved in the selection loader for a short AIR preview. */
#define UI_PREVIEW_FRAMES 16
#define UI_FIXED_CELLS 64

void MotifUI_Load(Ini *ini);
void MotifUI_Unload(void);
void MotifUI_Reload(Ini *ini);
Bg *MotifUI_Background(Bg *fallback);
void MotifUI_StartBackground(Bg *bg);
void MotifUI_Free(void);
void MotifUI_Preview(Ini *def, Stream *zip, const char *dir, int cell, int *pairs);
int MotifUI_SelectionEnabled(void);
int MotifUI_PaletteEnabled(void);
struct SelectPages;
int MotifUI_ResizeRoster(Ini *select);
int MotifUI_FinishRoster(void);
void MotifUI_Select(CharselState *state, int ticks, const struct SelectPages *pages);
void MotifUI_ClearStage(void);

typedef struct {
    int enabled, tab, row, side, entered, center_x, center_y, spacing, width;
    int cards[6][2];
    int controller, pad_open, pad_slot, pad_choice;
} MotifOptions;

extern MotifOptions g_motifOptions;
void MotifUI_Text(const char *text, float x, float y, float width, float height, int bank);
void MotifUI_Art(int group, int number, float x, float y);
void MotifUI_Row(int id, float x, float y, float scale);
void MotifUI_Meter(int level);
#endif
