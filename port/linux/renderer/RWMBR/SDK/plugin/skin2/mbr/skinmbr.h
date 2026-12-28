#pragma once

#include "../../../include/mbr/rpskin.h"
#include "../../../os/mbr/ostypes.h"
#include "../../../src/pipe/p2/p2core.h"
#include "../../../src/plcore/bamatrix.h"
#include "../../../src/plcore/baresour.h"
#include "../../../src/plcore/bastream.h"
#include "../../../world/baclump.h"
#include "../../../world/bageomet.h"
#include "../../../world/bamesh.h"
#include "../../../world/pipe/p2/mbr/openglpipe.h"
#include "../../hanim/rphanim.h"
#include "../skin.h"

// PC: SkinPlatformData and SkinGlobalPlatform are PC's (skin.h's skind3d9.h,
// which rpskin.c builds): the pipelines, lastHierarchy and lastRenderFrame are
// Android's fields under PC's names, and RpSkin's vertexMaps.maxWeights stands
// for Android's platformData.maxWeights. The platform functions rpskin.c calls
// are declared C there

// functions (defined in skinmbr.cpp)
extern "C" int UseGpuSkinning;

bool UseSkinning(const RpGeometry *geometry);

RxPipeline *
_rpSkinOpenGLPipelineCreate(const RpSkinType type,
                            RxOpenGLAllInOneRenderCallBack renderCB);

RwMatrix *_rpSkinOpenGLPrepareAtomicMatrix(RpAtomic *atomic, RpSkin *skin,
                                           RpHAnimHierarchy *hierarchy);

RwUInt32 _rpSkinOpenGLSkinPlatformGetMaxWeights(const RpSkin *skin);

static void SetBones(const RpHAnimHierarchy *hierarchy,
                     const RwMatrix *matrixArray);

static RwBool openglSkinAllInOneAtomicInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance);

static RwBool openglSkinAllInOneAtomicReinstanceCB(
    void *object, RwResEntry *resEntry, const RpMeshHeader *meshHeader,
    const RwBool instanceDLandVA, RxOpenGLAllInOneInstanceCallBack instanceCB);

// PC: x86matbl.cpp's (Android's), declared for skinmbr.cpp
RwMatrix *_rpSkinPrepareAtomicMatrix(RpAtomic *atomic, RpSkin *skin,
                                     RpHAnimHierarchy *hierarchy);
void _rpSkinGenericMatrixBlend(RwInt32 numVertices,
                               const RwMatrixWeights *matrixWeightsMap,
                               const RwUInt32 *matrixIndexMap,
                               const RwMatrix *matrixArray, RwUInt8 *vertices,
                               const RwV3d *originalVertices, RwUInt8 *normals,
                               const RwV3d *originalNormals, RwUInt32 stride);
