#include "skytexread.h"

#include <stdlib.h>
#include <string.h>

/* #5949: the PS2's native rasters decoded to RGBA (skytexread.h), apart from
   the stream and the renderer so the tests can link it alone. Ports of the
   PS2's own code, from gtasa-ps2-matching's driver/sky2 (basky.c's untwiddles,
   skyconv.c's palette order and alpha) */

/* GS TEX0's pixel formats (the PS2 SDK's SCE_GS_PSM*) */
#define SKYPSMCT32 0x00 /* real name unknown */
#define SKYPSMT8 0x13   /* real name unknown */
#define SKYPSMT4 0x14   /* real name unknown */

/* Each level's pixels, and the palette, follow a five quadword GIF header
   (TRXPOS, TRXREG, TRXDIR and the IMAGE tag; basky.c's raster create) */
#define SKYLEVELHEADERSIZE 0x50 /* real name unknown */

/* skyconv.c's skyClutSwizzle: an 8-bit palette's entries 8-15 and 16-23 of
   every 32 swapped, the GS's CSM1 order */
static const RwUInt32 skyClutSwizzle[4] = {0, 16, 8, 24};

/* basky.c's: where a PSMT8 page column's swizzle puts byte i of a 16x4 pixel
   block (as row * 16 + column) */
#define SKYTWIDDLE8ROWS(i)                                                     \
  ((((i) & 0x02) << 2) | (((i) & 0x04) >> 2) | (((i) & 0x08) >> 2) |           \
   (((i) & 0x10) >> 2) | (((i) & 0x20) >> 1))
/* and where a PSMT4 page column's puts nibble i of a 32x4 pixel block */
#define SKYTWIDDLE4ROWS(i)                                                     \
  ((((i) & 0x02) << 2) | (((i) & 0x20) >> 1) | (((i) & 0x04) >> 2) |           \
   (((i) & 0x08) >> 2) | (((i) & 0x10) >> 2) | (((i) & 0x40) >> 1))

/* skyconv.c's alpha: the GS's 128 is opaque, scaled in the packed high byte
   (skyAlphaFromPixel). Above 128, which the PS2 wraps, is held at 255 */
static RwUInt8 SkyAlphaFromPixel(RwUInt32 alpha) {
  RwUInt32 scaled = (alpha << 24) / ((128u << 24) / 255u);

  return (RwUInt8)(scaled > 255 ? 255 : scaled);
}

/* basky.c's _rwSkyRasterUntwiddle8, on a level of its own: the bytes of each
   16x4 block back out of the PSMCT32 upload's order */
static void SkyUntwiddle8(RwUInt8 *pixels, RwInt32 width, RwInt32 height) {
  RwUInt8 rows[4][SKYMAXRASTERSIZE];
  RwUInt8 block[64];
  RwInt32 y, x, row, i;

  for (y = 0; y < height; y += 4) {
    for (x = 0; x < width; x += 16) {
      memcpy(block, pixels + y * width + x * 2, 32);
      memcpy(block + 32, pixels + (y + 2) * width + x * 2, 32);

      for (i = 0; i < 64; i++) {
        RwInt32 index;

        if (y & 4)
          index = SKYTWIDDLE8ROWS(i) ^ (((i & 1) << 5) | ((~i & 1) << 2));
        else
          index = SKYTWIDDLE8ROWS(i) ^ (((i & 1) << 5) | ((i & 1) << 2));
        rows[index >> 4][x + (index & 0xF)] = block[i];
      }
    }

    for (row = 0; row < 4; row++)
      memcpy(pixels + (y + row) * width, rows[row], width);
  }
}

/* basky.c's _rwSkyRasterUntwiddle4: the nibbles of each 32x4 block back out
   of the PSMCT16 upload's order */
static void SkyUntwiddle4(RwUInt8 *pixels, RwInt32 width, RwInt32 height) {
  RwUInt8 rows[4 * (SKYMAXRASTERSIZE / 2)];
  RwUInt8 block[64];
  RwInt32 stride = width >> 1;
  RwInt32 y, x, row, i;

  for (y = 0; y < height; y += 4) {
    memset(rows, 0, sizeof(rows));

    for (x = 0; x < width; x += 32) {
      memcpy(block, pixels + y * stride + x, 32);
      memcpy(block + 32, pixels + (y + 2) * stride + x, 32);

      for (i = 0; i < 128; i++) {
        RwInt32 index;
        RwUInt8 byte = block[i >> 1];
        RwUInt8 nibble = (i & 1) ? (RwUInt8)(byte >> 4) : (RwUInt8)(byte & 0xF);
        RwUInt8 *dst;

        if (y & 4)
          index = SKYTWIDDLE4ROWS(i) ^ (((i & 1) << 6) | ((~i & 1) << 2));
        else
          index = SKYTWIDDLE4ROWS(i) ^ (((i & 1) << 6) | ((i & 1) << 2));
        /* basky.c's rows are 512 bytes apart (SKYTWIDDLE4PIXEL) */
        dst = &rows[(index >> 5) * (SKYMAXRASTERSIZE / 2) +
                    ((x + (index & 0x1F)) >> 1)];
        if (index & 1)
          *dst |= (RwUInt8)(nibble << 4);
        else
          *dst |= nibble;
      }
    }

    for (row = 0; row < 4; row++)
      memcpy(pixels + (y + row) * stride, &rows[row * (SKYMAXRASTERSIZE / 2)],
             stride);
  }
}

/* A palette entry or 32-bit pixel as RGBA, R in the low byte; 1555 entries as
   skyconv.c's SkyRGBAFrom1555 */
static void SkyColour(RwUInt8 *rgba, const RwUInt8 *src, RwInt32 bytes) {
  if (bytes == 2) {
    RwUInt32 pixel = (RwUInt32)src[0] | ((RwUInt32)src[1] << 8);

    rgba[0] = (RwUInt8)((pixel << 3) & 0xF8);
    rgba[1] = (RwUInt8)((pixel >> 2) & 0xF8);
    rgba[2] = (RwUInt8)((pixel >> 7) & 0xF8);
    rgba[3] = (pixel & 0x8000) ? 255 : 0;
  } else {
    rgba[0] = src[0];
    rgba[1] = src[1];
    rgba[2] = src[2];
    rgba[3] = SkyAlphaFromPixel(src[3]);
  }
}

RwBool _rwSkyRasterDecodeRGBA(const SkyNativeRasterHeader *header,
                              const RwUInt8 *data, RwUInt32 size,
                              RwUInt8 *rgba) {
  RwInt32 width = header->width;
  RwInt32 height = header->height;
  RwInt32 depth = header->depth;
  RwUInt32 format = (RwUInt32)header->rasterFormat & 0xFF00;
  RwUInt32 psm = (header->lsb >> 20) & 0x3F;
  RwInt32 palBytes = 0;
  RwInt32 numEntries = 0;
  RwInt32 minWidth, minHeight, levelWidth, levelHeight;
  RwBool twiddled = FALSE;
  RwUInt32 levelSize;
  RwUInt8 *pixels;
  const RwUInt8 *palette = NULL;
  RwInt32 x, y;

  if (header->version != 2 || width <= 0 || height <= 0 ||
      width > SKYMAXRASTERSIZE || height > SKYMAXRASTERSIZE)
    return FALSE;

  /* the pixel format and the palette's entries */
  switch (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) {
  case rwRASTERFORMATPAL4:
    if (depth != 4 || psm != SKYPSMT4)
      return FALSE;
    numEntries = 16;
    break;
  case rwRASTERFORMATPAL8:
    if (depth != 8 || psm != SKYPSMT8)
      return FALSE;
    numEntries = 256;
    break;
  case 0:
    if (depth != 32 || psm != SKYPSMCT32 ||
        (format & rwRASTERFORMATPIXELFORMATMASK) != rwRASTERFORMAT8888)
      return FALSE;
    break;
  default:
    return FALSE;
  }
  if (numEntries) {
    switch (format & rwRASTERFORMATPIXELFORMATMASK) {
    case rwRASTERFORMAT8888:
      palBytes = 4;
      break;
    case rwRASTERFORMAT1555:
      palBytes = 2;
      break;
    default:
      return FALSE;
    }
  }

  /* basky.c's raster create twiddles an 8-bit raster for a PSMCT32 upload, and
     a 4-bit one smaller than its limit for a PSMCT16 one, with the smallest
     level sizes SkyRasterMinMipSize gives */
  minWidth = depth == 32 ? 2 : 8;
  minHeight = 1;
  if (psm == SKYPSMT8) {
    twiddled = TRUE;
    minWidth = 16;
    minHeight = 4;
  } else if (psm == SKYPSMT4 && ((height * width * depth) >> 7) < 0x7FFF) {
    twiddled = TRUE;
    minWidth = 32;
    minHeight = 4;
  }

  levelWidth = width < minWidth ? minWidth : width;
  levelHeight = height < minHeight ? minHeight : height;
  levelSize = (RwUInt32)(levelWidth * levelHeight * depth) >> 3;
  if (twiddled && ((levelWidth & (depth == 8 ? 15 : 31)) || (levelHeight & 3)))
    return FALSE;
  if (SKYLEVELHEADERSIZE + levelSize > size)
    return FALSE;

  /* the palette follows the levels (the stream writes sysMemSize bytes of
     them, then the palette with its own header) */
  if (numEntries) {
    if ((RwUInt64)header->sysMemSize + SKYLEVELHEADERSIZE +
            (RwUInt64)numEntries * palBytes >
        size)
      return FALSE;
    palette = data + header->sysMemSize + SKYLEVELHEADERSIZE;
  }

  pixels = (RwUInt8 *)malloc(levelSize);
  if (pixels == NULL)
    return FALSE;
  memcpy(pixels, data + SKYLEVELHEADERSIZE, levelSize);

  if (twiddled) {
    if (depth == 8)
      SkyUntwiddle8(pixels, levelWidth, levelHeight);
    else
      SkyUntwiddle4(pixels, levelWidth, levelHeight);
  }

  for (y = 0; y < height; y++) {
    for (x = 0; x < width; x++) {
      RwUInt8 *dst = rgba + (y * width + x) * 4;
      RwUInt32 index;

      switch (depth) {
      case 32:
        SkyColour(dst, pixels + (y * levelWidth + x) * 4, 4);
        break;
      case 8:
        index = pixels[y * levelWidth + x];
        index = (index & 0xE7) | skyClutSwizzle[(index >> 3) & 3];
        SkyColour(dst, palette + index * palBytes, palBytes);
        break;
      default:
        index = pixels[(y * levelWidth + x) >> 1];
        index = (x & 1) ? index >> 4 : index & 0xF;
        SkyColour(dst, palette + index * palBytes, palBytes);
        break;
      }
    }
  }

  free(pixels);
  return TRUE;
}
