/*
 * Graphics core (original module 0x46B7A0-0x46C26F): fades, the screen
 * buffer, render targets and the clip rectangle, presenting the screen
 * buffer, and the selection of the renderer function tables.
 *
 * The render target is a sprite of a sprite set (an SDL surface, or an
 * OpenGL "vbuf" with the OpenGL renderer), or the video surface itself when
 * g_renderTarget is NULL. g_target* and g_clip* describe it to the drawing
 * code.
 */
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include <SDL.h>
#include <GL/gl.h>

#include "mugen.h"
#include "render/render_scale.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include "online.h"
#endif

#define GL_FRAMEBUFFER_EXT 0x8D40

/* Sprite slot `index` of a sprite set, as the original computes it (no bounds check). */
static Sprite *Gfx_SpriteAt(const SpriteSet *set, int index)
{
    const KeyedArray *a = set->sprites;

    return (Sprite *)(a->data + a->elem_size * index);
}

/* ---- fades ---- */

/*
 * 0x0046B7A0: updates the progress of a fade (and the global PalFX of a
 * palette fade); advance counts the tick. A finished fade is reset.
 */
void Fade_Update(Fade *fade, int advance)
{
    float progress;

    if (fade->type == FADE_NONE) {
        return;
    }
    if (fade->ticks >= fade->time || fade->time == 0) {
        fade->bar_size = 0;
        fade->progress = 0.0f;
        fade->type = FADE_NONE;
        fade->unused_04 = 0x100;
        fade->ticks = 0;
        fade->time = 0;
        fade->out = 0;
        return;
    }
    progress = (float)((double)fade->ticks / (double)fade->time);
    if (!fade->out) {
        progress = (float)(1.0 - progress);
    }
    fade->progress = progress;
    if (fade->type == FADE_PALETTE) {
        int mul = (int)((1.0 - progress) * 256.0);
        PalFx_ScaleGlobalMul(mul, mul, mul);
    }
    if (advance) {
        fade->ticks++;
    }
}

/*
 * 0x0046B830: draws a FADE_BARS fade: black bars from the top and bottom
 * edges, followed by 12 bands of bar_size / 12 pixels that get lighter.
 */
void Fade_DrawBars(const Fade *fade)
{
    int bar = (int)((double)(g_targetHeight / 2 + fade->bar_size) * fade->progress - (double)fade->bar_size);
    int step;
    int alpha;

    g_gfxFillRect(0, 0, g_targetWidth, bar, 0);
    g_gfxFillRect(0, g_targetHeight - bar, g_targetWidth, g_targetHeight, 0);
    step = fade->bar_size / 12;
    for (alpha = 0; alpha < 12 * 0x100; alpha += 0x100) {
        int next = bar + step;
        g_gfxBlendRect(0, bar, g_targetWidth, next - 1, 0, 0x100, alpha / 12);
        g_gfxBlendRect(0, g_targetHeight - next, g_targetWidth, g_targetHeight - bar - 1, 0, 0x100, alpha / 12);
        bar = next;
    }
}

/* ---- screen buffer and render targets ---- */

/*
 * 0x0046B930: a sprite set holding one width x height sprite to render to
 * (the renderer's target_create: an SDL surface in the video surface's
 * format, or an OpenGL vbuf). Quirk:
 * the set leaks when a KeyedArray cannot be created.
 */
SpriteSet *Screen_Create(int depth, int width, int height)
{
    SpriteSet *set;
    Sprite spr;
    int i;

    set = calloc(1, sizeof(SpriteSet));
    if (set == NULL) {
        g_outOfMemory = 1;
        return NULL;
    }
    set->sprites = KeyedArray_Create(1, sizeof(Sprite));
    if (set->sprites == NULL) {
        return NULL;
    }
    set->palettes = KeyedArray_Create(1, sizeof(Palette));
    if (set->palettes == NULL) {
        return NULL;
    }
    for (i = 0; i < 1; i++) {
        if (!g_renderer->target_create(&spr, depth, width, height)) {
            SpriteSet_Free(set);
            return NULL;
        }
        if (!SpriteSet_AddSprite(set, &spr, 0, i)) {
            SpriteSet_Free(set);
            return NULL;
        }
    }
    return set;
}

/*
 * 0x0046BA90: renders to sprite `index` of target, or to the screen when
 * target is NULL, and resets the clip rectangle. Returns 0 (possibly with
 * the target globals already changed) when the sprite cannot be a target.
 */
int Gfx_SetRenderTarget(SpriteSet *target, int index)
{
    int changed = !(target == g_renderTarget && index == g_renderTargetSprite);
    Sprite *spr;

    if (target == NULL) {
        g_targetWidth = g_videoWidth;
        g_targetHeight = g_videoHeight;
        g_renderTarget = NULL;
        g_renderTargetSprite = 0;
        g_targetBpp = g_videoDepth;
        g_targetPixels = 0;
        g_targetBytesPerPixel = g_videoBytesPerPixel;
        g_clipRowSkip = 0;
        if (changed && g_renderer->bind_screen != NULL) {
            g_renderer->bind_screen();
        }
        Gfx_SetClipRect(0, 0, g_targetWidth, g_targetHeight);
        return 1;
    }
    spr = Gfx_SpriteAt(target, index);
    if (spr == NULL || spr->format < 0 || (spr->format > SPRITE_FORMAT_SURFACE && spr->format != SPRITE_FORMAT_TEXTURE)) {
        return 0;
    }
    g_renderTarget = target;
    g_targetWidth = spr->w;
    g_targetHeight = spr->h;
    g_targetPixels = spr->w * spr->h;
    g_renderTargetSprite = index;
    g_targetBpp = spr->bpp;
    g_targetBytesPerPixel = (spr->bpp + 7) >> 3;
    g_clipRowSkip = 0;
    if (spr->format == SPRITE_FORMAT_TEXTURE && (spr->pixels == NULL || !g_renderer->target_bind(spr->pixels))) {
        return 0;
    }
#ifdef MUGEN_PLATFORM_ANDROID
    RenderScale_LogicalTarget(&g_targetWidth, &g_targetHeight);
#endif
    Gfx_SetClipRect(0, 0, g_targetWidth, g_targetHeight);
    return 1;
}

/* 0x0046BC10: the SDL surface of a sprite, or NULL if it is not one. */
SDL_Surface *SpriteSet_GetSurface(const SpriteSet *set, int sprite)
{
    const Sprite *spr = Gfx_SpriteAt(set, sprite);

    if (spr != NULL && spr->format == SPRITE_FORMAT_SURFACE) {
        return spr->pixels;
    }
    return NULL;
}

/*
 * 0x0046BC30: the screen as an SDL surface (screenshots): a new 32-bit copy
 * of the captured screen with the OpenGL renderers, else the render target's
 * own surface (NULL for none).
 */
SDL_Surface *Gfx_GetScreenSurface(void)
{
    if (g_renderer->capture != NULL) {
        void *pixels = g_renderer->capture();
        SDL_Surface *surface;
        if (pixels == NULL) {
            return NULL;
        }
        int width=g_targetWidth, height=g_targetHeight;
#ifdef MUGEN_PLATFORM_ANDROID
        width=RenderScale_PixelWidth(); height=RenderScale_PixelHeight();
#endif
        surface = SDL_CreateRGBSurface(0, width, height, 32, 0x000000FF, 0x0000FF00, 0x00FF0000,
                                       0xFF000000);
        if (surface == NULL) {
            free(pixels);
            return NULL;
        }
        memcpy(surface->pixels, pixels, width * height * 4);
        free(pixels);
        return surface;
    }
    if (g_renderTarget != NULL) {
        const Sprite *spr = Gfx_SpriteAt(g_renderTarget, g_renderTargetSprite);
        if (spr != NULL && spr->format == SPRITE_FORMAT_SURFACE) {
            return spr->pixels;
        }
    }
    return NULL;
}

#if defined(MUGEN_PLATFORM_ANDROID) && defined(MUGEN_ANDROID_DIAG)
/*
 * Android bring-up diagnostics (P3b): at frame 30, logs the format of the composed screen buffer and how many pixels
 * are not black (a black or garbled screen can be told from a presentation problem), and beats the stall watchdog
 * (mugen_watchdog.c) once per frame. Nothing of this exists on Windows.
 * REMOVER-NO-RELEASE (docs/android-port/05-diagnosticos-a-remover.md) items 1-3: this function, its declarations and the call in Gfx_Present.
 */
void Mugen_WatchdogBeat(void);

void Mugen_DiagScanFrame(const unsigned char *pixels, int w, int h, int pitch, int frame);
int Mugen_DiagWantScan(int frame);
void Mugen_PerfFrame(void);

static void Gfx_AndroidDebugFrame(SDL_Surface *surface, SDL_Surface *screen)
{
    static int frame = 0;
    static const int at[] = { 30 };
    int i;

    frame++;
    Mugen_WatchdogBeat();
    Mugen_PerfFrame();
    if (surface->format->BitsPerPixel == 16) {
        if (Mugen_DiagWantScan(frame)) {
            if (SDL_MUSTLOCK(surface)) {
                SDL_LockSurface(surface);
            }
            Mugen_DiagScanFrame((const unsigned char *)surface->pixels, surface->w, surface->h, surface->pitch, frame);
            if (SDL_MUSTLOCK(surface)) {
                SDL_UnlockSurface(surface);
            }
        } else {
            Mugen_DiagScanFrame(NULL, 0, 0, 0, frame);
        }
    }
    for (i = 0; i < 1; i++) {
        if (frame == at[i]) {
            int x, y, nonblack = 0, colors = 0;
            unsigned int seen[16] = { 0 };
            if (SDL_MUSTLOCK(surface)) {
                SDL_LockSurface(surface);
            }
            for (y = 0; y < surface->h; y += 4) {
                for (x = 0; x < surface->w; x += 4) {
                    unsigned int px = 0;
                    unsigned char *q = (unsigned char *)surface->pixels + y * surface->pitch
                                       + x * surface->format->BytesPerPixel;
                    memcpy(&px, q, surface->format->BytesPerPixel);
                    if ((px & ~surface->format->Amask) != 0) {
                        nonblack++;
                        if (colors < 16) {
                            int k, known = 0;
                            for (k = 0; k < colors; k++) {
                                known |= (seen[k] == px);
                            }
                            if (!known) {
                                seen[colors++] = px;
                            }
                        }
                    }
                }
            }
            if (SDL_MUSTLOCK(surface)) {
                SDL_UnlockSurface(surface);
            }
            Log_Printf("\nandroid frame %d: buffer %dx%d %dbpp pitch %d masks %08x/%08x/%08x/%08x, screen %dx%d %dbpp, "
                       "non-black samples %d of %d, first colors:",
                       frame, surface->w, surface->h, surface->format->BitsPerPixel, surface->pitch,
                       surface->format->Rmask, surface->format->Gmask, surface->format->Bmask,
                       surface->format->Amask, screen->w, screen->h, screen->format->BitsPerPixel,
                       nonblack, (surface->w / 4) * (surface->h / 4));
            for (x = 0; x < colors && x < 8; x++) {
                Log_Printf(" %08x", seen[x]);
            }
            Log_Printf("\n");
        }
    }
}
#endif

/*
 * 0x0046BCF0 (first half): runs the pre-present hook, then returns the SDL surface of the screen buffer (sprite
 * `sprite` of set) that a software present shows; NULL when that sprite is not an SDL surface (nothing to show).
 */
SDL_Surface *Gfx_PresentBegin(SpriteSet *set, int sprite)
{
    const Sprite *spr;

    if (g_gfxPrePresent != NULL) {
        SpriteSet *target = g_renderTarget;
        int target_sprite = g_renderTargetSprite;
        g_gfxPrePresent(set, sprite);
        Gfx_SetRenderTarget(target, target_sprite);
    }
    spr = Gfx_SpriteAt(set, sprite);
    if (spr == NULL || spr->format != SPRITE_FORMAT_SURFACE) {
        return NULL;
    }
    return spr->pixels;
}

/* 0x0046BCF0 (last half): flips the window when double buffered, then clears it if the renderer asks to. */
void Gfx_PresentEnd(void)
{
    if (g_videoFlags & VIDEO_HWBLIT) {
        if (g_videoSdlFlags & SDL_DOUBLEBUF) {
            g_renderer->swap();
        }
        if (g_renderer->clear_window != NULL) {
            g_renderer->clear_window();
        }
    }
}


#ifdef MUGEN_PLATFORM_ANDROID
/* A low-cost ambient border for the CPU renderer. Average several edge
 * pixels per band so that small sprites and text are never repeated. */
static void Gfx_Edge(SDL_Surface *src, SDL_Surface *dst, SDL_Rect edge, int vertical, int far_edge)
{
    if (!edge.w || !edge.h) return;
    int length = vertical ? edge.h : edge.w;
    int bytes = src->format->BytesPerPixel;
    for (int i = 0; i < length; i += 8) {
        int r = 0, g = 0, b = 0;
        for (int k = 0; k < 8; ++k) {
            double u = (far_edge ? .98 : .02) + (far_edge ? -1 : 1) * k * .008;
            double v = .16 + .68 * (i+k) / length;
            int x = (int)((vertical ? u : v) * src->w);
            int y = (int)((vertical ? v : u) * src->h);
            Uint32 pixel = 0;
            Uint8 red, green, blue;
            memcpy(&pixel, (Uint8 *)src->pixels + y*src->pitch + x*bytes, bytes);
            SDL_GetRGB(pixel, src->format, &red, &green, &blue);
            r += red; g += green; b += blue;
        }
        SDL_Rect strip = edge;
        if (vertical) { strip.y += i; strip.h = 8; }
        else { strip.x += i; strip.w = 8; }
        SDL_FillRect(dst, &strip, SDL_MapRGB(dst->format, r/24, g/20, b/16));
    }
}

SDL_Surface *Gfx_FitSurface(SDL_Surface *src, SDL_Surface *dst, int x, int y, int w, int h)
{
    if (!w || !h) { w = src->w; h = src->h; }
    if (!dst) {
        if (src->w == g_videoWidth && src->h == g_videoHeight && !x && !y && w == src->w && h == src->h)
            return src;
        SDL_PixelFormat *p = src->format;
        if (g_presentSurface && (g_presentSurface->w != g_videoWidth || g_presentSurface->h != g_videoHeight)) {
            SDL_FreeSurface(g_presentSurface);
            g_presentSurface = NULL;
        }
        if (!g_presentSurface)
            g_presentSurface = SDL_CreateRGBSurface(SDL_SWSURFACE, g_videoWidth, g_videoHeight,
                p->BitsPerPixel, p->Rmask, p->Gmask, p->Bmask, p->Amask);
        dst = g_presentSurface;
        if (!dst) return src;
    }
    SDL_Rect area = {x, y, w, h};
    if (w < dst->w || h < dst->h) {
        SDL_FillRect(dst, NULL, 0);
        if ((g_onlineQuickVs || g_androidAdaptScreen == FORMAT_SMART || g_androidAdaptScreen == FORMAT_19_5_9 || g_androidAdaptScreen == FORMAT_20_9 || g_androidAdaptScreen == FORMAT_16_9) && x >= 0 && y >= 0 &&
            x+w <= dst->w && y+h <= dst->h && src->w >= 8 && src->h >= 8 && w >= 8 && h >= 8) {
            Gfx_Edge(src, dst, (SDL_Rect){0,0,x,h}, 1, 0);
            Gfx_Edge(src, dst, (SDL_Rect){x+w,0,dst->w-x-w,h}, 1, 1);
            Gfx_Edge(src, dst, (SDL_Rect){0,0,w,y}, 0, 0);
            Gfx_Edge(src, dst, (SDL_Rect){0,y+h,w,dst->h-y-h}, 0, 1);
        }
    }
    if ((w == src->w && h == src->h) || SDL_SoftStretch(src, NULL, dst, &area) < 0)
        SDL_UpperBlit(src, NULL, dst, &area);
    return dst;
}
#endif

/* 0x0046BCF0: present the System renderer buffer and update the SDL window. */
void Gfx_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
{
    SDL_Surface *surface = Gfx_PresentBegin(set, sprite);
    if (!surface) return;
#ifdef MUGEN_PLATFORM_ANDROID
    Gfx_FitSurface(surface, g_screenSurface, x, y, w, h);
#else
    SDL_Rect dst = {(Sint16)(int)x, (Sint16)(int)y, 0, 0};
    SDL_UpperBlit(surface, NULL, g_screenSurface, &dst);
#endif
    SDL_UpdateRect(g_screenSurface, 0, 0, 0, 0);
#if defined(MUGEN_PLATFORM_ANDROID) && defined(MUGEN_ANDROID_DIAG)
    Gfx_AndroidDebugFrame(surface, g_screenSurface);
#endif
    Gfx_PresentEnd();
}

/*
 * 0x0046BFC0: sets the clip rectangle (x2/y2 exclusive) of the render
 * target, ordered and clamped to it, and passes it to the target's SDL
 * surface or to OpenGL.
 */
void Gfx_SetClipRect(int x1, int y1, int x2, int y2)
{
    const Sprite *spr = NULL;
    int t;

    if (g_renderTarget != NULL) {
        spr = Gfx_SpriteAt(g_renderTarget, g_renderTargetSprite);
    }
    if (x1 > x2) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y1 > y2) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x1 > g_targetWidth - 1) {
        x1 = g_targetWidth - 1;
    }
    if (y1 > g_targetHeight - 1) {
        y1 = g_targetHeight - 1;
    }
    if (x2 < x1) {
        x2 = x1;
    }
    if (y2 < y1) {
        y2 = y1;
    }
    if (x2 > g_targetWidth) {
        x2 = g_targetWidth;
    }
    if (y2 > g_targetHeight) {
        y2 = g_targetHeight;
    }
    g_clipX2 = x2;
    g_clipY2 = y2;
    g_clipX1 = x1;
    g_clipY1 = y1;
    g_clipW = x2 - x1;
    g_clipH = y2 - y1;
    g_clipRowSkip = g_targetWidth - (x2 - x1);
    if (spr != NULL && spr->format == SPRITE_FORMAT_SURFACE) {
        SDL_Rect rect;
        rect.x = (Sint16)x1;
        rect.y = (Sint16)y1;
        rect.w = (Uint16)(x2 - x1);
        rect.h = (Uint16)(y2 - y1);
#ifdef MUGEN_PLATFORM_ANDROID
        int px1=(int)floor(RenderScale_X(x1)+.5), py1=(int)floor(RenderScale_Y(y1)+.5);
        rect.x=(Sint16)px1; rect.y=(Sint16)py1;
        rect.w=(Uint16)((int)floor(RenderScale_X(x2)+.5)-px1);
        rect.h=(Uint16)((int)floor(RenderScale_Y(y2)+.5)-py1);
#endif
        SDL_SetClipRect(spr->pixels, &rect);
    }
    if (g_renderer->clip_changed != NULL) {
        g_renderer->clip_changed();
    }
}

/* v * scale rounded to the nearest integer (halves up), with the original's float steps. */
static int Gfx_ScaleRound(float v, float scale)
{
    float scaled = v * scale;
    float rounded = (float)floor(scaled + 0.5);

    return (int)rounded;
}

/* 0x0046C0C0: Gfx_SetClipRect with coordinates scaled by (sx, sy) and rounded. */
void Gfx_SetClipRectScaled(float x1, float y1, float x2, float y2, float sx, float sy)
{
    int iy2 = Gfx_ScaleRound(y2, sy);
    int ix2 = Gfx_ScaleRound(x2, sx);
    int iy1 = Gfx_ScaleRound(y1, sy);
    int ix1 = Gfx_ScaleRound(x1, sx);

    Gfx_SetClipRect(ix1, iy1, ix2, iy2);
}

/* 0x0046C190: makes renderer `mode` (g_renderMode) the active one: the table of operations (render/renderer.c). */
void Gfx_SelectRenderer(int mode)
{
    Renderer_Select(mode);
}
