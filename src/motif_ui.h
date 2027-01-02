#ifndef MUGEN_MOTIF_UI_H
#define MUGEN_MOTIF_UI_H

/* Extra pairs reserved in the selection loader for a short AIR preview. */
#define UI_PREVIEW_FRAMES 16

void MotifUI_Load(Ini *ini);
void MotifUI_Unload(void);
void MotifUI_Reload(Ini *ini);
Bg *MotifUI_Background(Bg *fallback);
int MotifUI_WideMenu(void);
float MotifUI_Inset(void);
void MotifUI_Versus(void);
void MotifUI_TitleCorners(void);
void MotifUI_MenuHints(void);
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
    int controller, pad_open, pad_player, pad_slot, pad_choice;
} MotifOptions;

extern MotifOptions g_motifOptions;
void MotifUI_Text(const char *text, float x, float y, float width, float height, int bank);
void MotifUI_OnlineText(const char *text, float x, float y, float width, float height, int bank);
typedef enum {
    ONLINE_ICON_A, ONLINE_ICON_B, ONLINE_ICON_Z,
    ONLINE_ICON_LEFT, ONLINE_ICON_RIGHT, ONLINE_ICON_UP, ONLINE_ICON_DOWN
} OnlineIcon;
int MotifUI_OnlineTitle(void);
int MotifUI_OnlineIcon(OnlineIcon icon, float x, float y);
void MotifUI_OnlineRow(int active, int arrows, float x, float y, float scale);
void MotifUI_Art(int group, int number, float x, float y);
void MotifUI_ArtScaled(int group, int number, float x, float y, float width_scale, float height_scale);
void MotifUI_LobbyPane(int id, float x, float y);
void MotifUI_Row(int id, float x, float y, float scale);
void MotifUI_Meter(int level);
#endif
