#include "remote.h"
#include "../Core/Camera.h"
#include "../Core/Pools.h"
#include "../Core/Timer.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Vehicles/Automobile.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Planes.h"
#include "carctrl.h"
#include "script.h"

void CRemote::GivePlayerRemoteControlledCar(float CoorX, float CoorY,
                                            float CoorZ, float Orientation,
                                            uint16 nModelIndex) {
  CAutomobile *pNewCar;
  bool bFoundGround;

  if (CModelInfo::IsHeliModel(nModelIndex))
    pNewCar = new CHeli(nModelIndex, MISSION_VEHICLE);
  else if (CModelInfo::IsPlaneModel(nModelIndex))
    pNewCar = new CPlane(nModelIndex, MISSION_VEHICLE);
  else
    pNewCar = new CAutomobile(nModelIndex, MISSION_VEHICLE, true);

  CoorZ = CWorld::FindGroundZFor3DCoord(CoorX, CoorY,
                                        CoorZ + REMOTE_CAR_GROUND_PROBE_HEIGHT,
                                        &bFoundGround, nullptr);

  CoorZ += pNewCar->GetDistanceFromCentreOfMassToBaseOfModel();

  pNewCar->GetMatrix().SetRotateZOnly(Orientation);
  pNewCar->SetPosition(CoorX, CoorY, CoorZ);

  pNewCar->SetStatus(STATUS_PLAYER_REMOTE);
  pNewCar->m_nVehicleFlags.bIsLocked = true;

  CCarCtrl::JoinCarWithRoadSystem(pNewCar);

  // stores follow source order: Mission first, unlike Android. The lane chain's
  // inner OldLane is stored first (its row 64:58 is OldLane's `=`, so OldLane
  // is second in the text; Android's `OldLane = NewLane = 0;` gives 29, chn)
  pNewCar->AutoPilot.Mission = CAutoPilot::MISSION_NONE;
  pNewCar->AutoPilot.TempAction = CAutoPilot::TEMPACT_NONE;
  pNewCar->AutoPilot.DrivingMode = CAutoPilot::DRIVINGMODE_STOPFORCARS;
  pNewCar->AutoPilot.CruiseSpeed = pNewCar->AutoPilot.ActualSpeed =
      REMOTE_CAR_CRUISE_SPEED;

  pNewCar->AutoPilot.NewLane = pNewCar->AutoPilot.OldLane = 0;

  pNewCar->SetEngineOn(true);

  CWorld::Add(pNewCar);

  if (FindPlayerVehicle()) {
    FindPlayerVehicle()->SetStatus(STATUS_PLAYER_DISABLED);
  }

  CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle = pNewCar;
  REGREF(pNewCar,
         (CEntity **)&CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle);

  TheCamera.TakeControl(pNewCar, CCam::MODE_CAM_ON_A_STRING,
                        CCamera::TRANS_INTERPOLATION, 1);
  TheCamera.SetZoomValueCamStringScript(SCRIPT_ZOOM_TWO);
}

void CRemote::TakeRemoteControlOfCar(CVehicle *pVehicle) {
  bool bJumpFromCarToCar = false;

  if (CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle) {
    CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle->SetStatus(
        STATUS_PHYSICS);

    if (CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle != pVehicle)
      bJumpFromCarToCar = true;
  }

  pVehicle->SetStatus(STATUS_PLAYER_REMOTE);
  pVehicle->m_nVehicleFlags.bIsLocked = true;

  pVehicle->AutoPilot.Mission = CAutoPilot::MISSION_NONE;
  pVehicle->AutoPilot.TempAction = CAutoPilot::TEMPACT_NONE;
  pVehicle->AutoPilot.DrivingMode = CAutoPilot::DRIVINGMODE_STOPFORCARS;
  pVehicle->AutoPilot.CruiseSpeed = pVehicle->AutoPilot.ActualSpeed =
      REMOTE_CAR_CRUISE_SPEED;

  pVehicle->AutoPilot.NewLane = pVehicle->AutoPilot.OldLane = 0;

  pVehicle->SetEngineOn(true);

  if (FindPlayerVehicle()) {
    FindPlayerVehicle()->SetStatus(STATUS_PLAYER_DISABLED);
  }

  TIDYREF(CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle,
          (CEntity **)&CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle);

  CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle = pVehicle;
  REGREF(pVehicle,
         (CEntity **)&CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle);

  if (bJumpFromCarToCar)
    TheCamera.TakeControl(pVehicle, CCam::MODE_CAM_ON_A_STRING,
                          CCamera::TRANS_JUMP_CUT, 1);
  else
    TheCamera.TakeControl(pVehicle, CCam::MODE_CAM_ON_A_STRING,
                          CCamera::TRANS_INTERPOLATION, 1);

  TheCamera.SetZoomValueCamStringScript(SCRIPT_ZOOM_TWO);
}

// Equivalent: one byte differs, in the inlined CPool::GetIndex: the original
// reads the flags as [edx + ecx] (index first), and this gives [ecx + edx]. The
// out-of-line copy of CPool<CVehicle, CHeli>::GetIndex (424160) differs the
// same way, while CPools::GetVehicleRef matches. Tried in Pool.h without
// change: the operands of the `+` swapped, `|`, `index * 256`, an unsigned
// index, a local for the flag, a local for m_aFlags, GetJustIndex,
// index[m_aFlags], dividing the byte difference by sizeof(S); and here, passing
// GetIndex's result straight to RemoveEntityFromList
void CRemote::TakeRemoteControlledCarFromPlayer(bool bCreateExplosion) {
  Int32 VehiclePoolIndex;

  if (CWorld::Players[CWorld::PlayerInFocus]
          .pRemoteVehicle->GetVehicleCreatedBy() == MISSION_VEHICLE) {
    CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle->SetVehicleCreatedBy(
        RANDOM_VEHICLE);
    VehiclePoolIndex = CPools::GetVehiclePool().GetIndex(
        CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle);
    CTheScripts::MissionCleanUp.RemoveEntityFromList(VehiclePoolIndex,
                                                     CLEANUP_CAR);
  }

  CWorld::Players[CWorld::PlayerInFocus]
      .pRemoteVehicle->m_nVehicleFlags.bIsLocked = false;

  CWorld::Players[CWorld::PlayerInFocus].TimeOfRemoteVehicleExplosion =
      CTimer::GetTimeInMilliseconds();
  CWorld::Players[CWorld::PlayerInFocus].bAfterRemoteVehicleExplosion = true;
  CWorld::Players[CWorld::PlayerInFocus].bCreateRemoteVehicleExplosion =
      bCreateExplosion;
  CWorld::Players[CWorld::PlayerInFocus].bFadeAfterRemoteVehicleExplosion =
      true;
}
