#pragma once

#include "dma.h"

enum eProfile {
  PROFILE_TOTAL_FRAME_TIME,
  PROFILE_PHYSICS_TIME,
  PROFILE_COLLISION_TIME,
  PROFILE_PED_AI_TIME,
  PROFILE_TOTAL_PROCESS_TIME,
  PROFILE_TOTAL_RENDER_TIME,
  PROFILE_TOTAL,
  PROFILE_LAST_PROFILE,
};

class CProfile {
  static float ms_afStartTime[PROFILE_LAST_PROFILE];
  static float ms_afEndTime[PROFILE_LAST_PROFILE];
  static float ms_afCumulativeTime[PROFILE_LAST_PROFILE];
  static uint32 ms_aBarColours[PROFILE_LAST_PROFILE];
  static const char *ms_pProfileString[PROFILE_LAST_PROFILE];
  static float ms_afMaxEndTime[PROFILE_LAST_PROFILE];
  static float ms_afMaxCumulativeTime[PROFILE_LAST_PROFILE];

public:
  static void Initialise();
  static void StartProfile(eProfile);
  static void EndProfile(eProfile);
  static void ResetProfile(eProfile);
  static void ResumeProfile(eProfile);
  static void SuspendProfile(eProfile ProfileType);
  static void ShowResults();
};
