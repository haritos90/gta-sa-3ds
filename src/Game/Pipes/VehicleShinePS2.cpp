#include "VehicleShinePS2.h"

#include <rpmatfx.h>
#include <string.h>

#include "../FrontEnd/Frontend.h"
#include "../Maths/Maths.h"
#include "../Maths/Vector.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/lights.h"
#include "MBR/CustomCarEnvMapPipeline.h"
#include "MBR/CustomPipelinesCommon.h"

// The PS2's numbers, from gtasa-ps2-matching (PS2 PAL v1.03): its VU1 program
// (VehicleEnvMapPipelinePS2.dsm: env_pass_envmap1, env_pass_envmap2 and
// env_pass_specular), the bridge that sets it up
// (MBR/CustomCarEnvMapPipeline.cpp: CVehiclePipelinePS2::EnvMapBridgeCallBack,
// GetEnvMapMatrix, GetEnvMapTranslation, GetCameraSpaceEnvMapLighting,
// PreRenderUpdate) and the frames it reflects in
// (VehiclePipelinePS2_overlay.cpp: CreateVehicleEnvMapPipeline):
//  - the environment maps' colour: 192 times the lighting multiplier times the
//    material's shininess, at most 255; the specular map's: 96 times the
//    multiplier times the specularity. The GS modulates the texture by it
//    (128 is 1.0), then adds it to the frame at ALPHA_2's FIX 127/128.
//  - the environment map's frame, turned 33 degrees about x, then -33 about y,
//    then 66 about z; the second environment map's, the identity.
//  - the sectors the environment maps slide across, 50 times the material's
//    translation scale.
#define ENVMAP_COLOUR 192.0f
#define SPECMAP_COLOUR 96.0f
#define GS_COLOUR_ONE 128.0f
#define GS_ALPHA_FIX (127.0f / 128.0f)
#define ENVMAP_FRAME_X_DEGREES 33.0f
#define ENVMAP_FRAME_Y_DEGREES -33.0f
#define ENVMAP_FRAME_Z_DEGREES 66.0f
#define ENVMAP_SECTOR_SIZE 50.0f

RwBool CVehicleShinePS2::IsOn() { return GetPS2Visuals(); }

namespace {

// the PS2's colour byte for a pass, over the GS's 128 and times ALPHA's FIX
RwReal PassColour(float colour) {
  if (colour > 255.0f)
    colour = 255.0f;
  if (colour < 0.0f)
    colour = 0.0f;
  return (RwReal)(RwInt32)colour / GS_COLOUR_ONE * GS_ALPHA_FIX;
}

// the first environment map's frame, inverted (the PS2's invEnvMapMatrix1;
// the second's frame is the identity, so its inverse is too)
const RwMatrix *InverseEnvMapFrame() {
  static RwMatrix inverse;
  static bool made = false;
  if (!made) {
    RwMatrix frame;
    const RwV3d xAxis = {1.0f, 0.0f, 0.0f};
    const RwV3d yAxis = {0.0f, 1.0f, 0.0f};
    const RwV3d zAxis = {0.0f, 0.0f, 1.0f};
    memset(&frame, 0, sizeof(frame));
    RwMatrixRotate(&frame, &xAxis, ENVMAP_FRAME_X_DEGREES, rwCOMBINEREPLACE);
    RwMatrixRotate(&frame, &yAxis, ENVMAP_FRAME_Y_DEGREES, rwCOMBINEPOSTCONCAT);
    RwMatrixRotate(&frame, &zAxis, ENVMAP_FRAME_Z_DEGREES, rwCOMBINEPOSTCONCAT);
    RwMatrixInvert(&inverse, &frame);
    made = true;
  }
  return &inverse;
}

// the vehicle's matrix: its clump's, else the atomic's own (GetEnvMapMatrix's
// model). The PS2 turns every atomic's normals by the clump's matrix, so a
// wheel or a door keeps its reflection as it turns
const RwMatrix *ModelMatrix(RpAtomic *pAtomic) {
  RpClump *pClump = RpAtomicGetClump(pAtomic);
  if (pClump)
    return RwFrameGetLTM(RpClumpGetFrame(pClump));
  return RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
}

// each repeat of the map goes the other way (the PS2's GetMirroredCoordinate)
float MirroredCoordinate(float coordinate, float spacing, bool mirrored) {
  float fraction = CMaths::Abs(
      (spacing * (float)(RwInt32)(coordinate / spacing) - coordinate) /
      spacing);
  return mirrored ? fraction : 1.0f - fraction;
}

// The second environment map's movement (the PS2's GetEnvMapTranslation): the
// map's u slides as the vehicle crosses the sectors, back when it reverses; v
// follows its tilt. Kept per atomic (CustomEnvMapPipeAtomicData), worked out
// once a frame for each atomic and material (the cache) and so every vehicle's
// map moves. PC worked it out once a frame per material
// (CalculateEnvMapTransScale's nCurrentRenderFrame), so of two vehicles sharing
// a model's materials only the first one's moved (#5791's "Env map 2 scroll
// update per vehicle")
void EnvMapTranslation(RpAtomic *pAtomic, RpMaterial *pMaterial,
                       const RwMatrix *pMatrix,
                       CustomEnvMapPipeAtomicData *pAtomicData, RwV2d *result) {
  static float cachedOffsetU, cachedOffsetV, cachedPositionX, cachedPositionY;
  static const void *cachedAtomic;
  static const void *cachedMaterial;
  static RwUInt32 cachedRenderFrame = 0xFFFFFFFF;

  const float spacingX = ENVMAP_SECTOR_SIZE *
                         CCustomCarEnvMapPipeline::GetFxEnvTransSclX(pMaterial);
  const float spacingY = ENVMAP_SECTOR_SIZE *
                         CCustomCarEnvMapPipeline::GetFxEnvTransSclY(pMaterial);
  const RwUInt32 renderFrame = RWSRCGLOBAL(renderFrame);
  float offsetU = pAtomicData->fOffsetU;
  float offsetV;

  if (cachedRenderFrame == renderFrame && cachedAtomic == pAtomic &&
      cachedMaterial == pMaterial) {
    pAtomicData->fOffsetU = offsetU = cachedOffsetU;
    offsetV = cachedOffsetV;
    pAtomicData->fPrevMapPosX = cachedPositionX;
    pAtomicData->fPrevMapPosY = cachedPositionY;
  } else {
    cachedRenderFrame = renderFrame;
    cachedAtomic = pAtomic;
    cachedMaterial = pMaterial;

    const float x = pMatrix->pos.x;
    const float y = pMatrix->pos.y;
    const float phase =
        MirroredCoordinate(x, spacingX, ((RwInt32)(x / spacingX) & 1) != 0) +
        MirroredCoordinate(y, spacingY, ((RwInt32)(y / spacingY) & 1) != 0);
    const float previousX = pAtomicData->fPrevMapPosX;
    const float previousY = pAtomicData->fPrevMapPosY;
    const float previousPhase =
        MirroredCoordinate(previousX, spacingX,
                           ((RwInt32)(previousX / spacingX) & 1) != 0) +
        MirroredCoordinate(previousY, spacingY,
                           ((RwInt32)(previousY / spacingY) & 1) != 0);

    CVector move(x - previousX, y - previousY, 0.0f);
    bool backwards = false;
    if (move.MagnitudeSqr() > 0.0f) {
      CVector up(pMatrix->up);
      move.Normalise();
      up.Normalise();
      if (DotProduct(move, up) < 0.0f)
        backwards = true;
    }

    if (backwards) {
      offsetU -= CMaths::Abs(previousPhase - phase);
      if (offsetU < 0.0f)
        offsetU += 1.0f;
    } else {
      offsetU += CMaths::Abs(previousPhase - phase);
      if (offsetU >= 1.0f)
        offsetU -= 1.0f;
    }
    pAtomicData->fOffsetU = cachedOffsetU = offsetU;
    pAtomicData->fPrevMapPosX = cachedPositionX = x;
    pAtomicData->fPrevMapPosY = cachedPositionY = y;

    offsetV = pMatrix->at.x + pMatrix->at.y;
    offsetV = CMaths::Min(offsetV, 0.1f);
    offsetV = CMaths::Max(offsetV, 0.0f);
    if (pMatrix->at.z < 0.0f)
      offsetV = 1.0f - offsetV;
    cachedOffsetV = offsetV;
  }

  result->x = offsetU;
  result->y = offsetV;
}

// The environment map's shininess. Some of PC 1.0's vehicle models lost the
// env map pipeline's material data the PS2's keep (sadler, sandking, supergt,
// uranus, artict1, cargobob, tugstair, utiltr1, and a material or so of bus,
// fbiranch, rancher, rnchlure and utility: 218 MatFX env map materials with
// no rwID_CUSTOMENVMAPMATPLUGIN chunk), so theirs is the pipeline's default,
// 1.0 (SetCustomEnvMapPipeMaterialDataDefaults). PC's second environment map
// never reads it, but the PS2's passes do: at 1.0 the map was added at 1.5x,
// and a red Sadler looked orange and glaring (#5791). No model's own data goes
// above 0.5, on PC or on the PS2, so 1.0 means none: those get the PS2's
// models' value for their paint, 0.08 (its Sadler's, and most of the others')
#define DEFAULT_SHININESS 1.0f
#define MISSING_SHININESS_PS2 0.08f
float EnvMapShininess(RpMaterial *pMaterial) {
  float shininess = CCustomCarEnvMapPipeline::GetFxEnvShininess(pMaterial);
  return shininess >= DEFAULT_SHININESS ? MISSING_SHININESS_PS2 : shininess;
}

// a vector's x, y and z through the matrix's rows, as RwV3dTransformVector
// takes them: the matrix's column i
void MatrixColumn(const RwMatrix *pMatrix, RwInt32 i, RwReal *out) {
  const RwV3d *rows[3] = {&pMatrix->right, &pMatrix->up, &pMatrix->at};
  for (RwInt32 r = 0; r < 3; r++)
    out[r] = i == 0 ? rows[r]->x : i == 1 ? rows[r]->y : rows[r]->z;
}

} // namespace

RwInt32 CVehicleShinePS2::GetPasses(RpAtomic *pAtomic, RpMaterial *pMaterial,
                                    RwBool textured2,
                                    VehicleShinePS2Pass *passes) {
  if (!IsOn())
    return 0;

  // The PS2's material set-up (VehicleRendererPS2MaterialSetupCB) gives the
  // environment map pipeline only to a material with MatFX's environment map:
  // the others are drawn plain, with no specular map either. Then the bridge
  // drops every effect for an atomic past the shine's distance or a wreck's
  // (CVisibilityPlugins' NO_EXTRA_PASSES flags), and an effect whose texture
  // isn't there
  if (RpMatFXMaterialGetEffects(pMaterial) != rpMATFXEFFECTENVMAP)
    return 0;
  if (CVisibilityPlugins::GetAtomicId(pAtomic) &
      (VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD |
       VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES))
    return 0;

  const uint32 passMask = CARFX_GET_PASS_CFG(pMaterial);
  // the raw multiplier: PC's pipeline takes it times 1.85
  const float lightingMult = CCustomCarEnvMapPipeline::m_EnvMapLightingMult;
  RwInt32 numPasses = 0;

  RwTexture *pEnvTexture = CCustomCarEnvMapPipeline::GetFxEnvTexture(pMaterial);
  bool envMap1 = (passMask & CARFX_ENVMAP1_PASS_BIT) && pEnvTexture;
  bool envMap2 = !envMap1 && (passMask & CARFX_ENVMAP2_PASS_BIT) &&
                 pEnvTexture && textured2;
  if (envMap1 || envMap2) {
    VehicleShinePS2Pass &pass = passes[numPasses];
    const float scaleX = CCustomCarEnvMapPipeline::GetFxEnvScaleX(pMaterial);
    const float scaleY = CCustomCarEnvMapPipeline::GetFxEnvScaleY(pMaterial);
    const RwMatrix *pModel = ModelMatrix(pAtomic);
    RwMatrix envMatrix;
    RwV2d translation;
    RwReal columnX[3], columnY[3];

    if (envMap1) {
      // the normal through the vehicle's matrix and the frame's inverse (the
      // PS2's envMatrix), then the material's scale and the vehicle's place in
      // its sector, taken in that frame: u = -sx (n'.x - tx), v = -sy (n'.y -
      // ty), with tx = -(the fraction of the sector it's across)
      RwMatrixMultiply(&envMatrix, pModel, InverseEnvMapFrame());
      const float spacingX =
          ENVMAP_SECTOR_SIZE *
          CCustomCarEnvMapPipeline::GetFxEnvTransSclX(pMaterial);
      const float spacingY =
          ENVMAP_SECTOR_SIZE *
          CCustomCarEnvMapPipeline::GetFxEnvTransSclY(pMaterial);
      translation.x =
          -((envMatrix.pos.x -
             spacingX * (float)(RwInt32)(envMatrix.pos.x / spacingX)) /
            spacingX);
      translation.y =
          -((envMatrix.pos.y -
             spacingY * (float)(RwInt32)(envMatrix.pos.y / spacingY)) /
            spacingY);
      MatrixColumn(&envMatrix, 0, columnX);
      MatrixColumn(&envMatrix, 1, columnY);
      for (RwInt32 i = 0; i < 3; i++) {
        pass.u[i] = -scaleX * columnX[i];
        pass.v[i] = -scaleY * columnY[i];
      }
      pass.u[3] = scaleX * translation.x;
      pass.v[3] = scaleY * translation.y;
      pass.w[0] = pass.w[1] = pass.w[2] = pass.w[3] = 0.0f;
    } else {
      CustomEnvMapPipeAtomicData *pAtomicData =
          CCustomCarEnvMapPipeline::AllocEnvMapPipeAtomicData(pAtomic);
      if (pAtomicData == nullptr) {
        envMap2 = false;
      } else {
        // the normal through the vehicle's matrix (the frame is the identity)
        // plus the second texture coordinates, moved as the vehicle goes
        // (EnvMapTranslation's tx, ty), as the VU works it out:
        // u = -sx (t.u + n'.x - tx), v = -sy (t.v + (n'.y - ty) ty). The v's
        // product by ty is the VU's (maddy.y vf12y, vf01y, vf03y)
        envMatrix = *pModel;
        EnvMapTranslation(pAtomic, pMaterial, &envMatrix, pAtomicData,
                          &translation);
        MatrixColumn(&envMatrix, 0, columnX);
        MatrixColumn(&envMatrix, 1, columnY);
        for (RwInt32 i = 0; i < 3; i++) {
          pass.u[i] = -scaleX * columnX[i];
          pass.v[i] = -scaleY * translation.y * columnY[i];
        }
        pass.u[3] = scaleX * translation.x;
        pass.v[3] = scaleY * translation.y * translation.y;
        pass.w[0] = -scaleX;
        pass.w[1] = 0.0f;
        pass.w[2] = 0.0f;
        pass.w[3] = -scaleY;
      }
    }

    if (envMap1 || envMap2) {
      pass.texture = pEnvTexture;
      pass.specular = FALSE;
      pass.texCoords1 = envMap2 ? TRUE : FALSE;
      pass.colour =
          PassColour(ENVMAP_COLOUR * lightingMult * EnvMapShininess(pMaterial));
      numPasses++;
    }
  }

  RwTexture *pSpecTexture =
      CCustomCarEnvMapPipeline::GetFxSpecTexture(pMaterial);
  if ((passMask & CARFX_SPECMAP_PASS_BIT) && pSpecTexture) {
    VehicleShinePS2Pass &pass = passes[numPasses];
    RwCamera *pCamera = (RwCamera *)RWSRCGLOBAL(curCamera);
    RwMatrix inverseCamera, lightMatrix;
    RwV3d lightDirection;
    RwReal column[3];

    // the normal into the camera's space by the atomic's own matrix (the
    // PS2's GetCameraSpaceEnvMapLighting), and the sun's direction there
    // (PreRenderUpdate's: pDirect's frame's at)
    RwMatrixInvert(&inverseCamera, RwFrameGetLTM(RwCameraGetFrame(pCamera)));
    RwMatrixMultiply(&lightMatrix, RwFrameGetLTM(RpAtomicGetFrame(pAtomic)),
                     &inverseCamera);
    RwV3dTransformVector(&lightDirection,
                         &RwFrameGetMatrix(RpLightGetFrame(pDirect))->at,
                         &inverseCamera);
    RwV3dNormalize(&lightDirection, &lightDirection);

    MatrixColumn(&lightMatrix, 0, column);
    pass.u[0] = column[0], pass.u[1] = column[1], pass.u[2] = column[2];
    MatrixColumn(&lightMatrix, 1, column);
    pass.v[0] = column[0], pass.v[1] = column[1], pass.v[2] = column[2];
    MatrixColumn(&lightMatrix, 2, column);
    pass.w[0] = column[0], pass.w[1] = column[1], pass.w[2] = column[2];
    pass.u[3] = lightDirection.x;
    pass.v[3] = lightDirection.y;
    pass.w[3] = lightDirection.z;
    pass.texture = pSpecTexture;
    pass.specular = TRUE;
    pass.texCoords1 = FALSE;
    pass.colour =
        PassColour(SPECMAP_COLOUR * lightingMult *
                   CCustomCarEnvMapPipeline::GetFxSpecSpecularity(pMaterial));
    numPasses++;
  }

  return numPasses;
}
