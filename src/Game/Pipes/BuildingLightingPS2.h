#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "VehicleShinePS2.h"

// PS2 Visuals (#5791, GetPS2Visuals): the PlayStation 2's (PAL v1.03's)
// building lighting, for PC's building pipelines
// (CCustomBuildingPipeline::CustomPipeRenderCB and
// CCustomBuildingDNPipeline::CustomPipeRenderCB: D3D9's in src/Game/Pipes/MBR,
// the ports' in port/linux/renderer/pipes). On the PS2 a building's vertex
// colour is worked out by its VU1 program (gtasa-ps2-matching's
// BuildingPipelines.dsm, vu_005D5AA0 and vu_005D8150, set up by
// MBR/CustomBuildingPipeline.cpp's BuildingBridgeCallBack):
//   colour = min(255, ambient x ka x 255 + prelit x matColour x 128.1 / 255)
// with the prelit colour kept under 230 when instanced, and the GS then takes
// the texture times that colour over 128. So, where 1.0 is the texel as it is:
//   textured:   texel x min(2, 2 x ambient x ka + min(prelit, 230/255) x mat)
//   untextured: min(1, ambient x ka + min(prelit, 230/255) x mat)
// The ambient is the time cycle's own (CustomBuildingRenderer.cpp's
// UpdateBuildingAmbientColours: no CCoronas::LightsMult), whether the geometry
// is lit or not, and no light reaches a building. PC lights its buildings
// (every one has rpGEOMETRYLIGHT) with D3D9's fixed function: the prelit colour
// plus the ambient, at most 1.0, then times the texel. The PS2's ambient counts
// twice and its sum goes past 1.0. This works out each mesh's numbers; the
// renderers draw them.
struct BuildingPS2Mesh {
  // the ambient term, already times ka and the GS's 2 for a textured mesh
  RwReal ambient[3];
  // the material's colour, 0-1 (the PS2 always multiplies the prelit colour by
  // it)
  RwReal matColour[4];
  // the colour's largest value: 2 textured (the GS's 255 over 128), 1 not
  RwReal limit;
  // the PS2's alpha blending (PS2BuildingBridge.h's BuildingBridgeMaterial):
  // on for a material whose alpha isn't 255; the texture's own alpha turns it
  // on as well, as RenderWare's D3D9 driver does for PC. The prelit colours'
  // alpha alone never does
  RwBool vertexAlpha;
  // the MatFX UV transform's matrix (BuildingUVAPipelinePS2.cpp: right.xy,
  // up.xy and pos.xy of it), NULL for none
  const RwMatrix *uvTransform;
};

// the prelit colour's largest value per channel, 230 of 255, as
// BuildingInstanceCallBack keeps it (the shaders' min)
#define BUILDING_PS2_PRELIT_LIMIT (230.0f / 255.0f)

class CBuildingLightingPS2 {
public:
  // PS2 Visuals' building pipelines: the colour below, the UV transform, the
  // PS2's environment map pass and blending
  static RwBool IsOn();
  // the mesh's numbers (textured: the mesh has a texture)
  static void GetMesh(RpMaterial *pMaterial, RwBool textured,
                      BuildingPS2Mesh *pMesh);
  // the PS2's environment map pass for the mesh (BuildingEnvMapPipelinePS2.cpp
  // and its VU1 program in BuildingEnvMapPipelinePS2.dsm), drawn after it as
  // the car's are (VehicleShinePS2Pass, never the specular kind): the
  // material's MatFX environment map with its texture and the geometry's
  // normals, the camera-space normal through the object's matrix as
  // s = -scaleX n'.x, t = -scaleY n'.y, the texture times
  // min(255, 192 x shininess) / 128 added at ALPHA's FIX 127/128. FALSE when
  // the mesh has none
  static RwBool GetEnvPass(RpAtomic *pAtomic, RpMaterial *pMaterial,
                           RwBool normals, VehicleShinePS2Pass *pPass);
  // the day and night colours' alpha balance: on the PS2 it's the roads'
  // dryness, 1 - CWeather::WetRoads (BuildingDayNightBridgeCallBack's
  // BDN_BALANCE.y), not the time of day; PC's is the balance itself (clamped)
  static RwReal DNAlphaBalance(RwReal balance);
  // whether a day and night geometry's prelit colours, made at the balance
  // current and the alpha balance currentAlpha, are worked out again for the
  // balance now: -1, PC's rules decide (nvc's turns of the sixteen); 0, they're
  // up to date; 1, now. The PS2 mixes them on VU1 for every vertex each frame:
  // under PS2 Visuals they're made again whenever either balance has moved a
  // step of the colours' 255, with no turns. Off, PC's rules, but colours made
  // with the PS2's alpha are made again at once
  static RwInt32 DNUpdate(RwReal current, RwReal currentAlpha, RwReal balance);
};
