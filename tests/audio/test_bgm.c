/*
 * Host test of the BGM path (P4d): the real engine files bgm*.c, sound.c, wav.c on SDL_mixer 1.2 + libresample +
 * libmpg123 (+ the Vorbis plugin when built) with the SDL "dummy" audio driver, under ASan/UBSan.
 * Usage: test_bgm <file.mp3|ogg> [second file]   (see tests/audio/run.sh)
 * It plays a file with loop on and off, changes volume, pauses/resumes, queues a focus-lost/gained sequence like
 * System_OnFocusLost/Gained, switches to a second file and stops; the BGM thread and the mixer callback run for real.
 */
#include "mugen.h"
#include <unistd.h>


static BgmPluginEntry *entry(const char *name, const char *file)
{
    BgmPluginEntry *e = calloc(1, sizeof(*e));
    e->name = strdup(name);
    e->file = file ? strdup(file) : NULL;
    e->settings = BgmSettings_New();
    BgmSettings_Set(e->settings, "volume", "100");   /* without it g_mpg123Volume stays 0.0 and the MP3 is silent (as in the original) */
    return e;
}

static void info_for(BgmInfo *i, const char *path, int loop, int ls, int le, double vol)
{
    memset(i, 0, sizeof(*i));
    strncpy(i->path, path, sizeof(i->path) - 1);
    i->volume = vol;
    i->loop = loop;
    i->loop_start = ls;
    i->loop_end = le;
}

static void wait_ms(int ms) { usleep(ms * 1000); }

/* Peak of the final mix (SDL_mixer post-mix callback, runs on the audio thread). */
static volatile int g_peak, g_calls;
static void post_mix(void *udata, Uint8 *stream, int len)
{
    const short *p = (const short *)stream;
    int i, m = 0;

    (void)udata;
    g_calls++;
    for (i = 0; i < len / 2; i++) {
        int v = p[i] < 0 ? -p[i] : p[i];
        if (v > m) m = v;
    }
    if (m > g_peak) g_peak = m;
}

/* Waits ms and prints the peak seen meanwhile; `expect_sound` -1 = do not check. */
static int phase(const char *what, int ms, int expect_sound)
{
    int peak;

    g_peak = 0;
    wait_ms(ms);
    peak = g_peak;
    if (getenv("TEST_VERBOSE") && g_bgmRing)
        printf("    ring: filled=%ld space=%ld paused=%d stopped=%d read=%u write=%u playing=%d fillseq=%d playedseq=%d\n", g_bgmRing->filled, g_bgmRing->space, g_bgmRing->paused, g_bgmRing->stopped, g_bgmRing->read, g_bgmRing->write, g_bgmStream ? g_bgmStream->playing : -1, g_bgmFillSeq, g_bgmPlayedSeq);
    printf("  %-34s peak=%5d calls=%d %s\n", what, peak, g_calls, expect_sound < 0 ? "" : ((peak > 500) == (expect_sound != 0) ? "ok" : "UNEXPECTED"));
    return expect_sound < 0 || ((peak > 500) == (expect_sound != 0));
}

int main(int argc, char **argv)
{
    DynArray *plugins;
    BgmInfo info;
    int data[2];
    int frame = 0;
    int ok = 1;

    if (argc < 2) {
        fprintf(stderr, "usage: %s file [file2]\n", argv[0]);
        return 2;
    }
    setenv("SDL_AUDIODRIVER", "dummy", 1);
    Log_Init();
    g_matchLog = g_log;
    g_game = calloc(1, sizeof(GameVars));
    if (SDL_Init(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (!Sound_Init(11, 2, 16, 16, 44100, SND_RESAMPLE_LIBRESAMPLE, 1)) {
        fprintf(stderr, "Sound_Init failed\n");
        return 1;
    }
    plugins = calloc(1, sizeof(DynArray));
    plugins->elem_size = sizeof(void *);
    plugins->capacity = 8;
    plugins->data = calloc(8, sizeof(void *));
    {
        BgmPluginEntry *e = entry("mpg123", NULL);
        DynArray_Push(plugins, &e);
#ifdef TEST_VORBIS
        e = entry("vorbis", "plugins/vorbisplug.dll");
        DynArray_Push(plugins, &e);
#endif
    }
    if (!Bgm_Init(plugins, SND_RESAMPLE_LIBRESAMPLE, 1, 100.0)) {
        fprintf(stderr, "Bgm_Init failed\n");
        return 1;
    }
    Mix_SetPostMix(post_mix, NULL);
    /* 1. play with loop, loopstart/loopend in samples of the file, volume 80 */
    info_for(&info, argv[1], 1, 4410, 44100, 80.0);
    Bgm_Play(&info);
    ok &= phase("playing, loop, volume 80", 1500, 1);
    /* 2. stream volume, hold / unhold (Bgm_Pause / Bgm_Unpause) */
    Bgm_SetStreamVolume(50.0);
    ok &= phase("stream volume 50", 300, 1);
    Bgm_Pause();
    wait_ms(200);
    ok &= phase("Bgm_Pause (held)", 300, 0);
    Bgm_Unpause();
    wait_ms(200);
    ok &= phase("Bgm_Unpause", 300, 1);
    /* 3. System_OnFocusLost / Gained with BGMBackgroundMode = Pause */
    g_bgmBackgroundMode = BGM_BG_PAUSE;
    pthread_mutex_lock((pthread_mutex_t *)&g_bgmMutex);
    data[0] = BGM_STREAM_PAUSED;
    data[1] = 0;
    Bgm_QueueCommand(frame++, data, BGM_CMD_PAUSE, 0);
    g_bgmBackgroundChanged = 1;
    pthread_mutex_unlock((pthread_mutex_t *)&g_bgmMutex);
    wait_ms(200);
    ok &= phase("focus lost (Pause mode)", 300, 0);
    pthread_mutex_lock((pthread_mutex_t *)&g_bgmMutex);
    Bgm_QueueCommand(frame++, data, BGM_CMD_RESUME, 0);
    g_bgmBackgroundChanged = 1;
    pthread_mutex_unlock((pthread_mutex_t *)&g_bgmMutex);
    wait_ms(200);
    ok &= phase("focus gained", 400, 1);
    /* ... and Mute mode */
    pthread_mutex_lock((pthread_mutex_t *)&g_bgmMutex);
    data[0] = 1;
    Bgm_QueueCommand(frame++, data, BGM_CMD_MUTE, 0);
    pthread_mutex_unlock((pthread_mutex_t *)&g_bgmMutex);
    wait_ms(200);
    ok &= phase("focus lost (Mute mode)", 300, 0);
    Bgm_QueueMute(0, frame++);
    wait_ms(200);
    ok &= phase("focus gained (unmute)", 300, 1);
    /* 4. play the same file again (compare = nothing to do), then without loop until it ends by itself */
    Bgm_Play(&info);
    ok &= phase("same BGM again (nothing to do)", 200, 1);
    info_for(&info, argc > 2 ? argv[2] : argv[1], 0, -1, -1, 100.0);
    Bgm_Play(&info);
    ok &= phase("second file, no loop", 1500, 1);
    ok &= phase("... after it ended by itself", 4500, -1);
    ok &= phase("... silent at the end", 500, 0);
    /* 5. load + stop + play + stop quickly (screen changes) */
    Bgm_Load(&info);
    Bgm_Stop();
    info_for(&info, argv[1], 1, -1, -1, 100.0);
    Bgm_Play(&info);
    wait_ms(300);
    Bgm_Stop();
    ok &= phase("stopped", 300, 0);
    Bgm_Deinit();
    Sound_Deinit();
    SDL_Quit();
    Log_Close();
    printf("test_bgm: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
