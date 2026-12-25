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

struct PortPostColourFilterParams {
    unsigned char liftR;
    unsigned char liftG;
    unsigned char liftB;
    unsigned char tintR;
    unsigned char tintG;
    unsigned char tintB;
    unsigned char tintA;
    bool drawLift;
    bool drawTint;
};

// Compute untextured ColourFilter quad parameters and skip quads with zero RGB contribution.
static inline PortPostColourFilterParams PortPostComputeColourFilter(unsigned char r1, unsigned char g1,
                                                                     unsigned char b1, unsigned char a1,
                                                                     unsigned char r2, unsigned char g2,
                                                                     unsigned char b2, unsigned char a2,
                                                                     bool stereoActive)
{
    (void)stereoActive;
    PortPostColourFilterParams out;
    int pr1 = ((int)r1 * (int)a1) / 255;
    int pg1 = ((int)g1 * (int)a1) / 255;
    int pb1 = ((int)b1 * (int)a1) / 255;
    int pr2 = ((int)r2 * (int)a2) / 255;
    int pg2 = ((int)g2 * (int)a2) / 255;
    int pb2 = ((int)b2 * (int)a2) / 255;

    int sumR = pr1 + pr2;
    int sumG = pg1 + pg2;
    int sumB = pb1 + pb2;
    int lr = (sumR * 3) / 4;
    int lg = (sumG * 3) / 4;
    int lb = (sumB * 3) / 4;
    out.liftR = (unsigned char)(lr > 255 ? 255 : lr);
    out.liftG = (unsigned char)(lg > 255 ? 255 : lg);
    out.liftB = (unsigned char)(lb > 255 ? 255 : lb);
    out.tintR = (unsigned char)(sumR > 255 ? 255 : sumR);
    out.tintG = (unsigned char)(sumG > 255 ? 255 : sumG);
    out.tintB = (unsigned char)(sumB > 255 ? 255 : sumB);
    out.tintA = (unsigned char)(((int)a1 + (int)a2) / 32);

    out.drawLift = (out.liftR || out.liftG || out.liftB) != 0;
    out.drawTint = out.tintA != 0 && (out.tintR || out.tintG || out.tintB);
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
