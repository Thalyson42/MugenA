# SDL_ttf (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/libsdl-org/SDL_ttf, branch SDL-1.2, commit 3af6dd26174bb719c241447d1ea55e40597bb9a6 (SDL_ttf 2.0.11). License: zlib (COPYING).
Kept: SDL_ttf.c, SDL_ttf.h. Built as a static library against the SDL 1.2 headers of sdl12-compat.
Patch (MUGEN-UNLEASHED PATCH, tools/p4c/sdl_ttf-fopen.patch): on Android TTF_OpenFont opens the file with fopen instead of
SDL_RWFromFile (SDL2's Android SDL_RWFromFile treats a relative path as an APK asset or internal-storage file, and the engine's
font paths are relative to the game folder, which is the working directory).
Regenerate: tools/vendor-p4c.sh.
