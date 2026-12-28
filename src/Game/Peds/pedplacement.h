// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

class CEntity;
class CPed;
class CVector;

// IsPositionClearForPed's defaults for a range or count of -1,
// IsPositionClearOfCars' sphere, and FindZCoorForPed's probes: how far down
// they look, the height a probe that finds nothing gives, and the height a hit
// must be above. Real names unknown: Android has the literals
#define PED_PLACEMENT_DEFAULT_RANGE 0.75f   // real name unknown
#define PED_PLACEMENT_DEFAULT_MAX_NUM 2     // real name unknown
#define PED_PLACEMENT_CAR_TEST_RADIUS 0.25f // real name unknown
#define PED_PLACEMENT_PROBE_DEPTH 100.0f    // real name unknown
#define PED_PLACEMENT_NO_GROUND_Z -100.0f   // real name unknown
#define PED_PLACEMENT_GROUND_MIN_Z -99.0f   // real name unknown

class CPedPlacement {
public:
  static bool IsPositionClearForPed(const CVector &vPos, float fRange,
                                    int MaxNum,
                                    CEntity **pKindaCollidingObjects,
                                    bool8 considerVehicles, bool8 considerPeds,
                                    bool8 considerObjects);
  static CEntity *IsPositionClearOfCars(const CVector *pCoors);
  static CEntity *IsPositionClearOfCars(const CPed *pPed);
  static bool FindZCoorForPed(CVector *pCoors);
};
