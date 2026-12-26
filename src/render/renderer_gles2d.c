/*
 * The Android GPU renderer (P7 M7.2/M7.3, D-052): RenderMode = GLES in mugen.cfg. Everything is drawn by the GPU through
 * GLES (gles_gl.c): sprites and fonts are textures, render targets are textures, the window shows the game-size screen
 * letterboxed. It implements the Renderer operations of the desktop OpenGL renderer (glrender.c, prim.c), with the
 * behaviour of those functions; the shaders are embedded (the desktop ones are files of the game's data folder).
 * Everything is under MUGEN_PLATFORM_ANDROID.
 */
#if defined(MUGEN_PLATFORM_ANDROID)
#define WIN32_LEAN_AND_MEAN
#include "platform/platform.h"
#include "platform/perf_hooks.h"

#include <math.h>

#include "mugen.h"
#ifdef MUGEN_PLATFORM_ANDROID
#include "online.h"
#include "options_ext.h"
#endif
#include "render/gles_gl.h"

/* once-per-presented-frame hooks (Mugen_WatchdogBeat, Mugen_PerfFrame): platform/perf_hooks.h, empty unless MUGEN_ANDROID_DIAG */

/* [Video] RenderMode = GLES: set by config.c (RENDER_OPENGL with this renderer instead of desktop GL). */
int g_glesFull;

static GlTex *s_sysTex[2];
enum { STREAM_PALETTES = 32 };
static struct {
    GlTex *texture;
    int count;
    unsigned char colors[256 * 4];
} s_streamPalettes[STREAM_PALETTES];
static unsigned int s_nextStreamPalette;

/* The GPU layer under this renderer: gles_gl.c (g_rendererGles) or vk_core.c (g_rendererVulkan, P8 V8.3/D-056). */
static const GlesGpuApi *s_gpu = &g_glesGpuApi;

/* ---- textures ---- */

static int Gles_MaxTextureSize(void)
{
    return s_gpu->MaxTextureSize();
}

static void *Gles_TexCreate(void)
{
    GlTex *tex = calloc(1, sizeof(GlTex));

    if (tex == NULL) {
        g_outOfMemory = 1;
        return NULL;
    }
    tex->id = s_gpu->TexNew();
    if (tex->id == 0) {
        free(tex);
        return NULL;
    }
    return tex;
}

static int Gles_TexDelete(void *p)
{
    GlTex *tex = p;

    if (tex->refs > 0) {
        return 0;
    }
    s_gpu->TexDelete(tex->id);
    tex->id = 0;
    tex->size = 0;
    return 1;
}

static int Gles_TexFree(void *p)
{
    if (p != NULL) {
        if (!Gles_TexDelete(p)) {
            return 0;
        }
        free(p);
    }
    return 1;
}

static int Gles_TexUpload2D(void *p, int w, int h, int bpp, const void *pixels)
{
    GlTex *tex = p;
    unsigned char *premul = NULL;
    int ok, kind;

    if (bpp <= 8) {
        kind = GLES_TEX_INDEX8;
    } else if (bpp == 24) {
        kind = GLES_TEX_RGB24;
    } else if (bpp == 32) {
        kind = GLES_TEX_RGBA32;
        if (pixels != NULL) {
            premul = Gl_Premultiply(w * h * 4, pixels);
            if (premul == NULL) {
                return 0;
            }
        }
    } else {
        return 0;
    }
    ok = s_gpu->TexImage(tex->id, kind, w, h, premul != NULL ? premul : pixels);
    free(premul);
    tex->w = w;
    tex->h = h;
    tex->size = ok ? (unsigned int)(w * h * (kind == GLES_TEX_INDEX8 ? 1 : kind == GLES_TEX_RGB24 ? 3 : 4)) : 0;
    return ok;
}

static int Gles_TexUploadPalette(void *p, const void *rgba256)
{
    GlTex *tex = p;
    int ok = s_gpu->PaletteImage(tex->id, rgba256);

    tex->w = 256;
    tex->h = 1;
    tex->size = ok ? 256 * 4 : 0;
    return ok;
}

static unsigned int Gles_TexBytes(const void *tex)
{
    return ((const GlTex *)tex)->size;
}

static GlTex *Gles_StreamPalette(const Palette *pal)
{
    if (!pal->data || pal->count <= 0 || pal->count > 256) return NULL;
    size_t size = (size_t)pal->count * 4;
    for (int i = 0; i < STREAM_PALETTES; ++i)
        if (s_streamPalettes[i].count == pal->count && !memcmp(s_streamPalettes[i].colors, pal->data, size))
            return s_streamPalettes[i].texture;
    unsigned int i = s_nextStreamPalette++ % STREAM_PALETTES;
    s_streamPalettes[i].count = 0;
    GlTex *tex = s_streamPalettes[i].texture;
    if (!tex) s_streamPalettes[i].texture = tex = Gles_TexCreate();
    if (!tex) return NULL;
    unsigned char *colors = s_streamPalettes[i].colors;
    memcpy(colors, pal->data, size);
    memset(colors + size, 0, sizeof(s_streamPalettes[i].colors) - size);
    if (!Gles_TexUploadPalette(tex, colors)) return NULL;
    s_streamPalettes[i].count = pal->count;
    return tex;
}

/* ---- render targets and clip ---- */

static void Gles_ClipChanged(void)
{
    s_gpu->Scissor(g_clipX1, g_clipY1, g_clipX2, g_clipY2,
                   g_clipX1 == 0 && g_clipY1 == 0 && g_clipX2 == g_targetWidth && g_clipY2 == g_targetHeight);
}

/* A w x h render target texture as a sprite. */
static int Gles_TargetCreate(Sprite *spr, int depth, int w, int h)
{
    GlTex *tex;

    if (depth <= 16) {
        MatchLog_Printf(3, "GLES target does not support coldepth %i\n", depth);
        return 0;
    }
    tex = Gles_TexCreate();
    if (tex == NULL) {
        return 0;
    }
    if (!s_gpu->TexImage(tex->id, GLES_TEX_RGBA32, w, h, NULL)) {
        Gles_TexFree(tex);
        return 0;
    }
    tex->w = w;
    tex->h = h;
    tex->size = (unsigned int)(w * h * 4);
    return Sprite_Init(SPRITE_INIT_OWN, spr, SPRITE_FORMAT_TEXTURE, tex, 0x1C, w, h, depth, 0, 0);
}

static int Gles_TargetBind(void *texture)
{
    GlTex *tex = texture;

    s_gpu->SetTarget(tex->id, tex->w, tex->h);
    g_glBoundFramebuffer = 1;
    return 1;
}

static void Gles_BindScreen(void)
{
    s_gpu->SetTarget(0, g_videoWidth, g_videoHeight);
    g_glBoundFramebuffer = 0;
}

/* ---- window and context ---- */

static int Gles_InitCommon(const char *tag)
{
    if (!s_gpu->Init()) {
        Log_Printf("%s: init failed (%s). ", tag, s_gpu->Error());
        return 0;
    }
    Log_Printf("%s: %s. ", tag, s_gpu->Info());
    g_glMaxTextureSize = s_gpu->MaxTextureSize();
    s_sysTex[0] = Gles_TexCreate();
    s_sysTex[1] = Gles_TexCreate();
    if (s_sysTex[0] == NULL || s_sysTex[1] == NULL) {
        Log_Printf("%s: could not create the system textures. ", tag);
        return 0;
    }
    g_gfxFlags |= 1;
    s_gpu->SetTarget(0, g_videoWidth, g_videoHeight);
    g_glBoundFramebuffer = 0;
    s_gpu->ClearWindow();
    return 1;
}

static int Gles_Init(void)
{
    s_gpu = &g_glesGpuApi;
    return Gles_InitCommon("gles");
}

static void Gles_Deinit(void);

#if defined(MUGEN_PLATFORM_ANDROID)
static int Vulkan_Init(void)
{
    s_gpu = &g_vkGpuApi;
    if (!Gles_InitCommon("vulkan")) {
        Gles_Deinit();              /* releases what was made through the Vulkan table (video.c falls back to GLES next) */
        s_gpu = &g_glesGpuApi;
        return 0;
    }
    return 1;
}
#endif

static void Gles_Deinit(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        if (s_sysTex[i] != NULL) {
            s_sysTex[i]->refs = 0;
            Gles_TexFree(s_sysTex[i]);
            s_sysTex[i] = NULL;
        }
    }
    for (i = 0; i < STREAM_PALETTES; ++i) Gles_TexFree(s_streamPalettes[i].texture);
    memset(s_streamPalettes, 0, sizeof(s_streamPalettes));
    s_nextStreamPalette = 0;
    s_gpu->Deinit();
}

static void Gles_Resize(int width, int height)
{
    (void)width;
    (void)height;
    s_gpu->RefreshWindowSize();
}

/* ---- sprites ---- */

typedef struct Mat4 {
    float m[16];        /* column major, as OpenGL */
} Mat4;

static void Mat_Identity(Mat4 *a)
{
    memset(a, 0, sizeof(*a));
    a->m[0] = a->m[5] = a->m[10] = a->m[15] = 1.0f;
}

/* a = a * b */
static void Mat_Mul(Mat4 *a, const Mat4 *b)
{
    Mat4 r;
    int i, j, k;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            float s = 0.0f;
            for (k = 0; k < 4; k++) {
                s += a->m[k * 4 + i] * b->m[j * 4 + k];
            }
            r.m[j * 4 + i] = s;
        }
    }
    *a = r;
}

static void Mat_Translate(Mat4 *a, float x, float y)
{
    Mat4 t;

    Mat_Identity(&t);
    t.m[12] = x;
    t.m[13] = y;
    Mat_Mul(a, &t);
}

static void Mat_Scale(Mat4 *a, float x, float y)
{
    Mat4 t;

    Mat_Identity(&t);
    t.m[0] = x;
    t.m[5] = y;
    Mat_Mul(a, &t);
}

/* glRotatef about a principal axis (0 = x, 1 = y, 2 = z), degrees. */
static void Mat_Rotate(Mat4 *a, float deg, int axis)
{
    Mat4 t;
    float r = (float)(deg * 3.14159265358979323846 / 180.0);
    float c = cosf(r), s = sinf(r);

    Mat_Identity(&t);
    if (axis == 0) {
        t.m[5] = c;  t.m[6] = s;
        t.m[9] = -s; t.m[10] = c;
    } else if (axis == 1) {
        t.m[0] = c;  t.m[2] = -s;
        t.m[8] = s;  t.m[10] = c;
    } else {
        t.m[0] = c;  t.m[1] = s;
        t.m[4] = -s; t.m[5] = c;
    }
    Mat_Mul(a, &t);
}

static void Mat_Point(const Mat4 *a, float x, float y, float *ox, float *oy)
{
    *ox = a->m[0] * x + a->m[4] * y + a->m[12];
    *oy = a->m[1] * x + a->m[5] * y + a->m[13];
}

static Sprite *Gles_SpriteAt(const SpriteSet *set, int index)
{
    const KeyedArray *a = set->sprites;

    return (Sprite *)(a->data + a->elem_size * index);
}

static int Gles_FlipSign(unsigned int flip, unsigned int bit)
{
    return (flip & bit) ? -1 : 1;
}

static void MUGEN_CDECL Gles_DrawSprite(SpriteSet *set, int sprite, const DrawParams *dp)
{
    Sprite *spr = Gles_SpriteAt(set, sprite);
    GlTex *tex = s_sysTex[0];
    GlTex *pal_tex = s_sysTex[1];
    int sx1 = Gles_FlipSign(dp->flip, DRAW_FLIP_H);
    int sy1 = Gles_FlipSign(dp->flip, DRAW_FLIP_V);
    int sx2 = Gles_FlipSign(dp->flip2, DRAW_FLIP_H);
    int sy2 = Gles_FlipSign(dp->flip2, DRAW_FLIP_V);
    int blend = dp->blend;
    int paletted = spr->bpp <= 8;
    int rgba32 = spr->bpp == 32;
    int w, h;
    float fw, fh, left, right;
    PalFx *fx;
    GlesSprite q;
    Mat4 m, shear;
    int special;
    float c0, c1;

    if (0.0f == dp->scale2_x || 0.0f == dp->scale2_y || 0.0f == dp->scale_x || 0.0f == dp->scale_y) {
        return;
    }
    w = spr->w;
    h = spr->h;
    if (spr->stream_image) {
        const Sprite *cached = Sprite_StreamFetch(spr);
        if (!cached) return;
        tex = cached->pixels;
    } else if (spr->format == SPRITE_FORMAT_TEXTURE) {
        tex = spr->pixels;
    } else {
        void *pixels = Sprite_GetPixels(set, sprite);

        if (pixels == NULL || !Gles_TexUpload2D(tex, w, h, spr->bpp, pixels)) {
            return;
        }
    }
    memset(&q, 0, sizeof(q));
    if (paletted) {
        Palette *pal = spr->stream_image ? SpriteSet_GetPalette(set, spr->pal_index) :
                       SpriteSet_GetPaletteConverted(set, spr->pal_index);

        if (!pal) return;
        if (pal->is_texture == 1) {
            pal_tex = pal->data;
        } else if (spr->stream_image) {
            pal_tex = Gles_StreamPalette(pal);
            if (!pal_tex) return;
        } else {
            int n = pal->count;
            const void *colors = pal->is_texture == 0 ? pal->data : NULL;

            if (n == 0x100) {
                Gles_TexUploadPalette(pal_tex, colors);
            } else if (n < 0x100) {
                unsigned char padded[0x100 * 4];

                memcpy(padded, colors, n * 4);
                memset(padded + n * 4, 0, (0x100 - n) * 4);
                Gles_TexUploadPalette(pal_tex, padded);
            } else {
                return;
            }
        }
        q.pal = pal_tex->id;
    }
    q.tex = tex->id;

    fx = PalFx_GetApplied();
    if (fx->invertall != 0) {
        /* inversion through blending: add <-> subtract with negated offsets (as Gl_DrawSprite) */
        int swap = 0;

        if (blend == BLEND_ADD) {
            if (1.0f == dp->alpha_dst) {
                blend = BLEND_SUB;
                swap = 1;
            }
        } else if (blend == BLEND_SUB) {
            blend = BLEND_ADD;
            swap = 1;
        }
        if (swap) {
            fx->add[0] = -fx->add[0];
            fx->invertall = 0;
            fx->add[1] = -fx->add[1];
            fx->add[2] = -fx->add[2];
        }
    }
    q.colorbal = (float)(fx->color * (1.0 / 256));
    q.add[0] = (float)(fx->add[0] / 255.0);
    q.add[1] = (float)(fx->add[1] / 255.0);
    q.add[2] = (float)(fx->add[2] / 255.0);
    q.mul[0] = (float)(fx->mul[0] * (1.0 / 256));
    q.mul[1] = (float)(fx->mul[1] * (1.0 / 256));
    q.mul[2] = (float)(fx->mul[2] * (1.0 / 256));
    q.invert = fx->invertall != 0;
    q.srcmul = dp->alpha_src;
    q.mask = dp->masked != 0;

    /* the transform of Gl_DrawSprite, composed here (the projection is the target's pixel grid) */
    Mat_Identity(&m);
    if ((double)(sx2 * sx1) * dp->scale2_x * dp->scale_x < 0.0) {
        Mat_Translate(&m, 0.99999899f, 0.0f);
    }
    if ((double)(sy2 * sy1) * dp->scale2_y * dp->scale_y < 0.0) {
        Mat_Translate(&m, 0.0f, 0.99999899f);
    }
    Mat_Translate(&m, dp->x, dp->y);
    Mat_Scale(&m, (float)((double)sx2 * dp->scale2_x), (float)((double)sy2 * dp->scale2_y));
    Mat_Rotate(&m, dp->angle_y, 0);
    Mat_Rotate(&m, dp->angle_z, 1);
    Mat_Rotate(&m, -dp->angle, 2);
    Mat_Identity(&shear);
    shear.m[4] = dp->shear_x;
    shear.m[1] = dp->shear_y;
    Mat_Mul(&m, &shear);
    Mat_Scale(&m, (float)((double)sx1 * dp->scale_x), (float)((double)sy1 * dp->scale_y));
    Mat_Translate(&m, (float)-spr->x, (float)-spr->y);

    if (blend != BLEND_NONE) {
        q.blend_dst = dp->alpha_dst;
        if (blend == BLEND_ADD) {
            double sum = (double)dp->alpha_src + dp->alpha_dst;

            q.blend = (0.999f <= sum && sum <= 1.001f) ? GLES_BLEND_ALPHA : GLES_BLEND_CONST;
        } else {
            q.blend = GLES_BLEND_CONST_SUB;
        }
    } else if (dp->masked != 0) {
        q.blend = GLES_BLEND_MASK;
    } else {
        q.blend = GLES_BLEND_NONE;
    }

    /* the quad: the top edge squeezed by width_ratio around width_anchor */
    fw = (float)w;
    fh = (float)h;
    left = 0.0f;
    right = fw;
    if (!(1.0f == dp->width_ratio)) {
        float d = (float)((double)fw * dp->width_ratio - fw);

        left = (float)(0.0 - (double)d * dp->width_anchor);
        right = (float)((1.0 - dp->width_anchor) * d + fw);
    }
    Mat_Point(&m, left, 0.0f, &q.v[0], &q.v[1]);
    Mat_Point(&m, right, 0.0f, &q.v[2], &q.v[3]);
    Mat_Point(&m, 0.0f, fh, &q.v[4], &q.v[5]);
    Mat_Point(&m, fw, fh, &q.v[6], &q.v[7]);

    /* texture coordinates: plain, or projective for stretched / offset / squeezed quads (Glr_QuadVertices) */
    special = !(1.0f == dp->top_stretch && 1.0f == dp->bottom_stretch && 0.0f == dp->top_offset && 0.0f == dp->bottom_offset &&
                1.0f == dp->width_ratio);
    c0 = dp->top_stretch;
    c1 = dp->bottom_stretch;
    if (!(0.0f < c0)) {
        c0 = 1.0f;
    }
    if (!(0.0f < c1)) {
        c1 = 1.0f;
    }
    if (!special) {
        static const float plain[12] = { 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1 };

        memcpy(q.tc, plain, sizeof(plain));
    } else {
        float qq = (float)((double)c0 / c1);
        double c2x2 = (double)dp->top_offset + dp->top_offset;
        double c3x2 = (double)dp->bottom_offset + dp->bottom_offset;

        if (0.0f != dp->width_ratio) {
            qq = (float)((double)qq / dp->width_ratio);
        }
        q.tc[0] = (float)(((1.0 - c0) - c2x2) * 0.5);  q.tc[1] = 0.0f; q.tc[2] = 1.0f;
        q.tc[3] = (float)((c0 + 1.0 - c2x2) * 0.5);    q.tc[4] = 0.0f; q.tc[5] = 1.0f;
        q.tc[6] = (float)(qq * (((1.0 - c1) - c3x2) * 0.5)); q.tc[7] = 1.0f; q.tc[8] = qq;
        q.tc[9] = (float)(qq * ((c1 + 1.0 - c3x2) * 0.5));   q.tc[10] = 1.0f; q.tc[11] = qq;
    }
    q.repeat_s = special;
    q.linear = !paletted;       /* RGBA sprites are filtered, indexed ones never (the palette lookup needs exact texels) */
    (void)rgba32;
    s_gpu->DrawSprite(&q);
}

/* ---- primitives (prim.c, OpenGL section) ---- */

static void Gles_Color(unsigned int color, float *r, float *g, float *b)
{
    *b = (float)((color >> 16 & 0xFF) / 255.0);
    *g = (float)((color >> 8 & 0xFF) / 255.0);
    *r = (float)((color & 0xFF) / 255.0);
}

static void Gles_Order(float *a, float *b)
{
    if (*b < *a) {
        float t = *a;

        *a = *b;
        *b = t;
    }
}

/* A rectangle's corners as floats, sorted; the far edges are moved by 0.9999 to include the last pixel. */
static void Gles_Rect(int x1, int y1, int x2, int y2, float *fx1, float *fy1, float *fx2, float *fy2)
{
    *fx1 = (float)x1;
    *fy1 = (float)y1;
    *fx2 = (float)x2;
    *fy2 = (float)y2;
    Gles_Order(fx1, fx2);
    Gles_Order(fy1, fy2);
    *fx2 = (float)((double)*fx2 + 0.9999);
    *fy2 = (float)((double)*fy2 + 0.9999);
}

static void Gles_Fill(float fx1, float fy1, float fx2, float fy2, unsigned int color, int kind, float src, float dst)
{
    float v[8] = { fx1, fy1, fx2, fy1, fx1, fy2, fx2, fy2 };
    float r, g, b;

    Gles_Color(color, &r, &g, &b);
    s_gpu->DrawSolid(GLES_PRIM_STRIP, v, 4, r, g, b, kind, src, dst);
}

static void Gles_Outline(float fx1, float fy1, float fx2, float fy2, unsigned int color, int kind, float src, float dst)
{
    float v[8] = { fx1, fy1, fx2, fy1, fx2, fy2, fx1, fy2 };
    float r, g, b;

    Gles_Color(color, &r, &g, &b);
    s_gpu->DrawSolid(GLES_PRIM_LINE_LOOP, v, 4, r, g, b, kind, src, dst);
}

static void MUGEN_CDECL Gles_Clear(unsigned int color)
{
    unsigned char src[4], dst[4];
    unsigned int mapped;
    float r, g, b;

    src[0] = (unsigned char)color;
    src[1] = (unsigned char)(color >> 8);
    src[2] = (unsigned char)(color >> 16);
    src[3] = 0xFF;
    PalFx_ApplyColor(src, dst);
    mapped = Video_MapRGB(dst[0], dst[1], dst[2]);
    Gles_Color(mapped, &r, &g, &b);
    s_gpu->Clear(r, g, b);
    Gles_ClipChanged();
}

static void MUGEN_CDECL Gles_PutPixel(int x, int y, unsigned int color)
{
    Gles_Fill((float)x, (float)y, (float)x + 1.0f, (float)y + 1.0f, color, GLES_SOLID_CONST, 1.0f, 0.0f);
}

static void MUGEN_CDECL Gles_AddPixel(int x, int y, unsigned int color)
{
    Gles_Fill((float)x, (float)y, (float)x + 1.0f, (float)y + 1.0f, color, GLES_SOLID_CONST, 1.0f, 1.0f);
}

static void MUGEN_CDECL Gles_InvertPixel(int x, int y)
{
    Gles_Fill((float)x, (float)y, (float)x + 1.0f, (float)y + 1.0f, 0x00FFFFFFu, GLES_SOLID_INVERT, 1.0f, 1.0f);
}

static void MUGEN_CDECL Gles_DrawLine(float x1, float y1, float x2, float y2, unsigned int color)
{
    float v[4] = { x1, y1, x2, y2 };
    float r, g, b;

    Gles_Color(color, &r, &g, &b);
    s_gpu->DrawSolid(GLES_PRIM_LINES, v, 2, r, g, b, GLES_SOLID_CONST, 1.0f, 0.0f);
}

static void MUGEN_CDECL Gles_DrawLineAdd(float x1, float y1, float x2, float y2, unsigned int color)
{
    float v[4] = { x1, y1, x2, y2 };
    float r, g, b;

    Gles_Color(color, &r, &g, &b);
    s_gpu->DrawSolid(GLES_PRIM_LINES, v, 2, r, g, b, GLES_SOLID_CONST, 1.0f, 1.0f);
}

static void MUGEN_CDECL Gles_DrawRectBlend(int x1, int y1, int x2, int y2, unsigned int color, int alpha_src, int alpha_dst)
{
    float fx1, fy1, fx2, fy2;

    Gles_Rect(x1, y1, x2, y2, &fx1, &fy1, &fx2, &fy2);
    Gles_Outline(fx1, fy1, fx2, fy2, color, GLES_SOLID_CONST, (float)(alpha_src * (1.0 / 256)),
                 (float)((1.0 / 256) * alpha_dst));
}

static void MUGEN_CDECL Gles_DrawRect(int x1, int y1, int x2, int y2, unsigned int color)
{
    Gles_DrawRectBlend(x1, y1, x2, y2, color, 0x100, 0);
}

static void MUGEN_CDECL Gles_DrawRectAdd(int x1, int y1, int x2, int y2, unsigned int color)
{
    Gles_DrawRectBlend(x1, y1, x2, y2, color, 0x100, 0x100);
}

static void MUGEN_CDECL Gles_DrawRectSub(int x1, int y1, int x2, int y2, unsigned int color)
{
    float fx1, fy1, fx2, fy2;

    Gles_Rect(x1, y1, x2, y2, &fx1, &fy1, &fx2, &fy2);
    Gles_Outline(fx1, fy1, fx2, fy2, color, GLES_SOLID_CONST_SUB, 1.0f, 1.0f);
}

static void MUGEN_CDECL Gles_BlendRect(int x1, int y1, int x2, int y2, unsigned int color, int alpha_src, int alpha_dst)
{
    float fx1, fy1, fx2, fy2;

    Gles_Rect(x1, y1, x2, y2, &fx1, &fy1, &fx2, &fy2);
    Gles_Fill(fx1, fy1, fx2, fy2, color, GLES_SOLID_CONST, (float)(alpha_src * (1.0 / 256)), (float)((1.0 / 256) * alpha_dst));
}

static void MUGEN_CDECL Gles_FillRect(int x1, int y1, int x2, int y2, unsigned int color)
{
    Gles_BlendRect(x1, y1, x2, y2, color, 0x100, 0);
}

static void MUGEN_CDECL Gles_FillRectAdd(int x1, int y1, int x2, int y2, unsigned int color)
{
    Gles_BlendRect(x1, y1, x2, y2, color, 0x100, 0x100);
}

static void MUGEN_CDECL Gles_FillRectSub(int x1, int y1, int x2, int y2, unsigned int color)
{
    float fx1, fy1, fx2, fy2;

    Gles_Rect(x1, y1, x2, y2, &fx1, &fy1, &fx2, &fy2);
    Gles_Fill(fx1, fy1, fx2, fy2, color, GLES_SOLID_CONST_SUB, 1.0f, 1.0f);
}

/* ---- output ---- */

/* The bottom-up RGBA of the render target is stored top row first already; alpha forced to 255. NULL for the window. */
static void *Gles_Capture(void)
{
    int w = g_targetWidth, h = g_targetHeight;
    unsigned char *buf;
    int i, size = w * h * 4;

    if (w <= 0 || h <= 0) {
        return NULL;
    }
    buf = malloc(size);
    if (buf == NULL) {
        return NULL;
    }
    if (!s_gpu->ReadTarget(w, h, buf)) {
        free(buf);
        return NULL;
    }
    for (i = 3; i < size; i += 4) {
        buf[i] = 0xFF;
    }
    return buf;
}

static void Gles_Swap(void)
{
    if (s_gpu->Swap != NULL) {
        s_gpu->Swap();          /* Vulkan: submit and present */
    } else {
        SDL_GL_SwapBuffers();
    }
}

/*
 * g_gfxPresent: clears the real window, draws the screen buffer (a texture target) over the game-size view (letterboxed
 * by the GL layer), lets g_gfxPrePresent draw over it, then flips.
 */
/* Sample narrow strips away from HUD text. Only the margins pay for the
 * blur, with no readback or extra render target on either GPU backend. */
static void Gles_Edge(unsigned tex, float x, float y, float w, float h, int vertical, int far_edge)
{
    if (w <= 0 || h <= 0) return;
    GlesSprite q = {
        .tex = tex, .linear = 1, .v = {x,y, x+w,y, x,y+h, x+w,y+h},
        .mul = {.35f,.42f,.55f}, .colorbal = .65f, .srcmul = 1.f/9,
        .blend = GLES_BLEND_CONST, .blend_dst = 1
    };
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            for (int k = 0; k < 4; ++k) {
                int along = vertical ? k/2 : k%2;
                int across = vertical ? k%2 : k/2;
                float u = (far_edge ? .98f : .08f) - .06f * across;
                float v = .16f + .68f * along;
                q.tc[k*3] = (vertical ? u : v) + i * .013f;
                q.tc[k*3+1] = (vertical ? v : u) + j * .016f;
                q.tc[k*3+2] = 1;
            }
            s_gpu->DrawSprite(&q);
        }
    }
}

static void MUGEN_CDECL Gles_Present(SpriteSet *set, int sprite, float x, float y, float w, float h)
{
    SpriteSet *target = g_renderTarget;
    int target_sprite = g_renderTargetSprite;

    Mugen_WatchdogBeat();
    Mugen_PerfFrame();
    Mugen_PerfEnter(MUGEN_PERF_UPDATE);
    if (set != NULL) {
        Sprite *spr = Gles_SpriteAt(set, sprite);

        if (spr == NULL || spr->format != SPRITE_FORMAT_TEXTURE) {
            Mugen_PerfLeave();
            return;
        }
        if (0.0f == w && 0.0f == h) {
            w = (float)spr->w;
            h = (float)spr->h;
        }
        Gfx_SetRenderTarget(NULL, 0);
        s_gpu->SetTarget(0, g_videoWidth, g_videoHeight);
        s_gpu->ClearWindow();
        unsigned tex = ((GlTex *)spr->pixels)->id;
        if (g_optExt.shaders && (g_onlineQuickVs || g_androidAdaptScreen == FORMAT_SMART || g_androidAdaptScreen == FORMAT_19_5_9 || g_androidAdaptScreen == FORMAT_16_9)) {
            Gles_Edge(tex, 0, 0, x, h, 1, 0);
            Gles_Edge(tex, x+w, 0, g_videoWidth-x-w, h, 1, 1);
            Gles_Edge(tex, 0, 0, w, y, 0, 0);
            Gles_Edge(tex, 0, y+h, w, g_videoHeight-y-h, 0, 1);
        }
        s_gpu->Blit(tex, x, y, w, h);
    }
    /* Keep the window pass open across the blit and the overlay. Rebinding
     * the texture between them makes Vulkan start a new, cleared window pass. */
    if (g_gfxPrePresent != NULL) {
        g_gfxPrePresent(NULL, 0);
    }
    if (set != NULL || g_gfxPrePresent != NULL) {
        Gfx_SetRenderTarget(target, target_sprite);
    }
    Mugen_PerfLeave();
    Gfx_PresentEnd();
}

const Renderer g_rendererGles = {
    .name = "gles",
    .caps = RENDERER_CAP_TEXTURES | RENDERER_CAP_GL_CONTEXT | RENDERER_CAP_NATIVE_COLORS | RENDERER_CAP_QUAD_PARALLAX |
            RENDERER_CAP_TRUECOLOR_SPRITES,
    .init = Gles_Init,
    .deinit = Gles_Deinit,
    .resize = Gles_Resize,
    .max_texture_size = Gles_MaxTextureSize,
    .tex_create = Gles_TexCreate,
    .tex_free = Gles_TexFree,
    .tex_delete = Gles_TexDelete,
    .tex_upload_2d = Gles_TexUpload2D,
    .tex_upload_palette = Gles_TexUploadPalette,
    .tex_bytes = Gles_TexBytes,
    .target_create = Gles_TargetCreate,
    .target_bind = Gles_TargetBind,
    .bind_screen = Gles_BindScreen,
    .clip_changed = Gles_ClipChanged,
    .draw_sprite = Gles_DrawSprite,
    .clear = Gles_Clear,
    .put_pixel = Gles_PutPixel,
    .add_pixel = Gles_AddPixel,
    .invert_pixel = Gles_InvertPixel,
    .draw_line = Gles_DrawLine,
    .draw_line_add = Gles_DrawLineAdd,
    .draw_rect = Gles_DrawRect,
    .draw_rect_add = Gles_DrawRectAdd,
    .draw_rect_blend = Gles_DrawRectBlend,
    .draw_rect_sub = Gles_DrawRectSub,
    .fill_rect = Gles_FillRect,
    .fill_rect_add = Gles_FillRectAdd,
    .blend_rect = Gles_BlendRect,
    .fill_rect_sub = Gles_FillRectSub,
    .capture = Gles_Capture,
    .present = Gles_Present,
    .swap = Gles_Swap,
};

/* RenderMode = Vulkan (P8 V8.3, D-056): the same renderer on the Vulkan GPU layer. There is no GL context. */
const Renderer g_rendererVulkan = {
    .name = "vulkan",
    .caps = RENDERER_CAP_TEXTURES | RENDERER_CAP_NATIVE_COLORS | RENDERER_CAP_QUAD_PARALLAX |
            RENDERER_CAP_TRUECOLOR_SPRITES | RENDERER_CAP_VULKAN_WINDOW,
    .init = Vulkan_Init,
    .deinit = Gles_Deinit,
    .resize = Gles_Resize,
    .max_texture_size = Gles_MaxTextureSize,
    .tex_create = Gles_TexCreate,
    .tex_free = Gles_TexFree,
    .tex_delete = Gles_TexDelete,
    .tex_upload_2d = Gles_TexUpload2D,
    .tex_upload_palette = Gles_TexUploadPalette,
    .tex_bytes = Gles_TexBytes,
    .target_create = Gles_TargetCreate,
    .target_bind = Gles_TargetBind,
    .bind_screen = Gles_BindScreen,
    .clip_changed = Gles_ClipChanged,
    .draw_sprite = Gles_DrawSprite,
    .clear = Gles_Clear,
    .put_pixel = Gles_PutPixel,
    .add_pixel = Gles_AddPixel,
    .invert_pixel = Gles_InvertPixel,
    .draw_line = Gles_DrawLine,
    .draw_line_add = Gles_DrawLineAdd,
    .draw_rect = Gles_DrawRect,
    .draw_rect_add = Gles_DrawRectAdd,
    .draw_rect_blend = Gles_DrawRectBlend,
    .draw_rect_sub = Gles_DrawRectSub,
    .fill_rect = Gles_FillRect,
    .fill_rect_add = Gles_FillRectAdd,
    .blend_rect = Gles_BlendRect,
    .fill_rect_sub = Gles_FillRectSub,
    .capture = Gles_Capture,
    .present = Gles_Present,
    .swap = Gles_Swap,
};
#else
typedef int mugen_renderer_gles2d_empty_unit;
#endif
