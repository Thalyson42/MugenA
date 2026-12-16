/*
 * RENDER_OPENGL_SCREEN on Android through Vulkan (P8 V8.1/V8.2, D-054/D-055): like renderer_gles.c, the engine draws with the
 * software renderer into the RGB565 screen buffer and the buffer is shown by the GPU backend (vk_core.c: staging buffer, texture,
 * a letterboxed quad). Selected by [Video] RenderMode = VulkanScreen (V8.3, D-056: RenderMode = Vulkan is the full renderer, renderer_gles2d.c); init failure falls back to GLES (video.c).
 * Everything is under MUGEN_PLATFORM_ANDROID.
 */
#if defined(MUGEN_PLATFORM_ANDROID)
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include "platform/perf_hooks.h"

#include "mugen.h"
#include "render/vk_core.h"

/* once-per-presented-frame hooks (Mugen_WatchdogBeat, Mugen_PerfFrame): platform/perf_hooks.h, empty unless MUGEN_ANDROID_DIAG */

int g_vulkanRequested;
int g_vulkanActive;
#if defined(MUGEN_ANDROID_DIAG)
int g_vulkanDebugFail;      /* diagnostic build only (item 10): [Video] VulkanDebugFail = 1 fails the probe, 2 fails the init after the window exists: tests the GLES fallbacks */
#endif
int g_vulkanValidation;     /* [Video] VulkanValidation = 1: enable VK_LAYER_KHRONOS_validation when the APK carries it (D-057) */

static int Vk_Init(void)
{
    if (!VkCore_Init()) {
        Log_Printf("vulkan: init failed (%s). ", VkCore_Error());
        return 0;
    }
    Log_Printf("vulkan: %s. ", VkCore_Info());
    return 1;
}

static void Vk_Deinit(void)
{
    VkCore_Deinit();
}

static void Vk_Resize(int width, int height)
{
    (void)width;
    (void)height;
    VkCore_Resized();
}

static void Vk_Swap(void)
{
    /* the frame is presented by VkCore_FrameScreen (in Vk_Present) */
}

static void MUGEN_CDECL Vk_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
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
    if (!VkCore_FrameScreen(surface->pixels, surface->pitch, surface->w, surface->h) && errors++ < 5) {
        Log_Printf("vulkan: frame failed (%s). ", VkCore_Error());
    }
    Mugen_PerfLeave();
    Gfx_PresentEnd();
}

const Renderer g_rendererVulkanScreen = {
    .name = "vulkan-screen",
    .caps = RENDERER_CAP_VULKAN_WINDOW,
    .init = Vk_Init,
    .deinit = Vk_Deinit,
    .resize = Vk_Resize,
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
    .present = Vk_Present,
    .swap = Vk_Swap,
};
#else
typedef int mugen_renderer_vulkan_empty_unit;
#endif
