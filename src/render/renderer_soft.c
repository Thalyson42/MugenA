/*
 * The software renderer (RENDER_SYSTEM; also the drawing half of OpenGLScreen): RGB565 SDL surfaces, drawn by prim.c
 * (primitives) and softrender.c / softblend.c (sprites). It is the renderer of the Android port until P7.
 *
 * Operations here are per drawing operation; the pixel loops are in the files above and are untouched by P6.
 * No textures (no RENDERER_CAP_TEXTURES): the texture operations are NULL.
 */
#include "platform/platform.h"

#include "mugen.h"

/* ---- render targets ---- */

/*
 * A width x height SDL surface in the video surface's pixel format, as a sprite (0x0046B930, the non-OpenGL branch of
 * Screen_Create). Returns 0 when it cannot be made (Sprite_Init frees the surface then).
 */
int Soft_TargetCreate(Sprite *spr, int depth, int w, int h)
{
    const SDL_PixelFormat *fmt = g_videoSurface->format;
    SDL_Surface *surface = SDL_CreateRGBSurface(0, w, h, depth, fmt->Rmask, fmt->Gmask, fmt->Bmask, fmt->Amask);

    if (surface == NULL) {
        return 0;
    }
    SDL_SetClipRect(surface, NULL);
    return Sprite_Init(SPRITE_INIT_OWN, spr, SPRITE_FORMAT_SURFACE, surface, sizeof(SDL_Surface), w, h, depth, 0, 0);
}

/* A texture target cannot exist with this renderer. */
int Soft_TargetBind(void *texture)
{
    return 0;
}

/* ---- output ---- */

static void Soft_Swap(void)
{
    SDL_Flip(g_videoSurface);
}

const Renderer g_rendererSystem = {
    .name = "system",
    .caps = 0,
    .resize = Video_ResizeSystem,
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
    .present = Gfx_Present,
    .swap = Soft_Swap,
};
