#include "baraster.h"

#include "plcore/baerr.h"

#include <string.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/baraster.c#1 $";

#define RWRASTERGLOBAL(var)                                                    \
  (RWPLUGINOFFSET(rwRasterGlobals, RwEngineInstance,                           \
                  rasterModule.globalsOffset)                                  \
       ->var)

/* RwRasterLock hands the driver the mip level in the lock mode's second byte */
#define rwRASTERLOCKMIPLEVELSHIFT 8 /* real name unknown */

/* Android's (sizeof(RwRaster) is the original's 0x34): the first of the file's
 * .data (8e2518) */
RwPluginRegistry rasterTKList = {
    sizeof(RwRaster), sizeof(RwRaster), 0, 0, NULL, NULL};

static RwInt32 _rwRasterFreeListBlockSize =
    128; /* a free list's default block size */
static RwInt32 _rwRasterFreeListPreallocBlocks = 1;
static RwFreeList _rwRasterFreeList;

static RwModuleInfo rasterModule;

RwInt32 RwRasterGetPluginOffset(RwUInt32 pluginID) {
  RwInt32 result;

  result = _rwPluginRegistryGetPluginOffset(&rasterTKList, pluginID);

  return result;
}

RwRaster *RwRasterGetCurrentContext(void) {
  RwInt32 top = RWRASTERGLOBAL(rasterSP);
  RwRaster *raster = RWRASTERGLOBAL(rasterStack[top]);

  return raster;
}

RwRaster *RwRasterRenderScaled(RwRaster *raster, RwRect *rect) {
  RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERRENDERSCALED])(raster, rect, 0);

  return raster;
}

RwRaster *RwRasterGetOffset(RwRaster *raster, RwInt16 *xOffset,
                            RwInt16 *yOffset) {
  *xOffset = raster->nOffsetX;
  *yOffset = raster->nOffsetY;

  return raster;
}

RwRaster *RwRasterUnlock(RwRaster *raster) {
  RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERUNLOCK])(NULL, raster, 0);

  return raster;
}

RwBool RwRasterClear(RwInt32 pixelValue) {
  RwBool result;

  result = RWRASTERGLOBAL(rasterSP) > 0;

  if (result) {
    RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERCLEAR])(NULL, NULL, pixelValue);
  } else {
    RWERRORCORE((E_RW_RASTERSTACKEMPTY));
  }

  return result;
}

RwBool RwRasterValidatePlugins(const RwRaster *raster) {
  RwBool ret = TRUE;

  return ret;
}

RwRaster *RwRasterRenderFast(RwRaster *raster, RwInt32 x, RwInt32 y) {
  RwRect rRect;

  rRect.x = x;
  rRect.y = y;

  RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERRENDERFAST])(raster, &rRect, 0);

  return raster;
}

RwBool RwRasterClearRect(RwRect *rect, RwInt32 pixelValue) {
  RwStandardFunc RasterClearRectFunc =
      RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERCLEARRECT]);

  RasterClearRectFunc(NULL, rect, pixelValue);

  return TRUE;
}

RwRaster *RwRasterRender(RwRaster *raster, RwInt32 x, RwInt32 y) {
  RwRect rRect;

  rRect.x = x;
  rRect.y = y;

  RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERRENDER])(raster, &rRect, 0);

  return raster;
}

RwRaster *RwRasterUnlockPalette(RwRaster *raster) {
  RwStandardFunc RasterUnlockPaletteFunc =
      RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERUNLOCKPALETTE]);

  RasterUnlockPaletteFunc(NULL, raster, 0);

  /* PC also clears the palette's lock flags, which Android doesn't */
  raster->privateFlags &= ~rwRASTERPALETTELOCKED;

  return raster;
}

RwBool RwRasterDestroy(RwRaster *raster) {
  _rwPluginRegistryDeInitObject(&rasterTKList, raster);

  RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERDESTROY])(NULL, raster, 0);

  RwFreeListFree(RWRASTERGLOBAL(rasterFreeList), raster);

  return TRUE;
}

RwRaster *RwRasterPushContext(RwRaster *raster) {
  if (RWSRCGLOBAL(stdFunc[rwSTANDARDSETRASTERCONTEXT])(NULL, raster, 0)) {
    RwInt32 top;

    top = ++RWRASTERGLOBAL(rasterSP);
    RWRASTERGLOBAL(rasterStack[top]) = raster;

    return raster;
  }

  return NULL;
}

RwInt32 RwRasterRegisterPlugin(RwInt32 size, RwUInt32 pluginID,
                               RwPluginObjectConstructor constructCB,
                               RwPluginObjectDestructor destructCB,
                               RwPluginObjectCopy copyCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPlugin(&rasterTKList, size, pluginID, constructCB,
                                    destructCB, copyCB);

  return plug;
}

/* VC6 keeps palettePtr in lockMode's argument slot */
RwUInt8 *RwRasterLockPalette(RwRaster *raster, RwInt32 lockMode) {
  RwUInt8 *palettePtr;

  if (RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERLOCKPALETTE])(&palettePtr, raster,
                                                        lockMode)) {
    return palettePtr;
  }

  return NULL;
}

RwRaster *RwRasterPopContext(void) {
  RwInt32 top;
  RwRaster *raster;
  RwStandardFunc SetRasterContextFunc;
  RwRaster *StackTop;

  top = RWRASTERGLOBAL(rasterSP);
  RWRASTERGLOBAL(rasterSP)--;

  raster = RWRASTERGLOBAL(rasterStack[top]);
  SetRasterContextFunc = RWSRCGLOBAL(stdFunc[rwSTANDARDSETRASTERCONTEXT]);
  StackTop = RWRASTERGLOBAL(rasterStack[RWRASTERGLOBAL(rasterSP)]);

  if (SetRasterContextFunc(NULL, StackTop, 0)) {
    return raster;
  }

  return NULL;
}

RwInt32 RwRasterGetNumLevels(RwRaster *raster) {
  RwStandardFunc GetMipLevelsFunc;
  RwInt32 numMipLevels;

  if (!(RwRasterGetFormat(raster) & rwRASTERFORMATMIPMAP)) {
    return 1;
  }

  GetMipLevelsFunc = RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERGETMIPLEVELS]);
  if (GetMipLevelsFunc(&numMipLevels, raster, 0)) {
    return numMipLevels;
  }

  return -1;
}

RwRaster *RwRasterShowRaster(RwRaster *raster, void *dev, RwUInt32 flags) {
  RwStandardFunc RasterShowRasterFunc;

  RasterShowRasterFunc = RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERSHOWRASTER]);

  _rwResourcesPurge();

  if (RasterShowRasterFunc(raster, dev, flags)) {
    return raster;
  }

  return NULL;
}

RwRaster *RwRasterSubRaster(RwRaster *subRaster, RwRaster *raster,
                            RwRect *rect) {
  if (subRaster->cFlags & rwRASTERDONTALLOCATE) {
    subRaster->width = rect->w;
    subRaster->height = rect->h;
    subRaster->nOffsetX = (RwInt16)(raster->nOffsetX + rect->x);
    subRaster->nOffsetY = (RwInt16)(raster->nOffsetY + rect->y);

    if (RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERSUBRASTER])(subRaster, raster, 0)) {
      subRaster->parent = raster->parent;

      return subRaster;
    }
  }

  return NULL;
}

RwRaster *RwRasterCreate(RwInt32 width, RwInt32 height, RwInt32 depth,
                         RwInt32 flags) {
  RwRaster *raster;

  raster = (RwRaster *)RwFreeListAlloc(RWRASTERGLOBAL(rasterFreeList),
                                       rwMEMHINTDUR_EVENT | rwID_RASTERMODULE);
  if (raster) {
    const RwStandardFunc RasterCreateFunc =
        RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERCREATE]);

    raster->privateFlags = 0;
    raster->cFlags = 0;
    raster->width = width;
    raster->height = height;
    raster->nOffsetX = 0;
    raster->nOffsetY = 0;
    raster->depth = depth;
    raster->parent = raster;
    raster->cpPixels = NULL;
    raster->palette = NULL;

    if (!RasterCreateFunc(NULL, raster, flags)) {
      RwFreeListFree(RWRASTERGLOBAL(rasterFreeList), raster);
      return NULL;
    }

    _rwPluginRegistryInitObject(&rasterTKList, raster);

    return raster;
  }

  return NULL;
}

RwUInt8 *RwRasterLock(RwRaster *raster, RwUInt8 level, RwInt32 lockMode) {
  RwUInt8 *pixelPtr;

  /* The driver takes the mip level in the lock mode's second byte */
  if (RWSRCGLOBAL(stdFunc[rwSTANDARDRASTERLOCK])(
          &pixelPtr, raster,
          (RwInt32)lockMode +
              (((RwInt32)level) << rwRASTERLOCKMIPLEVELSHIFT))) {
    return pixelPtr;
  }

  return NULL;
}

void *_rwRasterClose(void *instance, RwInt32 offset, RwInt32 size) {
  if (RWRASTERGLOBAL(rasterFreeList)) {
    RwFreeListDestroy(RWRASTERGLOBAL(rasterFreeList));
    RWRASTERGLOBAL(rasterFreeList) = NULL;
  }

  rasterModule.numInstances--;

  return instance;
}

void RwRasterSetFreeListCreateParams(RwInt32 blockSize,
                                     RwInt32 numBlocksToPrealloc) {
  _rwRasterFreeListBlockSize = blockSize;
  _rwRasterFreeListPreallocBlocks = numBlocksToPrealloc;
}

void *_rwRasterOpen(void *instance, RwInt32 offset, RwInt32 size) {
  rasterModule.globalsOffset = offset;

  memset(&RWRASTERGLOBAL(dummyRaster), 0, sizeof(RwRaster));
  RWRASTERGLOBAL(dummyRaster).width = 0;
  RWRASTERGLOBAL(dummyRaster).height = 0;
  RWRASTERGLOBAL(dummyRaster).depth = 0;
  RWRASTERGLOBAL(dummyRaster).cFlags = rwRASTERDONTALLOCATE;
  RWRASTERGLOBAL(dummyRaster).cpPixels = NULL;
  RWRASTERGLOBAL(dummyRaster).palette = NULL;
  RWRASTERGLOBAL(dummyRaster).cType = rwRASTERTYPENORMAL;

  RWRASTERGLOBAL(rasterSP) = 0;
  RWRASTERGLOBAL(rasterStack[0]) = &RWRASTERGLOBAL(dummyRaster);

  RWRASTERGLOBAL(rasterFreeList) = RwFreeListCreateAndPreallocateSpace(
      rasterTKList.sizeOfStruct, _rwRasterFreeListBlockSize, sizeof(RwUInt32),
      _rwRasterFreeListPreallocBlocks, &_rwRasterFreeList,
      rwMEMHINTDUR_GLOBAL | rwID_RASTERMODULE);
  if (!RWRASTERGLOBAL(rasterFreeList)) {
    return NULL;
  }

  rasterModule.numInstances++;

  return instance;
}
