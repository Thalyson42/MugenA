#include "mugen.h"
#include "pngio.h"
#include "title_mirror.h"

#include <stb_image.h>

/* Coordinates in the bundled Espelho's 1280x720 artwork. The visible part
 * of the glass ends where the menu wheel begins on the right. */
enum {
    GLASS_LEFT = 312, GLASS_TOP = 60,
    GLASS_WIDTH = 361, GLASS_HEIGHT = 600,
    MAX_IMAGE_EDGE = 4096, MAX_IMAGE_BYTES = 16 * 1024 * 1024
};

static SpriteSet *mirror_art;
static int mirror_item = -1;

static const char *const mirror_names[TITLE_ITEM_COUNT] = {
    [TITLE_ITEM_ARCADE] = "arcade",
    [TITLE_ITEM_VERSUS] = "versus",
    [TITLE_ITEM_TEAM_ARCADE] = "team-arcade",
    [TITLE_ITEM_TEAM_VERSUS] = "team-versus",
    [TITLE_ITEM_TEAM_COOP] = "team-coop",
    [TITLE_ITEM_SURVIVAL] = "survival",
    [TITLE_ITEM_SURVIVAL_COOP] = "survival-coop",
    [TITLE_ITEM_TRAINING] = "training",
    [TITLE_ITEM_WATCH] = "watch",
#ifdef MUGEN_PLATFORM_ANDROID
    [TITLE_ITEM_ONLINE] = "online",
#endif
    [TITLE_ITEM_OPTIONS] = "options",
    [TITLE_ITEM_EXIT] = "exit",
};

static unsigned int ReadBigEndian32(const unsigned char *bytes)
{
    return (unsigned int)bytes[0] << 24 | (unsigned int)bytes[1] << 16 |
           (unsigned int)bytes[2] << 8 | bytes[3];
}

static int TitleMirror_ValidSize(unsigned int width, unsigned int height)
{
    return width > 0 && width <= MAX_IMAGE_EDGE && height > 0 && height <= MAX_IMAGE_EDGE;
}

static unsigned char *TitleMirror_Decode(const unsigned char *data, int length, int jpeg, int *width, int *height)
{
    if (jpeg) {
        if (!stbi_info_from_memory(data, length, width, height, NULL) ||
            !TitleMirror_ValidSize(*width, *height)) {
            return NULL;
        }
        return stbi_load_from_memory(data, length, width, height, NULL, STBI_rgb_alpha);
    }

    static const unsigned char png_signature[] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    if (length < 24 || memcmp(data, png_signature, sizeof(png_signature)) != 0 ||
        memcmp(data + 12, "IHDR", 4) != 0 ||
        !TitleMirror_ValidSize(ReadBigEndian32(data + 16), ReadBigEndian32(data + 20))) {
        return NULL;
    }
    return Png_DecodeRGBA(data, (size_t)length, width, height);
}

static unsigned char *TitleMirror_Read(const char *path, int jpeg, int *width, int *height)
{
    /* The platform file opener resolves the game path without regard to ASCII case. */
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;

    unsigned char *pixels = NULL;
    long length;
    if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 &&
        length <= MAX_IMAGE_BYTES && fseek(file, 0, SEEK_SET) == 0) {
        unsigned char *data = malloc((size_t)length);
        if (data && fread(data, 1, (size_t)length, file) == (size_t)length)
            pixels = TitleMirror_Decode(data, (int)length, jpeg, width, height);
        free(data);
    }
    fclose(file);
    if (!pixels) Log_Printf("Could not load mirror preview %s\n", path);
    return pixels;
}

static int PaletteIndex(int r, int g, int b)
{
    return 1 + (r * 7 + g) * 6 + b;
}

static float TitleMirror_Opacity(float x, float y, float wheel_edge)
{
    float vertical = y - 360.0f;
    float edge = fminf(298.0f - sqrtf((x - 612.0f) * (x - 612.0f) + vertical * vertical),
                       wheel_edge - x);
    /* Follow the notch on the left edge of the selection arrow. */
    float cursor_y = fabsf(vertical);
    float cursor_left = 661.5f - fminf(cursor_y, 17.0f) * .27f;
    edge = fminf(edge, fmaxf(cursor_left - x, cursor_y - 19.0f));
    return fminf(1.0f, fmaxf(0.0f, edge / 5.0f)) * .88f;
}

static SpriteSet *TitleMirror_Create(const unsigned char *rgba, int width, int height)
{
    int textured = Renderer_Has(RENDERER_CAP_TEXTURES);
    int stride = textured ? 4 : 1;
    size_t size = (size_t)GLASS_WIDTH * GLASS_HEIGHT * stride;
    unsigned char *pixels = calloc(1, size);
    if (!pixels) return NULL;

    /* Fill the glass without stretching. Center the crop on its visible area. */
    float scale = fmaxf((float)GLASS_WIDTH / width, (float)GLASS_HEIGHT / height);
    for (int y = 0; y < GLASS_HEIGHT; ++y) {
        float dy = (GLASS_TOP + y + .5f - 360.0f) / 319.2f;
        float wheel_edge = 560.5f + 112.0f * sqrtf(1.0f - dy * dy) - 2.0f;
        int sy = (int)((y + .5f - GLASS_HEIGHT * .5f) / scale + height * .5f);
        if (sy >= height) sy = height - 1;
        for (int x = 0; x < GLASS_WIDTH; ++x) {
            float opacity = TitleMirror_Opacity(GLASS_LEFT + x + .5f, GLASS_TOP + y + .5f, wheel_edge);
            if (opacity <= 0) continue;
            int sx = (int)((x + .5f - GLASS_WIDTH * .5f) / scale + width * .5f);
            if (sx >= width) sx = width - 1;
            const unsigned char *color = rgba + ((size_t)sy * width + sx) * 4;
            unsigned char *dest = pixels + ((size_t)y * GLASS_WIDTH + x) * stride;
            if (textured) {
                memcpy(dest, color, 3);
                dest[3] = (unsigned char)(color[3] * opacity + .5f);
            } else if (color[3] * opacity >= 96) {
                dest[0] = (unsigned char)PaletteIndex((color[0] * 5 + 127) / 255,
                                                      (color[1] * 6 + 127) / 255,
                                                      (color[2] * 5 + 127) / 255);
            }
        }
    }

    SpriteSet *set = SpriteSet_Create(0, 0);
    if (!set) {
        free(pixels);
        return NULL;
    }
    if (!textured) {
        unsigned char colors[256][4] = {0};
        for (int r = 0; r < 6; ++r) {
            for (int g = 0; g < 7; ++g) {
                for (int b = 0; b < 6; ++b) {
                    unsigned char *color = colors[PaletteIndex(r, g, b)];
                    color[0] = r * 255 / 5;
                    color[1] = g * 255 / 6;
                    color[2] = b * 255 / 5;
                    color[3] = 255;
                }
            }
        }
        Palette palette;
        if (!Pal_Init(&palette, 256, colors, PAL_COPY) || !SpriteSet_AddPalette(set, &palette, 0, 0)) {
            Pal_Free(&palette);
            SpriteSet_Free(set);
            free(pixels);
            return NULL;
        }
    }
    Sprite sprite;
    int ok = Sprite_Init(SPRITE_INIT_COPY | SPRITE_INIT_NO_OPACITY, &sprite, SPRITE_FORMAT_RAW, pixels,
                         size, GLASS_WIDTH, GLASS_HEIGHT, stride * 8, 0, 0);
    free(pixels);
    if (!ok || (!textured && !SpriteSet_LinkPalette(set, &sprite, 0, 0)) ||
        !SpriteSet_AddSprite(set, &sprite, 0, 0)) {
        Sprite_Free(&sprite);
        SpriteSet_Free(set);
        return NULL;
    }
    return set;
}

void TitleMirror_Clear(void)
{
    SpriteSet_Free(mirror_art);
    mirror_art = NULL;
    mirror_item = -1;
}

void TitleMirror_Draw(int item, float offset)
{
    if (item < 0 || item >= TITLE_ITEM_COUNT || !mirror_names[item]) return;
    if (mirror_item != item) {
        TitleMirror_Clear();
        mirror_item = item;
        static const struct {
            const char *extension;
            int jpeg;
        } formats[] = {{"png", 0}, {"jpg", 1}, {"jpeg", 1}};
        for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
            char path[64];
            _snprintf(path, sizeof(path), "data/title-ring/%s.%s", mirror_names[item], formats[i].extension);
            int width, height;
            unsigned char *rgba = TitleMirror_Read(path, formats[i].jpeg, &width, &height);
            if (!rgba) continue;

            mirror_art = TitleMirror_Create(rgba, width, height);
            if (formats[i].jpeg)
                stbi_image_free(rgba);
            else
                free(rgba);
            break;
        }
    }
    if (mirror_art) {
        float scale = (float)g_game->motif_scale;
        float x = (GLASS_LEFT + offset) * scale;
        float y = GLASS_TOP * scale;
        if (Renderer_Has(RENDERER_CAP_TEXTURES))
            Sprite_DrawAt(mirror_art, 0, x, y, scale, scale);
        else
            Sprite_DrawAlpha(mirror_art, 0, x, y, scale, scale, 225, 31);
    }
}
