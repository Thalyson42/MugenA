/* Convert complete draw operations at the raster boundary. Gameplay, camera,
 * HUD layout and rollback retain their canonical coordinates at all times.
 * The temporary globals below belong to the rasterizer, never GameVars. */
#include "mugen.h"
#include "render_scale.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include <math.h>

static const Renderer *backend;
static Renderer wrapped;
static SpriteSet *scaled_target;
static int lw, lh, pw, ph, nesting;

int RenderScale_IsTarget(const SpriteSet *target) { return target && target == scaled_target; }
static int Active(void) { return !nesting && RenderScale_IsTarget(g_renderTarget) && !g_renderTargetSprite; }
void RenderScale_Reset(void) { scaled_target = NULL; }
void RenderScale_SetTarget(SpriteSet *target, int logical_w, int logical_h, int pixel_w, int pixel_h)
{
    scaled_target = target;
    lw=logical_w; lh=logical_h; pw=pixel_w; ph=pixel_h;
}
int RenderScale_LogicalTarget(int *w, int *h)
{
    if (!Active()) return 0;
    *w=lw; *h=lh; return 1;
}
int RenderScale_PixelWidth(void) { return Active() ? pw : g_targetWidth; }
int RenderScale_PixelHeight(void) { return Active() ? ph : g_targetHeight; }
double RenderScale_X(double x) { return Active() ? x * pw / lw : x; }
double RenderScale_Y(double y) { return Active() ? y * ph / lh : y; }

typedef struct Raster {
    int active, w,h,pixels,x1,y1,x2,y2,cw,ch,skip;
    double x,y;
} Raster;
static Raster Enter(void)
{
    Raster r={0};
    if (!Active()) return r;
    r.active=1; r.x=(double)pw/lw; r.y=(double)ph/lh;
    r.w=g_targetWidth; r.h=g_targetHeight; r.pixels=g_targetPixels;
    r.x1=g_clipX1; r.y1=g_clipY1; r.x2=g_clipX2; r.y2=g_clipY2;
    r.cw=g_clipW; r.ch=g_clipH; r.skip=g_clipRowSkip;
    ++nesting;
    g_targetWidth=pw; g_targetHeight=ph; g_targetPixels=pw*ph;
    /* Adjacent clips share the same rounded boundary. */
    g_clipX1=(int)floor(r.x1*r.x+.5); g_clipY1=(int)floor(r.y1*r.y+.5);
    g_clipX2=(int)floor(r.x2*r.x+.5); g_clipY2=(int)floor(r.y2*r.y+.5);
    g_clipW=g_clipX2-g_clipX1; g_clipH=g_clipY2-g_clipY1;
    g_clipRowSkip=pw-g_clipW;
    return r;
}
static void Leave(Raster r)
{
    if (!r.active) return;
    g_targetWidth=r.w; g_targetHeight=r.h; g_targetPixels=r.pixels;
    g_clipX1=r.x1; g_clipY1=r.y1; g_clipX2=r.x2; g_clipY2=r.y2;
    g_clipW=r.cw; g_clipH=r.ch; g_clipRowSkip=r.skip;
    --nesting;
}
/* Software parallax writes rows directly, bypassing Sprite_Draw. Keep its
 * local element copy and target stride in physical pixels for that call. */
void RenderScale_DrawParallax(Bg *bg,BgElem *element,float sx,float sy,int masked)
{
    Raster r=Enter();
    BgElem draw=*element;
    if(r.active) {draw.scale_x=(float)(draw.scale_x*r.x);draw.scale_y=(float)(draw.scale_y*r.y);}
    if(masked) BgElem_DrawParallaxSoftMasked(bg,&draw,sx,sy);
    else BgElem_DrawParallaxSoft(bg,&draw,sx,sy);
    Leave(r);
}
static int X(Raster r, int x) { return r.active ? (int)floor(x*r.x+.5) : x; }
static int Y(Raster r, int y) { return r.active ? (int)floor(y*r.y+.5) : y; }
static void ScaledSprite(SpriteSet *set, int sprite, const DrawParams *dp)
{
    Raster r=Enter();
    if (r.active) {
        DrawParams draw=*dp;
        draw.x=(float)(dp->x*r.x); draw.y=(float)(dp->y*r.y);
        /* Outer scale follows rotations, shear, parallax and sprite offsets. */
        draw.scale2_x=(float)(dp->scale2_x*r.x); draw.scale2_y=(float)(dp->scale2_y*r.y);
        backend->draw_sprite(set,sprite,&draw);
    } else backend->draw_sprite(set,sprite,dp);
    Leave(r);
}
static void ScaledClear(unsigned color) { Raster r=Enter(); backend->clear(color); Leave(r); }
static void ScaledClip(void) { Raster r=Enter(); if (backend->clip_changed) backend->clip_changed(); Leave(r); }
static void *ScaledCapture(void) { Raster r=Enter(); void *p=backend->capture(); Leave(r); return p; }
#define PIXEL(name,member) static void name(int x,int y,unsigned color) { Raster r=Enter(); backend->member(X(r,x),Y(r,y),color); Leave(r); }
PIXEL(ScaledPixel,put_pixel)
PIXEL(ScaledAddPixel,add_pixel)
static void ScaledInvert(int x,int y) { Raster r=Enter(); backend->invert_pixel(X(r,x),Y(r,y)); Leave(r); }
#define LINE(name,member) static void name(float x1,float y1,float x2,float y2,unsigned color) { Raster r=Enter(); if(r.active) {x1*=r.x;x2*=r.x;y1*=r.y;y2*=r.y;} backend->member(x1,y1,x2,y2,color); Leave(r); }
LINE(ScaledLine,draw_line)
LINE(ScaledLineAdd,draw_line_add)
static int RectBounds(Raster r,int *x1,int *y1,int *x2,int *y2)
{
    if (!r.active) return 1;
    if (*x1>*x2) {int t=*x1;*x1=*x2;*x2=t;}
    if (*y1>*y2) {int t=*y1;*y1=*y2;*y2=t;}
    *x1=X(r,*x1);*y1=Y(r,*y1);*x2=X(r,*x2+1)-1;*y2=Y(r,*y2+1)-1;
    return *x2>=*x1 && *y2>=*y1;
}
/* Rectangle right/bottom endpoints are inclusive, unlike clip endpoints. */
#define RECT(name,member) static void name(int x1,int y1,int x2,int y2,unsigned color) { Raster r=Enter(); if(RectBounds(r,&x1,&y1,&x2,&y2)) backend->member(x1,y1,x2,y2,color); Leave(r); }
RECT(ScaledRect,draw_rect)
RECT(ScaledRectAdd,draw_rect_add)
RECT(ScaledRectSub,draw_rect_sub)
RECT(ScaledFill,fill_rect)
RECT(ScaledFillAdd,fill_rect_add)
RECT(ScaledFillSub,fill_rect_sub)
#define BLEND(name,member) static void name(int x1,int y1,int x2,int y2,unsigned color,int src,int dst) { Raster r=Enter(); if(RectBounds(r,&x1,&y1,&x2,&y2)) backend->member(x1,y1,x2,y2,color,src,dst); Leave(r); }
BLEND(ScaledRectBlend,draw_rect_blend)
BLEND(ScaledBlend,blend_rect)

const Renderer *RenderScale_Wrap(const Renderer *r)
{
    backend=r; wrapped=*r;
    wrapped.draw_sprite=ScaledSprite; wrapped.clear=ScaledClear;
    wrapped.clip_changed=ScaledClip;
    if (r->capture) wrapped.capture=ScaledCapture;
    wrapped.put_pixel=ScaledPixel; wrapped.add_pixel=ScaledAddPixel; wrapped.invert_pixel=ScaledInvert;
    wrapped.draw_line=ScaledLine; wrapped.draw_line_add=ScaledLineAdd;
    wrapped.draw_rect=ScaledRect; wrapped.draw_rect_add=ScaledRectAdd;
    wrapped.draw_rect_sub=ScaledRectSub; wrapped.draw_rect_blend=ScaledRectBlend;
    wrapped.fill_rect=ScaledFill; wrapped.fill_rect_add=ScaledFillAdd;
    wrapped.fill_rect_sub=ScaledFillSub; wrapped.blend_rect=ScaledBlend;
    return &wrapped;
}
#endif
