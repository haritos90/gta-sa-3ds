# FreeType 2.14.3 (vendored)

The game's text (#5865, [docs/fonts.md](../../docs/fonts.md)) is drawn from vector fonts behind the glyphs traced from
the player's own `models/fonts.txd`: FreeType rasterises the base fonts' glyphs (`src/Game/Renderer/FontGlyphs.cpp`)
on every platform, compiled from these files as a static library (the ports' CMake, `ide/vs2025/freetype.vcxproj`).

- **Upstream:** <https://download.savannah.gnu.org/releases/freetype/freetype-2.14.3.tar.xz>, sha256
  `36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f`.
- **Our changes:** none; the files are byte for byte upstream's. The build's options and module list are our own
  headers, `thirdparty/freetype-config/ftoption-sa.h` (upstream's `ftoption.h` less what the game's fonts don't need:
  no compressed or Mac fonts, no PostScript names, no SVG or colour glyphs, no bytecode hinting) and
  `thirdparty/freetype-config/ftmodule-sa.h` (the TrueType driver, sfnt and the smooth renderer), named by
  `FT_CONFIG_OPTIONS_H` and `FT_CONFIG_MODULES_H`.
- **Taken:** the sources the build compiles (`src/base/ftbase.c`, `ftbitmap.c`, `ftinit.c`, `ftsystem.c`, `ftdebug.c`, `ftmm.c`,
  `src/truetype/truetype.c`, `src/sfnt/sfnt.c`, `src/smooth/smooth.c`), every file they include with those options,
  and the licence (`LICENSE.TXT`, `docs/FTL.TXT`, `docs/GPLv2.TXT`).
- **Left out:** the other modules, the build systems, the documentation, the demos and the tests.
- **Licence:** the FreeType License (`docs/FTL.TXT`), chosen of FreeType's two (or GPLv2); the releases ship it as
  `licences/FreeType-FTL.txt`.

`tools/vendor-thirdparty.py` re-creates this directory from the tarball and diffs it.
