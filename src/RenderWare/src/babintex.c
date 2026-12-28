#include <rwcore.h>

#include "plcore/badevice.h"
#include "plcore/baerr.h"

#include <string.h>

/* defined in batextur.c */
#include "batextur.h"

/* #5949: the PS2's native textures, from a player's own PS2 gta3.img */
#include "../driver/sky2/skytexread.h"

/* rwStreamTexture's word: the U and V addressing modes' places, under
   rwTEXTUREADDRESSINGUMASK and rwTEXTUREADDRESSINGVMASK (rwcore.h, whose
   RwTextureSetAddressing macros shift by the same), and the
   RwTextureStreamFlags' (bits 16-23) */
#define rwTEXTUREADDRESSINGUSHIFT 8       /* real name unknown */
#define rwTEXTUREADDRESSINGVSHIFT 12      /* real name unknown */
#define rwTEXTURESTREAMFLAGSSHIFT 16      /* real name unknown */
#define rwTEXTURESTREAMFLAGSMASK 0xFF0000 /* real name unknown */

/* RwTextureStreamRead's buffers for the streamed name and mask (a texture keeps
 * rwTEXTUREBASENAMELENGTH of each) */
#define rwTEXTURESTREAMNAMELENGTH 128 /* real name unknown */

/* a dictionary's texture count is streamed in 16 bits: one with this many or
 * more isn't written */
#define rwTEXDICTIONARYSTREAMMAXTEXTURES 0x10000 /* real name unknown */

typedef struct _rwStreamTexture rwStreamTexture;

struct _rwStreamTexture {
  /* bits 0-7: the RwTextureFilterMode; 8-11 and 12-15: the U and V
   * RwTextureAddressMode; 16-23: the RwTextureStreamFlags */
  RwUInt32 filterAndAddress;
};

/* All four are static, as in Android and the SDK's babintex.obj */
static RwTexture *addNativeTextureSize(RwTexture *texture, void *data);
static RwTexture *countTexturesInDictionary(RwTexture *texture, void *data);
static RwTexture *writeNativeTexture(RwTexture *texture, void *data);
static RwTexture *destroyTexture(RwTexture *texture, void *data);

typedef struct _rwStreamTexDictionary rwStreamTexDictionary;

struct _rwStreamTexDictionary {
  RwUInt16 numTextures;
  RwUInt16 deviceId;
};

typedef union _unionStreamSize unionStreamSize;

union _unionStreamSize {
  RwStream *stream;
  RwUInt32 size;
};

typedef struct _nativeTextureWriteInfo nativeTextureWriteInfo;

struct _nativeTextureWriteInfo {
  unionStreamSize u;
  RwBool allOK;
};

RwInt32
RwTextureRegisterPluginStream(RwUInt32 pluginID,
                              RwPluginDataChunkReadCallBack readCB,
                              RwPluginDataChunkWriteCallBack writeCB,
                              RwPluginDataChunkGetSizeCallBack getSizeCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPluginStream(&textureTKList, pluginID, readCB,
                                          writeCB, getSizeCB);

  return plug;
}

RwInt32
RwTextureSetStreamAlwaysCallBack(RwUInt32 pluginID,
                                 RwPluginDataChunkAlwaysCallBack alwaysCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPlgnStrmlwysCB(&textureTKList, pluginID, alwaysCB);

  return plug;
}

RwUInt32 RwTextureStreamGetSize(const RwTexture *texture) {
  RwUInt32 size;

  size = rwCHUNKHEADERSIZE + sizeof(rwStreamTexture);
  size += rwCHUNKHEADERSIZE + _rwStringStreamGetSize(texture->name);
  size += rwCHUNKHEADERSIZE + _rwStringStreamGetSize(texture->mask);
  size += rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&textureTKList, texture);

  return size;
}

const RwTexture *RwTextureStreamWrite(const RwTexture *texture,
                                      RwStream *stream) {
  RwTextureStreamFlags flags;
  rwStreamTexture texFiltAddr;

  if (!RwStreamWriteChunkHeader(stream, rwID_TEXTURE,
                                RwTextureStreamGetSize(texture))) {
    return NULL;
  }

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT, sizeof(rwStreamTexture))) {
    return NULL;
  }

  if (texture->raster &&
      !(RwRasterGetFormat(texture->raster) & rwRASTERFORMATAUTOMIPMAP)) {
    flags = rwTEXTURESTREAMFLAGSUSERMIPMAPS;
  } else {
    flags = rwNATEXTURESTREAMFLAG;
  }

  texFiltAddr.filterAndAddress =
      texture->filterAddressing &
      (rwTEXTUREFILTERMODEMASK | rwTEXTUREADDRESSINGMASK);

  texFiltAddr.filterAndAddress |=
      (flags << rwTEXTURESTREAMFLAGSSHIFT) & rwTEXTURESTREAMFLAGSMASK;

  RwMemLittleEndian32(&texFiltAddr, sizeof(rwStreamTexture));

  if (!RwStreamWrite(stream, &texFiltAddr, sizeof(rwStreamTexture))) {
    return NULL;
  }

  if (!_rwStringStreamWrite(texture->name, stream)) {
    return NULL;
  }

  if (!_rwStringStreamWrite(texture->mask, stream)) {
    return NULL;
  }

  if (!_rwPluginRegistryWriteDataChunks(&textureTKList, stream, texture)) {
    return NULL;
  }

  return texture;
}

RwTexture *RwTextureStreamRead(RwStream *stream) {
  RwUInt32 size, version;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version)) {
    return NULL;
  }

  if ((version >= rwLIBRARYBASEVERSION) &&
      (version <= rwLIBRARYCURRENTVERSION)) {
    RwTexture *texture;
    RwChar textureName[rwTEXTURESTREAMNAMELENGTH];
    RwChar textureMask[rwTEXTURESTREAMNAMELENGTH];
    RwTextureFilterMode filtering;
    RwTextureAddressMode addressingU;
    RwTextureAddressMode addressingV;
    rwStreamTexture texFiltAddr;
    RwBool mipmapState;
    RwBool autoMipmapState;
    RwTextureStreamFlags flags;

    memset(&texFiltAddr, 0, sizeof(texFiltAddr));
    /* original bug: reads the whole chunk into texFiltAddr, past its end if the
     * chunk is bigger */
    if (RwStreamRead(stream, &texFiltAddr, size) != size) {
      return NULL;
    }

    RwMemNative32(&texFiltAddr, sizeof(texFiltAddr));

    filtering = (RwTextureFilterMode)(texFiltAddr.filterAndAddress &
                                      rwTEXTUREFILTERMODEMASK);
    addressingU = (RwTextureAddressMode)((texFiltAddr.filterAndAddress &
                                          rwTEXTUREADDRESSINGUMASK) >>
                                         rwTEXTUREADDRESSINGUSHIFT);
    addressingV = (RwTextureAddressMode)((texFiltAddr.filterAndAddress &
                                          rwTEXTUREADDRESSINGVMASK) >>
                                         rwTEXTUREADDRESSINGVSHIFT);

    /* older streams only stored one addressing mode, for both directions */
    if (addressingV == rwTEXTUREADDRESSNATEXTUREADDRESS) {
      addressingV = addressingU;
      texFiltAddr.filterAndAddress |=
          (((RwUInt32)addressingV << rwTEXTUREADDRESSINGVSHIFT) &
           rwTEXTUREADDRESSINGVMASK);
    }

    flags = (RwTextureStreamFlags)((texFiltAddr.filterAndAddress >>
                                    rwTEXTURESTREAMFLAGSSHIFT) &
                                   0xFF);

    mipmapState = RwTextureGetMipmapping();
    autoMipmapState = RwTextureGetAutoMipmapping();

    if ((filtering == rwFILTERMIPNEAREST) || (filtering == rwFILTERMIPLINEAR) ||
        (filtering == rwFILTERLINEARMIPNEAREST) ||
        (filtering == rwFILTERLINEARMIPLINEAR)) {
      RwTextureSetMipmapping(TRUE);
      if (flags & rwTEXTURESTREAMFLAGSUSERMIPMAPS) {
        RwTextureSetAutoMipmapping(FALSE);
      } else {
        RwTextureSetAutoMipmapping(TRUE);
      }
    } else {
      RwTextureSetMipmapping(FALSE);
      RwTextureSetAutoMipmapping(FALSE);
    }

    if (!_rwStringStreamFindAndRead(textureName, stream)) {
      RwTextureSetMipmapping(mipmapState);
      RwTextureSetAutoMipmapping(autoMipmapState);
      return NULL;
    }

    if (!_rwStringStreamFindAndRead(textureMask, stream)) {
      RwTextureSetMipmapping(mipmapState);
      RwTextureSetAutoMipmapping(autoMipmapState);
      return NULL;
    }

    texture = RwTextureRead(textureName, textureMask);
    if (!texture) {
      _rwPluginRegistrySkipDataChunks(&textureTKList, stream);
      RwTextureSetMipmapping(mipmapState);
      RwTextureSetAutoMipmapping(autoMipmapState);
      return NULL;
    }

    /* only a texture just created takes the stream's filtering and addressing;
     * one already loaded keeps its own */
    if (texture->refCount == 1) {
      texture->filterAddressing =
          texFiltAddr.filterAndAddress &
          (rwTEXTUREFILTERMODEMASK | rwTEXTUREADDRESSINGMASK);
    }

    RwTextureSetMipmapping(mipmapState);
    RwTextureSetAutoMipmapping(autoMipmapState);

    if (!_rwPluginRegistryReadDataChunks(&textureTKList, stream, texture)) {
      return NULL;
    }

    return texture;
  } else {
    RWERRORCORE((E_RW_BADVERSION));
    return NULL;
  }
}

RwInt32 RwTexDictionaryRegisterPluginStream(
    RwUInt32 pluginID, RwPluginDataChunkReadCallBack readCB,
    RwPluginDataChunkWriteCallBack writeCB,
    RwPluginDataChunkGetSizeCallBack getSizeCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPluginStream(&texDictTKList, pluginID, readCB,
                                          writeCB, getSizeCB);

  return plug;
}

RwInt32 RwTexDictionarySetStreamAlwaysCallBack(
    RwUInt32 pluginID, RwPluginDataChunkAlwaysCallBack alwaysCB) {
  RwInt32 plug;

  plug = _rwPluginRegistryAddPlgnStrmlwysCB(&texDictTKList, pluginID, alwaysCB);

  return plug;
}

static RwTexture *addNativeTextureSize(RwTexture *texture, void *data) {
  nativeTextureWriteInfo *info = (nativeTextureWriteInfo *)data;
  RwUInt32 length;

  if (!RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREGETSIZE])(
          (void *)&length, (void *)texture, 0)) {
    info->allOK = FALSE;
    return NULL;
  }

  info->u.size += rwCHUNKHEADERSIZE + length;

  info->u.size +=
      rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&textureTKList, texture);

  return texture;
}

RwUInt32 RwTexDictionaryStreamGetSize(const RwTexDictionary *texDict) {
  nativeTextureWriteInfo info;

  info.u.size = rwCHUNKHEADERSIZE + sizeof(rwStreamTexDictionary);

  info.allOK = TRUE;
  RwTexDictionaryForAllTextures(texDict, addNativeTextureSize, &info);

  if (!info.allOK) {
    return 0;
  }

  info.u.size +=
      rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&texDictTKList, texDict);

  return info.u.size;
}

static RwTexture *countTexturesInDictionary(RwTexture *texture, void *data) {
  RwInt32 *countPtr = (RwInt32 *)data;
  RwInt32 count = *countPtr;

  *countPtr = count + 1;

  return texture;
}

static RwTexture *writeNativeTexture(RwTexture *texture, void *data) {
  nativeTextureWriteInfo *info = (nativeTextureWriteInfo *)data;
  RwUInt32 length;

  if (!RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREGETSIZE])(
          (void *)&length, (void *)texture, 0)) {
    info->allOK = FALSE;
    return NULL;
  }

  length +=
      rwCHUNKHEADERSIZE + _rwPluginRegistryGetSize(&textureTKList, texture);

  if (!RwStreamWriteChunkHeader(info->u.stream, rwID_TEXTURENATIVE, length)) {
    info->allOK = FALSE;
    return NULL;
  }

  if (!RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREWRITE])(
          (void *)info->u.stream, (void *)texture, length)) {
    info->allOK = FALSE;
    return NULL;
  }

  if (!_rwPluginRegistryWriteDataChunks(&textureTKList, info->u.stream,
                                        texture)) {
    info->allOK = FALSE;
    return NULL;
  }

  return texture;
}

/* The device's address is loaded before anything is called (into ebx), so it's
 * taken at the top */
const RwTexDictionary *
RwTexDictionaryStreamWrite(const RwTexDictionary *texDict, RwStream *stream) {
  rwStreamTexDictionary binTexDict;
  nativeTextureWriteInfo info;
  RwUInt32 length;
  RwUInt32 count;
  RwDevice *device = &RWSRCGLOBAL(dOpenDevice);

  length = RwTexDictionaryStreamGetSize(texDict);
  if (!length) {
    return NULL;
  }

  if (!RwStreamWriteChunkHeader(stream, rwID_TEXDICTIONARY, length)) {
    return NULL;
  }

  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT, sizeof(binTexDict))) {
    return NULL;
  }

  count = 0;
  binTexDict.numTextures = 0;
  RwTexDictionaryForAllTextures(texDict, countTexturesInDictionary, &count);

  /* not in Android's source, but in this binary: the count has to fit in the
   * stream's 16 bits */
  if (count >= rwTEXDICTIONARYSTREAMMAXTEXTURES) {
    return NULL;
  }

  binTexDict.numTextures = (RwUInt16)count;
  binTexDict.deviceId = 0;
  _rwDeviceSystemRequest(device, rwDEVICESYSTEMGETID, &binTexDict.deviceId,
                         NULL, 0);
  binTexDict.deviceId &= 0xFF;

  RwMemLittleEndian32(&binTexDict, sizeof(binTexDict));
  if (!RwStreamWrite(stream, &binTexDict, sizeof(binTexDict))) {
    return NULL;
  }

  info.u.stream = stream;
  info.allOK = TRUE;
  RwTexDictionaryForAllTextures(texDict, writeNativeTexture, &info);

  if (!_rwPluginRegistryWriteDataChunks(&texDictTKList, stream, texDict)) {
    info.allOK = FALSE;
  }

  if (!info.allOK) {
    return NULL;
  }

  return texDict;
}

static RwTexture *destroyTexture(RwTexture *texture, void *data) {
  RwTextureDestroy(texture);

  return texture;
}

RwTexDictionary *RwTexDictionaryStreamRead(RwStream *stream) {
  RwUInt32 size, version;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version)) {
    return NULL;
  }

  if ((version >= rwLIBRARYBASEVERSION) &&
      (version <= rwLIBRARYCURRENTVERSION)) {
    RwTexDictionary *texDict;
    rwStreamTexDictionary binTexDict;
    RwUInt32 deviceId;
    RwDevice *device = &RWSRCGLOBAL(dOpenDevice);

    memset(&binTexDict, 0, sizeof(binTexDict));
    /* original bug: reads the whole chunk into binTexDict, past its end if the
     * chunk is bigger */
    if (RwStreamRead(stream, &binTexDict, size) != size) {
      return NULL;
    }

    RwMemNative32(&binTexDict, sizeof(binTexDict));

    /* not in Android's source, but in this binary: a dictionary for another
     * device isn't read */
    deviceId = 0;
    _rwDeviceSystemRequest(device, rwDEVICESYSTEMGETID, &deviceId, NULL, 0);
    deviceId &= 0xFF;
    /* #5949: or the PS2's (the Sky driver's), whose native textures every
       renderer reads (_rwSkyNativeTextureRead) */
    if ((RwUInt16)deviceId && binTexDict.deviceId &&
        (RwUInt16)deviceId != binTexDict.deviceId &&
        binTexDict.deviceId != rwDEVICE_SKY2) {
      return NULL;
    }

    texDict = RwTexDictionaryCreate();
    if (!texDict) {
      return NULL;
    }

    while (binTexDict.numTextures--) {
      RwTexture *newTex;

      if (!RwStreamFindChunk(stream, rwID_TEXTURENATIVE, &size, &version)) {
        RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
        RwTexDictionaryDestroy(texDict);
        return NULL;
      }

      if ((version < rwLIBRARYBASEVERSION) ||
          (version > rwLIBRARYCURRENTVERSION)) {
        RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
        RwTexDictionaryDestroy(texDict);
        RWERRORCORE((E_RW_BADVERSION));
        return NULL;
      }

      /* #5949: a PS2 texture is read here for every renderer; the others are
         the renderer's own */
      if (_rwSkyNativeTextureIsNext(stream)
              ? !_rwSkyNativeTextureRead(stream, &newTex)
              : !RWSRCGLOBAL(stdFunc[rwSTANDARDNATIVETEXTUREREAD])(
                    (void *)stream, (void *)&newTex, size)) {
        RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
        RwTexDictionaryDestroy(texDict);
        return NULL;
      }

      if (!newTex) {
        RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
        RwTexDictionaryDestroy(texDict);
        return NULL;
      }

      if (!_rwPluginRegistryReadDataChunks(&textureTKList, stream, newTex)) {
        RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
        RwTexDictionaryDestroy(texDict);
        return NULL;
      }

      RwTexDictionaryAddTexture(texDict, newTex);
    }

    if (!_rwPluginRegistryReadDataChunks(&texDictTKList, stream, texDict)) {
      RwTexDictionaryForAllTextures(texDict, destroyTexture, NULL);
      RwTexDictionaryDestroy(texDict);
      return NULL;
    }

    return texDict;
  } else {
    RWERRORCORE((E_RW_BADVERSION));
    return NULL;
  }
}

/* The SDK's babintex.obj (48 build 9044) has the game's bytes. That compiler
 * keeps texFiltAddr in stream's argument slot, with a push ecx for size where
 * cl subtracts 8, and returns the failed RwStreamFindChunk's 0 through an
 * epilogue of its own. The rest is the same code. Copying stream into a local,
 * as RwCameraStreamRead does, gets the frame (89 bytes differ then), and only
 * the epilogue is left. */
RwTextureChunkInfo *
_rwTextureChunkInfoRead(RwStream *stream, RwTextureChunkInfo *textureChunkInfo,
                        RwInt32 *bytesRead) {
  RwUInt32 size, readSize;
  rwStreamTexture texFiltAddr;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, NULL)) {
    return NULL;
  }

  readSize = sizeof(texFiltAddr);
  memset(&texFiltAddr, 0, readSize);
  if (RwStreamRead(stream, &texFiltAddr, readSize) != readSize) {
    return NULL;
  }

  *bytesRead = size + rwCHUNKHEADERSIZE;

  RwStreamSkip(stream, size - readSize);

  RwMemNative32(&texFiltAddr, sizeof(texFiltAddr));

  textureChunkInfo->filtering =
      (RwTextureFilterMode)(texFiltAddr.filterAndAddress &
                            rwTEXTUREFILTERMODEMASK);
  textureChunkInfo->addressingU =
      (RwTextureAddressMode)((texFiltAddr.filterAndAddress &
                              rwTEXTUREADDRESSINGUMASK) >>
                             rwTEXTUREADDRESSINGUSHIFT);
  textureChunkInfo->addressingV =
      (RwTextureAddressMode)((texFiltAddr.filterAndAddress &
                              rwTEXTUREADDRESSINGVMASK) >>
                             rwTEXTUREADDRESSINGVSHIFT);

  return textureChunkInfo;
}
