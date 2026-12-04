/*
 * RENDER_OPENGL_SCREEN on Android through Vulkan (P8 V8.1, D-054): like renderer_gles.c, the engine draws with the software
 * renderer into the RGB565 screen buffer and the buffer is shown by the GPU backend. V8.1 only proves the backend: the window is
 * a Vulkan window, the swapchain runs, and every presented frame clears the screen to a slowly cycling colour (the game plays
 * behind it, invisibly). V8.2 shows the buffer. Selected by [Video] RenderMode = Vulkan; init failure falls back to GLES (video.c).
 * Everything is under MUGEN_PLATFORM_ANDROID.
 */
#if defined(MUGEN_PLATFORM_ANDROID)
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include "platform/perf_hooks.h"

#include <math.h>

#include "mugen.h"
#include "render/vk_core.h"

/* REMOVER-NO-RELEASE (05-diagnosticos-a-remover.md items 1-3, 8): once-per-presented-frame hooks, as Gfx_AndroidDebugFrame. */
void Mugen_WatchdogBeat(void);
void Mugen_PerfFrame(void);

int g_vulkanRequested;
int g_vulkanActive;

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
    /* the frame is presented by VkCore_Frame */
}

static void MUGEN_CDECL Vk_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
{
    static int errors = 0;
    static unsigned int frame = 0;
    SDL_Surface *surface = Gfx_PresentBegin(set, sprite);
    float t;

    if (surface == NULL) {
        return;
    }
    Mugen_WatchdogBeat();
    Mugen_PerfFrame();
    Mugen_PerfEnter(MUGEN_PERF_UPDATE);
    t = (float)(frame++ % 360u) * (6.2831853f / 360.0f);        /* a full colour cycle every 6 s at 60 fps */
    if (!VkCore_Frame(0.5f + 0.5f * sinf(t), 0.5f + 0.5f * sinf(t + 2.0944f), 0.5f + 0.5f * sinf(t + 4.1888f)) && errors++ < 5) {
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
