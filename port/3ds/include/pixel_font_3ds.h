#ifndef GTASA_3DS_PIXEL_FONT_H
#define GTASA_3DS_PIXEL_FONT_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "font_snap_3ds.h"

// Fixed dimensions for the 8-tier runtime-baked native 3DS GPU_A8 font atlas.
const int PORT_PIXEL_FONT_ATLAS_WIDTH = 512;
const int PORT_PIXEL_FONT_ATLAS_HEIGHT = 512;
const int PORT_PIXEL_FONT_UNICODE_ATLAS_WIDTH = 256;
const int PORT_PIXEL_FONT_UNICODE_ATLAS_HEIGHT = 256;
const int PORT_PIXEL_FONT_GLYPH_COUNT = 156;
const int PORT_PIXEL_FONT_BASE_TIER_COUNT = 3;
const int PORT_PIXEL_FONT_NARROW_TIER_400 = 6;
const int PORT_PIXEL_FONT_NARROW_TIER_800 = 7;
const int PORT_PIXEL_FONT_TIER_COUNT = 8;
// Cell height in pixels at a vertical scale of one.
const float PORT_PIXEL_FONT_SCALE_HEIGHT = 20.0f;
// Smallest cell height that selects each base tier.
const float PORT_PIXEL_FONT_TIER_MIN_HEIGHT[PORT_PIXEL_FONT_BASE_TIER_COUNT] = {7.5f, 10.6f, 14.2f};

struct PortPixelFontGlyph {
    uint16_t atlasX;
    uint16_t atlasY;
    uint8_t width;
    uint8_t height;
    uint8_t advance;
    int8_t offsetX;
    int8_t offsetY;
};

struct PortPixelFontTier {
    uint8_t cellHeight;
    uint8_t capTop;
    uint8_t capHeight;
    uint8_t monoAdvance;
    uint8_t horizScale;
    PortPixelFontGlyph glyphs[PORT_PIXEL_FONT_GLYPH_COUNT];
};

struct PortPixelFontQuadCoords {
    float x0;
    float y0;
    float x1;
    float y1;
    float u0;
    float v0;
    float u1;
    float v1;
};

// Select a native pixel-exact tier (0..2 normal, 3..5 wide 800px, 6..7 condensed), or -1.
inline int PortPixelFontSelectTier(bool isStandardMain, float slope, float scaleX, float scaleY, float visualScaleX,
                                   bool wide800 = false, bool condensed = false)
{
    if (!isStandardMain || slope != 0.0f || scaleX <= 0.0f || scaleY <= 0.0f || visualScaleX <= 0.0f)
        return -1;
    float physCellH = scaleY * PORT_PIXEL_FONT_SCALE_HEIGHT;
    if (physCellH < PORT_PIXEL_FONT_TIER_MIN_HEIGHT[0] || physCellH > 18.0f)
        return -1;
    float aspect = (scaleX * visualScaleX) / scaleY;
    if (aspect < 0.34f || aspect > 0.85f)
        return -1;
    if (condensed)
        return wide800 ? PORT_PIXEL_FONT_NARROW_TIER_800 : PORT_PIXEL_FONT_NARROW_TIER_400;
    int baseTier = 2;
    if (physCellH < PORT_PIXEL_FONT_TIER_MIN_HEIGHT[1])
        baseTier = 0;
    else if (physCellH < PORT_PIXEL_FONT_TIER_MIN_HEIGHT[2])
        baseTier = 1;
    return wide800 ? (baseTier + PORT_PIXEL_FONT_BASE_TIER_COUNT) : baseTier;
}

// Lower both scales to select the next smaller tier, or return false in the smallest.
// Within a tier the letters keep one baked width, so only a smaller tier narrows text.
inline bool PortPixelFontSmallerScale(float *scaleX, float *scaleY)
{
    const float BELOW = 0.1f;
    const float physCellH = *scaleY * PORT_PIXEL_FONT_SCALE_HEIGHT;
    for (int tier = PORT_PIXEL_FONT_BASE_TIER_COUNT - 1; tier > 0; tier--) {
        if (physCellH < PORT_PIXEL_FONT_TIER_MIN_HEIGHT[tier])
            continue;
        const float shrink = (PORT_PIXEL_FONT_TIER_MIN_HEIGHT[tier] - BELOW) / physCellH;
        *scaleX *= shrink;
        *scaleY *= shrink;
        return true;
    }
    return false;
}

// Bake standard 400px and wide 800px GPU_A8 tiers from font1 alpha and widths.
bool PortPixelFontBakeFromFont1(const uint8_t *srcAlpha, int srcWidth, int srcHeight, const uint8_t *propWidths,
                                int propWidthCount, uint8_t unpropWidth, uint8_t *outAtlas, size_t outAtlasBytes,
                                PortPixelFontTier outTiers[PORT_PIXEL_FONT_TIER_COUNT]);

// Access active runtime-baked tier metadata (NULL when uninitialized or out of range).
const PortPixelFontTier *PortPixelFontGetTier(int tier);

// Return true when slot is whitespace or has baked pixels in the selected tier.
inline bool PortPixelFontCanRenderSlot(int tierIndex, uint8_t slot)
{
    const PortPixelFontTier *tier = PortPixelFontGetTier(tierIndex);
    if (!tier || slot >= PORT_PIXEL_FONT_GLYPH_COUNT)
        return false;
    if (slot == 0 || slot == 63)
        return true;
    const PortPixelFontGlyph &g = tier->glyphs[slot];
    return g.width > 0 && g.height > 0;
}

// Return integer physical pixel advance for a glyph slot in the selected tier.
inline int PortPixelFontAdvancePx(int tierIndex, uint8_t slot, bool proportional, int edgeAmount)
{
    const PortPixelFontTier *tier = PortPixelFontGetTier(tierIndex);
    if (!tier || slot >= PORT_PIXEL_FONT_GLYPH_COUNT)
        return 0;
    int base = proportional ? (int)tier->glyphs[slot].advance : (int)tier->monoAdvance;
    int hScale = tier->horizScale > 0 ? (int)tier->horizScale : 1;
    if (edgeAmount > 0 && slot != 0 && slot != 63)
        base += hScale;
    return base;
}

// Convert integer physical glyph advance into logical screen coordinates for the active tier.
inline float PortPixelFontAdvanceLogical(int tierIndex, uint8_t slot, bool proportional, int edgeAmount,
                                         float visualScaleX)
{
    const PortPixelFontTier *tier = PortPixelFontGetTier(tierIndex);
    if (!tier || visualScaleX <= 0.0f)
        return 0.0f;
    float hScale = tier->horizScale > 0 ? (float)tier->horizScale : 1.0f;
    return (float)PortPixelFontAdvancePx(tierIndex, slot, proportional, edgeAmount) / (visualScaleX * hScale);
}

// Compute pixel-aligned quad coordinates and exact integer texel UVs for one glyph.
inline bool PortPixelFontComputeQuad(int tierIndex, uint8_t slot, float x, float y, float scaleY, bool proportional,
                                     float physScaleX, float visualScaleX, float originX,
                                     PortPixelFontQuadCoords *outQuad)
{
    const PortPixelFontTier *tier = PortPixelFontGetTier(tierIndex);
    if (!tier || !outQuad || slot >= PORT_PIXEL_FONT_GLYPH_COUNT || physScaleX <= 0.0f || visualScaleX <= 0.0f)
        return false;
    const PortPixelFontGlyph &g = tier->glyphs[slot];
    if (g.width == 0 || g.height == 0)
        return false;

    float snappedX = PortFontSnapToPixelGrid(x, physScaleX, originX);
    float snappedY = PortFontSnapToPixelGrid(y, 1.0f, 0.0f);
    int glyphOffX = proportional ? (int)g.offsetX : ((int)tier->monoAdvance - (int)g.width) / 2;
    float hScale = tier->horizScale > 0 ? (float)tier->horizScale : 1.0f;
    float glyphScaleX = 1.0f / (visualScaleX * hScale);
    float capTopY = floorf(snappedY + scaleY * 9.625f - (float)tier->capHeight * 0.5f + 0.5f);

    outQuad->x0 = snappedX + (float)glyphOffX * glyphScaleX;
    outQuad->y0 = capTopY + (float)((int)g.offsetY - (int)tier->capTop);
    outQuad->x1 = outQuad->x0 + (float)g.width * glyphScaleX;
    outQuad->y1 = outQuad->y0 + (float)g.height;

    const float invW = 1.0f / (float)PORT_PIXEL_FONT_ATLAS_WIDTH;
    const float invH = 1.0f / (float)PORT_PIXEL_FONT_ATLAS_HEIGHT;
    outQuad->u0 = (float)g.atlasX * invW;
    outQuad->v0 = (float)g.atlasY * invH;
    outQuad->u1 = (float)((int)g.atlasX + (int)g.width) * invW;
    outQuad->v1 = (float)((int)g.atlasY + (int)g.height) * invH;
    return true;
}

struct PortPixelFontUnicodeGlyph {
    uint32_t codepoint;
    uint16_t atlasX;
    uint16_t atlasY;
    uint8_t width;
    uint8_t height;
    uint8_t advance;
    int8_t offsetX;
    int8_t offsetY;
};

// Decode one UTF-8 sequence starting at text; returns byte count (1..4) or 0 if invalid.
int PortPixelFontDecodeUtf8(const char *text, uint32_t *outCodepoint);

// Bake independent Extended-Latin and Cyrillic bitmap glyphs into a GPU_A8 atlas.
bool PortPixelFontBakeUnicodeAtlas(uint8_t *outAtlas, size_t outAtlasBytes, PortPixelFontUnicodeGlyph *outGlyphs,
                                   int maxGlyphs, int *outCount);

// Query built-in Unicode glyph coverage without relying on vanilla fonts.txd.
bool PortPixelFontHasUnicodeGlyph(uint32_t codepoint);
int PortPixelFontUnicodeGlyphCount();
uint32_t PortPixelFontUnicodeGlyphCodepoint(int index);

// Compute logical advance and pixel-aligned quad coordinates for one Unicode codepoint.
float PortPixelFontUnicodeAdvanceLogical(uint32_t codepoint, float scaleX, float scaleY, bool proportional,
                                         int edgeAmount, bool condensed, float visualScaleX);
bool PortPixelFontComputeUnicodeQuad(uint32_t codepoint, float x, float y, float scaleX, float scaleY,
                                     bool proportional, bool condensed, float physScaleX, float visualScaleX,
                                     float originX, PortPixelFontQuadCoords *outQuad);

#if defined(GTASA_3DS_HOST_TEST)
void PortPixelFontSetTestTiers(const PortPixelFontTier tiers[PORT_PIXEL_FONT_TIER_COUNT], bool ready);
#endif

#if defined(PLATFORM_3DS)
void PortPixelFontUnicodeInit();
bool PortPixelFontUnicodeReady();
void PortPixelFontUnicodeSetRenderState();
#endif

#if defined(PLATFORM_3DS) && !defined(GTASA_3DS_HOST_TEST)
// Cache decoded font1 level-0 alpha temporarily until CFont::Initialise bakes native tiers.
void PortPixelFontCacheSourceAlpha(const uint8_t *alpha, int width, int height);
// Bake native 1:1 tiers from cached font1 alpha and upload the GPU_A8 atlas.
void PortPixelFontInit(const uint8_t *propWidths, int propWidthCount, uint8_t unpropWidth);
void PortPixelFontShutdown();
bool PortPixelFontReady();
void PortPixelFontSetRenderState();
#endif

#endif
