// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Effects/fxList.h"

class CEntity;
class CEntryExit;
class CPed;
class CVector;
struct InteriorInfo_t;
class Interior_c;

// a group's interiors, and its peds (m_pPeds, m_pPedsToRemove)
#define MAX_GROUP_INTERIORS 8      // real name unknown
#define MAX_INTERIOR_GROUP_PEDS 16 // real name unknown

// Android's names (its InteriorGroup.h)
// InteriorGroup_c::m_groupType (-1: none of these), which picks the peds and
// the animation block (InteriorManager_c::AreAnimsLoaded takes one too). Not in
// the DWARF: names ours (unconfirmed).
#define INTGROUP_HOUSE 0  // has a lounge: "int_house"
#define INTGROUP_SHOP 1   // a shop or off-licence: "int_shop"
#define INTGROUP_OFFICE 2 // "int_office"

class InteriorGroup_c : public ListItem_c {
  CEntity *m_pEntity;
  int8 m_id;
  int8 m_groupId;
  int8 m_groupType;
  int8 m_numInteriors;
  Interior_c *m_pInteriors[MAX_GROUP_INTERIORS];
  CEntryExit *m_pEntryExit;
  bool8 m_isVisible;
  bool8 m_lastIsVisible;
  int8 m_numPeds;
  CPed *m_pPeds[MAX_INTERIOR_GROUP_PEDS];
  CPed *m_pPedsToRemove[MAX_INTERIOR_GROUP_PEDS];
  bool8 m_pathsSetup;
  bool8 m_pedsSetup;
  bool8 m_animsReferenced;
  // InteriorManager_c::Init sets m_id (not in the DWARF: friends never are)
  friend class InteriorManager_c;

public:
  void Init(CEntity *pEntity, int32 groupId);
  void Exit();
  void Update();
  void AddInterior(Interior_c *pInterior);
  bool8 RemoveInterior(Interior_c *pInterior);
  Interior_c *GetRandomInterior();
  int32 GetNumInteriorInfos(int32 infoType);
  bool8 FindInteriorInfo(int32 infoType, InteriorInfo_t **ppInteriorInfo,
                         Interior_c **ppInterior);
  bool8 FindClosestInteriorInfo(int32 infoType, CVector pos, float range,
                                InteriorInfo_t **ppInteriorInfo,
                                Interior_c **ppInterior, float *distSq);
  CPed *GetPed(int32 id);
  void MarkPedForRemoval(CPed *pPed);
  CEntity *GetEntity();
  CEntryExit *GetEntryExitPtr();

private:
  void Setup();
  bool8 ArePathsLoaded();
  void SetupPaths();
  void SetupPeds();
  void SetupHousePeds();
  void SetupOfficePeds();
  void SetupShopPeds();
  void RemovePed(CPed *pPed);
  void UpdatePeds();
  void UpdateHousePeds();
  void UpdateShopPeds();
  void UpdateOfficePeds();
  void ReferenceAnims();
  void DereferenceAnims();
  bool8 ContainsInteriorType(int32 interiorType);
  void CalcIsVisible();
};
