// Matched shapes worth knowing: the Or/AssignBlockToPixels templates index the colour table mask-then-shift
// (`(b & 0x0C) >> 2`); the u16 decoder tests `!doColorCompare || colorTable[0] >= colorTable[1]` in that order.
// From16To32's green is three terms, `(src & 0x0700) >> 3 | (src & 0x00E0) >> 3 | (src & 0x0700) >> 9` (the columns
// 19, 35, 58, 64 and 100 of line 259 fit it exactly): a mask per byte lets the 16-bit colour be split into its bytes,
// so it is never materialised and the compare recomputes it. DecodeDXTColorBlock8888's colorTable[3] puts the doubled
// colorTable[1] term first (line 299's column 9 is `2 * c1`'s, line 295's `2 * c0`'s). The DXT3 alpha multiplier is
// 0x11000000 (its DW_AT_const_value), with no `<< 24`: a multiply the DAG expands to an add, not an or.
// CreateUncompressedTexture16 returns NULL for an unknown format (the original's out-of-range switch branch goes
// straight to the return with 0), and its 4-bit DXT5 alphas are one division each, `(6 * a0 + 1 * a1) / (7 * 16)`:
// the division's instructions sit at the `/` of `/ 7` (column 62), where `/ 7 / 16` puts them at the second `/`, and
// `/ 7 >> 4` divides by 7 with the add fixup and shifts after (44 bytes longer). The constant's spelling (112, 7 * 16,
// 7 << 4) isn't visible. Both texture creators test `width % 4 != 0 || height % 4 != 0` (the `||` at column 21 of
// lines 546/685 and 717/908) and allocate `width * height * 2` (or 4) (537:35, 537:44): a 32-bit size on arm64, so an
// int constant, not `sizeof(T)`; SwizzlePVR's scratch copy is `s * 8` for the same reason (497:47).
// The RQTexture overload's format starts at TF_RGB_565 (its location list is const 2 from the block's start) and the
// UNC switch lists DXT5 then DXT3 as separate cases with no default: two case blocks SimplifyCFG can't fold into the
// switch (the switch block already reaches the join with 2), so they stay two compares, DXT3's first, tail-merged and
// if-converted into the original's `cmp`/`cmpne`; one shared case block becomes a range test and a select.
#include <stdlib.h>
#include <string.h>

#include "DXTTextureSwizzler.h"
#include "../../rq/RenderQueue.h"
#include "../../rq/RQTexture.h"

typedef unsigned char u1;
typedef unsigned short u2;
typedef unsigned int u4;

// #5726: use the context's GLAD table for the legacy GL upload overload too.
#include <glad/loader.h>

struct alphablock
{
    u1 alpha0;
    u1 alpha1;
    u1 a[6];
};

struct DXT3alphablock
{
    u1 b_a;
    u1 d_c;
    u1 f_e;
    u1 h_g;
    u1 j_i;
    u1 l_k;
    u1 n_m;
    u1 p_o;
};

struct colorblock
{
    u2 color0;
    u2 color1;
    u1 d_c_b_a;
    u1 h_g_f_e;
    u1 l_k_j_i;
    u1 p_o_n_m;
};

struct DXT3block
{
    DXT3alphablock alpha;
    colorblock color;
};

struct DXT5block
{
    alphablock alpha;
    colorblock color;
};

struct pvrblock
{
    u1 d_c_b_a;
    u1 h_g_f_e;
    u1 l_k_j_i;
    u1 p_o_n_m;
    u2 color0;
    u2 color1;
};

extern "C" SwizzledTextureFormat NativeFormat;
SwizzledTextureFormat NativeFormat = STF_UNKNOWN;

template <typename ValueIn>
inline ValueIn Max(ValueIn x, ValueIn y)
{
    return x > y ? x : y;
}

void dxtSwizzler_GetNativeFormat()
{
    if (RQHasCap(RQC_DXT))
    {
        NativeFormat = STF_DXT;
    }
    else if (RQHasCap(RQC_ATC))
    {
        NativeFormat = STF_ATC;
    }
    else
    {
        NativeFormat = STF_UNC;
    }
}

template <typename T>
void OrBlockToPixels(const u1 *dxtBlock, T *pixels, u4 pitch, T *colorTable)
{
    pixels[0] |= colorTable[dxtBlock[4] & 0x03];
    pixels[1] |= colorTable[(dxtBlock[4] & 0x0C) >> 2];
    pixels[2] |= colorTable[(dxtBlock[4] & 0x30) >> 4];
    pixels[3] |= colorTable[(dxtBlock[4] & 0xC0) >> 6];

    pixels[pitch + 0] |= colorTable[dxtBlock[5] & 0x03];
    pixels[pitch + 1] |= colorTable[(dxtBlock[5] & 0x0C) >> 2];
    pixels[pitch + 2] |= colorTable[(dxtBlock[5] & 0x30) >> 4];
    pixels[pitch + 3] |= colorTable[(dxtBlock[5] & 0xC0) >> 6];

    pixels[pitch * 2 + 0] |= colorTable[dxtBlock[6] & 0x03];
    pixels[pitch * 2 + 1] |= colorTable[(dxtBlock[6] & 0x0C) >> 2];
    pixels[pitch * 2 + 2] |= colorTable[(dxtBlock[6] & 0x30) >> 4];
    pixels[pitch * 2 + 3] |= colorTable[(dxtBlock[6] & 0xC0) >> 6];

    pixels[pitch * 3 + 0] |= colorTable[dxtBlock[7] & 0x03];
    pixels[pitch * 3 + 1] |= colorTable[(dxtBlock[7] & 0x0C) >> 2];
    pixels[pitch * 3 + 2] |= colorTable[(dxtBlock[7] & 0x30) >> 4];
    pixels[pitch * 3 + 3] |= colorTable[(dxtBlock[7] & 0xC0) >> 6];
}

template <typename T>
void AssignBlockToPixels(const u1 *dxtBlock, T *pixels, u4 pitch, T *colorTable)
{
    pixels[0] = colorTable[dxtBlock[4] & 0x03];
    pixels[1] = colorTable[(dxtBlock[4] & 0x0C) >> 2];
    pixels[2] = colorTable[(dxtBlock[4] & 0x30) >> 4];
    pixels[3] = colorTable[(dxtBlock[4] & 0xC0) >> 6];

    pixels[pitch + 0] = colorTable[dxtBlock[5] & 0x03];
    pixels[pitch + 1] = colorTable[(dxtBlock[5] & 0x0C) >> 2];
    pixels[pitch + 2] = colorTable[(dxtBlock[5] & 0x30) >> 4];
    pixels[pitch + 3] = colorTable[(dxtBlock[5] & 0xC0) >> 6];

    pixels[pitch * 2 + 0] = colorTable[dxtBlock[6] & 0x03];
    pixels[pitch * 2 + 1] = colorTable[(dxtBlock[6] & 0x0C) >> 2];
    pixels[pitch * 2 + 2] = colorTable[(dxtBlock[6] & 0x30) >> 4];
    pixels[pitch * 2 + 3] = colorTable[(dxtBlock[6] & 0xC0) >> 6];

    pixels[pitch * 3 + 0] = colorTable[dxtBlock[7] & 0x03];
    pixels[pitch * 3 + 1] = colorTable[(dxtBlock[7] & 0x0C) >> 2];
    pixels[pitch * 3 + 2] = colorTable[(dxtBlock[7] & 0x30) >> 4];
    pixels[pitch * 3 + 3] = colorTable[(dxtBlock[7] & 0xC0) >> 6];
}

inline void dxtSwizzler_DecodeDXTColorBlock(const u1 *dxtBlock, u2 *pixels, u4 pitch, bool doColorCompare,
                                            GLenum targetFormat)
{
    u2 colorTable[4];

    colorTable[0] = dxtBlock[0] | (dxtBlock[1] << 8);
    colorTable[1] = dxtBlock[2] | (dxtBlock[3] << 8);

    if (!doColorCompare || colorTable[0] >= colorTable[1])
    {
        colorTable[2] = (((2 * (colorTable[0] >> 11) + (colorTable[1] >> 11)) / 3) << 11) |
                        (((2 * ((colorTable[0] >> 5) & 0x3F) + ((colorTable[1] >> 5) & 0x3F)) / 3) << 5) |
                        ((2 * (colorTable[0] & 0x1F) + (colorTable[1] & 0x1F)) / 3);

        colorTable[3] = ((((colorTable[0] >> 11) + 2 * (colorTable[1] >> 11)) / 3) << 11) |
                        (((((colorTable[0] >> 5) & 0x3F) + 2 * ((colorTable[1] >> 5) & 0x3F)) / 3) << 5) |
                        (((colorTable[0] & 0x1F) + 2 * (colorTable[1] & 0x1F)) / 3);
    }
    else
    {
        colorTable[2] = ((((colorTable[0] >> 11) + (colorTable[1] >> 11)) / 2) << 11) |
                        (((((colorTable[0] >> 5) & 0x3F) + ((colorTable[1] >> 5) & 0x3F)) / 2) << 5) |
                        (((colorTable[0] & 0x1F) + (colorTable[1] & 0x1F)) / 2);
        colorTable[3] = 0;
    }

    switch (targetFormat)
    {
    case GL_UNSIGNED_SHORT_4_4_4_4:
        colorTable[0] = (colorTable[0] & 0xF000) | ((colorTable[0] << 1) & 0x0F00) | ((colorTable[0] << 3) & 0x00F0);
        colorTable[1] = (colorTable[1] & 0xF000) | ((colorTable[1] << 1) & 0x0F00) | ((colorTable[1] << 3) & 0x00F0);
        colorTable[2] = (colorTable[2] & 0xF000) | ((colorTable[2] << 1) & 0x0F00) | ((colorTable[2] << 3) & 0x00F0);
        colorTable[3] = (colorTable[3] & 0xF000) | ((colorTable[3] << 1) & 0x0F00) | ((colorTable[3] << 3) & 0x00F0);

        OrBlockToPixels(dxtBlock, pixels, pitch, colorTable);
        return;

    case GL_UNSIGNED_SHORT_5_5_5_1:
        if (colorTable[3] == 0)
        {
            colorTable[0] = (colorTable[0] & 0xFFC0) | ((colorTable[0] << 1) & 0x3E) | 1;
            colorTable[1] = (colorTable[1] & 0xFFC0) | ((colorTable[1] << 1) & 0x3E) | 1;
            colorTable[2] = (colorTable[2] & 0xFFC0) | ((colorTable[2] << 1) & 0x3E) | 1;
            colorTable[3] = colorTable[2] & ~1;
        }
        break;
    }

    AssignBlockToPixels(dxtBlock, pixels, pitch, colorTable);
}

inline u4 From16To32(u2 srcColor)
{
    return (((srcColor & 0xF800) | ((srcColor & 0xF800) >> 5)) >> 8) |
           ((((srcColor & 0x0700) >> 3) | ((srcColor & 0x00E0) >> 3) | ((srcColor & 0x0700) >> 9)) << 8) |
           ((((srcColor & 0x001F) << 3) | ((srcColor & 0x001F) >> 2)) << 16);
}

inline void dxtSwizzler_DecodeDXTColorBlock8888(const u1 *dxtBlock, u4 *pixels, u4 pitch, bool doColorCompare,
                                                bool hasAlpha)
{
    u4 colorTable[4];

    colorTable[0] = From16To32(dxtBlock[1] * 256 + dxtBlock[0]);
    colorTable[1] = From16To32(dxtBlock[3] * 256 + dxtBlock[2]);

    if (!doColorCompare || (dxtBlock[1] * 256 + dxtBlock[0]) >= (dxtBlock[3] * 256 + dxtBlock[2]))
    {
        colorTable[2] = (((2 * (colorTable[0] & 0xFF) + (colorTable[1] & 0xFF)) / 3) << 0) |
                        (((2 * ((colorTable[0] >> 8) & 0xFF) + ((colorTable[1] >> 8) & 0xFF)) / 3) << 8) |
                        (((2 * ((colorTable[0] >> 16) & 0xFF) + ((colorTable[1] >> 16) & 0xFF)) / 3) << 16);

        colorTable[3] = (((2 * (colorTable[1] & 0xFF) + (colorTable[0] & 0xFF)) / 3) << 0) |
                        (((2 * ((colorTable[1] >> 8) & 0xFF) + ((colorTable[0] >> 8) & 0xFF)) / 3) << 8) |
                        (((2 * ((colorTable[1] >> 16) & 0xFF) + ((colorTable[0] >> 16) & 0xFF)) / 3) << 16);
    }
    else
    {
        colorTable[2] = ((((colorTable[0] & 0xFF) + (colorTable[1] & 0xFF)) / 2) << 0) |
                        (((((colorTable[0] >> 8) & 0xFF) + ((colorTable[1] >> 8) & 0xFF)) / 2) << 8) |
                        (((((colorTable[0] >> 16) & 0xFF) + ((colorTable[1] >> 16) & 0xFF)) / 2) << 16);
        colorTable[3] = 0;
    }

    if (!doColorCompare)
    {
        OrBlockToPixels(dxtBlock, pixels, pitch, colorTable);
    }
    else
    {
        const u4 alphaConst = 0xFF000000;

        if (colorTable[3] == 0)
        {
            if (!hasAlpha)
                colorTable[3] = colorTable[2] | alphaConst;
            else
                colorTable[3] = colorTable[2];
        }
        else
            colorTable[3] = colorTable[3] | alphaConst;

        colorTable[0] |= 0xFF000000;
        colorTable[1] |= 0xFF000000;
        colorTable[2] |= 0xFF000000;

        AssignBlockToPixels(dxtBlock, pixels, pitch, colorTable);
    }
}

// DXT's 2-bit colour indices to ATC's (DXT orders the colours 0, 1, 2/3 and 1/3; ATC 0, 1/3, 2/3, 1)
inline u4 dxtSwizzler_DXTbitstoATCbits(u4 bits)
{
    u4 lut[4] = {0, 3, 1, 2};

    u4 a = lut[bits & 3];
    u4 b = lut[(bits >> 2) & 3];
    u4 c = lut[(bits >> 4) & 3];
    u4 d = lut[(bits >> 6) & 3];

    return a | (b << 2) | (c << 4) | (d << 6);
}

inline void dxtSwizzler_DXTCtoATCC(colorblock *block)
{
    // ATC's first colour is 555
    u4 color0b = block->color0 & 0x1f;
    u4 color0g = (block->color0 & 0x7c0) >> 1;
    u4 color0r = (block->color0 & 0xf800) >> 1;
    block->color0 = color0r | color0g | color0b;

    block->d_c_b_a = dxtSwizzler_DXTbitstoATCbits(block->d_c_b_a);
    block->h_g_f_e = dxtSwizzler_DXTbitstoATCbits(block->h_g_f_e);
    block->l_k_j_i = dxtSwizzler_DXTbitstoATCbits(block->l_k_j_i);
    block->p_o_n_m = dxtSwizzler_DXTbitstoATCbits(block->p_o_n_m);
}

void dxtSwizzler_InlineSwizzleATC(GLenum format, GLuint width, GLuint height, const GLvoid *data, GLenum &newFormat)
{
    switch (format)
    {
    case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
    {
        newFormat = GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD;

        int s = Max<unsigned int>(1, width / 4) * Max<unsigned int>(1, height / 4);
        DXT5block *blocks = (DXT5block *)data;
        for (int i = 0; i < s; i++)
        {
            dxtSwizzler_DXTCtoATCC(&blocks[i].color);
        }
    }
    break;

    case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
    {
        newFormat = GL_ATC_RGBA_EXPLICIT_ALPHA_AMD;

        int s = Max<unsigned int>(1, width / 4) * Max<unsigned int>(1, height / 4);
        DXT3block *blocks = (DXT3block *)data;
        for (int i = 0; i < s; i++)
        {
            dxtSwizzler_DXTCtoATCC(&blocks[i].color);
        }
    }
    break;

    case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
    case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
    {
        newFormat = GL_ATC_RGB_AMD;

        int s = Max<unsigned int>(1, width / 4) * Max<unsigned int>(1, height / 4);
        colorblock *blocks = (colorblock *)data;
        for (int i = 0; i < s; i++)
        {
            dxtSwizzler_DXTCtoATCC(&blocks[i]);
        }
    }
    break;
    }
}

inline u4 dxtSwizzler_DXTbitstoPVRbits(u4 bits)
{
    u4 lut[4] = {0, 3, 1, 2};

    u4 a = lut[bits & 3];
    u4 b = lut[(bits >> 2) & 3];
    u4 c = lut[(bits >> 4) & 3];
    u4 d = lut[(bits >> 6) & 3];

    return a | (b << 2) | (c << 4) | (d << 6);
}

inline void dxtSwizzler_DXTCtoPVRC(colorblock *block, pvrblock *destBlock)
{
    u2 newColor0, newColor1;

    newColor0 = ((block->color0 >> 1) & 0x7fe0) | (block->color0 & 0x1f);
    newColor1 = ((block->color1 >> 1) & 0x7fe0) | (block->color1 & 0x1e);

    destBlock->color0 = newColor0 | 0x8000;
    destBlock->color1 = newColor1 | 0x8000;

    destBlock->d_c_b_a = dxtSwizzler_DXTbitstoPVRbits(block->d_c_b_a);
    destBlock->h_g_f_e = dxtSwizzler_DXTbitstoPVRbits(block->h_g_f_e);
    destBlock->l_k_j_i = dxtSwizzler_DXTbitstoPVRbits(block->l_k_j_i);
    destBlock->p_o_n_m = dxtSwizzler_DXTbitstoPVRbits(block->p_o_n_m);
}

void dxtSwizzler_SwizzlePVR(GLuint width, GLuint height, const GLvoid *data)
{
    const int blockWidth = Max<unsigned int>(1, width / 4);
    const int blockHeight = Max<unsigned int>(1, height / 4);
    int s = blockWidth * blockHeight;

    colorblock *scratch = (colorblock *)malloc(s * 8);
    memcpy(scratch, data, s * 8);

    colorblock *blocks = scratch;
    pvrblock *dest = (pvrblock *)data;

    for (int i = 0; i < s; i++)
    {
        const int blockX = i % blockWidth;
        const int blockY = i / blockWidth;

        int mortonCoord =
            ((blockY & 0x001) << 0) | ((blockY & 0x002) << 1) | ((blockY & 0x004) << 2) | ((blockY & 0x008) << 3) |
            ((blockY & 0x010) << 4) | ((blockY & 0x020) << 5) | ((blockY & 0x040) << 6) | ((blockY & 0x080) << 7) |
            ((blockY & 0x100) << 8) | ((blockY & 0x200) << 9) | ((blockY & 0x400) << 10) | ((blockY & 0x800) << 11) |
            ((blockX & 0x001) << 1) | ((blockX & 0x002) << 2) | ((blockX & 0x004) << 3) | ((blockX & 0x008) << 4) |
            ((blockX & 0x010) << 5) | ((blockX & 0x020) << 6) | ((blockX & 0x040) << 7) | ((blockX & 0x080) << 8) |
            ((blockX & 0x100) << 9) | ((blockX & 0x200) << 10) | ((blockX & 0x400) << 11) | ((blockX & 0x800) << 12);

        dxtSwizzler_DXTCtoPVRC(&blocks[i], &dest[mortonCoord]);
    }

    free(scratch);
}

u1 *dxtSwizzler_CreateUncompressedTexture16(GLenum format, unsigned int width, unsigned int height, const void *data,
                                            GLenum &newFormat)
{
    const u1 *curBlock = (const u1 *)data;
    u2 *newData = (u2 *)malloc(width * height * 2);

    u4 pitch, pitch2, pitch3;

    u2 *startPixel;
    u2 *newPixel;

    u4 numBlocks = ((width + 3) / 4) * ((height + 3) / 4);

    // Sizes that aren't multiples of 4 (mips under 4 pixels a side) decode into a scratch image at least 4x4 first
    if (width % 4 != 0 || height % 4 != 0)
    {
        pitch = Max<unsigned int>(width, 4);
        startPixel = (u2 *)malloc(Max<unsigned int>(height, 4) * pitch * 2);
        newPixel = startPixel;
    }
    else
    {
        pitch = width;
        startPixel = NULL;
        newPixel = newData;
    }

    // Each block fills 4 rows of 4 pixels; after a row of blocks, newPixel skips the 3 rows below the first
    pitch2 = pitch * 2;
    pitch3 = pitch * 3;

    u1 alphaTable[8];

    newFormat = GL_UNSIGNED_SHORT_5_6_5;
    switch (format)
    {
    case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
        newFormat = GL_UNSIGNED_SHORT_4_4_4_4;

        for (u4 i = 0; i < numBlocks; i++)
        {
            alphaTable[0] = curBlock[0];
            alphaTable[1] = curBlock[1];
            if (alphaTable[0] > alphaTable[1])
            {
                alphaTable[2] = (6 * alphaTable[0] + 1 * alphaTable[1]) / (7 * 16);
                alphaTable[3] = (5 * alphaTable[0] + 2 * alphaTable[1]) / (7 * 16);
                alphaTable[4] = (4 * alphaTable[0] + 3 * alphaTable[1]) / (7 * 16);
                alphaTable[5] = (3 * alphaTable[0] + 4 * alphaTable[1]) / (7 * 16);
                alphaTable[6] = (2 * alphaTable[0] + 5 * alphaTable[1]) / (7 * 16);
                alphaTable[7] = (1 * alphaTable[0] + 6 * alphaTable[1]) / (7 * 16);
            }
            else
            {
                alphaTable[2] = (4 * alphaTable[0] + 1 * alphaTable[1]) / (5 * 16);
                alphaTable[3] = (3 * alphaTable[0] + 2 * alphaTable[1]) / (5 * 16);
                alphaTable[4] = (2 * alphaTable[0] + 3 * alphaTable[1]) / (5 * 16);
                alphaTable[5] = (1 * alphaTable[0] + 4 * alphaTable[1]) / (5 * 16);
                alphaTable[6] = 0;
                alphaTable[7] = 0xF;
            }

            alphaTable[0] >>= 4;
            alphaTable[1] >>= 4;

            newPixel[0] = alphaTable[curBlock[2] & 7];
            newPixel[1] = alphaTable[(curBlock[2] >> 3) & 7];
            newPixel[2] = alphaTable[(curBlock[2] >> 6) | ((curBlock[3] & 1) << 2)];
            newPixel[3] = alphaTable[(curBlock[3] >> 1) & 7];

            newPixel[pitch + 0] = alphaTable[(curBlock[3] >> 4) & 7];
            newPixel[pitch + 1] = alphaTable[(curBlock[3] >> 7) | ((curBlock[4] & 3) << 1)];
            newPixel[pitch + 2] = alphaTable[(curBlock[4] >> 2) & 7];
            newPixel[pitch + 3] = alphaTable[curBlock[4] >> 5];

            newPixel[pitch2 + 0] = alphaTable[curBlock[5] & 7];
            newPixel[pitch2 + 1] = alphaTable[(curBlock[5] >> 3) & 7];
            newPixel[pitch2 + 2] = alphaTable[(curBlock[5] >> 6) | ((curBlock[6] & 1) << 2)];
            newPixel[pitch2 + 3] = alphaTable[(curBlock[6] >> 1) & 7];

            newPixel[pitch3 + 0] = alphaTable[(curBlock[6] >> 4) & 7];
            newPixel[pitch3 + 1] = alphaTable[(curBlock[6] >> 7) | ((curBlock[7] & 3) << 1)];
            newPixel[pitch3 + 2] = alphaTable[(curBlock[7] >> 2) & 7];
            newPixel[pitch3 + 3] = alphaTable[curBlock[7] >> 5];

            dxtSwizzler_DecodeDXTColorBlock(curBlock + 8, newPixel, pitch, false, newFormat);

            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
            curBlock += 16;
        }
        break;

    case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
        newFormat = GL_UNSIGNED_SHORT_4_4_4_4;

        for (u4 i = 0; i < numBlocks; i++)
        {
            newPixel[0] = curBlock[0] & 0xF;
            newPixel[1] = curBlock[0] >> 4;
            newPixel[2] = curBlock[1] & 0xF;
            newPixel[3] = curBlock[1] >> 4;

            newPixel[pitch + 0] = curBlock[2] & 0xF;
            newPixel[pitch + 1] = curBlock[2] >> 4;
            newPixel[pitch + 2] = curBlock[3] & 0xF;
            newPixel[pitch + 3] = curBlock[3] >> 4;

            newPixel[pitch2 + 0] = curBlock[4] & 0xF;
            newPixel[pitch2 + 1] = curBlock[4] >> 4;
            newPixel[pitch2 + 2] = curBlock[5] & 0xF;
            newPixel[pitch2 + 3] = curBlock[5] >> 4;

            newPixel[pitch3 + 0] = curBlock[6] & 0xF;
            newPixel[pitch3 + 1] = curBlock[6] >> 4;
            newPixel[pitch3 + 2] = curBlock[7] & 0xF;
            newPixel[pitch3 + 3] = curBlock[7] >> 4;

            dxtSwizzler_DecodeDXTColorBlock(curBlock + 8, newPixel, pitch, false, newFormat);

            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
            curBlock += 16;
        }
        break;

    case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
        newFormat = GL_UNSIGNED_SHORT_5_5_5_1;
        // fall through
    case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
        for (u4 i = 0; i < numBlocks; i++)
        {
            dxtSwizzler_DecodeDXTColorBlock(curBlock, newPixel, pitch, true, newFormat);

            curBlock += 8;
            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
        }
        break;

    default:
        return NULL;
    }

    if (width % 4 != 0 || height % 4 != 0)
    {
        for (u4 y = 0; y < height; y++)
        {
            for (u4 x = 0; x < width; x++)
            {
                newData[y * width + x] = startPixel[y * pitch + x];
            }
        }

        free(startPixel);
    }

    return (u1 *)newData;
}

u1 *dxtSwizzler_CreateUncompressedTexture32(GLenum format, unsigned int width, unsigned int height, const void *data,
                                            GLenum &newFormat)
{
    const u1 *curBlock = (const u1 *)data;
    u4 *newData = (u4 *)malloc(width * height * 4);
    newFormat = GL_UNSIGNED_BYTE;

    u4 pitch, pitch2, pitch3;

    u4 *startPixel;
    u4 *newPixel;

    u4 numBlocks = ((width + 3) / 4) * ((height + 3) / 4);

    if (width % 4 != 0 || height % 4 != 0)
    {
        pitch = Max<unsigned int>(width, 4);
        startPixel = (u4 *)malloc(Max<unsigned int>(height, 4) * pitch * 4);
        newPixel = startPixel;
    }
    else
    {
        pitch = width;
        startPixel = NULL;
        newPixel = newData;
    }

    pitch2 = pitch * 2;
    pitch3 = pitch * 3;

    u4 alphaTable[8];

    switch (format)
    {
    case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
        for (u4 i = 0; i < numBlocks; i++)
        {
            alphaTable[0] = curBlock[0];
            alphaTable[1] = curBlock[1];
            if (alphaTable[0] > alphaTable[1])
            {
                alphaTable[2] = (6 * alphaTable[0] + 1 * alphaTable[1]) / 7;
                alphaTable[3] = (5 * alphaTable[0] + 2 * alphaTable[1]) / 7;
                alphaTable[4] = (4 * alphaTable[0] + 3 * alphaTable[1]) / 7;
                alphaTable[5] = (3 * alphaTable[0] + 4 * alphaTable[1]) / 7;
                alphaTable[6] = (2 * alphaTable[0] + 5 * alphaTable[1]) / 7;
                alphaTable[7] = (1 * alphaTable[0] + 6 * alphaTable[1]) / 7;
            }
            else
            {
                alphaTable[2] = (4 * alphaTable[0] + 1 * alphaTable[1]) / 5;
                alphaTable[3] = (3 * alphaTable[0] + 2 * alphaTable[1]) / 5;
                alphaTable[4] = (2 * alphaTable[0] + 3 * alphaTable[1]) / 5;
                alphaTable[5] = (1 * alphaTable[0] + 4 * alphaTable[1]) / 5;
                alphaTable[6] = 0;
                alphaTable[7] = 0xFF;
            }

            for (u4 j = 0; j < 8; j++)
            {
                alphaTable[j] <<= 24;
            }

            newPixel[0] = alphaTable[curBlock[2] & 0x07];
            newPixel[1] = alphaTable[(curBlock[2] & 0x38) >> 3];
            newPixel[2] = alphaTable[(curBlock[2] >> 6) | ((curBlock[3] & 0x01) << 2)];
            newPixel[3] = alphaTable[(curBlock[3] & 0x0E) >> 1];

            newPixel[pitch + 0] = alphaTable[(curBlock[3] & 0x70) >> 4];
            newPixel[pitch + 1] = alphaTable[(curBlock[3] >> 7) | ((curBlock[4] & 0x03) << 1)];
            newPixel[pitch + 2] = alphaTable[(curBlock[4] & 0x1C) >> 2];
            newPixel[pitch + 3] = alphaTable[(curBlock[4] & 0xE0) >> 5];

            newPixel[pitch2 + 0] = alphaTable[curBlock[5] & 0x07];
            newPixel[pitch2 + 1] = alphaTable[(curBlock[5] & 0x38) >> 3];
            newPixel[pitch2 + 2] = alphaTable[(curBlock[5] >> 6) | ((curBlock[6] & 0x01) << 2)];
            newPixel[pitch2 + 3] = alphaTable[(curBlock[6] & 0x0E) >> 1];

            newPixel[pitch3 + 0] = alphaTable[(curBlock[6] & 0x70) >> 4];
            newPixel[pitch3 + 1] = alphaTable[(curBlock[6] >> 7) | ((curBlock[7] & 0x03) << 1)];
            newPixel[pitch3 + 2] = alphaTable[(curBlock[7] & 0x1C) >> 2];
            newPixel[pitch3 + 3] = alphaTable[(curBlock[7] & 0xE0) >> 5];

            dxtSwizzler_DecodeDXTColorBlock8888(curBlock + 8, newPixel, pitch, false, true);

            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
            curBlock += 16;
        }
        break;

    case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
        for (u4 i = 0; i < numBlocks; i++)
        {
            const u4 alphaMult = 0x11000000;

            newPixel[0] = (curBlock[0] & 0xF) * alphaMult;
            newPixel[1] = (curBlock[0] >> 4) * alphaMult;
            newPixel[2] = (curBlock[1] & 0xF) * alphaMult;
            newPixel[3] = (curBlock[1] >> 4) * alphaMult;

            newPixel[pitch + 0] = (curBlock[2] & 0xF) * alphaMult;
            newPixel[pitch + 1] = (curBlock[2] >> 4) * alphaMult;
            newPixel[pitch + 2] = (curBlock[3] & 0xF) * alphaMult;
            newPixel[pitch + 3] = (curBlock[3] >> 4) * alphaMult;

            newPixel[pitch2 + 0] = (curBlock[4] & 0xF) * alphaMult;
            newPixel[pitch2 + 1] = (curBlock[4] >> 4) * alphaMult;
            newPixel[pitch2 + 2] = (curBlock[5] & 0xF) * alphaMult;
            newPixel[pitch2 + 3] = (curBlock[5] >> 4) * alphaMult;

            newPixel[pitch3 + 0] = (curBlock[6] & 0xF) * alphaMult;
            newPixel[pitch3 + 1] = (curBlock[6] >> 4) * alphaMult;
            newPixel[pitch3 + 2] = (curBlock[7] & 0xF) * alphaMult;
            newPixel[pitch3 + 3] = (curBlock[7] >> 4) * alphaMult;

            dxtSwizzler_DecodeDXTColorBlock8888(curBlock + 8, newPixel, pitch, false, true);

            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
            curBlock += 16;
        }
        break;

    case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
    case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
        for (u4 i = 0; i < numBlocks; i++)
        {
            dxtSwizzler_DecodeDXTColorBlock8888(curBlock, newPixel, pitch, true,
                                                format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT);

            curBlock += 8;
            newPixel += 4;
            if (((i + 1) % ((pitch + 3) / 4)) == 0)
            {
                newPixel += pitch3;
            }
        }
        break;

    default:
        return NULL;
    }

    if (width % 4 != 0 || height % 4 != 0)
    {
        for (u4 y = 0; y < height; y++)
        {
            for (u4 x = 0; x < width; x++)
            {
                newData[y * width + x] = startPixel[y * pitch + x];
            }
        }

        free(startPixel);
    }

    return (u1 *)newData;
}

void wrapped_glCompressedTexImage2D(RQTexture *&target, GLint level, GLenum internalformat, GLsizei width,
                                    GLsizei height, GLsizei imageSize, const void *data, bool hasMips)
{
    if (NativeFormat == STF_UNKNOWN)
    {
        dxtSwizzler_GetNativeFormat();
    }

    if (target == NULL)
    {
        RQTextureFormat format = TF_RGB_565;

        switch (NativeFormat)
        {
        case STF_DXT:
            switch (internalformat)
            {
            case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
                format = TF_DXT1;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
                format = TF_DXT1A;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
                format = TF_DXT3;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
                format = TF_DXT5;
                break;
            default:
                format = TF_RGB_565;
                break;
            }
            break;

        case STF_ATC:
            switch (internalformat)
            {
            case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
            case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
                format = TF_ATC_NoAlpha;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
                format = TF_ATC_ExplicitAlpha;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
                format = TF_ATC_InterpAlpha;
                break;
            default:
                format = TF_RGB_565;
                break;
            }
            break;

        case STF_PVR:
            if (internalformat == GL_COMPRESSED_RGB_S3TC_DXT1_EXT && width == height)
            {
                format = TF_PVR_4BPP_RGB;
                break;
            }
            // fall through: PVR only takes square DXT1, the rest is decompressed

        case STF_UNC:
            switch (internalformat)
            {
            case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
                format = TF_RGBA_4444;
                break;
            case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
                format = TF_RGBA_4444;
                break;
            }
            break;

        default:
            format = TF_RGB_565;
            break;
        }

        target = RQTexture::Create(format, width, height, hasMips);
        target->SetWrap(WM_Repeat, WM_Repeat);
    }

    switch (NativeFormat)
    {
    case STF_DXT:
        target->UploadMip(level, data);
        break;

    case STF_ATC:
    {
        GLenum newFormat;

        dxtSwizzler_InlineSwizzleATC(internalformat, width, height, data, newFormat);
        target->UploadMip(level, data);
    }
    break;

    case STF_PVR:
        if (internalformat == GL_COMPRESSED_RGB_S3TC_DXT1_EXT && width == height)
        {
            dxtSwizzler_SwizzlePVR(width, height, data);
            target->UploadMip(level, data);
            break;
        }
        // fall through

    case STF_UNC:
    {
        GLenum newFormat;
        u1 *newData = dxtSwizzler_CreateUncompressedTexture16(internalformat, width, height, data, newFormat);

        if (newData)
        {
            target->UploadMip(level, newData);
            free(newData);
        }
        else
        {
            target->UploadMip(level, data);
        }
    }
    break;

    default:
        break;
    }
}

#if !defined(GTASA_PORT_NO_GL)
void wrapped_glCompressedTexImage2D(GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height,
                                    GLsizei imageSize, const void *data)
{
    if (NativeFormat == STF_UNKNOWN)
    {
        dxtSwizzler_GetNativeFormat();
    }

    switch (NativeFormat)
    {
    case STF_DXT:
        glCompressedTexImage2D(target, level, internalformat, width, height, 0, imageSize, data);
        break;

    case STF_ATC:
    {
        GLenum newFormat;

        dxtSwizzler_InlineSwizzleATC(internalformat, width, height, data, newFormat);
        glCompressedTexImage2D(target, level, newFormat, width, height, 0, imageSize, data);
    }
    break;

    case STF_PVR:
    case STF_UNC:
    {
        GLenum newFormat;
        u1 *newData = dxtSwizzler_CreateUncompressedTexture16(internalformat, width, height, data, newFormat);

        if (newData)
        {
            if (newFormat != GL_UNSIGNED_SHORT_5_6_5)
            {
                glTexImage2D(target, level, GL_RGBA, width, height, 0, GL_RGBA, newFormat, newData);
            }
            else
            {
                glTexImage2D(target, level, GL_RGB, width, height, 0, GL_RGB, newFormat, newData);
            }

            free(newData);
        }
        else
        {
            glCompressedTexImage2D(target, level, internalformat, width, height, 0, imageSize, data);
        }
    }
    break;

    default:
        break;
    }
}
#endif

void *ConvertDXTToRaw8888(const void *data, RQTextureFormat format, unsigned int w, unsigned int h)
{
    GLenum internalformat = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;

    switch (format)
    {
    case TF_DXT1:
        internalformat = GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
        break;
    case TF_DXT1A:
        internalformat = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        break;
    case TF_DXT3:
        internalformat = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
        break;
    }

    GLenum newFormat;
    return dxtSwizzler_CreateUncompressedTexture32(internalformat, w, h, data, newFormat);
}

void *ConvertDXTToRaw16(const void *data, RQTextureFormat format, unsigned int w, unsigned int h)
{
    GLenum internalformat;

    switch (format)
    {
    case TF_DXT1:
        internalformat = GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
        break;
    case TF_DXT1A:
        internalformat = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        break;
    case TF_DXT3:
        internalformat = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
        break;
    case TF_DXT5:
        internalformat = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        break;
    default:
        internalformat = 0;
        break;
    }

    GLenum newFormat;
    return dxtSwizzler_CreateUncompressedTexture16(internalformat, w, h, data, newFormat);
}
