// Host unit tests for Vorbis float-to-int rounding, fast bitreader, floor math, and word-XOR decryption.
#include "Audio/AEStreamTransformer.h"
#include "codebook.h"
#include "os.h"

#include <fenv.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void TestVorbisFtoiRounding()
{
    // Verify non-halfway values round identically across every implementation.
    struct Case {
        float input;
        int expected;
    };
    static const Case exact[] = {
        {0.0f, 0},          {-0.0f, 0},         {0.25f, 0},         {-0.25f, 0},
        {0.499f, 0},        {-0.499f, 0},       {0.501f, 1},        {-0.501f, -1},
        {1.0f, 1},          {-1.0f, -1},        {127.4f, 127},      {-128.4f, -128},
        {32767.4f, 32767},  {-32767.6f, -32768}, {-32768.0f, -32768}, {32768.0f, 32768},
    };
    for (unsigned i = 0; i < sizeof(exact) / sizeof(exact[0]); i++)
        CHECK(vorbis_ftoi(exact[i].input) == exact[i].expected);

    // Sweep dense 16-bit PCM amplitudes and verify rounding stays within 0.5 LSB.
    for (int sample = -32768; sample <= 32767; sample += 17) {
        float scaled = (float)sample + 0.37f;
        CHECK(vorbis_ftoi(scaled) == sample);
        float negScaled = (float)sample - 0.37f;
        CHECK(vorbis_ftoi(negScaled) == sample);
    }

    // Verify IEEE round-to-nearest-even semantics matching ARM VFP vcvtr.s32.f32.
    fesetround(FE_TONEAREST);
    CHECK(lrintf(-0.5f) == 0L);
    CHECK(lrintf(0.5f) == 0L);
    CHECK(lrintf(-1.5f) == -2L);
    CHECK(lrintf(1.5f) == 2L);
    CHECK(lrintf(-2.5f) == -2L);
    CHECK(lrintf(2.5f) == 2L);
    CHECK(lrintf(-32768.0f) == -32768L);
    CHECK(lrintf(32767.4f) == 32767L);
}

void ReferenceTransform(unsigned char *buf, unsigned long size, unsigned long virtualOffset)
{
    static const unsigned char temp[AE_STREAM_KEY_SIZE] = {0xea, 0x3b, 0xc6, 0xa2, 0x9e, 0xad, 0x12, 0xf4,
                                                           0x40, 0xb9, 0xdd, 0x28, 0x91, 0xe5, 0xf1, 0xfe};
    unsigned char key[AE_STREAM_KEY_SIZE];
    for (int i = 0; i < AE_STREAM_KEY_SIZE; i++)
        key[i] = (unsigned char)(temp[i] ^ i);
    for (unsigned long i = 0; i < size; i++)
        buf[i] ^= key[(virtualOffset + i) & (AE_STREAM_KEY_SIZE - 1)];
}

void TestStreamTransformerWordXor()
{
    CAEStreamTransformer transformer;
    unsigned char storage[128];
    unsigned char expected[128];

    // Exercise every buffer alignment (0..3), offset phase (0..31), and length (0..80).
    for (unsigned align = 0; align < 4; align++) {
        for (unsigned long offset = 0; offset < 32; offset++) {
            for (unsigned long len = 0; len <= 80; len++) {
                memset(storage, 0xa5, sizeof(storage));
                memset(expected, 0xa5, sizeof(expected));
                for (unsigned long i = 0; i < len; i++) {
                    unsigned char v = (unsigned char)((i * 37u + offset * 13u + align) & 0xffu);
                    storage[align + i] = v;
                    expected[align + i] = v;
                }
                transformer.TransformBuffer(storage + align, len, offset);
                ReferenceTransform(expected + align, len, offset);
                // Verify both payload bytes and surrounding guard bytes stay intact.
                CHECK(memcmp(storage, expected, sizeof(storage)) == 0);
                // Applying the XOR transform twice restores the original plaintext.
                transformer.TransformBuffer(storage + align, len, offset);
                for (unsigned long i = 0; i < len; i++) {
                    unsigned char v = (unsigned char)((i * 37u + offset * 13u + align) & 0xffu);
                    CHECK(storage[align + i] == v);
                }
            }
        }
    }
}

// Reference bit-by-bit LSB reader matching libogg oggpack_read semantics.
long RefReadBits(const unsigned char *buf, int bytes, int *bitPos, int n)
{
    if (n < 0 || n > 32)
        return -1;
    if (n == 0)
        return (*bitPos > bytes * 8) ? -1 : 0;
    if (*bitPos + n > bytes * 8) {
        *bitPos = bytes * 8 + 1;
        return -1;
    }
    uint32_t out = 0;
    for (int i = 0; i < n; i++) {
        int pos = *bitPos + i;
        uint32_t bit = (uint32_t)((buf[pos >> 3] >> (pos & 7)) & 1u);
        out |= bit << i;
    }
    *bitPos += n;
    return (long)out;
}

void TestFastBitReaderParity()
{
    unsigned char data[72];
    uint32_t rng = 0x13579bdfu;
    for (unsigned i = 0; i < sizeof(data); i++) {
        rng = rng * 1664525u + 1013904223u;
        data[i] = (unsigned char)(rng >> 24);
    }

    // Exercise every packet byte length (0..64) and initial bit offset (0..7).
    for (int len = 0; len <= 64; len++) {
        for (int startBit = 0; startBit < 8; startBit++) {
            int startByte = len > 0 ? (startBit % len) : 0;
            int totalBitPos = startByte * 8 + (len > 0 ? startBit : 0);
            if (totalBitPos > len * 8)
                continue;

            oggpack_buffer opb;
            memset(&opb, 0, sizeof(opb));
            opb.buffer = data;
            opb.storage = len;
            opb.ptr = data + (totalBitPos >> 3);
            opb.endbyte = totalBitPos >> 3;
            opb.endbit = totalBitPos & 7;

            vorbis_fast_br br;
            vorbis_br_init(&br, &opb);
            int refBit = totalBitPos;

            // Read variable widths 0..32 until EOF, then verify overflow state and sync.
            for (int step = 0; step < 96; step++) {
                rng = rng * 1664525u + 1013904223u;
                int width = (int)((rng >> 24) % 33u);
                long got = vorbis_br_read(&br, width);
                long exp = RefReadBits(data, len, &refBit, width);
                CHECK(got == exp);
                if (exp < 0)
                    break;
                // Periodically verify mid-stream sync matches exact byte/bit offset.
                if ((step & 3) == 0) {
                    oggpack_buffer synced = opb;
                    vorbis_br_sync(&br, &synced);
                    CHECK(synced.ptr == data + (refBit >> 3));
                    CHECK(synced.endbyte == (refBit >> 3));
                    CHECK(synced.endbit == (refBit & 7));
                    vorbis_br_init(&br, &synced);
                }
            }
            vorbis_br_sync(&br, &opb);
            if (refBit > len * 8) {
                CHECK(opb.ptr == NULL && opb.endbyte == len && opb.endbit == 1);
            } else {
                CHECK(opb.ptr == data + (refBit >> 3));
                CHECK(opb.endbyte == (refBit >> 3));
                CHECK(opb.endbit == (refBit & 7));
            }
        }
    }
}

void TestFloorRecipAndCouplingParity()
{
    // Verify Q24 render_point reciprocal matches exact integer division for ady <= 255.
    static const int adxCases[] = {2, 3, 5, 7, 13, 31, 64, 127, 255, 513, 1024, 2047, 4096, 32768};
    for (unsigned c = 0; c < sizeof(adxCases) / sizeof(adxCases[0]); c++) {
        int adx = adxCases[c];
        for (int s = 1; s <= 16; s++) {
            int dx = (adx * s) / 17;
            if (dx <= 0)
                dx = 1;
            if (dx >= adx)
                dx = adx - 1;
            uint32_t ratio = (uint32_t)((((uint64_t)dx << 24) + (uint64_t)(adx - 1)) / (uint64_t)adx);
            for (int ady = 0; ady <= 255; ady++) {
                int expected = (ady * dx) / adx;
                int got = (int)(((uint32_t)ady * ratio) >> 24);
                CHECK(got == expected);
            }
        }
    }

    // Verify Q16 render_line reciprocal matches exact division for all 2 <= adx <= 127, 0 <= ady <= 255.
    for (int adx = 2; adx <= 127; adx++) {
        uint16_t recip = (uint16_t)((65536u + (unsigned)adx - 1u) / (unsigned)adx);
        for (int ady = 0; ady <= 255; ady++) {
            int expected = ady / adx;
            int got = (int)(((unsigned)ady * (unsigned)recip) >> 16);
            CHECK(got == expected);
        }
    }

    // Verify branchless stereo decoupling matches stock 4-branch truth table across signs and zeros.
    static const float vals[] = {-12.5f, -1.0f, -0.001f, -0.0f, 0.0f, 0.001f, 1.0f, 12.5f};
    for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
        for (unsigned j = 0; j < sizeof(vals) / sizeof(vals[0]); j++) {
            float mag = vals[i], ang = vals[j];
            float refM, refA;
            if (mag > 0.0f) {
                if (ang > 0.0f) {
                    refM = mag;
                    refA = mag - ang;
                } else {
                    refA = mag;
                    refM = mag + ang;
                }
            } else {
                if (ang > 0.0f) {
                    refM = mag;
                    refA = mag + ang;
                } else {
                    refA = mag;
                    refM = mag - ang;
                }
            }
            float absAng = fabsf(ang);
            float mod = (mag > 0.0f) ? (mag - absAng) : (mag + absAng);
            int angPos = (ang > 0.0f);
            float gotM = angPos ? mag : mod;
            float gotA = angPos ? mod : mag;
            CHECK(gotM == refM && gotA == refA);
        }
    }
}

}  // namespace

int main()
{
    TestVorbisFtoiRounding();
    TestStreamTransformerWordXor();
    TestFastBitReaderParity();
    TestFloorRecipAndCouplingParity();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("vorbis_ftoi_3ds: all checks passed\n");
    return 0;
}
