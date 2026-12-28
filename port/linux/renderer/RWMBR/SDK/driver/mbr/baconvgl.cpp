// The OpenGL driver's raster/image conversions and pixel colour packing.
#include <stdlib.h>
#include <string.h>

#include "../../src/baimage.h"
#include "../../src/baraster.h"
#include "../../src/plcore/baerr.h"
#include "../../src/plcore/batypes.h"
#include "../common/palquant.h"
#include "baintogl.h"

// defined in baintogl.cpp
RwBool _rwOpenGLGetRasterFormat(void *inOut, void *ras, RwInt32 flags);
// defined in bautilgl.cpp
RwInt32 _rwOpenGLGetMaxSupportedTextureSize();

// PC: the conversions are D3D9's (src/RenderWare/driver/d3d9/d3d9convrt.c), on
// the raster's pixels in D3D9's layout as the lock gives them
// (_rwOpenGLRasterLock): 8888 and 888 32-bit words (B, G, R, A/X in memory),
// 565, 555, 1555 and 4444 D3D9's 16-bit words, LUM8 a byte, and a palette's
// indices into 256 RwRGBA entries. Android's were for its own layout (R, G, B,
// A bytes, a packed 24-bit 888, 3-byte palettes), which isn't what PC's game
// and RenderWare 3.6 read and write (#4579)
#define D3D9LUMINANCE(rgba)                                                    \
  (((rgba)->red * 30 + (rgba)->green * 59 + (rgba)->blue * 11) / 100)

// defined in baintogl.cpp: a level's pixels in D3D9's layout to R, G, B, A
// bytes (malloc's)
RwUInt8 *OpenGLRasterPixelsToRGBA(RwRaster *raster, const RwUInt8 *pixels,
                                  RwInt32 width, RwInt32 height,
                                  RwInt32 stride);

RwBool _rwOpenGLRGBToPixel(void *pPixel, void *pCol, RwInt32 nFormat);
RwBool _rwOpenGLPixelToRGB(void *pRGB, void *pPixel, RwInt32 nFormat);

// _rwD3D9ImageGetFromRaster: a 32-bit image from any raster, an 8-bit one from
// a palettised raster
RwBool _rwOpenGLImageSetRaster(void *inImage, void *inRaster, RwInt32 num) {
  RwRaster *raster = (RwRaster *)inRaster;
  RwImage *image = (RwImage *)inImage;
  RwBool unlockPixels = FALSE;
  RwInt32 format = RwRasterGetFormat(raster);
  RwInt32 width, height, y;

  if (image->cpPixels == nullptr) {
    return FALSE;
  }

  if (RASTEREXTFROMRASTER(raster)->dxtFormat) {
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }

  if (!(raster->privateFlags & rwRASTERPIXELLOCKEDREAD)) {
    if (!RwRasterLock(raster, 0, rwRASTERLOCKREAD)) {
      return FALSE;
    }
    unlockPixels = TRUE;
  }

  width = raster->width < image->width ? raster->width : image->width;
  height = raster->height < image->height ? raster->height : image->height;

  if (image->depth == 32) {
    RwUInt8 *rgba = OpenGLRasterPixelsToRGBA(raster, raster->cpPixels, width,
                                             height, raster->stride);

    if (rgba != nullptr) {
      for (y = 0; y < height; y++) {
        memcpy(image->cpPixels + image->stride * y,
               rgba + (size_t)y * width * 4, (size_t)width * 4);
      }
      free(rgba);
    }
  } else if (image->depth == 8 &&
             (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8))) {
    for (y = 0; y < height; y++) {
      memcpy(image->cpPixels + image->stride * y,
             raster->cpPixels + raster->stride * y, width);
    }
    memcpy(image->palette, raster->palette, 256 * sizeof(RwRGBA));
    if ((format & rwRASTERFORMATPIXELFORMATMASK) == rwRASTERFORMAT888) {
      for (y = 0; y < 256; y++) {
        image->palette[y].alpha = 0xff;
      }
    }
  } else {
    RWERROR((E_RW_INVIMAGEDEPTH));
  }

  if (unlockPixels) {
    RwRasterUnlock(raster);
  }

  return TRUE;
}

// D3D9Raster16LinearSetFromImage's and D3D9Raster24_32LinearSetFromImage's
// pixel, from an RwRGBA: _rwOpenGLRGBToPixel
static RwUInt32 OpenGLPixelFromRGBA(const RwRGBA *color, RwInt32 format) {
  RwUInt32 pixel = 0;

  _rwOpenGLRGBToPixel(&pixel, (void *)color,
                      format & rwRASTERFORMATPIXELFORMATMASK);

  return pixel;
}

static RwBool OpenGLRasterNormalSetImage(RwRaster *raster, RwImage *image) {
  const RwInt32 format = RwRasterGetFormat(raster);
  RwInt32 x, y;

  for (y = 0; y < raster->height; y++) {
    RwUInt8 *dst = raster->cpPixels + raster->stride * y;
    RwUInt8 *src = image->cpPixels + image->stride * y;

    for (x = 0; x < raster->width; x++) {
      const RwRGBA *color = (image->depth == 4 || image->depth == 8)
                                ? &image->palette[src[x]]
                                : &((const RwRGBA *)src)[x];
      const RwUInt32 pixel = OpenGLPixelFromRGBA(color, format);

      switch (raster->depth) {
      case 8:
        dst[x] = (RwUInt8)pixel;
        break;
      case 16:
        ((RwUInt16 *)dst)[x] = (RwUInt16)pixel;
        break;
      default:
        ((RwUInt32 *)dst)[x] = pixel;
        break;
      }
    }
  }

  return TRUE;
}

// D3D9RasterPalletizedSetFromImage: a palettised image's indices and palette as
// they are, a true colour one quantised
static RwBool OpenGLRasterPalettisedSetFromImage(RwRaster *raster,
                                                 RwImage *image) {
  RwInt32 y;

  if (image->depth != 4 && image->depth != 8) {
    rwPalQuant palQuant;

    if (!_rwPalQuantInit(&palQuant)) {
      return FALSE;
    }
    _rwPalQuantAddImage(&palQuant, image, 1.0f);
    _rwPalQuantResolvePalette((RwRGBA *)raster->palette, 256, &palQuant);
    _rwPalQuantMatchImage(raster->cpPixels, raster->stride, 8, FALSE, &palQuant,
                          image);
    _rwPalQuantTerm(&palQuant);
  } else {
    for (y = 0; y < raster->height; y++) {
      memcpy(raster->cpPixels + raster->stride * y,
             image->cpPixels + image->stride * y, raster->width);
    }
    if (RASTEREXTFROMRASTER(raster)->lockedMipLevel == 0) {
      memcpy(raster->palette, image->palette,
             (1 << image->depth) * sizeof(RwRGBA));
    }
  }

  return TRUE;
}

// _rwD3D9RasterSetFromImage: the raster's alpha flag from its format (what
// makes it blend: barstate.cpp), the image resampled to the raster's size, and
// the pixels in the raster's format
RwBool _rwOpenGLRasterSetImage(void *rasterIn, void *imageIn, RwInt32 flags) {
  RwRaster *raster = (RwRaster *)rasterIn;
  RwImage *image = (RwImage *)imageIn;
  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);
  RwBool status;
  RwInt32 format;
  RwBool alreadyPixelLocked = FALSE;

  if (rasExt->dxtFormat) {
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }

  format = RwRasterGetFormat(raster);

  switch (format & rwRASTERFORMATPIXELFORMATMASK) {
  case rwRASTERFORMAT8888:
  case rwRASTERFORMAT1555:
  case rwRASTERFORMAT4444:
    rasExt->alpha = TRUE;
    break;
  default:
    rasExt->alpha = FALSE;
    break;
  }
  if (rasExt->alpha && raster != raster->parent) {
    RASTEREXTFROMRASTER(raster->parent)->alpha = TRUE;
  }

  if (raster->width != image->width || raster->height != image->height) {
    image = RwImageCreateResample(image, raster->width, raster->height);
    if (image == nullptr) {
      return FALSE;
    }
  }

  if (raster->privateFlags & rwRASTERPIXELLOCKEDWRITE) {
    alreadyPixelLocked = TRUE;
  }

  if (!alreadyPixelLocked) {
    if (!RwRasterLock(raster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH)) {
      if (image != (RwImage *)imageIn)
        RwImageDestroy(image);
      return FALSE;
    }
  }

  if (format & (rwRASTERFORMATPAL4 | rwRASTERFORMATPAL8))
    status = OpenGLRasterPalettisedSetFromImage(raster, image);
  else
    status = OpenGLRasterNormalSetImage(raster, image);

  if (!alreadyPixelLocked)
    RwRasterUnlock(raster);

  if (image != (RwImage *)imageIn)
    RwImageDestroy(image);

  return status;
}

// _rwD3D9RGBToPixel
RwBool _rwOpenGLRGBToPixel(void *pPixel, void *pCol, RwInt32 nFormat) {
  RwRGBA *col = (RwRGBA *)pCol;
  RwInt32 pixel;

  switch (nFormat & rwRASTERFORMATPIXELFORMATMASK) {
  case rwRASTERFORMATDEFAULT:
  case rwRASTERFORMAT8888:
    pixel =
        ((col->alpha << 24) | (col->red << 16) | (col->green << 8) | col->blue);
    break;
  case rwRASTERFORMAT888:
    pixel = ((0xff << 24) | (col->red << 16) | (col->green << 8) | col->blue);
    break;
  case rwRASTERFORMAT555:
    pixel = (((col->red & 0xf8) << 7) | ((col->green & 0xf8) << 2) |
             (col->blue >> 3));
    break;
  case rwRASTERFORMAT1555:
    pixel = (((col->alpha & 0x80) << 8) | ((col->red & 0xf8) << 7) |
             ((col->green & 0xf8) << 2) | (col->blue >> 3));
    break;
  case rwRASTERFORMAT565:
    pixel = (((col->red & 0xf8) << 8) | ((col->green & 0xfc) << 3) |
             (col->blue >> 3));
    break;
  case rwRASTERFORMAT4444:
    pixel = (((col->alpha & 0xf0) << 8) | ((col->red & 0xf0) << 4) |
             (col->green & 0xf0) | (col->blue >> 4));
    break;
  case rwRASTERFORMATLUM8:
    pixel = (RwUInt32)D3D9LUMINANCE(col) * col->alpha / 255;
    break;
  default:
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }

  *(RwInt32 *)pPixel = pixel;

  return TRUE;
}

// _rwD3D9PixelToRGB
RwBool _rwOpenGLPixelToRGB(void *pRGB, void *pPixel, RwInt32 nFormat) {
  RwRGBA *rgb = (RwRGBA *)pRGB;
  RwUInt32 pixel = *(RwUInt32 *)pPixel;

  if (nFormat & rwRASTERFORMATPAL8) {
    *(RwUInt32 *)pRGB = pixel;
    return TRUE;
  }

  switch (nFormat & rwRASTERFORMATPIXELFORMATMASK) {
  case rwRASTERFORMAT1555:
    rgb->alpha = (pixel & 0x8000) ? 0xff : 0;
    rgb->red = (RwUInt8)((pixel >> 7) & 0xf8);
    rgb->green = (RwUInt8)((pixel >> 2) & 0xf8);
    rgb->blue = (RwUInt8)(pixel << 3);
    break;
  case rwRASTERFORMAT555:
    rgb->red = (RwUInt8)((pixel >> 7) & 0xf8);
    rgb->green = (RwUInt8)((pixel >> 2) & 0xf8);
    rgb->blue = (RwUInt8)(pixel << 3);
    rgb->alpha = 0xff;
    break;
  case rwRASTERFORMAT565:
    rgb->alpha = 0xff;
    rgb->red = (RwUInt8)((pixel >> 8) & 0xf8);
    rgb->green = (RwUInt8)((pixel >> 3) & 0xfc);
    rgb->blue = (RwUInt8)(pixel << 3);
    break;
  case rwRASTERFORMAT4444:
    rgb->alpha =
        ((pixel & 0xf000) == 0xf000) ? 0xff : (RwUInt8)((pixel >> 8) & 0xf0);
    rgb->red = (RwUInt8)((pixel >> 4) & 0xf0);
    rgb->green = (RwUInt8)(pixel & 0xf0);
    rgb->blue = (RwUInt8)(pixel << 4);
    break;
  case rwRASTERFORMATLUM8:
    rgb->alpha = 0xff;
    rgb->red = rgb->green = rgb->blue = (RwUInt8)pixel;
    break;
  case rwRASTERFORMATDEFAULT:
  case rwRASTERFORMAT8888:
    rgb->red = (RwUInt8)(pixel >> 16);
    rgb->green = (RwUInt8)(pixel >> 8);
    rgb->blue = (RwUInt8)pixel;
    rgb->alpha = (RwUInt8)(pixel >> 24);
    break;
  case rwRASTERFORMAT888:
    rgb->red = (RwUInt8)(pixel >> 16);
    rgb->green = (RwUInt8)(pixel >> 8);
    rgb->blue = (RwUInt8)pixel;
    rgb->alpha = 0xff;
    break;
  default:
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }

  return TRUE;
}

static RwInt32 OpenGLFindMSB(RwInt32 nInt) {
  RwInt32 nPos = -1;

  while (nInt) {
    nPos++;
    nInt >>= 1;
  }

  return nPos;
}

static void OpenGLImageFindFormat(RwImage *image, RwInt32 *format) {
  RwInt32 width = image->width;
  RwInt32 height = image->height;
  RwInt32 depth = image->depth;
  RwInt32 stride = image->stride;
  RwUInt8 *pixels = image->cpPixels;
  RwInt32 x, y;

  if (depth == 4 || depth == 8) {
    RwRGBA *palette = image->palette;

    for (y = 0; y < height; y++) {
      RwUInt8 *currPixel = pixels;

      // walked with a pointer (the DWARF's currPixel), so x stays 32-bit on
      // arm64
      for (x = 0; x < width; x++) {
        if (palette[*currPixel].alpha != 0xff) {
          *format = rwRASTERFORMAT8888;
          return;
        }
        currPixel++;
      }
      pixels += stride;
    }
  } else {
    for (y = 0; y < height; y++) {
      RwRGBA *currPixel = (RwRGBA *)pixels;

      for (x = 0; x < width; x++) {
        if (currPixel->alpha != 0xff) {
          *format = rwRASTERFORMAT8888;
          return;
        }
        currPixel++;
      }
      pixels += stride;
    }
  }

  *format = rwRASTERFORMAT888;
}

RwBool _rwOpenGLImageFindRasterFormat(void *pRaster, void *pImage,
                                      RwInt32 flags) {
  RwRaster *rpRas = (RwRaster *)pRaster;
  RwImage *ipImage = (RwImage *)pImage;

  rpRas->width = ipImage->width;
  rpRas->height = ipImage->height;
  rpRas->depth = 0;

  if (!_rwOpenGLGetRasterFormat(nullptr, rpRas, flags))
    return FALSE;

  switch (rpRas->cType) {
  case rwRASTERTYPETEXTURE: {
    RwInt32 format;
    RwInt32 maxTexSize = _rwOpenGLGetMaxSupportedTextureSize();

    if (rpRas->width > maxTexSize)
      rpRas->width = maxTexSize;
    if (rpRas->height > maxTexSize)
      rpRas->height = maxTexSize;

    // textures are rounded down to powers of two
    // (a 0 stays 0, where 1 << -1 was undefined)
    if (rpRas->width > 0)
      rpRas->width = 1 << OpenGLFindMSB(rpRas->width);
    if (rpRas->height > 0)
      rpRas->height = 1 << OpenGLFindMSB(rpRas->height);

    // 8888 if any pixel isn't opaque, else 888; cFormat keeps the format's high
    // byte (RwRasterGetFormat)
    OpenGLImageFindFormat(ipImage, &format);
    rpRas->cFormat =
        (RwUInt8)((format | (flags & (rwRASTERFORMATMIPMAP |
                                      rwRASTERFORMATAUTOMIPMAP))) >>
                  8);

    return TRUE;
  }
  case rwRASTERTYPENORMAL: {
    RwInt32 maxTexSize = _rwOpenGLGetMaxSupportedTextureSize();

    if (rpRas->width > maxTexSize)
      rpRas->width = maxTexSize;
    if (rpRas->height > maxTexSize)
      rpRas->height = maxTexSize;

    return TRUE;
  }
  case rwRASTERTYPEZBUFFER:
  case rwRASTERTYPECAMERA:
    return TRUE;
  default:
    RWERROR((E_RW_INVRASTERFORMAT));
    return FALSE;
  }
}
