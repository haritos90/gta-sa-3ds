/* Partial: declarations are added as decompiled units need them. */
#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* The material effects plugin's D3D9 pipelines' header (effectPipesD3D9.c's).
   Android's effectPipesMBR.h is its OpenGL counterpart: libGTASA's DWARF
   declares the bump map and dual pass data there, while effectPipes.h, which
   includes this, has their typedefs and the effect union that holds them.
   Android's is C++, where the struct names are types; in C this header names
   `struct MatFXDualData` itself, so it compiles without effectPipes.h's typedef
 */

struct MatFXBumpMapData {
  RwFrame *frame;
  RwTexture *texture;
  RwTexture *bumpTexture;
  RwReal coef;
  RwReal invBumpWidth;
};

struct MatFXDualData {
  RwTexture *texture;
  RwBlendFunction srcBlendMode;
  RwBlendFunction dstBlendMode;
};

#ifdef __cplusplus
extern "C" {
#endif

/* functions (defined in effectPipesD3D9.c) that rpmatfx.c uses */
extern RwBool _rpMatFXPipelinesCreate(void);
extern RwBool _rpMatFXPipelinesDestroy(void);
extern RpAtomic *_rpMatFXPipelineAtomicSetup(RpAtomic *atomic);
extern RpWorldSector *
_rpMatFXPipelineWorldSectorSetup(RpWorldSector *worldSector);
extern RwTexture *_rpMatFXSetupBumpMapTexture(const RwTexture *baseTexture,
                                              const RwTexture *effectTexture);
extern RwBool _rpMatFXSetupDualRenderState(struct MatFXDualData *dualData,
                                           RwRenderState nState);

#ifdef __cplusplus
}
#endif
