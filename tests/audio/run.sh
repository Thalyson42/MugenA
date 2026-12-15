#!/bin/sh
# Host test of the BGM path under ASan/UBSan (P4d). Not part of the Windows or Android builds.
# Usage: tests/audio/run.sh [workdir]    needs gcc, ffmpeg (with libmp3lame; libvorbis for the ogg test); builds SDL2 +
# sdl12-compat + SDL_mixer + libresample + libmpg123 from third_party/ into the workdir (about 3 minutes the first time).
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); W=${1:-/tmp/mugen-audio-test}; S=$R/third_party
mkdir -p "$W/obj" "$W/tp" "$W/run"; cd "$W"
SAN="-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -fsigned-char -ffp-contract=off -fno-strict-aliasing -w -DMUGEN_PLATFORM_ANDROID=1 -D__cdecl= -D_GNU_SOURCE"
INC="-I$R/src -I$R/src/platform/stubs -I$R/src/platform/stubs/SDL_ext -I$S/sdl12-compat/include/SDL -I$S/SDL_mixer -I$S/glew-1.5.4/include -I$S/minizip-0.15 -I$S/lua-5.1.4/src -I$S/libpng-1.2.38 -I$S/cgltf-1.14 -I$S/stb -I$S/libresample -I$S/freetype/include"
if [ ! -f sdl2/libSDL2-2.0.so ]; then
  cmake -S "$S/SDL2" -B sdl2 -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_HIDAPI=OFF \
    -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_PULSEAUDIO=OFF -DSDL_ALSA=OFF -DSDL_JACK=OFF -DSDL_PIPEWIRE=OFF -DSDL_OPENGL=OFF \
    -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_KMSDRM=OFF -DSDL_SNDIO=OFF -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_LIBUDEV=OFF >/dev/null
  ninja -C sdl2 >/dev/null
fi
[ -f libSDL.so ] || gcc -shared -fPIC -O1 -w -D_REENTRANT -DSDL_DISABLE_IMMINTRIN_H -I"$S/SDL2/include" -Isdl2/include \
  -Isdl2/include-config-release -o libSDL.so "$S/sdl12-compat/src/SDL12_compat.c" -ldl -lm
for f in "$R"/src/*.c "$R"/src/platform/*.c; do
  b=$(basename "$f" .c); [ "$b" = model ] && continue      # needs the generated shader headers; not used here
  gcc $SAN $INC -c "$f" -o "obj/$b.o" &
  [ $(jobs -p | wc -l) -ge 8 ] && wait
done; wait
for f in mixer music effects_internal effect_position effect_stereoreverse load_aiff load_voc; do
  gcc $SAN -D_REENTRANT -I"$S/SDL_mixer" -I"$S/sdl12-compat/include/SDL" -c "$S/SDL_mixer/$f.c" -o "tp/mix_$f.o"; done
for f in filterkit resample resamplesubs; do
  gcc $SAN -I"$S/libresample" -Dresample_open=up_resample_open -Dresample_process=up_resample_process \
    -Dresample_close=up_resample_close -Dresample_dup=up_resample_dup -Dresample_get_filter_width=up_resample_get_filter_width \
    -c "$S/libresample/src/$f.c" -o "tp/rs_$f.o"; done
gcc $SAN $INC -c "$R/android/app/src/main/cpp/mugen_resample.c" -o tp/mugen_resample.o
M=$S/mpg123; MP="$M/src/compat/compat.c $M/src/compat/compat_str.c"
for f in dct64 dither equalizer format frame icy icy2utf8 id3 index layer1 layer2 layer3 lfs_wrap libmpg123 ntom optimize parse \
  readers stringbuf synth synth_8bit synth_real synth_s32 tabinit; do MP="$MP $M/src/libmpg123/$f.c"; done
gcc -shared -fPIC -O2 -w -DHAVE_CONFIG_H -DOPT_GENERIC -DOPT_GENERIC_DITHER -DREAL_IS_FLOAT -DNO_CATCHSIGNAL -I"$M" -I"$M/src" \
  -I"$M/src/compat" -I"$M/src/libmpg123" -I"$M/src/common" -I"$M/src/include" $MP -o libmpg123.so -lm
EXTRA=""; VOBJ=""
if [ -d "$S/libvorbis" ]; then sh "$R/tests/audio/vorbis-host.sh" "$W"; EXTRA="-DTEST_VORBIS"; VOBJ=$(ls tp/vb_*.o); fi
gcc $SAN $INC $EXTRA -c "$R/tests/audio/test_bgm.c" -o tp/test_bgm.o
gcc $SAN obj/*.o tp/*.o -o test_bgm -L. -lSDL -lpthread -lm -ldl -Wl,--unresolved-symbols=ignore-all -Wl,-rpath,"$W" 2>/dev/null
cd run
ffmpeg -y -loglevel error -f lavfi -i "sine=frequency=440:duration=4:sample_rate=22050" -ac 2 -c:a libmp3lame -b:a 96k t.mp3
LD_LIBRARY_PATH="$W:$W/sdl2" ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 "$W/test_bgm" t.mp3
if [ -n "$EXTRA" ]; then
  ffmpeg -y -loglevel error -f lavfi -i "sine=frequency=440:duration=4:sample_rate=32000" -ac 2 -c:a libvorbis t.ogg
  LD_LIBRARY_PATH="$W:$W/sdl2" ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 "$W/test_bgm" t.ogg t.mp3
fi
