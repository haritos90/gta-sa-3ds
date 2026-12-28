#pragma once

#include "../Core/dma.h"

class CPed;

// the records a CPlayerRelationshipRecorder keeps. libGTASA's DWARF has the
// name, as an enumerator of an anonymous enum in the class
// (PlayerRelationships.h:24)
#define MAX_PLAYER_RELATIONSHIPS 16
// RecordRelationshipWithPlayer's record types: a ped killing or following the
// player, and one fleeing the player (the original asks IsKillPedTask for
// both). Real names unknown: Android has the literals
#define PLAYER_RELATIONSHIP_KILL_OR_FOLLOW 3 // real name unknown
#define PLAYER_RELATIONSHIP_FLEE 7           // real name unknown

class CPlayerRelationshipRecord {
public:
  const CPed *m_pPed;
  uint8 m_iType;
};

class CPlayerRelationshipRecorder {
  CPlayerRelationshipRecord m_records[MAX_PLAYER_RELATIONSHIPS];

public:
  ~CPlayerRelationshipRecorder();
  void RecordRelationshipWithPlayer(const CPed *pPed);
  uint8 GetRelationshipWithPlayer(const CPed *pPed) const;
  void ClearRelationshipWithPlayer(const CPed *pPed);
  void Flush();

private:
  CPlayerRelationshipRecorder();
  void AddRelationship(const CPed *pPed, const int iType);

  friend CPlayerRelationshipRecorder *GetPlayerRelationshipRecorder();
};

CPlayerRelationshipRecorder *GetPlayerRelationshipRecorder();
