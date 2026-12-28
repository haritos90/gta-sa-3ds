#include "EventGroup.h"
#include "../Peds/Ped.h"
#include "../Peds/PedGroup.h"
#include "../Peds/PedIntelligence.h"
#include "../Task/Task.h"
#include "../Task/TaskTypes.h"
#include "EventTypes.h"
#include "Events.h"

CEventGroup::CEventGroup(CPed *pPed) : m_pPed(pPed), m_iNoOfEvents(0) {
  for (int i = 0; i < MAX_NUM_EVENTS; i++)
    m_events[i] = nullptr;
}

CEventGroup::~CEventGroup() { Flush(false); }

// Delete every event, but with bKeepJoinGroupScriptCommands keep the first
// script command that tells the ped to join a group (TASK_COMPLEX_BE_IN_GROUP),
// which ends up alone at slot 0
void CEventGroup::Flush(const bool bKeepJoinGroupScriptCommands) {
  CEvent *pEventToKeep = nullptr;
  if (bKeepJoinGroupScriptCommands) {
    int i;
    for (i = 0; i < m_iNoOfEvents; i++) {
      CEvent *pEvent = m_events[i];
      if (pEvent->GetEventType() == CEventTypes::EVENT_SCRIPT_COMMAND &&
          ((CEventScriptCommand *)pEvent)->GetTask() &&
          ((CEventScriptCommand *)pEvent)->GetTask()->GetTaskType() ==
              CTaskTypes::TASK_COMPLEX_BE_IN_GROUP) {
        pEventToKeep = m_events[i];
        m_events[i] = nullptr;
        break;
      }
    }
  }

  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *pEvent = m_events[i];
    if (pEvent) {
      delete pEvent;
      m_events[i] = nullptr;
    }
  }
  m_iNoOfEvents = 0;

  if (pEventToKeep) {
    m_events[0] = pEventToKeep;
    m_iNoOfEvents = 1;
  }
}

// Run the event's side effects on the ped (informing its group, respected
// friends and vehicle occupants, the look-at, the script record) when it
// affects the ped, then store a clone if the ped will respond to it and there's
// room. Without a ped (the global group) the event is always stored
CEvent *CEventGroup::Add(CEvent &rEvent, const bool bForcePersistence) {
  if (m_pPed) {
    bool bInformGroup = false;
    bool bAcceptEvent = true;
    bool bInformFrnds = false;
    bool bLookAt = false;
    if (rEvent.HasEditableResponse()) {
      CEventEditableResponse &rEventEditableResponse =
          (CEventEditableResponse &)rEvent;
      bInformGroup = rEventEditableResponse.ComputeResponseTaskOfType(
          m_pPed, CTaskTypes::TASK_SIMPLE_INFORM_GROUP);
      bInformFrnds = rEventEditableResponse.ComputeResponseTaskOfType(
          m_pPed, CTaskTypes::TASK_SIMPLE_INFORM_RESPECTED_FRIENDS);
      bLookAt = rEventEditableResponse.ComputeResponseTaskOfType(
          m_pPed, CTaskTypes::TASK_SIMPLE_LOOK_AT_ENTITY_OR_COORD);
      rEventEditableResponse.ComputeResponseTaskType(m_pPed, false);
      if (!rEventEditableResponse.WillRespond() &&
          !(rEvent.GetEventType() == CEventTypes::EVENT_DAMAGE &&
            rEventEditableResponse.m_bWitnessedFirstHand))
        bAcceptEvent = false;
    }
    if (!rEvent.AffectsPed(m_pPed))
      return nullptr;
    if (rEvent.HasEditableResponse()) {
      CEventEditableResponse &rEventEditableResponse =
          (CEventEditableResponse &)rEvent;
      if (bInformGroup)
        rEventEditableResponse.InformGroup(m_pPed);
      if (bInformFrnds &&
          !(rEvent.GetEventType() == CEventTypes::EVENT_DAMAGE &&
            ((CEventDamage &)rEvent).GetIsStealthMode()))
        rEventEditableResponse.InformRespectedFriends(m_pPed);
      if (bLookAt)
        rEventEditableResponse.TriggerLookAt(m_pPed);
      rEventEditableResponse.InformVehicleOccupants(m_pPed);
    }
    m_pPed->GetPedIntelligence()->RecordEventForScript(
        rEvent.GetEventType(), rEvent.GetEventPriority());
    if (!bAcceptEvent)
      return nullptr;
  }
  if (m_iNoOfEvents < MAX_NUM_EVENTS) {
    CEvent *pClone = rEvent.Clone();
    pClone->ForcePersistence(bForcePersistence);
    if (m_pPed)
      pClone->ReportCriminalEvent(m_pPed);
    m_events[m_iNoOfEvents] = pClone;
    m_iNoOfEvents++;
    return pClone;
  }
  return nullptr;
}

// Leaves a NULL hole in m_events (m_iNoOfEvents is unchanged); Reorganise packs
// the list again
void CEventGroup::Remove(CEvent *pEvent) {
  if (pEvent == nullptr) {
    return;
  }

  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (m_events[i] == pEvent) {
      m_events[i] = nullptr;
      delete pEvent;
      return;
    }
  }
}

bool CEventGroup::HasEventOfType(const CEvent *pEvent) const {
  if (!pEvent)
    return true;
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (pEvent->GetEventType() == m_events[i]->GetEventType())
      return true;
  }
  return false;
}

CEvent *CEventGroup::GetEventOfType(const int iEventType) const {
  CEvent *p = nullptr;
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (iEventType == m_events[i]->GetEventType()) {
      p = m_events[i];
      break;
    }
  }
  return p;
}

bool CEventGroup::HasEvent(const CEvent *pEvent) const {
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (m_events[i] == pEvent)
      return true;
  }
  return false;
}

void CEventGroup::TickEvents() {
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *p = m_events[i];
    p->Tick();
  }
}

void CEventGroup::Reorganise() {
  int i;
  int iNoOfEvents = 0;
  CEvent *events[MAX_NUM_EVENTS];
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (m_events[i]) {
      events[iNoOfEvents++] = m_events[i];
      m_events[i] = nullptr;
    }
  }
  m_iNoOfEvents = iNoOfEvents;
  for (i = 0; i < m_iNoOfEvents; i++)
    m_events[i] = events[i];
}

void CEventGroup::RemoveInvalidEvents(bool bEverythingButScriptEvents) {
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *pEvent = m_events[i];
    if (pEvent) {
      if (!pEvent->IsValid(m_pPed) ||
          (bEverythingButScriptEvents &&
           pEvent->GetEventType() != CEventTypes::EVENT_SCRIPT_COMMAND)) {
        delete pEvent;
        m_events[i] = nullptr;
      }
    }
  }
}

// On equal priorities the later event wins, except that a script command has to
// be strictly higher to take over
CEvent *CEventGroup::GetHighestPriorityEvent() const {
  CEvent *pHighestPriorityEvent = nullptr;
  int iHighestPriority = -1;
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *pEvent = m_events[i];
    const int iPriority = pEvent->GetEventPriority();
    if (pEvent->GetEventType() == CEventTypes::EVENT_SCRIPT_COMMAND) {
      if (iPriority > iHighestPriority) {
        if (m_events[i]->AffectsPed(m_pPed)) {
          iHighestPriority = iPriority;
          pHighestPriorityEvent = pEvent;
        }
      }
    } else {
      if (iPriority >= iHighestPriority) {
        if (m_events[i]->AffectsPed(m_pPed)) {
          iHighestPriority = iPriority;
          pHighestPriorityEvent = pEvent;
        }
      }
    }
  }
  return pHighestPriorityEvent;
}

bool CEventGroup::HasScriptCommandOfTaskType(const int iTaskType) const {
  bool b = false;
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    if (m_events[i] &&
        m_events[i]->GetEventType() == CEventTypes::EVENT_SCRIPT_COMMAND) {
      CEventScriptCommand *p = (CEventScriptCommand *)m_events[i];
      if (p->GetTask() && p->GetTask()->GetTaskType() == iTaskType) {
        b = true;
        break;
      }
    }
  }
  return b;
}

CEventGlobalGroup *GetEventGlobalGroup() {
  static CEventGlobalGroup *pEventGlobalGroup = nullptr;
  if (!pEventGlobalGroup)
    pEventGlobalGroup = new CEventGlobalGroup;
  return pEventGlobalGroup;
}

CEventGlobalGroup::CEventGlobalGroup() : CEventGroup(nullptr) {}

CEventGlobalGroup::~CEventGlobalGroup() {}

void CEventGlobalGroup::AddEventsToPed(CPed *pPed) {
  CPedIntelligence *pPedIntelligence = pPed->GetPedIntelligence();
  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *pEvent = m_events[i];
    CEvent *pClone = pEvent->Clone();
    pPedIntelligence->AddEvent(*pClone, false);
    delete pClone;
  }
}

void CEventGlobalGroup::AddEventsToGroup(CPedGroup *pPedGroup) {
  CPedGroupIntelligence *pGroupIntelligence = pPedGroup->GetGroupIntelligence();

  int i;
  for (i = 0; i < m_iNoOfEvents; i++) {
    CEvent *pEvent = m_events[i];
    CEvent *pClone = pEvent->Clone();
    pGroupIntelligence->AddEvent(*pClone);
    delete pClone;
  }
}

float CEventGlobalGroup::GetSoundLevel(CEntity *pCause, CVector &vecPos) {
  float fNoiseTotal = 0.0f;
  float fEventNoise = 0.0f; // libGTASA's location list holds 0 from the
                            // prologue (+0xe), as fNoiseTotal's
  for (int i = 0; i < m_iNoOfEvents; i++) {
    if (m_events[i]->GetSourceEntity() == pCause || !pCause) {
      fEventNoise = m_events[i]->GetSoundLevel(pCause, vecPos);
      if (fEventNoise > 0.0f)
        fNoiseTotal +=
            CEvent::CalcSoundLevelIncrement(fNoiseTotal, fEventNoise);
    }
  }
  return fNoiseTotal;
}
