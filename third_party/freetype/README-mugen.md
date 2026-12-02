# FreeType (vendored for the Android port, D-003 / D-019 / D-023)
Origin: https://github.com/freetype/freetype, tag VER-2-14-3, commit 0a0221a1347e2f1e07c395263540026e9a0aa7c7. License: the FreeType License (FTL.TXT), chosen
over GPLv2; LICENSE.TXT explains the choice. The FTL asks for an acknowledgment in the product documentation (P12: credits).
Kept: include/, src/base (ftsystem, ftinit, ftdebug, ftbase, ftbbox, ftbitmap, ftglyph, ftmm, ftstroke, ftsynth), and the modules
truetype, sfnt, psnames, cff, psaux, pshinter, raster, smooth. Not built: autofit, Type 1/CID/Type 42, PCF/BDF/PFR/WinFNT, SDF,
SVG, gzip/LZW/bzip2/brotli/png/harfbuzz support. TrueType (.ttf/.ttc) and OpenType (.otf, TrueType or CFF outlines) fonts load.
Patch (MUGEN-UNLEASHED PATCH, tools/p4c/freetype-config.patch): include/freetype/config/ftmodule.h lists only the modules above,
and ftoption.h turns off the gzip/LZW stream support (not built).
Regenerate: tools/vendor-p4c.sh.
