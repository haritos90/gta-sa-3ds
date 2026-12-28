#include "particle_crop_3ds.h"
#include "texcache.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static bool Near(float a, float b, float eps = 0.0001f)
{
    float d = a - b;
    if (d < 0.0f)
        d = -d;
    return d <= eps;
}

static unsigned TiledOffset8(unsigned x, unsigned y, unsigned width)
{
    const unsigned morton = (x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) |
                            ((x & 4u) << 2) | ((y & 4u) << 3);
    return ((y >> 3) * (width >> 3) + (x >> 3)) * 64u + morton;
}

static void CheckBoundsRgba8(unsigned width, unsigned height, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    std::vector<uint8_t> rgba((size_t)width * height * 4u, 0u);
    for (unsigned y = y0; y <= y1; y++) {
        for (unsigned x = x0; x <= x1; x++) {
            size_t idx = ((size_t)y * width + x) * 4u;
            rgba[idx + 0] = 255u;
            rgba[idx + 1] = 128u;
            rgba[idx + 2] = 64u;
            rgba[idx + 3] = 12u;
        }
    }
    PortParticleCrop crop;
    CHECK(PortParticleCropFromRgba8(&rgba[0], width, height, width * 4u, true, &crop));
    unsigned padX0 = x0 > 0u ? (x0 - 1u) : 0u;
    unsigned padY0 = y0 > 0u ? (y0 - 1u) : 0u;
    unsigned padX1 = (x1 + 2u < width) ? (x1 + 2u) : width;
    unsigned padY1 = (y1 + 2u < height) ? (y1 + 2u) : height;
    bool expectCropped = !(padX0 == 0u && padY0 == 0u && padX1 == width && padY1 == height);
    CHECK(!crop.empty);
    CHECK(crop.cropped == expectCropped);
    CHECK(Near(crop.u0, (float)padX0 / (float)width));
    CHECK(Near(crop.v0, (float)padY0 / (float)height));
    CHECK(Near(crop.u1, (float)padX1 / (float)width));
    CHECK(Near(crop.v1, (float)padY1 / (float)height));

    // Opaque flag disables cropping even when buffer alpha is zero or partial.
    CHECK(PortParticleCropFromRgba8(&rgba[0], width, height, width * 4u, false, &crop));
    CHECK(!crop.empty && !crop.cropped);
    CHECK(crop.u0 == 0.0f && crop.v0 == 0.0f && crop.u1 == 1.0f && crop.v1 == 1.0f);
}

static void CheckBoundsEtc1a4(unsigned width, unsigned height, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    std::vector<uint8_t> rgba((size_t)width * height * 4u, 0u);
    for (unsigned y = y0; y <= y1; y++) {
        for (unsigned x = x0; x <= x1; x++) {
            size_t idx = ((size_t)y * width + x) * 4u;
            rgba[idx + 0] = 200u;
            rgba[idx + 1] = 100u;
            rgba[idx + 2] = 50u;
            rgba[idx + 3] = 255u;
        }
    }
    // Mirror the cache pipeline by flipping rows before PICA ETC1A4 encoding.
    TexCache::FlipRows(&rgba[0], width, height);
    std::vector<uint8_t> encoded(TexCache::EncodedBytes(true, width, height), 0u);
    CHECK(TexCache::EncodeEtc(&rgba[0], width, height, true, &encoded[0], TexCache::ENCODER_FAST_NONE));

    PortParticleCrop crop;
    CHECK(PortParticleCropFromEtc1a4(&encoded[0], width, height, &crop));
    unsigned padX0 = x0 > 0u ? (x0 - 1u) : 0u;
    unsigned padY0 = y0 > 0u ? (y0 - 1u) : 0u;
    unsigned padX1 = (x1 + 2u < width) ? (x1 + 2u) : width;
    unsigned padY1 = (y1 + 2u < height) ? (y1 + 2u) : height;
    bool expectCropped = !(padX0 == 0u && padY0 == 0u && padX1 == width && padY1 == height);
    CHECK(!crop.empty);
    CHECK(crop.cropped == expectCropped);
    CHECK(Near(crop.u0, (float)padX0 / (float)width));
    CHECK(Near(crop.v0, (float)padY0 / (float)height));
    CHECK(Near(crop.u1, (float)padX1 / (float)width));
    CHECK(Near(crop.v1, (float)padY1 / (float)height));
}

static void CheckExtractionFormats()
{
    TexCache::Initialise();

    // Centered small blob, corners, non-square power-of-two, and edge-touching regions.
    CheckBoundsRgba8(64u, 64u, 20u, 18u, 40u, 42u);
    CheckBoundsRgba8(32u, 32u, 0u, 0u, 0u, 0u);
    CheckBoundsRgba8(32u, 32u, 31u, 0u, 31u, 0u);
    CheckBoundsRgba8(32u, 32u, 0u, 31u, 0u, 31u);
    CheckBoundsRgba8(32u, 32u, 31u, 31u, 31u, 31u);
    CheckBoundsRgba8(16u, 64u, 4u, 40u, 7u, 52u);
    CheckBoundsRgba8(64u, 16u, 1u, 1u, 62u, 14u);
    CheckBoundsRgba8(8u, 8u, 0u, 0u, 7u, 7u);

    // Fully transparent RGBA8 image yields empty crop.
    std::vector<uint8_t> blank(32u * 32u * 4u, 0u);
    PortParticleCrop crop;
    CHECK(PortParticleCropFromRgba8(&blank[0], 32u, 32u, 32u * 4u, true, &crop));
    CHECK(crop.empty && crop.cropped);

    // Fully opaque RGBA8 image stays full.
    std::vector<uint8_t> opaque(16u * 16u * 4u, 255u);
    CHECK(PortParticleCropFromRgba8(&opaque[0], 16u, 16u, 16u * 4u, true, &crop));
    CHECK(!crop.empty && !crop.cropped);
    CHECK(crop.u0 == 0.0f && crop.v0 == 0.0f && crop.u1 == 1.0f && crop.v1 == 1.0f);

    // BGRA8 matches RGBA8 alpha channel bounds.
    std::vector<uint8_t> bgra(32u * 32u * 4u, 0u);
    bgra[(5u * 32u + 7u) * 4u + 3u] = 200u;
    bgra[(11u * 32u + 19u) * 4u + 3u] = 1u;
    CHECK(PortParticleCropFromBgra8(&bgra[0], 32u, 32u, 32u * 4u, true, &crop));
    CHECK(!crop.empty && crop.cropped);
    CHECK(Near(crop.u0, 6.0f / 32.0f));
    CHECK(Near(crop.v0, 4.0f / 32.0f));
    CHECK(Near(crop.u1, 21.0f / 32.0f));
    CHECK(Near(crop.v1, 13.0f / 32.0f));

    // Linear and PICA-tiled RGBA4 agree on an asymmetric corner blob.
    std::vector<uint16_t> lin4(16u * 32u, 0xfff0u);
    std::vector<uint16_t> tiled4(16u * 32u, 0xfff0u);
    for (unsigned y = 2u; y <= 6u; y++) {
        for (unsigned x = 9u; x <= 14u; x++) {
            lin4[y * 16u + x] = 0xfff3u;
            tiled4[TiledOffset8(x, 32u - 1u - y, 16u)] = 0xfff3u;
        }
    }
    PortParticleCrop cropLin, cropTiled;
    CHECK(PortParticleCropFromRgba4Linear(&lin4[0], 16u, 32u, true, &cropLin));
    CHECK(PortParticleCropFromRgba4Tiled(&tiled4[0], 16u, 32u, true, &cropTiled));
    CHECK(!cropLin.empty && cropLin.cropped);
    CHECK(Near(cropLin.u0, 8.0f / 16.0f) && Near(cropLin.u1, 1.0f));
    CHECK(Near(cropLin.v0, 1.0f / 32.0f) && Near(cropLin.v1, 8.0f / 32.0f));
    CHECK(Near(cropLin.u0, cropTiled.u0) && Near(cropLin.v0, cropTiled.v0));
    CHECK(Near(cropLin.u1, cropTiled.u1) && Near(cropLin.v1, cropTiled.v1));

    // Fully transparent RGBA4 linear and tiled images yield empty crop.
    std::vector<uint16_t> empty4(16u * 16u, 0x0000u);
    CHECK(PortParticleCropFromRgba4Linear(&empty4[0], 16u, 16u, true, &cropLin));
    CHECK(PortParticleCropFromRgba4Tiled(&empty4[0], 16u, 16u, true, &cropTiled));
    CHECK(cropLin.empty && cropTiled.empty);

    // ETC1A4 round-trip through TexCache::FlipRows and EncodeEtc.
    CheckBoundsEtc1a4(64u, 64u, 16u, 12u, 44u, 36u);
    CheckBoundsEtc1a4(32u, 32u, 0u, 0u, 3u, 2u);
    CheckBoundsEtc1a4(32u, 32u, 28u, 0u, 31u, 3u);
    CheckBoundsEtc1a4(32u, 32u, 0u, 28u, 2u, 31u);
    CheckBoundsEtc1a4(32u, 32u, 29u, 29u, 31u, 31u);
    CheckBoundsEtc1a4(16u, 64u, 4u, 48u, 9u, 60u);
    CheckBoundsEtc1a4(64u, 16u, 2u, 2u, 61u, 13u);

    // Fully transparent ETC1A4 image yields empty crop.
    std::vector<uint8_t> emptyEtc(TexCache::EncodedBytes(true, 32u, 32u), 0u);
    CHECK(PortParticleCropFromEtc1a4(&emptyEtc[0], 32u, 32u, &crop));
    CHECK(crop.empty && crop.cropped);

    // Invalid inputs safely fall back to full uncropped bounds.
    CHECK(!PortParticleCropFromRgba8(NULL, 16u, 16u, 64u, true, &crop));
    CHECK(!crop.empty && !crop.cropped);
    CHECK(!PortParticleCropFromEtc1a4(&emptyEtc[0], 12u, 16u, &crop));
    CHECK(!crop.empty && !crop.cropped);
    CHECK(!PortParticleCropFromRgba4Tiled(&empty4[0], 4u, 4u, true, &crop));
    CHECK(!crop.empty && !crop.cropped);
}

static void CheckCross(const float a[3], const float b[3], float out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float VecLen(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float QuadArea(const float tl[3], const float br[3], const float tr[3], const float bl[3])
{
    float e1[3], e2[3], e3[3], e4[3], c1[3], c2[3];
    for (int i = 0; i < 3; i++) {
        e1[i] = br[i] - tl[i];
        e2[i] = tr[i] - tl[i];
        e3[i] = tl[i] - br[i];
        e4[i] = bl[i] - br[i];
    }
    CheckCross(e1, e2, c1);
    CheckCross(e3, e4, c2);
    return 0.5f * (VecLen(c1) + VecLen(c2));
}

static void CheckQuadParityCase(float angleDeg, float sizeX, float sizeY, float rectTop, float rectBot, float rectLeft,
                                float rectRight, float u0, float v0, float u1, float v1)
{
    const float rad = angleDeg * (3.14159265f / 180.0f);
    const float c = cosf(rad);
    const float s = sinf(rad);
    // Arbitrary orthonormal basis in 3D rotated by angleDeg.
    const float baseRight[3] = {0.8f, 0.6f, 0.0f};
    const float baseUp[3] = {0.0f, 0.0f, 1.0f};
    const float center[3] = {12.5f, -7.25f, 3.75f};

    float rightAxis[3], upAxis[3];
    float left[3], right[3], top[3], bottom[3];
    for (int i = 0; i < 3; i++) {
        rightAxis[i] = c * baseRight[i] + s * baseUp[i];
        upAxis[i] = -s * baseRight[i] + c * baseUp[i];
        top[i] = upAxis[i] * (sizeY * rectTop);
        bottom[i] = upAxis[i] * (sizeY * rectBot);
        left[i] = rightAxis[i] * (sizeX * rectLeft);
        right[i] = rightAxis[i] * (sizeX * rectRight);
    }

    PortParticleCrop full = PortParticleCropFull();
    PortParticleCrop crop;
    crop.u0 = u0;
    crop.v0 = v0;
    crop.u1 = u1;
    crop.v1 = v1;
    crop.empty = false;
    crop.cropped = true;

    float ftl[3], fbr[3], ftr[3], fbl[3];
    float ctl[3], cbr[3], ctr[3], cbl[3];
    PortParticleCropQuadCorners(center, left, right, top, bottom, full, ftl, fbr, ftr, fbl);
    PortParticleCropQuadCorners(center, left, right, top, bottom, crop, ctl, cbr, ctr, cbl);

    const float fullArea = QuadArea(ftl, fbr, ftr, fbl);
    const float cropArea = QuadArea(ctl, cbr, ctr, cbl);
    const float expectRatio = (u1 - u0) * (v1 - v0);
    CHECK(Near(cropArea / fullArea, expectRatio, 0.0002f));

    // Every bilinear (s, t) point in the cropped quad matches (u, v) on the full quad.
    for (int iy = 0; iy <= 4; iy++) {
        const float t = (float)iy * 0.25f;
        const float v = v0 + (v1 - v0) * t;
        for (int ix = 0; ix <= 4; ix++) {
            const float sParam = (float)ix * 0.25f;
            const float u = u0 + (u1 - u0) * sParam;
            for (int k = 0; k < 3; k++) {
                float pCrop = (1.0f - sParam) * (1.0f - t) * ctl[k] + sParam * (1.0f - t) * ctr[k] +
                              (1.0f - sParam) * t * cbl[k] + sParam * t * cbr[k];
                float pFull = (1.0f - u) * (1.0f - v) * ftl[k] + u * (1.0f - v) * ftr[k] +
                              (1.0f - u) * v * fbl[k] + u * v * fbr[k];
                CHECK(Near(pCrop, pFull, 0.0002f));
            }
        }
    }
}

static void CheckQuadMath()
{
    // Standard symmetric spriteRect with inverted left/right signs as emitters use.
    CheckQuadParityCase(0.0f, 2.0f, 2.0f, 0.5f, -0.5f, 0.5f, -0.5f, 0.125f, 0.25f, 0.625f, 0.75f);
    CheckQuadParityCase(37.0f, 3.5f, 1.2f, 0.5f, -0.5f, 0.5f, -0.5f, 0.0f, 0.5f, 0.4f, 1.0f);
    CheckQuadParityCase(90.0f, 0.8f, 4.0f, 0.5f, -0.5f, -0.5f, 0.5f, 0.2f, 0.1f, 0.9f, 0.8f);
    CheckQuadParityCase(143.0f, 5.0f, 5.0f, 0.5f, -0.5f, 0.5f, -0.5f, 0.3f, 0.0f, 0.7f, 0.35f);
    CheckQuadParityCase(270.0f, 1.5f, 2.7f, 0.5f, -0.5f, 0.5f, -0.5f, 0.05f, 0.6f, 0.95f, 0.95f);
    // Asymmetric trail spriteRect spanning [0, 4.2] along up.
    CheckQuadParityCase(22.0f, 1.1f, 1.0f, 4.2f, 0.0f, 0.5f, -0.5f, 0.1f, 0.2f, 0.8f, 0.9f);

    // Moving-fog axis mapping swaps U along +up -> -up and V along +right -> -right.
    const float fogUp[3] = {0.0f, 0.0f, 3.0f};
    const float fogRight[3] = {5.0f, 0.0f, 0.0f};
    float u0 = 0.2f, v0 = 0.1f, u1 = 0.7f, v1 = 0.9f;
    float cU0[3], cU1[3], cV0[3], cV1[3];
    for (int i = 0; i < 3; i++) {
        PortParticleCropSpan(fogUp[i], -fogUp[i], u0, u1, &cU0[i], &cU1[i]);
        PortParticleCropSpan(fogRight[i], -fogRight[i], v0, v1, &cV0[i], &cV1[i]);
    }
    CHECK(Near(cV0[0] + cU0[0], 5.0f * (1.0f - 2.0f * v0)) && Near(cV0[2] + cU0[2], 3.0f * (1.0f - 2.0f * u0)));
    CHECK(Near(cV1[0] + cU1[0], 5.0f * (1.0f - 2.0f * v1)) && Near(cV1[2] + cU1[2], 3.0f * (1.0f - 2.0f * u1)));
}

static void CheckTableAndScope()
{
    PortParticleCropClear();
    CHECK(PortParticleCropCount() == 0u);
    CHECK(!PortParticleCropScopeActive());
    PortParticleCropScopePush(true);
    PortParticleCropScopePush(true);
    CHECK(PortParticleCropScopeActive());
    PortParticleCropScopePush(false);
    CHECK(PortParticleCropScopeActive());
    PortParticleCropScopePush(false);
    PortParticleCropScopePush(false);
    CHECK(!PortParticleCropScopeActive());

    int keys[120];
    for (int i = 0; i < 120; i++) {
        PortParticleCrop crop;
        crop.u0 = (float)i / 256.0f;
        crop.v0 = 0.1f;
        crop.u1 = 0.9f;
        crop.v1 = 0.8f;
        crop.empty = (i % 17) == 0;
        crop.cropped = true;
        PortParticleCropSet(&keys[i], crop);
    }
    CHECK(PortParticleCropCount() == 120u);

    // Deleting every other key verifies backward-shift keeps probe chains intact.
    for (int i = 0; i < 120; i += 2)
        PortParticleCropRemove(&keys[i]);
    CHECK(PortParticleCropCount() == 60u);
    for (int i = 0; i < 120; i++) {
        PortParticleCrop got = PortParticleCropGet(&keys[i]);
        if ((i & 1) == 0) {
            CHECK(!got.cropped && !got.empty && got.u0 == 0.0f && got.u1 == 1.0f);
        } else {
            CHECK(got.cropped && Near(got.u0, (float)i / 256.0f));
            CHECK(got.empty == ((i % 17) == 0));
        }
    }

    // Setting full bounds removes the entry instead of keeping redundant state.
    PortParticleCropSet(&keys[1], PortParticleCropFull());
    CHECK(PortParticleCropCount() == 59u);
    CHECK(!PortParticleCropGet(&keys[1]).cropped);

    PortParticleCropClear();
    CHECK(PortParticleCropCount() == 0u);
}

#ifdef GTASA_3DS_COUNTERS
static void CheckCounters()
{
    PortParticleCropStats s;
    PortParticleCropStatsWindow(NULL, false);
    PortParticleCropStatsWindow(NULL, true);

    PortParticleCropStatsBeginFrame();
    PortParticleCropStatsAdd(0.25f, 0.10f, 96000.0f, true, false);
    PortParticleCropStatsAdd(0.10f, 0.0f, 96000.0f, true, true);
    PortParticleCropStatsAdd(0.05f, 0.05f, 96000.0f, false, false);

    PortParticleCropStatsWindow(&s, false);
    CHECK(s.frames == 1u);
    CHECK(s.quads == 3u);
    CHECK(s.croppedQuads == 2u);
    CHECK(s.skippedEmpty == 1u);
    CHECK(Near(s.uncroppedScreens, 0.40f));
    CHECK(Near(s.croppedScreens, 0.15f));
    CHECK(Near((float)s.uncroppedPixels, 38400.0f, 1.0f));
    CHECK(Near((float)s.croppedPixels, 14400.0f, 1.0f));

    // Snap window stayed intact when periodic window cleared.
    PortParticleCropStatsWindow(&s, true);
    CHECK(s.frames == 1u && s.quads == 3u);
    PortParticleCropStatsWindow(&s, true);
    CHECK(s.frames == 0u && s.quads == 0u);
}
#endif

int main()
{
    CheckExtractionFormats();
    CheckQuadMath();
    CheckTableAndScope();
#ifdef GTASA_3DS_COUNTERS
    CheckCounters();
#endif
    if (failures) {
        fprintf(stderr, "particle_crop_3ds: %d failures\n", failures);
        return 1;
    }
    return 0;
}
