// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimManager.h"
#include "../Core/dma.h"
#include "Task.h"
#include "TaskGoTo.h"
#include "TaskTimer.h"
#include "TaskTypes.h"

// Choosing what an interior ped does: a house's odds (percent) of the bed and a
// chair (a gang member always takes a chair) and the sink's time range, the
// office's odds of a timed sit and its sit and stand time ranges, and the
// shop's wander target radius (its directions are TaskGoTo.h's
// WANDER_NUM_DIRS), scan range, the rolls (of 100) above which a shelf or the
// till is used, and the shelf glance's time. Times in ms. Real names unknown:
// Android has the literals
#define INTERIOR_HOUSE_BED_PROB 90              // real name unknown
#define INTERIOR_HOUSE_CHAIR_PROB 10            // real name unknown
#define INTERIOR_HOUSE_GANG_CHAIR_PROB 100      // real name unknown
#define INTERIOR_HOUSE_SINK_MIN_TIME 5000       // real name unknown
#define INTERIOR_HOUSE_SINK_MAX_TIME 30000      // real name unknown
#define INTERIOR_OFFICE_TIMED_SIT_PROB 20       // real name unknown
#define INTERIOR_OFFICE_SIT_MIN_TIME 5000       // real name unknown
#define INTERIOR_OFFICE_SIT_MAX_TIME 30000      // real name unknown
#define INTERIOR_OFFICE_STAND_MIN_TIME 5000     // real name unknown
#define INTERIOR_OFFICE_STAND_MAX_TIME 10000    // real name unknown
#define INTERIOR_SHOP_WANDER_TARGET_RADIUS 0.2f // real name unknown
#define INTERIOR_SHOP_SCAN_RANGE 2.0f           // real name unknown
#define INTERIOR_SHOP_SHELF_USE_ROLL 50         // real name unknown
#define INTERIOR_SHOP_TILL_USE_ROLL 80          // real name unknown
#define INTERIOR_SHOP_SHELF_LOOK_TIME 3000      // real name unknown

// Using an interior info: the walk's target radius, the stand-still times (ms)
// for a lounge spot (in effect forever) and an office stand, the get-up anims'
// speed, and the most a sitting or lying ped slides to its spot each frame
#define INTERIOR_GO_TO_INFO_TARGET_RADIUS 0.2f       // real name unknown
#define INTERIOR_USE_INFO_STAND_FOREVER_TIME 9999999 // real name unknown
#define INTERIOR_USE_INFO_OFFICE_STAND_TIME 5000     // real name unknown
#define INTERIOR_GET_UP_ANIM_SPEED 3.0f              // real name unknown
#define INTERIOR_SIT_ALIGN_MAX_STEP 0.02f            // real name unknown

// CTaskInteriorSitInChair's glances: the roll (of 1000) above which one starts,
// the range searched and its time range. CTaskInteriorSitAtDesk's rolls (of
// 100) above which it types, idles, reads, drinks or checks the time, and the
// loop anims' time ranges (ms): typing's, and the idle and bored loops'
#define INTERIOR_SIT_IN_CHAIR_LOOK_ROLL 980       // real name unknown
#define INTERIOR_SIT_IN_CHAIR_LOOK_RANGE 10.0f    // real name unknown
#define INTERIOR_SIT_IN_CHAIR_LOOK_MIN_TIME 10000 // real name unknown
#define INTERIOR_SIT_IN_CHAIR_LOOK_MAX_TIME 20000 // real name unknown
#define INTERIOR_DESK_TYPE_ROLL 40                // real name unknown
#define INTERIOR_DESK_IDLE_ROLL 10                // real name unknown
#define INTERIOR_DESK_READ_ROLL 60                // real name unknown
#define INTERIOR_DESK_DRINK_ROLL 35               // real name unknown
#define INTERIOR_DESK_WATCH_ROLL 10               // real name unknown
#define INTERIOR_DESK_TYPE_MIN_TIME 7000          // real name unknown
#define INTERIOR_DESK_TYPE_MAX_TIME 12000         // real name unknown
#define INTERIOR_DESK_SHORT_LOOP_MIN_TIME 2000    // real name unknown
#define INTERIOR_DESK_SHORT_LOOP_MAX_TIME 5000    // real name unknown

class CAnimBlendAssociation;
class CEvent;
class CPed;
class CTask;
class InteriorGroup_c;
struct InteriorInfo_t;
class Interior_c;

class CTaskInteriorBeInHouse : public CTaskComplex {
  InteriorGroup_c *m_pInteriorGroup;
  Interior_c *m_pCurrInterior;
  InteriorInfo_t *m_pCurrInteriorInfo;

public:
  CTaskInteriorBeInHouse(InteriorGroup_c *pInteriorGroup);
  virtual ~CTaskInteriorBeInHouse();
  virtual CTask *Clone() const;
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_BE_IN_HOUSE;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  void GetInfoForPedToUse(CPed *pPed, int32 *pTime);
};

class CTaskInteriorBeInOffice : public CTaskComplex {
  InteriorGroup_c *m_pInteriorGroup;
  Interior_c *m_pCurrInterior;
  InteriorInfo_t *m_pCurrInteriorInfo;

public:
  CTaskInteriorBeInOffice(InteriorGroup_c *pInteriorGroup);
  virtual ~CTaskInteriorBeInOffice();
  virtual CTask *Clone() const;
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_BE_IN_OFFICE;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);

private:
  void GetInfoForPedToUse(int32 *pTime);
};

class CTaskInteriorBeInShop : public CTaskComplexWander {
  InteriorGroup_c *m_pInteriorGroup;
  InteriorInfo_t *m_currInteriorInfo;
  bool8 m_scanForStuff;

public:
  CTaskInteriorBeInShop(InteriorGroup_c *pInteriorGroup);
  virtual ~CTaskInteriorBeInShop();
  virtual CTask *Clone() const;
  virtual int GetWanderType() const { return WANDER_TYPE_SHOP; }
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_BE_IN_SHOP;
  }
  virtual void ScanForStuff(CPed *pPed);
};

class CTaskInteriorShopKeeper : public CTaskComplex {
public:
  bool8 m_startServeAnim;

private:
  InteriorGroup_c *m_pInteriorGroup;
  bool8 m_isSetup;
  InteriorInfo_t *m_pInteriorInfo;
  Interior_c *m_pInterior;

public:
  CTaskInteriorShopKeeper(InteriorGroup_c *pInteriorGroup, bool8 isSetup);
  virtual ~CTaskInteriorShopKeeper();
  virtual CTask *Clone() const;
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_SHOPKEEPER;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
};

class CTaskInteriorGoToInfo : public CTaskComplex {
  InteriorInfo_t *m_pInteriorInfo;
  Interior_c *m_pInterior;
  bool8 m_doInstantly;

public:
  CTaskInteriorGoToInfo(InteriorInfo_t *pInteriorInfo, Interior_c *pInterior,
                        bool8 doInstantly);
  virtual ~CTaskInteriorGoToInfo();
  virtual CTask *Clone() const;
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_GOTO_INFO;
  }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
};

class CTaskInteriorUseInfo : public CTaskComplex {
  InteriorInfo_t *m_pInteriorInfo;
  Interior_c *m_pInterior;
  int32 m_duration;
  bool8 m_doInstantly;

public:
  CTaskInteriorUseInfo(InteriorInfo_t *pInteriorInfo, Interior_c *pInterior,
                       int32 duration, bool8 doInstantly);
  virtual ~CTaskInteriorUseInfo();
  virtual CTask *Clone() const;
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual int GetTaskType() const { return CTaskTypes::TASK_INTERIOR_USE_INFO; }
  virtual CTask *CreateNextSubTask(CPed *pPed);
  virtual CTask *CreateFirstSubTask(CPed *pPed);
  virtual CTask *ControlSubTask(CPed *pPed);
};

class CTaskInteriorSitInChair : public CTaskSimple {
  int32 m_duration;
  InteriorInfo_t *m_pInteriorInfo;
  bool8 m_doInstantly;
  CAnimBlendAssociation *m_pAnim;
  AnimationId m_prevAnimId;
  CTaskTimer m_taskTimer;
  bool8 m_updatePedPos;
  bool8 m_taskFinished;
  bool8 m_taskAborting;

public:
  CTaskInteriorSitInChair(int32 duration, InteriorInfo_t *pInteriorInfo,
                          bool8 doInstantly);
  virtual ~CTaskInteriorSitInChair();
  virtual CTask *Clone() const;
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_SIT_ON_CHAIR;
  }
  virtual bool ProcessPed(CPed *pPed);

private:
  static void FinishAnimCB(CAnimBlendAssociation *pAnim, void *pData);
};

class CTaskInteriorLieInBed : public CTaskSimple {
  int32 m_duration;
  InteriorInfo_t *m_pInteriorInfo;
  bool8 m_rightHandSide;
  bool8 m_doInstantly;
  CAnimBlendAssociation *m_pAnim;
  AnimationId m_prevAnimId;
  CTaskTimer m_taskTimer;
  bool8 m_updatePedPos;
  bool8 m_taskFinished;
  bool8 m_taskAborting;
  int32 m_animOffset;

public:
  CTaskInteriorLieInBed(int32 duration, InteriorInfo_t *pInteriorInfo,
                        bool8 rightHandSide, bool8 doInstantly);
  virtual ~CTaskInteriorLieInBed();
  virtual CTask *Clone() const;
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_LIE_IN_BED;
  }
  virtual bool ProcessPed(CPed *pPed);

private:
  static void FinishAnimCB(CAnimBlendAssociation *pAnim, void *pData);
};

class CTaskInteriorSitAtDesk : public CTaskSimple {
  int32 m_duration;
  InteriorInfo_t *m_pInteriorInfo;
  bool8 m_doInstantly;
  CAnimBlendAssociation *m_pAnim;
  AnimationId m_prevAnimId;
  CTaskTimer m_taskTimer;
  CTaskTimer m_animTimer;
  bool8 m_updatePedPos;
  bool8 m_taskFinished;
  bool8 m_taskAborting;

public:
  CTaskInteriorSitAtDesk(int32 duration, InteriorInfo_t *pInteriorInfo,
                         bool8 doInstantly);
  virtual ~CTaskInteriorSitAtDesk();
  virtual CTask *Clone() const;
  virtual bool MakeAbortable(CPed *pPed, const int iPriority,
                             const CEvent *pEvent);
  virtual int GetTaskType() const {
    return CTaskTypes::TASK_INTERIOR_SIT_AT_DESK;
  }
  virtual bool ProcessPed(CPed *pPed);

private:
  void StartRandomLoopAnim(CPed *pPed, float blendSpeed);
  void StartRandomOneOffAnim(CPed *pPed);
  static void FinishAnimCB(CAnimBlendAssociation *pAnim, void *pData);
};
