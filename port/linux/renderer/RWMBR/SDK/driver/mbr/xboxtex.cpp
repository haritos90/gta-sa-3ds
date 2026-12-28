// Matched shapes worth knowing: the 3-colour arm's alpha stores sit in an `if
// (doColorCompare)` after the colour arms, which the 4-colour arm makes false
// (see DecodeDXTColorBlock), and both the alpha and the OR sections index
// pixels[pitch * k + x]; CreateUncompressedImage's DXT5 index crossing a byte
// is `(b >> 6) | ((next & 1) << 2)`; the XBOX reader's DXT1 format is `alpha ==
// 0 ? RGB : RGBA`.
#include <stdlib.h>
#include <string.h>

#include "../../os/mbr/ostypes.h"
#include "../../src/baraster.h"
#include "../../src/batextur.h"
#include "../../src/plcore/bastream.h"
#include "../../src/plcore/batype.h"
#include "DXTTextureSwizzler.h"
#include "baintogl.h"

typedef struct _rwXbNativeTexture _rwXbNativeTexture;

struct _rwXbNativeTexture {
  RwInt32 id;
  RwInt32 filterAndAddress;
  RwChar name[32];
  RwChar mask[32];
};

typedef struct _rwXbNativeRaster _rwXbNativeRaster;

struct _rwXbNativeRaster {
  RwInt32 format;
  RwUInt16 alpha;
  RwUInt16 cube;
  RwUInt16 width;
  RwUInt16 height;
  RwUInt8 depth;
  RwUInt8 numMipLevels;
  RwUInt8 type;
  RwUInt8 dxtFormat;
  RwUInt32 size;
};

RwUInt32 GetMipSize(const RwRaster *raster, RwInt32 format, RwUInt8 dxtFormat,
                    RwUInt32 width, RwUInt32 height) {
  if (dxtFormat) {
    // arm64 tests dxtFormat == 1 before the product: the product in each arm
    // (line 70's columns 7 and 17 suggest a macro; unconfirmed)
    return (dxtFormat == 1)
               ? (((width > 4) ? width : 4) * ((height > 4) ? height : 4)) >> 1
               : (((width > 4) ? width : 4) * ((height > 4) ? height : 4));
  }

  return raster->stride * height;
}

inline void DecodeDXTColorBlock(const RwUInt8 *dxtBlock, RwUInt32 *pixels,
                                RwUInt32 pitch, bool doColorCompare) {
  RwUInt32 colorTable[4];

  RwUInt16 color1 = dxtBlock[1] * 256 + dxtBlock[0];
  RwUInt16 color2 = dxtBlock[3] * 256 + dxtBlock[2];

  colorTable[0] = ((color1 >> 8) & 0xF8) | ((color1 << 5) & 0xFC00) |
                  ((color1 << 19) & 0xF80000);
  colorTable[1] = ((color2 >> 8) & 0xF8) | ((color2 << 5) & 0xFC00) |
                  ((color2 << 19) & 0xF80000);

  if (!doColorCompare || colorTable[0] > colorTable[1]) {
    colorTable[2] = (((2 * (colorTable[0] & 0x000000FF) +
                       1 * (colorTable[1] & 0x000000FF)) /
                      3)
                     << 0) |
                    (((2 * ((colorTable[0] & 0x0000FF00) >> 8) +
                       1 * ((colorTable[1] & 0x0000FF00) >> 8)) /
                      3)
                     << 8) |
                    (((2 * ((colorTable[0] & 0x00FF0000) >> 16) +
                       1 * ((colorTable[1] & 0x00FF0000) >> 16)) /
                      3)
                     << 16);
    colorTable[3] = (((1 * (colorTable[0] & 0x000000FF) +
                       2 * (colorTable[1] & 0x000000FF)) /
                      3)
                     << 0) |
                    (((1 * ((colorTable[0] & 0x0000FF00) >> 8) +
                       2 * ((colorTable[1] & 0x0000FF00) >> 8)) /
                      3)
                     << 8) |
                    (((1 * ((colorTable[0] & 0x00FF0000) >> 16) +
                       2 * ((colorTable[1] & 0x00FF0000) >> 16)) /
                      3)
                     << 16);
    doColorCompare = false;
  } else {
    colorTable[2] = (((1 * (colorTable[0] & 0x000000FF) +
                       1 * (colorTable[1] & 0x000000FF)) /
                      2)
                     << 0) |
                    (((1 * ((colorTable[0] & 0x0000FF00) >> 8) +
                       1 * ((colorTable[1] & 0x0000FF00) >> 8)) /
                      2)
                     << 8) |
                    (((1 * ((colorTable[0] & 0x00FF0000) >> 16) +
                       1 * ((colorTable[1] & 0x00FF0000) >> 16)) /
                      2)
                     << 16);
    colorTable[3] = colorTable[2];
  }

  // The 4-colour arm clears doColorCompare (the original's location list for it
  // has a constant 0 from there to the end, on both builds), so jump threading
  // takes the alpha test out of both arms before GVN: the alpha stores keep a
  // branch around them (with a plain block in the 3-colour arm, GVN's scalar
  // PRE adds phis to the OR section) and sit at the else's depth (their column,
  // 121:13). The 3-colour arm stores colorTable[3] as a copy: its strd then has
  // the colorTable[2] statement's row (110:17), while the 4-colour arm's
  // colorTable[3] store, sunk into the join and threaded back, has line 0, as
  // in the original; a `colorTable[2] = colorTable[3] = ...` chain puts line 0
  // on both (#1081).
  if (doColorCompare) {
    const int fullAlpha = 0xFF000000;

    pixels[0] = (dxtBlock[4] & 0x03) == 0x03 ? 0 : fullAlpha;
    pixels[1] = (dxtBlock[4] & 0x0C) == 0x0C ? 0 : fullAlpha;
    pixels[2] = (dxtBlock[4] & 0x30) == 0x30 ? 0 : fullAlpha;
    pixels[3] = (dxtBlock[4] & 0xC0) == 0xC0 ? 0 : fullAlpha;

    pixels[pitch + 0] = (dxtBlock[5] & 0x03) == 0x03 ? 0 : fullAlpha;
    pixels[pitch + 1] = (dxtBlock[5] & 0x0C) == 0x0C ? 0 : fullAlpha;
    pixels[pitch + 2] = (dxtBlock[5] & 0x30) == 0x30 ? 0 : fullAlpha;
    pixels[pitch + 3] = (dxtBlock[5] & 0xC0) == 0xC0 ? 0 : fullAlpha;

    pixels[pitch * 2 + 0] = (dxtBlock[6] & 0x03) == 0x03 ? 0 : fullAlpha;
    pixels[pitch * 2 + 1] = (dxtBlock[6] & 0x0C) == 0x0C ? 0 : fullAlpha;
    pixels[pitch * 2 + 2] = (dxtBlock[6] & 0x30) == 0x30 ? 0 : fullAlpha;
    pixels[pitch * 2 + 3] = (dxtBlock[6] & 0xC0) == 0xC0 ? 0 : fullAlpha;

    pixels[pitch * 3 + 0] = (dxtBlock[7] & 0x03) == 0x03 ? 0 : fullAlpha;
    pixels[pitch * 3 + 1] = (dxtBlock[7] & 0x0C) == 0x0C ? 0 : fullAlpha;
    pixels[pitch * 3 + 2] = (dxtBlock[7] & 0x30) == 0x30 ? 0 : fullAlpha;
    pixels[pitch * 3 + 3] = (dxtBlock[7] & 0xC0) == 0xC0 ? 0 : fullAlpha;
  }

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

RwUInt32 *CreateUncompressedImage(RwUInt8 *data, RwUInt8 dxtFormat,
                                  RwUInt32 width, RwUInt32 height,
                                  RwUInt8 hasAlpha) {
  RwUInt32 *ret = (RwUInt32 *)malloc(width * height * 4);

  // sizes that aren't whole blocks give a white image
  if ((width & 3) || (height & 3)) {
    memset(ret, 0xFF, width * height * 4);
    return ret;
  }

  const RwUInt8 *curBlock = data;
  RwUInt32 curWidth = width;
  RwUInt32 curHeight = height;
  RwUInt32 pitch, pitch2, pitch3;
  RwUInt32 *newPixel = ret;
  RwUInt32 numBlocks = ((width + 3) / 4) * ((height + 3) / 4);

  memset(ret, 0, width * height * 4);

  pitch = width;
  pitch2 = width * 2;
  pitch3 = width * 3;

  RwUInt8 alphaTable[8];

  if (dxtFormat == 5) {
    for (RwUInt32 i = 0; i < numBlocks; i++) {
      alphaTable[0] = curBlock[0];
      alphaTable[1] = curBlock[1];
      if (alphaTable[0] > alphaTable[1]) {
        alphaTable[2] = (6 * alphaTable[0] + 1 * alphaTable[1]) / 7;
        alphaTable[3] = (5 * alphaTable[0] + 2 * alphaTable[1]) / 7;
        alphaTable[4] = (4 * alphaTable[0] + 3 * alphaTable[1]) / 7;
        alphaTable[5] = (3 * alphaTable[0] + 4 * alphaTable[1]) / 7;
        alphaTable[6] = (2 * alphaTable[0] + 5 * alphaTable[1]) / 7;
        alphaTable[7] = (1 * alphaTable[0] + 6 * alphaTable[1]) / 7;
      } else {
        // original bug: the 6-alpha mode's steps are fifths, but these divide
        // by 7 (DXTTextureSwizzler's decoders divide by 5)
        alphaTable[2] = (4 * alphaTable[0] + 1 * alphaTable[1]) / 7;
        alphaTable[3] = (3 * alphaTable[0] + 2 * alphaTable[1]) / 7;
        alphaTable[4] = (2 * alphaTable[0] + 3 * alphaTable[1]) / 7;
        alphaTable[5] = (1 * alphaTable[0] + 4 * alphaTable[1]) / 7;
        alphaTable[6] = 0;
        alphaTable[7] = 255;
      }

      newPixel[0] = alphaTable[curBlock[2] & 7] << 24;
      newPixel[1] = alphaTable[(curBlock[2] >> 3) & 7] << 24;
      newPixel[2] = alphaTable[(curBlock[2] >> 6) | ((curBlock[3] & 1) << 2)]
                    << 24;
      newPixel[3] = alphaTable[(curBlock[3] >> 1) & 7] << 24;

      newPixel[pitch + 0] = alphaTable[(curBlock[3] >> 4) & 7] << 24;
      newPixel[pitch + 1] =
          alphaTable[(curBlock[3] >> 7) | ((curBlock[4] & 3) << 1)] << 24;
      newPixel[pitch + 2] = alphaTable[(curBlock[4] >> 2) & 7] << 24;
      newPixel[pitch + 3] = alphaTable[curBlock[4] >> 5] << 24;

      newPixel[pitch2 + 0] = alphaTable[curBlock[5] & 7] << 24;
      newPixel[pitch2 + 1] = alphaTable[(curBlock[5] >> 3) & 7] << 24;
      newPixel[pitch2 + 2] =
          alphaTable[(curBlock[5] >> 6) | ((curBlock[6] & 1) << 2)] << 24;
      newPixel[pitch2 + 3] = alphaTable[(curBlock[6] >> 1) & 7] << 24;

      newPixel[pitch3 + 0] = alphaTable[(curBlock[6] >> 4) & 7] << 24;
      newPixel[pitch3 + 1] =
          alphaTable[(curBlock[6] >> 7) | ((curBlock[7] & 3) << 1)] << 24;
      newPixel[pitch3 + 2] = alphaTable[(curBlock[7] >> 2) & 7] << 24;
      newPixel[pitch3 + 3] = alphaTable[curBlock[7] >> 5] << 24;

      DecodeDXTColorBlock(curBlock + 8, newPixel, pitch, false);

      newPixel += 4;
      if (((i + 1) % ((width + 3) / 4)) == 0) {
        newPixel += pitch3;
      }
      curBlock += 16;
    }
  } else if (dxtFormat == 3) {
    for (RwUInt32 i = 0; i < numBlocks; i++) {
      newPixel[0] = curBlock[0] << 28;
      newPixel[1] = (curBlock[0] & 0xF0) << 24;
      newPixel[2] = curBlock[1] << 28;
      newPixel[3] = (curBlock[1] & 0xF0) << 24;

      newPixel[pitch + 0] = curBlock[2] << 28;
      newPixel[pitch + 1] = (curBlock[2] & 0xF0) << 24;
      newPixel[pitch + 2] = curBlock[3] << 28;
      newPixel[pitch + 3] = (curBlock[3] & 0xF0) << 24;

      newPixel[pitch2 + 0] = curBlock[4] << 28;
      newPixel[pitch2 + 1] = (curBlock[4] & 0xF0) << 24;
      newPixel[pitch2 + 2] = curBlock[5] << 28;
      newPixel[pitch2 + 3] = (curBlock[5] & 0xF0) << 24;

      newPixel[pitch3 + 0] = curBlock[6] << 28;
      newPixel[pitch3 + 1] = (curBlock[6] & 0xF0) << 24;
      newPixel[pitch3 + 2] = curBlock[7] << 28;
      newPixel[pitch3 + 3] = (curBlock[7] & 0xF0) << 24;

      DecodeDXTColorBlock(curBlock + 8, newPixel, pitch, false);

      newPixel += 4;
      if (((i + 1) % ((width + 3) / 4)) == 0) {
        newPixel += pitch3;
      }
      curBlock += 16;
    }
  } else if (dxtFormat == 1) {
    for (RwUInt32 i = 0; i < numBlocks; i++) {
      for (unsigned int x = 0; x < 4; x++) {
        newPixel[x] = 0xFF000000;
        newPixel[pitch + x] = 0xFF000000;
        newPixel[pitch2 + x] = 0xFF000000;
        newPixel[pitch3 + x] = 0xFF000000;
      }

      DecodeDXTColorBlock(curBlock, newPixel, pitch, hasAlpha);

      curBlock += 8;
      newPixel += 4;
      if (((i + 1) % ((width + 3) / 4)) == 0) {
        newPixel += pitch3;
      }
    }
  }

  return ret;
}

RwBool _rwOpenGLNativeTextureReadXBOX(void *streamIn, void *textureIn) {
  RwStream *stream = (RwStream *)streamIn;
  RwTexture *texture;
  RwRaster *raster;
  _rwGlRasterExt *rasExt;
  _rwXbNativeTexture nativeTexture;
  _rwXbNativeRaster nativeRaster;

  nativeTexture.id = rwID_XBOX;

  if (RwStreamRead(stream, &nativeTexture.filterAndAddress,
                   sizeof(nativeTexture) - sizeof(RwInt32)) !=
      sizeof(nativeTexture) - sizeof(RwInt32)) {
    return FALSE;
  }

  if (RwStreamRead(stream, &nativeRaster, sizeof(nativeRaster)) !=
      sizeof(nativeRaster)) {
    return FALSE;
  }

  if (nativeRaster.dxtFormat == 0xC) {
    nativeRaster.dxtFormat = 1;
  } else if (nativeRaster.dxtFormat == 0xF) {
    nativeRaster.dxtFormat =
        (nativeRaster.format == (rwRASTERFORMAT8888 | rwRASTERFORMATMIPMAP))
            ? 5
            : 3;
  } else if (nativeRaster.dxtFormat > 1) {
    nativeRaster.dxtFormat = 5;
  }

  if (nativeRaster.cube) {
    raster = RwRasterCreate(
        nativeRaster.width, nativeRaster.height, nativeRaster.depth,
        nativeRaster.type | nativeRaster.format | rwRASTERDONTALLOCATE);

    raster->cFlags &= ~rwRASTERDONTALLOCATE;
  } else {
    raster = RwRasterCreate(nativeRaster.width, nativeRaster.height,
                            nativeRaster.depth,
                            nativeRaster.type | nativeRaster.format);

    if (raster == NULL) {
      return FALSE;
    }
  }

  rasExt = RASTEREXTFROMRASTER(raster);

  rasExt->dxtFormat = nativeRaster.dxtFormat;

  rasExt->alpha = nativeRaster.alpha;

  rasExt->cube = nativeRaster.cube;

  if (nativeRaster.format & rwRASTERFORMATPAL4) {
    RwUInt8 *palette;
    RwUInt32 size;

    palette = RwRasterLockPalette(raster, rwRASTERLOCKWRITE);
    size = sizeof(RwRGBA) * 32;
    if (RwStreamRead(stream, palette, size) != size) {
      return FALSE;
    }
    RwRasterUnlockPalette(raster);
  } else if (nativeRaster.format & rwRASTERFORMATPAL8) {
    RwUInt8 *palette;
    RwUInt32 size;

    palette = RwRasterLockPalette(raster, rwRASTERLOCKWRITE);
    size = sizeof(RwRGBA) * 256;
    if (RwStreamRead(stream, palette, size) != size) {
      return FALSE;
    }
    RwRasterUnlockPalette(raster);
  }

  if (!rasExt->cube) {
    RwUInt32 mipSize = GetMipSize(raster, 0, nativeRaster.dxtFormat,
                                  raster->width, raster->height);
    RwUInt8 *topMip = (RwUInt8 *)malloc(mipSize);

    if (RwStreamRead(stream, topMip, mipSize) != mipSize) {
      return FALSE;
    }

    RwUInt32 curWidth = raster->width;
    RwUInt32 curHeight = raster->height;
    RwUInt32 curMip = 0;

    for (;;) {
      if (rasExt->dxtFormat) {
        GLenum compressedFormat = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;

        switch (rasExt->dxtFormat) {
        case 1:
          compressedFormat = (nativeRaster.alpha == 0)
                                 ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT
                                 : GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
          break;

        case 3:
          compressedFormat = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
          break;

        case 5:
          compressedFormat = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
          break;
        }

        // only the top mip is read and uploaded; the loop walks the mip sizes,
        // and the rest is skipped below
        if (curMip == 0) {
          wrapped_glCompressedTexImage2D(
              rasExt->tex, curMip, compressedFormat, curWidth, curHeight,
              GetMipSize(raster, 0, rasExt->dxtFormat, curWidth, curHeight),
              topMip, false);
        }
      }

      if (curWidth == 1 && curHeight == 1) {
        break;
      }

      curHeight = (curHeight > 2) ? (curHeight >> 1) : 1;
      curWidth = (curWidth > 2) ? (curWidth >> 1) : 1;
      curMip++;
    }

    free(topMip);

    RwStreamSkip(stream, nativeRaster.size - mipSize);
  }

  texture = RwTextureCreate(raster);
  if (texture == NULL) {
    RwRasterDestroy(raster);
    return FALSE;
  }

  RwTextureSetFilterMode(texture, nativeTexture.filterAndAddress &
                                      rwTEXTUREFILTERMODEMASK);
  RwTextureSetAddressingU(
      texture,
      (nativeTexture.filterAndAddress & rwTEXTUREADDRESSINGUMASK) >> 8);
  RwTextureSetAddressingV(
      texture,
      (nativeTexture.filterAndAddress & rwTEXTUREADDRESSINGVMASK) >> 12);

  RwTextureSetName(texture, nativeTexture.name);
  RwTextureSetMaskName(texture, nativeTexture.mask);

  *((RwTexture **)textureIn) = texture;

  return TRUE;
}
