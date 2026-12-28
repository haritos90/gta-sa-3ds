#include "PipelinePlugin.h"
#include "../../RenderWare/driver/sky2/skygeomread.h" // #5949
#include "../Pipes/MBR/CustomBuildingDNPipeline.h"
#include "../Pipes/MBR/CustomBuildingPipeline.h"
#include "../Pipes/MBR/CustomCarEnvMapPipeline.h"

#define rwID_PIPELINEPLUGIN 0x0253F2F3

static RwInt32 gPluginOffset = -1;

static void *PipelineConstructor(void *atomic, RwInt32 offset, RwInt32 size) {
  if (gPluginOffset > 0) {
    uint32 *pipelineID = (uint32 *)((RwUInt8 *)atomic + gPluginOffset);
    *pipelineID = 0;
  }

  return atomic;
}

static void *PipelineCopy(void *pDst, const void *pSrc, RwInt32 offset,
                          RwInt32 size) {
  *(uint32 *)((RwUInt8 *)pDst + gPluginOffset) =
      *(const uint32 *)((const RwUInt8 *)pSrc + gPluginOffset);
  return pDst;
}

static RwStream *PipelineStreamRead(RwStream *pStream, RwInt32 len, void *pData,
                                    RwInt32 offset, RwInt32 size) {
  char *pipelineID = (char *)pData + gPluginOffset;

  RwStreamRead(pStream, pipelineID, len);

  return pStream;
}

// unlike Android's, this build's gives the ID's size whatever it holds, and
// there's no write callback
static RwInt32 PipelineStreamGetSize(const void *pData, RwInt32 offset,
                                     RwInt32 size) {
  return sizeof(uint32);
}

// #5949: a PS2 atomic (the player's own PS2 gta3.img) names its PS2 pipeline
// in its PDS rights: the game's PC pipeline for the same kind of model is
// taken (gtasa-ps2-matching's Game/Pipes: the building, day/night building and
// their env map and UV animation forms, and the vehicles'), so the buildings
// and cars are drawn as PC's are. The peds' (0x53F20088, CarFXRenderer.cpp's
// skinned one) and RenderWare's own have no PC pipeline ID
static RwBool PipelinePS2Rights(void *pObject, RwInt32 offset, RwInt32 size,
                                RwUInt32 extraData) {
  uint32 pipelineID = 0;

  switch (extraData) {
  case 0x53F20080: // the building's
  case 0x53F2008C: // its env map one
  case 0x53F20090: // its UV animation one
    pipelineID = CUSTOM_BUILDING_PIPE_ID;
    break;
  case 0x53F20082: // the day/night building's
  case 0x53F2008E:
  case 0x53F20092:
    pipelineID = CUSTOM_BUILDING_DN_PIPE_ID;
    break;
  case 0x53F20084: // the vehicles'
  case 0x53F20086:
    pipelineID = CUSTOM_CAR_ENVMAP_PIPE_ID;
    break;
  default:
    break;
  }
  if (gPluginOffset != -1 && pipelineID != 0)
    SetPipelineID((RpAtomic *)pObject, pipelineID);

  return TRUE;
}

RwBool PipelinePluginAttach() {
  gPluginOffset =
      RpAtomicRegisterPlugin(sizeof(uint32), rwID_PIPELINEPLUGIN,
                             PipelineConstructor, nullptr, PipelineCopy);

  if (gPluginOffset != -1) {
    if (RpAtomicRegisterPluginStream(rwID_PIPELINEPLUGIN, PipelineStreamRead,
                                     nullptr, PipelineStreamGetSize) < 0) {
      gPluginOffset = -1;
    }
  }

  // #5949: the PS2's PDS rights, on atomics and on materials
  // (skygeomread.h's material pipeline, which the geometry's decoding reads)
  if (gPluginOffset != -1 &&
      (RpAtomicRegisterPlugin(0, rwID_PDSPLUGIN, nullptr, nullptr, nullptr) <
           0 ||
       RpAtomicSetStreamRightsCallBack(rwID_PDSPLUGIN, PipelinePS2Rights) < 0 ||
       !_rpSkyMaterialPipePluginAttach()))
    gPluginOffset = -1;

  return gPluginOffset != -1;
}

uint32 GetPipelineID(RpAtomic *pAtomic) {
  uint32 pipelineID = *(uint32 *)((RwUInt8 *)pAtomic + gPluginOffset);
  return pipelineID;
}

uint32 SetPipelineID(RpAtomic *pAtomic, uint32 pipelineID) {
  *(uint32 *)((RwUInt8 *)pAtomic + gPluginOffset) = pipelineID;
  return pipelineID;
}
