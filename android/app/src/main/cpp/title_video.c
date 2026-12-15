#define MUGEN_REAL_PTHREAD /* The frame mailbox owns a real pthread_mutex_t. */
#include "mugen.h"
#include "title_video.h"

#include <jni.h>
#include <sys/stat.h>

#define VIDEO_MAX_EDGE 384

typedef struct VideoFrame {
    int width, height;
    unsigned char rgb[];
} VideoFrame;

typedef struct VideoPlane {
    const unsigned char *pixels;
    int row_stride, pixel_stride;
} VideoPlane;

typedef struct VideoMailbox {
    jlong generation;
    VideoFrame *latest;
    int failed;
} VideoMailbox;

struct TitleVideo {
    char path[64];
    int first_tick;
    int item;
    int active;
    SpriteSet *art;
};

static JavaVM *s_vm;
static jclass s_decoder_class;
static jmethodID s_select;
/* Each decoder publishes one pending frame. Only the engine thread touches sprites. */
static pthread_mutex_t s_mailbox = PTHREAD_MUTEX_INITIALIZER;
static VideoMailbox s_frames[TITLE_ITEM_COUNT];

void TitleVideo_Bind(JNIEnv *env, JavaVM *vm)
{
    jclass decoder = (*env)->FindClass(env, "io/github/thalyson42/mugen/MenuVideo");
    if (decoder != NULL) {
        jmethodID select = (*env)->GetStaticMethodID(env, decoder, "select", "(IJLjava/lang/String;)V");
        if (select != NULL) {
            s_decoder_class = (*env)->NewGlobalRef(env, decoder);
            s_select = select;
            s_vm = vm;
        }
        (*env)->DeleteLocalRef(env, decoder);
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
}

TitleVideo *TitleVideo_Create(int item)
{
    static const char *const paths[TITLE_ITEM_COUNT] = {
        [TITLE_ITEM_ARCADE] = "data/title-ring/arcade",
        [TITLE_ITEM_VERSUS] = "data/title-ring/versus",
        [TITLE_ITEM_TEAM_ARCADE] = "data/title-ring/team-arcade",
        [TITLE_ITEM_TEAM_VERSUS] = "data/title-ring/team-versus",
        [TITLE_ITEM_TEAM_COOP] = "data/title-ring/team-coop",
        [TITLE_ITEM_SURVIVAL] = "data/title-ring/survival",
        [TITLE_ITEM_SURVIVAL_COOP] = "data/title-ring/survival-coop",
        [TITLE_ITEM_TRAINING] = "data/title-ring/training",
        [TITLE_ITEM_WATCH] = "data/title-ring/watch",
        [TITLE_ITEM_ONLINE] = "data/title-ring/online",
        [TITLE_ITEM_OPTIONS] = "data/title-ring/options",
        [TITLE_ITEM_EXIT] = "data/title-ring/exit",
    };
    static const char *const extensions[] = { "mp4", "png", "webp", "jpg", "jpeg" };
    if (item < 0 || item >= TITLE_ITEM_COUNT || s_decoder_class == NULL) {
        return NULL;
    }
    TitleVideo *video = calloc(1, sizeof(*video));
    if (video == NULL) {
        return NULL;
    }
    video->item = item;
    for (size_t i = 0; i < sizeof(extensions) / sizeof(extensions[0]); i++) {
        struct stat info;
        snprintf(video->path, sizeof(video->path), "%s.%s", paths[item], extensions[i]);
        if (stat(video->path, &info) == 0 && S_ISREG(info.st_mode)) {
            return video;
        }
    }
    free(video);
    return NULL;
}

static void TitleVideo_Notify(const TitleVideo *video, jlong generation)
{
    JNIEnv *env = NULL;
    if (s_decoder_class == NULL) {
        return;
    }
    int status = (*s_vm)->GetEnv(s_vm, (void **)&env, JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if ((*s_vm)->AttachCurrentThread(s_vm, (void *)&env, NULL) != JNI_OK) {
            return;
        }
    } else if (status != JNI_OK) {
        return;
    }

    jstring clip = video->active ? (*env)->NewStringUTF(env, video->path) : NULL;
    if (!video->active || clip != NULL) {
        (*env)->CallStaticVoidMethod(env, s_decoder_class, s_select, (jint)video->item, generation, clip);
    }
    if (clip != NULL) {
        (*env)->DeleteLocalRef(env, clip);
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (status == JNI_EDETACHED) {
        (*s_vm)->DetachCurrentThread(s_vm);
    }
}

void TitleVideo_SetPlayback(TitleVideo *video, int active)
{
    if (video == NULL || video->active == active) {
        return;
    }
    VideoMailbox *mailbox = &s_frames[video->item];
    pthread_mutex_lock(&s_mailbox);
    mailbox->generation++;
    free(mailbox->latest);
    mailbox->latest = NULL;
    mailbox->failed = 0;
    jlong generation = mailbox->generation;
    pthread_mutex_unlock(&s_mailbox);
    video->active = active;
    if (!active) {
        SpriteSet_Free(video->art);
        video->art = NULL;
    }
    TitleVideo_Notify(video, generation);
}

void TitleVideo_Free(TitleVideo *video)
{
    TitleVideo_SetPlayback(video, 0);
    free(video);
}

static int ReadPlane(JNIEnv *env, jobject buffer, jint layout, int last_x, int last_y, VideoPlane *plane)
{
    /* Kotlin packs the stride (upper 24 bits) and pixel stride (lower 8 bits). */
    plane->row_stride = (unsigned int)layout >> 8;
    plane->pixel_stride = layout & 255;
    plane->pixels = (*env)->GetDirectBufferAddress(env, buffer);
    jlong capacity = (*env)->GetDirectBufferCapacity(env, buffer);
    return plane->pixels != NULL && plane->row_stride > 0 && plane->pixel_stride > 0 &&
           (jlong)last_y * plane->row_stride + (jlong)last_x * plane->pixel_stride < capacity;
}

static int SamplePlane(const VideoPlane *plane, int x, int y)
{
    return plane->pixels[(size_t)y * plane->row_stride + (size_t)x * plane->pixel_stride];
}

static unsigned char ClipColor(int value)
{
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return (unsigned char)value;
}

static jboolean PublishFrame(jint item, jlong generation, VideoFrame *frame)
{
    VideoMailbox *mailbox = &s_frames[item];
    pthread_mutex_lock(&s_mailbox);
    if (generation == mailbox->generation) {
        free(mailbox->latest);
        mailbox->latest = frame;
        frame = NULL;
        mailbox->failed = 0;
    }
    pthread_mutex_unlock(&s_mailbox);
    free(frame);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_io_github_thalyson42_mugen_MenuVideo_publishStill(
    JNIEnv *env, jclass cls, jint item, jlong generation, jint width, jint height, jintArray pixels)
{
    (void)cls;
    if (item < 0 || item >= TITLE_ITEM_COUNT || width < 1 || height < 1 || width > 1024 || height > 1024 ||
        !pixels || (*env)->GetArrayLength(env, pixels) != width * height) {
        return JNI_FALSE;
    }
    VideoFrame *frame = malloc(sizeof(*frame) + (size_t)width * height * 3);
    if (!frame) {
        return JNI_FALSE;
    }
    jint *argb = (*env)->GetIntArrayElements(env, pixels, NULL);
    if (!argb) {
        free(frame);
        return JNI_FALSE;
    }
    frame->width = width;
    frame->height = height;
    for (int i = 0; i < width * height; i++) {
        unsigned int color = (unsigned int)argb[i];
        unsigned int alpha = color >> 24;
        for (int c = 0; c < 3; c++) {
            frame->rgb[3 * i + c] = (((color >> (16 - 8 * c)) & 255) * alpha + 127) / 255;
        }
    }
    (*env)->ReleaseIntArrayElements(env, pixels, argb, JNI_ABORT);
    return PublishFrame(item, generation, frame);
}

JNIEXPORT jboolean JNICALL Java_io_github_thalyson42_mugen_MenuVideo_publish(
    JNIEnv *env, jclass cls, jint item, jlong generation, jobject y_buffer, jobject u_buffer, jobject v_buffer,
    jint y_layout, jint u_layout, jint v_layout, jint left, jint top, jint width, jint height,
    jint rotation, jboolean wide_color, jboolean full_range)
{
    (void)cls;
    VideoPlane y_plane, u_plane, v_plane;
    if (item < 0 || item >= TITLE_ITEM_COUNT || width <= 0 || height <= 0 || width > 16384 || height > 16384 ||
        left < 0 || top < 0 || left > 16384 || top > 16384 ||
        !ReadPlane(env, y_buffer, y_layout, left + width - 1, top + height - 1, &y_plane) ||
        !ReadPlane(env, u_buffer, u_layout, (left + width - 1) / 2, (top + height - 1) / 2, &u_plane) ||
        !ReadPlane(env, v_buffer, v_layout, (left + width - 1) / 2, (top + height - 1) / 2, &v_plane)) {
        return JNI_FALSE;
    }
    int longest = width > height ? width : height;
    int sample_w = longest <= VIDEO_MAX_EDGE ? width : (width * VIDEO_MAX_EDGE + longest / 2) / longest;
    int sample_h = longest <= VIDEO_MAX_EDGE ? height : (height * VIDEO_MAX_EDGE + longest / 2) / longest;
    if (sample_w < 1) {
        sample_w = 1;
    }
    if (sample_h < 1) {
        sample_h = 1;
    }
    int quarter_turn = rotation == 90 || rotation == 270;
    VideoFrame *frame = malloc(sizeof(*frame) + (size_t)sample_w * sample_h * 3);
    if (frame == NULL) {
        return JNI_FALSE;
    }
    frame->width = quarter_turn ? sample_h : sample_w;
    frame->height = quarter_turn ? sample_w : sample_h;
    /* BT.601 or BT.709 coefficients, with the range reported by the decoder. */
    int y_scale = full_range ? 256 : 298;
    int r_v = wide_color ? (full_range ? 403 : 459) : (full_range ? 359 : 409);
    int g_u = wide_color ? (full_range ? 48 : 55) : (full_range ? 88 : 100);
    int g_v = wide_color ? (full_range ? 120 : 136) : (full_range ? 183 : 208);
    int b_u = wide_color ? (full_range ? 475 : 541) : (full_range ? 454 : 516);
    for (int sy = 0; sy < sample_h; sy++) {
        int iy = top + (2 * sy + 1) * height / (2 * sample_h);
        for (int sx = 0; sx < sample_w; sx++) {
            int ix = left + (2 * sx + 1) * width / (2 * sample_w);
            int dx = sx, dy = sy;
            switch (rotation) {
            case 90:
                dx = sample_h - 1 - sy;
                dy = sx;
                break;
            case 180:
                dx = sample_w - 1 - sx;
                dy = sample_h - 1 - sy;
                break;
            case 270:
                dx = sy;
                dy = sample_w - 1 - sx;
                break;
            }
            int luma = (SamplePlane(&y_plane, ix, iy) - (full_range ? 0 : 16)) * y_scale;
            int u = SamplePlane(&u_plane, ix / 2, iy / 2) - 128;
            int v = SamplePlane(&v_plane, ix / 2, iy / 2) - 128;
            unsigned char *dst = frame->rgb + (dy * frame->width + dx) * 3;
            dst[0] = ClipColor((luma + r_v * v + 128) >> 8);
            dst[1] = ClipColor((luma - g_u * u - g_v * v + 128) >> 8);
            dst[2] = ClipColor((luma + b_u * u + 128) >> 8);
        }
    }
    return PublishFrame(item, generation, frame);
}

JNIEXPORT void JNICALL Java_io_github_thalyson42_mugen_MenuVideo_failed(JNIEnv *env, jclass cls, jint item, jlong generation)
{
    (void)env;
    (void)cls;
    if (item < 0 || item >= TITLE_ITEM_COUNT) {
        return;
    }
    VideoMailbox *mailbox = &s_frames[item];
    pthread_mutex_lock(&s_mailbox);
    if (generation == mailbox->generation) {
        free(mailbox->latest);
        mailbox->latest = NULL;
        mailbox->failed = 1;
    }
    pthread_mutex_unlock(&s_mailbox);
}

/* The software renderer uses the same RGB565 palette path as static menu art.
 * Slot zero stays reserved for transparency. */
static int VideoPaletteIndex(int r, int g, int b)
{
    return 1 + (r * 7 + g) * 6 + b;
}

static SpriteSet *TitleVideo_NewSprite(VideoFrame *frame)
{
    int gpu = Renderer_Has(RENDERER_CAP_TEXTURES);
    SpriteSet *set = SpriteSet_Create(0, 0);
    if (set == NULL) {
        return NULL;
    }
    if (!gpu) {
        unsigned char colors[256][4] = {0};
        for (int r = 0; r < 6; r++) {
            for (int g = 0; g < 7; g++) {
                for (int b = 0; b < 6; b++) {
                    unsigned char *color = colors[VideoPaletteIndex(r, g, b)];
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
            return NULL;
        }
    }

    Sprite sprite;
    int bpp = gpu ? 24 : 8;
    if ((gpu && frame->width > g_renderer->max_texture_size()) ||
        (gpu && frame->height > g_renderer->max_texture_size())) {
        SpriteSet_Free(set);
        return NULL;
    }
    if (!Sprite_Init(SPRITE_INIT_COPY, &sprite, SPRITE_FORMAT_RAW, frame->rgb,
                     (size_t)frame->width * frame->height * (bpp / 8), frame->width,
                     frame->height, bpp, frame->width / 2, frame->height) ||
        (!gpu && !SpriteSet_LinkPalette(set, &sprite, 0, 0)) ||
        !SpriteSet_AddSprite(set, &sprite, 0, 0)) {
        Sprite_Free(&sprite);
        SpriteSet_Free(set);
        return NULL;
    }
    return set;
}

static void TitleVideo_Update(TitleVideo *video, VideoFrame *frame)
{
    int gpu = Renderer_Has(RENDERER_CAP_TEXTURES);
    int count = frame->width * frame->height;
    if (!gpu) {
        for (int i = 0; i < count; i++) {
            const unsigned char *rgb = frame->rgb + i * 3;
            frame->rgb[i] = VideoPaletteIndex((rgb[0] * 5 + 127) / 255,
                                            (rgb[1] * 6 + 127) / 255, (rgb[2] * 5 + 127) / 255);
        }
    }
    Sprite *sprite = video->art == NULL ? NULL : SpriteSet_FindSprite(video->art, 0, 0);
    if (sprite == NULL || sprite->w != frame->width || sprite->h != frame->height) {
        SpriteSet_Free(video->art);
        video->art = TitleVideo_NewSprite(frame);
    } else if (gpu) {
        if (!g_renderer->tex_upload_2d(sprite->pixels, sprite->w, sprite->h, 24, frame->rgb)) {
            SpriteSet_Free(video->art);
            video->art = NULL;
        }
    } else {
        memcpy(sprite->pixels, frame->rgb, count);
    }
}

int TitleVideo_Draw(TitleVideo *video, float width, float height)
{
    return TitleVideo_DrawSlide(video, width, height, 0, 0, 0.0f);
}

int TitleVideo_DrawSlide(TitleVideo *video, float width, float height, int ticks, int duration, float distance)
{
    if (video == NULL || !video->active) {
        return 0;
    }
    VideoMailbox *mailbox = &s_frames[video->item];
    pthread_mutex_lock(&s_mailbox);
    VideoFrame *frame = mailbox->latest;
    int failed = mailbox->failed;
    mailbox->latest = NULL;
    mailbox->failed = 0;
    pthread_mutex_unlock(&s_mailbox);

    if (failed) {
        SpriteSet_Free(video->art);
        video->art = NULL;
    }
    if (frame != NULL) {
        if (!video->art) {
            video->first_tick = ticks;
        }
        TitleVideo_Update(video, frame);
        free(frame);
    }
    if (video->art == NULL) {
        return 0;
    }
    const Sprite *sprite = SpriteSet_FindSprite(video->art, 0, 0);
    float scale = fminf(width / sprite->w, height / sprite->h);
    int age = ticks - video->first_tick;
    float t = duration > age && duration > 0 ? 1.0f - (float)age / duration : 0.0f;
    Sprite_DrawAt(video->art, 0, width * 0.5f + distance * t * t, (height + sprite->h * scale) * 0.5f, scale, scale);
    return 1;
}
