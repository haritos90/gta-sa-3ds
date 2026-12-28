// Not PC's (#5865): CFont's glyphs, traced from the player's fonts.txd or
// rendered from the base fonts, in atlas pages of our own (FontGlyphs.h,
// docs/fonts.md)
#include "FontGlyphs.h"

#include <math.h>
#include <rwcore.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <unordered_map>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_OUTLINE_H

#include "../../../port/linux/platform/portlog.h"
#include "../Core/FileMgr.h"
#include "font.h"

// ---------------------------------------------------------------------------
// The faces: which fonts.txd texture each traces, its baseline and the
// character its cap height is measured on, and its base fonts
// ---------------------------------------------------------------------------

// a base font: a file of fonts/ and, for a variable font, its weight and width
struct FontFileSpec {
  const char *File;
  float Weight; // 0: the font's default
  float Width;  // 0: the font's default
  // the code points it's drawn for, first to last (0, 0: all it has).
  // Beckett's are ASCII's (its few other characters are broken: its Í is
  // another glyph, its ý and Ł empty); SA Gothic Cyrillic's are Cyrillic's
  // and SA Title Cyrillic's (their Latin and digits are only there to fit them
  // to fonts.dat's widths)
  uint32 First;
  uint32 Last;
};

// a face's base fonts, at most
#define FONT_MAX_BASE_FONTS 5

struct FontFaceSpec {
  int32 Texture; // CFont::Sprite's: 0 font2, 1 font1
  // the baseline's row in a cell (the texels from the cell's top), measured on
  // fonts.txd (tools/font-metrics.py prints it)
  float Baseline;
  char CapChar;    // the character both heights are measured on
  bool8 UpperCase; // the sub-font draws a-z as A-Z: so do its base fonts
  // the cells of letters, digits and plain punctuation are drawn from the
  // first base font, at fonts.dat's widths, and the accented letters composed
  // of its letter and its accent: BANK's, from Beckett, the face PC's bitmap
  // was made from
  bool8 CellsFromFonts;
  FontFileSpec Fonts[FONT_MAX_BASE_FONTS];
};

static const FontFaceSpec FaceSpecs[NUM_FONT_FACES] = {
    // the blackletter: Beckett (Aaron Beck's), the font PC's bitmap was made
    // from, for ASCII and PC's accented letters; SA Gothic Cyrillic (traced
    // from MSKL's Russian fonts.txd, after the game's own letters) for most of
    // Cyrillic (Russian to Mongolian); Cloister Black (Dieter
    // Steffmann's, the closest in shape with more of Latin), then Pirata One
    // for the Latin they haven't, Yeseva One's serifs for the rest of Cyrillic
    {0,
     34.0f,
     'H',
     false,
     true,
     {{"Beckett.ttf", 0, 0, 0, 0x7F},
      {"SAGothicCyrillic.ttf", 0, 0, 0x400, 0x4FF},
      {"CloisterBlack.ttf", 0, 0, 0, 0},
      {"PirataOne-Regular.ttf", 0, 0, 0, 0},
      {"YesevaOne-Regular.ttf", 0, 0, 0, 0}}},
    // the subtitle face: Jost, a Futura of its own; then Jost's weight 800 with
    // the Cyrillic it hasn't (Ukrainian, Serbian, Central Asian) and № ₴ ₸
    // added, iamkovshevoy's (#5984): its other glyphs are Jost's at 800
    {1,
     29.0f,
     'H',
     false,
     false,
     {{"Jost.ttf", 800, 0, 0, 0}, {"JostCyrillic.ttf", 0, 0, 0, 0}}},
    // Bank Gothic's capitals: Science Gothic, a revival of it
    {0, 29.0f, 'H', true, false, {{"ScienceGothic.ttf", 550, 150, 0, 0}}},
    // the Pricedown-like face's lower case: SA Title Cyrillic (traced from
    // MSKL's Russian fonts.txd, after the game's own letters) for most of
    // Cyrillic (Russian to Mongolian), Rubik's heaviest capitals for the rest
    {1,
     31.0f,
     'O',
     true,
     false,
     {{"SATitleCyrillic.ttf", 0, 0, 0x400, 0x4FF},
      {"Rubik.ttf", 900, 0, 0, 0}}},
};

// fonts.dat's widths the base fonts' advances are fitted to: the letters and
// digits a face's cells have
static const char FitCharacters[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

// the tracer's islands left out (DXT3's specks), in square texels: any this
// small, and a small one touching the cell's edge (a neighbour's bleed)
#define FONT_TRACE_MIN_ISLAND 2.5f
#define FONT_TRACE_EDGE_ISLAND 6.0f
// the tracer's grid for finding the islands: this many points a texel across
#define FONT_TRACE_GRID 4
// the cells traced smoothed (TracedCell::Src): font1's all, font2's from its
// capitals sub-font on; and the level they're cut at, of the glyphs' solid
// alpha (the blur takes a little off each edge)
#define FONT_TRACE_SMOOTH_FROM 144
#define FONT_TRACE_SMOOTH_CUT 0.47f

// the atlas: pages this big, at most this many before it's cleared
#define FONT_PAGE_SIZE 1024
#define FONT_MAX_PAGES 4
// a glyph's size is rounded up to one of these steps a doubling (2^(1/4)), and
// kept within these pixels a texel
#define FONT_SIZE_STEPS 4.0f
#define FONT_MIN_PIXELS 0.25f
#define FONT_MAX_PIXELS 24.0f

// ---------------------------------------------------------------------------
// fonts.txd: the two textures' alpha, read from the file (PC's RenderWare 3.6
// texture dictionary, D3D9 textures)
// ---------------------------------------------------------------------------

struct FontTexture {
  int32 Width, Height;
  std::vector<uint8> Alpha; // Width x Height
  // the glyphs' solid alpha, the texture's highest: font1's glyphs are 13/15
  // opaque, so PC drew that face's text a little see-through, which its traced
  // glyphs and its base fonts' are too
  float Peak;
};

static FontTexture Textures[2];

static uint32 ReadU32(const uint8 *p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32)p[3] << 24);
}

static uint16 ReadU16(const uint8 *p) { return p[0] | (p[1] << 8); }

// a DXT block's colour half's alpha, DXT1's (its transparent index) or none
static void DecodeDxtAlpha(const uint8 *pBlock, int32 format, float *pOut) {
  // format: 1 DXT1, 3 DXT3, 5 DXT5
  if (format == 3) {
    for (int32 i = 0; i < 16; i++)
      pOut[i] = ((pBlock[i / 2] >> ((i & 1) * 4)) & 0xF) / 15.0f;
  } else if (format == 5) {
    float a[8];
    a[0] = pBlock[0] / 255.0f;
    a[1] = pBlock[1] / 255.0f;
    if (pBlock[0] > pBlock[1]) {
      for (int32 i = 1; i < 7; i++)
        a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7.0f;
    } else {
      for (int32 i = 1; i < 5; i++)
        a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5.0f;
      a[6] = 0.0f;
      a[7] = 1.0f;
    }
    uint64 bits = 0;
    for (int32 i = 0; i < 6; i++)
      bits |= (uint64)pBlock[2 + i] << (8 * i);
    for (int32 i = 0; i < 16; i++)
      pOut[i] = a[(bits >> (3 * i)) & 7];
  } else {
    uint16 c0 = ReadU16(pBlock), c1 = ReadU16(pBlock + 2);
    uint32 indices = ReadU32(pBlock + 4);
    for (int32 i = 0; i < 16; i++)
      pOut[i] = (c0 <= c1 && ((indices >> (2 * i)) & 3) == 3) ? 0.0f : 1.0f;
  }
}

static bool DecodeTexture(const uint8 *p, uint32 size, FontTexture &tex) {
  // the texture native's struct: platform, filter, name, mask, raster format,
  // D3D format, width, height, depth, levels, type, flags, [palette], level 0
  if (size < 88 || ReadU32(p) != 9)
    return false;
  uint32 rasterFormat = ReadU32(p + 72);
  uint32 d3dFormat = ReadU32(p + 76);
  int32 width = ReadU16(p + 80), height = ReadU16(p + 82);
  int32 depth = p[84];
  uint32 offset = 88;
  if (rasterFormat & 0x2000) // a palette of 256
    offset += 1024;
  else if (rasterFormat & 0x4000) // of 16
    offset += 64;
  if (offset + 4 > size)
    return false;
  uint32 dataSize = ReadU32(p + offset);
  const uint8 *pData = p + offset + 4;
  if (offset + 4 + dataSize > size || width < 16 || height < 16)
    return false;

  tex.Width = width;
  tex.Height = height;
  tex.Alpha.assign((size_t)width * height, 0);

  int32 dxt = 0;
  if (d3dFormat == 0x31545844) // 'DXT1'
    dxt = 1;
  else if (d3dFormat == 0x33545844 || d3dFormat == 0x32545844) // DXT3, DXT2
    dxt = 3;
  else if (d3dFormat == 0x35545844 || d3dFormat == 0x34545844) // DXT5, DXT4
    dxt = 5;

  if (dxt) {
    uint32 blockSize = dxt == 1 ? 8 : 16;
    uint32 need = ((width + 3) / 4) * ((height + 3) / 4) * blockSize;
    if (dataSize < need)
      return false;
    const uint8 *pBlock = pData;
    for (int32 by = 0; by < height; by += 4)
      for (int32 bx = 0; bx < width; bx += 4, pBlock += blockSize) {
        float a[16];
        DecodeDxtAlpha(pBlock, dxt, a);
        for (int32 i = 0; i < 16; i++) {
          int32 x = bx + (i & 3), y = by + (i >> 2);
          if (x < width && y < height)
            tex.Alpha[(size_t)y * width + x] = (uint8)(a[i] * 255.0f + 0.5f);
        }
      }
    return true;
  }

  if (depth == 32 && dataSize >= (uint32)(width * height * 4)) { // B, G, R, A
    for (int32 i = 0; i < width * height; i++)
      tex.Alpha[i] = pData[i * 4 + 3];
    return true;
  }
  if (depth == 16 && dataSize >= (uint32)(width * height * 2)) {
    for (int32 i = 0; i < width * height; i++) {
      uint16 c = ReadU16(pData + i * 2);
      if (d3dFormat == 26) // A4R4G4B4
        tex.Alpha[i] = (uint8)((c >> 12) * 17);
      else // A1R5G5B5
        tex.Alpha[i] = (c & 0x8000) ? 255 : 0;
    }
    return true;
  }
  if (depth == 8 && (rasterFormat & 0x2000) &&
      dataSize >= (uint32)(width * height)) {
    const uint8 *pPalette = p + 88; // R, G, B, A
    for (int32 i = 0; i < width * height; i++)
      tex.Alpha[i] = pPalette[pData[i] * 4 + 3];
    return true;
  }
  return false;
}

static std::vector<uint8> ReadGameFile(const char *pName) {
  std::vector<uint8> data;
  s_native fid = CFileMgr::OpenFile(pName, "rb");
  if (!fid)
    return data;
  int32 size = CFileMgr::GetTotalSize(fid);
  if (size > 0) {
    data.resize(size);
    if (CFileMgr::Read(fid, (char *)data.data(), size) != size)
      data.clear();
  }
  CFileMgr::CloseFile(fid);
  return data;
}

// the chunks of a RenderWare stream: type, size, version
static void ReadTextureDictionary(const std::vector<uint8> &file) {
  const uint8 *p = file.data();
  uint32 size = (uint32)file.size();
  if (size < 12 || ReadU32(p) != 0x16) // rwID_TEXDICTIONARY
    return;
  uint32 offset = 12;
  while (offset + 12 <= size) {
    uint32 type = ReadU32(p + offset), chunk = ReadU32(p + offset + 4);
    uint32 body = offset + 12;
    if (body + chunk > size)
      break;
    if (type == 0x15 && chunk >= 12 && ReadU32(p + body) == 1) { // its struct
      uint32 structSize = ReadU32(p + body + 4);
      const uint8 *pStruct = p + body + 12;
      if (12 + structSize <= chunk && structSize >= 40) {
        char name[33];
        memcpy(name, pStruct + 8, 32);
        name[32] = 0;
        int32 which = -1;
        if (!strcmp(name, "font2"))
          which = 0;
        else if (!strcmp(name, "font1"))
          which = 1;
        if (which >= 0 && DecodeTexture(pStruct, structSize, Textures[which])) {
          uint8 highest = 0;
          for (uint8 a : Textures[which].Alpha)
            highest = a > highest ? a : highest;
          float peak = highest / 255.0f;
          Textures[which].Peak = peak > 0.0f ? peak : 1.0f;
        } else if (which >= 0)
          PortLogWarn("fonts: fonts.txd's %s is in a format the tracer can't "
                      "read\n",
                      name);
      }
    }
    offset = body + chunk;
  }
}

// ---------------------------------------------------------------------------
// The tracer: a cell's alpha upscaled with Catmull-Rom's cubic (as Pillow's
// bicubic), cut at 50%, less its specks
// ---------------------------------------------------------------------------

struct TracedCell {
  bool8 Done;
  bool8 Empty;
  int32 GridW, GridH;         // the speck grid, FONT_TRACE_GRID points a texel
  std::vector<uint8> Removed; // the grid's points of islands left out
  float InkLeft, InkTop, InkRight, InkBottom; // texels, from the cell's corner
  float CapTop;                               // the ink's top row, in texels
  // the cell's alpha (0 to 1), the texture's pixels, smoothed for a face of
  // round letters (FONT_TRACE_SMOOTH), and the level the glyph is cut at
  std::vector<float> Src;
  int32 SrcW, SrcH;
  float PixelsPerTexel;
  float Cut;
};

static TracedCell Cells[2][256];

// the cell's corner and size in the texture's pixels, and its size in texels
static void CellRect(int32 texture, uint8 cell, float &x0, float &y0,
                     float &pxPerTexel, int32 &texelsH) {
  const FontTexture &tex = Textures[texture];
  pxPerTexel = tex.Width / 512.0f;
  int32 col = cell & 15, row = cell >> 4;
  x0 = col * 32 * pxPerTexel;
  y0 = row * tex.Height / 12.8f;
  texelsH = cell >= 192 ? 32 : 40;
}

static float CubicWeight(float t) {
  t = fabsf(t);
  if (t < 1.0f)
    return (1.5f * t - 2.5f) * t * t + 1.0f;
  if (t < 2.0f)
    return ((-0.5f * t + 2.5f) * t - 4.0f) * t + 2.0f;
  return 0.0f;
}

// the upscaled alpha at a point of the cell, in texels (outside it: none)
// the upscaled alpha at a point of the cell, in texels (outside it: none)
static float SampleCell(const TracedCell &tc, float u, float v) {
  float k = tc.PixelsPerTexel;
  float px = u * k - 0.5f, py = v * k - 0.5f;
  int32 bx = (int32)floorf(px), by = (int32)floorf(py);
  float sum = 0.0f;
  for (int32 j = by - 1; j <= by + 2; j++) {
    if (j < 0 || j >= tc.SrcH)
      continue;
    float wy = CubicWeight(py - j);
    const float *pRow = &tc.Src[(size_t)j * tc.SrcW];
    for (int32 i = bx - 1; i <= bx + 2; i++) {
      if (i < 0 || i >= tc.SrcW)
        continue;
      sum += pRow[i] * wy * CubicWeight(px - i);
    }
  }
  return sum;
}

static TracedCell &Trace(int32 texture, uint8 cell) {
  TracedCell &tc = Cells[texture][cell];
  if (tc.Done)
    return tc;
  tc.Done = true;
  tc.Empty = true;
  if (Textures[texture].Alpha.empty())
    return tc;
  float x0, y0, k;
  int32 texelsH;
  CellRect(texture, cell, x0, y0, k, texelsH);
  if (y0 + texelsH * k > Textures[texture].Height + 0.5f)
    return tc;

  // the cell's pixels: a [1 2 1] blur first for the faces of round letters
  // (font1's, font2's capitals: their contours are DXT3's 16 alpha levels,
  // wavy when cut), cut a little below half so that their weight is PC's; the
  // blackletter's spiky detail is kept as it is
  const FontTexture &tex = Textures[texture];
  bool smooth = texture == 1 || cell >= FONT_TRACE_SMOOTH_FROM;
  tc.PixelsPerTexel = k;
  tc.SrcW = (int32)(32 * k + 0.5f);
  tc.SrcH = (int32)(texelsH * k + 0.5f);
  int32 ix0 = (int32)(x0 + 0.5f), iy0 = (int32)(y0 + 0.5f);
  std::vector<float> raw((size_t)tc.SrcW * tc.SrcH, 0.0f);
  for (int32 j = 0; j < tc.SrcH; j++)
    for (int32 i = 0; i < tc.SrcW; i++)
      if (iy0 + j < tex.Height && ix0 + i < tex.Width)
        raw[(size_t)j * tc.SrcW + i] =
            tex.Alpha[(size_t)(iy0 + j) * tex.Width + ix0 + i] / 255.0f;
  if (smooth) {
    tc.Src.assign(raw.size(), 0.0f);
    for (int32 j = 0; j < tc.SrcH; j++)
      for (int32 i = 0; i < tc.SrcW; i++) {
        float sum = 0.0f;
        for (int32 dj = -1; dj <= 1; dj++)
          for (int32 di = -1; di <= 1; di++) {
            int32 x = i + di, y = j + dj;
            if (x >= 0 && y >= 0 && x < tc.SrcW && y < tc.SrcH)
              sum += raw[(size_t)y * tc.SrcW + x] * (2 - (di != 0)) *
                     (2 - (dj != 0));
          }
        tc.Src[(size_t)j * tc.SrcW + i] = sum / 16.0f;
      }
  } else
    tc.Src.swap(raw);
  tc.Cut = (smooth ? FONT_TRACE_SMOOTH_CUT : 0.5f) * tex.Peak;

  const int32 g = FONT_TRACE_GRID;
  tc.GridW = 32 * g;
  tc.GridH = texelsH * g;
  int32 n = tc.GridW * tc.GridH;
  std::vector<uint8> ink(n);
  for (int32 y = 0; y < tc.GridH; y++)
    for (int32 x = 0; x < tc.GridW; x++)
      ink[y * tc.GridW + x] =
          SampleCell(tc, (x + 0.5f) / g, (y + 0.5f) / g) > tc.Cut;

  // the islands: 8-connected, by flood fill
  std::vector<int32> label(n, 0), stack;
  tc.Removed.assign(n, 0);
  int32 labels = 0;
  float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
  for (int32 start = 0; start < n; start++) {
    if (!ink[start] || label[start])
      continue;
    labels++;
    std::vector<int32> members;
    bool edge = false;
    stack.push_back(start);
    label[start] = labels;
    while (!stack.empty()) {
      int32 i = stack.back();
      stack.pop_back();
      members.push_back(i);
      int32 x = i % tc.GridW, y = i / tc.GridW;
      if (x == 0 || y == 0 || x == tc.GridW - 1 || y == tc.GridH - 1)
        edge = true;
      for (int32 dy = -1; dy <= 1; dy++)
        for (int32 dx = -1; dx <= 1; dx++) {
          int32 nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= tc.GridW || ny >= tc.GridH)
            continue;
          int32 j = ny * tc.GridW + nx;
          if (ink[j] && !label[j]) {
            label[j] = labels;
            stack.push_back(j);
          }
        }
    }
    float area = (float)members.size() / (g * g);
    if (area < FONT_TRACE_MIN_ISLAND ||
        (edge && area < FONT_TRACE_EDGE_ISLAND)) {
      for (int32 i : members)
        tc.Removed[i] = 1;
    } else {
      for (int32 i : members) {
        float x = (float)(i % tc.GridW) / g, y = (float)(i / tc.GridW) / g;
        if (x < left)
          left = x;
        if (y < top)
          top = y;
        if (x > right)
          right = x;
        if (y > bottom)
          bottom = y;
      }
    }
  }
  if (right >= left) {
    tc.Empty = false;
    tc.CapTop = top;
    // the ink's box, with a texel round it for the cubic's soft edge
    tc.InkLeft = left - 1.0f > 0.0f ? left - 1.0f : 0.0f;
    tc.InkTop = top - 1.0f > 0.0f ? top - 1.0f : 0.0f;
    tc.InkRight =
        right + 1.0f + 1.0f / g < 32.0f ? right + 1.0f + 1.0f / g : 32.0f;
    tc.InkBottom = bottom + 1.0f + 1.0f / g < texelsH ? bottom + 1.0f + 1.0f / g
                                                      : (float)texelsH;
  }
  return tc;
}

// whether a point of the cell, in texels, is the traced glyph's
static bool TracedInk(int32 /*texture*/, uint8 /*cell*/, const TracedCell &tc,
                      float u, float v) {
  if (SampleCell(tc, u, v) <= tc.Cut)
    return false;
  int32 gx = (int32)(u * FONT_TRACE_GRID), gy = (int32)(v * FONT_TRACE_GRID);
  if (gx < 0 || gy < 0 || gx >= tc.GridW || gy >= tc.GridH)
    return false;
  return !tc.Removed[gy * tc.GridW + gx];
}

// ---------------------------------------------------------------------------
// The base fonts
// ---------------------------------------------------------------------------

struct BaseFont {
  const char *File; // FontFileSpec's
  uint32 First;     // FontFileSpec's
  uint32 Last;      // FontFileSpec's
  FT_Face Face;
  std::vector<uint8> Data; // FreeType reads the face from it
  float EmTexels;          // the em, in texels down
  float StretchX;          // fitted to fonts.dat's widths
};

struct FaceState {
  BaseFont Fonts[FONT_MAX_BASE_FONTS];
  int32 NumFonts;
  // CellsFromFonts: each cell's character (0: none), the first code point
  // CFont maps to it; all 0 without the face's first font (the cells are then
  // traced, as fonts\ hasn't the font they're drawn from)
  uint32 CellCodepoint[256];
};

static FT_Library Library;
static std::unordered_map<uint32, float> Advances; // VectorAdvance's
static FaceState Faces[NUM_FONT_FACES];
static bool8 Initialised;

static uint32 FaceCase(int32 face, uint32 cp) {
  if (!FaceSpecs[face].UpperCase)
    return cp;
  return CFont::UpperCaseCodepoint(cp);
}

static void SetVariation(FT_Face face, float weight, float width) {
  FT_MM_Var *pVar;
  if ((!weight && !width) || FT_Get_MM_Var(face, &pVar))
    return;
  FT_Fixed coords[16];
  FT_UInt axes = pVar->num_axis < 16 ? pVar->num_axis : 16;
  for (FT_UInt i = 0; i < axes; i++) {
    coords[i] = pVar->axis[i].def;
    float want = 0.0f;
    if (pVar->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't'))
      want = weight;
    else if (pVar->axis[i].tag == FT_MAKE_TAG('w', 'd', 't', 'h'))
      want = width;
    if (want) {
      FT_Fixed v = (FT_Fixed)(want * 65536.0f);
      if (v < pVar->axis[i].minimum)
        v = pVar->axis[i].minimum;
      if (v > pVar->axis[i].maximum)
        v = pVar->axis[i].maximum;
      coords[i] = v;
    }
  }
  FT_Set_Var_Design_Coordinates(face, axes, coords);
  FT_Done_MM_Var(Library, pVar);
}

// a glyph's top (above the baseline) and advance in font units
static bool OutlineMetrics(FT_Face face, uint32 cp, float &top,
                           float &advance) {
  FT_UInt index = FT_Get_Char_Index(face, cp);
  if (!index ||
      FT_Load_Glyph(face, index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING))
    return false;
  top = (float)face->glyph->metrics.horiBearingY;
  advance = (float)face->glyph->metrics.horiAdvance;
  return true;
}

static void LoadBaseFonts(int32 face) {
  const FontFaceSpec &spec = FaceSpecs[face];
  FaceState &state = Faces[face];
  state.NumFonts = 0;

  // the traced cap height: the measure character's ink above the baseline
  int32 cell = CFont::CellForCodepoint(face, (uint8)spec.CapChar);
  if (cell < 0)
    return;
  TracedCell &cap = Trace(spec.Texture, (uint8)cell);
  if (cap.Empty)
    return;
  float capTexels = spec.Baseline - cap.CapTop;

  for (int32 f = 0; f < FONT_MAX_BASE_FONTS && spec.Fonts[f].File; f++) {
    char path[64];
    sprintf(path, "FONTS\\%s", spec.Fonts[f].File);
    BaseFont &font = state.Fonts[state.NumFonts];
    font.File = spec.Fonts[f].File;
    font.First = spec.Fonts[f].First;
    font.Last = spec.Fonts[f].Last;
    font.Data = ReadGameFile(path);
    if (font.Data.empty() ||
        FT_New_Memory_Face(Library, font.Data.data(), (FT_Long)font.Data.size(),
                           0, &font.Face)) {
      PortLogWarn("fonts: no %s (fonts\\ beside the game's data): characters "
                  "fonts.txd hasn't won't be drawn\n",
                  spec.Fonts[f].File);
      font.Data.clear();
      font.Face = nullptr;
      continue;
    }
    SetVariation(font.Face, spec.Fonts[f].Weight, spec.Fonts[f].Width);

    float top;
    float advance;
    if (!OutlineMetrics(font.Face, FaceCase(face, (uint8)spec.CapChar), top,
                        advance) ||
        top <= 0) {
      FT_Done_Face(font.Face);
      font.Face = nullptr;
      continue;
    }
    float unitsPerEm = font.Face->units_per_EM;
    font.EmTexels = capTexels * unitsPerEm / (float)top;

    // fonts.dat's widths: the stretch that fits the letters' and digits'
    // advances to them best (least squares)
    float num = 0.0f, den = 0.0f;
    for (const char *p = FitCharacters; *p; p++) {
      int32 c = CFont::CellForCodepoint(face, (uint8)*p);
      if (c < 0 ||
          !OutlineMetrics(font.Face, FaceCase(face, (uint8)*p), top, advance))
        continue;
      float a = advance / unitsPerEm * font.EmTexels;
      num += a * CFont::CellWidth(face, (uint8)c);
      den += a * a;
    }
    font.StretchX = den > 0.0f ? num / den : 1.0f;
    PortLogInfo("fonts: face %d: %s, em %.2f texels, stretch %.3f\n", face,
                spec.Fonts[f].File, font.EmTexels, font.StretchX);
    state.NumFonts++;
  }

  // the cells' characters, for CellsFromFonts: Latin-1's, as CFont maps them
  // (the first code point a cell has: ASCII's before foreign_table's)
  memset(state.CellCodepoint, 0, sizeof(state.CellCodepoint));
  if (spec.CellsFromFonts && state.NumFonts > 0 &&
      state.Fonts[0].File == spec.Fonts[0].File)
    for (uint32 cp = 0xFF; cp >= ' '; cp--) {
      int32 c = CFont::CellForCodepoint(face, cp);
      if (c > 0 && c < 256)
        state.CellCodepoint[c] = cp;
    }
}

// the first of the face's base fonts with the character
static BaseFont *FontFor(int32 face, uint32 cp, FT_UInt &index) {
  FaceState &state = Faces[face];
  cp = FaceCase(face, cp);
  for (int32 f = 0; f < state.NumFonts; f++) {
    const BaseFont &font = state.Fonts[f];
    if (font.Last && (cp < font.First || cp > font.Last))
      continue;
    index = FT_Get_Char_Index(state.Fonts[f].Face, cp);
    if (index)
      return &state.Fonts[f];
  }
  return nullptr;
}

// CellsFromFonts: the character a cell is drawn from a base font as (0: the
// cell's traced). Letters, digits and the punctuation PC's cells draw as
// themselves: the others (BANK's ']' is the wanted star, its '(' a '[', its
// '*' a '&') stay fonts.txd's
static uint32 CellFromFonts(int32 face, uint8 cell) {
  if (!FaceSpecs[face].CellsFromFonts)
    return 0;
  uint32 cp = Faces[face].CellCodepoint[cell];
  if ((cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') ||
      (cp >= 'a' && cp <= 'z') || (cp && strchr("!\"$%',-./:;<=>", (int)cp)))
    return cp;
  return 0;
}

// PC's accented letters (CellsFromFonts): composed of the first base font's
// letter and an accent of its own, sized and placed as PC's
enum {
  MARK_NONE,
  MARK_GRAVE,
  MARK_ACUTE, // the grave mirrored: Beckett has no acute
  MARK_CIRCUMFLEX,
  MARK_TILDE,
  MARK_DIAERESIS, // two of its periods: Beckett has no diaeresis
  MARK_CEDILLA    // PC's, traced: Beckett has none
};

// Latin-1's letters 0xC0 to 0xFF: their letter and accent (0: none)
static const char Latin1Letters[64] = {
    'A', 'A', 'A', 'A', 'A', 0,   0,   'C', 'E', 'E', 'E', 'E', 'I',
    'I', 'I', 'I', 0,   'N', 'O', 'O', 'O', 'O', 'O', 0,   0,   'U',
    'U', 'U', 'U', 'Y', 0,   0,   'a', 'a', 'a', 'a', 'a', 0,   0,
    'c', 'e', 'e', 'e', 'e', 'i', 'i', 'i', 'i', 0,   'n', 'o', 'o',
    'o', 'o', 'o', 0,   0,   'u', 'u', 'u', 'u', 'y', 0,   'y'};
static const uint8 Latin1Marks[32] = {
    MARK_GRAVE,      MARK_ACUTE, MARK_CIRCUMFLEX, MARK_TILDE,
    MARK_DIAERESIS,  MARK_NONE,  MARK_NONE,       MARK_CEDILLA,
    MARK_GRAVE,      MARK_ACUTE, MARK_CIRCUMFLEX, MARK_DIAERESIS,
    MARK_GRAVE,      MARK_ACUTE, MARK_CIRCUMFLEX, MARK_DIAERESIS,
    MARK_NONE,       MARK_TILDE, MARK_GRAVE,      MARK_ACUTE,
    MARK_CIRCUMFLEX, MARK_TILDE, MARK_DIAERESIS,  MARK_NONE,
    MARK_NONE,       MARK_GRAVE, MARK_ACUTE,      MARK_CIRCUMFLEX,
    MARK_DIAERESIS,  MARK_ACUTE, MARK_NONE,       MARK_NONE};

// the cell's letter and accent, when it's composed (0: it isn't)
static uint32 CellComposed(int32 face, uint8 cell, int32 &mark) {
  if (!FaceSpecs[face].CellsFromFonts)
    return 0;
  uint32 cp = Faces[face].CellCodepoint[cell];
  if (cp < 0xC0 || cp > 0xFF)
    return 0;
  uint32 letter = (uint8)Latin1Letters[cp - 0xC0];
  // ÿ's diaeresis is the last of the lower case's marks, as Ý's acute
  mark = cp == 0xFF ? MARK_DIAERESIS : Latin1Marks[(cp - 0xC0) & 31];
  if (!letter || mark == MARK_NONE || CFont::CellForCodepoint(face, letter) < 0)
    return 0;
  return letter;
}

// ---------------------------------------------------------------------------
// The atlas
// ---------------------------------------------------------------------------

struct AtlasPage {
  RwRaster *pRaster;
  std::vector<uint8> Coverage; // FONT_PAGE_SIZE squared
  int32 ShelfX, ShelfY, ShelfH;
  bool8 Dirty;
};

static AtlasPage Pages[FONT_MAX_PAGES];
static int32 NumPages;
static bool8 AtlasFull;

struct GlyphKeyHash {
  size_t operator()(uint64 k) const { return (size_t)(k ^ (k >> 29)); }
};
static std::unordered_map<uint64, CFontGlyph, GlyphKeyHash> Glyphs;

static bool NewPage() {
  if (NumPages == FONT_MAX_PAGES)
    return false;
  AtlasPage &page = Pages[NumPages];
  if (!page.pRaster) {
    page.pRaster = RwRasterCreate(FONT_PAGE_SIZE, FONT_PAGE_SIZE, 32,
                                  rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
    if (!page.pRaster)
      return false;
  }
  page.Coverage.assign((size_t)FONT_PAGE_SIZE * FONT_PAGE_SIZE, 0);
  page.ShelfX = page.ShelfY = page.ShelfH = 0;
  page.Dirty = true;
  NumPages++;
  return true;
}

// room for a w x h bitmap (with a pixel round it): its page and corner
static bool Allocate(int32 w, int32 h, int32 &page, int32 &x, int32 &y) {
  w += 2;
  h += 2;
  if (w > FONT_PAGE_SIZE || h > FONT_PAGE_SIZE)
    return false;
  for (int32 attempt = 0; attempt < 2; attempt++) {
    if (NumPages > 0) {
      AtlasPage &p = Pages[NumPages - 1];
      if (p.ShelfX + w > FONT_PAGE_SIZE) {
        p.ShelfY += p.ShelfH;
        p.ShelfX = 0;
        p.ShelfH = 0;
      }
      if (p.ShelfY + h <= FONT_PAGE_SIZE) {
        page = NumPages - 1;
        x = p.ShelfX + 1;
        y = p.ShelfY + 1;
        p.ShelfX += w;
        if (h > p.ShelfH)
          p.ShelfH = h;
        return true;
      }
    }
    if (!NewPage()) {
      AtlasFull = true;
      return false;
    }
  }
  return false;
}

static void ClearAtlas() {
  Glyphs.clear();
  NumPages = 0;
  AtlasFull = false;
}

static float SizeStep(float pixels) {
  if (pixels < FONT_MIN_PIXELS)
    pixels = FONT_MIN_PIXELS;
  if (pixels > FONT_MAX_PIXELS)
    pixels = FONT_MAX_PIXELS;
  float step = ceilf(log2f(pixels) * FONT_SIZE_STEPS - 0.01f);
  return exp2f(step / FONT_SIZE_STEPS);
}

static int32 SizeIndex(float pixels) {
  return (int32)(log2f(pixels) * FONT_SIZE_STEPS + 64.5f);
}

// a bitmap into the atlas, as the glyph's quad
static bool Place(const uint8 *pBitmap, int32 w, int32 h, int32 pitch,
                  CFontGlyph &glyph) {
  int32 page, x, y;
  if (!Allocate(w, h, page, x, y))
    return false;
  AtlasPage &p = Pages[page];
  for (int32 j = 0; j < h; j++)
    memcpy(&p.Coverage[(size_t)(y + j) * FONT_PAGE_SIZE + x],
           pBitmap + (size_t)j * pitch, w);
  p.Dirty = true;
  glyph.Page = (uint8)page;
  glyph.U0 = (float)x / FONT_PAGE_SIZE;
  glyph.V0 = (float)y / FONT_PAGE_SIZE;
  glyph.U1 = (float)(x + w) / FONT_PAGE_SIZE;
  glyph.V1 = (float)(y + h) / FONT_PAGE_SIZE;
  return true;
}

// the outline being rasterised (CFontGlyphs::Get): its radii in the bitmap's
// pixels, 0 for the glyph itself
static float OutlineRadiusX, OutlineRadiusY;

// a glyph's bitmap into the atlas: or, for an outline, the bitmap dilated by
// the outline's radii first (the greatest coverage within an ellipse of them,
// its edge anti-aliased), as opaque as the drop colour is, the glyph's quad
// grown by them
static bool Emit(const uint8 *pBitmap, int32 w, int32 h, int32 pitch, float pxX,
                 float pxY, float peak, CFontGlyph &glyph) {
  if (OutlineRadiusX <= 0.0f || OutlineRadiusY <= 0.0f)
    return Place(pBitmap, w, h, pitch, glyph);
  float rx = OutlineRadiusX, ry = OutlineRadiusY, r = (rx + ry) * 0.5f;
  int32 kx = (int32)ceilf(rx), ky = (int32)ceilf(ry);
  int32 padX = kx + 1, padY = ky + 1;
  int32 W = w + 2 * padX, H = h + 2 * padY;
  // the disc's weights, once
  std::vector<float> disc((size_t)(2 * kx + 1) * (2 * ky + 1));
  for (int32 dy = -ky; dy <= ky; dy++)
    for (int32 dx = -kx; dx <= kx; dx++) {
      float e = sqrtf((dx / rx) * (dx / rx) + (dy / ry) * (dy / ry));
      float weight = (1.0f - e) * r + 0.5f;
      disc[(size_t)(dy + ky) * (2 * kx + 1) + dx + kx] =
          weight < 0.0f ? 0.0f : (weight > 1.0f ? 1.0f : weight);
    }
  std::vector<float> out((size_t)W * H, 0.0f);
  for (int32 j = 0; j < h; j++)
    for (int32 i = 0; i < w; i++) {
      float v = pBitmap[(size_t)j * pitch + i];
      if (v <= 0.0f)
        continue;
      for (int32 dy = -ky; dy <= ky; dy++) {
        float *pOut = &out[(size_t)(j + padY + dy) * W + i + padX - kx];
        const float *pDisc = &disc[(size_t)(dy + ky) * (2 * kx + 1)];
        for (int32 dx = 0; dx <= 2 * kx; dx++) {
          float c = v * pDisc[dx];
          if (c > pOut[dx])
            pOut[dx] = c;
        }
      }
    }
  // the glyph's own see-through (FontTexture::Peak) isn't the outline's: PC's
  // eight copies of the string covered each other
  std::vector<uint8> bitmap((size_t)W * H);
  for (size_t n = 0; n < out.size(); n++) {
    float v = out[n] / peak;
    bitmap[n] = (uint8)(v > 255.0f ? 255.0f : v + 0.5f);
  }
  glyph.Left -= padX / pxX;
  glyph.Right += padX / pxX;
  glyph.Top -= padY / pxY;
  glyph.Bottom += padY / pxY;
  return Place(bitmap.data(), W, H, W, glyph);
}

// offsetX: texels the glyph is moved across (a cell's, centred in its width)
static bool RasteriseVector(int32 face, uint32 cp, float pxX, float pxY,
                            CFontGlyph &glyph, float offsetX = 0.0f);

// PC's accent of a composed cell: its box in texels from the cell's corner,
// the accented cell's ink above its letter's top (the islands wholly above it,
// or else the rows above it). False when there's none
static bool PcMarkBox(int32 texture, uint8 cell, uint8 letterCell,
                      float box[4]) {
  const TracedCell &acc = Trace(texture, cell);
  const TracedCell &let = Trace(texture, letterCell);
  if (acc.Empty || let.Empty || acc.SrcW != let.SrcW)
    return false;
  float peak = Textures[texture].Peak, k = acc.PixelsPerTexel;
  int32 w = acc.SrcW, h = acc.SrcH < let.SrcH ? acc.SrcH : let.SrcH;
  int32 top = h;
  for (int32 j = 0; j < h && top == h; j++)
    for (int32 i = 0; i < w; i++)
      if (let.Src[(size_t)j * w + i] > 0.5f * peak) {
        top = j;
        break;
      }
  // the islands (8-connected) of the accented cell's ink
  std::vector<int32> label((size_t)w * h, 0), stack;
  std::vector<uint8> keep((size_t)w * h, 0);
  int32 labels = 0;
  bool any = false;
  for (int32 start = 0; start < w * h; start++) {
    if (acc.Src[start] <= 0.3f * peak || label[start])
      continue;
    std::vector<int32> members;
    int32 bottom = 0;
    label[start] = ++labels;
    stack.push_back(start);
    while (!stack.empty()) {
      int32 n = stack.back();
      stack.pop_back();
      members.push_back(n);
      int32 x = n % w, y = n / w;
      if (y > bottom)
        bottom = y;
      for (int32 dy = -1; dy <= 1; dy++)
        for (int32 dx = -1; dx <= 1; dx++) {
          int32 nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= w || ny >= h)
            continue;
          int32 m = ny * w + nx;
          if (acc.Src[m] > 0.3f * peak && !label[m]) {
            label[m] = labels;
            stack.push_back(m);
          }
        }
    }
    if (bottom < top + k) {
      for (int32 n : members)
        keep[n] = 1;
      any = true;
    }
  }
  if (!any)
    for (int32 j = 0; j < top; j++)
      for (int32 i = 0; i < w; i++)
        if (acc.Src[(size_t)j * w + i] > 0.3f * peak)
          keep[(size_t)j * w + i] = any = true;
  if (!any)
    return false;
  int32 x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (int32 pass = 0; pass < 2 && x1 < 0; pass++)
    for (int32 n = 0; n < w * h; n++)
      if (keep[n] && (pass || acc.Src[n] > 0.5f * peak)) {
        int32 x = n % w, y = n / w;
        x0 = x < x0 ? x : x0;
        y0 = y < y0 ? y : y0;
        x1 = x > x1 ? x : x1;
        y1 = y > y1 ? y : y1;
      }
  box[0] = x0 / k;
  box[1] = y0 / k;
  box[2] = (x1 + 1) / k;
  box[3] = (y1 + 1) / k;
  return true;
}

// a composed glyph's pixels: a canvas round the cell, in pixels from its
// corner (OriginX, OriginY: the canvas's corner)
struct ComposeCanvas {
  int32 OriginX, OriginY, W, H;
  std::vector<uint8> Pixels, Layer;
};

// the font's glyph (its outline, at the font's size) into the canvas, by max;
// the outline is moved and scaled (in pixels, y up from the canvas's bottom)
static void ComposeOutline(ComposeCanvas &canvas, FT_Outline &outline) {
  std::fill(canvas.Layer.begin(), canvas.Layer.end(), 0);
  FT_Bitmap bitmap;
  memset(&bitmap, 0, sizeof(bitmap));
  bitmap.rows = canvas.H;
  bitmap.width = canvas.W;
  bitmap.pitch = canvas.W;
  bitmap.buffer = canvas.Layer.data();
  bitmap.num_grays = 256;
  bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
  FT_Outline_Get_Bitmap(Library, &outline, &bitmap);
}

static void ComposeMerge(ComposeCanvas &canvas) {
  for (size_t n = 0; n < canvas.Pixels.size(); n++)
    if (canvas.Layer[n] > canvas.Pixels[n])
      canvas.Pixels[n] = canvas.Layer[n];
}

// an accent glyph of the font, its ink box filling the box (canvas pixels, y
// down), mirrored across for MARK_ACUTE
static void ComposeMark(ComposeCanvas &canvas, BaseFont &font, uint32 cp,
                        float x0, float y0, float x1, float y1, bool mirror) {
  FT_UInt index = FT_Get_Char_Index(font.Face, cp);
  if (!index || FT_Load_Glyph(font.Face, index, FT_LOAD_NO_HINTING) ||
      font.Face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
    return;
  FT_Outline &outline = font.Face->glyph->outline;
  FT_BBox cbox;
  FT_Outline_Get_CBox(&outline, &cbox);
  if (cbox.xMax <= cbox.xMin || cbox.yMax <= cbox.yMin)
    return;
  FT_Outline_Translate(&outline, -cbox.xMin, -cbox.yMax);
  FT_Matrix m;
  float sx = (x1 - x0) * 64.0f / (float)(cbox.xMax - cbox.xMin);
  float sy = (y1 - y0) * 64.0f / (float)(cbox.yMax - cbox.yMin);
  m.xx = (FT_Fixed)((mirror ? -sx : sx) * 65536.0f);
  m.xy = 0;
  m.yx = 0;
  m.yy = (FT_Fixed)(sy * 65536.0f);
  FT_Outline_Transform(&outline, &m);
  FT_Outline_Translate(&outline, (FT_Pos)((mirror ? x1 : x0) * 64.0f),
                       (FT_Pos)((canvas.H - y0) * 64.0f));
  ComposeOutline(canvas, outline);
  ComposeMerge(canvas);
}

// a composed cell (CellComposed): the first base font's letter centred in
// fonts.dat's width, as an ASCII cell, and its accent, PC's size and height,
// centred over the letter's body; the cedilla PC's, traced
static bool RasteriseComposed(int32 face, uint8 cell, uint32 letter, int32 mark,
                              float pxX, float pxY, CFontGlyph &glyph) {
  const FontFaceSpec &spec = FaceSpecs[face];
  int32 texture = spec.Texture;
  BaseFont &font = Faces[face].Fonts[0];
  float box[4];
  // the letter's top is measured on its cell, an i's on a u's (its dot aside)
  int32 letterCell =
      CFont::CellForCodepoint(face, letter == 'i' ? 'u' : letter);
  if (letterCell < 0 || (mark != MARK_CEDILLA &&
                         !PcMarkBox(texture, cell, (uint8)letterCell, box)))
    return false;

  ComposeCanvas canvas;
  canvas.OriginX = (int32)floorf(-12.0f * pxX);
  canvas.OriginY = (int32)floorf(-4.0f * pxY);
  canvas.W = (int32)ceilf(56.0f * pxX);
  canvas.H = (int32)ceilf(48.0f * pxY);
  canvas.Pixels.assign((size_t)canvas.W * canvas.H, 0);
  canvas.Layer.assign((size_t)canvas.W * canvas.H, 0);

  // the letter, at its size and place as RasteriseVector draws it (its
  // advance first: VectorAdvance loads the glyph unscaled)
  float offsetX = (CFont::CellWidth(face, cell) -
                   CFontGlyphs::VectorAdvance(face, letter)) *
                  0.5f;
  float emW = font.EmTexels * font.StretchX * pxX, emH = font.EmTexels * pxY;
  FT_Set_Char_Size(font.Face, (FT_F26Dot6)(emW * 64.0f),
                   (FT_F26Dot6)(emH * 64.0f), 72, 72);
  FT_UInt index = FT_Get_Char_Index(font.Face, letter);
  if (!index || FT_Load_Glyph(font.Face, index, FT_LOAD_NO_HINTING) ||
      font.Face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
    return false;
  FT_Outline_Translate(
      &font.Face->glyph->outline,
      (FT_Pos)((offsetX * pxX - canvas.OriginX) * 64.0f),
      (FT_Pos)((canvas.H - (spec.Baseline * pxY - canvas.OriginY)) * 64.0f));
  ComposeOutline(canvas, font.Face->glyph->outline);
  // an i loses its dot, above the x-height (Beckett's x's top)
  if (letter == 'i') {
    float top, advance;
    if (OutlineMetrics(font.Face, 'x', top, advance)) {
      float xTop =
          spec.Baseline - top / font.Face->units_per_EM * font.EmTexels - 0.6f;
      int32 rows = (int32)(xTop * pxY) - canvas.OriginY;
      for (int32 j = 0; j < rows && j < canvas.H; j++)
        memset(&canvas.Layer[(size_t)j * canvas.W], 0, canvas.W);
    }
  }
  ComposeMerge(canvas);

  if (mark == MARK_CEDILLA) {
    // PC's cedilla: the accented cell's traced ink below the baseline
    TracedCell &tc = Trace(texture, cell);
    int32 sx = (int32)ceilf(8.0f / pxX), sy = (int32)ceilf(8.0f / pxY);
    sx = sx < 2 ? 2 : (sx > 16 ? 16 : sx);
    sy = sy < 2 ? 2 : (sy > 16 ? 16 : sy);
    int32 j0 = (int32)floorf((spec.Baseline + 1.0f) * pxY) - canvas.OriginY;
    int32 j1 = (int32)ceilf(tc.InkBottom * pxY) - canvas.OriginY;
    int32 i0 = (int32)floorf(tc.InkLeft * pxX) - canvas.OriginX;
    int32 i1 = (int32)ceilf(tc.InkRight * pxX) - canvas.OriginX;
    for (int32 j = j0 < 0 ? 0 : j0; j < j1 && j < canvas.H; j++)
      for (int32 i = i0 < 0 ? 0 : i0; i < i1 && i < canvas.W; i++) {
        int32 hits = 0;
        for (int32 b = 0; b < sy; b++) {
          float v = (canvas.OriginY + j + (b + 0.5f) / sy) / pxY;
          if (v < spec.Baseline + 1.0f)
            continue;
          for (int32 a = 0; a < sx; a++)
            hits += TracedInk(texture, cell, tc,
                              (canvas.OriginX + i + (a + 0.5f) / sx) / pxX, v);
        }
        uint8 c = (uint8)(hits * 255.0f / (sx * sy) + 0.5f);
        uint8 &pixel = canvas.Pixels[(size_t)j * canvas.W + i];
        if (c > pixel)
          pixel = c;
      }
  } else {
    // the accent centred over the letter's body: its ink between the
    // x-height and a little above the baseline (a capital's swashes aside)
    int32 j0 = (int32)(22.0f * pxY) - canvas.OriginY;
    int32 j1 = (int32)(31.0f * pxY) - canvas.OriginY;
    int32 left = canvas.W, right = -1;
    for (int32 j = j0 < 0 ? 0 : j0; j < j1 && j < canvas.H; j++)
      for (int32 i = 0; i < canvas.W; i++)
        if (canvas.Pixels[(size_t)j * canvas.W + i] > 127) {
          left = i < left ? i : left;
          right = i > right ? i : right;
        }
    float centre = right >= left
                       ? (left + right + 1) * 0.5f
                       : ((box[0] + box[2]) * 0.5f * pxX - canvas.OriginX);
    float halfW = (box[2] - box[0]) * pxX * 0.5f;
    float x0 = centre - halfW, x1 = centre + halfW;
    float y0 = box[1] * pxY - canvas.OriginY,
          y1 = box[3] * pxY - canvas.OriginY;
    switch (mark) {
    case MARK_GRAVE:
      ComposeMark(canvas, font, '`', x0, y0, x1, y1, false);
      break;
    case MARK_ACUTE:
      ComposeMark(canvas, font, '`', x0, y0, x1, y1, true);
      break;
    case MARK_CIRCUMFLEX:
      ComposeMark(canvas, font, '^', x0, y0, x1, y1, false);
      break;
    case MARK_TILDE:
      ComposeMark(canvas, font, '~', x0, y0, x1, y1, false);
      break;
    case MARK_DIAERESIS: {
      // two periods, each a third of the box's width
      float dot = (x1 - x0) / 3.0f;
      ComposeMark(canvas, font, '.', x0, y0, x0 + dot, y1, false);
      ComposeMark(canvas, font, '.', x1 - dot, y0, x1, y1, false);
      break;
    }
    default:
      break;
    }
  }

  // the canvas's ink, as the glyph
  int32 cx0 = canvas.W, cy0 = canvas.H, cx1 = -1, cy1 = -1;
  for (int32 j = 0; j < canvas.H; j++)
    for (int32 i = 0; i < canvas.W; i++)
      if (canvas.Pixels[(size_t)j * canvas.W + i]) {
        cx0 = i < cx0 ? i : cx0;
        cy0 = j < cy0 ? j : cy0;
        cx1 = i > cx1 ? i : cx1;
        cy1 = j > cy1 ? j : cy1;
      }
  if (cx1 < 0) {
    glyph.Empty = true;
    return true;
  }
  int32 w = cx1 - cx0 + 1, h = cy1 - cy0 + 1;
  float peak = Textures[texture].Peak;
  std::vector<uint8> bitmap((size_t)w * h);
  for (int32 j = 0; j < h; j++)
    for (int32 i = 0; i < w; i++)
      bitmap[(size_t)j * w + i] =
          (uint8)(canvas.Pixels[(size_t)(cy0 + j) * canvas.W + cx0 + i] * peak +
                  0.5f);
  glyph.Left = (canvas.OriginX + cx0) / pxX;
  glyph.Right = (canvas.OriginX + cx1 + 1) / pxX;
  glyph.Top = (canvas.OriginY + cy0) / pxY;
  glyph.Bottom = (canvas.OriginY + cy1 + 1) / pxY;
  glyph.Empty = false;
  return Emit(bitmap.data(), w, h, w, pxX, pxY, peak, glyph);
}

static bool RasteriseTraced(int32 face, uint8 cell, float pxX, float pxY,
                            CFontGlyph &glyph) {
  // a cell drawn from a base font (CellsFromFonts): its glyph centred in
  // fonts.dat's width, so that the text's layout is PC's
  uint32 cp = CellFromFonts(face, cell);
  FT_UInt index;
  if (cp && FontFor(face, cp, index))
    return RasteriseVector(
        face, cp, pxX, pxY, glyph,
        (CFont::CellWidth(face, cell) - CFontGlyphs::VectorAdvance(face, cp)) *
            0.5f);
  int32 mark;
  uint32 letter = CellComposed(face, cell, mark);
  if (letter && RasteriseComposed(face, cell, letter, mark, pxX, pxY, glyph))
    return true;
  int32 texture = FaceSpecs[face].Texture;
  TracedCell &tc = Trace(texture, cell);
  if (tc.Empty) {
    glyph.Empty = true;
    return true;
  }
  int32 x0 = (int32)floorf(tc.InkLeft * pxX),
        x1 = (int32)ceilf(tc.InkRight * pxX);
  int32 y0 = (int32)floorf(tc.InkTop * pxY),
        y1 = (int32)ceilf(tc.InkBottom * pxY);
  int32 w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0) {
    glyph.Empty = true;
    return true;
  }
  // samples a pixel across: about eight a texel, at least two a pixel
  int32 sx = (int32)ceilf(8.0f / pxX), sy = (int32)ceilf(8.0f / pxY);
  sx = sx < 2 ? 2 : (sx > 16 ? 16 : sx);
  sy = sy < 2 ? 2 : (sy > 16 ? 16 : sy);
  std::vector<uint8> bitmap((size_t)w * h);
  for (int32 j = 0; j < h; j++)
    for (int32 i = 0; i < w; i++) {
      int32 hits = 0;
      for (int32 b = 0; b < sy; b++) {
        float v = (y0 + j + (b + 0.5f) / sy) / pxY;
        for (int32 a = 0; a < sx; a++) {
          float u = (x0 + i + (a + 0.5f) / sx) / pxX;
          hits += TracedInk(texture, cell, tc, u, v);
        }
      }
      bitmap[(size_t)j * w + i] =
          (uint8)(hits * 255.0f * Textures[texture].Peak / (sx * sy) + 0.5f);
    }
  glyph.Left = x0 / pxX;
  glyph.Right = x1 / pxX;
  glyph.Top = y0 / pxY;
  glyph.Bottom = y1 / pxY;
  glyph.Empty = false;
  return Emit(bitmap.data(), w, h, w, pxX, pxY, Textures[texture].Peak, glyph);
}

static bool RasteriseVector(int32 face, uint32 cp, float pxX, float pxY,
                            CFontGlyph &glyph, float offsetX) {
  FT_UInt index;
  BaseFont *pFont = FontFor(face, cp, index);
  if (!pFont) {
    glyph.Empty = true;
    return true;
  }
  float emW = pFont->EmTexels * pFont->StretchX * pxX;
  float emH = pFont->EmTexels * pxY;
  FT_Set_Char_Size(pFont->Face, (FT_F26Dot6)(emW * 64.0f),
                   (FT_F26Dot6)(emH * 64.0f), 72, 72);
  if (FT_Load_Glyph(pFont->Face, index, FT_LOAD_NO_HINTING | FT_LOAD_RENDER) ||
      pFont->Face->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) {
    glyph.Empty = true;
    return true;
  }
  FT_GlyphSlot slot = pFont->Face->glyph;
  int32 w = slot->bitmap.width, h = slot->bitmap.rows;
  if (w <= 0 || h <= 0) {
    glyph.Empty = true;
    return true;
  }
  float baseline = FaceSpecs[face].Baseline;
  glyph.Left = slot->bitmap_left / pxX + offsetX;
  glyph.Right = (slot->bitmap_left + w) / pxX + offsetX;
  glyph.Top = baseline - slot->bitmap_top / pxY;
  glyph.Bottom = baseline + (h - slot->bitmap_top) / pxY;
  glyph.Empty = false;
  // as opaque as the face's traced glyphs (FontTexture::Peak)
  float peak = Textures[FaceSpecs[face].Texture].Peak;
  if (peak <= 0.0f)
    peak = 1.0f;
  std::vector<uint8> bitmap((size_t)w * h);
  for (int32 j = 0; j < h; j++)
    for (int32 i = 0; i < w; i++)
      bitmap[(size_t)j * w + i] =
          (uint8)(slot->bitmap.buffer[j * slot->bitmap.pitch + i] * peak +
                  0.5f);
  return Emit(bitmap.data(), w, h, w, pxX, pxY, peak, glyph);
}

// ---------------------------------------------------------------------------

bool CFontGlyphs::Initialise() {
  if (Initialised)
    return true;
  CFileMgr::SetDir("");
  std::vector<uint8> txd = ReadGameFile("MODELS\\FONTS.TXD");
  ReadTextureDictionary(txd);
  if (Textures[0].Alpha.empty() || Textures[1].Alpha.empty())
    PortLogWarn("fonts: no font1 or font2 in models\\fonts.txd: its "
                "characters won't be drawn\n");

  if (FT_Init_FreeType(&Library)) {
    Library = nullptr;
    PortLogWarn("fonts: FreeType didn't start\n");
  } else {
    for (int32 face = 0; face < NUM_FONT_FACES; face++)
      LoadBaseFonts(face);
  }
  Initialised = true;
  return true;
}

void CFontGlyphs::Shutdown() {
  if (!Initialised)
    return;
  ClearAtlas();
  for (int32 i = 0; i < FONT_MAX_PAGES; i++) {
    if (Pages[i].pRaster)
      RwRasterDestroy(Pages[i].pRaster);
    Pages[i].pRaster = nullptr;
    Pages[i].Coverage.clear();
  }
  for (int32 face = 0; face < NUM_FONT_FACES; face++) {
    for (int32 f = 0; f < Faces[face].NumFonts; f++) {
      FT_Done_Face(Faces[face].Fonts[f].Face);
      Faces[face].Fonts[f].Face = nullptr;
      Faces[face].Fonts[f].Data.clear();
    }
    Faces[face].NumFonts = 0;
  }
  Advances.clear();
  if (Library)
    FT_Done_FreeType(Library);
  Library = nullptr;
  for (int32 t = 0; t < 2; t++) {
    Textures[t].Alpha.clear();
    for (int32 c = 0; c < 256; c++)
      Cells[t][c] = TracedCell();
  }
  Initialised = false;
}

bool CFontGlyphs::HasCell(int32 face, uint8 cell) {
  if (!Initialised)
    return false;
  return !Trace(FaceSpecs[face].Texture, cell).Empty;
}

bool CFontGlyphs::HasVector(int32 face, uint32 codepoint) {
  FT_UInt index;
  return Initialised && FontFor(face, codepoint, index) != nullptr;
}

float CFontGlyphs::VectorAdvance(int32 face, uint32 codepoint) {
  FT_UInt index;
  if (!Initialised)
    return 0.0f;
  uint32 id = ((uint32)face << 24) | (codepoint & 0xFFFFFF);
  auto found = Advances.find(id);
  if (found != Advances.end())
    return found->second;
  float advance = 0.0f;
  BaseFont *pFont = FontFor(face, codepoint, index);
  if (pFont &&
      !FT_Load_Glyph(pFont->Face, index, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING))
    advance = pFont->Face->glyph->metrics.horiAdvance /
              (float)pFont->Face->units_per_EM * pFont->EmTexels *
              pFont->StretchX;
  Advances[id] = advance;
  return advance;
}

const CFontGlyph *CFontGlyphs::Get(int32 face, uint32 key, float pixelsX,
                                   float pixelsY, float outlineX,
                                   float outlineY) {
  if (!Initialised)
    return nullptr;
  float stepX = SizeStep(pixelsX), stepY = SizeStep(pixelsY);
  // the outline's radii in the bitmap's pixels (it's drawn scaled from the
  // size step to the screen's), in quarters of a pixel
  int32 quarterX = 0, quarterY = 0;
  if (outlineX > 0.0f && outlineY > 0.0f) {
    quarterX = (int32)(outlineX * stepX / pixelsX * 4.0f + 0.5f);
    quarterY = (int32)(outlineY * stepY / pixelsY * 4.0f + 0.5f);
    quarterX = quarterX < 1 ? 1 : (quarterX > 255 ? 255 : quarterX);
    quarterY = quarterY < 1 ? 1 : (quarterY > 255 ? 255 : quarterY);
  }
  pixelsX = stepX;
  pixelsY = stepY;
  uint64 glyphBits = (key & 0x1FFFFF) | ((uint64)(key >> 31) << 21);
  uint64 id = ((uint64)face << 62) | ((uint64)quarterX << 54) |
              ((uint64)quarterY << 46) | (glyphBits << 16) |
              ((uint64)SizeIndex(pixelsX) << 8) | (uint64)SizeIndex(pixelsY);
  auto found = Glyphs.find(id);
  if (found != Glyphs.end())
    return &found->second;
  if (AtlasFull)
    return nullptr;

  CFontGlyph glyph = {};
  OutlineRadiusX = quarterX / 4.0f;
  OutlineRadiusY = quarterY / 4.0f;
  bool placed =
      (key & FONT_GLYPH_VECTOR)
          ? RasteriseVector(face, key & ~FONT_GLYPH_VECTOR, pixelsX, pixelsY,
                            glyph)
          : RasteriseTraced(face, (uint8)key, pixelsX, pixelsY, glyph);
  OutlineRadiusX = OutlineRadiusY = 0.0f;
  if (!placed)
    return nullptr;
  return &Glyphs.emplace(id, glyph).first->second;
}

void CFontGlyphs::Upload() {
  for (int32 i = 0; i < NumPages; i++) {
    AtlasPage &page = Pages[i];
    if (!page.Dirty || !page.pRaster)
      continue;
    RwUInt8 *pPixels =
        RwRasterLock(page.pRaster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH);
    if (!pPixels)
      continue;
    int32 stride = RwRasterGetStride(page.pRaster);
    // white, with the coverage as its alpha: B, G, R, A (D3D9's A8R8G8B8, which
    // every renderer's 8888 raster takes)
    for (int32 y = 0; y < FONT_PAGE_SIZE; y++) {
      RwUInt8 *pRow = pPixels + (size_t)y * stride;
      const uint8 *pSrc = &page.Coverage[(size_t)y * FONT_PAGE_SIZE];
      for (int32 x = 0; x < FONT_PAGE_SIZE; x++) {
        pRow[x * 4 + 0] = 255;
        pRow[x * 4 + 1] = 255;
        pRow[x * 4 + 2] = 255;
        pRow[x * 4 + 3] = pSrc[x];
      }
    }
    RwRasterUnlock(page.pRaster);
    page.Dirty = false;
  }
}

RwRaster *CFontGlyphs::PageRaster(int32 page) {
  return page < NumPages ? Pages[page].pRaster : nullptr;
}

bool CFontGlyphs::IsFull() { return AtlasFull; }

void CFontGlyphs::Clear() { ClearAtlas(); }

bool CFontGlyphs::CanTrace(int32 texture) {
  return Initialised && !Textures[texture].Alpha.empty();
}

int32 CFontGlyphs::TextureOf(int32 face) { return FaceSpecs[face].Texture; }
