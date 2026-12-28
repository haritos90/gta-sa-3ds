// Not PC's (#5977): the radar map and the icons from SVG files (VectorArt.h,
// docs/vector-art.md)
#include "VectorArt.h"

#ifndef LUNASVG_BUILD_STATIC
#define LUNASVG_BUILD_STATIC // the vendored library is linked statically
#endif

#include <ctype.h>
#include <rwcore.h>
#include <stdio.h>
#include <string.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <lunasvg.h>

#include "../../../port/linux/platform/portlog.h"
#include "../Core/FileMgr.h"
#include "../Core/Timer.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/Radar.h"
#include "../RwStuff/TxdStore.h"

// the user folder's files are read at their real paths (the ports' compat
// header names its own fopen, a game path's case-insensitive lookup, which the
// game folder's go through: CFileMgr)
#ifdef fopen
#undef fopen
#endif

#ifdef _WIN32
char *InitUserDirectories(); // osw.cpp's: the user folder
#else
const char *PortUserDirectory(); // port/linux/platform/paths.cpp's
#endif

namespace {

// ---------------------------------------------------------------------------
// The files
// ---------------------------------------------------------------------------

// a file of vector/, by its path below it with '/' between folders: the user
// folder's copy, else the game folder's; empty when neither can be read
std::string ReadVectorFile(const char *pRelative) {
  std::string data;
#ifdef _WIN32
  const char *user = InitUserDirectories();
  const char separator = '\\';
#else
  const char *user = PortUserDirectory();
  const char separator = '/';
#endif
  if (user && *user) {
    std::string path = user;
    if (path.back() != '/' && path.back() != '\\')
      path += separator;
    path += "vector";
    path += separator;
    for (const char *p = pRelative; *p; p++)
      path += *p == '/' ? separator : *p;
    if (FILE *f = fopen(path.c_str(), "rb")) {
      char buffer[65536];
      size_t got;
      // a short read is the end (or an error): no read after it
      do {
        got = fread(buffer, 1, sizeof(buffer), f);
        data.append(buffer, got);
      } while (got == sizeof(buffer));
      fclose(f);
      if (!data.empty()) {
        PortLogInfo("vector art: %s from the user folder\n", pRelative);
        return data;
      }
    }
  }

  std::string gamePath = "vector\\";
  for (const char *p = pRelative; *p; p++)
    gamePath += *p == '/' ? '\\' : *p;
  CFileMgr::SetDir("");
  s_native fid = CFileMgr::OpenFile(gamePath.c_str(), "rb");
  if (fid) {
    int32 size = CFileMgr::GetTotalSize(fid);
    if (size > 0) {
      data.resize(size);
      if (CFileMgr::Read(fid, &data[0], size) != size)
        data.clear();
    }
    CFileMgr::CloseFile(fid);
  }
  return data;
}

// an id given twice (invalid SVG, but Inkscape keeps it: a layer named as the
// group in <defs> it draws with <use>, as icons v10 has many) names its first
// element in Inkscape, browsers and resvg, and its last in lunasvg, whose <use>
// then draws the layer itself, or nothing. Later ones are renamed here
// ("<id>-dup<n>") before parsing, so that every reference finds the first
std::string FirstIdsWin(std::string svg) {
  std::unordered_set<std::string> seen;
  int32 renamed = 0;
  size_t at = 0;
  while ((at = svg.find("id=", at)) != std::string::npos) {
    size_t value = at + 3;
    bool attribute = at > 0 && isspace((unsigned char)svg[at - 1]) &&
                     value < svg.size() &&
                     (svg[value] == '"' || svg[value] == '\'');
    if (!attribute) {
      at = value;
      continue;
    }
    char quote = svg[value];
    size_t end = svg.find(quote, value + 1);
    if (end == std::string::npos)
      break;
    std::string id = svg.substr(value + 1, end - value - 1);
    if (!seen.insert(id).second) {
      std::string unique = id + "-dup" + std::to_string(++renamed);
      svg.replace(value + 1, id.size(), unique);
      end = value + 1 + unique.size();
    }
    at = end;
  }
  return svg;
}

// lunasvg's premultiplied ARGB (B, G, R, A in memory) to RenderWare's 8888
// raster (D3D9's A8R8G8B8, B, G, R, A, not premultiplied: every renderer's 8888
// raster takes it, as CFontGlyphs' pages), in place
void Unpremultiply(uint8 *pPixels, size_t count) {
  for (size_t i = 0; i < count; i++, pPixels += 4) {
    uint32 a = pPixels[3];
    if (a != 0 && a != 255) {
      pPixels[0] = (uint8)((pPixels[0] * 255 + a / 2) / a);
      pPixels[1] = (uint8)((pPixels[1] * 255 + a / 2) / a);
      pPixels[2] = (uint8)((pPixels[2] * 255 + a / 2) / a);
    }
  }
}

// a raster of the size, filled from B, G, R, A rows (width * 4 bytes each);
// nullptr if the renderer can't make it
RwRaster *MakeRaster(int32 width, int32 height, const uint8 *pPixels) {
  RwRaster *pRaster = RwRasterCreate(width, height, 32,
                                     rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
  if (!pRaster)
    return nullptr;
  RwUInt8 *pDest =
      RwRasterLock(pRaster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH);
  if (!pDest) {
    RwRasterDestroy(pRaster);
    return nullptr;
  }
  int32 stride = RwRasterGetStride(pRaster);
  for (int32 y = 0; y < height; y++)
    memcpy(pDest + (size_t)y * stride, pPixels + (size_t)y * width * 4,
           (size_t)width * 4);
  RwRasterUnlock(pRaster);
  return pRaster;
}

int32 NextPowerOfTwo(float value, int32 least, int32 most) {
  int32 size = least;
  while (size < value && size < most)
    size *= 2;
  return size;
}

// ---------------------------------------------------------------------------
// The map
// ---------------------------------------------------------------------------

// the map's extent in game metres (the SVG's viewBox: x = game x + 3000,
// y = 3000 - game y) and CRadar's tiles of it
#define MAP_METRES (RADAR_NUM_TILES * RADAR_TILE_SIZE)
#define MAP_TILES (RADAR_NUM_TILES * RADAR_NUM_TILES)
// the base level's tiles, the detail levels' smallest, and their largest: 1024
// x 1024 (4 MB each), 512 on 32-bit x86, whose address space is the tighter
#define MAP_BASE_SIZE 128
#define MAP_DETAIL_LEAST 256
#if defined(_M_IX86) || defined(__i386__)
#define MAP_DETAIL_MOST 512
#else
#define MAP_DETAIL_MOST 1024
#endif
// the whole map in one raster, for the frontend's small map
#define MAP_WHOLE_SIZE 1024
// the detail tiles kept (the least recently drawn go first): the radar's 3 x 3
// and the frontend map's at its closest zoom (about 5 x 4 at 16:9) with room
#define MAP_DETAIL_KEPT 40
// a detail tile is asked for when it would be drawn larger than this times its
// base tile's texels
#define MAP_DETAIL_FROM 1.25f
// each tile has a texel of its neighbours' all round, so that the bilinear
// filter blends across its edges as within it, and no seam shows between
// tiles: a tile of N texels covers its 500 m with N - 2
#define MAP_GUTTER 1

// a tile in the cache and the queues: its size, row and column
inline int32 TileKey(int32 x, int32 y, int32 size) {
  return (size << 8) | (y * RADAR_NUM_TILES + x);
}
inline int32 TileKeySize(int32 key) { return key >> 8; }
inline int32 TileKeyIndex(int32 key) { return key & 0xff; }
// the whole map's key (no tile's)
#define MAP_WHOLE_KEY (-1)

// what the worker hands back: a tile's (or the whole map's) pixels, B, G, R, A
struct MapResult {
  int32 Key;
  int32 Size;
  std::vector<uint8> Pixels;
};

// the worker: lunasvg's document of the map, the base level and the whole map
// first, then the detail tiles asked for, the latest first. It never touches
// RenderWare: the main thread makes the rasters from its buffers. Only this
// thread uses its document (the icons have documents of their own, on the main
// thread: lunasvg shares nothing between documents but its font cache, which
// the game's SVGs, having no text, never fill)
class CMapWorker {
public:
  explicit CMapWorker(std::string svg)
      : Svg(std::move(svg)), Thread(&CMapWorker::Run, this) {}

  ~CMapWorker() {
    {
      std::lock_guard<std::mutex> lock(Lock);
      Stop = true;
    }
    Wake.notify_all();
    // a render in progress finishes first (the base level's, the longest, is
    // about a third of a second with the shipped map)
    Thread.join();
  }

  void Request(int32 key) {
    {
      std::lock_guard<std::mutex> lock(Lock);
      for (size_t i = 0; i < Queue.size(); i++)
        if (Queue[i] == key) {
          Queue.erase(Queue.begin() + i); // to the back: the latest
          break;
        }
      Queue.push_back(key);
      // the oldest wishes go: what's drawn now is asked for again each frame
      if (Queue.size() > 2 * MAP_DETAIL_KEPT)
        Queue.erase(Queue.begin());
    }
    Wake.notify_one();
  }

  // what's done since the last call
  void Take(std::vector<MapResult> &out) {
    std::lock_guard<std::mutex> lock(Lock);
    out.swap(Done);
    Done.clear();
  }

  bool Failed() {
    std::lock_guard<std::mutex> lock(Lock);
    return DocumentFailed;
  }

private:
  std::string Svg;
  std::unique_ptr<lunasvg::Document> Document;
  float UnitsPerMetre = 1.0f; // the document's units (its width) a metre
  std::mutex Lock;
  std::condition_variable Wake;
  std::vector<int32> Queue;
  std::vector<MapResult> Done;
  bool Stop = false;
  bool DocumentFailed = false;
  std::thread Thread; // last: started once the rest is made

  bool Stopping() {
    std::lock_guard<std::mutex> lock(Lock);
    return Stop;
  }

  void Push(MapResult &&result) {
    std::lock_guard<std::mutex> lock(Lock);
    Done.push_back(std::move(result));
  }

  // the map's part at (x0, y0) metres, Scale texels a metre, into a buffer of
  // width x height, B, G, R, A, not premultiplied
  void Render(std::vector<uint8> &pixels, int32 width, int32 height, float x0,
              float y0, float scale) {
    pixels.assign((size_t)width * height * 4, 0);
    lunasvg::Bitmap bitmap(pixels.data(), width, height, width * 4);
    float k = scale / UnitsPerMetre;
    Document->render(bitmap,
                     lunasvg::Matrix(k, 0, 0, k, -x0 * scale, -y0 * scale));
    Unpremultiply(pixels.data(), (size_t)width * height);
  }

  void Run() {
    Svg = FirstIdsWin(std::move(Svg));
    Document = lunasvg::Document::loadFromData(Svg.data(), Svg.size());
    Svg.clear();
    Svg.shrink_to_fit();
    if (!Document || Document->width() <= 0.0f) {
      PortLogWarn("vector art: vector/map/sa-map.svg can't be read as SVG: "
                  "the radar map is PC's\n");
      std::lock_guard<std::mutex> lock(Lock);
      DocumentFailed = true;
      return;
    }
    UnitsPerMetre = Document->width() / MAP_METRES;

    // the base level: the whole map at once (a render walks the whole
    // document, so one large render costs about what one tile does), cut into
    // its tiles with their gutters
    {
      const int32 inner = MAP_BASE_SIZE - 2 * MAP_GUTTER;
      const int32 side = inner * RADAR_NUM_TILES + 2 * MAP_GUTTER;
      std::vector<uint8> whole;
      Render(whole, side, side, -MAP_GUTTER * (float)RADAR_TILE_SIZE / inner,
             -MAP_GUTTER * (float)RADAR_TILE_SIZE / inner,
             (float)inner / RADAR_TILE_SIZE);
      for (int32 y = 0; y < RADAR_NUM_TILES; y++)
        for (int32 x = 0; x < RADAR_NUM_TILES; x++) {
          MapResult result;
          result.Key = TileKey(x, y, MAP_BASE_SIZE);
          result.Size = MAP_BASE_SIZE;
          result.Pixels.resize((size_t)MAP_BASE_SIZE * MAP_BASE_SIZE * 4);
          for (int32 row = 0; row < MAP_BASE_SIZE; row++)
            memcpy(&result.Pixels[(size_t)row * MAP_BASE_SIZE * 4],
                   &whole[(((size_t)y * inner + row) * side + x * inner) * 4],
                   MAP_BASE_SIZE * 4);
          Push(std::move(result));
        }
    }
    if (Stopping())
      return;
    {
      MapResult result;
      result.Key = MAP_WHOLE_KEY;
      result.Size = MAP_WHOLE_SIZE;
      Render(result.Pixels, MAP_WHOLE_SIZE, MAP_WHOLE_SIZE, 0.0f, 0.0f,
             (float)MAP_WHOLE_SIZE / MAP_METRES);
      Push(std::move(result));
    }

    for (;;) {
      int32 key;
      {
        std::unique_lock<std::mutex> lock(Lock);
        Wake.wait(lock, [this] { return Stop || !Queue.empty(); });
        if (Stop)
          return;
        key = Queue.back();
        Queue.pop_back();
      }
      int32 size = TileKeySize(key);
      int32 index = TileKeyIndex(key);
      int32 x = index % RADAR_NUM_TILES;
      int32 y = index / RADAR_NUM_TILES;
      float scale = (float)(size - 2 * MAP_GUTTER) / RADAR_TILE_SIZE;
      MapResult result;
      result.Key = key;
      result.Size = size;
      Render(result.Pixels, size, size,
             x * (float)RADAR_TILE_SIZE - MAP_GUTTER / scale,
             y * (float)RADAR_TILE_SIZE - MAP_GUTTER / scale, scale);
      Push(std::move(result));
    }
  }
};

struct MapDetail {
  RwRaster *pRaster;
  uint32 LastDrawn; // CTimer::m_FrameCounter
};

struct MapState {
  bool Started = false;   // the file was looked for
  bool Available = false; // and read: the worker has it
  std::unique_ptr<CMapWorker> Worker;
  RwRaster *Base[MAP_TILES] = {};
  RwRaster *Whole = nullptr;
  std::unordered_map<int32, MapDetail> Details; // main thread only
  std::unordered_map<int32, uint32> Asked;      // asked, not yet back
  uint32 UpdatedFrame = 0xffffffff;
};

MapState Map;

void MapStart() {
  Map.Started = true;
  std::string svg = ReadVectorFile("map/sa-map.svg");
  if (svg.empty()) {
    PortLogWarn("vector art: no vector/map/sa-map.svg: the radar map is "
                "PC's\n");
    return;
  }
  Map.Worker.reset(new CMapWorker(std::move(svg)));
  Map.Available = true;
}

void MapFree() {
  Map.Worker.reset(); // stopped and joined before the rasters go
  for (int32 i = 0; i < MAP_TILES; i++)
    if (Map.Base[i]) {
      RwRasterDestroy(Map.Base[i]);
      Map.Base[i] = nullptr;
    }
  if (Map.Whole) {
    RwRasterDestroy(Map.Whole);
    Map.Whole = nullptr;
  }
  for (auto &detail : Map.Details)
    RwRasterDestroy(detail.second.pRaster);
  Map.Details.clear();
  Map.Asked.clear();
  Map.Started = Map.Available = false;
  Map.UpdatedFrame = 0xffffffff;
}

// once a frame: the worker's tiles made into rasters, the oldest detail tiles
// let go of
void MapUpdate() {
  if (Map.UpdatedFrame == CTimer::m_FrameCounter)
    return;
  Map.UpdatedFrame = CTimer::m_FrameCounter;
  if (!Map.Worker)
    return;
  if (Map.Worker->Failed()) {
    MapFree();
    Map.Started = true; // not looked for again until the setting's next turn
    return;
  }

  std::vector<MapResult> done;
  Map.Worker->Take(done);
  for (MapResult &result : done) {
    RwRaster *pRaster =
        MakeRaster(result.Size, result.Size, result.Pixels.data());
    if (!pRaster)
      continue;
    if (result.Key == MAP_WHOLE_KEY) {
      if (Map.Whole)
        RwRasterDestroy(Map.Whole);
      Map.Whole = pRaster;
    } else if (result.Size == MAP_BASE_SIZE) {
      int32 index = TileKeyIndex(result.Key);
      if (Map.Base[index])
        RwRasterDestroy(Map.Base[index]);
      Map.Base[index] = pRaster;
    } else {
      Map.Asked.erase(result.Key);
      auto found = Map.Details.find(result.Key);
      if (found != Map.Details.end())
        RwRasterDestroy(found->second.pRaster);
      Map.Details[result.Key] = {pRaster, CTimer::m_FrameCounter};
    }
  }

  // the least recently drawn go, never one drawn this frame or the last
  while (Map.Details.size() > MAP_DETAIL_KEPT) {
    auto oldest = Map.Details.end();
    for (auto it = Map.Details.begin(); it != Map.Details.end(); ++it)
      if (oldest == Map.Details.end() ||
          it->second.LastDrawn < oldest->second.LastDrawn)
        oldest = it;
    if (oldest->second.LastDrawn + 1 >= CTimer::m_FrameCounter)
      break;
    RwRasterDestroy(oldest->second.pRaster);
    Map.Details.erase(oldest);
  }
  // a wish not answered in a second is asked again if still wanted
  for (auto it = Map.Asked.begin(); it != Map.Asked.end();)
    if (it->second + 60 < CTimer::m_FrameCounter)
      it = Map.Asked.erase(it);
    else
      ++it;
}

// ---------------------------------------------------------------------------
// The icons
// ---------------------------------------------------------------------------

// how large an icon is drawn, in the 640 x 448 screen's units (SCALE_HUD_Y's):
// its raster is a power of two at least that on the screen, times a quarter
// more for HUD Scale's larger steps
// (VECTOR_ICON_: windows.h names ICON_SMALL)
enum eIconKind {
  VECTOR_ICON_BLIP,   // the radar's and the map's blips, 16 units
  VECTOR_ICON_SMALL,  // the PS2 buttons in the text, the mouse pointer: 32
  VECTOR_ICON_MEDIUM, // the radar disc, weapon icons, radio logos, menu arrow:
                      // 48
  VECTOR_ICON_LARGE,  // the crosshairs: 64
};

static const float IconUnits[] = {16.0f, 32.0f, 48.0f, 64.0f};

// a sprite PC draws from a texture, and the file of vector/icons/ drawn in its
// place. Txd, where given, is the texture dictionary the name must come from
// (names that more than one has: hud.txd's "arrow" blip and frontend1's menu
// arrow, the PS2 buttons' "up"...)
struct IconSpec {
  const char *Texture; // lower case
  const char *Txd;
  const char *File;
  eIconKind Kind;
};

static const IconSpec IconSpecs[] = {
    // hud.txd's blips (CRadar::RadarBlipSpriteFilenames)
    {"radar_centre", nullptr, "blips/radar_centre.svg", VECTOR_ICON_BLIP},
    {"arrow", "hud", "hud/arrow.svg", VECTOR_ICON_BLIP},
    {"radar_north", nullptr, "blips/radar_north.svg", VECTOR_ICON_BLIP},
    {"radar_airyard", nullptr, "blips/radar_airYard.svg", VECTOR_ICON_BLIP},
    {"radar_ammugun", nullptr, "blips/radar_ammugun.svg", VECTOR_ICON_BLIP},
    {"radar_barbers", nullptr, "blips/radar_barbers.svg", VECTOR_ICON_BLIP},
    {"radar_bigsmoke", nullptr, "blips/radar_BIGSMOKE.svg", VECTOR_ICON_BLIP},
    {"radar_boatyard", nullptr, "blips/radar_boatyard.svg", VECTOR_ICON_BLIP},
    {"radar_burgershot", nullptr, "blips/radar_burgerShot.svg",
     VECTOR_ICON_BLIP},
    {"radar_bulldozer", nullptr, "blips/radar_bulldozer.svg", VECTOR_ICON_BLIP},
    {"radar_catalinapink", nullptr, "blips/radar_CATALINAPINK.svg",
     VECTOR_ICON_BLIP},
    {"radar_cesarviapando", nullptr, "blips/radar_CESARVIAPANDO.svg",
     VECTOR_ICON_BLIP},
    {"radar_chicken", nullptr, "blips/radar_chicken.svg", VECTOR_ICON_BLIP},
    {"radar_cj", nullptr, "blips/radar_CJ.svg", VECTOR_ICON_BLIP},
    {"radar_crash1", nullptr, "blips/radar_CRASH1.svg", VECTOR_ICON_BLIP},
    {"radar_diner", nullptr, "blips/radar_diner.svg", VECTOR_ICON_BLIP},
    {"radar_emmetgun", nullptr, "blips/radar_emmetGun.svg", VECTOR_ICON_BLIP},
    {"radar_enemyattack", nullptr, "blips/radar_enemyAttack.svg",
     VECTOR_ICON_BLIP},
    {"radar_fire", nullptr, "blips/radar_fire.svg", VECTOR_ICON_BLIP},
    {"radar_girlfriend", nullptr, "blips/radar_girlfriend.svg",
     VECTOR_ICON_BLIP},
    {"radar_hostpital", nullptr, "blips/radar_hostpital.svg", VECTOR_ICON_BLIP},
    {"radar_locosyndicate", nullptr, "blips/radar_LocoSyndicate.svg",
     VECTOR_ICON_BLIP},
    {"radar_maddog", nullptr, "blips/radar_MADDOG.svg", VECTOR_ICON_BLIP},
    {"radar_mafiacasino", nullptr, "blips/radar_mafiaCasino.svg",
     VECTOR_ICON_BLIP},
    {"radar_mcstrap", nullptr, "blips/radar_MCSTRAP.svg", VECTOR_ICON_BLIP},
    {"radar_modgarage", nullptr, "blips/radar_modGarage.svg", VECTOR_ICON_BLIP},
    {"radar_ogloc", nullptr, "blips/radar_OGLOC.svg", VECTOR_ICON_BLIP},
    {"radar_pizza", nullptr, "blips/radar_pizza.svg", VECTOR_ICON_BLIP},
    {"radar_police", nullptr, "blips/radar_police.svg", VECTOR_ICON_BLIP},
    {"radar_propertyg", nullptr, "blips/radar_propertyG.svg", VECTOR_ICON_BLIP},
    {"radar_propertyr", nullptr, "blips/radar_propertyR.svg", VECTOR_ICON_BLIP},
    {"radar_race", nullptr, "blips/radar_race.svg", VECTOR_ICON_BLIP},
    {"radar_ryder", nullptr, "blips/radar_RYDER.svg", VECTOR_ICON_BLIP},
    {"radar_savegame", nullptr, "blips/radar_saveGame.svg", VECTOR_ICON_BLIP},
    {"radar_school", nullptr, "blips/radar_school.svg", VECTOR_ICON_BLIP},
    {"radar_qmark", nullptr, "blips/radar_qmark.svg", VECTOR_ICON_BLIP},
    {"radar_sweet", nullptr, "blips/radar_SWEET.svg", VECTOR_ICON_BLIP},
    {"radar_tattoo", nullptr, "blips/radar_tattoo.svg", VECTOR_ICON_BLIP},
    {"radar_thetruth", nullptr, "blips/radar_THETRUTH.svg", VECTOR_ICON_BLIP},
    {"radar_waypoint", nullptr, "blips/radar_waypoint.svg", VECTOR_ICON_BLIP},
    {"radar_torenoranch", nullptr, "blips/radar_TorenoRanch.svg",
     VECTOR_ICON_BLIP},
    {"radar_triads", nullptr, "blips/radar_triads.svg", VECTOR_ICON_BLIP},
    {"radar_triadscasino", nullptr, "blips/radar_triadsCasino.svg",
     VECTOR_ICON_BLIP},
    {"radar_tshirt", nullptr, "blips/radar_tshirt.svg", VECTOR_ICON_BLIP},
    {"radar_woozie", nullptr, "blips/radar_WOOZIE.svg", VECTOR_ICON_BLIP},
    {"radar_zero", nullptr, "blips/radar_ZERO.svg", VECTOR_ICON_BLIP},
    {"radar_datedisco", nullptr, "blips/radar_dateDisco.svg", VECTOR_ICON_BLIP},
    {"radar_datedrink", nullptr, "blips/radar_dateDrink.svg", VECTOR_ICON_BLIP},
    {"radar_datefood", nullptr, "blips/radar_dateFood.svg", VECTOR_ICON_BLIP},
    {"radar_truck", nullptr, "blips/radar_truck.svg", VECTOR_ICON_BLIP},
    {"radar_cash", nullptr, "blips/radar_cash.svg", VECTOR_ICON_BLIP},
    {"radar_flag", nullptr, "blips/radar_Flag.svg", VECTOR_ICON_BLIP},
    {"radar_gym", nullptr, "blips/radar_gym.svg", VECTOR_ICON_BLIP},
    {"radar_impound", nullptr, "blips/radar_impound.svg", VECTOR_ICON_BLIP},
    {"radar_runway", nullptr, "blips/radar_runway.svg", VECTOR_ICON_BLIP},
    {"radar_gangb", nullptr, "blips/radar_gangB.svg", VECTOR_ICON_BLIP},
    {"radar_gangp", nullptr, "blips/radar_gangP.svg", VECTOR_ICON_BLIP},
    {"radar_gangy", nullptr, "blips/radar_gangY.svg", VECTOR_ICON_BLIP},
    {"radar_gangn", nullptr, "blips/radar_gangN.svg", VECTOR_ICON_BLIP},
    {"radar_gangg", nullptr, "blips/radar_gangG.svg", VECTOR_ICON_BLIP},
    {"radar_spray", nullptr, "blips/radar_spray.svg", VECTOR_ICON_BLIP},
    {"radar_light", nullptr, "blips/radar_light.svg", VECTOR_ICON_BLIP},
    // hud.txd's HUD sprites (Init_overlay's WeaponFilenames)
    {"fist", "hud", "weapons/fist.svg", VECTOR_ICON_MEDIUM},
    {"sitem16", "hud", "hud/siteM16.svg", VECTOR_ICON_LARGE},
    {"siterocket", "hud", "hud/siterocket.svg", VECTOR_ICON_LARGE},
    {"radardisc", "hud", "hud/radardisc.svg", VECTOR_ICON_MEDIUM},
    {"radarringplane", "hud", "hud/radarRingPlane.svg", VECTOR_ICON_MEDIUM},
    {"skipicon", "hud", "hud/skipicon.svg", VECTOR_ICON_SMALL},
    // the PS2 buttons in the text (CFont's PS2Sprite, ps2btns: pcbtns.txd)
    {"up", "ps2btns", "hud/pcbtns_up.svg", VECTOR_ICON_SMALL},
    {"down", "ps2btns", "hud/pcbtns_down.svg", VECTOR_ICON_SMALL},
    {"left", "ps2btns", "hud/pcbtns_left.svg", VECTOR_ICON_SMALL},
    {"right", "ps2btns", "hud/pcbtns_right.svg", VECTOR_ICON_SMALL},
    // the frontend's (CMenuManager's FrontEndFilenames)
    {"arrow", "frontend1", "hud/fronten1_arrow.svg", VECTOR_ICON_MEDIUM},
    {"radio_playback", nullptr, "radio/radio_playback.svg", VECTOR_ICON_MEDIUM},
    {"radio_krose", nullptr, "radio/radio_krose.svg", VECTOR_ICON_MEDIUM},
    {"radio_kdst", nullptr, "radio/radio_KDST.svg", VECTOR_ICON_MEDIUM},
    {"radio_bounce", nullptr, "radio/radio_bounce.svg", VECTOR_ICON_MEDIUM},
    {"radio_sfur", nullptr, "radio/radio_SFUR.svg", VECTOR_ICON_MEDIUM},
    {"radio_rls", nullptr, "radio/radio_RLS.svg", VECTOR_ICON_MEDIUM},
    {"radio_radiox", nullptr, "radio/radio_RADIOX.svg", VECTOR_ICON_MEDIUM},
    {"radio_csr", nullptr, "radio/radio_csr.svg", VECTOR_ICON_MEDIUM},
    {"radio_kjah", nullptr, "radio/radio_kjah.svg", VECTOR_ICON_MEDIUM},
    {"radio_mastersounds", nullptr, "radio/radio_mastersounds.svg",
     VECTOR_ICON_MEDIUM},
    {"radio_wctr", nullptr, "radio/radio_WCTR.svg", VECTOR_ICON_MEDIUM},
    {"radio_tplayer", nullptr, "radio/radio_TPLAYER.svg", VECTOR_ICON_MEDIUM},
    {"mouse", "frontend_pc", "hud/mouse.svg", VECTOR_ICON_SMALL},
    {"crosshair", "frontend_pc", "hud/crosshair.svg", VECTOR_ICON_SMALL},
};

// the weapon models' icons ("<model>icon" in the model's own txd: CHud's
// DrawWeaponIcon), by model name
static const char *WeaponIconModels[] = {
    "ak47",         "bat",       "bomb",       "brassknuckle", "camera",
    "cellphone",    "chnsaw",    "chromegun",  "colt45",       "cuntgun",
    "desert_eagle", "fire_ex",   "flame",      "flowera",      "flowerb",
    "golfclub",     "grenade",   "gun_cane",   "gun_dildo1",   "gun_dildo2",
    "gun_para",     "gun_vibe1", "gun_vibe2",  "heatseek",     "irgoggles",
    "jetpack",      "katana",    "knifecur",   "m4",           "micro_uzi",
    "minigun",      "molotov",   "mp5lng",     "nitestick",    "nvgoggles",
    "poolcue",      "rocketla",  "satchel",    "sawnoff",      "shotgspa",
    "shovel",       "silenced",  "skateboard", "sniper",       "spraycan",
    "teargas",      "tec9",
};

struct Icon {
  std::string File;
  const char *Txd; // or nullptr
  eIconKind Kind;
  RwRaster *pRaster = nullptr;
  int32 Size = 0;       // the size it was rendered for
  bool Missing = false; // no file, or not SVG: PC's texture
};

struct IconState {
  bool Built = false;
  // by texture name, lower case; a name may have more than one (by txd)
  std::unordered_multimap<std::string, Icon> ByName;
};

IconState Icons;

void IconsBuild() {
  Icons.Built = true;
  for (const IconSpec &spec : IconSpecs) {
    Icon icon;
    icon.File = std::string("icons/") + spec.File;
    icon.Txd = spec.Txd;
    icon.Kind = spec.Kind;
    Icons.ByName.emplace(spec.Texture, icon);
  }
  for (const char *model : WeaponIconModels) {
    Icon icon;
    icon.File = std::string("icons/weapons/") + model + ".svg";
    icon.Txd = nullptr;
    icon.Kind = VECTOR_ICON_MEDIUM;
    Icons.ByName.emplace(std::string(model) + "icon", icon);
  }
}

void IconsFree() {
  for (auto &entry : Icons.ByName)
    if (entry.second.pRaster) {
      RwRasterDestroy(entry.second.pRaster);
      entry.second.pRaster = nullptr;
      entry.second.Size = 0;
    }
  Icons.ByName.clear();
  Icons.Built = false;
}

// the icon's raster at Size (its longer side; the shorter keeps the
// document's shape), or nullptr (Missing set) when its file can't be drawn
RwRaster *IconRender(Icon &icon, int32 size) {
  std::string svg = ReadVectorFile(icon.File.c_str());
  std::unique_ptr<lunasvg::Document> document;
  if (!svg.empty()) {
    svg = FirstIdsWin(std::move(svg));
    document = lunasvg::Document::loadFromData(svg.data(), svg.size());
  }
  if (!document || document->width() <= 0.0f || document->height() <= 0.0f) {
    PortLogWarn("vector art: vector/%s %s: PC's sprite is drawn\n",
                icon.File.c_str(),
                svg.empty() ? "isn't there" : "can't be read as SVG");
    icon.Missing = true;
    return nullptr;
  }
  float aspect = document->width() / document->height();
  int32 width = size, height = size;
  if (aspect > 1.0f)
    height = (int32)(size / aspect + 0.5f);
  else
    width = (int32)(size * aspect + 0.5f);
  std::vector<uint8> pixels((size_t)width * height * 4, 0);
  lunasvg::Bitmap bitmap(pixels.data(), width, height, width * 4);
  document->render(bitmap, lunasvg::Matrix(width / document->width(), 0, 0,
                                           height / document->height(), 0, 0));
  Unpremultiply(pixels.data(), (size_t)width * height);
  return MakeRaster(width, height, pixels.data());
}

Icon *IconFind(RwTexture *pTexture) {
  const char *name = RwTextureGetName(pTexture);
  char lower[32];
  size_t i = 0;
  for (; name[i] && i < sizeof(lower) - 1; i++)
    lower[i] = (char)tolower((unsigned char)name[i]);
  lower[i] = '\0';
  auto range = Icons.ByName.equal_range(lower);
  for (auto it = range.first; it != range.second; ++it) {
    Icon &icon = it->second;
    if (icon.Txd) {
      int32 slot = CTxdStore::FindTxdSlot(icon.Txd);
      if (slot < 0 || pTexture->dict != CTxdStore::GetTxd(slot))
        continue;
    }
    return &icon;
  }
  return nullptr;
}

} // namespace

// ---------------------------------------------------------------------------
// CVectorArt
// ---------------------------------------------------------------------------

void CVectorArt::Shutdown() {
  MapFree();
  IconsFree();
}

RwRaster *CVectorArt::MapTile(int32 x, int32 y, float Pixels, float *pU0,
                              float *pV0, float *pU1, float *pV1) {
  if (!GetVectorArt() || x < 0 || x >= RADAR_NUM_TILES || y < 0 ||
      y >= RADAR_NUM_TILES)
    return nullptr;
  if (!Map.Started)
    MapStart();
  MapUpdate();
  if (!Map.Available)
    return nullptr;

  // the size wanted: the base level's, or a detail level's (asked for if it
  // isn't there); drawn meanwhile from the nearest there is
  int32 wanted = MAP_BASE_SIZE;
  if (Pixels > MAP_BASE_SIZE * MAP_DETAIL_FROM)
    wanted = NextPowerOfTwo(Pixels, MAP_DETAIL_LEAST, MAP_DETAIL_MOST);
  int32 index = y * RADAR_NUM_TILES + x;
  RwRaster *pRaster = nullptr;
  int32 size = 0;
  if (wanted > MAP_BASE_SIZE) {
    int32 key = TileKey(x, y, wanted);
    auto found = Map.Details.find(key);
    if (found != Map.Details.end()) {
      found->second.LastDrawn = CTimer::m_FrameCounter;
      pRaster = found->second.pRaster;
      size = wanted;
    } else {
      if (Map.Asked.find(key) == Map.Asked.end()) {
        Map.Asked[key] = CTimer::m_FrameCounter;
        Map.Worker->Request(key);
      }
      // another detail level of the tile, the largest there is
      for (int32 other = MAP_DETAIL_MOST; other >= MAP_DETAIL_LEAST;
           other /= 2) {
        auto nearby = Map.Details.find(TileKey(x, y, other));
        if (nearby != Map.Details.end()) {
          nearby->second.LastDrawn = CTimer::m_FrameCounter;
          pRaster = nearby->second.pRaster;
          size = other;
          break;
        }
      }
    }
  }
  if (!pRaster && Map.Base[index]) {
    pRaster = Map.Base[index];
    size = MAP_BASE_SIZE;
  }
  if (!pRaster)
    return nullptr;
  float inset = (float)MAP_GUTTER / size;
  *pU0 = *pV0 = inset;
  *pU1 = *pV1 = 1.0f - inset;
  return pRaster;
}

RwRaster *CVectorArt::WholeMap() {
  if (!GetVectorArt())
    return nullptr;
  if (!Map.Started)
    MapStart();
  MapUpdate();
  return Map.Whole;
}

RwRaster *CVectorArt::SpriteRaster(RwTexture *pTexture) {
  if (!pTexture)
    return nullptr;
  RwRaster *pOwn = RwTextureGetRaster(pTexture);
  if (!GetVectorArt())
    return pOwn;
  if (!Icons.Built)
    IconsBuild();
  Icon *icon = IconFind(pTexture);
  if (!icon || icon->Missing)
    return pOwn;

  // the rasters follow the screen's height (a new resolution renders them
  // again, each when it's next drawn)
  int32 size =
      NextPowerOfTwo(SCALE_HUD_Y(IconUnits[icon->Kind]) * 1.25f, 32, 512);
  if (icon->pRaster && icon->Size == size)
    return icon->pRaster;
  if (icon->pRaster) {
    RwRasterDestroy(icon->pRaster);
    icon->pRaster = nullptr;
  }
  icon->pRaster = IconRender(*icon, size);
  icon->Size = size;
  return icon->pRaster ? icon->pRaster : pOwn;
}
