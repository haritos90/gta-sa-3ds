#include <stdlib.h>
#include <string.h>

#include "../../../gl2toes2/emuinternal.h"
#include "../../../include/mbr/rpskin.h"
#include "../../../os/mbr/ostypes.h"
#include "../../../rq/es2/RQES2.h"
#include "../../../src/pipe/p2/p2core.h"
#include "../../../src/pipe/p2/p2define.h"
#include "../../../src/pipe/p2/p2stdcls.h"
#include "../../../src/plcore/babinary.h"
#include "../../../src/plcore/baerr.h"
#include "../../../src/plcore/bamatrix.h"
#include "../../../src/plcore/baresour.h"
#include "../../../src/plcore/bastream.h"
#include "../../../world/baclump.h"
#include "../../../world/bageomet.h"
#include "../../../world/bamesh.h"
#include "../../../world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"
#include "../../../world/pipe/p2/mbr/openglpipe.h"
#include "../../hanim/rphanim.h"
#include "../skin.h"
#include "skinmbr.h"

// PC: _rpSkinPrepareAtomicMatrix and _rpSkinGenericMatrixBlend are declared in
// skinmbr.h

typedef struct skinData skinData;

struct skinData {
  RwUInt16 w[4];
  RwUInt8 i[4];
};

extern "C" int UseGpuSkinning = 1;

// PC: skin.h declares it, C (PC's rpskin.c builds it). GTASA_RENDER_SET: one
// renderer of several in one exe (the clang-built Windows one,
// tools/modernrender.py, #4688), where PC's D3D9 set defines it too and the
// game sets it: that one copy, the D3D9 set's, for both
#if !defined(GTASA_RENDER_SET)
SkinGlobals _rpSkinGlobals;
#endif

static RxOpenGLAllInOneReinstanceCallBack openglDefaultReinstanceCB;

bool UseSkinning(const RpGeometry *geometry) {
  RpSkin *skin;

  skin = RpSkinGeometryGetSkin((RpGeometry *)geometry);

  if (skin) {
    if ((RwInt32)skin->boneData.numBones > RQMaxBones)
      return false;

    return UseGpuSkinning != 0;
  }

  return false;
}

RwBool _rpSkinPipelinesDestroy() {
  {
    RwUInt32 pipeline;

    // The DWARF's pipeline counts from 1 (=1 =2)
    // PC: over PC's RpSkinD3D9Pipeline, whose four slots PC's
    // SkinGlobalPlatform has (skind3d9plain.c fills the generic one)
    for (pipeline = rpSKIND3D9PIPELINEGENERIC; pipeline < rpSKIND3D9PIPELINEMAX;
         pipeline++) {
      if (_rpSkinGlobals.platform.pipelines[pipeline - 1]) {
        _rxPipelineDestroy(_rpSkinGlobals.platform.pipelines[pipeline - 1]);
        _rpSkinGlobals.platform.pipelines[pipeline - 1] = NULL;
      }
    }
  }

  return TRUE;
}

#define WEIGHTBITS(_w) (*(const RwInt32 *)&(_w))

// PC: qsort's comparison of two used bone indices (PC's skind3d9.c's, for its
// _rpSkinInitialize's sort)
static int BonesUsedSort(const void *a, const void *b) {
  return *(const RwUInt8 *)a - *(const RwUInt8 *)b;
}

RpGeometry *_rpSkinInitialize(RpGeometry *geometry) {
  RpSkin *skin;

  skin = *RPSKINGEOMETRYGETDATA(geometry);

  if (skin && !(RpGeometryGetFlags(geometry) & rpGEOMETRYNATIVE)) {
    RwMatrixWeights *matrixWeights;
    RwUInt32 *matrixIndexMap;
    RwInt32 idx;

    matrixWeights = skin->vertexMaps.matrixWeights;
    matrixIndexMap = skin->vertexMaps.matrixIndices;

    // PC: no platformData.maxWeights (PC's SkinPlatformData has none): the
    // instancing reads vertexMaps.maxWeights, which PC's rpskin.c sets

    for (idx = 0; idx < geometry->numVertices; idx++) {
      // A first weight below 1.0f (0x3F800000), compared as bits: positive
      // floats order as their bits do
      if (WEIGHTBITS(matrixWeights->w0) < 0x3F800000) {
        RwBool bCheck;

        do {
          bCheck = FALSE;

          if (WEIGHTBITS(matrixWeights->w0) < WEIGHTBITS(matrixWeights->w1)) {
            RwUInt8 *indices = (RwUInt8 *)&matrixIndexMap[idx];
            const RwUInt8 temp = indices[0];
            const RwReal tempf = matrixWeights->w0;

            indices[0] = indices[1];
            indices[1] = temp;
            matrixWeights->w0 = matrixWeights->w1;
            matrixWeights->w1 = tempf;
            bCheck = TRUE;
          }

          if (WEIGHTBITS(matrixWeights->w1) < WEIGHTBITS(matrixWeights->w2)) {
            RwUInt8 *indices = (RwUInt8 *)&matrixIndexMap[idx];
            const RwUInt8 temp = indices[1];
            const RwReal tempf = matrixWeights->w1;

            indices[1] = indices[2];
            indices[2] = temp;
            matrixWeights->w1 = matrixWeights->w2;
            matrixWeights->w2 = tempf;
            bCheck = TRUE;
          }

          if (WEIGHTBITS(matrixWeights->w2) < WEIGHTBITS(matrixWeights->w3)) {
            RwUInt8 *indices = (RwUInt8 *)&matrixIndexMap[idx];
            const RwUInt8 temp = indices[2];
            const RwReal tempf = matrixWeights->w2;

            indices[2] = indices[3];
            indices[3] = temp;
            matrixWeights->w2 = matrixWeights->w3;
            matrixWeights->w3 = tempf;
            bCheck = TRUE;
          }
        } while (bCheck);
      }

      matrixWeights++;
    }

    // PC: as PC's _rpSkinInitialize (skind3d9.c), the used bones in order (it
    // sorts them with or without a skin)
    if (skin->boneData.usedBoneList)
      qsort(skin->boneData.usedBoneList, skin->boneData.numUsedBones,
            sizeof(RwUInt8), BonesUsedSort);
  }

  return geometry;
}

RpGeometry *_rpSkinDeinitialize(RpGeometry *geometry) {
  // PC: PC's geometry is never native (native.c reads none), so there's no
  // native skin's matrices to free
  return geometry;
}

RwInt32 _rpSkinGeometryNativeSize(const RpGeometry *geometry) {
  RwInt32 size;
  const RpSkin *skin;

  skin = *RPSKINGEOMETRYGETCONSTDATA(geometry);

  size = rwCHUNKHEADERSIZE + sizeof(RwPlatformID) + sizeof(RwUInt32);
  size += sizeof(RwMatrix) * skin->boneData.numBones;

  return size;
}

RwStream *_rpSkinGeometryNativeWrite(RwStream *stream,
                                     const RpGeometry *geometry) {
  RwPlatformID id = rwID_PCD3D9 /* PC: was rwID_PCOGL */;
  RwInt32 size;
  const RpSkin *skin;

  size = _rpSkinGeometryNativeSize(geometry) - rwCHUNKHEADERSIZE;

  // PC: PC's RenderWare 3.6 has no build number to write, so a plain chunk
  // header, as PC's skind3d9.c writes
  if (!RwStreamWriteChunkHeader(stream, rwID_STRUCT, size))
    return NULL;

  if (!RwStreamWriteInt32(stream, (RwInt32 *)&id, sizeof(RwPlatformID)))
    return NULL;

  skin = *RPSKINGEOMETRYGETCONSTDATA(geometry);

  if (!RwStreamWriteInt32(stream, (const RwInt32 *)&skin->boneData.numBones,
                          sizeof(RwUInt32)))
    return NULL;

  if (!RwStreamWrite(stream, skin->boneData.invBoneToSkinMat,
                     sizeof(RwMatrix) * skin->boneData.numBones))
    return NULL;

  return stream;
}

RwStream *_rpSkinGeometryNativeRead(RwStream *stream, RpGeometry *geometry) {
  RwUInt32 version;
  RwUInt32 size;
  RwPlatformID id;
  RpSkin *skin;

  if (!RwStreamFindChunk(stream, rwID_STRUCT, &size, &version))
    return NULL;

  if (version < rwLIBRARYBASEVERSION || version > rwLIBRARYCURRENTVERSION) {
    RWERROR((E_RW_BADVERSION));
    return NULL;
  }

  if (!RwStreamReadInt32(stream, (RwInt32 *)&id, sizeof(RwPlatformID)))
    return NULL;

  if (id != rwID_PCD3D9 /* PC: was rwID_PCOGL */)
    return NULL;

  skin = (RpSkin *)RwFreeListAlloc(_rpSkinGlobals.freeList, 0);
  memset(skin, 0, sizeof(RpSkin));

  if (!RwStreamReadInt32(stream, (RwInt32 *)&skin->boneData.numBones,
                         sizeof(RwUInt32)))
    return NULL;

  skin->boneData.invBoneToSkinMat =
      (RwMatrix *)malloc(sizeof(RwMatrix) * skin->boneData.numBones);

  if (!RwStreamRead(stream, skin->boneData.invBoneToSkinMat,
                    sizeof(RwMatrix) * skin->boneData.numBones))
    return NULL;

  RwMemNative32(skin->boneData.invBoneToSkinMat,
                sizeof(RwMatrix) * skin->boneData.numBones);

  RpSkinGeometrySetSkin(geometry, skin);

  return stream;
}

RxPipeline *
_rpSkinOpenGLPipelineCreate(const RpSkinType type,
                            RxOpenGLAllInOneRenderCallBack renderCB) {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();

  if (pipe) {
    RxLockedPipe *lockedPipe;

    pipe->pluginId = rwID_SKINPLUGIN;
    pipe->pluginData = type;

    lockedPipe = RxPipelineLock(pipe);

    if (lockedPipe) {
      RxNodeDefinition *allinoneNodeDef;

      allinoneNodeDef = RxNodeDefinitionGetOpenGLAtomicAllInOne();

      lockedPipe =
          RxLockedPipeAddFragment(lockedPipe, NULL, allinoneNodeDef, NULL);
      lockedPipe = RxLockedPipeUnlock(lockedPipe);

      if (lockedPipe) {
        RxPipelineNode *pipeNode;

        pipeNode =
            RxPipelineFindNodeByName(pipe, allinoneNodeDef->name, NULL, NULL);

        RxOpenGLAllInOneSetInstanceCallBack(pipeNode,
                                            openglSkinAllInOneAtomicInstanceCB);

        openglDefaultReinstanceCB =
            RxOpenGLAllInOneGetReinstanceCallBack(pipeNode);
        RxOpenGLAllInOneSetReinstanceCallBack(
            pipeNode, openglSkinAllInOneAtomicReinstanceCB);

        if (renderCB)
          RxOpenGLAllInOneSetRenderCallBack(pipeNode, renderCB);

        return pipe;
      }
    }

    _rxPipelineDestroy(pipe);
    pipe = NULL;
  }

  return pipe;
}

RwMatrix *_rpSkinOpenGLPrepareAtomicMatrix(RpAtomic *atomic, RpSkin *skin,
                                           RpHAnimHierarchy *hierarchy) {
  // PC: PC's SkinGlobalPlatform names Android's lastHierarchyUsed lastHierarchy
  if (_rpSkinGlobals.platform.lastHierarchy != hierarchy ||
      _rpSkinGlobals.platform.lastRenderFrame != RWSRCGLOBAL(renderFrame)) {
    RwMatrix *matrix;
    RwInt32 i;

    _rpSkinPrepareAtomicMatrix(atomic, skin, hierarchy);

    matrix = _rpSkinGlobals.matrixCache.aligned;

    for (i = 0; i < hierarchy->numNodes; i++) {
      matrix->flags = 0;
      matrix++;
    }

    _rpSkinGlobals.platform.lastHierarchy = hierarchy;
    _rpSkinGlobals.platform.lastRenderFrame = RWSRCGLOBAL(renderFrame);
  }

  return _rpSkinGlobals.matrixCache.aligned;
}

RwUInt32 _rpSkinOpenGLSkinPlatformGetMaxWeights(const RpSkin *skin) {
  return skin->vertexMaps.maxWeights; // PC: was platformData.maxWeights
}

static void SetBones(const RpHAnimHierarchy *hierarchy,
                     const RwMatrix *matrixArray) {
  static float staticMatrices[128][12]; // up to 128 bones, each a 3x4 matrix

  {
    RwInt32 i;

    for (i = 0; i < hierarchy->numNodes; i++) {
      staticMatrices[i][0] = matrixArray[i].right.x;
      staticMatrices[i][1] = matrixArray[i].up.x;
      staticMatrices[i][2] = matrixArray[i].at.x;
      staticMatrices[i][3] = matrixArray[i].pos.x;
      staticMatrices[i][4] = matrixArray[i].right.y;
      staticMatrices[i][5] = matrixArray[i].up.y;
      staticMatrices[i][6] = matrixArray[i].at.y;
      staticMatrices[i][7] = matrixArray[i].pos.y;
      staticMatrices[i][8] = matrixArray[i].right.z;
      staticMatrices[i][9] = matrixArray[i].up.z;
      staticMatrices[i][10] = matrixArray[i].at.z;
      staticMatrices[i][11] = matrixArray[i].pos.z;
    }
  }

  emu_SkinSetMatrices(&staticMatrices[0][0], hierarchy->numNodes);
}

static RwBool openglSkinAllInOneAtomicInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance) {
  const RpAtomic *atomic;
  const RpGeometry *geometry;
  RwInt32 numTexCoords;
  RpGeometryFlag geomFlags;
  RwInt32 numMorphTargets;
  RwInt32 startMT;
  RwInt32 endMT;
  RwReal morphScale;

  atomic = (const RpAtomic *)object;
  geometry = RpAtomicGetGeometry(atomic);
  numTexCoords = RpGeometryGetNumTexCoordSets(geometry);
  geomFlags = (RpGeometryFlag)RpGeometryGetFlags(geometry);

  instanceData->vertexDesc = (RwUInt32)geomFlags;

  // The DWARF lists these four locals (lines 760-766, no location) and the line
  // table has no code on lines 789-819: dead morph target code. Its shape is a
  // reconstruction (unconfirmed), but it has to assign each of the four in more
  // than one block: mem2reg then can't take its quick path for them, and that
  // sets the order of the largest-weight loop's phis below
  // (docs/symptoms/mem2reg-phi-order.md).
  if (RpGeometryGetNumMorphTargets(geometry) != 1) {
    numMorphTargets = RpGeometryGetNumMorphTargets(geometry);
    startMT = atomic->interpolator.startMorphTarget;
    endMT = atomic->interpolator.endMorphTarget;
    morphScale = atomic->interpolator.recipTime * atomic->interpolator.position;
  } else {
    numMorphTargets = 1;
    startMT = 0;
    endMT = 0;
    morphScale = 0.0f;
  }

  if (geomFlags & rpGEOMETRYNATIVE) {
    instanceData->emuArrayRef = 0;
    // PC: PC's RpGeometry has no pre-instanced vertex buffer (native geometry
    // is never in PC's files), as in nodeOpenGLAtomicAllInOne.cpp (was
    // instanceData->vertexBufferRef = geometry->vertexBuffer)
    instanceData->vertexBufferRef = 0;
  } else if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKALL) ||
             !reinstance) {
    RwUInt8 *baseVertexMem;
    RwUInt32 skinOffset = 0;
    bool skin4Weights = false;
    RwBool rebuild = reinstance == FALSE;

    // PC: a GPU-skinned array is built again from scratch when its geometry was
    // locked (#4848), as the default instance callback
    // (nodeOpenGLAtomicAllInOne.cpp) deletes its array and instances it again.
    // Android's reinstance locked the stored array and wrote the skin bytes at
    // vertexStride - 8, the 3-weight layout (three byte weights and a pad, four
    // byte indices): a 4-weight array (four 16-bit weights, then the indices,
    // 12 bytes) had its w2/w3 overwritten with byte weights. And the array is
    // stored for the GPU (emu_ArraysStore(GL_FALSE, ...) below), whose CPU copy
    // ImplArrays.cpp frees once it's uploaded (no caller shares GPU resources
    // here): emu_ArraysLock gave NULL, and an unlock wouldn't have uploaded the
    // new vertices
    if (reinstance && UseSkinning(geometry)) {
      emu_ArraysDelete(instanceData->emuArrayRef);
      instanceData->emuArrayRef = 0;
      rebuild = TRUE;
    }

    // The reinstance path is the else (line 915, after the instancing code);
    // tested against FALSE, not with !, which would reuse the condition above
    // and put the literal pool's entries in another order.
    if (rebuild) {
      emu_ArraysReset();

      // The attribute indices are RQVertexAttributeType's (0 position, 1
      // texture coordinates, 2 normal, 3 colour, 4 bone weights, 5 bone
      // indices), spelled as numbers: this compile unit's DWARF has no
      // RQVertexAttributeType
      emu_ArraysVertexAttrib(0, 3, GL_FLOAT, GL_FALSE, 0);
      instanceData->vertexStride = sizeof(RwV3d);

      // the vertex format tests use the pipeline's rxGEOMETRY_* names: the
      // original unit's DWARF lists RxGeometryFlag right after
      // RpGeometryLockMode (which of the tests did is unconfirmed)
      if (geomFlags & rxGEOMETRY_NORMALS) {
        emu_ArraysVertexAttrib(2, 3, GL_FLOAT, GL_FALSE,
                               instanceData->vertexStride);
        instanceData->vertexStride += sizeof(RwV3d);
      }

      if (geomFlags & rxGEOMETRY_PRELIT) {
        emu_ArraysVertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                               instanceData->vertexStride);
        instanceData->vertexStride += sizeof(RwRGBA);
      }

      if (RwHackNoCompressedTexCoords) {
        emu_ArraysVertexAttrib(1, 2, GL_FLOAT, GL_FALSE,
                               instanceData->vertexStride);
        instanceData->vertexStride += numTexCoords * sizeof(RwV2d);
      } else {
        emu_ArraysVertexAttrib(1, 2, GL_UNSIGNED_SHORT, GL_FALSE,
                               instanceData->vertexStride);
        instanceData->vertexStride += numTexCoords * (2 * sizeof(RwUInt16));
      }

      if (UseSkinning(geometry)) {
        RpSkin *skin;

        skin = RpSkinGeometryGetSkin((RpGeometry *)geometry);
        skin4Weights = skin->vertexMaps.maxWeights == 4;

        if (skin4Weights) {
          const RwMatrixWeights *boneWeights = RpSkinGetVertexBoneWeights(
              RpSkinGeometryGetSkin((RpGeometry *)geometry));
          unsigned int numVertices = instanceData->numVertices;
          float largestWeight = 0.0f;

          while (numVertices--) {
            largestWeight = boneWeights->w3 > largestWeight ? boneWeights->w3
                                                            : largestWeight;
            boneWeights++;
          }

          skin4Weights = !(largestWeight < 0.07f);
        }

        const int numWeights = skin4Weights ? 4 : 3;

        // Four 16-bit weights (GL_UNSIGNED_SHORT, 8 bytes) when the fourth
        // weight matters, else three bytes padded to 4 (GL_UNSIGNED_BYTE); then
        // four byte bone indices

        emu_ArraysVertexAttrib(4, numWeights,
                               GL_UNSIGNED_BYTE + skin4Weights * 2, GL_TRUE,
                               instanceData->vertexStride);
        skinOffset = instanceData->vertexStride;
        instanceData->vertexStride += skin4Weights * 4 + 4;

        emu_ArraysVertexAttrib(5, numWeights, GL_UNSIGNED_BYTE, GL_FALSE,
                               instanceData->vertexStride);
        instanceData->vertexStride += 4;
      }

      instanceData->vertexDataSize =
          instanceData->numVertices * instanceData->vertexStride;

      baseVertexMem = (RwUInt8 *)RwMalloc(instanceData->vertexDataSize, 0);
    } else {
      // PC: only an array kept on the CPU gets here (no skin bytes:
      // UseSkinning's rebuilt above)
      baseVertexMem = (RwUInt8 *)emu_ArraysLock(instanceData->emuArrayRef);
    }

    _rxOpenGLAllInOneAtomicInstanceVertexArray(
        instanceData, atomic, geometry, geomFlags, numTexCoords, !rebuild,
        baseVertexMem, NULL, NULL);

    if (UseSkinning(geometry)) {
      RwUInt32 numVertices = instanceData->numVertices;
      const RpSkin *skin = RpSkinGeometryGetSkin((RpGeometry *)geometry);
      const RwMatrixWeights *boneWeights =
          RpSkinGetVertexBoneWeights((RpSkin *)skin) +
          instanceData->minVertexIdx;
      const RwUInt32 *boneIndices = RpSkinGetVertexBoneIndices((RpSkin *)skin) +
                                    instanceData->minVertexIdx;
      RwUInt8 *data = baseVertexMem + skinOffset;

      if (skin4Weights) {
        while (numVertices--) {
          skinData *sk = (skinData *)data;

          sk->w[0] = (RwUInt16)(boneWeights->w0 * 65535.0f);
          sk->w[1] = (RwUInt16)(boneWeights->w1 * 65535.0f);
          sk->w[2] = (RwUInt16)(boneWeights->w2 * 65535.0f);
          sk->w[3] = (RwUInt16)(boneWeights->w3 * 65535.0f);
          sk->i[0] = (RwUInt8)(*boneIndices);
          sk->i[1] = (RwUInt8)(*boneIndices >> 8);
          sk->i[2] = (RwUInt8)(*boneIndices >> 16);
          sk->i[3] = (RwUInt8)(*boneIndices >> 24);

          data += instanceData->vertexStride;
          boneWeights++;
          boneIndices++;
        }
      } else {
        RwUInt8 *data = baseVertexMem + skinOffset;

        while (numVertices--) {
          if (boneWeights->w3 != 0.0f) {
            float normFactor =
                255.0f / (boneWeights->w0 + boneWeights->w1 + boneWeights->w2);

            data[0] = (RwUInt8)(boneWeights->w0 * normFactor);
            data[1] = (RwUInt8)(boneWeights->w1 * normFactor);
            data[2] = (RwUInt8)(boneWeights->w2 * normFactor);
          } else {
            data[0] = (RwUInt8)(boneWeights->w0 * 255.0f);
            data[1] = (RwUInt8)(boneWeights->w1 * 255.0f);
            data[2] = (RwUInt8)(boneWeights->w2 * 255.0f);
          }

          data[3] = 0;
          data[4] = (RwUInt8)(*boneIndices);
          data[5] = (RwUInt8)(*boneIndices >> 8);
          data[6] = (RwUInt8)(*boneIndices >> 16);
          data[7] = (RwUInt8)(*boneIndices >> 24);

          data += instanceData->vertexStride;
          boneWeights++;
          boneIndices++;
        }
      }
    }

    if (!rebuild) {
      emu_ArraysUnlock(instanceData->emuArrayRef);
    } else {
      emu_ArraysVertex(baseVertexMem, instanceData->vertexDataSize,
                       instanceData->numVertices, instanceData->vertexStride);
      emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                        instanceData->numIndices);
      // Two calls (UseSkinning's call is on line 1035, emu_ArraysStore's on
      // 1038), merged into one: the inlined UseSkinning then computes its
      // result without a branch, as in the original.
      if (UseSkinning(geometry))
        instanceData->emuArrayRef = emu_ArraysStore(GL_FALSE, GL_TRUE);
      else
        instanceData->emuArrayRef = emu_ArraysStore(GL_TRUE, GL_TRUE);
    }
  }

  if (UseSkinning(geometry)) {
    const RpHAnimHierarchy *hierarchy;
    const RpSkin *skin;
    const RwMatrix *matrixArray;

    hierarchy = RpSkinAtomicGetHAnimHierarchy(atomic);
    skin = RpSkinGeometryGetSkin((RpGeometry *)geometry);
    matrixArray = _rpSkinOpenGLPrepareAtomicMatrix(
        (RpAtomic *)atomic, (RpSkin *)skin, (RpHAnimHierarchy *)hierarchy);

    SetBones(hierarchy, matrixArray);
  }

  return TRUE;
}

static RwBool openglSkinAllInOneAtomicReinstanceCB(
    void *object, RwResEntry *resEntry, const RpMeshHeader *meshHeader,
    const RwBool instanceDLandVA, RxOpenGLAllInOneInstanceCallBack instanceCB) {
  const RpAtomic *atomic;
  const RpGeometry *geometry;
  RwInt32 geomNumVerts; // unused, as in the original (its DWARF lists it)
  RxOpenGLResEntryHeader *resEntryHdr;
  RxOpenGLMeshInstanceData *instanceData;
  const RpSkin *skin;
  const RpHAnimHierarchy *hierarchy;
  const RwMatrix *matrixArray;
  const RwMatrixWeights *boneWeights;
  const RwUInt32 *boneIndices;
  RwUInt32 numMeshes;

  atomic = (const RpAtomic *)object;
  geometry = RpAtomicGetGeometry(atomic);

  instanceData = NULL;

  if (!UseSkinning(geometry)) {
    resEntryHdr = (RxOpenGLResEntryHeader *)(resEntry + 1);
    instanceData = (RxOpenGLMeshInstanceData *)(resEntryHdr + 1);
  }

  openglDefaultReinstanceCB(object, resEntry, meshHeader, instanceDLandVA,
                            instanceCB);

  skin = RpSkinGeometryGetSkin((RpGeometry *)geometry);

  if (skin) {
    hierarchy = RpSkinAtomicGetHAnimHierarchy(atomic);

    if (hierarchy) {
      matrixArray = _rpSkinOpenGLPrepareAtomicMatrix(
          (RpAtomic *)atomic, (RpSkin *)skin, (RpHAnimHierarchy *)hierarchy);

      if (UseSkinning(geometry)) {
        SetBones(hierarchy, matrixArray);
      } else {
        boneWeights = RpSkinGetVertexBoneWeights((RpSkin *)skin);
        boneIndices = RpSkinGetVertexBoneIndices((RpSkin *)skin);

        numMeshes = meshHeader->numMeshes;

        while (numMeshes--) {
          const RwV3d *originalVertices =
              geometry->morphTarget[0].verts + instanceData->minVertexIdx;
          const RwV3d *originalNormals =
              geometry->morphTarget[0].normals
                  ? geometry->morphTarget[0].normals +
                        instanceData->minVertexIdx
                  : NULL;
          RwUInt8 *baseVertexMem =
              (RwUInt8 *)emu_ArraysLock(instanceData->emuArrayRef);
          RwUInt8 *vertices = baseVertexMem;
          RwUInt8 *normals =
              originalNormals == NULL ? NULL : baseVertexMem + sizeof(RwV3d);
          const RwMatrixWeights *meshBoneWeights =
              boneWeights + instanceData->minVertexIdx;
          const RwUInt32 *meshBoneIndices =
              boneIndices + instanceData->minVertexIdx;

          _rpSkinGenericMatrixBlend(instanceData->numVertices, meshBoneWeights,
                                    meshBoneIndices, matrixArray, vertices,
                                    originalVertices, normals, originalNormals,
                                    instanceData->vertexStride);

          emu_ArraysUnlock(instanceData->emuArrayRef);

          instanceData++;
        }
      }
    }
  }

  return TRUE;
}
