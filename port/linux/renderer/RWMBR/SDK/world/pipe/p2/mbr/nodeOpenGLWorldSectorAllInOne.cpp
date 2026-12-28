#include "nodeOpenGLWorldSectorAllInOne.h"
#include "../../../../gl2toes2/emuinternal.h"
#include "../../../../src/plcore/balibtyp.h"
#include "../../../../src/plcore/baresour.h"
#include "../../../basector.h"
#include "../../../baworld.h"
#include "opengllights.h"
#include "openglpipe.h"
#include <stdlib.h>
#include <string.h>

static RwBool openglWorldSectorAllInOnePipelineInit(RxPipelineNode *node);
static RwBool openglWorldSectorAllInOneNode(RxPipelineNode *self,
                                            const RxPipelineNodeParam *params);
static RwBool openglDefaultWorldSectorInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance);
static void openglDefaultWorldSectorLightingCB(void *object);
static void openglAllInOneWorldSectorInstanceVertexArray(
    RxOpenGLMeshInstanceData *instanceData, const RpWorldSector *sector,
    RpWorldFlag worldFlags, RwInt32 numTexCoords, RwUInt8 *baseVertexMem);

RxNodeDefinition *RxNodeDefinitionGetOpenGLWorldSectorAllInOne() {
  static RwChar openglWorldSectorAllInOne_csl[] =
      "OpenGLWorldSectorAllInOne.csl";

  static RxNodeDefinition nodeOpenGLWorldSectorAllInOneCSL = {
      openglWorldSectorAllInOne_csl,
      {
          openglWorldSectorAllInOneNode,
          nullptr,
          nullptr,
          openglWorldSectorAllInOnePipelineInit,
          _rxOpenGLAllInOnePipelineTerm,
          nullptr,
          nullptr,
      },
      {
          0,
          nullptr,
          nullptr,
          0,
          nullptr,
      },
      sizeof(_rxOpenGLAllInOnePrivateData),
      rxNODEDEFCONST,
      0,
  };

  return &nodeOpenGLWorldSectorAllInOneCSL;
}

static RwBool openglWorldSectorAllInOnePipelineInit(RxPipelineNode *node) {
  _rxOpenGLAllInOnePrivateData *privateData;

  if (FALSE == _rxOpenGLAllInOnePipelineInit(node)) {
    return FALSE;
  }

  privateData = (_rxOpenGLAllInOnePrivateData *)node->privateData;

  privateData->instanceDLandVA = TRUE;

  privateData->instanceCB = openglDefaultWorldSectorInstanceCB;
  privateData->reinstanceCB = nullptr;
  privateData->lightingCB = openglDefaultWorldSectorLightingCB;
  privateData->renderCB = _rxOpenGLDefaultAllInOneRenderCB;

  return TRUE;
}

static RwBool openglWorldSectorAllInOneNode(RxPipelineNode *self,
                                            const RxPipelineNodeParam *params) {
  RpWorldSector *sector;

  RpMeshHeader *meshHeader;

  RwResEntry *resEntry;

  _rxOpenGLAllInOnePrivateData *privateData;

  sector = (RpWorldSector *)RxPipelineNodeParamGetData(params);

  if (0 == sector->numVertices) {
    return TRUE;
  }

  meshHeader = sector->mesh;

  if (0 == meshHeader->numMeshes) {
    return TRUE;
  }

  resEntry = sector->repEntry;
  if (nullptr != resEntry) {
    RxOpenGLResEntryHeader *resEntryHeader;

    resEntryHeader = (RxOpenGLResEntryHeader *)(resEntry + 1);

    if (resEntryHeader->serialNumber != meshHeader->serialNum) {
      RwResourcesFreeResEntry(resEntry);

      resEntry = nullptr;
    }
  }

  privateData = (_rxOpenGLAllInOnePrivateData *)self->privateData;

  if (nullptr != resEntry) {
    RwResourcesUseResEntry(resEntry);
  } else {
    resEntry = _rxOpenGLInstance(
        (void *)sector, (void *)sector, &(sector->repEntry), meshHeader,
        privateData->instanceDLandVA, privateData->instanceCB);
    if (nullptr == resEntry) {
      return FALSE;
    }
  }

  if (nullptr != privateData->lightingCB) {
    privateData->lightingCB((void *)sector);
  }

  if (_rwOpenGLNormalizeEnabled) {
    emu_glDisable(GL_NORMALIZE);
    _rwOpenGLNormalizeEnabled = FALSE;
  }

  if (nullptr != privateData->renderCB) {
    RwUInt32 worldFlags;

    worldFlags = RpWorldGetFlags((RpWorld *)RWSRCGLOBAL(curWorld));

    privateData->renderCB(resEntry, (void *)sector, rwSECTORATOMIC, worldFlags);
  }

  if (_rwOpenGLLightingEnabled) {
    emu_glDisable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = FALSE;
  }

  return TRUE;
}

static RwBool openglDefaultWorldSectorInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance) {
  const RpWorldSector *sector;

  RwUInt32 worldFlags;

  RwInt32 numTexCoords;

  RwUInt8 *baseVertexMem;

  sector = (const RpWorldSector *)object;

  worldFlags = RpWorldGetFlags((RpWorld *)RWSRCGLOBAL(curWorld));

  instanceData->vertexDesc = worldFlags;

  numTexCoords = 0;

  if (worldFlags & rpWORLDTEXTURED) {
    numTexCoords = 1;
  }

  if (worldFlags & rpWORLDTEXTURED2) {
    numTexCoords = 2;
  }

  emu_ArraysReset();

  // The attribute indices are RQVertexAttributeType's (0 position, 1 texture
  // coordinates, 2 normal, 3 colour), spelled as numbers: this compile unit's
  // DWARF has no RQVertexAttributeType
  emu_ArraysVertexAttrib(0, 3, GL_FLOAT, GL_FALSE, 0);
  instanceData->vertexStride = sizeof(RwV3d);

  if (worldFlags & rpWORLDNORMALS) {
    emu_ArraysVertexAttrib(2, 3, GL_FLOAT, GL_FALSE,
                           instanceData->vertexStride);
    instanceData->vertexStride += sizeof(RwV3d);
  }

  if (worldFlags & rpWORLDPRELIT) {
    // original bug: the prelit colours are written as four bytes each (RwRGBA,
    // see openglAllInOneWorldSectorInstanceVertexArray) but described as four
    // floats; the atomic pipeline says GL_UNSIGNED_BYTE
    emu_ArraysVertexAttrib(3, 4, GL_FLOAT, GL_TRUE, instanceData->vertexStride);
    instanceData->vertexStride += sizeof(RwRGBA);
  }

  if (numTexCoords) {
    emu_ArraysVertexAttrib(1, 2, GL_FLOAT, GL_FALSE,
                           instanceData->vertexStride);
  }

  instanceData->vertexStride += sizeof(RwTexCoords) * numTexCoords;

  instanceData->vertexDataSize =
      instanceData->numVertices * instanceData->vertexStride;

  baseVertexMem = (RwUInt8 *)malloc(instanceData->vertexDataSize);

  openglAllInOneWorldSectorInstanceVertexArray(instanceData, sector,
                                               (RpWorldFlag)worldFlags,
                                               numTexCoords, baseVertexMem);

  if (nullptr != instanceData->indexData) {
    emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                      instanceData->numIndices);
  }

  emu_ArraysVertex(baseVertexMem, instanceData->vertexDataSize,
                   instanceData->numVertices, instanceData->vertexStride);
  instanceData->emuArrayRef = emu_ArraysStore(GL_FALSE, GL_TRUE);

  return TRUE;
}

static void openglDefaultWorldSectorLightingCB(void *object) {
  RwUInt32 worldFlags;

  worldFlags = RpWorldGetFlags((RpWorld *)RWSRCGLOBAL(curWorld));

  if (worldFlags & rpWORLDLIGHT) {
    RpWorldSector *sector;

    RwBool lightingEnabled = FALSE;

    RwLLLink *curLight;

    RwLLLink *endLight;

    sector = (RpWorldSector *)object;

    lightingEnabled = _rwOpenGLLightsGlobalLightsEnable(rpLIGHTLIGHTWORLD);

    RWSRCGLOBAL(lightFrame)++;

    curLight = rwLinkListGetFirstLLLink(&sector->lightsInWorldSector);
    endLight = rwLinkListGetTerminator(&sector->lightsInWorldSector);

    while (curLight != endLight) {
      RpLightTie *lightTie;

      lightTie = rwLLLinkGetData(curLight, RpLightTie, lightInWorldSector);

      if ((nullptr != lightTie->light) &&
          rwObjectTestFlags(lightTie->light, rpLIGHTLIGHTWORLD)) {
        lightingEnabled |= _rwOpenGLLightsLocalLightEnable(lightTie->light);
      }

      curLight = rwLLLinkGetNext(curLight);
    }

    _rwOpenGLLightsEnable(lightingEnabled);
  } else {
    _rwOpenGLLightsEnable(FALSE);
  }
}

static void openglAllInOneWorldSectorInstanceVertexArray(
    RxOpenGLMeshInstanceData *instanceData, const RpWorldSector *sector,
    RpWorldFlag worldFlags, RwInt32 numTexCoords, RwUInt8 *baseVertexMem) {
  RwUInt32 offset;

  {
    const RwV3d *position;

    RwUInt8 *vertexData;

    RwUInt32 numVertices;

    position = (const RwV3d *)(sector->vertices + instanceData->minVertexIdx);

    vertexData = baseVertexMem;

    numVertices = instanceData->numVertices;

    while (numVertices--) {
      *((RwV3d *)vertexData) = *position;

      vertexData += instanceData->vertexStride;

      position++;
    }

    offset = sizeof(RwV3d);
  }

  if (worldFlags & rpWORLDNORMALS) {
    const RpVertexNormal *normal;

    RwUInt8 *vertexData;

    RwUInt32 numVertices;

    normal =
        (const RpVertexNormal *)(sector->normals + instanceData->minVertexIdx);

    vertexData = baseVertexMem + offset;

    numVertices = instanceData->numVertices;

    while (numVertices--) {
      // inside the buffer, numVertices * vertexStride
      // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
      ((RwV3d *)vertexData)->x = normal->x * (1.0f / 128.0f);
      ((RwV3d *)vertexData)->y = normal->y * (1.0f / 128.0f);
      ((RwV3d *)vertexData)->z = normal->z * (1.0f / 128.0f);

      vertexData += instanceData->vertexStride;

      normal++;
    }

    offset += sizeof(RwV3d);
  }

  if (worldFlags & rpWORLDPRELIT) {
    const RwRGBA *color;

    const RwRGBA *materialColor;

    RwUInt8 *vertexData;

    RwUInt32 numVertices;

    RwUInt8 alpha = 0xFF;

    color = (const RwRGBA *)(sector->preLitLum + instanceData->minVertexIdx);

    vertexData = baseVertexMem + offset;

    numVertices = instanceData->numVertices;

    if ((worldFlags & rpWORLDMODULATEMATERIALCOLOR) &&
        (0xFFFFFFFF != *((const RwUInt32 *)&instanceData->material->color))) {
      materialColor = &instanceData->material->color;

      while (numVertices--) {
        // inside the buffer, numVertices * vertexStride
        // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
        *((RwUInt32 *)vertexData) =
            (((color->alpha * (materialColor->alpha + 1)) & 0xFF00) << 16) |
            (((color->blue * (materialColor->blue + 1)) & 0xFF00) << 8) |
            ((color->green * (materialColor->green + 1)) & 0xFF00) |
            (((color->red * (materialColor->red + 1)) & 0xFF00) >> 8);

        alpha &= color->alpha;

        vertexData += instanceData->vertexStride;

        color++;
      }
    } else {
      while (numVertices--) {
        // inside the buffer, numVertices * vertexStride
        // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
        *((RwUInt32 *)vertexData) = *((const RwUInt32 *)color);

        alpha &= color->alpha;

        vertexData += instanceData->vertexStride;

        color++;
      }
    }

    instanceData->vertexAlpha = (0xFF != alpha);

    offset += sizeof(RwRGBA);
  } else {
    instanceData->vertexAlpha = FALSE;
  }

  if (numTexCoords) {
    RwInt32 idx;

    for (idx = 0; idx < numTexCoords; idx++) {
      const RwTexCoords *texCoord;

      RwUInt8 *vertexData;

      RwUInt32 numVertices;

      texCoord = (const RwTexCoords *)(sector->texCoords[idx] +
                                       instanceData->minVertexIdx);

      vertexData = baseVertexMem + offset;

      numVertices = instanceData->numVertices;

      while (numVertices--) {
        *((RwTexCoords *)vertexData) = *texCoord;

        texCoord++;

        vertexData += instanceData->vertexStride;
      }

      offset += sizeof(RwTexCoords);
    }
  }
}
