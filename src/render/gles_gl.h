#ifndef MUGEN_GLES_GL_H
#define MUGEN_GLES_GL_H

/*
 * The GLES side of the Android GPU renderer (P7 M7.2/M7.3, D-052): shaders, textures, render targets, sprite quads and
 * solid primitives. Plain C types only: gles_gl.c includes the GLES headers, which cannot share a translation unit with
 * the engine's desktop-GL stub header. The engine-facing half is renderer_gles2d.c.
 *
 * Coordinates are those of the current render target, y down, in pixels; the target is either a texture (render to
 * texture, stored top row first) or the window (the game-size view letterboxed into the real window).
 */

/* Blend of a sprite quad. */
enum {
    GLES_BLEND_NONE = 0,    /* replace */
    GLES_BLEND_MASK = 1,    /* premultiplied alpha: ONE, 1 - SRC_ALPHA */
    GLES_BLEND_CONST = 2,   /* dst * dstA + src (src already scaled by alpha_src) */
    GLES_BLEND_CONST_SUB = 3,   /* dst * dstA - src */
    GLES_BLEND_ALPHA = 4    /* as MASK, for an additive draw whose alphas sum to 1 */
};

/* One sprite quad: corners in triangle-strip order (top left, top right, bottom left, bottom right). */
typedef struct GlesSprite {
    unsigned int tex;           /* the sprite (8-bit index, or RGB/RGBA) */
    unsigned int pal;           /* 256x1 RGBA palette, 0 for an RGBA sprite */
    float v[8];                 /* x, y of the 4 corners */
    float tc[12];               /* s, t, q of the 4 corners (texture2DProj) */
    int repeat_s;               /* wrap S: repeat (stretched quads) instead of clamp */
    int pixel_filter;
    int source_w, source_h;
    int linear;                 /* linear filtering instead of nearest */
    int mask;                   /* index 0 (or alpha 0) is transparent */
    float add[3];               /* PalFX: /255 */
    float mul[3];               /* PalFX: /256 */
    float colorbal;             /* PalFX: colour / 256 */
    int invert;                 /* PalFX invertall */
    float srcmul;               /* alpha_src */
    int blend;                  /* GLES_BLEND_* */
    float blend_dst;            /* alpha_dst (CONST modes) */
} GlesSprite;

/* Solid primitives. */
enum { GLES_PRIM_POINTS_QUADS = 0, GLES_PRIM_LINES = 1, GLES_PRIM_LINE_LOOP = 2, GLES_PRIM_STRIP = 3 };
enum { GLES_SOLID_CONST = 0, GLES_SOLID_CONST_SUB = 1, GLES_SOLID_INVERT = 2 };

/* Texture storage. */
enum { GLES_TEX_INDEX8 = 0, GLES_TEX_RGB24 = 1, GLES_TEX_RGBA32 = 2 };

int GlesGl_Init(void);                      /* 1 on success; GlesGl_Error() otherwise */
void GlesGl_Deinit(void);
const char *GlesGl_Info(void);
const char *GlesGl_Error(void);
int GlesGl_MaxTextureSize(void);

unsigned int GlesGl_TexNew(void);
void GlesGl_TexDelete(unsigned int id);
/* (Re)allocates the texture and uploads w x h pixels (NULL: allocate only). 0 on a GL error. */
int GlesGl_TexImage(unsigned int id, int kind, int w, int h, const void *pixels);
int GlesGl_PaletteImage(unsigned int id, const void *rgba256);

/*
 * Selects where to draw: texture tex (0: the window) of logical size w x h. For the window, w x h is the game size and
 * the view is letterboxed into the real window. Resets the scissor to the whole target.
 */
void GlesGl_SetSamples(int samples);
void GlesGl_SetTarget(unsigned int tex, int w, int h);
void GlesGl_Scissor(int x1, int y1, int x2, int y2, int whole_target);   /* exclusive far edges */
void GlesGl_Clear(float r, float g, float b);                            /* the whole target, no scissor */
void GlesGl_ClearWindow(void);                                           /* the real window, black */
void GlesGl_RefreshWindowSize(void);

void GlesGl_DrawSprite(const GlesSprite *s);
void GlesGl_DrawSolid(int prim, const float *xy, int n, float r, float g, float b, int kind, float src, float dst);
/* Draws a texture over the rectangle x, y, w, h of the target with nearest filtering. */
void GlesGl_Blit(unsigned int tex, float x, float y, float w, float h, int source_w, int source_h, int filter);

/* RGBA pixels of the whole bound texture target, top row first (the target stores it so). 0 for the window. */
int GlesGl_ReadTarget(int w, int h, unsigned char *out);

/*
 * The functions above as a table, so that renderer_gles2d.c drives either the GLES layer (gles_gl.c: g_glesGpuApi) or the Vulkan
 * layer (vk_core.c, vk_gpu.inc: g_vkGpuApi, P8 V8.3/D-056). Swap is NULL for GLES (the caller swaps the GL buffers); for
 * Vulkan it ends the frame: submit and present.
 */
typedef struct GlesGpuApi {
    int (*Init)(void);
    void (*Deinit)(void);
    const char *(*Info)(void);
    const char *(*Error)(void);
    int (*MaxTextureSize)(void);
    unsigned int (*TexNew)(void);
    void (*TexDelete)(unsigned int id);
    int (*TexImage)(unsigned int id, int kind, int w, int h, const void *pixels);
    int (*PaletteImage)(unsigned int id, const void *rgba256);
    void (*SetTarget)(unsigned int tex, int w, int h);
    void (*Scissor)(int x1, int y1, int x2, int y2, int whole_target);
    void (*Clear)(float r, float g, float b);
    void (*ClearWindow)(void);
    void (*RefreshWindowSize)(void);
    void (*DrawSprite)(const GlesSprite *s);
    void (*DrawSolid)(int prim, const float *xy, int n, float r, float g, float b, int kind, float src, float dst);
    void (*Blit)(unsigned int tex, float x, float y, float w, float h, int source_w, int source_h, int filter);
    int (*ReadTarget)(int w, int h, unsigned char *out);
    void (*Swap)(void);
    void (*SetSamples)(int samples);
} GlesGpuApi;

extern const GlesGpuApi g_glesGpuApi;
extern const GlesGpuApi g_vkGpuApi;

#endif
