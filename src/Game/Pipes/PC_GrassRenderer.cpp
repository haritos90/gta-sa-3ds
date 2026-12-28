#include "PC_GrassRenderer.h"

#include "../Core/General.h"
#include "../Effects/fx.h"
#include "../FrontEnd/Frontend.h"
#include "../Maths/Maths.h"
// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (850800-8508a0, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"
#include <stdint.h>
#ifdef PLATFORM_3DS
#include "grass_3ds.h"
#include "grass_job_3ds.h"
#endif

// The file's .bss, from c02db8: the plain globals defined last to first, then
// the header constants, then m_vecCameraPos and PPTriPlantBuffer, dynamically
// initialised, in the order they're met
CVector CGrassRenderer::m_vecCameraPos;
static RwTexture *_pPlantTexture;
float CGrassRenderer::m_closeDist;
float CGrassRenderer::m_windBending;
float CGrassRenderer::m_farDist = GRASS_DEFAULT_FAR_ALPHA_DIST;
// new (#5777): the distance past the far one the plants fade out over, PC's
// GRASS_FAR_FADE_DIST times CPlantMgr::GetRangeScale
static float m_farFadeDist = GRASS_FAR_FADE_DIST;
// new (#5777): past this (halved below the high effects quality, as the far
// distance), a triangle's plants thin out with its distance; 0 never (PC's).
// DrawTriPlants has the comment
static float m_thinDist = 0.0f;
float gfGrassThinPower = GRASS_THIN_POWER;
// libGTASA's DWARF has it as this file's static (PC_GrassRenderer.cpp:87, no
// location: mobile never reads it); the exe's .data has it right after
// m_farDist (8d1330) with 0xFFFF, so it's defined here
static uint16 m_currScanCode = 0xFFFF;

static CPPTriPlantBuffer PPTriPlantBuffer;

CGrassRenderer::CGrassRenderer() {}

CGrassRenderer::~CGrassRenderer() {}

void CGrassRenderer::Shutdown() {}

void CGrassRenderer::SetCurrentScanCode(uint16 currScanCode) {
  m_currScanCode = currScanCode;
}

void CGrassRenderer::AddTriPlant(PPTriPlant *pSrcPlant, uint32 ePlantModelSet) {
  PPTriPlantBuffer.ChangeCurrentPlantModelsSet(ePlantModelSet);

  PPTriPlant *pDstPlant = PPTriPlantBuffer.GetPPTriPlantPtr(1);

  *pDstPlant = *pSrcPlant;

  PPTriPlantBuffer.IncreaseBufferIndex(ePlantModelSet, 1);
}

void CGrassRenderer::FlushTriPlantBuffer() { PPTriPlantBuffer.Flush(); }

bool8 CGrassRenderer::SetPlantModelsTab(uint32 index, RpAtomic **plantModels) {
  return PPTriPlantBuffer.SetPlantModelsTab(index, plantModels);
}

RpAtomic **CGrassRenderer::GetPlantModelsTab(uint32 index) {
  return PPTriPlantBuffer.GetPlantModelsTab(index);
}

void CGrassRenderer::SetGlobalCameraPos(const CVector &camPos) {
  m_vecCameraPos = camPos;
}

void CGrassRenderer::SetCloseFarAlphaDist(float closeDist, float farDist) {
  m_closeDist = closeDist;
  m_farDist = farDist;
}

void CGrassRenderer::SetFarFadeDist(float fadeDist) {
  m_farFadeDist = fadeDist;
}

void CGrassRenderer::SetThinDist(float thinDist) { m_thinDist = thinDist; }

void CGrassRenderer::SetGlobalWindBending(float bending) {
  m_windBending = bending;
}

static RpMaterial *setMatColourAndTextureCB(RpMaterial *pMat, void *pData) {
  RwRGBA *pCol = (RwRGBA *)pData;

  pMat->color = *pCol;

  RwTexture *pOldTexture = pMat->texture;
  if (pOldTexture != _pPlantTexture) {
    RpMaterialSetTexture(pMat, _pPlantTexture);
  }

  return pMat;
}

static void SetMaterialColourAndTexture(RpAtomic *pAtomic, RwRGBA color,
                                        RwTexture *pTexture) {
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);

  _pPlantTexture = pTexture;

  RpGeometryForAllMaterials(pGeom, setMatColourAndTextureCB, &color);
}

// Android's body. The alpha is an if/else, as libGTASA's rows have it (the test
// at 291, the fade at 297; Android stores srcAlpha first and then overwrites
// it, reported as gtasa-android-matching#2423). The history is in the journals,
// 2026-11-07 to 2026-11-18, and the symptoms they cite.
RwBool CGrassRenderer::DrawTriPlants(PPTriPlant *triPlants,
                                     RwInt32 numTriPlants,
                                     RpAtomic **plantModelsTab,
                                     RwMatrix *pLTM) {
  int32 TriIdx;
#ifndef PLATFORM_3DS
  const bool8 bPS2Visuals = GetPS2Visuals(); // #5791
#endif

  // TriIdx is stepped in two places, the far test's arm and the end of the
  // body, not in Android's `for` header: libGTASA has the loop's one step
  // (2cd6b2) on the loop's line at the keyword's column (242:3). In r15c
  // splices of Android's file the header's `TriIdx++` keeps its `++` column and
  // a single step at the end of the body its own line; only two steps, merged
  // into one, take the keyword's column (a step-less `for` gives the same
  // rows). On PC the two steps keep the three induction pointers apart, as the
  // original's; Android's `for` merges them
  TriIdx = 0;
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
  // Supply current camera origin, close distance, and wind bend for retained
  // grass.
  {
    RwV3d camera = {m_vecCameraPos.x, m_vecCameraPos.y, m_vecCameraPos.z};
    PortGrassKeptView(&camera, m_closeDist - 2.0f, m_windBending);
  }
#endif
  while (TriIdx < numTriPlants) {
    PPTriPlant *pCurrTriPlant = &triPlants[TriIdx];

    const CVector *v1 = &pCurrTriPlant->V1;
    const CVector *v2 = &pCurrTriPlant->V2;
    const CVector *v3 = &pCurrTriPlant->V3;

    CVector diff = pCurrTriPlant->center - m_vecCameraPos;
    const float dist = diff.Magnitude();

    float farDist = 0.0f;
    if (g_fx.GetFxQuality() >= FX_QUALITY_HIGH) {
      farDist = m_farDist;
    } else {
      farDist = m_farDist * 0.5f;
    }

#ifdef PLATFORM_3DS
    // Apply custom or script-overridden grass draw reach and fade distances.
    float fadeLength = GRASS_FAR_FADE_DIST;
    PortGrassReach(&farDist, &fadeLength);
    const float farFadeLimit = farDist + fadeLength;
#else
    // #5777: over a longer fade above PC's 1.8 Draw Distance
    // (CPlantMgr::GetRangeScale), PC's GRASS_FAR_FADE_DIST at 1.8 and below
    const float farFadeDist = m_farFadeDist;
    const float farFadeLimit = farDist + farFadeDist;
#endif

#ifdef PLATFORM_3DS
    if (dist > farFadeLimit) {
      TriIdx++;
      continue;
    }
#else
    // PS2 Visuals (#5791): the PS2 fades each plant by its own distance, so a
    // triangle goes only once all of it is past the far distance
    float triRadius = 0.0f;
    if (bPS2Visuals)
      triRadius = CMaths::Sqrt(CMaths::Max(
          (*v1 - pCurrTriPlant->center).MagnitudeSqr(),
          CMaths::Max((*v2 - pCurrTriPlant->center).MagnitudeSqr(),
                      (*v3 - pCurrTriPlant->center).MagnitudeSqr())));
    if (bPS2Visuals ? dist - triRadius > farDist : dist > farFadeLimit) {
      TriIdx++;
      continue;
    }
#endif

    // the plant set's switch always sets the table
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference)
    RpAtomic *pAtomic = plantModelsTab[pCurrTriPlant->model_id];

    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);

    RwMatrix *pRwMatrix = RwFrameGetMatrix(pFrame);

    CGeneral::SetRandomSeed(pCurrTriPlant->seed);

    RwRGBA PCcolour;
    const uint8 srcAlpha = pCurrTriPlant->color.alpha;
    if (dist < farDist)
      PCcolour.alpha = srcAlpha;
    else {
#ifdef PLATFORM_3DS
      int32 alpha =
          CMaths::Floor((farFadeLimit - dist) / fadeLength * srcAlpha);
#else
      int32 alpha =
          CMaths::Floor((farFadeLimit - dist) / farFadeDist * srcAlpha);
#endif
      // #4452: the alpha and intensity clamp to a byte's 255
      alpha = CMaths::Min(alpha, 255.0f);
      alpha = CMaths::Max(alpha, 0.0f);
      PCcolour.alpha = alpha;
    }

    uint16 intensity = pCurrTriPlant->intensity;
    intensity = CMaths::Min(intensity, 255.0f);

    PCcolour.red = (pCurrTriPlant->color.red * intensity) >> 8;
    PCcolour.green = (pCurrTriPlant->color.green * intensity) >> 8;
    PCcolour.blue = (pCurrTriPlant->color.blue * intensity) >> 8;

    SetMaterialColourAndTexture(pAtomic, PCcolour, pCurrTriPlant->texture_ptr);

#ifdef PLATFORM_3DS
    const int32 count = pCurrTriPlant->num_plants;
#ifdef GTASA_3DS_TEST_HARNESS
    // Draw cached grass triangle vertices when available, or build and retain
    // them once:
    // - Building replays the exact RNG sequence; nearby plants are clipped at
    // draw time.
    PortGrassTri tri;
    tri.slot = pCurrTriPlant->kept_slot;
    tri.atomic = pAtomic;
    tri.plants = count;
    tri.seed = pCurrTriPlant->seed;
    tri.center.x = pCurrTriPlant->center.x;
    tri.center.y = pCurrTriPlant->center.y;
    tri.center.z = pCurrTriPlant->center.z;
    tri.bendLimit = CMaths::Abs(pCurrTriPlant->wind_bend_scale) *
                    (1.0f + CMaths::Abs(pCurrTriPlant->wind_bend_var));
    const PortGrassKept kept = PortGrassKeptBegin(tri);
    if (kept == PORT_GRASS_KEPT_BUILD) {
      for (int32 i = 0; i < count; i++) {
        const float s = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        const float t = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        CVector posPlant;
        GenPointInTriangle(&posPlant, v1, v2, v3, s, t);
        const float scaleXY = pCurrTriPlant->scale.x +
                              pCurrTriPlant->scale_var_xy *
                                  CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        const float scaleZ = pCurrTriPlant->scale.y +
                             pCurrTriPlant->scale_var_z *
                                 CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        const float bend =
            (1.0f + (pCurrTriPlant->wind_bend_var *
                     CGeneral::GetRandomNumberInRange(0.0f, 1.0f))) *
            pCurrTriPlant->wind_bend_scale;
        RwV3d position = {posPlant.x, posPlant.y, posPlant.z};
        PortGrassKeptPlant(&position, scaleXY, scaleZ, bend);
      }
      PortGrassKeptEnd();
    }
    if (kept != PORT_GRASS_KEPT_NONE) {
      TriIdx++;
      continue;
    }
#endif
#else
    int32 count = pCurrTriPlant->num_plants;
    // #5777: with the grass drawn further than PC's (CPlantMgr::GetRangeScale),
    // a triangle past PC's far distance has its plants thinned out by its
    // distance over that, to the power GRASS_THIN_POWER: each plant is one
    // draw, and out there a plant is a few pixels, so the full count cost a lot
    // for little. The plants kept are the first of the triangle's seeded
    // sequence, so the same ones stay as the count goes down
    const float thinDist =
        g_fx.GetFxQuality() >= FX_QUALITY_HIGH ? m_thinDist : m_thinDist * 0.5f;
    if (thinDist > 0.0f && dist > thinDist)
      count = (int32)(count * CMaths::Pow(thinDist / dist, gfGrassThinPower) +
                      0.5f);
#endif
    for (int32 i = 0; i < count; i++) {
      const float s = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      const float t = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      CVector posPlant;
      GenPointInTriangle(&posPlant, v1, v2, v3, s, t);

      CVector diff = posPlant - m_vecCameraPos;
      const float dist = diff.Magnitude();

#ifdef PLATFORM_3DS
      if (dist < m_closeDist - 2.0f) {
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        continue;
      }
#else
      // PS2 Visuals (#5791): the PS2's alpha, by the plant's own distance:
      // (far^2 - d^2) / (far^2 - close^2), clamped to 0-1, from the close
      // distance out (GRASS_PS2_CLOSE_ALPHA_DIST); PC's by the triangle's
      // centre is above. The PS2 sends that byte as the vertices' alpha, which
      // the GS takes as 0x80 = 1.0 (TFX MODULATE, then the blend's As / 0x80),
      // so on PC it's twice that; ps2Alpha is the PS2's own byte, for its
      // alpha test (below). PC's near limit (m_closeDist - 2, 1 m) isn't the
      // PS2's: it draws the plants right up to the camera
      uint8 plantAlpha = PCcolour.alpha;
      int32 ps2Alpha = 0;
      if (bPS2Visuals) {
        const float fade = (farDist * farDist - dist * dist) /
                           (farDist * farDist - m_closeDist * m_closeDist);
        ps2Alpha =
            (int32)(srcAlpha * CMaths::Min(1.0f, CMaths::Max(0.0f, fade)));
        plantAlpha = (uint8)(ps2Alpha > 127 ? 255 : 2 * ps2Alpha);
      }
      if (bPS2Visuals ? plantAlpha == 0 : dist < m_closeDist - 2.0f) {
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        if (bPS2Visuals)
          CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
        continue;
      }
#endif

      RwFrameTranslate(pFrame, &posPlant, rwCOMBINEREPLACE);

      const float variationXY = pCurrTriPlant->scale_var_xy;
      const float scaleXY =
          pCurrTriPlant->scale.x +
          variationXY * CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      pRwMatrix->right.x *= scaleXY;
      pRwMatrix->up.y *= scaleXY;

      const float variationZ = pCurrTriPlant->scale_var_z;
      const float scaleZ =
          pCurrTriPlant->scale.y +
          variationZ * CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      pRwMatrix->at.z *= scaleZ;

      const float variationBend = pCurrTriPlant->wind_bend_var;
      float bending;
#ifndef PLATFORM_3DS
      if (bPS2Visuals) {
        // PS2 Visuals (#5791): the PS2's grass program (PC_PlantsMgr.dsm,
        // grass_emit_plant) varies the bend by a random number from -1 to 1,
        // where PC's goes from 0 to 1, and bends the model before it scales
        // it, so the bend grows with the plant's width
        bending =
            (1.0f +
             variationBend *
                 (CGeneral::GetRandomNumberInRange(0.0f, 1.0f) * 2.0f - 1.0f)) *
            (m_windBending * pCurrTriPlant->wind_bend_scale) * scaleXY;
      } else
#endif
        bending = (1.0f + variationBend *
                              CGeneral::GetRandomNumberInRange(0.0f, 1.0f)) *
                  (m_windBending * pCurrTriPlant->wind_bend_scale);
      pRwMatrix->at.x = bending;
      pRwMatrix->at.y = bending;

      RwMatrixUpdate(pRwMatrix);

#ifdef PLATFORM_3DS
      if (!PortGrassAdd(pAtomic))
        RpAtomicRender(pAtomic);
#else
      if (bPS2Visuals) {
        // PS2 Visuals (#5791): the PS2's colour for each plant: the
        // triangle's (with the ambient, CPlantMgr::Render) times its
        // intensity plus a random share of intensity_var, over 256, at most
        // 1 (grass_place_plants), where PC's is the triangle's times the
        // intensity alone
        const float intensity = CMaths::Min(
            1.0f, (pCurrTriPlant->intensity +
                   pCurrTriPlant->intensity_var *
                       CGeneral::GetRandomNumberInRange(0.0f, 1.0f)) /
                      256.0f);
        RwRGBA plantColour;
        plantColour.red = (uint8)(pCurrTriPlant->color.red * intensity);
        plantColour.green = (uint8)(pCurrTriPlant->color.green * intensity);
        plantColour.blue = (uint8)(pCurrTriPlant->color.blue * intensity);
        plantColour.alpha = plantAlpha;
        SetMaterialColourAndTexture(pAtomic, plantColour,
                                    pCurrTriPlant->texture_ptr);

        // the PS2's alpha test (GRASS_PS2_ALPHA_TEST_REF): the texels at or
        // above the reference first, with their depth; then the plant again
        // without it, which draws the rest: CPlantMgr::Render has the depth
        // test strictly less, so a texel drawn the first time, at that
        // depth, isn't blended twice. A plant whose alpha is below the
        // reference has no texel above it: one draw, as PC's
        if (ps2Alpha >= GRASS_PS2_ALPHA_TEST_REF) {
          RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
          RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                           (void *)rwALPHATESTFUNCTIONGREATEREQUAL);
          RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                           (void *)(uintptr_t)(2 * GRASS_PS2_ALPHA_TEST_REF));
          RpAtomicRender(pAtomic);
          RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
          RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                           (void *)rwALPHATESTFUNCTIONALWAYS);
        }
      }

      RpAtomicRender(pAtomic);
#endif
    }
    TriIdx++;
  }

  return TRUE;
}

#ifdef PLATFORM_3DS
void CGrassRenderer::PortRenderTriFromJob(const PortGrassTriIn &in,
                                          const PortGrassTriOut &out,
                                          const PortGrassPlantOut *plants) {
  if (!out.visible)
    return;
  RpAtomic *pAtomic = (RpAtomic *)in.atomicPtr;
  RwFrame *pFrame = RpAtomicGetFrame(pAtomic);
  RwMatrix *pRwMatrix = RwFrameGetMatrix(pFrame);
  RwRGBA pcColour = {out.r, out.g, out.b, out.a};
  SetMaterialColourAndTexture(pAtomic, pcColour, (RwTexture *)in.texturePtr);

  if (out.firstPlant < 0 || !plants) {
    PPTriPlant fallback;
    fallback.V1.x = in.v1[0];
    fallback.V1.y = in.v1[1];
    fallback.V1.z = in.v1[2];
    fallback.V2.x = in.v2[0];
    fallback.V2.y = in.v2[1];
    fallback.V2.z = in.v2[2];
    fallback.V3.x = in.v3[0];
    fallback.V3.y = in.v3[1];
    fallback.V3.z = in.v3[2];
    fallback.center.x = in.center[0];
    fallback.center.y = in.center[1];
    fallback.center.z = in.center[2];
    fallback.model_id = 0;
    fallback.num_plants = in.numPlants;
    fallback.scale.x = in.scaleX;
    fallback.scale.y = in.scaleY;
    fallback.texture_ptr = (RwTexture *)in.texturePtr;
    fallback.color.red = in.baseR;
    fallback.color.green = in.baseG;
    fallback.color.blue = in.baseB;
    fallback.color.alpha = in.baseA;
    fallback.intensity = in.intensity;
    fallback.intensity_var = in.intensityVar;
    fallback.seed = in.seed;
    fallback.scale_var_xy = in.scaleVarXY;
    fallback.scale_var_z = in.scaleVarZ;
    fallback.wind_bend_scale = in.windBendScale;
    fallback.wind_bend_var = in.windBendVar;
#ifdef GTASA_3DS_TEST_HARNESS
    fallback.kept_slot = in.keptSlot;
#endif
    RpAtomic *singleTab[1] = {pAtomic};
    const uint32 nextSeed = CGeneral::GetRandomNumber();
    DrawTriPlants(&fallback, 1, singleTab, NULL);
    CGeneral::SetRandomSeed(nextSeed);
    return;
  }

  const int32 count = (int32)in.numPlants;
  const PortGrassPlantOut *list = plants + out.firstPlant;

#ifdef GTASA_3DS_TEST_HARNESS
  PortGrassTri tri;
  tri.slot = in.keptSlot;
  tri.atomic = pAtomic;
  tri.plants = count;
  tri.seed = in.seed;
  tri.center.x = in.center[0];
  tri.center.y = in.center[1];
  tri.center.z = in.center[2];
  tri.bendLimit =
      CMaths::Abs(in.windBendScale) * (1.0f + CMaths::Abs(in.windBendVar));
  const PortGrassKept kept = PortGrassKeptBegin(tri);
  if (kept == PORT_GRASS_KEPT_BUILD) {
    for (int32 i = 0; i < count; i++) {
      RwV3d position = {list[i].x, list[i].y, list[i].z};
      PortGrassKeptPlant(&position, list[i].scaleXY, list[i].scaleZ,
                         list[i].bend);
    }
    PortGrassKeptEnd();
  }
  if (kept != PORT_GRASS_KEPT_NONE)
    return;
#endif

  for (int32 i = 0; i < count; i++) {
    const PortGrassPlantOut &p = list[i];
    if (p.nearCulled)
      continue;
    RwV3d position = {p.x, p.y, p.z};
    if (!PortGrassAddPlaced(pAtomic, &position, p.scaleXY, p.scaleZ,
                            p.bending)) {
      CVector posPlant(p.x, p.y, p.z);
      RwFrameTranslate(pFrame, &posPlant, rwCOMBINEREPLACE);
      pRwMatrix->right.x *= p.scaleXY;
      pRwMatrix->up.y *= p.scaleXY;
      pRwMatrix->at.z *= p.scaleZ;
      pRwMatrix->at.x = p.bending;
      pRwMatrix->at.y = p.bending;
      RwMatrixUpdate(pRwMatrix);
      RpAtomicRender(pAtomic);
    }
  }
}
#endif

CPPTriPlantBuffer::CPPTriPlantBuffer() {
  m_currentIndex = 0;
  SetPlantModelsSet(PPPLANTBUF_MODEL_SET0);
  for (int32 i = 0; i < NUM_PPPLANTBUF_MODEL_SETS; i++)
    m_pPlantModelsTab[i] = nullptr;
}

CPPTriPlantBuffer::~CPPTriPlantBuffer() {}

void CPPTriPlantBuffer::Flush() {
  if (m_currentIndex > 0) {
    RpAtomic **plantModels;

    switch (m_plantModelsSet) {
    case PPPLANTBUF_MODEL_SET0:
      plantModels = m_pPlantModelsTab[PPPLANTBUF_MODEL_SET0];
      break;
    case PPPLANTBUF_MODEL_SET1:
      plantModels = m_pPlantModelsTab[PPPLANTBUF_MODEL_SET1];
      break;
    case PPPLANTBUF_MODEL_SET2:
      plantModels = m_pPlantModelsTab[PPPLANTBUF_MODEL_SET2];
      break;
    case PPPLANTBUF_MODEL_SET3:
      plantModels = m_pPlantModelsTab[PPPLANTBUF_MODEL_SET3];
      break;
    default:
      plantModels = nullptr;
      break;
    }

    const uint32 nextSeed = CGeneral::GetRandomNumber();

    CGrassRenderer::DrawTriPlants(m_Buffer, m_currentIndex, plantModels,
                                  nullptr);
    m_currentIndex = 0;

    CGeneral::SetRandomSeed(nextSeed);
  }
}

PPTriPlant *CPPTriPlantBuffer::GetPPTriPlantPtr(int32 amountToAdd) {
  if (m_currentIndex + amountToAdd > PPTRIPLANT_BUFFER_SIZE)
    Flush();

  return &m_Buffer[m_currentIndex];
}

void CPPTriPlantBuffer::ChangeCurrentPlantModelsSet(int32 newSet) {
  if (GetPlantModelsSet() != newSet) {
    Flush();
    SetPlantModelsSet(newSet);
  }
}

void CPPTriPlantBuffer::IncreaseBufferIndex(int32 pipeMode, int32 amount) {
  if (GetPlantModelsSet() != pipeMode)
    return;

  m_currentIndex += amount;
  if (m_currentIndex >= PPTRIPLANT_BUFFER_SIZE)
    Flush();
}

bool8 CPPTriPlantBuffer::SetPlantModelsTab(uint32 index,
                                           RpAtomic **pPlantModels) {
  if (index >= NUM_PPPLANTBUF_MODEL_SETS)
    return false;

  m_pPlantModelsTab[index] = pPlantModels;
  return true;
}

RpAtomic **CPPTriPlantBuffer::GetPlantModelsTab(uint32 index) {
  if (index >= NUM_PPPLANTBUF_MODEL_SETS)
    return nullptr;

  RpAtomic **plantModels = m_pPlantModelsTab[index];
  return plantModels;
}
