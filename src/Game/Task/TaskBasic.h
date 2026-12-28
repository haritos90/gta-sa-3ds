// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimBlendAssociation.h"
#include "../Animation/AnimManager.h"
#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "../Peds/Ped.h"
#include "../Weapons/WeaponInfo.h"
#include "Task.h"
#include "TaskTimer.h"
#include "TaskTypes.h"
// PlayerPed.h after TaskTimer.h, ahead of this header's bodies, as the
// original's layout places it: TaskBasic.obj has CTaskTimer::Stop (62ebc0),
// then CPlayerPed::CollectBusFare (62ebe0), then CTaskSimpleWaitForBus::GetBus
// (62ebf0). Android's TaskBasic.h brings it the same way, through its Events.h
// after TaskTimer.h
#include "../Peds/PlayerPed.h"

class CEntity;
class CEvent;
class C2dEffect;
class CObject;
class CPed;
class CPedAttractor;
class CPedDamageResponse;
class CScriptedEffectPair;
class CTask;
class CVehicle;
class IKChain_c;

// a ped's local directions, as the hit responses' m_iHitSide and
// CTaskComplexDie's fall-to-death direction number them
#define PED_LOCAL_DIR_FRONT 0 // real name unknown
#define PED_LOCAL_DIR_LEFT 1  // real name unknown
#define PED_LOCAL_DIR_BACK 2  // real name unknown
#define PED_LOCAL_DIR_RIGHT 3 // real name unknown

// standing still till the idle is fully blended in, and the dying ped's car:
// the handbrake and the pause at the wheel
#define STAND_STILL_IDLE_BLENDED 0.99f // real name unknown
#define DIE_IN_CAR_HANDBRAKE_TIME 2000 // real name unknown
#define DIE_IN_CAR_PAUSE_TIME 2000     // real name unknown

// CTaskSimpleDead's blood pool: it starts 2 seconds after death and grows for 5
// (full at 7), then stays as a permanent shadow; and the bloody footprints a
// ped standing in it gets. Real names unknown: Android has the literals
#define BLOOD_POOL_START_TIME 2000 // real name unknown
#define BLOOD_POOL_FULL_TIME 7000  // real name unknown
#define BLOOD_POOL_GROW_TIME 5000  // real name unknown
#define BLOOD_POOL_GROW_RATE                                                   \
  0.00015f // real name unknown: the pool's radius per ms
#define BLOODY_FOOTPRINTS_COUNT 200 // real name unknown
#define BLOOD_POOL_SHADOW_ID_OFFSET                                            \
  17 // real name unknown: added to the task's address for the static shadow's
     // id
#define BLOOD_POOL_SHADOW_Z_DIST 4.0f // real name unknown
#define BLOOD_POOL_LIFETIME 40000     // real name unknown

// the sitting tasks: CTaskSimpleSitIdle's glances (a 5% chance a frame, 3 to 8
// seconds, at the nearest ped ahead one time in 4, else at a point up to 5
// ahead and 4 aside), its idle's speed, and the waits
#define SIT_IDLE_LOOK_PERCENT 5           // real name unknown
#define SIT_IDLE_LOOK_MIN_TIME 3000       // real name unknown
#define SIT_IDLE_LOOK_MAX_TIME 8000       // real name unknown
#define SIT_IDLE_LOOK_PED_MIN_DOT 0.2f    // real name unknown
#define SIT_IDLE_LOOK_PED_PERCENT 25      // real name unknown
#define SIT_IDLE_LOOK_MAX_FWD 5.0f        // real name unknown
#define SIT_IDLE_LOOK_MAX_SIDE 4.0f       // real name unknown
#define SIT_IDLE_ANIM_MIN_SPEED 0.9f      // real name unknown
#define SIT_IDLE_ANIM_MAX_SPEED 1.5f      // real name unknown
#define SIT_DOWN_WAIT_TIME 100            // real name unknown
#define TRAFFIC_LIGHTS_WAIT_MIN_TIME 3000 // real name unknown
#define TRAFFIC_LIGHTS_WAIT_MAX_TIME 5000 // real name unknown

// CTaskComplexSunbathe: how long, the variants (the three female types and
// three idles), the pauses while the anims stream, the lie's length, the hours
// (10:00 to 18:00), and no anims while the player drives faster than 0.2
#define SUNBATHE_MIN_TIME 20000            // real name unknown
#define SUNBATHE_MAX_TIME 100000           // real name unknown
#define SUNBATHE_NUM_FEMALE_TYPES 3        // real name unknown
#define SUNBATHE_NUM_IDLE_ANIMS 3          // real name unknown
#define SUNBATHE_ANIMS_WAIT_PAUSE 10000    // real name unknown
#define SUNBATHE_PAUSE_MIN_TIME 1000       // real name unknown
#define SUNBATHE_PAUSE_MAX_TIME 5000       // real name unknown
#define SUNBATHE_LIE_MIN_TIME 3000         // real name unknown
#define SUNBATHE_LIE_MAX_TIME 12000        // real name unknown
#define SUNBATHE_TIME_LEFT_MARGIN 1000     // real name unknown
#define SUNBATHE_START_HOUR 10             // real name unknown
#define SUNBATHE_END_HOUR 18               // real name unknown
#define SUNBATHE_MAX_PLAYER_CAR_SPEED 0.2f // real name unknown

// the attractors: CTaskComplexUseEffect's collision range, the waits, the ATM's
// withdrawal (1 to 50 twenties), the pizza's price, and how long a ped sits
// (forever 60% of the time), eats or looks
#define USE_EFFECT_COLLISION_RANGE 1.5f // real name unknown
#define WAIT_AT_ATTRACTOR_TIME 10000    // real name unknown
#define DRY_WEATHER_CHECK_TIME 1000     // real name unknown
#define ATM_WITHDRAWAL_MAX_UNITS                                               \
  51 // real name unknown: GetRandomNumberInRange's exclusive top
#define ATM_WITHDRAWAL_UNIT 20 // real name unknown
#define PIZZA_PRICE 10         // real name unknown
#define ATTRACTOR_SIT_FOREVER_PERCENT                                          \
  40 // real name unknown: above this roll the ped sits for good
#define ATTRACTOR_SIT_FOREVER_TIME 9999999 // real name unknown
#define ATTRACTOR_SIT_MIN_TIME 15000       // real name unknown
#define ATTRACTOR_SIT_MAX_TIME 60000       // real name unknown
#define ATTRACTOR_PIZZA_MIN_TIME 6000      // real name unknown
#define ATTRACTOR_PIZZA_MAX_TIME 12000     // real name unknown
#define ATTRACTOR_LOOK_AT_MIN_TIME 3000    // real name unknown
#define ATTRACTOR_LOOK_AT_MAX_TIME 6000    // real name unknown

// the on-fire tasks' scream odds, and the phone's model: in at 0.85 s into
// taking it out, away at 1.566 s into putting it back
#define ON_FIRE_SCREAM_PROBABILITY 0.1f // real name unknown
#define PHONE_IN_MODEL_ANIM_TIME 0.85f  // real name unknown
#define PHONE_OUT_MODEL_ANIM_TIME                                              \
  1.566 // real name unknown: a double, as the original compares it

class CTaskSimpleNone : public CTaskSimple {
public:
  CTaskSimpleNone() {}
  ~CTaskSimpleNone() override {}
  CTask *Clone() const override { return new CTaskSimpleNone(); }
  int GetTaskType() const override { return CTaskTypes::TASK_NONE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override { return true; }
};

class CTaskSimpleUninterruptable : public CTaskSimple {
public:
  CTaskSimpleUninterruptable() {}
  ~CTaskSimpleUninterruptable() override {}
  CTask *Clone() const override { return new CTaskSimpleUninterruptable(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_UNINTERRUPTABLE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (ABORT_PRIORITY_IMMEDIATE == iPriority)
      return true;
    return false;
  }
  bool ProcessPed(CPed *pPed) override { return false; }
};

class CTaskSimplePause : public CTaskSimple {
  CTaskTimer m_timer;
  int m_iPauseTime;

public:
  CTaskSimplePause(const int iPauseTime) : m_iPauseTime(iPauseTime) {}
  ~CTaskSimplePause() override {}
  CTask *Clone() const override { return new CTaskSimplePause(m_iPauseTime); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_PAUSE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    m_timer.Set(CTimer::GetTimeInMilliseconds(), -1);
    return true;
  }
  bool ProcessPed(CPed *pPed) override {
    if (!m_timer.IsSet())
      m_timer.Set(CTimer::GetTimeInMilliseconds(), m_iPauseTime);
    return m_timer.IsOutOfTime();
  }
};

class CTaskSimpleSetStayInSamePlace : public CTaskSimple {
  bool m_bStayInSamePlace;

public:
  CTaskSimpleSetStayInSamePlace(const bool bStayInSamePlace);
  ~CTaskSimpleSetStayInSamePlace() override;
  CTask *Clone() const override {
    return new CTaskSimpleSetStayInSamePlace(m_bStayInSamePlace);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_SET_STAY_IN_SAME_PLACE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:217); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleSetKindaStayInSamePlace : public CTaskSimple {
  bool m_bKindaStayInSamePlace;

public:
  CTaskSimpleSetKindaStayInSamePlace(const bool bKindaStayInSamePlace);
  ~CTaskSimpleSetKindaStayInSamePlace() override;
  CTask *Clone() const override {
    return new CTaskSimpleSetKindaStayInSamePlace(m_bKindaStayInSamePlace);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_SET_KINDA_STAY_IN_SAME_PLACE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:260); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleDuckToggle : public CTaskSimple {
public:
  // m_nToggleType (the DWARF's anonymous enum, TaskBasic.h:279): AUTO toggles,
  // stopping a duck the ped is doing and starting one otherwise
  enum {
    TOGGLE_DUCK_AUTO = -1,
    TOGGLE_DUCK_OFF,
    TOGGLE_DUCK_ON,
  };

private:
  int m_nToggleType;

public:
  CTaskSimpleDuckToggle(int);
  ~CTaskSimpleDuckToggle() override;
  CTask *Clone() const override {
    return new CTaskSimpleDuckToggle(m_nToggleType);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_DUCK_TOGGLE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:300); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleStandStill : public CTaskSimple {
public:
  static const int ms_iStandStillTime;

protected:
  int m_iDuration;
  CTaskTimer m_timer;
  bool m_bForever;
  bool m_bTillStopped;
  float m_fIdleBlendDelta;

public:
  CTaskSimpleStandStill(const int, const bool, const bool, float);
  ~CTaskSimpleStandStill() override;
  CTask *Clone() const override {
    return new CTaskSimpleStandStill(m_iDuration, m_bForever, m_bTillStopped,
                                     m_fIdleBlendDelta);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_STAND_STILL;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (iPriority == ABORT_PRIORITY_LEISURE)
      m_timer.Set(CTimer::GetTimeInMilliseconds(), -1);
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:350); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleOnEscalator : public CTaskSimpleStandStill {
public:
  CTaskSimpleOnEscalator()
      : CTaskSimpleStandStill(
            0, true, false,
            8.0f) // #4452: the stand still's blend delta, as Android has it
  {}
  ~CTaskSimpleOnEscalator() override {}
  CTask *Clone() const override { return new CTaskSimpleOnEscalator(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_ON_ESCALATOR;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:390); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexBeStill : public CTaskComplex {
public:
  CTaskComplexBeStill() {}
  ~CTaskComplexBeStill() override {}
  CTask *Clone() const override { return new CTaskComplexBeStill(); }
  int GetTaskType() const override { return CTaskTypes::TASK_COMPLEX_BE_STILL; }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:429); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleDie : public CTaskSimple {
protected:
  AssocGroupId m_animGroup;
  AnimationId m_animID;

private:
  CAnimBlendHierarchy *m_pAnimHierarchy;
  int32 m_flags;
  float m_fBlendDelta;
  float m_fAnimSpeed;
  uint8 m_bIsFinished : 1;
  uint8 m_bSentDeathEvent : 1;
  CAnimBlendAssociation *m_pAnim;

public:
  CTaskSimpleDie(const char *, const char *, const int32, const float,
                 const float);
  ~CTaskSimpleDie() override;
  CTask *Clone() const override {
    if (m_pAnimHierarchy)
      return new CTaskSimpleDie(m_pAnimHierarchy, m_flags, m_fBlendDelta,
                                m_fAnimSpeed);
    else
      return new CTaskSimpleDie(m_animGroup, m_animID, m_fBlendDelta,
                                m_fAnimSpeed);
  }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_DIE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  static void FinishAnimDieCB(CAnimBlendAssociation *pAnim, void *pData);
  CTaskSimpleDie(const AssocGroupId, const AnimationId, const float,
                 const float);
  CTaskSimpleDie(CAnimBlendHierarchy *, const int32, const float, const float);
  void StartAnim(CPed *pPed);
};

class CTaskSimpleDrown : public CTaskSimpleDie {
  bool m_bFirstTime;

public:
  ~CTaskSimpleDrown() override;
  CTask *Clone() const override { return new CTaskSimpleDrown(); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_DROWN; }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:536); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTaskSimpleDrown();
};

class CTaskSimpleDieInCar : public CTaskSimpleDie {
public:
  ~CTaskSimpleDieInCar() override;
  CTask *Clone() const override {
    return new CTaskSimpleDieInCar(m_animGroup, m_animID);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_DIE_IN_CAR;
  }
  bool ProcessPed(CPed *pPed) override;
  CTaskSimpleDieInCar(const AssocGroupId, const AnimationId);
};

class CTaskComplexDieInCar : public CTaskComplex {
  eWeaponType m_eMeansOfDeath;
  CTaskTimer m_pauseTimer;

public:
  ~CTaskComplexDieInCar() override;
  CTask *Clone() const override {
    return new CTaskComplexDieInCar(m_eMeansOfDeath);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_DIE_IN_CAR;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (iPriority == ABORT_PRIORITY_URGENT ||
        iPriority == ABORT_PRIORITY_IMMEDIATE)
      return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
    return false;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:623); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTaskComplexDieInCar(const eWeaponType);
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
  void PreparePedVehicleForPedDeath(CVehicle *pVehicle) const;
};

class CTaskSimpleDrownInCar : public CTaskSimple {
public:
  ~CTaskSimpleDrownInCar() override;
  CTask *Clone() const override { return new CTaskSimpleDrownInCar(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_DROWN_IN_CAR;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
  static void FinishAnimDieCB(CAnimBlendAssociation *, void *);
  // libGTASA's DWARF declares this (TaskBasic.h:674); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTaskSimpleDrownInCar();
};

class CTaskComplexDie : public CTaskComplex {
  eWeaponType m_eMeansOfDeath;
  AssocGroupId m_animGroup;
  AnimationId m_animID;
  float m_fBlendDelta;
  float m_fAnimSpeed;
  uint32 m_bBeingKilledByStealth : 1;
  uint32 m_bFallingToDeath : 1;
  uint32 m_bFallToDeathOverRailing : 1;
  int m_iFallToDeathDir;

public:
  CTaskComplexDie(const eWeaponType, const AssocGroupId, const AnimationId,
                  const float, const float, const bool, const bool, const int,
                  const bool);
  ~CTaskComplexDie() override;
  CTask *Clone() const override {
    return new CTaskComplexDie(m_eMeansOfDeath, m_animGroup, m_animID,
                               m_fBlendDelta, m_fAnimSpeed,
                               m_bBeingKilledByStealth, m_bFallingToDeath,
                               m_iFallToDeathDir, m_bFallToDeathOverRailing);
  }
  int GetTaskType() const override { return CTaskTypes::TASK_COMPLEX_DIE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int, CPed *) const;
  void SayDeathSample(CPed *pPed) const;
};

class CTaskSimpleDead : public CTaskSimple {
  int m_iTimeOfDeath;
  uint8 m_bFirstTime : 1;
  uint8 m_bHasDrowned : 1;
  uint8 m_bBloodPuddleCreated : 1;

public:
  CTaskSimpleDead(const int, const bool);
  ~CTaskSimpleDead() override;
  CTask *Clone() const override {
    return new CTaskSimpleDead(m_iTimeOfDeath, m_bHasDrowned);
  }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_DEAD; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // the full-grown blood pool's radius, ProcessPed's 5000 * 0.00015f (#4452).
  // libGTASA declares it here (TaskBasic.h:814) with no code; PC's copy is
  // EventHandler.obj's 4b8760, among TaskBasic.h's copies, for
  // ComputeDeadPedResponse
  static float GetMaxBloodPoolRadius() { return 5000 * 0.00015f; }
};

class CTaskSimpleTired : public CTaskSimple {
  int m_iDuration;
  CTaskTimer m_timer;
  CAnimBlendAssociation *m_pAnim;

public:
  CTaskSimpleTired(const int);
  ~CTaskSimpleTired() override;
  CTask *Clone() const override { return new CTaskSimpleTired(m_iDuration); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_TIRED; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:866); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  void StartAnim(CPed *pPed);
};

class CTaskSimpleSitDown : public CTaskSimple {
  bool8 m_sitOnStep;
  bool m_bIsFinished;
  CAnimBlendAssociation *m_pAnim;

public:
  CTask *Clone() const override { return new CTaskSimpleSitDown(m_sitOnStep); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_SIT_DOWN; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  void StartAnim(CPed *pPed);
  static void FinishAnimSitDownCB(CAnimBlendAssociation *pAnim, void *pData);
  // libGTASA's DWARF declares this (TaskBasic.h:919); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTaskSimpleSitDown(bool8);
  ~CTaskSimpleSitDown() override;
};

class CTaskSimpleSitIdle : public CTaskSimple {
  bool8 m_sitOnStep;
  [[maybe_unused]] bool m_bIsFinished;
  int m_iDuration;
  CAnimBlendAssociation *m_pAnim;
  CTaskTimer m_timer;

public:
  CTask *Clone() const override {
    return new CTaskSimpleSitIdle(m_iDuration, m_sitOnStep);
  }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_SIT_IDLE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  void SetTimer(const int iDuration);
  CTaskSimpleSitIdle(const int, bool8);
  ~CTaskSimpleSitIdle() override;
  void StartAnim(CPed *pPed);
};

class CTaskSimpleStandUp : public CTaskSimple {
  bool8 m_sitOnStep;
  bool m_bIsFinished;
  CAnimBlendAssociation *m_pAnim;

public:
  CTask *Clone() const override { return new CTaskSimpleStandUp(m_sitOnStep); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_STAND_UP; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  void StartAnim(CPed *pPed);
  static void FinishAnimStandUpCB(CAnimBlendAssociation *pAnim, void *pData);
  // libGTASA's DWARF declares this (TaskBasic.h:1024); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTaskSimpleStandUp(bool8);
  ~CTaskSimpleStandUp() override;
};

class CTaskComplexSitDownThenIdleThenStandUp : public CTaskComplex {
public:
  static const int ms_iDuration;

private:
  int m_iDuration;
  bool8 m_sitOnStep;
  bool8 m_doInstantly;
  bool8 m_animsReferenced;

public:
  CTaskComplexSitDownThenIdleThenStandUp(const int, bool8, bool8);
  ~CTaskComplexSitDownThenIdleThenStandUp() override;
  CTask *Clone() const override {
    return new CTaskComplexSitDownThenIdleThenStandUp(m_iDuration, m_sitOnStep,
                                                      m_doInstantly);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_SIT_DOWN_THEN_IDLE_THEN_STAND_UP;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int iSubTaskType);
};

class CTaskComplexObserveTrafficLights : public CTaskComplex {
  CTaskTimer m_timer;

public:
  CTaskComplexObserveTrafficLights();
  ~CTaskComplexObserveTrafficLights() override;
  CTask *Clone() const override {
    return new CTaskComplexObserveTrafficLights();
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_OBSERVE_TRAFFIC_LIGHTS;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:1124); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTask *CreateSubTask(const int);
};

class CTaskComplexObserveTrafficLightsAndAchieveHeading : public CTaskComplex {
  int m_iDuration;
  float m_fTargetHeading;

public:
  CTaskComplexObserveTrafficLightsAndAchieveHeading(const int, const float);
  ~CTaskComplexObserveTrafficLightsAndAchieveHeading() override;
  CTask *Clone() const override {
    return new CTaskComplexObserveTrafficLightsAndAchieveHeading(
        m_iDuration, m_fTargetHeading);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_OBSERVE_TRAFFIC_LIGHTS_AND_ACHIEVE_HEADING;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (iPriority == ABORT_PRIORITY_URGENT ||
        iPriority == ABORT_PRIORITY_IMMEDIATE)
      return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
    return false;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int iSubTaskType) const;
};

class CTaskComplexCrossRoadLookAndAchieveHeading : public CTaskComplex {
  int m_iDuration;
  float m_fTargetHeading;

public:
  CTaskComplexCrossRoadLookAndAchieveHeading(const int, const float);
  ~CTaskComplexCrossRoadLookAndAchieveHeading() override;
  CTask *Clone() const override {
    return new CTaskComplexCrossRoadLookAndAchieveHeading(m_iDuration,
                                                          m_fTargetHeading);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_CROSS_ROAD_LOOK_AND_ACHIEVE_HEADING;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (iPriority == ABORT_PRIORITY_URGENT ||
        iPriority == ABORT_PRIORITY_IMMEDIATE)
      return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
    return false;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
};

class CTaskSimpleTurn180 : public CTaskSimple {
  bool m_bIsFinished;
  CAnimBlendAssociation *m_pAnim;

public:
  CTaskSimpleTurn180();
  ~CTaskSimpleTurn180() override;
  CTask *Clone() const override { return new CTaskSimpleTurn180(); }
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_TURN_180; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
  static void FinishAnimTurn180CB(CAnimBlendAssociation *pAnim, void *pData);
  // libGTASA's DWARF declares this (TaskBasic.h:1353); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  void StartAnim(CPed *pPed);
};

class CTaskComplexHitResponse : public CTaskComplex {
  int m_iHitSide;

public:
  CTaskComplexHitResponse(const int);
  ~CTaskComplexHitResponse() override;
  CTask *Clone() const override {
    return new CTaskComplexHitResponse(m_iHitSide);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_HIT_RESPONSE;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:1394); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexHitByGunResponse : public CTaskComplex {
  int m_iHitSide;

public:
  CTaskComplexHitByGunResponse(const int);
  ~CTaskComplexHitByGunResponse() override;
  CTask *Clone() const override {
    return new CTaskComplexHitByGunResponse(m_iHitSide);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_HIT_BY_GUN_RESPONSE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    if (iPriority == ABORT_PRIORITY_URGENT ||
        iPriority == ABORT_PRIORITY_IMMEDIATE)
      return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
    return false;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:1442); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexSunbathe : public CTaskComplex {
  bool m_bStartStanding;           // 0xc
  bool m_bBathing;                 // 0xd
  bool m_bBeachAnimsReferenced;    // 0xe
  bool m_bSunbatheAnimsReferenced; // 0xf
  bool m_bAborted;                 // 0x10
  CTaskTimer m_BathingTimer;       // 0x14
public:
  enum eSunbatherType {
    SUNBATHER_MALE_1,
    SUNBATHER_MALE_2,
    SUNBATHER_FEMALE_1,
    SUNBATHER_FEMALE_2,
    SUNBATHER_FEMALE_3,
  };

private:
  CTaskComplexSunbathe::eSunbatherType m_SunbatherType; // 0x20
  CAnimBlock *m_pBeachAnimBlock;                        // 0x24
  CAnimBlock *m_pSunbatheAnimBlock;                     // 0x28
  int32 m_BeachAnimBlockIndex;                          // 0x2c
  int32 m_SunbatheAnimBlockIndex;                       // 0x30
  CObject *m_pTowel;                                    // 0x34
public:
  CTaskComplexSunbathe(CObject *, const bool);
  ~CTaskComplexSunbathe() override;
  CTask *Clone() const override {
    return new CTaskComplexSunbathe(m_pTowel, m_bStartStanding);
  }
  int GetTaskType() const override { return CTaskTypes::TASK_COMPLEX_SUNBATHE; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  static bool CanSunbathe();
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
  bool ShouldLoadSunbatheAnims();
};

class CTaskComplexUseEffect : public CTaskComplex {
protected:
  C2dEffect *m_pEffect;
  CEntity *m_pEntity;
  CPedAttractor *m_pAttractor;
  CPed *m_pPed;
  int m_iMoveState;
  bool m_bAbort;

public:
  CTaskComplexUseEffect(C2dEffect *pEffect, CEntity *pEntity);
  ~CTaskComplexUseEffect() override;
  CTask *Clone() const override {
    return new CTaskComplexUseEffect(m_pEffect, m_pEntity);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_EFFECT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

class CTaskComplexUseEffectRunning : public CTaskComplexUseEffect {
public:
  CTaskComplexUseEffectRunning(C2dEffect *pEffect, CEntity *pEntity)
      : CTaskComplexUseEffect(pEffect, pEntity) {
    m_iMoveState = PEDMOVE_RUN;
  }
  ~CTaskComplexUseEffectRunning() override {}
  CTask *Clone() const override {
    return new CTaskComplexUseEffectRunning(m_pEffect, m_pEntity);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_EFFECT_RUNNING;
  }
};

class CTaskComplexUseEffectSprinting : public CTaskComplexUseEffect {
public:
  CTaskComplexUseEffectSprinting(C2dEffect *pEffect, CEntity *pEntity)
      : CTaskComplexUseEffect(pEffect, pEntity) {
    m_iMoveState = PEDMOVE_SPRINT;
  }
  ~CTaskComplexUseEffectSprinting() override {}
  CTask *Clone() const override {
    return new CTaskComplexUseEffectSprinting(m_pEffect, m_pEntity);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_EFFECT_SPRINTING;
  }
};

// 0x14 bytes, as CPedAttractor::BroadcastArrival allocates it
class CTaskComplexWaitAtAttractor : public CTaskComplex {
  CPedAttractor *m_pAttractor;
  int m_iSlot;

public:
  CTaskComplexWaitAtAttractor(CPedAttractor *, const int);
  ~CTaskComplexWaitAtAttractor() override;
  int GetQueueSlot() const { return m_iSlot; }
  CTask *Clone() const override {
    return new CTaskComplexWaitAtAttractor(m_pAttractor, m_iSlot);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_WAIT_AT_ATTRACTOR;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

// 0x10 bytes, as CPedAttractor::BroadcastArrival allocates it
class CTaskComplexUseAttractor : public CTaskComplex {
  CPedAttractor *m_pAttractor;

public:
  CTaskComplexUseAttractor(CPedAttractor *);
  ~CTaskComplexUseAttractor() override;
  CTask *Clone() const override {
    return new CTaskComplexUseAttractor(m_pAttractor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_ATTRACTOR;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

class CTaskComplexWaitForDryWeather : public CTaskComplex {
public:
  CTaskComplexWaitForDryWeather();
  ~CTaskComplexWaitForDryWeather() override;
  CTask *Clone() const override { return new CTaskComplexWaitForDryWeather(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_WAIT_FOR_DRY_WEATHER;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:1930); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexWaitForBus : public CTaskComplex {
  CVehicle *m_pBus;

public:
  CTaskComplexWaitForBus();
  ~CTaskComplexWaitForBus() override;
  CTask *Clone() const override { return new CTaskComplexWaitForBus(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_WAIT_FOR_BUS;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:1967); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleWaitForBus : public CTaskSimple {
public:
  static const float ms_fBoardBusThresholdSpeed;

private:
  CVehicle *m_pBus;

public:
  CTaskSimpleWaitForBus();
  ~CTaskSimpleWaitForBus() override;
  CTask *Clone() const override { return new CTaskSimpleWaitForBus(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_WAIT_FOR_BUS;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  CVehicle *GetBus() const { return m_pBus; }
  // libGTASA's DWARF declares this (TaskBasic.h:2010); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleWaitForPizza : public CTaskSimple {
public:
  static const int ms_iPizzaWaitTime;

private:
  CTaskTimer m_timer;

public:
  CTaskSimpleWaitForPizza();
  ~CTaskSimpleWaitForPizza() override;
  CTask *Clone() const override { return new CTaskSimpleWaitForPizza(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_WAIT_FOR_PIZZA;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return true;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:2055); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

// 0x40 bytes: CTaskComplexPlayHandSignalAnim::CreateSubTask allocates it
class CTaskComplexSequence : public CTaskComplex {
public:
  enum {
    MAX_SEQUENCE_SIZE = 8,
  };
  // m_iRepeatMode: play the tasks once, loop forever, or (any other value) play
  // them that many times
  enum {
    REPEAT_NOT,
    REPEAT_FOREVER,
  };
  CTaskComplexSequence();
  ~CTaskComplexSequence() override;
  void Flush();
  CTask *Clone() const override {
    CTaskComplexSequence *p = new CTaskComplexSequence();
    int i;
    for (i = 0; i < MAX_SEQUENCE_SIZE; i++) {
      if (m_tasks[i])
        p->m_tasks[i] = m_tasks[i]->Clone();
      else
        p->m_tasks[i] = nullptr;
    }
    p->m_iRepeatMode = m_iRepeatMode;
    p->m_iProgress = m_iProgress;
    return p;
  }
  int GetTaskType() const override;
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return m_pSubTask->MakeAbortable(pPed, iPriority, pEvent);
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed, int &iProgress, int &iRepeatProgress);
  CTask *CreateNextSubTask(CPed *pPed, int &iProgress, int &iRepeatProgress);
  bool AddTask(CTask *pTask);
  void AddTask(const int index, CTask *pTask);
  // libGTASA's DWARF declares these (TaskBasic.h:2152, :2154); no libGTASA unit
  // defines them
  int GetProgress() const;
  bool Contains(CTask *);
  // out of line at 41bf10, among carai.cpp's copies (CCarAI::UpdateCarAI, a
  // draft compiled in the matching build) only the CCarAI::UpdateCarAI draft
  // uses it; out of line at 41bf10, among carai.cpp's
  bool Contains(const int iTaskType) {
    int i;
    for (i = 0; i < MAX_SEQUENCE_SIZE; i++) {
      if (m_tasks[i] && iTaskType == m_tasks[i]->GetTaskType())
        return true;
    }
    return false;
  }
  bool IsEmpty() const { return m_tasks[0] == nullptr; }
  // libGTASA's DWARF defines this in the class here (TaskBasic.h:2185,
  // parameter i; inlined only, no symbol) and inlines it only into the mobile
  // CTaskSequences::Save (TaskBasic.cpp:3769). PC has no Save and nothing else
  // calls it, so no unit writes out a copy. The body is Android's
  const CTask *GetTask(const int i) { return m_tasks[i]; }
  void SetRepeatMode(const int iRepeatMode) { m_iRepeatMode = iRepeatMode; }
  // libGTASA's DWARF declares this (TaskBasic.h:2097); no libGTASA unit defines
  // it
  void SetProgress(const int);
  void Register() { m_iRefCount++; }
  void DeRegister() {
    m_iRefCount--;
    if (0 == m_iRefCount && m_bCanBeEmptied) {
      m_bCanBeEmptied = false;
      Flush();
    }
  }
  void SetCanBeEmptied(const bool b) {
    if (0 == m_iRefCount && b == true) {
      m_bCanBeEmptied = false;
      Flush();
    } else {
      m_bCanBeEmptied = b;
    }
  }

private:
  int m_iProgress;
  CTask *m_tasks[MAX_SEQUENCE_SIZE];
  int m_iRepeatMode;
  int m_iRepeatProgress;
  bool m_bCanBeEmptied;
  int m_iRefCount;
};

// CountTasks's parameter type (CTaskSequences's and CScriptedBrainTaskStore's),
// declared as TaskManager.h declares it
template <class T> class SArray;

class CTaskSequences {
public:
  // libGTASA's DWARF declares this (TaskBasic.h:2236); no libGTASA unit defines
  // it
  CTaskSequences();
  enum {
    MAX_NUM_SEQUENCE_TASKS = 64,
  };
  static int ms_iActiveSequence;
  static bool ms_bIsOpened[MAX_NUM_SEQUENCE_TASKS];
  static CTaskComplexSequence ms_taskSequence[MAX_NUM_SEQUENCE_TASKS];
  static void CleanUpForShutdown();
  static void Init();
  static int32 GetAvailableSlot(Bool8 bSequenceForMission);
  // libGTASA's DWARF declares this (TaskBasic.h:2247); no libGTASA unit defines
  // it
  static int CountTasks(SArray<CTask *> &);
  // libGTASA's DWARF declares this (TaskBasic.h:2248); no libGTASA unit defines
  // it
  static int CountEvents();
};

// 0x28 bytes, as its Clone allocates it
class CTaskComplexBeInGroup : public CTaskComplex {
  int m_iGroupID;
  bool m_bIsLeader;
  CPed *m_pPed;
  const CTask *m_pTaskMainGroup;
  int m_iTaskMainGroupType;
  const CTask *m_pTaskSecondaryGroup;
  int m_iTaskSecondaryGroupSlot;

public:
  CTaskComplexBeInGroup(const int, const bool);
  ~CTaskComplexBeInGroup() override;
  CTask *Clone() const override {
    return new CTaskComplexBeInGroup(m_iGroupID, m_bIsLeader);
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_BE_IN_GROUP;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  int GetGroupID() const { return m_iGroupID; }
  // libGTASA's DWARF declares this (TaskBasic.h:2285); no libGTASA unit defines
  // it
  bool IsLeader() const;
  CTask *MonitorMainGroupTask(CPed *pPed);
  void MonitorSecondaryGroupTask(CPed *pPed);
};

// 0x24 bytes, as CPedAttractor::BroadcastArrival allocates it
class CTaskComplexUsePairedAttractor : public CTaskComplex {
  CPedAttractor *m_pPedAttractor;
  CPed *m_pPartnerPed;
  bool m_bIsLeader;
  const CScriptedEffectPair *m_pCurrentEffectPair;
  int m_iPartnerProgress;
  int m_iSoloProgress;

public:
  static const int ms_iUseAttractorAloneTime;
  CTaskComplexUsePairedAttractor(CPedAttractor *);
  ~CTaskComplexUsePairedAttractor() override;
  CTask *Clone() const override {
    return new CTaskComplexUsePairedAttractor(m_pPedAttractor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_PAIRED_ATTRACTOR;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
  void SeekPartnership(CPed *pPed);
  void SetPartnership(CPed *pPartnerPed, const bool bIsLeader,
                      const CScriptedEffectPair *pCurrentEffectPair);
  void ClearPartnership();
};

class CTaskComplexAttractorPartnerWait : public CTaskComplex {
  bool m_bIsLeader;
  const CScriptedEffectPair *m_pCurrentPair;

public:
  CTaskComplexAttractorPartnerWait(const bool, const CScriptedEffectPair *);
  ~CTaskComplexAttractorPartnerWait() override;
  CTask *Clone() const override {
    return new CTaskComplexAttractorPartnerWait(m_bIsLeader, m_pCurrentPair);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_ATTRACTOR_PARTNER_WAIT;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

class CTaskComplexUseAttractorPartner : public CTaskComplex {
  bool m_bIsLeader;
  const CScriptedEffectPair *m_pCurrentPair;

public:
  CTaskComplexUseAttractorPartner(const bool, const CScriptedEffectPair *);
  ~CTaskComplexUseAttractorPartner() override;
  CTask *Clone() const override {
    return new CTaskComplexUseAttractorPartner(m_bIsLeader, m_pCurrentPair);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_ATTRACTOR_PARTNER;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

// Partial: only its constructor is called yet
// 0x10 bytes, as CTaskComplexUseAttractor::CreateFirstSubTask allocates it
class CTaskComplexUseScriptedAttractor : public CTaskComplex {
  const CPedAttractor *m_pPedAttractor;

public:
  CTaskComplexUseScriptedAttractor(const CPedAttractor *);
  ~CTaskComplexUseScriptedAttractor() override;
  CTask *Clone() const override {
    return new CTaskComplexUseScriptedAttractor(m_pPedAttractor);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_SCRIPTED_ATTRACTOR;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

class CTaskComplexOnFire : public CTaskComplex {
public:
  static const int ms_iMaxFleeTime;
  static const float ms_fSafeDistance;
  static const float ms_fHealthRate;
  CTaskComplexOnFire();
  ~CTaskComplexOnFire() override;
  CTask *Clone() const override { return new CTaskComplexOnFire(); }
  int GetTaskType() const override { return CTaskTypes::TASK_COMPLEX_ON_FIRE; }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  static void ComputeFireDamage(CPed *pPed, CPedDamageResponse &damageResponse);
  // libGTASA's DWARF declares this (TaskBasic.h:2486); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  CTask *CreateSubTask(const int iSubTaskType) const;
};

class CTaskSimplePlayerOnFire : public CTaskSimple {
public:
  static const int ms_iOnFireTime;

private:
  CTaskTimer m_timer;
  bool m_bAddedDamageEvent;

public:
  CTaskSimplePlayerOnFire();
  ~CTaskSimplePlayerOnFire() override;
  CTask *Clone() const override { return new CTaskSimplePlayerOnFire(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_PLAYER_ON_FIRE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:2520); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleTogglePedThreatScanner : public CTaskSimple {
  bool m_bActivatedEverywhere;
  bool m_bActivatedInVehicle;
  bool m_bActivatedDuringScriptCommands;

public:
  CTaskSimpleTogglePedThreatScanner(const bool bActivatedEverywhere,
                                    const bool bActivatedInVehicle,
                                    const bool bActivatedDuringScriptCommands)
      : m_bActivatedEverywhere(bActivatedEverywhere),
        m_bActivatedInVehicle(bActivatedInVehicle),
        m_bActivatedDuringScriptCommands(bActivatedDuringScriptCommands) {}
  ~CTaskSimpleTogglePedThreatScanner() override {}
  CTask *Clone() const override {
    return new CTaskSimpleTogglePedThreatScanner(
        m_bActivatedEverywhere, m_bActivatedInVehicle,
        m_bActivatedDuringScriptCommands);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_TOGGLE_PED_THREAT_SCANNER;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
};

// Partial: Android defines the destructor (deleting m_pEvent) and Clone
// (m_pEvent->Clone()) inline, which need CEvent complete here
class CTaskSimpleTriggerEvent : public CTaskSimple {
  CEvent *m_pEvent;

public:
  CTaskSimpleTriggerEvent(CEvent *pEvent) : m_pEvent(pEvent) {}
  ~CTaskSimpleTriggerEvent() override;
  CTask *Clone() const override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_TRIGGER_EVENT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
};

class CTaskSimpleIKChain : public CTaskSimple {
protected:
  int32 m_time;
  int32 m_blendTime;
  IKChain_c *m_pIKChain;
  int16 m_slotID;
  int16 m_pivotBoneTag;
  int16 m_effectorBoneTag;
  RwV3d m_effectorVec;
  CEntity *m_pEntity;
  int32 m_offsetBoneTag;
  RwV3d m_offsetPos;
  float m_speed;
  bool8 m_nonNullEntity;
  float m_blend;
  int32 m_endTime;
  float m_targetBlend;
  int32 m_targetTime;
  int32 m_isBlendingOut;

public:
  CTaskSimpleIKChain() {}
  CTaskSimpleIKChain(const char *, int32, RwV3d, int32, CEntity *, int32, RwV3d,
                     float, int32, int32);
  ~CTaskSimpleIKChain() override;
  CTask *Clone() const override;
  int GetTaskType() const override { return CTaskTypes::TASK_SIMPLE_IK_CHAIN; }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  virtual bool8 CreateIKChain(CPed *pPed);
  void BlendOut(int32 blendOutTime);
  IKChain_c *GetIKChain();
};

class CTaskSimpleIKLookAt : public CTaskSimpleIKChain {
public:
  bool8 m_useTorso;
  int8 m_priority;
  CTaskSimpleIKLookAt(const char *, CEntity *, int32, int32, RwV3d, bool8,
                      float, int32, int32);
  ~CTaskSimpleIKLookAt() override;
  CTask *Clone() const override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_IK_LOOK_AT;
  }
  bool8 CreateIKChain(CPed *pPed) override;
  void UpdateLookAtInfo(const char *idString, CPed *pPed, CEntity *pEntity,
                        int32 time, int32 offsetBoneTag, RwV3d offsetPos,
                        bool8 useTorso, float speed, int32 blendTime,
                        int32 priority);
  CEntity *GetLookAtEntity();
  CVector GetLookAtOffset();
};

class CTaskSimpleIKPointArm : public CTaskSimpleIKChain {
  int32 m_armId;

public:
  CTaskSimpleIKPointArm(const char *, int32, CEntity *, int32, RwV3d, float,
                        int32);
  ~CTaskSimpleIKPointArm() override;
  CTask *Clone() const override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_IK_POINT_R_ARM;
  }
  bool8 CreateIKChain(CPed *pPed) override;
  void UpdatePointArmInfo(const char *idString, CEntity *pEntity,
                          int32 offsetBoneTag, RwV3d offsetPos, float speed,
                          int32 blendTime);
  CEntity *GetPointAtEntity();
};

class CTaskSimpleTriggerLookAt : public CTaskSimple {
  CEntity *m_pEntity;
  int32 m_time;
  int32 m_offsetBoneTag;
  RwV3d m_offsetPos;
  bool8 m_useTorso;
  float m_speed;
  int32 m_blendTime;
  bool8 m_nonNullEntity;
  int8 m_priority;

public:
  CTaskSimpleTriggerLookAt(CEntity *, int32, int32, RwV3d, bool8, float, int32,
                           int32);
  ~CTaskSimpleTriggerLookAt() override;
  CTask *Clone() const override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_TRIGGER_LOOK_AT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
};

class CTaskSimpleClearLookAt : public CTaskSimple {
public:
  CTaskSimpleClearLookAt();
  ~CTaskSimpleClearLookAt() override;
  CTask *Clone() const override { return new CTaskSimpleClearLookAt(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_CLEAR_LOOK_AT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:2856); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

// CTaskSimpleIKManager's slots, as IKChainManager_c uses them: the look-at,
// then one per pointing arm (armId 0 and 1) (Android's names, not the
// original's (unconfirmed))
#define IK_SLOT_LOOK_AT 0
#define IK_SLOT_POINT_ARM 1
#define IK_MANAGER_NUM_SLOTS                                                   \
  4 // real name unknown: CTaskSimpleIKManager's chain slots

class CTaskSimpleIKManager : public CTaskSimple {
  CTaskSimpleIKChain *m_pIKChainTasks[IK_MANAGER_NUM_SLOTS];
  bool8 m_aborting;

public:
  CTaskSimpleIKManager();
  ~CTaskSimpleIKManager() override;
  CTask *Clone() const override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_IK_MANAGER;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
  int32 AddIKChainTask(CTaskSimpleIKChain *pIKChainTask, int32 slotID);
  void RemoveIKChainTask(int32 slotID);
  void BlendOut(int32 slotID, int32 blendOutTime);
  bool8 IsSlotEmpty(int32 slotID);
  CTaskSimpleIKChain *GetTaskAtSlot(int32 slotID);
};

class CTaskComplexUseClosestFreeScriptedAttractor : public CTaskComplex {
protected:
  int m_iMoveState;

public:
  CTaskComplexUseClosestFreeScriptedAttractor(const bool);
  ~CTaskComplexUseClosestFreeScriptedAttractor() override;
  CTask *Clone() const override {
    return new CTaskComplexUseClosestFreeScriptedAttractor(false);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:2973); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  C2dEffect *ComputeClosestFreeScriptedEffect(const CPed &ped) const;
};

class CTaskComplexUseClosestFreeScriptedAttractorRun
    : public CTaskComplexUseClosestFreeScriptedAttractor {
public:
  CTaskComplexUseClosestFreeScriptedAttractorRun()
      : CTaskComplexUseClosestFreeScriptedAttractor(false) {
    m_iMoveState = PEDMOVE_RUN;
  }
  ~CTaskComplexUseClosestFreeScriptedAttractorRun() override {}
  CTask *Clone() const override {
    return new CTaskComplexUseClosestFreeScriptedAttractorRun();
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_RUN;
  }
};

class CTaskComplexUseClosestFreeScriptedAttractorSprint
    : public CTaskComplexUseClosestFreeScriptedAttractor {
public:
  CTaskComplexUseClosestFreeScriptedAttractorSprint()
      : CTaskComplexUseClosestFreeScriptedAttractor(false) {
    m_iMoveState = PEDMOVE_SPRINT;
  }
  ~CTaskComplexUseClosestFreeScriptedAttractorSprint() override {}
  CTask *Clone() const override {
    return new CTaskComplexUseClosestFreeScriptedAttractorSprint();
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_CLOSEST_FREE_SCRIPTED_ATTRACTOR_SPRINT;
  }
};

class CTaskComplexUseMobilePhone : public CTaskComplex {
  int m_iDuration;    // 0xc
  CTaskTimer m_timer; // 0x10
  bool m_bIsAborting; // 0x1c
  bool m_bQuit;       // 0x1d
public:
  CTaskComplexUseMobilePhone(const int);
  ~CTaskComplexUseMobilePhone() override;
  CTask *Clone() const override {
    return new CTaskComplexUseMobilePhone(m_iDuration);
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_MOBILE_PHONE;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  void Stop(CPed *pPed);
  // libGTASA's DWARF declares this (TaskBasic.h:3087); no libGTASA unit defines
  // it
  static CTask *CreateTask();
  void RemovePhoneModel(CPed *pPed);
};

class CTaskComplexUseGoggles : public CTaskComplex {
public:
  CTaskComplexUseGoggles();
  ~CTaskComplexUseGoggles() override;
  CTask *Clone() const override { return new CTaskComplexUseGoggles(); }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_GOGGLES;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:3135); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexInWater : public CTaskComplex {
public:
  CTaskComplexInWater();
  ~CTaskComplexInWater() override;
  CTask *Clone() const override { return new CTaskComplexInWater(); }
  int GetTaskType() const override { return CTaskTypes::TASK_COMPLEX_IN_WATER; }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:3167); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleSetCharDecisionMaker : public CTaskSimple {
  int m_iDM;

public:
  CTaskSimpleSetCharDecisionMaker(const int iDM) : m_iDM(iDM) {}
  // no destructor, where Android's declares an empty one: script10.cpp's copy
  // (46af10) is a bare jmp to ~CTaskSimple with no vtable store, which only the
  // implicit one gives (as FxEmitter_c's)
  CTask *Clone() const override {
    return new CTaskSimpleSetCharDecisionMaker(m_iDM);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_SET_CHAR_DECISION_MAKER;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return false;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:3208); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskComplexUseSequence : public CTaskComplex {
  int m_id;
  int m_iProgress1;
  int m_iProgress2;
  int m_iRepeatProgress;

public:
  CTaskComplexUseSequence(const int id);
  ~CTaskComplexUseSequence() override;
  CTask *Clone() const override {
    CTaskComplexUseSequence *p = new CTaskComplexUseSequence(m_id);
    p->m_iProgress1 = m_iProgress1;
    p->m_iProgress2 = m_iProgress2;
    return p;
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_SEQUENCE;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  int GetProgress1() const { return m_iProgress1; }
  int GetProgress2() const { return m_iProgress2; }
  void SetProgress(const int iProgress1, const int iProgress2) {
    m_iProgress1 = iProgress1;
    m_iProgress2 = iProgress2;
  }
  // libGTASA's DWARF declares this (TaskBasic.h:3255); no libGTASA unit defines
  // it
  int GetID() const;
};

class CTaskSimpleWaitUntilAreaCodesMatch : public CTaskSimpleStandStill {
protected:
  CPed *m_pTargetPed;

public:
  CTaskSimpleWaitUntilAreaCodesMatch(CPed *);
  ~CTaskSimpleWaitUntilAreaCodesMatch() override;
  CTask *Clone() const override {
    return new CTaskSimpleWaitUntilAreaCodesMatch(m_pTargetPed);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_WAIT_FOR_MATCHING_AREA_CODES;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override {
    return iPriority == ABORT_PRIORITY_IMMEDIATE;
  }
  bool ProcessPed(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:3307); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleWaitUntilLeaderAreaCodesMatch
    : public CTaskSimpleWaitUntilAreaCodesMatch {
  bool m_bGrabbedStartPos;
  CVector m_vStartPos;
  bool m_b;

public:
  CTaskSimpleWaitUntilLeaderAreaCodesMatch(CPed *pTargetPed)
      : CTaskSimpleWaitUntilAreaCodesMatch(pTargetPed) {
    m_bGrabbedStartPos = false;
    m_b = false;
  }
  ~CTaskSimpleWaitUntilLeaderAreaCodesMatch() override {}
  CTask *Clone() const override {
    return new CTaskSimpleWaitUntilLeaderAreaCodesMatch(m_pTargetPed);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_WAIT_FOR_MATCHING_LEADER_AREA_CODES;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  bool ProcessPed(CPed *pPed) override;
};

class CScriptedBrainTaskStoreEntry {
public:
  CPed *m_pPed;

private:
  [[maybe_unused]] char
      m_name[8]; // #4452: a scripted brain's name, as Android has it
public:
  CTask *m_pTask;
  CScriptedBrainTaskStoreEntry() : m_pPed(nullptr), m_pTask(nullptr) {}
  ~CScriptedBrainTaskStoreEntry() {}
};

class CScriptedBrainTaskStore {
public:
  // libGTASA's DWARF declares this (TaskBasic.h:3393); no libGTASA unit defines
  // it
  CScriptedBrainTaskStore();
  // the DWARF's anonymous enum (TaskBasic.h:3388)
  enum {
    MAX_SCRIPTED_BRAIN_STORE_SIZE = 48,
  };

private:
  static CScriptedBrainTaskStoreEntry ms_entries[MAX_SCRIPTED_BRAIN_STORE_SIZE];

public:
  static void Clear(CTask *pTask);
  static void Clear(CPed *pPed);
  static CTask *GetTask(const CPed *pPed);
  // libGTASA's DWARF declares this (TaskBasic.h:3402); no libGTASA unit defines
  // it
  static int CountTasks(SArray<CTask *> &);
  static CTask *SetTask(CPed *pPed, CTask *pTask);
};

// 0x1c bytes, as CTaskComplexUseAttractor::CreateFirstSubTask allocates it
class CTaskComplexUseScriptedBrain : public CTaskComplex {
  bool m_bIsAborting;
  char m_name[8]; // #4452: likewise
  CTask *m_pTaskBeingPerformed;

public:
  CTaskComplexUseScriptedBrain(const char *);
  ~CTaskComplexUseScriptedBrain() override;
  CTask *Clone() const override {
    return new CTaskComplexUseScriptedBrain(m_name);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_USE_SCRIPTED_BRAIN;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  // libGTASA's DWARF declares this (TaskBasic.h:3439); no libGTASA unit defines
  // it
  static CTask *CreateTask();
};

class CTaskSimpleFinishBrain : public CTaskSimpleNone {
public:
  CTaskSimpleFinishBrain() {}
  ~CTaskSimpleFinishBrain() override {}
  CTask *Clone() const override { return new CTaskSimpleFinishBrain(); }
  int GetTaskType() const override {
    return CTaskTypes::TASK_SIMPLE_FINISH_BRAIN;
  }
};
