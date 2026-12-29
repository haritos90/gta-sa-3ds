#include "PC_PlantsMgr.h"
#include "../Collision/ColBox.h"
#include "../Collision/ColModel.h"
#include "../Collision/ColSphere.h"
#include "../Collision/ColTriangle.h"
#include "../Collision/Collision.h"
#include "MBR/CustomBuildingDNPipeline.h"
#include "PC_GrassRenderer.h"
// AtomicModelInfo.h after the Collision headers: the original's layout places
// CAtomicModelInfo's GetIsPlantFriendly and SetIsPlantFriendly copies (5db260,
// 5db270) first, ahead of PC_PlantsMgr.h's (5db290-5db2e0). From here up to
// ColModel.h the line gives that; above ColModel.h the static _IsLocTriVisible
// (5db4e0) goes after MoveColEntToList, and below Collision.h the two copies
// stay after PC_PlantsMgr.h's
#include "../ModelInfo/AtomicModelInfo.h"

#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/General.h"
#include "../Core/Placeable.h"
#ifdef PLATFORM_3DS
#include "../Core/Game.h"
#else
#include "../Core/Renderer.h"
#include "../Core/UserSettings.h"
#include "../FrontEnd/Frontend.h"
#endif
#include "../Core/PtrList.h"
#include "../Core/Sector.h"
#include "../Core/SurfaceTable.h"
#include "../Core/TimeCycle.h"
#include "../Core/Timer.h"
#include "../Core/World.h"
#include "../Effects/fx.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Objects/ProcObjects.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/weather.h"
#include "../RwStuff/MemoryMgr.h"
#include "../RwStuff/TxdStore.h"
#include "../RwStuff/handy.h"
#include "../VU/CustomGrassPipe/PlantSurfPropMgr.h"
#ifndef PLATFORM_3DS
// Direct3D 9's d3d9.h (the Windows SDK's; the ports' stand-in) for PS2 Visuals'
// depth test (D3DRS_ZFUNC, Render)
#include <d3d9.h>
#endif
#include <stdint.h>
#include <stdio.h>
#ifdef PLATFORM_3DS
#include "../Renderer/Draw.h"
#include "core2_jobs_3ds.h"
#include "grass_3ds.h"
#include "grass_job_3ds.h"
#else
#include <stdlib.h>
#endif

// The numbers left bare in this file (#4452) are Android's literals too: the
// wind's bending (its amounts, the 4096 ms sine period and WindTabel's 16 steps
// through a 65536 cycle), the ambient colour's scale and floor (2.5f, + 64,
// clamped to 255), the lighting's 4-bit day and night halves over 30.0f, a
// triangle's 3 corners and its sphere's 1.75f, the entity cache's update every
// 32 frames, the four model sets' cases and a plant count rounded up to 8

// Android's definitions in Android's order. The original's .bss (c03980-c09168)
// has the plain ones in that order, not reversed, from m_scanCode to
// PC_PlantModelSlotTab, then the header constants and the constructed ones. The
// zero initialisers stand for that: under /Yu, a zero-initialised global comes
// after the plain ones, in definition order (docs/symptoms/2026-11-20-1342-*).
// Android's have none (K, #3296).
uint16 CPlantMgr::m_scanCode = 0;
CRGBA CPlantMgr::m_AmbientColor(255, 255, 255, 255);
float CPlantMgr::ms_fLocTriRange = PLANTMGR_LOCTRI_RANGE;
CPlantLocTri *CPlantMgr::m_UnusedLocTriListHead = nullptr;
CPlantLocTri *CPlantMgr::m_CloseLocTriListHead[NUM_PLANT_SLOTS] = {nullptr};
CPlantLocTri CPlantMgr::m_LocTrisTab[MAX_NUM_PLANT_LOCTRIS];
CPlantColEntEntry *CPlantMgr::m_UnusedColEntListHead = nullptr;
CPlantColEntEntry *CPlantMgr::m_CloseColEntListHead = nullptr;
CPlantColEntEntry CPlantMgr::m_ColEntCacheTab[MAX_NUM_PLANT_COLENTRIES];
RwTexture *CPlantMgr::PC_PlantTextureTab0[NUM_PLANT_TEXTURES_PER_SET] = {
    nullptr};
RwTexture *CPlantMgr::PC_PlantTextureTab1[NUM_PLANT_TEXTURES_PER_SET] = {
    nullptr};
RwTexture *CPlantMgr::PC_PlantTextureTab2[NUM_PLANT_TEXTURES_PER_SET] = {
    nullptr};
RwTexture *CPlantMgr::PC_PlantTextureTab3[NUM_PLANT_TEXTURES_PER_SET] = {
    nullptr};
RwTexture **CPlantMgr::PC_PlantSlotTextureTab[NUM_PLANT_SLOTS] = {nullptr};
RpAtomic *CPlantMgr::PC_PlantModelsTab0[NUM_PLANT_MODELS_PER_SET] = {nullptr};
RpAtomic *CPlantMgr::PC_PlantModelsTab1[NUM_PLANT_MODELS_PER_SET] = {nullptr};
RpAtomic *CPlantMgr::PC_PlantModelsTab2[NUM_PLANT_MODELS_PER_SET] = {nullptr};
RpAtomic *CPlantMgr::PC_PlantModelsTab3[NUM_PLANT_MODELS_PER_SET] = {nullptr};
RpAtomic **CPlantMgr::PC_PlantModelSlotTab[NUM_PLANT_SLOTS] = {nullptr};

#define SAFE_DESTROY_ATOMIC(a)                                                 \
  if (a) {                                                                     \
    RwFrame *f = RpAtomicGetFrame(a);                                          \
    if (f) {                                                                   \
      RpAtomicSetFrame(a, NULL);                                               \
      RwFrameDestroy(f);                                                       \
    }                                                                          \
    RpAtomicDestroy(a);                                                        \
    a = NULL;                                                                  \
  }

#define SAFE_DESTROY_TEXTURE(t)                                                \
  if (t) {                                                                     \
    RwTextureDestroy(t);                                                       \
    t = NULL;                                                                  \
  }

CPlantMgr::CPlantMgr() {}

CPlantMgr::~CPlantMgr() {}

#ifdef PLATFORM_3DS
static bool gPlantLocTriCacheValid;
static CVector gPlantLocTriLastCamPos;
static int32 gPlantLocTriLastArea = -1;
static uint32 gPlantLocTriLastFxQuality = 0xFFFFFFFFu;
static bool gPlantColCacheChanged = true;
static uint8 gPlantRemainingMaskPasses;

static bool8 _EntityCreatesProceduralObjects(CEntity *pEntity) {
  CCollisionData *pColData = pEntity->GetColModel().GetCollisionData();
  if (!pColData || pColData->m_nNoOfTriangles == 0)
    return false;
  const int32 count = pColData->m_nNoOfTriangles;
  for (int32 i = 0; i < count; i++) {
    if (g_surfaceInfos.CreatesObjects(
            pColData->m_pTriangleArray[i].m_nSurfaceType))
      return true;
  }
  return false;
}
#endif

void CPlantMgr::Shutdown() {
#ifdef PLATFORM_3DS
  gPlantLocTriCacheValid = false;
  gPlantColCacheChanged = true;
  gPlantRemainingMaskPasses = 0;
#endif
  {
    CPlantColEntEntry *pEntry = m_CloseColEntListHead;
    while (pEntry) {
      CPlantColEntEntry *pNextEntry = pEntry->m_pNextEntry;
      pEntry->ReleaseEntry();
      pEntry = pNextEntry;
    }
  }

  for (int32 i = 0; i < NUM_PLANT_MODELS_PER_SET; i++) {
    SAFE_DESTROY_ATOMIC(PC_PlantModelsTab0[i]);
    SAFE_DESTROY_ATOMIC(PC_PlantModelsTab1[i]);
    SAFE_DESTROY_ATOMIC(PC_PlantModelsTab2[i]);
    SAFE_DESTROY_ATOMIC(PC_PlantModelsTab3[i]);
  }

  for (int32 i = 0; i < NUM_PLANT_TEXTURES_PER_SET; i++) {
    SAFE_DESTROY_TEXTURE(PC_PlantTextureTab0[i]);
    SAFE_DESTROY_TEXTURE(PC_PlantTextureTab1[i]);
    SAFE_DESTROY_TEXTURE(PC_PlantTextureTab2[i]);
    SAFE_DESTROY_TEXTURE(PC_PlantTextureTab3[i]);
  }

  UInt32 grassTxdId = CTxdStore::FindTxdSlot("grass_pc");
  if (grassTxdId != (UInt32)-1)
    CTxdStore::RemoveTxdSlot(grassTxdId);
}

// New (#5777): the grass was made and drawn only near the camera, whatever the
// Draw Distance setting (PC's too): the plants' triangles within
// PLANTMGR_LOCTRI_RANGE (100 m), the plants on them drawn to
// GRASS_FAR_ALPHA_DIST (60 m, 30 m below the high effects quality) and faded
// out over GRASS_FAR_FADE_DIST (20 m) past it. PC's menu stopped at 1.8, where
// the hills around were drawn a few hundred metres out; at 4.0 (#5729) they're
// drawn much further, and the grass looked like it was popping in close to the
// camera, as a band of bare ground beyond it. Above 1.8 the three ranges scale
// with the setting over 1.8 (2.2 at 4.0, the near scan's scale in
// CRenderer::SetupDrawDistances), at most to PLANTMGR_LOCTRI_RANGE_LIMIT for
// the triangles; at 1.8 and below they're PC's. The fade stays a fifth of the
// far range and ends a fifth short of the triangles' edge, as PC's. The
// procedural objects (procobj.dat's bushes, rocks, rubble) are made on the same
// triangles but stay PC's: only within PLANTMGR_LOCTRI_RANGE (ProcObjectMan_c's
// pools, 512 objects and 150 dynamic ones, are sized for that, and CRenderer's
// PROC_OBJECT_FADE_DIST fades them in by it) sa.ini's [Display] GrassDistance,
// read once: 0 keeps PC's ranges. #5824 (the user's request, 2026-12-24: a
// Grass Distance slider "just like we did with the cars"): it's Display >
// Graphics > Draw Distance's Grass Distance row now, a multiplier on the ranges
// above, 1 (#5777's, the default; a sa.ini from before has 1, which means the
// same) to 3 in steps of 0.25, or 0 for PC's (the row's Off). The triangles go
// at most to PLANTMGR_LOCTRI_RANGE_LIMIT (500 m: the collision cache,
// ms_fColEntityRange, follows them to 540 m, and its pools are sized for that)
// and never past the time cycle's far clip, where nothing is seen
float CPlantMgr::ms_fColEntityRange = PLANTMGR_COLENTITY_RANGE;
#ifndef PLATFORM_3DS
static float ChosenGrassDistance = -1.0f;

static float ClampGrassDistance(float Scale) {
  if (!(Scale >= 0.5f * GRASS_DISTANCE_LOWEST)) // NaN too
    return 0.0f;
  return Scale < GRASS_DISTANCE_LOWEST    ? GRASS_DISTANCE_LOWEST
         : Scale > GRASS_DISTANCE_HIGHEST ? GRASS_DISTANCE_HIGHEST
                                          : Scale;
}
#endif

float CPlantMgr::GetGrassDistanceSetting() {
#ifdef PLATFORM_3DS
  return 0.0f;
#else
  if (ChosenGrassDistance < 0.0f) {
    char value[32];
    ChosenGrassDistance = ClampGrassDistance(
        UserSettingsGetNamed("GrassDistance", value, sizeof(value))
            ? (float)atof(value)
            : 1.0f);
  }
  return ChosenGrassDistance;
#endif
}

void CPlantMgr::SetGrassDistanceSetting(float Scale) {
#ifdef PLATFORM_3DS
  (void)Scale;
#else
  char text[16];
  ChosenGrassDistance = ClampGrassDistance(Scale);
  sprintf(text, "%.2f", ChosenGrassDistance);
  UserSettingsSetNamed("GrassDistance", text);
#endif
}

float CPlantMgr::GetRangeScale() {
#ifdef PLATFORM_3DS
  return 1.0f;
#else
  const float Setting = GetGrassDistanceSetting();
  if (Setting <= 0.0f)
    return 1.0f;
  float scale =
      CMaths::Max(1.0f, CRenderer::GetLodDistanceScale() / LOD_PC_MAX) *
      Setting;
  scale = CMaths::Min(scale, CMaths::Max(1.0f, CTimeCycle::GetFarClip() /
                                                   PLANTMGR_LOCTRI_RANGE));
  return CMaths::Max(1.0f, CMaths::Min(scale, PLANTMGR_LOCTRI_RANGE_LIMIT /
                                                  PLANTMGR_LOCTRI_RANGE));
#endif
}

// new (#5777): the triangles' and the grass's ranges for this update
// (GetRangeScale)
static void SetupRanges() {
  float scale = CPlantMgr::GetRangeScale();
  CPlantMgr::ms_fLocTriRange = PLANTMGR_LOCTRI_RANGE * scale;
  CPlantMgr::ms_fColEntityRange = CMaths::Max(
      PLANTMGR_COLENTITY_RANGE,
      CPlantMgr::ms_fLocTriRange + PLANTMGR_COLENTITY_MARGIN); // #5824
#ifndef PLATFORM_3DS
  if (GetPS2Visuals()) // #5791: the PS2's 5 m and 78 m (DrawTriPlants)
    CGrassRenderer::SetCloseFarAlphaDist(GRASS_PS2_CLOSE_ALPHA_DIST,
                                         GRASS_PS2_FAR_ALPHA_DIST * scale);
  else
#endif
    CGrassRenderer::SetCloseFarAlphaDist(GRASS_CLOSE_ALPHA_DIST,
                                         GRASS_FAR_ALPHA_DIST * scale);
  CGrassRenderer::SetFarFadeDist(GRASS_FAR_FADE_DIST * scale);
  CGrassRenderer::SetThinDist(scale > 1.0f ? GRASS_FAR_ALPHA_DIST : 0.0f);
}

bool8 CPlantMgr::PreUpdateOnceForNewCameraPos(const CVector &newCameraPos) {
  float bending;

  SetupRanges(); // #5777

  AdvanceCurrentScanCode();
  CGrassRenderer::SetCurrentScanCode(GetCurrentScanCode());

  CGrassRenderer::SetGlobalCameraPos(newCameraPos);

#ifdef PLATFORM_3DS
  const uint32 fxQuality = (uint32)g_fx.GetFxQuality();
  if (fxQuality != FX_QUALITY_LOW) {
    UpdateAmbientColor();
    bending = CalculateWindBending();
    CGrassRenderer::SetGlobalWindBending(bending);
  }
#else
  UpdateAmbientColor();

  bending = CalculateWindBending();
  CGrassRenderer::SetGlobalWindBending(bending);
#endif

  _ColEntityCache_Update(newCameraPos, false);

  _UpdateLocTris(newCameraPos, PLANTMGR_PROCESS_ALL_TRIS);
#ifdef PLATFORM_3DS
  gPlantLocTriCacheValid = true;
  gPlantLocTriLastCamPos = newCameraPos;
  gPlantLocTriLastArea = CGame::currArea;
  gPlantLocTriLastFxQuality = fxQuality;
  gPlantColCacheChanged = false;
  gPlantRemainingMaskPasses = 0;
#endif

  return true;
}

bool8 CPlantMgr::Update(const CVector &cameraPos) {
  static uint8 nUpdateEntCache = 0;
  static uint8 nLocTriSkipCounter = 0;
  float bending;

  SetupRanges(); // #5777

  AdvanceCurrentScanCode();
  CGrassRenderer::SetCurrentScanCode(GetCurrentScanCode());

  CGrassRenderer::SetGlobalCameraPos(cameraPos);

#ifdef PLATFORM_3DS
  const uint32 fxQuality = (uint32)g_fx.GetFxQuality();
  const bool fxChanged =
      !gPlantLocTriCacheValid || gPlantLocTriLastFxQuality != fxQuality;
  if (fxQuality != FX_QUALITY_LOW) {
    UpdateAmbientColor();
    bending = CalculateWindBending();
    CGrassRenderer::SetGlobalWindBending(bending);
  }

  nUpdateEntCache++;
  if ((nUpdateEntCache & 31) == 0 || fxChanged)
    _ColEntityCache_Update(cameraPos, false);
  else
    _ColEntityCache_Update(cameraPos, true);

  const int32 iTriProcessSkipMask =
      nLocTriSkipCounter++ & PLANTMGR_TRI_SKIP_MASK;
  const bool movedEnough =
      !gPlantLocTriCacheValid || gPlantColCacheChanged || fxChanged ||
      gPlantLocTriLastArea != CGame::currArea ||
      (cameraPos - gPlantLocTriLastCamPos).MagnitudeSqr() >= 1.0f;
  if (movedEnough) {
    gPlantLocTriCacheValid = true;
    gPlantLocTriLastCamPos = cameraPos;
    gPlantLocTriLastArea = CGame::currArea;
    gPlantLocTriLastFxQuality = fxQuality;
    gPlantColCacheChanged = false;
    gPlantRemainingMaskPasses = PLANTMGR_TRI_SKIP_MASK + 1;
  }

  if (gPlantRemainingMaskPasses > 0) {
    gPlantRemainingMaskPasses--;
    _UpdateLocTris(cameraPos, iTriProcessSkipMask);
  }
#else
  UpdateAmbientColor();

  bending = CalculateWindBending();
  CGrassRenderer::SetGlobalWindBending(bending);

  nUpdateEntCache++;
  if ((nUpdateEntCache & 31) == 0)
    _ColEntityCache_Update(cameraPos, false);
  else
    _ColEntityCache_Update(cameraPos, true);
  const int32 iTriProcessSkipMask =
      nLocTriSkipCounter++ & PLANTMGR_TRI_SKIP_MASK;
  _UpdateLocTris(cameraPos, iTriProcessSkipMask);
#endif

  return true;
}

void CPlantMgr::UpdateAmbientColor() {
  CVector vecAmbientColor;

  vecAmbientColor.x = CTimeCycle::GetAmbientRed();
  vecAmbientColor.y = CTimeCycle::GetAmbientGreen();
  vecAmbientColor.z = CTimeCycle::GetAmbientBlue();

#ifndef PLATFORM_3DS
  // PS2 Visuals (#5791): the PS2's, the time cycle's ambient times 1.0 with no
  // floor (its UpdateAmbientColor), which Render adds to the plants' colour.
  // PC's below (2.5 times, + 64) is never used
  if (GetPS2Visuals()) {
    m_AmbientColor.red = (uint8)CMaths::Min(vecAmbientColor.x * 255.0f, 255.0f);
    m_AmbientColor.green =
        (uint8)CMaths::Min(vecAmbientColor.y * 255.0f, 255.0f);
    m_AmbientColor.blue =
        (uint8)CMaths::Min(vecAmbientColor.z * 255.0f, 255.0f);
    return;
  }
#endif

  vecAmbientColor *= 2.5f;

  // Android's sums: cl 13 compiles each `(uint16)(c * 255.0f) + 64` to the
  // original's `64 - ftol(c * -255.0f)`
  uint16 ambientColorRed = (uint16)(vecAmbientColor.x * 255.0f) + 64;
  uint16 ambientColorGreen = (uint16)(vecAmbientColor.y * 255.0f) + 64;
  uint16 ambientColorBlue = (uint16)(vecAmbientColor.z * 255.0f) + 64;

  if (ambientColorRed > 255)
    ambientColorRed = 255;
  if (ambientColorGreen > 255)
    ambientColorGreen = 255;
  if (ambientColorBlue > 255)
    ambientColorBlue = 255;

  m_AmbientColor.red = ambientColorRed;
  m_AmbientColor.green = ambientColorGreen;
  m_AmbientColor.blue = ambientColorBlue;
}

float CPlantMgr::CalculateWindBending() {
  static uint32 RandomSeed = CGeneral::GetRandomNumber();
  float bending = 0.0f;

#ifndef PLATFORM_3DS
  // PS2 Visuals (#5791): the PS2's, a sine wave whose size grows with the
  // wind, with none of PC's steps and gusts (its CalculateWindBending)
  if (GetPS2Visuals())
    return (0.005f + 0.01f * CWeather::Wind) *
           CMaths::Sin((CTimer::GetTimeInMilliseconds() & 4095) *
                       (6.28f / 4096.0f));
#endif

  if (CWeather::Wind < 0.5f) {
    if (CWeather::Wind < 0.2f)
      bending = 0.005f * CMaths::Sin((CTimer::GetTimeInMilliseconds() & 4095) *
                                     (6.28f / 4096.0f));
    else
      bending = 0.008f * CMaths::Sin((CTimer::GetTimeInMilliseconds() & 4095) *
                                     (6.28f / 4096.0f));
  } else {
    uint32 TabelEntry65536 =
        ((CTimer::GetTimeInMilliseconds() * 8 + RandomSeed) & 0xFFFF);
    uint32 TabelEntry16 = (TabelEntry65536 >> 12) & 15;
    float Inter = (TabelEntry65536 & 4095) / 4096.0f;
    float WindValue = 1.0f + (1.0f - Inter) * WindTabel[TabelEntry16] +
                      Inter * WindTabel[(TabelEntry16 + 1) & 15];
    bending = WindValue * 0.015f * CWeather::Wind;
  }

  return bending;
}

static bool _IsLocTriVisible(CPlantLocTri *pLocTri) {
  float radius = pLocTri->m_SphereRadius;

  if (TheCamera.IsSphereVisible(pLocTri->m_Center, radius,
                                &TheCamera.GetInverseMatrix()))
    return true;

  if (TheCamera.m_bMirrorActive &&
      TheCamera.IsSphereVisible(pLocTri->m_Center, radius,
                                &TheCamera.GetMirrorInverseMatrix()))
    return true;

  return false;
}

#ifdef PLATFORM_3DS
static void PortFillGrassFrustum(PortCore2Frustum &f) {
  const RwMatrix *inv = (const RwMatrix *)&TheCamera.GetInverseMatrix();
  f.invRight[0] = inv->right.x;
  f.invRight[1] = inv->right.y;
  f.invRight[2] = inv->right.z;
  f.invUp[0] = inv->up.x;
  f.invUp[1] = inv->up.y;
  f.invUp[2] = inv->up.z;
  f.invAt[0] = inv->at.x;
  f.invAt[1] = inv->at.y;
  f.invAt[2] = inv->at.z;
  f.invPos[0] = inv->pos.x;
  f.invPos[1] = inv->pos.y;
  f.invPos[2] = inv->pos.z;
  f.mirrorActive = TheCamera.m_bMirrorActive ? 1 : 0;
  if (f.mirrorActive) {
    const RwMatrix *mir = (const RwMatrix *)&TheCamera.GetMirrorInverseMatrix();
    f.mirrorRight[0] = mir->right.x;
    f.mirrorRight[1] = mir->right.y;
    f.mirrorRight[2] = mir->right.z;
    f.mirrorUp[0] = mir->up.x;
    f.mirrorUp[1] = mir->up.y;
    f.mirrorUp[2] = mir->up.z;
    f.mirrorAt[0] = mir->at.x;
    f.mirrorAt[1] = mir->at.y;
    f.mirrorAt[2] = mir->at.z;
    f.mirrorPos[0] = mir->pos.x;
    f.mirrorPos[1] = mir->pos.y;
    f.mirrorPos[2] = mir->pos.z;
  }
  f.nearClip = CDraw::GetNearClipZ();
  f.farClip = CDraw::GetFarClipZ();
  f.leftNormalX = TheCamera.GetLeftFrustumNormal().x;
  f.leftNormalY = TheCamera.GetLeftFrustumNormal().y;
  f.topNormalY = TheCamera.GetTopFrustumNormal().y;
  f.topNormalZ = TheCamera.GetTopFrustumNormal().z;
}

void CPlantMgr::PortKickGrassJob() {
  if (!PortCore2JobsAvailable() || g_fx.GetFxQuality() == FX_QUALITY_LOW)
    return;

  PortGrassFrameBuffers *buf = PortGrassJobAcquireBuffers();
  if (!buf)
    return;

  const CVector &camPos = CGrassRenderer::PortGetCameraPos();
  PortFillGrassFrustum(buf->input.frustum);
  buf->input.camPos[0] = camPos.x;
  buf->input.camPos[1] = camPos.y;
  buf->input.camPos[2] = camPos.z;
  buf->input.closeDist = CGrassRenderer::PortGetCloseDist();
  float farDist = g_fx.GetFxQuality() >= FX_QUALITY_HIGH
                      ? CGrassRenderer::PortGetFarDist()
                      : CGrassRenderer::PortGetFarDist() * 0.5f;
  float fadeLength = GRASS_FAR_FADE_DIST;
  PortGrassReach(&farDist, &fadeLength);
  buf->input.farDist = farDist;
  buf->input.fadeLength = fadeLength;
  buf->input.windBending = CGrassRenderer::PortGetWindBending();

  const float balance = CCustomBuildingDNPipeline::m_fDNBalanceParam;
  const float invBalance = 1.0f - balance;
  int32 count = 0;

  for (int32 slot = 0; slot < NUM_PLANT_SLOTS; slot++) {
    RwTexture **ppTextures = PC_PlantSlotTextureTab[slot];
    RpAtomic **ppModels = PC_PlantModelSlotTab[slot];
    CPlantLocTri *pLocTri = m_CloseLocTriListHead[slot];
    while (pLocTri) {
      if (pLocTri->m_createsPlants) {
        CPlantSurfProp *pSurfProp =
            CPlantSurfPropMgr::GetSurfProperties(pLocTri->m_nSurfaceType);
        const float lightDay = (pLocTri->m_nLighting & 0xF) * (1.0f / 30.0f);
        const float lightNight = (pLocTri->m_nLighting >> 4) * (1.0f / 30.0f);
        const uint8 light = (uint8)(lightDay * invBalance * 255.0f +
                                    lightNight * balance * 255.0f);
        for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++) {
          CPlantSurfPropPlantData *pPlantData = &pSurfProp->m_PlantData[n];
          if (pPlantData->m_nModelID == 0xFFFF)
            continue;
          if (count >= buf->maxTris) {
            buf->valid = false;
            return;
          }
          PortGrassTriIn &dst = buf->tris[count++];
          dst.v1[0] = pLocTri->m_V1.x;
          dst.v1[1] = pLocTri->m_V1.y;
          dst.v1[2] = pLocTri->m_V1.z;
          dst.v2[0] = pLocTri->m_V2.x;
          dst.v2[1] = pLocTri->m_V2.y;
          dst.v2[2] = pLocTri->m_V2.z;
          dst.v3[0] = pLocTri->m_V3.x;
          dst.v3[1] = pLocTri->m_V3.y;
          dst.v3[2] = pLocTri->m_V3.z;
          dst.center[0] = pLocTri->m_Center.x;
          dst.center[1] = pLocTri->m_Center.y;
          dst.center[2] = pLocTri->m_Center.z;
          dst.sphereRadius = pLocTri->m_SphereRadius;
          dst.modelId = pPlantData->m_nModelID;
          dst.numPlants = (pLocTri->m_nMaxNumPlants[n] + 8) & 0xFFF8;
          dst.keptSlot =
              (int16)((pLocTri - m_LocTrisTab) * NUM_PLANTS_PER_LOCTRI + n);
          dst.slot = (uint8)slot;
          dst.intensity = pPlantData->m_nIntensity;
          dst.intensityVar = pPlantData->m_nIntensityVar;
          dst.baseR = (uint8)((uint32)pPlantData->m_rgbaColor.red * light >> 8);
          dst.baseG =
              (uint8)((uint32)pPlantData->m_rgbaColor.green * light >> 8);
          dst.baseB =
              (uint8)((uint32)pPlantData->m_rgbaColor.blue * light >> 8);
          dst.baseA = pPlantData->m_rgbaColor.alpha;
          dst.scaleX = pPlantData->m_fScaleXY;
          dst.scaleY = pPlantData->m_fScaleZ;
          dst.seed = pLocTri->m_Seed[n];
          dst.scaleVarXY = pPlantData->m_fScaleVarXY;
          dst.scaleVarZ = pPlantData->m_fScaleVarZ;
          dst.windBendScale = pPlantData->m_fWindBendScale;
          dst.windBendVar = pPlantData->m_fWindBendVar;
          dst.texturePtr = ppTextures[pPlantData->m_nTextureID];
          dst.atomicPtr = ppModels[pPlantData->m_nModelID];
        }
      }
      pLocTri = pLocTri->m_pNextTri;
    }
  }

  if (count == 0)
    return;
  buf->input.numTris = count;
  PortGrassJobSubmit(buf);
}
#else
// PS2 Visuals (#5791): a colour channel plus the ambient's, at most 255
static uint8 AddClamped(uint8 a, uint8 b) {
  const int32 sum = a + b;
  return (uint8)(sum > 255 ? 255 : sum);
}

// PS2 Visuals (#5791): the model sets the PS2 draws. Its CPlantMgr::Initialise
// loads grass0_ to grass3_ into two tables, grass2_ over grass0_ and grass3_
// over grass1_ (slots 2 and 3 share slots 0 and 1's), and gives the renderer
// slots 0, 1, 3 and one past the table's end: so sets 0 to 2 draw grass2_,
// grass3_ and grass3_ (set 3 isn't used by plants.dat). PC's models of those
// are all the same 8 blades, which the PS2 draws as 8 quads
// (CPlantMgr::Initialise has them, PC_PlantModelsTab2 and 3). PC gives every
// set grass0_, whose 32 vertices are one strip of 15 blades
static void SelectPlantModels(bool8 bPS2Visuals) {
  RpAtomic **pPCModels = CPlantMgr::PC_PlantModelSlotTab[0];
  const bool8 bPS2Models = bPS2Visuals && CPlantMgr::PC_PlantModelsTab2[0] &&
                           CPlantMgr::PC_PlantModelsTab3[0];
  CGrassRenderer::SetPlantModelsTab(PPPLANTBUF_MODEL_SET0,
                                    bPS2Models ? CPlantMgr::PC_PlantModelsTab2
                                               : pPCModels);
  CGrassRenderer::SetPlantModelsTab(PPPLANTBUF_MODEL_SET1,
                                    bPS2Models ? CPlantMgr::PC_PlantModelsTab3
                                               : pPCModels);
  CGrassRenderer::SetPlantModelsTab(PPPLANTBUF_MODEL_SET2,
                                    bPS2Models ? CPlantMgr::PC_PlantModelsTab3
                                               : pPCModels);
  CGrassRenderer::SetPlantModelsTab(PPPLANTBUF_MODEL_SET3,
                                    bPS2Models ? CPlantMgr::PC_PlantModelsTab3
                                               : pPCModels);
}
#endif

// The light is scaled by 255 in each term, which cl factors out: written as one
// product of the sum, it schedules the third colour's shr after the store of
// the second
void CPlantMgr::Render() {
  if (g_fx.GetFxQuality() == FX_QUALITY_LOW) {
#ifdef PLATFORM_3DS
    PortGrassJobCancelPending();
#endif
    return;
  }

#ifndef PLATFORM_3DS
  const bool8 bPS2Visuals = GetPS2Visuals(); // #5791
  SelectPlantModels(bPS2Visuals);
  RwUInt32 cullMode = rwCULLMODECULLBACK; // the driver writes a RwUInt32
  if (bPS2Visuals) {
    // PS2 Visuals: the GS draws every triangle, whichever way it faces, so
    // the PS2's plants show both sides of their blades; and the depth test
    // strictly less, for the two draws of CGrassRenderer::DrawTriPlants' alpha
    // test
    RwRenderStateGet(rwRENDERSTATECULLMODE, &cullMode);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
    RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  }
#endif

  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)nullptr);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                   (void *)rwALPHATESTFUNCTIONALWAYS);
#ifdef PLATFORM_3DS
  PortGrassBegin();
  if (PortGrassFrameBuffers *job = PortGrassJobTakeAndJoin()) {
#ifdef GTASA_3DS_TEST_HARNESS
    const CVector &camPos = CGrassRenderer::PortGetCameraPos();
    RwV3d camera = {camPos.x, camPos.y, camPos.z};
    PortGrassKeptView(&camera, CGrassRenderer::PortGetCloseDist() - 2.0f,
                      CGrassRenderer::PortGetWindBending());
#endif
    for (int32 i = 0; i < job->output.numTris; i++)
      CGrassRenderer::PortRenderTriFromJob(job->tris[i], job->output.tris[i],
                                           job->output.plants);
    PortGrassFlush();
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                     (void *)rwALPHATESTFUNCTIONGREATEREQUAL);
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)0);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
    return;
  }
#endif

#ifdef PLATFORM_3DS
  const float balance = CCustomBuildingDNPipeline::m_fDNBalanceParam;
  const float invBalance = 1.0f - balance;
#endif
  for (int32 slot = 0; slot < NUM_PLANT_SLOTS; slot++) {
    RwTexture **ppTextures = PC_PlantSlotTextureTab[slot];
    CPlantLocTri *pLocTri = m_CloseLocTriListHead[slot];
    int32 ePlantModelSet = PPPLANTBUF_MODEL_SET0;

    switch (slot) {
    case 0:
      ePlantModelSet = PPPLANTBUF_MODEL_SET0;
      break;
    case 1:
      ePlantModelSet = PPPLANTBUF_MODEL_SET1;
      break;
    case 2:
      ePlantModelSet = PPPLANTBUF_MODEL_SET2;
      break;
    case 3:
      ePlantModelSet = PPPLANTBUF_MODEL_SET3;
      break;
    }

    while (pLocTri) {
#ifdef PLATFORM_3DS
      if (pLocTri->m_createsPlants && _IsLocTriVisible(pLocTri)) {
        CPlantSurfProp *pSurfProp =
            CPlantSurfPropMgr::GetSurfProperties(pLocTri->m_nSurfaceType);
        const float lightDay = (pLocTri->m_nLighting & 0xF) * (1.0f / 30.0f);
        const float lightNight = (pLocTri->m_nLighting >> 4) * (1.0f / 30.0f);
        const uint8 light = (uint8)(lightDay * invBalance * 255.0f +
                                    lightNight * balance * 255.0f);

        for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++) {
          CPlantSurfPropPlantData *pPlantData = &pSurfProp->m_PlantData[n];

          if (pPlantData->m_nModelID != 0xFFFF) {
            PPTriPlant plant;

            plant.V1 = pLocTri->m_V1;
            plant.V2 = pLocTri->m_V2;
            plant.V3 = pLocTri->m_V3;
            plant.center = pLocTri->m_Center;
            plant.model_id = pPlantData->m_nModelID;
            plant.num_plants = (pLocTri->m_nMaxNumPlants[n] + 8) & 0xFFF8;
            plant.scale.x = pPlantData->m_fScaleXY;
            plant.scale.y = pPlantData->m_fScaleZ;
            plant.texture_ptr = ppTextures[pPlantData->m_nTextureID];
            plant.color = pPlantData->m_rgbaColor;

            plant.color.red = (uint32)plant.color.red * light >> 8;
            plant.color.green = (uint32)plant.color.green * light >> 8;
            plant.color.blue = (uint32)plant.color.blue * light >> 8;

            plant.intensity = pPlantData->m_nIntensity;
            plant.intensity_var = pPlantData->m_nIntensityVar;
            plant.seed = pLocTri->m_Seed[n];
            plant.scale_var_xy = pPlantData->m_fScaleVarXY;
            plant.scale_var_z = pPlantData->m_fScaleVarZ;
            plant.wind_bend_scale = pPlantData->m_fWindBendScale;
            plant.wind_bend_var = pPlantData->m_fWindBendVar;
#ifdef GTASA_3DS_TEST_HARNESS
            plant.kept_slot =
                (int16)((pLocTri - m_LocTrisTab) * NUM_PLANTS_PER_LOCTRI + n);
#endif

            CGrassRenderer::AddTriPlant(&plant, ePlantModelSet);
          }
        }
      }
#else
      if (pLocTri->m_createsPlants) {
        CPlantSurfProp *pSurfProp =
            CPlantSurfPropMgr::GetSurfProperties(pLocTri->m_nSurfaceType);

        for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++) {
          CPlantSurfPropPlantData *pPlantData = &pSurfProp->m_PlantData[n];

          if (_IsLocTriVisible(pLocTri) && pPlantData->m_nModelID != 0xFFFF) {
            float balance = CCustomBuildingDNPipeline::m_fDNBalanceParam;
            PPTriPlant plant;

            plant.V1 = pLocTri->m_V1;
            plant.V2 = pLocTri->m_V2;
            plant.V3 = pLocTri->m_V3;
            plant.center = pLocTri->m_Center;
            plant.model_id = pPlantData->m_nModelID;
            plant.num_plants = (pLocTri->m_nMaxNumPlants[n] + 8) & 0xFFF8;
            plant.scale.x = pPlantData->m_fScaleXY;
            plant.scale.y = pPlantData->m_fScaleZ;
            plant.texture_ptr = ppTextures[pPlantData->m_nTextureID];
            plant.color = pPlantData->m_rgbaColor;

            float lightDay = (pLocTri->m_nLighting & 0xF) / 30.0f;
            float lightNight = (pLocTri->m_nLighting >> 4) / 30.0f;
            uint8 light = lightDay * (1.0f - balance) * 255.0f +
                          lightNight * balance * 255.0f;
            plant.color.red = (uint32)plant.color.red * light >> 8;
            plant.color.green = (uint32)plant.color.green * light >> 8;
            plant.color.blue = (uint32)plant.color.blue * light >> 8;
            // PS2 Visuals (#5791): plus the ambient colour, at most 255
            // (UpdateAmbientColor), as the PS2's
            if (bPS2Visuals) {
              plant.color.red = AddClamped(plant.color.red, m_AmbientColor.red);
              plant.color.green =
                  AddClamped(plant.color.green, m_AmbientColor.green);
              plant.color.blue =
                  AddClamped(plant.color.blue, m_AmbientColor.blue);
            }

            plant.intensity = pPlantData->m_nIntensity;
            plant.intensity_var = pPlantData->m_nIntensityVar;
            plant.seed = pLocTri->m_Seed[n];
            plant.scale_var_xy = pPlantData->m_fScaleVarXY;
            plant.scale_var_z = pPlantData->m_fScaleVarZ;
            plant.wind_bend_scale = pPlantData->m_fWindBendScale;
            plant.wind_bend_var = pPlantData->m_fWindBendVar;

            CGrassRenderer::AddTriPlant(&plant, ePlantModelSet);
          }
        }
      }
#endif

      pLocTri = pLocTri->m_pNextTri;
    }

    CGrassRenderer::FlushTriPlantBuffer();
  }
#ifdef PLATFORM_3DS
  // Queued plants, before the state changes
  PortGrassFlush();
#endif

  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                   (void *)rwALPHATESTFUNCTIONGREATEREQUAL);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)nullptr);
#ifdef PLATFORM_3DS
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
#else
  if (bPS2Visuals) {
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)(uintptr_t)cullMode);
    RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
  }
#endif
}

static float _CalcDistanceSqrToEntity(CEntity *pEntity, const CVector &pos) {
  CColModel *pColModel = &pEntity->GetColModel();
  CVector vecSphereCenter;

  pEntity->TransformIntoWorldSpace(vecSphereCenter,
                                   pColModel->GetBoundOffset());

  CVector distVec = pos - vecSphereCenter;

  const float colRadius = pColModel->GetBoundRadius();
  float colDist = distVec.Magnitude();

  if (colDist > colRadius)
    colDist -= colRadius;

  const float colDistSqr = colDist * colDist;

  return colDistSqr;
}

#ifdef PLATFORM_3DS
// Return true when the entity bounding sphere lies completely outside plant
// placement range.
static bool8 _EntityBeyondLocTriRange(CEntity *pEntity, const CVector &camPos) {
  CColModel *pColModel = &pEntity->GetColModel();
  CVector vecSphereCenter;

  pEntity->TransformIntoWorldSpace(vecSphereCenter,
                                   pColModel->GetBoundOffset());

  const float reach =
      pColModel->GetBoundRadius() + PLANTMGR_LOCTRI_RANGE + 1.0f;

  return (camPos - vecSphereCenter).MagnitudeSqr() >= reach * reach;
}
#endif

// The quick path in an if/else with the full update, rather than its own
// return, gives the original's four pushes ahead of the test of bQuickUpdate.
// _ColEntityCache_Add's shape decides the register the head is reloaded into
// after its inlined copy (see there).
bool8 CPlantMgr::_ColEntityCache_Update(const CVector &camPos,
                                        bool8 bQuickUpdate) {
  if (bQuickUpdate) {
    CPlantColEntEntry *pEntry = m_CloseColEntListHead;
    while (pEntry) {
      CPlantColEntEntry *pNextEntry = pEntry->m_pNextEntry;
      if (!pEntry->m_pEntity) {
        pEntry->ReleaseEntry();
#ifdef PLATFORM_3DS
        gPlantColCacheChanged = true;
#endif
      }
      pEntry = pNextEntry;
    }
  } else {
    // libGTASA's DWARF has this loop's pEntry and the grid's locals in two
    // sibling blocks (no block around both), and its rows put this loop a tab
    // deeper than the else arm (the while at :4)
    {
      CPlantColEntEntry *pEntry = m_CloseColEntListHead;
      while (pEntry) {
        CPlantColEntEntry *pNextEntry = pEntry->m_pNextEntry;
        if (pEntry->m_pEntity) {
          const float distSqr =
              _CalcDistanceSqrToEntity(pEntry->m_pEntity, camPos);
#ifdef PLATFORM_3DS
          if (distSqr > PLANTMGR_COLENTITY_RANGE_SQR ||
              !pEntry->m_pEntity->IsInCurrentArea())
#else
          if (distSqr > ms_fColEntityRange * ms_fColEntityRange ||
              !pEntry->m_pEntity->IsInCurrentArea())
#endif
          {
            pEntry->ReleaseEntry();
#ifdef PLATFORM_3DS
            gPlantColCacheChanged = true;
#endif
          }
        } else {
          pEntry->ReleaseEntry();
#ifdef PLATFORM_3DS
          gPlantColCacheChanged = true;
#endif
        }
        pEntry = pNextEntry;
      }
    }

    if (!m_UnusedColEntListHead)
      return true;

    {
      const CVector vecCentre = camPos;
      // #5824: ms_fColEntityRange, PC's PLANTMGR_COLENTITY_RANGE unless Grass
      // Distance takes it further
      const float Left = vecCentre.x - ms_fColEntityRange;
      const float Bottom = vecCentre.y - ms_fColEntityRange;
      const float Right = vecCentre.x + ms_fColEntityRange;
      const float Top = vecCentre.y + ms_fColEntityRange;

      const int32 nLeft = MAX((int32)SECTOR_FROM_COORD(Left), 0);
      const int32 nBottom = MAX((int32)SECTOR_FROM_COORD(Bottom), 0);
      const int32 nRight =
          MIN((int32)SECTOR_FROM_COORD(Right), NUM_SECTORS_X - 1);
      const int32 nTop = MIN((int32)SECTOR_FROM_COORD(Top), NUM_SECTORS_Y - 1);

      CWorld::AdvanceCurrentScanCode();

      for (int32 Y = nBottom; Y <= nTop; Y++) {
        for (int32 X = nLeft; X <= nRight; X++) {
          CSector &Sector = CWorld::GetSector(X, Y);
          CPtrList &List = Sector.GetOverlapBuildingPtrList();
          CPtrNode *pNode = List.GetHeadPtr();

          while (pNode) {
            CEntity *pEntity = (CEntity *)pNode->GetPtr();
            pNode = pNode->GetNextPtr();

            if (pEntity->m_nFlags.bIsProcObject)
              continue;

            if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode()) {
              pEntity->SetScanCode(CWorld::GetCurrentScanCode());

              if (!pEntity->IsInCurrentArea())
                continue;

              CBaseModelInfo *pBaseModelInfo =
                  CModelInfo::GetModelInfo(pEntity->GetModelIndex());

              // libGTASA's DWARF has pBaseModelInfo and pAtomicModelInfo in a
              // block from SetScanCode on (+0x20a), and its rows put this test
              // and the IsInCurrentArea one a column deeper than the scan-code
              // test (779:11, 792:11); pAtomicModelInfo shares pBaseModelInfo's
              // range (r6 from +0x224), which an r15c splice gives for this if,
              // not for Android's ?: (no location). An else arm and a NULL
              // initialiser give the same DWARF and bytes
              CAtomicModelInfo *pAtomicModelInfo;
              if (pBaseModelInfo->GetModelType() == MI_TYPE_ATOMIC)
                pAtomicModelInfo = (CAtomicModelInfo *)pBaseModelInfo;
              else
                pAtomicModelInfo = nullptr;

              if (pAtomicModelInfo && pAtomicModelInfo->GetIsPlantFriendly()) {
                CPlantColEntEntry *pEntry =
                    _ColEntityCache_FindInCache(pEntity);
                if (!pEntry) {
                  const float distSqr =
                      _CalcDistanceSqrToEntity(pEntity, camPos);
                  if (distSqr <= ms_fColEntityRange * ms_fColEntityRange) {
#ifdef PLATFORM_3DS
                    // Under low FX quality, cache only entities that spawn
                    // procedural objects.
                    if (g_fx.GetFxQuality() == FX_QUALITY_LOW &&
                        !_EntityCreatesProceduralObjects(pEntity))
                      continue;
#endif
                    _ColEntityCache_Add(pEntity, false);
                    if (!m_UnusedColEntListHead)
                      return false;
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  return true;
}

CPlantColEntEntry *CPlantMgr::_ColEntityCache_FindInCache(CEntity *pEntity) {
  for (CPlantColEntEntry *pEntry = m_CloseColEntListHead; pEntry;
       pEntry = pEntry->m_pNextEntry) {
    if (pEntry->m_pEntity == pEntity)
      return pEntry;
  }

  return nullptr;
}

CPlantColEntEntry *CPlantMgr::_ColEntityCache_Add(CEntity *pEntity,
                                                  bool8 bCheckCacheFirst) {
  CPlantColEntEntry *pEntry;

  if (bCheckCacheFirst) {
    pEntry = _ColEntityCache_FindInCache(pEntity);
    if (pEntry)
      return pEntry;
  }

  // the list head tested before it's taken (Android takes it first): the copy
  // inlined into _ColEntityCache_Update then reloads the head into eax
  // afterwards, as the original does
  if (m_UnusedColEntListHead) {
    pEntry = m_UnusedColEntListHead;
    if (pEntry->AddEntry(pEntity)) {
#ifdef PLATFORM_3DS
      gPlantColCacheChanged = true;
#endif
      return pEntry;
    }
  }

  return nullptr;
}

void CPlantMgr::_ColEntityCache_Remove(CEntity *pEntity) {
  CPlantColEntEntry *pEntry = _ColEntityCache_FindInCache(pEntity);
  if (pEntry) {
    pEntry->ReleaseEntry();
#ifdef PLATFORM_3DS
    gPlantColCacheChanged = true;
#endif
  }
}

// PC's takes the count from the entry, where Android's takes it from the
// collision data: the original loads pEntry->m_nNumTris into the register it
// then decrements for the calls
bool8 CPlantMgr::_ProcessEntryCollisionDataSections(CPlantColEntEntry *pEntry,
                                                    const CVector &camPos,
                                                    int32 iTriProcessSkipMask) {
  CEntity *pEntity = pEntry->m_pEntity;
  CColModel *pColModel = &pEntity->GetColModel();
  CCollisionData *pColData = pColModel->GetCollisionData();

  if (!pColData)
    return false;

  const int32 numEntryColTris = pEntry->m_nNumTris;
  if (pColData->m_nNoOfTriangles != numEntryColTris)
    return false;

#ifdef PLATFORM_3DS
  // Skip scanning collision triangles for removal when the entity holds no
  // active plants.
  if (pEntry->m_nNumLocTris)
    _ProcessEntryCollisionDataSections_RemoveLocTris(
        pEntry, camPos, iTriProcessSkipMask, 0, numEntryColTris - 1);

  // Out of range or no free plant slots: no triangle can be added
  if (!m_UnusedLocTriListHead || _EntityBeyondLocTriRange(pEntity, camPos))
    return true;
#else
  _ProcessEntryCollisionDataSections_RemoveLocTris(
      pEntry, camPos, iTriProcessSkipMask, 0, numEntryColTris - 1);
#endif

  if (pColData->m_useColModelSections) {
    const int32 numSections = pColData->GetNoOfColModelSections();
    for (int32 i = 0; i < numSections; i++) {
      const CColModelSection &section = pColData->GetColModelSection(i);
      CVector bb[2] = {section.bb.m_vecMin, section.bb.m_vecMax};
      CVector tBB[2];

      TransformPoints(tBB, 2, pEntity->GetMatrix(), bb);

      CSphere rangeCamSphere;
      CBox sectionBBox;
      sectionBBox.Set(tBB[0], tBB[1]);
      sectionBBox.Recalc();
      rangeCamSphere.Set(ms_fLocTriRange,
                         camPos); // #5777: PC's PLANTMGR_LOCTRI_RANGE

      if (CCollision::TestSphereBox(rangeCamSphere, sectionBBox))
        _ProcessEntryCollisionDataSections_AddLocTris(
            pEntry, camPos, iTriProcessSkipMask, section.startIndex,
            section.endIndex);
    }
  } else {
    _ProcessEntryCollisionDataSections_AddLocTris(
        pEntry, camPos, iTriProcessSkipMask, 0, numEntryColTris - 1);
  }

  return true;
}

// new (#5777): PC's range test, written out in both callers: whether a
// triangle's corners, its centre or the middles of its sides are within the
// range (squared) of the camera
static bool _IsLocTriInRange(const CVector &camPos, const CVector &v1,
                             const CVector &v2, const CVector &v3,
                             const CVector &centre, float rangeSqr) {
  const CVector colDistV1 = camPos - v1;
  const CVector colDistV2 = camPos - v2;
  const CVector colDistV3 = camPos - v3;
  const CVector colDistV4 = camPos - centre;

  const CVector colDistMV12 = (colDistV1 + colDistV2) * 0.5f;
  const CVector colDistMV23 = (colDistV2 + colDistV3) * 0.5f;
  const CVector colDistMV31 = (colDistV3 + colDistV1) * 0.5f;

  return colDistV1.MagnitudeSqr() < rangeSqr ||
         colDistV2.MagnitudeSqr() < rangeSqr ||
         colDistV3.MagnitudeSqr() < rangeSqr ||
         colDistV4.MagnitudeSqr() < rangeSqr ||
         colDistMV12.MagnitudeSqr() < rangeSqr ||
         colDistMV23.MagnitudeSqr() < rangeSqr ||
         colDistMV31.MagnitudeSqr() < rangeSqr;
}

// new (#5777): whether a triangle is within PC's PLANTMGR_LOCTRI_RANGE, where
// its procedural objects are made (always, when the triangles' range is PC's)
static bool _IsLocTriInObjectRange(const CVector &camPos,
                                   const CPlantLocTri *pLocTri) {
  return CPlantMgr::ms_fLocTriRange <= PLANTMGR_LOCTRI_RANGE ||
         _IsLocTriInRange(camPos, pLocTri->m_V1, pLocTri->m_V2, pLocTri->m_V3,
                          pLocTri->m_Center, PLANTMGR_LOCTRI_RANGE_SQR);
}

void CPlantMgr::_ProcessEntryCollisionDataSections_RemoveLocTris(
    CPlantColEntEntry *pEntry, const CVector &camPos, int32 iTriProcessSkipMask,
    int32 colStartIndex, int32 colEndIndex) {
  for (int32 i = colStartIndex; i <= colEndIndex; i++) {
    {
      CPlantLocTri *pLocTri = pEntry->m_LocTriArray[i];
      // #5777: within PC's range: past it a triangle only has plants
      if (pLocTri && pLocTri->m_createsObjects && !pLocTri->m_createdObjects &&
          _IsLocTriInObjectRange(camPos, pLocTri)) {
        if (g_procObjMan.ProcessTriangleAdded(pLocTri))
          pLocTri->m_createdObjects = true;
      }
    }

    if ((unsigned int)iTriProcessSkipMask != PLANTMGR_PROCESS_ALL_TRIS) {
      if (iTriProcessSkipMask != (i & PLANTMGR_TRI_SKIP_MASK))
        continue;
    }

    CPlantLocTri *pLocTri = pEntry->m_LocTriArray[i];
    if (pLocTri) {
#ifdef PLATFORM_3DS
      if ((camPos - pLocTri->m_Center).MagnitudeSqr() <
          PLANTMGR_LOCTRI_RANGE_SQR)
        continue;
      const CVector colDistV1 = camPos - pLocTri->m_V1;
      if (colDistV1.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR)
        continue;
      const CVector colDistV2 = camPos - pLocTri->m_V2;
      if (colDistV2.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR)
        continue;
      const CVector colDistV3 = camPos - pLocTri->m_V3;
      if (colDistV3.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR)
        continue;
      const float fMidRangeSqr = 4.0f * PLANTMGR_LOCTRI_RANGE_SQR;
      if ((colDistV1 + colDistV2).MagnitudeSqr() < fMidRangeSqr)
        continue;
      if ((colDistV2 + colDistV3).MagnitudeSqr() < fMidRangeSqr)
        continue;
      if ((colDistV3 + colDistV1).MagnitudeSqr() < fMidRangeSqr)
        continue;

      pLocTri->Release();
      pEntry->m_LocTriArray[i] = NULL;
      pEntry->m_nNumLocTris--;
#else
      // #5777: the triangles' range, PC's PLANTMGR_LOCTRI_RANGE scaled
      // (GetRangeScale)
      if (!_IsLocTriInRange(camPos, pLocTri->m_V1, pLocTri->m_V2, pLocTri->m_V3,
                            pLocTri->m_Center,
                            ms_fLocTriRange * ms_fLocTriRange)) {
        pLocTri->Release();
        pEntry->m_LocTriArray[i] = nullptr;
      } else if (!_IsLocTriInObjectRange(camPos, pLocTri)) {
        // #5777: out of PC's range, its procedural objects go as on PC, and it
        // stays for its plants only
        if (!pLocTri->m_createsPlants) {
          pLocTri->Release();
          pEntry->m_LocTriArray[i] = nullptr;
        } else if (pLocTri->m_createdObjects) {
          g_procObjMan.ProcessTriangleRemoved(pLocTri);
          pLocTri->m_createdObjects = false;
        }
      }
#endif
    }
  }
}

void CPlantMgr::_ProcessEntryCollisionDataSections_AddLocTris(
    CPlantColEntEntry *pEntry, const CVector &camPos, int32 iTriProcessSkipMask,
    int32 colStartIndex, int32 colEndIndex) {
  CEntity *pEntity = pEntry->m_pEntity;
  CColModel *pColModel = &pEntity->GetColModel();
  CCollisionData *pColData = pColModel->GetCollisionData();

  if (!pColData)
    return;

#ifdef PLATFORM_3DS
  if (!m_UnusedLocTriListHead)
    return;

  int32 iStart = colStartIndex;
  int32 iStep = 1;
  if (iTriProcessSkipMask != PLANTMGR_PROCESS_ALL_TRIS) {
    const int32 mask = iTriProcessSkipMask & PLANTMGR_TRI_SKIP_MASK;
    if (iTriProcessSkipMask != mask)
      return;
    const int32 rem = ((mask - (iStart & PLANTMGR_TRI_SKIP_MASK)) +
                       (PLANTMGR_TRI_SKIP_MASK + 1)) &
                      PLANTMGR_TRI_SKIP_MASK;
    iStart += rem;
    iStep = PLANTMGR_TRI_SKIP_MASK + 1;
  }

  bool bMatReady = false;
  bool bOrtho = false;
  const CMatrix *pMat = NULL;
  CVector camLocal;
  const float fMidRangeSqr = 4.0f * PLANTMGR_LOCTRI_RANGE_SQR;

  for (int32 i = iStart; i <= colEndIndex; i += iStep) {
    if (pEntry->m_LocTriArray[i])
      continue;

    if (!m_UnusedLocTriListHead)
      break;

    CColTriangle *pColTri = &pColData->m_pTriangleArray[i];
    const bool8 createsObjects =
        g_surfaceInfos.CreatesObjects(pColTri->m_nSurfaceType);
    const bool8 createsPlants =
        (g_fx.GetFxQuality() == FX_QUALITY_LOW)
            ? false
            : g_surfaceInfos.CreatesPlants(pColTri->m_nSurfaceType);
    if (!createsPlants && !createsObjects)
      continue;

    if (!bMatReady) {
      pMat = &pEntity->GetMatrix();
      const CVector &r = pMat->GetRight();
      const CVector &f = pMat->GetForward();
      const CVector &u = pMat->GetUp();
      bOrtho = CMaths::Abs(r.MagnitudeSqr() - 1.0f) < 1e-3f &&
               CMaths::Abs(f.MagnitudeSqr() - 1.0f) < 1e-3f &&
               CMaths::Abs(u.MagnitudeSqr() - 1.0f) < 1e-3f &&
               CMaths::Abs(DotProduct(r, f)) < 1e-3f &&
               CMaths::Abs(DotProduct(r, u)) < 1e-3f &&
               CMaths::Abs(DotProduct(f, u)) < 1e-3f;
      if (bOrtho) {
        const float dx = camPos.x - pMat->tx;
        const float dy = camPos.y - pMat->ty;
        const float dz = camPos.z - pMat->tz;
        camLocal.x = dx * pMat->xx + dy * pMat->yx + dz * pMat->zx;
        camLocal.y = dx * pMat->xy + dy * pMat->yy + dz * pMat->zy;
        camLocal.z = dx * pMat->xz + dy * pMat->yz + dz * pMat->zz;
      }
      bMatReady = true;
    }

    CVector v[3];
    CVector tv[3];
    pColData->GetTrianglePoint(v[0], pColTri->m_nIndex1);
    pColData->GetTrianglePoint(v[1], pColTri->m_nIndex2);
    pColData->GetTrianglePoint(v[2], pColTri->m_nIndex3);

    bool bInRange;
    if (bOrtho) {
      // Run squared distance checks in local space so out-of-range triangles
      // skip transforms.
      const CVector d1 = camLocal - v[0];
      bInRange = (d1.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
      if (!bInRange) {
        const CVector d2 = camLocal - v[1];
        bInRange = (d2.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
        if (!bInRange) {
          const CVector d3 = camLocal - v[2];
          bInRange = (d3.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
          if (!bInRange) {
            const CVector colCenter = (v[0] + v[1] + v[2]) * (1.0f / 3.0f);
            bInRange = ((camLocal - colCenter).MagnitudeSqr() <
                        PLANTMGR_LOCTRI_RANGE_SQR) ||
                       ((d1 + d2).MagnitudeSqr() < fMidRangeSqr) ||
                       ((d2 + d3).MagnitudeSqr() < fMidRangeSqr) ||
                       ((d3 + d1).MagnitudeSqr() < fMidRangeSqr);
          }
        }
      }
      if (!bInRange)
        continue;

      tv[0] = *pMat * v[0];
      tv[1] = *pMat * v[1];
      tv[2] = *pMat * v[2];
    } else {
      TransformPoints(tv, 3, *pMat, v);
      const CVector d1 = camPos - tv[0];
      bInRange = (d1.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
      if (!bInRange) {
        const CVector d2 = camPos - tv[1];
        bInRange = (d2.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
        if (!bInRange) {
          const CVector d3 = camPos - tv[2];
          bInRange = (d3.MagnitudeSqr() < PLANTMGR_LOCTRI_RANGE_SQR);
          if (!bInRange) {
            const CVector colCenter = (tv[0] + tv[1] + tv[2]) * (1.0f / 3.0f);
            bInRange = ((camPos - colCenter).MagnitudeSqr() <
                        PLANTMGR_LOCTRI_RANGE_SQR) ||
                       ((d1 + d2).MagnitudeSqr() < fMidRangeSqr) ||
                       ((d2 + d3).MagnitudeSqr() < fMidRangeSqr) ||
                       ((d3 + d1).MagnitudeSqr() < fMidRangeSqr);
          }
        }
      }
      if (!bInRange)
        continue;
    }

    CPlantLocTri *pLocTri = m_UnusedLocTriListHead;
    if (pLocTri->Add(tv[0], tv[1], tv[2], pColTri->m_nSurfaceType,
                     pColTri->m_nLighting, createsPlants, createsObjects)) {
      pEntry->m_LocTriArray[i] = pLocTri;
      pEntry->m_nNumLocTris++;

      if (pLocTri->m_createsObjects) {
        if (g_procObjMan.ProcessTriangleAdded(pLocTri)) {
          pLocTri->m_createdObjects = true;
        } else if (!pLocTri->m_createsPlants) {
          pLocTri->Release();
          pEntry->m_LocTriArray[i] = NULL;
          pEntry->m_nNumLocTris--;
        }
      }
    }
  }
#else
  for (int32 i = colStartIndex; i <= colEndIndex; i++) {
    if ((unsigned int)iTriProcessSkipMask != PLANTMGR_PROCESS_ALL_TRIS) {
      if (iTriProcessSkipMask != (i & PLANTMGR_TRI_SKIP_MASK))
        continue;
    }

    if (pEntry->m_LocTriArray[i])
      continue;

    if (!m_UnusedLocTriListHead)
      continue;

    CVector v[3];
    CVector tv[3];
    CColTriangle *pColTri = &pColData->m_pTriangleArray[i];

    pColData->GetTrianglePoint(v[0], pColTri->m_nIndex1);
    pColData->GetTrianglePoint(v[1], pColTri->m_nIndex2);
    pColData->GetTrianglePoint(v[2], pColTri->m_nIndex3);

    TransformPoints(tv, 3, pEntity->GetMatrix(), v);

    CVector colCenter = (tv[0] + tv[1] + tv[2]) * (1.0f / 3.0f);

    // #5777: the triangles' range, PC's PLANTMGR_LOCTRI_RANGE scaled
    // (GetRangeScale)
    if (_IsLocTriInRange(camPos, tv[0], tv[1], tv[2], colCenter,
                         ms_fLocTriRange * ms_fLocTriRange)) {
      bool8 createsPlants =
          g_surfaceInfos.CreatesPlants(pColTri->m_nSurfaceType);
      bool8 createsObjects =
          g_surfaceInfos.CreatesObjects(pColTri->m_nSurfaceType);

      // #5777: past PC's range a triangle has only its plants; its procedural
      // objects are made when it comes within PC's (RemoveLocTris)
      const bool inObjectRange =
          ms_fLocTriRange <= PLANTMGR_LOCTRI_RANGE ||
          _IsLocTriInRange(camPos, tv[0], tv[1], tv[2], colCenter,
                           PLANTMGR_LOCTRI_RANGE_SQR);

      if (createsPlants || (createsObjects && inObjectRange)) {
        CPlantLocTri *pLocTri = m_UnusedLocTriListHead;
        if (pLocTri->Add(tv[0], tv[1], tv[2], pColTri->m_nSurfaceType,
                         pColTri->m_nLighting, createsPlants, createsObjects)) {
          pEntry->m_LocTriArray[i] = pLocTri;

          if (!inObjectRange && !pLocTri->m_createsPlants) {
            // #5777: no plants on it after all (Add found none), so nothing to
            // have it for yet
            pLocTri->Release();
            pEntry->m_LocTriArray[i] = nullptr;
          } else if (pLocTri->m_createsObjects && inObjectRange) {
            if (g_procObjMan.ProcessTriangleAdded(pLocTri)) {
              pLocTri->m_createdObjects = true;
            } else if (!pLocTri->m_createsPlants) {
              pLocTri->Release();
              pEntry->m_LocTriArray[i] = nullptr;
            }
          }
        }
      }
    }
  }
#endif
}

bool8 CPlantMgr::_UpdateLocTris(const CVector &camPos,
                                int32 iTriProcessSkipMask) {
  CPlantColEntEntry *pEntry = m_CloseColEntListHead;

  while (pEntry) {
    _ProcessEntryCollisionDataSections(pEntry, camPos, iTriProcessSkipMask);
    pEntry = pEntry->m_pNextEntry;
  }

  return true;
}

bool8 CPlantMgr::DbgRenderLocTris() { return true; }

bool8 CPlantMgr::DbgRenderCachedEntities(uint32 *pCountAll) { return true; }

bool8 CPlantMgr::DbgCountLocTrisAndPlants(uint32 groupID, uint32 *pCountLocTris,
                                          uint32 *pCountPlants) {
  return true;
}

bool8 CPlantMgr::DbgCountCachedEntities(uint32 *pCountAll) { return true; }

CPlantLocTri *CPlantMgr::MoveLocTriToList(CPlantLocTri **ppCurrentList,
                                          CPlantLocTri **ppNewList,
                                          CPlantLocTri *pTri) {
  if (!pTri->m_pPrevTri) {
    *ppCurrentList = pTri->m_pNextTri;
    if (*ppCurrentList)
      (*ppCurrentList)->m_pPrevTri = nullptr;
  } else if (!pTri->m_pNextTri) {
    pTri->m_pPrevTri->m_pNextTri = nullptr;
  } else {
    pTri->m_pNextTri->m_pPrevTri = pTri->m_pPrevTri;
    pTri->m_pPrevTri->m_pNextTri = pTri->m_pNextTri;
  }

  pTri->m_pNextTri = *ppNewList;
  pTri->m_pPrevTri = nullptr;
  *ppNewList = pTri;

  if (pTri->m_pNextTri)
    pTri->m_pNextTri->m_pPrevTri = pTri;

  return pTri;
}

CPlantColEntEntry *
CPlantMgr::MoveColEntToList(CPlantColEntEntry **ppCurrentList,
                            CPlantColEntEntry **ppNewList,
                            CPlantColEntEntry *pEntry) {
  if (!pEntry->m_pPrevEntry) {
    *ppCurrentList = pEntry->m_pNextEntry;
    if (*ppCurrentList)
      (*ppCurrentList)->m_pPrevEntry = nullptr;
  } else if (!pEntry->m_pNextEntry) {
    pEntry->m_pPrevEntry->m_pNextEntry = nullptr;
  } else {
    pEntry->m_pNextEntry->m_pPrevEntry = pEntry->m_pPrevEntry;
    pEntry->m_pPrevEntry->m_pNextEntry = pEntry->m_pNextEntry;
  }

  pEntry->m_pNextEntry = *ppNewList;
  pEntry->m_pPrevEntry = nullptr;
  *ppNewList = pEntry;

  if (pEntry->m_pNextEntry)
    pEntry->m_pNextEntry->m_pPrevEntry = pEntry;

  return pEntry;
}

bool8 CPlantMgr::SetPlantFriendlyFlagInAtomicMI(CAtomicModelInfo *pModelInfo) {
  CColModel *pColModel = &pModelInfo->GetColModel();

  pModelInfo->SetIsPlantFriendly(false);

  CCollisionData *pColData = pColModel->GetCollisionData();
  if (!pColData)
    return false;

  // PC tests the count before the loop, where Android doesn't
  if (pColData->m_nNoOfTriangles == 0)
    return false;

  const int32 count = pColData->m_nNoOfTriangles;
  for (int32 i = 0; i < count; i++) {
    CColTriangle *pColTri = &pColData->m_pTriangleArray[i];

    if (g_surfaceInfos.CreatesPlants(pColTri->m_nSurfaceType)) {
      pModelInfo->SetIsPlantFriendly(true);
      return true;
    }

    if (g_surfaceInfos.CreatesObjects(pColTri->m_nSurfaceType)) {
      pModelInfo->SetIsPlantFriendly(true);
      return true;
    }
  }

  return false;
}

static float _CalcLocTriArea(CPlantLocTri *pLocTri) {
  const CVector V1 = pLocTri->m_V2 - pLocTri->m_V1;
  const CVector V2 = pLocTri->m_V3 - pLocTri->m_V1;
  const CVector c = CrossProduct(V1, V2);
  const float area2 = c.Magnitude();
  return area2 * 0.5f;
}

CPlantLocTri *CPlantLocTri::Add(const RwV3d &v1, const RwV3d &v2,
                                const RwV3d &v3, uint8 nSurfaceType,
                                uint8 nLighting, bool8 createsPlants,
                                bool8 createsObjects) {
  m_V1 = v1;
  m_V2 = v2;
  m_V3 = v3;
  m_nSurfaceType = nSurfaceType;
  m_nLighting = nLighting;
  m_createsPlants = createsPlants;
  m_createsObjects = createsObjects;
  m_createdObjects = false;

  const float _1_3 = 1.0f / 3.0f;
  m_Center = CVector(v1) + CVector(v2) + CVector(v3);
  m_Center *= _1_3;

  CVector vecSphRadius = m_Center - m_V1;
  m_SphereRadius = vecSphRadius.Magnitude() * 1.75f;

  if (m_createsObjects && !m_createsPlants) {
    CPlantMgr::MoveLocTriToList(
        &CPlantMgr::m_UnusedLocTriListHead,
        &CPlantMgr::m_CloseLocTriListHead[PLANT_SLOT_OBJECTS_ONLY], this);
    return this;
  } else {
    CPlantSurfProp *pSurfProp =
        CPlantSurfPropMgr::GetSurfProperties(nSurfaceType);
    const float triArea = _CalcLocTriArea(this);

    const uint16 maxNumPlants0 = triArea * pSurfProp->m_PlantData[0].m_fDensity;
    const uint16 maxNumPlants1 = triArea * pSurfProp->m_PlantData[1].m_fDensity;
    const uint16 maxNumPlants2 = triArea * pSurfProp->m_PlantData[2].m_fDensity;

    if (maxNumPlants0 + maxNumPlants1 + maxNumPlants2 > 0) {
      m_Seed[0] = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      m_Seed[1] = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);
      m_Seed[2] = CGeneral::GetRandomNumberInRange(0.0f, 1.0f);

      m_nMaxNumPlants[0] = maxNumPlants0;
      m_nMaxNumPlants[1] = maxNumPlants1;
      m_nMaxNumPlants[2] = maxNumPlants2;

      const uint32 slotID = pSurfProp->m_nPlantSlotID;
      CPlantMgr::MoveLocTriToList(&CPlantMgr::m_UnusedLocTriListHead,
                                  &CPlantMgr::m_CloseLocTriListHead[slotID],
                                  this);
      return this;
    }

    if (m_createsObjects) {
      m_createsPlants = false;
      CPlantMgr::MoveLocTriToList(
          &CPlantMgr::m_UnusedLocTriListHead,
          &CPlantMgr::m_CloseLocTriListHead[PLANT_SLOT_OBJECTS_ONLY], this);
      return this;
    }

    return nullptr;
  }
}

void CPlantLocTri::Release() {
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
  // Release retained grass vertex buffer slots owned by this location triangle.
  PortGrassForget((int32)(this - CPlantMgr::m_LocTrisTab) *
                      NUM_PLANTS_PER_LOCTRI,
                  NUM_PLANTS_PER_LOCTRI);
#endif
  for (int32 n = 0; n < PLANTSURFPROP_NUM_PLANTS; n++)
    m_nMaxNumPlants[n] = 0;

  if (m_createdObjects)
    g_procObjMan.ProcessTriangleRemoved(this);

  if (m_createsObjects && !m_createsPlants) {
    CPlantMgr::MoveLocTriToList(
        &CPlantMgr::m_CloseLocTriListHead[PLANT_SLOT_OBJECTS_ONLY],
        &CPlantMgr::m_UnusedLocTriListHead, this);
    m_nSurfaceType = 0xFE;
  } else {
    CPlantSurfProp *pSurfProp =
        CPlantSurfPropMgr::GetSurfProperties(m_nSurfaceType);
    const uint32 slotID = pSurfProp->m_nPlantSlotID;
    CPlantMgr::MoveLocTriToList(&CPlantMgr::m_CloseLocTriListHead[slotID],
                                &CPlantMgr::m_UnusedLocTriListHead, this);
    m_nSurfaceType = 0xFF;
  }

  m_createsPlants = false;
  m_createsObjects = false;
  m_createdObjects = false;
}

CPlantColEntEntry *CPlantColEntEntry::AddEntry(CEntity *pEntity) {
  m_pEntity = pEntity;
  REGREF(pEntity, &m_pEntity);

  CColModel *pColModel = &pEntity->GetColModel();
  CCollisionData *pColData = pColModel->GetCollisionData();

  if (pColData) {
    if (pColData->m_nNoOfTriangles > 0) {
      const int32 numTris = pColData->m_nNoOfTriangles;
      m_nNumTris = numTris;
#ifdef PLATFORM_3DS
      m_nNumLocTris = 0;
#endif
      m_LocTriArray = (CPlantLocTri **)CMemoryMgr::Malloc(
          numTris * sizeof(CPlantLocTri *), 0);

      for (int32 i = 0; i < numTris; i++)
        m_LocTriArray[i] = nullptr;

      CPlantMgr::MoveColEntToList(&CPlantMgr::m_UnusedColEntListHead,
                                  &CPlantMgr::m_CloseColEntListHead, this);
      return this;
    }
  }

  return nullptr;
}

void CPlantColEntEntry::ReleaseEntry() {
  if (m_LocTriArray) {
    for (int32 i = 0; i < m_nNumTris; i++) {
      CPlantLocTri *pTri = m_LocTriArray[i];
      if (pTri)
        pTri->Release();
    }

    CMemoryMgr::Free(m_LocTriArray);
    m_LocTriArray = nullptr;
    m_nNumTris = 0;
#ifdef PLATFORM_3DS
    m_nNumLocTris = 0;
#endif
  }

  if (m_pEntity) {
    CLEAN_UP_REFERENCE(m_pEntity, &m_pEntity);
    m_pEntity = nullptr;
  }

  CPlantMgr::MoveColEntToList(&CPlantMgr::m_CloseColEntListHead,
                              &CPlantMgr::m_UnusedColEntListHead, this);
}
