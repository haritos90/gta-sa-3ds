// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimBlendAssociation.h"
#include "../Core/Accident.h"
#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "Task.h"
#include "TaskTypes.h"

class CFire;
class CHeli;
class CVehicle;

// the medics' tasks: CPR stops if the patient's health falls to
// GIVE_CPR_MIN_HEALTH or the medic loses GIVE_CPR_MAX_DAMAGE; the look at the
// injured ped (ms); the check for cars in the way within 5 units of the
// patient; the ambulance's cruise speed; the stand still at the end (ms). The
// wander's directions are TaskGoTo.h's WANDER_NUM_DIRS. Real names unknown:
// Android has the literals
#define GIVE_CPR_MIN_HEALTH 10.0f        // real name unknown
#define GIVE_CPR_MAX_DAMAGE 40.0f        // real name unknown
#define TREAT_ACCIDENT_LOOK_TIME 5000    // real name unknown
#define MEDIC_NEAR_TARGET_DIST_SQR 25.0f // real name unknown
#define MEDIC_CRUISE_SPEED 30.0f         // real name unknown
#define MEDIC_STAND_STILL_TIME 10000     // real name unknown
// CTaskComplexPresentIDToCop's hands up (ms). Real name unknown: Android has
// the literal
#define PRESENT_ID_HANDS_UP_TIME 3000 // real name unknown
// the fire truck's drive to the fire and its wander. Real names unknown:
// Android has the literals
#define FIRE_TRUCK_CRUISE_SPEED 30.0f  // real name unknown
#define FIRE_TRUCK_TARGET_RADIUS 25.0f // real name unknown
#define FIRE_TRUCK_WANDER_SPEED 10.0f  // real name unknown
// CTaskComplexUseSwatRope: the health below which a hit makes it let go, and
// its pause (ms). Real names unknown: Android has the literals
#define SWAT_ROPE_MIN_HEALTH 20.0f  // real name unknown
#define SWAT_ROPE_PAUSE_TIME 100000 // real name unknown
// CTaskComplexExtinguishFireOnFoot::FindNearestFire's range. Real name unknown:
// Android has the literal
#define EXTINGUISH_FIRE_ON_FOOT_RANGE 10.0f // real name unknown

class CTaskSimpleGiveCPR : public CTaskSimple {
  friend class CTaskComplexTreatAccident;

  uint8 m_bFirstTime : 1;
  uint8 m_bIsFinished : 1;
  CAccident *m_pAccident;
  CAnimBlendAssociation *m_pAnim;
  float m_nMedicInitialHealth;

public:
  virtual ~CTaskSimpleGiveCPR();
  virtual CTask *Clone() const { return new CTaskSimpleGiveCPR(m_pAccident); }
  virtual int GetTaskType() const { return CTaskTypes::TASK_SIMPLE_GIVE_CPR; }
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual bool ProcessPed(CPed *pPed);
  static void FinishGiveCPRAnimCB(CAnimBlendAssociation *pAnim, void *pData);

private:
  CTaskSimpleGiveCPR(CAccident *);
  void StartAnim(CPed *pPed);
  void ReviveDeadPed(CPed *pPed) const;
};

class CTaskComplexTreatAccident : public CTaskComplex {
  friend class CTaskComplexMedicTreatInjuredPed;

  CAccident *m_pAccident;

public:
  virtual ~CTaskComplexTreatAccident();
  virtual CTask *Clone() const {
    return new CTaskComplexTreatAccident(m_pAccident);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_TREAT_ACCIDENT;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  CTaskComplexTreatAccident(CAccident *);
  CTask *CreateSubTask(const int iSubTaskType, const CPed *pPed);
  float ComputeHeading(const CPed &ped) const;
};

class CTaskComplexMedicTreatInjuredPed : public CTaskComplex {
public:
  static const float ms_fDriveDist;
  static const float ms_fInjuredPedTargetRadius;
  static const float ms_fMaxTreatmentRadius;

private:
  CVehicle *m_pAmbulance; // 0x0c
  CPed *m_pColleague;     // 0x10
  bool m_bIsDriver;       // 0x14
  CAccident *m_pAccident; // 0x18
  CVector m_vTarget;      // 0x1c
  bool m_bLeftAmbulance;  // 0x28
public:
  CTaskComplexMedicTreatInjuredPed(CVehicle *, CPed *, const bool);
  virtual ~CTaskComplexMedicTreatInjuredPed();
  virtual CTask *Clone() const {
    return new CTaskComplexMedicTreatInjuredPed(m_pAmbulance, m_pColleague,
                                                m_bIsDriver);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_MEDIC_TREAT_INJURED_PED;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  CTask *CreateSubTask(const int iSubTaskType);
  void GetNearestAccident(const CVector &vPos);
  void GetNearestAccidentExceptThisOne(const CVector &vPos, CAccident *exclude);
  CTask *CreateDealWithNextAccidentTask(CPed *pMedicPed, CAccident *exclude);
  void CalcTargetPosWithOffset(CPed *pMedicPed, CPed *pInjuredPed);
};

class CTaskComplexPresentIDToCop : public CTaskComplex {
  CPed *m_pHassleCop;

public:
  CTaskComplexPresentIDToCop(CPed *);
  virtual ~CTaskComplexPresentIDToCop();
  virtual CTask *Clone() const {
    return new CTaskComplexPresentIDToCop(m_pHassleCop);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_PRESENT_ID_TO_COP;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  // libGTASA's DWARF declares this (TaskEmergencyServices.h:283); no libGTASA
  // unit defines it
  CPed *GetHassleCop() const;

private:
  CTask *CreateSubTask(const int iSubTaskType, const CPed *pPed) const;
  float ComputeTargetHeading(const CPed &ped) const;
};

class CTaskComplexDriveFireTruck : public CTaskComplex {
  CVehicle *m_pVehicle;  // 0x0c
  bool m_bIsDriver;      // 0x10
  CPed *m_pColleague;    // 0x14
  CFire *m_pNearestFire; // 0x18
public:
  CTaskComplexDriveFireTruck(CVehicle *, CPed *, const bool);
  virtual ~CTaskComplexDriveFireTruck();
  virtual CTask *Clone() const {
    return new CTaskComplexDriveFireTruck(m_pVehicle, m_pColleague,
                                          m_bIsDriver);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_DRIVE_FIRE_TRUCK;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
};

class CTaskComplexUseSwatRope : public CTaskComplex {
public:
  static const float ms_fJumpHeight;
  static const float ms_fRopeSpeed;
  static const float ms_fAbseilSpeed;
  static const float ms_fAbseilTurnSpeed;

private:
  s_native m_iRopeID;             // 0x0c
  float m_fPositionAlongRope;     // 0x10
  uint8 m_bAbseilingFromHeli : 1; // 0x14
  CHeli *m_pHeli;                 // 0x18
public:
  CTaskComplexUseSwatRope(const s_native);
  CTaskComplexUseSwatRope(const s_native, CHeli *);
  virtual ~CTaskComplexUseSwatRope();
  virtual CTask *Clone() const {
    if (m_bAbseilingFromHeli)
      return new CTaskComplexUseSwatRope(m_iRopeID, m_pHeli);
    else
      return new CTaskComplexUseSwatRope(m_iRopeID);
  }
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_USE_SWAT_ROPE;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  virtual bool IsInterruptable(const CPed *pPed) const { return false; }
  virtual bool AbortUrgently(CPed *pPed) { return false; }

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
};

class CTaskComplexUseWaterCannon : public CTaskComplex {
  CFire *m_pFire;

public:
  CTaskComplexUseWaterCannon(CFire *);
  virtual ~CTaskComplexUseWaterCannon();
  virtual CTask *Clone() const {
    return new CTaskComplexUseWaterCannon(m_pFire);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_USE_WATER_CANNON;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  bool ExtinguishFire(CPed *pPed);
};

class CTaskComplexExtinguishFireOnFoot : public CTaskComplex {
  CVector m_vFirePos;

public:
  CTaskComplexExtinguishFireOnFoot(const CVector &);
  virtual ~CTaskComplexExtinguishFireOnFoot();
  virtual CTask *Clone() const {
    return new CTaskComplexExtinguishFireOnFoot(m_vFirePos);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_EXTINGUISH_FIRE_ON_FOOT;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  // libGTASA's DWARF declares this (TaskEmergencyServices.h:449); no libGTASA
  // unit defines it
  static CTask *CreateTask();

private:
  CFire *FindNearestFire(CPed *pPed);
};
