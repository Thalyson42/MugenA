#include "mugen.h"
#include "title_ring.h"
#include "title_video.h"
#include "title_ring_art.h"

#define RING_TURN 6.28318530718f
#define RING_SEGMENTS 48

enum {
    ART_SCREEN = 0,
    ART_BACKGROUND = 0,
    ART_WORDMARK = 1,
    ART_ICONS = 1,
    ART_PORTRAITS = 2
};

typedef struct RingArtwork {
    int item;
    int slot;
    float scale;
    int below_axis;
    TitleVideo *video;
} RingArtwork;

struct TitleRing {
    SpriteSet *art;
    int background;
    int background_width, background_height;
    int wordmark;
    RingArtwork items[TITLE_ITEM_COUNT];
    int count;
    int selected;
    int has_portraits;
    float turn_offset;
};

typedef struct RingPoint {
    float x, y;
    float depth;
    float perspective;
} RingPoint;

TitleRing *TitleRing_Create(const TitleState *title)
{
    TitleRing *ring = calloc(1, sizeof(*ring));
    if (ring == NULL) {
        return NULL;
    }

    Stream *art = Stream_OpenMemory((void *)title_ring_art, (int)sizeof(title_ring_art));
    if (art != NULL) {
        ring->art = Sff_LoadStream(art);
        Stream_Close(art);
    }
    if (ring->art == NULL) {
        TitleRing_Free(ring);
        return NULL;
    }

    KeyedArray *sprites = ring->art->sprites;
    ring->background = KeyedArray_Find(sprites, ART_SCREEN, ART_BACKGROUND);
    ring->wordmark = KeyedArray_Find(sprites, ART_SCREEN, ART_WORDMARK);
    const Sprite *background = SpriteSet_FindSprite(ring->art, ART_SCREEN, ART_BACKGROUND);
    if (background == NULL || background->w <= 0 || background->h <= 0 || ring->wordmark < 0) {
        TitleRing_Free(ring);
        return NULL;
    }
    ring->background_width = background->w;
    ring->background_height = background->h;
    for (int item = 0; item < TITLE_ITEM_COUNT; item++) {
        if (title->items[item] == NULL) {
            continue;
        }
        RingArtwork *artwork = &ring->items[ring->count];
        const Sprite *portrait = SpriteSet_FindSprite(ring->art, ART_PORTRAITS, item);

        artwork->item = item;
        if (portrait != NULL && portrait->bpp == 8 && portrait->pal_index >= 0 &&
            portrait->w > 0 && portrait->h > 0) {
            artwork->slot = KeyedArray_Find(sprites, ART_PORTRAITS, item);
            artwork->scale = 92.0f / fmaxf(portrait->w, portrait->h);
            ring->has_portraits = 1;
        } else {
            const Sprite *icon = SpriteSet_FindSprite(ring->art, ART_ICONS, item);
            artwork->slot = KeyedArray_Find(sprites, ART_ICONS, item);
            artwork->scale = 0.83f;
            if (icon != NULL) {
                artwork->below_axis = icon->h - icon->y;
            }
        }
        if (artwork->slot < 0) {
            TitleRing_Free(ring);
            return NULL;
        }
        if (item == title->item) {
            ring->selected = ring->count;
        }
        artwork->video = TitleVideo_Create(item);
        if (artwork->video != NULL) {
            ring->has_portraits = 1;
        }
        ring->count++;
    }
    return ring;
}

void TitleRing_Free(TitleRing *ring)
{
    if (ring != NULL) {
        for (int row = 0; row < ring->count; row++) {
            TitleVideo_Free(ring->items[row].video);
        }
        SpriteSet_Free(ring->art);
        free(ring);
    }
}

void TitleRing_Move(TitleRing *ring, int direction)
{
    if (ring->count < 2) {
        return;
    }
    ring->selected = (ring->selected + direction + ring->count) % ring->count;
    /* Offset the newly selected slot so the sprites keep their positions on the input frame. */
    ring->turn_offset += direction;
}

void TitleRing_Tick(TitleRing *ring)
{
    ring->turn_offset *= 0.79f;
    if (fabsf(ring->turn_offset) < 0.002f) {
        ring->turn_offset = 0.0f;
    }
}

static RingPoint TitleRing_Project(float angle, float cx, float cy, float scale, float radius_y)
{
    RingPoint p;
    p.depth = cosf(angle);
    p.perspective = 1.0f / (1.0f - 0.25f * p.depth);
    p.x = cx + 202.0f * scale * sinf(angle) * p.perspective;
    p.y = cy + radius_y * scale * p.depth * p.perspective;
    return p;
}

static void TitleRing_DrawTrack(float cx, float cy, float scale, float radius_y)
{
    GfxLineFn line = (GfxLineFn)g_gfxDrawLine;
    unsigned int back = Video_MapRGB(71, 67, 98);
    unsigned int front = Video_MapRGB(169, 112, 130);
    RingPoint previous = TitleRing_Project(0.0f, cx, cy, scale, radius_y);

    for (int i = 1; i <= RING_SEGMENTS; i++) {
        RingPoint point = TitleRing_Project(i * (RING_TURN / RING_SEGMENTS), cx, cy, scale, radius_y);
        line(previous.x, previous.y, point.x, point.y, previous.depth + point.depth > 0.0f ? front : back);
        previous = point;
    }
}

static void TitleRing_DrawArtwork(TitleRing *ring, float cx, float cy, float scale, float radius_y)
{
    RingPoint points[TITLE_ITEM_COUNT];
    int order[TITLE_ITEM_COUNT];

    for (int row = 0; row < ring->count; row++) {
        float angle = (row - ring->selected + ring->turn_offset) * (RING_TURN / ring->count);
        points[row] = TitleRing_Project(angle, cx, cy, scale, radius_y);
        /* Insertion sort is small here and keeps equal-depth icons in motif order. */
        int i = row;
        while (i > 0 && points[order[i - 1]].depth > points[row].depth) {
            order[i] = order[i - 1];
            i--;
        }
        order[i] = row;
    }
    for (int i = 0; i < ring->count; i++) {
        int row = order[i];
        RingPoint p = points[row];
        const RingArtwork *artwork = &ring->items[row];
        if (TitleVideo_Draw(artwork->video, p.x, p.y, 92.0f * scale * p.perspective)) {
            continue;
        }
        float size = scale * p.perspective * artwork->scale;
        float y = p.y;
        if (ring->has_portraits) {
            y -= artwork->below_axis * size;
        }
        Sprite_DrawAt(ring->art, artwork->slot, p.x, y, size, size);
    }
}

static void TitleRing_DrawCaption(const TitleRing *ring, const char *name, float cx, float y, float scale)
{
    const unsigned int accent = Video_MapRGB(238, 169, 157);
    GfxLineFn line = (GfxLineFn)g_gfxDrawLine;
    Font *font = g_game->font_medium;
    float text_scale = 2.0f * scale;
    int x1 = (int)(cx - 153.0f * scale);
    int x2 = (int)(cx + 153.0f * scale);
    int y1 = (int)(y - 23.0f * scale);
    int y2 = (int)(y + 9.0f * scale);
    int width = Font_TextWidth(name, font);
    int old_wrap = g_fontWrapMode;

    g_gfxFillRect(x1, y1, x2, y2, Video_MapRGB(21, 25, 43));
    line((float)x1, (float)y1, (float)x2, (float)y1, accent);
    line((float)x1, (float)y2, (float)x2, (float)y2, Video_MapRGB(82, 73, 106));
    g_fontWrapMode = FONT_WRAP_NONE;
    if (ring->count > 1 && !g_game->demo_mode) {
        Font_DrawTextScaled("<", font, cx - 137.0f * scale, y, text_scale, text_scale, FONT_ALIGN_CENTER,
                            0, 0xF0, 0xAC, 0xA0);
        Font_DrawTextScaled(">", font, cx + 137.0f * scale, y, text_scale, text_scale, FONT_ALIGN_CENTER,
                            0, 0xF0, 0xAC, 0xA0);
    }
    if (width > 0) {
        text_scale = fminf(text_scale, 246.0f * scale / width);
    }
    Font_DrawTextScaled(name, font, cx, y, text_scale, text_scale, FONT_ALIGN_CENTER, 0, 0xFF, 0xE8, 0xC8);
    g_fontWrapMode = old_wrap;
}

void TitleRing_Draw(TitleRing *ring, const TitleState *title)
{
    float width = (float)g_targetWidth;
    float height = (float)g_targetHeight;
    float scale = fminf(width / 640.0f, height / 360.0f);
    if (scale <= 0.0f) {
        return;
    }

    float cover_scale = fmaxf(width / ring->background_width, height / ring->background_height);
    float cx = width * 0.5f;
    float cy = height * 0.54f;
    float radius_y = 43.0f;
    float caption_y = cy + 117.0f * scale;
    if (ring->has_portraits) {
        /* Leave room between the logo and caption for the full front figure. */
        cy = height * 0.5f + 63.0f * scale;
        radius_y = 29.0f;
        caption_y = height * 0.5f + 133.0f * scale;
    }
    const char *name = g_game->demo_mode ? "Loading demo" : title->items[ring->items[ring->selected].item];

    int show_videos = !g_game->demo_mode && !g_game->defocus_paused && !title->chosen && !title->box_moving;
    /* Request the front clip first so it can start while the others initialize. */
    TitleVideo_SetPlayback(ring->items[ring->selected].video, show_videos, 1);
    for (int row = 0; row < ring->count; row++) {
        if (row != ring->selected) {
            TitleVideo_SetPlayback(ring->items[row].video, show_videos, 0);
        }
    }

    Gfx_SetClipRect(0, 0, g_targetWidth, g_targetHeight);
    Sprite_DrawAt(ring->art, ring->background, (width - cover_scale * ring->background_width) * 0.5f,
                  (height - cover_scale * ring->background_height) * 0.5f, cover_scale, cover_scale);
    Sprite_DrawAt(ring->art, ring->wordmark, cx, height * 0.178f, scale, scale);
    TitleRing_DrawTrack(cx, cy, scale, radius_y);
    TitleRing_DrawArtwork(ring, cx, cy, scale, radius_y);
    TitleRing_DrawCaption(ring, name, cx, caption_y, scale);
}
