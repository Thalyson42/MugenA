#ifndef MUGEN_GLASS_HUD_H
#define MUGEN_GLASS_HUD_H

struct PausePanel;
int GlassHud_DrawPause(const struct PausePanel *panel);
int GlassHud_DrawNetwork(const char *ping, const char *loss, const char *rollback, const char *sync, int warning);
void GlassHud_Load(void);
void GlassHud_Attach(SpriteSet *sprites, const char *dir);
void GlassHud_Free(void);
int GlassHud_Draw(int layer);

#endif
