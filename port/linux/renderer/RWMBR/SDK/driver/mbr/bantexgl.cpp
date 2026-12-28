#include <stdlib.h>

#include "../../os/mbr/ostypes.h"
#include "../../src/baraster.h"
#include "../../src/batextur.h"
#include "../../src/plcore/babinary.h"
#include "../../src/plcore/balibtyp.h"
#include "../../src/plcore/bastream.h"
#include "../../src/plcore/batype.h"
#include "../../src/plcore/rwstring.h"
#include "bastdogl.h"

using _rwOpenGLNativeTexture = struct {
  RwInt32 id;
  RwUInt32 filterMode;
  RwUInt32 addressModeU;
  RwUInt32 addressModeV;
  RwUInt32 unused[4];
};

using _rwOpenGLNativeTextureNames = struct {
  RwChar name[32];
  RwChar mask[32];
};

// defined in texcreate.cpp
NativeTextureInfo CreateTextureData(RwPlatformID withType, RwRaster *forRaster);
RwRaster *ReadTextureDataRaster(RwUInt32 id, RwStream *stream,
                                RwBool makeCubeMap);
RwBool _rwOpenGLNativeTextureReadD3D9(void *streamIn, void *textureIn);
// defined in d3d8tex.cpp
RwBool _rwOpenGLNativeTextureReadD3D8(void *inStream, void *inTexture);
// defined in xboxtex.cpp
RwBool _rwOpenGLNativeTextureReadXBOX(void *streamIn, void *textureIn);

RwPlatformID es2TextureType = rwID_ES2_UNC;
int UncompressedRead = TRUE;
int ClearAfterSwap = TRUE;

static RwInt32 OpenGLRasterStreamGetSize(RwRaster *raster) {
  RwInt32 size;
  RwInt32 stride;
  RwInt32 mipLevel;
  RwInt32 height;

  stride = raster->stride;
  height = raster->height;

  size = sizeof(RwUInt32) * 3;
  for (mipLevel = 0; mipLevel < RwRasterGetNumLevels(raster); mipLevel++) {
    size += height * stride;
    size += sizeof(RwUInt32);

    stride >>= 1;
    height >>= 1;
  }

  return size;
}

RwBool _rwOpenGLNativeTextureGetSize(void *inSize, void *inTexture,
                                     RwInt32 unusedNumber) {
  RwUInt32 size;
  RwTexture *texture = (RwTexture *)inTexture;
  RwRaster *raster = RwTextureGetRaster(texture);

  size = rwCHUNKHEADERSIZE + sizeof(_rwOpenGLNativeTexture) +
         sizeof(_rwOpenGLNativeTextureNames);

  if (raster != nullptr) {
    *(RwUInt32 *)inSize = size + OpenGLRasterStreamGetSize(raster);
  } else {
    *(RwUInt32 *)inSize = size;
  }

  return TRUE;
}

// withId isn't stored: es2TextureType stays rwID_ES2_UNC, so ClearAfterSwap is
// cleared on the first call
void _rwSetES2TextureType(RwPlatformID withId) {
  UncompressedRead = FALSE;

  if (es2TextureType != rwID_ES2_PVR) {
    ClearAfterSwap = FALSE;
  }
}

RwPlatformID _rwGetES2TextureType() { return es2TextureType; }

RwBool _rwOpenGLNativeTextureWrite(void *inStream, void *inTexture,
                                   RwInt32 size) {
  RwTexture *texture = (RwTexture *)inTexture;
  RwInt32 bytesRemaining;
  RwStream *stream = (RwStream *)inStream;
  _rwOpenGLNativeTexture nativeTexture;
  RwTextureFilterMode textureFilterMode;
  RwTextureAddressMode textureAddressMode;
  NativeTextureInfo textureInfo;
  _rwOpenGLNativeTextureNames nTextureName;

  textureInfo = CreateTextureData(es2TextureType, RwTextureGetRaster(texture));
  nativeTexture.id = es2TextureType;

  bytesRemaining = sizeof(_rwOpenGLNativeTexture) +
                   sizeof(_rwOpenGLNativeTextureNames) +
                   sizeof(NativeTextureInfo) + textureInfo.allPixelSize;

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT, bytesRemaining)) {
    return FALSE;
  }

  textureFilterMode = RwTextureGetFilterMode(texture);
  nativeTexture.filterMode = textureFilterMode;
  textureAddressMode = RwTextureGetAddressingU(texture);
  nativeTexture.addressModeU = textureAddressMode;
  textureAddressMode = RwTextureGetAddressingV(texture);
  nativeTexture.addressModeV = textureAddressMode;

  if (!RwStreamWrite(stream, &nativeTexture, sizeof(_rwOpenGLNativeTexture))) {
    return FALSE;
  }

  rwstrcpy(nTextureName.name, texture->name);
  rwstrcpy(nTextureName.mask, texture->mask);

  if (!RwStreamWrite(stream, &nTextureName,
                     sizeof(_rwOpenGLNativeTextureNames))) {
    return FALSE;
  }

  if (!RwStreamWrite(stream, &textureInfo, sizeof(NativeTextureInfo))) {
    return FALSE;
  }

  if (!RwStreamWrite(stream, textureInfo.allPixelData,
                     textureInfo.allPixelSize)) {
    return FALSE;
  }

  free(textureInfo.allPixelData);

  return TRUE;
}

RwBool _rwOpenGLNativeTextureRead(void *inStream, void *inTexture,
                                  RwInt32 size) {
  RwStream *stream = (RwStream *)inStream;
  RwUInt32 length;
  RwUInt32 version;
  _rwOpenGLNativeTexture nativeTexture;
  _rwOpenGLNativeTextureNames nTextureName;
  RwRaster *raster;
  RwTexture *texture;
  RwBool result;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &length, &version)) {
    return FALSE;
  }

  if (!((version >= rwLIBRARYBASEVERSION) &&
        (version <= rwLIBRARYCURRENTVERSION))) {
    return FALSE;
  }

  if (RwStreamRead(stream, &nativeTexture.id, sizeof(RwInt32)) !=
      sizeof(RwInt32)) {
    return FALSE;
  }

  if (nativeTexture.id == rwID_PCD3D8) {
    result = _rwOpenGLNativeTextureReadD3D8(inStream, inTexture);
    return result;
  } else if (nativeTexture.id == rwID_XBOX) {
    result = _rwOpenGLNativeTextureReadXBOX(inStream, inTexture);
    return result;
  } else if (nativeTexture.id == rwID_PCD3D9) {
    result = _rwOpenGLNativeTextureReadD3D9(inStream, inTexture);
    return result;
  }

  if (RwStreamRead(stream, &nativeTexture.filterMode,
                   sizeof(_rwOpenGLNativeTexture) - sizeof(RwInt32)) !=
      sizeof(_rwOpenGLNativeTexture) - sizeof(RwInt32)) {
    return FALSE;
  }

  if (RwStreamRead(stream, &nTextureName,
                   sizeof(_rwOpenGLNativeTextureNames)) !=
      sizeof(_rwOpenGLNativeTextureNames)) {
    return FALSE;
  }

  raster = ReadTextureDataRaster(nativeTexture.id, stream, FALSE);
  if (raster == nullptr) {
    return FALSE;
  }

  texture = RwTextureCreate(raster);
  if (texture == nullptr) {
    RwRasterDestroy(raster);
    return FALSE;
  }

  RwTextureSetAddressingU(texture, nativeTexture.addressModeU);
  RwTextureSetAddressingV(texture, nativeTexture.addressModeV);
  RwTextureSetFilterMode(texture, rwFILTERLINEARMIPLINEAR);

  RwTextureSetName(texture, nTextureName.name);
  RwTextureSetMaskName(texture, nTextureName.mask);

  *((RwTexture **)inTexture) = texture;

  return TRUE;
}
