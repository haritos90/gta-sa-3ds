#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <vector>

#include "camera_copy_3ds.h"
#include "../include/render_post_3ds.h"

namespace {

int failures;

void Check(bool ok, const char *what, int line)
{
    if (!ok) {
        fprintf(stderr, "FAIL line %d: %s\n", line, what);
        failures++;
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

bool Near(float a, float b, float eps = 1e-5f)
{
    return fabsf(a - b) <= eps;
}

uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t width)
{
    uint32_t morton = (x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) |
                      ((x & 4u) << 2) | ((y & 4u) << 3);
    return ((y >> 3) * (width >> 3) + (x >> 3)) * 64u + morton;
}

// Byte-exact simulation of PICA200 GX_TextureCopy with 16-byte line/gap units
void SimulateGXTextureCopy(const uint8_t *src, uint16_t inLineUnits, uint16_t inGapUnits, uint8_t *dst,
                           uint16_t outLineUnits, uint16_t outGapUnits, size_t copyBytes)
{
    size_t inLine = (size_t)inLineUnits * 16u;
    size_t inGap = (size_t)inGapUnits * 16u;
    size_t outLine = (size_t)outLineUnits * 16u;
    size_t outGap = (size_t)outGapUnits * 16u;
    size_t copied = 0;
    size_t inPos = 0;
    size_t outPos = 0;
    size_t inChunkLeft = inLine;
    size_t outChunkLeft = outLine;
    while (copied < copyBytes) {
        size_t step = copyBytes - copied;
        if (inChunkLeft < step)
            step = inChunkLeft;
        if (outChunkLeft < step)
            step = outChunkLeft;
        memcpy(dst + outPos, src + inPos, step);
        copied += step;
        inPos += step;
        outPos += step;
        inChunkLeft -= step;
        outChunkLeft -= step;
        if (inChunkLeft == 0) {
            inPos += inGap;
            inChunkLeft = inLine;
        }
        if (outChunkLeft == 0) {
            outPos += outGap;
            outChunkLeft = outLine;
        }
    }
}

void CheckLayoutAndRejections()
{
    PortCameraCopyLayout layout;
    CHECK(PortCameraCopyBuildLayout(400, 240, 512, 256, &layout));
    CHECK(layout.texWidth == 256 && layout.texHeight == 512);
    CHECK(layout.tileRows == 50 && layout.rowOffsetTiles == 0);
    CHECK(layout.inLineUnits == 480 && layout.inGapUnits == 0);
    CHECK(layout.outLineUnits == 480 && layout.outGapUnits == 32);
    CHECK(layout.outByteOffset == 0u);
    CHECK(layout.copyBytes == 240u * 400u * 4u);
    CHECK(layout.totalBytes == 256u * 512u * 4u);
    CHECK(layout.outByteOffset + (size_t)layout.tileRows * ((size_t)layout.outLineUnits + layout.outGapUnits) * 16u <=
          layout.totalBytes);

    // Reject unaligned or out-of-range inputs
    CHECK(!PortCameraCopyBuildLayout(0, 240, 512, 256, &layout));
    CHECK(!PortCameraCopyBuildLayout(400, 240, 0, 256, &layout));
    CHECK(!PortCameraCopyBuildLayout(401, 240, 512, 256, &layout));
    CHECK(!PortCameraCopyBuildLayout(400, 239, 512, 256, &layout));
    CHECK(!PortCameraCopyBuildLayout(1032, 240, 512, 256, &layout));
    CHECK(!PortCameraCopyBuildLayout(400, 240, 512, 256, NULL));
    CHECK(!PortCameraCopyBuildScaledLayout(800, 240, 0, 240, 512, 256, &layout));
    CHECK(!PortCameraCopyBuildScaledLayout(800, 240, 400, 0, 512, 256, &layout));
}

void CheckScaledTargetRoundTrip(int srcWidth, int srcHeight, int expectTexW, int expectTexH)
{
    PortCameraCopyLayout layout;
    CHECK(PortCameraCopyBuildScaledLayout(srcWidth, srcHeight, 400, 240, 512, 256, &layout));
    CHECK(layout.texWidth == expectTexW && layout.texHeight == expectTexH);
    CHECK(layout.copyBytes == (size_t)srcWidth * (size_t)srcHeight * 4u);
    CHECK(layout.totalBytes == (size_t)expectTexW * (size_t)expectTexH * 4u);

    std::vector<uint32_t> topTarget((size_t)srcHeight * (size_t)srcWidth, 0u);
    std::vector<uint32_t> texture((size_t)expectTexW * (size_t)expectTexH, 0xdeadbeefu);

    for (int y = 0; y < srcHeight; y++) {
        for (int x = 0; x < srcWidth; x++) {
            uint32_t fbX = (uint32_t)(srcHeight - 1 - y);
            uint32_t fbY = (uint32_t)x;
            uint32_t tag = 0xff000000u | ((uint32_t)x << 12) | (uint32_t)y;
            topTarget[TiledOffset(fbX, fbY, (uint32_t)srcHeight)] = tag;
        }
    }

    SimulateGXTextureCopy((const uint8_t *)&topTarget[0], layout.inLineUnits, layout.inGapUnits,
                          (uint8_t *)&texture[0] + layout.outByteOffset, layout.outLineUnits, layout.outGapUnits,
                          layout.copyBytes);

    int mismatches = 0;
    int scaleX = srcWidth / 400;
    int scaleY = srcHeight / 240;
    for (int y = 0; y < 240; y++) {
        for (int x = 0; x < 400; x++) {
            int sx = x * scaleX;
            int sy = y * scaleY;
            float rwU = ((float)x + 0.25f) / 512.0f;
            float rwV = ((float)y + 0.25f) / 256.0f;
            float texU = 0.0f, texV = 0.0f;
            PortCameraCopyRemapUV(layout, rwU, rwV, &texU, &texV);
            int memX = (int)floorf(texU * (float)layout.texWidth);
            int memY = (int)floorf((1.0f - texV) * (float)layout.texHeight);
            if (memX < 0 || memX >= layout.texWidth || memY < 0 || memY >= layout.texHeight) {
                mismatches++;
                continue;
            }
            uint32_t got = texture[TiledOffset((uint32_t)memX, (uint32_t)memY, (uint32_t)layout.texWidth)];
            uint32_t expected = 0xff000000u | ((uint32_t)sx << 12) | (uint32_t)sy;
            if (got != expected)
                mismatches++;
        }
    }
    CHECK(mismatches == 0);
}

void CheckCornerUVs()
{
    PortCameraCopyLayout layout;
    CHECK(PortCameraCopyBuildLayout(400, 240, 512, 256, &layout));
    float u = 0.0f, v = 0.0f;

    // Top-left (0.5, 0.5)
    PortCameraCopyRemapUV(layout, 0.5f / 512.0f, 0.5f / 256.0f, &u, &v);
    CHECK(Near(u, 239.5f / 256.0f) && Near(v, 511.5f / 512.0f));

    // Top-right (399.5, 0.5)
    PortCameraCopyRemapUV(layout, 399.5f / 512.0f, 0.5f / 256.0f, &u, &v);
    CHECK(Near(u, 239.5f / 256.0f) && Near(v, 112.5f / 512.0f));

    // Bottom-left (0.5, 239.5)
    PortCameraCopyRemapUV(layout, 0.5f / 512.0f, 239.5f / 256.0f, &u, &v);
    CHECK(Near(u, 0.5f / 256.0f) && Near(v, 511.5f / 512.0f));

    // Bottom-right (399.5, 239.5)
    PortCameraCopyRemapUV(layout, 399.5f / 512.0f, 239.5f / 256.0f, &u, &v);
    CHECK(Near(u, 0.5f / 256.0f) && Near(v, 112.5f / 512.0f));
}

// Round-trip every 400x240 screen pixel through Morton tiling, GX_TextureCopy, and PICA sampling
void CheckFullScreenRoundTrip()
{
    PortCameraCopyLayout layout;
    CHECK(PortCameraCopyBuildLayout(400, 240, 512, 256, &layout));

    std::vector<uint32_t> topTarget(240u * 400u, 0u);
    std::vector<uint32_t> texture(256u * 512u, 0xdeadbeefu);

    // Mtx_OrthoTilt places game pixel (x, y) at fbX = 239 - y, fbY = x
    for (int y = 0; y < 240; y++) {
        for (int x = 0; x < 400; x++) {
            uint32_t fbX = (uint32_t)(239 - y);
            uint32_t fbY = (uint32_t)x;
            uint32_t tag = 0xff000000u | ((uint32_t)x << 12) | (uint32_t)y;
            topTarget[TiledOffset(fbX, fbY, 240u)] = tag;
        }
    }

    SimulateGXTextureCopy((const uint8_t *)&topTarget[0], layout.inLineUnits, layout.inGapUnits,
                          (uint8_t *)&texture[0] + layout.outByteOffset, layout.outLineUnits, layout.outGapUnits,
                          layout.copyBytes);

    // Sample every screen pixel (x + 0.5, y + 0.5) via RW UVs -> RemapUV -> PICA texture lookup
    int mismatches = 0;
    for (int y = 0; y < 240; y++) {
        for (int x = 0; x < 400; x++) {
            float rwU = ((float)x + 0.5f) / 512.0f;
            float rwV = ((float)y + 0.5f) / 256.0f;
            float texU = 0.0f, texV = 0.0f;
            PortCameraCopyRemapUV(layout, rwU, rwV, &texU, &texV);
            int memX = (int)floorf(texU * (float)layout.texWidth);
            // PICA200 samples v = 0 from the last stored row (height - 1)
            int memY = (int)floorf((1.0f - texV) * (float)layout.texHeight);
            if (memX < 0 || memX >= layout.texWidth || memY < 0 || memY >= layout.texHeight) {
                mismatches++;
                continue;
            }
            uint32_t got = texture[TiledOffset((uint32_t)memX, (uint32_t)memY, (uint32_t)layout.texWidth)];
            uint32_t expected = 0xff000000u | ((uint32_t)x << 12) | (uint32_t)y;
            if (got != expected)
                mismatches++;
        }
    }
    CHECK(mismatches == 0);
}

void CheckBloomBlurKernel()
{
    CHECK(PORT_BLOOM_BLUR_TAPS == 3);
    CHECK(Near(PortBloomBlurOffset(0), 0.0f));
    CHECK(PortBloomBlurOffset(1) > 1.0f && PortBloomBlurOffset(1) < 2.0f);
    CHECK(Near(PortBloomBlurOffset(2), -PortBloomBlurOffset(1)));
    CHECK(Near(PortBloomBlurWeight(1), PortBloomBlurWeight(2)));

    float sum = 0.0f;
    int sum8 = 0;
    for (int i = 0; i < PORT_BLOOM_BLUR_TAPS; i++) {
        CHECK(PortBloomBlurWeight(i) > 0.0f);
        sum += PortBloomBlurWeight(i);
        sum8 += (int)(PortBloomBlurWeight(i) * 255.0f + 0.5f);
    }
    CHECK(Near(sum, 1.0f));
    CHECK(sum8 == 255);

    // Reconstruct the 5 discrete texel weights produced under hardware bilinear filtering.
    float frac = PortBloomBlurOffset(1) - 1.0f;
    float w0 = PortBloomBlurWeight(0);
    float w1 = PortBloomBlurWeight(1) * (1.0f - frac);
    float w2 = PortBloomBlurWeight(1) * frac;
    CHECK(w0 > w1 && w1 > w2 && w2 > 0.0f);
    CHECK(Near(w0 + 2.0f * (w1 + w2), 1.0f));
}

int Clamp255(int value)
{
    return value > 255 ? 255 : value;
}

// The frame level after one layer is added, whose strength is out of 65025, with the clamp of the blend stage.
// A blend stage stores the nearest level, or cuts off what lies between two levels.
int AddLayer(int level, int added, bool rounds)
{
    return Clamp255((level * 65025 + added + (rounds ? 32512 : 0)) / 65025);
}

// The PC adds two copies of the frame, each one multiplied by its colour and alpha
int PcFilterLevel(int level, int c1, int a1, int c2, int a2)
{
    return AddLayer(AddLayer(level, level * c1 * a1, true), level * c2 * a2, true);
}

int PcQuadsLevel(int level, int add, int raise, bool rounds)
{
    level = AddLayer(level, level * add * 255, rounds);
    return AddLayer(level, level * raise * 255, rounds);
}

void CheckPcFilter()
{
    // Black colours, zero alphas and colours too faint for one level leave the frame alone
    PortPostPcFilterParams black = PortPostComputePcFilter(0, 0, 0, 128, 0, 0, 0, 128);
    PortPostPcFilterParams noAlpha = PortPostComputePcFilter(255, 200, 150, 0, 120, 80, 40, 0);
    PortPostPcFilterParams faint = PortPostComputePcFilter(0, 0, 1, 63, 1, 1, 1, 63);
    CHECK(!black.drawAdd && !black.drawRaise);
    CHECK(!noAlpha.drawAdd && !noAlpha.drawRaise);
    CHECK(!faint.drawAdd && !faint.drawRaise);

    // Daylight colours need one quad: factors 1.59, 1.43 and 1.27
    PortPostPcFilterParams noon = PortPostComputePcFilter(68, 70, 49, 254, 82, 41, 21, 254);
    CHECK(noon.drawAdd && !noon.drawRaise);
    CHECK(noon.addR == 149 && noon.addG == 111 && noon.addB == 70);

    // A factor of 2 is the most that one quad gives, and only a channel above it uses the second one
    PortPostPcFilterParams twice = PortPostComputePcFilter(255, 0, 255, 255, 0, 255, 2, 255);
    CHECK(twice.addR == 255 && twice.addG == 255 && twice.addB == 255);
    CHECK(twice.drawRaise && twice.raiseR == 0 && twice.raiseG == 0 && twice.raiseB == 1);
    PortPostPcFilterParams most = PortPostComputePcFilter(255, 255, 255, 255, 255, 255, 255, 255);
    CHECK(most.addR == 255 && most.raiseR == 128);

    // The quads give the PC's level within one, over the range of both colours, their alphas and the frame.
    // The steps share no factor with 255, so that every rounding of the quad colours is met.
    int errorRounded = 0;
    int errorCut = 0;
    for (int c1 = 0; c1 < 256; c1 += 14) {
        for (int a1 = 0; a1 < 256; a1 += 13) {
            for (int c2 = 0; c2 < 256; c2 += 11) {
                for (int a2 = 0; a2 < 256; a2 += 16) {
                    unsigned char add, raise;
                    PortPostSplitPcFactor((unsigned char)c1, (unsigned char)a1, (unsigned char)c2, (unsigned char)a2,
                                          &add, &raise);
                    for (int level = 0; level < 256; level += 3) {
                        int original = PcFilterLevel(level, c1, a1, c2, a2);
                        errorRounded = std::max(errorRounded, abs(PcQuadsLevel(level, add, raise, true) - original));
                        errorCut = std::max(errorCut, abs(PcQuadsLevel(level, add, raise, false) - original));
                    }
                }
            }
        }
    }
    CHECK(errorRounded <= 1);
    CHECK(errorCut <= 2);
}

float Ps2Factor(int c1, int c2, int a2)
{
    return c1 / 128.0f + (a2 / 2.0f) / 128.0f * (c2 / 128.0f);
}

// The frame level after both quads, each blended and rounded to a whole level as the GPU stores it
int BlendPs2Quads(int level, int doubled, int gain)
{
    level = Clamp255(level + (level * doubled + 127) / 255);
    return Clamp255((2 * level * gain + 127) / 255);
}

void CheckPs2Filter()
{
    // One quad covers the usual colours: factors 1.17, 0.87, and 0.55
    PortPostPs2FilterParams day = PortPostComputePs2Filter(68, 70, 49, 82, 41, 21, 254);
    CHECK(!day.drawDouble && day.doubleR == 0 && day.doubleG == 0 && day.doubleB == 0);
    CHECK(Near(Ps2Factor(68, 82, 254), 1.17f, 0.01f) && Near(day.gainR / 127.5f, 1.17f, 0.01f));
    CHECK(Near(Ps2Factor(70, 41, 254), 0.87f, 0.01f) && Near(day.gainG / 127.5f, 0.87f, 0.01f));
    CHECK(Near(Ps2Factor(49, 21, 254), 0.55f, 0.01f) && Near(day.gainB / 127.5f, 0.55f, 0.01f));

    // No colour gives black, and an empty second filter leaves the first one alone
    PortPostPs2FilterParams black = PortPostComputePs2Filter(0, 0, 0, 0, 0, 0, 254);
    CHECK(!black.drawDouble && black.gainR == 0 && black.gainG == 0 && black.gainB == 0);
    PortPostPs2FilterParams noColour = PortPostComputePs2Filter(128, 64, 32, 0, 0, 0, 254);
    PortPostPs2FilterParams noStrength = PortPostComputePs2Filter(128, 64, 32, 255, 255, 255, 0);
    CHECK(noColour.gainR == 128 && noColour.gainG == 64 && noColour.gainB == 32 && !noColour.drawDouble);
    CHECK(memcmp(&noColour, &noStrength, sizeof(noColour)) == 0);

    // The colours that night and infrared vision set keep the frame as it is
    PortPostPs2FilterParams vision = PortPostComputePs2Filter(64, 64, 64, 64, 64, 64, 254);
    CHECK(!vision.drawDouble && vision.gainR == 127 && vision.gainG == 127 && vision.gainB == 127);

    // Only a channel above a factor of 2 is doubled first
    PortPostPs2FilterParams night = PortPostComputePs2Filter(102, 132, 227, 4, 85, 95, 254);
    CHECK(night.drawDouble && night.doubleR == 0 && night.doubleG == 0 && night.doubleB == 255);
    PortPostPs2FilterParams most = PortPostComputePs2Filter(255, 255, 255, 255, 255, 255, 255);
    CHECK(most.drawDouble && most.doubleR == 255 && most.gainR == 254);

    // Every split gives the exact product within one level
    static const int strengths[] = {0, 1, 100, 127, 200, 254, 255};
    float factorError = 0.0f;
    int levelError = 0;
    for (int s = 0; s < (int)(sizeof(strengths) / sizeof(strengths[0])); s++) {
        for (int c1 = 0; c1 < 256; c1++) {
            for (int c2 = 0; c2 < 256; c2++) {
                unsigned char doubled, gain;
                PortPostSplitPs2Factor((unsigned char)c1, (unsigned char)c2, (unsigned char)strengths[s], &doubled,
                                       &gain);
                const float factor = Ps2Factor(c1, c2, strengths[s]);
                const float split = (1.0f + doubled / 255.0f) * (gain / 127.5f);
                // The brightest level that the factor does not already push to white has the largest error
                const float brightest = factor > 1.0f ? 255.0f / factor : 255.0f;
                const float error = fabsf(split - factor) * brightest;
                if (error > factorError)
                    factorError = error;
                for (int level = 0; level < 256; level += 5) {
                    const int exact = Clamp255((int)(level * factor + 0.5f));
                    const int off = abs(BlendPs2Quads(level, doubled, gain) - exact);
                    if (off > levelError)
                        levelError = off;
                }
            }
        }
    }
    printf("PS2 filter: largest error %.3f levels before rounding, %d after\n", factorError, levelError);
    CHECK(factorError <= 1.001f);
    CHECK(levelError <= 1);
}

void CheckCameraCopyReleasePolicy()
{
    // Unallocated camera copy never triggers release.
    CHECK(!PortCameraCopyShouldRelease(false, false, false, false, 100u));
    // Explicitly disabled camera copy releases immediately.
    CHECK(PortCameraCopyShouldRelease(true, false, true, true, 0u));
    CHECK(PortCameraCopyShouldRelease(true, false, false, false, 0u));
    // Active camera copy is never released while in use.
    CHECK(!PortCameraCopyShouldRelease(true, true, false, true, 100u));
    CHECK(!PortCameraCopyShouldRelease(true, true, true, true, 100u));
    // With bloom off, idle camera copy releases after the short idle window.
    CHECK(!PortCameraCopyShouldRelease(true, true, false, false, PORT_CAMERA_COPY_IDLE_RELEASE_FRAMES - 1u));
    CHECK(PortCameraCopyShouldRelease(true, true, false, false, PORT_CAMERA_COPY_IDLE_RELEASE_FRAMES));
    // With bloom on, camera copy stays resident across brief pauses and releases after sustained idle.
    CHECK(!PortCameraCopyShouldRelease(true, true, true, false, PORT_CAMERA_COPY_IDLE_RELEASE_FRAMES));
    CHECK(!PortCameraCopyShouldRelease(true, true, true, false, PORT_CAMERA_COPY_BLOOM_IDLE_RELEASE_FRAMES - 1u));
    CHECK(PortCameraCopyShouldRelease(true, true, true, false, PORT_CAMERA_COPY_BLOOM_IDLE_RELEASE_FRAMES));
}

}  // namespace

int main()
{
    CheckLayoutAndRejections();
    CheckCornerUVs();
    CheckFullScreenRoundTrip();
    CheckScaledTargetRoundTrip(400, 480, 512, 512);
    CheckScaledTargetRoundTrip(800, 240, 256, 1024);
    CheckBloomBlurKernel();
    CheckPcFilter();
    CheckPs2Filter();
    CheckCameraCopyReleasePolicy();
    if (failures)
        fprintf(stderr, "%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
