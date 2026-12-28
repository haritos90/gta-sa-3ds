#pragma once

#include <rwcore.h>

/* functions (defined in d3d9texdic.c, the game's copy in Game/RwStuff) that
 * other files use, not in the SDK's headers */
RwBool _rwD3D9NativeTextureGetSize(void *sizeOut, void *textureIn,
                                   RwInt32 unused3);
RwBool _rwD3D9NativeTextureWrite(void *streamIn, void *textureIn,
                                 RwInt32 unused3);
RwBool _rwD3D9NativeTextureRead(void *streamIn, void *textureIn,
                                RwInt32 unused3);
