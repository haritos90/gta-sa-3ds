#ifndef GTASA_3DS_DXT_H
#define GTASA_3DS_DXT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

const unsigned int PORT_DXT_FMT_DXT1 = 0x31545844u;
const unsigned int PORT_DXT_FMT_DXT3 = 0x33545844u;
const unsigned int PORT_DXT_FMT_DXT5 = 0x35545844u;

enum PortDxtGpuFormat {
    PORT_DXT_GPU_RGBA8 = 0,
    PORT_DXT_GPU_RGB565 = 1,
    PORT_DXT_GPU_RGBA4 = 2
};

// S3TC colour selection, interpolation truncated
inline void PortDxtInterpolate(unsigned short first, unsigned short second, bool fourColor, bool punchThrough,
                               unsigned char colors[4][4])
{
    if (fourColor || first > second) {
        for (int channel = 0; channel < 3; channel++) {
            colors[2][channel] = (unsigned char)((2 * colors[0][channel] + colors[1][channel]) / 3);
            colors[3][channel] = (unsigned char)((colors[0][channel] + 2 * colors[1][channel]) / 3);
        }
        colors[2][3] = colors[3][3] = 255;
    } else {
        for (int channel = 0; channel < 3; channel++) {
            colors[2][channel] = (unsigned char)((colors[0][channel] + colors[1][channel]) / 2);
            colors[3][channel] = 0;
        }
        colors[2][3] = 255;
        colors[3][3] = punchThrough ? 0 : 255;
    }
}

// Pack RGB565 and RGBA4 texels with 2x2 Bayer dithering.
inline unsigned short PortPackRgb565Dither(unsigned char red, unsigned char green, unsigned char blue,
                                           unsigned int x, unsigned int y)
{
    static const unsigned int bayer[2][2] = {{1, 5}, {7, 3}};
    unsigned int t = bayer[y & 1][x & 1] * 255u;
    unsigned int r5 = ((unsigned int)red * 248u + t) / 2040u;
    unsigned int g6 = ((unsigned int)green * 504u + t) / 2040u;
    unsigned int b5 = ((unsigned int)blue * 248u + t) / 2040u;
    return (unsigned short)((r5 << 11) | (g6 << 5) | b5);
}

inline unsigned short PortPackRgba4Dither(unsigned char red, unsigned char green, unsigned char blue,
                                          unsigned char alpha, unsigned int x, unsigned int y)
{
    static const unsigned int bayer[2][2] = {{1, 5}, {7, 3}};
    unsigned int t = bayer[y & 1][x & 1] * 255u;
    unsigned int r4 = ((unsigned int)red * 120u + t) / 2040u;
    unsigned int g4 = ((unsigned int)green * 120u + t) / 2040u;
    unsigned int b4 = ((unsigned int)blue * 120u + t) / 2040u;
    unsigned int a4 = alpha == 0 ? 0u : (alpha == 255 ? 15u : ((unsigned int)alpha * 15u + 127u) / 255u);
    return (unsigned short)((r4 << 12) | (g4 << 8) | (b4 << 4) | a4);
}

// Pack texels into PICA200 GPU_RGBA8 byte order (A, B, G, R).
inline unsigned int PortPackRgba8(unsigned char red, unsigned char green, unsigned char blue, unsigned char alpha)
{
    return ((unsigned int)red << 24) | ((unsigned int)green << 16) | ((unsigned int)blue << 8) | (unsigned int)alpha;
}

inline void PortUnpackRgba8Bgra(unsigned int pixel, bool alpha, unsigned char out[4])
{
    out[0] = (unsigned char)((pixel >> 8) & 0xffu);
    out[1] = (unsigned char)((pixel >> 16) & 0xffu);
    out[2] = (unsigned char)((pixel >> 24) & 0xffu);
    out[3] = alpha ? (unsigned char)(pixel & 0xffu) : 255;
}

// Compute required compressed byte size for one DXT1, DXT3, or DXT5 mip level.
inline size_t PortDxtLevelBytes(unsigned int width, unsigned int height, unsigned int dxtFormat)
{
    if (width == 0u || height == 0u)
        return 0u;
    unsigned int blockSize = 0u;
    if (dxtFormat == PORT_DXT_FMT_DXT1)
        blockSize = 8u;
    else if (dxtFormat == PORT_DXT_FMT_DXT3 || dxtFormat == PORT_DXT_FMT_DXT5)
        blockSize = 16u;
    else
        return 0u;
    size_t blocksX = (size_t)((width + 3u) >> 2);
    size_t blocksY = (size_t)((height + 3u) >> 2);
    if (blocksX > ((size_t)-1) / blockSize / blocksY)
        return 0u;
    return blocksX * blocksY * blockSize;
}

inline unsigned int PortDxtTiledXBits(unsigned int x)
{
    return (x & 1u) | ((x & 2u) << 1) | ((x & 4u) << 2);
}

inline unsigned int PortDxtTiledYBits(unsigned int y)
{
    return ((y & 1u) << 1) | ((y & 2u) << 2) | ((y & 4u) << 3);
}

inline unsigned int PortDxtTiledRowBase(unsigned int y, unsigned int levelWidth, unsigned int levelHeight)
{
    unsigned int tiledY = levelHeight - 1u - y;
    return (tiledY >> 3) * (levelWidth >> 3) * 64u + PortDxtTiledYBits(tiledY);
}

inline void PortDxtExpand565(unsigned short pixel, unsigned char *rgba)
{
    unsigned int red = (pixel >> 11) & 31u;
    unsigned int green = (pixel >> 5) & 63u;
    unsigned int blue = pixel & 31u;
    rgba[0] = (unsigned char)((red << 3) | (red >> 2));
    rgba[1] = (unsigned char)((green << 2) | (green >> 4));
    rgba[2] = (unsigned char)((blue << 3) | (blue >> 2));
    rgba[3] = 255u;
}

inline void PortDxtDecodeColorBlock(const unsigned char *block, unsigned char rgba[16][4], bool fourColor,
                                    bool punchThrough)
{
    unsigned char colors[4][4];
    unsigned short first = (unsigned short)((unsigned short)block[0] | ((unsigned short)block[1] << 8));
    unsigned short second = (unsigned short)((unsigned short)block[2] | ((unsigned short)block[3] << 8));
    PortDxtExpand565(first, colors[0]);
    PortDxtExpand565(second, colors[1]);
    PortDxtInterpolate(first, second, fourColor, punchThrough, colors);
    unsigned int indices = (unsigned int)block[4] | ((unsigned int)block[5] << 8) |
                           ((unsigned int)block[6] << 16) | ((unsigned int)block[7] << 24);
    for (int pixel = 0; pixel < 16; pixel++) {
        int index = (int)((indices >> (pixel * 2)) & 3u);
        memcpy(rgba[pixel], colors[index], 4);
    }
}

inline void PortDxtDecodeAlphaBlock(const unsigned char *block, unsigned int format, unsigned char rgba[16][4])
{
    if (format == PORT_DXT_FMT_DXT3) {
        for (int pixel = 0; pixel < 16; pixel++) {
            unsigned char alpha = (unsigned char)((block[pixel / 2] >> ((pixel & 1) * 4)) & 15u);
            rgba[pixel][3] = (unsigned char)(alpha | (alpha << 4));
        }
        return;
    }

    unsigned char alpha[8];
    alpha[0] = block[0];
    alpha[1] = block[1];
    if (alpha[0] > alpha[1]) {
        for (int i = 1; i < 7; i++)
            alpha[i + 1] = (unsigned char)(((7 - i) * alpha[0] + i * alpha[1] + 3) / 7);
    } else {
        for (int i = 1; i < 5; i++)
            alpha[i + 1] = (unsigned char)(((5 - i) * alpha[0] + i * alpha[1] + 2) / 5);
        alpha[6] = 0;
        alpha[7] = 255;
    }
    for (int pixel = 0; pixel < 16; pixel++) {
        unsigned int bit = (unsigned int)(pixel * 3);
        unsigned int packed = (unsigned int)block[2 + bit / 8] | ((unsigned int)block[3 + bit / 8] << 8) |
                              ((unsigned int)block[4 + bit / 8] << 16);
        rgba[pixel][3] = alpha[(packed >> (bit & 7u)) & 7u];
    }
}

template <int GpuFmt>
inline void PortDxtWriteTiledTexel(void *dst, unsigned int offset, unsigned int x, unsigned int y,
                                   unsigned char red, unsigned char green, unsigned char blue, unsigned char alpha)
{
    if (GpuFmt == PORT_DXT_GPU_RGBA8)
        ((uint32_t *)dst)[offset] = PortPackRgba8(red, green, blue, alpha);
    else if (GpuFmt == PORT_DXT_GPU_RGB565)
        ((uint16_t *)dst)[offset] = PortPackRgb565Dither(red, green, blue, x, y);
    else
        ((uint16_t *)dst)[offset] = PortPackRgba4Dither(red, green, blue, alpha, x, y);
}

// Decode one DXT mip level directly into PICA200 Morton-tiled storage with edge-clamped padding.
template <int GpuFmt>
inline void PortDxtDecodeTiledImpl(void *dst, unsigned int dstWidth, unsigned int dstHeight, bool alpha,
                                   const unsigned char *source, unsigned int srcWidth, unsigned int srcHeight,
                                   unsigned int dxtFormat, unsigned int cropBounds[5])
{
    static const unsigned int kBlockXOff[4] = {0u, 1u, 4u, 5u};
    const unsigned int blockSize = dxtFormat == PORT_DXT_FMT_DXT1 ? 8u : 16u;
    const unsigned int blocksX = (srcWidth + 3u) >> 2;
    const unsigned int blocksY = (srcHeight + 3u) >> 2;
    const unsigned int usedWidth = srcWidth < dstWidth ? srcWidth : dstWidth;
    const unsigned int usedHeight = srcHeight < dstHeight ? srcHeight : dstHeight;

    for (unsigned int by = 0u; by < blocksY; by++) {
        for (unsigned int bx = 0u; bx < blocksX; bx++) {
            const unsigned char *block = source + ((size_t)by * blocksX + bx) * blockSize;
            unsigned char rgba[16][4];
            if (dxtFormat == PORT_DXT_FMT_DXT1) {
                PortDxtDecodeColorBlock(block, rgba, false, alpha);
            } else {
                PortDxtDecodeColorBlock(block + 8, rgba, true, false);
                PortDxtDecodeAlphaBlock(block, dxtFormat, rgba);
            }
            const unsigned int tileX = (bx >> 1) * 64u + ((bx & 1u) << 4);
            const unsigned int baseX = bx * 4u;
            const bool padRight = (bx + 1u == blocksX) && (usedWidth < dstWidth);
            const unsigned int edgePx = (usedWidth - 1u) & 3u;

            for (unsigned int py = 0u; py < 4u; py++) {
                const unsigned int y = by * 4u + py;
                if (y >= usedHeight)
                    break;
                const unsigned int rowBase = PortDxtTiledRowBase(y, dstWidth, dstHeight);
                const unsigned int blockRow = rowBase + tileX;
                for (unsigned int px = 0u; px < 4u; px++) {
                    const unsigned int x = baseX + px;
                    if (x >= usedWidth)
                        break;
                    const unsigned char *c = rgba[py * 4u + px];
                    const unsigned char a = alpha ? c[3] : 255u;
                    if (cropBounds && a != 0u) {
                        if (!cropBounds[4]) {
                            cropBounds[0] = cropBounds[2] = x;
                            cropBounds[1] = cropBounds[3] = y;
                            cropBounds[4] = 1u;
                        } else {
                            if (x < cropBounds[0])
                                cropBounds[0] = x;
                            if (y < cropBounds[1])
                                cropBounds[1] = y;
                            if (x > cropBounds[2])
                                cropBounds[2] = x;
                            if (y > cropBounds[3])
                                cropBounds[3] = y;
                        }
                    }
                    PortDxtWriteTiledTexel<GpuFmt>(dst, blockRow + kBlockXOff[px], x, y, c[0], c[1], c[2], a);
                }
                if (padRight) {
                    const unsigned char *edge = rgba[py * 4u + edgePx];
                    const unsigned char ea = alpha ? edge[3] : 255u;
                    for (unsigned int padX = usedWidth; padX < dstWidth; padX++) {
                        unsigned int off = rowBase + (padX >> 3) * 64u + PortDxtTiledXBits(padX);
                        PortDxtWriteTiledTexel<GpuFmt>(dst, off, padX, y, edge[0], edge[1], edge[2], ea);
                    }
                }
                if (y + 1u == usedHeight && usedHeight < dstHeight) {
                    const unsigned char *edge = rgba[py * 4u + edgePx];
                    const unsigned char ea = alpha ? edge[3] : 255u;
                    for (unsigned int padY = usedHeight; padY < dstHeight; padY++) {
                        const unsigned int padRowBase = PortDxtTiledRowBase(padY, dstWidth, dstHeight);
                        const unsigned int padBlockRow = padRowBase + tileX;
                        for (unsigned int px = 0u; px < 4u; px++) {
                            const unsigned int x = baseX + px;
                            if (x >= usedWidth)
                                break;
                            const unsigned char *c = rgba[py * 4u + px];
                            const unsigned char a = alpha ? c[3] : 255u;
                            PortDxtWriteTiledTexel<GpuFmt>(dst, padBlockRow + kBlockXOff[px], x, padY, c[0], c[1], c[2],
                                                           a);
                        }
                        if (padRight) {
                            for (unsigned int padX = usedWidth; padX < dstWidth; padX++) {
                                unsigned int off = padRowBase + (padX >> 3) * 64u + PortDxtTiledXBits(padX);
                                PortDxtWriteTiledTexel<GpuFmt>(dst, off, padX, padY, edge[0], edge[1], edge[2], ea);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Validate source byte length and decode one DXT mip level into tiled GPU memory.
inline bool PortDxtDecodeTiled(void *dst, unsigned int dstWidth, unsigned int dstHeight, PortDxtGpuFormat dstFmt,
                               bool alpha, const unsigned char *source, size_t sourceBytes, unsigned int srcWidth,
                               unsigned int srcHeight, unsigned int dxtFormat, unsigned int cropBounds[5])
{
    if (!dst || !source || dstWidth < 8u || dstHeight < 8u || (dstWidth & 7u) != 0u || (dstHeight & 7u) != 0u)
        return false;
    const size_t required = PortDxtLevelBytes(srcWidth, srcHeight, dxtFormat);
    if (required == 0u || sourceBytes < required)
        return false;
    if (dstFmt == PORT_DXT_GPU_RGBA8)
        PortDxtDecodeTiledImpl<PORT_DXT_GPU_RGBA8>(dst, dstWidth, dstHeight, alpha, source, srcWidth, srcHeight,
                                                   dxtFormat, cropBounds);
    else if (dstFmt == PORT_DXT_GPU_RGB565)
        PortDxtDecodeTiledImpl<PORT_DXT_GPU_RGB565>(dst, dstWidth, dstHeight, alpha, source, srcWidth, srcHeight,
                                                    dxtFormat, cropBounds);
    else
        PortDxtDecodeTiledImpl<PORT_DXT_GPU_RGBA4>(dst, dstWidth, dstHeight, alpha, source, srcWidth, srcHeight,
                                                   dxtFormat, cropBounds);
    return true;
}

#endif
