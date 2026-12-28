#pragma once

#include "../../os/mbr/ostypes.h"
#include "../../src/plcore/badevice.h"
#include "../../src/plcore/baimmedi.h"

class RQRenderTarget;
class RQTexture;

using _rwGlRasterExt = struct {
  RQTexture *tex;
  RwTextureAddressMode addressModeU;
  RwTextureAddressMode addressModeV;
  RwTextureFilterMode filterMode;
  RwInt32 lockRefCount;
  RwUInt8 dxtFormat;
  RwUInt8 cube;
  RwUInt8 alpha;
  RQRenderTarget *rt;
  // PC: D3D9's lock of one mip level (_rwD3D9RasterLock's lockedMipLevel), and
  // a texture's kept level 0 pixels (rwRASTERMAINTAINCPU) set aside while
  // another level is locked (_rwOpenGLRasterLock)
  RwUInt8 lockedMipLevel;
  RwUInt8 *keptPixels;
};

// defined in baintogl.cpp
extern "C" RwInt32 RasterExtOffset;

#define RASTEREXTFROMRASTER(_raster)                                           \
  ((_rwGlRasterExt *)(((RwUInt8 *)(_raster)) + RasterExtOffset))

// PC: both called by RenderWare's core, which is C
// (src/RenderWare/src/badevice.c, baraster.c)
extern "C" {
// defined in baintogl.cpp
RwDevice *_rwDeviceGetHandle();

// defined in bawines2.cpp
RwBool _rwDeviceRegisterPlugin();
}
