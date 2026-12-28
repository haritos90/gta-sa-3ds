#pragma once

#include <stddef.h>

template <class T> class SArray;
#include "../Task/TaskTimer.h"
#include "../Weapons/WeaponInfo.h"

class CEntity;
class CEvent;
class CEventDamage;
class CPed;
class CTask;
class CTaskSimple;

class CEventHandlerHistory {
  CTask *m_pAbortedTask;
  CEvent *m_pCurrentEventActive;
  CEvent *m_pCurrentEventPassive;
  CEvent *m_pStoredEventActive;
  CTaskTimer m_storeTimer;

public:
  CEventHandlerHistory()
      : m_pAbortedTask(nullptr), m_pCurrentEventActive(nullptr),
        m_pCurrentEventPassive(nullptr), m_pStoredEventActive(nullptr) {}
  ~CEventHandlerHistory();
  void Flush();
  CTask *GetAbortedTask() const { return m_pAbortedTask; }
  void RecordAbortedTask(CTask *pAbortedTask) { m_pAbortedTask = pAbortedTask; }
  CEvent *GetCurrentEventActive() const;
  CEvent *GetCurrentEventPassive() const;
  void RecordCurrentEvent(CPed *pPed, const CEvent &rCurrentEvent);
  void ClearAllEvents();
  void ClearTempEvent();
  void ClearNonTempEvent();
  int GetCurrentEventPriority() const;
  CEvent *GetCurrentEvent() const;
  CEvent *GetStoredActiveEvent() const;
  bool IsRespondingToEvent(const int iEventType) const;
  void TickStoredEvent(CPed *pPed);
  int CountEvents() const;
  bool TakesPriorityOverCurrentEvent(const CEvent &newEvent);
#ifdef PLATFORM_3DS
  bool IsEmpty() const {
    return !m_pAbortedTask && !m_pCurrentEventActive &&
           !m_pCurrentEventPassive && !m_pStoredEventActive;
  }
#endif
private:
  void StoreActiveEvent();
};

class CEventHandler {
  CPed *m_pPed;
  CEventHandlerHistory m_history;
  CTask *m_pTaskPhysResponse;
  CTask *m_pTaskEventResponse;
  CTaskSimple *m_pTaskSecondaryAim;
  CTaskSimple *m_pTaskSecondarySay;
  CTaskSimple *m_pTaskSecondaryPartialAnim;

public:
  CEventHandler(CPed *);
  ~CEventHandler();
  int GetCurrentEventType() const;
  CEvent *GetCurrentEvent() const { return m_history.GetCurrentEvent(); }
  void Flush();
  void FlushImmediately();
  void HandleEvents();
  static CTask *ComputeEventResponseTask(const CPed &ped, const CEvent &rEvent);
  bool IsRespondingToEvent(const int iEventType) const {
    return m_history.IsRespondingToEvent(iEventType);
  }
  static bool IsTemporaryEvent(const CEvent &event);
  void ResetResponse() {
    m_pTaskPhysResponse = nullptr;
    m_pTaskEventResponse = nullptr;
    m_pTaskSecondaryAim = nullptr;
    m_pTaskSecondarySay = nullptr;
    m_pTaskSecondaryPartialAnim = nullptr;
  }
  void ResetHistory() { m_history.ClearAllEvents(); }
  int CountTasks(SArray<CTask *> &) const;
  int CountEvents() const;

private:
  void ComputeEventResponseTask(CEvent *pEvent,
                                CTask *pAbortedTaskEventResponse);
  void ComputeDraggedOutCarResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputeVehicleCollisionResponse(CEvent *pEvent, CTask *pTaskActive,
                                       CTask *pTaskActiveSimplest);
  void ComputePedCollisionWithPedResponse(CEvent *pEvent, CTask *pTaskActive,
                                          CTask *pTaskActiveSimplest);
  void ComputePedCollisionWithPlayerResponse(CEvent *pEvent, CTask *pTaskActive,
                                             CTask *pTaskActiveSimplest);
  void ComputePlayerCollisionWithPedResponse(CEvent *pEvent, CTask *pTaskActive,
                                             CTask *pTaskActiveSimplest);
  void ComputeBuildingCollisionResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputeObjectCollisionResponse(CEvent *pEvent, CTask *pTaskActive,
                                      CTask *pTaskActiveSimplest);
  void ComputePersonalityResponseToDamage(CEventDamage *pEventDamage,
                                          CEntity *pInflictor);
  void ComputeDamageResponse(CEvent *pEvent, CTask *pTaskActive,
                             CTask *pTaskActiveSimplest,
                             CTask *pAbortedTaskEventResponse);
  void ComputeDeathResponse(CEvent *pEvent, CTask *pTaskActive,
                            CTask *pTaskActiveSimplest);
  void ComputeDeadPedResponse(CEvent *pEvent, CTask *pTaskActive,
                              CTask *pTaskActiveSimplest);
  void ComputeVehiclePotentialCollisionResponse(CEvent *pEvent,
                                                CTask *pTaskActive,
                                                CTask *pTaskActiveSimplest);
  void ComputeVehiclePotentialPassiveCollisionResponse(
      CEvent *pEvent, CTask *pTaskActive, CTask *pTaskActiveSimplest);
  void ComputeVehicleHitAndRunResponse(CEvent *pEvent, CTask *pTaskActive,
                                       CTask *pTaskActiveSimplest);
  void ComputeShotFiredResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputePedEnteredVehicleResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputeReviveResponse(CEvent *pEvent, CTask *pTaskActive,
                             CTask *pTaskActiveSimplest);
  void ComputeChatPartnerResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputeSexyPedResponse(CEvent *pEvent, CTask *pTaskActive,
                              CTask *pTaskActiveSimplest);
  void ComputeSexyVehicleResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputePedToChaseResponse(CEvent *pEvent, CTask *pTaskActive,
                                 CTask *pTaskActiveSimplest);
  void ComputePedToFleeResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputeAttractorResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputePotentialPedCollideResponse(CEvent *pEvent, CTask *pTaskActive,
                                          CTask *pTaskActiveSimplest);
  void ComputeVehicleToStealResponse(CEvent *pEvent, CTask *pTaskActive,
                                     CTask *pTaskActiveSimplest);
  void ComputeKnockOffBikeResponse(CEvent *pEvent, CTask *pTaskActive,
                                   CTask *pTaskActiveSimplest);
  void ComputeGunAimedAtResponse(CEvent *pEvent, CTask *pTaskActive,
                                 CTask *pTaskActiveSimplest);
  void ComputeScriptCommandResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputeVehicleDiedResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputePedFriendResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputePedThreatResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputePedThreatBadlyLitResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputePedSoundQuietResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputeLowHealthResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputeReallyLowHealthResponse(CEvent *pEvent, CTask *pTaskActive,
                                      CTask *pTaskActiveSimplest);
  void ComputeLowAngerAtPlayerResponse(CEvent *pEvent, CTask *pTaskActive,
                                       CTask *pTaskActiveSimplest);
  void ComputeHighAngerAtPlayerResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputeOnFireResponse(CEvent *pEvent, CTask *pTaskActive,
                             CTask *pTaskActiveSimplest);
  void ComputeBuildingCollisionPassiveResponse(CEvent *pEvent,
                                               CTask *pTaskActive,
                                               CTask *pTaskActiveSimplest);
  void ComputeWaterCannonResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputeInWaterResponse(CEvent *pEvent, CTask *pTaskActive,
                              CTask *pTaskActiveSimplest);
  void ComputeInteriorUseInfoResponse(CEvent *pEvent, CTask *pTaskActive,
                                      CTask *pTaskActiveSimplest);
  void ComputeSignalAtPedResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputePassObjectResponse(CEvent *pEvent, CTask *pTaskActive,
                                 CTask *pTaskActiveSimplest);
  void ComputeCreatePartnerTaskResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputePlayerWantedLevelResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputeVehicleOnFireResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputeCopCarBeingStolenResponse(CEvent *pEvent, CTask *pTaskActive,
                                        CTask *pTaskActiveSimplest);
  void ComputeVehicleDamageResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputeSpecialResponse(CEvent *pEvent, CTask *pTaskActive,
                              CTask *pTaskActiveSimplest);
  void ComputeGotKnockedOverByCarResponse(CEvent *pEvent, CTask *pTaskActive,
                                          CTask *pTaskActiveSimplest);
  void ComputeObjectCollisionPassiveResponse(CEvent *pEvent, CTask *pTaskActive,
                                             CTask *pTaskActiveSimplest);
  void ComputeCarUpsideDownResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void ComputePotentialWalkIntoFireResponse(CEvent *pEvent, CTask *pTaskActive,
                                            CTask *pTaskActiveSimplest);
  void ComputeShotFiredWhizzedByResponse(CEvent *pEvent, CTask *pTaskActive,
                                         CTask *pTaskActiveSimplest);
  void ComputeSeenPanickedPedResponse(CEvent *pEvent, CTask *pTaskActive,
                                      CTask *pTaskActiveSimplest);
  void ComputeAreaCodesResponse(CEvent *pEvent, CTask *pTaskActive,
                                CTask *pTaskActiveSimplest);
  void ComputeFireNearbyResponse(CEvent *pEvent, CTask *pTaskActive,
                                 CTask *pTaskActiveSimplest);
  void ComputeSeenCopResponse(CEvent *pEvent, CTask *pTaskActive,
                              CTask *pTaskActiveSimplest);
  void ComputeOnEscalatorResponse(CEvent *pEvent, CTask *pTaskActive,
                                  CTask *pTaskActiveSimplest);
  void ComputeDangerResponse(CEvent *pEvent, CTask *pTaskActive,
                             CTask *pTaskActiveSimplest);
  void ComputeDontJoinGroupResponse(CEvent *pEvent, CTask *pTaskActive,
                                    CTask *pTaskActiveSimplest);
  void SetEventResponseTask(const CEvent &event) const;
  bool Response() const;
  static bool IsKillTaskAppropriate(CPed *pPed, CPed *pOtherPed,
                                    const CEvent &event);

public:
  static void RegisterKill(const CPed *pPed, const CEntity *pInflictor,
                           const eWeaponType eWeaponUsed, const bool bHeadShot);
};
