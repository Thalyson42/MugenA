#ifndef MUGEN_RENDER_SCALE_H
#define MUGEN_RENDER_SCALE_H

#ifdef MUGEN_PLATFORM_ANDROID
struct Renderer;
struct SpriteSet;
struct Bg;
struct BgElem;
void RenderScale_DrawParallax(struct Bg *bg,struct BgElem *element,float sx,float sy,int masked);
const struct Renderer *RenderScale_Wrap(const struct Renderer *backend);
void RenderScale_SetTarget(struct SpriteSet *target, int logical_w, int logical_h, int pixel_w, int pixel_h);
void RenderScale_Reset(void);
int RenderScale_LogicalTarget(int *w, int *h);
int RenderScale_IsTarget(const struct SpriteSet *target);
int RenderScale_PixelWidth(void);
int RenderScale_PixelHeight(void);
double RenderScale_X(double x);
double RenderScale_Y(double y);
#endif
#endif
