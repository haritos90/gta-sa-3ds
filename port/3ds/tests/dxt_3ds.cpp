#include "../source/dxt_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int failures;

static void CheckPixel(const char *name, const unsigned char pixel[4], int red, int green, int blue, int alpha)
{
    if (pixel[0] != red || pixel[1] != green || pixel[2] != blue || pixel[3] != alpha) {
        fprintf(stderr, "%s: got %u,%u,%u,%u expected %d,%d,%d,%d\n", name, pixel[0], pixel[1], pixel[2], pixel[3], red,
                green, blue, alpha);
        failures++;
    }
}

static void CheckThreeColor(bool punchThrough)
{
    unsigned char colors[4][4] = {
        {8, 0, 0, 255}, {255, 0, 0, 255}, {0, 0, 0, 0}, {0, 0, 0, 0},
    };
    PortDxtInterpolate(0x0800, 0xf800, false, punchThrough, colors);
    CheckPixel("three-color midpoint", colors[2], 131, 0, 0, 255);
    CheckPixel(punchThrough ? "punch-through index 3" : "opaque index 3", colors[3], 0, 0, 0,
               punchThrough ? 0 : 255);
}

static void CheckFourColorTruncation()
{
    unsigned char colors[4][4] = {
        {255, 0, 0, 255}, {8, 0, 0, 255}, {0, 0, 0, 0}, {0, 0, 0, 0},
    };
    PortDxtInterpolate(0xf800, 0x0800, false, false, colors);
    CheckPixel("four-color first interpolation", colors[2], 172, 0, 0, 255);
    CheckPixel("four-color second interpolation", colors[3], 90, 0, 0, 255);
}

static void CheckSharedFourColor()
{
    unsigned char colors[4][4] = {
        {8, 0, 0, 255}, {255, 0, 0, 255}, {0, 0, 0, 0}, {0, 0, 0, 0},
    };
    PortDxtInterpolate(0x0800, 0xf800, true, false, colors);
    CheckPixel("shared four-color first interpolation", colors[2], 90, 0, 0, 255);
    CheckPixel("shared four-color second interpolation", colors[3], 172, 0, 0, 255);
}

static void CheckEqualEndpoints()
{
    unsigned char colors[4][4] = {
        {8, 0, 0, 255}, {8, 0, 0, 255}, {0, 0, 0, 0}, {0, 0, 0, 0},
    };
    PortDxtInterpolate(0x0800, 0x0800, false, false, colors);
    CheckPixel("equal DXT1 midpoint", colors[2], 8, 0, 0, 255);
    CheckPixel("equal DXT1 index 3", colors[3], 0, 0, 0, 255);

    PortDxtInterpolate(0x0800, 0x0800, true, false, colors);
    CheckPixel("equal shared midpoint", colors[2], 8, 0, 0, 255);
    CheckPixel("equal shared index 3", colors[3], 8, 0, 0, 255);
}

static void CheckTexelPacking()
{
    // Pure black and white stay exact at all Bayer positions
    for (unsigned int y = 0; y < 2; y++) {
        for (unsigned int x = 0; x < 2; x++) {
            if (PortPackRgb565Dither(0, 0, 0, x, y) != 0x0000 ||
                PortPackRgb565Dither(255, 255, 255, x, y) != 0xffff ||
                PortPackRgba4Dither(0, 0, 0, 0, x, y) != 0x0000 ||
                PortPackRgba4Dither(255, 255, 255, 255, x, y) != 0xffff) {
                fprintf(stderr, "endpoint mismatch at %u,%u\n", x, y);
                failures++;
            }
        }
    }
    // Alpha 0 and 255 stay exact; intermediate alpha rounds without dithering
    for (int a = 0; a < 256; a++) {
        unsigned int expected = a == 0 ? 0u : (a == 255 ? 15u : ((unsigned int)a * 15u + 127u) / 255u);
        for (unsigned int y = 0; y < 2; y++) {
            for (unsigned int x = 0; x < 2; x++) {
                unsigned int got = PortPackRgba4Dither(128, 128, 128, (unsigned char)a, x, y) & 15u;
                if (got != expected) {
                    fprintf(stderr, "alpha %d at %u,%u: got %u expected %u\n", a, x, y, got, expected);
                    failures++;
                }
            }
        }
    }
    // Zero global bias across 0..255 on 5-bit, 6-bit, and 4-bit channels
    long sum5 = 0, sum6 = 0, sum4 = 0;
    for (int c = 0; c < 256; c++) {
        for (unsigned int y = 0; y < 2; y++) {
            for (unsigned int x = 0; x < 2; x++) {
                unsigned short p565 = PortPackRgb565Dither((unsigned char)c, (unsigned char)c, (unsigned char)c, x, y);
                unsigned short p4444 = PortPackRgba4Dither((unsigned char)c, (unsigned char)c, (unsigned char)c, 255, x, y);
                sum5 += (p565 >> 11) & 31;
                sum6 += (p565 >> 5) & 63;
                sum4 += (p4444 >> 12) & 15;
            }
        }
    }
    if (sum5 != 4L * 256L * 31L / 2L || sum6 != 4L * 256L * 63L / 2L || sum4 != 4L * 256L * 15L / 2L) {
        fprintf(stderr, "dither bias mismatch: %ld %ld %ld\n", sum5, sum6, sum4);
        failures++;
    }
    // GPU_RGBA8 word layout: R bits 31..24, G 23..16, B 15..8, A 7..0
    unsigned int packed = PortPackRgba8(0x11, 0x22, 0x33, 0x44);
    if (packed != 0x11223344u) {
        fprintf(stderr, "rgba8 pack: got 0x%08x\n", packed);
        failures++;
    }
    unsigned char bgra[4];
    PortUnpackRgba8Bgra(packed, true, bgra);
    CheckPixel("rgba8 unpack bgra alpha", bgra, 0x33, 0x22, 0x11, 0x44);
    PortUnpackRgba8Bgra(packed, false, bgra);
    CheckPixel("rgba8 unpack bgra opaque", bgra, 0x33, 0x22, 0x11, 255);
}

static void ReferenceDecodeTiled(void *dst, unsigned int dstWidth, unsigned int dstHeight, PortDxtGpuFormat dstFmt,
                                 bool alpha, const unsigned char *source, unsigned int srcWidth, unsigned int srcHeight,
                                 unsigned int dxtFormat)
{
    const unsigned int blockSize = dxtFormat == PORT_DXT_FMT_DXT1 ? 8u : 16u;
    const unsigned int blocksX = (srcWidth + 3u) >> 2;
    const unsigned int blocksY = (srcHeight + 3u) >> 2;
    const unsigned int usedW = srcWidth < dstWidth ? srcWidth : dstWidth;
    const unsigned int usedH = srcHeight < dstHeight ? srcHeight : dstHeight;
    std::vector<unsigned char> linear((size_t)usedW * usedH * 4u, 0);

    for (unsigned int by = 0; by < blocksY; by++) {
        for (unsigned int bx = 0; bx < blocksX; bx++) {
            const unsigned char *block = source + ((size_t)by * blocksX + bx) * blockSize;
            unsigned char rgba[16][4];
            if (dxtFormat == PORT_DXT_FMT_DXT1) {
                PortDxtDecodeColorBlock(block, rgba, false, alpha);
            } else {
                PortDxtDecodeColorBlock(block + 8, rgba, true, false);
                PortDxtDecodeAlphaBlock(block, dxtFormat, rgba);
            }
            for (unsigned int py = 0; py < 4u; py++) {
                unsigned int y = by * 4u + py;
                if (y >= usedH)
                    continue;
                for (unsigned int px = 0; px < 4u; px++) {
                    unsigned int x = bx * 4u + px;
                    if (x >= usedW)
                        continue;
                    unsigned char *out = &linear[((size_t)y * usedW + x) * 4u];
                    out[0] = rgba[py * 4u + px][0];
                    out[1] = rgba[py * 4u + px][1];
                    out[2] = rgba[py * 4u + px][2];
                    out[3] = alpha ? rgba[py * 4u + px][3] : 255u;
                }
            }
        }
    }

    // Write every tiled texel including clamped sub-8 padding using reference per-texel Morton math.
    for (unsigned int y = 0; y < dstHeight; y++) {
        unsigned int sy = y < usedH ? y : usedH - 1u;
        for (unsigned int x = 0; x < dstWidth; x++) {
            unsigned int sx = x < usedW ? x : usedW - 1u;
            const unsigned char *c = &linear[((size_t)sy * usedW + sx) * 4u];
            unsigned int tiledY = dstHeight - 1u - y;
            unsigned int offset = (tiledY >> 3) * (dstWidth >> 3) * 64u + (x >> 3) * 64u + PortDxtTiledXBits(x) +
                                  PortDxtTiledYBits(tiledY);
            if (dstFmt == PORT_DXT_GPU_RGBA8)
                ((uint32_t *)dst)[offset] = PortPackRgba8(c[0], c[1], c[2], c[3]);
            else if (dstFmt == PORT_DXT_GPU_RGB565)
                ((uint16_t *)dst)[offset] = PortPackRgb565Dither(c[0], c[1], c[2], x, y);
            else
                ((uint16_t *)dst)[offset] = PortPackRgba4Dither(c[0], c[1], c[2], c[3], x, y);
        }
    }
}

static void CheckDxtLevelBytesAndDecode()
{
    // Verify compressed byte sizing for DXT1/DXT3/DXT5 and rejection of invalid dimensions/formats.
    if (PortDxtLevelBytes(0, 8, PORT_DXT_FMT_DXT1) != 0 || PortDxtLevelBytes(8, 0, PORT_DXT_FMT_DXT5) != 0 ||
        PortDxtLevelBytes(8, 8, 0x12345678u) != 0 || PortDxtLevelBytes(1, 1, PORT_DXT_FMT_DXT1) != 8 ||
        PortDxtLevelBytes(4, 4, PORT_DXT_FMT_DXT1) != 8 || PortDxtLevelBytes(5, 5, PORT_DXT_FMT_DXT1) != 32 ||
        PortDxtLevelBytes(1, 1, PORT_DXT_FMT_DXT3) != 16 || PortDxtLevelBytes(8, 8, PORT_DXT_FMT_DXT5) != 64) {
        fprintf(stderr, "PortDxtLevelBytes mismatch\n");
        failures++;
    }

    const unsigned int dxtFormats[3] = {PORT_DXT_FMT_DXT1, PORT_DXT_FMT_DXT3, PORT_DXT_FMT_DXT5};
    const PortDxtGpuFormat gpuFormats[3] = {PORT_DXT_GPU_RGBA8, PORT_DXT_GPU_RGB565, PORT_DXT_GPU_RGBA4};
    struct DimCase {
        unsigned int srcW;
        unsigned int srcH;
        unsigned int dstW;
        unsigned int dstH;
    };
    const DimCase cases[] = {
        {1, 1, 8, 8},
        {2, 2, 8, 8},
        {4, 4, 8, 8},
        {6, 6, 8, 8},
        {4, 16, 8, 16},
        {16, 4, 16, 8},
        {8, 8, 8, 8},
        {16, 8, 16, 8},
        {16, 16, 16, 16},
    };

    for (unsigned int c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        const DimCase &dc = cases[c];
        for (int df = 0; df < 3; df++) {
            const size_t req = PortDxtLevelBytes(dc.srcW, dc.srcH, dxtFormats[df]);
            std::vector<unsigned char> src(req);
            unsigned int seed = 0x13579bdfu + c * 97u + (unsigned int)df * 13u;
            for (size_t i = 0; i < req; i++) {
                seed = seed * 1664525u + 1013904223u;
                src[i] = (unsigned char)(seed >> 24);
            }
            for (int gf = 0; gf < 3; gf++) {
                const size_t texelBytes = gpuFormats[gf] == PORT_DXT_GPU_RGBA8 ? 4u : 2u;
                const size_t outBytes = (size_t)dc.dstW * dc.dstH * texelBytes;
                std::vector<unsigned char> actual(outBytes, 0xcdu);
                std::vector<unsigned char> expected(outBytes, 0xeeu);
                // Truncated compressed data must be rejected without touching the destination.
                if (PortDxtDecodeTiled(&actual[0], dc.dstW, dc.dstH, gpuFormats[gf], true, &src[0], req - 1u, dc.srcW,
                                       dc.srcH, dxtFormats[df], NULL)) {
                    fprintf(stderr, "accepted truncated DXT %ux%u fmt=%d\n", dc.srcW, dc.srcH, df);
                    failures++;
                }
                for (int alpha = 0; alpha < 2; alpha++) {
                    memset(&actual[0], 0xcdu, outBytes);
                    memset(&expected[0], 0xeeu, outBytes);
                    unsigned int crop[5] = {0, 0, 0, 0, 0};
                    if (!PortDxtDecodeTiled(&actual[0], dc.dstW, dc.dstH, gpuFormats[gf], alpha != 0, &src[0], req,
                                            dc.srcW, dc.srcH, dxtFormats[df], crop)) {
                        fprintf(stderr, "PortDxtDecodeTiled failed %ux%u->%ux%u fmt=%d gf=%d\n", dc.srcW, dc.srcH,
                                dc.dstW, dc.dstH, df, gf);
                        failures++;
                        continue;
                    }
                    ReferenceDecodeTiled(&expected[0], dc.dstW, dc.dstH, gpuFormats[gf], alpha != 0, &src[0], dc.srcW,
                                         dc.srcH, dxtFormats[df]);
                    if (memcmp(&actual[0], &expected[0], outBytes) != 0) {
                        fprintf(stderr, "tiled decode mismatch %ux%u->%ux%u fmt=%d gf=%d alpha=%d\n", dc.srcW, dc.srcH,
                                dc.dstW, dc.dstH, df, gf, alpha);
                        failures++;
                    }
                    if (!alpha && (!crop[4] || crop[0] != 0 || crop[1] != 0 || crop[2] != dc.srcW - 1u ||
                                   crop[3] != dc.srcH - 1u)) {
                        fprintf(stderr, "opaque crop bounds mismatch %ux%u\n", dc.srcW, dc.srcH);
                        failures++;
                    }
                }
            }
        }
    }
}

int main()
{
    CheckThreeColor(false);
    CheckThreeColor(true);
    CheckFourColorTruncation();
    CheckSharedFourColor();
    CheckEqualEndpoints();
    CheckTexelPacking();
    CheckDxtLevelBytesAndDecode();
    if (failures)
        return 1;
    printf("dxt color ok\n");
    return 0;
}
