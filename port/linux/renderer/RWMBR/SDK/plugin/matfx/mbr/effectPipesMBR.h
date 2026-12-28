#pragma once

#include "../../../os/mbr/ostypes.h"
#include "../../../src/baframe.h"
#include "../../../src/batextur.h"
#include "../../../src/plcore/baimmedi.h"
#include "../../../world/pipe/p2/mbr/openglpipe.h"
#include "../effectPipes.h"

// PC: MatFXBumpMapData and MatFXDualData are PC's (effectPipes.h's
// effectPipesD3D9.h: the same fields), as are the platform functions rpmatfx.c
// calls (_rpMatFXPipelinesCreate ... _rpMatFXSetupDualRenderState), declared C
// there

using _rpMatFXOpenGLEnvMapRenderCB = void (*)(RxOpenGLMeshInstanceData *,
                                              RwTexture *, const RwUInt32,
                                              const void *);

using _rpMatFXOpenGLBumpMapRenderCB = void (*)(RxOpenGLMeshInstanceData *,
                                               RwTexture *, const RwUInt32,
                                               const void *, const void *);

using _rpMatFXOpenGLDualRenderCB = void (*)(RxOpenGLMeshInstanceData *,
                                            RwTexture *, const RwUInt32,
                                            const void *);

using _rpMatFXOpenGLUVAnimRenderCB = void (*)(RxOpenGLMeshInstanceData *,
                                              RwTexture *, const RwUInt32,
                                              const void *);

// defined in effectPipesMBR.cpp
extern "C" _rpMatFXOpenGLEnvMapRenderCB _rpMatFXOpenGLEnvMapRender;
extern "C" _rpMatFXOpenGLBumpMapRenderCB _rpMatFXOpenGLBumpMapRender;
extern "C" _rpMatFXOpenGLDualRenderCB _rpMatFXOpenGLDualRender;
extern "C" _rpMatFXOpenGLUVAnimRenderCB _rpMatFXOpenGLUVAnimRender;

void _rpMatFXOpenGLAllInOneRenderCB(RwResEntry *repEntry, void *object,
                                    const RwUInt8 type, const RwUInt32 flags);
RxPipeline *_rpMatFXOpenGLAtomicPipelineCreate();
void _rpMatFXOpenGLDefaultRender(RxOpenGLMeshInstanceData *instanceData,
                                 RwTexture *baseTexture, const RwUInt32 flags);
