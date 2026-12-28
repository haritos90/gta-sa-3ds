#include "particle_crop_3ds.h"

#include <string.h>

namespace {

const unsigned CROP_TABLE_CAP = 512u;
const unsigned CROP_TABLE_MASK = CROP_TABLE_CAP - 1u;

struct CropEntry {
    const void *key;
    float u0;
    float v0;
    float u1;
    float v1;
    uint8_t flags;
};

const uint8_t CROP_FLAG_EMPTY = 1u;
const uint8_t CROP_FLAG_CROPPED = 2u;

CropEntry cropTable[CROP_TABLE_CAP];
unsigned cropCount;
unsigned scopeDepth;

#ifdef GTASA_3DS_COUNTERS
PortParticleCropStats cropStats[2];
#endif

unsigned HashPointer(const void *ptr)
{
    uintptr_t value = (uintptr_t)ptr;
    unsigned mixed = (unsigned)(value ^ (value >> 16));
    return ((mixed >> 4) * 2654435761u) & CROP_TABLE_MASK;
}

unsigned TiledOffset8(unsigned x, unsigned y, unsigned width)
{
    const unsigned morton = (x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) |
                            ((x & 4u) << 2) | ((y & 4u) << 3);
    return ((y >> 3) * (width >> 3) + (x >> 3)) * 64u + morton;
}

bool ValidEtcSize(unsigned width, unsigned height)
{
    return width >= 8u && height >= 8u && (width & 7u) == 0u && (height & 7u) == 0u;
}

bool ExtractFromByteAlpha(const uint8_t *pixels, unsigned width, unsigned height, unsigned strideBytes,
                          unsigned alphaOffset, bool hasAlpha, PortParticleCrop *out)
{
    if (!out)
        return false;
    *out = PortParticleCropFull();
    if (!pixels || width == 0u || height == 0u || strideBytes < width * 4u)
        return false;
    if (!hasAlpha)
        return true;

    PortParticleCropAccum accum;
    PortParticleCropAccumInit(&accum);
    for (unsigned y = 0u; y < height; y++) {
        const uint8_t *row = pixels + (size_t)y * strideBytes + alphaOffset;
        for (unsigned x = 0u; x < width; x++) {
            if (row[x * 4u] != 0u)
                PortParticleCropAccumAdd(&accum, x, y);
        }
    }
    PortParticleCropAccumFinish(accum, width, height, out);
    return true;
}

}  // namespace

void PortParticleCropPad(unsigned width, unsigned height, unsigned minX, unsigned minY, unsigned maxX, unsigned maxY,
                         PortParticleCrop *out)
{
    if (!out)
        return;
    if (width == 0u || height == 0u || minX > maxX || minY > maxY || maxX >= width || maxY >= height) {
        *out = PortParticleCropFull();
        return;
    }

    const unsigned padX0 = minX > 0u ? (minX - 1u) : 0u;
    const unsigned padY0 = minY > 0u ? (minY - 1u) : 0u;
    const unsigned padX1 = (maxX + 2u < width) ? (maxX + 2u) : width;
    const unsigned padY1 = (maxY + 2u < height) ? (maxY + 2u) : height;
    if (padX0 == 0u && padY0 == 0u && padX1 == width && padY1 == height) {
        *out = PortParticleCropFull();
        return;
    }

    const float invW = 1.0f / (float)width;
    const float invH = 1.0f / (float)height;
    out->u0 = (float)padX0 * invW;
    out->v0 = (float)padY0 * invH;
    out->u1 = (float)padX1 * invW;
    out->v1 = (float)padY1 * invH;
    out->empty = false;
    out->cropped = true;
}

void PortParticleCropAccumFinish(const PortParticleCropAccum &accum, unsigned width, unsigned height,
                                 PortParticleCrop *out)
{
    if (!out)
        return;
    if (width == 0u || height == 0u) {
        *out = PortParticleCropFull();
        return;
    }
    if (!accum.any) {
        out->u0 = 0.0f;
        out->v0 = 0.0f;
        out->u1 = 0.0f;
        out->v1 = 0.0f;
        out->empty = true;
        out->cropped = true;
        return;
    }
    PortParticleCropPad(width, height, accum.minX, accum.minY, accum.maxX, accum.maxY, out);
}

bool PortParticleCropFromRgba8(const uint8_t *rgba, unsigned width, unsigned height, unsigned strideBytes,
                               bool hasAlpha, PortParticleCrop *out)
{
    return ExtractFromByteAlpha(rgba, width, height, strideBytes, 3u, hasAlpha, out);
}

bool PortParticleCropFromBgra8(const uint8_t *bgra, unsigned width, unsigned height, unsigned strideBytes,
                               bool hasAlpha, PortParticleCrop *out)
{
    return ExtractFromByteAlpha(bgra, width, height, strideBytes, 3u, hasAlpha, out);
}

bool PortParticleCropFromRgba4Linear(const uint16_t *texels, unsigned width, unsigned height, bool hasAlpha,
                                     PortParticleCrop *out)
{
    if (!out)
        return false;
    *out = PortParticleCropFull();
    if (!texels || width == 0u || height == 0u)
        return false;
    if (!hasAlpha)
        return true;

    PortParticleCropAccum accum;
    PortParticleCropAccumInit(&accum);
    for (unsigned y = 0u; y < height; y++) {
        const uint16_t *row = texels + (size_t)y * width;
        for (unsigned x = 0u; x < width; x++) {
            if ((row[x] & 15u) != 0u)
                PortParticleCropAccumAdd(&accum, x, y);
        }
    }
    PortParticleCropAccumFinish(accum, width, height, out);
    return true;
}

bool PortParticleCropFromRgba4Tiled(const uint16_t *texels, unsigned width, unsigned height, bool hasAlpha,
                                    PortParticleCrop *out)
{
    if (!out)
        return false;
    *out = PortParticleCropFull();
    if (!texels || !ValidEtcSize(width, height))
        return false;
    if (!hasAlpha)
        return true;

    PortParticleCropAccum accum;
    PortParticleCropAccumInit(&accum);
    for (unsigned y = 0u; y < height; y++) {
        // Stored PICA rows run bottom to top relative to RenderWare V.
        const unsigned tiledY = height - 1u - y;
        for (unsigned x = 0u; x < width; x++) {
            if ((texels[TiledOffset8(x, tiledY, width)] & 15u) != 0u)
                PortParticleCropAccumAdd(&accum, x, y);
        }
    }
    PortParticleCropAccumFinish(accum, width, height, out);
    return true;
}

bool PortParticleCropFromEtc1a4(const uint8_t *data, unsigned width, unsigned height, PortParticleCrop *out)
{
    if (!out)
        return false;
    *out = PortParticleCropFull();
    if (!data || !ValidEtcSize(width, height))
        return false;

    PortParticleCropAccum accum;
    PortParticleCropAccumInit(&accum);
    const unsigned tilesX = width >> 3;
    const unsigned tilesY = height >> 3;
    const uint8_t *blockPtr = data;
    for (unsigned ty = 0u; ty < tilesY; ty++) {
        for (unsigned tx = 0u; tx < tilesX; tx++) {
            for (unsigned block = 0u; block < 4u; block++) {
                const uint8_t *alphaBits = blockPtr;
                blockPtr += 16;
                uint8_t anyBits = (uint8_t)(alphaBits[0] | alphaBits[1] | alphaBits[2] | alphaBits[3] |
                                            alphaBits[4] | alphaBits[5] | alphaBits[6] | alphaBits[7]);
                if (anyBits == 0u)
                    continue;
                const unsigned bx = (tx << 3) + ((block & 1u) << 2);
                const unsigned byMem = (ty << 3) + ((block >> 1) << 2);
                for (unsigned y = 0u; y < 4u; y++) {
                    // Convert stored bottom-up row index to top-down RenderWare V.
                    const unsigned ry = height - 1u - (byMem + y);
                    const unsigned shift = (y & 1u) << 2;
                    for (unsigned x = 0u; x < 4u; x++) {
                        if (((alphaBits[2u * x + (y >> 1)] >> shift) & 15u) != 0u)
                            PortParticleCropAccumAdd(&accum, bx + x, ry);
                    }
                }
            }
        }
    }
    PortParticleCropAccumFinish(accum, width, height, out);
    return true;
}

void PortParticleCropQuadCorners(const float center[3], const float left[3], const float right[3], const float top[3],
                                 const float bottom[3], const PortParticleCrop &crop, float tl[3], float br[3],
                                 float tr[3], float bl[3])
{
    float l[3], r[3], t[3], b[3];
    if (crop.cropped) {
        for (int i = 0; i < 3; i++) {
            PortParticleCropSpan(left[i], right[i], crop.u0, crop.u1, &l[i], &r[i]);
            PortParticleCropSpan(top[i], bottom[i], crop.v0, crop.v1, &t[i], &b[i]);
        }
    } else {
        for (int i = 0; i < 3; i++) {
            l[i] = left[i];
            r[i] = right[i];
            t[i] = top[i];
            b[i] = bottom[i];
        }
    }
    for (int i = 0; i < 3; i++) {
        tl[i] = center[i] + t[i] + l[i];
        br[i] = center[i] + b[i] + r[i];
        tr[i] = center[i] + t[i] + r[i];
        bl[i] = center[i] + b[i] + l[i];
    }
}

void PortParticleCropScopePush(bool enable)
{
    if (enable) {
        scopeDepth++;
    } else if (scopeDepth > 0u) {
        scopeDepth--;
    }
}

bool PortParticleCropScopeActive()
{
    return scopeDepth > 0u;
}

void PortParticleCropSet(const void *raster, const PortParticleCrop &crop)
{
    if (!raster)
        return;
    if (!crop.cropped && !crop.empty) {
        PortParticleCropRemove(raster);
        return;
    }

    unsigned slot = HashPointer(raster);
    for (unsigned step = 0u; step < CROP_TABLE_CAP; step++) {
        CropEntry &entry = cropTable[slot];
        if (!entry.key || entry.key == raster) {
            if (!entry.key) {
                // Leave one empty slot so linear probes always terminate.
                if (cropCount + 1u >= CROP_TABLE_CAP)
                    return;
                entry.key = raster;
                cropCount++;
            }
            entry.u0 = crop.u0;
            entry.v0 = crop.v0;
            entry.u1 = crop.u1;
            entry.v1 = crop.v1;
            entry.flags = (uint8_t)((crop.empty ? CROP_FLAG_EMPTY : 0u) | (crop.cropped ? CROP_FLAG_CROPPED : 0u));
            return;
        }
        slot = (slot + 1u) & CROP_TABLE_MASK;
    }
}

PortParticleCrop PortParticleCropGet(const void *raster)
{
    if (!raster || cropCount == 0u)
        return PortParticleCropFull();

    unsigned slot = HashPointer(raster);
    for (unsigned step = 0u; step < CROP_TABLE_CAP; step++) {
        const CropEntry &entry = cropTable[slot];
        if (!entry.key)
            return PortParticleCropFull();
        if (entry.key == raster) {
            PortParticleCrop crop;
            crop.u0 = entry.u0;
            crop.v0 = entry.v0;
            crop.u1 = entry.u1;
            crop.v1 = entry.v1;
            crop.empty = (entry.flags & CROP_FLAG_EMPTY) != 0u;
            crop.cropped = (entry.flags & CROP_FLAG_CROPPED) != 0u;
            return crop;
        }
        slot = (slot + 1u) & CROP_TABLE_MASK;
    }
    return PortParticleCropFull();
}

void PortParticleCropRemove(const void *raster)
{
    if (!raster || cropCount == 0u)
        return;

    unsigned slot = HashPointer(raster);
    for (unsigned step = 0u; step < CROP_TABLE_CAP; step++) {
        if (!cropTable[slot].key)
            return;
        if (cropTable[slot].key == raster)
            break;
        slot = (slot + 1u) & CROP_TABLE_MASK;
    }
    if (cropTable[slot].key != raster)
        return;

    // Backward-shift entries to preserve probe chains without tombstones.
    unsigned hole = slot;
    unsigned cur = (hole + 1u) & CROP_TABLE_MASK;
    while (cropTable[cur].key) {
        const unsigned ideal = HashPointer(cropTable[cur].key);
        const bool shift = hole < cur ? (ideal <= hole || ideal > cur) : (ideal <= hole && ideal > cur);
        if (shift) {
            cropTable[hole] = cropTable[cur];
            hole = cur;
        }
        cur = (cur + 1u) & CROP_TABLE_MASK;
    }
    cropTable[hole].key = NULL;
    cropTable[hole].flags = 0u;
    cropCount--;
}

void PortParticleCropClear()
{
    memset(cropTable, 0, sizeof(cropTable));
    cropCount = 0u;
}

unsigned PortParticleCropCount()
{
    return cropCount;
}

#ifdef GTASA_3DS_COUNTERS
void PortParticleCropStatsBeginFrame()
{
    for (int i = 0; i < 2; i++)
        cropStats[i].frames++;
}

void PortParticleCropStatsAdd(float uncroppedScreens, float croppedScreens, float screenPixels, bool cropped,
                              bool empty)
{
    if (!(screenPixels > 0.0f))
        return;
    for (int i = 0; i < 2; i++) {
        PortParticleCropStats &stats = cropStats[i];
        stats.quads++;
        if (cropped)
            stats.croppedQuads++;
        if (empty)
            stats.skippedEmpty++;
        stats.uncroppedScreens += uncroppedScreens;
        stats.croppedScreens += croppedScreens;
        stats.uncroppedPixels += (double)uncroppedScreens * (double)screenPixels;
        stats.croppedPixels += (double)croppedScreens * (double)screenPixels;
    }
}

void PortParticleCropStatsWindow(PortParticleCropStats *out, bool snap)
{
    PortParticleCropStats &window = cropStats[snap ? 1 : 0];
    if (out)
        *out = window;
    memset(&window, 0, sizeof(window));
}
#endif
