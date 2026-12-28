#include "nodeOpenGLAtomicAllInOne.h"
#include "../../../../gl2toes2/emuinternal.h"
#include "../../../../src/baframe.h"
#include "../../../../src/plcore/balibtyp.h"
#include "../../../../src/plcore/bamatrix.h"
#include "../../../../src/plcore/baresour.h"
#include "../../../balight.h"
#include "../../../bamesh.h"
#include "../../../basector.h"
#include "opengllights.h"
#include "openglpipe.h"
#include <stdlib.h>

static RwBool openglAtomicAllInOnePipelineInit(RxPipelineNode *node);
static RwBool openglDefaultAtomicInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance);
static RwBool openglDefaultAtomicReinstanceCB(
    void *object, RwResEntry *resEntry, const RpMeshHeader *meshHeader,
    const RwBool instanceDLandVA, RxOpenGLAllInOneInstanceCallBack instanceCB);

RxNodeDefinition *RxNodeDefinitionGetOpenGLAtomicAllInOne() {
  static RwChar openglAtomicAllInOne_csl[] = "OpenGLAtomicAllInOne.csl";

  static RxNodeDefinition nodeOpenGLAtomicAllInOneCSL = {
      openglAtomicAllInOne_csl,
      {
          _rxOpenGLDefaultAtomicAllInOneNode,
          NULL,
          NULL,
          openglAtomicAllInOnePipelineInit,
          _rxOpenGLAllInOnePipelineTerm,
          NULL,
          NULL,
      },
      {
          0,
          NULL,
          NULL,
          0,
          NULL,
      },
      sizeof(_rxOpenGLAllInOnePrivateData),
      rxNODEDEFCONST,
      0,
  };

  return &nodeOpenGLAtomicAllInOneCSL;
}

RwUInt8 RwHackNoCompressedTexCoords = 1;

void _rxOpenGLAllInOneAtomicInstanceVertexArray(
    RxOpenGLMeshInstanceData *instanceData, const RpAtomic *atomic,
    const RpGeometry *geometry, RpGeometryFlag geomFlags, RwInt32 numTexCoords,
    const RwBool reinstance, RwUInt8 *baseVertexMem, RwRGBA *vertexColor,
    RwRGBA *secondVertexColor) {
  const RpInterpolator *interp;

  RwInt32 startMT;

  RwInt32 endMT;

  RwUInt32 offset;

  interp = &atomic->interpolator;

  startMT = interp->startMorphTarget;
  endMT = interp->endMorphTarget;

  if (startMT == endMT) {
    if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKVERTICES) ||
        !reinstance) {
      const RwV3d *position;

      RwUInt8 *vertexData;

      RwUInt32 numVertices;

      position =
          geometry->morphTarget[startMT].verts + instanceData->minVertexIdx;

      vertexData = baseVertexMem;

      numVertices = instanceData->numVertices;

      while (numVertices--) {
        *((RwV3d *)vertexData) = *position;

        vertexData += instanceData->vertexStride;

        position++;
      }
    }

    if (geomFlags & rpGEOMETRYNORMALS) {
      if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKNORMALS) ||
          !reinstance) {
        const RwV3d *normal;

        RwUInt8 *vertexData;

        RwUInt32 numVertices;

        normal =
            geometry->morphTarget[startMT].normals + instanceData->minVertexIdx;

        vertexData = baseVertexMem + sizeof(RwV3d);

        numVertices = instanceData->numVertices;

        while (numVertices--) {
          *((RwV3d *)vertexData) = *normal;

          vertexData += instanceData->vertexStride;

          normal++;
        }
      }
    }
  } else {
    RwReal morphScale;

    const RwV3d *vertex1;

    const RwV3d *vertex2;

    RwUInt8 *vertexData;

    RwUInt32 numVertices;

    morphScale = interp->recipTime * interp->position;

    vertex1 = geometry->morphTarget[startMT].verts + instanceData->minVertexIdx;

    vertex2 = geometry->morphTarget[endMT].verts + instanceData->minVertexIdx;

    vertexData = baseVertexMem;

    numVertices = instanceData->numVertices;

    if (geomFlags & rpGEOMETRYNORMALS) {
      const RwV3d *normal1;

      const RwV3d *normal2;

      normal1 =
          geometry->morphTarget[startMT].normals + instanceData->minVertexIdx;

      normal2 =
          geometry->morphTarget[endMT].normals + instanceData->minVertexIdx;

      while (numVertices--) {
        RwV3d *vertex;

        RwV3d *normal;

        vertex = (RwV3d *)vertexData;

        normal = (RwV3d *)(vertexData + sizeof(RwV3d));

        vertex->x = vertex1->x + morphScale * (vertex2->x - vertex1->x);
        vertex->y = vertex1->y + morphScale * (vertex2->y - vertex1->y);
        vertex->z = vertex1->z + morphScale * (vertex2->z - vertex1->z);

        normal->x = normal1->x + morphScale * (normal2->x - normal1->x);
        normal->y = normal1->y + morphScale * (normal2->y - normal1->y);
        normal->z = normal1->z + morphScale * (normal2->z - normal1->z);

        vertexData += instanceData->vertexStride;

        vertex1++;
        vertex2++;
        normal1++;
        normal2++;
      }
    } else {
      while (numVertices--) {
        RwV3d *vertex;

        vertex = (RwV3d *)vertexData;

        vertex->x = vertex1->x + morphScale * (vertex2->x - vertex1->x);
        vertex->y = vertex1->y + morphScale * (vertex2->y - vertex1->y);
        vertex->z = vertex1->z + morphScale * (vertex2->z - vertex1->z);

        vertexData += instanceData->vertexStride;

        vertex1++;
        vertex2++;
      }
    }
  }

  offset = sizeof(RwV3d);
  if (geomFlags & rpGEOMETRYNORMALS) {
    offset += sizeof(RwV3d);
  }

  if (geomFlags & rpGEOMETRYPRELIT) {
    if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKPRELIGHT) ||
        !reinstance) {
      const RwRGBA *color;

      const RwRGBA *color2;

      RwUInt8 *vertexData;

      RwUInt32 numVertices;

      RwUInt8 alpha;

      color = (vertexColor ? vertexColor : geometry->preLitLum) +
              instanceData->minVertexIdx;
      color2 = secondVertexColor
                   ? secondVertexColor + instanceData->minVertexIdx
                   : NULL;

      vertexData = baseVertexMem + offset;
      numVertices = instanceData->numVertices;

      alpha = 0xFF;

      if (NULL == color2) {
        while (numVertices--) {
          *((RwUInt32 *)vertexData) = *((const RwUInt32 *)color);
          alpha &= color->alpha;

          vertexData += instanceData->vertexStride;
          color++;
        }
      } else {
        while (numVertices--) {
          *((RwUInt32 *)vertexData) = *((const RwUInt32 *)color);
          *((RwUInt32 *)(vertexData + sizeof(RwRGBA))) =
              *((const RwUInt32 *)color2++);
          alpha &= color->alpha;

          vertexData += instanceData->vertexStride;
          color++;
        }
      }

      instanceData->vertexAlpha = (0xFF != alpha);
    } else {
      instanceData->vertexAlpha = FALSE;
    }

    offset += sizeof(RwRGBA);
    if (secondVertexColor) {
      offset += sizeof(RwRGBA);
    }
  } else {
    instanceData->vertexAlpha = FALSE;
  }

  // One condition over lines 360-362, as the columns have it: the numTexCoords
  // test at the &&'s column, then the
  // `!=` at 361:14 and the `==` at 362:18 (with `x & mask || !reinstance` it
  // doesn't match)
  if ((0 != numTexCoords) &&
      ((0 != (geometry->lockedSinceLastInst & rpGEOMETRYLOCKTEXCOORDSALL)) ||
       (FALSE == reinstance))) {
    RwInt32 idx;

    for (idx = 0; idx < numTexCoords; idx++) {
      if ((geometry->lockedSinceLastInst & (rpGEOMETRYLOCKTEXCOORDS1 << idx)) ||
          !reinstance) {
        const RwTexCoords *texCoord;

        RwUInt8 *vertexData;

        RwUInt32 numVertices;

        texCoord = geometry->texCoords[idx] + instanceData->minVertexIdx;

        vertexData = baseVertexMem + offset;
        numVertices = instanceData->numVertices;

        if (RwHackNoCompressedTexCoords) {
          while (numVertices--) {
            *((RwTexCoords *)vertexData) = *texCoord;

            texCoord++;

            vertexData += instanceData->vertexStride;
          }
        } else {
          while (numVertices--) {
            ((RwInt16 *)vertexData)[0] = (RwInt16)(texCoord->u * 512.0f);
            ((RwInt16 *)vertexData)[1] = (RwInt16)(texCoord->v * 512.0f);

            texCoord++;

            vertexData += instanceData->vertexStride;
          }
        }
      }

      // original bug: compressed sets are 4 bytes each in the vertex
      // (openglDefaultAtomicInstanceCB's stride), so with two or more of them
      // the next set is written past this vertex. RwHackNoCompressedTexCoords
      // is set by default, which never compresses them
      offset += sizeof(RwTexCoords);
    }
  }
}

void _rxOpenGLDefaultAllInOneAtomicLightingCB(void *object) {
  const RpAtomic *atomic;

  const RpGeometry *geometry;

  RpGeometryFlag geomFlags;

  atomic = (const RpAtomic *)object;

  geometry = RpAtomicGetGeometry(atomic);

  geomFlags = (RpGeometryFlag)RpGeometryGetFlags(geometry);

  if ((geomFlags & rpGEOMETRYLIGHT) && (NULL != RWSRCGLOBAL(curWorld))) {
    RwBool lightingEnabled = FALSE;

    RwLLLink *curSector;

    RwLLLink *endSector;

    lightingEnabled = _rwOpenGLLightsGlobalLightsEnable(rpLIGHTLIGHTATOMICS);

    RWSRCGLOBAL(lightFrame)++;

    curSector =
        (RwLLLink *)rwLinkListGetFirstLLLink(&atomic->llWorldSectorsInAtomic);
    endSector =
        (RwLLLink *)rwLinkListGetTerminator(&atomic->llWorldSectorsInAtomic);

    while (curSector != endSector) {
      RpTie *tie;

      RwLLLink *curLight;

      RwLLLink *endLight;

      tie = rwLLLinkGetData(curSector, RpTie, lWorldSectorInAtomic);

      curLight =
          rwLinkListGetFirstLLLink(&tie->worldSector->lightsInWorldSector);
      endLight =
          rwLinkListGetTerminator(&tie->worldSector->lightsInWorldSector);

      while (curLight != endLight) {
        RpLightTie *lightTie;

        lightTie = rwLLLinkGetData(curLight, RpLightTie, lightInWorldSector);

        if ((NULL != lightTie->light) &&
            (lightTie->light->lightFrame != RWSRCGLOBAL(lightFrame)) &&
            rwObjectTestFlags(lightTie->light, rpLIGHTLIGHTATOMICS)) {
          const RwFrame *lightFrame;

          const RwMatrix *lightLTM;

          const RwV3d *lightPos;

          const RwSphere *atomicWorldBSphere;

          RwV3d lightToAtomicVector;

          RwReal lightToAtomicDistSq;

          RwReal atomicLightRadius;

          lightTie->light->lightFrame = RWSRCGLOBAL(lightFrame);

          lightFrame = RpLightGetFrame(lightTie->light);

          lightLTM = RwFrameGetLTM((RwFrame *)lightFrame);

          lightPos = RwMatrixGetPos(lightLTM);

          atomicWorldBSphere =
              RpAtomicGetWorldBoundingSphere((RpAtomic *)atomic);

          RwV3dSub(&lightToAtomicVector, &atomicWorldBSphere->center, lightPos);
          lightToAtomicDistSq =
              RwV3dDotProduct(&lightToAtomicVector, &lightToAtomicVector);

          atomicLightRadius =
              atomicWorldBSphere->radius + lightTie->light->radius;

          if (lightToAtomicDistSq < atomicLightRadius * atomicLightRadius) {
            lightingEnabled |= _rwOpenGLLightsLocalLightEnable(lightTie->light);
          }
        }

        curLight = rwLLLinkGetNext(curLight);
      }

      curSector = rwLLLinkGetNext(curSector);
    }

    _rwOpenGLLightsEnable(lightingEnabled);
  } else {
    _rwOpenGLLightsEnable(FALSE);
  }
}

RwBool _rxOpenGLDefaultAtomicAllInOneNode(RxPipelineNode *self,
                                          const RxPipelineNodeParam *params) {
  RpAtomic *atomic;

  RpGeometry *geometry;

  RpMeshHeader *meshHeader;

  RwInt32 numMorphTargets;

  RwResEntry *resEntry;

  _rxOpenGLAllInOnePrivateData *privateData;

  RwFrame *atomicFrame;

  RwMatrix *atomicLTM;

  RwBool atomicLTMIsIdentity;

  atomic = (RpAtomic *)RxPipelineNodeParamGetData(params);

  geometry = RpAtomicGetGeometry(atomic);

  if (geometry->numVertices <= 0) {
    return TRUE;
  }

  meshHeader = geometry->mesh;

  if (0 == meshHeader->numMeshes) {
    return TRUE;
  }

  numMorphTargets = RpGeometryGetNumMorphTargets(geometry);

  if (1 == numMorphTargets) {
    resEntry = geometry->repEntry;
  } else {
    resEntry = atomic->repEntry;
  }

  if (NULL != resEntry) {
    RxOpenGLResEntryHeader *resEntryHeader;

    resEntryHeader = (RxOpenGLResEntryHeader *)(resEntry + 1);

    if (resEntryHeader->serialNumber != meshHeader->serialNum) {
      RwResourcesFreeResEntry(resEntry);

      resEntry = NULL;
    }
  }

  privateData = (_rxOpenGLAllInOnePrivateData *)self->privateData;

  if (NULL != resEntry) {
    if (NULL != privateData->reinstanceCB) {
      if (FALSE == privateData->reinstanceCB(
                       (void *)atomic, resEntry, meshHeader,
                       privateData->instanceDLandVA, privateData->instanceCB)) {
        RwResourcesFreeResEntry(resEntry);

        return FALSE;
      }
    }

    RwResourcesUseResEntry(resEntry);
  } else {
    void *owner;

    RwResEntry **resEntryPtr;

    if (1 == numMorphTargets) {
      owner = (void *)geometry;
      resEntryPtr = &geometry->repEntry;
    } else {
      owner = (void *)atomic;
      resEntryPtr = &atomic->repEntry;
    }

    resEntry = _rxOpenGLInstance((void *)atomic, owner, resEntryPtr, meshHeader,
                                 privateData->instanceDLandVA,
                                 privateData->instanceCB);
    if (NULL == resEntry) {
      return FALSE;
    }

    geometry->lockedSinceLastInst = 0;
  }

  if (NULL != privateData->renderCB) {
    if (NULL != privateData->lightingCB) {
      privateData->lightingCB((void *)atomic);
    }

    atomicFrame = RpAtomicGetFrame(atomic);

    atomicLTM = RwFrameGetLTM(atomicFrame);

    atomicLTMIsIdentity =
        rwMatrixTestFlags(atomicLTM, rwMATRIXINTERNALIDENTITY);

    if (FALSE == atomicLTMIsIdentity) {
      emu_glPushAndLoadMatrix((RwReal *)atomicLTM);
    }

    {
      RwUInt32 geomFlags;

      geomFlags = RpGeometryGetFlags(geometry);

      privateData->renderCB(resEntry, (void *)atomic, rpATOMIC, geomFlags);
    }

    if (FALSE == atomicLTMIsIdentity) {
      emu_glPopMatrix();
    }
  }

  if (_rwOpenGLLightingEnabled) {
    emu_glDisable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = FALSE;
  }

  return TRUE;
}

static RwBool openglAtomicAllInOnePipelineInit(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  if (FALSE == _rxOpenGLAllInOnePipelineInit(node)) {
    return FALSE;
  }

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->instanceDLandVA = FALSE;

  privateData->instanceCB = openglDefaultAtomicInstanceCB;
  privateData->reinstanceCB = openglDefaultAtomicReinstanceCB;
  privateData->lightingCB = _rxOpenGLDefaultAllInOneAtomicLightingCB;
  privateData->renderCB = _rxOpenGLDefaultAllInOneRenderCB;

  return TRUE;
}

static RwBool openglDefaultAtomicInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance) {
  const RpAtomic *atomic;

  const RpGeometry *geometry;

  RwInt32 numTexCoords;

  RpGeometryFlag geomFlags;

  RwInt32 numMorphTargets;

  atomic = (const RpAtomic *)object;

  geometry = RpAtomicGetGeometry(atomic);

  numTexCoords = RpGeometryGetNumTexCoordSets(geometry);

  geomFlags = (RpGeometryFlag)RpGeometryGetFlags(geometry);

  instanceData->vertexDesc = (RwUInt32)geomFlags;

  numMorphTargets = RpGeometryGetNumMorphTargets(geometry);

  if ((geometry->lockedSinceLastInst & rpGEOMETRYLOCKALL) || !reinstance) {
    if (!(RpGeometryGetFlags(geometry) & rpGEOMETRYNATIVE)) {
      RwUInt8 *baseVertexMem;

      RwUInt32 curOffset;

      if (instanceData->emuArrayRef && reinstance) {
        emu_ArraysDelete(instanceData->emuArrayRef);
      }

      if (!reinstance) {
        instanceData->vertexStride = sizeof(RwV3d);

        if (geomFlags & rpGEOMETRYNORMALS) {
          instanceData->vertexStride += sizeof(RwV3d);
        }

        if (geomFlags & rpGEOMETRYPRELIT) {
          instanceData->vertexStride += sizeof(RwRGBA);
        }

        // Each texture coordinate set takes 8 bytes (an RwTexCoords), or 4 (two
        // 16-bit fixed-point values, see
        // _rxOpenGLAllInOneAtomicInstanceVertexArray) when they are compressed
        instanceData->vertexStride += numTexCoords
                                      << (!RwHackNoCompressedTexCoords ? 2 : 3);

        instanceData->vertexDataSize =
            instanceData->vertexStride * instanceData->numVertices;
      }

      baseVertexMem = (RwUInt8 *)malloc(instanceData->vertexDataSize);

      _rxOpenGLAllInOneAtomicInstanceVertexArray(
          instanceData, atomic, geometry, geomFlags, numTexCoords, reinstance,
          baseVertexMem, NULL, NULL);

      emu_ArraysReset();

      if (NULL != instanceData->indexData) {
        emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                          instanceData->numIndices);
      }

      emu_ArraysVertex(baseVertexMem, instanceData->vertexDataSize,
                       instanceData->numVertices, instanceData->vertexStride);

      // The attribute indices are RQVertexAttributeType's (0 position, 1
      // texture coordinates, 2 normal, 3 colour), spelled as numbers: this
      // compile unit's DWARF has no RQVertexAttributeType, which naming an
      // enumerator would have put there
      emu_ArraysVertexAttrib(0, 3, GL_FLOAT, GL_FALSE, 0);
      curOffset = sizeof(RwV3d);

      if (geomFlags & rpGEOMETRYNORMALS) {
        emu_ArraysVertexAttrib(2, 3, GL_FLOAT, GL_FALSE, curOffset);
        curOffset += sizeof(RwV3d);
      }

      if (geomFlags & rpGEOMETRYPRELIT) {
        emu_ArraysVertexAttrib(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, curOffset);
        curOffset += sizeof(RwRGBA);
      }

      if (numTexCoords > 0) {
        if (RwHackNoCompressedTexCoords) {
          emu_ArraysVertexAttrib(1, 2, GL_FLOAT, GL_FALSE, curOffset);
        } else {
          emu_ArraysVertexAttrib(1, 2, GL_UNSIGNED_SHORT, GL_FALSE, curOffset);
        }
      }

      instanceData->emuArrayRef =
          emu_ArraysStore(reinstance ? GL_TRUE : GL_FALSE, GL_TRUE);
    } else {
      // PC: PC's RpGeometry has no pre-instanced vertex buffer (Android's
      // native geometry, never in PC's files: native.c reads none), so nothing
      // is drawn (was instanceData->vertexBufferRef = geometry->vertexBuffer)
      instanceData->vertexBufferRef = 0;
    }
  }

  return TRUE;
}

static RwBool openglDefaultAtomicReinstanceCB(
    void *object, RwResEntry *resEntry, const RpMeshHeader *meshHeader,
    const RwBool instanceDLandVA, RxOpenGLAllInOneInstanceCallBack instanceCB) {
  RpAtomic *atomic;

  RpGeometry *geometry;

  RxOpenGLResEntryHeader *resEntryHdr;

  RxOpenGLMeshInstanceData *instanceData;

  atomic = (RpAtomic *)object;

  geometry = RpAtomicGetGeometry(atomic);

  resEntryHdr = (RxOpenGLResEntryHeader *)(resEntry + 1);

  instanceData = (RxOpenGLMeshInstanceData *)(resEntryHdr + 1);

  if (geometry->lockedSinceLastInst) {
    if (FALSE == _rxOpenGLReinstance(object, meshHeader, instanceData,
                                     instanceDLandVA, instanceCB)) {
      return FALSE;
    }

    geometry->lockedSinceLastInst = 0;
  }

  return TRUE;
}
