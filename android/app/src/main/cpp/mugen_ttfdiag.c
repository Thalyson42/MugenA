/*
 * REMOVER-NO-RELEASE (docs/android-port/05-diagnosticos-a-remover.md, item 9).
 * P4c diagnostic: logs every TTF_OpenFont call (path, size, result, and SDL_ttf's own error text on failure) to logcat,
 * so that a TrueType font that does not load can be explained from the device log. Linked with -Wl,--wrap=TTF_OpenFont;
 * the behaviour of the call is unchanged. Only built when the real SDL_ttf is (MUGEN_TEXT_REAL).
 */
#include "platform/platform.h"

#include <stdio.h>
#include <SDL.h>
#include <SDL_ttf.h>

TTF_Font *__real_TTF_OpenFont(const char *file, int ptsize);

TTF_Font *__wrap_TTF_OpenFont(const char *file, int ptsize)
{
    TTF_Font *font = __real_TTF_OpenFont(file, ptsize);
    char line[512];

    if (font != NULL) {
        snprintf(line, sizeof line, "ttfdiag: TTF_OpenFont(\"%s\", %d) ok", file != NULL ? file : "(null)", ptsize);
        Mugen_LogWrite(0, line);
    } else {
        snprintf(line, sizeof line, "ttfdiag: TTF_OpenFont(\"%s\", %d) FAILED: %s", file != NULL ? file : "(null)", ptsize,
                 TTF_GetError());
        Mugen_LogWrite(1, line);
    }
    return font;
}
