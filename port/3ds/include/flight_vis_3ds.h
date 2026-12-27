#ifndef GTASA_3DS_FLIGHT_VIS_H
#define GTASA_3DS_FLIGHT_VIS_H

#include <math.h>

// Velocity multiplier matching 1.6 seconds of travel at the 50 Hz physics rate.
static const float PORT_IPL_LOOKAHEAD_SCALE = 80.0f;
// Symmetric radial lookahead caps in metres for ground vehicles and aircraft.
static const float PORT_IPL_GROUND_MAX_LEAD = 40.0f;
static const float PORT_IPL_FLIGHT_MAX_LEAD = 80.0f;
// Trailing and lateral envelope margin in metres preserved around moving aircraft.
static const float PORT_IPL_FLIGHT_MAX_TRAIL = 20.0f;
static const float PORT_IPL_FLIGHT_TRAIL_FRAC = 0.25f;

// Hysteresis thresholds in metres AGL preventing sky-mode chatter near 50 m altitude.
static const float PORT_SKY_ENTER_GROUND_AGL = 55.0f;
static const float PORT_SKY_EXIT_GROUND_AGL = 40.0f;
static const float PORT_SKY_ENTER_BUILDING_AGL = 12.0f;
static const float PORT_SKY_EXIT_BUILDING_AGL = 6.0f;

// Unscaled draw distance ceiling identifying short-range non-LOD foliage models.
static const float PORT_FLIGHT_FOLIAGE_MAX_LOD_DIST = 180.0f;
// Altitude AGL range in metres over which short-range foliage fades during flight.
static const float PORT_FLIGHT_FOLIAGE_ALT_START = 35.0f;
static const float PORT_FLIGHT_FOLIAGE_ALT_END = 70.0f;
// Distance fade band limits in metres for short-range foliage during aircraft flight.
static const float PORT_FLIGHT_FOLIAGE_BASE_FADE = 20.0f;
static const float PORT_FLIGHT_FOLIAGE_MAX_FADE = 55.0f;
static const float PORT_FLIGHT_FOLIAGE_FADE_FRAC = 0.45f;
// Aircraft speed and altitude ramps widening the foliage fade band after takeoff.
static const float PORT_FLIGHT_FADE_SPEED_START = 15.0f;
static const float PORT_FLIGHT_FADE_SPEED_END = 45.0f;
static const float PORT_FLIGHT_FADE_ALT_START = 10.0f;
static const float PORT_FLIGHT_FADE_ALT_END = 35.0f;
// Near-zero alpha threshold below which fading foliage skips alpha-list insertion cleanly.
static const int PORT_FLIGHT_FOLIAGE_CULL_ALPHA = 4;
// Temporal AGL smoothing constant in seconds and single-frame warp snap distance.
static const float PORT_FLIGHT_AGL_SMOOTH_TAU = 0.25f;
static const float PORT_FLIGHT_WARP_DIST = 100.0f;

struct PortIplLoadBox {
    float left;
    float bottom;
    float right;
    float top;
};

// Build a radially clamped IPL query box spanning current position and lookahead.
inline void PortComputeIplLoadBox(float posX, float posY, float velX, float velY, bool isAircraft,
                                  PortIplLoadBox *outBox)
{
    if (!outBox)
        return;

    float leadX = velX * PORT_IPL_LOOKAHEAD_SCALE;
    float leadY = velY * PORT_IPL_LOOKAHEAD_SCALE;
    const float maxLead = isAircraft ? PORT_IPL_FLIGHT_MAX_LEAD : PORT_IPL_GROUND_MAX_LEAD;
    const float leadLenSq = leadX * leadX + leadY * leadY;
    float leadLen = 0.0f;
    if (leadLenSq > 0.0f) {
        leadLen = sqrtf(leadLenSq);
        if (leadLen > maxLead) {
            const float scale = maxLead / leadLen;
            leadX *= scale;
            leadY *= scale;
            leadLen = maxLead;
        }
    }

    float trailPad = 0.0f;
    if (isAircraft && leadLen > 0.0f) {
        trailPad = leadLen * PORT_IPL_FLIGHT_TRAIL_FRAC;
        if (trailPad > PORT_IPL_FLIGHT_MAX_TRAIL)
            trailPad = PORT_IPL_FLIGHT_MAX_TRAIL;
    }

    float left = posX - trailPad;
    float right = posX + trailPad;
    float bottom = posY - trailPad;
    float top = posY + trailPad;

    const float aheadX = posX + leadX;
    const float aheadY = posY + leadY;
    if (aheadX < left)
        left = aheadX;
    if (aheadX > right)
        right = aheadX;
    if (aheadY < bottom)
        bottom = aheadY;
    if (aheadY > top)
        top = aheadY;

    outBox->left = left;
    outBox->bottom = bottom;
    outBox->right = right;
    outBox->top = top;
}

// Update renderer sky state with hysteresis over ground and building clearance.
inline bool PortUpdateInTheSky(bool prevInTheSky, bool eligible, float groundAgl, float buildingAgl)
{
    if (!eligible)
        return false;
    if (prevInTheSky)
        return groundAgl > PORT_SKY_EXIT_GROUND_AGL && buildingAgl > PORT_SKY_EXIT_BUILDING_AGL;
    return groundAgl > PORT_SKY_ENTER_GROUND_AGL && buildingAgl > PORT_SKY_ENTER_BUILDING_AGL;
}

// Update streaming high-camera state using the same ground AGL hysteresis band.
inline bool PortUpdateHighCamera(bool prevHighCamera, float cameraGroundAgl)
{
    if (prevHighCamera)
        return cameraGroundAgl >= PORT_SKY_EXIT_GROUND_AGL;
    return cameraGroundAgl >= PORT_SKY_ENTER_GROUND_AGL;
}

// Smooth discrete terrain-height samples while snapping immediately on entry or warp.
inline float PortSmoothFlightAgl(bool prevActive, float prevSmoothedAgl, float rawAgl, float dtSeconds,
                                 bool snapImmediate)
{
    if (rawAgl < 0.0f)
        rawAgl = 0.0f;
    if (!prevActive || snapImmediate)
        return rawAgl;
    if (!(dtSeconds > 0.0f))
        return prevSmoothedAgl;
    float factor = dtSeconds / (PORT_FLIGHT_AGL_SMOOTH_TAU + dtSeconds);
    if (factor > 1.0f)
        factor = 1.0f;
    return prevSmoothedAgl + (rawAgl - prevSmoothedAgl) * factor;
}

// Compute smooth monotonic altitude opacity scale for short-range foliage in aircraft.
inline float PortFlightFoliageAltitudeScale(bool inAircraft, float aglMetres)
{
    if (!inAircraft || aglMetres <= PORT_FLIGHT_FOLIAGE_ALT_START)
        return 1.0f;
    if (aglMetres >= PORT_FLIGHT_FOLIAGE_ALT_END)
        return 0.0f;
    const float t = (PORT_FLIGHT_FOLIAGE_ALT_END - aglMetres) /
                    (PORT_FLIGHT_FOLIAGE_ALT_END - PORT_FLIGHT_FOLIAGE_ALT_START);
    return t * t * (3.0f - 2.0f * t);
}

// Compute fade-band widening blend factor from aircraft speed and ground altitude.
inline float PortFlightFoliageFadeBlend(bool inAircraft, float speedMps, float aglMetres)
{
    if (!inAircraft)
        return 0.0f;
    float speedT = 0.0f;
    if (speedMps > PORT_FLIGHT_FADE_SPEED_START) {
        speedT = (speedMps - PORT_FLIGHT_FADE_SPEED_START) /
                 (PORT_FLIGHT_FADE_SPEED_END - PORT_FLIGHT_FADE_SPEED_START);
        if (speedT > 1.0f)
            speedT = 1.0f;
    }
    float altT = 0.0f;
    if (aglMetres > PORT_FLIGHT_FADE_ALT_START) {
        altT = (aglMetres - PORT_FLIGHT_FADE_ALT_START) /
               (PORT_FLIGHT_FADE_ALT_END - PORT_FLIGHT_FADE_ALT_START);
        if (altT > 1.0f)
            altT = 1.0f;
    }
    return speedT > altT ? speedT : altT;
}

// Widen the foliage distance fade band smoothly without extending outer draw range.
inline float PortFlightFoliageFadeWidth(float baseFadeDist, float lodDist, float fadeBlend)
{
    if (!(fadeBlend > 0.0f))
        return baseFadeDist;
    if (fadeBlend > 1.0f)
        fadeBlend = 1.0f;
    float targetFade = lodDist * PORT_FLIGHT_FOLIAGE_FADE_FRAC;
    if (targetFade < baseFadeDist)
        targetFade = baseFadeDist;
    if (targetFade > PORT_FLIGHT_FOLIAGE_MAX_FADE)
        targetFade = PORT_FLIGHT_FOLIAGE_MAX_FADE;
    float maxSafeFade = lodDist + PORT_FLIGHT_FOLIAGE_BASE_FADE;
    if (maxSafeFade < baseFadeDist)
        maxSafeFade = baseFadeDist;
    if (targetFade > maxSafeFade)
        targetFade = maxSafeFade;
    return baseFadeDist + (targetFade - baseFadeDist) * fadeBlend;
}

// Compute clamped foliage alpha combining widened distance fade and aircraft altitude scale.
inline int PortFlightFoliageAlpha(float dist, float lodDist, float fadeDist, float altitudeScale, int modelAlpha)
{
    if (altitudeScale <= 0.0f || modelAlpha <= 0 || fadeDist <= 0.0f)
        return 0;
    float ratio = (lodDist + PORT_FLIGHT_FOLIAGE_BASE_FADE - dist) / fadeDist;
    if (ratio <= 0.0f)
        return 0;
    if (ratio > 1.0f)
        ratio = 1.0f;
    float scaled = ratio * altitudeScale;
    if (scaled > 1.0f)
        scaled = 1.0f;
    const int clampedModel = modelAlpha > 255 ? 255 : modelAlpha;
    const int alpha = (int)(scaled * (float)clampedModel);
    if (alpha < 0)
        return 0;
    if (alpha > 255)
        return 255;
    return alpha;
}

// Return true when faded foliage alpha is low enough to skip rendering cleanly.
inline bool PortFlightFoliageShouldCull(int alpha)
{
    return alpha <= PORT_FLIGHT_FOLIAGE_CULL_ALPHA;
}

#endif
