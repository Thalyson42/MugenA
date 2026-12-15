/*
 * Android performance measurement (P3b -> P5 plan, item 4 of the pending list): how long the present path takes before it
 * is replaced by a direct RGB565 -> GLES texture upload. Linked with -Wl,--wrap=SDL_UpdateRect and --wrap=SDL_Flip, it times
 * both calls (the sdl12-compat converts the 16-bit screen to 32 bits and uploads it inside them), and every 120 presented
 * frames logs: frames per second, the average frame period, the average CPU time of the engine thread per frame (busy
 * vs. sleeping in the frame limiter), and the average time in SDL_UpdateRect and SDL_Flip. Log tag "perf".
 * P5 (D-025): besides that, a "perf2:" line with the engine thread's wall time split per frame in exclusive categories
 * (see platform/perf_hooks.h): logic, other drawing, sprites, rects, tiled background, surface blits, the spritediag
 * recorder, SDL_UpdateRect/Flip, the frame limiter wait and the rest of the present, plus call counts.
 * REMOVER-NO-RELEASE (docs/android-port/05-diagnosticos-a-remover.md) item 8.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <android/log.h>
#include "mugen.h"
#include "platform/perf_hooks.h"

void __real_SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Uint32 w, Uint32 h);
int __real_SDL_Flip(SDL_Surface *screen);

/* P5 (D-032): probes inside libSDL.so (sdl12-compat), see SDL12_compat.c. */
extern unsigned long long Mugen_CompatProbe[5];
extern unsigned int Mugen_CompatCount[4];
extern int Mugen_CompatNeonState;
extern unsigned long long Mugen_CompatBench[2];

static long long g_updNs, g_flipNs;

static long long now_ns(clockid_t id)
{
    struct timespec ts;
    clock_gettime(id, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* ---- exclusive per-category wall time of the engine thread (P5, D-025). Other threads are ignored. ---- */
#define STACK_MAX 32
static __thread int tl_engine;
static long long g_catNs[MUGEN_PERF_COUNT];
static int g_stack[STACK_MAX];
static int g_sp, g_cur = MUGEN_PERF_LOGIC;
static long long g_last;
static int g_ticks, g_resets, g_spriteCalls, g_rectCalls, g_updCalls;

static void perf_acct(void)
{
    long long t = now_ns(CLOCK_MONOTONIC);
    if (g_last != 0) {
        g_catNs[g_cur] += t - g_last;
    }
    g_last = t;
}

void Mugen_PerfPhase(int cat)
{
    tl_engine = 1;
    perf_acct();
    g_sp = 0;
    g_cur = cat;
}

void Mugen_PerfTick(void)
{
    g_ticks++;
    Mugen_PerfPhase(MUGEN_PERF_LOGIC);
}

void Mugen_PerfEnter(int cat)
{
    if (!tl_engine) {
        return;
    }
    perf_acct();
    if (g_sp < STACK_MAX) {
        g_stack[g_sp] = g_cur;
    }
    g_sp++;
    g_cur = cat;
    if (cat == MUGEN_PERF_SPRITE) {
        g_spriteCalls++;
    } else if (cat == MUGEN_PERF_RECT) {
        g_rectCalls++;
    }
}

void Mugen_PerfSwitch(int cat)
{
    if (!tl_engine) {
        return;
    }
    perf_acct();
    g_cur = cat;
    if (cat == MUGEN_PERF_SPRITE) {
        g_spriteCalls++;
    } else if (cat == MUGEN_PERF_RECT) {
        g_rectCalls++;
    }
}

void Mugen_PerfLeave(void)
{
    if (!tl_engine) {
        return;
    }
    perf_acct();
    if (g_sp > 0) {
        g_sp--;
        if (g_sp < STACK_MAX) {
            g_cur = g_stack[g_sp];
        }
    }
}

unsigned long long Mugen_ScaleStat[2][4];   /* D-045: written by Soft_Scale / Blend_Scale (softrender.c, softblend.c) */

/* P5 (D-038): Sprite_DrawSoft8 per class: time, calls and destination pixels (sprite w*h times the combined scales). */
enum { SPR_OPAQUE, SPR_MASKED, SPR_ADD, SPR_SUB, SPR_ROT, SPR_MASKED1, SPR_ADD1, SPR_CLASSES };   /* ...1: scale exactly 1 (unscaled blit paths) */
static long long g_sprNs[SPR_CLASSES];
static int g_sprCalls[SPR_CLASSES];
static double g_sprPix[SPR_CLASSES];

long long Mugen_PerfNowNs(void)
{
    return now_ns(CLOCK_MONOTONIC);
}

void Mugen_PerfSpriteDone(const DrawParams *dp, SpriteSet *set, int sprite, long long ns)
{
    int cls;
    const Sprite *spr;
    double sx, sy;

    if (!tl_engine) {
        return;
    }
    if (dp->angle != 0.0f) {
        cls = SPR_ROT;
    } else if (dp->blend == BLEND_ADD) {
        cls = SPR_ADD;
    } else if (dp->blend == BLEND_SUB) {
        cls = SPR_SUB;
    } else {
        cls = dp->masked != 0 ? SPR_MASKED : SPR_OPAQUE;
    }
    spr = (const Sprite *)(set->sprites->data + set->sprites->elem_size * sprite);
    sx = (double)dp->scale_x * dp->scale2_x;
    sy = (double)dp->scale_y * dp->scale2_y;
    if (sx > 0.999 && sx < 1.001 && sy > 0.999 && sy < 1.001) {   /* D-042: the unscaled blit paths */
        if (cls == SPR_ADD) {
            cls = SPR_ADD1;
        } else if (cls == SPR_MASKED) {
            cls = SPR_MASKED1;
        }
    }
    g_sprNs[cls] += ns;
    g_sprCalls[cls]++;
    g_sprPix[cls] += (double)spr->w * spr->h * (sx < 0 ? -sx : sx) * (sy < 0 ? -sy : sy);
}

int __real_Timer_WaitFrame(void);
int __wrap_Timer_WaitFrame(void)
{
    int r;
    Mugen_PerfEnter(MUGEN_PERF_WAIT);
    r = __real_Timer_WaitFrame();
    Mugen_PerfLeave();
    return r;
}

void __real_Timer_ResetFrame(void);
void __wrap_Timer_ResetFrame(void)
{
    if (tl_engine) {
        g_resets++;   /* the engine decided it was more than 4 frames late (or regained focus) and restarted the schedule */
    }
    __real_Timer_ResetFrame();
}

void __wrap_SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Uint32 w, Uint32 h)
{
    long long t = now_ns(CLOCK_MONOTONIC);
    Mugen_PerfEnter(MUGEN_PERF_UPDATE);
    __real_SDL_UpdateRect(screen, x, y, w, h);
    Mugen_PerfLeave();
    g_updNs += now_ns(CLOCK_MONOTONIC) - t;
    g_updCalls++;
}

int __wrap_SDL_Flip(SDL_Surface *screen)
{
    long long t = now_ns(CLOCK_MONOTONIC);
    int r;
    Mugen_PerfEnter(MUGEN_PERF_UPDATE);
    r = __real_SDL_Flip(screen);
    Mugen_PerfLeave();
    g_flipNs += now_ns(CLOCK_MONOTONIC) - t;
    return r;
}


/*
 * P5 (D-027): the perf lines also go straight to logcat (tag "mugenperf", WARN) and are appended, flushed, to
 * <data dir>/perf.txt. In two device runs the engine's own Log_Printf lines stopped reaching logcat a few seconds
 * after boot (and mugen.log is not flushed when the process dies), so the measurement must not depend on that path.
 */
static void perf_emit(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    FILE *f;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    Log_Printf("%s", buf);
    __android_log_write(ANDROID_LOG_WARN, "mugenperf", buf);
    f = fopen("perf.txt", "a");
    if (f != NULL) {
        fputs(buf, f);
        fclose(f);
    }
}

/*
 * P5 (D-047, REMOVER-NO-RELEASE): which CPU core the engine thread runs on and at what clock. Sampled every 4th presented frame
 * (getcpu syscall + sysfs scaling_cur_freq), summed per window; printed as the perf6: line together with each core's maximum clock,
 * to see whether the engine thread sits on a little core (it would explain the slow NEON/blend loops) and whether the clock is low.
 */
#define PERF_MAXCPU 16
static int g_cpuHits[PERF_MAXCPU];
static long long g_cpuFreqSum[PERF_MAXCPU];
static int g_cpuFreqN[PERF_MAXCPU];

static long perf_read_long(const char *path)
{
    char buf[48];
    FILE *f = fopen(path, "r");
    long v = -1;

    if (f != NULL) {
        if (fgets(buf, sizeof buf, f) != NULL) {
            v = atol(buf);
        }
        fclose(f);
    }
    return v;
}

static void perf_sample_cpu(void)
{
    unsigned int cpu = 0;
    char path[96];
    long khz;

    if (syscall(SYS_getcpu, &cpu, NULL, NULL) != 0 || cpu >= PERF_MAXCPU) {
        return;
    }
    g_cpuHits[cpu]++;
    snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%u/cpufreq/scaling_cur_freq", cpu);
    khz = perf_read_long(path);
    if (khz > 0) {
        g_cpuFreqSum[cpu] += khz;
        g_cpuFreqN[cpu]++;
    }
}

static void perf_emit_cpu(int first)
{
    char line[512];
    int len = 0, c;

    len += snprintf(line + len, sizeof line - len, "perf6: engine thread core (samples; avg clock MHz):");
    for (c = 0; c < PERF_MAXCPU; c++) {
        if (g_cpuHits[c] > 0) {
            len += snprintf(line + len, sizeof line - len, " cpu%d n=%d %ldMHz;", c, g_cpuHits[c],
                            g_cpuFreqN[c] > 0 ? (long)(g_cpuFreqSum[c] / g_cpuFreqN[c] / 1000) : -1L);
        }
    }
    if (first) {   /* once: every core's maximum clock, to tell big from little */
        len += snprintf(line + len, sizeof line - len, " | max MHz:");
        for (c = 0; c < 10; c++) {
            char path[96];
            long khz;

            snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", c);
            khz = perf_read_long(path);
            if (khz > 0) {
                len += snprintf(line + len, sizeof line - len, " cpu%d=%ld", c, khz / 1000);
            }
        }
    }
    snprintf(line + len, sizeof line - len, "\n");
    perf_emit("%s", line);
    memset(g_cpuHits, 0, sizeof g_cpuHits);
    memset(g_cpuFreqSum, 0, sizeof g_cpuFreqSum);
    memset(g_cpuFreqN, 0, sizeof g_cpuFreqN);
}

/* Once per presented frame (Gfx_AndroidDebugFrame). */
void Mugen_PerfFrame(void)
{
    static int n = 0;
    static long long wall0 = 0, cpu0 = 0;

    static int started = 0;

    if (!started) {
        started = 1;
        perf_emit("perf: meter started (first presented frame)\n");
    }
    if ((n & 3) == 0) {
        perf_sample_cpu();
    }
    if (n == 0) {
        wall0 = now_ns(CLOCK_MONOTONIC);
        cpu0 = now_ns(CLOCK_THREAD_CPUTIME_ID);
        g_updNs = g_flipNs = 0;
        memset(g_catNs, 0, sizeof g_catNs);
        g_ticks = g_resets = g_spriteCalls = g_rectCalls = g_updCalls = 0;
        memset(Mugen_CompatProbe, 0, sizeof Mugen_CompatProbe);
        memset(Mugen_CompatCount, 0, sizeof Mugen_CompatCount);
        memset(g_sprNs, 0, sizeof g_sprNs);
        memset(Mugen_ScaleStat, 0, sizeof Mugen_ScaleStat);
        memset(g_sprCalls, 0, sizeof g_sprCalls);
        memset(g_sprPix, 0, sizeof g_sprPix);
    }
    if (++n >= 120) {
        long long wall = now_ns(CLOCK_MONOTONIC) - wall0;
        long long cpu = now_ns(CLOCK_THREAD_CPUTIME_ID) - cpu0;
        double tk = g_ticks > 0 ? (double)g_ticks : 1.0;
        perf_emit("perf: %d frames in %lld ms = %.1f fps | per frame: period %.2f ms, engine-thread cpu %.2f ms, "
                   "SDL_UpdateRect %.2f ms, SDL_Flip %.2f ms\n",
                   n, wall / 1000000, n * 1e9 / (double)wall, wall / 1e6 / n, cpu / 1e6 / n, g_updNs / 1e6 / n,
                   g_flipNs / 1e6 / n);
        perf_emit("perf2: ticks %d presented %d skipped %d timer-resets %d | per tick ms: logic %.2f draw-other %.2f "
                   "sprites %.2f rects %.2f bgtile %.2f blit %.2f diag %.2f update %.2f wait %.2f present-other %.2f | "
                   "per tick: sprites %.1f rects %.1f updaterects %.2f\n",
                   g_ticks, n, g_ticks - n, g_resets, g_catNs[MUGEN_PERF_LOGIC] / 1e6 / tk,
                   g_catNs[MUGEN_PERF_DRAW] / 1e6 / tk, g_catNs[MUGEN_PERF_SPRITE] / 1e6 / tk,
                   g_catNs[MUGEN_PERF_RECT] / 1e6 / tk, g_catNs[MUGEN_PERF_BGTILE] / 1e6 / tk,
                   g_catNs[MUGEN_PERF_BLIT] / 1e6 / tk, g_catNs[MUGEN_PERF_DIAG] / 1e6 / tk,
                   g_catNs[MUGEN_PERF_UPDATE] / 1e6 / tk, g_catNs[MUGEN_PERF_WAIT] / 1e6 / tk,
                   g_catNs[MUGEN_PERF_PRESENT] / 1e6 / tk, g_spriteCalls / tk, g_rectCalls / tk, g_updCalls / tk);
        {
            /* per presented frame, ms: LockTexture, convert, UnlockTexture (upload), clear+copy, RenderPresent (swap) */
            const double pf = n > 0 ? (double)n : 1.0;
            perf_emit("perf3: per presented frame ms: lock %.2f convert %.2f unlock %.2f copy %.2f swap %.2f | per frame: "
                      "fast-rects %.2f generic-rects %.2f presents %.2f\n",
                      Mugen_CompatProbe[0] / 1e6 / pf, Mugen_CompatProbe[1] / 1e6 / pf, Mugen_CompatProbe[2] / 1e6 / pf,
                      Mugen_CompatProbe[3] / 1e6 / pf, Mugen_CompatProbe[4] / 1e6 / pf, Mugen_CompatCount[0] / pf,
                      Mugen_CompatCount[1] / pf, Mugen_CompatCount[2] / pf);
            memset(Mugen_CompatProbe, 0, sizeof Mugen_CompatProbe);
            memset(Mugen_CompatCount, 0, sizeof Mugen_CompatCount);
            perf_emit("perf3b: neon-state %d (-1 unused, 0 failed self-check, 1 in use) | one-off 1280x720 frame: scalar %.2f ms, neon %.2f ms\n",
                      Mugen_CompatNeonState, Mugen_CompatBench[0] / 1e6, Mugen_CompatBench[1] / 1e6);
            {
                static const char *const nm[SPR_CLASSES] = { "opaque", "masked", "add", "sub", "rot", "masked1", "add1" };
                char line[640];
                int c, len = snprintf(line, sizeof line, "perf4: per tick sprites (ms / calls / Mpix dest | ns per dest pixel):");
                for (c = 0; c < SPR_CLASSES && len < (int)sizeof line - 100; c++) {
                    len += snprintf(line + len, sizeof line - len, " %s %.2f/%.1f/%.3f|%.1f;", nm[c], g_sprNs[c] / 1e6 / tk,
                                    g_sprCalls[c] / tk, g_sprPix[c] / 1e6 / tk, g_sprPix[c] > 0 ? g_sprNs[c] / g_sprPix[c] : 0.0);
                }
                snprintf(line + len, sizeof line - len, "\n");
                perf_emit("%s", line);
                memset(g_sprNs, 0, sizeof g_sprNs);
                memset(g_sprCalls, 0, sizeof g_sprCalls);
                memset(g_sprPix, 0, sizeof g_sprPix);
            }
            {
                static const char *const sn[2] = { "soft-scale(masked/opaque)", "blend-scale(add/alpha)" };
                int k;
                for (k = 0; k < 2; k++) {
                    const double dp = (double)Mugen_ScaleStat[k][0], rows = (double)Mugen_ScaleStat[k][1];
                    const double built = (double)Mugen_ScaleStat[k][2];
                    const double vis = (double)Mugen_ScaleStat[k][3];
                    if (rows > 0) {
                        perf_emit("perf5: %s per tick: dest %.3f Mpix, rows %.0f, rows built %.0f (row reuse %.1fx), "
                                  "avg dest row %.0f px, visible (non-transparent) %.1f%% of dest pixels\n",
                                  sn[k], dp / 1e6 / tk, rows / tk, built / tk, built > 0 ? rows / built : 0.0, dp / rows,
                                  dp > 0 ? 100.0 * vis / dp : 0.0);
                    }
                }
                memset(Mugen_ScaleStat, 0, sizeof Mugen_ScaleStat);
            }
        }
        {
            static int firstCpuLine = 1;

            perf_emit_cpu(firstCpuLine);
            firstCpuLine = 0;
        }
        n = 0;
    }
}
