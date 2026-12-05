/*
 * P5 (D-025) performance hooks and the watchdog beat. Only included under MUGEN_PLATFORM_ANDROID; implemented in
 * android/app/src/main/cpp/mugen_perf.c and mugen_watchdog.c, which only exist in the diagnostic build (P12, D-064:
 * -DMUGEN_ANDROID_DIAG=ON). Without it every hook below is an empty macro, so the release build carries none of them.
 * Categories partition the engine thread's wall time per frame (exclusive: a nested category pauses the outer one).
 */
#ifndef MUGEN_PERF_HOOKS_H
#define MUGEN_PERF_HOOKS_H

enum {
    MUGEN_PERF_LOGIC = 0,   /* input, screen update, Game_Tick, tick (everything before the drawing starts) */
    MUGEN_PERF_DRAW,        /* drawing code that is not in one of the categories below (HUD logic, queues, lists, fonts) */
    MUGEN_PERF_SPRITE,      /* Sprite_DrawSoft / Sprite_DrawSoft8 (8-bit paletted sprite blits, all blends) */
    MUGEN_PERF_RECT,        /* Gfx_Soft* clears, filled/blended rects, lines, pixels */
    MUGEN_PERF_BGTILE,      /* BgElem_DrawParallaxSoft* (tiled / parallax background layers) */
    MUGEN_PERF_BLIT,        /* SDL_UpperBlit / SDL_FillRect (surfaces: fonts, fades) */
    MUGEN_PERF_DIAG,        /* the spritediag recorder itself (so its own cost is visible) */
    MUGEN_PERF_UPDATE,      /* SDL_UpdateRect / SDL_Flip (16 -> 32 bpp conversion + upload in sdl12-compat) */
    MUGEN_PERF_WAIT,        /* Timer_WaitFrame (frame limiter: sleeping is not work) */
    MUGEN_PERF_PRESENT,     /* the rest of Screen_EndFrame (Screen_Present, PalFX reset, skip decision) */
    MUGEN_PERF_COUNT
};

#if defined(MUGEN_ANDROID_DIAG)
void Mugen_PerfPhase(int cat);    /* engine thread, top level only: sets the base category */
void Mugen_PerfTick(void);        /* once per iteration of the screen loop (counts logic ticks, base = LOGIC) */
void Mugen_PerfEnter(int cat);    /* push: nested exclusive category */
void Mugen_PerfSwitch(int cat);   /* change the category on top of the stack (no push) */
void Mugen_PerfLeave(void);       /* pop */
void Mugen_PerfFrame(void);       /* once per presented frame */
void Mugen_WatchdogBeat(void);    /* once per presented frame (and once before the engine starts): arms the stall watchdog */
extern unsigned long long Mugen_ScaleStat[2][4];   /* D-045: written by Soft_Scale / Blend_Scale */
#else
#define Mugen_PerfPhase(cat)  ((void)0)
#define Mugen_PerfTick()      ((void)0)
#define Mugen_PerfEnter(cat)  ((void)0)
#define Mugen_PerfSwitch(cat) ((void)0)
#define Mugen_PerfLeave()     ((void)0)
#define Mugen_PerfFrame()     ((void)0)
#define Mugen_WatchdogBeat()  ((void)0)
static unsigned long long Mugen_ScaleStat[2][4] __attribute__((unused));   /* written, never read: the compiler drops the stores */
#endif

#endif
