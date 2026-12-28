// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

class CEntity;

struct CRegisteredPointLight {
  CVector Coors;
  CVector Dir;
  float Range;
  float m_fRangeSq;
  float m_fInvRange;
  float Red;
  float Green;
  float Blue;
  CEntity *pCastingEntity;
  UInt8 Type;
  UInt8 FogEffect;
  bool bCastsShadowFromPlayerCarAndPed;
};

// real names unknown: named from their use in CPointLights::AddLight and
// ProcessVerticalLineUsingCache, as Android's pointlights.h names them (was 32
// and 32) #5777: PC's 32. The lights within reach of the camera scale with the
// Draw Distance setting above 1.8 (CRenderer::GetLightRangeScale), and a light
// found no room once they're taken, in the order they're added (not the nearest
// first): an SF downtown night drive at 4.0 kept at most 22, an LV Strip drive
// 26
#ifdef PLATFORM_3DS
// Keep the compact point light pool within console static memory limits.
#define NUM_POINTLIGHTS 32
#else
#define NUM_POINTLIGHTS 64
#endif
#define NUM_CACHED_MAP_READS                                                   \
  32 // ProcessVerticalLineUsingCache's ring of ground heights

// AddLight: a light is kept only within its range plus this of the camera. Real
// name unknown: Android has the literal
#define POINTLIGHT_CAMERA_MARGIN 15.0f // real name unknown
// RenderFogEffect: the fog's radius around a FOGEFF_ON and a FOGEFF_ALWAYS
// light (whose foggyness is fixed), how far a directional light's fog reaches,
// the grids the fog's sprites are placed on (a directional light's and the
// others'), and the camera distances the sprites are drawn within (full up to
// the nearer). Real names unknown: Android has the literals
#define POINTLIGHT_FOG_RADIUS 9.0f              // real name unknown
#define POINTLIGHT_FOG_ALWAYS_RADIUS 3.0f       // real name unknown
#define POINTLIGHT_FOG_ALWAYS_FOGGYNESS 0.4f    // real name unknown
#define POINTLIGHT_DIRECTIONAL_FOG_LENGTH 12.0f // real name unknown
#define POINTLIGHT_DIRECTIONAL_FOG_GRID 4       // real name unknown
#define POINTLIGHT_FOG_GRID 2                   // real name unknown
#define POINTLIGHT_FOG_CAMERA_DIST 15.0f        // real name unknown
#define POINTLIGHT_FOG_FULL_CAMERA_DIST 7.5f    // real name unknown
// PS2 Visuals (#5791): what the PS2 adds to the colour of an always foggy
// light's round fog sprites (RenderFogEffect's decreaseFogTexBanding)
#define POINTLIGHT_FOG_PS2_BANDING 16
// ProcessVerticalLineUsingCache: how far below the point the ground is looked
// for. Real name unknown
#define POINTLIGHT_GROUND_TEST_DEPTH 20.0f // real name unknown

class CPointLights {
public:
  // light types and fog effects (CRegisteredPointLight's Type and FogEffect):
  // anonymous enums the DWARF declares in CPointLights
  enum {
    PLTYPE_POINTLIGHT,
    PLTYPE_DIRECTIONAL,
    PLTYPE_ANTILIGHT,
    PLTYPE_ONLYFOGEFFECT_ALWAYS,
    PLTYPE_ONLYFOGEFFECT,
    PLTYPE_SMOG,
  };
  enum {
    FOGEFF_OFF,
    FOGEFF_ON,
    FOGEFF_ALWAYS,
  };
  static CRegisteredPointLight aLights[NUM_POINTLIGHTS];
  static Int32 NumLights;
  static CVector aCachedMapReads[NUM_CACHED_MAP_READS];
  static float aCachedMapReadResults[NUM_CACHED_MAP_READS];
  static Int32 NextCachedValue;
  static void Init();
  static void InitForFrame() { NumLights = 0; }
  static void AddLight(UInt8 Type, CVector Coors, CVector Dir, float Range,
                       float Red, float Green, float Blue, UInt8 FogEffect,
                       bool bCastsShadowFromPlayerCarAndPed,
                       CEntity *pArgCastingEntity);
  static float GenerateLightsAffectingObject(const CVector *pCoors,
                                             float *pPointLightsTotal,
                                             CEntity *pEntity);
  static void RemoveLightsAffectingObject();
  static float GetLightMultiplier(const CVector *pCoors);
  static void RenderFogEffect();
  static bool ProcessVerticalLineUsingCache(CVector Coors, float *pResult);
};
