// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Effects/fxList.h"
#include "../Maths/Rect.h"
#include "../Maths/Vector.h"
#include "Interior.h"
#include "InteriorGroup.h"

class C2dEffect;
class CEntity;
class CEntryExit;
class CPed;
class CVector;
class InteriorGroup_c;
class Interior_c;

// the interior manager's interiors and groups, the interiors that set up
// stealable objects and the stealable objects, the peds' alive flags, an
// interior effect's 2d effects, and the effects InteriorManager_c::Update looks
// at
#define MAX_INTERIORS 8                 // real name unknown
#define MAX_INTERIOR_GROUPS 8           // real name unknown
#define MAX_STEAL_INFO_SETUP_IDS 64     // real name unknown
#define MAX_STEALABLE_INFOS 32          // real name unknown
#define MAX_INTERIOR_PEDS 16            // real name unknown
#define MAX_INTERIOR_EFFECT_PARTS 8     // real name unknown
#define MAX_VISIBLE_INTERIOR_EFFECTS 32 // real name unknown
// GetVisibleEffects looks at the objects within this range of the camera, and
// Update keeps the nearest of their effects, up to this many effect parts in
// all and within this distance of the camera (PruneVisibleEffects)
#define INTERIOR_EFFECTS_SEARCH_RANGE 100.0f // real name unknown
#define INTERIOR_EFFECTS_KEPT_PARTS 8        // real name unknown
#define INTERIOR_EFFECTS_KEPT_DIST 20.0f     // real name unknown
// Interior_c::AddPickups adds an interior's pickups at most this often (ms),
// and Init starts the clock that long ago. Real name unknown: Android has the
// literal
#define INTERIOR_PICKUPS_INTERVAL 180000 // real name unknown

typedef struct {
  CEntity *pEntity;
  int32 numEffects;
  C2dEffect *pEffects[MAX_INTERIOR_EFFECT_PARTS];
  int32 effectIds[MAX_INTERIOR_EFFECT_PARTS];
  float distSq;
  bool8 culled;
} InteriorEffectInfo_t;

typedef struct {
  CEntity *pEntity;
  int32 modelIndex;
  int32 interiorId;
  CVector pos;
  bool8 isStolen;
} StealableInfo_t;

class InteriorManager_c {
  // not in the DWARF (friends never are): the groups read the ped lists
  friend class InteriorGroup_c;
  friend class Interior_c;

  Interior_c m_interiors[MAX_INTERIORS];
  List_c m_interiorPool;
  InteriorGroup_c m_interiorGroups[MAX_INTERIOR_GROUPS];
  List_c m_interiorGroupList;
  List_c m_interiorGroupPool;
  int32 m_numStealInfosIds;
  int32 m_stealInfoSetupIds[MAX_STEAL_INFO_SETUP_IDS];
  int32 m_numStealableObjects;
  StealableInfo_t m_stealableInfos[MAX_STEALABLE_INFOS];
  bool8 m_pedsAlive[MAX_INTERIOR_PEDS];
  CEntryExit *m_pEntryExit;
  CRect m_entryExitRect;
  bool8 m_freeze;
  bool8 m_active;
  bool8 m_activePeds;
  int32 m_timeLastPickupsGenerated;

public:
  bool8 Init();
  void Exit();
  bool Update();
  void Freeze(bool8 freeze);
  void Activate(bool8 active);
  void ActivatePeds(bool8 active);
  bool8 GetBoundingBox(CEntity *pEntity, CVector *pCorners);
  bool8 AreAnimsLoaded(int32 groupType);
  void SetEntryExitPtr(CEntryExit *pEntryExit);
  InteriorGroup_c *GetPedsInteriorGroup(CPed *pPed);
  Interior_c *GetPedsInterior(CPed *pPed);
  Interior_c *GetVectorsInterior(CVector *pVector);
  bool8 IsGroupActive(int32 groupId);
  bool8 HasInteriorHadStealDataSetup(Interior_c *pInterior);
  int32 FindStealableObjectId(int32 interiorId, int32 modelIndex, CVector pos);
  int32 FindStealableObjectId(CEntity *pEntity);
  void SetStealableObjectStolen(CEntity *pEntity, bool8 isStolen);
  Interior_c *GetInteriorFromPool();
  void ReturnInteriorToPool(Interior_c *pInterior);

private:
  int32 GetVisibleEffects(InteriorEffectInfo_t *pInteriorEffectInfos,
                          int32 maxSize);
  bool8 IsInteriorEffectVisible(C2dEffect *pEffect, CEntity *pEntity);
  void AddSameGroupEffectInfos(InteriorEffectInfo_t *pInteriorEffectInfo,
                               int32 maxSize);
  void PruneVisibleEffects(InteriorEffectInfo_t *pInteriorEffectInfos,
                           int32 numInfos, int32 reqdNumInfos, float maxDist);
};

// defined in InteriorManager.cpp
extern InteriorManager_c g_interiorMan;
