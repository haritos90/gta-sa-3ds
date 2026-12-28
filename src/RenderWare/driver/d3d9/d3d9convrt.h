#pragma once

#include "d3d9raster.h"

/* The D3D9 driver's conversions between pixels, images and rasters (the SDK's
 * driver/d3d9/d3d9convrt.c) */

RwInt32 _rwD3D9FindMSB(RwInt32 num);

void _rwD3D9CheckRasterSize(RwInt32 *width, RwInt32 *height,
                            RwUInt32 rasterFlags);

RwBool _rwD3D9RGBToPixel(void *pixelOut, void *colIn, RwInt32 format);

RwBool _rwD3D9PixelToRGB(void *rgbOut, void *pixelIn, RwInt32 format);

RwBool _rwD3D9ImageGetFromRaster(void *imageIn, void *rasterIn, RwInt32 flags);

RwInt32 _rwD3D9ImageFindFormat(RwImage *image);

RwBool _rwD3D9ImageFindRasterFormat(void *rasterIn, void *imageIn,
                                    RwInt32 flags);

RwBool _rwD3D9RasterSetFromImage(void *rasterIn, void *imageIn, RwInt32 flags);
