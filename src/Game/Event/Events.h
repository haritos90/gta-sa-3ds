// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Animation/AnimManager.h"
#include "../Core/Timer.h"
#include "../Core/dma.h"
#include <stddef.h>
// ahead of Vehicle.h and Wanted.h, as the audio headers aren't precompiled
// (precompiled.h): carai.cpp then parses Placeable.h before Vehicle.h's
// AEVehicleAudioEntity.h brings in the audio headers' bodies, so
// CPlaceable::GetPosition's IL stays ahead of matrix.h's precompiled
// GetTranslate and holds its callers, as the original's carai.obj has
// EntitiesGoHeadOn, the GetCarToGoToCoors* and GetCarToParkAtCoors after
// MellowOutChaseSpeedBoat (#3751, aeh)
#include "../Objects/Object.h"

#include "../Core/player.h"
#include "../Maths/Vector.h"
#include "../Peds/PedType.h"
#include "../Task/TaskTypes.h"
// Vehicle.h ahead of Ped.h, and Wanted.h between Ped.h and PlayerPed.h, as the
// original's carai.obj has their copies: CVehicle's (41bdc0-41be10), then
// CPed's (41be20-41be40), CWanted::PoliceBackOff (41be50), and GetWantedLevel
// (41be60)
#include "../Vehicles/Vehicle.h"

#include "../Peds/Ped.h"

#include "../Core/Wanted.h"
#include "../Peds/PlayerPed.h"

#include "../ModelInfo/PedModelInfo.h"
#include "../Task/Task.h"
#include "../Weapons/WeaponInfo.h"
#include "EventTypes.h"
// Android's Events.h includes it too (Android Events.h:25)
#include "../Ragdoll/IKChain.h"

// GetSoundLevel's distance to the listener when the event has no position of
// its own (all but CEventSoundQuiet)
#define EVENT_SOUND_DEFAULT_RANGE 1000.0f // real name unknown
// CEventSoundQuiet: affects a ped only this loud at it, and a repeat from the
// same source within this many ms (or the same place) only this much louder;
// CEventSoundLoud: only this loud at the ped
#define SOUND_QUIET_MIN_LEVEL 30.0f  // real name unknown
#define SOUND_QUIET_REPEAT_TIME 2000 // real name unknown
#define SOUND_QUIET_MIN_RISE 3.0f    // real name unknown
#define SOUND_LOUD_MIN_LEVEL 70.0f   // real name unknown

// CInformGroupEventQueue::Add: how long the group waits to hear of a hated or
// disliked ped in a vehicle, when the ped who saw it is neither in the player's
// group nor a mission ped
#define ACQUAINTANCE_INFORM_IN_VEHICLE_DELAY 5000 // real name unknown

// CEventGunShot: the range non-mission peds hear a shot from
#define GUNSHOT_SENSE_RANGE 45.0f // real name unknown

// CEventVehicleCollision: only a vehicle the ped is walking into this squarely
// (the dot of its forward with the normal)
#define VEHICLE_COLLISION_MIN_FACING_DOT 0.35f // real name unknown

// CPedDamageResponseCalculator: the damage the player's hits count as havoc
// from; the frames a bleeding weapon's hit bleeds for; the share of the damage
// the player takes; friendly fire's share and cap; the health a fall from a
// moving car leaves at least; and the low pain line's most damage and least
// health
#define HAVOC_MIN_DAMAGE 3.0f           // real name unknown
#define DAMAGE_BLEEDING_FRAMES 200      // real name unknown
#define PLAYER_DAMAGE_MULT 0.33f        // real name unknown
#define FRIENDLY_DAMAGE_MULT 0.1f       // real name unknown
#define FRIENDLY_DAMAGE_MAX 12.5f       // real name unknown
#define FALL_OUT_OF_CAR_MIN_HEALTH 5.0f // real name unknown
#define PAIN_LOW_MAX_DAMAGE 5.0f        // real name unknown
#define PAIN_LOW_MIN_HEALTH 10.0f       // real name unknown

// CEventDamage::ComputeDamageAnim: a weapon doing more damage than this knocks
// the ped down
#define KNOCKDOWN_WEAPON_DAMAGE 50 // real name unknown

// CEventAttractor: how long a ped looks at the attractor
#define ATTRACTOR_LOOK_AT_TIME_MIN 2000 // real name unknown
#define ATTRACTOR_LOOK_AT_TIME_MAX 4000 // real name unknown

// CEventVehicleOnFire and CEventSeenPanickedPed: a ped on foot reacts within
// 10m (squared)
#define VEHICLE_ON_FIRE_RANGE_SQR 100.0f // real name unknown
#define PANICKED_PED_RANGE_SQR 100.0f    // real name unknown

// CEventPotentialWalkIntoFire: the fire's radius by its strength (below 1,
// below 2, the rest), and the margin added
#define FIRE_WALK_RADIUS_SMALL 0.7f   // real name unknown
#define FIRE_WALK_RADIUS_MEDIUM 1.0f  // real name unknown
#define FIRE_WALK_RADIUS_LARGE 1.5f   // real name unknown
#define FIRE_WALK_RADIUS_MARGIN 0.35f // real name unknown

class C2dEffect;
class CBuilding;
class CEntity;
class CObject;
class CPed;
class CPedGroup;
class CTask;
struct InteriorInfo_t;
class Interior_c;
class CVector;
class CVehicle;

class CEvent {
  int m_iAccumulatedTime;
  bool m_bIsPersistent;

public:
  CEvent();
  virtual ~CEvent(); // vtable 0
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  void ForcePersistence(const bool b) { m_bIsPersistent = b; }
  virtual int GetEventType() const = 0;                      // vtable 1
  virtual int GetEventPriority() const = 0;                  // vtable 2
  virtual int GetLifeTime() const = 0;                       // vtable 3
  virtual CEvent *Clone() const = 0;                         // vtable 4
  virtual bool AffectsPed(CPed *pPed) const { return true; } // vtable 5
  virtual bool AffectsPedGroup(CPedGroup *pPedGroup) const {
    return true;
  } // vtable 6
  virtual bool IsCriminalEvent() const { return false; }       // vtable 7
  virtual void ReportCriminalEvent(CPed *pPed) const {}        // vtable 8
  virtual bool HasEditableResponse() const { return false; }   // vtable 9
  virtual CEntity *GetSourceEntity() const { return nullptr; } // vtable 10
  virtual bool TakesPriorityOver(const CEvent &otherEvent) const {
    return GetEventPriority() >= otherEvent.GetEventPriority();
  } // vtable 11
  // the event's loudness where it happens, in dB, for GetSoundLevel: each
  // class's own, written in its body as Android writes them (#4452)
  virtual float GetLocalSoundLevel() const { return 0.0f; } // vtable 12
  virtual bool DoInformVehicleOccupants(CPed *pPed) const {
    return false;
  } // vtable 13
  float GetSoundLevel(const CEntity *pSourceEnt,
                      const CVector &vecMicPos) const;
  static float CalcSoundLevelIncrement(float fOrig, float fAdd);
  void Tick() { m_iAccumulatedTime++; }
  void UnTick() { m_iAccumulatedTime--; }
  virtual bool IsValid(CPed *pPed) const; // vtable 14
  virtual bool CanBeInterruptedBySameEvent() const {
    return false;
  } // vtable 15
};

class CInformFriendsEvent {
  friend class CInformFriendsEventQueue;
  CPed *m_pPedToInform;
  CEvent *m_pEvent;
  int m_informTime;

public:
  CInformFriendsEvent();
  ~CInformFriendsEvent();
  void Process();
  void Set(CPed *pPed, CEvent *pEvent, const int iTime);
  void Flush();
};

// The queues' limits are the DWARF's anonymous enums in the two classes
// (Events.h:138, 193), as Android's Events.h has them.
// SetFacialResponseTaskType (Events.h:239) is a libGTASA DWARF declaration that
// no unit of libGTASA defines (Android's Events.h has it too); it pays for the
// count-fragile units' header moves (#3499). ms_iQueueSize, CountEvents and
// CountTasks are the DWARF's declarations in both queues too (Events.h:158,
// 153-154 and 211, 206-207), Android's Events.h has them, and no unit of
// libGTASA defines them: PC has nothing of them (no code, data, row or symbol).
// #3528 added them as count payments and #4251 took them back as one (-10, for
// the GetEventPriority bodies below and Store.h's ForAllItemsUsed).
// ms_iQueueSize and CountEvents are back as the payment (+6 in Events.h's
// readers) for PedGroup.cpp's TaskAnims.h line, where the original's copy order
// puts it, which moves AllocateDefaultTasks' (5f8180) key -7 (#3750).
// CountTasks stays out: its SArray (Android's std::vector) isn't declared ahead
// of Events.h in every reader
class CInformFriendsEventQueue {
  enum {
    MAX_QUEUE_SIZE = 8,
    MIN_INFORM_TIME = 300, // a friend is informed 300 to 800 ms after the event
    MAX_INFORM_TIME = 800,
  };
  static int ms_iQueueSize;
  static CInformFriendsEvent ms_informFriendsEvents[MAX_QUEUE_SIZE];

public:
  CInformFriendsEventQueue();
  ~CInformFriendsEventQueue();
  static void Init();
  static bool Add(CPed *pPedToInform, CEvent *pEvent);
  static void Process();
  static void Flush();
  static int CountEvents();
};

class CInformGroupEvent {
  friend class CInformGroupEventQueue;
  CPed *m_pPedWhoInformed;
  CPedGroup *m_pPedWhoInformedGroup;
  CEvent *m_pEvent;
  int m_informTime;

public:
  CInformGroupEvent();
  ~CInformGroupEvent();
  void Process();
  void Set(CPed *pPed, CPedGroup *pGroup, CEvent *pEvent, const int iTime);
  void Flush();
};

class CInformGroupEventQueue {
  enum {
    MAX_QUEUE_SIZE = 8,
  };
  static int ms_iQueueSize;
  static CInformGroupEvent ms_informGroupEvents[MAX_QUEUE_SIZE];

public:
  CInformGroupEventQueue();
  ~CInformGroupEventQueue();
  static void Init();
  static bool Add(CPed *pPedWhoInformed, CPedGroup *pPedGroup, CEvent *pEvent);
  static void Process();
  static void Flush();
  static int CountEvents();
};

class CEventEditableResponse : public CEvent {
public:
  bool m_bWitnessedFirstHand; // 0x0c
protected:
  int16 m_iTaskType;       // 0x0e
  int16 m_iFacialTaskType; // 0x10
public:
  CEventEditableResponse();
  ~CEventEditableResponse() override; // vtable 0
  CEvent *Clone() const override      // vtable 4
  {
    CEventEditableResponse *p = (CEventEditableResponse *)CloneEditable();
    p->m_iTaskType = m_iTaskType;
    p->m_iFacialTaskType = m_iFacialTaskType;
    p->m_bWitnessedFirstHand = m_bWitnessedFirstHand;
    return p;
  }
  bool HasEditableResponse() const override { return true; } // vtable 9
  virtual CEvent *CloneEditable() const = 0;                 // vtable 16
  void SetResponseTaskType(const int iTaskType) { m_iTaskType = iTaskType; }
  void SetFacialResponseTaskType(const int);
  void ComputeResponseTaskType(CPed *pPed, const bool bUseInGroupDecisionMaker);
  void ComputeResponseTaskType(CPedGroup *pPedGroup);
  int GetResponseTaskType() const { return m_iTaskType; }
  int GetFacialResponseTaskType() const { return m_iFacialTaskType; }
  bool ComputeResponseTaskOfType(CPed *pPed, const int iTaskTypeToSeek) const;
  bool WillRespond() const;
  bool InformGroup(CPed *pPed) const;
  bool InformRespectedFriends(CPed *pPed) const;
  bool InformVehicleOccupants(CPed *pPed) const;
  bool TriggerLookAt(CPed *pPed) const;
};

class CEventGunShot : public CEventEditableResponse {
public:
  static float ms_fGunShotSenseRangeForRiot2;

protected:
  CEntity *m_pFiringEntity;
  CVector m_vShotOrigin;
  CVector m_vShotTarget;
  bool m_bSilent;

public:
  CEventGunShot(CEntity *, CVector, CVector, bool);
  ~CEventGunShot() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SHOT_FIRED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventGunShot(m_pFiringEntity, m_vShotOrigin, m_vShotTarget,
                             m_bSilent);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;          // vtable 5
  bool IsCriminalEvent() const override;               // vtable 7
  void ReportCriminalEvent(CPed *pPed) const override; // vtable 8
  CEntity *GetSourceEntity() const override {
    return m_pFiringEntity;
  } // vtable 10
  float GetLocalSoundLevel() const override {
    return m_bSilent ? 0.0f : 160.0f;
  } // vtable 12
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CEntity *GetFiringEntity() const { return m_pFiringEntity; }
  CVector GetPos() const;
};

class CEventVehicleCollision : public CEvent {
public:
  static const float ms_fDamageThresholdSpeed;
  static const float ms_fMaxPlayerImpulse;
  static const float ms_fHighDamageImpulseThreshold;
  static const float ms_fLowDamageImpulseThreshold;

private:
  uint16 m_iPieceType;
  uint16 m_nForceReaction;
  float m_fImpulseMagnitude;
  CVehicle *m_pVehicle;
  CVector m_vNormal;
  CVector m_vPos;
  int8 m_iMoveState;
  int8 m_iDirectionToWalkRoundCar;

public:
  CEventVehicleCollision(const uint16, const float, const CVehicle *,
                         const CVector &, const CVector &, const int,
                         uint16 = 0); // default argument guessed from Clone
  ~CEventVehicleCollision() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_COLLISION;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventVehicleCollision(m_iPieceType, m_fImpulseMagnitude,
                                      m_pVehicle, m_vNormal, m_vPos,
                                      m_iMoveState);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  uint16 GetForceReaction() { return m_nForceReaction; }
  float GetDamageImpulseMagnitude() const { return m_fImpulseMagnitude; }
  const CVehicle *GetVehicle() const { return m_pVehicle; }
  const CVector &GetNormal() const { return m_vNormal; }
  const CVector &GetPos() const;
  int GetMoveState() const { return m_iMoveState; }
  void SetDirectionToWalkRoundCar(int) const;
  int GetDirectionToWalkRoundCar() const { return m_iDirectionToWalkRoundCar; }
};

class CEventPedCollisionWithPed : public CEvent {
public:
  static const float ms_fPedBrushKnockdown;

protected:
  uint16 m_iPieceType;
  float m_fImpulseMagnitude;
  CPed *m_pOtherPed;
  CVector m_vNormal;
  CVector m_vPos;
  int16 m_iPedMoveState;
  int16 m_iOtherPedMoveState;

public:
  CEventPedCollisionWithPed(const uint16, const float, const CPed *,
                            const CVector &, const CVector &, const int,
                            const int);
  ~CEventPedCollisionWithPed() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PED_COLLISION_WITH_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventPedCollisionWithPed(m_iPieceType, m_fImpulseMagnitude,
                                         m_pOtherPed, m_vNormal, m_vPos,
                                         m_iPedMoveState, m_iOtherPedMoveState);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  const CVector &GetNormal() const { return m_vNormal; }
  int GetPedMoveState() { return m_iPedMoveState; }
  CPed *GetOtherPed() const { return m_pOtherPed; }
  int GetOtherPedMoveState() { return m_iOtherPedMoveState; }
};

class CEventPedCollisionWithPlayer : public CEventPedCollisionWithPed {
public:
  CEventPedCollisionWithPlayer(const uint16 nPieceType,
                               const float fImpulseMagnitude,
                               const CPed *pOtherPed, const CVector &vNormal,
                               const CVector &vPos, const int iPedMoveState,
                               const int iOtherPedMoveState)
      : CEventPedCollisionWithPed(nPieceType, fImpulseMagnitude, pOtherPed,
                                  vNormal, vPos, iPedMoveState,
                                  iOtherPedMoveState) {}
  ~CEventPedCollisionWithPlayer() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PED_COLLISION_WITH_PLAYER;
  } // vtable 1
  CEvent *Clone() const override {
    return new CEventPedCollisionWithPlayer(
        m_iPieceType, m_fImpulseMagnitude, m_pOtherPed, m_vNormal, m_vPos,
        m_iPedMoveState, m_iOtherPedMoveState);
  } // vtable 4
};

class CEventPlayerCollisionWithPed : public CEventPedCollisionWithPed {
public:
  CEventPlayerCollisionWithPed(const uint16 nPieceType,
                               const float fImpulseMagnitude,
                               const CPed *pOtherPed, const CVector &vNormal,
                               const CVector &vPos, const int iPedMoveState,
                               const int iOtherPedMoveState)
      : CEventPedCollisionWithPed(nPieceType, fImpulseMagnitude, pOtherPed,
                                  vNormal, vPos, iPedMoveState,
                                  iOtherPedMoveState) {}
  ~CEventPlayerCollisionWithPed() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PLAYER_COLLISION_WITH_PED;
  } // vtable 1
  CEvent *Clone() const override {
    return new CEventPlayerCollisionWithPed(
        m_iPieceType, m_fImpulseMagnitude, m_pOtherPed, m_vNormal, m_vPos,
        m_iPedMoveState, m_iOtherPedMoveState);
  } // vtable 4
};

class CEventObjectCollision : public CEvent {
public:
  static const float ms_fStraightAheadDotProduct;

private:
  uint16 m_iPieceType;
  int16 m_iMoveState;
  float m_fImpulseMagnitude;
  CObject *m_pObject;
  CVector m_vNormal;
  CVector m_vPos;

public:
  CEventObjectCollision(const uint16, const float, const CObject *,
                        const CVector &, const CVector &, const int);
  ~CEventObjectCollision() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_OBJECT_COLLISION;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventObjectCollision(m_iPieceType, m_fImpulseMagnitude,
                                     m_pObject, m_vNormal, m_vPos,
                                     m_iMoveState);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CObject *GetObject() const { return m_pObject; }
  const CVector &GetNormal() const { return m_vNormal; }
  int GetMoveState() const { return m_iMoveState; }
  bool IsHeadOnCollision(const CPed &ped) const;
};

class CEventBuildingCollision : public CEvent {
public:
  static const float ms_fMaxTreatBuildingAsObjectSize;
  static const float ms_fMaxTreatBuildingAsObjectHeight;
  static const float ms_fStraightAheadDotProduct;

protected:
  uint16 m_iPieceType;
  int16 m_iMoveState;
  float m_fImpulseMagnitude;
  CBuilding *m_pBuilding;
  CVector m_vNormal;
  CVector m_vPos;

public:
  CEventBuildingCollision(const uint16, const float, const CBuilding *,
                          const CVector &, const CVector &, const int);
  ~CEventBuildingCollision() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_BUILDING_COLLISION;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventBuildingCollision(m_iPieceType, m_fImpulseMagnitude,
                                       m_pBuilding, m_vNormal, m_vPos,
                                       m_iMoveState);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  float GetDamageImpulseMagnitude() const;
  CBuilding *GetBuilding() const { return m_pBuilding; }
  const CVector &GetNormal() const { return m_vNormal; }
  const CVector &GetPosition() const { return m_vPos; }
  int GetMoveState() const { return m_iMoveState; }
  static bool CanTreatBuildingAsObject(const CBuilding &building);
  bool IsHeadOnCollision(const CPed &ped) const;
};

class CEventDraggedOutCar : public CEventEditableResponse {
  CPed *m_pDraggingPed;
  CVehicle *m_pVehicle;
  bool m_bWasDriver;

public:
  CEventDraggedOutCar(const CVehicle *, const CPed *, const bool);
  ~CEventDraggedOutCar() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_DRAGGED_OUT_CAR;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventDraggedOutCar(m_pVehicle, m_pDraggingPed, m_bWasDriver);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override; // vtable 6
  CEntity *GetSourceEntity() const override {
    return m_pDraggingPed;
  } // vtable 10
  float GetLocalSoundLevel() const override { return 100.0f; } // vtable 12
  CVehicle *GetVehicle() const { return m_pVehicle; }
  // the body is from its inlined copy
  // (CGroupEventHandler::ComputeResponseDraggedOutCar)
  CPed *GetDraggingPed() const { return m_pDraggingPed; }
  bool GetWasDriver() const { return m_bWasDriver; }
};

enum eEventPriorityList {
  E_PRIORITY_ATTRACTOR,
  E_PRIORITY_PED_TO_CHASE,
  E_PRIORITY_PED_TO_FLEE,
  E_PRIORITY_SEXY_VEHICLE,
  E_PRIORITY_SEXY_PED,
  E_PRIORITY_CHAT_PARTNER,
  E_PRIORITY_CREATE_PARTNER_TASK,
  E_PRIORITY_VEHICLE_TO_STEAL,
  E_PRIORITY_SOUND_QUIET,
  E_PRIORITY_INTERIOR_USE_INFO,
  E_PRIORITY_SIGNAL_AT_PED,
  E_PRIORITY_PASS_OBJECT,
  E_PRIORITY_LEAN_ON_VEHICLE,
  E_PRIORITY_SEEN_PANICKED_PED,
  E_PRIORITY_VEHICLE_HIT_AND_RUN,
  E_PRIORITY_DEAD_PED,
  E_PRIORITY_SOUND_LOUD,
  E_PRIORITY_FIRE_NEARBY,
  E_PRIORITY_CAR_UPSIDE_DOWN,
  E_PRIORITY_VEHICLE_THREAT,
  E_PRIORITY_DANGER,
  E_PRIORITY_SEEN_COP,
  E_PRIORITY_PED_LIKE,
  E_PRIORITY_PED_RESPECT,
  E_PRIORITY_PED_DISLIKE,
  E_PRIORITY_PED_HATE_BADLY_LIT,
  E_PRIORITY_PED_HATE,
  E_PRIORITY_POTENTIAL_WALK_INTO_OBJECT,
  E_PRIORITY_POTENTIAL_WALK_INTO_PED,
  E_PRIORITY_POTENTIAL_WALK_INTO_VEHICLE,
  E_PRIORITY_POTENTIAL_WALK_INTO_BUILDING,
  E_PRIORITY_POTENTAIL_WALK_INTO_FIRE,
  E_PRIORITY_INTERIOR_LEAVE,
  E_PRIORITY_LOW_ANGER_AT_PLAYER,
  E_PRIORITY_HIGH_ANGER_AT_PLAYER,
  E_PRIORITY_SHOT_FIRED,
  E_PRIORITY_SHOT_FIRED_WHIZZED_BY,
  E_PRIORITY_GOT_KNOCKED_OVER_BY_CAR,
  E_PRIORITY_COP_CAR_BEING_STOLEN,
  E_PRIORITY_PED_ENTERED_MY_VEHICLE,
  E_PRIORITY_DRAGGED_OUT_CAR,
  E_PRIORITY_GROUP_EVENT,
  E_PRIORITY_NEW_GROUP_MEMBER,
  E_PRIORITY_DONT_JOIN_GROUP,
  E_PRIORITY_LEADER_ISSUED_GROUP_COMMAND_ATTACK,
  E_PRIORITY_LEADER_ISSUED_GROUP_COMMAND_GATHER,
  E_PRIORITY_LEADER_ENTERED_CAR_AS_DRIVER,
  E_PRIORITY_LEADER_EXITED_CAR_AS_DRIVER,
  E_PRIORITY_LEADER_QUIT_ENTERING_CAR_AS_DRIVER,
  E_PRIORITY_VEHICLE_DAMAGE,
  E_PRIORITY_GUN_AIMED_AT,
  E_PRIORITY_POTENTIAL_GET_RUN_OVER,
  E_PRIORITY_SPECIAL,
  E_PRIORITY_SCRIPT_COMMAND,
  E_PRIORITY_VEHICLE_ON_FIRE,
  E_PRIORITY_AREA_CODE,
  E_PRIORITY_ON_ESCALATOR,
  E_PRIORITY_BUILDING_COLLISION,
  E_PRIORITY_VEHICLE_COLLISION,
  E_PRIORITY_OBJECT_COLLISION,
  E_PRIORITY_PED_COLLISION_WITH_PED,
  E_PRIORITY_IN_AIR,
  E_PRIORITY_IN_WATER,
  E_PRIORITY_STUCK_IN_AIR,
  E_PRIORITY_HIT_BY_WATER_CANNON,
  E_PRIORITY_DAMAGE,
  E_PRIORITY_ON_FIRE,
  E_PRIORITY_PHYSICAL_DAMAGE,
  E_PRIORITY_HEALTH_LOW,
  E_PRIORITY_HEALTH_REALLY_LOW,
  E_PRIORITY_KNOCK_OFF_BIKE,
  E_PRIORITY_SCRIPT_COMMAND_SP,
  E_PRIORITY_VEHICLE_DIED,
  E_PRIORITY_DEATH,
  E_PRIORITY_REVIVED,
  E_PRIORITY_MAX,
};

class CPedDamageResponse {
public:
  float m_fHealthLost;
  float m_fArmourLost;
  bool m_bKilled;
  bool m_bInstantKill;
  bool m_bDamageCalculated;
  bool m_bAffectsPed;
  CPedDamageResponse() {
    m_fHealthLost = 0.0f;
    m_fArmourLost = 0.0f;
    m_bKilled = false;
    m_bInstantKill = false;
    m_bDamageCalculated = false;
    m_bAffectsPed = false;
  }
  // a user destructor in the original's DWARF (Events.h:619, between the
  // constructor and SetDamageCalculated); its copy is 4abc90
  ~CPedDamageResponse() {}
  void SetDamageCalculated() { m_bDamageCalculated = true; }
};

class CPedDamageResponseCalculator {
public:
  static float ms_fStealthKillDamage;

private:
  const CEntity *m_pInflictor;
  float m_fRawDamage;
  ePedPieceTypes m_eHitZone;
  eWeaponType m_eWeaponUsed;
  bool m_bJumpedOutOfMovingCar;

public:
  CPedDamageResponseCalculator(const CEntity *, const float, const eWeaponType,
                               const ePedPieceTypes, const bool);
  ~CPedDamageResponseCalculator();
  void AdjustPedDamage(CPed *pVictim);
  void ComputeDamageResponse(CPed *pVictim, CPedDamageResponse &damageResponse,
                             const bool bTriggerPainAudio);

private:
  void AccountForPedDamageStats(CPed *pVictim,
                                CPedDamageResponse &damageResponse);
  void AccountForPedArmour(CPed *pVictim, CPedDamageResponse &damageResponse);
  void ComputeWillKillPed(CPed *pVictim, CPedDamageResponse &damageResponse,
                          const bool bTriggerPainAudio);
  bool ComputeWillForceDeath(CPed *pVictim, CPedDamageResponse &damageResponse);
  bool IsBleedingWeapon(CPed *pVictim);
};

class CEventDamage : public CEventEditableResponse {
  // CWorld::TriggerExplosionSectorList passes m_pedDamageResponse directly (no
  // inlined accessor in its DWARF)
  friend class CWorld;
  // CVehicle::BladeColSectorList too
  friend class CVehicle;
  friend class CTaskSimplePlayerOnFire;
  CEntity *m_pInflictor;
  uint32 m_nDamageTime;
  eWeaponType m_eWeaponUsed;
  ePedPieceTypes m_eHitZone;
  uint8 m_iPedHitDir;
  uint8 m_bJumpedOutOfMovingCar : 1;
  uint8 m_bFallDown : 1;
  uint8 m_bAnimAdded : 1;
  uint8 m_bWitnessedInVehicle : 1;
  uint8 m_bStealthMode : 1;
  AssocGroupId m_nAnimGroup;
  AnimationId m_nAnimId;
  float m_fAnimBlendSpeed;
  float m_fAnimPlaySpeed;
  CPedDamageResponse m_pedDamageResponse;

public:
  CEventDamage(CEntity *, const uint32, const eWeaponType, const ePedPieceTypes,
               const uint8, const bool, const bool);
  CEventDamage(const CEventDamage &);
  ~CEventDamage() override; // vtable 0
  CEventDamage &operator=(const CEventDamage &src);
  int GetEventType() const override {
    return CEventTypes::EVENT_DAMAGE;
  } // vtable 1
  int GetEventPriority() const override;                           // vtable 2
  int GetLifeTime() const override { return 0; }                   // vtable 3
  CEvent *CloneEditable() const override;                          // vtable 16
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  bool IsCriminalEvent() const override;                           // vtable 7
  void ReportCriminalEvent(CPed *pPed) const override;             // vtable 8
  CEntity *GetSourceEntity() const override;                       // vtable 10
  float GetLocalSoundLevel() const override { return 55.0f; }      // vtable 12
  bool DoInformVehicleOccupants(CPed *pPed) const override;        // vtable 13
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  bool IsSameEventForAI(CEventDamage *pEvent);
  // The original's inlined copies test both (Events.h:691,
  // m_bWitnessedFirstHand at column 73).
  bool HasKilledPed() const {
    return m_pedDamageResponse.m_bKilled && m_bWitnessedFirstHand;
  }
  void ComputeDeathAnim(CPed *pPed, bool bAtGenerateEventStage);
  void ComputeDamageAnim(CPed *pPed, bool bAtGenerateEventStage);
  void ComputeHeadShot(bool &bHeadShot) const;
  void ComputeBodyPartToRemove(int &iBodyPartToRemove) const;
  CEntity *GetInflictor() const { return m_pInflictor; }
  uint32 GetDamageTime() const { return m_nDamageTime; }
  eWeaponType GetWeaponUsed() const { return m_eWeaponUsed; }
  float GetDamageApplied() const {
    return m_pedDamageResponse.m_fHealthLost +
           m_pedDamageResponse.m_fArmourLost;
  }
  ePedPieceTypes GetHitZone() const { return m_eHitZone; }
  void SetHitZone(ePedPieceTypes eHitZone) { m_eHitZone = eHitZone; }
  uint8 GetPedHitDir() const { return m_iPedHitDir; }
  bool GetFallDown() { return m_bFallDown; }
  void SetIsStealthMode(const bool b) { m_bStealthMode = b; }
  bool GetIsStealthMode() const { return m_bStealthMode; }
  AssocGroupId GetAnimGroup() { return m_nAnimGroup; }
  AnimationId GetAnimId() { return m_nAnimId; }
  void SetAnimId(AnimationId);
  float GetAnimBlend() { return m_fAnimBlendSpeed; }
  float GetAnimSpeed() { return m_fAnimPlaySpeed; }
  bool GetAnimAdded() { return m_bAnimAdded; }
  void SetAnimInfo(AssocGroupId nAnimGroup, AnimationId nAnimId,
                   float fAnimBlend, float fAnimSpeed) {
    m_nAnimGroup = nAnimGroup;
    m_nAnimId = nAnimId;
    m_fAnimBlendSpeed = fAnimBlend;
    m_fAnimPlaySpeed = fAnimSpeed;
  }
  void SetAnimAdded() { m_bAnimAdded = true; }
  CPedDamageResponse &GetDamageResponseData() { return m_pedDamageResponse; }
  void ProcessDamage(CPed *pPed) const;

private:
  void From(const CEventDamage &src);
};

class CEventDeath : public CEvent {
  bool m_bHasDrowned;
  int m_iTimeOfDeath;

public:
  CEventDeath(const bool);
  CEventDeath(const bool, const int);
  ~CEventDeath() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_DEATH;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventDeath(m_bHasDrowned, m_iTimeOfDeath);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  int GetTimeOfDeath() const { return m_iTimeOfDeath; }
  bool HasDrowned() const { return m_bHasDrowned; }
};

class CEventDeadPed : public CEventEditableResponse {
public:
  static const float ms_fNoticeDeadPedRange;
  static const float ms_fNoticeStealthDeadPedRange;

private:
  CPed *m_pDeadPed;
  bool m_bHasDrowned;
  int m_iTimeOfDeath;

public:
  CEventDeadPed(CPed *, const bool, const int);
  ~CEventDeadPed() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_DEAD_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventDeadPed(m_pDeadPed, m_bHasDrowned, m_iTimeOfDeath);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  CEntity *GetSourceEntity() const override { return m_pDeadPed; } // vtable 10
  float GetLocalSoundLevel() const override { return 60.0f; }      // vtable 12
  CPed *GetDeadPed() const { return m_pDeadPed; }
  bool HasDrowned() const { return m_bHasDrowned; }
  int GetTimeOfDeath() const;
};

class CEventGroupEvent : public CEvent {
  CPed *m_pDistressedPed;
  CEvent *m_pEvent;

public:
  CEventGroupEvent(CPed *, CEvent *);
  ~CEventGroupEvent() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_GROUP_EVENT;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventGroupEvent(m_pDistressedPed, m_pEvent->Clone());
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                  // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;   // vtable 6
  float GetLocalSoundLevel() const override { return 100.0f; } // vtable 12
  CPed *GetDistressedPed() const { return m_pDistressedPed; }
  CEvent *GetBaseEvent() const { return m_pEvent; }
  int GetBaseEventPriority() const;
  int GetBaseEventType() const;
  bool BaseEventTakesPriorityOverBaseEvent(const CEventGroupEvent &other) const;
};

class CEventPotentialGetRunOver : public CEventEditableResponse {
protected:
  CVehicle *m_pThreatVehicle;

public:
  CEventPotentialGetRunOver(CVehicle *);
  ~CEventPotentialGetRunOver() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_GET_RUN_OVER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPotentialGetRunOver(m_pThreatVehicle);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pThreatVehicle ? m_pThreatVehicle->pDriver : nullptr;
  } // vtable 10
  float GetLocalSoundLevel() const override { return 100.0f; } // vtable 12
  CVehicle *GetThreatVehicle() const { return m_pThreatVehicle; }
};

class CEventPotentialWalkIntoVehicle : public CEventEditableResponse {
protected:
  CVehicle *m_pThreatVehicle;
  int m_iMoveState;

public:
  CEventPotentialWalkIntoVehicle(CVehicle *, const int);
  ~CEventPotentialWalkIntoVehicle() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_WALK_INTO_VEHICLE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPotentialWalkIntoVehicle(m_pThreatVehicle, m_iMoveState);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CVehicle *GetThreatVehicle() const { return m_pThreatVehicle; }
  int GetMoveState() const { return m_iMoveState; }
};

class CEventPotentialWalkIntoObject : public CEventEditableResponse {
protected:
  CObject *m_pObject;
  int m_iMoveState;

public:
  CEventPotentialWalkIntoObject(CObject *, const int);
  ~CEventPotentialWalkIntoObject() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_WALK_INTO_OBJECT;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPotentialWalkIntoObject(m_pObject, m_iMoveState);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CObject *GetObject() const { return m_pObject; }
  int GetMoveState() const { return m_iMoveState; }
};

class CEventPotentialWalkIntoPed : public CEventEditableResponse {
protected:
  CVector m_vTarget;
  CPed *m_pOtherPed;
  int m_iMoveState;

public:
  CEventPotentialWalkIntoPed(CPed *, const CVector &, const int);
  ~CEventPotentialWalkIntoPed() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_WALK_INTO_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPotentialWalkIntoPed(m_pOtherPed, m_vTarget, m_iMoveState);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                       // vtable 5
  CEntity *GetSourceEntity() const override { return m_pOtherPed; } // vtable 10
  bool TakesPriorityOver(const CEvent &otherEvent) const override;  // vtable 11
  CPed *GetOtherPed() const { return m_pOtherPed; }
  const CVector &GetTarget() const { return m_vTarget; }
  int GetMoveState() const { return m_iMoveState; }
};

class CEventVehicleHitAndRun : public CEvent {
  CPed *m_pKnockedDownPed;
  CVehicle *m_pInflictor;

public:
  CEventVehicleHitAndRun(CPed *, CVehicle *);
  ~CEventVehicleHitAndRun() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_HIT_AND_RUN;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventVehicleHitAndRun(m_pKnockedDownPed, m_pInflictor);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override {
    return pPed->IsAlive();
  } // vtable 5
  bool IsCriminalEvent() const override // vtable 7
  {
    // both reads through GetInflictor(): libGTASA's Events.h:999 has IsPlayer
    // 28 columns after the `&&` (16, 8, 28)
    if (GetInflictor()->pDriver && GetInflictor()->pDriver->IsPlayer())
      return true;
    return false;
  }
  void ReportCriminalEvent(CPed *pPed) const override // vtable 8
  {
    if (IsCriminalEvent()) {
      if (m_pKnockedDownPed->GetPedType() == PEDTYPE_COP)
        FindPlayerWanted(-1)->RegisterCrime(
            CRIME_RUNOVER_COP, GetInflictor()->GetPosition(),
            (u_native)m_pInflictor->pDriver, false);
      else
        FindPlayerWanted(-1)->RegisterCrime(
            CRIME_RUNOVER_PED, GetInflictor()->GetPosition(),
            (u_native)m_pInflictor->pDriver, false);
    }
  }
  CPed *GetKnockedDownPed() const;
  CVehicle *GetInflictor() const { return m_pInflictor; }
  float GetLocalSoundLevel() const override { return 100.0f; } // vtable 12
};

class CEventPedEnteredMyVehicle : public CEventEditableResponse {
protected:
  CPed *m_pPedThatEnteredVehicle;
  CVehicle *m_pVehicle;
  int m_iTargetDoor;

public:
  CEventPedEnteredMyVehicle(const CPed *, const CVehicle *, const int);
  ~CEventPedEnteredMyVehicle() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PED_ENTERED_MY_VEHICLE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPedEnteredMyVehicle(m_pPedThatEnteredVehicle, m_pVehicle,
                                         m_iTargetDoor);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pPedThatEnteredVehicle;
  } // vtable 10
  float GetLocalSoundLevel() const override { return 60.0f; } // vtable 12
  CVehicle *GetVehicle() const { return m_pVehicle; }
  CPed *GetPedThatEnteredVehicle() const { return m_pPedThatEnteredVehicle; }
  int GetTargetDoor() const { return m_iTargetDoor; }
};

class CEventRevived : public CEvent {
public:
  CEventRevived();
  ~CEventRevived() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_REVIVED;
  } // vtable 1
  int GetEventPriority() const override;                         // vtable 2
  int GetLifeTime() const override { return 0; }                 // vtable 3
  CEvent *Clone() const override { return new CEventRevived(); } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                    // vtable 5
};

class CEventChatPartner : public CEvent {
  bool m_bIsLeader;
  CPed *m_pOtherPed;

public:
  CEventChatPartner(const bool, CPed *);
  ~CEventChatPartner() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_CHAT_PARTNER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventChatPartner(m_bIsLeader, m_pOtherPed);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  bool IsLeader() const { return m_bIsLeader; }
  CPed *GetOtherPed() const { return m_pOtherPed; }
};

class CEventSexyPed : public CEventEditableResponse {
  CPed *m_pSexyPed;

public:
  CEventSexyPed(CPed *);
  ~CEventSexyPed() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SEXY_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventSexyPed(m_pSexyPed);
  } // vtable 16
  CEntity *GetSourceEntity() const override { return m_pSexyPed; } // vtable 10
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  CPed *GetSexyPed() const { return m_pSexyPed; }
};

class CEventSexyVehicle : public CEvent {
  CVehicle *m_pSexyVehicle;

public:
  CEventSexyVehicle(CVehicle *);
  ~CEventSexyVehicle() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SEXY_VEHICLE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventSexyVehicle(m_pSexyVehicle);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CVehicle *GetSexyVehicle() const { return m_pSexyVehicle; }
};

class CEventPedToChase : public CEvent {
  CPed *m_pPedToChase;

public:
  CEventPedToChase(CPed *);
  ~CEventPedToChase() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PED_TO_CHASE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventPedToChase(m_pPedToChase);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CPed *GetPedToChase() const { return m_pPedToChase; }
};

class CEventPedToFlee : public CEvent {
  CPed *m_pPedToFlee;

public:
  CEventPedToFlee(CPed *);
  ~CEventPedToFlee() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PED_TO_FLEE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventPedToFlee(m_pPedToFlee);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CPed *GetPedToFlee() const { return m_pPedToFlee; }
};

class CEventAttractor : public CEventEditableResponse {
protected:
  C2dEffect *m_pEffect;
  CEntity *m_pEntity;
  bool8 m_forceUse;

public:
  CEventAttractor(C2dEffect *, CEntity *, bool8);
  ~CEventAttractor() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ATTRACTOR;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventAttractor(m_pEffect, m_pEntity, m_forceUse);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  C2dEffect *GetEffect() const { return m_pEffect; }
  CEntity *GetEntity() const { return m_pEntity; }
  static bool IsEffectActive(const CEntity *pEntity, const C2dEffect *pEffect);
};

class CEventScriptedAttractor : public CEventAttractor {
public:
  CEventScriptedAttractor(C2dEffect *pEffect, CEntity *pEntity)
      : CEventAttractor(pEffect, pEntity, false) {}
  ~CEventScriptedAttractor() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SCRIPTED_ATTRACTOR;
  } // vtable 1
  CEvent *CloneEditable() const override {
    return new CEventScriptedAttractor(m_pEffect, m_pEntity);
  } // vtable 16
};

class CEventVehicleToSteal : public CEvent {
  CVehicle *m_pVehicle;

public:
  CEventVehicleToSteal(CVehicle *);
  ~CEventVehicleToSteal() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_TO_STEAL;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventVehicleToSteal(m_pVehicle);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CVehicle *GetVehicle() const { return m_pVehicle; }
};

class CEventAcquaintancePed : public CEventEditableResponse {
protected:
  CPed *m_pAcquaintancePed;

public:
  CEventAcquaintancePed(CPed *);
  ~CEventAcquaintancePed() override;                         // vtable 0
  int GetEventType() const override = 0;                     // vtable 1
  int GetEventPriority() const override = 0;                 // vtable 2
  int GetLifeTime() const override { return 0; }             // vtable 3
  CEvent *CloneEditable() const override = 0;                // vtable 16
  bool AffectsPed(CPed *pPed) const override;                // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override; // vtable 6
  CEntity *GetSourceEntity() const override {
    return m_pAcquaintancePed;
  } // vtable 10
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CPed *GetAcquaintancePed() const { return m_pAcquaintancePed; }
};

class CEventAcquaintancePedRespect : public CEventAcquaintancePed {
public:
  // inline: CPedAcquaintanceScanner::AddAcquaintanceEvent inlines the
  // constructor and destructor, and the vtable is a weak copy in
  // PedIntelligence.o
  CEventAcquaintancePedRespect(CPed *pAcquaintancePed)
      : CEventAcquaintancePed(pAcquaintancePed) {}
  ~CEventAcquaintancePedRespect() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ACQUAINTANCE_PED_RESPECT;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventAcquaintancePedRespect(m_pAcquaintancePed);
  } // vtable 16
};

class CEventAcquaintancePedLike : public CEventAcquaintancePed {
public:
  // inline: CPedAcquaintanceScanner::AddAcquaintanceEvent inlines the
  // constructor and destructor, and the vtable is a weak copy in
  // PedIntelligence.o
  CEventAcquaintancePedLike(CPed *pAcquaintancePed)
      : CEventAcquaintancePed(pAcquaintancePed) {}
  ~CEventAcquaintancePedLike() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ACQUAINTANCE_PED_LIKE;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventAcquaintancePedLike(m_pAcquaintancePed);
  } // vtable 16
};

class CEventAcquaintancePedDislike : public CEventAcquaintancePed {
public:
  // inline: CPedAcquaintanceScanner::AddAcquaintanceEvent inlines the
  // constructor and destructor, and the vtable is a weak copy in
  // PedIntelligence.o
  CEventAcquaintancePedDislike(CPed *pAcquaintancePed)
      : CEventAcquaintancePed(pAcquaintancePed) {}
  ~CEventAcquaintancePedDislike() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ACQUAINTANCE_PED_DISLIKE;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventAcquaintancePedDislike(m_pAcquaintancePed);
  } // vtable 16
};

class CEventAcquaintancePedHate : public CEventAcquaintancePed {
public:
  // inline: CCheat::MayhemCheat and EverybodyAttacksPlayerCheat inline the
  // constructor and destructor, and the vtable is a weak copy in each user
  // (carctrl.o's is the one kept)
  CEventAcquaintancePedHate(CPed *pAcquaintancePed)
      : CEventAcquaintancePed(pAcquaintancePed) {}
  ~CEventAcquaintancePedHate() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ACQUAINTANCE_PED_HATE;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventAcquaintancePedHate(m_pAcquaintancePed);
  } // vtable 16
};

class CEventAcquaintancePedHateBadlyLit : public CEventAcquaintancePed {
  int m_iTimeSpotted;
  CVector m_vTargetPosAtSpotTime;

public:
  CEventAcquaintancePedHateBadlyLit(CPed *pAcquaintancePed,
                                    const int iTimeSpotted,
                                    const CVector &vTargetPosAtSpotTime)
      : CEventAcquaintancePed(pAcquaintancePed) {
    m_iTimeSpotted = iTimeSpotted;
    m_vTargetPosAtSpotTime = vTargetPosAtSpotTime;
    if (m_iTimeSpotted == -1) {
      m_iTimeSpotted = CTimer::GetTimeInMilliseconds();
      m_vTargetPosAtSpotTime = pAcquaintancePed->GetPosition();
    }
  }
  // user-declared on PC: CPedAcquaintanceScanner::AddAcquaintanceEvent's copy
  // stores the vtable again before the base's; after the constructor, where
  // libGTASA's DWARF declares it (Events.h:1579)
  ~CEventAcquaintancePedHateBadlyLit() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ACQUAINTANCE_PED_HATE_BADLY_LIT;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventAcquaintancePedHateBadlyLit(
        m_pAcquaintancePed, m_iTimeSpotted, m_vTargetPosAtSpotTime);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  int GetTimeSpotted() const { return m_iTimeSpotted; }
  const CVector &GetTargetPosAtSpotTime() const {
    return m_vTargetPosAtSpotTime;
  }
};

class CEventSeenCop : public CEventAcquaintancePed {
public:
  CEventSeenCop(CPed *pAcquaintancePed)
      : CEventAcquaintancePed(pAcquaintancePed) {}
  // user-declared on PC: CPedAcquaintanceScanner::AddAcquaintanceEvent's copy
  // stores the vtable again before the base's; after the constructor, where
  // libGTASA's DWARF declares it (Events.h:1614)
  ~CEventSeenCop() override {}                // vtable 0
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  int GetEventType() const override {
    return CEventTypes::EVENT_SEEN_COP;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventSeenCop(m_pAcquaintancePed);
  } // vtable 16
};

class CEventVehicleThreat : public CEventEditableResponse {
  CVehicle *m_pThreatVehicle;

public:
  CEventVehicleThreat(CVehicle *);
  ~CEventVehicleThreat() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_THREAT;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventVehicleThreat(m_pThreatVehicle);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  const CVehicle *GetThreatVehicle() const;
};

class CEventKnockOffBike : public CEvent {
public:
  CVector m_vecColSpeed;
  CVector m_vecColNormal;
  float m_fCollisionImpulse;
  float m_fPedDamage;
  int m_nDownTime;
  CPed *m_pDraggingPed;
  int8 m_nDirn;
  // unsigned, so true reads back as 1 (PC's signed ones read -1, only ever
  // tested as true or false; #5854)
  mutable uint8 m_bWasDriver : 1; // set by AffectsPed (const)
  uint8 m_bForce : 1;

private:
  int8 m_eWeaponUsed;
  int8 m_nExitDoor;
  CVehicle *m_pVehicle;

public:
  CEventKnockOffBike();
  CEventKnockOffBike(CVehicle *, const CVector &, const CVector &, float, float,
                     eWeaponType, int8, const int, CPed *, const bool,
                     const bool);
  CEventKnockOffBike(const CEventKnockOffBike &);
  ~CEventKnockOffBike() override; // vtable 0
  CEventKnockOffBike &operator=(const CEventKnockOffBike &src);
  int GetEventType() const override {
    return CEventTypes::EVENT_KNOCK_OFF_BIKE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventKnockOffBike(
        m_pVehicle, m_vecColSpeed, m_vecColNormal, m_fCollisionImpulse,
        m_fPedDamage, (eWeaponType)m_eWeaponUsed, m_nDirn, m_nDownTime,
        m_pDraggingPed, m_bWasDriver, m_bForce);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                 // vtable 5
  float GetLocalSoundLevel() const override { return 60.0f; } // vtable 12
  bool IsCriminalEvent() const override;                      // vtable 7
  void ReportCriminalEvent(CPed *pPed) const override;        // vtable 8
  const CVehicle *GetVehicle() const { return m_pVehicle; }
  int GetDownTime() const { return m_nDownTime; }
  void SetPedOutCar(CPed *pPed);
  AnimationId CalcForcesAndAnims(CPed *pPed);
  bool SetPedSafePosition(CPed *pPed);
  CPed *GetDraggingPed() const { return m_pDraggingPed; }
  bool GetWasDriver() const { return m_bWasDriver; }
  void ForceKnockOffBike() { m_bForce = true; }
  eWeaponType GetWeaponUsed() { return (eWeaponType)m_eWeaponUsed; }

private:
  void From(const CEventKnockOffBike &src);
};

class CEventGunAimedAt : public CEventEditableResponse {
  CPed *m_pAggressorPed;

public:
  CEventGunAimedAt(CPed *);
  ~CEventGunAimedAt() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_GUN_AIMED_AT;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventGunAimedAt(m_pAggressorPed);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pAggressorPed;
  } // vtable 10
  bool IsCriminalEvent() const override;                           // vtable 7
  void ReportCriminalEvent(CPed *pPed) const override;             // vtable 8
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CPed *GetAggressorPed() const { return m_pAggressorPed; }
  static void AddGunAimedAtEventToVehicleOccupants(const CVehicle &vehicle,
                                                   CPed *pAggressorPed);
};

class CEventScriptCommand : public CEvent {
protected:
  int m_iTaskPriority;
  CTask *m_pTask;
  bool m_bAcceptWhenDead;

public:
  CEventScriptCommand(const int, CTask *, const bool);
  ~CEventScriptCommand() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SCRIPT_COMMAND;
  } // vtable 1
  int GetEventPriority() const override;                           // vtable 2
  int GetLifeTime() const override { return 0; }                   // vtable 3
  CEvent *Clone() const override;                                  // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool IsValid(CPed *pPed) const override;                         // vtable 14
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  virtual CTask *CloneScriptTask() const;                          // vtable 16
  int GetTaskPriority() const { return m_iTaskPriority; }
  CTask *GetTask() const { return m_pTask; }
};

class CEventInAir : public CEvent {
public:
  CEventInAir();
  ~CEventInAir() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_IN_AIR;
  } // vtable 1
  int GetEventPriority() const override;                       // vtable 2
  int GetLifeTime() const override { return 0; }               // vtable 3
  CEvent *Clone() const override { return new CEventInAir(); } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                  // vtable 5
};

class CEventVehicleDied : public CEvent {
  CVehicle *m_pDeadVehicle;
  mutable bool m_bLeavingVehicle; // set by AffectsPed (const); DWARF doesn't
                                  // record mutable
public:
  CEventVehicleDied(CVehicle *);
  ~CEventVehicleDied() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_DIED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventVehicleDied(m_pDeadVehicle);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CVehicle *GetDeadVehicle() { return m_pDeadVehicle; }
};

class CEventHealthLow : public CEventEditableResponse {
public:
  CEventHealthLow() {}
  ~CEventHealthLow() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_HEALTH_LOW;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventHealthLow();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
};

class CEventHealthReallyLow : public CEventEditableResponse {
public:
  CEventHealthReallyLow() {}
  ~CEventHealthReallyLow() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_HEALTH_REALLY_LOW;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventHealthReallyLow();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
};

class CEventLowAngerAtPlayer : public CEventEditableResponse {
public:
  CEventLowAngerAtPlayer() {}
  ~CEventLowAngerAtPlayer() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_LOW_ANGER_AT_PLAYER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventLowAngerAtPlayer();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
};

class CEventHighAngerAtPlayer : public CEventEditableResponse {
public:
  CEventHighAngerAtPlayer() {}
  ~CEventHighAngerAtPlayer() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_HIGH_ANGER_AT_PLAYER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventHighAngerAtPlayer();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
};

class CEventLeaderEnteredCarAsDriver : public CEventEditableResponse {
  CVehicle *m_pVehicle;

public:
  CEventLeaderEnteredCarAsDriver(CVehicle *pVehicle) {
    m_pVehicle = pVehicle;
    if (m_pVehicle)
      REGREF(m_pVehicle, (CEntity **)&m_pVehicle);
  }
  ~CEventLeaderEnteredCarAsDriver() override // vtable 0
  {
    if (m_pVehicle)
      CLEAN_UP_REFERENCE(m_pVehicle, (CEntity **)&m_pVehicle);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_LEADER_ENTERED_CAR_AS_DRIVER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventLeaderEnteredCarAsDriver(m_pVehicle);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override { return false; }     // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  // the body is from its inlined copy
  // (CGroupEventHandler::ComputeResponseLeaderEnteredCar)
  CVehicle *GetVehicle() const { return m_pVehicle; }
};

class CEventLeaderExitedCarAsDriver : public CEventEditableResponse {
public:
  CEventLeaderExitedCarAsDriver() {}
  // the PC's destructor stores the vtable, so it's declared
  ~CEventLeaderExitedCarAsDriver() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_LEADER_EXITED_CAR_AS_DRIVER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventLeaderExitedCarAsDriver();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override { return false; }     // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
};

class CEventLeaderQuitEnteringCarAsDriver : public CEvent {
public:
  CEventLeaderQuitEnteringCarAsDriver() {}
  // the PC's destructor stores the vtable, so it's declared
  ~CEventLeaderQuitEnteringCarAsDriver() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_LEADER_QUIT_ENTERING_CAR_AS_DRIVER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventLeaderQuitEnteringCarAsDriver();
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return false; }     // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
};

class CEventOnFire : public CEvent {
public:
  CEventOnFire() {}
  // user-declared on PC: CEventScanner::ScanForEvents stores the vtable again
  // before CEvent's destructor; after the constructor, where libGTASA's DWARF
  // declares it (Events.h:2090)
  ~CEventOnFire() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_ON_FIRE;
  } // vtable 1
  int GetEventPriority() const override;                        // vtable 2
  int GetLifeTime() const override { return 0; }                // vtable 3
  CEvent *Clone() const override { return new CEventOnFire(); } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                   // vtable 5
  float GetLocalSoundLevel() const override { return 60.0f; }   // vtable 12
};

class CEventVehicleOnFire : public CEventEditableResponse {
  CVehicle *m_pVehicleOnFire;

public:
  CEventVehicleOnFire(CVehicle *);
  ~CEventVehicleOnFire() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_ON_FIRE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventVehicleOnFire(m_pVehicleOnFire);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                 // vtable 5
  float GetLocalSoundLevel() const override { return 60.0f; } // vtable 12
  CVehicle *GetVehicleOnFire() const { return m_pVehicleOnFire; }
};

class CEventPotentialWalkIntoBuilding : public CEventBuildingCollision {
public:
  CEventPotentialWalkIntoBuilding(const CBuilding *pBuilding,
                                  const CVector &vNormal, const CVector &vPos,
                                  const int iMoveState)
      : CEventBuildingCollision(0, 0.0f, pBuilding, vNormal, vPos, iMoveState) {
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_WALK_INTO_BUILDING;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *Clone() const override {
    return new CEventPotentialWalkIntoBuilding(m_pBuilding, m_vNormal, m_vPos,
                                               m_iMoveState);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
};

class CEventHitByWaterCannon : public CEvent {
  CVector m_vPos;
  CVector m_vVel;

public:
  CEventHitByWaterCannon(const CVector &, const CVector &);
  ~CEventHitByWaterCannon() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_HIT_BY_WATER_CANNON;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventHitByWaterCannon(m_vPos, m_vVel);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                 // vtable 5
  float GetLocalSoundLevel() const override { return 55.0f; } // vtable 12
  const CVector &GetPosition() const { return m_vPos; }
  const CVector &GetVelocity() const { return m_vVel; }
};

class CEventInWater : public CEvent {
  float m_fBuoyancyFraction;

public:
  CEventInWater(float);
  ~CEventInWater() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_IN_WATER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventInWater(m_fBuoyancyFraction);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  float GetBuoyancyFraction() { return m_fBuoyancyFraction; }
};

class CEventStuckInAir : public CEvent {
  CPed *m_pPed;

public:
  CEventStuckInAir(CPed *);
  ~CEventStuckInAir() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_STUCK_IN_AIR;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventStuckInAir(m_pPed);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
};

class CEventInteriorUseInfo : public CEvent {
public:
  InteriorInfo_t *m_pInteriorInfo; // 0x0c
  Interior_c *m_pInterior;         // 0x10
  int32 m_duration;                // 0x14
  bool8 m_doInstantly;             // 0x18
  CEventInteriorUseInfo(InteriorInfo_t *pInteriorInfo, Interior_c *pInterior,
                        int32 duration, bool8 doInstantly) {
    m_pInteriorInfo = pInteriorInfo;
    m_pInterior = pInterior;
    m_duration = duration;
    m_doInstantly = doInstantly;
  }
  ~CEventInteriorUseInfo() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_INTERIOR_USE_INFO;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventInteriorUseInfo(m_pInteriorInfo, m_pInterior, m_duration,
                                     m_doInstantly);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
  bool IsValid(CPed *pPed) const override;                    // vtable 14
};

class CEventSignalAtPed : public CEvent {
public:
  CPed *m_pPed;
  int32 m_initialPause;
  bool8 m_playAnimAtEnd;
  CEventSignalAtPed(CPed *pPed, int32 initialPause, bool8 playAnimAtEnd) {
    m_pPed = pPed;
    if (m_pPed)
      REGREF(m_pPed, (CEntity **)&m_pPed);
    m_initialPause = initialPause;
    m_playAnimAtEnd = playAnimAtEnd;
  }
  ~CEventSignalAtPed() override // vtable 0
  {
    if (m_pPed)
      CLEAN_UP_REFERENCE(m_pPed, (CEntity **)&m_pPed);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_SIGNAL_AT_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventSignalAtPed(m_pPed, m_initialPause, m_playAnimAtEnd);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
  bool IsValid(CPed *pPed) const override;                    // vtable 14
};

class CEventLeanOnVehicle : public CEvent {
public:
  CVehicle *m_pVehicle;
  int32 m_time;
  CEventLeanOnVehicle(CVehicle *pVehicle, int32 time) {
    m_pVehicle = pVehicle;
    m_time = time;
    if (m_pVehicle)
      REGREF(m_pVehicle, (CEntity **)&m_pVehicle);
  }
  ~CEventLeanOnVehicle() override // vtable 0
  {
    if (m_pVehicle)
      CLEAN_UP_REFERENCE(m_pVehicle, (CEntity **)&m_pVehicle);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_LEAN_ON_CAR;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventLeanOnVehicle(m_pVehicle, m_time);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
  bool IsValid(CPed *pPed) const override;                    // vtable 14
};

class CEventPassObject : public CEvent {
public:
  CPed *m_pPed;
  bool8 m_isPasser;
  CEventPassObject(CPed *pPed, bool8 isPasser) {
    m_pPed = pPed;
    if (m_pPed)
      REGREF(m_pPed, (CEntity **)&m_pPed);
    m_isPasser = isPasser;
  }
  ~CEventPassObject() override // vtable 0
  {
    if (m_pPed)
      CLEAN_UP_REFERENCE(m_pPed, (CEntity **)&m_pPed);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_PASS_OBJECT;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventPassObject(m_pPed, m_isPasser);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
  bool IsValid(CPed *pPed) const override;                    // vtable 14
};

class CEventNewGangMember : public CEvent {
public:
  CPed *m_pPed;
  CEventNewGangMember(CPed *pPed) : m_pPed(pPed) {
    if (m_pPed)
      REGREF(m_pPed, (CEntity **)&m_pPed);
  }
  ~CEventNewGangMember() override // vtable 0
  {
    if (m_pPed)
      CLEAN_UP_REFERENCE(m_pPed, (CEntity **)&m_pPed);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_NEW_GANG_MEMBER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventNewGangMember(m_pPed);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
};

class CEventDontJoinPlayerGroup : public CEvent {
public:
  CPed *m_pPed;
  CEventDontJoinPlayerGroup(CPed *pPed) : m_pPed(pPed) {
    if (m_pPed)
      REGREF(m_pPed, (CEntity **)&m_pPed);
  }
  ~CEventDontJoinPlayerGroup() override // vtable 0
  {
    if (m_pPed)
      CLEAN_UP_REFERENCE(m_pPed, (CEntity **)&m_pPed);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_DONT_JOIN_GROUP;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventDontJoinPlayerGroup(m_pPed);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
};

class CEventCreatePartnerTask : public CEvent {
public:
  int32 m_type;
  CPed *m_pPartner;
  bool8 m_isLeader;
  float m_meetDist;
  CEventCreatePartnerTask(int32 type, CPed *pPartner, bool8 isLeader,
                          float meetDist) {
    m_type = type;
    m_pPartner = pPartner;
    m_isLeader = isLeader;
    m_meetDist = meetDist;
    if (m_pPartner)
      REGREF(m_pPartner, (CEntity **)&m_pPartner);
  }
  ~CEventCreatePartnerTask() override // vtable 0
  {
    if (m_pPartner)
      CLEAN_UP_REFERENCE(m_pPartner, (CEntity **)&m_pPartner);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_CREATE_PARTNER_TASK;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventCreatePartnerTask(m_type, m_pPartner, m_isLeader,
                                       m_meetDist);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
};

class CEventCopCarBeingStolen : public CEvent {
  CPed *m_pCriminal;
  CVehicle *m_pTargetVehicle;

public:
  CEventCopCarBeingStolen(CPed *, CVehicle *);
  ~CEventCopCarBeingStolen() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_COP_CAR_BEING_STOLEN;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventCopCarBeingStolen(m_pCriminal, m_pTargetVehicle);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CPed *GetCriminal() const { return m_pCriminal; }
  CVehicle *GetTargetVehicle() const { return m_pTargetVehicle; }
};

class CEventVehicleDamage : public CEventEditableResponse {
protected:
  CVehicle *m_pVehicle;
  CEntity *m_pInflictor;
  eWeaponType m_eWeaponUsed;

public:
  CEventVehicleDamage(CVehicle *, CEntity *, const eWeaponType);
  ~CEventVehicleDamage() override;                            // vtable 0
  int GetEventPriority() const override;                      // vtable 2
  int GetLifeTime() const override { return 0; }              // vtable 3
  bool AffectsPed(CPed *pPed) const override;                 // vtable 5
  float GetLocalSoundLevel() const override { return 55.0f; } // vtable 12
  CEntity *GetSourceEntity() const override;                  // vtable 10
  bool IsCriminalEvent() const override;                      // vtable 7
  void ReportCriminalEvent(CPed *pPed) const override;        // vtable 8
  CVehicle *GetVehicle() const { return m_pVehicle; }
  CEntity *GetInflictor() const { return m_pInflictor; }
  eWeaponType GetWeaponUsed() const { return m_eWeaponUsed; }
};

class CEventVehicleDamageCollision : public CEventVehicleDamage {
public:
  CEventVehicleDamageCollision(CVehicle *pVehicle, CEntity *pInflictor,
                               const eWeaponType weaponUsed)
      : CEventVehicleDamage(pVehicle, pInflictor, weaponUsed) {}
  ~CEventVehicleDamageCollision() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_DAMAGE_COLLISION;
  } // vtable 1
  CEvent *CloneEditable() const override {
    return new CEventVehicleDamageCollision(m_pVehicle, m_pInflictor,
                                            m_eWeaponUsed);
  } // vtable 16
};

class CEventVehicleDamageWeapon : public CEventVehicleDamage {
public:
  CEventVehicleDamageWeapon(CVehicle *pVehicle, CEntity *pInflictor,
                            const eWeaponType weaponUsed)
      : CEventVehicleDamage(pVehicle, pInflictor, weaponUsed) {}
  ~CEventVehicleDamageWeapon() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_VEHICLE_DAMAGE_WEAPON;
  } // vtable 1
  CEvent *CloneEditable() const override {
    return new CEventVehicleDamageWeapon(m_pVehicle, m_pInflictor,
                                         m_eWeaponUsed);
  } // vtable 16
};

class CEventSpecial : public CEventEditableResponse {
public:
  CEventSpecial();
  ~CEventSpecial() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SPECIAL;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventSpecial();
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override { return true; } // vtable 5
};

class CEventGotKnockedOverByCar : public CEventEditableResponse {
  CVehicle *m_pVehicle;

public:
  CEventGotKnockedOverByCar(CVehicle *);
  ~CEventGotKnockedOverByCar() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_GOT_KNOCKED_OVER_BY_CAR;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventGotKnockedOverByCar(m_pVehicle);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                 // vtable 5
  float GetLocalSoundLevel() const override { return 55.0f; } // vtable 12
  CEntity *GetSourceEntity() const override;                  // vtable 10
  CVehicle *GetVehicle() const { return m_pVehicle; }
};

class CEventCarUpsideDown : public CEvent {
  CVehicle *m_pVehicle;

public:
  CEventCarUpsideDown(CVehicle *);
  ~CEventCarUpsideDown() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_CAR_UPSIDE_DOWN;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventCarUpsideDown(m_pVehicle);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CVehicle *GetVehicle() const { return m_pVehicle; }
};

class CEventPotentialWalkIntoFire : public CEventEditableResponse {
  CVector m_vFirePos;
  float m_fStrength;
  float m_fFireRadius;
  int m_iMoveState;

public:
  CEventPotentialWalkIntoFire(const CVector &, const float, const int);
  ~CEventPotentialWalkIntoFire() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_POTENTIAL_WALK_INTO_FIRE;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventPotentialWalkIntoFire(m_vFirePos, m_fStrength,
                                           m_iMoveState);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  const CVector &GetFirePos() const { return m_vFirePos; }
  float GetStrength() const;
  float GetFireRadius() const { return m_fFireRadius; }
  int GetMoveState() const { return m_iMoveState; }
};

class CEventFireNearby : public CEventEditableResponse {
  CVector m_vFirePos;

public:
  CEventFireNearby(const CVector &);
  ~CEventFireNearby() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_FIRE_NEARBY;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventFireNearby(m_vFirePos);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  const CVector &GetFirePos() const;
};

class CEventGunShotWhizzedBy : public CEventGunShot {
public:
  static float ms_fThresholdDist;
  CEventGunShotWhizzedBy(CEntity *, const CVector &, const CVector &,
                         const bool);
  ~CEventGunShotWhizzedBy() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SHOT_FIRED_WHIZZED_BY;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventGunShotWhizzedBy(m_pFiringEntity, m_vShotOrigin,
                                      m_vShotTarget, m_bSilent);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
};

class CEventSoundLoud : public CEventEditableResponse {
  CEntity *m_pEntityMakingSound;
  float m_Volume;

public:
  CEventSoundLoud(CEntity &entityMakingSound, float fVolume) {
    m_pEntityMakingSound = &entityMakingSound;
    m_Volume = fVolume;
    if (m_pEntityMakingSound)
      REGREF(m_pEntityMakingSound, &m_pEntityMakingSound);
  }
  ~CEventSoundLoud() override // vtable 0
  {
    if (m_pEntityMakingSound)
      CLEAN_UP_REFERENCE(m_pEntityMakingSound, &m_pEntityMakingSound);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_SOUND_LOUD;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventSoundLoud(*m_pEntityMakingSound, m_Volume);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pEntityMakingSound;
  } // vtable 10
  float GetLocalSoundLevel() const override { return m_Volume; } // vtable 12
  float GetVolume() const;
};

class CEventSoundQuiet : public CEventEditableResponse {
  CEntity *m_pEntityMakingSound;
  float m_Volume;
  int m_iTimeHeard;
  CVector m_vTargetPosAtHeardTime;

public:
  CEventSoundQuiet(CEntity *pEntityMakingSound, float Volume,
                   const int iTimeHeard, const CVector &vTargetPosAtHeardTime) {
    m_pEntityMakingSound = pEntityMakingSound;
    m_Volume = Volume;
    m_iTimeHeard = iTimeHeard;
    m_vTargetPosAtHeardTime = vTargetPosAtHeardTime;
    if (m_pEntityMakingSound)
      REGREF(m_pEntityMakingSound, &m_pEntityMakingSound);
    if (m_iTimeHeard == -1) {
      m_iTimeHeard = CTimer::GetTimeInMilliseconds();
      m_vTargetPosAtHeardTime = m_pEntityMakingSound->GetPosition();
    }
  }
  ~CEventSoundQuiet() override // vtable 0
  {
    if (m_pEntityMakingSound)
      CLEAN_UP_REFERENCE(m_pEntityMakingSound, &m_pEntityMakingSound);
  }
  int GetEventType() const override {
    return CEventTypes::EVENT_SOUND_QUIET;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventSoundQuiet(m_pEntityMakingSound, m_Volume, m_iTimeHeard,
                                m_vTargetPosAtHeardTime);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pEntityMakingSound;
  } // vtable 10
  float GetLocalSoundLevel() const override { return m_Volume; } // vtable 12
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
  float GetVolume() const;
  int GetTimeHeard() const { return m_iTimeHeard; }
  const CVector &GetTargetPosAtHeardTime() const {
    return m_vTargetPosAtHeardTime;
  }
};

class CEventSeenPanickedPed : public CEventEditableResponse {
  CPed *m_pPanickedPed;

public:
  CEventSeenPanickedPed(CPed *);
  ~CEventSeenPanickedPed() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_SEEN_PANICKED_PED;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventSeenPanickedPed(m_pPanickedPed);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override; // vtable 5
  CEntity *GetSourceEntity() const override {
    return m_pPanickedPed;
  } // vtable 10
};

class CEventAreaCodes : public CEvent {
protected:
  CPed *m_pTargetPed;

public:
  CEventAreaCodes(CPed *);
  ~CEventAreaCodes() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_AREA_CODES;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventAreaCodes(m_pTargetPed);
  } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  CPed *GetTargetPed() const { return m_pTargetPed; }
};

class CEventLeaderEntryExit : public CEventAreaCodes {
public:
  CEventLeaderEntryExit(CPed *pTargetPed) : CEventAreaCodes(pTargetPed) {}
  ~CEventLeaderEntryExit() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_LEADER_ENTRY_EXIT;
  } // vtable 1
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *Clone() const override {
    return new CEventLeaderEntryExit(m_pTargetPed);
  } // vtable 4
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  bool CanBeInterruptedBySameEvent() const override {
    return true;
  } // vtable 15
};

class CEventPlayerCommandToGroup : public CEventEditableResponse {
protected:
  int m_iType;
  CPed *m_pPed;

public:
  CEventPlayerCommandToGroup(const int, CPed *);
  ~CEventPlayerCommandToGroup() override;                          // vtable 0
  int GetLifeTime() const override { return 0; }                   // vtable 3
  bool AffectsPed(CPed *pPed) const override { return false; }     // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override;       // vtable 6
  CEntity *GetSourceEntity() const override { return m_pPed; }     // vtable 10
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
  int GetCommandType() const { return m_iType; }
  CPed *GetSourcePed() const { return m_pPed; }
  // m_iType's commands: the DWARF's anonymous enum in the class
  // (Events.h:3275), as Android's Events.h has it
  enum {
    GROUP_COMMAND_ATTACK,
    GROUP_COMMAND_RETREAT,
    GROUP_COMMAND_GATHER,
  };
};

class CEventPlayerCommandToGroupAttack : public CEventPlayerCommandToGroup {
public:
  CEventPlayerCommandToGroupAttack(CPed *pPed)
      : CEventPlayerCommandToGroup(GROUP_COMMAND_ATTACK, pPed) {}
  ~CEventPlayerCommandToGroupAttack() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PLAYER_COMMAND_TO_GROUP;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventPlayerCommandToGroupAttack(m_pPed);
  } // vtable 16
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override; // vtable 6
};

class CEventPlayerCommandToGroupGather : public CEventPlayerCommandToGroup {
public:
  CEventPlayerCommandToGroupGather(CPed *pPed)
      : CEventPlayerCommandToGroup(GROUP_COMMAND_GATHER, pPed) {}
  ~CEventPlayerCommandToGroupGather() override {} // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_PLAYER_COMMAND_TO_GROUP_GATHER;
  } // vtable 1
  int GetEventPriority() const override; // vtable 2
  CEvent *CloneEditable() const override {
    return new CEventPlayerCommandToGroupGather(m_pPed);
  } // vtable 16
};

class CEventEscalator : public CEvent {
public:
  int GetEventType() const override {
    return CEventTypes::EVENT_ON_ESCALATOR;
  } // vtable 1
  int GetEventPriority() const override;                           // vtable 2
  int GetLifeTime() const override { return 0; }                   // vtable 3
  CEvent *Clone() const override { return new CEventEscalator(); } // vtable 4
  bool AffectsPed(CPed *pPed) const override;                      // vtable 5
  bool TakesPriorityOver(const CEvent &otherEvent) const override; // vtable 11
};

class CEventDanger : public CEventEditableResponse {
  CEntity *m_pDangerousEntity;
  float m_dangerRadius;

public:
  CEventDanger(CEntity *, float);
  ~CEventDanger() override; // vtable 0
  int GetEventType() const override {
    return CEventTypes::EVENT_DANGER;
  } // vtable 1
  int GetEventPriority() const override;         // vtable 2
  int GetLifeTime() const override { return 0; } // vtable 3
  CEvent *CloneEditable() const override {
    return new CEventDanger(m_pDangerousEntity, m_dangerRadius);
  } // vtable 16
  bool AffectsPed(CPed *pPed) const override;                // vtable 5
  bool AffectsPedGroup(CPedGroup *pPedGroup) const override; // vtable 6
  CEntity *GetSourceEntity() const override;                 // vtable 10
  CEntity *GetDangerousEntity() const { return m_pDangerousEntity; }
};

// The priorities are defined out of their classes, after all of them, in the
// original's order: libGTASA's DWARF has them at Events.h:3532-3612, as
// Android's Events.h does. That's why the original writes a GetEventPriority
// copy after its class's other virtual copies (Events.obj: CEventGunShot
// 4ac6b0-4ac700, then 4ac710), and after every class's copies in a unit whose
// constructors are inline (PedIntelligence.obj 5ff870-5ff910, in this order).
// Each body here costs one more symbol number than one in its class, so the
// seventy move every later symbol by +6; the queues' declarations taken back
// above pay for it. Each priority is its class's own (a higher one takes over a
// lower one, TakesPriorityOver), written as a number as Android writes them:
// the getter names it (#4452).
inline int CEventDanger::GetEventPriority() const { return 20; }
inline int CEventEscalator::GetEventPriority() const { return 56; }
inline int CEventVehicleOnFire::GetEventPriority() const { return 54; }
inline int CEventSeenCop::GetEventPriority() const { return 21; }
inline int CEventNewGangMember::GetEventPriority() const { return 42; }
inline int CEventDontJoinPlayerGroup::GetEventPriority() const { return 43; }
inline int CEventAreaCodes::GetEventPriority() const { return 55; }
inline int CEventSeenPanickedPed::GetEventPriority() const { return 13; }
inline int CEventDeath::GetEventPriority() const { return 73; }
inline int CEventLeaderQuitEnteringCarAsDriver::GetEventPriority() const {
  return 48;
}
inline int CEventLeaderExitedCarAsDriver::GetEventPriority() const {
  return 47;
}
inline int CEventDamage::GetEventPriority() const { return 65; }
inline int CEventPlayerCommandToGroupGather::GetEventPriority() const {
  return 45;
}
inline int CEventPlayerCommandToGroupAttack::GetEventPriority() const {
  return 44;
}
inline int CEventLeaderEnteredCarAsDriver::GetEventPriority() const {
  return 46;
}
inline int CEventRevived::GetEventPriority() const { return 74; }
inline int CEventHitByWaterCannon::GetEventPriority() const { return 64; }
inline int CEventInWater::GetEventPriority() const { return 62; }
inline int CEventPotentialGetRunOver::GetEventPriority() const { return 51; }
inline int CEventKnockOffBike::GetEventPriority() const { return 70; }
inline int CEventInAir::GetEventPriority() const { return 61; }
inline int CEventVehicleDied::GetEventPriority() const { return 72; }
inline int CEventVehicleCollision::GetEventPriority() const { return 58; }
inline int CEventPedCollisionWithPed::GetEventPriority() const { return 60; }
inline int CEventObjectCollision::GetEventPriority() const { return 57; }
inline int CEventBuildingCollision::GetEventPriority() const { return 59; }
inline int CEventSpecial::GetEventPriority() const { return 52; }
inline int CEventOnFire::GetEventPriority() const { return 66; }
inline int CEventGunShot::GetEventPriority() const { return 35; }
inline int CEventGunShotWhizzedBy::GetEventPriority() const { return 36; }
inline int CEventGotKnockedOverByCar::GetEventPriority() const { return 37; }
inline int CEventCopCarBeingStolen::GetEventPriority() const { return 38; }
inline int CEventPotentialWalkIntoObject::GetEventPriority() const {
  return 27;
}
inline int CEventPotentialWalkIntoPed::GetEventPriority() const { return 28; }
inline int CEventAcquaintancePedHateBadlyLit::GetEventPriority() const {
  return 25;
}
inline int CEventAcquaintancePedHate::GetEventPriority() const { return 26; }
inline int CEventAcquaintancePedRespect::GetEventPriority() const { return 23; }
inline int CEventAcquaintancePedLike::GetEventPriority() const { return 22; }
inline int CEventAcquaintancePedDislike::GetEventPriority() const { return 24; }
inline int CEventVehicleThreat::GetEventPriority() const { return 19; }
inline int CEventDraggedOutCar::GetEventPriority() const { return 40; }
inline int CEventDeadPed::GetEventPriority() const { return 15; }
inline int CEventPotentialWalkIntoVehicle::GetEventPriority() const {
  return 29;
}
inline int CEventHealthReallyLow::GetEventPriority() const { return 69; }
inline int CEventHighAngerAtPlayer::GetEventPriority() const { return 34; }
inline int CEventHealthLow::GetEventPriority() const { return 68; }
inline int CEventLowAngerAtPlayer::GetEventPriority() const { return 33; }
inline int CEventPedEnteredMyVehicle::GetEventPriority() const { return 39; }
inline int CEventPotentialWalkIntoBuilding::GetEventPriority() const {
  return 30;
}
inline int CEventPotentialWalkIntoFire::GetEventPriority() const { return 31; }
inline int CEventFireNearby::GetEventPriority() const { return 17; }
inline int CEventVehicleHitAndRun::GetEventPriority() const { return 14; }
inline int CEventInteriorUseInfo::GetEventPriority() const { return 9; }
inline int CEventSignalAtPed::GetEventPriority() const { return 10; }
inline int CEventLeanOnVehicle::GetEventPriority() const { return 12; }
inline int CEventPassObject::GetEventPriority() const { return 11; }
inline int CEventCreatePartnerTask::GetEventPriority() const { return 6; }
inline int CEventGroupEvent::GetEventPriority() const { return 41; }
inline int CEventChatPartner::GetEventPriority() const { return 5; }
inline int CEventSexyPed::GetEventPriority() const { return 4; }
inline int CEventSexyVehicle::GetEventPriority() const { return 3; }
inline int CEventPedToFlee::GetEventPriority() const { return 2; }
inline int CEventPedToChase::GetEventPriority() const { return 1; }
inline int CEventAttractor::GetEventPriority() const { return 0; }
inline int CEventVehicleToSteal::GetEventPriority() const { return 7; }
inline int CEventGunAimedAt::GetEventPriority() const { return 50; }
inline int CEventVehicleDamage::GetEventPriority() const { return 49; }
inline int CEventCarUpsideDown::GetEventPriority() const { return 18; }
inline int CEventSoundLoud::GetEventPriority() const { return 16; }
inline int CEventSoundQuiet::GetEventPriority() const { return 8; }
