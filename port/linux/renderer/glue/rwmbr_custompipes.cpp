// The GL ES 2 renderer's side of PC's custom pipelines (custompipes.h, #4451).
// The pipeline and its per-mesh draw are RWMBR's (Android's
// CustomBuildingPipeline.cpp and CustomCarEnvMapPipeline.cpp build theirs the
// same way, on nodeOpenGLAtomicAllInOne and the default render callback's mesh
// body); the env maps and the specular light are the emulator's PC terms
// (gl2toes2/ImplPCPipes.cpp).
#include "custompipes.h"

#include <stdlib.h>

#include "../RWMBR/SDK/driver/mbr/baintogl.h"
#include "../RWMBR/SDK/driver/mbr/barstate.h"
#include "../RWMBR/SDK/gl2toes2/emuinternal.h"
#include "../RWMBR/SDK/src/pipe/p2/p2stdcls.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/opengllights.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/openglpipe.h"

namespace {

// RWMBR's default atomic instance callback (nodeOpenGLAtomicAllInOne.cpp's
// openglDefaultAtomicInstanceCB, as Android's
// CCustomCarEnvMapPipeline::CustomPipeInstanceCB copies it), with two
// differences:
//  - a reinstance writes the whole vertex, not only what was locked: the
//  default one writes the locked parts into a
//    new, uninitialised buffer, which Android never meets (its day/night
//    buildings mix two colour tables in the shader), but PC's do: nvc locks the
//    prelit colours of PC's day/night buildings to blend them on the CPU;
//  - with texCoords1, the second texture coordinates go to the shader as
//  VAT_TexCoord1 (they follow the first in the
//    vertex)
RwBool Instance(void *object, RxOpenGLMeshInstanceData *instanceData,
                const RwBool reinstance, const RwBool texCoords1) {
  const RpAtomic *atomic = (const RpAtomic *)object;
  const RpGeometry *geometry = RpAtomicGetGeometry(atomic);
  RwInt32 numTexCoords = RpGeometryGetNumTexCoordSets(geometry);
  RpGeometryFlag geomFlags = (RpGeometryFlag)RpGeometryGetFlags(geometry);

  instanceData->vertexDesc = (RwUInt32)geomFlags;

  if (!(geometry->lockedSinceLastInst & rpGEOMETRYLOCKALL) && reinstance)
    return TRUE;

  if (RpGeometryGetFlags(geometry) & rpGEOMETRYNATIVE) {
    // PC's RpGeometry has no pre-instanced vertex buffer (as the default
    // instance callback's PC: edit)
    instanceData->vertexBufferRef = 0;
    return TRUE;
  }

  if (instanceData->emuArrayRef && reinstance)
    emu_ArraysDelete(instanceData->emuArrayRef);

  if (!reinstance) {
    instanceData->vertexStride = sizeof(RwV3d);
    if (geomFlags & rpGEOMETRYNORMALS)
      instanceData->vertexStride += sizeof(RwV3d);
    if (geomFlags & rpGEOMETRYPRELIT)
      instanceData->vertexStride += sizeof(RwRGBA);
    instanceData->vertexStride += numTexCoords
                                  << (!RwHackNoCompressedTexCoords ? 2 : 3);
    instanceData->vertexDataSize =
        instanceData->vertexStride * instanceData->numVertices;
  }

  RwUInt8 *baseVertexMem = (RwUInt8 *)malloc(instanceData->vertexDataSize);

  _rxOpenGLAllInOneAtomicInstanceVertexArray(instanceData, atomic, geometry,
                                             geomFlags, numTexCoords, FALSE,
                                             baseVertexMem, NULL, NULL);

  emu_ArraysReset();

  if (NULL != instanceData->indexData)
    emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                      instanceData->numIndices);

  emu_ArraysVertex(baseVertexMem, instanceData->vertexDataSize,
                   instanceData->numVertices, instanceData->vertexStride);

  emu_ArraysVertexAttrib(VAT_Position, 3, GL_FLOAT, GL_FALSE, 0);
  RwUInt32 curOffset = sizeof(RwV3d);

  if (geomFlags & rpGEOMETRYNORMALS) {
    emu_ArraysVertexAttrib(VAT_Normal, 3, GL_FLOAT, GL_FALSE, curOffset);
    curOffset += sizeof(RwV3d);
  }

  if (geomFlags & rpGEOMETRYPRELIT) {
    emu_ArraysVertexAttrib(VAT_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, curOffset);
    curOffset += sizeof(RwRGBA);
  }

  if (numTexCoords > 0) {
    if (RwHackNoCompressedTexCoords)
      emu_ArraysVertexAttrib(VAT_TexCoord, 2, GL_FLOAT, GL_FALSE, curOffset);
    else
      emu_ArraysVertexAttrib(VAT_TexCoord, 2, GL_UNSIGNED_SHORT, GL_FALSE,
                             curOffset);
  }

  // the second set (written uncompressed whatever RwHackNoCompressedTexCoords
  // says: see the instancing's note)
  if (texCoords1 && numTexCoords > 1 && RwHackNoCompressedTexCoords)
    emu_ArraysVertexAttrib(VAT_TexCoord1, 2, GL_FLOAT, GL_FALSE,
                           curOffset + sizeof(RwTexCoords));

  instanceData->emuArrayRef =
      emu_ArraysStore(reinstance ? GL_TRUE : GL_FALSE, GL_TRUE);

  return TRUE;
}

RwBool InstanceCB(void *object, RxOpenGLMeshInstanceData *instanceData,
                  const RwBool, const RwBool reinstance) {
  return Instance(object, instanceData, reinstance, FALSE);
}

RwBool InstanceWithTexCoords1CB(void *object,
                                RxOpenGLMeshInstanceData *instanceData,
                                const RwBool, const RwBool reinstance) {
  return Instance(object, instanceData, reinstance, TRUE);
}

RxOpenGLMeshInstanceData *GetMesh(RwResEntry *repEntry, RwInt32 mesh) {
  RxOpenGLResEntryHeader *resEntryHeader =
      (RxOpenGLResEntryHeader *)(repEntry + 1);
  return (RxOpenGLMeshInstanceData *)(resEntryHeader + 1) + mesh;
}

} // namespace

RxPipeline *PortPipeCreateAtomicPipe(RwUInt32 pluginId,
                                     PortPipeRenderCallBack renderCB,
                                     RwBool texCoords1) {
  RxPipeline *pipe = RxPipelineCreate();
  RxNodeDefinition *nodedef = RxNodeDefinitionGetOpenGLAtomicAllInOne();

  if (pipe) {
    RxLockedPipe *lpipe = RxPipelineLock(pipe);
    if (lpipe && RxLockedPipeAddFragment(lpipe, NULL, nodedef, NULL) &&
        RxLockedPipeUnlock(lpipe)) {
      RxPipelineNode *allinone =
          RxPipelineFindNodeByName(pipe, nodedef->name, NULL, NULL);

      RxOpenGLAllInOneSetInstanceCallBack(
          allinone, texCoords1 ? InstanceWithTexCoords1CB : InstanceCB);
      RxOpenGLAllInOneSetRenderCallBack(
          allinone, (RxOpenGLAllInOneRenderCallBack)renderCB);

      pipe->pluginId = pluginId;
      pipe->pluginData = pluginId;

      return pipe;
    }

    RxPipelineDestroy(pipe);
  }

  return NULL;
}

RwInt32 PortPipeGetNumMeshes(RwResEntry *repEntry) {
  return ((RxOpenGLResEntryHeader *)(repEntry + 1))->numMeshes;
}

RpMaterial *PortPipeGetMeshMaterial(RwResEntry *repEntry, RwInt32 mesh) {
  return GetMesh(repEntry, mesh)->material;
}

RwBool PortPipeGetMeshVertexAlpha(RwResEntry *repEntry, RwInt32 mesh) {
  return GetMesh(repEntry, mesh)->vertexAlpha;
}

RwBool PortPipeLightingEnabled() { return _rwOpenGLLightingEnabled; }

// PC D3D9: PC's custom pipelines' mesh (D3D9RenderPreLit/D3D9RenderNotLit after
// RwD3D9SetSurfaceProperties when lit: no material colour when unlit), RWMBR's
// mesh draw by D3D9's rules (openglpipe.cpp's _rxOpenGLRenderMeshPC)
void PortPipeDrawMesh(RwResEntry *repEntry, RwInt32 mesh, RwUInt32 flags) {
  _rxOpenGLRenderMeshPC(GetMesh(repEntry, mesh), flags, FALSE);
}

void PortPipeSetEnvMap(RwTexture *texture, RwBool fromTexCoords1,
                       const RwReal *u, const RwReal *v, const RwReal *w,
                       RwReal coefficient, RwReal diffuseWeight, RwReal blend) {
  RwRaster *raster = texture ? RwTextureGetRaster(texture) : NULL;
  RQTexture *tex = raster ? RASTEREXTFROMRASTER(raster)->tex : NULL;

  if (tex == NULL) {
    emu_PCResetEnvMap();
    return;
  }

  emu_PCSetEnvMap(tex, fromTexCoords1 ? GL_TRUE : GL_FALSE, u, v, w,
                  coefficient, diffuseWeight, blend);
}

void PortPipeResetEnvMap() { emu_PCResetEnvMap(); }

void PortPipeSetSpecular(const RwV3d *direction,
                         const RwRGBAReal *lightSpecular,
                         RwReal materialSpecular, RwReal power,
                         RwReal lightAmbient, RwReal lightDiffuse) {
  const float toLight[3] = {-direction->x, -direction->y, -direction->z};
  const float color[3] = {lightSpecular->red * materialSpecular,
                          lightSpecular->green * materialSpecular,
                          lightSpecular->blue * materialSpecular};

  emu_PCSetSpecular(toLight, color, lightAmbient, lightDiffuse, power);
}

void PortPipeResetSpecular() { emu_PCResetSpecular(); }
