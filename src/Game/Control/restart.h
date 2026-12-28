#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

#define MAX_RESTART_POINTS 10

// how many times farther a restart point counts when it lies in another level
// than the point searched from
#define RESTART_OTHER_LEVEL_DIST_MULT 6.0f // real name unknown

class CRestart {
public:
  static CVector HospitalRestartPoints[MAX_RESTART_POINTS];
  static float HospitalRestartHeadings[MAX_RESTART_POINTS];
  static Int32 HospitalRestartWhenToUse[MAX_RESTART_POINTS];
  static CVector PoliceRestartPoints[MAX_RESTART_POINTS];
  static float PoliceRestartHeadings[MAX_RESTART_POINTS];
  static Int32 PoliceRestartWhenToUse[MAX_RESTART_POINTS];
  static UInt16 NumberOfHospitalRestarts;
  static UInt16 NumberOfPoliceRestarts;
  static Bool8 bOverrideRestart;
  static CVector OverridePosition;
  static float OverrideHeading;
  static Bool8 bFadeInAfterNextDeath;
  static Bool8 bFadeInAfterNextArrest;
  static CVector ExtraHospitalRestartCoors;
  static float ExtraHospitalRestartRadius;
  static float ExtraHospitalRestartHeading;
  static CVector ExtraPoliceStationRestartCoors;
  static float ExtraPoliceStationRestartRadius;
  static float ExtraPoliceStationRestartHeading;
  static bool bOverrideRespawnBasePointForMission;
  static CVector OverrideRespawnBasePointForMission;

  static void Initialise();
  static void AddHospitalRestartPoint(const CVector &NewPoint,
                                      const float NewHeading, Int32 WhenToUse);
  static void AddPoliceRestartPoint(const CVector &NewPoint,
                                    const float NewHeading, Int32 WhenToUse);
  static void FindClosestHospitalRestartPoint(CVector TestPoint,
                                              CVector *ClosestPoint,
                                              float *pHeading);
  static void FindClosestPoliceRestartPoint(CVector TestPoint,
                                            CVector *ClosestPoint,
                                            float *pHeading);
  static void OverrideNextRestart(const CVector &OverridePoint,
                                  const float OverrideHdng);
  static void CancelOverrideRestart();
  static void SetRespawnPointForDurationOfMission(CVector Coors);
  static void ClearRespawnPointForDurationOfMission();
  static bool Save();
  static bool Load();
};
