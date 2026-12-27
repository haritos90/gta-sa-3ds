#ifndef GTASA_3DS_WATER_TUNING_H
#define GTASA_3DS_WATER_TUNING_H

#include <math.h>
#include <stdint.h>

// Handheld high-detail water radius is an even multiple of the 2m grid stride.
const int PORT_3DS_DETAILED_WATER_DIST = 24;

// Single-layer water matches the combined opacity of the two-pass desktop blend.
inline int Port3dsWaterSingleLayerAlpha(float timeCycleWaterAlpha)
{
    if (!(timeCycleWaterAlpha > 0.0f))
        return 0;
    if (timeCycleWaterAlpha >= 255.0f)
        return 255;
    int alpha = (int)(timeCycleWaterAlpha + 0.5f);
    return alpha > 255 ? 255 : alpha;
}

// Restrict outside-world ocean and seabed rendering to the main exterior map area.
inline bool Port3dsWaterDrawsExteriorOcean(int currArea, int mainMapArea)
{
    return currArea == mainMapArea;
}

// Compute fractional second-layer UV offset for camera-relative water vertex positions.
inline void Port3dsWaterSecondLayerUvOffset(float camX, float camY, float secondScale, float shiftSecondU,
                                            float shiftSecondV, float *outU, float *outV)
{
    const float rawU = camX * secondScale + shiftSecondU;
    const float rawV = camY * secondScale + shiftSecondV;
    *outU = rawU - floorf(rawU);
    *outV = rawV - floorf(rawV);
}

// Equal-weight TEV constant blending primary and secondary water ripple layers in one pass.
inline uint32_t Port3dsWaterDualLayerBlendConst()
{
    return 0x80808080u;
}

// Skip the water sun-reflection strip on inland frames with no visible water.
inline bool Port3dsWaterShouldRenderSunReflection(bool hasVisibleWater)
{
    return hasVisibleWater;
}

#endif
