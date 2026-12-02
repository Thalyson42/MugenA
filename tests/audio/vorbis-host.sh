#!/bin/sh
# Builds libogg + libvorbis + the built-in Vorbis plugin for the host test (called by tests/audio/run.sh).
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); W=$1; S=$R/third_party
cd "$W"
SAN="-g -O1 -fsanitize=address -fno-omit-frame-pointer -fsigned-char -ffp-contract=off -fno-strict-aliasing -w -DMUGEN_PLATFORM_ANDROID=1 -D__cdecl= -D_GNU_SOURCE"
for f in bitwise framing; do gcc $SAN -I"$S/libogg/include" -c "$S/libogg/src/$f.c" -o "tp/vb_ogg_$f.o"; done
for f in analysis bitrate block codebook envelope floor0 floor1 info lookup lpc lsp mapping0 mdct psy registry res0 sharedbook \
  smallft synthesis vorbisfile window; do
  gcc $SAN -I"$S/libogg/include" -I"$S/libvorbis/include" -I"$S/libvorbis/lib" -c "$S/libvorbis/lib/$f.c" -o "tp/vb_$f.o"; done
gcc $SAN -I"$R/src" -I"$R/src/platform/stubs" -I"$S/sdl12-compat/include/SDL" -I"$S/SDL_mixer" -I"$S/libogg/include" \
  -I"$S/libvorbis/include" -I"$S/glew-1.5.4/include" -I"$S/minizip-0.15" -I"$S/lua-5.1.4/src" -I"$S/libpng-1.2.38" \
  -I"$S/cgltf-1.14" -I"$S/stb" -c "$R/android/app/src/main/cpp/mugen_vorbis.c" -o tp/vb_mugen_vorbis.o
