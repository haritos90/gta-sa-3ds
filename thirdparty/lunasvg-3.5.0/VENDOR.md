# lunasvg 3.5.0 and plutovg 1.3.1 (vendored)

The vector map and icons (#5977, [docs/vector-art.md](../../docs/vector-art.md)) are drawn from SVG files at the size
they're shown: lunasvg parses and renders them (`src/Game/Renderer/VectorArt.cpp`) on every platform, compiled from
these files as a static library (the ports' CMake, `ide/vs2025/lunasvg.vcxproj`). plutovg, its 2D rasteriser, comes in
the same archive (`plutovg/`).

- **Upstream:** <https://github.com/sammycage/lunasvg/archive/refs/tags/v3.5.0.tar.gz> (GitHub's archive of the
  `v3.5.0` tag, 14 September 2025), sha256 `1abf1472ee6c4d19797916e8cc3c2e4b628e0d81178ffac60bdb0d457e32c690`.
  Its `plutovg/` is plutovg 1.3.1.
- **Our changes:** none; the files are byte for byte upstream's. The build defines `LUNASVG_BUILD_STATIC` and
  `PLUTOVG_BUILD_STATIC` (a static library), and `LUNASVG_DISABLE_LOAD_SYSTEM_FONTS` and
  `PLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD` (the game's SVGs have no text: no font folders are scanned).
- **Taken:** lunasvg's `include/lunasvg.h` and `source/`, plutovg's `include/plutovg.h` and `source/` (its stb_image,
  stb_image_write and stb_truetype copies among them), and the licences (`LICENSE`, `plutovg/LICENSE`,
  `plutovg/source/FTL.TXT`).
- **Left out:** the build systems, the examples, the README files and plutovg's sample image.
- **Licence:** MIT, both (`LICENSE`, `plutovg/LICENSE`); plutovg's `plutovg-ft-*` files are FreeType's rasteriser and
  stroker, under the FreeType License (`plutovg/source/FTL.TXT`). The releases ship them as `licences/lunasvg-LICENSE.txt`,
  `licences/plutovg-LICENSE.txt` and (already, for FreeType itself) `licences/FreeType-FTL.txt`.

`tools/vendor-thirdparty.py` re-creates this directory from the tarball and diffs it.
