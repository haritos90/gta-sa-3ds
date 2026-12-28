#ifndef GTASA_3DS_PARTICLE_CROP_H
#define GTASA_3DS_PARTICLE_CROP_H

#include <stddef.h>
#include <stdint.h>

// Normalized visible UV sub-rectangle in RenderWare top-down coordinates.
struct PortParticleCrop {
    float u0;
    float v0;
    float u1;
    float v1;
    bool empty;
    bool cropped;
};

// Accumulates inclusive visible texel bounds while decoding textures incrementally.
struct PortParticleCropAccum {
    unsigned minX;
    unsigned minY;
    unsigned maxX;
    unsigned maxY;
    bool any;
};

static inline PortParticleCrop PortParticleCropFull()
{
    PortParticleCrop crop;
    crop.u0 = 0.0f;
    crop.v0 = 0.0f;
    crop.u1 = 1.0f;
    crop.v1 = 1.0f;
    crop.empty = false;
    crop.cropped = false;
    return crop;
}

static inline void PortParticleCropAccumInit(PortParticleCropAccum *accum)
{
    accum->minX = 0u;
    accum->minY = 0u;
    accum->maxX = 0u;
    accum->maxY = 0u;
    accum->any = false;
}

static inline void PortParticleCropAccumAdd(PortParticleCropAccum *accum, unsigned x, unsigned y)
{
    if (!accum->any) {
        accum->minX = x;
        accum->maxX = x;
        accum->minY = y;
        accum->maxY = y;
        accum->any = true;
        return;
    }
    if (x < accum->minX)
        accum->minX = x;
    if (x > accum->maxX)
        accum->maxX = x;
    if (y < accum->minY)
        accum->minY = y;
    if (y > accum->maxY)
        accum->maxY = y;
}

// Interpolate one axis span from [0, 1] into the cropped [t0, t1] interval.
static inline void PortParticleCropSpan(float a, float b, float t0, float t1, float *out0, float *out1)
{
    const float span = b - a;
    *out0 = a + span * t0;
    *out1 = a + span * t1;
}

// Pad inclusive texel bounds by one texel for safe bilinear filtering.
void PortParticleCropPad(unsigned width, unsigned height, unsigned minX, unsigned minY, unsigned maxX, unsigned maxY,
                         PortParticleCrop *out);
void PortParticleCropAccumFinish(const PortParticleCropAccum &accum, unsigned width, unsigned height,
                                 PortParticleCrop *out);

// Extract top-down visible bounds from linear or PICA-tiled texture payloads.
bool PortParticleCropFromRgba8(const uint8_t *rgba, unsigned width, unsigned height, unsigned strideBytes,
                               bool hasAlpha, PortParticleCrop *out);
bool PortParticleCropFromBgra8(const uint8_t *bgra, unsigned width, unsigned height, unsigned strideBytes,
                               bool hasAlpha, PortParticleCrop *out);
bool PortParticleCropFromRgba4Linear(const uint16_t *texels, unsigned width, unsigned height, bool hasAlpha,
                                     PortParticleCrop *out);
bool PortParticleCropFromRgba4Tiled(const uint16_t *texels, unsigned width, unsigned height, bool hasAlpha,
                                    PortParticleCrop *out);
bool PortParticleCropFromEtc1a4(const uint8_t *data, unsigned width, unsigned height, PortParticleCrop *out);

// Compute cropped quad corners matching original corner winding and UV axes.
void PortParticleCropQuadCorners(const float center[3], const float left[3], const float right[3], const float top[3],
                                 const float bottom[3], const PortParticleCrop &crop, float tl[3], float br[3],
                                 float tr[3], float bl[3]);

// Manage scoped particle-dictionary tracking during texture loading.
void PortParticleCropScopePush(bool enable);
bool PortParticleCropScopeActive();

// Fixed-capacity table storing crop bounds keyed by raster pointer.
void PortParticleCropSet(const void *raster, const PortParticleCrop &crop);
PortParticleCrop PortParticleCropGet(const void *raster);
void PortParticleCropRemove(const void *raster);
void PortParticleCropClear();
unsigned PortParticleCropCount();

#ifdef GTASA_3DS_COUNTERS
struct PortParticleCropStats {
    unsigned frames;
    unsigned quads;
    unsigned croppedQuads;
    unsigned skippedEmpty;
    float uncroppedScreens;
    float croppedScreens;
    double uncroppedPixels;
    double croppedPixels;
};

void PortParticleCropStatsBeginFrame();
void PortParticleCropStatsAdd(float uncroppedScreens, float croppedScreens, float screenPixels, bool cropped,
                              bool empty);
void PortParticleCropStatsWindow(PortParticleCropStats *out, bool snap = false);
#endif

#endif
