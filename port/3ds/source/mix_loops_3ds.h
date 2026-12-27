#ifndef GTASA_3DS_MIX_LOOPS_H
#define GTASA_3DS_MIX_LOOPS_H

#include <stdint.h>

// One equaliser band with its filter coefficients and both channel states.
struct PortMixBand {
    float b0, b1, b2, a1, a2;
    float z1[2], z2[2];
};

struct PortMixSource {
    const void *data;
    uint32_t frames;
    int channels, bits;
    bool looping;
    // Source frames advanced per output frame in 1/65536 fixed-point steps.
    uint64_t step;
};

struct PortMixGains {
    float left, right;
    float leftStep, rightStep;
    // Linear reverb send weight for mono voices, or zero when inactive.
    float send;
};

// Return true when one block's step count fits in 32-bit fixed point.
bool PortMixFits(const PortMixSource &source, unsigned count);
// Add COUNT frames of a voice and advance its playback cursor.
// Returns false once a non-looping sound reaches the end of its buffer.
bool PortMixExact(const PortMixSource &source, uint64_t *position, PortMixBand *const *bands, unsigned bandCount,
                  PortMixGains gains, float *output, float *send, unsigned count);
// Round and clamp SAMPLES float sums into signed 16-bit output samples.
void PortMixPack(const float *floats, short *output, unsigned samples);

#endif
