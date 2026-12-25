#ifndef GTASA_3DS_RENDER_POST_H
#define GTASA_3DS_RENDER_POST_H

// Separable 3-tap bilinear Gaussian kernel matching a five-sample bell curve.
// Weights sum to one with exact 8-bit values of 75 and 90.
enum { PORT_BLOOM_BLUR_TAPS = 3 };

static inline float PortBloomBlurOffset(int tap)
{
    static const float offsets[PORT_BLOOM_BLUR_TAPS] = {
        0.0f,
        4.0f / 3.0f,
        -4.0f / 3.0f,
    };
    return (tap >= 0 && tap < PORT_BLOOM_BLUR_TAPS) ? offsets[tap] : 0.0f;
}

static inline float PortBloomBlurWeight(int tap)
{
    static const float weights[PORT_BLOOM_BLUR_TAPS] = {
        5.0f / 17.0f,
        6.0f / 17.0f,
        6.0f / 17.0f,
    };
    return (tap >= 0 && tap < PORT_BLOOM_BLUR_TAPS) ? weights[tap] : 0.0f;
}

// Quads of the PC colour filter, which multiplies each channel of the frame by 1 + c1 * a1 + c2 * a2:
// - each quad adds the frame times its colour, so the first one covers factors from 1 to 2
// - the second one raises the channels whose factor is above 2, which the first one has doubled
struct PortPostPcFilterParams {
    unsigned char addR;
    unsigned char addG;
    unsigned char addB;
    unsigned char raiseR;
    unsigned char raiseG;
    unsigned char raiseB;
    bool drawAdd;
    bool drawRaise;
};

static inline void PortPostSplitPcFactor(unsigned char c1, unsigned char a1, unsigned char c2, unsigned char a2,
                                         unsigned char *add, unsigned char *raise)
{
    // What the factor adds to 1, in units of 1 / 65025
    const unsigned int one = 255u * 255u;
    unsigned int sum = (unsigned int)c1 * a1 + (unsigned int)c2 * a2;
    *add = sum >= one ? 255 : (unsigned char)((sum + 127u) / 255u);
    *raise = sum > one ? (unsigned char)((sum - one + 255u) / 510u) : 0;
}

static inline PortPostPcFilterParams PortPostComputePcFilter(unsigned char r1, unsigned char g1, unsigned char b1,
                                                             unsigned char a1, unsigned char r2, unsigned char g2,
                                                             unsigned char b2, unsigned char a2)
{
    PortPostPcFilterParams out;
    PortPostSplitPcFactor(r1, a1, r2, a2, &out.addR, &out.raiseR);
    PortPostSplitPcFactor(g1, a1, g2, a2, &out.addG, &out.raiseG);
    PortPostSplitPcFactor(b1, a1, b2, a2, &out.addB, &out.raiseB);
    out.drawAdd = out.addR || out.addG || out.addB;
    out.drawRaise = out.raiseR || out.raiseG || out.raiseB;
    return out;
}

// Quads of the PlayStation 2 colour filter, which multiplies each channel of the frame by a factor:
// - the first one doubles the channels whose factor is above 2, and most frames need none
// - the second one scales every channel by gain / 127.5, which covers factors from 0 to 2
struct PortPostPs2FilterParams {
    unsigned char doubleR;
    unsigned char doubleG;
    unsigned char doubleB;
    unsigned char gainR;
    unsigned char gainG;
    unsigned char gainB;
    bool drawDouble;
};

// Split the factor c1 / 128 + strength / 128 * c2 / 128, where strength is half of the PC file's a2.
static inline void PortPostSplitPs2Factor(unsigned char c1, unsigned char c2, unsigned char a2,
                                          unsigned char *doubled, unsigned char *gain)
{
    // The factor in units of 1 / 32768
    unsigned int factor = (unsigned int)c1 * 256u + (unsigned int)a2 * c2;
    bool above = factor > 65536u;
    unsigned int unit = above ? 131072u : 65536u;
    *doubled = above ? 255 : 0;
    *gain = (unsigned char)((factor * 255u + unit / 2u) / unit);
}

static inline PortPostPs2FilterParams PortPostComputePs2Filter(unsigned char r1, unsigned char g1, unsigned char b1,
                                                               unsigned char r2, unsigned char g2, unsigned char b2,
                                                               unsigned char a2)
{
    PortPostPs2FilterParams out;
    PortPostSplitPs2Factor(r1, r2, a2, &out.doubleR, &out.gainR);
    PortPostSplitPs2Factor(g1, g2, a2, &out.doubleG, &out.gainG);
    PortPostSplitPs2Factor(b1, b2, a2, &out.doubleB, &out.gainB);
    out.drawDouble = out.doubleR || out.doubleG || out.doubleB;
    return out;
}

#endif
