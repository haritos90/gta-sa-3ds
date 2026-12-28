#include "effectPipesMBR.h"
#include "../../../driver/mbr/baintogl.h"
#include "../../../driver/mbr/barstate.h"
#include "../../../gl2toes2/emuinternal.h"
#include "../../../gl2toes2/stubbedgl.h"
#include "../../../src/bacamera.h"
#include "../../../src/pipe/p2/p2core.h"
#include "../../../src/pipe/p2/p2define.h"
#include "../../../src/pipe/p2/p2stdcls.h"
#include "../../../src/plcore/balibtyp.h"
#include "../../../world/baclump.h"
#include "../../../world/basector.h"
#include "../../../world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"
#include "../../../world/pipe/p2/mbr/nodeOpenGLWorldSectorAllInOne.h"
#include "../../../world/pipe/p2/mbr/opengllights.h"
#include "../effectPipes.h"
#include "../rpmatfx.h"
#include "matfxplatform.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// OpenGL constant the emulation takes (not in stubbedgl.h yet; barstate.cpp's)
#ifndef GL_BLEND
#define GL_BLEND 0x0BE2
#endif

// PC: no GetMobileEffectSetting or _rwOpenGLApplyRwMatrix (Android's env map
// setting and GL_TEXTURE matrix): the environment map is PC's D3D9 one
// (openglMatFXApplyEnvMapPC)

// PC: rwID_MATERIALEFFECTSPLUGIN is the SDK's (rpcriter.h)

static RxPipeline *openglMatFXAtomicPipeline;
static RxPipeline *openglMatFXWorldSectorPipeline;

// PC D3D9: the object the render callback draws and its type (rpATOMIC or
// rwSECTORATOMIC), for the effects that need the atomic's own data: the bump
// map's perturbed coordinates (from its geometry) and D3D9's stage 1 (the
// second texture coordinates, which only openglMatFXAtomicInstanceCB adds)
static void *openglMatFXObject;
static RwUInt8 openglMatFXObjectType;
static RxOpenGLAllInOneInstanceCallBack openglMatFXDefaultAtomicInstanceCB;

_rpMatFXOpenGLEnvMapRenderCB _rpMatFXOpenGLEnvMapRender;
_rpMatFXOpenGLBumpMapRenderCB _rpMatFXOpenGLBumpMapRender;
_rpMatFXOpenGLDualRenderCB _rpMatFXOpenGLDualRender;
_rpMatFXOpenGLUVAnimRenderCB _rpMatFXOpenGLUVAnimRender;

static RxPipeline *openglMatFXWorldSectorPipelineCreate();
static void openglMatFXEnvMapRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                      RwTexture *baseTexture,
                                      const RwUInt32 flags,
                                      const void *envMapDataVoid);
static void openglMatFXBumpMapRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                       RwTexture *baseTexture,
                                       const RwUInt32 flags,
                                       const void *bumpMapDataVoid,
                                       const void *envMapDataVoid);
static void openglMatFXDualRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                    RwTexture *baseTexture,
                                    const RwUInt32 flags,
                                    const void *dualDataVoid);
static void openglUVAnimRender(RxOpenGLMeshInstanceData *instanceData,
                               RwTexture *baseTexture, const RwUInt32 flags,
                               const void *uvanimDataVoid);

RwBool _rpMatFXPipelinesCreate() {
  openglMatFXAtomicPipeline = _rpMatFXOpenGLAtomicPipelineCreate();
  openglMatFXWorldSectorPipeline = openglMatFXWorldSectorPipelineCreate();

  _rpMatFXOpenGLEnvMapRender = openglMatFXEnvMapRenderMP;
  _rpMatFXOpenGLBumpMapRender = openglMatFXBumpMapRenderMP;
  _rpMatFXOpenGLDualRender = openglMatFXDualRenderMP;
  _rpMatFXOpenGLUVAnimRender = openglUVAnimRender;

  return TRUE;
}

RwBool _rpMatFXPipelinesDestroy() {
  if (openglMatFXWorldSectorPipeline) {
    _rxPipelineDestroy(openglMatFXWorldSectorPipeline);
    openglMatFXWorldSectorPipeline = nullptr;
  }

  if (openglMatFXAtomicPipeline) {
    _rxPipelineDestroy(openglMatFXAtomicPipeline);
    openglMatFXAtomicPipeline = nullptr;
  }

  return TRUE;
}

RpAtomic *_rpMatFXPipelineAtomicSetup(RpAtomic *atomic) {
  RpAtomicSetPipeline(atomic, openglMatFXAtomicPipeline);

  return atomic;
}

RpWorldSector *_rpMatFXPipelineWorldSectorSetup(RpWorldSector *worldSector) {
  worldSector->pipeline = openglMatFXWorldSectorPipeline;

  return worldSector;
}

RwTexture *_rpMatFXSetupBumpMapTexture(const RwTexture *baseTexture,
                                       const RwTexture *effectTexture) {
  RwTexture *texture;

  texture = _rpMatFXTextureMaskCreate(baseTexture, effectTexture);

  return texture;
}

RwBool _rpMatFXSetupDualRenderState(MatFXDualData *dualData,
                                    RwRenderState nState) {
  return TRUE;
}

RxPipeline *RpMatFXGetOpenGLPipeline(RpMatFXOpenGLPipeline openglPipeline) {
  RxPipeline *pipeline;

  switch (openglPipeline) {
  case rpMATFXOPENGLATOMICPIPELINE:
    pipeline = openglMatFXAtomicPipeline;
    break;

  case rpMATFXOPENGLWORLDSECTORPIPELINE:
    pipeline = openglMatFXWorldSectorPipeline;
    break;

  default:
    pipeline = nullptr;
    break;
  }

  return pipeline;
}

void _rpMatFXOpenGLAllInOneRenderCB(RwResEntry *repEntry, void *object,
                                    const RwUInt8 type, const RwUInt32 flags) {
  RxOpenGLResEntryHeader *resEntryHeader;
  RxOpenGLMeshInstanceData *instanceData;
  RwUInt16 numMeshes;

  // PC D3D9: _rwD3D9AtomicMatFXRenderCallback's (effectPipesD3D9.c): unlit and
  // not prelit, every mesh is drawn black and opaque (D3DTA_TFACTOR 0xff000000)
  // with no texture and no effect (_rpMatFXD3D9AtomicMatFXRenderBlack)
  const RwBool forceBlack =
      !_rwOpenGLLightingEnabled && !(flags & rxGEOMETRY_PRELIT);

  openglMatFXObject = object;
  openglMatFXObjectType = type;

  resEntryHeader = (RxOpenGLResEntryHeader *)(repEntry + 1);
  instanceData = (RxOpenGLMeshInstanceData *)(resEntryHeader + 1);
  numMeshes = resEntryHeader->numMeshes;

  while (numMeshes--) {
    const RwRGBA *matColor = RpMaterialGetColor(instanceData->material);
    const rpMatFXMaterialData *matfxData;
    RpMatFXMaterialFlags effectType;

    // PC D3D9: a material alpha of 0 is drawn (D3D9's blending and alpha test
    // take it away; Android's skipped the mesh), and matfx takes no material
    // colour unlit (no TFACTOR in its stages, unlike D3D9pipe.c's)
    emu_PCSetMaterialColor(nullptr);
    if (instanceData->vertexAlpha || 0xFF != matColor->alpha) {
      _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    } else {
      _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    }

    if (_rwOpenGLLightingEnabled) {
      _rwOpenGLLightsSetMaterialProperties(instanceData->material, flags);
    } else {
      if (_rwOpenGLColorMaterialEnabled) {
        emu_glDisable(GL_COLOR_MATERIAL);
        _rwOpenGLColorMaterialEnabled = FALSE;
      }

      // rx's name, as in RenderWare's other render callbacks: this unit's DWARF
      // has RxGeometryFlag here, not RpGeometryFlag
      if (!(flags & rxGEOMETRY_PRELIT)) {
        emu_glColor4fv(_rwOpenGLOpaqueBlack);
      }
    }

    if (forceBlack) {
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
      instanceData->DrawStored();
      instanceData++;
      continue;
    }

    matfxData = *MATFXMATERIALGETDATA(instanceData->material);

    if (!matfxData) {
      effectType = rpMATFXEFFECTNULL;
    } else {
      effectType = matfxData->flags;
    }

    switch (effectType) {
    case rpMATFXEFFECTBUMPMAP: {
      const MatFXBumpMapData *bumpMapData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.bumpMap;

      _rpMatFXOpenGLBumpMapRender(instanceData, instanceData->material->texture,
                                  flags, bumpMapData, nullptr);
      break;
    }

    case rpMATFXEFFECTENVMAP: {
      const MatFXEnvMapData *envMapData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.envMap;

      _rpMatFXOpenGLEnvMapRender(instanceData, instanceData->material->texture,
                                 flags, envMapData);
      break;
    }

    case rpMATFXEFFECTBUMPENVMAP: {
      const MatFXEnvMapData *envMapData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpTHIRDPASS]
               .data.envMap;
      const MatFXBumpMapData *bumpMapData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.bumpMap;

      _rpMatFXOpenGLBumpMapRender(instanceData, instanceData->material->texture,
                                  flags, bumpMapData, envMapData);
      break;
    }

    case rpMATFXEFFECTDUAL: {
      const MatFXDualData *dualData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.dual;

      _rpMatFXOpenGLDualRender(instanceData, instanceData->material->texture,
                               flags, dualData);
      break;
    }

    // PC D3D9: the dual pass with the third pass's texture over the base
    // texture through its UV transform
    // (_rpMatFXD3D9AtomicMatFXDualPassRender: the base transform here, the dual
    // one in openglMatFXDualRenderMP); Android's fell to the default render
    case rpMATFXEFFECTDUALUVTRANSFORM: {
      const MatFXUVAnimData *uvanimData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.uvAnim;
      const MatFXDualData *dualData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpTHIRDPASS]
               .data.dual;
      const RwBool baseTransform = uvanimData->baseTransform &&
                                   !rwMatrixTestFlags(uvanimData->baseTransform,
                                                      rwMATRIXINTERNALIDENTITY);

      if (baseTransform) {
        emu_SetTextureMatrixEnabled((float *)uvanimData->baseTransform, TRUE);
      }
      _rpMatFXOpenGLDualRender(instanceData, instanceData->material->texture,
                               flags, dualData);
      if (baseTransform) {
        emu_SetTextureMatrixEnabled(nullptr, FALSE);
      }
      break;
    }

    case rpMATFXEFFECTUVTRANSFORM: {
      const MatFXUVAnimData *uvanimData =
          &(*MATFXMATERIALGETDATA(instanceData->material))
               ->data[rpSECONDPASS]
               .data.uvAnim;

      _rpMatFXOpenGLUVAnimRender(instanceData, instanceData->material->texture,
                                 flags, uvanimData);
      break;
    }

    default:
      _rpMatFXOpenGLDefaultRender(instanceData, instanceData->material->texture,
                                  flags);
      break;
    }

    instanceData++;
  }
}

// PC D3D9: RWMBR's atomic instance, with the texture coordinates D3D9's stage 1
// reads as VAT_TexCoord1: the second set where the geometry has one
// (D3DTSS_TEXCOORDINDEX 1), else the first (the dual pass sets index 0 without
// rxGEOMETRY_TEXTURED2). The sets follow the position, normal and colour in
// each vertex, uncompressed with RwHackNoCompressedTexCoords (set by default);
// shaders without a stage 1 don't read it
static RwBool openglMatFXAtomicInstanceCB(
    void *object, RxOpenGLMeshInstanceData *instanceData,
    const RwBool instanceDLandVA, const RwBool reinstance) {
  const RpGeometry *geometry = RpAtomicGetGeometry((RpAtomic *)object);
  const RwInt32 numTexCoords = RpGeometryGetNumTexCoordSets(geometry);
  const RwUInt32 geomFlags = RpGeometryGetFlags(geometry);
  RwUInt32 offset = sizeof(RwV3d);

  if (!openglMatFXDefaultAtomicInstanceCB(object, instanceData, instanceDLandVA,
                                          reinstance)) {
    return FALSE;
  }

  if (!instanceData->emuArrayRef || numTexCoords < 1 ||
      !RwHackNoCompressedTexCoords) {
    return TRUE;
  }

  if (geomFlags & rpGEOMETRYNORMALS) {
    offset += sizeof(RwV3d);
  }
  if (geomFlags & rpGEOMETRYPRELIT) {
    offset += sizeof(RwRGBA);
  }
  if (numTexCoords > 1) {
    offset += sizeof(RwTexCoords);
  }

  emu_ArraysStoredAttrib(instanceData->emuArrayRef, VAT_TexCoord1, 2, GL_FLOAT,
                         GL_FALSE, offset);

  return TRUE;
}

RxPipeline *_rpMatFXOpenGLAtomicPipelineCreate() {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();

  if (pipe) {
    RxLockedPipe *lockedPipe;

    pipe->pluginId = rwID_MATERIALEFFECTSPLUGIN;

    lockedPipe = RxPipelineLock(pipe);

    if (lockedPipe) {
      RxNodeDefinition *allinoneNodeDef =
          RxNodeDefinitionGetOpenGLAtomicAllInOne();
      RxPipelineNode *allinonePipeNode;

      lockedPipe =
          RxLockedPipeAddFragment(lockedPipe, nullptr, allinoneNodeDef, NULL);
      lockedPipe = RxLockedPipeUnlock(lockedPipe);

      allinonePipeNode = RxPipelineFindNodeByName(pipe, allinoneNodeDef->name,
                                                  nullptr, nullptr);

      RxOpenGLAllInOneSetRenderCallBack(allinonePipeNode,
                                        _rpMatFXOpenGLAllInOneRenderCB);
      RxOpenGLAllInOneSetInstanceDLandVA(allinonePipeNode, TRUE);

      // PC D3D9: the second texture coordinates for stage 1
      // (openglMatFXAtomicInstanceCB)
      openglMatFXDefaultAtomicInstanceCB =
          RxOpenGLAllInOneGetInstanceCallBack(allinonePipeNode);
      RxOpenGLAllInOneSetInstanceCallBack(allinonePipeNode,
                                          openglMatFXAtomicInstanceCB);

      return pipe;
    }

    _rxPipelineDestroy(pipe);
  }

  return nullptr;
}

void _rpMatFXOpenGLDefaultRender(RxOpenGLMeshInstanceData *instanceData,
                                 RwTexture *baseTexture, const RwUInt32 flags) {
  if (flags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) {
    if (baseTexture) {
      RwRaster *baseRaster = RwTextureGetRaster(baseTexture);

      _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER,
                                      (void *)baseRaster);
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                              (void *)RwTextureGetFilterMode(baseTexture));
    } else {
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
    }
  } else {
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
  }

  instanceData->DrawStored();
}

static RxPipeline *openglMatFXWorldSectorPipelineCreate() {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();

  if (pipe) {
    RxLockedPipe *lockedPipe;

    pipe->pluginId = rwID_MATERIALEFFECTSPLUGIN;

    lockedPipe = RxPipelineLock(pipe);

    if (lockedPipe) {
      RxNodeDefinition *allinoneNodeDef;
      RxPipelineNode *allinonePipeNode;

      lockedPipe = RxLockedPipeAddFragment(
          lockedPipe, nullptr, RxNodeDefinitionGetOpenGLWorldSectorAllInOne(),
          NULL);
      lockedPipe = RxLockedPipeUnlock(lockedPipe);

      allinoneNodeDef = RxNodeDefinitionGetOpenGLWorldSectorAllInOne();
      allinonePipeNode = RxPipelineFindNodeByName(pipe, allinoneNodeDef->name,
                                                  nullptr, nullptr);

      RxOpenGLAllInOneSetRenderCallBack(allinonePipeNode,
                                        _rpMatFXOpenGLAllInOneRenderCB);
      RxOpenGLAllInOneSetInstanceDLandVA(allinonePipeNode, TRUE);

      return pipe;
    }

    _rxPipelineDestroy(pipe);
  }

  return nullptr;
}

// PC D3D9: what _rwD3D9TextureHasAlpha (d3d9raster.c) answers: the raster's
// alpha as D3D9's raster extension has it (rasExt->alpha, as barstate.cpp's
// _rwGLHandleBlend reads it)
static RwBool openglMatFXTextureHasAlpha(RwTexture *texture) {
  RwRaster *raster = texture ? RwTextureGetRaster(texture) : nullptr;

  return raster && RASTEREXTFROMRASTER(raster)->alpha;
}

// PC D3D9: effectPipesD3D9.c's ApplyEnvMapTextureMatrix and its stage-1 pass
// (_rpMatFXD3D9AtomicMatFXEnvRender): the map at D3D9's camera-space normal
// (D3DTSS_TCI_CAMERASPACENORMAL) through the texture transform, which with the
// map's own frame is the inverse of the frame's LTM times the camera's with
// `right` negated, then the half-scale-and-offset matrix. That's the emulator's
// texture stage 1 of PC's custom pipelines (gl2toes2/ImplPCPipes.cpp), whose
// rows are the transform's columns, combined by op (EmuPCStageOp) with the
// coefficient. Android's set a GL_TEXTURE matrix the ES 2 shaders don't read.
// PC has no cube rasters on this driver, so its cube map arm isn't here
static RwBool openglMatFXApplyEnvMapPC(const MatFXEnvMapData *envMapData,
                                       int op, float coefficient) {
  static const RwMatrix texMat = {
      {0.5f, 0.0f, 0.0f}, 0, {0.0f, -0.5f, 0.0f}, 0,
      {0.0f, 0.0f, 1.0f}, 0, {0.5f, 0.5f, 0.0f},  0};

  RwRaster *envMapRaster = RwTextureGetRaster(envMapData->texture);
  RQTexture *tex = RASTEREXTFROMRASTER(envMapRaster)->tex;
  RwMatrix result;
  const RwMatrix *transform = &texMat;

  if (tex == nullptr) {
    return FALSE;
  }

  if (envMapData->frame) {
    const RwMatrix *camMtx =
        RwFrameGetLTM(RwCameraGetFrame(RwCameraGetCurrentCamera()));
    const RwMatrix *envMtx = RwFrameGetLTM(envMapData->frame);
    RwMatrix invMtx;
    RwMatrix tmpMtx;

    RwMatrixInvert(&invMtx, envMtx);
    RwMatrixMultiply(&tmpMtx, &invMtx, camMtx);

    RwV3dNegate(&tmpMtx.right, &tmpMtx.right);

    tmpMtx.flags = 0;

    tmpMtx.pos.x = 0.0f;
    tmpMtx.pos.y = 0.0f;
    tmpMtx.pos.z = 0.0f;

    RwMatrixMultiply(&result, &tmpMtx, &texMat);
    transform = &result;
  }

  // a D3DMATRIX's rows are the RwMatrix's vectors (with the pads as the fourth
  // column); D3DTTFF_COUNT2: u and v only
  {
    const float u[4] = {transform->right.x, transform->up.x, transform->at.x,
                        transform->pos.x};
    const float v[4] = {transform->right.y, transform->up.y, transform->at.y,
                        transform->pos.y};
    const float w[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    emu_PCSetEnvMap(tex, GL_FALSE, u, v, w, coefficient, 0.0f, 0.0f);
    emu_PCSetStageOp(op);
  }

  return TRUE;
}

// PC D3D9: a texture in D3D9's stage 1 at the second texture coordinates
// (D3DTSS_TEXCOORDINDEX: the attribute openglMatFXAtomicInstanceCB adds,
// VAT_TexCoord1), through a UV animation's matrix as ApplyAnimTextureMatrix
// sets it (D3DTTFF_COUNT2 on (u, v, 1): right.x u + up.x v + pos.x, right.y u +
// up.y v + pos.y), combined by op
static RwBool openglMatFXSetStage1(RwTexture *texture,
                                   const RwMatrix *transform, int op,
                                   float diffuseWeight) {
  RwRaster *raster = texture ? RwTextureGetRaster(texture) : nullptr;
  RQTexture *tex = raster ? RASTEREXTFROMRASTER(raster)->tex : nullptr;
  float u[4] = {1.0f, 0.0f, 0.0f, 0.0f};
  float v[4] = {0.0f, 1.0f, 0.0f, 0.0f};
  const float w[4] = {0.0f, 0.0f, 0.0f, 1.0f};

  if (tex == nullptr) {
    return FALSE;
  }

  if (transform && !rwMatrixTestFlags(transform, rwMATRIXINTERNALIDENTITY)) {
    u[0] = transform->right.x;
    u[1] = transform->up.x;
    u[2] = transform->pos.x;
    v[0] = transform->right.y;
    v[1] = transform->up.y;
    v[2] = transform->pos.y;
  }

  emu_PCSetEnvMap(tex, GL_TRUE, u, v, w, 0.0f, diffuseWeight, 0.0f);
  emu_PCSetStageOp(op);

  return TRUE;
}

// PC D3D9: the environment map's blended pass
// (_rpMatFXD3D9AtomicMatFXEnvRender's last block, and its whole pass for a bump
// map without the bump and env pixel shader): the map over what's drawn at
// SRCALPHA/ONE, its colour times the shinyness (D3DTOP_MODULATE with TFACTOR,
// or SELECTARG1 at 255: the same) and its own alpha (ALPHAOP SELECTARG1), no
// lighting, no depth write, black fog. The map is the emulator's stage 1
// (EMU_PCSTAGE_ENVMAPPASS replaces stage 0's result, as the pass's stage 0 has
// nothing but the map); no base texture is drawn
static void openglMatFXEnvMapBlendedPass(RxOpenGLMeshInstanceData *instanceData,
                                         const MatFXEnvMapData *envMapData,
                                         RwUInt32 shinyness) {
  RwBool vertexAlphaEnabled;
  RwBlendFunction srcBlend;
  RwBlendFunction destBlend;
  RwBool zWriteEnabled;
  RwBool fogEnabled;
  RwRGBA fogColor;

  if (!openglMatFXApplyEnvMapPC(envMapData, EMU_PCSTAGE_ENVMAPPASS,
                                shinyness / 255.0f)) {
    return;
  }

  _rwOpenGLGetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                          (void *)&vertexAlphaEnabled);
  _rwOpenGLGetRenderState(rwRENDERSTATESRCBLEND, (void *)&srcBlend);
  _rwOpenGLGetRenderState(rwRENDERSTATEDESTBLEND, (void *)&destBlend);
  _rwOpenGLGetRenderState(rwRENDERSTATEZWRITEENABLE, (void *)&zWriteEnabled);
  _rwOpenGLGetRenderState(rwRENDERSTATEFOGENABLE, (void *)&fogEnabled);
  _rwOpenGLGetRenderState(rwRENDERSTATEFOGCOLOR, (void *)&fogColor);

  _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
  _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  _rwOpenGLSetRenderState(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
  _rwOpenGLSetRenderState(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
  _rwOpenGLSetRenderState(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  if (fogEnabled) {
    _rwOpenGLSetRenderState(rwRENDERSTATEFOGCOLOR, (void *)nullptr);
  }

  instanceData->DrawStored();

  if (fogEnabled) {
    _rwOpenGLSetRenderState(
        rwRENDERSTATEFOGCOLOR,
        (void *)(u_native)RWRGBALONG(fogColor.red, fogColor.green,
                                     fogColor.blue, fogColor.alpha));
  }
  _rwOpenGLSetRenderState(rwRENDERSTATEZWRITEENABLE,
                          (void *)(intptr_t)zWriteEnabled);
  _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                          (void *)(intptr_t)vertexAlphaEnabled);
  _rwOpenGLSetRenderState(rwRENDERSTATESRCBLEND, (void *)srcBlend);
  _rwOpenGLSetRenderState(rwRENDERSTATEDESTBLEND, (void *)destBlend);

  emu_PCResetEnvMap();
}

static void openglMatFXEnvMapRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                      RwTexture *baseTexture,
                                      const RwUInt32 flags,
                                      const void *envMapDataVoid) {
  const MatFXEnvMapData *envMapData = (const MatFXEnvMapData *)envMapDataVoid;
  RwTexture *envMapTexture = envMapData->texture;
  const RwUInt32 shinyness =
      (RwUInt8)RwFastRealToUInt32(envMapData->coef * 255.0f);
  RwBool useBaseTexture;

  // PC: as PC's _rpMatFXD3D9AtomicMatFXEnvRender, no pass for a shinyness that
  // rounds to 0 or a texture with no raster (was `if (envMapTexture)`)
  if (!envMapTexture || !RwTextureGetRaster(envMapTexture) || !shinyness) {
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
    return;
  }

  useBaseTexture =
      (flags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) && baseTexture;

  // PC D3D9: one pass where the frame buffer's alpha is to be used, or the mesh
  // is opaque (no vertex alpha, a material alpha of 255, no base texture or one
  // without alpha): a map with alpha through dwEnvMapPixelShader
  // (dwEnvMapNoBaseTexturePixelShader without a base texture), the map times
  // its alpha times the coefficient (the shader's c0) added to the base pass; a
  // map without, the map times the shinyness added in stage 1
  // (D3DTOP_MULTIPLYADD with TFACTOR; D3DTOP_ADD at 255: the same sum)
  if (envMapData->useFrameBufferAlpha ||
      (!instanceData->vertexAlpha &&
       RpMaterialGetColor(instanceData->material)->alpha == 0xFF &&
       (!useBaseTexture || !openglMatFXTextureHasAlpha(baseTexture)))) {
    const RwBool pixelShader = openglMatFXTextureHasAlpha(envMapTexture);

    if (openglMatFXApplyEnvMapPC(
            envMapData,
            pixelShader ? EMU_PCSTAGE_ENVMAPALPHA : EMU_PCSTAGE_ENVMAP,
            pixelShader ? envMapData->coef : shinyness / 255.0f)) {
      // _rpMatFXOpenGLDefaultRender's body, spelled out (the original's line
      // table and its matRaster local)
      if (flags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) {
        if (baseTexture) {
          RwRaster *matRaster;

          matRaster = RwTextureGetRaster(baseTexture);

          _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER,
                                          (void *)matRaster);

          _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                                  (void *)RwTextureGetFilterMode(baseTexture));
        } else {
          _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
        }
      } else {
        _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
      }

      instanceData->DrawStored();

      emu_PCResetEnvMap();
      return;
    }
  }

  // PC D3D9: else the base pass alone, then the map blended over it
  _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
  openglMatFXEnvMapBlendedPass(instanceData, envMapData, shinyness);
}

// PC D3D9: CalculatePerturbedUVs's light (effectPipesD3D9.c): in object space,
// the bump map's frame's (the camera's without one) first light's direction for
// a directional or spot light, or else the frame's position
static void openglMatFXBumpLight(const MatFXBumpMapData *bumpMapData,
                                 const RwMatrix *worldMatrix, RwV3d *lightPos,
                                 RwBool *directional) {
  RwFrame *frame = bumpMapData->frame;
  RwMatrix invWorldMatrix;
  RpLight *light = nullptr;
  const RwLLLink *cur;
  const RwLLLink *end;

  if (frame == nullptr) {
    frame = RwCameraGetFrame(RwCameraGetCurrentCamera());
  }

  RwMatrixInvert(&invWorldMatrix, worldMatrix);

  cur = rwLinkListGetFirstLLLink(&frame->objectList);
  end = rwLinkListGetTerminator(&frame->objectList);
  while (cur != end) {
    RwObject *object =
        (RwObject *)rwLLLinkGetData(cur, RwObjectHasFrame, lFrame);

    if (RwObjectGetType(object) == rpLIGHT) {
      light = (RpLight *)object;
      break;
    }

    cur = rwLLLinkGetNext(cur);
  }

  *directional =
      light != nullptr && (RpLightGetType(light) == rpLIGHTDIRECTIONAL ||
                           RpLightGetType(light) == rpLIGHTSPOT ||
                           RpLightGetType(light) == rpLIGHTSPOTSOFT);
  if (*directional) {
    RwV3d direction;

    RwV3dNegate(&direction, RwMatrixGetAt(RwFrameGetLTM(frame)));
    RwV3dTransformVector(lightPos, &direction, &invWorldMatrix);
  } else {
    RwV3dTransformPoint(lightPos, RwMatrixGetPos(RwFrameGetLTM(frame)),
                        &invWorldMatrix);
  }
}

// PC D3D9: the bump map's vertices (CalculatePerturbedUVs's
// _rpMatFXD3D9BumpVertex): the mesh's position, normal, colour and texture
// coordinates, and the coordinates shifted towards the light as the second set.
// RWMBR's instance has no tangents, so it's the original's triangle arm: each
// vertex's tangent from the first triangle it's in, its offset along the
// tangent and binormal by the bump map's coefficient over its width. The
// light's vector at the vertex: from the vertex to the light's position
// (CALCULATEBUMPEDVERTEX's, whose RwV3dSub takes a direction as a point too)
struct openglMatFXBumpVertex {
  RwV3d pos;
  RwV3d normal;
  RwRGBA color;
  RwTexCoords texCoords0;
  RwTexCoords texCoords1;
};

static openglMatFXBumpVertex *
openglMatFXCalcBumpUVs(RxOpenGLMeshInstanceData *instanceData,
                       const RpAtomic *atomic,
                       const MatFXBumpMapData *bumpMapData) {
  static openglMatFXBumpVertex *vertices = nullptr;
  static RwUInt32 numAllocated = 0;
  const RpGeometry *geometry = RpAtomicGetGeometry(atomic);
  const RwUInt32 numVerts = instanceData->numVertices;
  const RwUInt32 first = instanceData->minVertexIdx;
  const RwV3d *positions = geometry->morphTarget[0].verts;
  const RwV3d *normals = geometry->morphTarget[0].normals;
  const RwTexCoords *texCoords = geometry->texCoords[0];
  const RwReal factor = bumpMapData->coef * bumpMapData->invBumpWidth;
  RwV3d lightPos;
  RwBool directional;
  RwUInt8 *processed;
  RwUInt32 numIndex;
  RwUInt32 i;

  if (!positions || !texCoords || !instanceData->indexData) {
    return nullptr;
  }

  if (numVerts > numAllocated) {
    free(vertices);
    vertices = (openglMatFXBumpVertex *)malloc(numVerts *
                                               sizeof(openglMatFXBumpVertex));
    numAllocated = vertices ? numVerts : 0;
    if (!vertices) {
      return nullptr;
    }
  }

  openglMatFXBumpLight(bumpMapData, RwFrameGetLTM(RpAtomicGetFrame(atomic)),
                       &lightPos, &directional);

  for (i = 0; i < numVerts; i++) {
    openglMatFXBumpVertex *vertex = &vertices[i];
    static const RwRGBA white = {255, 255, 255, 255};
    static const RwV3d zero = {0.0f, 0.0f, 0.0f};

    vertex->pos = positions[first + i];
    vertex->normal = normals ? normals[first + i] : zero;
    vertex->color =
        geometry->preLitLum ? geometry->preLitLum[first + i] : white;
    vertex->texCoords0 = texCoords[first + i];
    vertex->texCoords1 = vertex->texCoords0;
  }

  processed = (RwUInt8 *)calloc(numVerts, 1);
  numIndex = instanceData->numIndices;

  for (i = 0; i < numIndex; i++) {
    const RwUInt16 *indices = instanceData->indexData;
    RwUInt32 index0 = indices[i], index1, index2;
    RwV3d edge1, edge2, lightVector, tangent, binormal;
    RwReal scale, du, dv;
    openglMatFXBumpVertex *vertex;

    if (index0 >= numVerts || processed[index0]) {
      continue;
    }

    if (instanceData->primType == GL_TRIANGLE_STRIP) {
      RwInt32 a, b;

      if (i < 2) {
        a = (i % 2) ? i + 2 : i + 1;
        b = (i % 2) ? i + 1 : i + 2;
      } else {
        a = (i % 2) ? i - 1 : i - 2;
        b = (i % 2) ? i - 2 : i - 1;
      }

      if ((RwUInt32)a >= numIndex || (RwUInt32)b >= numIndex) {
        continue;
      }

      index1 = indices[a];
      index2 = indices[b];
    } else {
      const RwUInt32 base = (i / 3) * 3;

      if (base + 2 >= numIndex) {
        continue;
      }

      index1 = indices[base + (i + 1) % 3];
      index2 = indices[base + (i + 2) % 3];
    }

    if (index1 >= numVerts || index2 >= numVerts) {
      continue;
    }

    vertex = &vertices[index0];

    RwV3dSub(&lightVector, &lightPos, &vertex->pos);
    scale = RwV3dDotProduct(&lightVector, &lightVector);
    if (scale > 0.0f) {
      RwV3dScale(&lightVector, &lightVector, 1.0f / sqrtf(scale));
    }

    RwV3dSub(&edge1, &vertices[index1].pos, &vertex->pos);
    RwV3dSub(&edge2, &vertices[index2].pos, &vertex->pos);

    RwV3dScale(&edge1, &edge1,
               vertices[index2].texCoords0.v - vertex->texCoords0.v);
    RwV3dScale(&edge2, &edge2,
               vertices[index1].texCoords0.v - vertex->texCoords0.v);
    RwV3dSub(&tangent, &edge1, &edge2);

    scale = RwV3dDotProduct(&tangent, &tangent);
    if (scale > 0.0f) {
      RwV3dScale(&tangent, &tangent, 1.0f / sqrtf(scale));
    }

    RwV3dCrossProduct(&binormal, &tangent, &vertex->normal);

    du = RwV3dDotProduct(&tangent, &lightVector);
    dv = RwV3dDotProduct(&binormal, &lightVector);

    vertex->texCoords1.u = vertex->texCoords0.u - du * factor;
    vertex->texCoords1.v = vertex->texCoords0.v - dv * factor;

    processed[index0] = TRUE;
  }

  free(processed);

  return vertices;
}

static void openglMatFXBumpMapRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                       RwTexture *baseTexture,
                                       const RwUInt32 flags,
                                       const void *bumpMapDataVoid,
                                       const void *envMapDataVoid) {
  const MatFXBumpMapData *bumpMapData =
      (const MatFXBumpMapData *)bumpMapDataVoid;
  const MatFXEnvMapData *envMapData = (const MatFXEnvMapData *)envMapDataVoid;
  RwTexture *bumpTexture = bumpMapData->texture;
  openglMatFXBumpVertex *vertices = nullptr;

  // PC: without a bump texture, a base texture with alpha is the bump map
  // (_rpMatFXD3D9AtomicMatFXBumpMapRender)
  if (!bumpTexture && baseTexture && openglMatFXTextureHasAlpha(baseTexture)) {
    bumpTexture = baseTexture;
  }

  // PC D3D9: the perturbed coordinates are in a vertex buffer of their own;
  // here from the atomic's geometry, which RWMBR's world sector instances don't
  // have (PC's world sectors have no matfx bump maps in the game's data)
  if (bumpTexture && RwTextureGetRaster(bumpTexture) &&
      openglMatFXObjectType == rpATOMIC) {
    vertices = openglMatFXCalcBumpUVs(
        instanceData, (const RpAtomic *)openglMatFXObject, bumpMapData);
  }

  if (vertices &&
      openglMatFXSetStage1(bumpTexture, nullptr, EMU_PCSTAGE_BUMPMAP, 0.0f)) {
    const RpGeometry *geometry =
        RpAtomicGetGeometry((const RpAtomic *)openglMatFXObject);
    const RwUInt32 geomFlags = RpGeometryGetFlags(geometry);
    RwBool vertexAlphaEnabled;
    GLboolean blendEnabled;
    GLboolean alphaTestEnabled;

    // PC D3D9: one pass with dwBumpMapPixelShader, the bump texture in stages 0
    // and 1, at the base and the perturbed coordinates: (t0 * (1 - t0.a) + t1 *
    // t1.a) * v0, with no vertex alpha, blending or alpha test. With an
    // environment map PC's is dwBumpEnvMapPixelShader, the map in a third
    // stage, which the emulator doesn't have: the map is a pass of its own
    // after, as PC's is without that shader
    _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER,
                                    (void *)RwTextureGetRaster(bumpTexture));
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                            (void *)RwTextureGetFilterMode(bumpTexture));

    _rwOpenGLGetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                            (void *)&vertexAlphaEnabled);
    _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    blendEnabled = emu_glIsEnabled(GL_BLEND);
    emu_glDisable(GL_BLEND);
    alphaTestEnabled = emu_glIsEnabled(GL_ALPHA_TEST);
    emu_glDisable(GL_ALPHA_TEST);

    // the mesh's own attributes, as the instance callback stores them, and the
    // second set
    {
      RwUInt32 offset = sizeof(RwV3d);

      emu_ArraysReset();
      emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                        instanceData->numIndices);
      emu_ArraysVertex(
          vertices, instanceData->numVertices * sizeof(openglMatFXBumpVertex),
          instanceData->numVertices, sizeof(openglMatFXBumpVertex));
      emu_ArraysVertexAttrib(VAT_Position, 3, GL_FLOAT, GL_FALSE, 0);
      if (geomFlags & rpGEOMETRYNORMALS) {
        emu_ArraysVertexAttrib(VAT_Normal, 3, GL_FLOAT, GL_FALSE, offset);
      }
      offset += sizeof(RwV3d);
      if (geomFlags & rpGEOMETRYPRELIT) {
        emu_ArraysVertexAttrib(VAT_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, offset);
      }
      offset += sizeof(RwRGBA);
      emu_ArraysVertexAttrib(VAT_TexCoord, 2, GL_FLOAT, GL_FALSE, offset);
      offset += sizeof(RwTexCoords);
      emu_ArraysVertexAttrib(VAT_TexCoord1, 2, GL_FLOAT, GL_FALSE, offset);
      emu_ArraysDrawCurrent(instanceData->primType);
      emu_ArraysReset();
    }

    if (alphaTestEnabled) {
      emu_glEnable(GL_ALPHA_TEST);
    }
    if (blendEnabled) {
      emu_glEnable(GL_BLEND);
    }
    _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                            (void *)(intptr_t)vertexAlphaEnabled);

    emu_PCResetEnvMap();

    if (envMapData && envMapData->texture &&
        RwTextureGetRaster(envMapData->texture)) {
      const RwUInt32 shinyness =
          (RwUInt8)RwFastRealToUInt32(envMapData->coef * 255.0f);

      if (shinyness) {
        openglMatFXEnvMapBlendedPass(instanceData, envMapData, shinyness);
      }
    }
  } else {
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
  }
}

static void openglMatFXDualRenderMP(RxOpenGLMeshInstanceData *instanceData,
                                    RwTexture *baseTexture,
                                    const RwUInt32 flags,
                                    const void *dualDataVoid) {
  const MatFXDualData *dualData = (const MatFXDualData *)dualDataVoid;
  const rpMatFXMaterialData *matFXData =
      *MATFXMATERIALGETDATA(instanceData->material);
  RwTexture *dualTexture = dualData->texture;
  const RwMatrix *dualTransform = nullptr;
  const RwBlendFunction srcBlendMode = dualData->srcBlendMode;
  const RwBlendFunction dstBlendMode = dualData->dstBlendMode;
  const RwBool modulate =
      (srcBlendMode == rwBLENDDESTCOLOR && dstBlendMode == rwBLENDZERO) ||
      (srcBlendMode == rwBLENDZERO && dstBlendMode == rwBLENDSRCCOLOR);
  int op = -1;

  // PC: no second texture or no raster, the default render
  // (_rpMatFXD3D9AtomicMatFXDualPassRender)
  if (!dualTexture || !RwTextureGetRaster(dualTexture)) {
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
    return;
  }

  // PC: rpMATFXEFFECTDUALUVTRANSFORM's dual transform, for the second texture
  // (its base transform is the caller's)
  if (matFXData && matFXData->flags == rpMATFXEFFECTDUALUVTRANSFORM) {
    dualTransform = matFXData->data[rpSECONDPASS].data.uvAnim.dualTransform;
  }

  // PC D3D9: one pass where D3D9's stages give the blend (on a card with
  // multitexturing, MULTIPLYADD, MODULATE2X and more than three stages, as
  // every card the port runs on): with a base texture, the second texture in
  // stage 1 at its coordinates. The emulator's stage 1 needs the attribute an
  // atomic's instance has (openglMatFXAtomicInstanceCB)
  if (baseTexture && openglMatFXObjectType == rpATOMIC) {
    if (modulate) {
      op = EMU_PCSTAGE_MODULATE;
    } else if (srcBlendMode == rwBLENDSRCALPHA &&
               dstBlendMode == rwBLENDINVSRCALPHA) {
      op = EMU_PCSTAGE_BLENDTEXTUREALPHA;
    } else if (srcBlendMode == rwBLENDDESTCOLOR &&
               dstBlendMode == rwBLENDSRCCOLOR) {
      op = EMU_PCSTAGE_MODULATE2X;
    } else if (srcBlendMode == rwBLENDONE && dstBlendMode == rwBLENDONE) {
      op = EMU_PCSTAGE_ENVMAP; // D3DTOP_MULTIPLYADD (CURRENT, TEXTURE,
                               // DIFFUSE): the diffuse weight of 1
    } else if (srcBlendMode == rwBLENDZERO && dstBlendMode == rwBLENDSRCALPHA) {
      op = EMU_PCSTAGE_MODULATEALPHA;
    }
  }

  if (op >= 0 && openglMatFXSetStage1(dualTexture, dualTransform, op,
                                      op == EMU_PCSTAGE_ENVMAP ? 1.0f : 0.0f)) {
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
    emu_PCResetEnvMap();
    return;
  }

  // PC D3D9: without a base texture, a modulating blend is the second texture
  // alone in stage 0, times the diffuse colour
  if (!baseTexture && modulate) {
    _rpMatFXOpenGLDefaultRender(instanceData, dualTexture, flags);
    return;
  }

  // PC D3D9: else the second pass: the second texture blended over the first by
  // its blend functions, with vertex alpha, no depth write, no alpha test for
  // the modulating blends, and black fog when the destination's added or white
  // when it's multiplied. On an atomic the texture is the emulator's stage 1,
  // at the second coordinates and through the dual transform as PC's stage 0
  // has it (D3DTSS_TEXCOORDINDEX 1 with rxGEOMETRY_TEXTURED2), times the
  // diffuse colour (EMU_PCSTAGE_MODULATEPASS); on a world sector it's stage 0
  // as Android's was
  _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);

  {
    RwBool vertexAlphaEnabled;
    RwBlendFunction srcBlend;
    RwBlendFunction destBlend;
    RwBool zWriteEnabled;
    RwBool fogEnabled;
    RwRGBA fogColor;
    GLboolean alphaTestEnabled;
    RwBool stage1 = FALSE;

    _rwOpenGLGetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                            (void *)&vertexAlphaEnabled);
    _rwOpenGLGetRenderState(rwRENDERSTATESRCBLEND, (void *)&srcBlend);
    _rwOpenGLGetRenderState(rwRENDERSTATEDESTBLEND, (void *)&destBlend);
    _rwOpenGLGetRenderState(rwRENDERSTATEZWRITEENABLE, (void *)&zWriteEnabled);
    _rwOpenGLGetRenderState(rwRENDERSTATEFOGENABLE, (void *)&fogEnabled);
    _rwOpenGLGetRenderState(rwRENDERSTATEFOGCOLOR, (void *)&fogColor);
    alphaTestEnabled = emu_glIsEnabled(GL_ALPHA_TEST);

    if (openglMatFXObjectType == rpATOMIC &&
        (flags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2))) {
      stage1 = openglMatFXSetStage1(dualTexture, dualTransform,
                                    EMU_PCSTAGE_MODULATEPASS, 0.0f);
    }

    if (stage1) {
      emu_SetTextureMatrixEnabled(nullptr, FALSE);
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
    } else if (flags & (rpGEOMETRYTEXTURED | rpGEOMETRYTEXTURED2)) {
      RwRaster *dualRaster = RwTextureGetRaster(dualTexture);

      _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER,
                                      (void *)dualRaster);
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                              (void *)RwTextureGetFilterMode(dualTexture));
    } else {
      _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, nullptr);
    }

    _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    _rwOpenGLSetRenderState(rwRENDERSTATESRCBLEND, (void *)srcBlendMode);
    _rwOpenGLSetRenderState(rwRENDERSTATEDESTBLEND, (void *)dstBlendMode);
    _rwOpenGLSetRenderState(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);

    if (modulate ||
        (srcBlendMode == rwBLENDDESTCOLOR && dstBlendMode == rwBLENDSRCCOLOR)) {
      emu_glDisable(GL_ALPHA_TEST);
    }

    if (fogEnabled) {
      if (dstBlendMode == rwBLENDONE) {
        _rwOpenGLSetRenderState(rwRENDERSTATEFOGCOLOR, (void *)nullptr);
      } else if (srcBlendMode == rwBLENDDESTCOLOR ||
                 dstBlendMode == rwBLENDSRCCOLOR) {
        _rwOpenGLSetRenderState(rwRENDERSTATEFOGCOLOR,
                                (void *)(u_native)0xFFFFFFFF);
      }
    }

    instanceData->DrawStored();

    if (fogEnabled) {
      _rwOpenGLSetRenderState(
          rwRENDERSTATEFOGCOLOR,
          (void *)(u_native)RWRGBALONG(fogColor.red, fogColor.green,
                                       fogColor.blue, fogColor.alpha));
    }
    if (alphaTestEnabled) {
      emu_glEnable(GL_ALPHA_TEST);
    }
    if (stage1) {
      emu_PCResetEnvMap();
    }

    _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                            (void *)(intptr_t)vertexAlphaEnabled);
    _rwOpenGLSetRenderState(rwRENDERSTATESRCBLEND, (void *)srcBlend);
    _rwOpenGLSetRenderState(rwRENDERSTATEDESTBLEND, (void *)destBlend);
    _rwOpenGLSetRenderState(rwRENDERSTATEZWRITEENABLE,
                            (void *)(intptr_t)zWriteEnabled);
  }
}

static void openglUVAnimRender(RxOpenGLMeshInstanceData *instanceData,
                               RwTexture *baseTexture, const RwUInt32 flags,
                               const void *uvanimDataVoid) {
  const MatFXUVAnimData *uvanimData = (const MatFXUVAnimData *)uvanimDataVoid;

  if (uvanimData->baseTransform &&
      !rwMatrixTestFlags(uvanimData->baseTransform, rwMATRIXINTERNALIDENTITY)) {
    emu_SetTextureMatrixEnabled((float *)uvanimData->baseTransform, TRUE);
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
    emu_SetTextureMatrixEnabled(nullptr, FALSE);
  } else {
    _rpMatFXOpenGLDefaultRender(instanceData, baseTexture, flags);
  }
}
