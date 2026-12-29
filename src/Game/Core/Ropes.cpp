#include "ropes.h"
#include "../Audio/AudioEngine.h"
#include "../Audio/PC/GameAudioEvents.h"
#include "../Collision/ColModel.h"
#include "../Control/replay.h"
#include "../Control/script.h"
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Objects/CutsceneObject.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Peds/copped.h"
#include "../Renderer/Sprite.h"
#include "../RwStuff/handy.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"
#include "Camera.h"
#include "General.h"
#include "ModelIds.h"
#include "ModelIndices.h"
#include "Pad.h"
#include "Pools.h"
#include "Timer.h"
#include "World.h"
#include <rwcore.h>

CRope CRopes::aRopes[MAX_ROPES];
Int32 CRopes::PlayerControlsCrane;

RwImVertexIndex RopeIndices[64] = {
    0,  1,  1,  2,  2,  3,  3,  4,  4,  5,  5,  6,  6,  7,  7,  8,
    8,  9,  9,  10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16,
    16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21, 22, 22, 23, 23, 24,
    24, 25, 25, 26, 26, 27, 27, 28, 28, 29, 29, 30, 30, 31, 31, 32,
};

// The float literals left bare in this file are tuning (forces, speeds,
// distances, times, scales) and arithmetic, most used once with no meaning
// beyond it. Android's Ropes.cpp has 62 of their 62 values as literals too, and
// no name is known for them, so they stay numbers (#4452).

void CRopes::Init() {
  Int32 C;
  for (C = 0; C < MAX_ROPES; C++)
    aRopes[C].RopeType = ROPETYPE_NONE;
  PlayerControlsCrane = CONTROL_NONE;
}

void CRopes::SetSpeedOfTopNode(u_native ID, CVector Speed) {
  Int32 C;

  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE && aRopes[C].ID == ID) {
      aRopes[C].aSpeeds[0] = Speed;
      return;
    }
  }
}

bool CRopes::FindCoorsAlongRope(u_native ID, float DistAlongRope,
                                CVector *pResult, CVector *pResultSpeed) {
  Int32 C, Node1, Node2;
  float Node1Float, Inter;

  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE && aRopes[C].ID == ID) {
      DistAlongRope = MAX(0.0f, DistAlongRope);
      DistAlongRope = MIN(0.999f, DistAlongRope);

      Node1Float = DistAlongRope * 31.0f;
      Node1 = Node1Float;
      Node2 = Node1 + 1;
      Inter = Node1Float - Node1;

      *pResult = aRopes[C].aCoors[Node1] * (1.0f - Inter) +
                 aRopes[C].aCoors[Node2] * Inter;
      if (pResultSpeed)
        *pResultSpeed = aRopes[C].aSpeeds[Node2];
      return true;
    }
  }
  return false;
}

bool CRopes::IsCarriedByRope(CPhysical *pPhysical) {
  if (!pPhysical)
    return false;

  for (int C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE &&
        aRopes[C].m_pWinchCarriedObject == pPhysical)
      return true;
  }
  return false;
}

// Not libGTASA's form: its DWARF (DoControlsApply at 474) lists only `this`,
// and its rows (476-479) are the if/return true/return false form with no
// local. The crane-test local and `? true : false` are a readable form for
// Update's inlined copies: with one return the inline gives Update a C2
// temporary, not a return local, which DotPr's site needs (rd3 #4226, #2739;
// aud100 7210954473; the note before Update). cl 13 types `||` as int: without
// `?:`, eax out of line
bool CRope::DoControlsApply() {
  bool bCraneControlled =
      (RopeType == ROPETYPE_CRANEDOCKS &&
       CRopes::PlayerControlsCrane == CONTROL_DOCKCRANE) ||
      (RopeType == ROPETYPE_CRANEBUILDINGSITE &&
       CRopes::PlayerControlsCrane == CONTROL_BUILDINGSITECRANE) ||
      (RopeType == ROPETYPE_CRANELASVEGAS &&
       CRopes::PlayerControlsCrane == CONTROL_LASVEGASCRANE) ||
      (RopeType == ROPETYPE_CRANEQUARRY &&
       CRopes::PlayerControlsCrane == CONTROL_QUARRYCRANE);
  return (bCraneControlled || RopeType == ROPETYPE_WINCHMAGNET ||
          RopeType == ROPETYPE_RCHELI || RopeType == ROPETYPE_WINCHPEOPLEPICKUP)
             ? true
             : false;
}

Int32 CRopes::FindRope(u_native ID) {
  Int32 C;
  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE && aRopes[C].ID == ID)
      return C;
  }
  return -1;
}

void CRope::CreateHookObjectForRope() {
  Int32 MI;

  if (m_pWinchHookObject)
    return;

  switch (RopeType) {
  case ROPETYPE_WINCHMAGNET:
  case ROPETYPE_CRANEDOCKS:
  case ROPETYPE_CRANEQUARRY:
  case ROPETYPE_CRANELASVEGAS:
    MI = MI_CRANE_MAGNET;
    break;
  case ROPETYPE_WINCHPEOPLEPICKUP:
    MI = MI_CRANE_HARNESS;
    break;
  case ROPETYPE_CRANEBUILDINGSITE:
    MI = MI_WRECKING_BALL;
    break;
  case ROPETYPE_RCHELI:
    MI = MI_MINI_MAGNET;
    break;
  default:
    return;
  }

  m_pWinchHookObject = new CObject(MI, true);
  REGREF(m_pWinchHookObject, (CEntity **)&m_pWinchHookObject);
  m_pWinchHookObject->SetPosition(aCoors[31]);
  m_pWinchHookObject->ObjectCreatedBy = GAME_OBJECT;
  m_pWinchHookObject->SetIsStatic(false);
  m_pWinchHookObject->SetNeverGoStatic(true);
  CWorld::Add(m_pWinchHookObject);
  m_pWinchCarriedObject = nullptr;
  m_WinchDisabled = 0;
}

// Each loop declares a DistBetweenLinks next to OldCoors, where libGTASA's
// DWARF has the three (Ropes.cpp:329, 347, 361), but PC works the length out
// twice, for the test and again for the divisor (two fsqrts a loop), where
// Android's text tests the local
bool CRope::UpdateWeightInRope(CVector WeightCoors, float RelativeWeight,
                               CVector *pNewWeightCoors) {
  Int32 i;
  CVector RopeBase = aCoors[FixedAtNode];
  float RopeLength = (ROPE_NUM_POINTS - 1 - FixedAtNode) * m_SegmentLength;
  CVector Diff = WeightCoors - RopeBase;
  float Dist = Diff.Magnitude();

  aCoors[31] = WeightCoors;

  if (Dist < RopeLength) {
    for (Int32 NumFudgeLoops = 0; NumFudgeLoops < 6; NumFudgeLoops++) {
      for (Int32 Point = ROPE_NUM_POINTS - 1; Point > FixedAtNode + 1;
           Point--) {
        CVector OldCoors = aCoors[Point - 1];
        float DistBetweenLinks;
        if ((aCoors[Point] - aCoors[Point - 1]).Magnitude() > m_SegmentLength) {
          DistBetweenLinks = (aCoors[Point] - aCoors[Point - 1]).Magnitude();
          aCoors[Point - 1] =
              aCoors[Point] + (aCoors[Point - 1] - aCoors[Point]) *
                                  (m_SegmentLength / DistBetweenLinks);
          aSpeeds[Point - 1] =
              (aCoors[Point - 1] - OldCoors) / CTimer::GetTimeStep();
        } else
          Point = 0;
      }
      for (Int32 Point = FixedAtNode + 1; Point < ROPE_NUM_POINTS - 1;
           Point++) {
        float DistBetweenLinks;
        if ((aCoors[Point] - aCoors[Point - 1]).Magnitude() > m_SegmentLength) {
          DistBetweenLinks = (aCoors[Point] - aCoors[Point - 1]).Magnitude();
          aCoors[Point] =
              aCoors[Point - 1] + (aCoors[Point] - aCoors[Point - 1]) *
                                      (m_SegmentLength / DistBetweenLinks);
        }
      }
    }
    for (Int32 Point = ROPE_NUM_POINTS - 1; Point > FixedAtNode + 1; Point--) {
      float DistBetweenLinks;
      if ((aCoors[Point] - aCoors[Point - 1]).Magnitude() > m_SegmentLength) {
        DistBetweenLinks = (aCoors[Point] - aCoors[Point - 1]).Magnitude();
        aCoors[Point - 1] =
            aCoors[Point] + (aCoors[Point - 1] - aCoors[Point]) *
                                (m_SegmentLength / DistBetweenLinks);
      } else
        break;
    }
    return false;
  }

  *pNewWeightCoors = RopeBase + Diff * (RopeLength / Dist);
  for (i = FixedAtNode + 1; i < ROPE_NUM_POINTS; i++) {
    Diff.Normalise();
    Diff *= m_SegmentLength;
    aCoors[i] = RopeBase + Diff * (i - FixedAtNode);
  }
  return true;
}

float CRopes::FindPickUpHeight(CEntity *pCarried) {
  // Android's text with its return in brackets, which its inlined copies keep:
  // they decide where cl schedules the loads in PickUpObject and Update, as the
  // brackets of a getter's own return do (docs/symptoms 2026-11-11-1435)
  return (
      CModelInfo::GetColModel(pCarried->GetModelIndex()).GetBoundBoxMax().z);
}

void CRope::Remove() {
  RopeType = ROPETYPE_NONE;
  if (m_pWinchCarriedObject)
    ReleasePickedUpObject();
  if (m_pWinchHookObject) {
    CWorld::Remove(m_pWinchHookObject);
    delete m_pWinchHookObject;
    m_pWinchHookObject = nullptr;
  }
}

void CRope::ReleasePickedUpObject() {
  if (m_pWinchCarriedObject) {
    m_pWinchCarriedObject->SetNeverGoStatic(false);
    m_pWinchCarriedObject->m_nPhysicalFlags.bCarriedByRope = false;
    m_pWinchCarriedObject = nullptr;
  }
  m_pWinchHookObject->SetUsesCollision(true);
  m_WinchDisabled = 60;
}

void CRope::Render() {
  Int32 C;

  if (TheCamera.IsSphereVisible(aCoors[ROPE_NUM_POINTS / 2], 20.0f)) {
    float Dist = (TheCamera.GetPosition() - aCoors[0]).Magnitude2D();
    if (Dist < 120.0f) {
      DefinedState();
      for (C = 0; C < ROPE_NUM_POINTS; C++) {
        RwIm3DVertexSetRGBA(&TempVertexBuffer.m_3d[C], 0, 0, 0, 128);
        RwIm3DVertexSetPos(&TempVertexBuffer.m_3d[C], aCoors[C].x, aCoors[C].y,
                           aCoors[C].z);
      }
      RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
      RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
      RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
      RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
      RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
      RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)nullptr);
      if (RwIm3DTransform(TempVertexBuffer.m_3d, ROPE_NUM_POINTS, nullptr, 0)) {
        RwIm3DRenderIndexedPrimitive(rwPRIMTYPELINELIST, RopeIndices,
                                     2 * (ROPE_NUM_POINTS - 1));
        RwIm3DEnd();
      }
      if (RopeType == ROPETYPE_CRANEQUARRY) {
        RwIm3DVertexSetRGBA(&TempVertexBuffer.m_3d[0], 0, 0, 0, 128);
        RwIm3DVertexSetPos(&TempVertexBuffer.m_3d[0], aCoors[0].x, aCoors[0].y,
                           aCoors[0].z);
        RwIm3DVertexSetRGBA(&TempVertexBuffer.m_3d[1], 0, 0, 0, 128);
        RwIm3DVertexSetPos(&TempVertexBuffer.m_3d[1], 709.32f, 916.2f, 53.0f);
        if (RwIm3DTransform(TempVertexBuffer.m_3d, 2, nullptr, 0)) {
          RwIm3DRenderIndexedPrimitive(rwPRIMTYPELINELIST, RopeIndices, 2);
          RwIm3DEnd();
        }
      }
#ifdef PLATFORM_3DS
      RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
#endif
    }
  }
}

void CRope::PickUpObject(CEntity *pToBePickedUp) {
  if (m_pWinchCarriedObject == pToBePickedUp)
    return;

  if (m_pWinchCarriedObject)
    ReleasePickedUpObject();

  m_pWinchCarriedObject = (CPhysical *)pToBePickedUp;
  REGREF(m_pWinchCarriedObject, (CEntity **)&m_pWinchCarriedObject);
  m_pWinchHookObject->SetPosition(
      m_pWinchCarriedObject->GetMatrix() *
      CVector(0.0f, 0.0f, CRopes::FindPickUpHeight(pToBePickedUp)));
  m_pWinchHookObject->SetUsesCollision(false);
  m_pWinchCarriedObject->SetNeverGoStatic(true);

  switch (pToBePickedUp->GetType()) {
  case ENTITY_TYPE_VEHICLE: {
    CVehicle *pVeh = (CVehicle *)pToBePickedUp;
    if (pVeh->GetStatus() == STATUS_SIMPLE)
      pVeh->SetStatus(STATUS_PHYSICS);
    break;
  }
  case ENTITY_TYPE_OBJECT:
    if (m_pWinchCarriedObject->GetIsStatic()) {
      m_pWinchCarriedObject->SetIsStatic(false);
      m_pWinchCarriedObject->AddToMovingList();
      m_pWinchCarriedObject->m_nNoOfStaticFrames = 0;
    }
    break;
  }
}

void CRopes::Render() {
  Int32 C;
  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE)
      aRopes[C].Render();
  }
}

void CRopes::Shutdown() {
  Int32 C;

  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE)
      aRopes[C].Remove();
  }
}

// true when the rope is there (updated or made), false when all 8 are taken. A
// fix of PC's own (#4427, the wiki's Fixes page): CreateRopeForSwatPed and
// CHeli's swat drop tested it with `>= 0`, as Android's do, so with the ropes
// taken a swat cop still went down a rope that wasn't there and the script got
// the rope's ID; and the cranes' and winches' accessors (CObject's and
// CVehicle's rope height, carried object, pick-up and release) indexed aRopes
// with FindRope's -1 when theirs wasn't made, writing in the 0x328 bytes before
// the array. They test it now, and the accessors do nothing (or give 0 or NULL)
// for a missing rope
Int32 CRopes::RegisterRope(u_native ID, UInt32 ArgRopeType, CVector Coors,
                           bool bKeepAliveForAWhile, UInt8 ArgFixedAtNode,
                           bool bArgSitOnGround, CPhysical *pArgConnectedTo,
                           Int32 LifeTime) {
  Int32 C, Point;

  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE && aRopes[C].ID == ID) {
      aRopes[C].aCoors[0] = Coors;
      aRopes[C].aSpeeds[0] = CVector(0.0f, 0.0f, 0.0f);
      aRopes[C].bUpdatedThisFrame = true;
      aRopes[C].FixedAtNode = ArgFixedAtNode;
      for (Int32 i = 0; i <= aRopes[C].FixedAtNode; i++) {
        aRopes[C].aCoors[i] = Coors;
        aRopes[C].aSpeeds[i] = CVector(0.0f, 0.0f, 0.0f);
      }
      aRopes[C].CreateHookObjectForRope();
      return true;
    }
  }

  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType == ROPETYPE_NONE) {
      aRopes[C].ID = ID;
      aRopes[C].aCoors[0] = Coors;
      aRopes[C].aSpeeds[0] = CVector(0.0f, 0.0f, 0.0f);
      aRopes[C].bUpdatedThisFrame = true;
      aRopes[C].FixedAtNode = ArgFixedAtNode;
      aRopes[C].bWeightInRope = false;
      aRopes[C].bSitOnGround = bArgSitOnGround;
      aRopes[C].GroundHeight = 0.0f;
      aRopes[C].m_pWinchHookObject = nullptr;
      aRopes[C].m_pWinchCarriedObject = nullptr;
      if (pArgConnectedTo && pArgConnectedTo->GetIsTypeVehicle())
        aRopes[C].m_fWinchHeight = 0.9f;
      else
        aRopes[C].m_fWinchHeight = 0.5f;
      aRopes[C].m_WinchDisabled = 0;
      aRopes[C].pConnectedTo = pArgConnectedTo;
      aRopes[C].RopeType = ArgRopeType;
      if (pArgConnectedTo)
        REGREF(aRopes[C].pConnectedTo, (CEntity **)&aRopes[C].pConnectedTo);
      if (bKeepAliveForAWhile)
        aRopes[C].TimeToBeKeptAliveTill =
            CTimer::GetTimeInMilliseconds() + LifeTime;
      else
        aRopes[C].TimeToBeKeptAliveTill = 0;

      switch (aRopes[C].RopeType) {
      case ROPETYPE_CRANEDOCKS:
        aRopes[C].m_RopeLength = 50.0f;
        aRopes[C].m_SegmentLength = 50.0f / 31.0f;
        break;
      case ROPETYPE_CRANEBUILDINGSITE:
      case ROPETYPE_CRANEQUARRY:
      case ROPETYPE_CRANELASVEGAS:
        aRopes[C].m_RopeLength = 68.0f;
        aRopes[C].m_SegmentLength = 68.0f / 31.0f;
        break;
      case ROPETYPE_RCHELI:
        aRopes[C].m_RopeLength = 10.0f;
        aRopes[C].m_SegmentLength = 10.0f / 31.0f;
        break;
      default:
        aRopes[C].m_RopeLength = 20.0f;
        aRopes[C].m_SegmentLength = 20.0f / 31.0f;
        break;
      }

      if (aRopes[C].RopeType >= ROPETYPE_CRANEDOCKS &&
          aRopes[C].RopeType <= ROPETYPE_CRANELASVEGAS) {
        for (Point = 1; Point < ROPE_NUM_POINTS; Point++)
          aRopes[C].aCoors[Point] =
              aRopes[C].aCoors[Point - 1] -
              CVector(0.0f, 0.0f, aRopes[C].m_SegmentLength);
      } else {
        for (Point = 1; Point < ROPE_NUM_POINTS; Point++) {
          if (Point & 1)
            aRopes[C].aCoors[Point] =
                aRopes[C].aCoors[Point - 1] +
                CVector(aRopes[C].m_SegmentLength, 0.0f, 0.0f);
          else
            aRopes[C].aCoors[Point] =
                aRopes[C].aCoors[Point - 1] -
                CVector(aRopes[C].m_SegmentLength, 0.0f, 0.0f);
          aRopes[C].aSpeeds[Point] = CVector(0.0f, 0.0f, 0.0f);
        }
      }

      aRopes[C].CreateHookObjectForRope();
      return true;
    }
  }
  return false;
}

void CRope::Update() {
  Int32 Point;
  CVector OldCoors;
  float DampingFactor = CMaths::Pow(0.8f, CTimer::GetTimeStep());
  CPhysical *pWeightPhys;
  float fMoveDistance, RelHookWeight, GapZ;
  CVector NewWeightCoors, CarriedObjectCoors, RoofCoors;
  CVector EndOfRopeCoors, EndOfRopeSpeed, EndOfRopeCoorsLittleHigher, ObjUp;
  Int32 i;

  float DistToCam = (TheCamera.GetPosition() - aCoors[0]).Magnitude2D();
  if (DistToCam < 200.0f) {
    // PC: `GetTimeInMilliseconds() > TimeToBeKeptAliveTill`, so a rope kept
    // alive when the clock wrapped at 2^32 ms (49.7 days, which a save carries
    // on) hung its loose end in the air for good (#4427, wrapA): the signed
    // difference; 0, "not kept alive", keeps PC's own test
    if (!bUpdatedThisFrame &&
        (TimeToBeKeptAliveTill == 0
             ? CTimer::GetTimeInMilliseconds() > 0
             : CTimer::HasPassed(TimeToBeKeptAliveTill))) {
      aSpeeds[0].z -= CTimer::GetTimeStep() * 0.0015f;
      aCoors[0] += aSpeeds[0] * CTimer::GetTimeStep();
    }
    if (bSitOnGround && (CTimer::m_FrameCounter & 7) == 2)
      GroundHeight = CWorld::FindGroundZFor3DCoord(
          aCoors[0].x, aCoors[0].y, aCoors[0].z, nullptr, nullptr);
    if (bSitOnGround && m_pWinchCarriedObject &&
        (m_pWinchCarriedObject->GetIsTypeVehicle() ||
         m_pWinchCarriedObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE1 ||
         m_pWinchCarriedObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE2 ||
         m_pWinchCarriedObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE3 ||
         m_pWinchCarriedObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE5))
      GroundHeight = m_pWinchHookObject->GetPosition().z - 0.5f;

    // the rope is 32 points hanging from aCoors[0] (the points up to
    // FixedAtNode don't move): each free point gets a little random sway, its
    // parent's speed blended in and gravity, is pulled back to m_SegmentLength
    // from its parent, and keeps what it actually moved as its speed
    for (Point = FixedAtNode + 1; Point < ROPE_NUM_POINTS; Point++) {
      OldCoors = aCoors[Point];
      aSpeeds[Point].x += ((CGeneral::GetRandomNumber() & 15) - 8) * 0.001f;
      aSpeeds[Point].y += ((CGeneral::GetRandomNumber() & 15) - 8) * 0.001f;
      aSpeeds[Point] = aSpeeds[Point - 1] * (1.0f - DampingFactor) +
                       aSpeeds[Point] * DampingFactor;
      aCoors[Point].z -= CTimer::GetTimeStep() * 0.15f;
      if (bSitOnGround)
        aCoors[Point].z = MAX(aCoors[Point].z, GroundHeight + 0.3f);
      aCoors[Point] = aCoors[Point - 1] +
                      (aCoors[Point] - aCoors[Point - 1]) *
                          (m_SegmentLength /
                           (aCoors[Point] - aCoors[Point - 1]).Magnitude());
      aSpeeds[Point] = (aCoors[Point] - OldCoors) / CTimer::GetTimeStep();
    }

    if (RopeType == ROPETYPE_WINCHMAGNET ||
        RopeType == ROPETYPE_WINCHPEOPLEPICKUP ||
        RopeType == ROPETYPE_CRANEDOCKS ||
        RopeType == ROPETYPE_CRANEBUILDINGSITE ||
        RopeType == ROPETYPE_CRANELASVEGAS ||
        RopeType == ROPETYPE_CRANEQUARRY || RopeType == ROPETYPE_RCHELI) {
      // m_fWinchHeight is how far the hook is wound up, as a fraction of the
      // rope's length (0.01 to 0.9): the helicopter winches take the pad's car
      // gun up/down, the cranes square to raise and cross to lower, each only
      // while the scripts allow it
      if (DoControlsApply()) {
        if (RopeType == ROPETYPE_WINCHMAGNET ||
            RopeType == ROPETYPE_WINCHPEOPLEPICKUP ||
            RopeType == ROPETYPE_RCHELI) {
          int16 PadPosition = CPad::GetPad(0)->GetCarGunUpDown();
          if ((PadPosition < 0 && CTheScripts::bEnableCraneRaise) ||
              (PadPosition > 0 && CTheScripts::bEnableCraneLower))
            m_fWinchHeight -= CTimer::GetTimeStep() * PadPosition * 0.00001f;
          m_fWinchHeight = CMaths::Min(0.84f, m_fWinchHeight);
        } else {
          if (CTheScripts::bEnableCraneRaise) {
            fMoveDistance = CTimer::GetTimeStep() *
                            CPad::GetPad(0)->GetButtonSquare() * 0.00001f;
            if ((RopeType == ROPETYPE_CRANEDOCKS ||
                 RopeType == ROPETYPE_CRANEBUILDINGSITE ||
                 RopeType == ROPETYPE_CRANELASVEGAS ||
                 RopeType == ROPETYPE_CRANEQUARRY) &&
                fMoveDistance > 0.0f) {
              if (m_fWinchHeight + fMoveDistance < 0.9f)
                AudioEngine.ReportMissionAudioEvent(
                    AUDIO_EVENT_CRANE_WINCH_MOVE, pConnectedTo, 0.0f, 1.0f);
            }
            m_fWinchHeight += fMoveDistance;
          }
          if (CTheScripts::bEnableCraneLower) {
            fMoveDistance = CTimer::GetTimeStep() *
                            CPad::GetPad(0)->GetButtonCross() * 0.00001f;
            if ((RopeType == ROPETYPE_CRANEDOCKS ||
                 RopeType == ROPETYPE_CRANEBUILDINGSITE ||
                 RopeType == ROPETYPE_CRANELASVEGAS ||
                 RopeType == ROPETYPE_CRANEQUARRY) &&
                fMoveDistance > 0.0f) {
              if (m_fWinchHeight - fMoveDistance > 0.01f)
                AudioEngine.ReportMissionAudioEvent(
                    AUDIO_EVENT_CRANE_WINCH_MOVE, pConnectedTo, 0.0f, 1.0f);
            }
            m_fWinchHeight -= fMoveDistance;
          }
        }
      }
      m_fWinchHeight = CMaths::Max(0.01f, m_fWinchHeight);
      m_fWinchHeight = CMaths::Min(0.9f, m_fWinchHeight);

      static float RelHookWeightHook = 0.06f;
      static float RelHookWeightCar = 0.13f;
      if (m_pWinchCarriedObject) {
        pWeightPhys = m_pWinchCarriedObject;
        float LoadMass = pWeightPhys->GetMass();
        if (pWeightPhys->GetModelIndex() == MODEL_SECURICA)
          LoadMass = 750.0f;
        RelHookWeight = CMaths::Min(
            0.5f, RelHookWeightHook + LoadMass * (RelHookWeightCar / 1200.0f));
        m_pWinchCarriedObject->m_nNoOfStaticFrames = 0;
      } else {
        pWeightPhys = m_pWinchHookObject;
        RelHookWeight = RelHookWeightHook;
        m_pWinchHookObject->SetUsesCollision(true);
      }

      if (pWeightPhys) {
        if (UpdateWeightInRope(pWeightPhys->GetPosition(), 0.1f,
                               &NewWeightCoors)) {
          pWeightPhys->SetPosition(NewWeightCoors);
          CVector WeightSpeed = pWeightPhys->GetMoveSpeed();
          CVector OffsetOfRope = aCoors[0] - pConnectedTo->GetPosition();
          CVector RopeBaseSpeed = pConnectedTo->GetSpeed(OffsetOfRope);
          if (RopeType == ROPETYPE_CRANEDOCKS ||
              RopeType == ROPETYPE_CRANEBUILDINGSITE ||
              RopeType == ROPETYPE_CRANEQUARRY ||
              RopeType == ROPETYPE_CRANELASVEGAS)
            RopeBaseSpeed = CVector(0.0f, 0.0f, 0.0f);
          // relative to the rope's base, the weight may not move away from it
          // (the rope doesn't stretch): drop the speed's outward part, and
          // share the change between the weight and what holds the rope
          WeightSpeed -= RopeBaseSpeed;
          CVector Diff = pWeightPhys->GetPosition() - aCoors[0];
          Diff.Normalise();
          // libGTASA's DotPr (692, the inline's v1 is Diff). Update matches
          // with it and no probe since DoControlsApply's crane-test local (rd3,
          // #2739)
          float DotPr = DotProduct(Diff, WeightSpeed);
          if (DotPr > 0.0f)
            WeightSpeed -= DotPr * Diff;
          WeightSpeed += RopeBaseSpeed;
          CVector SpeedChange = WeightSpeed - pWeightPhys->GetMoveSpeed();
          pWeightPhys->SetMoveSpeed(pWeightPhys->GetMoveSpeed() +
                                    SpeedChange * (1.0f - RelHookWeight));
          pConnectedTo->SetMoveSpeed(pConnectedTo->GetMoveSpeed() -
                                     RelHookWeight * SpeedChange);
          // a carried object turns a tenth of the way per frame towards hanging
          // along the rope; the hook hangs straight (libGTASA's columns for
          // lines 708-716 are this text's: members, constant first, both
          // products bracketed)
          if (m_pWinchCarriedObject) {
            // A fix of PC's own frame-rate dependence (#4956, GTA_FIXES: the
            // wiki's Fixes page). PC turns the carried object a tenth of the
            // way a frame, so a car the magnet or a crane holds 60 degrees off
            // the rope's line hangs along it (within 10 degrees) after 0.76 s
            // at 25 fps, 0.14 s at 140 and 0.06 s at 300, where it snaps round.
            // Here it keeps ROPE_CARRIED_TURN_KEEP_PER_TIME_STEP of the way a
            // time step (0.9 of it over 2.0, PC's 25 fps frame), so it turns as
            // fast at every rate and at 25 fps nothing changes
            float fTurn =
                1.0f - CMaths::Pow(ROPE_CARRIED_TURN_KEEP_PER_TIME_STEP,
                                   CTimer::GetTimeStep());
            CMatrix OriginalMatrix(pWeightPhys->GetMatrix());
            pWeightPhys->GetMatrix().ForceUpVector(-Diff);
            CMatrix NewMatrix(pWeightPhys->GetMatrix());
            pWeightPhys->GetMatrix().xx =
                (fTurn * NewMatrix.xx) + ((1.0f - fTurn) * OriginalMatrix.xx);
            pWeightPhys->GetMatrix().yx =
                (fTurn * NewMatrix.yx) + ((1.0f - fTurn) * OriginalMatrix.yx);
            pWeightPhys->GetMatrix().zx =
                (fTurn * NewMatrix.zx) + ((1.0f - fTurn) * OriginalMatrix.zx);
            pWeightPhys->GetMatrix().xy =
                (fTurn * NewMatrix.xy) + ((1.0f - fTurn) * OriginalMatrix.xy);
            pWeightPhys->GetMatrix().yy =
                (fTurn * NewMatrix.yy) + ((1.0f - fTurn) * OriginalMatrix.yy);
            pWeightPhys->GetMatrix().zy =
                (fTurn * NewMatrix.zy) + ((1.0f - fTurn) * OriginalMatrix.zy);
            pWeightPhys->GetMatrix().xz =
                (fTurn * NewMatrix.xz) + ((1.0f - fTurn) * OriginalMatrix.xz);
            pWeightPhys->GetMatrix().yz =
                (fTurn * NewMatrix.yz) + ((1.0f - fTurn) * OriginalMatrix.yz);
            pWeightPhys->GetMatrix().zz =
                (fTurn * NewMatrix.zz) + ((1.0f - fTurn) * OriginalMatrix.zz);
          } else
            pWeightPhys->GetMatrix().ForceUpVector(-Diff);
        }
        if (m_pWinchCarriedObject) {
          m_pWinchHookObject->GetMatrix() = m_pWinchCarriedObject->GetMatrix();
          m_pWinchHookObject->SetMoveSpeed(
              m_pWinchCarriedObject->GetMoveSpeed());
          m_pWinchHookObject->SetPosition(
              m_pWinchCarriedObject->GetMatrix() *
              CVector(0.0f, 0.0f,
                      CRopes::FindPickUpHeight(m_pWinchCarriedObject)));
        }
      }

      EndOfRopeCoors = aCoors[31];

      if (m_pWinchCarriedObject) {
        if (DoControlsApply() && CTheScripts::bEnableCraneRelease &&
            CPad::GetPad(0)->CarGunJustDown())
          ReleasePickedUpObject();
        if (m_pWinchCarriedObject &&
            m_pWinchCarriedObject->m_nPhysicalFlags.bRenderScorched)
          ReleasePickedUpObject();
        if (m_pWinchCarriedObject &&
            m_pWinchCarriedObject->GetIsTypeVehicle()) {
          CVehicle *pCarriedVehicle = (CVehicle *)m_pWinchCarriedObject;
          if (pCarriedVehicle->GetVehicleType() == VEHICLE_TYPE_BIKE &&
              pCarriedVehicle->pDriver)
            ReleasePickedUpObject();
        }
      } else {
        // A fix of PC's own frame-rate dependence (#4956, GTA_FIXES: the wiki's
        // Fixes page). Once the magnet or a crane lets go
        // (ReleasePickedUpObject), it picks nothing up for 60 frames, 2.4 s at
        // PC's 25 fps; at 140 fps that's 0.43 s, and a car dropped from a
        // Leviathan's magnet 25 m up had fallen under 2 m by then and was
        // picked up again (at 300 fps and uncapped, before it had fallen 1 m).
        // Here the 60 are counted in 40 ms of the game clock, PC's frame at its
        // 25 fps
        if (m_WinchDisabled) {
          if (CTimer::IsNewStep(ROPE_WINCH_DISABLED_FRAME_MS))
            m_WinchDisabled--;
        } else {
          bool bPickUpCars = false;
          bool bPickUpRCTiger = false;
          bool bPickUpPeds = false;
          bool bPickUpObjects1 = false;
          bool bPickUpObjects2 = false;
          bool bPickUpObjects3 = false;
          bool bPickUpObjects4 = false;
          bool bPickUpObjects5 = false;
          bool bPickUpObjects6 = false;
          bool bPickUpObjects7 = false;

          // what each rope can pick up: bPickUpObjects1-7 are the object models
          // tested below
          switch (RopeType) {
          case ROPETYPE_WINCHMAGNET:
            bPickUpCars = true;
            break;
          case ROPETYPE_WINCHPEOPLEPICKUP:
            bPickUpPeds = true;
            break;
          case ROPETYPE_CRANEDOCKS:
            bPickUpCars = true;
            bPickUpObjects1 = true;
            break;
          case ROPETYPE_CRANEBUILDINGSITE:
            break;
          case ROPETYPE_CRANELASVEGAS:
            bPickUpObjects2 = true;
            break;
          case ROPETYPE_CRANEQUARRY:
            bPickUpCars = true;
            bPickUpObjects3 = true;
            break;
          case ROPETYPE_RCHELI:
            bPickUpObjects4 = true;
            bPickUpObjects5 = true;
            bPickUpObjects6 = true;
            bPickUpObjects7 = true;
            bPickUpRCTiger = true;
            break;
          }

          if (bPickUpCars || bPickUpRCTiger) {
            CVehiclePool &VehPool = CPools::GetVehiclePool();
            CVehicle *pVehicle;
            i = VehPool.GetSize();
            while (i--) {
              pVehicle = VehPool.GetSlot(i);
              if (pVehicle &&
                  (pVehicle->GetVehicleType() == VEHICLE_TYPE_CAR ||
                   (pVehicle->GetVehicleType() == VEHICLE_TYPE_BIKE &&
                    !pVehicle->pDriver) ||
                   pVehicle->GetVehicleType() == VEHICLE_TYPE_MONSTERTRUCK ||
                   pVehicle->GetModelIndex() == MODEL_DINGHY ||
                   pVehicle->GetModelIndex() == MODEL_VORTEX) &&
                  !pVehicle->m_nPhysicalFlags.bRenderScorched &&
                  pVehicle->m_nVehicleFlags.bWinchCanPickMeUp) {
                if (!bPickUpRCTiger ||
                    pVehicle->GetModelIndex() == MODEL_RCTIGER) {
                  if (pVehicle->WinchType == WINCHTYPE_NONE) {
                    RoofCoors =
                        pVehicle->GetMatrix() *
                        CVector(0.0f, 0.0f, CRopes::FindPickUpHeight(pVehicle));
                    float Dist = (RoofCoors - EndOfRopeCoors).Magnitude();
                    if (Dist < 2.5f) {
                      m_pWinchCarriedObject = pVehicle;
                      REGREF(m_pWinchCarriedObject,
                             (CEntity **)&m_pWinchCarriedObject);
                      m_pWinchCarriedObject->m_nPhysicalFlags.bCarriedByRope =
                          true;
                      if (pVehicle->GetStatus() == STATUS_SIMPLE)
                        pVehicle->SetStatus(STATUS_PHYSICS);
                      m_pWinchHookObject->SetPosition(
                          m_pWinchCarriedObject->GetMatrix() *
                          CVector(0.0f, 0.0f,
                                  CRopes::FindPickUpHeight(pVehicle)));
                      m_pWinchHookObject->SetUsesCollision(false);
                      GapZ = EndOfRopeCoors.z - RoofCoors.z;
                      if (GapZ > 0.0f) {
                        m_fWinchHeight -= GapZ / m_RopeLength;
                        m_fWinchHeight -= m_SegmentLength / m_RopeLength;
                        m_fWinchHeight = CMaths::Max(m_fWinchHeight, 0.01f);
                      }
                      break;
                    }
                  }
                }
              }
            }
          }

          if (bPickUpPeds && !m_pWinchCarriedObject) {
            CPedPool &PedPool = CPools::GetPedPool();
            CPed *pPed;
            i = PedPool.GetSize();
            while (i--) {
              pPed = PedPool.GetSlot(i);
              if (pPed && pPed->GetPedState() != PED_DEAD &&
                  !pPed->IsPlayer() && !pPed->m_nPedFlags.bInVehicle) {
                CVector PickUpCoors = pPed->GetPosition();
                // libGTASA's DWARF declares Dist here (line 878, with a
                // location, in the block with PickUpCoors at 877), as in the
                // car and object searches; same code either way
                float Dist = (PickUpCoors - EndOfRopeCoors).Magnitude();
                if (Dist < 2.5f) {
                  m_pWinchCarriedObject = pPed;
                  REGREF(m_pWinchCarriedObject,
                         (CEntity **)&m_pWinchCarriedObject);
                  m_pWinchCarriedObject->m_nPhysicalFlags.bCarriedByRope = true;
                  m_pWinchHookObject->SetPosition(
                      m_pWinchCarriedObject->GetMatrix() *
                      CVector(0.0f, 0.0f, CRopes::FindPickUpHeight(pPed)));
                  m_pWinchHookObject->SetUsesCollision(false);
                  // PC read RoofCoors here, which nothing sets on this path
                  // (a car's from the search above, or garbage): the ped's
                  // position now
                  GapZ = EndOfRopeCoors.z - PickUpCoors.z;
                  if (GapZ > 0.0f) {
                    m_fWinchHeight -= GapZ / m_RopeLength;
                    m_fWinchHeight -= m_SegmentLength / m_RopeLength;
                    m_fWinchHeight = CMaths::Max(m_fWinchHeight, 0.01f);
                  }
                  break;
                }
              }
            }
          }

          if ((bPickUpObjects1 || bPickUpObjects2 || bPickUpObjects3 ||
               bPickUpObjects4 || bPickUpObjects5 || bPickUpObjects6 ||
               bPickUpObjects7) &&
              !m_pWinchCarriedObject) {
            CObjectPool &ObjectPool = CPools::GetObjectPool();
            CObject *pObject;
            i = ObjectPool.GetSize();
            while (i--) {
              pObject = ObjectPool.GetSlot(i);
              if (pObject && pObject->m_nObjectFlags.bWinchCanPickMeUp) {
                if ((bPickUpObjects1 &&
                     (pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE1 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE2 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE3 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE4 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE5)) ||
                    (bPickUpObjects2 && pObject->GetModelIndex() ==
                                            MI_OBJECTFORBUILDINGSITECRANE1) ||
                    (bPickUpObjects3 &&
                     (pObject->GetModelIndex() == MI_QUARY_ROCK1 ||
                      pObject->GetModelIndex() == MI_QUARY_ROCK2 ||
                      pObject->GetModelIndex() == MI_QUARY_ROCK3 ||
                      pObject->GetModelIndex() == MI_DEAD_TIED_COP) &&
                     !pObject->m_pAttachToEntity) ||
                    (bPickUpObjects4 &&
                     (pObject->GetModelIndex() == MI_WONG_DISH)) ||
                    (bPickUpObjects5 &&
                     (pObject->GetModelIndex() == MI_KMB_ROCK)) ||
                    (bPickUpObjects6 &&
                     (pObject->GetModelIndex() == MI_KMB_PLANK)) ||
                    (bPickUpObjects7 &&
                     (pObject->GetModelIndex() == MI_KMB_BOMB))) {
                  RoofCoors =
                      pObject->GetMatrix() *
                      CVector(0.0f, 0.0f, CRopes::FindPickUpHeight(pObject));
                  // the magnet crane's crates can be grabbed by whichever side
                  // is uppermost: Orientation counts the quarter turns about
                  // their forward axis (applied once picked up) that bring that
                  // side to the top
                  Int32 Orientation = 0;
                  if (pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE1 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE2 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE3 ||
                      pObject->GetModelIndex() == MI_OBJECTFORMAGNOCRANE5) {
                    CVector RoofCoors2 =
                        pObject->GetMatrix() *
                        CVector(0.0f, 0.0f, -CRopes::FindPickUpHeight(pObject));
                    if (RoofCoors2.z > RoofCoors.z) {
                      RoofCoors = RoofCoors2;
                      Orientation = 2;
                    }
                    RoofCoors2 =
                        pObject->GetMatrix() *
                        CVector(CRopes::FindPickUpHeight(pObject), 0.0f, 0.0f);
                    if (RoofCoors2.z > RoofCoors.z) {
                      RoofCoors = RoofCoors2;
                      Orientation = 3;
                    }
                    RoofCoors2 =
                        pObject->GetMatrix() *
                        CVector(-CRopes::FindPickUpHeight(pObject), 0.0f, 0.0f);
                    if (RoofCoors2.z > RoofCoors.z) {
                      RoofCoors = RoofCoors2;
                      Orientation = 1;
                    }
                  }
                  float Dist = (RoofCoors - EndOfRopeCoors).Magnitude();
                  if (Dist < 2.5f) {
                    m_pWinchCarriedObject = pObject;
                    REGREF(m_pWinchCarriedObject,
                           (CEntity **)&m_pWinchCarriedObject);
                    m_pWinchCarriedObject->m_nPhysicalFlags.bCarriedByRope =
                        true;
                    m_pWinchHookObject->SetPosition(
                        m_pWinchCarriedObject->GetMatrix() *
                        CVector(0.0f, 0.0f, CRopes::FindPickUpHeight(pObject)));
                    m_pWinchHookObject->SetUsesCollision(false);
                    if (m_pWinchCarriedObject->GetIsStatic()) {
                      m_pWinchCarriedObject->SetIsStatic(false);
                      m_pWinchCarriedObject->AddToMovingList();
                    }
                    m_pWinchCarriedObject->SetNeverGoStatic(true);
                    GapZ = EndOfRopeCoors.z - RoofCoors.z;
                    if (GapZ > 0.0f) {
                      m_fWinchHeight -= GapZ / m_RopeLength;
                      m_fWinchHeight -= m_SegmentLength / m_RopeLength;
                      m_fWinchHeight = CMaths::Max(m_fWinchHeight, 0.01f);
                    }
                    while (Orientation > 0) {
                      Orientation--;
                      CVector Temp =
                          m_pWinchCarriedObject->GetMatrix().GetRight();
                      m_pWinchCarriedObject->GetMatrix().GetRight() =
                          m_pWinchCarriedObject->GetMatrix().GetUp();
                      m_pWinchCarriedObject->GetMatrix().GetUp() = -Temp;
                    }
                    break;
                  }
                }
              }
            }
          }
        }
      }
    }
    if (!bUpdatedThisFrame && aCoors[0].z < -50.0f)
      Remove();
    bUpdatedThisFrame = false;
  }
}

int CRopes::CreateRopeForSwatPed(const CVector &Coors) {
  static UInt32 RopeNum = 0;
  int iRopeID = RopeNum + 100;

  // RegisterRope gives true or false (#4427, see there)
  if (RegisterRope(iRopeID, ROPETYPE_OTHER, Coors, true, 0, false, nullptr,
                   4000)) {
    RopeNum = (RopeNum + 1) % 256;
  } else {
    iRopeID = -1;
  }
  return iRopeID;
}

void CRopes::Update() {
  Int32 C;
  if (CReplay::Mode == REPLAY_MODE_PLAYBACK)
    return;
  for (C = 0; C < MAX_ROPES; C++) {
    if (aRopes[C].RopeType != ROPETYPE_NONE)
      aRopes[C].Update();
  }
}
