#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../../Core/dma.h"

// the pass configuration is kept in the material's specular surface property:
// the passes CustomPipeMaterialSetup finds the material needs (names ours, not
// the original's (unconfirmed))
#define CARFX_ENVMAP1_PASS_BIT 0x1 // an environment map
#define CARFX_ENVMAP2_PASS_BIT                                                 \
  0x2 // an environment map on a texture named "x..." (IsTextureUsingEnvMap2FX)
#define CARFX_SPECMAP_PASS_BIT 0x4 // a specular map
#define CARFX_PASS_BITS 0x7
#define CBMATFX_ENVMAP_PASS_BIT 0x1 // an environment map
#define CBMATFX_PASS_BITS 0x7

// an environment map's shininess (0 to 1) to the alpha of the texture factor
// its pass blends by (capped at 255). A #define, so it stays the exe's one
// shared literal (__real@437e0000, 86be90), which CustomRoadsignMgr.cpp reads
// too. Real name unknown: Android has the literal
#define ENVMAP_SHININESS_SCALE 254.0f // real name unknown

inline uint32 CARFX_GET_PASS_CFG(RpMaterial *pMAT) {
  const uint32 passMask = *(uint32 *)&pMAT->surfaceProps.specular;
  return passMask;
}

inline void CARFX_SET_PASS_CFG(RpMaterial *pMAT, uint32 passMask) {
  *(uint32 *)&pMAT->surfaceProps.specular = passMask;
}

inline uint32 CBMATFX_GET_PASS_CFG(RpMaterial *pMAT) {
  const uint32 passMask = *(uint32 *)&pMAT->surfaceProps.specular;
  return passMask;
}

inline void CBMATFX_SET_PASS_CFG(RpMaterial *pMAT, uint32 passMask) {
  *(uint32 *)&pMAT->surfaceProps.specular = passMask;
}

// 0x5DA790 and 0x5DAAC0 (CustomPipelinesCommon.cpp)
RwBool
SetSurfacePropertiesWithSpecular(const RwSurfaceProperties *pSurfaceProps,
                                 const RwRGBA *pColor, RwUInt32 flags,
                                 float fSpecular, float fPower);
void RestoreSurfaceProperties();

// 0x5DA640 and 0x5DA6A0 (CustomPipelinesCommon.cpp): PC's D3D9 drawing of one
// mesh, without lighting and with the prelit colours. Not in Android's source,
// so they keep the asm's names; CCustomBuildingPipeline::CustomPipeRenderCB
// calls them
void D3D9RenderNotLit(RxD3D9ResEntryHeader *resEntryHeader,
                      RxD3D9InstanceData *instancedData);
void D3D9RenderPreLit(RxD3D9ResEntryHeader *resEntryHeader,
                      RxD3D9InstanceData *instancedData, RwUInt32 flags,
                      RwTexture *texture);

// PS2 Visuals (#5791), D3D9's: the PS2's car effect passes and the buildings'
// environment map pass (CustomCarEnvMapPipeline.cpp), and a building mesh drawn
// with the PS2's colour, UV transform and environment map pass
// (CustomBuildingPipeline.cpp, src/Game/Pipes/BuildingLightingPS2.h): FALSE
// when it isn't (PS2 Visuals off, the mesh not prelit, or no vs_2_0), and PC's
// draw follows
struct VehicleShinePS2Pass;
void D3D9DrawShinePassesPS2(RxD3D9ResEntryHeader *resEntryHeader,
                            RxD3D9InstanceData *instancedData,
                            const VehicleShinePS2Pass *passes,
                            RwInt32 numPasses);
RwBool D3D9RenderBuildingPS2(RxD3D9ResEntryHeader *resEntryHeader,
                             RxD3D9InstanceData *instancedData,
                             RpAtomic *atomic, RwUInt32 flags);
void D3D9DestroyBuildingPS2();
