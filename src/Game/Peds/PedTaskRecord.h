// Partial: declarations are added as decompiled units need them.
#pragma once

#include <stddef.h>

class CEventScriptCommand;
class CPed;
class CTask;

class CPedScriptedTaskRecordData {
public:
  // where the task is (CPedScriptedTaskRecord::Process): its event is still
  // queued, it's the active task, it's waiting in another primary slot, none (a
  // free record), a group's task, a scripted brain's task, secondary (the
  // DWARF's anonymous enum, PedTaskRecord.h:16)
  enum {
    EVENT_STAGE,
    ACTIVE_TASK_STAGE,
    DORMANT_TASK_STAGE,
    VACANT_STAGE,
    GROUP_TASK_STAGE,
    ATTRACTOR_SCRIPT_TASK_STAGE,
    SECONDARY_TASK_STAGE,
    MAX_NUM_STAGES,
  };
  int m_iCommandType;
  const CEventScriptCommand *m_pEvent;
  const CTask *m_pTask;
  CPed *m_pPed;
  int m_iStage;
  CPedScriptedTaskRecordData();
  // inline: the array's destructor call compiles to nothing and there's no
  // out-of-line copy
  ~CPedScriptedTaskRecordData() {}
  bool IsVacant() const {
    return m_pEvent == nullptr && m_pTask == nullptr && m_pPed == nullptr;
  }
  void Flush();
  void Set(CPed *pPed, const int iCommandType,
           const CEventScriptCommand *pEvent);
  void Set(CPed *pPed, const int iCommandType, const CTask *pTask);
  void SetAsAttractorScriptTask(CPed *pPed, const int iCommandType,
                                const CTask *pTask);
  void SetAsGroupTask(CPed *pPed, const int iCommandType, const CTask *pTask);
  void AssociateWithEvent(CEventScriptCommand *p);
  void AssociateWithTask(CTask *p);
};

class CPedScriptedTaskRecord {
public:
  // libGTASA's DWARF declares this (PedTaskRecord.h:67); no libGTASA unit
  // defines it
  CPedScriptedTaskRecord();
  // the DWARF's anonymous enum (PedTaskRecord.h:62)
  enum { MAX_NUM_SCRIPTED_TASKS = 128 };
  static CPedScriptedTaskRecordData ms_scriptedTasks[MAX_NUM_SCRIPTED_TASKS];
  static int GetVacantSlot();
  static void Process();
  static int GetStatus(const CPed *pPed, const int iCommandType);
  static int GetStatus(const CPed *pPed);
  static CPedScriptedTaskRecordData *
  GetRecordAssociatedWithEvent(CEventScriptCommand *p);
  static CPedScriptedTaskRecordData *GetRecordAssociatedWithTask(CTask *p);
  static void Save();
  static void Load();
};
