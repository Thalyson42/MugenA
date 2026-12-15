/*
 * The OpenGL renderers: RENDER_OPENGL (GL drawing, glrender.c / prim.c) and RENDER_OPENGL_SCREEN (software drawing, the
 * RGB565 screen buffer uploaded as one texture and drawn to the window). The operations are thin wrappers over the
 * original functions of glrender.c, prim.c and gfx.c; they exist so that nothing else needs to know that GL is there.
 *
 * Behaviour is that of the original: the wrappers only reorder arguments or drop a return value. The Android build
 * compiles this file against the GL stubs (D-013) and never selects these tables until P7 (GLES).
 */
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include <GL/gl.h>

#include "mugen.h"

#define RGL_FRAMEBUFFER 0x8D40

/* ---- window and context ---- */

static int Gl_InitScreenMode(void)
{
    return Gl_Init(0);
}

static int Gl_InitFullMode(void)
{
    return Gl_Init(1);
}

static void Gl_DeinitOp(void)
{
    Gl_Deinit();
}

static void Gl_SetupViewOp(void)
{
    Gl_SetupView();
}

/* ---- textures ---- */

static int Gl_MaxTextureSize(void)
{
    return g_glMaxTextureSize;
}

static void *Gl_TexCreateOp(void)
{
    return GlTex_Create();
}

static int Gl_TexFreeOp(void *tex)
{
    return GlTex_Free((GlTex *)tex);
}

static int Gl_TexDeleteOp(void *tex)
{
    return GlTex_Delete((GlTex *)tex);
}

static int Gl_TexUpload2DOp(void *tex, int w, int h, int bpp, const void *pixels)
{
    return GlTex_Upload2D(h, bpp, (GlTex *)tex, pixels, w);
}

/* A 256-colour palette as a 1D texture (a GLES backend stores it as a 256x1 2D texture, P7). */
static int Gl_TexUploadPaletteOp(void *tex, const void *rgba256)
{
    return GlTex_Upload1D((GlTex *)tex, 0x100, rgba256);
}

static unsigned int Gl_TexBytesOp(const void *tex)
{
    return ((const GlTex *)tex)->size;
}

/* ---- render targets ---- */

/* A w x h render target texture with a depth buffer as a sprite (the OpenGL branch of Screen_Create). */
static int Gl_TargetCreate(Sprite *spr, int depth, int w, int h)
{
    void *vbuf = GlVbuf_Alloc(depth, w, h);

    return Sprite_Init(SPRITE_INIT_OWN, spr, SPRITE_FORMAT_TEXTURE, vbuf, 0x1C, w, h, depth, 0, 0);
}

static int Gl_TargetBind(void *texture)
{
    return GlVbuf_Bind((GlTex *)texture);
}

/* Back to the window: framebuffer 0, the viewport of the window and the view of the new target. */
static void Gl_BindScreen(void)
{
    g_glewBindFramebufferEXT(RGL_FRAMEBUFFER, 0);
    g_glBoundFramebuffer = 0;
    glViewport(0, 0, g_videoWidth, g_videoHeight);
    Gl_SetupView();
}

/* ---- output ---- */

static void Gl_SwapOp(void)
{
    SDL_GL_SwapBuffers();
}

/* Clears the window (and depth) after the flip. */
static void Gl_ClearWindow(void)
{
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepth(1.0);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

/* Smallest power of two >= n, computed as the original does (0 for n <= 1). */
static int Gl_NextPow2(int n)
{
    unsigned int x = (unsigned int)n - 1;

    x |= x >> 1;
    x |= x >> 2;
    x |= x >> 4;
    x |= x >> 8;
    x |= x >> 16;
    return x == 0 ? 0 : (int)(x + 1);
}

/* OpenGLScreen: uploads the RGB565 screen buffer to g_glScreenTex and draws it to the window. */
static void Gl_PresentScreenBuffer(const SDL_Surface *surface)
{
    unsigned int *rgba = malloc(surface->h * surface->w * 4);
    int tex_w = Gl_NextPow2(surface->w);
    int tex_h = Gl_NextPow2(surface->h);
    const unsigned short *src;
    unsigned int *dst;
    int n;

    if (g_glScreenTexReady && g_glScreenTex.w >= tex_w && g_glScreenTex.h >= tex_h && !g_glScreenResized) {
        /* the texture is big enough */
    } else {
        if (g_glScreenTexReady) {
            if (g_glScreenTexCur != NULL) {
                g_glScreenTexCur->refs--;
            }
            GlTex_Delete(&g_glScreenTex);
            g_glScreenTexReady = 0;
            g_glScreenResized = 0;
        }
        GlTex_Init(&g_glScreenTex);
        GlTex_Alloc(&g_glScreenTex, tex_w, tex_h);
        g_glScreenTex.refs++;
        g_glScreenTexCur = &g_glScreenTex;
        g_glScreenTexReady = 1;
    }
    src = surface->pixels;
    dst = rgba;
    for (n = surface->h * surface->w; n != 0; n--) {
        unsigned int px = *src++;
        /* RGB565 -> R, G, B, 0xFF bytes */
        *dst++ = (((px | 0xFFFFFFE0u) << 14 | (px & 0x7E0)) << 5) | ((px >> 8) & 0xF8);
    }
    GlScreen_Upload(surface->h, surface->w, rgba);
    GlScreen_Draw(g_screenSurface->w, g_screenSurface->h);
    free(rgba);
}

/*
 * 0x0046BCF0 (OpenGLScreen half): g_gfxPresent of the OpenGLScreen renderer: draws the screen buffer (an SDL surface)
 * through GL, then flips.
 */
static void MUGEN_CDECL GlScreen_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
{
    SDL_Surface *surface = Gfx_PresentBegin(set, sprite);

    if (surface == NULL) {
        return;
    }
    Gl_PresentScreenBuffer(surface);
    Gfx_PresentEnd();
}

/* ---- the tables ---- */

const Renderer g_rendererGlScreen = {
    .name = "opengl-screen",
    .caps = RENDERER_CAP_GL_CONTEXT,
    .init = Gl_InitScreenMode,
    .deinit = Gl_DeinitOp,
    .resize = Video_ResizeGlScreen,
    .target_create = Soft_TargetCreate,     /* the screen buffer is an SDL surface */
    .target_bind = Soft_TargetBind,
    .draw_sprite = Sprite_DrawSoft,
    .clear = Gfx_SoftClear,
    .put_pixel = Gfx_SoftPutPixel,
    .add_pixel = Gfx_SoftAddPixel,
    .invert_pixel = Gfx_SoftInvertPixel,
    .draw_line = Gfx_SoftDrawLine,
    .draw_line_add = Gfx_SoftDrawLineAdd,
    .draw_rect = Gfx_SoftDrawRect,
    .draw_rect_add = Gfx_SoftDrawRectAdd,
    .draw_rect_blend = Gfx_SoftDrawRectBlend,
    .draw_rect_sub = Gfx_SoftDrawRectSub,
    .fill_rect = Gfx_SoftFillRect,
    .fill_rect_add = Gfx_SoftFillRectAdd,
    .blend_rect = Gfx_SoftBlendRect,
    .fill_rect_sub = Gfx_SoftFillRectSub,
    .present = GlScreen_Present,
    .swap = Gl_SwapOp,
};

const Renderer g_rendererGl = {
    .name = "opengl",
    .caps = RENDERER_CAP_TEXTURES | RENDERER_CAP_GL_CONTEXT | RENDERER_CAP_NATIVE_COLORS | RENDERER_CAP_SCALED_PRESENT |
            RENDERER_CAP_QUAD_PARALLAX | RENDERER_CAP_TRUECOLOR_SPRITES | RENDERER_CAP_DEPTH_TARGETS |
            RENDERER_CAP_PALETTE_1D,
    .init = Gl_InitFullMode,
    .deinit = Gl_DeinitOp,
    .resize = Video_ResizeGl,
    .setup_view = Gl_SetupViewOp,
    .max_texture_size = Gl_MaxTextureSize,
    .tex_create = Gl_TexCreateOp,
    .tex_free = Gl_TexFreeOp,
    .tex_delete = Gl_TexDeleteOp,
    .tex_upload_2d = Gl_TexUpload2DOp,
    .tex_upload_palette = Gl_TexUploadPaletteOp,
    .tex_bytes = Gl_TexBytesOp,
    .target_create = Gl_TargetCreate,
    .target_bind = Gl_TargetBind,
    .bind_screen = Gl_BindScreen,
    .clip_changed = Gl_ApplyClipRect,
    .draw_sprite = Sprite_DrawGL,
    .clear = Gfx_GlClear,
    .put_pixel = Gfx_GlPutPixel,
    .add_pixel = Gfx_GlAddPixel,
    .invert_pixel = Gfx_GlInvertPixel,
    .draw_line = Gfx_GlDrawLine,
    .draw_line_add = Gfx_GlDrawLineAdd,
    .draw_rect = Gfx_GlDrawRect,
    .draw_rect_add = Gfx_GlDrawRectAdd,
    .draw_rect_blend = Gfx_GlDrawRectBlend,
    .draw_rect_sub = Gfx_GlDrawRectSub,
    .fill_rect = Gfx_GlFillRect,
    .fill_rect_add = Gfx_GlFillRectAdd,
    .blend_rect = Gfx_GlBlendRect,
    .fill_rect_sub = Gfx_GlFillRectSub,
    .capture = Gl_Capture,
    .present = Gl_Present,
    .swap = Gl_SwapOp,
    .clear_window = Gl_ClearWindow,
};
