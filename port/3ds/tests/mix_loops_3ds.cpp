// Compare the run-based sound mixer against the per-sample loop across random voices.
#include "mix_loops_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

const unsigned BLOCK = 512;
const uint32_t OUTPUT_RATE = 32728;
int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

float Sample(const PortMixSource &source, uint32_t frame, uint32_t next, int channel, unsigned fraction)
{
    float first, second;
    if (source.bits == 16) {
        const short *samples = (const short *)source.data;
        first = samples[frame * source.channels + channel];
        second = samples[next * source.channels + channel];
    } else {
        const unsigned char *samples = (const unsigned char *)source.data;
        first = (int)samples[frame * source.channels + channel] - 128;
        second = (int)samples[next * source.channels + channel] - 128;
        first *= 256.0f;
        second *= 256.0f;
    }
    return first + (second - first) * ((float)fraction / 4096.0f);
}

float RunBand(PortMixBand &band, int channel, float input)
{
    float output = band.b0 * input + band.z1[channel];
    band.z1[channel] = band.b1 * input - band.a1 * output + band.z2[channel];
    band.z2[channel] = band.b2 * input - band.a2 * output;
    return output;
}

// The mixer's per-sample loop as the reference implementation.
bool Today(const PortMixSource &source, uint64_t *at, PortMixBand *bands, unsigned bandCount, PortMixGains gains,
           float *output, float *send, unsigned count)
{
    uint64_t position = *at;
    const uint64_t end = (uint64_t)source.frames << 16;
    float left = gains.left, right = gains.right;
    for (unsigned i = 0; i < count; i++) {
        if (position >= end) {
            position = 0;
            if (!source.looping) {
                *at = 0;
                return false;
            }
        }
        const uint32_t frame = (uint32_t)(position >> 16);
        uint32_t next = frame + 1;
        if (next >= source.frames)
            next = source.looping ? 0 : frame;
        const unsigned fraction = ((unsigned)position >> 4) & 0xfff;
        left += gains.leftStep;
        right += gains.rightStep;
        float first = Sample(source, frame, next, 0, fraction);
        float second = source.channels == 2 ? Sample(source, frame, next, 1, fraction) : first;
        for (unsigned band = 0; band < bandCount; band++) {
            first = RunBand(bands[band], 0, first);
            second = source.channels == 2 ? RunBand(bands[band], 1, second) : first;
        }
        output[i * 2] += first * left;
        output[i * 2 + 1] += second * right;
        if (source.channels == 1 && gains.send > 0.0f)
            send[i] += first * (left + right) * gains.send;
        position += source.step;
        while (source.looping && position >= end)
            position -= end;
    }
    *at = position;
    return true;
}

void PackToday(const float *sums, short *output, unsigned samples)
{
    for (unsigned i = 0; i < samples; i++) {
        int value = (int)(sums[i] + (sums[i] >= 0.0f ? 0.5f : -0.5f));
        output[i] = value > 32767 ? 32767 : value < -32768 ? -32768 : value;
    }
}

unsigned Random()
{
    static uint32_t state = 12345;
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

float Fraction() { return (float)(Random() & 0xffff) / 65536.0f; }

struct Voice {
    unsigned char data[8192];
    PortMixSource source;
    PortMixBand bands[2];
    unsigned bandCount;
    PortMixGains gains;
    uint64_t position;
};

void Make(Voice &voice)
{
    for (unsigned i = 0; i < sizeof(voice.data); i++)
        voice.data[i] = (unsigned char)Random();
    voice.source.data = voice.data;
    voice.source.channels = 1 + (Random() & 1);
    voice.source.bits = (Random() & 3) ? 16 : 8;
    // Mix buffers ranging from one frame up to more than a block.
    const uint32_t most = sizeof(voice.data) / (voice.source.channels * voice.source.bits / 8);
    voice.source.frames = Random() & 3 ? 200 + Random() % (most - 200) : 1 + Random() % 40;
    voice.source.looping = (Random() & 1) != 0;
    const uint32_t rate = Random() & 3 ? 4000 + Random() % 60000 : 1 + Random() % 200000;
    voice.source.step = ((uint64_t)rate << 16) / OUTPUT_RATE;
    voice.bandCount = Random() % 3;
    for (int i = 0; i < 2; i++) {
        PortMixBand &band = voice.bands[i];
        memset(&band, 0, sizeof(band));
        band.b0 = 0.9f + 0.2f * Fraction();
        band.b1 = band.a1 = -1.6f + 0.3f * Fraction();
        band.b2 = 0.7f + 0.1f * Fraction();
        band.a2 = 0.7f + 0.1f * Fraction();
    }
    voice.gains.left = Random() & 7 ? Fraction() : 0.0f;
    voice.gains.right = Random() & 7 ? Fraction() : 1.0f;
    const bool ramp = (Random() & 1) != 0;
    voice.gains.leftStep = ramp ? (Fraction() - voice.gains.left) / BLOCK : 0.0f;
    voice.gains.rightStep = ramp ? (Fraction() - voice.gains.right) / BLOCK : 0.0f;
    voice.gains.send = voice.source.channels == 1 && (Random() & 1) ? Fraction() : 0.0f;
    // Include cursors at or past the buffer end among normal positions.
    voice.position = Random() & 15 ? (((uint64_t)(Random() % voice.source.frames) << 16) | (Random() & 0xffff))
                                   : (uint64_t)(voice.source.frames + (Random() & 1)) << 16;
}

void ExactEqualsToday()
{
    static Voice voice;
    static float today[BLOCK * 2], exact[BLOCK * 2], todaySend[BLOCK], exactSend[BLOCK];
    static short todayOut[BLOCK * 2], exactOut[BLOCK * 2];
    unsigned stopped = 0;
    for (int block = 0; block < 300; block++) {
        memset(today, 0, sizeof(today));
        memset(exact, 0, sizeof(exact));
        memset(todaySend, 0, sizeof(todaySend));
        memset(exactSend, 0, sizeof(exactSend));
        for (int number = 0; number < 24; number++) {
            Make(voice);
            PortMixBand bands[2] = {voice.bands[0], voice.bands[1]};
            PortMixBand *const chosen[2] = {&bands[0], &bands[1]};
            uint64_t position = voice.position;
            CHECK(PortMixFits(voice.source, BLOCK));
            const bool goesOn = Today(voice.source, &voice.position, voice.bands, voice.bandCount, voice.gains, today,
                                      todaySend, BLOCK);
            CHECK(PortMixExact(voice.source, &position, chosen, voice.bandCount, voice.gains, exact, exactSend,
                               BLOCK) == goesOn);
            CHECK(position == voice.position);
            CHECK(memcmp(bands, voice.bands, sizeof(bands[0]) * voice.bandCount) == 0);
            stopped += !goesOn;
        }
        CHECK(memcmp(today, exact, sizeof(today)) == 0);
        CHECK(memcmp(todaySend, exactSend, sizeof(todaySend)) == 0);
        PackToday(today, todayOut, BLOCK * 2);
        PortMixPack(exact, exactOut, BLOCK * 2);
        CHECK(memcmp(todayOut, exactOut, sizeof(todayOut)) == 0);
        if (failures > 20)
            return;
    }
    CHECK(stopped > 100);
}

void Limits()
{
    PortMixSource source = {NULL, 100, 1, 16, true, 0xffff0000u / BLOCK};
    CHECK(!PortMixFits(source, BLOCK));
    source.step--;
    CHECK(PortMixFits(source, BLOCK));
    source.step = 0;
    CHECK(!PortMixFits(source, BLOCK));
    // Sums outside 16-bit range clamp to the limits instead of wrapping.
    const float floats[6] = {40000.0f, -40000.0f, 0.5f, -0.5f, 0.49f, -0.0f};
    short out[6];
    PortMixPack(floats, out, 6);
    CHECK(out[0] == 32767 && out[1] == -32768 && out[2] == 1 && out[3] == -1 && out[4] == 0 && out[5] == 0);
}

}  // namespace

int main()
{
    ExactEqualsToday();
    Limits();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("mix_loops_3ds: all checks passed\n");
    return 0;
}
