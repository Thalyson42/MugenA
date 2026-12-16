#ifndef MUGEN_RENDERER_H
#define MUGEN_RENDERER_H

#include "platform/platform.h"
/*
 * The renderer interface (phase P6, docs/android-port/render-api.md).
 *
 * Everything the engine asks of "the renderer" goes through one table of
 * operations, `Renderer`, chosen once per run by Gfx_SelectRenderer(mode)
 * (system.c) and reachable as g_renderer. The engine never looks at the
 * renderer mode to find out how to draw: it either calls an operation or
 * asks for a capability (RENDERER_CAP_*).
 *
 * Backends (one table each):
 *   g_rendererSystem    RENDER_SYSTEM         renderer_soft.c  software, RGB565 SDL surfaces (the Android renderer)
 *   g_rendererGlScreen  RENDER_OPENGL_SCREEN  renderer_gl.c    software drawing, the screen buffer shown through GL
 *   g_rendererGl        RENDER_OPENGL         renderer_gl.c    OpenGL 2.x (desktop; P7 adds GLES, P8 Vulkan)
 *   g_rendererNone      mode 3                renderer.c       unreachable (system.c rejects it); no-op drawing
 *
 * Cost rule: operations are chosen per drawing OPERATION (one sprite, one
 * rectangle, one present), never per pixel. The software rasterizer keeps its
 * own inner loops (softrender.c, softblend.c); nothing here is called from
 * them. The g_gfx* entry points of the primitives remain plain function
 * pointers (filled from the table), so their callers are unchanged.
 *
 * Nothing here fixes a resolution: widths and heights are parameters of the
 * operations (target_create) or come from the configuration (g_video*,
 * g_target*).
 */

struct SpriteSet;
struct Sprite;
struct DrawParams;

/* ---- capabilities (Renderer.caps) ---- */

/* Sprites, palettes and rendered text live in textures (Sprite_Init uploads, Pal_Init makes a palette texture). */
#define RENDERER_CAP_TEXTURES           0x0001
/* The window is an OpenGL context: SDL_OPENGL video mode, vertical sync through SDL_GL_SetAttribute. */
#define RENDERER_CAP_GL_CONTEXT         0x0002
/* Primitive colours are 0x00BBGGRR (Video_MapRGB) instead of a pixel of the target surface. */
#define RENDERER_CAP_NATIVE_COLORS      0x0004
/* The presentation scales the screen buffer to the window, so the window size is independent of the game size. */
#define RENDERER_CAP_SCALED_PRESENT     0x0008
/* draw_sprite does shear and top/bottom stretch (DrawParams), so a parallax element is a single quad. */
#define RENDERER_CAP_QUAD_PARALLAX      0x0010
/* draw_sprite draws sprites of more than 8 bits (24/32-bit stage backgrounds, D-049). */
#define RENDERER_CAP_TRUECOLOR_SPRITES  0x0020
/* Render targets with a depth buffer (3D models and stages, P9): target_create with depth > 16. */
#define RENDERER_CAP_DEPTH_TARGETS      0x0040
/* The palette texture is a native 1D texture (GL 2.x). Without it a backend stores the palette as a 256x1 2D texture (GLES). */
#define RENDERER_CAP_PALETTE_1D         0x0080
/* The window is a Vulkan window (Android, P8/D-054): SDL_OPENGL video mode with Mugen_CompatVulkan set, so sdl12-compat makes an
 * SDL_WINDOW_VULKAN window without a GL context. Exclusive with RENDERER_CAP_GL_CONTEXT. */
#define RENDERER_CAP_VULKAN_WINDOW      0x0100

/* ---- operation types (signatures as in prim.c / glrender.c; the g_gfx* pointers are these cast to GfxFn) ---- */

typedef void (MUGEN_CDECL *RenderClearFn)(unsigned int color);
typedef void (MUGEN_CDECL *RenderPutPixelFn)(int x, int y, unsigned int color);
typedef void (MUGEN_CDECL *RenderInvertPixelFn)(int x, int y);
typedef void (MUGEN_CDECL *RenderLineFn)(float x1, float y1, float x2, float y2, unsigned int color);
typedef void (MUGEN_CDECL *RenderRectFn)(int x1, int y1, int x2, int y2, unsigned int color);
typedef void (MUGEN_CDECL *RenderRectBlendFn)(int x1, int y1, int x2, int y2, unsigned int color, int alpha_src,
                                              int alpha_dst);
typedef void (MUGEN_CDECL *RenderDrawSpriteFn)(struct SpriteSet *set, int sprite, const struct DrawParams *dp);
typedef void (MUGEN_CDECL *RenderPresentFn)(struct SpriteSet *set, int sprite, float x, float y, float w, float h);

/*
 * The operation table. A NULL operation means "nothing to do" for init, deinit, resize, setup_view, bind_screen,
 * clip_changed, clear_window and capture. The texture operations are only called with RENDERER_CAP_TEXTURES (and
 * for a SPRITE_FORMAT_TEXTURE sprite, which only such a backend creates), target_bind only for a texture target.
 * Every other operation is always set; a backend that cannot do one points it at a function that does nothing.
 */
typedef struct Renderer {
    const char *name;
    unsigned int caps;                  /* RENDERER_CAP_* */

    /* ---- window and context (video.c) ---- */
    int (*init)(void);                  /* after SDL_SetVideoMode; 0 on failure */
    void (*deinit)(void);               /* Video_Deinit */
    void (*resize)(int width, int height);  /* SDL_VIDEORESIZE */
    void (*setup_view)(void);           /* (re)builds the projection from g_gl* / the target size (3D stages) */

    /* ---- textures (only when RENDERER_CAP_TEXTURES; sprite.c, palette.c) ---- */
    int (*max_texture_size)(void);      /* largest texture side; a bigger sprite is downscaled first */
    void *(*tex_create)(void);          /* a new texture object, NULL on failure */
    int (*tex_free)(void *tex);         /* releases the texture and the object */
    int (*tex_delete)(void *tex);       /* releases the GPU side; 0 if the texture is still referenced (object not freed) */
    int (*tex_upload_2d)(void *tex, int w, int h, int bpp, const void *pixels);   /* 8 (index), 16, 24, 32 bits; pixels NULL: allocate only */
    int (*tex_upload_palette)(void *tex, const void *rgba256);                    /* 256 RGBA colours; 1D texture, or 256x1 */
    unsigned int (*tex_bytes)(const void *tex);                                   /* video memory used */

    /* ---- render targets and clip rectangle (gfx.c) ---- */
    int (*target_create)(struct Sprite *spr, int depth, int w, int h);   /* a w x h target as a sprite (Sprite_Init OWN); 0 on failure */
    int (*target_bind)(void *texture);  /* renders to a texture target (the sprite's pixels); 0 on failure */
    void (*bind_screen)(void);          /* renders to the window again (changing target, GL framebuffer 0 + viewport + view) */
    void (*clip_changed)(void);         /* g_clip* changed (scissor box) */

    /* ---- drawing ---- */
    RenderDrawSpriteFn draw_sprite;     /* a sprite with DrawParams, the global PalFX, the palette remap and the blend mode */
    RenderClearFn clear;
    RenderPutPixelFn put_pixel;
    RenderPutPixelFn add_pixel;
    RenderInvertPixelFn invert_pixel;
    RenderLineFn draw_line;
    RenderLineFn draw_line_add;
    RenderRectFn draw_rect;             /* outline */
    RenderRectFn draw_rect_add;
    RenderRectBlendFn draw_rect_blend;
    RenderRectFn draw_rect_sub;
    RenderRectFn fill_rect;
    RenderRectFn fill_rect_add;         /* g_gfxFillRectColor: the colour is added to what is there */
    RenderRectBlendFn blend_rect;
    RenderRectFn fill_rect_sub;

    /* ---- output ---- */
    GfxCaptureFn capture;               /* malloc'ed RGBA of the render target, top-down; NULL when not supported */
    RenderPresentFn present;            /* shows the screen buffer in the window (and flips) */
    void (*swap)(void);                 /* the window flip (SDL_Flip / SDL_GL_SwapBuffers) */
    void (*clear_window)(void);         /* clears the window after the flip (GL) */
} Renderer;

/* The active renderer (set by Renderer_Select, before the video mode is set). */
extern const Renderer *g_renderer;

extern const Renderer g_rendererSystem;
extern const Renderer g_rendererGlScreen;
#if defined(MUGEN_PLATFORM_ANDROID)
extern const Renderer g_rendererGlesScreen;   /* renderer_gles.c: OpenGLScreen through GLES (P7 M7.1) */
extern const Renderer g_rendererGles;         /* renderer_gles2d.c: everything on the GPU, RenderMode = GLES (P7 M7.2/M7.3) */
extern int g_glesFull;                        /* [Video] RenderMode = GLES was asked for */
extern const Renderer g_rendererVulkan;       /* renderer_gles2d.c: RENDER_OPENGL slot through Vulkan (P8 V8.3, RenderMode = Vulkan) */
extern const Renderer g_rendererVulkanScreen; /* renderer_vulkan.c: OpenGLScreen slot through Vulkan (P8 V8.1/V8.2) */
extern int g_vulkanRequested;                 /* [Video] RenderMode = Vulkan was asked for */
#if defined(MUGEN_ANDROID_DIAG)
extern int g_vulkanDebugFail;                 /* REMOVER-NO-RELEASE (item 10): [Video] VulkanDebugFail, forces a Vulkan failure to test the GLES fallback */
#else
#define g_vulkanDebugFail 0   /* release build: the failure tests do not exist, every use compiles out */
#endif
extern int g_vulkanValidation;                /* [Video] VulkanValidation = 1 (debug APK: the validation layer is on, D-057) */
extern int g_vulkanActive;                    /* ... and the probe passed: Renderer_ForMode picks the Vulkan table */
extern int Mugen_CompatVulkan;                /* libSDL.so (sdl12-compat, D-054): the next SDL_SetVideoMode(SDL_OPENGL) makes a Vulkan window */
#endif
extern const Renderer g_rendererGl;
extern const Renderer g_rendererNone;

/*
 * For the backends (renderer_*.c): the software render target (an SDL surface; also used by OpenGLScreen), and the
 * two halves of a software present: Gfx_PresentBegin runs the pre-present hook and returns the SDL surface of the
 * screen buffer (NULL when it is not one: nothing to show), Gfx_PresentEnd flips and clears like the active renderer
 * says (swap, clear_window), when the video mode is double buffered.
 */
struct SDL_Surface;
int Soft_TargetCreate(struct Sprite *spr, int depth, int w, int h);
int Soft_TargetBind(void *texture);
struct SDL_Surface *Gfx_PresentBegin(struct SpriteSet *set, int sprite);
#ifdef MUGEN_PLATFORM_ANDROID
struct SDL_Surface *Gfx_FitSurface(struct SDL_Surface *src, struct SDL_Surface *dst, int x, int y, int w, int h);
#endif
void Gfx_PresentEnd(void);

/* Video_OnResize of each renderer (video.c). */
void Video_ResizeSystem(int width, int height);
void Video_ResizeGlScreen(int width, int height);
void Video_ResizeGl(int width, int height);

/* Renderer of g_renderMode value `mode` (0..GFX_RENDERER_COUNT-1). */
const Renderer *Renderer_ForMode(int mode);

/* Makes renderer `mode` the active one and points the g_gfx* entry points at its operations. */
void Renderer_Select(int mode);

/* Non-zero when the active renderer has all the RENDERER_CAP_* bits of `bits`. */
#define Renderer_Has(bits) ((g_renderer->caps & (bits)) == (bits))

#endif /* MUGEN_RENDERER_H */
