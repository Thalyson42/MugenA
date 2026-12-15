# sdl12-compat vendored for the Android port (docs/android-port, P3b, D-015)

Upstream: https://github.com/libsdl-org/sdl12-compat, commit **e5fdbd3fe054f19ffe410275435e38ad17ac2bee** (2026-11-20), zlib
license (`LICENSE.txt`). It implements the SDL 1.2 API on top of SDL2, loading `libSDL2.so` with dlopen.

Kept: `src/` (without the macOS/Windows/OS2/MSVC files), `include/` (the SDL 1.2 headers the engine will include), `CMakeLists.txt`
(for reference: the Android build compiles `src/SDL12_compat.c` itself, see `cmake/MugenAndroid.cmake`), `README.md`,
`COMPATIBILITY.md`. Left out: `test/`, `build-scripts/`, packaging files.

## Altered source (marked in the file: "MUGEN-UNLEASHED PATCH")
1. `src/SDL12_compat.c`, `SDL20_LIBNAME`: `"libSDL2.so"` when `__ANDROID__` (upstream's unix branch asks for
   `libSDL2-2.0.so.0`, which an APK does not have).
2. `src/SDL12_compat.c`, event pump lock order (`SDL_PumpEvents`, `SDL_PollEvent`, `SDL_PeepEvents`): `EventQueueMutex` is no
   longer held while SDL2 pumps. Upstream took it first and SDL2's `SDL_PushEvent` (event-watcher lock, then our filter,
   which takes `EventQueueMutex`) took the opposite order, so a touch on Android deadlocked the UI thread against the
   engine thread (D-015, item 9).
3. `src/SDL12_compat.c`, `SDL_UpdateRects` (D-031, P5): when the video surface is RGB565 and the SDL2 texture is ARGB8888/XRGB8888 or
   ABGR8888/XBGR8888 (the Android GLES2 renderer has no RGB565 texture format), `Mugen565To32` converts into the locked texture
   with three per-channel tables taken from SDL2's own RGB565 blit tables (bit identical for all 65536 values, checked on the host)
   instead of the generic `SDL_UpperBlit`. Other formats keep the upstream path. Lock order, rectangles and `PresentScreen` are unchanged.

## Note for the engine (M1c)
Its `SDL_main.h` renames `main` to `SDL_main` only on Windows and macOS: on Android the engine's entry point must be
named `SDL_main` explicitly (SDLActivity looks for that symbol in libmugen.so).
