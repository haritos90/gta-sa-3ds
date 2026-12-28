// Partial: declarations are added as decompiled units need them.
#pragma once

#include "PtrList.h"

// 8 bytes: CWorld::ms_aSectors is 120 x 120 of them
class CSector {
protected:
  CPtrListSingleLink m_buildingPtrListArray;
  CPtrListDoubleLink m_dummyPtrListArray;

public:
  CPtrListSingleLink &GetOverlapBuildingPtrList() {
    return m_buildingPtrListArray;
  }
  CPtrListDoubleLink &GetOverlapDummyPtrList() { return m_dummyPtrListArray; }
};

#define NUM_REPEAT_SECTOR_LISTS                                                \
  3 // real name unknown: a repeat sector's vehicle, ped and object lists

// 12 bytes: CWorld::ms_aRepeatSectors is 16 x 16 of them
class CRepeatSector {
protected:
  CPtrListDoubleLink m_ptrListArray[NUM_REPEAT_SECTOR_LISTS];

public:
  CPtrListDoubleLink *GetPtrListArray() { return m_ptrListArray; }
  CPtrListDoubleLink &GetOverlapVehiclePtrList() { return m_ptrListArray[0]; }
  CPtrListDoubleLink &GetOverlapPedPtrList() { return m_ptrListArray[1]; }
  CPtrListDoubleLink &GetOverlapObjectPtrList() { return m_ptrListArray[2]; }
};
