// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimBlendAssociation.h"
#include "../Animation/AnimManager.h"
#include "../Maths/Vector.h"
#include "Task.h"
#include "TaskTimer.h"
#include "TaskTypes.h"

// Getting to the door and in: the height gap a reached door may have, the
// heading dot CTaskSimpleCarAlign still fixes, the pick-up anim's time (s) the
// bike starts to rise, the nudge that wakes a car whose door is closed from
// outside, and the blend a shuffle must reach before it moves the ped. Real
// names unknown: Android has the literals
#define GO_TO_CAR_DOOR_MAX_HEIGHT_DIFF 3.0f // real name unknown
#define CAR_ALIGN_FIX_HEADING_MAX_DOT 0.1f  // real name unknown
#define PICK_UP_BIKE_LIFT_TIME 0.4667f      // real name unknown
#define CAR_CLOSE_DOOR_NUDGE                                                   \
  0.001f // real name unknown: added to the car's move and turn speeds
#define CAR_SHUFFLE_MIN_BLEND 0.9f // real name unknown

// CTaskSimpleCarJumpOut's anim times (s): how long the ped keeps the car's
// speed (bikes, cars) and how fast it decays, when it leaves the seat, and when
// SetPedPosition has it land
#define CAR_JUMP_OUT_BIKE_MOMENTUM_TIME 0.73333335f // real name unknown
#define CAR_JUMP_OUT_CAR_MOMENTUM_TIME 0.45f        // real name unknown
#define CAR_JUMP_OUT_SPEED_DECAY 0.96f              // real name unknown
#define CAR_JUMP_OUT_DETACH_TIME 0.07f              // real name unknown
#define CAR_JUMP_OUT_BIKE_DETACH_TIME 0.35f         // real name unknown
#define CAR_JUMP_OUT_LAND_TIME 0.07f                // real name unknown
#define CAR_JUMP_OUT_BIKE_LAND_TIME 0.27f           // real name unknown

// CTaskSimpleCarSetPedOut: the step tried to get out of collision, the share of
// the car's speed a ped standing on it keeps and its drop, the test spheres' z
// offset and radius, the speed below which a bike goes on its side stand, and
// a mission char's stand-still time (ms) once out (also
// CTaskSimpleCarSetPedSlowDraggedOut's)
#define CAR_SET_PED_OUT_NUDGE 0.3f                     // real name unknown
#define CAR_SET_PED_OUT_KEEP_SPEED 0.9f                // real name unknown
#define CAR_SET_PED_OUT_DROP_SPEED 0.1f                // real name unknown
#define CAR_SET_PED_OUT_TEST_OFFSET_Z 0.2f             // real name unknown
#define CAR_SET_PED_OUT_TEST_RADIUS 0.4f               // real name unknown
#define CAR_SET_PED_OUT_SIDE_STAND_SPEED 0.1           // real name unknown
#define CAR_SET_PED_OUT_MISSION_CHAR_STAND_TIME 999999 // real name unknown

// Being dragged out: the anim time (s) the ped and car unlink, and the jacker's
// anim time a bike rider falls at. Then CTaskSimpleSetPedAsAutoDriver's cruise
// speed, CTaskComplexGoToBoatSteeringWheel's retarget distance, and
// CTaskSimpleCreateCarAndGetIn's give-up time (ms) without a path node (its
// search has no cutoff: PF_HUGE_DIST)
#define SLOW_BE_DRAGGED_OUT_UNLINK_TIME 1.7f        // real name unknown
#define BIKE_JACKED_DRAG_TIME 0.3f                  // real name unknown
#define SET_PED_AS_AUTO_DRIVER_CRUISE_SPEED 10      // real name unknown
#define GO_TO_BOAT_STEERING_WHEEL_TARGET_MOVED 0.2f // real name unknown
#define CREATE_CAR_NO_NODE_GIVE_UP_TIME 2000        // real name unknown

class CPointRoute;
// TaskGoTo.h isn't included, as in Android's header (which declares this one
// class): in the original's TaskCarAccessories.obj this header's copies
// (6456c0-6456f0) come ahead of TaskGoTo.h's (645700, 645760)
class CTaskSimpleGoToPoint;
class CTaskUtilityLineUpPedWithCar;
class CPointRoute;
class CVehicle;

// 0x50 bytes
class CTaskComplexGoToCarDoorAndStandStill : public CTaskComplex {
public:
  static const float ms_fTargetRadius;
  static const float ms_fSlowDownDistance;
  static const float ms_fMaxSeekDistance;
  static const int ms_iMaxSeekTime;
  static const float ms_fSmallDistSq;

private:
  CVehicle *m_pTargetVehicle;   // 0x0c
  int m_iMoveState;             // 0x10
  bool m_bIsDriver;             // 0x14
  float m_fTargetRadius;        // 0x18
  float m_fSlowDownDistance;    // 0x1c
  float m_fMaxSeekDistance;     // 0x20
  int m_iMaxSeekTime;           // 0x24
  CTaskTimer m_timer;           // 0x28
  int m_iTargetDoor;            // 0x34
  CVector m_vTarget;            // 0x38
  int m_iTargetSeat;            // 0x44
  bool m_bTryingToEnterInWater; // 0x48
  bool m_bAchievedTargetDoor;   // 0x49
  CPointRoute *m_RouteToDoor;   // 0x4c
public:
  CTaskComplexGoToCarDoorAndStandStill(
      CVehicle *pTargetVehicle, const int iMoveState, const bool bIsDriver,
      const int iTargetSeat, const float fTargetRadius,
      const float fSlowDownDistance, const float fMaxSeekDistance,
      const int iMaxSeekTime);
  ~CTaskComplexGoToCarDoorAndStandStill() override; // vtable 0
  CTask *Clone() const override                     // vtable 1
  {
    return new CTaskComplexGoToCarDoorAndStandStill(
        m_pTargetVehicle, m_iMoveState, m_bIsDriver, m_iTargetSeat,
        m_fTargetRadius, m_fSlowDownDistance, m_fMaxSeekDistance,
        m_iMaxSeekTime);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_GO_TO_CAR_DOOR_AND_STAND_STILL;
  } // vtable 4
  CTask *CreateNextSubTask(CPed *pPed) override;  // vtable 8
  CTask *CreateFirstSubTask(CPed *pPed) override; // vtable 9
  CTask *ControlSubTask(CPed *pPed) override;     // vtable 10
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  int GetTargetDoor() const { return m_iTargetDoor; }
  void SetTargetDoor(int iTargetDoor) { m_iTargetDoor = iTargetDoor; }
  void SetTargetDoorPos(CVector &vecTarget) { m_vTarget = vecTarget; }
  // libGTASA's DWARF declares this (TaskCarAccessories.h:67); no libGTASA unit
  // defines it
  void SetTargetSeat(int);
  const CVector &GetTargetDoorPos() const { return m_vTarget; }
  bool HasAchievedDoor() const { return m_bAchievedTargetDoor; }
  void SetTryingToEnterInWater() { m_bTryingToEnterInWater = true; }

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
  bool IsVehicleInRange(const CPed &ped) const;
  void ComputeRouteToDoor(const CPed &ped);
};

class CTaskSimpleCarAlign : public CTaskSimple {
public:
  static const float ms_fMinHeightForJump;

private:
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  CVector m_vTargetDoorPos;                 // 0x14
  int m_iTargetDoor;                        // 0x20
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x24
public:
  CTaskSimpleCarAlign(CVehicle *pTargetVehicle, const CVector &vTargetDoorPos,
                      const int iTargetDoor,
                      CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarAlign() override; // vtable 0
  CTask *Clone() const override    // vtable 1
  {
    return new CTaskSimpleCarAlign(m_pTargetVehicle, m_vTargetDoorPos,
                                   m_iTargetDoor, m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_ALIGN;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarAlignCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void SetUpAnim(const CPed *);
  void StartAnim(const CPed *pPed);
  void FixHeading(CPed *pPed);
};

class CTaskSimpleCarOpenDoorFromOutside : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  bool m_bQuitAfterOpeningDoor;             // 0x18
  bool m_bHasSetCanPlayerExitCarFlag;       // 0x19
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x1c
  float m_fDoorStartRatio;                  // 0x20
public:
  CTaskSimpleCarOpenDoorFromOutside(CVehicle *pTargetVehicle,
                                    const int iTargetDoor,
                                    CTaskUtilityLineUpPedWithCar *pUtility,
                                    const bool bQuitAfterOpeningDoor);
  ~CTaskSimpleCarOpenDoorFromOutside() override; // vtable 0
  CTask *Clone() const override                  // vtable 1
  {
    return new CTaskSimpleCarOpenDoorFromOutside(
        m_pTargetVehicle, m_iTargetDoor, m_pUtility, m_bQuitAfterOpeningDoor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_OPEN_DOOR_FROM_OUTSIDE;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarOpenDoorFromOutsideCB(CAnimBlendAssociation *pAnim,
                                                 void *pData);

private:
  void ComputeAnimID(int &animGroup, int &animID) const;
  void StartAnim(const CPed *pPed);
};

class CTaskSimpleCarOpenLockedDoorFromOutside : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimpleCarOpenLockedDoorFromOutside(
      CVehicle *pTargetVehicle, const int iTargetDoor,
      CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarOpenLockedDoorFromOutside() override; // vtable 0
  CTask *Clone() const override                        // vtable 1
  {
    return new CTaskSimpleCarOpenLockedDoorFromOutside(
        m_pTargetVehicle, m_iTargetDoor, m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void
  FinishAnimCarOpenLockedDoorFromOutsideCB(CAnimBlendAssociation *pAnim,
                                           void *pData);

private:
  void StartAnim(const CPed *pPed);
};

class CTaskSimplePickUpBike : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimplePickUpBike(CVehicle *pTargetVehicle, const int iTargetDoor,
                        CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimplePickUpBike() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimplePickUpBike(m_pTargetVehicle, m_iTargetDoor,
                                     m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_BIKE_PICK_UP;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimPickUpBikeCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void StartAnim(const CPed *pPed);
};

class CTaskSimpleCarCloseDoorFromInside : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimpleCarCloseDoorFromInside(CVehicle *pTargetVehicle,
                                    const int iTargetDoor,
                                    CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarCloseDoorFromInside() override; // vtable 0
  CTask *Clone() const override                  // vtable 1
  {
    return new CTaskSimpleCarCloseDoorFromInside(m_pTargetVehicle,
                                                 m_iTargetDoor, m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_INSIDE;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarCloseDoorFromInsideCB(CAnimBlendAssociation *pAnim,
                                                 void *pData);

private:
  void ComputeAnimID(int &animGroupId, int &animId) const;
  void StartAnim(const CPed *pPed);
};

class CTaskSimpleCarCloseDoorFromOutside : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimpleCarCloseDoorFromOutside(CVehicle *pTargetVehicle,
                                     const int iTargetDoor,
                                     CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarCloseDoorFromOutside() override; // vtable 0
  CTask *Clone() const override                   // vtable 1
  {
    return new CTaskSimpleCarCloseDoorFromOutside(m_pTargetVehicle,
                                                  m_iTargetDoor, m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_CLOSE_DOOR_FROM_OUTSIDE;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarCloseDoorFromOutsideCB(CAnimBlendAssociation *pAnim,
                                                  void *pData);

private:
  void StartAnim(const CPed *pPed);
  void ComputeAnimID(int &animGroupId, int &animId);
};

// 0x24 bytes
class CTaskSimpleCarGetIn : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CAnimBlendAssocationCallback m_cb;        // 0x10
  CTask *m_pCallbackTask;                   // 0x14
  CVehicle *m_pTargetVehicle;               // 0x18
  int m_iTargetDoor;                        // 0x1c
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x20
public:
  CTaskSimpleCarGetIn(CVehicle *pTargetVehicle, const int iTargetDoor,
                      CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarGetIn() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarGetIn(m_pTargetVehicle, m_iTargetDoor, m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_GET_IN;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  CVehicle *GetTargetVehicle();
  float GetPositionInAnim();
  static void FinishAnimCarGetInCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void StartAnim(const CPed *pPed);
};

// 0x1c bytes
class CTaskSimpleCarShuffle : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimpleCarShuffle(CVehicle *pTargetVehicle, const int iTargetDoor,
                        CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarShuffle() override;
  CTask *Clone() const override {
    return new CTaskSimpleCarShuffle(m_pTargetVehicle, m_iTargetDoor,
                                     m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SHUFFLE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  bool SetPedPosition(CPed *pPed) override;
  static void FinishAnimCarShuffleCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void StartAnim(const CPed *pPed);
};

// 0x14 bytes
class CTaskSimpleCarWaitToSlowDown : public CTaskSimple {
  CVehicle *m_pTargetVehicle;         // 0x08
  [[maybe_unused]] int m_iTargetDoor; // 0x0c
  int m_iSlowType;                    // 0x10
public:
  CTaskSimpleCarWaitToSlowDown(CVehicle *pTargetVehicle, const int iSlowType);
  // m_iSlowType's values (the DWARF's anonymous enum, TaskCarAccessories.h:513)
  enum {
    SLOW_ENOUGH_TO_STEP_OR_JUMP,
    SLOW_ENOUGH_TO_STEP,
    DONT_WAIT,
  };
  ~CTaskSimpleCarWaitToSlowDown() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarWaitToSlowDown(m_pTargetVehicle, m_iSlowType);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_WAIT_TO_SLOW_DOWN;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
};

// 0x14 bytes
class CTaskSimpleCarWaitForDoorNotToBeInUse : public CTaskSimple {
  // not in the DWARF (friends never are): ComputeTarget reads m_iTargetDoor
  // without an inline getter
  friend class CTaskSimpleCarGoToPointNearDoorUntilDoorNotInUse;

  CVehicle *m_pTargetVehicle; // 0x08
  int m_iTargetDoor;          // 0x0c
  int m_iTargetDoorOpposite;  // 0x10
public:
  CTaskSimpleCarWaitForDoorNotToBeInUse(CVehicle *pTargetVehicle,
                                        const int iTargetDoor,
                                        const int iTargetDoorOpposite);
  ~CTaskSimpleCarWaitForDoorNotToBeInUse() override; // vtable 0
  CTask *Clone() const override                      // vtable 1
  {
    return new CTaskSimpleCarWaitForDoorNotToBeInUse(
        m_pTargetVehicle, m_iTargetDoor, m_iTargetDoorOpposite);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_WAIT_FOR_DOOR_NOT_TO_BE_IN_USE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override;     // vtable 7
  bool SetPedPosition(CPed *pPed) override; // vtable 8
  static void CheckDoorsFreeOfPeds(const CVehicle &vehicle,
                                   const int iTargetDoor, bool &bQuit,
                                   bool &bWait);
  static bool IsValidTargetDoor(const int iTargetDoor);
  CVehicle *GetTargetVehicle() const { return m_pTargetVehicle; }
  // declared only in Android; inline here, as
  // CTaskSimpleCarGoToPointNearDoorUntilDoorNotInUse::Clone only gets the
  // original's registers through it
  int GetTargetDoor() const { return m_iTargetDoor; }
};

// 0x10 bytes
class CTaskSimpleCarGoToPointNearDoorUntilDoorNotInUse : public CTaskSimple {
  CTaskSimpleGoToPoint *m_pTaskGoToPoint;                    // 0x08
  CTaskSimpleCarWaitForDoorNotToBeInUse *m_pTaskWaitForDoor; // 0x0c
public:
  CTaskSimpleCarGoToPointNearDoorUntilDoorNotInUse(CVehicle *pTargetVehicle,
                                                   const int iTargetDoor,
                                                   const CVector &vTarget,
                                                   const int iMoveState);
  ~CTaskSimpleCarGoToPointNearDoorUntilDoorNotInUse() override; // vtable 0
  CTask *Clone() const override;                                // vtable 1
  int GetTaskType() const override                              // vtable 4
  {
    return CTaskTypes::
        TASK_SIMPLE_GO_TO_POINT_NEAR_CAR_DOOR_UNTIL_DOOR_NOT_IN_USE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
private:
  void ComputeTarget(CVector &vTarget) const;
};

// The set-ped-in tasks ahead of CTaskSimpleCarGetOut and
// CTaskSimpleCarSetPedOut ahead of CTaskSimpleCarSlowDragPedOut, as libGTASA's
// DWARF (:720, :784, :846; :945, :980, :1169) and Android's header have them.
// TaskCarAccessories.obj's Clone copies, which wait for a later pass and come
// out in definition order, follow it (649d90-649fd0).
class CTaskSimpleCarSetPedInAsPassenger : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
  bool m_bWarpingInToCar;                   // 0x1c
  uint8 m_nDoorFlagsToClear;                // 0x1d
  uint8 m_nNumGettingInToClear;             // 0x1e
public:
  CTaskSimpleCarSetPedInAsPassenger(CVehicle *pTargetVehicle,
                                    const int iTargetDoor,
                                    CTaskUtilityLineUpPedWithCar *pUtility);

private:
  // libGTASA's DWARF declares this (TaskCarAccessories.h:771 private); no
  // libGTASA unit defines it
  void StartAnim(const CPed *);

public:
  ~CTaskSimpleCarSetPedInAsPassenger() override; // vtable 0
  CTask *Clone() const override                  // vtable 1
  {
    CTaskSimpleCarSetPedInAsPassenger *p =
        new CTaskSimpleCarSetPedInAsPassenger(m_pTargetVehicle, m_iTargetDoor,
                                              m_pUtility);
    p->m_bWarpingInToCar = m_bWarpingInToCar;
    p->m_nDoorFlagsToClear = m_nDoorFlagsToClear;
    p->m_nNumGettingInToClear = m_nNumGettingInToClear;
    return p;
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SET_PED_IN_AS_PASSENGER;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
  void SetIsWarpingPedIntoCar() { m_bWarpingInToCar = true; }
  // libGTASA's DWARF declares these (TaskCarAccessories.h:757, :758); no
  // libGTASA unit defines them
  void SetDoorFlagsToClear(const uint8);
  void SetNumGettingInToClear(const uint8);
};

class CTaskSimpleCarSetPedInAsDriver : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x14
  bool m_bWarpingInToCar;                   // 0x18
  uint8 m_nDoorFlagsToClear;                // 0x19
  uint8 m_nNumGettingInToClear;             // 0x1a
public:
  CTaskSimpleCarSetPedInAsDriver(CVehicle *pTargetVehicle,
                                 CTaskUtilityLineUpPedWithCar *pUtility);

private:
  // libGTASA's DWARF declares this (TaskCarAccessories.h:834 private); no
  // libGTASA unit defines it
  void StartAnim(const CPed *);

public:
  ~CTaskSimpleCarSetPedInAsDriver() override; // vtable 0
  CTask *Clone() const override               // vtable 1
  {
    CTaskSimpleCarSetPedInAsDriver *p =
        new CTaskSimpleCarSetPedInAsDriver(m_pTargetVehicle, m_pUtility);
    p->m_bWarpingInToCar = m_bWarpingInToCar;
    p->m_nDoorFlagsToClear = m_nDoorFlagsToClear;
    p->m_nNumGettingInToClear = m_nNumGettingInToClear;
    return p;
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SET_PED_IN_AS_DRIVER;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  void SetIsWarpingPedIntoCar() { m_bWarpingInToCar = true; }
  // libGTASA's DWARF declares these (TaskCarAccessories.h:814, :815); no
  // libGTASA unit defines them
  void SetDoorFlagsToClear(const uint8);
  void SetNumGettingInToClear(const uint8);
  bool ProcessPed(CPed *pPed) override; // vtable 7
};

// 0x20 bytes
class CTaskSimpleCarGetOut : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  bool m_bHasDoorToOpen;                    // 0x09
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  bool m_bIsUpsideDown;                     // 0x10
  CVehicle *m_pTargetVehicle;               // 0x14
  int m_iTargetDoor;                        // 0x18
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x1c
public:
  CTaskSimpleCarGetOut(CVehicle *pTargetVehicle, const int iTargetDoor,
                       CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarGetOut() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarGetOut(m_pTargetVehicle, m_iTargetDoor,
                                    m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_GET_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarGetOutCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void StartAnim(const CPed *pPed);
  void ComputeAnimID(int &animGroupId, int &animId);
};

// 0x24 bytes
class CTaskSimpleCarJumpOut : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  float m_fStartCarSpeed;                   // 0x14
  int m_iTargetDoor;                        // 0x18
  uint8 m_nDoorFlagsToClear;                // 0x1c
  uint8 m_nNumGettingInToClear;             // 0x1d
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x20
public:
  CTaskSimpleCarJumpOut(CVehicle *pTargetVehicle, const int iTargetDoor,
                        CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarJumpOut() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarJumpOut(m_pTargetVehicle, m_iTargetDoor,
                                     m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_JUMP_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  // libGTASA's DWARF declares these (TaskCarAccessories.h:917, :918); no
  // libGTASA unit defines them
  void SetDoorFlagsToClear(const uint8);
  void SetNumGettingInToClear(const uint8);
  static void FinishAnimCarJumpOutCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void StartAnim(const CPed *pPed);
  void ComputeAnimID(int &animGroupId, int &animId);
};

// 0x10 bytes
class CTaskSimpleCarForcePedOut : public CTaskSimple {
  CVehicle *m_pTargetVehicle; // 0x08
  int m_iTargetDoor;          // 0x0c
public:
  CTaskSimpleCarForcePedOut(CVehicle *pTargetVehicle, const int iTargetDoor);
  ~CTaskSimpleCarForcePedOut() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarForcePedOut(m_pTargetVehicle, m_iTargetDoor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_FORCE_PED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
};

// 0x18 bytes
class CTaskSimpleCarSetPedOut : public CTaskSimple {
  CVehicle *m_pTargetVehicle;   // 0x08
  int m_iTargetDoor;            // 0x0c
  bool m_bSwitchOffEngine;      // 0x10
  bool m_bWarpingOutOfCar;      // 0x11
  bool m_bFallingOutOfCar;      // 0x12
  bool m_bKnockedOffBike;       // 0x13
  uint8 m_nDoorFlagsToClear;    // 0x14
  uint8 m_nNumGettingInToClear; // 0x15
public:
  CTaskSimpleCarSetPedOut(CVehicle *pTargetVehicle, const int iTargetDoor,
                          const bool bSwitchOffEngine);
  ~CTaskSimpleCarSetPedOut() override; // vtable 0
  CTask *Clone() const override        // vtable 1
  {
    CTaskSimpleCarSetPedOut *p = new CTaskSimpleCarSetPedOut(
        m_pTargetVehicle, m_iTargetDoor, m_bSwitchOffEngine);
    p->m_bWarpingOutOfCar = m_bWarpingOutOfCar;
    p->m_bFallingOutOfCar = m_bFallingOutOfCar;
    p->m_bKnockedOffBike = m_bKnockedOffBike;
    p->m_nDoorFlagsToClear = m_nDoorFlagsToClear;
    p->m_nNumGettingInToClear = m_nNumGettingInToClear;
    return p;
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SET_PED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
  // the body is from its inlined copy (CCutsceneMgr::LoadCutsceneData_preload)
  void SetIsWarpingPedOutOfCar() { m_bWarpingOutOfCar = true; }
  void SetIsFallingOutOfCar() { m_bFallingOutOfCar = true; }
  void SetKnockedOffBike() {
    m_bKnockedOffBike = true;
    m_bSwitchOffEngine = false;
  }
  void SetDoorFlagsToClear(const uint8 nDoorFlagsToClear) {
    m_nDoorFlagsToClear = nDoorFlagsToClear;
  }
  void SetNumGettingInToClear(const uint8 nNumGettingInToClear) {
    m_nNumGettingInToClear = nNumGettingInToClear;
  }
  static void PositionPedOutOfCollision(CPed *pPed, CVehicle *pVehicle,
                                        int nDoor);
};

// 0x20 bytes
class CTaskSimpleCarSlowDragPedOut : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
  bool m_bQuitAfterDraggingPedOut;          // 0x1c
public:
  CTaskSimpleCarSlowDragPedOut(CVehicle *pTargetVehicle, const int iTargetDoor,
                               CTaskUtilityLineUpPedWithCar *pUtility,
                               const bool bQuitAfterDraggingPedOut);
  ~CTaskSimpleCarSlowDragPedOut() override; // vtable 0
  CTask *Clone() const override             // vtable 1
  {
    return new CTaskSimpleCarSlowDragPedOut(m_pTargetVehicle, m_iTargetDoor,
                                            m_pUtility,
                                            m_bQuitAfterDraggingPedOut);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SLOW_DRAG_PED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarSlowDragPedOutCB(CAnimBlendAssociation *pAnim,
                                            void *pData);

private:
  void ComputeAnimID(int &animGroup, int &animID) const;
  void StartAnim(const CPed *pPed);
};

// 0x20 bytes
class CTaskSimpleCarSlowBeDraggedOut : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  bool m_bDraggedBySelf;                    // 0x18
  bool m_bFrontAnim;                        // 0x19
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x1c
public:
  CTaskSimpleCarSlowBeDraggedOut(CVehicle *pTargetVehicle,
                                 const int iTargetDoor,
                                 CTaskUtilityLineUpPedWithCar *pUtility,
                                 const bool bDraggedBySelf);
  ~CTaskSimpleCarSlowBeDraggedOut() override; // vtable 0
  CTask *Clone() const override               // vtable 1
  {
    return new CTaskSimpleCarSlowBeDraggedOut(m_pTargetVehicle, m_iTargetDoor,
                                              m_pUtility, false);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SLOW_BE_DRAGGED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimCarSlowBeDraggedOutCB(CAnimBlendAssociation *pAnim,
                                              void *pData);
  // libGTASA's DWARF declares this (TaskCarAccessories.h:1240); no libGTASA
  // unit defines it
  static void DeleteAnimCarSlowBeDraggedOutCB(CAnimBlendAssociation *, void *);

private:
  void ComputeAnimID(int &animGroup, int &animID) const;
  void StartAnim(const CPed *pPed);
};

// 0x10 bytes
class CTaskSimpleCarSetPedSlowDraggedOut : public CTaskSimple {
  CVehicle *m_pTargetVehicle; // 0x08
  int m_iTargetDoor;          // 0x0c
public:
  CTaskSimpleCarSetPedSlowDraggedOut(CVehicle *pTargetVehicle,
                                     const int iTargetDoor);
  ~CTaskSimpleCarSetPedSlowDraggedOut() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarSetPedSlowDraggedOut(m_pTargetVehicle,
                                                  m_iTargetDoor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_SET_PED_SLOW_DRAGGED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
};

// 0x1c bytes
class CTaskComplexCarSlowBeDraggedOut : public CTaskComplex {
  CVehicle *m_pTargetVehicle;                                   // 0x0c
  int m_iTargetDoor;                                            // 0x10
  bool m_bDraggedBySelf;                                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pTaskUtilityLineUpPedWithCar; // 0x18
public:
  CTaskComplexCarSlowBeDraggedOut(CVehicle *pTargetVehicle,
                                  const int iTargetDoor,
                                  const bool bDraggedBySelf);
  ~CTaskComplexCarSlowBeDraggedOut() override; // vtable 0
  CTask *Clone() const override                // vtable 1
  {
    return new CTaskComplexCarSlowBeDraggedOut(m_pTargetVehicle, m_iTargetDoor,
                                               m_bDraggedBySelf);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_CAR_SLOW_BE_DRAGGED_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  CTask *CreateNextSubTask(CPed *pPed) override;     // vtable 8
  CTask *CreateFirstSubTask(CPed *pPed) override;    // vtable 9
  CTask *ControlSubTask(CPed *pPed) override;        // vtable 10
private:
  CTask *CreateSubTask(const int iSubTaskType);
  // libGTASA's DWARF declares this (TaskCarAccessories.h:1335 private); no
  // libGTASA unit defines it
  uint32 ComputeVehicleGetOutFlag();
  void CreateTaskUtilityLineUpPedWithCar(CPed *pPed);
  void PrepareVehicleForPedExit(CPed *pPed);
  void PreparePedForVehicleExit(CPed *pPed);
};

// 0x14 bytes
class CTaskComplexCarSlowBeDraggedOutAndStandUp : public CTaskComplex {
  CVehicle *m_pTargetVehicle; // 0x0c
  int m_iTargetDoor;          // 0x10
public:
  CTaskComplexCarSlowBeDraggedOutAndStandUp(CVehicle *pTargetVehicle,
                                            const int iTargetDoor);
  ~CTaskComplexCarSlowBeDraggedOutAndStandUp() override; // vtable 0
  CTask *Clone() const override                          // vtable 1
  {
    return new CTaskComplexCarSlowBeDraggedOutAndStandUp(m_pTargetVehicle,
                                                         m_iTargetDoor);
  }
  int GetTaskType() const override // vtable 4
  {
    return CTaskTypes::TASK_COMPLEX_CAR_SLOW_BE_DRAGGED_OUT_AND_STAND_UP;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  CTask *CreateNextSubTask(CPed *pPed) override;     // vtable 8
  CTask *CreateFirstSubTask(CPed *pPed) override;    // vtable 9
  CTask *ControlSubTask(CPed *pPed) override;        // vtable 10
private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
};

// 0x2c bytes
class CTaskSimpleBikeJacked : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  AnimationId m_nFinishAnim;                // 0x10
  CVehicle *m_pTargetVehicle;               // 0x14
  int m_iTargetDoor;                        // 0x18
  int m_iDownTime;                          // 0x1c
  CPed *m_pDraggingPed;                     // 0x20
  bool m_bWasDriver;                        // 0x24
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x28
public:
  CTaskSimpleBikeJacked(CVehicle *pTargetVehicle, const int iTargetDoor,
                        const int iDownTime, CPed *pDraggingPed,
                        const bool bWasDriver);
  ~CTaskSimpleBikeJacked() override; // vtable 0
  CTask *Clone() const override      // vtable 1
  {
    return new CTaskSimpleBikeJacked(m_pTargetVehicle, m_iTargetDoor,
                                     m_iDownTime, m_pDraggingPed, m_bWasDriver);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_BIKE_JACKED;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimBikeHitCB(CAnimBlendAssociation *pAnim, void *pData);
};

// 0x1c bytes
class CTaskSimpleCarFallOut : public CTaskSimple {
  bool m_bIsFinished;                       // 0x08
  CAnimBlendAssociation *m_pAnim;           // 0x0c
  CVehicle *m_pTargetVehicle;               // 0x10
  int m_iTargetDoor;                        // 0x14
  CTaskUtilityLineUpPedWithCar *m_pUtility; // 0x18
public:
  CTaskSimpleCarFallOut(CVehicle *pTargetVehicle, const int iTargetDoor,
                        CTaskUtilityLineUpPedWithCar *pUtility);
  ~CTaskSimpleCarFallOut() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleCarFallOut(m_pTargetVehicle, m_iTargetDoor,
                                     m_pUtility);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CAR_FALL_OUT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  bool ProcessPed(CPed *pPed) override;              // vtable 7
  bool SetPedPosition(CPed *pPed) override;          // vtable 8
  static void FinishAnimFallOutCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  void ComputeAnimID(int &animGroup, int &animID) const;
  void StartAnim(const CPed *pPed);
};

// 0x0c bytes
class CTaskSimpleSetPedAsAutoDriver : public CTaskSimple {
  CVehicle *m_pTargetVehicle; // 0x08
public:
  CTaskSimpleSetPedAsAutoDriver(CVehicle *pTargetVehicle);
  ~CTaskSimpleSetPedAsAutoDriver() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleSetPedAsAutoDriver(m_pTargetVehicle);
  } // vtable 1
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_SET_PED_AS_AUTO_DRIVER;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
};

// 0x24 bytes
class CTaskComplexGoToBoatSteeringWheel : public CTaskComplex {
  CVector m_vTargetPos;       // 0x0c
  CVehicle *m_pTargetVehicle; // 0x18
  bool m_bAchievedPoint;      // 0x1c
  int m_iStartTime;           // 0x20
public:
  CTaskComplexGoToBoatSteeringWheel(CVehicle *pTargetVehicle);
  ~CTaskComplexGoToBoatSteeringWheel() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskComplexGoToBoatSteeringWheel(m_pTargetVehicle);
  } // vtable 1
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_GO_TO_BOAT_STEERING_WHEEL;
  } // vtable 4
  CTask *CreateNextSubTask(CPed *pPed) override;  // vtable 8
  CTask *CreateFirstSubTask(CPed *pPed) override; // vtable 9
  CTask *ControlSubTask(CPed *pPed) override;     // vtable 10
  bool GetAchievedSteeringWheel() const { return m_bAchievedPoint; }

private:
  CTask *CreateSubTask(const int iSubTaskType);
  void ComputeTargetPos();
};

// 0x10 bytes
class CTaskComplexGetOnBoatSeat : public CTaskComplex {
  CVehicle *m_pTargetVehicle; // 0x0c
public:
  CTaskComplexGetOnBoatSeat(CVehicle *pTargetVehicle);
  ~CTaskComplexGetOnBoatSeat() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskComplexGetOnBoatSeat(m_pTargetVehicle);
  } // vtable 1
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_GET_ON_BOAT_SEAT;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override; // vtable 6
  CTask *CreateNextSubTask(CPed *pPed) override;     // vtable 8
  CTask *CreateFirstSubTask(CPed *pPed) override;    // vtable 9
  CTask *ControlSubTask(CPed *pPed) override;        // vtable 10
};

// 0x34 bytes
class CTaskSimpleCreateCarAndGetIn : public CTaskSimple {
  CVector m_vPedPos;      // 0x08
  int m_iDesiredCarModel; // 0x14
  CVehicle *m_pVehicle;   // 0x18
  CVector m_vPos;         // 0x1c
  CTaskTimer m_timer;     // 0x28
public:
  CTaskSimpleCreateCarAndGetIn(const CVector &vPedPos,
                               const int iDesiredCarModel);
  ~CTaskSimpleCreateCarAndGetIn() override;
  CTask *Clone() const override {
    return new CTaskSimpleCreateCarAndGetIn(m_vPedPos, m_iDesiredCarModel);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CREATE_CAR_AND_GET_IN;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
};

// 0x1c bytes
class CTaskSimpleWaitUntilPedIsOutCar : public CTaskSimple {
  CPed *m_pTargetPed; // 0x08
  bool m_bFirstTime;  // 0x0c
  CVector m_vDir;     // 0x10
public:
  CTaskSimpleWaitUntilPedIsOutCar(CPed *pTargetPed, const CVector &vDir);
  ~CTaskSimpleWaitUntilPedIsOutCar() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleWaitUntilPedIsOutCar(m_pTargetPed, m_vDir);
  } // vtable 1
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_WAIT_UNTIL_PED_OUT_CAR;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
};

// 0x10 bytes
class CTaskSimpleWaitUntilPedIsInCar : public CTaskSimple {
  CPed *m_pTargetPed;      // 0x08
  bool m_bIsWalkingToDoor; // 0x0c
public:
  CTaskSimpleWaitUntilPedIsInCar(CPed *pTargetPed);
  ~CTaskSimpleWaitUntilPedIsInCar() override; // vtable 0
  CTask *Clone() const override {
    return new CTaskSimpleWaitUntilPedIsInCar(m_pTargetPed);
  } // vtable 1
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_WAIT_UNTIL_PED_IN_CAR;
  } // vtable 4
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  } // vtable 6
  bool ProcessPed(CPed *pPed) override; // vtable 7
private:
  // libGTASA's DWARF declares this (TaskCarAccessories.h:1715 private); no
  // libGTASA unit defines it
  CTask *CreateSubTask(const int) const;

public:
};
