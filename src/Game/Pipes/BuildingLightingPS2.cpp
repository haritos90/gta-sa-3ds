#include "BuildingLightingPS2.h"

#include <rpmatfx.h>

#include "../Core/TimeCycle.h"
#include "../FrontEnd/Frontend.h"
#include "../Renderer/weather.h"
#include "MBR/CustomCarEnvMapPipeline.h"
#include "MBR/CustomPipelinesCommon.h"
#include <math.h>

// The PS2's numbers, from gtasa-ps2-matching (PS2 PAL v1.03):
//  - the colour byte over 255 for a texel's 1.0 (the GS's 128) and its largest
//    value, 255 (PS2BuildingBridge.h's colScale, BuildingPipelines.dsm's
//    min with 255);
//  - the ambient colour as UpdateBuildingAmbientColours keeps it, a byte of
//    255 x the time cycle's ambient, read back over 255.1 (the bridges);
//  - the environment map pass's colour, 192 x its intensity (1.0) x the
//    shininess, at most 255, and ALPHA_2's FIX 127/128
//    (BuildingEnvMapPipelinePS2.dsm's benv_envmap, BuildingEnvMapBridge).
#define GS_COLOUR_ONE 128.0f
#define GS_COLOUR_MAX 255.0f
#define AMBIENT_BYTE_SCALE 255.0f
#define AMBIENT_READ_SCALE 255.1f
#define ENVMAP_COLOUR 192.0f
#define GS_ALPHA_FIX (127.0f / 128.0f)

RwBool CBuildingLightingPS2::IsOn() { return GetPS2Visuals(); }

namespace {

// the time cycle's ambient as the PS2's bridges give it to VU1
RwReal AmbientChannel(float ambient) {
  float value = AMBIENT_BYTE_SCALE * ambient;
  if (value > GS_COLOUR_MAX)
    value = GS_COLOUR_MAX;
  if (value < 0.0f)
    value = 0.0f;
  return (RwReal)(RwInt32)value / AMBIENT_READ_SCALE;
}

// the object's matrix the PS2 turns the normals by: its clump's, else the
// atomic's own (GetBuildingEnvMapViewMatrixCached)
const RwMatrix *ObjectMatrix(RpAtomic *pAtomic) {
  RpClump *pClump = RpAtomicGetClump(pAtomic);
  if (pClump)
    return RwFrameGetLTM(RpClumpGetFrame(pClump));
  return RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
}

} // namespace

void CBuildingLightingPS2::GetMesh(RpMaterial *pMaterial, RwBool textured,
                                   BuildingPS2Mesh *pMesh) {
  const RwRGBA *colour = RpMaterialGetColor(pMaterial);
  const RwSurfaceProperties *props = &pMaterial->surfaceProps;
  // the GS's 128 is a texel's 1.0, so the ambient (in 255ths) counts twice
  const RwReal scale = textured ? GS_COLOUR_MAX / GS_COLOUR_ONE : 1.0f;

  pMesh->ambient[0] =
      AmbientChannel(CTimeCycle::GetAmbientRed()) * props->ambient * scale;
  pMesh->ambient[1] =
      AmbientChannel(CTimeCycle::GetAmbientGreen()) * props->ambient * scale;
  pMesh->ambient[2] =
      AmbientChannel(CTimeCycle::GetAmbientBlue()) * props->ambient * scale;
  pMesh->matColour[0] = colour->red / 255.0f;
  pMesh->matColour[1] = colour->green / 255.0f;
  pMesh->matColour[2] = colour->blue / 255.0f;
  pMesh->matColour[3] = colour->alpha / 255.0f;
  pMesh->limit = scale;
  pMesh->vertexAlpha = colour->alpha != 255;

  pMesh->uvTransform = nullptr;
  if (RpMatFXMaterialGetEffects(pMaterial) == rpMATFXEFFECTUVTRANSFORM) {
    RwMatrix *base = nullptr;
    RwMatrix *dual = nullptr;
    RpMatFXMaterialGetUVTransformMatrices(pMaterial, &base, &dual);
    pMesh->uvTransform = base;
  }
}

RwBool CBuildingLightingPS2::GetEnvPass(RpAtomic *pAtomic,
                                        RpMaterial *pMaterial, RwBool normals,
                                        VehicleShinePS2Pass *pPass) {
  // CustomBuildingMaterialSetupCB: the MatFX environment map, its texture and
  // the geometry's normals
  if (!normals || RpMatFXMaterialGetEffects(pMaterial) != rpMATFXEFFECTENVMAP)
    return FALSE;
  // through CCustomCarEnvMapPipeline's getters (the same material data the
  // building pipelines' have): game code, which each renderer set's own
  // pipeline data isn't
  RwTexture *pEnvTexture = CCustomCarEnvMapPipeline::GetFxEnvTexture(pMaterial);
  if (pEnvTexture == nullptr)
    return FALSE;

  // the object's matrix times the camera's inverted, orthonormal: the normal's
  // turn into the camera's frame
  RwMatrix inverse, matrix;
  RwCamera *camera = (RwCamera *)RWSRCGLOBAL(curCamera);
  RwMatrixInvert(&inverse, RwFrameGetLTM(RwCameraGetFrame(camera)));
  RwMatrixMultiply(&matrix, ObjectMatrix(pAtomic), &inverse);
  RwMatrixOrthoNormalize(&matrix, &matrix);

  const RwReal scaleX = CCustomCarEnvMapPipeline::GetFxEnvScaleX(pMaterial);
  const RwReal scaleY = CCustomCarEnvMapPipeline::GetFxEnvScaleY(pMaterial);
  pPass->texture = pEnvTexture;
  pPass->specular = FALSE;
  pPass->texCoords1 = FALSE;
  pPass->u[0] = -scaleX * matrix.right.x;
  pPass->u[1] = -scaleX * matrix.up.x;
  pPass->u[2] = -scaleX * matrix.at.x;
  pPass->u[3] = 0.0f;
  pPass->v[0] = -scaleY * matrix.right.y;
  pPass->v[1] = -scaleY * matrix.up.y;
  pPass->v[2] = -scaleY * matrix.at.y;
  pPass->v[3] = 0.0f;
  pPass->w[0] = pPass->w[1] = pPass->w[2] = pPass->w[3] = 0.0f;

  float colour =
      ENVMAP_COLOUR * CCustomCarEnvMapPipeline::GetFxEnvShininess(pMaterial);
  if (colour > GS_COLOUR_MAX)
    colour = GS_COLOUR_MAX;
  if (colour < 0.0f)
    colour = 0.0f;
  pPass->colour = (RwReal)(RwInt32)colour / GS_COLOUR_ONE * GS_ALPHA_FIX;
  return pPass->colour > 0.0f;
}

RwReal CBuildingLightingPS2::DNAlphaBalance(RwReal balance) {
  if (IsOn())
    balance = 1.0f - CWeather::WetRoads;
  if (balance < 0.0f)
    balance = 0.0f;
  else if (balance > 1.0f)
    balance = 1.0f;
  return balance;
}

RwInt32 CBuildingLightingPS2::DNUpdate(RwReal current, RwReal currentAlpha,
                                       RwReal balance) {
  // a step of the colours' bytes
  const RwReal step = 1.0f / 255.0f;
  if (IsOn()) {
    if (fabsf(current - balance) >= step ||
        fabsf(currentAlpha - DNAlphaBalance(balance)) >= step)
      return 1;
    return 0;
  }
  // PC's alpha follows the balance it was made at
  RwReal made = current < 0.0f ? 0.0f : (current > 1.0f ? 1.0f : current);
  if (fabsf(currentAlpha - made) >= step)
    return 1;
  return -1;
}
