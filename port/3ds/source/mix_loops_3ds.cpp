#include "mix_loops_3ds.h"

#include <stddef.h>
#include <string.h>

namespace {

const float FRACTION = 1.0f / 4096.0f;
const unsigned PIECE = 64;
const unsigned FUSED_MAX_BANDS = 2;

#ifdef __GNUC__
#define MIX_NOINLINE __attribute__((noinline))
#else
#define MIX_NOINLINE
#endif

// Sample INDEX of a voice as a 16-bit value.
template <int BITS> inline int At(const void *data, uint32_t index)
{
    return BITS == 16 ? (int)((const short *)data)[index] : ((int)((const unsigned char *)data)[index] - 128) * 256;
}

// The value between two samples, rounded once by the product and once by the sum.
inline float Between(int first, int second, uint32_t at)
{
    return (float)first + (float)((second - first) * (int)((at >> 4) & 0xfff)) * FRACTION;
}

// Positive zero has all bits clear; negative zero could alter band state bits if skipped.
inline bool IsPosZero(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits == 0u;
}

inline bool BandIsIdentity(const PortMixBand &band, int channels)
{
    if (band.b0 != 1.0f || band.b1 != band.a1 || band.b2 != band.a2)
        return false;
    if (!IsPosZero(band.z1[0]) || !IsPosZero(band.z2[0]))
        return false;
    return channels == 1 || (IsPosZero(band.z1[1]) && IsPosZero(band.z2[1]));
}

// Count frames from POSITION whose next sample also lies in the buffer.
// Stops at LEFT frames and returns zero on the buffer's final frame.
unsigned Run(const PortMixSource &source, uint64_t position, unsigned left)
{
    const uint64_t last = (uint64_t)(source.frames - 1) << 16;
    if (position >= last)
        return 0;
    const uint64_t room = last - position;
    if (source.step * (left - 1) < room)
        return left;
    return (unsigned)((room + source.step - 1) / source.step);
}

template <int BITS, bool RAMP> struct Exact {
    static void Mono(const void *data, uint32_t at, uint32_t step, PortMixGains &gains, float *output, unsigned count)
    {
        float left = gains.left, right = gains.right;
        const float leftStep = gains.leftStep, rightStep = gains.rightStep;
        // Four samples at once, so one sum need not wait for the one before it.
        for (; count >= 4; count -= 4, output += 8) {
            const uint32_t i0 = at >> 16, f0 = at;
            at += step;
            const uint32_t i1 = at >> 16, f1 = at;
            at += step;
            const uint32_t i2 = at >> 16, f2 = at;
            at += step;
            const uint32_t i3 = at >> 16, f3 = at;
            at += step;
            const float s0 = Between(At<BITS>(data, i0), At<BITS>(data, i0 + 1), f0);
            const float s1 = Between(At<BITS>(data, i1), At<BITS>(data, i1 + 1), f1);
            const float s2 = Between(At<BITS>(data, i2), At<BITS>(data, i2 + 1), f2);
            const float s3 = Between(At<BITS>(data, i3), At<BITS>(data, i3 + 1), f3);
            float o0 = output[0], o1 = output[1], o2 = output[2], o3 = output[3];
            float o4 = output[4], o5 = output[5], o6 = output[6], o7 = output[7];
            if (RAMP) {
                left += leftStep;
                right += rightStep;
                o0 += s0 * left;
                o1 += s0 * right;
                left += leftStep;
                right += rightStep;
                o2 += s1 * left;
                o3 += s1 * right;
                left += leftStep;
                right += rightStep;
                o4 += s2 * left;
                o5 += s2 * right;
                left += leftStep;
                right += rightStep;
                o6 += s3 * left;
                o7 += s3 * right;
            } else {
                o0 += s0 * left;
                o1 += s0 * right;
                o2 += s1 * left;
                o3 += s1 * right;
                o4 += s2 * left;
                o5 += s2 * right;
                o6 += s3 * left;
                o7 += s3 * right;
            }
            output[0] = o0;
            output[1] = o1;
            output[2] = o2;
            output[3] = o3;
            output[4] = o4;
            output[5] = o5;
            output[6] = o6;
            output[7] = o7;
        }
        for (; count; count--, output += 2, at += step) {
            const uint32_t i = at >> 16;
            const float sample = Between(At<BITS>(data, i), At<BITS>(data, i + 1), at);
            if (RAMP) {
                left += leftStep;
                right += rightStep;
            }
            output[0] += sample * left;
            output[1] += sample * right;
        }
        gains.left = left;
        gains.right = right;
    }
};

template <int BITS, int CHANNELS>
void Resample(const void *data, uint32_t at, uint32_t step, float *left, float *right, unsigned count)
{
    for (unsigned i = 0; i < count; i++, at += step) {
        const uint32_t frame = (at >> 16) * CHANNELS;
        left[i] = Between(At<BITS>(data, frame), At<BITS>(data, frame + CHANNELS), at);
        if (CHANNELS == 2)
            right[i] = Between(At<BITS>(data, frame + 1), At<BITS>(data, frame + 1 + CHANNELS), at);
    }
}

// Process both channels together so each channel hides the other's filter latency.
void EqualiseTwo(PortMixBand &band, float *left, float *right, unsigned count)
{
    const float b0 = band.b0, b1 = band.b1, b2 = band.b2, a1 = band.a1, a2 = band.a2;
    float l1 = band.z1[0], l2 = band.z2[0], r1 = band.z1[1], r2 = band.z2[1];
    for (unsigned i = 0; i < count; i++) {
        const float inLeft = left[i], inRight = right[i];
        const float outLeft = b0 * inLeft + l1;
        const float outRight = b0 * inRight + r1;
        l1 = b1 * inLeft - a1 * outLeft + l2;
        r1 = b1 * inRight - a1 * outRight + r2;
        l2 = b2 * inLeft - a2 * outLeft;
        r2 = b2 * inRight - a2 * outRight;
        left[i] = outLeft;
        right[i] = outRight;
    }
    band.z1[0] = l1;
    band.z2[0] = l2;
    band.z1[1] = r1;
    band.z2[1] = r2;
}

// Both bands and both channels in one pass, keeping the middle samples in registers.
MIX_NOINLINE void EqualiseTwoFused(PortMixBand &band0, PortMixBand &band1, float *left, float *right, unsigned count)
{
    const float b0_0 = band0.b0, b1_0 = band0.b1, b2_0 = band0.b2, a1_0 = band0.a1, a2_0 = band0.a2;
    float l1_0 = band0.z1[0], l2_0 = band0.z2[0], r1_0 = band0.z1[1], r2_0 = band0.z2[1];
    const float b0_1 = band1.b0, b1_1 = band1.b1, b2_1 = band1.b2, a1_1 = band1.a1, a2_1 = band1.a2;
    float l1_1 = band1.z1[0], l2_1 = band1.z2[0], r1_1 = band1.z1[1], r2_1 = band1.z2[1];
    for (unsigned i = 0; i < count; i++) {
        const float inLeft = left[i], inRight = right[i];
        const float midLeft = b0_0 * inLeft + l1_0;
        const float midRight = b0_0 * inRight + r1_0;
        const float outLeft = b0_1 * midLeft + l1_1;
        const float outRight = b0_1 * midRight + r1_1;
        l1_0 = b1_0 * inLeft - a1_0 * midLeft + l2_0;
        r1_0 = b1_0 * inRight - a1_0 * midRight + r2_0;
        l2_0 = b2_0 * inLeft - a2_0 * midLeft;
        r2_0 = b2_0 * inRight - a2_0 * midRight;
        l1_1 = b1_1 * midLeft - a1_1 * outLeft + l2_1;
        r1_1 = b1_1 * midRight - a1_1 * outRight + r2_1;
        l2_1 = b2_1 * midLeft - a2_1 * outLeft;
        r2_1 = b2_1 * midRight - a2_1 * outRight;
        left[i] = outLeft;
        right[i] = outRight;
    }
    band0.z1[0] = l1_0;
    band0.z2[0] = l2_0;
    band0.z1[1] = r1_0;
    band0.z2[1] = r2_0;
    band1.z1[0] = l1_1;
    band1.z2[0] = l2_1;
    band1.z1[1] = r1_1;
    band1.z2[1] = r2_1;
}

void Equalise(PortMixBand &band, float *samples, unsigned count)
{
    const float b0 = band.b0, b1 = band.b1, b2 = band.b2, a1 = band.a1, a2 = band.a2;
    float z1 = band.z1[0], z2 = band.z2[0];
    for (unsigned i = 0; i < count; i++) {
        const float input = samples[i];
        const float output = b0 * input + z1;
        z1 = b1 * input - a1 * output + z2;
        z2 = b2 * input - a2 * output;
        samples[i] = output;
    }
    band.z1[0] = z1;
    band.z2[0] = z2;
}

MIX_NOINLINE void EqualiseFused(PortMixBand &band0, PortMixBand &band1, float *samples, unsigned count)
{
    const float b0_0 = band0.b0, b1_0 = band0.b1, b2_0 = band0.b2, a1_0 = band0.a1, a2_0 = band0.a2;
    float z1_0 = band0.z1[0], z2_0 = band0.z2[0];
    const float b0_1 = band1.b0, b1_1 = band1.b1, b2_1 = band1.b2, a1_1 = band1.a1, a2_1 = band1.a2;
    float z1_1 = band1.z1[0], z2_1 = band1.z2[0];
    for (unsigned i = 0; i < count; i++) {
        const float input = samples[i];
        const float mid = b0_0 * input + z1_0;
        const float output = b0_1 * mid + z1_1;
        z1_0 = b1_0 * input - a1_0 * mid + z2_0;
        z2_0 = b2_0 * input - a2_0 * mid;
        z1_1 = b1_1 * mid - a1_1 * output + z2_1;
        z2_1 = b2_1 * mid - a2_1 * output;
        samples[i] = output;
    }
    band0.z1[0] = z1_0;
    band0.z2[0] = z2_0;
    band1.z1[0] = z1_1;
    band1.z2[0] = z2_1;
}

template <bool RAMP, bool SEND>
void ExactMixOut(const float *first, const float *second, PortMixGains &gains, float *output, float *send,
                 unsigned count)
{
    float left = gains.left, right = gains.right;
    const float leftStep = gains.leftStep, rightStep = gains.rightStep;
    const float sendGain = gains.send;
    const float sumLR = left + right;
    for (; count >= 4; count -= 4, first += 4, second += 4, output += 8) {
        const float f0 = first[0], f1 = first[1], f2 = first[2], f3 = first[3];
        const float s0 = second[0], s1 = second[1], s2 = second[2], s3 = second[3];
        float o0 = output[0], o1 = output[1], o2 = output[2], o3 = output[3];
        float o4 = output[4], o5 = output[5], o6 = output[6], o7 = output[7];
        if (RAMP) {
            left += leftStep;
            right += rightStep;
            o0 += f0 * left;
            o1 += s0 * right;
            if (SEND)
                send[0] += f0 * (left + right) * sendGain;
            left += leftStep;
            right += rightStep;
            o2 += f1 * left;
            o3 += s1 * right;
            if (SEND)
                send[1] += f1 * (left + right) * sendGain;
            left += leftStep;
            right += rightStep;
            o4 += f2 * left;
            o5 += s2 * right;
            if (SEND)
                send[2] += f2 * (left + right) * sendGain;
            left += leftStep;
            right += rightStep;
            o6 += f3 * left;
            o7 += s3 * right;
            if (SEND)
                send[3] += f3 * (left + right) * sendGain;
        } else {
            o0 += f0 * left;
            o1 += s0 * right;
            o2 += f1 * left;
            o3 += s1 * right;
            o4 += f2 * left;
            o5 += s2 * right;
            o6 += f3 * left;
            o7 += s3 * right;
            if (SEND) {
                send[0] += f0 * sumLR * sendGain;
                send[1] += f1 * sumLR * sendGain;
                send[2] += f2 * sumLR * sendGain;
                send[3] += f3 * sumLR * sendGain;
            }
        }
        output[0] = o0;
        output[1] = o1;
        output[2] = o2;
        output[3] = o3;
        output[4] = o4;
        output[5] = o5;
        output[6] = o6;
        output[7] = o7;
        if (SEND)
            send += 4;
    }
    for (; count; count--, first++, second++, output += 2) {
        if (RAMP) {
            left += leftStep;
            right += rightStep;
        }
        output[0] += first[0] * left;
        output[1] += second[0] * right;
        if (SEND)
            *send++ += first[0] * (RAMP ? (left + right) : sumLR) * sendGain;
    }
    gains.left = left;
    gains.right = right;
}

// Mix stereo, equalised, or reverb-sent voices in cache-sized pieces.
void ExactPieces(const PortMixSource &source, const void *data, uint32_t at, PortMixBand *const *bands,
                 unsigned bandCount, PortMixGains &gains, float *output, float *send, unsigned count)
{
    const uint32_t step = (uint32_t)source.step;
    const bool ramp = gains.leftStep != 0.0f || gains.rightStep != 0.0f;
    float samples[2][PIECE];
    while (count) {
        const unsigned piece = count < PIECE ? count : PIECE;
        if (source.channels == 1)
            (source.bits == 16 ? Resample<16, 1> : Resample<8, 1>)(data, at, step, samples[0], samples[1], piece);
        else
            (source.bits == 16 ? Resample<16, 2> : Resample<8, 2>)(data, at, step, samples[0], samples[1], piece);
        if (bandCount == 2) {
            if (source.channels == 2)
                EqualiseTwoFused(*bands[0], *bands[1], samples[0], samples[1], piece);
            else
                EqualiseFused(*bands[0], *bands[1], samples[0], piece);
        } else {
            for (unsigned band = 0; band < bandCount; band++) {
                if (source.channels == 2)
                    EqualiseTwo(*bands[band], samples[0], samples[1], piece);
                else
                    Equalise(*bands[band], samples[0], piece);
            }
        }
        const float *second = samples[source.channels - 1];
        if (send) {
            (ramp ? ExactMixOut<true, true> : ExactMixOut<false, true>)(samples[0], second, gains, output, send, piece);
            send += piece;
        } else {
            (ramp ? ExactMixOut<true, false> : ExactMixOut<false, false>)(samples[0], second, gains, output, NULL,
                                                                          piece);
        }
        output += piece * 2;
        at += step * piece;
        count -= piece;
    }
}

inline int Limited(int value)
{
#ifdef __arm__
    int result;
    __asm__("ssat %0, #16, %1" : "=r"(result) : "r"(value));
    return result;
#else
    return value > 32767 ? 32767 : value < -32768 ? -32768 : value;
#endif
}

// Holds the final frame paired with its wrap or clamp neighbour.
struct Seam {
    short data[4];
};

const void *MakeSeam(const PortMixSource &source, uint32_t frame, Seam &seam)
{
    const uint32_t next = source.looping ? 0 : frame;
    if (source.bits == 16) {
        const short *data = (const short *)source.data;
        for (int channel = 0; channel < source.channels; channel++) {
            seam.data[channel] = data[frame * source.channels + channel];
            seam.data[source.channels + channel] = data[next * source.channels + channel];
        }
    } else {
        const unsigned char *data = (const unsigned char *)source.data;
        unsigned char *bytes = (unsigned char *)seam.data;
        for (int channel = 0; channel < source.channels; channel++) {
            bytes[channel] = data[frame * source.channels + channel];
            bytes[source.channels + channel] = data[next * source.channels + channel];
        }
    }
    return seam.data;
}

void ExactRun(const PortMixSource &source, const void *data, uint32_t at, PortMixBand *const *bands, unsigned bandCount,
              PortMixGains &gains, float *output, float *send, unsigned count)
{
    const uint32_t step = (uint32_t)source.step;
    if (source.channels == 2 || bandCount || send) {
        ExactPieces(source, data, at, bands, bandCount, gains, output, send, count);
        return;
    }
    const bool ramp = gains.leftStep != 0.0f || gains.rightStep != 0.0f;
    if (source.bits == 16)
        (ramp ? Exact<16, true>::Mono : Exact<16, false>::Mono)(data, at, step, gains, output, count);
    else
        (ramp ? Exact<8, true>::Mono : Exact<8, false>::Mono)(data, at, step, gains, output, count);
}

}  // namespace

bool PortMixFits(const PortMixSource &source, unsigned count)
{
    return source.step && source.step * count < 0xffff0000u;
}

bool PortMixExact(const PortMixSource &source, uint64_t *position, PortMixBand *const *bands, unsigned bandCount,
                  PortMixGains gains, float *output, float *send, unsigned count)
{
    PortMixBand *active[FUSED_MAX_BANDS];
    if (bandCount <= FUSED_MAX_BANDS) {
        unsigned kept = 0;
        bool canSkipIdentity = true;
        for (unsigned i = 0; i < bandCount; i++) {
            if (canSkipIdentity && BandIsIdentity(*bands[i], source.channels))
                continue;
            active[kept++] = bands[i];
            if (!(bands[i]->b0 > 0.0f))
                canSkipIdentity = false;
        }
        bands = active;
        bandCount = kept;
    }
    const uint64_t end = (uint64_t)source.frames << 16;
    const uint32_t frameBytes = (uint32_t)(source.channels * source.bits / 8);
    float *const reverb = source.channels == 1 && gains.send > 0.0f ? send : NULL;
    uint64_t at = *position;
    for (unsigned done = 0; done < count;) {
        if (at >= end) {
            at = 0;
            if (!source.looping) {
                *position = 0;
                return false;
            }
        }
        const uint32_t frame = (uint32_t)(at >> 16);
        const void *data = (const char *)source.data + frame * frameBytes;
        unsigned run = Run(source, at, count - done);
        Seam seam;
        if (!run) {
            data = MakeSeam(source, frame, seam);
            run = 1;
        }
        ExactRun(source, data, (uint32_t)at & 0xffff, bands, bandCount, gains, output + done * 2,
                 reverb ? reverb + done : NULL, run);
        done += run;
        at += source.step * run;
        while (source.looping && at >= end)
            at -= end;
    }
    *position = at;
    return true;
}

void PortMixPack(const float *floats, short *output, unsigned samples)
{
    for (unsigned i = 0; i < samples; i++) {
        // Copy the sum's sign onto 0.5 without a branch.
        union {
            uint32_t bits;
            float value;
        } half;
        half.value = floats[i];
        half.bits = (half.bits & 0x80000000u) | 0x3f000000u;
        output[i] = (short)Limited((int)(floats[i] + half.value));
    }
}
