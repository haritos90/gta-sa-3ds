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

// Pack a subtle sun-and-sky crest shimmer constant in TEV 0xAABBGGRR format for dual-layer water.
inline uint32_t Port3dsWaterSparkleColor(float sunR, float sunG, float sunB, float skyR, float skyG, float skyB,
                                         float sunDirZ)
{
    if (sunDirZ <= -0.05f)
        return 0u;
    float day = (sunDirZ + 0.05f) / 0.30f;
    if (day > 1.0f)
        day = 1.0f;
    const float sunWeight = (sunDirZ < 0.30f) ? 0.65f : 0.55f;
    const float skyWeight = 1.0f - sunWeight;
    const float scale = (sunDirZ < 0.30f ? 0.18f : 0.16f) * day;
    float r = (sunR * sunWeight + skyR * skyWeight) * scale;
    float g = (sunG * sunWeight + skyG * skyWeight) * scale;
    float b = (sunB * sunWeight + skyB * skyWeight) * scale;
    uint32_t rb = (uint32_t)(r < 0.0f ? 0.0f : (r > 255.0f ? 255.0f : r + 0.5f));
    uint32_t gb = (uint32_t)(g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g + 0.5f));
    uint32_t bb = (uint32_t)(b < 0.0f ? 0.0f : (b > 255.0f ? 255.0f : b + 0.5f));
    return 0xff000000u | rb | (gb << 8) | (bb << 16);
}

// Gently shift water vertex tint toward the sky color while preserving base luminance.
inline void Port3dsWaterModulateVertexColor(float baseR, float baseG, float baseB, float skyR, float skyG, float skyB,
                                            float sunDirZ, bool newModel, uint8_t *outR, uint8_t *outG, uint8_t *outB)
{
    float r = baseR;
    float g = baseG;
    float b = baseB;
    if (newModel) {
        const float baseLuma = 0.299f * baseR + 0.587f * baseG + 0.114f * baseB;
        const float skyNormR = skyR * (1.0f / 255.0f);
        const float skyNormG = skyG * (1.0f / 255.0f);
        const float skyNormB = skyB * (1.0f / 255.0f);
        const float skyLuma = 0.299f * skyNormR + 0.587f * skyNormG + 0.114f * skyNormB;
        if (baseLuma > 1.0f && skyLuma > 0.05f) {
            const float blend = (sunDirZ > -0.10f) ? 0.18f : 0.10f;
            const float skyScale = baseLuma / skyLuma;
            r = baseR * (1.0f - blend) + skyNormR * skyScale * blend;
            g = baseG * (1.0f - blend) + skyNormG * skyScale * blend;
            b = baseB * (1.0f - blend) + skyNormB * skyScale * blend;
        }
    }
    *outR = (uint8_t)(r < 0.0f ? 0.0f : (r > 255.0f ? 255.0f : r + 0.5f));
    *outG = (uint8_t)(g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g + 0.5f));
    *outB = (uint8_t)(b < 0.0f ? 0.0f : (b > 255.0f ? 255.0f : b + 0.5f));
}

#endif
