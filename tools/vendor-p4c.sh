#!/bin/sh
# P4c (D-003, D-019, D-023): vendors SDL_ttf 2.0.11 (SDL-1.2 branch), FreeType 2.14.3 and SDL_gfx's SDL_rotozoom.c (2.0.28)
# into third_party/ at pinned commits and applies the MUGEN-UNLEASHED patches in tools/p4c/. Run from the repo root
# (Termux: pkg install git curl tar). Safe to re-run: it replaces third_party/SDL_ttf, third_party/freetype, third_party/SDL_gfx.
set -eu
TTF_SHA=3af6dd26174bb719c241447d1ea55e40597bb9a6   # libsdl-org/SDL_ttf, branch SDL-1.2 (SDL_TTF 2.0.11), zlib license
FT_SHA=0a0221a1347e2f1e07c395263540026e9a0aa7c7    # freetype/freetype, tag VER-2-14-3, FreeType License (FTL)
GFX_SHA=c99827422f775141a6bbc8668bdd730de2964be2   # ferzkopp/SDL_gfx (the author's SDL 1.2 repo), "Release 2.0.28", zlib license
[ -f CMakeLists.txt ] && [ -d third_party ] || { echo "run from the repo root"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

curl -fsSL -o "$TMP/ttf.tgz" "https://codeload.github.com/libsdl-org/SDL_ttf/tar.gz/$TTF_SHA"
curl -fsSL -o "$TMP/ft.tgz" "https://codeload.github.com/freetype/freetype/tar.gz/$FT_SHA"
curl -fsSL -o "$TMP/gfx.tgz" "https://codeload.github.com/ferzkopp/SDL_gfx/tar.gz/$GFX_SHA"
mkdir "$TMP/t" "$TMP/f" "$TMP/g"
tar xzf "$TMP/ttf.tgz" -C "$TMP/t" --strip-components=1
tar xzf "$TMP/ft.tgz" -C "$TMP/f" --strip-components=1
tar xzf "$TMP/gfx.tgz" -C "$TMP/g" --strip-components=1

rm -rf third_party/SDL_ttf third_party/freetype third_party/SDL_gfx
mkdir -p third_party/SDL_ttf third_party/freetype/src/base third_party/SDL_gfx

# SDL_ttf: the library itself (one .c and its header).
cp "$TMP/t/SDL_ttf.c" "$TMP/t/SDL_ttf.h" "$TMP/t/COPYING" "$TMP/t/CHANGES" third_party/SDL_ttf/

# SDL_gfx: only the rotozoomer (zoomSurface); the primitives, image filters and framerate files are not used.
cp "$TMP/g/SDL_rotozoom.c" "$TMP/g/SDL_rotozoom.h" "$TMP/g/LICENSE" third_party/SDL_gfx/

# FreeType: headers, the base layer (only the files SDL_ttf needs: glyph loading, bitmaps, outlines, the stroker) and the
# drivers for TrueType (truetype + sfnt + psnames) and OpenType/CFF (cff + psaux + pshinter), with the two rasterizers
# (smooth = anti-aliased, raster = monochrome; TTF_RenderUTF8_Solid asks for monochrome).
cp -R "$TMP/f/include" third_party/freetype/include
# (ftbase.c #includes the second line of files; the third line are the optional ones SDL_ttf uses.)
for f in ftsystem ftinit ftdebug ftbase \
         ftadvanc ftcolor ftdbgmem fterrors ftfntfmt ftgloadr fthash ftlcdfil ftmac ftobjs ftoutln ftpsprop ftrfork ftsnames \
         ftstream fttrigon ftcalc ftutil \
         ftbbox ftbitmap ftglyph ftmm ftstroke ftsynth; do
  cp "$TMP/f/src/base/$f.c" third_party/freetype/src/base/
done
cp "$TMP"/f/src/base/*.h third_party/freetype/src/base/
for d in truetype sfnt cff psaux pshinter psnames raster smooth; do
  mkdir -p "third_party/freetype/src/$d"
  cp "$TMP"/f/src/$d/*.c "$TMP"/f/src/$d/*.h "third_party/freetype/src/$d/"
done
cp "$TMP/f/docs/FTL.TXT" "$TMP/f/LICENSE.TXT" "$TMP/f/docs/CHANGES" third_party/freetype/

cat > third_party/SDL_ttf/README-mugen.md <<EOC
# SDL_ttf (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/libsdl-org/SDL_ttf, branch SDL-1.2, commit $TTF_SHA (SDL_ttf 2.0.11). License: zlib (COPYING).
Kept: SDL_ttf.c, SDL_ttf.h. Built as a static library against the SDL 1.2 headers of sdl12-compat.
Patch (MUGEN-UNLEASHED PATCH, tools/p4c/sdl_ttf-fopen.patch): on Android TTF_OpenFont opens the file with fopen instead of
SDL_RWFromFile (SDL2's Android SDL_RWFromFile treats a relative path as an APK asset or internal-storage file, and the engine's
font paths are relative to the game folder, which is the working directory).
Regenerate: tools/vendor-p4c.sh.
EOC
cat > third_party/SDL_gfx/README-mugen.md <<EOC
# SDL_gfx, rotozoomer only (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/ferzkopp/SDL_gfx (the author's SDL 1.2 repository), commit $GFX_SHA ("Release 2.0.28"). License: zlib (LICENSE).
Kept: SDL_rotozoom.c, SDL_rotozoom.h (the engine calls only zoomSurface, from font.c). No patches.
Regenerate: tools/vendor-p4c.sh.
EOC
cat > third_party/freetype/README-mugen.md <<EOC
# FreeType (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/freetype/freetype, tag VER-2-14-3, commit $FT_SHA. License: the FreeType License (FTL.TXT), chosen
over GPLv2; LICENSE.TXT explains the choice. The FTL asks for an acknowledgment in the product documentation (P12: credits).
Kept: include/, src/base (ftsystem, ftinit, ftdebug, ftbase, ftbbox, ftbitmap, ftglyph, ftmm, ftstroke, ftsynth), and the modules
truetype, sfnt, psnames, cff, psaux, pshinter, raster, smooth. Not built: autofit, Type 1/CID/Type 42, PCF/BDF/PFR/WinFNT, SDF,
SVG, gzip/LZW/bzip2/brotli/png/harfbuzz support. TrueType (.ttf/.ttc) and OpenType (.otf, TrueType or CFF outlines) fonts load.
Patch (MUGEN-UNLEASHED PATCH, tools/p4c/freetype-config.patch): include/freetype/config/ftmodule.h lists only the modules above,
and ftoption.h turns off the gzip/LZW stream support (not built).
Regenerate: tools/vendor-p4c.sh.
EOC

# the patches of the vendored libraries (paths under third_party/), applied right after the copy
for p in tools/p4c/sdl_ttf-fopen.patch tools/p4c/freetype-config.patch; do
  git apply --whitespace=nowarn "$p"
done
echo "P4c vendoring done."

# the engine side (cmake/MugenAndroid.cmake gate, mugen_d003_stubs.c, mugen_ttfdiag.c, the CI check); skipped when already applied
if git apply --check --whitespace=nowarn tools/p4c/mugen-integration.patch 2>/dev/null; then
  git apply --whitespace=nowarn tools/p4c/mugen-integration.patch
  echo "integration patch applied."
elif git apply -R --check --whitespace=nowarn tools/p4c/mugen-integration.patch 2>/dev/null; then
  echo "integration patch already applied."
else
  echo "integration patch does NOT apply (files changed since?): send this message to the assistant."; exit 1
fi

# ---- docs: merge the P4c LOG entry, D-023, the README row and item 9 of 05 (idempotent) ------------------------------------
D=docs/android-port
if ! grep -q "^## D-023" "$D/03-decisoes.md"; then
  cat tools/p4c/D-023.md >> "$D/03-decisoes.md"
fi
if ! grep -q "P4c — SDL_ttf + FreeType" "$D/LOG.md"; then
  { head -n 4 "$D/LOG.md"; cat tools/p4c/LOG-entry.md; tail -n +5 "$D/LOG.md"; } > "$TMP/LOG.new"
  cp "$TMP/LOG.new" "$D/LOG.md"
fi
if grep -q 'P4c TTF/zoomSurface pendente)' "$D/README.md"; then
  sed -i 's|P4c TTF/zoomSurface pendente)|P4c SDL_ttf + FreeType + SDL_rotozoom: código pronto e validado no host, CI e aparelho pendentes)|; s|D-019; rodar `tools/vendor-p4a.sh`|D-019, D-023; rodar `tools/vendor-p4c.sh`|' "$D/README.md"
fi
if ! grep -q '^| 9 | Log de `TTF_OpenFont`' "$D/05-diagnosticos-a-remover.md"; then
  sed -i '/^| 7 | Relatório/i | 9 | Log de `TTF_OpenFont` | `android/app/src/main/cpp/mugen_ttfdiag.c` e, em `cmake/MugenAndroid.cmake`, o `target_sources` e `-Wl,--wrap=TTF_OpenFont` (bloco `MUGEN_TEXT_REAL`) | `ttfdiag` | explicar no logcat por que uma fonte TrueType não abre | depois que o texto TrueType for confirmado no aparelho (ou P12) |' "$D/05-diagnosticos-a-remover.md"
fi
echo "docs merged."
