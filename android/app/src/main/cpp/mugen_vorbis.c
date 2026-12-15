/*
 * P4d (D-035): Ogg Vorbis for the BGM on Android.
 *
 * The original plays .ogg through a plugin DLL (plugins/vorbisplug.dll, getBGMSubsystem), which cannot be loaded on Android.
 * This file is a built-in BGM plugin with the same function table (bgm.h: BgmSubsystem) as the built-in "mpg123": the
 * stream loader asks it for decoded S16 blocks (BGM_MODE_DECODED), resamples them to the mixer format and the SDL_mixer
 * hook plays them. The decoder is libvorbisfile (libvorbis 1.3.7 + libogg 1.3.6, static, third_party/libvorbis and
 * third_party/libogg, tools/vendor-p4d.sh), reading the file through the engine's own Stream callbacks (BgmPluginIo).
 *
 * Settings of the [Music] "plugin = vorbis" entry: "volume" (percent, default 100). Loop points (loopstart/loopend of
 * the .def) are in source samples, as with the mpg123 plugin without ntom. Limits: 1 or 2 channels (the mixer's);
 * a chained stream whose rate or channel count changes ends the music.
 *
 * Compiled only into the Android build (not in the Windows project); bgm.c reaches it through Mugen_VorbisSubsystem(),
 * a weak symbol: without third_party/libvorbis the entry is "Unrecognized plugin", exactly as before this file.
 */
#include <stdlib.h>
#include <string.h>

#include "platform/platform.h"
#include "mugen.h"

#include <ogg/ogg.h>
#include <vorbis/vorbisfile.h>

#define VORBIS_ERR_NOMEM     1
#define VORBIS_ERR_DECODE    2
#define VORBIS_ERR_FORMAT    3
#define VORBIS_ERR_NOTLOADED 4
#define VORBIS_ERR_IO        5

typedef struct VorbisInst {
    OggVorbis_File vf;
    int vf_open;
    BgmPluginIo io;
    int loop;
    int loop_start_raw;         /* as given */
    int loop_end_raw;
    ogg_int64_t loop_start;     /* source frames */
    ogg_int64_t loop_end;
    ogg_int64_t pos;            /* source frames decoded since the start or the last loop jump */
    AudioFormat format;
    int frame_bytes;
    int bitstream;              /* logical stream the last block came from */
    double volume;              /* percent set by the engine */
    int playing;
    int last_error;             /* libvorbis error code */
} VorbisInst;

static AudioFormat g_vorbisMixFormat;
static double g_vorbisSetting = 1.0;   /* "volume" setting / 100 */
static int g_vorbisInitialized;

static const char *const g_vorbisErrors[6] = { "OK", "Out of memory", "Vorbis decode error",
                                               "unsupported format (only 1 or 2 channels)",
                                               "file not loaded or plugin not initiated", "I/O error" };

/* ---- ov_callbacks over BgmPluginIo (Stream_Read/Seek/Tell of the engine) ------------------------------------------ */
static size_t vb_read(void *ptr, size_t size, size_t nmemb, void *src)
{
    VorbisInst *v = src;

    return v->io.read(ptr, size, nmemb, v->io.handle);
}

static int vb_seek(void *src, ogg_int64_t off, int whence)
{
    VorbisInst *v = src;

    return v->io.seek(v->io.handle, (long)off, whence) == 0 ? 0 : -1;
}

static long vb_tell(void *src)
{
    VorbisInst *v = src;

    return v->io.tell(v->io.handle);
}

static const ov_callbacks g_vbCallbacks = { vb_read, vb_seek, NULL, vb_tell };

/* ---- the plugin ---------------------------------------------------------------------------------------------------- */
static unsigned int MUGEN_CDECL Vorbis_Version(void)
{
    return 0x01000000;
}

static const char *MUGEN_CDECL Vorbis_Extensions(void)
{
    return "ogg,oga";
}

static int MUGEN_CDECL Vorbis_Init(const BgmPluginConfig *config, const BgmHostCallbacks *host, BgmSettingFn get_setting)
{
    const char *s;
    double v;

    (void)host;
    g_vorbisMixFormat = config->format;
    g_vorbisSetting = 1.0;
    s = get_setting != NULL ? get_setting(config->settings, "volume") : NULL;
    if (s != NULL && sscanf(s, "%lf", &v) == 1) {
        g_vorbisSetting = v <= 0.0 ? 0.0 : v / 100.0;
    }
    g_vorbisInitialized = 1;
    return 0;
}

static void MUGEN_CDECL Vorbis_Deinit(void)
{
    g_vorbisInitialized = 0;
}

static void *MUGEN_CDECL Vorbis_Create(void)
{
    VorbisInst *v;

    if (!g_vorbisInitialized) {
        return NULL;
    }
    v = calloc(1, sizeof(VorbisInst));
    if (v == NULL) {
        g_outOfMemory = 1;
    }
    return v;
}

static int MUGEN_CDECL Vorbis_Close(void *instance)
{
    VorbisInst *v = instance;

    if (v != NULL && v->vf_open) {
        ov_clear(&v->vf);
        v->vf_open = 0;
    }
    if (v != NULL) {
        v->io.handle = NULL;
        v->playing = 0;
        v->pos = 0;
    }
    return 0;
}

static void MUGEN_CDECL Vorbis_Destroy(void *instance)
{
    if (instance != NULL) {
        Vorbis_Close(instance);
        free(instance);
    }
}

/* Loop points in source frames; an end that is not after the start means the end of the file. */
static void vorbis_set_loop(VorbisInst *v, int start, int end)
{
    v->loop_start_raw = start;
    if (start <= -1) {
        start = 0;
    }
    if (end != -1 && end <= start) {
        end = -1;
    }
    v->loop_end_raw = end;
    v->loop_start = start;
    v->loop_end = end < 0 ? 0x7FFFFFFF : end;
}

static int MUGEN_CDECL Vorbis_Open(void *instance, const BgmPluginIo *io, BgmInfo *info, BgmOpenResult *out)
{
    VorbisInst *v = instance;
    vorbis_info *vi;
    int r;

    if (v == NULL) {
        return VORBIS_ERR_NOTLOADED;
    }
    if (v->vf_open) {
        Vorbis_Close(v);
    }
    v->io = *io;
    r = ov_open_callbacks(v, &v->vf, NULL, 0, g_vbCallbacks);   /* clears vf itself when it fails */
    if (r < 0) {
        v->last_error = r;
        v->io.handle = NULL;
        return VORBIS_ERR_DECODE;
    }
    v->vf_open = 1;
    vi = ov_info(&v->vf, -1);
    if (vi == NULL || vi->channels < 1 || vi->channels > 2 || vi->rate < 1) {
        Vorbis_Close(v);
        return VORBIS_ERR_FORMAT;
    }
    v->format.rate = (double)vi->rate;
    v->format.format = AUDIO_FMT_S16;
    v->format.channels = vi->channels;
    v->frame_bytes = 2 * vi->channels;
    v->bitstream = 0;
    out->mode = BGM_MODE_DECODED;
    out->format = v->format;
    v->loop = info->loop;
    vorbis_set_loop(v, info->loop_start, info->loop_end);
    v->pos = 0;
    return 0;
}

static int MUGEN_CDECL Vorbis_Start(void *instance)
{
    VorbisInst *v = instance;

    if (v != NULL && v->vf_open) {
        v->playing = 1;
        return 0;
    }
    return VORBIS_ERR_NOTLOADED;
}

static int MUGEN_CDECL Vorbis_Stop(void *instance)
{
    VorbisInst *v = instance;

    if (v == NULL) {
        return VORBIS_ERR_NOTLOADED;
    }
    if (v->playing) {
        v->playing = 0;
        v->pos = 0;
    }
    return 0;
}

static int MUGEN_CDECL Vorbis_SetVolume(void *instance, double volume)
{
    VorbisInst *v = instance;

    if (v == NULL) {
        return VORBIS_ERR_NOTLOADED;
    }
    v->volume = volume > 100.0 ? 100.0 : (volume < 0.0 ? 0.0 : volume);
    return 0;
}

static const char *MUGEN_CDECL Vorbis_StrError(void *instance, int err)
{
    (void)instance;
    if (err < 0 || err > 5) {
        return NULL;
    }
    return g_vorbisErrors[err];
}

static int MUGEN_CDECL Vorbis_GetFormat(void *instance, AudioFormat *format)
{
    const VorbisInst *v = instance;

    *format = v->format;
    return 0;
}

static void vorbis_silence(void *dst, unsigned int size)
{
    memset(dst, 0, size);   /* S16 */
}

/* Decodes up to `bytes` bytes of S16 into dst. Returns 0 (more may follow), 1 at the end of the file, 2 on an error.
 * *got is what was written. */
static int vorbis_decode(VorbisInst *v, unsigned char *dst, unsigned int bytes, unsigned int *got)
{
    unsigned int total = 0;
    int holes = 0;

    *got = 0;
    while (total < bytes) {
        int bs = v->bitstream;
        long r = ov_read(&v->vf, (char *)dst + total, (int)(bytes - total), 0, 2, 1, &bs);

        if (r > 0) {
            if (bs != v->bitstream) {
                vorbis_info *vi = ov_info(&v->vf, bs);

                v->bitstream = bs;
                if (vi == NULL || vi->rate != (long)v->format.rate || vi->channels != v->format.channels) {
                    MatchLog_Printf(3, "vorbis: the stream changes rate or channels: ending the music\n");
                    *got = total;
                    return 1;
                }
            }
            total += (unsigned int)r;
            holes = 0;
        } else if (r == 0) {
            *got = total;
            return 1;
        } else if (r == OV_HOLE && holes++ < 16) {
            continue;
        } else {
            v->last_error = (int)r;
            *got = total;
            return 2;
        }
    }
    *got = total;
    return 0;
}

static void vorbis_apply_gain(VorbisInst *v, unsigned char *buf, unsigned int bytes)
{
    double gain = v->volume / 100.0 * g_vorbisSetting;
    short *p = (short *)buf;
    unsigned int i, n = bytes / 2;

    if (gain == 1.0) {
        return;
    }
    for (i = 0; i < n; i++) {
        double s = p[i] * gain;

        p[i] = (short)(s > 32767.0 ? 32767 : (s < -32768.0 ? -32768 : s));
    }
}

static int MUGEN_CDECL Vorbis_Read(void *instance, void *buf, unsigned int size, unsigned int *got, int *event)
{
    VorbisInst *v = instance;
    unsigned int total = 0;
    int err = 0;
    int stalled = 0;

    if (v == NULL) {
        return VORBIS_ERR_NOTLOADED;
    }
    if (!v->vf_open) {
        err = VORBIS_ERR_NOTLOADED;
    } else if (!v->playing) {
        if (event != NULL) {
            *event = BGM_READ_EVENT_END;
        }
    } else {
        if (event != NULL) {
            *event = BGM_READ_EVENT_BLOCK;
        }
        if (!v->loop) {
            unsigned int n = 0;
            int r = vorbis_decode(v, buf, size, &n);

            total = n;
            if (r == 1) {
                if (event != NULL) {
                    *event = BGM_READ_EVENT_END;
                }
                v->playing = 0;
            } else if (r == 2) {
                err = VORBIS_ERR_DECODE;
            }
        } else {
            long frames_left = (long)(size / (unsigned int)v->frame_bytes);

            while (frames_left > 0) {
                unsigned int n = 0;
                long count = frames_left;
                long frames;
                int r;

                if ((ogg_int64_t)count > v->loop_end - v->pos) {
                    count = (long)(v->loop_end - v->pos);
                }
                r = count > 0 ? vorbis_decode(v, (unsigned char *)buf + total, (unsigned int)count * v->frame_bytes, &n) : 0;
                total += n;
                frames = (long)(n / (unsigned int)v->frame_bytes);
                v->pos += frames;
                frames_left -= frames;
                if (r == 2) {
                    err = VORBIS_ERR_DECODE;
                    break;
                }
                if (r == 1 && v->pos < v->loop_end) {
                    /* the file is shorter than the loop end: it ends here */
                    v->loop_end = v->pos;
                    if (v->loop_start >= v->pos) {
                        v->loop_start = 0;
                    }
                }
                if (v->pos >= v->loop_end) {
                    stalled = (frames == 0) ? stalled + 1 : 0;
                    if (stalled > 1 || !ov_seekable(&v->vf) || ov_pcm_seek(&v->vf, v->loop_start) != 0) {
                        err = VORBIS_ERR_DECODE;
                        MatchLog_Printf(3, "vorbis: cannot go back to the loop start: filling silence...\n");
                        break;
                    }
                    v->pos = v->loop_start;
                }
            }
        }
        if (err != 0 && total < size) {
            vorbis_silence((unsigned char *)buf + total, size - total);
            total = size;
        }
        vorbis_apply_gain(v, buf, total);
    }
    if (got != NULL) {
        *got = total;
    }
    return err;
}

static const BgmSubsystem g_vorbisSubsystem = {
    Vorbis_Version, Vorbis_Extensions, Vorbis_Init, Vorbis_Deinit, Vorbis_Create, Vorbis_Destroy,
    NULL /* is_playing */, Vorbis_Start, Vorbis_Stop, NULL /* rewind */, NULL /* seek */, Vorbis_Open, Vorbis_Close,
    NULL /* get_volume */, Vorbis_SetVolume, NULL, NULL, NULL, NULL, NULL /* set_end_callback */, Vorbis_StrError,
    Vorbis_Read, Vorbis_GetFormat, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

const BgmSubsystem *Mugen_VorbisSubsystem(void)
{
    return &g_vorbisSubsystem;
}
