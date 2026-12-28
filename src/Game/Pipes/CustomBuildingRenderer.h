// Partial: declarations are added as decompiled units need them.
#pragma once

#include "MBR/CustomBuildingDNPipeline.h"
#include <rpworld.h>
#include <rwcore.h>

// UpdateDayNightBalanceParam's day, in minutes since midnight: night until
// 6:00, fading to day over the next hour, day until 20:00, fading to night by
// 21:00. Real names unknown: Android has the literals
#define BUILDING_DN_DAWN_START 360.0f  // real name unknown
#define BUILDING_DN_DAWN_END 420.0f    // real name unknown
#define BUILDING_DN_DUSK_START 1200.0f // real name unknown
#define BUILDING_DN_DUSK_END 1260.0f   // real name unknown
#define BUILDING_DN_FADE_MINUTES 60.0f // real name unknown

class CCustomBuildingRenderer {
public:
  CCustomBuildingRenderer();
  ~CCustomBuildingRenderer();
  static RwBool IsCBPCPipelineAttached(RpAtomic *pAtomic);
  static RpAtomic *AtomicSetup(RpAtomic *pAtomic);
  static void SetupPrelitOnlyAtomic(RpAtomic *pAtomic, uint32 modelKey);
  static RwBool Initialise();
  static RwBool PluginAttach();
  static void Shutdown();
  static void Update();
  static void SetDayNightBalanceParam(float b) {
    CCustomBuildingDNPipeline::SetDNBalanceParam(b);
  }
  static float GetDayNightBalanceParam() {
    return CCustomBuildingDNPipeline::GetDNBalanceParam();
  }

private:
  static void UpdateDayNightBalanceParam();
  static void LoadPrelitOnlyModels();
};

inline float cbrGetDayNightBalanceParam() {
  return CCustomBuildingRenderer::GetDayNightBalanceParam();
}

inline void cbrSetDayNightBalanceParam(float b) {
  CCustomBuildingRenderer::SetDayNightBalanceParam(b);
}
