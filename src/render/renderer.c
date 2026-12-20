/*
 * The renderer interface: selection of the active backend and the null
 * renderer (see renderer.h and docs/android-port/render-api.md).
 */
#include "platform/platform.h"

#include "mugen.h"
#include "render/render_scale.h"

const Renderer *g_renderer = &g_rendererSystem;

/* ---- the null renderer (g_renderMode 3: never selected, system.c only accepts 0..2) ---- */

static void MUGEN_CDECL Null_Nop(void)
{
}

static int Null_Zero(void)
{
    return 0;
}

static void MUGEN_CDECL Null_Draw(SpriteSet *set, int sprite, const DrawParams *dp)
{
}

/*
 * Mirrors the original's table 3: every primitive is a no-op, there is no capture and no present, and no
 * capability (the original gave this mode the "OpenGL" checks, but nothing can select it).
 */
const Renderer g_rendererNone = {
    .name = "none",
    .caps = 0,
    .max_texture_size = Null_Zero,
    .draw_sprite = Null_Draw,
    .clear = (RenderClearFn)Null_Nop,
    .put_pixel = (RenderPutPixelFn)Null_Nop,
    .add_pixel = (RenderPutPixelFn)Null_Nop,
    .invert_pixel = (RenderInvertPixelFn)Null_Nop,
    .draw_line = (RenderLineFn)Null_Nop,
    .draw_line_add = (RenderLineFn)Null_Nop,
    .draw_rect = (RenderRectFn)Null_Nop,
    .draw_rect_add = (RenderRectFn)Null_Nop,
    .draw_rect_blend = (RenderRectBlendFn)Null_Nop,
    .draw_rect_sub = (RenderRectFn)Null_Nop,
    .fill_rect = (RenderRectFn)Null_Nop,
    .fill_rect_add = (RenderRectFn)Null_Nop,
    .blend_rect = (RenderRectBlendFn)Null_Nop,
    .fill_rect_sub = (RenderRectFn)Null_Nop,
    .swap = Null_Nop,
};

/* ---- selection ---- */

/* 0x0046C190 (with Gfx_SelectRenderer): the renderer of g_renderMode value `mode`. */
const Renderer *Renderer_ForMode(int mode)
{
    switch (mode) {
    case RENDER_SYSTEM:
        return &g_rendererSystem;
    case RENDER_OPENGL_SCREEN:
#if defined(MUGEN_PLATFORM_ANDROID)
        return g_vulkanActive ? &g_rendererVulkanScreen    /* D-054: ... or through Vulkan (RenderMode = Vulkan) */
                              : &g_rendererGlesScreen;     /* D-052: the same mode, shown through GLES */
#else
        return &g_rendererGlScreen;
#endif
    case RENDER_OPENGL:
#if defined(MUGEN_PLATFORM_ANDROID)
        return g_vulkanActive ? &g_rendererVulkan   /* D-056: RenderMode = Vulkan, the GPU renderer on Vulkan */
                              : &g_rendererGles;    /* config.c lets only RenderMode = GLES/Vulkan reach this on Android */
#else
        return &g_rendererGl;
#endif
    default:
        return &g_rendererNone;
    }
}

void Renderer_Select(int mode)
{
    const Renderer *r = Renderer_ForMode(mode);

#ifdef MUGEN_PLATFORM_ANDROID
    r = RenderScale_Wrap(r);
#endif
    g_renderer = r;
    g_gfxClear = (GfxClearFn)r->clear;
    g_gfxPutPixel = (GfxFn)r->put_pixel;
    g_gfxAddPixel = (GfxFn)r->add_pixel;
    g_gfxInvertPixel = (GfxFn)r->invert_pixel;
    g_gfxDrawLine = (GfxFn)r->draw_line;
    g_gfxDrawLineAdd = (GfxFn)r->draw_line_add;
    g_gfxDrawRect = (GfxFn)r->draw_rect;
    g_gfxDrawRectAdd = (GfxFn)r->draw_rect_add;
    g_gfxDrawRectBlend = (GfxFn)r->draw_rect_blend;
    g_gfxDrawRectSub = (GfxFn)r->draw_rect_sub;
    g_gfxFillRect = (GfxRectFn)r->fill_rect;
    g_gfxFillRectColor = (GfxFillRectFn)r->fill_rect_add;
    g_gfxBlendRect = (GfxBlendRectFn)r->blend_rect;
    g_gfxFillRectSub = (GfxFn)r->fill_rect_sub;
    g_gfxCapture = r->capture;
    g_gfxPresent = (GfxPresentFn)r->present;
}
