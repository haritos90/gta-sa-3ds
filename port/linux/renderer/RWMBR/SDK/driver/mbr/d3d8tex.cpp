#include <stdlib.h>

#include "../../os/mbr/ostypes.h"
#include "../../src/baimage.h"
#include "../../src/baimras.h"
#include "../../src/baraster.h"
#include "../../src/batextur.h"
#include "../../src/plcore/bacolor.h"
#include "../../src/plcore/baerr.h"
#include "../../src/plcore/balibtyp.h"
#include "../../src/plcore/bastream.h"
#include "../../src/plcore/batype.h"
#include "baintogl.h"

typedef struct {
  RwInt32 id;
  RwInt32 filterAndAddress;
  RwChar name[32];
  RwChar mask[32];
} _rwD3D8NativeTexture;

struct _rwD3D8NativeRaster {
  RwInt32 format;
  RwBool alpha;
  RwUInt16 width;
  RwUInt16 height;
  RwUInt8 depth;
  RwUInt8 numMipLevels;
  RwUInt8 type;
  RwUInt8 dxtFormat;
};

RwInt32 _rwD3D8FindCorrectRasterFormat(RwRasterType type, RwInt32 flags) {
  RwUInt32 format = flags & rwRASTERFORMATMASK;

  switch (type) {
  case rwRASTERTYPENORMAL:
  case rwRASTERTYPETEXTURE:
    if ((format & rwRASTERFORMATPIXELFORMATMASK) == rwRASTERFORMATDEFAULT) {
      format &= ~rwRASTERFORMATPAL8;
      format |= rwRASTERFORMAT8888;
    } else {
      if (format & rwRASTERFORMATPAL4) {
        format &= ~(rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8);
        format |= rwRASTERFORMATPAL8;
      }

      if (format & rwRASTERFORMATPAL8) {
        if ((format & rwRASTERFORMATPIXELFORMATMASK) == rwRASTERFORMAT888) {
          format &= ~rwRASTERFORMATPAL8;
          format |= rwRASTERFORMAT888;
        } else {
          format |= rwRASTERFORMAT8888;
          format &= ~rwRASTERFORMATPAL8;
        }
      } else {
        switch (format & rwRASTERFORMATPIXELFORMATMASK) {
        case rwRASTERFORMAT888:
          format |= rwRASTERFORMAT888;
          break;

        case rwRASTERFORMATLUM8:
          // two case bodies that only become the same after InstCombine (the
          // original's shared orr is at line 0, BranchFolding's merge of two
          // copies); with the same body SimplifyCFG would merge the cases into
          // one masked compare
          format &= ~rwRASTERFORMATLUM8;
          format |= rwRASTERFORMAT888;
          break;

        default:
          break;
        }
      }
    }
    break;

  case rwRASTERTYPEZBUFFER:
  case rwRASTERTYPECAMERA:
  case rwRASTERTYPECAMERATEXTURE:
    break;

  default:
    RWERROR((E_RW_INVRASTERFORMAT));
    break;
  }

  return format;
}

static void rwD3D8ConvR5G5B5ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  pixOut->alpha = 0xFF;
  pixOut->red = (RwUInt8)((pixIn >> 7) & 0xF8);
  pixOut->green = (RwUInt8)((pixIn >> 2) & 0xF8);
  pixOut->blue = (RwUInt8)((pixIn << 3) & 0xF8);
}

static void rwD3D8ConvR5G6B5ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  pixOut->alpha = 0xFF;
  pixOut->red = (RwUInt8)((pixIn >> 8) & 0xF8);
  pixOut->green = (RwUInt8)((pixIn >> 3) & 0xFC);
  pixOut->blue = (RwUInt8)((pixIn << 3) & 0xF8);
}

static void rwD3D8ConvA1R5G5B5ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  if (pixIn & 0x8000) {
    pixOut->alpha = 0xFF;
  } else {
    pixOut->alpha = 0x00;
  }

  pixOut->red = (RwUInt8)((pixIn >> 7) & 0xF8);
  pixOut->green = (RwUInt8)((pixIn >> 2) & 0xF8);
  pixOut->blue = (RwUInt8)((pixIn << 3) & 0xF8);
}

static void rwD3D8ConvA4R4G4B4ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  if ((pixIn & 0xF000) == 0xF000) {
    pixOut->alpha = 0xFF;
  } else {
    pixOut->alpha = (RwUInt8)((pixIn >> 8) & 0xF0);
  }

  pixOut->red = (RwUInt8)((pixIn >> 4) & 0xF0);
  pixOut->green = (RwUInt8)(pixIn & 0xF0);
  pixOut->blue = (RwUInt8)((pixIn << 4) & 0xF0);
}

static void rwD3D8ConvX8R8G8B8ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  pixOut->red = (RwUInt8)(pixIn >> 16);
  pixOut->green = (RwUInt8)(pixIn >> 8);
  pixOut->blue = (RwUInt8)(pixIn);
  pixOut->alpha = 0xFF;
}

static void rwD3D8ConvA8R8G8B8ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  pixOut->alpha = (RwUInt8)(pixIn >> 24);
  pixOut->red = (RwUInt8)(pixIn >> 16);
  pixOut->green = (RwUInt8)(pixIn >> 8);
  pixOut->blue = (RwUInt8)(pixIn);
}

static void rwD3D8ConvL8ToR8G8B8A8(RwRGBA *pixOut, RwUInt32 pixIn) {
  pixOut->alpha = 0xFF;
  pixOut->red = (RwUInt8)pixIn;
  pixOut->green = (RwUInt8)pixIn;
  pixOut->blue = (RwUInt8)pixIn;
}

RwBool _rwD3D8PixelToRGB(void *rgbOut, void *pixel, RwInt32 format) {
  RwRGBA *rgba = (RwRGBA *)rgbOut;

  // a palettised pixel is already its palette entry's colour
  if (format & rwRASTERFORMATPAL8) {
    *rgba = *(RwRGBA *)pixel;
    return TRUE;
  }

  switch (format & rwRASTERFORMATPIXELFORMATMASK) {
  case rwRASTERFORMATDEFAULT:
    // the default format is 8888 (the DWARF has this call inlined, its code
    // merged with the 8888 case's)
    return _rwD3D8PixelToRGB(rgbOut, pixel, rwRASTERFORMAT8888);

  case rwRASTERFORMAT555:
    rwD3D8ConvR5G5B5ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  case rwRASTERFORMAT1555:
    rwD3D8ConvA1R5G5B5ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  case rwRASTERFORMAT565:
    rwD3D8ConvR5G6B5ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  case rwRASTERFORMAT4444:
    rwD3D8ConvA4R4G4B4ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  case rwRASTERFORMATLUM8:
    rwD3D8ConvL8ToR8G8B8A8(rgba, *(RwUInt8 *)pixel);
    break;

  case rwRASTERFORMAT8888:
    rwD3D8ConvA8R8G8B8ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  case rwRASTERFORMAT888:
    rwD3D8ConvX8R8G8B8ToR8G8B8A8(rgba, *(RwUInt32 *)pixel);
    break;

  default:
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }

  return TRUE;
}

RwBool _rwOpenGLNativeTextureReadD3D8(void *inStream, void *inTexture) {
  const RwChar *__dbFunctionName = "_rwOpenGLNativeTextureReadD3D8";

  RwStream *stream = (RwStream *)inStream;
  _rwD3D8NativeTexture nativeTexture;
  _rwD3D8NativeRaster nativeRaster;
  RwRaster *raster;

  nativeTexture.id = rwID_PCD3D8;

  if (RwStreamRead(stream, &nativeTexture.filterAndAddress,
                   sizeof(_rwD3D8NativeTexture) - sizeof(RwInt32)) !=
      sizeof(_rwD3D8NativeTexture) - sizeof(RwInt32)) {
    return FALSE;
  }

  if (RwStreamRead(stream, &nativeRaster, sizeof(_rwD3D8NativeRaster)) !=
      sizeof(_rwD3D8NativeRaster)) {
    return FALSE;
  }

  if (nativeRaster.dxtFormat) {
    return FALSE;
  }

  {
    RwInt32 rasFormat;

    rasFormat = _rwD3D8FindCorrectRasterFormat((RwRasterType)nativeRaster.type,
                                               nativeRaster.format);

    nativeRaster.format |= rwRASTERFORMATMIPMAP | rwRASTERFORMATAUTOMIPMAP;

    raster = RwRasterCreate(
        nativeRaster.width, nativeRaster.height, nativeRaster.depth,
        nativeRaster.type | rasFormat | rwRASTERFORMATMIPMAP |
            rwRASTERFORMATAUTOMIPMAP);
  }

  if (raster == NULL) {
    return FALSE;
  }

  RwInt32 rasFormat = RwRasterGetFormat(raster);
  if ((rasFormat == nativeRaster.format) &&
      (nativeRaster.width == raster->width) &&
      (nativeRaster.height == raster->height)) {
    RwUInt32 autoMipmap;
    _rwGlRasterExt *ext;

    autoMipmap = raster->cFormat & (rwRASTERFORMATAUTOMIPMAP >> 8);
    raster->cFormat &= ~autoMipmap;

    ext = RASTEREXTFROMRASTER(raster);

    for (RwInt32 i = 0; i < nativeRaster.numMipLevels; i++) {
      RwUInt8 *pixels;
      RwUInt32 size;

      pixels = RwRasterLock(raster, (RwUInt8)i, rwRASTERLOCKWRITE);

      if (RwStreamRead(stream, &size, sizeof(RwUInt32)) != sizeof(RwUInt32)) {
        return FALSE;
      }

      // more data than the raster holds: read it aside, and keep it only when
      // it's 32-bit BGRX pixels for a 24-bit raster, converted to RGB
      if ((RwInt32)size >
          (raster->depth * raster->height * raster->width) / 8) {
        RwUInt8 *garbageMem;
        RwUInt8 *garbage;

        garbageMem = (RwUInt8 *)malloc(size);
        garbage = garbageMem;

        if (RwStreamRead(stream, garbageMem, size) != size) {
          free(garbageMem);
          return FALSE;
        }

        if ((size * 3) / 4 ==
            (RwUInt32)((raster->depth * raster->height * raster->width) / 8)) {
          int x;

          // pointer increments (lines 417-419: each store at column 17, its
          // load at 19), which LSR turns into the original's x-indexed
          // addressing; indexing with x * 3 and x * 4 gives pointer IVs
          for (x = 0; x < raster->width * raster->height; x++) {
            pixels[0] = garbage[2];
            pixels[1] = garbage[1];
            pixels[2] = garbage[0];
            pixels += 3;
            garbage += 4;
          }
        }

        free(garbageMem);
      } else if (RwStreamRead(stream, pixels, size) != size) {
        return FALSE;
      }

      RwRasterUnlock(raster);
    }

    raster->cFormat |= autoMipmap;
  } else {
    RwInt32 i;

    for (i = 0; i < nativeRaster.numMipLevels; i++) {
      RwUInt32 size;

      if (RwStreamRead(stream, &size, sizeof(RwUInt32)) != sizeof(RwUInt32)) {
        RwRasterDestroy(raster);
        return FALSE;
      }

      if (i < RwRasterGetNumLevels(raster)) {
        RwImage *image;
        RwUInt32 height;
        RwUInt32 width;

        width = nativeRaster.width >> i;
        if (width == 0) {
          width = 1;
        }

        height = nativeRaster.height >> i;
        if (height == 0) {
          height = 1;
        }

        // the original selects 8 by default and 32 on no palette bits (`movs
        // #8; it eq; moveq #32`); the line table (one row at 544:10) can't tell
        // `== 0` from `!(...)`, both match
        image = RwImageCreate(
            width, height,
            nativeRaster.dxtFormat
                ? 32
                : ((nativeRaster.format &
                    (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8)) == 0
                       ? 32
                       : 8));
        if (image == NULL) {
          RwRasterDestroy(raster);
          return FALSE;
        }

        RwImageAllocatePixels(image);

        if (!(nativeRaster.format &
              (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8))) {
          RwUInt8 *pixels;
          RwUInt32 y;
          RwUInt32 x;

          pixels = (RwUInt8 *)RwMalloc(size, rwID_NAOBJECT);

          if ((pixels == NULL) ||
              (RwStreamRead(stream, pixels, size) != size)) {
            RwFree(pixels);
            RwImageDestroy(image);
            RwRasterDestroy(raster);
            return FALSE;
          }

          if (!nativeRaster.dxtFormat) {
            const RwUInt32 stride = size / height;

            switch (nativeRaster.format & rwRASTERFORMATPIXELFORMATMASK) {
            case rwRASTERFORMAT888:
              for (y = 0; y < height; y++) {
                const RwUInt32 *srcPixel =
                    (const RwUInt32 *)(pixels + y * stride);
                RwRGBA *dstPixel =
                    (RwRGBA *)(image->cpPixels + y * image->stride);

                for (x = 0; x < width; x++) {
                  const RwUInt32 pixIn = *srcPixel++;

                  // alpha first: line 612, before red (613)
                  dstPixel->alpha = 0xFF;
                  dstPixel->red = (RwUInt8)(pixIn >> 16);
                  dstPixel->green = (RwUInt8)(pixIn >> 8);
                  dstPixel->blue = (RwUInt8)(pixIn);
                  dstPixel++;
                }
              }
              break;

            case rwRASTERFORMAT8888:
              for (y = 0; y < height; y++) {
                const RwUInt32 *srcPixel =
                    (const RwUInt32 *)(pixels + y * stride);
                RwRGBA *dstPixel =
                    (RwRGBA *)(image->cpPixels + y * image->stride);

                for (x = 0; x < width; x++) {
                  const RwUInt32 pixIn = *srcPixel++;

                  dstPixel->red = (RwUInt8)(pixIn >> 16);
                  dstPixel->green = (RwUInt8)(pixIn >> 8);
                  dstPixel->blue = (RwUInt8)(pixIn);
                  dstPixel->alpha = (RwUInt8)(pixIn >> 24);
                  dstPixel++;
                }
              }
              break;

            default: {
              const RwUInt32 pixelSize = nativeRaster.depth / 8;

              for (y = 0; y < height; y++) {
                RwUInt8 *srcPixel = pixels + y * stride;
                RwRGBA *dstPixel =
                    (RwRGBA *)(image->cpPixels + y * image->stride);

                for (x = 0; x < width; x++) {
                  _rwD3D8PixelToRGB(dstPixel, srcPixel, nativeRaster.format);

                  dstPixel++;

                  srcPixel += pixelSize;
                }
              }
            } break;
            }
          }

          RwFree(pixels);
        }

        RwRasterLock(raster, (RwUInt8)i, rwRASTERLOCKWRITE);
        RwRasterSetFromImage(raster, image);
        RwRasterUnlock(raster);

        RwImageDestroy(image);
      } else {
        RwStreamSkip(stream, size);
      }
    }
  }

  RwTexture *texture = RwTextureCreate(raster);
  if (texture == NULL) {
    RwRasterDestroy(raster);
    return FALSE;
  }

  RwTextureSetFilterMode(texture,
                         (RwTextureFilterMode)(nativeTexture.filterAndAddress &
                                               rwTEXTUREFILTERMODEMASK));
  RwTextureSetAddressingU(
      texture, (RwTextureAddressMode)((nativeTexture.filterAndAddress &
                                       rwTEXTUREADDRESSINGUMASK) >>
                                      8));
  RwTextureSetAddressingV(
      texture, (RwTextureAddressMode)((nativeTexture.filterAndAddress &
                                       rwTEXTUREADDRESSINGVMASK) >>
                                      12));

  RwTextureSetName(texture, nativeTexture.name);
  RwTextureSetMaskName(texture, nativeTexture.mask);

  *((RwTexture **)inTexture) = texture;

  return TRUE;
}
