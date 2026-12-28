#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "Task.h"
#include "TaskTimer.h"
#include "TaskTypes.h"

class CFire;
class CPed;

// CTaskComplexInvestigateDeadPed's look at the body and its turn towards it.
// Real names unknown: Android has the literals
#define INVESTIGATE_DEAD_PED_PAUSE_TIME                                        \
  1000 // real name unknown: the stand still and the look, in ms
#define INVESTIGATE_DEAD_PED_HEADING_RATE 0.5f      // real name unknown
#define INVESTIGATE_DEAD_PED_HEADING_TOLERANCE 0.2f // real name unknown
// CTaskComplexReactToGunAimedAt's and CTaskComplexWaitForBackup's times, in ms:
// the pause in a car before getting out, the hands up and the wander away; and
// WaitForBackup's burst at the aggressor. Real names unknown: Android has the
// literals
#define THREAT_RESPONSE_CAR_PAUSE_MIN 1000 // real name unknown
#define THREAT_RESPONSE_CAR_PAUSE_MAX 2000 // real name unknown
#define GUN_AIMED_AT_HANDS_UP_MIN 3000     // real name unknown
#define GUN_AIMED_AT_HANDS_UP_MAX 5000     // real name unknown
#define GUN_AIMED_AT_WANDER_TIME 10000     // real name unknown
#define WAIT_FOR_BACKUP_BURST_LENGTH 100   // real name unknown
#define WAIT_FOR_BACKUP_FIRE_PERIOD 2000   // real name unknown
// CTaskComplexExtinguishFires: how near the fire it goes, and how long it waits
// there without an extinguisher (ms). Real names unknown: Android has the
// literals
#define EXTINGUISH_FIRES_TARGET_RADIUS 1.5f // real name unknown
#define EXTINGUISH_FIRES_WAIT_TIME 2000     // real name unknown

class CTaskComplexInvestigateDeadPed : public CTaskComplex {
public:
  static const int ms_iMaxSeekTime;
  static const int ms_iMinLookTime;
  static const int ms_iMaxLookTime;

private:
  CPed *m_pDeadPed;
  CTaskTimer m_timer;
  CVector m_vTargetPos;
  float m_fTargetHeading;
  CVector m_vStartPos;
  int m_iLookTime;

public:
  CTaskComplexInvestigateDeadPed(CPed *pDeadPed);
  virtual ~CTaskComplexInvestigateDeadPed();
  virtual CTask *Clone() const {
    return new CTaskComplexInvestigateDeadPed(m_pDeadPed);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_INVESTIGATE_DEAD_PED;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  // libGTASA's DWARF declares this (TaskThreatResponse.h:43); no libGTASA unit
  // defines it
  static CTask *CreateTask();

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
  void ComputeTargetPos(CPed *pPed, CVector &vTargetPos);
};

class CTaskComplexReactToGunAimedAt : public CTaskComplex {
  CPed *m_pAggressorPed;
  CTaskTimer m_timer;

public:
  CTaskComplexReactToGunAimedAt(CPed *pAggressorPed);
  virtual ~CTaskComplexReactToGunAimedAt();
  virtual CTask *Clone() const {
    return new CTaskComplexReactToGunAimedAt(m_pAggressorPed);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_REACT_TO_GUN_AIMED_AT;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  // libGTASA's DWARF declares this (TaskThreatResponse.h:90); no libGTASA unit
  // defines it
  static CTask *CreateTask();

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
};

class CTaskComplexWaitForBackup : public CTaskComplex {
public:
  static const int ms_iTimer;

private:
  const float m_fWaitDistance;
  CPed *m_pAggressorPed;
  CPed *m_pBackupPed;
  CTaskTimer m_timer;

public:
  CTaskComplexWaitForBackup(CPed *pAggressorPed, CPed *pBackupPed,
                            const float fWaitDistance);
  virtual ~CTaskComplexWaitForBackup();
  virtual CTask *Clone() const {
    return new CTaskComplexWaitForBackup(m_pAggressorPed, m_pBackupPed,
                                         m_fWaitDistance);
  }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_WAIT_FOR_BACKUP;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
};

class CTaskComplexExtinguishFires : public CTaskComplex {
  CFire *m_pFire;

public:
  CTaskComplexExtinguishFires();
  virtual ~CTaskComplexExtinguishFires();
  virtual CTask *Clone() const { return new CTaskComplexExtinguishFires(); }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_COMPLEX_EXTINGUISH_FIRES;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
  // libGTASA's DWARF declares this (TaskThreatResponse.h:180); no libGTASA unit
  // defines it
  static CTask *CreateTask();

private:
  CFire *GetNearestFire(CPed *pPed) const;
};
