/*
 * P5 (D-025) temporary performance hooks. Only included under MUGEN_PLATFORM_ANDROID; implemented in
 * android/app/src/main/cpp/mugen_perf.c. REMOVER-NO-RELEASE (docs/android-port/05-diagnosticos-a-remover.md) item 8.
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

void Mugen_PerfPhase(int cat);    /* engine thread, top level only: sets the base category */
void Mugen_PerfTick(void);        /* once per iteration of the screen loop (counts logic ticks, base = LOGIC) */
void Mugen_PerfEnter(int cat);    /* push: nested exclusive category */
void Mugen_PerfSwitch(int cat);   /* change the category on top of the stack (no push) */
void Mugen_PerfLeave(void);       /* pop */

#endif
