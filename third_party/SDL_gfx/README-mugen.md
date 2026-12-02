# SDL_gfx, rotozoomer only (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/ferzkopp/SDL_gfx (the author's SDL 1.2 repository), commit c99827422f775141a6bbc8668bdd730de2964be2 ("Release 2.0.28"). License: zlib (LICENSE).
Kept: SDL_rotozoom.c, SDL_rotozoom.h (the engine calls only zoomSurface, from font.c). No patches.
Regenerate: tools/vendor-p4c.sh.
