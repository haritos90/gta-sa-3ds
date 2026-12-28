// Matched shapes worth knowing: GetDataAsMips' lastImage offsets are the only
// mix found that gives both builds' LSR choice (the original text is
// unconfirmed: the columns only show the `+` before each offset), and its loops
// are `while (true)` with the halving in an if/else-break, as the line table's
// columns put the tests at two tabs; d3dToRQ only keeps its A8R8G8B8/X8R8G8B8
// case (a separate range test) with the DXT cases first in the switch;
// ReadTextureDataRaster compares `info.allPixelSize != RwStreamRead(...)` (size
// loaded before the call) and picks destFormat with an if/else-if chain; the
// mip halving is an if/else, not a ternary (543:16 and 543:42 fit `if
// (curHeight>2) curHeight = curHeight >> 1;` on one line); in the D3D9 reader
// rasterHandled is set at the start of the handled block, the face count is
// computed once (`face = cube == 0 ? 1 : 6; face != 0; face--`), the RGB swap
// walks a pointer, and the cpPixels copy tests privateFlags first.
#include <stdlib.h>
#include <string.h>

#include "../../gl2toes2/stubbedgl.h"
#include "../../os/mbr/ostypes.h"
#include "../../rq/RQTexture.h"
#include "../../src/baraster.h"
#include "../../src/batextur.h"
#include "../../src/plcore/bastream.h"
#include "../../src/plcore/batype.h"
#include "baintogl.h"
#include "bastdogl.h"

// D3D9 surface formats a PC D3D9 texture can come in
#define D3DFMT_A8R8G8B8 21
#define D3DFMT_X8R8G8B8 22
#define D3DFMT_DXT1 0x31545844
#define D3DFMT_DXT3 0x33545844
#define D3DFMT_DXT5 0x35545844

RwUInt32 GetNumLevels(RwUInt32 width, RwUInt32 height) {
  RwUInt32 numLevels = 1;
  RwUInt32 curWidth = width;
  RwUInt32 curHeight = height;

  // The line table puts numLevels++ (48) before the shifts, height's first (51,
  // 52), then the clamps (54, 55)
  while (curWidth != 1 || curHeight != 1) {
    numLevels++;

    curHeight >>= 1;
    curWidth >>= 1;

    if (curWidth == 0)
      curWidth = 1;
    if (curHeight == 0)
      curHeight = 1;
  }

  return numLevels;
}

RwUInt32 GetNumPixels(RwUInt32 width, RwUInt32 height) {
  RwUInt32 numPixels = 0;
  RwUInt32 curWidth = width;
  RwUInt32 curHeight = height;

  while (true) {
    numPixels += curWidth * curHeight;

    if (curWidth == 1 && curHeight == 1)
      break;

    curHeight >>= 1;
    curWidth >>= 1;

    if (curWidth == 0)
      curWidth = 1;
    if (curHeight == 0)
      curHeight = 1;
  }

  return numPixels;
}

RwUInt8 GetDataHasAlpha(RwUInt8 *imageData, RwUInt32 width, RwUInt32 height) {
  for (RwUInt32 p = 0; p < width * height; p++) {
    if (imageData[p * 4 + 3] != 0xFF) {
      return TRUE;
    }
  }

  return FALSE;
}

RwUInt8 *GetDataAsMips(RwUInt8 *imageData, RwUInt32 width, RwUInt32 height,
                       bool hasAlpha) {
  RwUInt32 fullSize = 0;
  RwUInt32 curWidth = width;
  RwUInt32 curHeight = height;

  while (true) {
    fullSize += curWidth * curHeight * 4;

    if (curWidth != 1 || curHeight != 1) {
      curHeight >>= 1;
      curWidth >>= 1;

      if (curWidth == 0)
        curWidth = 1;
      if (curHeight == 0)
        curHeight = 1;
    } else
      break;
  }

  RwUInt8 *ret = (RwUInt8 *)malloc(fullSize);
  RwUInt8 *curPix = ret;
  RwUInt8 *lastImage = ret;
  RwUInt8 *curImage = ret + width * height * 4;

  memcpy(curPix, imageData, width * height * 4);

  curWidth = width;
  curHeight = height;

  RwUInt32 lastWidth = curWidth;
  RwUInt32 lastHeight = curHeight;

  while (true) {
    if (curWidth != 1 || curHeight != 1) {
      curHeight >>= 1;
      curWidth >>= 1;

      if (curWidth == 0)
        curWidth = 1;
      if (curHeight == 0)
        curHeight = 1;
    } else
      break;

    for (RwUInt32 y = 0; y < curHeight; y++) {
      for (RwUInt32 x = 0; x < curWidth; x++) {
        RwUInt8 *curPixel = curImage + (y * curWidth + x) * 4;
        RwUInt8 lastUL[4], lastUR[4], lastLL[4], lastLR[4];

        if (lastWidth == 1 || lastHeight == 1) {
          memcpy(lastUL, lastImage, 4);
          memcpy(lastUR, lastImage, 4);
          memcpy(lastLL, lastImage, 4);
          memcpy(lastLR, lastImage, 4);
        } else {
          memcpy(lastUL, lastImage + ((y * 2) * lastWidth + (x * 2)) * 4, 4);
          memcpy(lastUR, lastImage + (y * 2 * lastWidth + x * 2 + 1) * 4, 4);
          memcpy(lastLL, lastImage + ((y * 2 + 1) * lastWidth + (x * 2)) * 4,
                 4);
          memcpy(lastLR,
                 lastImage + (y * 2 * lastWidth + x * 2 + 1 + lastWidth) * 4,
                 4);
        }

        // Transparent texels take the colour of the first visible one of the
        // four, so they don't darken the average
        if (hasAlpha) {
          if (lastUL[3] != 0) {
            if (lastUR[3] == 0) {
              memcpy(lastUR, lastUL, 4);
            }
            if (lastLL[3] == 0) {
              memcpy(lastLL, lastUL, 4);
            }
            if (lastLR[3] == 0) {
              memcpy(lastLR, lastUL, 4);
            }
          } else if (lastUR[3] != 0) {
            if (lastUL[3] == 0) {
              memcpy(lastUL, lastUR, 4);
            }
            if (lastLL[3] == 0) {
              memcpy(lastLL, lastUR, 4);
            }
            if (lastLR[3] == 0) {
              memcpy(lastLR, lastUR, 4);
            }
          } else if (lastLL[3] != 0) {
            if (lastUL[3] == 0) {
              memcpy(lastUL, lastLL, 4);
            }
            if (lastUR[3] == 0) {
              memcpy(lastUR, lastLL, 4);
            }
            if (lastLR[3] == 0) {
              memcpy(lastLR, lastLL, 4);
            }
          } else if (lastLR[3] != 0) {
            if (lastUL[3] == 0) {
              memcpy(lastUL, lastLR, 4);
            }
            if (lastUR[3] == 0) {
              memcpy(lastUR, lastLR, 4);
            }
            if (lastLL[3] == 0) {
              memcpy(lastLL, lastLR, 4);
            }
          }
        }

        for (RwUInt32 i = 0; i < 4; i++) {
          curPixel[i] = (lastUL[i] + lastUR[i] + lastLL[i] + lastLR[i] + 2) / 4;
        }
      }
    }

    lastWidth = curWidth;
    lastHeight = curHeight;
    lastImage = curImage;
    curImage = lastImage + curWidth * curHeight * 4;
  }

  return ret;
}

NativeTextureInfo CreateTextureData(RwPlatformID withType,
                                    RwRaster *forRaster) {
  NativeTextureInfo ret;

  memset(&ret, 0, sizeof(ret));

  return ret;
}

RwRaster *ReadTextureDataRaster(RwUInt32 id, RwStream *stream,
                                RwBool makeCubeMap) {
  NativeTextureInfo info;

  // 20 bytes on both architectures (the arm64 original too, where sizeof(info)
  // is 24): the stream's 32-bit layout
  if (RwStreamRead(stream, &info, 20) != 20) {
    return nullptr;
  }

  info.allPixelData = (RwUInt8 *)malloc(info.allPixelSize);
  if (info.allPixelSize !=
      RwStreamRead(stream, info.allPixelData, info.allPixelSize)) {
    return nullptr;
  }

  RwRaster *raster =
      RwRasterCreate(info.width, info.height, 32,
                     rwRASTERTYPETEXTURE | rwRASTERFORMATMIPMAP |
                         (info.alpha ? rwRASTERFORMAT8888 : rwRASTERFORMAT888));

  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);

  rasExt->dxtFormat = info.format;
  rasExt->alpha = info.alpha;
  rasExt->cube = 0;

  RwUInt32 curWidth = raster->width;
  RwUInt32 curHeight = raster->height;
  RwUInt32 curMip = 0;
  RwUInt8 *curData = info.allPixelData;

  RQTextureFormat destFormat = TF_RGB_565;
  if (rasExt->dxtFormat) {
    destFormat = TF_RGB_565;
  } else if (info.alpha) {
    destFormat = TF_RGBA_4444;
  } else {
    destFormat = TF_RGB_565;
  }

  if (rasExt->tex == nullptr) {
    rasExt->tex =
        RQTexture::Create(destFormat, curWidth, curHeight, info.numLevels > 1);
    rasExt->tex->SetWrap(WM_Repeat, WM_Repeat);
  }

  do {
    if (rasExt->dxtFormat) {
      // the compressed data starts with a table of the mips' sizes
      RwUInt32 *mipSizes = (RwUInt32 *)info.allPixelData;

      if (curMip == 0) {
        curData += info.numLevels * sizeof(RwUInt32);
      }

      rasExt->tex->UploadMip(curMip, curData);

      curData += mipSizes[curMip];
    } else {
      if (!makeCubeMap) {
        rasExt->tex->UploadMip(curMip, curData);
      }

      curData += curWidth * curHeight * 2;
    }

    curMip++;

    if (curWidth == 1 && curHeight == 1) {
      break;
    }

    if (curHeight > 2) {
      curHeight = curHeight >> 1;
    } else {
      curHeight = 1;
    }

    if (curWidth > 2) {
      curWidth = curWidth >> 1;
    } else {
      curWidth = 1;
    }
  } while (info.numLevels != 1);

  if (!makeCubeMap) {
    rasExt->tex->SetMipMode(MM_LinearLinear);
  }

  free(info.allPixelData);

  return raster;
}

bool d3dhasAlpha(RwUInt32 d3dformat, RwUInt8 flags) {
  switch (d3dformat) {
  // PC: D3DFMT_X8R8G8B8 has no alpha (PC's _rwD3D9NativeTextureRead creates its
  // raster at the format the TXD stores, rwRASTERFORMAT888): it goes to the
  // default's test of the TXD's alpha flag (CJ's skin, the player's torso
  // textures, are X8R8G8B8 with an X byte of 0, which drew alpha-tested away,
  // #4450)
  case D3DFMT_A8R8G8B8:
  case D3DFMT_DXT3:
  case D3DFMT_DXT5:
    return true;

  default:
    return flags & 1;
  }
}

RQTextureFormat d3dToRQ(RwUInt32 d3dformat, RwUInt8 flags) {
  switch (d3dformat) {
  case D3DFMT_DXT1:
    return (flags & 1) ? TF_DXT1A : TF_DXT1;

  case D3DFMT_DXT3:
    return TF_DXT3;

  case D3DFMT_DXT5:
    return TF_DXT5;

  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
    return TF_RGBA_8888;
  }

  return TF_RGBA_8888;
}

RwBool d3dShouldSwap(RwUInt32 d3dformat) {
  return d3dformat == D3DFMT_A8R8G8B8 || d3dformat == D3DFMT_X8R8G8B8;
}

using _rwD3D9NativeTexture = struct _rwD3D9NativeTexture;

struct _rwD3D9NativeTexture {
  RwInt32 id;
  RwInt32 filterAndAddress;
  RwChar name[32];
  RwChar mask[32];
};

using _rwD3D9NativeRaster = struct _rwD3D9NativeRaster;

struct _rwD3D9NativeRaster {
  RwUInt32 format;
  RwUInt32 d3dFormat;
  RwUInt16 width;
  RwUInt16 height;
  RwUInt8 depth;
  RwUInt8 numMipLevels;
  RwUInt8 type;
  RwUInt8 flags; // 1: has alpha, 2: a cube map (read by the generic path)
};

RwBool _rwOpenGLNativeTextureReadD3D9(void *streamIn, void *textureIn) {
  RwStream *stream = (RwStream *)streamIn;
  RwRaster *raster;
  RwTexture *texture;
  _rwD3D9NativeRaster nativeRaster;
  _rwD3D9NativeTexture nativeTexture;

  // the chunk's id was read already, so the id test below always passes
  nativeTexture.id = rwID_PCD3D9;

  if (RwStreamRead(stream, &nativeTexture.filterAndAddress,
                   sizeof(nativeTexture) - sizeof(RwInt32)) !=
          sizeof(nativeTexture) - sizeof(RwInt32) ||
      nativeTexture.id != rwID_PCD3D9) {
    return FALSE;
  }

  if (RwStreamRead(stream, &nativeRaster, sizeof(nativeRaster)) !=
      sizeof(nativeRaster)) {
    return FALSE;
  }

  bool rasterHandled = false;

  {
    RwUInt32 dxtFormat = nativeRaster.d3dFormat;
    const bool hasAlpha = d3dhasAlpha(dxtFormat, nativeRaster.flags);
    RwUInt32 levels;

    raster =
        RwRasterCreate(nativeRaster.width, nativeRaster.height, 32,
                       (nativeRaster.numMipLevels > 1
                            ? rwRASTERTYPETEXTURE | rwRASTERFORMATMIPMAP
                            : rwRASTERTYPETEXTURE) |
                           (hasAlpha ? rwRASTERFORMAT8888 : rwRASTERFORMAT888));
    if (raster == nullptr) {
      return FALSE;
    }

    _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);

    levels = (RwRasterGetFormat(raster) & rwRASTERFORMATMIPMAP)
                 ? nativeRaster.numMipLevels
                 : 1;

    if (!(nativeRaster.flags & 2)) {
      rasterHandled = true;

      rasExt->dxtFormat = dxtFormat;
      rasExt->alpha = hasAlpha;
      rasExt->cube = 0;

      RQTextureFormat destFormat = d3dToRQ(dxtFormat, nativeRaster.flags);
      const unsigned int maxSize =
          RQTexture::GetTextureSize(raster->width, raster->height, destFormat);
      RwUInt32 curWidth = raster->width;
      RwUInt32 curHeight = raster->height;
      RwUInt32 curMip = 0;
      RwUInt8 *curData = (RwUInt8 *)malloc(maxSize);

      if (rasExt->tex == nullptr) {
        rasExt->tex = RQTexture::Create(destFormat, raster->width,
                                        raster->height, levels > 1);
        rasExt->tex->SetWrap(WM_Repeat, WM_Repeat);
      }

      do {
        RwUInt32 size;

        // a level bigger than the texture's first is a broken file: it would
        // have been read past curData. The buffer is freed on each failure
        // (it leaked)
        if (RwStreamRead(stream, &size, sizeof(size)) != sizeof(size) ||
            size > maxSize) {
          free(curData);
          RwRasterUnlock(raster);
          RwRasterDestroy(raster);
          return FALSE;
        }

        if (size != 0) {
          if (RwStreamRead(stream, curData, size) != size) {
            free(curData);
            RwRasterUnlock(raster);
            RwRasterDestroy(raster);
            return FALSE;
          }

          // PC: the kept level 0 (rwRASTERMAINTAINCPU) is D3D9's locked layout,
          // the TXD's own A8R8G8B8 or X8R8G8B8 words (B, G, R, A in memory), as
          // _rwD3D9RasterLock gives a managed texture's: kept before the swap
          // below, which is for the upload (#4579; the lock and unlock convert
          // the same way)
          if ((raster->privateFlags & rwRASTERMAINTAINCPU) && curMip == 0 &&
              size == curWidth * curHeight * 4) {
            raster->cpPixels = (RwUInt8 *)malloc(size);
            memcpy(raster->cpPixels, curData, size);
          }

          if (d3dShouldSwap(dxtFormat)) {
            RwUInt32 *colorData = (RwUInt32 *)curData;
            // Swap each pixel's red and blue bytes
            for (unsigned int i = 0; i < size / 4; i++) {
              *colorData = (*colorData & 0xFF00FF00) |
                           ((*colorData >> 16) & 0xFF) |
                           ((*colorData << 16) & 0xFF0000);
              colorData++;
            }
          }
        }

        rasExt->tex->UploadMip(curMip, curData);

        curMip++;

        if (curWidth == 1 && curHeight == 1) {
          break;
        }

        curHeight = (curHeight > 2) ? (curHeight >> 1) : 1;
        curWidth = (curWidth > 2) ? (curWidth >> 1) : 1;
      } while (levels != 1);

      rasExt->tex->SetMipMode(levels == 1 ? MM_None : MM_LinearLinear);

      free(curData);
    }
  }

  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);

  if (!rasterHandled) {
    if ((nativeRaster.format == (RwUInt32)RwRasterGetFormat(raster)) &&
        (nativeRaster.width == raster->width) &&
        (nativeRaster.height == raster->height)) {
      RwUInt32 numMipLevels = nativeRaster.numMipLevels;
      RwUInt32 face = 1;
      RwUInt32 autoMipmap;
      RwUInt32 i;

      autoMipmap = raster->cFormat & (rwRASTERFORMATAUTOMIPMAP >> 8);
      raster->cFormat &= ~autoMipmap;

      for (face = (rasExt->cube == 0 ? 1 : 6); face != 0; face--) {
        for (i = 0; i < numMipLevels; i++) {
          RwUInt8 *pixels;
          RwUInt32 size;

          pixels = RwRasterLock(raster, (RwUInt8)i, rwRASTERLOCKWRITE);

          if (RwStreamRead(stream, &size, sizeof(RwUInt32)) !=
              sizeof(RwUInt32)) {
            RwRasterUnlock(raster);
            RwRasterDestroy(raster);
            return FALSE;
          }

          if (RwStreamRead(stream, pixels, size) != size) {
            RwRasterUnlock(raster);
            RwRasterDestroy(raster);
            return FALSE;
          }

          RwRasterUnlock(raster);
        }
      }

      raster->cFormat |= autoMipmap;
    } else {
      RwRasterDestroy(raster);
      return FALSE;
    }
  }

  texture = RwTextureCreate(raster);
  if (texture == nullptr) {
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
