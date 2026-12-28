/* Partial: declarations are added as decompiled units need them. */
#pragma once

#include <rwcore.h>

/* The material effects plugin's own header, the one the SDK's public rpmatfx.h
   is built from ("start: ./matfx.h"), for what that build leaves out.
   libGTASA's DWARF declares RwMatFXInfo here; Android's matfx.h has it too, and
   Android's rpmatfx.h (its own copy of the public header) the globals and
   functions below */

#ifdef __cplusplus
extern "C" {
#endif

/* the plugin's engine globals */
typedef struct RwMatFXInfo RwMatFXInfo;

struct RwMatFXInfo {
  RwModuleInfo Module;
  RwFreeList *MaterialData;
};

/* globals and functions (defined in rpmatfx.c) that other files use, not in the
 * SDK's headers */
extern RwInt32 MatFXMaterialDataOffset; /* 0xC9AB74 */
extern RwMatFXInfo MatFXInfo;           /* 0xC9AB78 */

extern RwStream *_rpMatFXStreamWriteTexture(RwStream *stream,
                                            const RwTexture *texture);
extern RwStream *_rpMatFXStreamReadTexture(RwStream *stream,
                                           RwTexture **texture);
extern RwUInt32 _rpMatFXStreamSizeTexture(const RwTexture *texture);
extern RwTexture *_rpMatFXTextureMaskCreate(const RwTexture *baseTexture,
                                            const RwTexture *maskTexture);

#ifdef __cplusplus
}
#endif
