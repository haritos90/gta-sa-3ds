#pragma once

#include "../Core/dma.h"
#include <rpworld.h>
#include <rwcore.h>

#define MAX_NUM_TAGS 150
#define TAG_SPRAYED_ALPHA 228
#define TAG_MESSAGE_TIME                                                       \
  5000 // real name unknown: the tags-sprayed message's, when one is sprayed
#define TAG_MATERIAL_INDEX                                                     \
  1 // real name unknown: the tag's own material, the geometry's second

class CEntity;
class CRect;
class CVector;

class CTagManager {
public:
  typedef struct {
    CEntity *m_pEntity;
    uint8 m_alpha;
  } TagDesc;

private:
  static CTagManager::TagDesc ms_tagDesc[MAX_NUM_TAGS];
  static uint32 ms_numTags;
  static uint32 ms_numTagged;

public:
  static void Init();
  static void ShutdownForRestart();
  static bool IsTag(const CEntity *pEntity);
  static void SetAlpha(CEntity *pEntity, uint8 alpha);
  static UInt8 GetAlpha(CEntity *pEntity);
  static uint8 GetAlpha(RpAtomic *pAtomic);
  static void ResetAlpha(CEntity *pEntity);
  static uint32 GetNumTags() { return ms_numTags; }
  static CVector &GetTagPos(int32 i);
  static void SetupAtomic(RpAtomic *pAtomic);
  static void AddTag(CEntity *pEntity);
  static int GetPercentageTaggedInArea(CRect &area);
  static int GetPercentageTagged();
  static uint32 GetNumTagged() { return ms_numTagged; }
  static void UpdateNumTagged();
  static void SetAlphaInArea(CRect &area, uint8 alpha);
  static CEntity *GetNearestTag(const CVector &posn);
  static void RenderTagForPC(RpAtomic *pAtomic);
  static bool Save();
  static bool Load();

private:
  static void SetAlpha(RpAtomic *pAtomic, uint8 alpha);
  static CTagManager::TagDesc *FindTagDesc(CEntity *pEntity);
};
