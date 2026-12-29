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
                if (c == 0u && gf == 0 &&
                    (PortDxtDecodeTiled(&actual[0], 4104u, 8u, gpuFormats[gf], true, &src[0], req, dc.srcW, dc.srcH,
                                        dxtFormats[df], NULL) ||
                     PortDxtDecodeTiled(&actual[0], 8u, 4104u, gpuFormats[gf], true, &src[0], req, dc.srcW, dc.srcH,
                                        dxtFormats[df], NULL))) {
                    fprintf(stderr, "accepted oversized DXT destination fmt=%d\n", df);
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

static unsigned int TiledOffsetRef(unsigned int x, unsigned int y, unsigned int dstW, unsigned int dstH)
{
    const unsigned int tiledY = dstH - 1u - y;
    return (tiledY >> 3) * (dstW >> 3) * 64u + (x >> 3) * 64u + PortDxtTiledXBits(x) + PortDxtTiledYBits(tiledY);
}

static void ReferencePaletteDecodeTiled(void *dst, unsigned int dstWidth, unsigned int dstHeight,
                                        PortDxtGpuFormat dstFmt, bool alpha, const unsigned char *palette,
                                        const unsigned char *source, size_t sourceBytes, unsigned int srcWidth,
                                        unsigned int srcHeight, PortPaletteFormat palFormat)
{
    const size_t pixelCount = (size_t)srcWidth * (size_t)srcHeight;
    const bool packed4 = palFormat == PORT_PAL_4 && sourceBytes < pixelCount;
    const unsigned int mask = palFormat == PORT_PAL_4 ? 31u : 255u;
    size_t pitch = srcWidth;
    if (!packed4 && sourceBytes % srcHeight == 0u && sourceBytes / srcHeight > pitch)
        pitch = sourceBytes / srcHeight;
    for (unsigned int y = 0u; y < dstHeight; y++) {
        const unsigned int sy = y < srcHeight ? y : srcHeight - 1u;
        for (unsigned int x = 0u; x < dstWidth; x++) {
            const unsigned int sx = x < srcWidth ? x : srcWidth - 1u;
            unsigned int idx;
            if (packed4) {
                const size_t pi = (size_t)sy * srcWidth + sx;
                idx = (unsigned int)((source[pi >> 1] >> ((pi & 1u) * 4u)) & 15u);
            } else {
                idx = (unsigned int)(source[(size_t)sy * pitch + sx] & mask);
            }
            const unsigned char *c = palette + idx * 4u;
            const unsigned char a = alpha ? c[3] : 255u;
            const unsigned int offset = TiledOffsetRef(x, y, dstWidth, dstHeight);
            if (dstFmt == PORT_DXT_GPU_RGBA8)
                ((uint32_t *)dst)[offset] = PortPackRgba8(c[0], c[1], c[2], a);
            else if (dstFmt == PORT_DXT_GPU_RGB565)
                ((uint16_t *)dst)[offset] = PortPackRgb565Dither(c[0], c[1], c[2], x, y);
            else
                ((uint16_t *)dst)[offset] = PortPackRgba4Dither(c[0], c[1], c[2], a, x, y);
        }
    }
}

static void CheckNativePaletteFormatAndAlpha()
{
    // Converted PS2 textures carry D3D9 RGBA/XRGB format alongside PAL4 or PAL8 raster flags.
    if (PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x4600u, PORT_D3DFMT_X8R8G8B8, 0u) != PORT_PAL_4 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0xc500u, PORT_D3DFMT_A8R8G8B8, 1u) != PORT_PAL_4 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x2600u, PORT_D3DFMT_X8R8G8B8, 0u) != PORT_PAL_8 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0xa500u, PORT_D3DFMT_A8R8G8B8, 1u) != PORT_PAL_8 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x6500u, PORT_D3DFMT_A8R8G8B8, 1u) != PORT_PAL_8) {
        fprintf(stderr, "D3D9 palettised header classification mismatch\n");
        failures++;
    }
    // D3D9 P8 format identifies PAL8 even without raster palette bits set.
    if (PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x0500u, PORT_D3DFMT_P8, 1u) != PORT_PAL_8 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x2500u, PORT_D3DFMT_P8, 0u) != PORT_PAL_8) {
        fprintf(stderr, "D3DFMT_P8 classification mismatch\n");
        failures++;
    }
    // D3D8 palettised headers require compression flags to be zero.
    if (PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D8, 0x2600u, 0u, 0u) != PORT_PAL_8 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D8, 0x4500u, 1u, 0u) != PORT_PAL_4 ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D8, 0x2500u, 1u, 1u) != PORT_PAL_NONE) {
        fprintf(stderr, "D3D8 palettised classification mismatch\n");
        failures++;
    }
    // Non-palettised D3D9 formats and unknown platform identifiers return PORT_PAL_NONE.
    if (PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x0500u, PORT_D3DFMT_A8R8G8B8, 1u) != PORT_PAL_NONE ||
        PortNativePaletteFormat(PORT_NATIVE_PLATFORM_D3D9, 0x0200u, PORT_DXT_FMT_DXT1, 0u) != PORT_PAL_NONE ||
        PortNativePaletteFormat(0x00325350u, 0x2500u, PORT_D3DFMT_P8, 1u) != PORT_PAL_NONE) {
        fprintf(stderr, "non-palettised classification mismatch\n");
        failures++;
    }
    // Alpha detection matches D3D9 and D3D8 declared-alpha rules.
    if (PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_X8R8G8B8, 0u) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_X8R8G8B8, 1u, false) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_X8R8G8B8, 1u, true) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_X8R8G8B8, 0u, true) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_R5G6B5, 1u, false) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_X1R5G5B5, 1u, false) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_L8, 1u, false) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_DXT_FMT_DXT2, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_DXT_FMT_DXT4, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_A1R5G5B5, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_A4R4G4B4, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_A8R8G8B8, 1u) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_P8, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D9, PORT_D3DFMT_P8, 1u) ||
        PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D8, 0u, 0u) ||
        !PortNativeHasAlpha(PORT_NATIVE_PLATFORM_D3D8, 1u, 0u)) {
        fprintf(stderr, "PortNativeHasAlpha mismatch\n");
        failures++;
    }
    // Palette sizes and minimum level byte counts reject zero and overflowing dimensions.
    if (PortPaletteEntryCount(PORT_PAL_8) != 256u || PortPaletteBytes(PORT_PAL_8) != 1024u ||
        PortPaletteEntryCount(PORT_PAL_4) != 32u || PortPaletteBytes(PORT_PAL_4) != 128u ||
        PortPaletteEntryCount(PORT_PAL_NONE) != 0u || PortPaletteBytes(PORT_PAL_NONE) != 0u ||
        PortPaletteBytes((PortPaletteFormat)99) != 0u || PortPaletteLevelMinBytes(0u, 8u, PORT_PAL_8) != 0u ||
        PortPaletteLevelMinBytes(8u, 0u, PORT_PAL_4) != 0u ||
        PortPaletteLevelMinBytes(65536u, 65536u, PORT_PAL_8) != 0u ||
        PortPaletteLevelMinBytes(0xffffffffu, 0xffffffffu, PORT_PAL_8) != 0u ||
        PortPaletteLevelMinBytes(8u, 8u, PORT_PAL_NONE) != 0u ||
        PortPaletteLevelMinBytes(8u, 8u, PORT_PAL_8) != 64u ||
        PortPaletteLevelMinBytes(8u, 8u, PORT_PAL_4) != 32u ||
        PortPaletteLevelMinBytes(1u, 1u, PORT_PAL_4) != 1u ||
        PortPaletteLevelMinBytes(3u, 3u, PORT_PAL_4) != 5u) {
        fprintf(stderr, "palette sizing mismatch\n");
        failures++;
    }
}

static void CheckPaletteExactPixels()
{
    unsigned char pal8[256 * 4];
    for (unsigned int i = 0u; i < 256u; i++) {
        pal8[i * 4u + 0u] = (unsigned char)i;
        pal8[i * 4u + 1u] = (unsigned char)(255u - i);
        pal8[i * 4u + 2u] = (unsigned char)((i * 3u + 17u) & 255u);
        pal8[i * 4u + 3u] = (unsigned char)((i & 7u) * 32u);
    }

    // Decode 8-bit PAL8 into RGBA8 and verify exact RGBA channel order and alpha handling.
    unsigned char src8[8 * 8];
    for (unsigned int y = 0u; y < 8u; y++)
        for (unsigned int x = 0u; x < 8u; x++)
            src8[y * 8u + x] = (unsigned char)((y * 19u + x * 7u + 1u) & 255u);

    uint32_t out8[8 * 8];
    memset(out8, 0, sizeof(out8));
    if (!PortPaletteDecodeTiled(out8, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, sizeof(pal8), src8, sizeof(src8), 8u, 8u,
                                PORT_PAL_8, NULL)) {
        fprintf(stderr, "PAL8 alpha decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 8u; y++) {
            for (unsigned int x = 0u; x < 8u; x++) {
                const unsigned int idx = src8[y * 8u + x];
                const unsigned char *c = pal8 + idx * 4u;
                const uint32_t expected = PortPackRgba8(c[0], c[1], c[2], c[3]);
                const uint32_t got = out8[TiledOffsetRef(x, y, 8u, 8u)];
                if (got != expected) {
                    fprintf(stderr, "PAL8 alpha pixel %u,%u: got 0x%08x expected 0x%08x\n", x, y, got, expected);
                    failures++;
                }
            }
        }
    }

    // Opaque PAL8 forces alpha to 255 even when palette entries carry lower alpha values.
    memset(out8, 0, sizeof(out8));
    if (!PortPaletteDecodeTiled(out8, 8u, 8u, PORT_DXT_GPU_RGBA8, false, pal8, sizeof(pal8), src8, sizeof(src8), 8u, 8u,
                                PORT_PAL_8, NULL)) {
        fprintf(stderr, "PAL8 opaque decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 8u; y++) {
            for (unsigned int x = 0u; x < 8u; x++) {
                const unsigned int idx = src8[y * 8u + x];
                const unsigned char *c = pal8 + idx * 4u;
                const uint32_t expected = PortPackRgba8(c[0], c[1], c[2], 255u);
                const uint32_t got = out8[TiledOffsetRef(x, y, 8u, 8u)];
                if (got != expected) {
                    fprintf(stderr, "PAL8 opaque pixel %u,%u: got 0x%08x expected 0x%08x\n", x, y, got, expected);
                    failures++;
                }
            }
        }
    }

    // Decode packed 4-bit PAL4 with low nibble first and verify odd 3x3 clamping to 8x8.
    unsigned char pal4[32 * 4];
    memcpy(pal4, pal8, sizeof(pal4));
    const unsigned char packed3x3[5] = {0x21u, 0x43u, 0x65u, 0x87u, 0x09u};
    uint32_t out4[8 * 8];
    memset(out4, 0, sizeof(out4));
    if (!PortPaletteDecodeTiled(out4, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, sizeof(pal4), packed3x3,
                                sizeof(packed3x3), 3u, 3u, PORT_PAL_4, NULL)) {
        fprintf(stderr, "PAL4 packed 3x3 decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 8u; y++) {
            const unsigned int sy = y < 3u ? y : 2u;
            for (unsigned int x = 0u; x < 8u; x++) {
                const unsigned int sx = x < 3u ? x : 2u;
                const unsigned int idx = sy * 3u + sx + 1u;
                const unsigned char *c = pal4 + idx * 4u;
                const uint32_t expected = PortPackRgba8(c[0], c[1], c[2], c[3]);
                const uint32_t got = out4[TiledOffsetRef(x, y, 8u, 8u)];
                if (got != expected) {
                    fprintf(stderr, "PAL4 packed %u,%u: got 0x%08x expected 0x%08x\n", x, y, got, expected);
                    failures++;
                }
            }
        }
    }

    // Decode unpacked 4-bit PAL4 exercising all 32 palette slots and masking high index bits.
    unsigned char unpacked4[8 * 8];
    for (unsigned int i = 0u; i < 64u; i++)
        unpacked4[i] = (unsigned char)((i & 31u) | ((i & 3u) << 5));
    memset(out4, 0, sizeof(out4));
    if (!PortPaletteDecodeTiled(out4, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, sizeof(pal4), unpacked4,
                                sizeof(unpacked4), 8u, 8u, PORT_PAL_4, NULL)) {
        fprintf(stderr, "PAL4 unpacked decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 8u; y++) {
            for (unsigned int x = 0u; x < 8u; x++) {
                const unsigned int idx = unpacked4[y * 8u + x] & 31u;
                const unsigned char *c = pal4 + idx * 4u;
                const uint32_t expected = PortPackRgba8(c[0], c[1], c[2], c[3]);
                const uint32_t got = out4[TiledOffsetRef(x, y, 8u, 8u)];
                if (got != expected) {
                    fprintf(stderr, "PAL4 unpacked %u,%u: got 0x%08x expected 0x%08x\n", x, y, got, expected);
                    failures++;
                }
            }
        }
    }

    // Respect wider row pitch on unpacked PAL8 and PAL4 levels while ignoring padding bytes.
    unsigned char pitched[4 * 8];
    memset(pitched, 0xee, sizeof(pitched));
    for (unsigned int y = 0u; y < 4u; y++)
        for (unsigned int x = 0u; x < 4u; x++)
            pitched[y * 8u + x] = (unsigned char)(y * 4u + x + 1u);
    memset(out8, 0, sizeof(out8));
    if (!PortPaletteDecodeTiled(out8, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, sizeof(pal8), pitched, sizeof(pitched),
                                4u, 4u, PORT_PAL_8, NULL)) {
        fprintf(stderr, "PAL8 pitched decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 4u; y++) {
            for (unsigned int x = 0u; x < 4u; x++) {
                const unsigned int idx = y * 4u + x + 1u;
                const unsigned char *c = pal8 + idx * 4u;
                if (out8[TiledOffsetRef(x, y, 8u, 8u)] != PortPackRgba8(c[0], c[1], c[2], c[3])) {
                    fprintf(stderr, "PAL8 pitched pixel mismatch at %u,%u\n", x, y);
                    failures++;
                }
            }
        }
    }

    // Track particle crop bounds only over non-transparent source texels within srcWidth x srcHeight.
    unsigned char cropPal[256 * 4];
    memset(cropPal, 0, sizeof(cropPal));
    cropPal[1 * 4 + 0] = 200u;
    cropPal[1 * 4 + 1] = 100u;
    cropPal[1 * 4 + 2] = 50u;
    cropPal[1 * 4 + 3] = 180u;
    unsigned char cropSrc[8 * 8];
    memset(cropSrc, 0, sizeof(cropSrc));
    cropSrc[1 * 8 + 2] = 1u;
    cropSrc[6 * 8 + 5] = 1u;
    unsigned int crop[5] = {0, 0, 0, 0, 0};
    if (!PortPaletteDecodeTiled(out8, 8u, 8u, PORT_DXT_GPU_RGBA8, true, cropPal, sizeof(cropPal), cropSrc,
                                sizeof(cropSrc), 8u, 8u, PORT_PAL_8, crop) ||
        !crop[4] || crop[0] != 2u || crop[1] != 1u || crop[2] != 5u || crop[3] != 6u) {
        fprintf(stderr, "PAL8 particle crop bounds mismatch: %u,%u..%u,%u any=%u\n", crop[0], crop[1], crop[2], crop[3],
                crop[4]);
        failures++;
    }
    memset(cropSrc, 0, sizeof(cropSrc));
    memset(crop, 0, sizeof(crop));
    if (!PortPaletteDecodeTiled(out8, 8u, 8u, PORT_DXT_GPU_RGBA8, true, cropPal, sizeof(cropPal), cropSrc,
                                sizeof(cropSrc), 8u, 8u, PORT_PAL_8, crop) ||
        crop[4] != 0u) {
        fprintf(stderr, "PAL8 fully transparent crop mismatch\n");
        failures++;
    }
    unsigned char smallCropSrc[8];
    memset(smallCropSrc, 0, sizeof(smallCropSrc));
    smallCropSrc[7] = 0x10u;
    memset(crop, 0, sizeof(crop));
    if (!PortPaletteDecodeTiled(out4, 8u, 8u, PORT_DXT_GPU_RGBA8, true, cropPal, 128u, smallCropSrc,
                                sizeof(smallCropSrc), 4u, 4u, PORT_PAL_4, crop) ||
        !crop[4] || crop[0] != 3u || crop[1] != 3u || crop[2] != 3u || crop[3] != 3u) {
        fprintf(stderr, "PAL4 sub-8 crop bounds mismatch: %u,%u..%u,%u any=%u\n", crop[0], crop[1], crop[2], crop[3],
                crop[4]);
        failures++;
    }
}

static void CheckPaletteTiledParityAndRejection()
{
    unsigned char pal8[256 * 4];
    unsigned int seed = 0x2468ace1u;
    for (size_t i = 0; i < sizeof(pal8); i++) {
        seed = seed * 1664525u + 1013904223u;
        pal8[i] = (unsigned char)(seed >> 24);
    }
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
        {3, 3, 8, 8},
        {4, 4, 8, 8},
        {6, 6, 8, 8},
        {4, 16, 8, 16},
        {16, 4, 16, 8},
        {8, 8, 8, 8},
        {16, 8, 16, 8},
        {16, 16, 16, 16},
    };

    for (unsigned int c = 0u; c < sizeof(cases) / sizeof(cases[0]); c++) {
        const DimCase &dc = cases[c];
        for (int mode = 0; mode < 3; mode++) {
            const PortPaletteFormat pf = mode == 0 ? PORT_PAL_8 : PORT_PAL_4;
            const size_t palBytes = PortPaletteBytes(pf);
            const size_t pixels = (size_t)dc.srcW * dc.srcH;
            const size_t srcLen = mode == 1 ? ((pixels + 1u) / 2u) : pixels;
            std::vector<unsigned char> src(srcLen);
            for (size_t i = 0; i < srcLen; i++) {
                seed = seed * 1664525u + 1013904223u;
                src[i] = (unsigned char)(seed >> 24);
            }
            for (int gf = 0; gf < 3; gf++) {
                const size_t texelBytes = gpuFormats[gf] == PORT_DXT_GPU_RGBA8 ? 4u : 2u;
                const size_t outBytes = (size_t)dc.dstW * dc.dstH * texelBytes;
                std::vector<unsigned char> actual(outBytes, 0xcdu);
                std::vector<unsigned char> expected(outBytes, 0xeeu);
                for (int alpha = 0; alpha < 2; alpha++) {
                    memset(&actual[0], 0xcdu, outBytes);
                    memset(&expected[0], 0xeeu, outBytes);
                    if (!PortPaletteDecodeTiled(&actual[0], dc.dstW, dc.dstH, gpuFormats[gf], alpha != 0, pal8,
                                                palBytes, &src[0], srcLen, dc.srcW, dc.srcH, pf, NULL)) {
                        fprintf(stderr, "PortPaletteDecodeTiled failed %ux%u->%ux%u mode=%d gf=%d\n", dc.srcW, dc.srcH,
                                dc.dstW, dc.dstH, mode, gf);
                        failures++;
                        continue;
                    }
                    ReferencePaletteDecodeTiled(&expected[0], dc.dstW, dc.dstH, gpuFormats[gf], alpha != 0, pal8,
                                                &src[0], srcLen, dc.srcW, dc.srcH, pf);
                    if (memcmp(&actual[0], &expected[0], outBytes) != 0) {
                        fprintf(stderr, "palettised tiled mismatch %ux%u->%ux%u mode=%d gf=%d alpha=%d\n", dc.srcW,
                                dc.srcH, dc.dstW, dc.dstH, mode, gf, alpha);
                        failures++;
                    }
                }
            }
        }
    }

    // Reject malformed pointers, dimensions, formats, truncated palettes, and truncated pixel buffers.
    std::vector<unsigned char> sentinel(8 * 8 * 4, 0xcdu);
    std::vector<unsigned char> guard(8 * 8 * 4, 0xcdu);
    unsigned char srcBuf[64];
    memset(srcBuf, 0x55, sizeof(srcBuf));
    const bool rejectedAll =
        !PortPaletteDecodeTiled(NULL, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u, PORT_PAL_8,
                                NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, NULL, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, NULL, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 4u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 12u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 0u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 0xffffffffu,
                                0xffffffffu, PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, (PortDxtGpuFormat)99, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_NONE, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1023u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 127u, srcBuf, 32u, 8u, 8u,
                                PORT_PAL_4, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 63u, 8u, 8u,
                                PORT_PAL_8, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 128u, srcBuf, 31u, 8u, 8u,
                                PORT_PAL_4, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 128u, srcBuf, 0u, 8u, 8u,
                                PORT_PAL_4, NULL);
    if (!rejectedAll || memcmp(&sentinel[0], &guard[0], sentinel.size()) != 0) {
        fprintf(stderr, "malformed palettised rejection check failed\n");
        failures++;
    }

    // Exercise the 15-arg overload directly for pitched packed4, explicit packed4 sizing, and bounds rejections.
    unsigned char pal4[32 * 4];
    memcpy(pal4, pal8, sizeof(pal4));
    unsigned char pitched4[3 * 4];
    memset(pitched4, 0xFF, sizeof(pitched4));
    // Row 0: indices 1,2,3,4,5 (low nibble first); pad byte 0xFF ignored.
    pitched4[0] = 0x21u;
    pitched4[1] = 0x43u;
    pitched4[2] = 0xF5u;
    // Row 1: indices 6,7,8,9,10.
    pitched4[4] = 0x76u;
    pitched4[5] = 0x98u;
    pitched4[6] = 0xFAu;
    // Row 2: indices 11,12,13,14,15.
    pitched4[8] = 0xCBu;
    pitched4[9] = 0xEDu;
    pitched4[10] = 0xFFu;
    uint32_t outPitched4[8 * 8];
    memset(outPitched4, 0, sizeof(outPitched4));
    if (!PortPaletteDecodeTiled(outPitched4, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, sizeof(pal4), pitched4,
                                sizeof(pitched4), 5u, 3u, PORT_PAL_4, true, 4u, NULL)) {
        fprintf(stderr, "15-arg packed4 pitched decode failed\n");
        failures++;
    } else {
        for (unsigned int y = 0u; y < 3u; y++) {
            for (unsigned int x = 0u; x < 5u; x++) {
                const unsigned int idx = y * 5u + x + 1u;
                const unsigned char *c = pal4 + idx * 4u;
                if (outPitched4[TiledOffsetRef(x, y, 8u, 8u)] != PortPackRgba8(c[0], c[1], c[2], c[3])) {
                    fprintf(stderr, "15-arg packed4 pitched mismatch at %u,%u\n", x, y);
                    failures++;
                }
            }
        }
    }

    // Explicit packed4=true still reads packed nibbles even when sourceBytes == srcWidth * srcHeight.
    unsigned char explicitPacked[8 * 8];
    memset(explicitPacked, 0, sizeof(explicitPacked));
    explicitPacked[0] = 0x42u;
    memset(outPitched4, 0, sizeof(outPitched4));
    if (!PortPaletteDecodeTiled(outPitched4, 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, sizeof(pal4), explicitPacked,
                                sizeof(explicitPacked), 8u, 8u, PORT_PAL_4, true, 0u, NULL)) {
        fprintf(stderr, "15-arg explicit packed4 decode failed\n");
        failures++;
    } else {
        const unsigned char *c0 = pal4 + 2u * 4u;
        const unsigned char *c1 = pal4 + 4u * 4u;
        if (outPitched4[TiledOffsetRef(0u, 0u, 8u, 8u)] != PortPackRgba8(c0[0], c0[1], c0[2], c0[3]) ||
            outPitched4[TiledOffsetRef(1u, 0u, 8u, 8u)] != PortPackRgba8(c1[0], c1[1], c1[2], c1[3])) {
            fprintf(stderr, "15-arg explicit packed4 pixel mismatch\n");
            failures++;
        }
    }

    const bool rejected15 =
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, true, 0u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 4104u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, false, 8u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 4104u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, false, 8u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, 128u, pitched4, sizeof(pitched4),
                                5u, 3u, PORT_PAL_4, true, 2u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal4, 128u, pitched4, sizeof(pitched4),
                                5u, 3u, PORT_PAL_4, true, 5u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, false, 7u, NULL) &&
        !PortPaletteDecodeTiled(&sentinel[0], 8u, 8u, PORT_DXT_GPU_RGBA8, true, pal8, 1024u, srcBuf, 64u, 8u, 8u,
                                PORT_PAL_8, false, 9u, NULL);
    if (!rejected15 || memcmp(&sentinel[0], &guard[0], sentinel.size()) != 0) {
        fprintf(stderr, "15-arg palettised rejection check failed\n");
        failures++;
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
    CheckNativePaletteFormatAndAlpha();
    CheckPaletteExactPixels();
    CheckPaletteTiledParityAndRejection();
    if (failures)
        return 1;
    printf("dxt color ok\n");
    return 0;
}
