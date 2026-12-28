#ifndef GTASA_3DS_PED_SHADING_H
#define GTASA_3DS_PED_SHADING_H

// Subtle cool-sky hemisphere lift applied before texture multiply to preserve matte fabrics.
static inline float PortPedClamp01(float value)
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

static inline void PortPedComputeEmission(const float ambient[3], float surfaceAmbient, const float matRgb[3],
                                          bool hasSunDir, const float sunRgb[3], float outEmission[3])
{
    static const float SKY_FILL_SCALE = 0.04f;
    static const float SKY_TINT[3] = {0.78f, 0.90f, 1.00f};
    for (int i = 0; i < 3; i++) {
        float fill = 0.0f;
        if (hasSunDir && sunRgb)
            fill = sunRgb[i] * SKY_TINT[i] * SKY_FILL_SCALE;
        outEmission[i] = PortPedClamp01((ambient[i] * surfaceAmbient + fill) * matRgb[i]);
    }
}

// Evaluate matte per-fragment pedestrian shading matching Stage 0 diffuse and Stage 1 albedo multiply.
static inline void PortPedEvaluateMatteShading(const float texRgb[3], const float matRgb[3], const float ambient[3],
                                               float surfaceAmbient, const float dirColors[][3],
                                               const float dirNDotL[], int dirCount, float surfaceDiffuse,
                                               bool hasSunDir, int sunIndex, float outRgb[3])
{
    const bool validSun = hasSunDir && sunIndex >= 0 && sunIndex < dirCount;
    const float *sunRgb = validSun ? dirColors[sunIndex] : 0;
    float light[3];
    PortPedComputeEmission(ambient, surfaceAmbient, matRgb, validSun, sunRgb, light);
    for (int d = 0; d < dirCount; d++) {
        const float ndl = PortPedClamp01(dirNDotL[d]);
        for (int c = 0; c < 3; c++) {
            const float diff = PortPedClamp01(dirColors[d][c] * surfaceDiffuse);
            light[c] += diff * matRgb[c] * ndl;
        }
    }
    for (int c = 0; c < 3; c++)
        outRgb[c] = texRgb[c] * PortPedClamp01(light[c]);
}

// Resolved state for one PICA200 fragment light slot in the pedestrian environment.
struct PortPedLightSlot {
    bool enabled;
    bool clearZero;
    bool isLocal;
    int sourceIndex;
};

// Plan pedestrian light slots; keep slot zero black when no lights are active.
// Citro3d writes numLights=0 and permutation=0 when every light stays disabled.
// PICA200 treats numLights=0 as one active light, reusing the previous slot zero.
static inline void PortPedPlanLightSlots(int maxDirs, int maxLocals, int dirCount, int localCount,
                                         PortPedLightSlot *slots)
{
    if (dirCount < 0)
        dirCount = 0;
    else if (dirCount > maxDirs)
        dirCount = maxDirs;
    if (localCount < 0)
        localCount = 0;
    else if (localCount > maxLocals)
        localCount = maxLocals;
    const bool empty = (dirCount == 0 && localCount == 0);
    for (int i = 0; i < maxDirs; i++) {
        slots[i].isLocal = false;
        if (i < dirCount) {
            slots[i].enabled = true;
            slots[i].clearZero = false;
            slots[i].sourceIndex = i;
        } else if (empty && i == 0) {
            slots[i].enabled = true;
            slots[i].clearZero = true;
            slots[i].sourceIndex = -1;
        } else {
            slots[i].enabled = false;
            slots[i].clearZero = false;
            slots[i].sourceIndex = -1;
        }
    }
    for (int i = 0; i < maxLocals; i++) {
        const int slot = maxDirs + i;
        slots[slot].isLocal = true;
        if (i < localCount) {
            slots[slot].enabled = true;
            slots[slot].clearZero = false;
            slots[slot].sourceIndex = i;
        } else {
            slots[slot].enabled = false;
            slots[slot].clearZero = false;
            slots[slot].sourceIndex = -1;
        }
    }
}

#endif
