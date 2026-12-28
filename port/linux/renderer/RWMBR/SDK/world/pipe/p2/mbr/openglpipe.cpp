#include "openglpipe.h"
#include "../../../../driver/mbr/barstate.h"
#include "../../../../gl2toes2/emuinternal.h"
#include "../../../../src/pipe/p2/p2stdcls.h"
#include "../../../../src/plcore/balibtyp.h"
#include "../../../../src/plcore/baresour.h"
#include "../../../baworld.h"
#include "opengllights.h"
#include <string.h>

GLenum _rwOpenGLPrimConvTbl[7]; // indexed by RwPrimitiveType
RwBool _rwOpenGLVertexArrayEnabled;
RwBool _rwOpenGLNormalArrayEnabled;
RwBool _rwOpenGLColorArrayEnabled;
RwBool *_rwOpenGLTexCoordArrayEnabled;

static RwUInt32 openglAllInOneInitRefCount;

static void openglResEntryDestructor(RwResEntry *resEntry);
static void
openglInstanceDataDestructor(RxOpenGLMeshInstanceData *instanceData);

RwResEntry *_rxOpenGLInstance(void *object, void *owner,
                              RwResEntry **resEntryPtr,
                              RpMeshHeader *meshHeader,
                              const RwBool instanceDLandVA,
                              RxOpenGLAllInOneInstanceCallBack instanceCB) {
  RwUInt32 size;

  RwResEntry *resEntry;

  RxOpenGLResEntryHeader *resEntryHeader;

  RxOpenGLMeshInstanceData *instanceData;

  RwUInt16 numMeshes;

  RpMesh *currentMesh;

  RwUInt32 unindexedFirstVertex;

  size = sizeof(RxOpenGLResEntryHeader) +
         (meshHeader->numMeshes * sizeof(RxOpenGLMeshInstanceData));

  resEntry = RwResourcesAllocateResEntry(owner, resEntryPtr, size,
                                         openglResEntryDestructor);
  if (nullptr == resEntry) {
    return nullptr;
  }

  resEntryHeader = (RxOpenGLResEntryHeader *)(resEntry + 1);

  resEntryHeader->serialNumber = meshHeader->serialNum;
  resEntryHeader->numMeshes = meshHeader->numMeshes;

  instanceData = (RxOpenGLMeshInstanceData *)(resEntryHeader + 1);

  numMeshes = meshHeader->numMeshes;
  currentMesh = (RpMesh *)(meshHeader + 1);

  unindexedFirstVertex = 0;

  while (numMeshes--) {
    instanceData->primType =
        _rwOpenGLPrimConvTbl[RpMeshHeaderGetPrimType(meshHeader)];
    instanceData->vertexDesc = 0;
    instanceData->vertexStride = 0;
    instanceData->numVertices = 0;
    instanceData->vertexDataSize = 0;
    instanceData->emuArrayRef = 0;
    instanceData->minVertexIdx = 0;
    instanceData->vertexBufferRef = 0;
    instanceData->indexBufferRef = 0;
    instanceData->indexOffset = 0;
    instanceData->numIndices = 0;
    instanceData->indexData = nullptr;
    instanceData->material = currentMesh->material;
    instanceData->vertexAlpha = FALSE;

    if (meshHeader->flags & rpMESHHEADERUNINDEXED) {
      instanceData->numIndices = 0;
      instanceData->indexData = nullptr;

      instanceData->numVertices = currentMesh->numIndices;
      instanceData->minVertexIdx = unindexedFirstVertex;

      unindexedFirstVertex += instanceData->numVertices;
    } else {
      instanceData->numIndices = currentMesh->numIndices;

      if (currentMesh->indices) {
        _rxOpenGLMeshGetNumVerticesAndMinIndex(
            currentMesh->indices, currentMesh->numIndices,
            &instanceData->numVertices, &instanceData->minVertexIdx);

        instanceData->indexData =
            (RwUInt16 *)RwMalloc(sizeof(RwUInt16) * instanceData->numIndices,
                                 rwID_WORLDPIPEMODULE | rwMEMHINTDUR_EVENT);

        {
          RxVertexIndex *srcIndex;

          RwUInt16 *dstIndex;

          RwUInt32 numIndices;

          srcIndex = currentMesh->indices;
          dstIndex = instanceData->indexData;
          numIndices = instanceData->numIndices;

          while (numIndices--) {
            *dstIndex = (RwUInt16)(*srcIndex - instanceData->minVertexIdx);

            srcIndex++;
            dstIndex++;
          }
        }
      }
      // PC: PC's meshes always have their indices; Android's native geometry
      // keeps them in an index buffer (RpMeshHeader::indexBuffer,
      // RpMesh::indexOffset), which PC's mesh has neither of
    }

    if (nullptr != instanceCB) {
      if (FALSE == instanceCB(object, instanceData, instanceDLandVA, FALSE)) {
        RwResourcesFreeResEntry(resEntry);

        return nullptr;
      }
    }

    currentMesh++;
    instanceData++;
  }

  return resEntry;
}

void RxOpenGLMeshInstanceData::DrawStored() {
  if (skipBlendRender && emu_InternalGetBlend())
    return;

  if (skipNonblendRender && !emu_InternalGetBlend())
    return;

  if (vertexBufferRef) {
    if (indexBufferRef)
      emu_ArraysDrawStoredSeparate(indexBufferRef, vertexBufferRef, primType,
                                   indexOffset, numIndices);
    else
      emu_ArraysDrawStored(vertexBufferRef, primType);
  } else {
    emu_ArraysDrawStored(emuArrayRef, primType);
  }
}

bool skipBlendRender;
bool skipNonblendRender;

void _rpSkipBlendRender(bool doSkip) { skipBlendRender = doSkip; }

void _rpSkipNonblendRender(bool doSkip) {
  // original bug: doSkip is ignored, so DrawStored never skips the meshes drawn
  // without blending
  skipNonblendRender = false;
}

RwBool _rxOpenGLReinstance(void *object, const RpMeshHeader *meshHeader,
                           RxOpenGLMeshInstanceData *instanceData,
                           const RwBool instanceDLandVA,
                           RxOpenGLAllInOneInstanceCallBack instanceCB) {
  if (nullptr != instanceCB) {
    RwUInt16 numMeshes;

    numMeshes = meshHeader->numMeshes;

    while (numMeshes--) {
      if (FALSE == instanceCB(object, instanceData, instanceDLandVA, TRUE)) {
        return FALSE;
      }

      instanceData++;
    }
  }

  return TRUE;
}

// PC: one mesh as D3D9's render callbacks draw it (#4602): D3D9pipe.c's
// _rxD3D9DefaultRenderCallback with d3dDefaultCallback, or PC's custom
// pipelines' D3D9RenderPreLit/D3D9RenderNotLit (src/Game/Pipes/MBR) without:
//  - vertex alpha (blending) from the mesh's vertex alpha or the material's
//  alpha, but off for an unlit mesh that
//    isn't prelit in the default callback, which draws it black with only its
//    texture's alpha (TFACTOR 0xFF000000);
//  - lit: the material as RwD3D9SetSurfaceProperties sets it
//  (opengllights.cpp), whose diffuse alpha is the mesh's;
//  - unlit and prelit: the vertex colours, times the material's colour
//  (TFACTOR) under rxGEOMETRY_MODULATE with a
//    colour that isn't white, in the default callback only.
// Android's took only the material's alpha (emu_EnableAlphaModulate) and
// skipped a mesh whose material alpha was 0, which D3D9 draws (lit or under
// TFACTOR, its alpha test takes it away)
void _rxOpenGLRenderMeshPC(RxOpenGLMeshInstanceData *instanceData,
                           const RwUInt32 flags,
                           const RwBool d3dDefaultCallback) {
  const RwRGBA *matColor;

  RwBool vertexAlphaEnabled;

  if (nullptr == instanceData->material) {
    return;
  }

  matColor = RpMaterialGetColor(instanceData->material);

  if (d3dDefaultCallback && !_rwOpenGLLightingEnabled &&
      0 == (flags & rxGEOMETRY_PRELIT)) {
    vertexAlphaEnabled = FALSE;
  } else {
    vertexAlphaEnabled = instanceData->vertexAlpha || (0xFF != matColor->alpha);
  }

  _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                          (void *)(intptr_t)vertexAlphaEnabled);

  emu_PCSetMaterialColor(nullptr);

  if (FALSE != _rwOpenGLLightingEnabled) {
    _rwOpenGLLightsSetMaterialProperties(instanceData->material, flags);
  } else {
    if (_rwOpenGLColorMaterialEnabled) {
      emu_glDisable(GL_COLOR_MATERIAL);
      _rwOpenGLColorMaterialEnabled = FALSE;
    }

    if (0 == (flags & rxGEOMETRY_PRELIT)) {
      emu_glColor4fv(_rwOpenGLOpaqueBlack);
    } else if (d3dDefaultCallback && (flags & rxGEOMETRY_MODULATE) &&
               0xFFFFFFFF != *(const RwUInt32 *)matColor) {
      const float color[4] = {matColor->red / 255.0f, matColor->green / 255.0f,
                              matColor->blue / 255.0f,
                              matColor->alpha / 255.0f};

      emu_PCSetMaterialColor(color);
    }
  }

  // RenderWare's spelling, rx and rp names mixed: this unit's DWARF lists
  // RpGeometryFlag only after this test (which half was rp's is unconfirmed)
  if (flags & (rxGEOMETRY_TEXTURED | rpGEOMETRYTEXTURED2)) {
    RwTexture *matTexture;

    matTexture = instanceData->material->texture;
    if (nullptr != matTexture) {
      RwRaster *matRaster;

      matRaster = RwTextureGetRaster(matTexture);

      if (matRaster->privateFlags & rwRASTERSKIPRENDER) {
        emu_PCSetMaterialColor(nullptr);
        return;
      }

      _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER,
                                      (void *)matRaster);

      _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                              (void *)RwTextureGetFilterMode(matTexture));
    } else {
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, (void *)nullptr);
    }
  } else {
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, (void *)nullptr);
  }

  instanceData->DrawStored();

  emu_PCSetMaterialColor(nullptr);
}

void _rxOpenGLDefaultAllInOneRenderCB(RwResEntry *repEntry, void *object,
                                      const RwUInt8 type,
                                      const RwUInt32 flags) {
  RxOpenGLResEntryHeader *resEntryHeader;

  RxOpenGLMeshInstanceData *instanceData;

  RwUInt16 numMeshes;

  resEntryHeader = (RxOpenGLResEntryHeader *)(repEntry + 1);

  instanceData = (RxOpenGLMeshInstanceData *)(resEntryHeader + 1);

  numMeshes = resEntryHeader->numMeshes;
  while (numMeshes--) {
    // PC: D3D9pipe.c's mesh (above); Android's body took the material's alpha
    // only
    _rxOpenGLRenderMeshPC(instanceData, flags, TRUE);

    instanceData++;
  }
}

void _rxOpenGLMeshGetNumVerticesAndMinIndex(RxVertexIndex *indices,
                                            RwUInt32 numIndices,
                                            RwUInt32 *numVertices,
                                            RwUInt32 *minIndex) {
  *numVertices = 0;

  if (minIndex)
    *minIndex = 0;

  if (numIndices > 0) {
    RwUInt32 minVertIdx;

    RwUInt32 maxVertIdx;

    minVertIdx = 0xFFFFFFFF;
    maxVertIdx = 0;

    while (numIndices--) {
      const RxVertexIndex index = *indices;

      if (minVertIdx > index)
        minVertIdx = index;

      if (maxVertIdx < index)
        maxVertIdx = index;

      indices++;
    }

    if (minIndex) {
      *numVertices = (maxVertIdx - minVertIdx) + 1;
      *minIndex = minVertIdx;
    } else {
      *numVertices = maxVertIdx + 1;
    }
  }
}

RwBool _rxOpenGLAllInOnePipelineInit(RxPipelineNode *node) {
  if (0 == openglAllInOneInitRefCount) {
    RwUInt8 texUnit;

    memset(_rwOpenGLPrimConvTbl, 0, sizeof(_rwOpenGLPrimConvTbl));
    _rwOpenGLPrimConvTbl[rwPRIMTYPELINELIST] = GL_LINES;
    _rwOpenGLPrimConvTbl[rwPRIMTYPEPOLYLINE] = GL_LINE_STRIP;
    _rwOpenGLPrimConvTbl[rwPRIMTYPETRILIST] = GL_TRIANGLES;
    _rwOpenGLPrimConvTbl[rwPRIMTYPETRISTRIP] = GL_TRIANGLE_STRIP;
    _rwOpenGLPrimConvTbl[rwPRIMTYPETRIFAN] = GL_TRIANGLE_FAN;

    if (emu_glIsEnabled(GL_VERTEX_ARRAY)) {
      _rwOpenGLVertexArrayEnabled = TRUE;
    } else {
      _rwOpenGLVertexArrayEnabled = FALSE;
    }

    if (emu_glIsEnabled(GL_NORMAL_ARRAY)) {
      _rwOpenGLNormalArrayEnabled = TRUE;
    } else {
      _rwOpenGLNormalArrayEnabled = FALSE;
    }

    if (emu_glIsEnabled(GL_COLOR_ARRAY)) {
      _rwOpenGLColorArrayEnabled = TRUE;
    } else {
      _rwOpenGLColorArrayEnabled = FALSE;
    }

    _rwOpenGLTexCoordArrayEnabled =
        (RwBool *)RwMalloc(sizeof(RwBool) * rwMAXTEXTURECOORDS,
                           rwID_WORLDPIPEMODULE | rwMEMHINTDUR_GLOBAL);

    // one texture unit (the loop's bound is unconfirmed: the DWARF only has
    // texUnit going from 0 to 1)
    for (texUnit = 0; texUnit < 1; texUnit++) {
      _rwOpenGLSetActiveTextureUnit(texUnit);
      if (emu_glIsEnabled(GL_TEXTURE_COORD_ARRAY)) {
        _rwOpenGLTexCoordArrayEnabled[texUnit] = TRUE;
      } else {
        _rwOpenGLTexCoordArrayEnabled[texUnit] = FALSE;
      }
    }

    _rwOpenGLSetActiveTextureUnit(0);
  }

  openglAllInOneInitRefCount++;

  return TRUE;
}

void _rxOpenGLAllInOnePipelineTerm(RxPipelineNode *node) {
  openglAllInOneInitRefCount--;

  if (0 == openglAllInOneInitRefCount) {
    RwUInt8 texUnit;

    if (_rwOpenGLColorMaterialEnabled) {
      emu_glDisable(GL_COLOR_MATERIAL);
      _rwOpenGLColorMaterialEnabled = FALSE;
    }

    if (_rwOpenGLLightingEnabled) {
      emu_glDisable(GL_LIGHTING);
      _rwOpenGLLightingEnabled = FALSE;
    }

    for (texUnit = 0; texUnit < 1; texUnit++) {
      if (FALSE != _rwOpenGLTexCoordArrayEnabled[texUnit]) {
        _rwOpenGLSetActiveTextureUnit(texUnit);
      }
    }

    _rwOpenGLSetActiveTextureUnit(0);

    RwFree(_rwOpenGLTexCoordArrayEnabled);
    _rwOpenGLTexCoordArrayEnabled = nullptr;
  }
}

void RxOpenGLAllInOneSetInstanceCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneInstanceCallBack instanceCB) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->instanceCB = instanceCB;
}

RxOpenGLAllInOneInstanceCallBack
RxOpenGLAllInOneGetInstanceCallBack(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  return privateData->instanceCB;
}

void RxOpenGLAllInOneSetReinstanceCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneReinstanceCallBack reinstanceCB) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->reinstanceCB = reinstanceCB;
}

RxOpenGLAllInOneReinstanceCallBack
RxOpenGLAllInOneGetReinstanceCallBack(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  return privateData->reinstanceCB;
}

void RxOpenGLAllInOneSetLightingCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneLightingCallBack lightingCB) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->lightingCB = lightingCB;
}

RxOpenGLAllInOneLightingCallBack
RxOpenGLAllInOneGetLightingCallBack(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  return privateData->lightingCB;
}

void RxOpenGLAllInOneSetRenderCallBack(
    RxPipelineNode *node, RxOpenGLAllInOneRenderCallBack renderCB) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->renderCB = renderCB;
}

RxOpenGLAllInOneRenderCallBack
RxOpenGLAllInOneGetRenderCallBack(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  return privateData->renderCB;
}

void RxOpenGLAllInOneSetInstanceDLandVA(RxPipelineNode *node,
                                        const RwBool instanceDLandVA) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->instanceDLandVA = instanceDLandVA;
}

RwBool RxOpenGLAllInOneGetInstanceDLandVA(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  return privateData->instanceDLandVA;
}

static void openglResEntryDestructor(RwResEntry *resEntry) {
  RxOpenGLResEntryHeader *resEntryHeader;

  RxOpenGLMeshInstanceData *instanceData;

  RwUInt16 numMeshes;

  resEntryHeader = (RxOpenGLResEntryHeader *)(resEntry + 1);

  instanceData = (RxOpenGLMeshInstanceData *)(resEntryHeader + 1);

  numMeshes = resEntryHeader->numMeshes;

  while (numMeshes--) {
    openglInstanceDataDestructor(instanceData);

    instanceData++;
  }
}

static void
openglInstanceDataDestructor(RxOpenGLMeshInstanceData *instanceData) {
  if (instanceData->emuArrayRef) {
    emu_ArraysDelete(instanceData->emuArrayRef);
  }

  if (nullptr != instanceData->indexData) {
    RwFree(instanceData->indexData);
    instanceData->indexData = nullptr;
  }
}
