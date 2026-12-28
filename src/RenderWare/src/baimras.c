#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/baimras.c#1 $";

RwImage *RwImageSetFromRaster(RwImage *image, RwRaster *raster) {
  if (RWSRCGLOBAL(stdFunc[rwSTANDARDIMAGEGETRASTER])(image, raster, 0)) {
    /* not in Android's source, but in this binary */
    if (raster->privateFlags & rwRASTERGAMMACORRECTED) {
      image->flags |= rwIMAGEGAMMACORRECTED;
    }

    return image;
  }

  return NULL;
}

RwRaster *RwRasterSetFromImage(RwRaster *raster, RwImage *image) {
  if (RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERSETIMAGE])(raster, image, 0)) {
    /* not in Android's source, but in this binary */
    if (image->flags & rwIMAGEGAMMACORRECTED) {
      raster->privateFlags |= rwRASTERGAMMACORRECTED;
    }

    return raster;
  }

  return NULL;
}

RwImage *RwImageFindRasterFormat(RwImage *ipImage, RwInt32 nRasterType,
                                 RwInt32 *npWidth, RwInt32 *npHeight,
                                 RwInt32 *npDepth, RwInt32 *npFormat) {
  RwRaster rRaster;

  if (!RWSRCGLOBAL(stdFunc[rwSTANDARDIMAGEFINDRASTERFORMAT])(&rRaster, ipImage,
                                                             nRasterType)) {
    return NULL;
  }

  *npFormat = RwRasterGetFormat(&rRaster) | rRaster.cType;
  *npWidth = RwRasterGetWidth(&rRaster);
  *npHeight = RwRasterGetHeight(&rRaster);
  *npDepth = rRaster.depth;

  return ipImage;
}

RwRGBA *RwRGBAGetRasterPixel(RwRGBA *rgbOut, RwRaster *raster, RwInt32 x,
                             RwInt32 y) {
  RwRaster *subRaster;

  subRaster = RwRasterCreate(0, 0, 0, rwRASTERTYPENORMAL);
  if (subRaster) {
    RwRect rRect;

    rRect.x = x;
    rRect.y = y;
    rRect.w = 1;
    rRect.h = 1;

    if (RwRasterSubRaster(subRaster, raster, &rRect)) {
      RwImage *ipImage;

      ipImage = RwImageCreate(1, 1, 32); /* one 32-bit pixel */
      if (ipImage) {
        ipImage->cpPixels = (RwUInt8 *)rgbOut;
        RwImageSetFromRaster(ipImage, subRaster);
        RwImageDestroy(ipImage);
        RwRasterDestroy(subRaster);

        return rgbOut;
      }
    }

    RwRasterDestroy(subRaster);
    return NULL;
  }

  return NULL;
}

RwRaster *RwRasterRead(const RwChar *filename) {
  RwImage *ipImage;
  RwInt32 width, height, depth, format;
  RwRaster *raster;

  ipImage = RwImageRead(filename);
  if (!ipImage) {
    return NULL;
  }

  RwImageFindRasterFormat(ipImage, rwRASTERTYPENORMAL, &width, &height, &depth,
                          &format);

  if ((width != ipImage->width) || (height != ipImage->height)) {
    RwImage *imageResampled;

    imageResampled = RwImageCreateResample(ipImage, width, height);
    RwImageDestroy(ipImage);
    ipImage = imageResampled;
  }

  raster = RwRasterCreate(width, height, depth, format);
  if (!raster) {
    RwImageDestroy(ipImage);
    return NULL;
  }

  RwRasterSetFromImage(raster, ipImage);
  RwImageDestroy(ipImage);

  return raster;
}

RwRaster *RwRasterReadMaskedRaster(const RwChar *filename,
                                   const RwChar *maskname) {
  RwRaster *raster;
  RwImage *ipImage;
  RwInt32 width, height, depth;

  ipImage = RwImageReadMaskedImage(filename, maskname);
  if (!ipImage) {
    return NULL;
  }

  width = ipImage->width;
  height = ipImage->height;
  depth = 0;

  raster = RwRasterCreate(width, height, depth, rwRASTERTYPENORMAL);
  if (!raster) {
    RwImageDestroy(ipImage);
    return NULL;
  }

  RwRasterSetFromImage(raster, ipImage);
  RwImageDestroy(ipImage);

  return raster;
}
