#ifndef GTASA_3DS_SHARP_SHADOW_H
#define GTASA_3DS_SHARP_SHADOW_H

#include <stdint.h>

enum {
    // Power of two of the soft shadow picture's side, half that of the silhouette it is made from.
    PORT_SHARP_SHADOW_SOFT_RES = 5,
    // Copies of the silhouette laid over each other, one texel off to every corner.
    PORT_SHARP_SHADOW_COPIES = 4,
    // Shade of each copy, a quarter of full white.
    PORT_SHARP_SHADOW_COPY_SHADE = 64,
};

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
