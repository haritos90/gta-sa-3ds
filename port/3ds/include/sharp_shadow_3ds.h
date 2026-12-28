#ifndef GTASA_3DS_SHARP_SHADOW_H
#define GTASA_3DS_SHARP_SHADOW_H

#include <stdint.h>

enum {
    // Power of two of the Old 3DS standalone silhouette (64x64) and soft shadow (32x32).
    PORT_SHARP_SHADOW_SIL_RES = 6,
    PORT_SHARP_SHADOW_SOFT_RES = 5,
    // Power of two of the New 3DS standalone silhouette (128x128) and soft shadow (64x64).
    PORT_SHARP_SHADOW_NEW_SIL_RES = 7,
    PORT_SHARP_SHADOW_NEW_SOFT_RES = 6,
    // Copies of the silhouette laid over each other, one texel off to every corner.
    PORT_SHARP_SHADOW_COPIES = 4,
    // Shade of each copy, a quarter of full white.
    PORT_SHARP_SHADOW_COPY_SHADE = 64,
};

static inline int PortSharpShadowSilRes(bool newModel)
{
    return newModel ? PORT_SHARP_SHADOW_NEW_SIL_RES : PORT_SHARP_SHADOW_SIL_RES;
}

static inline int PortSharpShadowSoftRes(bool newModel)
{
    return newModel ? PORT_SHARP_SHADOW_NEW_SOFT_RES : PORT_SHARP_SHADOW_SOFT_RES;
}

// Part of the ground's light that the player's sharp shadow takes away, of 255:
// - v runs over the shadow picture from the feet to the head
// - as on PC, half the time cycle's strength at the feet fades to a quarter at the head
static inline uint8_t PortSharpShadowShade(int strength, float v)
{
    if (v < 0.0f)
        v = 0.0f;
    if (v > 1.0f)
        v = 1.0f;
    return (uint8_t)(strength * (128.0f - 64.0f * v) / 255.0f);
}

// Compute smooth daylight factor in [0, 1] from sun elevation and shadow strength.
static inline float PortSharpShadowDaylightFactor(float sunDirZ, int shadowStrength)
{
    if (shadowStrength <= 0 || sunDirZ <= 0.05f)
        return 0.0f;
    float elev = (sunDirZ - 0.05f) / 0.45f;
    if (elev > 1.0f)
        elev = 1.0f;
    float strength = (float)shadowStrength / 200.0f;
    if (strength > 1.0f)
        strength = 1.0f;
    return elev * strength;
}

// Attenuate warm sunlight channels slightly more than blue for cool outdoor daytime shadows.
static inline void PortSharpShadowTintedShade(int strength, float v, float daylight, uint8_t *outR, uint8_t *outG,
                                              uint8_t *outB)
{
    const float base = (float)PortSharpShadowShade(strength, v);
    float t = daylight;
    if (t < 0.0f)
        t = 0.0f;
    else if (t > 1.0f)
        t = 1.0f;
    const float r = base * (1.0f + 0.06f * t);
    const float g = base;
    const float b = base * (1.0f - 0.12f * t);
    *outR = (uint8_t)(r > 255.0f ? 255.0f : (r < 0.0f ? 0.0f : r + 0.5f));
    *outG = (uint8_t)(g > 255.0f ? 255.0f : (g < 0.0f ? 0.0f : g + 0.5f));
    *outB = (uint8_t)(b > 255.0f ? 255.0f : (b < 0.0f ? 0.0f : b + 0.5f));
}

// Texture offset of one copy in silhouette texels.
static inline void PortSharpShadowCopyOffset(int copy, float *u, float *v)
{
    *u = (copy & 1) ? 1.0f : -1.0f;
    *v = (copy & 2) ? 1.0f : -1.0f;
}

#ifdef GTASA_3DS_TEST_HARNESS
// Draw the shadow with its soft edge, or with the hard edge of the bare silhouette.
void PortSharpShadowSetSoft(bool soft);
#endif

#endif
