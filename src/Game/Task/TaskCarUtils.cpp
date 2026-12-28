#include "TaskCarUtils.h"
#include "../Animation/AnimBlendSequence.h"
#include "../Animation/AnimManager.h"
#include "../Animation/RpAnimBlend.h"
#include "../Collision/ColLine.h"
#include "../Collision/ColModel.h"
#include "../Collision/ColPoint.h"
#include "../Collision/ColSphere.h"
#include "../Control/script.h"
#include "../Core/Camera.h"
#include "../Core/General.h"
#include "../Core/ModelIds.h"
#include "../Core/Pad.h"
#include "../Core/Timer.h"
#include "../Core/World.h"
#include "../Event/Events.h"
#include "../Maths/Vector2D.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Peds/Ped.h"
#include "../Peds/PedGroup.h"
#include "../Peds/PedIntelligence.h"
#include "../Peds/PlayerPed.h"
#include "../Renderer/HierarchyIds.h"
#include "../Renderer/Streaming.h"
#include "../Vehicles/Automobile.h"
#include "../Vehicles/Bike.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/VehicleAnimGroupData.h"
#include "../Vehicles/handlingMgr.h"
#include "Task.h"
#include "TaskCar.h"
#include "TaskCarAccessories.h"
#include "TaskTypes.h"
// for CTaskUtilityLineUpPedWithCar::ProcessPed's draft
#include "../Peds/pedplacement.h"
#include <rtquat.h>
#include <rtslerp.h>

#include "../Collision/Collision.h"

// Android's (TaskCarUtils.cpp:38-42), the original's at 86f0f8-86f10c in this
// order: PC's code reads the last two
const float CCarEnterExit::ms_fSmallTurnAmount = 0.01f;
const float CCarEnterExit::ms_fMinSpeedPlayerCanStepOutCar = 0.24f;
const float CCarEnterExit::ms_fMinSpeedPlayerCanJumpOutCar = 0.4f;
const float CCarEnterExit::ms_fMaxSpeed_CanDragPedOut = 0.1f;
const float CCarEnterExit::ms_fMaxSpeed_PlayerCanDragPedOut = 0.2f;
float CCarEnterExit::ms_fPlayerMinQuitTime = 500.0f;
CVector CCarEnterExit::ms_vecPedGetUpAnimOffset;
CVector CCarEnterExit::ms_vecPedQuickDraggedOutCarAnimOffset;
bool CCarEnterExit::ms_bPedOffsetsCalculated;
CVector CCarEnterExit::ms_vecPedBedLAnimOffset;
CVector CCarEnterExit::ms_vecPedBedRAnimOffset;
CVector CCarEnterExit::ms_vecPedDeskAnimOffset;
CVector CCarEnterExit::ms_vecPedChairAnimOffset;

// The numbers left bare in this file (#4452) are Android's literals too: the
// angle tolerances as fractions of PI, the quick drag-out's animation offset
// (its first key frame's, written out), the 600 ms line-up blend and the tuning
// floats

// The door flags are CVehicle's m_nGettingInFlags/m_nGettingOutFlags bits, one
// per door: LF 1, LR 2, RF 4, RR 8. With bSettingFlags, a bike's or
// tandem-seated vehicle's seat takes both its sides' bits (front 5, rear 10).
int CCarEnterExit::ComputeDoorFlag(const CVehicle &vehicle, const int iDoor,
                                   const bool bSettingFlags) {
  int iDoorFlag = 0;
  if (bSettingFlags && (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
                        vehicle.UsesTandemSeating())) {
    switch (iDoor) {
    case CAR_DOOR_RF:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    case CAR_DOOR_RR:
      iDoorFlag = CAR_DOOR_FLAG_REAR_SEAT;
      break;
    case CAR_DOOR_LF:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    case CAR_DOOR_LR:
      iDoorFlag = CAR_DOOR_FLAG_REAR_SEAT;
      break;
    case CAR_WINDSCREEN:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    }
  } else {
    switch (iDoor) {
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      iDoorFlag = CAR_DOOR_FLAG_LF;
      break;
    case CAR_DOOR_LR:
      iDoorFlag = CAR_DOOR_FLAG_LR;
      break;
    case CAR_DOOR_RF:
      iDoorFlag = CAR_DOOR_FLAG_RF;
      break;
    case CAR_DOOR_RR:
      iDoorFlag = CAR_DOOR_FLAG_RR;
      break;
    }
  }
  return iDoorFlag;
}

int CCarEnterExit::ComputeOppositeDoorFlag(const CVehicle &vehicle,
                                           const int iDoor,
                                           const bool bSettingFlags) {
  int iDoorFlag = 0;
  if (bSettingFlags && (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
                        vehicle.UsesTandemSeating())) {
    switch (iDoor) {
    case CAR_DOOR_RF:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    case CAR_DOOR_RR:
      iDoorFlag = CAR_DOOR_FLAG_REAR_SEAT;
      break;
    case CAR_DOOR_LF:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    case CAR_DOOR_LR:
      iDoorFlag = CAR_DOOR_FLAG_REAR_SEAT;
      break;
    case CAR_WINDSCREEN:
      iDoorFlag = CAR_DOOR_FLAG_FRONT_SEAT;
      break;
    }
  } else {
    switch (iDoor) {
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      iDoorFlag = CAR_DOOR_FLAG_RF;
      break;
    case CAR_DOOR_LR:
      iDoorFlag = CAR_DOOR_FLAG_RR;
      break;
    case CAR_DOOR_RF:
      iDoorFlag = CAR_DOOR_FLAG_LF;
      break;
    case CAR_DOOR_RR:
      iDoorFlag = CAR_DOOR_FLAG_LR;
      break;
    }
  }
  return iDoorFlag;
}

bool CCarEnterExit::IsDriverDoorFlag(const CVehicle &vehicle, const uint8 flag,
                                     const bool bSettingFlags) {
  bool bIsDoor = false;
  if (bSettingFlags && (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
                        vehicle.UsesTandemSeating())) {
    switch (flag) {
    case CAR_DOOR_FLAG_FRONT_SEAT:
      bIsDoor = true;
      break;
    case CAR_DOOR_FLAG_REAR_SEAT:
      bIsDoor = false;
      break;
    }
  } else {
    switch (flag) {
    case CAR_DOOR_FLAG_LF:
      bIsDoor = true;
      break;
    case CAR_DOOR_FLAG_LR:
    case CAR_DOOR_FLAG_RF:
    case CAR_DOOR_FLAG_RR:
      bIsDoor = false;
      break;
    }
  }
  return bIsDoor;
}

bool CCarEnterExit::IsRoomForPedToLeaveCar(const CVehicle &vehicle,
                                           const int iDoor,
                                           CVector *pvecCarJackOffset) {
  CVector vecLocalSeatPosition, Seat, ExitPoint, ExtendedExitPoint,
      AnimExitPoint, vecAnimPos, Diff;
  CVehicleModelInfo *pModelInfo =
      (CVehicleModelInfo *)CModelInfo::GetModelInfo(vehicle.GetModelIndex());
  CColPoint TestColPoint;
  CEntity *TestEntity = nullptr;
  TestColPoint.SetPosition(0.0f, 0.0f, 0.0f);
  float Length, ZCeiling, ZFloor;

  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
      vehicle.UsesTandemSeating()) {
    if (iDoor == CAR_DOOR_LR || iDoor == CAR_DOOR_RR)
      vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
    else
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();

    if (iDoor == CAR_DOOR_LF || iDoor == CAR_DOOR_LR)
      vecLocalSeatPosition.x = -vecLocalSeatPosition.x;
  } else {
    switch (iDoor) {
    case CAR_DOOR_LF:
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      vecLocalSeatPosition.x = -vecLocalSeatPosition.x;
      break;
    case CAR_DOOR_RF:
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      break;
    case CAR_DOOR_LR:
      vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
      vecLocalSeatPosition.x = -vecLocalSeatPosition.x;
      break;
    case CAR_DOOR_RR:
      vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
      break;
    default:
      return false;
    }
  }

  Seat = vehicle.GetMatrix() * vecLocalSeatPosition;
  ExitPoint = GetPositionToOpenCarDoor(vehicle, iDoor);

  if (pvecCarJackOffset) {
    vecAnimPos = *pvecCarJackOffset;
    if (iDoor == CAR_DOOR_RF || iDoor == CAR_DOOR_RR)
      vecAnimPos.x = -vecAnimPos.x;
    AnimExitPoint = Multiply3x3(vehicle.GetMatrix(), vecAnimPos);
    ExitPoint += AnimExitPoint;
  }

  if (vehicle.GetMatrix().GetUp().z < 0.0f) {
    Seat.z += 0.5f;
    ExitPoint.z += 0.5f;
  }

  Diff = ExitPoint - Seat;
  Diff.z = 0.0f;

  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE) {
    ExitPoint.z += CAR_EXIT_BIKE_RAISE;
    ExtendedExitPoint = ExitPoint;
    ExitPoint.z += CAR_EXIT_TEST_RADIUS;
  } else {
    Length = Diff.Magnitude();
    ExtendedExitPoint =
        Seat + Diff * ((Length + CAR_EXIT_TEST_RADIUS) / Length);
    ExtendedExitPoint.z = ExitPoint.z;
  }

  if (!CWorld::GetIsLineOfSightClear(Seat, ExtendedExitPoint, true, false,
                                     false, true, false, false, false))
    return false;

  bool bTestBuildings = true;
  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_TRAIN)
    bTestBuildings = false;
  CEntity *pHitEntity = CWorld::TestSphereAgainstWorld(
      ExitPoint, CAR_EXIT_TEST_RADIUS, (CEntity *)&vehicle, bTestBuildings,
      true, false, true, false, false);
  if (pHitEntity && !(pHitEntity->GetModelIndex() == MODEL_TUGSTAIR &&
                      vehicle.GetModelIndex() == MODEL_AT400)) {
    if (pHitEntity != vehicle.m_pAttachToEntity)
      return false;
  }

  // the call's result is kept in bHit and tested after the col point's z is
  // read: the original loads ZFloor before its test (and pops it again with
  // fstp st(0) on the return-false path), which cl only does in that statement
  // order; testing the call straight in the if (Android) loads it after the
  // test, 152-249 bytes off (#713)
  bool bHit = CWorld::ProcessVerticalLine(ExitPoint, CAR_EXIT_TEST_HEIGHT,
                                          TestColPoint, TestEntity, true, false,
                                          false, true, false, false, nullptr);
  ZCeiling = TestColPoint.GetPosition().z;
  if (bHit && ZCeiling > ExitPoint.z &&
      ExitPoint.z + CAR_EXIT_MIN_HEADROOM > ZCeiling)
    return false;

  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BOAT ||
      vehicle.GetModelIndex() == MODEL_SKIMMER ||
      vehicle.GetModelIndex() == MODEL_VORTEX ||
      vehicle.GetModelIndex() == MODEL_SEASPAR ||
      vehicle.GetModelIndex() == MODEL_LEVIATHN) {
    ZFloor = ZCeiling - 1.0f;
  } else {
    bHit = CWorld::ProcessVerticalLine(ExitPoint, -CAR_EXIT_TEST_HEIGHT,
                                       TestColPoint, TestEntity, true, false,
                                       false, true, false, false, nullptr);
    ZFloor = TestColPoint.GetPosition().z;
    if (!bHit)
      return false;
  }

  if (ZCeiling != 0.0f && ZCeiling < ZFloor)
    return false;
  else
    return true;
}

// PC's own version: Android's comments on this function are about arm64. The
// windscreen branch multiplies by the whole matrix (operator*), the bike branch
// negates with a multiply by -1, the door tests are written the other way
// round, the bike's branch doesn't return early, and iOffsetType is left unset
// for a door that isn't one of the five
CVector CCarEnterExit::GetPositionToOpenCarDoor(const CVehicle &vehicle,
                                                const int iDoor) {
  CVector vecLocalSeatPosition;
  CVector vecAnimationOffset;
  CVector vecPositionToRunAnim;
  CVector vecPositionOfCar;
  float fWideVehicleXBlendOffset = 0.0f;
  CVehicle *pVehicle = (CVehicle *)&vehicle;

  CVehicleModelInfo *pModelInfo =
      (CVehicleModelInfo *)CModelInfo::GetModelInfo(vehicle.GetModelIndex());

  if ((vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
       vehicle.UsesTandemSeating())) {
    if (iDoor == CAR_WINDSCREEN) {
      vecAnimationOffset = CVehicleAnimGroupData::ComputeAnimDoorOffsets(
          vehicle.pHandling->AnimGroup,
          CVehicleAnimGroup::ANIM_OFFSET_GET_IN_WINDOW);
      vecAnimationOffset.x = -vecAnimationOffset.x;
      vecAnimationOffset.z = -vecAnimationOffset.z;
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      vecPositionToRunAnim = vecAnimationOffset + vecLocalSeatPosition;
      vecPositionToRunAnim = vehicle.GetMatrix() * vecPositionToRunAnim;
    } else {
      vecAnimationOffset = CVehicleAnimGroupData::ComputeAnimDoorOffsets(
          vehicle.pHandling->AnimGroup,
          CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR);
      if (iDoor == CAR_DOOR_LR || iDoor == CAR_DOOR_RR)
        vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
      else
        vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();

      if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE) {
        if (iDoor == CAR_DOOR_RR || iDoor == CAR_DOOR_RF)
          vecAnimationOffset.x *= -1.0f;
        ((CBike *)pVehicle)
            ->GetCorrectedWorldDoorPosition(
                vecPositionToRunAnim, vecAnimationOffset, vecLocalSeatPosition);
      } else {
        fWideVehicleXBlendOffset = vehicle.pHandling->fSeatOffsetDist;
        if (iDoor == CAR_DOOR_RR || iDoor == CAR_DOOR_RF) {
          vecAnimationOffset.x *= -1.0f;
          vecLocalSeatPosition.x += fWideVehicleXBlendOffset;
        } else
          vecLocalSeatPosition.x -= fWideVehicleXBlendOffset;

        vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
        vecPositionToRunAnim = vehicle.GetMatrix() * vecPositionToRunAnim;
      }
    }
  } else {
    // Fix from SilentPatch (MIT, by Silent, contributed by B1ack_Wh1te): a
    // van's rear doors are lined up for with no seat offset, as
    // CTaskUtilityLineUpPedWithCar::GetLocalPositionToOpenCarDoor (bIsVan) has
    // them, so the ped doesn't jump sideways when the animation starts. PC
    // compared the handling's animation group, which counts from ANIM_VEH_STD,
    // with 101, ANIM_VEH_VAN's own number, which no vehicle's group is
    if (vehicle.pHandling->AnimGroup + ANIM_VEH_STD == ANIM_VEH_VAN &&
        (iDoor == CAR_DOOR_LR || iDoor == CAR_DOOR_RR))
      fWideVehicleXBlendOffset = 0.0f;
    else
      fWideVehicleXBlendOffset = vehicle.pHandling->fSeatOffsetDist;

    // the front door's for a door that's none of these (PC went on with
    // iOffsetType unset)
    int iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
    if (iDoor == CAR_DOOR_LR || iDoor == CAR_DOOR_RR)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_REAR_DOOR;
    else if (iDoor == CAR_WINDSCREEN)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_WINDOW;
    vecAnimationOffset = CVehicleAnimGroupData::ComputeAnimDoorOffsets(
        vehicle.pHandling->AnimGroup, iOffsetType);

    switch (iDoor) {
    case CAR_DOOR_LF:
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      vecLocalSeatPosition.x =
          -(vecLocalSeatPosition.x + fWideVehicleXBlendOffset);
      break;
    case CAR_DOOR_RF:
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      vecLocalSeatPosition.x += fWideVehicleXBlendOffset;
      vecAnimationOffset.x = -vecAnimationOffset.x;
      break;
    case CAR_DOOR_LR:
      vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
      vecLocalSeatPosition.x =
          -(vecLocalSeatPosition.x + fWideVehicleXBlendOffset);
      break;
    case CAR_DOOR_RR:
      vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
      vecLocalSeatPosition.x += fWideVehicleXBlendOffset;
      vecAnimationOffset.x = -vecAnimationOffset.x;
      break;
    default:
      vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
      vecAnimationOffset = CVector(0.0f, 0.0f, 0.0f);
      break;
    }

    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;

    if (vehicle.GetVehicleType() == VEHICLE_TYPE_MONSTERTRUCK ||
        (vehicle.pHandling->mFlags & MF_IS_BIG &&
         vehicle.GetVehicleType() != VEHICLE_TYPE_PLANE))
      vecPositionToRunAnim.z =
          OPEN_CAR_DOOR_BIG_VEHICLE_HEIGHT - vehicle.GetHeightAboveRoad();

    vecPositionToRunAnim =
        Multiply3x3(vehicle.GetMatrix(), vecPositionToRunAnim);
    vecPositionOfCar = vehicle.GetPosition();
    vecPositionToRunAnim += vecPositionOfCar;

    vecLocalSeatPosition =
        Multiply3x3(vehicle.GetMatrix(), vecLocalSeatPosition);
    vecPositionOfCar = vehicle.GetPosition();
    vecLocalSeatPosition += vecPositionOfCar;
  }

  return vecPositionToRunAnim;
}

bool CCarEnterExit::IsCarDoorInUse(const CVehicle &vehicle, const int iDoor,
                                   const int iDoorOpposite) {
  bool b1 = false;
  if (iDoor) {
    int iDoorFlag1 = 0;
    switch (iDoor) {
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      iDoorFlag1 = CAR_DOOR_FLAG_LF;
      break;
    case CAR_DOOR_LR:
      iDoorFlag1 = CAR_DOOR_FLAG_LR;
      break;
    case CAR_DOOR_RF:
      iDoorFlag1 = CAR_DOOR_FLAG_RF;
      break;
    case CAR_DOOR_RR:
      iDoorFlag1 = CAR_DOOR_FLAG_RR;
      break;
    }
    b1 = (vehicle.m_nGettingInFlags & iDoorFlag1) ||
         (vehicle.m_nGettingOutFlags & iDoorFlag1);
  }

  bool b2 = false;
  if (iDoorOpposite) {
    int iDoorFlag2 = 0;
    switch (iDoorOpposite) {
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      iDoorFlag2 = CAR_DOOR_FLAG_LF;
      break;
    case CAR_DOOR_LR:
      iDoorFlag2 = CAR_DOOR_FLAG_LR;
      break;
    case CAR_DOOR_RF:
      iDoorFlag2 = CAR_DOOR_FLAG_RF;
      break;
    case CAR_DOOR_RR:
      iDoorFlag2 = CAR_DOOR_FLAG_RR;
      break;
    }
    b2 = (vehicle.m_nGettingInFlags & iDoorFlag2) ||
         (vehicle.m_nGettingOutFlags & iDoorFlag2);
  }

  return b1 || b2;
}

bool CCarEnterExit::IsCarDoorReady(const CVehicle &vehicle, const int iDoor) {
  return vehicle.IsDoorReady(iDoor) || vehicle.IsDoorFullyOpen(iDoor);
}

bool CCarEnterExit::CarHasDoorToOpen(const CVehicle &vehicle, const int iDoor) {
  return !vehicle.IsDoorMissing(iDoor) && !vehicle.IsDoorFullyOpen(iDoor);
}

bool CCarEnterExit::CarHasDoorToClose(const CVehicle &vehicle,
                                      const int iDoor) {
  return !vehicle.IsDoorMissing(iDoor) && !vehicle.IsDoorClosed(iDoor);
}

bool CCarEnterExit::CarHasOpenableDoor(const CVehicle &vehicle, const int iDoor,
                                       const CPed &ped) {
  return vehicle.CanPedOpenLocks(&ped);
}

bool CCarEnterExit::CarHasPartiallyOpenDoor(const CVehicle &vehicle,
                                            const int iDoor) {
  return !vehicle.IsDoorMissing(iDoor) && !vehicle.IsDoorFullyOpen(iDoor) &&
         !vehicle.IsDoorClosed(iDoor);
}

bool CCarEnterExit::IsVehicleHealthy(const CVehicle &vehicle) {
  return vehicle.GetStatus() != STATUS_WRECKED;
}

bool CCarEnterExit::IsPedHealthy(const CPed &ped) {
  return ped.m_nHealth > 0.0f;
}

// PC's test is compiled out: a quick jack is never possible
bool CCarEnterExit::IsCarQuickJackPossible(const CVehicle &vehicle,
                                           const int iDoor, const CPed &ped) {
  return false;
}

// Each case is `if (...) { b = true; }`: the DWARF's b is const 0 then const 1
// and the ifs are six lines apart. As `b = ... != NULL` arm64's tails differ
// (cset w8 and a copy on every path, where one case has cset w0; ret). The
// 15/16 test adds ANIM_VEH_STD to compare with the AssocGroupId: the add has
// two uses after EarlyCSE, so the first InstCombine can't drop it and narrow
// the compares to i8 (a uxtb on armv7), and the chain merges on i32. The
// columns fit: the group's start at 1144:31, after `ANIM_VEH_COACH == `, and
// the `||` at 1144:75, after `+ ANIM_VEH_STD`.
bool CCarEnterExit::IsCarSlowJackRequired(const CVehicle &vehicle,
                                          const int iDoor, const CPed &ped) {
  bool b = false;
  if ((vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
       vehicle.UsesTandemSeating())) {
    switch (iDoor) {
    case CAR_DOOR_RF:
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      if (vehicle.pDriver) {
        b = true;
      }
      break;
    case CAR_DOOR_RR:
    case CAR_DOOR_LR:
      if (vehicle.pPassengers[0]) {
        b = true;
      }
      break;
    }
  } else if (ANIM_VEH_COACH == vehicle.pHandling->AnimGroup + ANIM_VEH_STD ||
             ANIM_VEH_BUS == vehicle.pHandling->AnimGroup + ANIM_VEH_STD) {
    switch (iDoor) {
    // not in Android: PC tests for the front right door first, and returns from
    // it on its own
    case CAR_DOOR_RF:
      b = false;
      break;
    case CAR_DOOR_LF:
      if (vehicle.pDriver) {
        b = true;
      }
      break;
    }
  } else {
    switch (iDoor) {
    case CAR_DOOR_LF:
      if (vehicle.pDriver) {
        b = true;
      }
      break;
    case CAR_DOOR_RF:
      if (vehicle.pPassengers[0]) {
        b = true;
      }
      break;
    case CAR_DOOR_LR:
      if (vehicle.pPassengers[1]) {
        b = true;
      }
      break;
    case CAR_DOOR_RR:
      if (vehicle.pPassengers[2]) {
        b = true;
      }
      break;
    }
  }
  return b;
}

CPed *CCarEnterExit::ComputeQuickJackedPed(const CVehicle &vehicle,
                                           const int iTargetDoor) {
  CPed *pPed = nullptr;
  switch (iTargetDoor) {
  case CAR_DOOR_LF:
    pPed = vehicle.pDriver;
    break;
  case CAR_DOOR_LR:
    pPed = vehicle.pPassengers[1];
    break;
  }
  return pPed;
}

CPed *CCarEnterExit::ComputeSlowJackedPed(const CVehicle &vehicle,
                                          const int iTargetDoor) {
  CPed *pPed = nullptr;
  if ((vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
       vehicle.UsesTandemSeating())) {
    switch (iTargetDoor) {
    case CAR_DOOR_RF:
    case CAR_DOOR_LF:
    case CAR_WINDSCREEN:
      pPed = vehicle.pDriver;
      break;
    case CAR_DOOR_RR:
    case CAR_DOOR_LR:
      pPed = vehicle.pPassengers[0];
      break;
    }
  } else {
    switch (iTargetDoor) {
    case CAR_DOOR_LF:
      pPed = vehicle.pDriver;
      break;
    case CAR_DOOR_RF:
      pPed = vehicle.pPassengers[0];
      break;
    case CAR_DOOR_LR:
      pPed = vehicle.pPassengers[1];
      break;
    case CAR_DOOR_RR:
      pPed = vehicle.pPassengers[2];
      break;
    }
  }
  return pPed;
}

bool CCarEnterExit::IsVehicleStealable(const CVehicle &vehicleToSteal,
                                       const CPed &ped) {
  CVehicle &vehicle = (CVehicle &)vehicleToSteal;
  if (vehicle.GetVehicleType() == VEHICLE_TYPE_PLANE ||
      vehicle.GetVehicleType() == VEHICLE_TYPE_HELI)
    return false;

  if ((vehicle.GetBaseVehicleType() == VEHICLE_TYPE_CAR ||
       vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE) &&
      (vehicle.GetVehicleCreatedBy() == RANDOM_VEHICLE ||
       vehicle.GetVehicleCreatedBy() == PARKED_VEHICLE ||
       ped.m_pMyVehicle == &vehicle)) {
    CUpsideDownCarCheck upsideDownCarChecker;
    if (!upsideDownCarChecker.IsCarUpsideDown(&vehicle) &&
        vehicle.CanBeDriven() && !vehicle.IsLawEnforcementVehicle() &&
        !(vehicle.pDriver &&
          (vehicle.pDriver->GetCharCreatedBy() == MISSION_CHAR ||
           vehicle.pDriver->IsPlayer() ||
           ped.GetPedIntelligence()->IsFriendlyWith(*vehicle.pDriver) ||
           CPedGroups::AreInSameGroup(&ped, vehicle.pDriver)))) {
      CPedGroup *pPedGroup = CPedGroups::GetPedsGroup(&ped);
      if (!(pPedGroup && pPedGroup->IsAnyoneUsingCar(vehicle)) &&
          !vehicle.m_pFire && vehicle.m_nHealth > CAR_STEALABLE_MIN_HEALTH &&
          !vehicle.IsUpsideDown() && !vehicle.IsOnItsSide() &&
          IsClearToDriveAway(vehicle))
        return true;
    }
  }
  return false;
}

int CCarEnterExit::ComputeTargetDoorToExit(const CVehicle &vehicle,
                                           const CPed &ped) {
  int iTargetDoor = -1;

  // the group as an AssocGroupId, as this binary has it: Android's compares the
  // raw 15 and 16
  if (vehicle.pDriver == &ped)
    iTargetDoor = CAR_DOOR_LF;
  else if (vehicle.pHandling->AnimGroup + ANIM_VEH_STD == ANIM_VEH_COACH ||
           vehicle.pHandling->AnimGroup + ANIM_VEH_STD == ANIM_VEH_BUS)
    iTargetDoor = CAR_DOOR_RF;
  else if (vehicle.pPassengers[0] == &ped) {
    if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
        vehicle.UsesTandemSeating())
      iTargetDoor = CAR_DOOR_LR;
    else
      iTargetDoor = CAR_DOOR_RF;
  } else if (vehicle.pPassengers[1] == &ped)
    iTargetDoor = CAR_DOOR_LR;
  else if (vehicle.pPassengers[2] == &ped)
    iTargetDoor = CAR_DOOR_RR;
  return iTargetDoor;
}

int CCarEnterExit::ComputeTargetDoorToEnterAsPassenger(const CVehicle &vehicle,
                                                       const int iSeat) {
  int iTargetDoor = -1;

  if (vehicle.m_nVehicleFlags.bIsBus)
    iTargetDoor = CAR_DOOR_RF;
  else {
    switch (iSeat) {
    case 0:
      if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
          vehicle.UsesTandemSeating())
        iTargetDoor = CAR_DOOR_LR;
      else
        iTargetDoor = CAR_DOOR_RF;
      break;
    case 1:
      iTargetDoor = CAR_DOOR_LR;
      break;
    case 2:
      iTargetDoor = CAR_DOOR_RR;
      break;
    }
  }
  return iTargetDoor;
}

int CCarEnterExit::ComputePassengerIndexFromCarDoor(const CVehicle &vehicle,
                                                    const int iDoor) {
  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
      vehicle.UsesTandemSeating()) {
    switch (iDoor) {
    case CAR_DOOR_RR:
    case CAR_DOOR_LR:
      return 0;
    }
  } else {
    switch (iDoor) {
    case CAR_DOOR_RF:
      return 0;
    case CAR_DOOR_RR:
      return 2;
    case CAR_DOOR_LR:
      return 1;
    }
  }
  return -1;
}

// A fix of PC's own read (#4427, ubF; GTA_FIXES: the wiki's Fixes page): PC
// reads pPassengers[ComputePassengerIndexFromCarDoor(...)] with the index -1
// for a door with no passenger seat (the driver's door, a bike's or tandem
// seat's front ones, or 0 for "any seat"). That's undefined, though in PC's
// CVehicle the pointer before pPassengers is pDriver, so PC gets the driver.
// This gives the same ped by name
CPed *CCarEnterExit::ComputePassengerFromCarDoor(const CVehicle &vehicle,
                                                 const int iDoor) {
  const int iPassengerIndex = ComputePassengerIndexFromCarDoor(vehicle, iDoor);
  return iPassengerIndex >= 0 ? vehicle.pPassengers[iPassengerIndex]
                              : vehicle.pDriver;
}

bool CCarEnterExit::IsPlayerToQuitCarEnter(const CPed &ped,
                                           const CVehicle &vehicle,
                                           const int iEnterCarStartTime,
                                           CTask *pSubTask) {
  CPad *pPad = ((CPlayerPed *)&ped)->GetPadFromPlayer();
  float fTaskHeading = ped.GetCurrentHeading();
  bool bResult = false;
  bool bAtTheCar = false;

  if (pSubTask) {
    switch (pSubTask->GetTaskType()) {
    case CTaskTypes::TASK_COMPLEX_LEAVE_CAR:
    case CTaskTypes::TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE:
    case CTaskTypes::TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE:
    case CTaskTypes::TASK_SIMPLE_BIKE_PICK_UP:
    case CTaskTypes::TASK_SIMPLE_CAR_QUICK_DRAG_PED_OUT:
    case CTaskTypes::TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT:
      bAtTheCar = true;
      [[fallthrough]];
    case CTaskTypes::TASK_SIMPLE_STAND_STILL:
    case CTaskTypes::TASK_COMPLEX_FALL_AND_GET_UP:
    case CTaskTypes::TASK_SIMPLE_CAR_ALIGN:
    case CTaskTypes::TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE:
    case CTaskTypes::TASK_SIMPLE_CAR_GET_IN:
    case CTaskTypes::TASK_SIMPLE_CAR_SHUFFLE:
    case CTaskTypes::TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER:
    case CTaskTypes::TASK_SIMPLE_CAR_SET_PED_OUT:
    case CTaskTypes::TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR:
      // through m_pMat: the original has no copy of CMatrix's const GetRight,
      // which the const vehicle's GetMatrix() would call (#3901); so in
      // GetNearestCarDoor
      if (DotProduct(ped.GetPosition() - vehicle.GetPosition(),
                     vehicle.m_pMat->GetRight()) > 0.0f)
        fTaskHeading = (PI / 2.0f) + vehicle.GetHeading();
      else
        fTaskHeading = -(PI / 2.0f) + vehicle.GetHeading();

      if (vehicle.GetMatrix().GetUp().z < 0.0f) {
        fTaskHeading += PI;
        if (fTaskHeading > PI)
          fTaskHeading -= (2.0f * PI);
      }
      if (fTaskHeading > PI)
        fTaskHeading -= (2.0f * PI);
      else if (fTaskHeading < -PI)
        fTaskHeading += (2.0f * PI);
      break;
    }
  }

  if (vehicle.m_pFire)
    bResult = true;
  else if (pPad->DisablePlayerControls) {
  } else if (bAtTheCar && pPad->MeleeAttackJustDown())
    bResult = true;
  else if (bAtTheCar || (float)(CTimer::GetTimeInMilliseconds() -
                                iEnterCarStartTime) > ms_fPlayerMinQuitTime) {
    CVector2D vecStick(pPad->GetPedWalkLeftRight(), pPad->GetPedWalkUpDown());
    float fInputDirn = CGeneral::GetRadianAngleBetweenPoints(
                           0.0f, 0.0f, -vecStick.x, vecStick.y) -
                       TheCamera.Orientation;
    float fInputMag = vecStick.Magnitude() * (1.0f / PAD_STICK_RANGE);
    if (fInputDirn > fTaskHeading + PI)
      fInputDirn -= (2.0f * PI);
    else if (fInputDirn < fTaskHeading - PI)
      fInputDirn += (2.0f * PI);
    if (fInputMag > QUIT_CAR_ENTER_MIN_STICK &&
        CMaths::Abs(fInputDirn - fTaskHeading) > (PI / 4.0f))
      bResult = true;
  }
  return bResult;
}

bool CCarEnterExit::IsPathToDoorBlockedByVehicleCollisionModel(
    const CPed &ped, CVehicle &vehicle, const CVector &door_pos) {
  if (vehicle.GetModelIndex() == MODEL_AT400)
    return false;

  CColModel &cm = vehicle.GetColModel();
  CCollisionData *pColData = cm.GetCollisionData();
  CMatrix &mat = vehicle.GetMatrix();
  CMatrix objspace_mat;
  Invert(mat, objspace_mat);
  CVector objspace_pedpos;
  objspace_pedpos.FromMultiply(objspace_mat, ped.GetPosition());
  CVector objspace_doorpos;
  objspace_doorpos.FromMultiply(objspace_mat, door_pos);

  CColSphere csphere;
  CColLine line;
  int i;

  line.m_vecStart = objspace_pedpos;
  line.m_vecEnd = objspace_doorpos;
  line.m_vecEnd.z = line.m_vecStart.z;

  for (i = 0; i < pColData->m_nNoOfSpheres; i++) {
    csphere.m_vecCentre = pColData->m_pSphereArray[i].m_vecCentre;
    csphere.m_vecCentre.z = line.m_vecStart.z;
    csphere.m_fRadius = pColData->m_pSphereArray[i].m_fRadius;
    bool isects = CCollision::TestLineSphere(line, csphere);
    if (isects)
      break;
  }

  if (i != pColData->m_nNoOfSpheres)
    return true;
  return false;
}

void CCarEnterExit::MakeUndraggedPassengerPedsLeaveCar(
    const CVehicle &vehicle, const CPed *pDraggedPed,
    const CPed *pDraggingPed) {
  int i;
  for (i = 0; i < vehicle.m_nMaxPassengers; i++) {
    CPed *pPassenger = vehicle.pPassengers[i];
    if (pPassenger && pPassenger != pDraggedPed &&
        !pPassenger->m_nPedFlags.bStayInCarOnJack) {
      CEventPedEnteredMyVehicle event(
          pDraggingPed, &vehicle,
          ComputeTargetDoorToExit(vehicle, *pPassenger));
      pPassenger->GetPedIntelligence()->AddEvent(event, false);
    }
  }
}

void CCarEnterExit::MakeUndraggedDriverPedLeaveCar(const CVehicle &vehicle,
                                                   const CPed &pedGettingIn) {
  CPed *pDriver = vehicle.pDriver;
  CEventDraggedOutCar event(&vehicle, &pedGettingIn, true);
  pDriver->GetPedIntelligence()->AddEvent(event, false);
}

void CCarEnterExit::RemoveCarSitAnim(const CPed &ped) {
  CAnimBlendAssociation *pAnim;
  pAnim = RpAnimBlendClumpGetFirstAssociation((RpClump *)ped.m_pRwObject,
                                              ABA_FLAG_USER5);
  while (pAnim) {
    pAnim->SetFlag(ABA_FLAG_ISBLENDAUTOREMOVE);
    pAnim->SetBlendDelta(-ANIM_INSTANT_BLEND_DELTA);
    pAnim = RpAnimBlendGetNextAssociation(pAnim, ABA_FLAG_USER5);
  }

  CAnimManager::BlendAnimation((RpClump *)ped.m_pRwObject,
                               ped.m_motionAnimGroup, ANIM_STD_IDLE,
                               ANIM_INSTANT_BLEND_DELTA);
}

void CCarEnterExit::RemoveGetInAnims(const CPed &ped) {
  CAnimBlendAssociation *pAnim;
  pAnim = RpAnimBlendClumpGetFirstAssociation((RpClump *)ped.m_pRwObject,
                                              ABA_FLAG_ISPARTIAL);
  while (pAnim) {
    pAnim->SetFlag(ABA_FLAG_ISBLENDAUTOREMOVE);
    pAnim->SetBlendDelta(-ANIM_INSTANT_BLEND_DELTA);
    pAnim = RpAnimBlendGetNextAssociation(pAnim, ABA_FLAG_ISPARTIAL);
  }
}

void CCarEnterExit::AddInCarAnim(const CVehicle &Vehicle, CPed *pPed,
                                 bool bDriver) {
  if (bDriver) {
    if (((CVehicle &)Vehicle).GetRideAnimData()) {
      CAnimManager::BlendAnimation(
          (RpClump *)pPed->m_pRwObject,
          ((CVehicle &)Vehicle).GetRideAnimData()->m_animGroup, ANIM_BIKE_RIDE,
          ANIM_INSTANT_BLEND_DELTA);
    } else if (Vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BOAT) {
      if (Vehicle.pHandling->mFlags & MF_SIT_IN_BOAT)
        CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                     ANIM_STD_CAR_SIT,
                                     ANIM_INSTANT_BLEND_DELTA);
      else
        CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                     ANIM_STD_BOAT_DRIVE,
                                     ANIM_INSTANT_BLEND_DELTA);
    } else if (Vehicle.m_nVehicleFlags.bLowVehicle)
      CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                   ANIM_STD_CAR_SIT_LO,
                                   ANIM_INSTANT_BLEND_DELTA);
    else
      CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                   ANIM_STD_CAR_SIT, ANIM_INSTANT_BLEND_DELTA);
  } else {
    if (((CVehicle &)Vehicle).GetRideAnimData()) {
      CAnimManager::BlendAnimation(
          (RpClump *)pPed->m_pRwObject,
          ((CVehicle &)Vehicle).GetRideAnimData()->m_animGroup, ANIM_BIKE_RIDE,
          ANIM_INSTANT_BLEND_DELTA);
    } else if (Vehicle.m_nVehicleFlags.bLowVehicle)
      CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                   ANIM_STD_CAR_SIT_P_LO,
                                   ANIM_INSTANT_BLEND_DELTA);
    else
      CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject, ANIM_STD_PED,
                                   ANIM_STD_CAR_SIT_P,
                                   ANIM_INSTANT_BLEND_DELTA);
  }
  pPed->StopNonPartialAnims();
}

void CCarEnterExit::SetAnimOffsetForEnterOrExitVehicle() {
  if (ms_bPedOffsetsCalculated)
    return;

  int32 intHouseIndex = CAnimManager::GetAnimationBlockIndex("int_house");
  int32 intOfficeIndex = CAnimManager::GetAnimationBlockIndex("int_office");
  CStreaming::RequestAnimations(intOfficeIndex, STRFLAG_FORCE_LOAD);
  CStreaming::RequestAnimations(intHouseIndex, STRFLAG_FORCE_LOAD);
  CStreaming::LoadAllRequestedModels(false);
  CAnimManager::AddAnimBlockRef(intOfficeIndex);
  CAnimManager::AddAnimBlockRef(intHouseIndex);

  // each offset is how far the animation moves the ped: its last key frame's
  // translation less its first's RV (#3296): libGTASA inlines
  // GetAnimSequence(int) at all five reads (1796, 2006, 2022, 2038, 2054). PC
  // calls GetAnimSequences(): with GetAnimSequence(0) this function's bytes
  // stay the same, but the unit no longer emits its copy of GetAnimSequences
  // (4d1350), which the exe places from it (set, rvn3, 2026-11-21)
  CAnimBlendStaticAssociation *pAnim =
      CAnimManager::GetAnimAssociation(ANIM_STD_PED, ANIM_STD_GET_UP);
  CAnimBlendHierarchy *pAnimBlendHierarchy = pAnim->GetAnimHierarchy();
  CAnimBlendSequence *pAnimBlendSequence =
      pAnimBlendHierarchy->GetAnimSequences();
  CAnimBlendKeyFrame *pKF;
  CAnimManager::UncompressAnimation(pAnimBlendHierarchy);
  if (pAnimBlendSequence->GetNumKeyFrames() > 0)
    ms_vecPedGetUpAnimOffset =
        pAnimBlendSequence->GetKeyFrame(0).m_vecTranslation;

  ms_vecPedQuickDraggedOutCarAnimOffset =
      CVector(-1.841797f, -0.3261719f, -0.01269531f);

  pAnim = CAnimManager::GetAnimAssociation(ANIM_INT_HOUSE_PED,
                                           ANIM_INT_BEDRM_BED_IN_L);
  pAnimBlendHierarchy = pAnim->GetAnimHierarchy();
  pAnimBlendSequence = pAnimBlendHierarchy->GetAnimSequences();
  CAnimManager::UncompressAnimation(pAnimBlendHierarchy);
  if (pAnimBlendSequence->GetNumKeyFrames() > 0) {
    pKF = &pAnimBlendSequence->GetKeyFrame(
        pAnimBlendSequence->GetNumKeyFrames() - 1);
    ms_vecPedBedLAnimOffset = pKF->m_vecTranslation;
    ms_vecPedBedLAnimOffset -=
        pAnimBlendSequence->GetKeyFrame(0).m_vecTranslation;
  }

  pAnim = CAnimManager::GetAnimAssociation(ANIM_INT_HOUSE_PED,
                                           ANIM_INT_BEDRM_BED_IN_R);
  pAnimBlendHierarchy = pAnim->GetAnimHierarchy();
  pAnimBlendSequence = pAnimBlendHierarchy->GetAnimSequences();
  CAnimManager::UncompressAnimation(pAnimBlendHierarchy);
  if (pAnimBlendSequence->GetNumKeyFrames() > 0) {
    pKF = &pAnimBlendSequence->GetKeyFrame(
        pAnimBlendSequence->GetNumKeyFrames() - 1);
    ms_vecPedBedRAnimOffset = pKF->m_vecTranslation;
    ms_vecPedBedRAnimOffset -=
        pAnimBlendSequence->GetKeyFrame(0).m_vecTranslation;
  }

  pAnim = CAnimManager::GetAnimAssociation(ANIM_INT_OFFICE_PED,
                                           ANIM_INT_OFFICE_DESK_IN);
  pAnimBlendHierarchy = pAnim->GetAnimHierarchy();
  pAnimBlendSequence = pAnimBlendHierarchy->GetAnimSequences();
  CAnimManager::UncompressAnimation(pAnimBlendHierarchy);
  if (pAnimBlendSequence->GetNumKeyFrames() > 0) {
    pKF = &pAnimBlendSequence->GetKeyFrame(
        pAnimBlendSequence->GetNumKeyFrames() - 1);
    ms_vecPedDeskAnimOffset = pKF->m_vecTranslation;
    ms_vecPedDeskAnimOffset -=
        pAnimBlendSequence->GetKeyFrame(0).m_vecTranslation;
  }

  pAnim = CAnimManager::GetAnimAssociation(ANIM_INT_HOUSE_PED,
                                           ANIM_INT_LOUNGE_CHAIR_IN);
  pAnimBlendHierarchy = pAnim->GetAnimHierarchy();
  pAnimBlendSequence = pAnimBlendHierarchy->GetAnimSequences();
  CAnimManager::UncompressAnimation(pAnimBlendHierarchy);
  if (pAnimBlendSequence->GetNumKeyFrames() > 0) {
    pKF = &pAnimBlendSequence->GetKeyFrame(
        pAnimBlendSequence->GetNumKeyFrames() - 1);
    ms_vecPedChairAnimOffset = pKF->m_vecTranslation;
    ms_vecPedChairAnimOffset -=
        pAnimBlendSequence->GetKeyFrame(0).m_vecTranslation;
  }

  CAnimManager::RemoveAnimBlockRef(intHouseIndex);
  CAnimManager::RemoveAnimBlockRef(intOfficeIndex);
  ms_bPedOffsetsCalculated = true;
}

CTaskUtilityLineUpPedWithCar::CTaskUtilityLineUpPedWithCar(
    const CVector &vInitialBlendVector, const int iBlendTime, const int nZflag,
    const int iTargetDoor)
    : m_vInitialBlendVector(vInitialBlendVector),
      m_fGroundZCoord(LINE_UP_NO_GROUND_Z),
      m_iBlendTime(CTimer::GetTimeInMilliseconds() + iBlendTime),
      m_nZFlag(nZflag), m_iTargetDoor(iTargetDoor) {}

CTaskUtilityLineUpPedWithCar::~CTaskUtilityLineUpPedWithCar() {}

bool CTaskUtilityLineUpPedWithCar::ProcessPed(CPed *pPed, CVehicle *pVehicle,
                                              CAnimBlendAssociation *pAnim) {
  CVector vecOffset;
  float fTotalTime;
  float fTimeleft, fBlendDelta, fTimeStep;
  float fXBlend, fZBlend;
  bool bIsUpsideDown = false;

  if (m_nZFlag == 0)
    pPed->SetMoveSpeed(CVector(0.0f, 0.0f, 0.0f));

  if (pVehicle->GetMatrix().GetUp().z <= -LINE_UP_UPSIDE_DOWN_UP_Z) {
    bIsUpsideDown = true;
  }

  if (bIsUpsideDown) {
    if (m_iTargetDoor == CAR_DOOR_RF || m_iTargetDoor == CAR_DOOR_RR)
      pPed->m_fDesiredHeading = pVehicle->GetHeading() - PI;
    else
      pPed->m_fDesiredHeading = pVehicle->GetHeading();
  } else if (m_iTargetDoor == CAR_WINDSCREEN) {
    pPed->m_fDesiredHeading = pVehicle->GetHeading() + PI;
  } else if (m_nZFlag != 2) {
    pPed->m_fDesiredHeading = pVehicle->GetHeading();
  }

  fXBlend = 0.0f;
  fZBlend = 0.0f;
  if (pAnim) {
    switch (pAnim->GetAnimId()) {
    case ANIM_VEH_ALIGN_LHS:
    case ANIM_VEH_ALIGN_RHS:
    case ANIM_VEH_ALIGNHI_LHS:
    case ANIM_VEH_ALIGNHI_RHS: {
      fXBlend = 1.0f;
      float f = CVehicleAnimGroupData::ComputeCriticalBlendTime(
          pVehicle->pHandling->AnimGroup, pAnim->GetAnimId());
      float fMod = CMaths::Abs(f);
      if (fMod < LINE_UP_CRITICAL_TIME_Z_LIMIT)
        fZBlend = 0.0f;
      else {
        f -= LINE_UP_CRITICAL_TIME_Z_OFFSET;
        fMod -= LINE_UP_CRITICAL_TIME_Z_OFFSET;
        const float t = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
        if (f > 0.0f) {
          if (t < fMod)
            fZBlend = t / fMod;
          else
            fZBlend = 1.0f;
        } else {
          if (t < fMod)
            fZBlend = 0.0f;
          else
            fZBlend = (t - fMod) / (1.0f - fMod);
        }
      }
      if (pVehicle->GetModelIndex() == MODEL_AT400)
        fZBlend = 1.0f;
      break;
    }
    case ANIM_VEH_OPEN_OUTSIDE_FRONT_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_FRONT_RHS:
    case ANIM_VEH_OPEN_OUTSIDE_REAR_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_REAR_RHS: {
      fXBlend = 1.0f;
      float f = CVehicleAnimGroupData::ComputeCriticalBlendTime(
          pVehicle->pHandling->AnimGroup, pAnim->GetAnimId());
      if (CMaths::Abs(f) < LINE_UP_CRITICAL_TIME_Z_LIMIT)
        fZBlend = 0.0f;
      else
        fZBlend = 1.0f;
      if (pVehicle->GetModelIndex() == MODEL_AT400)
        fZBlend = 1.0f;
      break;
    }
    case ANIM_VEH_GETIN_FRONT_LHS:
    case ANIM_VEH_GETIN_FRONT_RHS:
    case ANIM_VEH_GETIN_REAR_LHS:
    case ANIM_VEH_GETIN_REAR_RHS:
    case ANIM_VEH_GETIN_WINDOW: {
      fXBlend = 1.0f - pAnim->GetCurrentTime() / pAnim->GetTotalTime();
      const float f = CVehicleAnimGroupData::ComputeCriticalBlendTime(
          pVehicle->pHandling->AnimGroup, pAnim->GetAnimId());
      const float fMod = CMaths::Abs(f);
      if (fMod < LINE_UP_CRITICAL_TIME_Z_LIMIT) {
        const float t = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
        if (f > 0.0f) {
          if (t < fMod)
            fZBlend = t / fMod;
          else
            fZBlend = 1.0f;
        } else {
          if (t < fMod)
            fZBlend = 0.0f;
          else
            fZBlend = (t - fMod) / (1.0f - fMod);
        }
      } else
        fZBlend = 1.0f;
      if (pVehicle->GetModelIndex() == MODEL_AT400)
        fZBlend = 1.0f;
      break;
    }
    case ANIM_VEH_CLOSE_OUTSIDE_FRONT_LHS:
    case ANIM_VEH_CLOSE_OUTSIDE_FRONT_RHS:
    case ANIM_VEH_CLOSE_OUTSIDE_REAR_LHS:
    case ANIM_VEH_CLOSE_OUTSIDE_REAR_RHS:
    case ANIM_VEH_PULLOUT_LHS:
    case ANIM_VEH_PULLOUT_RHS:
    case ANIM_VEH_PULLOUT_WINDOW:
      fXBlend = 1.0f;
      fZBlend = 0.0f;
      break;
    case ANIM_VEH_OPEN_OUTSIDE_LOCKED_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_LOCKED_RHS:
      fXBlend = 1.0f;
      if (CVehicleAnimGroupData::RunSpecialLockedDoor(
              pVehicle->pHandling->AnimGroup))
        fZBlend = 1.0f;
      else
        fZBlend = 0.0f;
      break;
    case ANIM_VEH_CLOSE_INSIDE_FRONT_LHS:
    case ANIM_VEH_CLOSE_INSIDE_FRONT_RHS:
    case ANIM_VEH_CLOSE_INSIDE_REAR_LHS:
    case ANIM_VEH_CLOSE_INSIDE_REAR_RHS:
    case ANIM_VEH_SHUFFLE_LHS:
    case ANIM_VEH_SHUFFLE_RHS:
    case ANIM_VEH_CLOSE_DOOR_ROLLING:
      fXBlend = 0.0f;
      fZBlend = 1.0f;
      break;
    case ANIM_VEH_GETOUT_FRONT_LHS:
    case ANIM_VEH_GETOUT_FRONT_RHS:
    case ANIM_VEH_GETOUT_REAR_LHS:
    case ANIM_VEH_GETOUT_REAR_RHS:
    case ANIM_VEH_JACKED_LHS:
    case ANIM_VEH_JACKED_RHS:
    case ANIM_VEH_JUMPOUT_LHS:
    case ANIM_VEH_JUMPOUT_RHS:
    case ANIM_VEH_FALL_OUT_LHS:
    case ANIM_VEH_FALL_OUT_RHS: {
      fXBlend = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
      const float f = CVehicleAnimGroupData::ComputeCriticalBlendTime(
          pVehicle->pHandling->AnimGroup, pAnim->GetAnimId());
      const float fMod = CMaths::Abs(f);
      const float t = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
      if (f > 0.0f) {
        if (t < fMod)
          fZBlend = 1.0f - t / fMod;
        else
          fZBlend = 0.0f;
      } else {
        if (t < fMod)
          fZBlend = 1.0f;
        else
          fZBlend = 1.0f - (t - fMod) / (1.0f - fMod);
      }
      break;
    }
    case ANIM_STD_CRAWLOUT_LHS:
    case ANIM_STD_CRAWLOUT_RHS:
      fZBlend = 0.0f;
      fXBlend = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
      break;
    default:
      break;
    }
  }

  if (m_nZFlag == 2)
    vecOffset = pPed->GetPosition();
  else
    vecOffset = GetPositionToOpenCarDoor(pVehicle, fXBlend, pAnim);

  {
    CVector vecRoadHeight = vecOffset;
    if (pVehicle->GetBaseVehicleType() != VEHICLE_TYPE_BIKE && m_nZFlag != 2)
      vecRoadHeight = GetPositionToOpenCarDoor(pVehicle, 1.0f, pAnim);

    if (!pVehicle->m_nPhysicalFlags.bIsInWater) {
      float fSidePos = DotProduct(vecRoadHeight - pVehicle->GetPosition(),
                                  pVehicle->GetRight());
      float fMinHeight = pVehicle->GetPosition().z -
                         pVehicle->GetHeightAboveRoad() +
                         fSidePos * pVehicle->GetRight().z + 1.0f;
      float fOriginalHeight = vecRoadHeight.z;
      CPedPlacement::FindZCoorForPed(&vecRoadHeight);
      if (vecRoadHeight.z < fMinHeight - 0.5f)
        vecRoadHeight.z = fOriginalHeight;
    } else if (pVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BOAT &&
               pVehicle->IsUpsideDown())
      vecRoadHeight.z += 1.0f;

    m_fGroundZCoord = vecRoadHeight.z;
  }

  if (m_nZFlag == 1 || m_nZFlag == 2) {
    float fGravityZStep;

    vecOffset.z = pPed->GetPosition().z;
    fGravityZStep =
        pPed->m_vecMoveSpeed.z - CTimer::GetTimeStep() * LINE_UP_GRAVITY_STEP;
    if (vecOffset.z + fGravityZStep < m_fGroundZCoord) {
      vecOffset.z = m_fGroundZCoord;
      pPed->SetMoveSpeed(CVector(0.0f, 0.0f, 0.0f));
    } else {
      pPed->m_vecMoveSpeed.z = fGravityZStep;
      vecOffset.z = pPed->GetPosition().z;
    }
  }

  if (m_fGroundZCoord > vecOffset.z) {
    if (pVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BIKE && pAnim &&
        pAnim->GetAnimId() != ANIM_VEH_GETIN_WINDOW) {
      float fBlendDelta;
      if (pAnim->GetAnimId() == ANIM_VEH_GETOUT_FRONT_LHS ||
          pAnim->GetAnimId() == ANIM_VEH_GETOUT_FRONT_RHS ||
          pAnim->GetAnimId() == ANIM_VEH_GETOUT_REAR_LHS ||
          pAnim->GetAnimId() == ANIM_VEH_GETOUT_REAR_RHS)
        fBlendDelta = 1.0f - fXBlend;
      else if (pAnim->GetAnimId() == ANIM_VEH_GETIN_FRONT_LHS ||
               pAnim->GetAnimId() == ANIM_VEH_GETIN_FRONT_RHS ||
               pAnim->GetAnimId() == ANIM_VEH_GETIN_REAR_LHS ||
               pAnim->GetAnimId() == ANIM_VEH_GETIN_REAR_RHS) {
        // Android's MIN: libGTASA puts the divide and the doubling at one
        // column (2486:19); same code as the ternary written out
        fBlendDelta =
            MIN(1.0f, 2.0f * pAnim->GetCurrentTime() / pAnim->GetTotalTime());
      } else
        fBlendDelta = 0.0f;
      float fFlatRoadHeight =
          pVehicle->GetPosition().z - pVehicle->GetHeightAboveRoad() + 1.0f;
      vecOffset.z =
          m_fGroundZCoord + fBlendDelta * (fFlatRoadHeight - m_fGroundZCoord);
    } else
      vecOffset.z = m_fGroundZCoord + fZBlend * (vecOffset.z - m_fGroundZCoord);
  } else if (m_nZFlag == 0)
    vecOffset.z = m_fGroundZCoord + fZBlend * (vecOffset.z - m_fGroundZCoord);

  // A fix of PC's own (#4427, wrapA): PC tests `now < m_iBlendTime`, so once
  // the game clock (saved with the game) wrapped to 0 after 2^32 ms (49.7 days)
  // a line-up started just before the wrap blended on for 49.7 days, and one
  // whose end overflowed snapped. CTimer::HasReachedOrUnset takes the clock's
  // signed difference
  if (!CTimer::HasReachedOrUnset((uint32)m_iBlendTime)) {
    CVector vecDiffToBlend;
    float fDesiredHeading = CGeneral::LimitRadianAngle(pPed->m_fDesiredHeading);
    float fCurrentHeading = pPed->m_fCurrentHeading;

    fTimeleft = m_iBlendTime - CTimer::GetTimeInMilliseconds();
    fTotalTime = 600.0f;
    fBlendDelta = fTimeleft / fTotalTime;

    if (fBlendDelta <= 0.0f) {
      m_vInitialBlendVector.x = 0.0f;
      m_vInitialBlendVector.y = 0.0f;
    }
    m_vInitialBlendVector.z = 0.0f;
    vecOffset = vecOffset - m_vInitialBlendVector * fBlendDelta;

    if (fCurrentHeading + PI < fDesiredHeading)
      fDesiredHeading -= (2.0f * PI);
    else {
      if (fCurrentHeading - PI > fDesiredHeading)
        fDesiredHeading += (2.0f * PI);
    }

    float fHeadingChange = fCurrentHeading - fDesiredHeading;
    fHeadingChange *= 1.0f - fBlendDelta;
    fCurrentHeading -= fHeadingChange;
    pPed->m_fCurrentHeading = fCurrentHeading;
  } else
    pPed->m_fCurrentHeading = pPed->m_fDesiredHeading;

  if (pAnim && (pAnim->GetAnimId() == ANIM_VEH_GETIN_FRONT_LHS ||
                pAnim->GetAnimId() == ANIM_VEH_GETIN_FRONT_RHS ||
                pAnim->GetAnimId() == ANIM_VEH_GETIN_REAR_LHS ||
                pAnim->GetAnimId() == ANIM_VEH_GETIN_REAR_RHS ||
                pAnim->GetAnimId() == ANIM_VEH_GETIN_WINDOW)) {
    CMatrix matCar(pVehicle->GetMatrix());
    if (pAnim->GetAnimId() == ANIM_VEH_GETIN_WINDOW) {
      CMatrix matRotZ;
      matRotZ.SetRotateZ(PI);
      matCar *= matRotZ;
    }
    RwMatrix rwMatrixCar;
    RtQuat rwQuatCar;
    matCar.CopyToRwMatrix(&rwMatrixCar);
    RtQuatConvertFromMatrix(&rwQuatCar, &rwMatrixCar);

    CMatrix matPed(pPed->GetMatrix());
    RwMatrix rwMatrixPed;
    RtQuat rwQuatPed;
    matPed.CopyToRwMatrix(&rwMatrixPed);
    RtQuatConvertFromMatrix(&rwQuatPed, &rwMatrixPed);

    const float fFrac = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
    RtQuat rwQuatSlerp;
    RtQuatSlerpCache slerpCache;
    RtQuatSetupSlerpCache(&rwQuatPed, &rwQuatCar, &slerpCache);
    RtQuatSlerp(&rwQuatSlerp, &rwQuatPed, &rwQuatCar, fFrac, &slerpCache);

    CMatrix matNew;
    RwMatrix rwNewMatrix;
    RtQuatConvertToMatrix(&rwQuatSlerp, &rwNewMatrix);
    matNew.UpdateMatrix(&rwNewMatrix);
    // libGTASA's rows: x and y stored on one line, z two lines on (2721/2723),
    // so a copy per field
    matNew.tx = vecOffset.x;
    matNew.ty = vecOffset.y;
    matNew.tz = vecOffset.z;
    pPed->SetMatrix(matNew);
  } else if (pAnim && (pAnim->GetAnimId() == ANIM_VEH_GETOUT_FRONT_LHS ||
                       pAnim->GetAnimId() == ANIM_VEH_GETOUT_FRONT_RHS ||
                       pAnim->GetAnimId() == ANIM_VEH_GETOUT_REAR_LHS ||
                       pAnim->GetAnimId() == ANIM_VEH_GETOUT_REAR_RHS ||
                       pAnim->GetAnimId() == ANIM_VEH_GETOUT_WINDOW)) {
    const CMatrix &matCar = pVehicle->GetMatrix();
    RwMatrix rwMatrixCar;
    RtQuat rwQuatCar;
    matCar.CopyToRwMatrix(&rwMatrixCar);
    RtQuatConvertFromMatrix(&rwQuatCar, &rwMatrixCar);

    CMatrix matPed(pPed->GetMatrix());
    fTimeStep = pPed->m_fCurrentHeading;
    matPed.SetRotateZOnly(fTimeStep);
    RwMatrix rwMatrixPed;
    RtQuat rwQuatPed;
    matPed.CopyToRwMatrix(&rwMatrixPed);
    RtQuatConvertFromMatrix(&rwQuatPed, &rwMatrixPed);

    const float fFrac = pAnim->GetCurrentTime() / pAnim->GetTotalTime();
    RtQuat rwQuatSlerp;
    RtQuatSlerpCache slerpCache;
    RtQuatSetupSlerpCache(&rwQuatCar, &rwQuatPed, &slerpCache);
    RtQuatSlerp(&rwQuatSlerp, &rwQuatCar, &rwQuatPed, fFrac, &slerpCache);

    CMatrix matNew;
    RwMatrix rwNewMatrix;
    RtQuatConvertToMatrix(&rwQuatSlerp, &rwNewMatrix);
    matNew.UpdateMatrix(&rwNewMatrix);
    // as in the GETIN branch: libGTASA's rows 2767/2769
    matNew.tx = vecOffset.x;
    matNew.ty = vecOffset.y;
    matNew.tz = vecOffset.z;
    pPed->SetMatrix(matNew);
  } else if (fXBlend <= LINE_UP_MAX_X_BLEND_TO_LEAN && !bIsUpsideDown &&
             pVehicle->GetBaseVehicleType() != VEHICLE_TYPE_BIKE &&
             pVehicle->GetVehicleType() != VEHICLE_TYPE_QUADBIKE) {
    CMatrix Matrix(pVehicle->GetMatrix());
    CVector vecDiff, vecFinal;
    vecDiff = GetLocalPositionToOpenCarDoor(pVehicle, 0.0f, pAnim);
    vecFinal = Multiply3x3(Matrix, vecDiff);
    Matrix.GetTranslate().x += vecFinal.x;
    Matrix.GetTranslate().y += vecFinal.y;
    Matrix.GetTranslate().z += vecFinal.z;
    pPed->SetMatrix(Matrix);
  } else {
    pPed->SetPosition(vecOffset);
    pPed->SetOrientation(0.0f, 0.0f, pPed->m_fCurrentHeading);
  }

  return false;
}

// The factor's brackets give the original's scheduling (fld of vDir.y before
// the store of vDir.z).
bool CCarEnterExit::IsClearToDriveAway(const CVehicle &vehicle) {
  const CColModel &colModel = CModelInfo::GetColModel(vehicle.GetModelIndex());
  const CBox &colBox = colModel.GetBoundBox();
  const float fLength = colBox.m_vecMax.y - colBox.m_vecMin.y;
  const CVector &vCentre = vehicle.GetPosition();
  CVector vDir = vehicle.GetMatrix().GetForward();
  vDir *= (fLength * 0.5f + CLEAR_TO_DRIVE_AWAY_DISTANCE);

  CColPoint colPoint;
  CEntity *pColEntity = nullptr;
  if (CWorld::ProcessLineOfSight(vCentre + vDir, vCentre, colPoint, pColEntity,
                                 true, true, false, false, false, true, true,
                                 false) &&
      pColEntity != (CEntity *)&vehicle)
    return false;
  return true;
}

CVector CTaskUtilityLineUpPedWithCar::GetPositionToOpenCarDoor(
    CVehicle *pVehicle, float XBlend, CAnimBlendAssociation *pAnim) {
  CVector vecPositionToRunAnim;
  CVector vecPositionOfCar;
  CMatrix Matrix(pVehicle->GetMatrix());
  vecPositionToRunAnim = GetLocalPositionToOpenCarDoor(pVehicle, XBlend, pAnim);
  vecPositionToRunAnim = Multiply3x3(Matrix, vecPositionToRunAnim);
  vecPositionOfCar = pVehicle->GetPosition();
  vecPositionToRunAnim += vecPositionOfCar;
  return vecPositionToRunAnim;
}

CVector CTaskUtilityLineUpPedWithCar::GetLocalPositionToOpenCarDoor(
    CVehicle *pVehicle, float XBlend, CAnimBlendAssociation *pAnim) {
  CVector vecPositionToRunAnim;
  CVector vecLocalSeatPosition;
  CVector vecAnimationOffset;
  float fWideVehicleXBlendOffset;
  CVehicleModelInfo *pModelInfo =
      (CVehicleModelInfo *)CModelInfo::GetModelInfo(pVehicle->GetModelIndex());

  if (pVehicle->m_nVehicleFlags.bIsVan &&
      (m_iTargetDoor == CAR_DOOR_LR || m_iTargetDoor == CAR_DOOR_RR))
    fWideVehicleXBlendOffset = 0.0f;
  else
    fWideVehicleXBlendOffset = pVehicle->pHandling->fSeatOffsetDist * XBlend;

  // left unset for the animations no case names (ANIM_VEH_GETOUT_WINDOW, the
  // jump outs), as in the original, where that reads whatever is on the stack
  int iOffsetType;
  if (pAnim == nullptr)
    iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
  else {
    switch (pAnim->GetAnimId()) {
    case ANIM_VEH_ALIGN_LHS:
    case ANIM_VEH_ALIGN_RHS:
    case ANIM_VEH_ALIGNHI_LHS:
    case ANIM_VEH_ALIGNHI_RHS:
    case ANIM_VEH_OPEN_OUTSIDE_FRONT_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_FRONT_RHS:
    case ANIM_VEH_OPEN_OUTSIDE_REAR_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_REAR_RHS:
    case ANIM_VEH_GETIN_FRONT_LHS:
    case ANIM_VEH_GETIN_FRONT_RHS:
    case ANIM_VEH_GETIN_REAR_LHS:
    case ANIM_VEH_GETIN_REAR_RHS:
    case ANIM_VEH_GETIN_WINDOW:
    case ANIM_VEH_PULLOUT_LHS:
    case ANIM_VEH_PULLOUT_RHS:
    case ANIM_VEH_PULLOUT_WINDOW:
    case ANIM_VEH_CLOSE_INSIDE_FRONT_LHS:
    case ANIM_VEH_CLOSE_INSIDE_FRONT_RHS:
    case ANIM_VEH_CLOSE_INSIDE_REAR_LHS:
    case ANIM_VEH_CLOSE_INSIDE_REAR_RHS:
    case ANIM_VEH_SHUFFLE_LHS:
    case ANIM_VEH_SHUFFLE_RHS:
    case ANIM_VEH_OPEN_OUTSIDE_LOCKED_LHS:
    case ANIM_VEH_OPEN_OUTSIDE_LOCKED_RHS:
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
      break;
    case ANIM_STD_CRAWLOUT_LHS:
    case ANIM_STD_CRAWLOUT_RHS:
    case ANIM_VEH_GETOUT_FRONT_LHS:
    case ANIM_VEH_GETOUT_FRONT_RHS:
    case ANIM_VEH_GETOUT_REAR_LHS:
    case ANIM_VEH_GETOUT_REAR_RHS:
    case ANIM_VEH_CLOSE_OUTSIDE_FRONT_LHS:
    case ANIM_VEH_CLOSE_OUTSIDE_FRONT_RHS:
    case ANIM_VEH_CLOSE_OUTSIDE_REAR_LHS:
    case ANIM_VEH_CLOSE_OUTSIDE_REAR_RHS:
    case ANIM_VEH_FALL_OUT_LHS:
    case ANIM_VEH_FALL_OUT_RHS:
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_OUT_FRONT_DOOR;
      break;
    case ANIM_VEH_JACKED_LHS:
    case ANIM_VEH_JACKED_RHS:
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_JACKED_LHS;
      break;
    }
  }

  switch (iOffsetType) {
  case CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR:
  case CVehicleAnimGroup::ANIM_OFFSET_GET_OUT_FRONT_DOOR:
    if (m_iTargetDoor == CAR_DOOR_LF || m_iTargetDoor == CAR_DOOR_RF)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
    else if (m_iTargetDoor == CAR_DOOR_LR || m_iTargetDoor == CAR_DOOR_RR)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_REAR_DOOR;
    else if (m_iTargetDoor == CAR_WINDSCREEN)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_WINDOW;
    break;
  case CVehicleAnimGroup::ANIM_OFFSET_JACKED_LHS:
    // Both arms are the same, and the original still reads m_iTargetDoor here:
    // its door test lived until after register allocation, when the
    // cross-jumper sent both arms into case 0/3's `iOffsetType = 0` (two `merge
    // sunk` lines in the block log) and left the dead load. cl drops a test
    // with no arms long before that
    if (m_iTargetDoor == CAR_DOOR_LF || m_iTargetDoor == CAR_DOOR_RF)
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
    else
      iOffsetType = CVehicleAnimGroup::ANIM_OFFSET_GET_IN_FRONT_DOOR;
    break;
  }

  if (pAnim &&
      (pAnim->GetAnimId() == ANIM_VEH_OPEN_OUTSIDE_LOCKED_LHS ||
       pAnim->GetAnimId() == ANIM_VEH_OPEN_OUTSIDE_LOCKED_RHS) &&
      CVehicleAnimGroupData::RunSpecialLockedDoor(
          pVehicle->pHandling->AnimGroup)) {
    vecAnimationOffset = CVehicleAnimGroupData::ComputeAnimDoorOffsets(
        pVehicle->pHandling->AnimGroup, iOffsetType);
    vecAnimationOffset =
        pAnim->GetBlendAmount() *
            CVehicleAnimGroupData::ComputeAnimDoorOffsets(0, iOffsetType) +
        (1.0f - pAnim->GetBlendAmount()) * vecAnimationOffset;
  } else
    vecAnimationOffset = CVehicleAnimGroupData::ComputeAnimDoorOffsets(
        pVehicle->pHandling->AnimGroup, iOffsetType);

  switch (m_iTargetDoor) {
  case CAR_DOOR_LF:
    vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
    vecLocalSeatPosition.x =
        -(vecLocalSeatPosition.x + fWideVehicleXBlendOffset);
    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
    break;
  case CAR_DOOR_RF:
    vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
    vecLocalSeatPosition.x += fWideVehicleXBlendOffset;
    vecAnimationOffset.x = -vecAnimationOffset.x;
    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
    break;
  case CAR_DOOR_LR:
    vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
    vecLocalSeatPosition.x =
        -(vecLocalSeatPosition.x + fWideVehicleXBlendOffset);
    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
    break;
  case CAR_DOOR_RR:
    vecLocalSeatPosition = pModelInfo->GetBackSeatPosn();
    vecLocalSeatPosition.x += fWideVehicleXBlendOffset;
    vecAnimationOffset.x = -vecAnimationOffset.x;
    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
    break;
  case CAR_WINDSCREEN:
    vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
    // Fix from SilentPatch (MIT, by Silent, contributed by B1ack_Wh1te): CJ
    // jumping on a bike from the front stays at the seat's height.
    // CCarEnterExit::GetPositionToOpenCarDoor, where he lines up for it, takes
    // the animation's offset's height off the seat's (it negates the offset's
    // z), but this, which keeps him lined up while the animation plays, added
    // it, so he was pulled that far the other way and sank into the bike
    vecPositionToRunAnim.x = vecAnimationOffset.x + vecLocalSeatPosition.x;
    vecPositionToRunAnim.y = vecAnimationOffset.y + vecLocalSeatPosition.y;
    vecPositionToRunAnim.z = vecLocalSeatPosition.z - vecAnimationOffset.z;
    break;
  default:
    vecLocalSeatPosition = pModelInfo->GetFrontSeatPosn();
    vecAnimationOffset = CVector(0.0f, 0.0f, 0.0f);
    vecPositionToRunAnim = vecLocalSeatPosition - vecAnimationOffset;
    break;
  }

  if (pVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BIKE &&
      m_iTargetDoor != CAR_WINDSCREEN) {
    ((CBike *)pVehicle)
        ->GetCorrectedWorldDoorPosition(
            vecPositionToRunAnim, vecAnimationOffset, vecLocalSeatPosition);
    vecPositionToRunAnim -= pVehicle->GetPosition();
    vecPositionToRunAnim =
        Multiply3x3(vecPositionToRunAnim, pVehicle->GetMatrix());
  }

  return vecPositionToRunAnim;
}

void CCarEnterExit::QuitEnteringCar(CPed *pPed, CVehicle *pVehicle,
                                    const int iTargetDoor, bool bCarJacker) {
  RemoveGetInAnims(*pPed);
  pPed->RestartNonPartialAnims();

  CAnimBlendAssociation *pAnim = RpAnimBlendClumpGetAssociation(
      (RpClump *)pPed->m_pRwObject, ANIM_STD_IDLE);
  if (!pAnim)
    CAnimManager::BlendAnimation((RpClump *)pPed->m_pRwObject,
                                 pPed->m_motionAnimGroup, ANIM_STD_IDLE,
                                 ANIM_INSTANT_BLEND_DELTA);

  if (bCarJacker)
    pVehicle->m_nVehicleFlags.bIsBeingCarJacked = false;

  if (pVehicle->m_nNumGettingIn > 0)
    pVehicle->m_nNumGettingIn--;

  if (pVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
      pVehicle->UsesTandemSeating()) {
    if (iTargetDoor == CAR_DOOR_LF || iTargetDoor == CAR_DOOR_RF)
      pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_FRONT_SEAT);
    else if (iTargetDoor == CAR_DOOR_LR || iTargetDoor == CAR_DOOR_RR)
      pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_REAR_SEAT);
    ((CBike *)pVehicle)->m_nBikeFlags.bGettingPickedUp = false;
  } else {
    switch (iTargetDoor) {
    case CAR_DOOR_LF:
      if (pVehicle->m_nMaxPassengers > 0)
        pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_LF);
      else
        pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_LEFT_SIDE);
      break;
    case CAR_DOOR_LR:
      if (pVehicle->m_nMaxPassengers > 0)
        pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_LR);
      else
        pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_LEFT_SIDE);
      break;
    case CAR_DOOR_RF:
      pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_RF);
      break;
    case CAR_DOOR_RR:
      pVehicle->ClearGettingInFlags(CAR_DOOR_FLAG_RR);
      break;
    }
  }

  pPed->SetUsesCollision(true);
}

bool CCarEnterExit::SetPedInCarDirect(CPed *pPed, CVehicle *pVehicle,
                                      const int iTargetDoor, bool bDriver) {
  if (bDriver) {
    CTaskSimpleCarSetPedInAsDriver task(pVehicle, nullptr);
    task.SetIsWarpingPedIntoCar();
    task.ProcessPed(pPed);

    CTaskComplexCarDrive *p = new CTaskComplexCarDriveWander(
        pVehicle, pVehicle->AutoPilot.DrivingMode,
        (float)pVehicle->AutoPilot.CruiseSpeed);
    p->SetAsDriver(true);
    pPed->GetPedIntelligence()->AddTaskPrimary(p, false);
  } else {
    const int passengerIndex =
        ComputePassengerIndexFromCarDoor(*pVehicle, iTargetDoor);
    CTaskSimpleCarSetPedInAsPassenger task(pVehicle, iTargetDoor, nullptr);
    task.SetIsWarpingPedIntoCar();
    task.ProcessPed(pPed);

    if (pVehicle->GetBaseVehicleType() == VEHICLE_TYPE_BIKE) {
      CTaskComplexCarDrive *p = new CTaskComplexCarDrive(pVehicle);
      p->SetAsDriver(false);
      pPed->GetPedIntelligence()->AddTaskPrimary(p, false);
    }

    if (pVehicle->pDriver && pPed->GetCharCreatedBy() != MISSION_CHAR)
      pPed->m_acquaintances.SetAsAcquaintance(
          ACQUAINTANCE_TYPE_PED_RESPECT,
          CPedType::GetPedFlag(pVehicle->pDriver->GetPedType()));
    if (pVehicle->pDriver &&
        pVehicle->pDriver->GetCharCreatedBy() != MISSION_CHAR)
      pVehicle->pDriver->m_acquaintances.SetAsAcquaintance(
          ACQUAINTANCE_TYPE_PED_RESPECT,
          CPedType::GetPedFlag(pPed->GetPedType()));

    int i;
    for (i = 0; i < passengerIndex; i++) {
      CPed *pPassenger = pVehicle->pPassengers[i];
      if (pPassenger) {
        if (pPed->GetCharCreatedBy() != MISSION_CHAR)
          pPed->m_acquaintances.SetAsAcquaintance(
              ACQUAINTANCE_TYPE_PED_RESPECT,
              CPedType::GetPedFlag(pPassenger->GetPedType()));
        if (pPassenger->GetCharCreatedBy() != MISSION_CHAR)
          pPassenger->m_acquaintances.SetAsAcquaintance(
              ACQUAINTANCE_TYPE_PED_RESPECT,
              CPedType::GetPedFlag(pPed->GetPedType()));
      }
    }
  }
  return true;
}

// The coach and bus block sets bFreeDoor and tests it once: with the door
// returned straight from the test, cl lays out its `return false` ahead of the
// `return true`
bool CCarEnterExit::GetNearestCarPassengerDoor(
    const CPed &ped, const CVehicle &vehicle, CVector &vDoorPos, int &iDoor,
    const bool bRequireSeatNotBeingUsed, const bool bRequireDoorNotBeingUsed,
    const bool bRequireDoorNotBlocked) {
  CVector vDoorPositionFrontRight;
  CVector vDoorPositionBackLeft;
  CVector vDoorPositionBackRight;

  CVector2D v2DToFrontRight(NEAREST_PASSENGER_DOOR_FAR_AWAY,
                            NEAREST_PASSENGER_DOOR_FAR_AWAY);
  CVector2D v2DToBackLeft(NEAREST_PASSENGER_DOOR_FAR_AWAY,
                          NEAREST_PASSENGER_DOOR_FAR_AWAY);
  CVector2D v2DToBackRight(NEAREST_PASSENGER_DOOR_FAR_AWAY,
                           NEAREST_PASSENGER_DOOR_FAR_AWAY);

  CVector2D v2DToNearestDoor;

  bool bFreeDoor = false;

  if (ANIM_VEH_COACH == vehicle.pHandling->AnimGroup + ANIM_VEH_STD ||
      vehicle.pHandling->AnimGroup + ANIM_VEH_STD == ANIM_VEH_BUS) {
    if ((!bRequireDoorNotBeingUsed ||
         !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RF)) &&
        (!bRequireDoorNotBlocked ||
         IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF, nullptr)))
      bFreeDoor = true;
    if (bFreeDoor) {
      vDoorPos = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_RF);
      iDoor = CAR_DOOR_RF;
      return true;
    }
    return false;
  }

  if (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
      vehicle.UsesTandemSeating()) {
    if (((bRequireSeatNotBeingUsed && !vehicle.pPassengers[0]) ||
         !bRequireSeatNotBeingUsed) &&
        (!bRequireDoorNotBeingUsed ||
         !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_LR)) &&
        (!bRequireDoorNotBlocked ||
         IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LR, nullptr))) {
      vDoorPositionBackLeft = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_LR);
      v2DToBackLeft.x = vDoorPositionBackLeft.x - ped.GetPosition().x;
      v2DToBackLeft.y = vDoorPositionBackLeft.y - ped.GetPosition().y;
      bFreeDoor = true;
    }

    // the first test has bRequireSeatNotBeingUsed twice, as the original tests
    // it again after the seat
    if (((bRequireSeatNotBeingUsed && !vehicle.pPassengers[0]) ||
         !bRequireSeatNotBeingUsed) &&
        (!bRequireDoorNotBeingUsed ||
         !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RR)) &&
        (!bRequireDoorNotBlocked ||
         IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RR, nullptr))) {
      vDoorPositionBackRight = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_RR);
      v2DToBackRight.x = vDoorPositionBackRight.x - ped.GetPosition().x;
      v2DToBackRight.y = vDoorPositionBackRight.y - ped.GetPosition().y;
      bFreeDoor = true;
    }
  } else {
    if ((!bRequireSeatNotBeingUsed || !vehicle.pPassengers[0]) &&
        (!bRequireDoorNotBeingUsed ||
         !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RF)) &&
        (!bRequireDoorNotBlocked ||
         IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF, nullptr))) {
      vDoorPositionFrontRight = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_RF);
      v2DToFrontRight.x = vDoorPositionFrontRight.x - ped.GetPosition().x;
      v2DToFrontRight.y = vDoorPositionFrontRight.y - ped.GetPosition().y;
      bFreeDoor = true;
    }
  }

  CVehicleModelInfo *pModelInfo =
      (CVehicleModelInfo *)CModelInfo::GetModelInfo(vehicle.GetModelIndex());
  if (pModelInfo->GetNumberOfDoors() > 2) {
    if (!(vehicle.pHandling->mFlags & MF_FORCE_DOORS_CHECK) ||
        (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_CAR &&
         ((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_LR])) {
      if ((!bRequireSeatNotBeingUsed || !vehicle.pPassengers[1]) &&
          (!bRequireDoorNotBeingUsed ||
           !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_LR)) &&
          (!bRequireDoorNotBlocked ||
           IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LR, nullptr))) {
        vDoorPositionBackLeft = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_LR);
        v2DToBackLeft.x = vDoorPositionBackLeft.x - ped.GetPosition().x;
        v2DToBackLeft.y = vDoorPositionBackLeft.y - ped.GetPosition().y;
        bFreeDoor = true;
      }
    }

    if (!(vehicle.pHandling->mFlags & MF_FORCE_DOORS_CHECK) ||
        (vehicle.GetBaseVehicleType() == VEHICLE_TYPE_CAR &&
         ((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_RR])) {
      if ((!bRequireSeatNotBeingUsed || !vehicle.pPassengers[2]) &&
          (!bRequireDoorNotBeingUsed ||
           !(vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RR)) &&
          (!bRequireDoorNotBlocked ||
           IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RR, nullptr))) {
        vDoorPositionBackRight = GetPositionToOpenCarDoor(vehicle, CAR_DOOR_RR);
        v2DToBackRight.x = vDoorPositionBackRight.x - ped.GetPosition().x;
        v2DToBackRight.y = vDoorPositionBackRight.y - ped.GetPosition().y;
        bFreeDoor = true;
      }
    }
  }

  vDoorPos = vDoorPositionFrontRight;
  iDoor = CAR_DOOR_RF;
  v2DToNearestDoor = v2DToFrontRight;

  if (v2DToBackLeft.MagnitudeSqr() < v2DToNearestDoor.MagnitudeSqr()) {
    iDoor = CAR_DOOR_LR;
    v2DToNearestDoor = v2DToBackLeft;
    vDoorPos = vDoorPositionBackLeft;
  }

  if (v2DToBackRight.MagnitudeSqr() < v2DToNearestDoor.MagnitudeSqr()) {
    iDoor = CAR_DOOR_RR;
    vDoorPos = vDoorPositionBackRight;
  }

  return bFreeDoor;
}

bool CCarEnterExit::GetNearestCarDoor(const CPed &ped, const CVehicle &vehicle,
                                      CVector &vDoorPos, int &iDoor) {
  CVector *pvecJackingDriverDoor =
      vehicle.pDriver ? &ms_vecPedQuickDraggedOutCarAnimOffset : nullptr;
  CVector *pvecJackingPassengerDoor =
      vehicle.pPassengers[0] ? &ms_vecPedQuickDraggedOutCarAnimOffset : nullptr;

  const CVector vecDoorPositionLeft =
      GetPositionToOpenCarDoor(vehicle, CAR_DOOR_LF);
  const CVector vecDoorPositionRight =
      GetPositionToOpenCarDoor(vehicle, CAR_DOOR_RF);

  if ((vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE &&
       vehicle.GetVehicleType() != VEHICLE_TYPE_BMX) ||
      vehicle.GetVehicleType() == VEHICLE_TYPE_QUADBIKE) {
    pvecJackingDriverDoor = nullptr;
    pvecJackingPassengerDoor = nullptr;

    if (ped.GetPedIntelligence()->GetTaskActive()->GetTaskType() !=
            CTaskTypes::TASK_COMPLEX_ENTER_CAR_AS_PASSENGER &&
        CMaths::Abs(vehicle.m_pMat->GetRight().z) <
            NEAREST_DOOR_WINDSCREEN_MAX_ROLL) {
      CVector vecTemp = ped.GetPosition() - vehicle.GetPosition();
      float f2PedHeading = CMaths::ATan2(-vecTemp.x, vecTemp.y);
      f2PedHeading -= vehicle.GetHeading();

      if (f2PedHeading > PI)
        f2PedHeading -= TWOPI;
      else if (f2PedHeading < -PI)
        f2PedHeading += TWOPI;

      if (CMaths::Abs(f2PedHeading) < PI / 6.0f) {
        if ((ped.IsPlayer() &&
             ped.GetPlayerData()->m_moveBlendRatio >
                 NEAREST_DOOR_WINDSCREEN_PLAYER_MIN_MOVE_BLEND &&
             iDoor == 0) ||
            (!ped.IsPlayer() && ped.GetPedType() != PEDTYPE_COP &&
             ped.GetMoveState() == PEDMOVE_RUN &&
             ped.m_pPedStats->m_nTemper > NEAREST_DOOR_WINDSCREEN_MIN_TEMPER &&
             iDoor == 0) ||
            iDoor == CAR_WINDSCREEN) {
          if (IsRoomForPedToLeaveCar(vehicle, CAR_WINDSCREEN,
                                     pvecJackingDriverDoor)) {
            iDoor = CAR_WINDSCREEN;
            vDoorPos = GetPositionToOpenCarDoor(vehicle, CAR_WINDSCREEN);
            return true;
          }
        }
      }
    }
  } else if (vehicle.m_nVehicleFlags.bIsBus ||
             vehicle.m_nVehicleFlags.bLowVehicle) {
    pvecJackingDriverDoor = nullptr;
    pvecJackingPassengerDoor = nullptr;
  }

  CVector2D vec2DToLeft;
  vec2DToLeft.x = vecDoorPositionLeft.x - ped.GetPosition().x;
  vec2DToLeft.y = vecDoorPositionLeft.y - ped.GetPosition().y;

  CVector2D vec2DToRight;
  vec2DToRight.x = vecDoorPositionRight.x - ped.GetPosition().x;
  vec2DToRight.y = vecDoorPositionRight.y - ped.GetPosition().y;

  if (vehicle.m_pVehicleBeingTowed) {
    if (vec2DToLeft.MagnitudeSqr() < vec2DToRight.MagnitudeSqr()) {
      if (IsPathToDoorBlockedByVehicleCollisionModel(
              ped, *vehicle.m_pVehicleBeingTowed, vecDoorPositionLeft)) {
        vec2DToLeft.x = NEAREST_DOOR_BLOCKED_DISTANCE;
        vec2DToLeft.y = NEAREST_DOOR_BLOCKED_DISTANCE;
      }
    } else {
      if (IsPathToDoorBlockedByVehicleCollisionModel(
              ped, *vehicle.m_pVehicleBeingTowed, vecDoorPositionRight)) {
        vec2DToRight.x = NEAREST_DOOR_BLOCKED_DISTANCE;
        vec2DToRight.y = NEAREST_DOOR_BLOCKED_DISTANCE;
      }
    }
  }

  if ((vehicle.pHandling->mFlags & MF_FORCE_DOORS_CHECK) &&
      vehicle.GetBaseVehicleType() == VEHICLE_TYPE_CAR &&
      (!((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_LF] ||
       !((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_RF])) {
    if (((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_LF] &&
        IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF, pvecJackingDriverDoor)) {
      iDoor = CAR_DOOR_LF;
      vDoorPos = vecDoorPositionLeft;
      return true;
    }
    if (((CAutomobile &)vehicle).m_aCarNodes[CAR_DOOR_RF] &&
        IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF, pvecJackingDriverDoor)) {
      iDoor = CAR_DOOR_RF;
      vDoorPos = vecDoorPositionLeft;
      return true;
    }
    return false;
  }

  if (iDoor && IsRoomForPedToLeaveCar(vehicle, iDoor, pvecJackingDriverDoor)) {
    if (iDoor == CAR_DOOR_LF) {
      vDoorPos = vecDoorPositionLeft;
      return true;
    }
    if (iDoor == CAR_DOOR_RF) {
      vDoorPos = vecDoorPositionRight;
      return true;
    }
    return false;
  }

  if (vehicle.pDriver && (CPedGroups::AreInSameGroup(vehicle.pDriver, &ped) ||
                          vehicle.pDriver->m_nPedFlags.bDontDragMeOutCar))
    return false;

  if (vehicle.m_nVehicleFlags.bIsBus ||
      vec2DToLeft.MagnitudeSqr() < vec2DToRight.MagnitudeSqr()) {
    if (IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF, pvecJackingDriverDoor)) {
      iDoor = CAR_DOOR_LF;
      vDoorPos = vecDoorPositionLeft;
      return true;
    }
    if (IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF,
                               pvecJackingPassengerDoor)) {
      iDoor = CAR_DOOR_RF;
      vDoorPos = vecDoorPositionRight;
      return true;
    }
    return false;
  }

  if (IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_RF, pvecJackingPassengerDoor)) {
    if (vehicle.pPassengers[0] &&
        !(vehicle.GetBaseVehicleType() == VEHICLE_TYPE_BIKE ||
          vehicle.UsesTandemSeating())) {
      if (CPedGroups::AreInSameGroup(vehicle.pPassengers[0], &ped) ||
          vehicle.pPassengers[0]->m_nPedFlags.bDontDragMeOutCar ||
          vehicle.GetVehicleCreatedBy() == MISSION_VEHICLE) {
        if (IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF,
                                   pvecJackingDriverDoor)) {
          iDoor = CAR_DOOR_LF;
          vDoorPos = vecDoorPositionLeft;
          return true;
        }
      }
    }

    if ((vehicle.m_nGettingInFlags & CAR_DOOR_FLAG_RF) &&
        IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF, pvecJackingDriverDoor)) {
      iDoor = CAR_DOOR_LF;
      vDoorPos = vecDoorPositionLeft;
      return true;
    }

    iDoor = CAR_DOOR_RF;
    vDoorPos = vecDoorPositionRight;
    return true;
  }

  if (IsRoomForPedToLeaveCar(vehicle, CAR_DOOR_LF, pvecJackingDriverDoor)) {
    iDoor = CAR_DOOR_LF;
    vDoorPos = vecDoorPositionLeft;
    return true;
  }
  return false;
}
