#pragma once

#include "../../Core/dma.h"
#include "../TaskTimer.h"
#include <stddef.h>

class CPed;
class CPedGroup;
class CPedGroupIntelligence;
class CTaskAllocator;

// The allocators' tuning. Real names unknown: Android has the literals. The
// cover search's radius around the target; the look-about time range after a
// kill; how often the kill-threats allocators reallocate; the drive-by's abort
// range and frequency (percent)
#define TASK_ALLOCATOR_COVER_SEARCH_RADIUS 30.0f     // real name unknown
#define TASK_ALLOCATOR_LOOK_ABOUT_MIN_TIME 1000      // real name unknown
#define TASK_ALLOCATOR_LOOK_ABOUT_MAX_TIME 2000      // real name unknown
#define TASK_ALLOCATOR_KILL_THREATS_UPDATE_TIME 5000 // real name unknown
#define TASK_ALLOCATOR_DRIVEBY_ABORT_RANGE 60.0f     // real name unknown
#define TASK_ALLOCATOR_DRIVEBY_FREQUENCY 90          // real name unknown

class CTaskAllocatorTypes {
public:
  CTaskAllocatorTypes();
  ~CTaskAllocatorTypes();
  enum eTaskAllocatorType {
    NONE,
    ATTACK,
    RETREAT,
    COVER_SEEK,
    KILL_ON_FOOT,
    KILL_ON_FOOT_USING_COVER,
    PLAYER_COMMAND_ATTACK,
    PLAYER_COMMAND_RETREAT,
    ADVANCE_IN_FORMATION,
    KILL_THREATS_BASIC,
    KILL_THREATS_BASIC_RANDOM_GROUP,
    KILL_THREATS_DRIVEBY,
  };
};

class CTaskAllocator {
public:
  CTaskAllocator();
  virtual ~CTaskAllocator() {}
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  virtual void AllocateTasks(CPedGroupIntelligence *) = 0;
  virtual CTaskAllocator *
  ProcessGroup(CPedGroupIntelligence *pGroupIntelligence) {
    return nullptr;
  }
  virtual bool IsFinished(CPedGroupIntelligence *pGroupIntelligence);
  virtual void Abort() {}
  virtual int GetType() const = 0;
};

// (RV) After the class, its copy comes after ProcessGroup's (69bb60) as in the
// original (in the class, first). libGTASA only declares it (:45), with no
// record of its body anywhere, so mobile can't tell this from Android's
// in-class body
inline CTaskAllocator::CTaskAllocator() {}

class CTaskAllocatorKillOnFoot : public CTaskAllocator {
protected:
  CPed *m_pTarget;
  int m_GroupTargetID;

public:
  CTaskAllocatorKillOnFoot(CPed *, int);
  ~CTaskAllocatorKillOnFoot() override;
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override { return CTaskAllocatorTypes::KILL_ON_FOOT; }
};

class CTaskAllocatorAttack : public CTaskAllocator {
protected:
  CPed *m_pTarget;
  Int32 m_GroupTargetID;
  CPed *m_pOriginator;
  CTaskTimer m_NextUpdateTimer;

public:
  CTaskAllocatorAttack(CPed *, int, CPed *);
  ~CTaskAllocatorAttack() override;
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override { return CTaskAllocatorTypes::ATTACK; }
  CPed *GetTarget() { return m_pTarget; }
  CTaskAllocator *
  ProcessGroup(CPedGroupIntelligence *pGroupIntelligence) override;

private:
  Bool TargetIsArmed();
};

class CTaskAllocatorRetreat : public CTaskAllocator {
public:
  CTaskAllocatorRetreat() {}
  ~CTaskAllocatorRetreat() override {}
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override { return CTaskAllocatorTypes::RETREAT; }
};

class CTaskAllocatorPlayerCommandAttack : public CTaskAllocatorAttack {
public:
  Int32 m_PedTypeToAttack;
  CTaskAllocatorPlayerCommandAttack(CPed *, Int32, Int32);
  ~CTaskAllocatorPlayerCommandAttack() override {}
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override {
    return CTaskAllocatorTypes::PLAYER_COMMAND_ATTACK;
  }
  CTaskAllocator *
  ProcessGroup(CPedGroupIntelligence *pGroupIntelligence) override;
  Int32 GetPedTypeToAttack() { return m_PedTypeToAttack; }
};

class CTaskAllocatorPlayerCommandRetreat : public CTaskAllocatorRetreat {
public:
  CTaskAllocatorPlayerCommandRetreat() {}
  ~CTaskAllocatorPlayerCommandRetreat() override {}
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override {
    return CTaskAllocatorTypes::PLAYER_COMMAND_RETREAT;
  }
};

class CTaskAllocatorKillThreatsBasic : public CTaskAllocator {
protected:
  CPed *m_pThreatPed;
  CTaskTimer m_timer;

public:
  CTaskAllocatorKillThreatsBasic(CPed *);
  ~CTaskAllocatorKillThreatsBasic() override;
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  CTaskAllocator *
  ProcessGroup(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override {
    return CTaskAllocatorTypes::KILL_THREATS_BASIC;
  }
  static void ComputeClosestPeds(CPedGroup &group, CPedGroup &otherGroup,
                                 CPed **ppClosestPeds);
};

class CTaskAllocatorKillThreatsBasicRandomGroup
    : public CTaskAllocatorKillThreatsBasic {
public:
  CTaskAllocatorKillThreatsBasicRandomGroup(CPed *pThreatPed)
      : CTaskAllocatorKillThreatsBasic(pThreatPed) {}
  ~CTaskAllocatorKillThreatsBasicRandomGroup() override {}
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override {
    return CTaskAllocatorTypes::KILL_THREATS_BASIC_RANDOM_GROUP;
  }
};

class CTaskAllocatorKillThreatsDriveby : public CTaskAllocator {
  CPed *m_pThreatPed;
  CTaskTimer m_timer;

public:
  CTaskAllocatorKillThreatsDriveby(CPed *);
  ~CTaskAllocatorKillThreatsDriveby() override;
  void AllocateTasks(CPedGroupIntelligence *pGroupIntelligence) override;
  CTaskAllocator *
  ProcessGroup(CPedGroupIntelligence *pGroupIntelligence) override;
  int GetType() const override {
    return CTaskAllocatorTypes::KILL_THREATS_DRIVEBY;
  }

private:
  static void ComputeClosestPeds(CPedGroup &, CPedGroup &, CPed **);
};
