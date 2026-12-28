// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

class CEntity;
class CVehicle;

// CTrafficLights's tuning. Real names unknown: Android has the literals (its
// own names for the light states and the cycle are trafficlights.cpp's defines)
// ShouldCarStopForLight: how far before the lights a car stops (on its old or
// new link, and on the link it has left)
#define TRAFFIC_LIGHT_STOP_DIST 12.0f          // real name unknown
#define TRAFFIC_LIGHT_STOP_DIST_LEFT_LINK 6.0f // real name unknown
// FindTrafficLightTypeFromOrientation: the headings (in degrees) of the
// north-south lights
#define TRAFFIC_LIGHT_NS_MIN_ANGLE1 60.0f  // real name unknown
#define TRAFFIC_LIGHT_NS_MAX_ANGLE1 150.0f // real name unknown
#define TRAFFIC_LIGHT_NS_MIN_ANGLE2 240.0f // real name unknown
#define TRAFFIC_LIGHT_NS_MAX_ANGLE2 330.0f // real name unknown
// DisplayActualLight: the least up z of a pole that is lit, the 2D effects'
// colours that tell red and yellow lights, the coronas' brightness, size and
// range, the point light's least weather brightness, range and least colour,
// the ground shadow's least brightness, size, intensity, colour divisor and
// depth, and the walk sign's flash bit (of the time in ms) and range. The
// coronas' pull and fade speed and the shadow's range are Coronas.h's and
// Shadows.h's usual ones
#define TRAFFIC_LIGHT_MIN_UP_Z 0.96f         // real name unknown
#define TRAFFIC_LIGHT_RED_MIN_RED 200        // real name unknown
#define TRAFFIC_LIGHT_YELLOW_MIN_GREEN 100   // real name unknown
#define TRAFFIC_LIGHT_CORONA_BRIGHTNESS 0.7f // real name unknown
#define TRAFFIC_LIGHT_CORONA_SIZE_MULT 1.75f // real name unknown
#define TRAFFIC_LIGHT_CORONA_RANGE 50.0f     // real name unknown
// #5777: above PC's 1.8 Draw Distance the coronas reach as far as the street
// lamps' (the far clip of lamppost2's far light, times
// CRenderer::GetLightRangeScale: 667 m at 4.0), going there from PC's range
// over this much of the scale (Draw Distance 1.8 to 2.7). lamppost2 is the
// light drawn most at night, a quarter of them on LS and SF drives, its 300 m
// light reaching 660 m; most others have 100 m (lamppost1 and 3, mlamppost, the
// billboards, the traffic lights' own 2d effects), the bollards 180 m, the
// coast's lamps 150 m and the buildings' 450-900 m
#define TRAFFIC_LIGHT_CORONA_LAMP_RANGE 300.0f
#define TRAFFIC_LIGHT_CORONA_RANGE_RAMP 0.5f
// #5777: and above that, out to the time cycle's far clip where it's further
// (the user: "they could draw a bit further"), up to this times the street
// lamps' range (1000 m at 4.0): a corona is full up to half its range and fades
// out over the rest (CCoronas::Render), on top of the fog, so at the street
// lamps' 667 m on an 800 m far clip one was at a fifth of its brightness from
// 500 m. The fog still takes it out by the far clip
#define TRAFFIC_LIGHT_CORONA_FAR_RANGE_MULT 1.5f
// #5777: the pool of light on the ground under a traffic light reaches this
// much of its corona's range above Draw Distance 1.8 (PC's
// STATIC_SHADOW_DEFAULT_DRAW_DIST, 40 m, is this of PC's corona range, 50 m),
// dimmed by the fog
#define TRAFFIC_LIGHT_SHADOW_RANGE_OF_CORONA 0.8f
#define TRAFFIC_LIGHT_POINTLIGHT_MIN_BRIGHTNESS 0.5f // real name unknown
#define TRAFFIC_LIGHT_POINTLIGHT_RANGE 14.0f         // real name unknown
#define TRAFFIC_LIGHT_POINTLIGHT_MIN_COLOUR 50       // real name unknown
#define TRAFFIC_LIGHT_SHADOW_MIN_BRIGHTNESS 0.05f    // real name unknown
#define TRAFFIC_LIGHT_SHADOW_SIZE 8.0f               // real name unknown
#define TRAFFIC_LIGHT_SHADOW_INTENSITY 128           // real name unknown
#define TRAFFIC_LIGHT_SHADOW_COLOUR_DIV 8.0f         // real name unknown
#define TRAFFIC_LIGHT_SHADOW_DEPTH 12.0f             // real name unknown
#define TRAFFIC_LIGHT_PED_FLASH_BIT 0x100            // real name unknown
#define TRAFFIC_LIGHT_PED_SIGN_RANGE 60.0f           // real name unknown

class CTrafficLights {
public:
  static void ScanForLightsOnMap_JustCrossings();
  static UInt8 ShouldCarStopForLight(CVehicle *pCar, bool bDontCheckLights);
  static UInt8 LightForCars1();
  static UInt8 LightForCars2();
  static UInt8 LightForCars1_Visual();
  static UInt8 LightForCars2_Visual();
  static UInt8 LightForPeds();
  static void DisplayActualLight(CEntity *pEntity);
  // new (#5777): how far a traffic light's corona reaches
  // (DisplayActualLight's, and CRenderer's light-only list)
  static float GetCoronaRange();
  static bool ShouldCarStopForBridge(CVehicle *pCar);
  static Int32 FindTrafficLightTypeFromOrientation(float Orientation);
  static float FindOrientationForTrafficLightType(CEntity *pEntity);
  static Int32 FindTrafficLightType(CEntity *pEntity);
  static bool IsMITrafficLight(Int32 MI);
};
