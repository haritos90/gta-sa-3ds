// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/Entity.h"
#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "Task.h"
#include "TaskGoTo.h"
#include "TaskTimer.h"
#include "TaskTypes.h"

class CEntity;
class CEvent;
class CObject;
class CPed;
class CTask;
class CVector;
class CVehicle;

class CTaskComplexWanderFlee : public CTaskComplexWander {
public:
  CTaskComplexWanderFlee(const int iMoveState, const UINT8 iDir);
  ~CTaskComplexWanderFlee() override;
  CTask *Clone() const override {
    return new CTaskComplexWanderFlee(m_iMoveState, m_iDir);
  }
  int GetWanderType() const override { return WANDER_TYPE_FLEE; }
  void ScanForStuff(CPed *pPed) override {}
  CTask *ControlSubTask(CPed *pPed) override;
};

// the fleeing tasks' looks: a 5 in 100 chance of looking back at the point fled
// from, for 2 s, and the look at an entity fled from (ms). Real names unknown:
// Android has the literals
#define FLEE_LOOK_BACK_CHANCE 5    // real name unknown
#define FLEE_LOOK_BACK_TIME 2000   // real name unknown
#define FLEE_ENTITY_LOOK_TIME 3000 // real name unknown
// CTaskComplexFleeShooting's and CTaskComplexFleeAnyMeans' burst, car cruise
// speed and the margin past a car to steal's bounding radius (the wander
// directions are TaskGoTo.h's WANDER_NUM_DIRS). Real names unknown: Android has
// the literals
#define FLEE_SHOOTING_BURST_LENGTH 3       // real name unknown
#define FLEE_CAR_CRUISE_SPEED 40.0f        // real name unknown
#define FLEE_STEAL_CAR_TARGET_MARGIN 0.35f // real name unknown

class CTaskComplexFleePoint : public CTaskComplex {
public:
  static const float ms_fSafeDistance;
  static const int ms_iFleeTime;
  static const float ms_fThetaRange;
  static const float ms_fMinDist;
  static const float ms_fMaxDist;
  static const int ms_iRecoveryTime;

private:
  CVector m_vFleePos;
  CVector m_vTargetPoint;
  int m_iFleeTime;
  CTaskTimer m_timer;
  float m_fSafeDistance;
  bool m_bScream;
  bool m_bNewFleePoint;

public:
  CTaskComplexFleePoint(const CVector &vFleePos, const bool bScream,
                        const float fSafeDistance, const int iFleeTime);
  ~CTaskComplexFleePoint() override;
  CTask *Clone() const override {
    return new CTaskComplexFleePoint(m_vFleePos, m_bScream, m_fSafeDistance,
                                     m_iFleeTime);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_FLEE_POINT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  void SetFleePosition(const CVector &vFleePos, const float fSafeDistance,
                       const bool bScream);

private:
  void ComputeTargetPoint(const CPed *pPed);
  CTask *CreateSubTask(const int iSubTaskType);
};

class CTaskComplexFleeEntity : public CTaskComplex {
public:
  static const float ms_fSafeDistance;
  static const int ms_iFleeTime;
  static const int ms_iEntityPosCheckPeriod;
  static const float ms_fEntityPosChangeThreshold;

private:
  CEntity *m_pFleeEntity;
  CVector m_vFleePos;
  int m_iFleeTime;
  CTaskTimer m_timer;
  float m_fSafeDistance;
  bool m_bScream;
  int m_iEntityPosCheckPeriod;
  float m_fEntityPosChangeThreshold;

public:
  CTaskComplexFleeEntity(CEntity *pFleeEntity, const bool bScream,
                         const float fSafeDistance, const int iFleeTime,
                         const int iEntityPosCheckPeriod,
                         const float fEntityPosChangeThreshold);
  ~CTaskComplexFleeEntity() override;
  CTask *Clone() const override {
    return new CTaskComplexFleeEntity(m_pFleeEntity, m_bScream, m_fSafeDistance,
                                      m_iFleeTime, m_iEntityPosCheckPeriod,
                                      m_fEntityPosChangeThreshold);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_FLEE_ENTITY;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  const CEntity *GetFleeEntity() const { return m_pFleeEntity; }

private:
  CTask *CreateSubTask(const int iSubTaskType);
};

class CTaskComplexSmartFleePoint : public CTaskComplex {
public:
  static const float ms_fSafeDistance;
  static const int ms_iFleeTime;
  static const int ms_iRecoveryTime;

private:
  CVector m_vStartPos;
  CVector m_vFleePos;
  bool m_bScream;
  int m_iFleeTime;
  float m_fSafeDistance;
  int m_iMoveState;
  CTaskTimer m_timer;
  UINT8 m_iFleeDir;
  bool m_bNewFleePoint;

public:
  CTaskComplexSmartFleePoint(const CVector &vFleePos, const bool bScream,
                             const float fSafeDistance, const int iFleeTime);
  ~CTaskComplexSmartFleePoint() override;
  CTask *Clone() const override {
    return new CTaskComplexSmartFleePoint(m_vFleePos, m_bScream,
                                          m_fSafeDistance, m_iFleeTime);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_SMART_FLEE_POINT;
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  void SetFleePosition(const CVector &vFleePos, const float fSafeDistance,
                       const bool bScream);
  void SetMoveState(const int iMoveState) { m_iMoveState = iMoveState; }

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed);
  UINT8 ComputeFleeDir(CPed *pPed) const;
  void SetDefaultTaskWanderDir(CPed *pPed) const;
};

class CTaskComplexSmartFleeEntity : public CTaskComplex {
public:
  static const float ms_fSafeDistance;
  static const int ms_iFleeTime;
  static const int ms_iEntityPosCheckPeriod;
  static const float ms_fEntityPosChangeThreshold;

protected:
  CEntity *m_pFleeEntity;
  CVector m_vFleePos;
  int m_iFleeTime;
  float m_fSafeDistance;
  bool m_bScream;
  int m_iEntityPosCheckPeriod;
  float m_fEntityPosChangeThreshold;
  int m_iMoveState;

private:
  CTaskTimer m_timer;

public:
  CTaskComplexSmartFleeEntity(CEntity *pFleeEntity, const bool bScream,
                              const float fSafeDistance, const int iFleeTime,
                              const int iEntityPosCheckPeriod,
                              const float fEntityPosChangeThreshold);
  ~CTaskComplexSmartFleeEntity() override;
  CTask *Clone() const override {
    CTaskComplexSmartFleeEntity *p = new CTaskComplexSmartFleeEntity(
        m_pFleeEntity, m_bScream, m_fSafeDistance, m_iFleeTime,
        m_iEntityPosCheckPeriod, m_fEntityPosChangeThreshold);
    p->SetMoveState(m_iMoveState);
    return p;
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_SMART_FLEE_ENTITY;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
  const CEntity *GetFleeEntity() const { return m_pFleeEntity; }
  void SetMoveState(const int iMoveState) { m_iMoveState = iMoveState; }

protected:
  CTask *CreateSubTask(const int iSubTaskType);
};

class CTaskComplexFleeShooting : public CTaskComplexSmartFleeEntity {
public:
  static const int ms_iShootTime;
  static const int ms_iShootRecoverTime;

private:
  int m_iShootTime;
  int m_iShootRecoverTime;
  CTaskTimer m_gunTimer;

public:
  CTaskComplexFleeShooting(CEntity *pFleeEntity, const bool bScream,
                           const float fSafeDistance, const int iFleeTime,
                           const int iShootTime, const int iShootRecoverTime,
                           const int iEntityPosCheckPeriod,
                           const float fEntityPosChangeThreshold);
  ~CTaskComplexFleeShooting() override;
  CTask *Clone() const override {
    return new CTaskComplexFleeShooting(
        m_pFleeEntity, m_bScream, m_fSafeDistance, m_iFleeTime, m_iShootTime,
        m_iShootRecoverTime, m_iEntityPosCheckPeriod,
        m_fEntityPosChangeThreshold);
  }
  bool MakeAbortable(CPed *pPed, const int iPriority,
                     const CEvent *pEvent) override;
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_FLEE_SHOOTING;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;
};

class CTaskComplexFleeAnyMeans : public CTaskComplexSmartFleeEntity {
public:
  static const int ms_iShootTime;
  static const int ms_iShootRecoverTime;
  static const float ms_fStealCarDist;

private:
  bool m_bAttackWhileFleeing;
  int m_iShootTime;
  int m_iShootRecoverTime;
  float m_fStealCarDist;
  CVehicle *m_pStealVehicle;

public:
  CTaskComplexFleeAnyMeans(
      CEntity *pFleeEntity, const bool bAttackWhileFleeing,
      const float fSafeDistance, const int iFleeTime, const int iShootTime,
      const int iShootRecoverTime, const float fStealCarDist,
      const int iEntityPosCheckPeriod,
      const float fEntityPosChangeThreshold =
          CTaskComplexSmartFleeEntity::ms_fEntityPosChangeThreshold);
  ~CTaskComplexFleeAnyMeans() override;
  CTask *Clone() const override {
    return new CTaskComplexFleeAnyMeans(
        m_pFleeEntity, m_bAttackWhileFleeing, m_fSafeDistance, m_iFleeTime,
        m_iShootTime, m_iShootRecoverTime, m_fStealCarDist,
        m_iEntityPosCheckPeriod, m_fEntityPosChangeThreshold);
  }
  int GetTaskType() const override {
    return CTaskTypes::TASK_COMPLEX_FLEE_ANY_MEANS;
  }
  CTask *CreateNextSubTask(CPed *pPed) override;
  CTask *CreateFirstSubTask(CPed *pPed) override;
  CTask *ControlSubTask(CPed *pPed) override;

private:
  CTask *CreateSubTask(const int iSubTaskType, CPed *pPed) const;
};
