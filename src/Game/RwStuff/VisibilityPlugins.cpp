#include "VisibilityPlugins.h"
#include "../Animation/AnimManagerData.h"
#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/Game.h"
#include "../Core/ModelIndices.h"
#ifndef PLATFORM_3DS
#include "../Core/PS2Assets.h"
#endif
#include "../Core/World.h"
#include "../FrontEnd/Frontend.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ClumpModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Peds/Ped.h"
#include "../Peds/PedIK.h"
#include "../Vehicles/Vehicle.h"
#include "../Weapons/WeaponInfo.h"
#include "handy.h"
#include "lights.h"
#include <new>
#include <string.h>

#include <rphanim.h>
// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (8556e0-855780, #383)
#include "../Vehicles/handlingMgr.h"

#include "../Control/carctrl.h"
#include "../Core/Renderer.h"
#include "../Peds/population.h"
#include <stdint.h>
#ifdef PLATFORM_3DS
#include "flight_vis_3ds.h"
#include "geocache_3ds.h"
#include "ps2_dist_3ds.h"
#include "render_hooks_3ds.h"
#include "vehicle_batch_3ds.h"
#include "vehicle_lod_3ds.h"
#include "visibility_3ds.h"
#define PORT_VEHICLE_PART(part) PortVehiclePartScope portPart(part)
#else
#define PORT_VEHICLE_PART(part)
#endif

// The file's own square macro, as Android's VisibilityPlugins.cpp has it (since
// its first draft), not a stand-in for Maths.h's CMaths::Sqr, which libGTASA
// inlines in no VisibilityPlugins.cpp function. With CMaths::Sqr,
// SetRenderWareCamera, RenderPedCB and VehicleVisibilityCB differ
#define SQR(x) ((x) * (x))

#define rwID_VISIBILITYATOMIC 0x0253F200
#define rwID_VISIBILITYCLUMP 0x0253F201
#define rwID_VISIBILITYFRAME 0x0253F202

using ClumpVisibilityCallback = RwBool (*)(RpClump *);

struct AtomicVisibilityPlugin {
  int16 m_modelId;
  uint16 m_flags;
};

struct FrameVisibilityPlugin {
  s_native m_hierarchyId; // a CClumpModelInfo * (#4421)
};

struct ClumpVisibilityPlugin {
  ClumpVisibilityCallback m_visibilityCB;
  int32 m_alpha;
};

#define ATOMICPLG(atom, var)                                                   \
  (RWPLUGINOFFSET(AtomicVisibilityPlugin, atom, ms_atomicPluginOffset)->var)
#define FRAMEPLG(frame, var)                                                   \
  (RWPLUGINOFFSET(FrameVisibilityPlugin, frame, ms_framePluginOffset)->var)
#define CLUMPPLG(clump, var)                                                   \
  (RWPLUGINOFFSET(ClumpVisibilityPlugin, clump, ms_clumpPluginOffset)->var)

RwInt32 CVisibilityPlugins::ms_atomicPluginOffset = -1;
RwInt32 CVisibilityPlugins::ms_framePluginOffset = -1;
RwInt32 CVisibilityPlugins::ms_clumpPluginOffset = -1;
// real name unknown: nothing in the original refers to c88054-c88057, between
// ms_pCameraPosn and the header constants (was the end of unk_c88050); defined
// ahead of what it follows, as the precompiled header lays out the last defined
// first
int32 visibilityPluginsUnreferencedWord;
RwV3d *CVisibilityPlugins::ms_pCameraPosn;
RwCamera *CVisibilityPlugins::ms_pCamera;
// real name unknown: nothing in the original refers to c88048-c8804b, between
// ms_vehicleLod0RenderMultiPassDist and ms_pCamera (was the end of unk_c88044)
int32 visibilityPluginsUnreferencedWord2;
CLinkList<CVisibilityPlugins::AlphaObjectInfo> CVisibilityPlugins::m_alphaList;
CLinkList<CVisibilityPlugins::AlphaObjectInfo>
    CVisibilityPlugins::m_alphaBoatAtomicList;
CLinkList<CVisibilityPlugins::AlphaObjectInfo>
    CVisibilityPlugins::m_alphaEntityList;
CLinkList<CVisibilityPlugins::AlphaObjectInfo>
    CVisibilityPlugins::m_alphaUnderwaterEntityList;
CLinkList<CVisibilityPlugins::AlphaObjectInfo>
    CVisibilityPlugins::m_alphaReallyDrawLastList;
float CVisibilityPlugins::ms_vehicleLod0RenderMultiPassDist;
float CVisibilityPlugins::ms_vehicleLod0Dist;
float CVisibilityPlugins::ms_vehicleLod1Dist;
float CVisibilityPlugins::ms_bigVehicleLod0Dist;
float CVisibilityPlugins::ms_pedLodDist;
float CVisibilityPlugins::ms_pedFadeDist;
float CVisibilityPlugins::ms_cullCompsDist;
float CVisibilityPlugins::ms_cullBigCompsDist;
CLinkList<CPed *> CVisibilityPlugins::ms_weaponPedsForPC;

float gVehicleDistanceFromCamera;
static float gAngleWithHorizontal;
#ifdef PLATFORM_3DS
static float gPortVehicleLod0Dist;
static float gPortCullCompsDist;
#endif

// The float literals left bare in this file are tuning (forces, speeds,
// distances, times, scales) and arithmetic, most used once with no meaning
// beyond it. Android's VisibilityPlugins.cpp has 33 of their 33 values as
// literals too, and no name is known for them, so they stay numbers (#4452).

inline void CVisibilityPlugins::RenderVehicleCB_ControlRenderMultiPassLOD(
    RpAtomic *pAtomic, float vehicleDistanceFromCamera) {
  if (vehicleDistanceFromCamera < ms_vehicleLod0RenderMultiPassDist)
    ClearAtomicFlag(pAtomic, VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD);
  else
    SetAtomicFlag(pAtomic, VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD);
}

void *CVisibilityPlugins::AtomicConstructor(void *atom, RwInt32 offset,
                                            RwInt32 size) {
  ATOMICPLG(atom, m_modelId) = -1;
  ATOMICPLG(atom, m_flags) = 0;
  return atom;
}

void *CVisibilityPlugins::AtomicCopyConstructor(void *pDestAtom,
                                                const void *pSrcAtom,
                                                RwInt32 offset, RwInt32 size) {
  ATOMICPLG(pDestAtom, m_modelId) = ATOMICPLG(pSrcAtom, m_modelId);
  ATOMICPLG(pDestAtom, m_flags) = ATOMICPLG(pSrcAtom, m_flags);
  return pDestAtom;
}

void *CVisibilityPlugins::AtomicDestructor(void *atom, RwInt32 offset,
                                           RwInt32 size) {
  return atom;
}

void *CVisibilityPlugins::FrameConstructor(void *pFrame, RwInt32 offset,
                                           RwInt32 size) {
  FRAMEPLG(pFrame, m_hierarchyId) = 0;
  return pFrame;
}

void *CVisibilityPlugins::FrameCopyConstructor(void *pDestFrame,
                                               const void *pSrcFrame,
                                               RwInt32 offset, RwInt32 size) {
  FRAMEPLG(pDestFrame, m_hierarchyId) = FRAMEPLG(pSrcFrame, m_hierarchyId);
  return pDestFrame;
}

void *CVisibilityPlugins::FrameDestructor(void *pFrame, RwInt32 offset,
                                          RwInt32 size) {
  return pFrame;
}

void *CVisibilityPlugins::ClumpConstructor(void *pClump, RwInt32 offset,
                                           RwInt32 size) {
  CLUMPPLG(pClump, m_visibilityCB) = DefaultVisibilityCB;
  CLUMPPLG(pClump, m_alpha) = 255;
  return pClump;
}

void *CVisibilityPlugins::ClumpCopyConstructor(void *pDestClump,
                                               const void *pSrcClump,
                                               RwInt32 offset, RwInt32 size) {
  CLUMPPLG(pDestClump, m_visibilityCB) = CLUMPPLG(pSrcClump, m_visibilityCB);
  return pDestClump;
}

void *CVisibilityPlugins::ClumpDestructor(void *pClump, RwInt32 offset,
                                          RwInt32 size) {
  return pClump;
}

RwBool CVisibilityPlugins::PluginAttach() {
  ms_atomicPluginOffset = RpAtomicRegisterPlugin(
      sizeof(AtomicVisibilityPlugin), rwID_VISIBILITYATOMIC, AtomicConstructor,
      AtomicDestructor, AtomicCopyConstructor);

  ms_framePluginOffset = RwFrameRegisterPlugin(
      sizeof(FrameVisibilityPlugin), rwID_VISIBILITYFRAME, FrameConstructor,
      FrameDestructor, FrameCopyConstructor);

  ms_clumpPluginOffset = RpClumpRegisterPlugin(
      sizeof(ClumpVisibilityPlugin), rwID_VISIBILITYCLUMP, ClumpConstructor,
      ClumpDestructor, ClumpCopyConstructor);

  return (ms_atomicPluginOffset != -1 && ms_clumpPluginOffset != -1);
}

#ifdef PLATFORM_3DS
// Keep the sorted alpha entity list compact within console static memory
// limits.
#define ALPHA_ENTITY_LIST_SIZE 400
#else
#define ALPHA_ENTITY_LIST_SIZE                                                 \
  (MAX_VISIBLE_ENTITY_PTRS + MAX_VISIBLE_LOD_PTRS +                            \
   200) // #5741's; the name is ours
#endif

// New (#5827): the sorted entity list's links in its order, nearest first, so
// that an entity's place in it is found by bisection. PC's InsertSorted walks
// the list from its nearest entry to the first as far as or further than the
// new one, which is fine for the few dozen entities PC put in it; with
// DrawDistanceToFog (#5729) the draw-last and fading entities in view over a
// city in clear weather are a thousand or more (1,100 from 250 m over Los
// Santos at 18:30 in EXTRASUNNY_COUNTRYSIDE), and those walks took 3 ms of
// every frame. The bisection finds the same link (the first as far or further:
// the list is in order), so the list and what's drawn are PC's. Real names
// unknown: new
static CLink<CVisibilityPlugins::AlphaObjectInfo>
    *AlphaEntityOrder[ALPHA_ENTITY_LIST_SIZE];
static int32 NumAlphaEntityOrder;

static CLink<CVisibilityPlugins::AlphaObjectInfo> *
InsertIntoAlphaEntityList(CLinkList<CVisibilityPlugins::AlphaObjectInfo> &list,
                          const CVisibilityPlugins::AlphaObjectInfo &info) {
  int32 low = 0, high = NumAlphaEntityOrder;
  while (low < high) {
    int32 middle = (low + high) / 2;
    if (AlphaEntityOrder[middle]->item >= info)
      high = middle;
    else
      low = middle + 1;
  }
  CLink<CVisibilityPlugins::AlphaObjectInfo> *pNewLink = list.InsertBefore(
      low < NumAlphaEntityOrder ? AlphaEntityOrder[low] : list.GetLast(), info);
  if (pNewLink == nullptr)
    return nullptr;
  memmove(&AlphaEntityOrder[low + 1], &AlphaEntityOrder[low],
          (NumAlphaEntityOrder - low) * sizeof(AlphaEntityOrder[0]));
  AlphaEntityOrder[low] = pNewLink;
  NumAlphaEntityOrder++;
  return pNewLink;
}

void CVisibilityPlugins::Initialise() {
  m_alphaList.Init(20);
  m_alphaList.GetFirst()->item.dist = 0.0f;
  m_alphaList.GetLast()->item.dist = 100000000.0f;

  m_alphaBoatAtomicList.Init(20);
  m_alphaBoatAtomicList.GetFirst()->item.dist = 0.0f;
  m_alphaBoatAtomicList.GetLast()->item.dist = 100000000.0f;

  // #5741: PC held 200 entities here. With #5729's Draw Distance above 1.8
  // several hundred fade at once in a street, and a full list made
  // InsertEntityIntoSortedList fail: a vehicle was then drawn in
  // RenderEverythingBarRoads' loop at its alpha test reference of 140, not
  // RenderEntity's 100, which took out its windows (and the translucent parts
  // of whatever else didn't fit). Every entity this list takes comes from the
  // render lists, so it holds as many as they do, and PC's 200 more for the
  // draw-last ones
  m_alphaEntityList.Init(ALPHA_ENTITY_LIST_SIZE);
  m_alphaEntityList.GetFirst()->item.dist = 0.0f;
  m_alphaEntityList.GetLast()->item.dist = 100000000.0f;

  m_alphaUnderwaterEntityList.Init(100);
  m_alphaUnderwaterEntityList.GetFirst()->item.dist = 0.0f;
  m_alphaUnderwaterEntityList.GetLast()->item.dist = 100000000.0f;

  m_alphaReallyDrawLastList.Init(50);
  m_alphaReallyDrawLastList.GetFirst()->item.dist = 0.0f;
  m_alphaReallyDrawLastList.GetLast()->item.dist = 100000000.0f;

  ms_weaponPedsForPC.Init(100);
}

void CVisibilityPlugins::Shutdown() {
  m_alphaList.Shutdown();
  m_alphaBoatAtomicList.Shutdown();
  m_alphaEntityList.Shutdown();
  m_alphaUnderwaterEntityList.Shutdown();
  m_alphaReallyDrawLastList.Shutdown();
  ms_weaponPedsForPC.Shutdown();
}

// Fix from SilentPatch (MIT, by Silent): weapons are visible through a vehicle
// window, and holding a weapon no longer lights other objects wrongly. The
// original draws every ped's weapon here, after the whole scene: a vehicle's
// windows, drawn with the vehicle (RenderOneNonRoad's RenderAlphaAtomics), had
// written their depth by then, so a weapon behind one was hidden. It also
// called each ped's SetupLighting without its RemoveLighting, so the last ped's
// lights stayed on for whatever was drawn next. Now CPed::Render draws the
// weapon with the ped, under the ped's own lighting, and this pass draws only
// the muzzle flashes, each ped's lighting set up and removed around its flash.
static void RenderOneWeapon(CPed *pPed, RwFrame *pWeaponFrame, bool bWeapon,
                            bool bMuzzleFlash, bool bLHand) {
  RwFrameUpdateObjects(pWeaponFrame);

  if (bWeapon) {
    // the flash atomic is only drawn by the flash pass
    pPed->ResetGunFlashAlpha();
    RpClumpRender(pPed->m_pWeaponClump);
  }

  if (bMuzzleFlash && pPed->m_pWeaponFlashFrame) {
    pPed->SetGunFlashAlpha(bLHand);

    RpAtomic *pFlashAtomic =
        (RpAtomic *)GetFirstObject(pPed->m_pWeaponFlashFrame);
    if (pFlashAtomic && (RpAtomicGetFlags(pFlashAtomic) & rpATOMICRENDER))
      RpAtomicRender(pFlashAtomic);
  }
}

void CVisibilityPlugins::RenderWeaponForPed(CPed *pPed, bool bWeapon,
                                            bool bMuzzleFlash) {
  if (!pPed->m_pWeaponClump)
    return;

  int32 boneTag = pPed->GetWeapon()->GetWeaponType() == WEAPONTYPE_PARACHUTE
                      ? BONETAG_SPINE1
                      : BONETAG_R_HAND;
  RpHAnimHierarchy *pHierarchy =
      GetAnimHierarchyFromSkinClump((RpClump *)pPed->m_pRwObject);
  RwFrame *pWeaponFrame = RpClumpGetFrame(pPed->m_pWeaponClump);
  RwMatrix *pWeaponMatrix = RwFrameGetMatrix(pWeaponFrame);

#ifdef PLATFORM_3DS
  if (bWeapon || pPed->m_nGunFlashBlendAmount > 0) {
    *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(
        pHierarchy)[RpHAnimIDGetIndex(pHierarchy, boneTag)];

    if (pPed->GetWeapon()->GetWeaponType() == WEAPONTYPE_PARACHUTE) {
      RwV3d parachuteOffset = {0.1f, -0.15f, 0.0f};
      RwMatrixTranslate(pWeaponMatrix, &parachuteOffset, rwCOMBINEPRECONCAT);
      RwMatrixRotate(pWeaponMatrix, &CPedIK::YaxisIK, 90.0f,
                     rwCOMBINEPRECONCAT);
    }

    RenderOneWeapon(pPed, pWeaponFrame, bWeapon, bMuzzleFlash, false);
  }

  if ((bWeapon || pPed->m_nGunFlashBlendAmount2 > 0) &&
      CWeaponInfo::GetWeaponInfo(pPed->GetWeapon()->GetWeaponType(),
                                 pPed->GetWeaponSkill())
          ->IsWeaponFlagSet(WEAPONINFO_TWIN_PISTOL)) {
    *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(
        pHierarchy)[RpHAnimIDGetIndex(pHierarchy, BONETAG_L_HAND)];

    RwV3d axis = {1.0f, 0.0f, 0.0f};
    RwMatrixRotate(pWeaponMatrix, &axis, 180.0f, rwCOMBINEPRECONCAT);

    RwV3d trans = {0.04f, -0.05f, 0.0f};
    RwMatrixTranslate(pWeaponMatrix, &trans, rwCOMBINEPRECONCAT);

    RenderOneWeapon(pPed, pWeaponFrame, bWeapon, bMuzzleFlash, true);
  }
#else
  *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(
      pHierarchy)[RpHAnimIDGetIndex(pHierarchy, boneTag)];

  if (pPed->GetWeapon()->GetWeaponType() == WEAPONTYPE_PARACHUTE) {
    RwV3d parachuteOffset = {0.1f, -0.15f, 0.0f};
    RwMatrixTranslate(pWeaponMatrix, &parachuteOffset, rwCOMBINEPRECONCAT);
    RwMatrixRotate(pWeaponMatrix, &CPedIK::YaxisIK, 90.0f, rwCOMBINEPRECONCAT);
  }

  RenderOneWeapon(pPed, pWeaponFrame, bWeapon, bMuzzleFlash, false);

  if (CWeaponInfo::GetWeaponInfo(pPed->GetWeapon()->GetWeaponType(),
                                 pPed->GetWeaponSkill())
          ->IsWeaponFlagSet(WEAPONINFO_TWIN_PISTOL)) {
    *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(
        pHierarchy)[RpHAnimIDGetIndex(pHierarchy, BONETAG_L_HAND)];

    RwV3d axis = {1.0f, 0.0f, 0.0f};
    RwMatrixRotate(pWeaponMatrix, &axis, 180.0f, rwCOMBINEPRECONCAT);

    RwV3d trans = {0.04f, -0.05f, 0.0f};
    RwMatrixTranslate(pWeaponMatrix, &trans, rwCOMBINEPRECONCAT);

    RenderOneWeapon(pPed, pWeaponFrame, bWeapon, bMuzzleFlash, true);
  }
#endif

  if (bMuzzleFlash)
    pPed->ResetGunFlashAlpha();
}

#ifdef PLATFORM_3DS
struct PortDeferredPedWeapon {
  CPed *ped;
  PortCapturedWorldLights lights;
  bool disableBackfaceCull;
};

static const int32 PORT_MAX_DEFERRED_PED_WEAPONS = 128;
static PortDeferredPedWeapon
    gPortDeferredPedWeapons[PORT_MAX_DEFERRED_PED_WEAPONS];
static int32 gPortDeferredPedWeaponCount = 0;
static bool gPortDeferPedWeaponsActive = false;

void CVisibilityPlugins::PortBeginDeferredPedWeapons() {
  gPortDeferredPedWeaponCount = 0;
  gPortDeferPedWeaponsActive = true;
}

bool CVisibilityPlugins::PortDeferPedWeapon(CPed *pPed) {
  if (!gPortDeferPedWeaponsActive ||
      gPortDeferredPedWeaponCount >= PORT_MAX_DEFERRED_PED_WEAPONS)
    return false;

  PortDeferredPedWeapon &entry =
      gPortDeferredPedWeapons[gPortDeferredPedWeaponCount++];
  entry.ped = pPed;
  PortCaptureWorldLights(&entry.lights);
  entry.disableBackfaceCull = !pPed->m_nFlags.bBackfaceCulled;
  return true;
}

// Draw deferred ped weapons consecutively after opaque ped bodies to minimize
// GPU shader switches.
void CVisibilityPlugins::PortEndAndRenderDeferredPedWeapons() {
  gPortDeferPedWeaponsActive = false;
  const int32 count = gPortDeferredPedWeaponCount;
  gPortDeferredPedWeaponCount = 0;
  if (count <= 0)
    return;

  for (int32 i = 0; i < count; i++) {
    const PortDeferredPedWeapon &entry = gPortDeferredPedWeapons[i];
    CPed *pPed = entry.ped;
    if (!pPed || !pPed->m_pWeaponClump)
      continue;

    PortEntityScope outerEntity = PortEnterEntity(pPed);
    PortApplyCapturedWorldLights(&entry.lights);

    UInt32 savedAlphaTestRef = 1;
    const bool isPlayer = pPed->IsPlayer();
    if (isPlayer) {
      RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedAlphaTestRef);
      RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)1);
    }
    if (entry.disableBackfaceCull)
      RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);

    RenderWeaponForPed(pPed, true, false);

    if (entry.disableBackfaceCull)
      RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
    if (isPlayer)
      RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                       (void *)savedAlphaTestRef);

    PortVisibilityLeave(outerEntity);
    PortRenderPartPoint();
  }

  RemoveExtraDirectionalLights(NULL);
  SetAmbientColours();
  DeActivateDirectional();
}
#endif

void CVisibilityPlugins::RenderWeaponPedsForPC() {
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)20);

  for (CLink<CPed *> *pLink = ms_weaponPedsForPC.GetLast()->GetPrevious();
       pLink != ms_weaponPedsForPC.GetFirst(); pLink = pLink->GetPrevious()) {
    CPed *pPed = pLink->item;
    if (!pPed || !pPed->m_pWeaponClump)
      continue;
#ifdef PLATFORM_3DS
    if (!pPed->m_pWeaponFlashFrame || (pPed->m_nGunFlashBlendAmount <= 0 &&
                                       pPed->m_nGunFlashBlendAmount2 <= 0))
      continue;
#endif

    bool bResetLighting = pPed->SetupLighting();
    RenderWeaponForPed(pPed, false, true);
    pPed->RemoveLighting(bResetLighting);
  }
}

void CVisibilityPlugins::SetModelInfoIndex(RpAtomic *pAtomic, int32 index) {
  ATOMICPLG(pAtomic, m_modelId) = index;
}

int32 CVisibilityPlugins::GetModelInfoIndex(RpAtomic *pAtomic) {
  return ATOMICPLG(pAtomic, m_modelId);
}

CBaseModelInfo *CVisibilityPlugins::GetModelInfo(RpAtomic *pAtomic) {
  int16 index = ATOMICPLG(pAtomic, m_modelId);
  if (index == -1)
    return nullptr;

  return CModelInfo::GetModelInfo(index);
}

void CVisibilityPlugins::SetAtomicId(RpAtomic *pAtomic, int32 id) {
  ATOMICPLG(pAtomic, m_flags) = id;
}

void CVisibilityPlugins::SetAtomicFlag(RpAtomic *pAtomic, uint16 flag) {
  ATOMICPLG(pAtomic, m_flags) |= flag;
}

// libGTASA DWARF: VisibilityPlugins.cpp:678 (was setAtomicVisibilityFlagsCB,
// the label's name)
static RpAtomic *setClumpForAllAtomicsFlagCB(RpAtomic *pAtomic, void *data) {
  CVisibilityPlugins::SetAtomicFlag(pAtomic, (uint32)(u_native)data);
  return pAtomic;
}

void CVisibilityPlugins::SetClumpForAllAtomicsFlag(RpClump *pClump, int32 id) {
  RpClumpForAllAtomics(pClump, setClumpForAllAtomicsFlagCB,
                       (void *)(intptr_t)id);
}

void CVisibilityPlugins::ClearAtomicFlag(RpAtomic *pAtomic, uint16 flag) {
  ATOMICPLG(pAtomic, m_flags) &= ~flag;
}

// libGTASA DWARF: VisibilityPlugins.cpp:702 (was clearAtomicVisibilityFlagsCB,
// the label's name)
static RpAtomic *clearClumpForAllAtomicsFlagCB(RpAtomic *pAtomic, void *data) {
  CVisibilityPlugins::ClearAtomicFlag(pAtomic, (uint32)(u_native)data);
  return pAtomic;
}

void CVisibilityPlugins::ClearClumpForAllAtomicsFlag(RpClump *pClump,
                                                     int32 id) {
  RpClumpForAllAtomics(pClump, clearClumpForAllAtomicsFlagCB,
                       (void *)(intptr_t)id);
}

int32 CVisibilityPlugins::GetAtomicId(RpAtomic *pAtomic) {
  return ATOMICPLG(pAtomic, m_flags);
}

void CVisibilityPlugins::SetUserValue(RpAtomic *pAtomic, uint16 value) {
  ATOMICPLG(pAtomic, m_flags) = value;
}

uint16 CVisibilityPlugins::GetUserValue(RpAtomic *pAtomic) {
  return ATOMICPLG(pAtomic, m_flags);
}

void CVisibilityPlugins::SetupVehicleVariables(RpClump *pClump) {
  if (RwObjectGetType(pClump) != rpCLUMP)
    return;

  RwFrame *pCarFrame = RpClumpGetFrame(pClump);
  RwV3d result;

  gVehicleDistanceFromCamera = GetDistanceSquaredFromCamera(pCarFrame);

  RwV3dSub(&result, ms_pCameraPosn,
           RwMatrixGetPos(RwFrameGetMatrix(pCarFrame)));

  gAngleWithHorizontal = CMaths::ATan2(
      result.z, CMaths::Sqrt(result.x * result.x + result.y * result.y));
#ifdef PLATFORM_3DS
  gPortVehicleLod0Dist = ms_vehicleLod0Dist;
  gPortCullCompsDist = ms_cullCompsDist;
#endif
}

RpMaterial *SetAlphaCB(RpMaterial *pMaterial, void *pData) {
  RpMaterialGetColor(pMaterial)->alpha = (RwUInt8)(uint32)(u_native)pData;
  return pMaterial;
}

RpAtomic *CVisibilityPlugins::RenderWheelAtomicCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_WHEEL);
#ifdef PLATFORM_3DS
  // Skip rendering vehicle wheels beyond the vehicle LOD0 threshold for each
  // vehicle class.
  if (!PortVehicleLodFarWheels()) {
    CVehicleModelInfo *pModelInfo =
        (CVehicleModelInfo *)GetClumpModelInfo(RpAtomicGetClump(pAtomic));
    int32 vehicleClass =
        pModelInfo ? pModelInfo->GetVehicleClass() : VEHICLE_TYPE_CAR;
    bool big = vehicleClass == VEHICLE_TYPE_PLANE ||
               vehicleClass == VEHICLE_TYPE_FAKE_PLANE ||
               vehicleClass == VEHICLE_TYPE_TRAIN;
    if (gVehicleDistanceFromCamera >=
        (big ? ms_bigVehicleLod0Dist : ms_vehicleLod0Dist))
      return pAtomic;
  }
  // Render all four vehicle wheels together on the first callback and skip the
  // rest.
  if (!PortVehicleWheelSetBegin(pAtomic))
    return pAtomic;
  AtomicDefaultRenderCallBack(pAtomic);
  PortVehicleWheelSetEnd();
  return pAtomic;
#endif
  AtomicDefaultRenderCallBack(pAtomic);
  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderObjNormalAtomic(RpAtomic *pAtomic) {
  RwMatrix *pAtomMatrix = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
  RwV3d result;
  float len;

  RwV3dSub(&result, RwMatrixGetPos(pAtomMatrix), ms_pCameraPosn);

  len = RwV3dLength(&result);

  // Line 820's columns put the dot product test first (LLVM swaps the two
  // tests).
  float dotProduct = RwV3dDotProduct(&result, RwMatrixGetUp(pAtomMatrix));
  if (dotProduct < -0.3f * len && len > 8.0f)
    return pAtomic;

  AtomicDefaultRenderCallBack(pAtomic);
  return pAtomic;
}

// PC's: Android's fades with a shader's alpha modulation, and this lowers the
// materials' alpha around the render
void CVisibilityPlugins::RenderAtomicWithAlpha(RpAtomic *pAtomic, int32 alpha) {
  // Render opaque atomics directly without material-alpha overrides or geometry
  // flag toggles.
  if (alpha >= 255) {
    AtomicDefaultRenderCallBack(pAtomic);
    return;
  }

  uint8 materialAlphas[152];
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
  uint32 oldFlags = RpGeometryGetFlags(pGeometry);
  int32 i;
#ifdef PLATFORM_3DS
  // Apply distance-fade alpha in shader state so static materials stay intact
  // for kept commands.
  const uint8 clampedAlpha = alpha < 0 ? 0 : (alpha > 255 ? 255 : (uint8)alpha);
  if (PortPipeUsesAlphaOverride(pAtomic)) {
    PortGeoCachePushFadeAlpha(pGeometry, oldFlags, clampedAlpha);
    AtomicDefaultRenderCallBack(pAtomic);
    PortGeoCachePopAlphaOverride();
    return;
  }
#endif

  RpGeometrySetFlags(pGeometry, oldFlags | rpGEOMETRYMODULATEMATERIALCOLOR);

  for (i = 0; i < RpGeometryGetNumMaterials(pGeometry); i++) {
    RwRGBA *pColor =
        (RwRGBA *)RpMaterialGetColor(RpGeometryGetMaterial(pGeometry, i));
    materialAlphas[i] = pColor->alpha;
    if (pColor->alpha > alpha)
      pColor->alpha = alpha;
  }

#ifdef PLATFORM_3DS
  PortGeoCachePushAlphaOverride(pGeometry, oldFlags, materialAlphas, i);
#endif
  AtomicDefaultRenderCallBack(pAtomic);
#ifdef PLATFORM_3DS
  PortGeoCachePopAlphaOverride();
#endif

  while (i--)
    ((RwRGBA *)RpMaterialGetColor(RpGeometryGetMaterial(pGeometry, i)))->alpha =
        materialAlphas[i];

  RpGeometrySetFlags(pGeometry, oldFlags);
}

// PC's has no GetFadeDistMult
int32 CVisibilityPlugins::CalculateFadingAtomicAlpha(CBaseModelInfo *pModelInfo,
                                                     CEntity *pEntity,
                                                     float dist) {
  float fadeDist = 20.0f;
#ifdef PLATFORM_3DS
  const bool isTopLevelBigLod =
      !pEntity->GetLod() && pEntity->m_nFlags.bIsBIGBuilding;
  const float rawLodDist =
      isTopLevelBigLod ? pModelInfo->GetLodDistanceUnscaled() *
                             CRenderer::GetBigLodDistMultiplier()
                       : pModelInfo->GetLodDistance();
  float lodDist = CMaths::Min(rawLodDist,
                              CRenderer::ms_fFarClipPlane +
                                  pModelInfo->GetColModel().GetBoundRadius());
#else
  float lodDist = CMaths::Min(pModelInfo->GetLodDistance(),
                              CRenderer::ms_fFarClipPlane +
                                  pModelInfo->GetColModel().GetBoundRadius());
#endif
  float ratio; // at function level, as libGTASA's DWARF (852; no row: no
               // initialiser)

  if (!pEntity->GetLod()) {
    float lodDistUnscaled =
        CMaths::Min(pModelInfo->GetLodDistanceUnscaled(), lodDist);
    if (lodDistUnscaled > 150.0f)
      fadeDist = lodDistUnscaled / 15.0f + 10.0f;

    if (pEntity->m_nFlags.bIsBIGBuilding)
      lodDist *= CRenderer::GetLowLodDistanceScale();
  }
  // #5734: the range CRenderer::SetupMapEntityVisibility draws to, which
  // DrawDistanceToFog (#5729) takes further out. PC's own range here put an
  // entity drawn past it below 0: the int alpha then wrapped round in the
  // material colour's 8 bits (RenderAtomicWithAlpha), so a rock or a hillside
  // drawn over its LOD went from see-through to solid and back as the camera
  // moved, and looked like its lighting changing. Without DrawDistanceToFog
  // it's PC's range
  lodDist = CRenderer::GetMapEntityDrawDistance(pEntity, pModelInfo, lodDist);
  // #5782: SetupMapEntityVisibility's fade length, FogFadePercent of the range
  // with DrawDistanceToFog
  fadeDist = CRenderer::GetMapEntityFadeLength(lodDist, fadeDist);

#ifdef PLATFORM_3DS
  const float flightFadeBlend = CRenderer::PortGetFlightFoliageFadeBlend();
  const float flightAltScale = CRenderer::PortGetFlightFoliageAltScale();
  if ((flightFadeBlend > 0.0f || flightAltScale < 1.0f) &&
      CRenderer::PortIsShortRangeNonLodFoliage(
          pEntity, pModelInfo, pEntity->GetLod(),
          pModelInfo->GetLodDistanceUnscaled())) {
    fadeDist = PortFlightFoliageFadeWidth(fadeDist, lodDist, flightFadeBlend);
    return PortFlightFoliageAlpha(dist, lodDist, fadeDist, flightAltScale,
                                  pModelInfo->GetAlpha());
  }
#endif

  ratio = (lodDist + 20.0f - dist) / fadeDist;
  if (ratio > 1.0f)
    ratio = 1.0f;
  if (ratio < 0.0f) // #5734: never below 0, where the material's 8-bit alpha
                    // wrapped round
    ratio = 0.0f;

  // #5782: times the entity's fade in (FogFadeInMs), 1 when it has none or it's
  // done
  return ratio * pModelInfo->GetAlpha() *
         (CRenderer::GetEntityFadeInAlpha(pEntity) / 255.0f);
}

void CVisibilityPlugins::SetupRenderFadingAtomic(CBaseModelInfo *pModelInfo,
                                                 int32 alpha) {
  if (pModelInfo->GetDrawAdditive())
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
}

void CVisibilityPlugins::ResetRenderFadingAtomic(CBaseModelInfo *pModelInfo) {
  if (pModelInfo->GetDrawAdditive())
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
}

void CVisibilityPlugins::RenderFadingAtomic(CBaseModelInfo *pModelInfo,
                                            RpAtomic *pAtomic, int32 alpha) {
  SetupRenderFadingAtomic(pModelInfo, alpha);
  RenderAtomicWithAlpha(pAtomic, alpha);
  ResetRenderFadingAtomic(pModelInfo);
}

RpAtomic *CVisibilityPlugins::RenderAtomicWithAlphaCB(RpAtomic *pAtomic,
                                                      void *pAlpha) {
  if (!(RpAtomicGetFlags(pAtomic) & rpATOMICRENDER))
    return pAtomic;

  RenderAtomicWithAlpha(pAtomic, *(int32 *)pAlpha);
  return pAtomic;
}

void CVisibilityPlugins::RenderFadingClump(CBaseModelInfo *pModelInfo,
                                           RpClump *pClump, int32 alpha) {
  SetupRenderFadingAtomic(pModelInfo, alpha);
  RpClumpForAllAtomics(pClump, RenderAtomicWithAlphaCB, &alpha);
  ResetRenderFadingAtomic(pModelInfo);
}

RpAtomic *
CVisibilityPlugins::RenderVehicleReallyLowDetailCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_LOW);
  if (gVehicleDistanceFromCamera >= ms_vehicleLod0Dist) {
    SetAtomicFlag(pAtomic, VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD);

    uint32 alpha = GetClumpAlpha(RpAtomicGetClump(pAtomic));

    if (alpha == 255)
      AtomicDefaultRenderCallBack(pAtomic);
    else
      RenderAtomicWithAlpha(pAtomic, alpha);
  }

  return pAtomic;
}

float CVisibilityPlugins::GetDotProductWithCameraVector(RwMatrix *pMatrix,
                                                        RwMatrix *pCarMatrix,
                                                        uint32 atomicId) {
  RwV3d result;
  float dotProduct;
  float dotProduct2;

  RwV3dSub(&result, RwMatrixGetPos(pMatrix), ms_pCameraPosn);

  if (atomicId & (VEHICLE_ATOMIC_FRONT | VEHICLE_ATOMIC_REAR))
    dotProduct = RwV3dDotProduct(&result, RwMatrixGetUp(pCarMatrix));
  else if (atomicId & (VEHICLE_ATOMIC_LEFT | VEHICLE_ATOMIC_RIGHT))
    dotProduct = RwV3dDotProduct(&result, RwMatrixGetRight(pCarMatrix));
  else
    dotProduct = 0.0f;

  if (atomicId & (VEHICLE_ATOMIC_REAR | VEHICLE_ATOMIC_LEFT))
    dotProduct = -dotProduct;

  const float tailgatMul = 2.5f;
  const float doorsMul = 0.25f;

  if (atomicId & VEHICLE_ATOMIC_TOP) {
    if (atomicId & (VEHICLE_ATOMIC_REARDOOR | VEHICLE_ATOMIC_FRONTDOOR))
      dotProduct +=
          doorsMul * RwV3dDotProduct(&result, RwMatrixGetAt(pCarMatrix));
    else
      dotProduct +=
          tailgatMul * RwV3dDotProduct(&result, RwMatrixGetAt(pCarMatrix));
  }

  if (atomicId & (VEHICLE_ATOMIC_REARDOOR | VEHICLE_ATOMIC_FRONTDOOR)) {
    if (atomicId & VEHICLE_ATOMIC_REARDOOR)
      dotProduct2 = -RwV3dDotProduct(&result, RwMatrixGetUp(pCarMatrix));
    else if (atomicId & VEHICLE_ATOMIC_FRONTDOOR)
      dotProduct2 = RwV3dDotProduct(&result, RwMatrixGetUp(pCarMatrix));

    // both products are set before the tests
    // NOLINTNEXTLINE(clang-analyzer-core.UndefinedBinaryOperatorResult)
    if (dotProduct < 0.0f && dotProduct2 < 0.0f)
      dotProduct += dotProduct2;

    // both products are set before the tests
    // NOLINTNEXTLINE(clang-analyzer-core.UndefinedBinaryOperatorResult)
    if (dotProduct > 0.0f && dotProduct2 > 0.0f)
      dotProduct += dotProduct2;
  }

  return dotProduct;
}

#ifdef PLATFORM_3DS
static void RenderVehiclePanelBatchAlpha(void *pObj, float dist) {
  (void)dist;
  PortVehiclePanelBatchBeginAlphaOnly();
  AtomicDefaultRenderCallBack((RpAtomic *)pObj);
  PortVehiclePanelBatchEndAlphaOnly();
}
#endif

RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_BODY);
  if (gVehicleDistanceFromCamera < ms_vehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);
#ifdef PLATFORM_3DS
    if (PortVehiclePanelBatchSkipAtomic(pAtomic))
      return pAtomic;
#endif

    RwFrame *pCarFrame = RpClumpGetFrame(RpAtomicGetClump(pAtomic));
    int32 atomicId = GetAtomicId(pAtomic);

    if (gVehicleDistanceFromCamera > ms_cullCompsDist &&
        !(atomicId & VEHICLE_ATOMIC_DONTCULL) && gAngleWithHorizontal < 0.2f) {
      RwMatrix *pMatrix = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
      float dotProduct = GetDotProductWithCameraVector(
          pMatrix, RwFrameGetLTM(pCarFrame), atomicId);

      if (dotProduct > 0.0f &&
          ((atomicId & VEHICLE_ATOMIC_FLAT) ||
           dotProduct * dotProduct > gVehicleDistanceFromCamera * 0.1f))
        return pAtomic;
    }

#ifdef PLATFORM_3DS
    const bool deferAlpha = PortVehiclePanelBatchHasDeferredAlpha(pAtomic);
    if (deferAlpha)
      PortVehiclePanelBatchSetDeferAlpha(true);
    AtomicDefaultRenderCallBack(pAtomic);
    if (deferAlpha) {
      PortVehiclePanelBatchSetDeferAlpha(false);
      AlphaObjectInfo info;
      info.pObj = pAtomic;
      info.RenderFn = RenderVehiclePanelBatchAlpha;
      info.dist = gVehicleDistanceFromCamera - 0.0001f;
      if (m_alphaList.InsertSorted(info) == NULL)
        RenderVehiclePanelBatchAlpha(pAtomic, info.dist);
    }
#else
    AtomicDefaultRenderCallBack(pAtomic);
#endif
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_vehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);
#ifdef PLATFORM_3DS
    if (PortVehiclePanelBatchSkipAtomic(pAtomic))
      return pAtomic;
#endif

    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);

    RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
    int32 atomicId = GetAtomicId(pAtomic);
    float dotProduct = GetDotProductWithCameraVector(
        pMatrix, RwFrameGetLTM(pCarFrame), atomicId);

    if (gVehicleDistanceFromCamera > ms_cullCompsDist &&
        !(atomicId & VEHICLE_ATOMIC_DONTCULL) && gAngleWithHorizontal < 0.2f &&
        dotProduct > 0.0f) {
      if ((atomicId & VEHICLE_ATOMIC_FLAT) ||
          dotProduct * dotProduct > gVehicleDistanceFromCamera * 0.1f)
        return pAtomic;
    }

    if (atomicId & VEHICLE_ATOMIC_ALPHA) {
      if (!InsertAtomicIntoSortedList(pAtomic,
                                      gVehicleDistanceFromCamera - 0.0001f))
        AtomicDefaultRenderCallBack(pAtomic);
    } else {
      if (!InsertAtomicIntoSortedList(pAtomic,
                                      gVehicleDistanceFromCamera + dotProduct))
        AtomicDefaultRenderCallBack(pAtomic);
    }
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderHeliRotorAlphaCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_bigVehicleLod0Dist) {
    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);
    RwV3d result;
    float dotProduct;
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);
    RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
    RwMatrix *pCarMatrix = RwFrameGetLTM(pCarFrame);

    RwV3dSub(&result, RwMatrixGetPos(pMatrix), ms_pCameraPosn);
    dotProduct = RwV3dDotProduct(&result, RwMatrixGetAt(pCarMatrix));

    if (!InsertAtomicIntoSortedList(pAtomic, gVehicleDistanceFromCamera +
                                                 dotProduct * 20.0f))
      AtomicDefaultRenderCallBack(pAtomic);
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderHeliTailRotorAlphaCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_vehicleLod0Dist) {
    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);
    RwV3d result;
    float dotProduct;
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);
    RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
    RwMatrix *pCarMatrix = RwFrameGetLTM(pCarFrame);

    RwV3dSub(&result, RwMatrixGetPos(pMatrix), ms_pCameraPosn);
    dotProduct = -RwV3dDotProduct(&result, RwMatrixGetRight(pCarMatrix)) -
                 RwV3dDotProduct(&result, RwMatrixGetUp(pCarMatrix));

    if (!InsertAtomicIntoSortedList(pAtomic,
                                    gVehicleDistanceFromCamera + dotProduct))
      AtomicDefaultRenderCallBack(pAtomic);
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderTrainHiDetailCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_BODY);
  if (gVehicleDistanceFromCamera < ms_bigVehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    RwFrame *pCarFrame = RpClumpGetFrame(RpAtomicGetClump(pAtomic));
    int32 atomicId = GetAtomicId(pAtomic);

    if (gVehicleDistanceFromCamera > ms_cullCompsDist &&
        !(atomicId & VEHICLE_ATOMIC_DONTCULL) && gAngleWithHorizontal < 0.2f) {
      RwMatrix *pMatrix = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
      float dotProduct = GetDotProductWithCameraVector(
          pMatrix, RwFrameGetLTM(pCarFrame), atomicId);

      if (dotProduct > 0.0f &&
          ((atomicId & VEHICLE_ATOMIC_FLAT) ||
           dotProduct * dotProduct > gVehicleDistanceFromCamera * 0.1f))
        return pAtomic;
    }

    AtomicDefaultRenderCallBack(pAtomic);
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderTrainHiDetailAlphaCB(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_bigVehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);

    RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
    int32 atomicId = GetAtomicId(pAtomic);
    float dotProduct = GetDotProductWithCameraVector(
        pMatrix, RwFrameGetLTM(pCarFrame), atomicId);

    if (gVehicleDistanceFromCamera > ms_cullCompsDist &&
        !(atomicId & VEHICLE_ATOMIC_DONTCULL) && gAngleWithHorizontal < 0.2f &&
        dotProduct > 0.0f) {
      if ((atomicId & VEHICLE_ATOMIC_FLAT) ||
          dotProduct * dotProduct > gVehicleDistanceFromCamera * 0.1f)
        return pAtomic;
    }

    if (atomicId & VEHICLE_ATOMIC_ALPHA) {
      if (!InsertAtomicIntoSortedList(pAtomic, gVehicleDistanceFromCamera))
        AtomicDefaultRenderCallBack(pAtomic);
    } else {
      if (!InsertAtomicIntoSortedList(pAtomic,
                                      gVehicleDistanceFromCamera + dotProduct))
        AtomicDefaultRenderCallBack(pAtomic);
    }
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderVehicleReallyLowDetailCB_BigVehicle(
    RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_LOW);
  if (gVehicleDistanceFromCamera >= ms_bigVehicleLod0Dist)
    AtomicDefaultRenderCallBack(pAtomic);

  return pAtomic;
}

RpAtomic *
CVisibilityPlugins::RenderVehicleHiDetailCB_BigVehicle(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_BODY);
  if (gVehicleDistanceFromCamera < ms_bigVehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);

    if (gVehicleDistanceFromCamera > ms_cullBigCompsDist &&
        !(GetAtomicId(pAtomic) & VEHICLE_ATOMIC_DONTCULL) &&
        gAngleWithHorizontal < 0.2f) {
      RwMatrix *pMatrix = RwFrameGetLTM(RpAtomicGetFrame(pAtomic));

      if (GetDotProductWithCameraVector(pMatrix, RwFrameGetLTM(pCarFrame),
                                        GetAtomicId(pAtomic)) > 0.0f)
        return pAtomic;
    }

    AtomicDefaultRenderCallBack(pAtomic);
  }

  return pAtomic;
}

RpAtomic *
CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_BigVehicle(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_bigVehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RwFrame *pCarFrame = RpClumpGetFrame(pClump);
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);

    RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
    int32 atomicId = GetAtomicId(pAtomic);
    float dotProduct = GetDotProductWithCameraVector(
        pMatrix, RwFrameGetLTM(pCarFrame), atomicId);

    if (gVehicleDistanceFromCamera > ms_cullBigCompsDist &&
        !(atomicId & VEHICLE_ATOMIC_DONTCULL) && gAngleWithHorizontal < 0.2f &&
        dotProduct > 0.0f) {
      if ((atomicId & VEHICLE_ATOMIC_FLAT) ||
          dotProduct * dotProduct > gVehicleDistanceFromCamera * 0.1f)
        return pAtomic;
    }

    if (atomicId & VEHICLE_ATOMIC_ALPHA) {
      if (!InsertAtomicIntoSortedList(pAtomic,
                                      gVehicleDistanceFromCamera - 0.0001f))
        AtomicDefaultRenderCallBack(pAtomic);
    } else {
      if (!InsertAtomicIntoSortedList(pAtomic,
                                      gVehicleDistanceFromCamera + dotProduct))
        AtomicDefaultRenderCallBack(pAtomic);
    }
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderVehicleLoDetailCB_Boat(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_LOW);
  if (gVehicleDistanceFromCamera >= ms_vehicleLod0Dist) {
    SetAtomicFlag(pAtomic, VEHICLE_ATOMIC_PIPE_NO_EXTRA_PASSES_LOD);

    RpClump *pClump = RpAtomicGetClump(pAtomic);
    uint32 alpha = GetClumpAlpha(pClump);

    if (alpha == 255)
      AtomicDefaultRenderCallBack(pAtomic);
    else
      RenderAtomicWithAlpha(pAtomic, alpha);
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB_Boat(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_BODY);
  if (gVehicleDistanceFromCamera < ms_vehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    AtomicDefaultRenderCallBack(pAtomic);
  }

  return pAtomic;
}

RpAtomic *
CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_Boat(RpAtomic *pAtomic) {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  if (gVehicleDistanceFromCamera < ms_vehicleLod0Dist) {
    RenderVehicleCB_ControlRenderMultiPassLOD(pAtomic,
                                              gVehicleDistanceFromCamera);

    if (GetAtomicId(pAtomic) & VEHICLE_ATOMIC_ALPHA) {
      if (!InsertAtomicIntoBoatSortedList(pAtomic, gVehicleDistanceFromCamera))
        AtomicDefaultRenderCallBack(pAtomic);
    } else {
      AtomicDefaultRenderCallBack(pAtomic);
    }
  }

  return pAtomic;
}

RpMaterial *SetTextureCB(RpMaterial *pMaterial, void *pData) {
  RpMaterialSetTexture(pMaterial, (RwTexture *)pData);
  return pMaterial;
}

RpAtomic *CVisibilityPlugins::RenderPlayerCB(RpAtomic *pAtomic) {
  RwTexture *pTexture = CWorld::Players[0].m_pSkinTexture;
  if (pTexture)
    RpGeometryForAllMaterials(RpAtomicGetGeometry(pAtomic), SetTextureCB,
                              pTexture);

  AtomicDefaultRenderCallBack(pAtomic);
  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderPedCB(RpAtomic *pAtomic) {
  RpClump *pClump = RpAtomicGetClump(pAtomic);
  float len = GetDistanceSquaredFromCamera(RpClumpGetFrame(pClump));

  if (len < ms_pedLodDist) {
    uint32 alpha = GetClumpAlpha(pClump);

    if (alpha == 255)
      AtomicDefaultRenderCallBack(pAtomic);
    else
      RenderAtomicWithAlpha(pAtomic, alpha);
  }

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderFadingClumpCB(RpAtomic *pAtomic) {
  RpClump *pClump = RpAtomicGetClump(pAtomic);
  uint32 alpha = GetClumpAlpha(pClump);

  if (alpha == 255)
    AtomicDefaultRenderCallBack(pAtomic);
  else
    RenderAtomicWithAlpha(pAtomic, alpha);

  return pAtomic;
}

RpAtomic *CVisibilityPlugins::RenderWeaponCB(RpAtomic *pAtomic) {
  RpClump *pClump = RpAtomicGetClump(pAtomic);
  CClumpModelInfo *pModelInfo = GetClumpModelInfo(pClump);
  float len = GetDistanceSquaredFromCamera(RpClumpGetFrame(pClump));
  float lodDist = pModelInfo->GetLodDistance();

  if (len < lodDist * lodDist)
    AtomicDefaultRenderCallBack(pAtomic);

  return pAtomic;
}

void CVisibilityPlugins::SetAtomicRenderCallback(
    RpAtomic *pAtomic, RpAtomicCallBackRender renderCB) {
  if (renderCB == nullptr)
    renderCB = AtomicDefaultRenderCallBack;

  RpAtomicSetRenderCallBack(pAtomic, renderCB);
}

void CVisibilityPlugins::SetRenderWareCamera(RwCamera *pCamera) {
  ms_pCamera = pCamera;
  ms_pCameraPosn = RwMatrixGetPos(RwFrameGetMatrix(RwCameraGetFrame(pCamera)));

  ms_cullCompsDist = SQR(TheCamera.LODDistMultiplier * 20.0f);
  ms_cullBigCompsDist = SQR(TheCamera.LODDistMultiplier * 50.0f);

  ms_vehicleLod0RenderMultiPassDist =
      2.0f * SQR(TheCamera.GenerationDistMultiplier * 45.0f);
  ms_vehicleLod0Dist = 2.0f * SQR(TheCamera.GenerationDistMultiplier * 70.0f);
  // #5824: the vehicles' and the peds' drawn distances (past them they aren't
  // drawn) times Car and Pedestrian Spawn Distance, as the distances they're
  // made and removed at (CCarCtrl, CPopulation): 1 is PC's
  ms_vehicleLod1Dist = 2.0f * SQR(TheCamera.GenerationDistMultiplier * 150.0f *
                                  CCarCtrl::GetCarSpawnDistScale());
  ms_bigVehicleLod0Dist =
      2.0f * SQR(TheCamera.GenerationDistMultiplier * 150.0f);
#ifdef PLATFORM_3DS
  // Scale vehicle LOD thresholds to match PS2 screen-space pixel sizes on 3DS.
  float lodScale = PortVehicleLodScale();
  ms_vehicleLod0Dist *= lodScale * lodScale;
  ms_bigVehicleLod0Dist *= lodScale * lodScale;
  gPortVehicleLod0Dist = ms_vehicleLod0Dist;
  gPortCullCompsDist = ms_cullCompsDist;
#endif

  ms_pedLodDist = 2.0f * SQR(TheCamera.LODDistMultiplier * 60.0f *
                             CPopulation::GetPedSpawnDistScale());
  ms_pedFadeDist = 2.0f * SQR(TheCamera.LODDistMultiplier * 70.0f);
#ifdef PLATFORM_3DS
  if (PortPs2VisibilityActive()) {
    PortPs2ApplyVisibilityScale(&ms_vehicleLod0RenderMultiPassDist,
                                &ms_vehicleLod0Dist, &ms_vehicleLod1Dist,
                                &ms_bigVehicleLod0Dist, &ms_pedLodDist,
                                &ms_pedFadeDist);
    gPortVehicleLod0Dist = ms_vehicleLod0Dist;
  }
#endif
}

RwBool CVisibilityPlugins::IsAtomicVisible(RpAtomic *pAtomic) {
  RwSphere sphere;
  sphere = *RpAtomicGetBoundingSphere(pAtomic);
  RwV3dTransformPoints(&sphere.center, &sphere.center, 1,
                       RwFrameGetMatrix(RpAtomicGetFrame(pAtomic)));
  return RwCameraFrustumTestSphere(ms_pCamera, &sphere) != rwSPHEREOUTSIDE;
}

void CVisibilityPlugins::SetFrameHierarchyId(RwFrame *pFrame, s_native value) {
  FRAMEPLG(pFrame, m_hierarchyId) = value;
}

s_native CVisibilityPlugins::GetFrameHierarchyId(RwFrame *pFrame) {
  return FRAMEPLG(pFrame, m_hierarchyId);
}

RwBool CVisibilityPlugins::DefaultVisibilityCB(RpClump *pClump) { return TRUE; }

RwBool CVisibilityPlugins::FrustumSphereCB(RpClump *pClump) {
  RwSphere sphere;
  RwFrame *pFrame = RpClumpGetFrame(pClump);
  CClumpModelInfo *pModel = (CClumpModelInfo *)GetFrameHierarchyId(pFrame);

  sphere.radius = pModel->GetColModel().GetBoundRadius();
  sphere.center.x = (pModel->GetColModel().GetBoundOffset()).x;
  sphere.center.y = pModel->GetColModel().GetBoundSphere().m_vecCentre.y;
  sphere.center.z = pModel->GetColModel().GetBoundSphere().m_vecCentre.z;

  RwV3dTransformPoints(&sphere.center, &sphere.center, 1,
                       RwFrameGetLTM(pFrame));

  return (RwCameraFrustumTestSphere(ms_pCamera, &sphere) != rwSPHEREOUTSIDE);
}

RwBool CVisibilityPlugins::VehicleVisibilityCB(RpClump *pClump) {
  if (GetDistanceSquaredFromCamera(RpClumpGetFrame(pClump)) >
      ms_vehicleLod1Dist)
    return FALSE;

  return FrustumSphereCB(pClump);
}

RwBool CVisibilityPlugins::VehicleVisibilityCB_BigVehicle(RpClump *pClump) {
  return FrustumSphereCB(pClump);
}

void CVisibilityPlugins::SetClumpModelInfo(RpClump *pClump,
                                           CClumpModelInfo *pModelInfo) {
  SetFrameHierarchyId(RpClumpGetFrame(pClump), (s_native)pModelInfo);

  if (pModelInfo->GetModelType() == MI_TYPE_VEHICLE) {
    int32 type = ((CVehicleModelInfo *)pModelInfo)->GetVehicleClass();

    if (type == VEHICLE_TYPE_TRAIN || type == VEHICLE_TYPE_FAKE_PLANE)
      CLUMPPLG(pClump, m_visibilityCB) = VehicleVisibilityCB_BigVehicle;
    else
      CLUMPPLG(pClump, m_visibilityCB) = VehicleVisibilityCB;
  }
}

CClumpModelInfo *CVisibilityPlugins::GetClumpModelInfo(RpClump *pClump) {
  return (CClumpModelInfo *)GetFrameHierarchyId(RpClumpGetFrame(pClump));
}

RwBool CVisibilityPlugins::IsClumpVisible(RpClump *pClump) {
  return CLUMPPLG(pClump, m_visibilityCB)(pClump);
}

void CVisibilityPlugins::SetClumpAlpha(RpClump *pClump, int32 alpha) {
  CLUMPPLG(pClump, m_alpha) = alpha;
}

int32 CVisibilityPlugins::GetClumpAlpha(RpClump *pClump) {
  return CLUMPPLG(pClump, m_alpha);
}

#ifdef PLATFORM_3DS
bool PortVehicleBatchViewQuery(RpClump *clump, int *outAlpha, float *outDistSq,
                               float *outLod0Dist, float *outCullCompsDist,
                               float *outAngleHoriz) {
  if (!clump)
    return false;
  if (outAlpha)
    *outAlpha = CVisibilityPlugins::GetClumpAlpha(clump);
  if (outDistSq)
    *outDistSq = gVehicleDistanceFromCamera;
  if (outLod0Dist)
    *outLod0Dist = gPortVehicleLod0Dist;
  if (outCullCompsDist)
    *outCullCompsDist = gPortCullCompsDist;
  if (outAngleHoriz)
    *outAngleHoriz = gAngleWithHorizontal;
  return true;
}
#endif

void CVisibilityPlugins::InitAlphaAtomicList() { m_alphaList.Clear(); }

void CVisibilityPlugins::InitAlphaEntityList() {
  m_alphaEntityList.Clear();
  NumAlphaEntityOrder = 0; // #5827
  m_alphaBoatAtomicList.Clear();
  m_alphaUnderwaterEntityList.Clear();
  m_alphaReallyDrawLastList.Clear();
}

Bool8 CVisibilityPlugins::InsertAtomicIntoSortedList(RpAtomic *pAtomic,
                                                     float dist) {
  AlphaObjectInfo info;
  info.pObj = pAtomic;
  info.RenderFn = RenderAtomic;
  info.dist = dist;

  return m_alphaList.InsertSorted(info) != nullptr;
}

Bool8 CVisibilityPlugins::InsertAtomicIntoBoatSortedList(RpAtomic *pAtomic,
                                                         float dist) {
  AlphaObjectInfo info;
  info.pObj = pAtomic;
  info.RenderFn = RenderAtomic;
  info.dist = dist;

  return m_alphaBoatAtomicList.InsertSorted(info) != nullptr;
}

Bool8 CVisibilityPlugins::InsertEntityIntoSortedList(CEntity *pEntity,
                                                     float dist) {
  AlphaObjectInfo info;
  info.pObj = pEntity;
  info.RenderFn = RenderEntity;
  info.dist = dist;

  if (pEntity->GetModelIndex() == MI_GRASSHOUSE) {
    if (InsertEntityIntoReallyDrawLastList(pEntity, dist))
      return true;
  }

  if (pEntity->m_nFlags.bUnderwater)
    return m_alphaUnderwaterEntityList.InsertSorted(info) != nullptr;

  return InsertIntoAlphaEntityList(m_alphaEntityList, info) !=
         nullptr; // #5827: PC's InsertSorted
}

Bool8 CVisibilityPlugins::InsertEntityIntoUnderwaterList(CEntity *pEntity,
                                                         float dist) {
  AlphaObjectInfo info;
  info.pObj = pEntity;
  info.RenderFn = RenderEntity;
  info.dist = dist;

  return m_alphaUnderwaterEntityList.InsertSorted(info) != nullptr;
}

Bool8 CVisibilityPlugins::InsertObjectIntoSortedList(void *pObj, float dist,
                                                     RenderFunction fn) {
  AlphaObjectInfo info;
  info.pObj = pObj;
  info.RenderFn = fn;
  info.dist = dist;

  return InsertIntoAlphaEntityList(m_alphaEntityList, info) !=
         nullptr; // #5827: PC's InsertSorted
}

Bool8 CVisibilityPlugins::InsertAtomicIntoReallyDrawLastList(RpAtomic *pAtomic,
                                                             float dist) {
  AlphaObjectInfo info;
  info.pObj = pAtomic;
  info.RenderFn = RenderAtomic;
  info.dist = dist;

  return m_alphaReallyDrawLastList.InsertSorted(info) != nullptr;
}

Bool8 CVisibilityPlugins::InsertEntityIntoReallyDrawLastList(CEntity *pEntity,
                                                             float dist) {
  AlphaObjectInfo info;
  info.pObj = pEntity;
  info.RenderFn = RenderEntity;
  info.dist = dist;

  return m_alphaReallyDrawLastList.InsertSorted(info) != nullptr;
}

void CVisibilityPlugins::RenderAlphaAtomics() {
  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  RenderOrderedList(m_alphaList);
}

void CVisibilityPlugins::RenderBoatAlphaAtomics() {
  if (m_alphaBoatAtomicList.GetLast()->GetPrevious() ==
      m_alphaBoatAtomicList.GetFirst())
    return;

  PORT_VEHICLE_PART(PORT_VEHICLE_ALPHA);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
  RenderOrderedList(m_alphaBoatAtomicList);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
}

void CVisibilityPlugins::RenderAtomic(void *pObj, float dist) {
  AtomicDefaultRenderCallBack((RpAtomic *)pObj);
}

void CVisibilityPlugins::RenderEntity(void *pObj, float dist) {
  CBaseModelInfo *pModelInfo;
  CEntity *pEntity = (CEntity *)pObj;

  if (!pEntity->GetRwObject())
    return;

  pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
  if (pModelInfo->GetDontWriteZBuffer())
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);

  if (pEntity->m_nFlags.bDistanceFade) {
#ifdef PLATFORM_3DS
    PortEntityScope outerEntity = PortEnterEntity(pEntity);
#endif
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)nullptr);

    bool bResetColours;
    int32 alpha = CalculateFadingAtomicAlpha(pModelInfo, pEntity, dist);
#ifdef PLATFORM_3DS
    if (alpha <= 0) {
      PortVisibilityLeave(outerEntity);
      if (pModelInfo->GetDontWriteZBuffer())
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
      return;
    }
#endif

    pEntity->m_nFlags.bImBeingRendered = true;

    if (!pEntity->m_nFlags.bBackfaceCulled)
      RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);

    bResetColours = pEntity->SetupLighting();

    if (RwObjectGetType(pEntity->GetRwObject()) == rpATOMIC)
      RenderFadingAtomic(pModelInfo, (RpAtomic *)pEntity->GetRwObject(), alpha);
    else
      RenderFadingClump(pModelInfo, (RpClump *)pEntity->GetRwObject(), alpha);

    pEntity->RemoveLighting(bResetColours);

    pEntity->m_nFlags.bImBeingRendered = false;

    if (!pEntity->m_nFlags.bBackfaceCulled)
      RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
#ifdef PLATFORM_3DS
    PortVisibilityLeave(outerEntity);
#endif
  } else {
#ifdef PLATFORM_3DS
    uint32 alphaRef =
        (!CGame::currArea && !pModelInfo->GetDontWriteZBuffer()) ? 100 : 0;
#else
    // #5949: PC's reference of 100 for a draw-last entity in the main map
    // isn't the PS2's, whose RenderEntity keeps the one in use. The PS2's own
    // models were made for that: Grove Street's dirt decals (hubst4alpha's
    // roucghstonebrtb, alpha up to 40%) vanished under PC's. With the PS2 asset
    // set (PS2Assets.h) it's the PS2's
    uint32 alphaRef = (!CGame::currArea && !pModelInfo->GetDontWriteZBuffer() &&
                       !PS2AssetsInUse())
                          ? 100
                          : 0;
#endif
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                     (void *)(uintptr_t)alphaRef);

    // #5749: a draw-last entity's translucent texels after the whole list
    // (CRenderer::RenderAlphaEdges)
#ifdef PLATFORM_3DS
    if (!CRenderer::RenderOpaqueTexelsFirst(pEntity, alphaRef, dist))
      CRenderer::RenderOneNonRoad(pEntity);
#else
    // #5988: with PS2 Visuals, the PS2's alpha test (half alpha and more with
    // its depth, the fainter texels without)
    if (!CRenderer::RenderOpaqueTexelsFirst(pEntity, alphaRef, dist) &&
        !CRenderer::RenderWithPS2AlphaTest(pEntity, alphaRef))
      CRenderer::RenderOneNonRoad(pEntity);
#endif
  }

  if (pModelInfo->GetDontWriteZBuffer())
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
}

void CVisibilityPlugins::RenderOrderedList(CLinkList<AlphaObjectInfo> &list) {
  CLink<AlphaObjectInfo> *pLink;

  for (pLink = list.GetLast()->GetPrevious(); pLink != list.GetFirst();
       pLink = pLink->GetPrevious())
    pLink->item.RenderFn(pLink->item.pObj, pLink->item.dist);
}

void CVisibilityPlugins::RenderFadingEntities() {
  RenderOrderedList(m_alphaEntityList);

  RenderBoatAlphaAtomics();
}

void CVisibilityPlugins::RenderFadingUnderwaterEntities() {
  RenderOrderedList(m_alphaUnderwaterEntityList);
}

void CVisibilityPlugins::RenderReallyDrawLastObjects() {
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
#ifdef PLATFORM_3DS
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
#else
  // #5791, PS2 Visuals: the PS2's (0x292910) draws this list (the greenhouse,
  // MI_GRASSHOUSE) with the fog off
  RwRenderStateSet(rwRENDERSTATEFOGENABLE,
                   (void *)(uintptr_t)(GetPS2Visuals() ? FALSE : TRUE));
#endif
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);

  SetAmbientColours();
  DeActivateDirectional();

  RenderOrderedList(m_alphaReallyDrawLastList);

  // #5749: this list's translucent texels (RenderEntity defers them as the
  // sorted list's) in this frame, under this list's fog. Left for the next
  // frame's RenderAlphaEdges, they were drawn a frame late, through pointers to
  // entities that may have gone by then
  CRenderer::RenderAlphaEdges();
#ifdef PLATFORM_3DS
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
#endif

  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
}

float CVisibilityPlugins::GetDistanceSquaredFromCamera(RwFrame *pFrame) {
  RwMatrix *pMatrix = RwFrameGetLTM(pFrame);
  RwV3d *pAtomPosn = RwMatrixGetPos(pMatrix);
  float dx = pAtomPosn->x - ms_pCameraPosn->x;
  float dy = pAtomPosn->y - ms_pCameraPosn->y;
  float dz = pAtomPosn->z - ms_pCameraPosn->z;

  return dx * dx + dy * dy + dz * dz;
}

float CVisibilityPlugins::GetDistanceSquaredFromCamera(RwV3d *pVec) {
  float dx = pVec->x - ms_pCameraPosn->x;
  float dy = pVec->y - ms_pCameraPosn->y;
  float dz = pVec->z - ms_pCameraPosn->z;

  return dx * dx + dy * dy + dz * dz;
}
