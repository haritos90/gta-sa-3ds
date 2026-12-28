#pragma once

#include <rwcore.h>

typedef struct rwTextureGlobals rwTextureGlobals;

struct rwTextureGlobals {
  RwLinkList texDictList;
  RwFreeList *textureFreeList;
  RwFreeList *texDictFreeList;
  RwTexDictionary *currentTexDict;
  RwTextureCallBackRead textureReadFunc;
  RwTextureCallBackFind textureFindFunc;
  RwBool mipmapping;
  RwBool autoMipmapping;
  RwUInt8 *scratchMem;
  RwInt16 scratchMemSize;
  RwInt16 pad;
  RwTextureCallBackMipmapGeneration mipmapGenerationFunc;
  RwTextureCallBackMipmapName mipmapNameFunc;
};

/* functions and globals (defined in batextur.c) that other files use, not in
 * the SDK's headers */
extern RwPluginRegistry textureTKList;
extern RwPluginRegistry texDictTKList;
void *_rwTextureClose(void *instance, RwInt32 offset, RwInt32 size);
void *_rwTextureOpen(void *instance, RwInt32 offset, RwInt32 size);
