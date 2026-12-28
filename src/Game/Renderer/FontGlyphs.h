// Not PC's (#5865, docs/fonts.md): the glyphs CFont draws. PC draws its text
// from two 512 x 512 bitmaps, models/fonts.txd's font1 and font2, stretched to
// the screen: blurred at a high resolution, and with only the characters of
// PC's five languages. Here every glyph is rasterised at the size it's drawn,
// from one of two sources, into atlas pages of our own:
//
// - a character fonts.txd has: its cell of the player's own fonts.txd, traced
//   (CFontTracer): smoothly upscaled, cut at the glyph's 50% edge and cleaned
//   of DXT3's specks, so the glyph keeps PC's exact look, position and width
//   (fonts.dat's), and stays sharp at any size. Nothing of the glyphs is
//   shipped: they're traced from the player's file at run time;
// - any other character: the face's base font (fonts/, OFL), rendered by
//   FreeType, scaled to the traced glyphs' cap height on their baseline and
//   fitted to fonts.dat's widths (FontFaceInfo), with a second font behind it
//   where the first hasn't the character.
//
// The faces are PC's four looks: CFont's two styles and their sub-fonts.
#pragma once

#include "../Core/dma.h"

struct RwRaster;

enum {
  FONT_FACE_GOTHIC,   // FO_FONT_STYLE_BANK: font2's blackletter
  FONT_FACE_STANDARD, // FO_FONT_STYLE_STANDARD: font1's subtitle face
  FONT_FACE_SPACEAGE, // FO_FONT_STYLE_SPACEAGE: font2's capitals sub-font
  FONT_FACE_HEADING,  // FO_FONT_STYLE_HEADING: font1's Pricedown-like sub-font
  NUM_FONT_FACES
};

// a glyph as CFont draws it: a quad in the font's texels (x times ScaleX, y
// times ScaleY / 2, from the pen and the line's top), and where it is in its
// atlas page
struct CFontGlyph {
  float Left, Top, Right, Bottom; // texels
  float U0, V0, U1, V1;
  uint8 Page;
  bool8 Empty; // nothing to draw (a space)
};

class CFontGlyphs {
public:
  // after CFont::Initialise has read fonts.dat: fonts.txd's cells and the base
  // fonts. False when there is nothing to draw from at all
  static bool Initialise();
  static void Shutdown();

  // a cell of the face's texture (CFont's character after its sub-font
  // mapping): whether it has a glyph to trace (a space has none, and is drawn
  // as nothing)
  static bool HasCell(int32 face, uint8 cell);
  // a character no cell has: whether a base font has it, and its advance in
  // texels at a ScaleX of 1
  static bool HasVector(int32 face, uint32 codepoint);
  static float VectorAdvance(int32 face, uint32 codepoint);

  // the glyph at a size, in pixels a texel across and down; rasterised into an
  // atlas page if it isn't there yet. A vector glyph's key is
  // FONT_GLYPH_VECTOR | the code point, a traced one's the cell
  // With an outline (CFont's edge, #5865): the glyph dilated by that many
  // pixels across and down on the screen, a uniform outline drawn behind it in
  // the drop colour
  static const CFontGlyph *Get(int32 face, uint32 key, float pixelsX,
                               float pixelsY, float outlineX = 0.0f,
                               float outlineY = 0.0f);
  // the pages written since they were last sent: sent now (before drawing)
  static void Upload();
  // the page's raster, for rwRENDERSTATETEXTURERASTER
  static RwRaster *PageRaster(int32 page);
  // the atlas has no room for another glyph (Get returned none): Clear empties
  // it, between two of CFont's buffers, when no quad of its pages is waiting
  static bool IsFull();
  static void Clear();
  // whether fonts.txd's texture (CFont::Sprite's: 0 font2, 1 font1) could be
  // read for tracing; when it couldn't (a format of a mod the tracer can't
  // read), CFont draws its cells from the texture as PC did
  static bool CanTrace(int32 texture);
  // CFont::Sprite's texture a face's cells are of
  static int32 TextureOf(int32 face);
};

// a vector glyph's key, by its code point
#define FONT_GLYPH_VECTOR 0x80000000u
