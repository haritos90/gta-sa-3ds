// Not PC's (#5977, docs/vector-art.md): the radar map and the icons drawn from
// SVG files at the size they're shown, in place of PC's bitmaps, when
// Display > Graphics' "Vector Map and Icons" is on (GetVectorArt, the default).
// Off, nothing here is used and PC's textures are drawn as they always were.
//
// - The map: vector/map/sa-map.svg, a 6000 x 6000 viewBox in game metres
//   (x = game x + 3000, y = 3000 - game y). CRadar's 12 x 12 tiles (500 m
//   each) are rendered from it: all of them at 128 x 128 once (the base level,
//   for the zoomed-out map and as the fallback), and the ones the radar or the
//   frontend map shows larger at 256, 512 or 1024 (512 at most on 32-bit
//   x86), on demand, kept in a cache of the latest. A worker thread renders
//   them into pixel buffers; only the main thread makes and fills rasters.
// - The icons: vector/icons/{blips,hud,radio,weapons}/*.svg, one for each of
//   PC's sprites they replace (hud.txd's radar_* blips and HUD sprites, the
//   frontend's radio logos, arrow, mouse and crosshair, the weapon models'
//   icons), each rendered on the main thread, the first time it's drawn, at a
//   power of two at least its size on the screen.
//
// Each file is read from the user folder's vector/ first (a player's own,
// hand-edited copy), else from the game folder's (the release's). A missing or
// broken file draws PC's texture, said once in the log.
#pragma once

#include "../Core/dma.h"

struct RwRaster;
struct RwTexture;

class CVectorArt {
public:
  // the worker stopped and joined, every raster freed: the setting turned
  // off, and the game's end. The next use starts again from the files
  static void Shutdown();

  // the map's tile (x, y) of CRadar's grid (0-11 each way, y from the north),
  // to be drawn about Pixels across on the screen; nullptr while there's no
  // vector tile (draw PC's radarNN). *pU0, *pV0 and *pU1, *pV1 are the UVs of
  // the tile's north-west and south-east corners in the raster
  static RwRaster *MapTile(int32 x, int32 y, float Pixels, float *pU0,
                           float *pV0, float *pU1, float *pV1);
  // the whole map in one raster (the frontend's small map, SPRITEI_MAP), or
  // nullptr
  static RwRaster *WholeMap();

  // the raster to draw for a sprite's texture: its vector icon's, or the
  // texture's own
  static RwRaster *SpriteRaster(RwTexture *pTexture);
};
