#include "FurnitureManager.h"
#include "../Core/General.h"

FurnitureManager_c g_furnitureMan;

uint16 g_currSubGroupId;
FurnitureSubGroup_c g_subGroupStore[MAX_FURNITURE_SUBGROUPS];

uint16 g_currFurnitureId;
Furniture_c g_furnitureStore[MAX_FURNITURE];

Furniture_c *FurnitureSubGroup_c::GetFurniture(int16 refId, uint8 rating) {
  if (refId > -1) {
    Furniture_c *pFurn = (Furniture_c *)m_furnitureList.GetHead();
    while (pFurn) {
      if (pFurn->m_refId == refId)
        return pFurn;
      pFurn = (Furniture_c *)m_furnitureList.GetNext(pFurn);
    }
  } else {
    int32 itemReqd;

    // #5895: PC compares the byte with -1 (Android: 255), which is never
    // true, so this "any rating" branch never runs. PC's behaviour is kept
    const bool bAnyRating = false;
    if (bAnyRating) {
      int32 numItems = m_furnitureList.GetNumItems();
      return (Furniture_c *)m_furnitureList.GetItemOffset(
          true, CGeneral::GetRandomNumberInRange(0, numItems));
    } else {
      Furniture_c *pFurn = (Furniture_c *)m_furnitureList.GetHead();
      int32 numItems = 0;
      while (pFurn) {
        if (rating >= pFurn->m_ratingMin && rating <= pFurn->m_ratingMax)
          numItems++;
        pFurn = (Furniture_c *)m_furnitureList.GetNext(pFurn);
      }

      itemReqd = CGeneral::GetRandomNumberInRange(0, numItems);

      pFurn = (Furniture_c *)m_furnitureList.GetHead();
      int32 currItem = 0;
      while (pFurn) {
        if (rating >= pFurn->m_ratingMin && rating <= pFurn->m_ratingMax) {
          if (currItem == itemReqd)
            return pFurn;
          currItem++;
        }
        pFurn = (Furniture_c *)m_furnitureList.GetNext(pFurn);
      }
    }
  }

  return nullptr;
}

int32 FurnitureSubGroup_c::GetRandomId(uint8 rating) {
  // #5895: PC compares the byte with -1 (Android: 255), which is never true,
  // so this "any rating" branch never runs. PC's behaviour is kept
  const bool bAnyRating = false;
  if (bAnyRating) {
    int32 numItems = m_furnitureList.GetNumItems();
    int32 itemReqd = CGeneral::GetRandomNumberInRange(0, numItems);
    return ((Furniture_c *)m_furnitureList.GetItemOffset(true, itemReqd))
        ->m_refId;
  } else {
    Furniture_c *pFurn = (Furniture_c *)m_furnitureList.GetHead();
    int32 numItems = 0;
    while (pFurn) {
      if (rating >= pFurn->m_ratingMin && rating <= pFurn->m_ratingMax)
        numItems++;
      pFurn = (Furniture_c *)m_furnitureList.GetNext(pFurn);
    }

    int32 itemReqd = CGeneral::GetRandomNumberInRange(0, numItems);

    pFurn = (Furniture_c *)m_furnitureList.GetHead();
    int32 currItem = 0;
    while (pFurn) {
      if (rating >= pFurn->m_ratingMin && rating <= pFurn->m_ratingMax) {
        if (currItem == itemReqd)
          return pFurn->m_refId;
        currItem++;
      }
      pFurn = (Furniture_c *)m_furnitureList.GetNext(pFurn);
    }

    return -1;
  }
}

int32 FurnitureGroup_c::Init() { return true; }

void FurnitureGroup_c::Exit() {
  FurnitureSubGroup_c *pSubGroup =
      (FurnitureSubGroup_c *)m_subGroupList.GetHead();
  while (pSubGroup) {
    pSubGroup->m_furnitureList.RemoveAll();
    pSubGroup = (FurnitureSubGroup_c *)m_subGroupList.GetNext(pSubGroup);
  }

  m_subGroupList.RemoveAll();
}

bool8 FurnitureGroup_c::AddSubGroup(int32 subGroupId, int32 minW, int32 minD,
                                    int32 maxW, int32 maxD, bool8 onWindow,
                                    bool8 isTall, bool8 isStealable) {
  if (g_currSubGroupId < MAX_FURNITURE_SUBGROUPS) {
    FurnitureSubGroup_c *pSubGroup = &g_subGroupStore[g_currSubGroupId++];

    pSubGroup->m_id = subGroupId;
    pSubGroup->m_onWindowTile = onWindow;
    pSubGroup->m_isTall = isTall;
    pSubGroup->m_isStealable = isStealable;

    m_subGroupList.AddItem(pSubGroup);

    return true;
  }

  return false;
}

Furniture_c *FurnitureGroup_c::GetFurniture(int32 subGroupId, int16 refId,
                                            uint8 rating) {
  FurnitureSubGroup_c *pSubGroup =
      (FurnitureSubGroup_c *)m_subGroupList.GetHead();
  while (pSubGroup) {
    if (pSubGroup->m_id == subGroupId)
      return pSubGroup->GetFurniture(refId, rating);
    pSubGroup = (FurnitureSubGroup_c *)m_subGroupList.GetNext(pSubGroup);
  }

  return nullptr;
}

int32 FurnitureGroup_c::GetRandomId(int32 subGroupId, uint8 rating) {
  FurnitureSubGroup_c *pSubGroup =
      (FurnitureSubGroup_c *)m_subGroupList.GetHead();
  while (pSubGroup) {
    if (pSubGroup->m_id == subGroupId)
      return pSubGroup->GetRandomId(rating);
    pSubGroup = (FurnitureSubGroup_c *)m_subGroupList.GetNext(pSubGroup);
  }

  return -1;
}

void FurnitureManager_c::Exit() {
  m_furnitureEntityPool.RemoveAll();

  for (int32 i = 0; i < MAX_NUM_INTERIOR_TYPES; i++)
    m_groups[i].Exit();
}

Furniture_c *FurnitureManager_c::GetFurniture(int32 groupId, int32 subGroupId,
                                              int16 refId, uint8 rating) {
  return m_groups[groupId].GetFurniture(subGroupId, refId, rating);
}

int32 FurnitureManager_c::GetRandomId(int32 groupId, int32 subGroupId,
                                      uint8 rating) {
  return m_groups[groupId].GetRandomId(subGroupId, rating);
}
