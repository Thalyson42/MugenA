/*
 * RENDER_OPENGL_SCREEN on Android (P7 M7.1, D-052): the engine draws with the software renderer into the RGB565 screen
 * buffer, and the buffer is shown through GLES (gles_present.c) instead of SDL_UpdateRect. The draw operations are the
 * ones of the System renderer; only init/deinit/present/swap differ. Everything is under MUGEN_PLATFORM_ANDROID.
 */
#if defined(MUGEN_PLATFORM_ANDROID)
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include "platform/perf_hooks.h"

#include "mugen.h"
#include "render/gles_present.h"

/* once-per-presented-frame hooks (Mugen_WatchdogBeat, Mugen_PerfFrame): platform/perf_hooks.h, empty unless MUGEN_ANDROID_DIAG */

static int Gles_Init(void)
{
    if (!GlesPresent_Init()) {
        Log_Printf("gles: init failed (%s). ", GlesPresent_Error());
        return 0;
    }
    Log_Printf("gles: %s. ", GlesPresent_Info());
    return 1;
}

static void Gles_Deinit(void)
{
    GlesPresent_Deinit();
}

static void Gles_Swap(void)
{
    SDL_GL_SwapBuffers();
}

static void MUGEN_CDECL Gles_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
{
    static int errors = 0;
    SDL_Surface *surface = Gfx_PresentBegin(set, sprite);

    if (surface == NULL) {
        return;
    }
    surface = Gfx_FitSurface(surface, NULL, x, y, w, h);
    Mugen_WatchdogBeat();
    Mugen_PerfFrame();
    Mugen_PerfEnter(MUGEN_PERF_UPDATE);
    if (!GlesPresent_Frame(surface->pixels, surface->pitch, surface->w, surface->h) && errors++ < 5) {
        Log_Printf("gles: frame failed (%s). ", GlesPresent_Error());
    }
    Mugen_PerfLeave();
    Gfx_PresentEnd();
}

const Renderer g_rendererGlesScreen = {
    .name = "gles-screen",
    .caps = RENDERER_CAP_GL_CONTEXT,
    .init = Gles_Init,
    .deinit = Gles_Deinit,
    .resize = Video_ResizeGlScreen,
    .target_create = Soft_TargetCreate,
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
    .present = Gles_Present,
    .swap = Gles_Swap,
};
#else
typedef int mugen_renderer_gles_empty_unit;
#endif
