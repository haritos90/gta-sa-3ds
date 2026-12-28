// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../../../../src/pipe/p2/p2core.h"
#include "../../../baclump.h"
#include "../../../bageomet.h"
#include "openglpipe.h"

// functions (defined in nodeOpenGLAtomicAllInOne.cpp)
RxNodeDefinition *RxNodeDefinitionGetOpenGLAtomicAllInOne();
extern "C" RwUInt8 RwHackNoCompressedTexCoords;
void _rxOpenGLAllInOneAtomicInstanceVertexArray(
    RxOpenGLMeshInstanceData *instanceData, const RpAtomic *atomic,
    const RpGeometry *geometry, RpGeometryFlag geomFlags, RwInt32 numTexCoords,
    const RwBool reinstance, RwUInt8 *baseVertexMem, RwRGBA *vertexColor,
    RwRGBA *secondVertexColor);
void _rxOpenGLDefaultAllInOneAtomicLightingCB(void *object);
RwBool _rxOpenGLDefaultAtomicAllInOneNode(RxPipelineNode *self,
                                          const RxPipelineNodeParam *params);
