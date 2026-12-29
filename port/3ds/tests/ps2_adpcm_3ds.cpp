// Host unit tests for Sony SPU-ADPCM decoding, PS2AUDIO.DAT loading, and P2AD streaming.
#include "Audio/AEDataStream.h"
#include "Audio/AEPS2Adpcm.h"
#include "Audio/AEPS2AdpcmDecoder.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

typedef std::vector<uint8_t> Bytes;

int gFailures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            gFailures++;                                                                                               \
        }                                                                                                              \
    } while (0)

void AppendU16LE(Bytes &out, uint16_t v)
{
    out.push_back((uint8_t)(v & 0xFFu));
    out.push_back((uint8_t)((v >> 8) & 0xFFu));
}

void AppendI16LE(Bytes &out, int16_t v) { AppendU16LE(out, (uint16_t)v); }

void AppendU32LE(Bytes &out, uint32_t v)
{
    out.push_back((uint8_t)(v & 0xFFu));
    out.push_back((uint8_t)((v >> 8) & 0xFFu));
    out.push_back((uint8_t)((v >> 16) & 0xFFu));
    out.push_back((uint8_t)((v >> 24) & 0xFFu));
}

void AppendI32LE(Bytes &out, int32_t v) { AppendU32LE(out, (uint32_t)v); }

int gMockStreamsAlive = 0;

CAEDataStream *NewMemoryStream(int id, const Bytes &data, unsigned int start = 0u,
                               unsigned int reportedSize = UINT_MAX)
{
    const unsigned int sz = (reportedSize == UINT_MAX) ? (unsigned int)data.size() : reportedSize;
    return new CAEDataStream(id, const_cast<char *>(reinterpret_cast<const char *>(&data)), (int)start, (int)sz, false);
}

// Reference Sony SPU-ADPCM block decoder for cross-checking against the engine.
void ReferenceDecodeBlock(const uint8_t block[16], int16_t out[28], int32_t &s1, int32_t &s2)
{
    static const int32_t kF0[5] = {0, 60, 115, 98, 122};
    static const int32_t kF1[5] = {0, 0, -52, -55, -60};

    uint32_t shift = block[0] & 0x0Fu;
    if (shift > 12u)
        shift = 9u;
    uint32_t filter = block[0] >> 4;
    if (filter > 4u)
        filter = 4u;

    for (int k = 0; k < 14; k++) {
        uint8_t byte = block[2 + k];
        for (int p = 0; p < 2; p++) {
            int32_t nib = (p == 0) ? (int32_t)(byte & 0x0Fu) : (int32_t)(byte >> 4);
            if (nib >= 8)
                nib -= 16;
            int32_t sample = (nib * (1 << (12u - shift))) + ((s1 * kF0[filter] + s2 * kF1[filter] + 32) >> 6);
            if (sample < -32768)
                sample = -32768;
            else if (sample > 32767)
                sample = 32767;
            out[k * 2 + p] = (int16_t)sample;
            s2 = s1;
            s1 = sample;
        }
    }
}

void MakePatternBlock(uint8_t out[16], uint8_t filter, uint8_t shift, uint8_t seed)
{
    out[0] = (uint8_t)((filter << 4) | (shift & 0x0Fu));
    out[1] = 0x00u;
    for (int k = 0; k < 14; k++) {
        uint8_t lo = (uint8_t)((seed + k * 3) & 0x0Fu);
        uint8_t hi = (uint8_t)((seed + k * 5 + 7) & 0x0Fu);
        out[2 + k] = (uint8_t)(lo | (hi << 4));
    }
}

void TestAdpcmBlockHandVectors()
{
    // Filter 0, shift 12: nibbles decode directly without predictor feedback.
    uint8_t block0[16] = {};
    block0[0] = 0x0Cu; // filter=0, shift=12 -> scale = 1
    block0[2] = 0xF1u; // lo=+1, hi=-1
    block0[3] = 0x87u; // lo=+7, hi=-8
    int16_t out[28] = {};
    int32_t s1 = 1000, s2 = -500;
    AEPS2DecodeAdpcmBlock(block0, out, s1, s2);
    CHECK(out[0] == 1);
    CHECK(out[1] == -1);
    CHECK(out[2] == 7);
    CHECK(out[3] == -8);
    CHECK(out[4] == 0);
    CHECK(s1 == 0 && s2 == 0);

    // Filter 1 (f0=60, f1=0), shift 8 (scale=16): verify exact recurrence.
    uint8_t block1[16] = {};
    block1[0] = 0x18u; // filter=1, shift=8
    block1[2] = 0xE2u; // lo=+2 (+32), hi=-2 (-32)
    block1[3] = 0x00u;
    s1 = 0;
    s2 = 0;
    AEPS2DecodeAdpcmBlock(block1, out, s1, s2);
    // out[0] = 32 + (0+32)>>6 = 32
    // out[1] = -32 + (32*60+32)>>6 = -32 + 30 = -2
    // out[2] = 0 + (-2*60+32)>>6 = (-88)>>6 = -2
    CHECK(out[0] == 32);
    CHECK(out[1] == -2);
    CHECK(out[2] == -2);

    // Filter 2 (f0=115, f1=-52), shift 10 (scale=4), non-zero initial state.
    uint8_t block2[16] = {};
    block2[0] = 0x2Au; // filter=2, shift=10
    block2[2] = 0xD3u; // lo=+3 (+12), hi=-3 (-12)
    s1 = 100;
    s2 = 50;
    AEPS2DecodeAdpcmBlock(block2, out, s1, s2);
    // pred0 = (100*115 + 50*(-52) + 32) >> 6 = (11500 - 2600 + 32) >> 6 = 8932 >> 6 = 139
    // out[0] = 12 + 139 = 151
    // pred1 = (151*115 + 100*(-52) + 32) >> 6 = (17365 - 5200 + 32) >> 6 = 12197 >> 6 = 190
    // out[1] = -12 + 190 = 178
    CHECK(out[0] == 151);
    CHECK(out[1] == 178);

    // Positive saturation clamping (+32767) with filter 1 and shift 0 (scale=4096).
    uint8_t posSat[16] = {};
    posSat[0] = 0x10u; // filter=1, shift=0
    memset(posSat + 2, 0x77u, 14u); // +7 * 4096 = +28672 every nibble
    s1 = 0;
    s2 = 0;
    AEPS2DecodeAdpcmBlock(posSat, out, s1, s2);
    CHECK(out[0] == 28672);
    CHECK(out[1] == 32767);
    CHECK(out[27] == 32767);
    CHECK(s1 == 32767 && s2 == 32767);

    // Negative saturation clamping (-32768) with filter 1 and shift 0.
    uint8_t negSat[16] = {};
    negSat[0] = 0x10u;
    memset(negSat + 2, 0x88u, 14u); // -8 * 4096 = -32768 every nibble
    s1 = 0;
    s2 = 0;
    AEPS2DecodeAdpcmBlock(negSat, out, s1, s2);
    CHECK(out[0] == -32768);
    CHECK(out[1] == -32768);
    CHECK(out[27] == -32768);
    CHECK(s1 == -32768 && s2 == -32768);

    // Verify entry predictor clamping avoids signed 32-bit overflow.
    {
        uint8_t blk[16];
        MakePatternBlock(blk, 4u, 6u, 37u);
        int16_t gotHuge[28] = {};
        int16_t gotClamped[28] = {};
        int32_t hs1 = 100000000, hs2 = -100000000;
        int32_t cs1 = 32767, cs2 = -32768;
        AEPS2DecodeAdpcmBlock(blk, gotHuge, hs1, hs2);
        AEPS2DecodeAdpcmBlock(blk, gotClamped, cs1, cs2);
        CHECK(memcmp(gotHuge, gotClamped, sizeof(gotHuge)) == 0);
        CHECK(hs1 == cs1 && hs2 == cs2);
    }

    // Verify all 5 filter modes + invalid filter (>4) & invalid shift (>12) safety.
    for (uint8_t filter = 0; filter <= 7; filter++) {
        for (uint8_t shift = 0; shift <= 15; shift++) {
            uint8_t blk[16];
            MakePatternBlock(blk, filter, shift, (uint8_t)(filter * 13 + shift));
            int16_t got[28] = {};
            int16_t ref[28] = {};
            int32_t gs1 = 1234, gs2 = -567;
            int32_t rs1 = 1234, rs2 = -567;
            AEPS2DecodeAdpcmBlock(blk, got, gs1, gs2);
            ReferenceDecodeBlock(blk, ref, rs1, rs2);
            CHECK(memcmp(got, ref, sizeof(got)) == 0);
            CHECK(gs1 == rs1 && gs2 == rs2);
        }
    }
}

void TestAdpcmMonoAndConversions()
{
    CHECK(AEPS2AdpcmToPcmBytes(0u) == 0u);
    CHECK(AEPS2AdpcmToPcmBytes(15u) == 0u);
    CHECK(AEPS2AdpcmToPcmBytes(16u) == 56u);
    CHECK(AEPS2AdpcmToPcmBytes(31u) == 56u);
    CHECK(AEPS2AdpcmToPcmBytes(32u) == 112u);
    CHECK(AEPS2AdpcmToPcmBytes(5616u) == 19656u);

    // Multi-block decode with predictor continuity, partial tail, and zero-fill.
    uint8_t src[48];
    MakePatternBlock(src + 0, 2, 7, 11);
    MakePatternBlock(src + 16, 3, 8, 29);
    MakePatternBlock(src + 32, 4, 9, 47);

    int16_t ref[84];
    int32_t rs1 = 0, rs2 = 0;
    ReferenceDecodeBlock(src + 0, ref + 0, rs1, rs2);
    ReferenceDecodeBlock(src + 16, ref + 28, rs1, rs2);
    ReferenceDecodeBlock(src + 32, ref + 56, rs1, rs2);

    // Decode exact 3 blocks.
    int16_t gotFull[84];
    int32_t gs1 = 0, gs2 = 0;
    size_t n = AEPS2DecodeAdpcmMono(src, sizeof(src), gotFull, 84u, &gs1, &gs2);
    CHECK(n == 84u);
    CHECK(memcmp(gotFull, ref, sizeof(ref)) == 0);
    CHECK(gs1 == rs1 && gs2 == rs2);

    // Decode truncated destination (40 samples = 1 full block + 12 samples).
    int16_t gotPartial[40];
    n = AEPS2DecodeAdpcmMono(src, sizeof(src), gotPartial, 40u);
    CHECK(n == 40u);
    CHECK(memcmp(gotPartial, ref, 40u * sizeof(int16_t)) == 0);

    // Decode with larger destination than source: trailing samples are zero-filled.
    int16_t gotPadded[100];
    memset(gotPadded, 0x55, sizeof(gotPadded));
    n = AEPS2DecodeAdpcmMono(src, sizeof(src), gotPadded, 100u);
    CHECK(n == 84u);
    CHECK(memcmp(gotPadded, ref, 84u * sizeof(int16_t)) == 0);
    for (size_t i = 84u; i < 100u; i++)
        CHECK(gotPadded[i] == 0);

    // Decode truncated destination shorter than one 28-sample block.
    int16_t gotSmall[10];
    n = AEPS2DecodeAdpcmMono(src, sizeof(src), gotSmall, 10u);
    CHECK(n == 10u);
    CHECK(memcmp(gotSmall, ref, 10u * sizeof(int16_t)) == 0);

    // Null / zero safety.
    CHECK(AEPS2DecodeAdpcmMono(src, sizeof(src), nullptr, 28u) == 0u);
    CHECK(AEPS2DecodeAdpcmMono(src, sizeof(src), gotPadded, 0u) == 0u);

    // Shared silent lead-in stripping helper.
    {
        uint8_t leadBuf[32] = {};
        MakePatternBlock(leadBuf + 16, 1u, 6u, 13u);
        const uint8_t *p = leadBuf;
        size_t bytes = sizeof(leadBuf);
        int loop = 16;
        CHECK(AEPS2StripSilentAdpcmLeadIn(&p, &bytes, &loop));
        CHECK(p == leadBuf + 16 && bytes == 16u && loop == 0);

        // Must not strip when loop != 16, size < 32, or lead-in block is non-zero.
        p = leadBuf;
        bytes = sizeof(leadBuf);
        loop = 32;
        CHECK(!AEPS2StripSilentAdpcmLeadIn(&p, &bytes, &loop));
        CHECK(p == leadBuf && bytes == sizeof(leadBuf) && loop == 32);

        p = leadBuf;
        bytes = 16u;
        loop = 16;
        CHECK(!AEPS2StripSilentAdpcmLeadIn(&p, &bytes, &loop));

        leadBuf[15] = 0x01u;
        p = leadBuf;
        bytes = sizeof(leadBuf);
        loop = 16;
        CHECK(!AEPS2StripSilentAdpcmLeadIn(&p, &bytes, &loop));

        CHECK(!AEPS2StripSilentAdpcmLeadIn(nullptr, &bytes, &loop));
        CHECK(!AEPS2StripSilentAdpcmLeadIn(&p, nullptr, &loop));
        CHECK(!AEPS2StripSilentAdpcmLeadIn(&p, &bytes, nullptr));
    }

    // Overflow guard in AEPS2AdpcmToPcmBytes.
    CHECK(AEPS2AdpcmToPcmBytes(SIZE_MAX) == 0u);
    const size_t maxSafeBlocks = SIZE_MAX / 56u;
    CHECK(AEPS2AdpcmToPcmBytes(maxSafeBlocks * 16u) == maxSafeBlocks * 56u);
    CHECK(AEPS2AdpcmToPcmBytes((maxSafeBlocks + 1u) * 16u) == 0u);
    // 32-bit PCM byte overflow threshold (0x49249240 fits, 0x49249250 exceeds UINT32_MAX).
    CHECK(AEPS2AdpcmToPcmBytes(0x49249240u) == 0xFFFFFFE0u);
#if SIZE_MAX > 0xFFFFFFFFu
    CHECK(AEPS2AdpcmToPcmBytes(0x49249250u) > 0xFFFFFFFFu);
#else
    CHECK(AEPS2AdpcmToPcmBytes(0x49249250u) == 0u);
#endif
}

void TestAdpcmTerminatorsAndLoops()
{
    // Direct terminator blocks (00 07 77... and 00 07 00...) output silence and clear predictor state.
    const uint8_t termFills[2] = {0x77u, 0x00u};
    for (int i = 0; i < 2; i++) {
        uint8_t term[16];
        term[0] = 0x00u;
        term[1] = 0x07u;
        memset(term + 2, termFills[i], 14u);
        int16_t out[28];
        memset(out, 0x55, sizeof(out));
        int32_t s1 = 1234, s2 = -567;
        AEPS2DecodeAdpcmBlock(term, out, s1, s2);
        for (int s = 0; s < 28; s++)
            CHECK(out[s] == 0);
        CHECK(s1 == 0 && s2 == 0);
    }

    // Blocks with flag 0x07 that do not match the canonical terminator pattern decode normally.
    {
        uint8_t nonTermCases[3][16];
        // Non-zero filter/shift header with 0x77 payload.
        nonTermCases[0][0] = 0x18u;
        nonTermCases[0][1] = 0x07u;
        memset(nonTermCases[0] + 2, 0x77u, 14u);
        // Zero header with real ADPCM payload.
        MakePatternBlock(nonTermCases[1], 0u, 0u, 17u);
        nonTermCases[1][1] = 0x07u;
        // Zero header with mixed 0x77/0x00 payload.
        nonTermCases[2][0] = 0x00u;
        nonTermCases[2][1] = 0x07u;
        memset(nonTermCases[2] + 2, 0x77u, 14u);
        nonTermCases[2][5] = 0x00u;

        for (int c = 0; c < 3; c++) {
            int16_t got[28] = {};
            int16_t ref[28] = {};
            int32_t gs1 = 300, gs2 = -150;
            int32_t rs1 = 300, rs2 = -150;
            AEPS2DecodeAdpcmBlock(nonTermCases[c], got, gs1, gs2);
            ReferenceDecodeBlock(nonTermCases[c], ref, rs1, rs2);
            CHECK(memcmp(got, ref, sizeof(got)) == 0);
            CHECK(gs1 == rs1 && gs2 == rs2);
        }
    }

    // One-shot END block (flags == 0x01) followed by either 00 07 77... or 07 00 77...
    // decodes only the END block and zero-fills the remaining output samples.
    const uint8_t trailingTerms[2][2] = {{0x00u, 0x07u}, {0x07u, 0x00u}};
    for (int variant = 0; variant < 2; variant++) {
        uint8_t buf[32];
        MakePatternBlock(buf, 2u, 7u, 19u);
        buf[1] = 0x01u;
        buf[16] = trailingTerms[variant][0];
        buf[17] = trailingTerms[variant][1];
        memset(buf + 18, 0x77u, 14u);

        int16_t ref0[28];
        int32_t rs1 = 0, rs2 = 0;
        ReferenceDecodeBlock(buf, ref0, rs1, rs2);

        // Full 56-sample destination.
        int16_t got56[56];
        memset(got56, 0x55, sizeof(got56));
        int32_t gs1 = 0, gs2 = 0;
        size_t n = AEPS2DecodeAdpcmMono(buf, sizeof(buf), got56, 56u, &gs1, &gs2);
        CHECK(n == 28u);
        CHECK(memcmp(got56, ref0, sizeof(ref0)) == 0);
        for (size_t i = 28u; i < 56u; i++)
            CHECK(got56[i] == 0);
        CHECK(gs1 == rs1 && gs2 == rs2);

        // Partial 40-sample destination must also skip the trailing block.
        int16_t got40[40];
        memset(got40, 0x55, sizeof(got40));
        n = AEPS2DecodeAdpcmMono(buf, sizeof(buf), got40, 40u);
        CHECK(n == 28u);
        CHECK(memcmp(got40, ref0, sizeof(ref0)) == 0);
        for (size_t i = 28u; i < 40u; i++)
            CHECK(got40[i] == 0);
    }

    // Looped block flags (0x02, 0x03, 0x06) must continue decoding subsequent blocks.
    const uint8_t loopFlags[3] = {0x02u, 0x03u, 0x06u};
    for (int f = 0; f < 3; f++) {
        uint8_t buf[32];
        MakePatternBlock(buf, 1u, 6u, (uint8_t)(5 + f * 7));
        buf[1] = loopFlags[f];
        MakePatternBlock(buf + 16, 3u, 8u, (uint8_t)(21 + f * 11));
        buf[17] = 0x02u;

        int16_t ref[56];
        int32_t rs1 = 0, rs2 = 0;
        ReferenceDecodeBlock(buf, ref, rs1, rs2);
        ReferenceDecodeBlock(buf + 16, ref + 28, rs1, rs2);

        int16_t got[56];
        int32_t gs1 = 0, gs2 = 0;
        size_t n = AEPS2DecodeAdpcmMono(buf, sizeof(buf), got, 56u, &gs1, &gs2);
        CHECK(n == 56u);
        CHECK(memcmp(got, ref, sizeof(ref)) == 0);
        CHECK(gs1 == rs1 && gs2 == rs2);
    }
}

Bytes BuildValidPs2AudioDat(uint32_t flags, uint16_t plyRows, uint16_t gfdRows, uint16_t ctxRows,
                            const std::vector<int16_t> &removedIds)
{
    Bytes out;
    out.push_back('P');
    out.push_back('S');
    out.push_back('2');
    out.push_back('A');
    AppendU32LE(out, 1u);
    AppendU32LE(out, flags);
    AppendI32LE(out, 159);
    AppendI32LE(out, 357);
    AppendU32LE(out, (uint32_t)removedIds.size());
    AppendU16LE(out, plyRows);
    AppendU16LE(out, gfdRows);
    AppendU16LE(out, ctxRows);
    AppendU16LE(out, 0u); // reserved

    for (uint32_t i = 0u; i < PS2A_MAX_REMOVED_CTX; i++)
        AppendI16LE(out, i < removedIds.size() ? removedIds[i] : (int16_t)-1);

    for (uint32_t i = 0u; i < PS2A_SCRIPT_BANKS_COUNT; i++)
        AppendI32LE(out, (int32_t)(250 + i));

    // genSpeechLookup[103][209][2], including the retail (20, 106) = (255, 6) sentinel.
    for (uint32_t r = 0u; r < PS2A_GEN_ROWS; r++) {
        for (uint32_t v = 0u; v < PS2A_GEN_VOICES; v++) {
            if (r == 20u && v == 106u) {
                out.push_back(255u);
                out.push_back(6u);
            } else if ((r + v) % 7u == 0u) {
                out.push_back(255u);
                out.push_back(255u);
            } else {
                const uint8_t first = (uint8_t)((r + v) % 250u);
                const uint8_t last = (uint8_t)(first + ((r + v) % 4u));
                out.push_back(first);
                out.push_back(last);
            }
        }
    }

    // plySpeechLookup[plyRows][20][2] (sound IDs in [0, 399]).
    for (uint32_t r = 0u; r < plyRows; r++) {
        for (uint32_t v = 0u; v < PS2A_PLY_VOICES; v++) {
            const int16_t first = (int16_t)((r * 3u + v) % 398u);
            AppendI16LE(out, first);
            AppendI16LE(out, (int16_t)(first + 1));
        }
    }

    // gfdSpeechLookup[gfdRows][18][2] (sound IDs in [0, 399]).
    for (uint32_t r = 0u; r < gfdRows; r++) {
        for (uint32_t v = 0u; v < PS2A_GFD_VOICES; v++) {
            const int16_t first = (int16_t)((r * 3u + v) % 397u);
            AppendI16LE(out, first);
            AppendI16LE(out, (int16_t)(first + 2));
        }
    }

    // speechContextLookup[ctxRows][8] with realistic PS2 row numbering:
    // - rows 117 & 118 swapped (col0 = 118, then 117) like real PS2 data
    // - rows >= 334 shifted by +1 (skipping PAIN_START) and final row +2 (skipping PAIN_END)
    for (uint32_t r = 0u; r < ctxRows; r++) {
        int16_t rawId = (int16_t)r;
        if (ctxRows == 354u) {
            if (r == 117u)
                rawId = 118;
            else if (r == 118u)
                rawId = 117;
            else if (r == 353u)
                rawId = 355;
            else if (r >= 334u)
                rawId = (int16_t)(r + 1u);
        }
        int16_t translatedId = rawId;
        for (size_t k = 0; k < removedIds.size(); k++) {
            if (translatedId >= removedIds[k])
                translatedId = (int16_t)(translatedId + 1);
        }
        const bool isPain = translatedId > 339 && translatedId < 359;
        AppendI16LE(out, rawId);
        if (translatedId == 360) {
            AppendI16LE(out, (int16_t)-1);
            AppendI16LE(out, (int16_t)-1);
            AppendI16LE(out, (int16_t)-1);
            AppendI16LE(out, (int16_t)-1);
            AppendI16LE(out, (int16_t)-1);
        } else if (isPain) {
            AppendI16LE(out, (int16_t)(r % 22u));
            AppendI16LE(out, (int16_t)(r % 22u));
            AppendI16LE(out, (int16_t)(r % 15u));
            AppendI16LE(out, (int16_t)(r % 22u));
            AppendI16LE(out, (int16_t)(r % 22u));
        } else {
            AppendI16LE(out, (int16_t)(r % PS2A_GEN_ROWS));
            AppendI16LE(out, (int16_t)(r % 34u));
            AppendI16LE(out, plyRows > 0u ? (int16_t)(r % plyRows) : (int16_t)-1);
            AppendI16LE(out, (int16_t)(r % 112u));
            AppendI16LE(out, gfdRows > 0u ? (int16_t)(r % gfdRows) : (int16_t)-1);
        }
        AppendI16LE(out, (int16_t)7000);
        AppendI16LE(out, (int16_t)0);
    }

    return out;
}

void TestPs2AudioTableLoader()
{
    AEPS2AudioShutdown();
    CHECK(!AEPS2AudioActive());
    CHECK(!AEPS2AudioUsesAdpcmSfx());
    CHECK(!AEPS2AudioUsesAdpcmStreams());
    CHECK(AEPS2ScriptBanksLookup() == nullptr);
    CHECK(AEPS2GenSpeechLookup() == nullptr);
    CHECK(AEPS2PlySpeechLookup() == nullptr);
    CHECK(AEPS2GfdSpeechLookup() == nullptr);
    CHECK(AEPS2SpeechContextLookup() == nullptr);
    CHECK(AEPS2TranslateScriptSpeechContext(200) == 200);
    CHECK(AEPS2ResolveScannerBank(42) == 42);
    CHECK(AEPS2ResolveScriptNullBank(77) == 77);

    const std::vector<int16_t> gaps = {117, 239, 284, 287, 290};
    const Bytes valid = BuildValidPs2AudioDat(PS2A_FLAG_SFX_ADPCM | PS2A_FLAG_STREAMS_ADPCM, 107u, 116u, 354u, gaps);
    CHECK(valid.size() == 65814u);

    // Load from file on disk using a PID-scoped path to verify AEPS2AudioLoad(path) too.
    char tmpPath[128];
    snprintf(tmpPath, sizeof(tmpPath), "/tmp/test_ps2audio_unit_%ld.dat", (long)getpid());
    FILE *fp = fopen(tmpPath, "wb");
    CHECK(fp != nullptr);
    if (fp) {
        CHECK(fwrite(valid.data(), 1u, valid.size(), fp) == valid.size());
        fclose(fp);
    }
    CHECK(AEPS2AudioLoad(tmpPath));
    remove(tmpPath);

    CHECK(AEPS2AudioActive());
    CHECK(AEPS2AudioUsesAdpcmSfx());
    CHECK(AEPS2AudioUsesAdpcmStreams());
    CHECK(AEPS2ScriptNullBank() == 159);
    CHECK(AEPS2ScannerBankBase() == 357);
    CHECK(AEPS2ResolveScannerBank(42) == 357);
    CHECK(AEPS2ResolveScriptNullBank(77) == 159);

    const int32_t *sb = AEPS2ScriptBanksLookup();
    CHECK(sb != nullptr);
    if (sb) {
        CHECK(sb[0] == 250);
        CHECK(sb[29] == 279);
    }

    const uint8_t (*gen)[PS2A_GEN_VOICES][2] = AEPS2GenSpeechLookup();
    CHECK(gen != nullptr);
    if (gen) {
        CHECK(gen[0][0][0] == 255u && gen[0][0][1] == 255u);
        CHECK(gen[20][106][0] == 255u && gen[20][106][1] == 6u);
        CHECK(gen[102][208][0] == ((102u + 208u) % 250u));
        CHECK(gen[102][208][1] == (uint8_t)(((102u + 208u) % 250u) + ((102u + 208u) % 4u)));
    }

    const int16_t (*ply)[PS2A_PLY_VOICES][2] = AEPS2PlySpeechLookup();
    CHECK(ply != nullptr);
    if (ply) {
        CHECK(ply[0][0][0] == 0 && ply[0][0][1] == 1);
        CHECK(ply[106][19][0] == (int16_t)((106u * 3u + 19u) % 398u));
        for (uint32_t r = 107u; r < PS2A_PLY_MAX_ROWS; r++) {
            for (uint32_t v = 0u; v < PS2A_PLY_VOICES; v++) {
                CHECK(ply[r][v][0] == -1);
                CHECK(ply[r][v][1] == -1);
            }
        }
    }

    const int16_t (*gfd)[PS2A_GFD_VOICES][2] = AEPS2GfdSpeechLookup();
    CHECK(gfd != nullptr);
    if (gfd) {
        CHECK(gfd[115][17][0] == (int16_t)((115u * 3u + 17u) % 397u));
        for (uint32_t r = 116u; r < PS2A_GFD_MAX_ROWS; r++) {
            for (uint32_t v = 0u; v < PS2A_GFD_VOICES; v++) {
                CHECK(gfd[r][v][0] == -1);
                CHECK(gfd[r][v][1] == -1);
            }
        }
    }

    const int16_t (*ctx)[PS2A_CTX_COLS] = AEPS2SpeechContextLookup();
    CHECK(ctx != nullptr);
    if (ctx) {
        // Before first gap.
        CHECK(ctx[0][0] == 0);
        CHECK(ctx[116][0] == 116);
        // Gap rows have col0=g (scannable without early termination) and -1 speech targets.
        for (size_t k = 0; k < gaps.size(); k++) {
            const int16_t g = gaps[k];
            CHECK(ctx[g][0] == g);
            for (int c = 1; c <= 5; c++)
                CHECK(ctx[g][c] == -1);
            CHECK(ctx[g][6] == 0 && ctx[g][7] == 0);
        }
        // Swapped rows right after gap 117: PS2 117->118 and 118->119.
        CHECK(ctx[118][0] == 119);
        CHECK(ctx[119][0] == 118);
        // Pain rows shifted by +5 from PS2 raw IDs (335->340, 355->360).
        CHECK(ctx[339][0] == 340);
        CHECK(ctx[358][0] == 360);
        // Terminator row 359.
        CHECK(ctx[359][0] == -1);

        // Verify linear scan like AEPedSpeechAudioEntity reaches rows after all 5 gaps.
        int found340 = -1;
        for (int i = 0; i < 360 && ctx[i][0] != -1; i++) {
            if (ctx[i][0] == 340) {
                found340 = i;
                break;
            }
        }
        CHECK(found340 == 339);
    }

    // Verify script context translation before, at, and after each of the 5 gaps.
    CHECK(AEPS2TranslateScriptSpeechContext(-1) == -1);
    CHECK(AEPS2TranslateScriptSpeechContext(0) == 0);
    CHECK(AEPS2TranslateScriptSpeechContext(116) == 116);
    CHECK(AEPS2TranslateScriptSpeechContext(117) == 118);
    CHECK(AEPS2TranslateScriptSpeechContext(118) == 119);
    CHECK(AEPS2TranslateScriptSpeechContext(237) == 238);
    CHECK(AEPS2TranslateScriptSpeechContext(238) == 240);
    CHECK(AEPS2TranslateScriptSpeechContext(281) == 283);
    CHECK(AEPS2TranslateScriptSpeechContext(282) == 285);
    CHECK(AEPS2TranslateScriptSpeechContext(283) == 286);
    CHECK(AEPS2TranslateScriptSpeechContext(284) == 288);
    CHECK(AEPS2TranslateScriptSpeechContext(285) == 289);
    CHECK(AEPS2TranslateScriptSpeechContext(286) == 291);
    CHECK(AEPS2TranslateScriptSpeechContext(353) == 358);
    CHECK(AEPS2TranslateScriptSpeechContext(359) == 364);
    CHECK(AEPS2TranslateScriptSpeechContext(360) == 360);
    CHECK(AEPS2TranslateScriptSpeechContext(INT32_MIN) == INT32_MIN);
    CHECK(AEPS2TranslateScriptSpeechContext(INT32_MAX) == INT32_MAX);
    CHECK(AEPS2TranslateScriptSpeechContext(65536 + 117) == 65536 + 117);
    CHECK(AEPS2TranslateScriptSpeechContext(-32769) == -32769);

    // Individual flag bits.
    const Bytes sfxOnly = BuildValidPs2AudioDat(PS2A_FLAG_SFX_ADPCM, 107u, 116u, 354u, gaps);
    CHECK(AEPS2AudioLoadFromMemory(sfxOnly.data(), sfxOnly.size()));
    CHECK(AEPS2AudioUsesAdpcmSfx() && !AEPS2AudioUsesAdpcmStreams());

    const Bytes streamsOnly = BuildValidPs2AudioDat(PS2A_FLAG_STREAMS_ADPCM, 107u, 116u, 354u, gaps);
    CHECK(AEPS2AudioLoadFromMemory(streamsOnly.data(), streamsOnly.size()));
    CHECK(!AEPS2AudioUsesAdpcmSfx() && AEPS2AudioUsesAdpcmStreams());

    // Corrupted / invalid cases must fail cleanly and deactivate PS2 audio.
    {
        Bytes badMagic = valid;
        badMagic[0] = 'X';
        CHECK(!AEPS2AudioLoadFromMemory(badMagic.data(), badMagic.size()));
        CHECK(!AEPS2AudioActive());
    }
    {
        Bytes badVer = valid;
        badVer[4] = 2u;
        CHECK(!AEPS2AudioLoadFromMemory(badVer.data(), badVer.size()));
    }
    {
        Bytes badReserved = valid;
        badReserved[30] = 1u;
        CHECK(!AEPS2AudioLoadFromMemory(badReserved.data(), badReserved.size()));
    }
    {
        Bytes negNull = valid;
        negNull[12] = 0xFFu;
        negNull[13] = 0xFFu;
        negNull[14] = 0xFFu;
        negNull[15] = 0xFFu;
        CHECK(!AEPS2AudioLoadFromMemory(negNull.data(), negNull.size()));
    }
    {
        Bytes truncated = valid;
        truncated.pop_back();
        CHECK(!AEPS2AudioLoadFromMemory(truncated.data(), truncated.size()));
    }
    {
        Bytes oversized = valid;
        oversized.push_back(0u);
        CHECK(!AEPS2AudioLoadFromMemory(oversized.data(), oversized.size()));
    }
    {
        Bytes badPly = BuildValidPs2AudioDat(0x3u, 112u, 116u, 354u, gaps);
        CHECK(!AEPS2AudioLoadFromMemory(badPly.data(), badPly.size()));
    }
    {
        Bytes badGfd = BuildValidPs2AudioDat(0x3u, 107u, 121u, 354u, gaps);
        CHECK(!AEPS2AudioLoadFromMemory(badGfd.data(), badGfd.size()));
    }
    {
        Bytes fullCtxSum = BuildValidPs2AudioDat(0x3u, 107u, 116u, 355u, gaps);
        CHECK(AEPS2AudioLoadFromMemory(fullCtxSum.data(), fullCtxSum.size()));
    }
    {
        Bytes badCtxSum = BuildValidPs2AudioDat(0x3u, 107u, 116u, 356u, gaps);
        CHECK(!AEPS2AudioLoadFromMemory(badCtxSum.data(), badCtxSum.size()));
    }
    {
        const std::vector<int16_t> unsortedGaps = {239, 117};
        Bytes badOrder = BuildValidPs2AudioDat(0x3u, 107u, 116u, 354u, unsortedGaps);
        CHECK(!AEPS2AudioLoadFromMemory(badOrder.data(), badOrder.size()));
    }
    {
        const std::vector<int16_t> dupGaps = {117, 117};
        Bytes badDup = BuildValidPs2AudioDat(0x3u, 107u, 116u, 354u, dupGaps);
        CHECK(!AEPS2AudioLoadFromMemory(badDup.data(), badDup.size()));
    }
    CHECK(!AEPS2AudioLoad("/tmp/nonexistent_ps2audio_unit_file.dat"));
    CHECK(!AEPS2AudioActive());

    // Validate flags, bank bounds, trailing removedIds, gen/ply/gfd pairs, and speechContextLookup bounds.
    const size_t removedOff = PS2A_HEADER_BYTES;
    const size_t scriptBanksOff = removedOff + PS2A_MAX_REMOVED_CTX * 2u;
    const size_t genOff = scriptBanksOff + PS2A_SCRIPT_BANKS_COUNT * 4u;
    const size_t plyOff = genOff + PS2A_GEN_ROWS * PS2A_GEN_VOICES * 2u;
    const size_t gfdOff = plyOff + 107u * PS2A_PLY_VOICES * 4u;
    const size_t ctxOff = gfdOff + 116u * PS2A_GFD_VOICES * 4u;
    auto writeI16 = [](Bytes &b, size_t off, int16_t val) {
        const uint16_t u = (uint16_t)val;
        b[off] = (uint8_t)(u & 0xFFu);
        b[off + 1u] = (uint8_t)((u >> 8) & 0xFFu);
    };
    auto writeU32 = [](Bytes &b, size_t off, uint32_t val) {
        b[off] = (uint8_t)(val & 0xFFu);
        b[off + 1u] = (uint8_t)((val >> 8) & 0xFFu);
        b[off + 2u] = (uint8_t)((val >> 16) & 0xFFu);
        b[off + 3u] = (uint8_t)((val >> 24) & 0xFFu);
    };

    // Unknown flags bits must be rejected.
    {
        Bytes bad = valid;
        writeU32(bad, 8u, 0x04u);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeU32(bad, 8u, 0x80000003u);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // Upper bounds on scriptNullBank, scannerBankBase, and scriptBanks.
    {
        Bytes bad = valid;
        writeU32(bad, 12u, 32768u);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
        writeU32(bad, 12u, 32767u);
        CHECK(AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeU32(bad, 16u, 32763u);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
        writeU32(bad, 16u, 32762u);
        CHECK(AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeU32(bad, scriptBanksOff, 32768u);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
        writeU32(bad, scriptBanksOff, 32767u);
        CHECK(AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // Trailing removedIds entries past removedCtxCount must be -1.
    {
        Bytes bad = valid;
        writeI16(bad, removedOff + 5u * 2u, 0);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // genSpeechLookup validation: reject inverted pair and last==255 when first<255; accept (255, 6).
    {
        Bytes bad = valid;
        bad[genOff + 2u] = 10u;
        bad[genOff + 3u] = 5u;
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        bad[genOff + 2u] = 5u;
        bad[genOff + 3u] = 255u;
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes ok = valid;
        ok[genOff + (20u * PS2A_GEN_VOICES + 106u) * 2u] = 255u;
        ok[genOff + (20u * PS2A_GEN_VOICES + 106u) * 2u + 1u] = 6u;
        CHECK(AEPS2AudioLoadFromMemory(ok.data(), ok.size()));
    }

    // Inverted ply range (first > last), half-negative (-1, 5), negative (-2, -2), and >= 400.
    {
        Bytes bad = valid;
        writeI16(bad, plyOff, 5);
        writeI16(bad, plyOff + 2u, 3);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, plyOff, -1);
        writeI16(bad, plyOff + 2u, 5);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, plyOff, -2);
        writeI16(bad, plyOff + 2u, -2);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, plyOff, 0);
        writeI16(bad, plyOff + 2u, 400);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // Single-sound ply pair (5, 5), max 399, and sentinel (-1, -1) remain valid.
    {
        Bytes ok = valid;
        writeI16(ok, plyOff, 5);
        writeI16(ok, plyOff + 2u, 5);
        writeI16(ok, plyOff + 4u, 399);
        writeI16(ok, plyOff + 6u, 399);
        writeI16(ok, plyOff + 8u, -1);
        writeI16(ok, plyOff + 10u, -1);
        CHECK(AEPS2AudioLoadFromMemory(ok.data(), ok.size()));
    }
    // Invalid gfd pairs (including last >= 400).
    {
        Bytes bad = valid;
        writeI16(bad, gfdOff, 8);
        writeI16(bad, gfdOff + 2u, 2);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, gfdOff, 0);
        writeI16(bad, gfdOff + 2u, -1);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, gfdOff, 10);
        writeI16(bad, gfdOff + 2u, 400);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // speechContextLookup col 6 >= 0 and col 7 in {0, 1}.
    {
        Bytes bad = valid;
        writeI16(bad, ctxOff + 6u * 2u, -1);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, ctxOff + 7u * 2u, 2);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, ctxOff + 7u * 2u, -1);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes ok = valid;
        writeI16(ok, ctxOff + 6u * 2u, 0);
        writeI16(ok, ctxOff + 7u * 2u, 1);
        CHECK(AEPS2AudioLoadFromMemory(ok.data(), ok.size()));
    }
    // Invalid speechContextLookup rawId < 0 or translatedId > 360.
    {
        Bytes bad = valid;
        writeI16(bad, ctxOff, -1);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    {
        Bytes bad = valid;
        writeI16(bad, ctxOff + 353u * 16u, 356); // translates to 361 (> 360)
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    // Out-of-bounds non-pain column indices (GEN >= 103, EMG >= 34, PLY >= 107, GNG >= 112, GFD >= 116, < -1).
    const int16_t badNonPainVals[5] = {103, 34, 107, 112, 116};
    for (int col = 1; col <= 5; col++) {
        Bytes bad = valid;
        writeI16(bad, ctxOff + (size_t)col * 2u, badNonPainVals[col - 1]);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));

        Bytes neg = valid;
        writeI16(neg, ctxOff + (size_t)col * 2u, -2);
        CHECK(!AEPS2AudioLoadFromMemory(neg.data(), neg.size()));
    }
    // Valid boundary non-pain values (including GNG 108 used by real PS2 tables) succeed.
    {
        Bytes ok = valid;
        writeI16(ok, ctxOff + 2u, 102);
        writeI16(ok, ctxOff + 4u, 33);
        writeI16(ok, ctxOff + 6u, 106);
        writeI16(ok, ctxOff + 8u, 108);
        writeI16(ok, ctxOff + 10u, 115);
        CHECK(AEPS2AudioLoadFromMemory(ok.data(), ok.size()));
    }
    // Out-of-bounds pain row index (>= 22) in row r=334 (translatedId == 340).
    for (int col = 1; col <= 5; col++) {
        Bytes bad = valid;
        writeI16(bad, ctxOff + 334u * 16u + (size_t)col * 2u, 22);
        CHECK(!AEPS2AudioLoadFromMemory(bad.data(), bad.size()));
    }
    AEPS2AudioShutdown();
    AEPS2AudioShutdown();
    CHECK(!AEPS2AudioActive());
    CHECK(AEPS2ResolveScannerBank(-1) == -1);
    CHECK(AEPS2ResolveScriptNullBank(99) == 99);
}

Bytes BuildP2adStream(uint16_t sampleRate, uint16_t channels, uint32_t totalFrames, uint32_t chunkAdpcmBytes,
                      std::vector<int16_t> *refStereoOut)
{
    Bytes out;
    out.push_back('P');
    out.push_back('2');
    out.push_back('A');
    out.push_back('D');
    AppendU16LE(out, sampleRate);
    AppendU16LE(out, channels);
    AppendU32LE(out, totalFrames);
    AppendU32LE(out, chunkAdpcmBytes);

    const uint32_t totalBlocks = (totalFrames + 27u) / 28u;
    const uint32_t blocksPerUnit = chunkAdpcmBytes / 16u;
    const uint32_t units = (totalBlocks + blocksPerUnit - 1u) / blocksPerUnit;

    Bytes leftAdpcm;
    Bytes rightAdpcm;
    for (uint32_t u = 0u; u < units; u++) {
        Bytes unitL;
        Bytes unitR;
        for (uint32_t b = 0u; b < blocksPerUnit; b++) {
            const uint32_t blkIdx = u * blocksPerUnit + b;
            uint8_t blkL[16];
            uint8_t blkR[16];
            MakePatternBlock(blkL, (uint8_t)(blkIdx % 5u), (uint8_t)(6u + (blkIdx % 6u)), (uint8_t)(blkIdx * 7u + 3u));
            MakePatternBlock(blkR, (uint8_t)((blkIdx + 2u) % 5u), (uint8_t)(5u + (blkIdx % 7u)),
                             (uint8_t)(blkIdx * 11u + 19u));
            unitL.insert(unitL.end(), blkL, blkL + 16);
            leftAdpcm.insert(leftAdpcm.end(), blkL, blkL + 16);
            if (channels == 2u) {
                unitR.insert(unitR.end(), blkR, blkR + 16);
                rightAdpcm.insert(rightAdpcm.end(), blkR, blkR + 16);
            }
        }
        out.insert(out.end(), unitL.begin(), unitL.end());
        if (channels == 2u)
            out.insert(out.end(), unitR.begin(), unitR.end());
    }

    if (refStereoOut) {
        std::vector<int16_t> decL(totalFrames, 0);
        std::vector<int16_t> decR(totalFrames, 0);
        AEPS2DecodeAdpcmMono(leftAdpcm.data(), leftAdpcm.size(), decL.data(), totalFrames);
        if (channels == 2u)
            AEPS2DecodeAdpcmMono(rightAdpcm.data(), rightAdpcm.size(), decR.data(), totalFrames);
        else
            decR = decL;
        refStereoOut->resize((size_t)totalFrames * 2u);
        for (uint32_t i = 0u; i < totalFrames; i++) {
            (*refStereoOut)[(size_t)i * 2u] = decL[i];
            (*refStereoOut)[(size_t)i * 2u + 1u] = decR[i];
        }
    }

    return out;
}

void TestP2adDecoderStreamingAndSeek()
{
    // 1. Stereo stream (chunk=16, 24000 Hz, non-multiple-of-28 frame count, short track < 7000 ms).
    const uint32_t shortFrames = 24000u * 2u + 13u; // 2000 ms + 13 frames (< 7000 ms)
    std::vector<int16_t> refStereo;
    const Bytes stereoData = BuildP2adStream(24000u, 2u, shortFrames, 16u, &refStereo);

    // Must fail when bCheckLength=true (< 7000 ms) and succeed when bCheckLength=false.
    {
        CAEPS2AdpcmDecoder checkLen(NewMemoryStream(42, stereoData), true);
        CHECK(!checkLen.Initialise());
    }

    {
        CAEPS2AdpcmDecoder dec(NewMemoryStream(42, stereoData), false);
        CHECK(dec.Initialise());
        CHECK(dec.GetStreamID() == 42);
        CHECK(dec.GetSampleRate() == 24000);
        CHECK(dec.GetStreamLengthMs() == (long)(((uint64_t)shortFrames * 1000ULL) / 24000ULL));
        CHECK(dec.GetStreamPlayTimeMs() == 0);

        // Read entire stream using varying odd, small, and large buffer sizes.
        const unsigned long chunkSizes[] = {3u, 4u, 7u, 17u, 100u, 112u, 255u, 4096u, 16384u};
        std::vector<int16_t> decoded;
        std::vector<uint8_t> tmp(16384u);
        size_t step = 0u;
        while (true) {
            unsigned long req = chunkSizes[step % (sizeof(chunkSizes) / sizeof(chunkSizes[0]))];
            step++;
            long got = dec.FillBuffer(tmp.data(), req);
            if (req < 4u) {
                CHECK(got == 0);
                continue;
            }
            if (got == 0)
                break;
            CHECK((got & 3) == 0);
            const int16_t *samples = reinterpret_cast<const int16_t *>(tmp.data());
            decoded.insert(decoded.end(), samples, samples + (size_t)(got / 2));
        }

        CHECK(decoded.size() == refStereo.size());
        CHECK(memcmp(decoded.data(), refStereo.data(), refStereo.size() * sizeof(int16_t)) == 0);
        CHECK(dec.FillBuffer(tmp.data(), 1024u) == 0);
        CHECK(dec.GetStreamPlayTimeMs() == dec.GetStreamLengthMs());

        // Seek back to start (0 ms) and check exact match.
        dec.SetCursor(0u);
        CHECK(dec.GetStreamPlayTimeMs() == 0);
        std::vector<int16_t> head(200u * 2u);
        CHECK(dec.FillBuffer(head.data(), (unsigned long)(head.size() * sizeof(int16_t))) ==
              (long)(head.size() * sizeof(int16_t)));
        CHECK(memcmp(head.data(), refStereo.data(), head.size() * sizeof(int16_t)) == 0);

        // Seek past EOF -> FillBuffer returns 0.
        dec.SetCursor(999999u);
        CHECK(dec.GetStreamPlayTimeMs() == dec.GetStreamLengthMs());
        CHECK(dec.FillBuffer(head.data(), 1024u) == 0);
    }

    // 2. Verify exact frame seek + 4-block pre-roll filter warm-up accuracy.
    {
        // Use filter 0/1 stream where 4-block pre-roll matches exact sample state closely,
        // and verify exact frame alignment with filter 0 blocks.
        const uint32_t frames = 24000u * 8u; // 8 seconds (>= 7000 ms, tests bCheckLength=true too!)
        Bytes f0Stream;
        f0Stream.push_back('P');
        f0Stream.push_back('2');
        f0Stream.push_back('A');
        f0Stream.push_back('D');
        AppendU16LE(f0Stream, 24000u);
        AppendU16LE(f0Stream, 2u);
        AppendU32LE(f0Stream, frames);
        AppendU32LE(f0Stream, 16u);
        const uint32_t blocks = (frames + 27u) / 28u;
        Bytes rawL, rawR;
        for (uint32_t b = 0u; b < blocks; b++) {
            uint8_t blkL[16], blkR[16];
            // Filter 0 has no long tail, so pre-roll reproduces exact samples at every target frame.
            MakePatternBlock(blkL, 0u, (uint8_t)(4u + (b % 8u)), (uint8_t)(b * 5u + 1u));
            MakePatternBlock(blkR, 0u, (uint8_t)(4u + ((b + 3u) % 8u)), (uint8_t)(b * 9u + 7u));
            f0Stream.insert(f0Stream.end(), blkL, blkL + 16);
            f0Stream.insert(f0Stream.end(), blkR, blkR + 16);
            rawL.insert(rawL.end(), blkL, blkL + 16);
            rawR.insert(rawR.end(), blkR, blkR + 16);
        }
        std::vector<int16_t> decL(frames), decR(frames);
        AEPS2DecodeAdpcmMono(rawL.data(), rawL.size(), decL.data(), frames);
        AEPS2DecodeAdpcmMono(rawR.data(), rawR.size(), decR.data(), frames);

        CAEPS2AdpcmDecoder dec(NewMemoryStream(99, f0Stream), true);
        CHECK(dec.Initialise());
        CHECK(dec.GetStreamLengthMs() == 8000);

        // SetCursor(1) matches CAEVorbisDecoder loop-rewind semantics and jumps to frame 0.
        dec.SetCursor(1u);
        CHECK(dec.GetStreamPlayTimeMs() == 0);
        {
            std::vector<int16_t> got(64u * 2u);
            CHECK(dec.FillBuffer(got.data(), (unsigned long)(got.size() * sizeof(int16_t))) ==
                  (long)(got.size() * sizeof(int16_t)));
            for (uint32_t i = 0u; i < 64u; i++) {
                CHECK(got[(size_t)i * 2u] == decL[i]);
                CHECK(got[(size_t)i * 2u + 1u] == decR[i]);
            }
        }

        const unsigned long seekPointsMs[] = {2u, 37u, 1234u, 4567u, 7990u, 500u};
        for (size_t s = 0; s < sizeof(seekPointsMs) / sizeof(seekPointsMs[0]); s++) {
            const unsigned long ms = seekPointsMs[s];
            const uint32_t targetFrame = (uint32_t)(((uint64_t)ms * 24000ULL) / 1000ULL);
            dec.SetCursor(ms);
            CHECK(dec.GetStreamPlayTimeMs() == (long)ms);
            const uint32_t checkFrames = (frames - targetFrame < 120u) ? (frames - targetFrame) : 120u;
            std::vector<int16_t> got((size_t)checkFrames * 2u);
            long bytesGot = dec.FillBuffer(got.data(), (unsigned long)(got.size() * sizeof(int16_t)));
            CHECK(bytesGot == (long)(got.size() * sizeof(int16_t)));
            for (uint32_t i = 0u; i < checkFrames; i++) {
                CHECK(got[(size_t)i * 2u] == decL[targetFrame + i]);
                CHECK(got[(size_t)i * 2u + 1u] == decR[targetFrame + i]);
            }
        }

        // Huge timeMs overflow guard moves cleanly to EOF.
        dec.SetCursor(ULONG_MAX);
        CHECK(dec.GetStreamPlayTimeMs() == dec.GetStreamLengthMs());
        int16_t eofBuf[8];
        CHECK(dec.FillBuffer(eofBuf, sizeof(eofBuf)) == 0);
    }

    // 2b. Filters 1-4 seek + 4-block pre-roll warm-up verification.
    for (uint8_t filter = 1u; filter <= 4u; filter++) {
        const uint32_t frames = 24000u; // 1 second (858 blocks)
        Bytes stream;
        stream.push_back('P');
        stream.push_back('2');
        stream.push_back('A');
        stream.push_back('D');
        AppendU16LE(stream, 24000u);
        AppendU16LE(stream, 2u);
        AppendU32LE(stream, frames);
        AppendU32LE(stream, 16u);
        const uint32_t blocks = (frames + 27u) / 28u;
        Bytes rawL, rawR;
        for (uint32_t b = 0u; b < blocks; b++) {
            uint8_t blkL[16], blkR[16];
            MakePatternBlock(blkL, filter, 8u, (uint8_t)(b * 3u + filter));
            MakePatternBlock(blkR, filter, 8u, (uint8_t)(b * 7u + filter + 5u));
            stream.insert(stream.end(), blkL, blkL + 16);
            stream.insert(stream.end(), blkR, blkR + 16);
            rawL.insert(rawL.end(), blkL, blkL + 16);
            rawR.insert(rawR.end(), blkR, blkR + 16);
        }

        CAEPS2AdpcmDecoder dec(NewMemoryStream(100 + filter, stream), false);
        CHECK(dec.Initialise());
        const unsigned long seekMs = 400u;
        const uint32_t targetFrame = (uint32_t)(((uint64_t)seekMs * 24000ULL) / 1000ULL);
        const uint32_t targetBlock = targetFrame / 28u;
        const uint32_t preRollBlock = targetBlock - 4u;
        const uint32_t preRollStartFrame = preRollBlock * 28u;
        const uint32_t checkFrames = 112u;
        const uint32_t warmTotal = (targetFrame - preRollStartFrame) + checkFrames;

        std::vector<int16_t> refWarmL(warmTotal), refWarmR(warmTotal);
        AEPS2DecodeAdpcmMono(rawL.data() + preRollBlock * 16u, rawL.size() - preRollBlock * 16u, refWarmL.data(),
                             warmTotal);
        AEPS2DecodeAdpcmMono(rawR.data() + preRollBlock * 16u, rawR.size() - preRollBlock * 16u, refWarmR.data(),
                             warmTotal);

        dec.SetCursor(seekMs);
        CHECK(dec.GetStreamPlayTimeMs() == (long)seekMs);
        std::vector<int16_t> got((size_t)checkFrames * 2u);
        CHECK(dec.FillBuffer(got.data(), (unsigned long)(got.size() * sizeof(int16_t))) ==
              (long)(got.size() * sizeof(int16_t)));
        const uint32_t skip = targetFrame - preRollStartFrame;
        for (uint32_t i = 0u; i < checkFrames; i++) {
            CHECK(got[(size_t)i * 2u] == refWarmL[skip + i]);
            CHECK(got[(size_t)i * 2u + 1u] == refWarmR[skip + i]);
        }
    }

    // 3. Stereo stream with larger interleave chunk (chunk_adpcm_bytes = 64): decode + seek + decode.
    {
        const uint32_t frames = 2000u;
        Bytes chunk64;
        chunk64.push_back('P');
        chunk64.push_back('2');
        chunk64.push_back('A');
        chunk64.push_back('D');
        AppendU16LE(chunk64, 24000u);
        AppendU16LE(chunk64, 2u);
        AppendU32LE(chunk64, frames);
        AppendU32LE(chunk64, 64u);
        const uint32_t totalBlocks = (frames + 27u) / 28u;
        const uint32_t blocksPerUnit = 4u;
        const uint32_t units = (totalBlocks + blocksPerUnit - 1u) / blocksPerUnit;
        Bytes rawL, rawR;
        for (uint32_t u = 0u; u < units; u++) {
            Bytes uL, uR;
            for (uint32_t b = 0u; b < blocksPerUnit; b++) {
                uint8_t blkL[16], blkR[16];
                MakePatternBlock(blkL, 0u, (uint8_t)(5u + ((u + b) % 7u)), (uint8_t)(u * 13u + b * 3u));
                MakePatternBlock(blkR, 0u, (uint8_t)(4u + ((u + b) % 8u)), (uint8_t)(u * 17u + b * 5u + 9u));
                uL.insert(uL.end(), blkL, blkL + 16);
                uR.insert(uR.end(), blkR, blkR + 16);
                rawL.insert(rawL.end(), blkL, blkL + 16);
                rawR.insert(rawR.end(), blkR, blkR + 16);
            }
            chunk64.insert(chunk64.end(), uL.begin(), uL.end());
            chunk64.insert(chunk64.end(), uR.begin(), uR.end());
        }
        std::vector<int16_t> decL(frames), decR(frames);
        AEPS2DecodeAdpcmMono(rawL.data(), rawL.size(), decL.data(), frames);
        AEPS2DecodeAdpcmMono(rawR.data(), rawR.size(), decR.data(), frames);

        CAEPS2AdpcmDecoder dec(NewMemoryStream(7, chunk64), false);
        CHECK(dec.Initialise());
        std::vector<int16_t> got((size_t)frames * 2u);
        CHECK(dec.FillBuffer(got.data(), (unsigned long)(got.size() * sizeof(int16_t))) ==
              (long)(got.size() * sizeof(int16_t)));
        for (uint32_t i = 0u; i < frames; i++) {
            CHECK(got[(size_t)i * 2u] == decL[i]);
            CHECK(got[(size_t)i * 2u + 1u] == decR[i]);
        }

        // Seek into middle of a 64-byte interleave unit and decode across unit boundaries.
        const unsigned long seekPoints[] = {20u, 55u, 1u};
        for (size_t s = 0u; s < 3u; s++) {
            const unsigned long ms = seekPoints[s];
            const uint32_t targetFrame = (ms <= 1u) ? 0u : (uint32_t)(((uint64_t)ms * 24000ULL) / 1000ULL);
            dec.SetCursor(ms);
            CHECK(dec.GetStreamPlayTimeMs() == (long)(ms <= 1u ? 0u : ms));
            const uint32_t count = 200u;
            std::vector<int16_t> slice((size_t)count * 2u);
            CHECK(dec.FillBuffer(slice.data(), (unsigned long)(slice.size() * sizeof(int16_t))) ==
                  (long)(slice.size() * sizeof(int16_t)));
            for (uint32_t i = 0u; i < count; i++) {
                CHECK(slice[(size_t)i * 2u] == decL[targetFrame + i]);
                CHECK(slice[(size_t)i * 2u + 1u] == decR[targetFrame + i]);
            }
        }
    }

    // 4. Mono stream: duplicates each decoded sample to both L and R channels, including after seeks.
    {
        const uint32_t frames = 1200u;
        Bytes mono;
        mono.push_back('P');
        mono.push_back('2');
        mono.push_back('A');
        mono.push_back('D');
        AppendU16LE(mono, 16000u);
        AppendU16LE(mono, 1u);
        AppendU32LE(mono, frames);
        AppendU32LE(mono, 16u);
        const uint32_t blocks = (frames + 27u) / 28u;
        Bytes rawM;
        for (uint32_t b = 0u; b < blocks; b++) {
            uint8_t blk[16];
            MakePatternBlock(blk, 0u, (uint8_t)(5u + (b % 6u)), (uint8_t)(b * 9u + 2u));
            mono.insert(mono.end(), blk, blk + 16);
            rawM.insert(rawM.end(), blk, blk + 16);
        }
        std::vector<int16_t> refMono(frames);
        AEPS2DecodeAdpcmMono(rawM.data(), rawM.size(), refMono.data(), frames);

        CAEPS2AdpcmDecoder dec(NewMemoryStream(11, mono), false);
        CHECK(dec.Initialise());
        CHECK(dec.GetSampleRate() == 16000);
        std::vector<int16_t> got((size_t)frames * 2u);
        CHECK(dec.FillBuffer(got.data(), (unsigned long)(got.size() * sizeof(int16_t))) ==
              (long)(got.size() * sizeof(int16_t)));
        for (uint32_t i = 0u; i < frames; i++) {
            CHECK(got[(size_t)i * 2u] == refMono[i]);
            CHECK(got[(size_t)i * 2u + 1u] == refMono[i]);
        }

        // Seek inside mono stream and verify exact duplicated stereo samples.
        const unsigned long monoSeeks[] = {1u, 25u, 50u};
        for (size_t s = 0u; s < 3u; s++) {
            const unsigned long ms = monoSeeks[s];
            const uint32_t targetFrame = (ms <= 1u) ? 0u : (uint32_t)(((uint64_t)ms * 16000ULL) / 1000ULL);
            dec.SetCursor(ms);
            CHECK(dec.GetStreamPlayTimeMs() == (long)(ms <= 1u ? 0u : ms));
            std::vector<int16_t> slice(80u * 2u);
            CHECK(dec.FillBuffer(slice.data(), (unsigned long)(slice.size() * sizeof(int16_t))) ==
                  (long)(slice.size() * sizeof(int16_t)));
            for (uint32_t i = 0u; i < 80u; i++) {
                CHECK(slice[(size_t)i * 2u] == refMono[targetFrame + i]);
                CHECK(slice[(size_t)i * 2u + 1u] == refMono[targetFrame + i]);
            }
        }
    }

    // 4b. Non-zero stream start offset (m_start > 0) decodes and seeks identically, and FillBuffer clamps ULONG_MAX.
    {
        CAEPS2AdpcmDecoder dec(NewMemoryStream(15, stereoData, 8068u), false);
        CHECK(dec.Initialise());
        std::vector<int16_t> got(refStereo.size());
        CHECK(dec.FillBuffer(got.data(), ULONG_MAX) == (long)(refStereo.size() * sizeof(int16_t)));
        CHECK(memcmp(got.data(), refStereo.data(), refStereo.size() * sizeof(int16_t)) == 0);
        dec.SetCursor(0u);
        std::vector<int16_t> head(56u * 2u);
        CHECK(dec.FillBuffer(head.data(), (unsigned long)(head.size() * sizeof(int16_t))) ==
              (long)(head.size() * sizeof(int16_t)));
        CHECK(memcmp(head.data(), refStereo.data(), head.size() * sizeof(int16_t)) == 0);
    }

    // 5. Validation & malformed header rejection + truncated payload safety.
    {
        CAEPS2AdpcmDecoder nullDec(nullptr, false);
        CHECK(!nullDec.Initialise());
        CHECK(nullDec.GetSampleRate() == -1);
        CHECK(nullDec.GetStreamLengthMs() == -1);
        CHECK(nullDec.GetStreamPlayTimeMs() == -1);
        CHECK(nullDec.GetStreamID() == -1);
    }
    {
        Bytes badMagic = stereoData;
        badMagic[0] = 'O';
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, badMagic), false);
        CHECK(!dec.Initialise());
    }
    {
        Bytes shortHdr(12u, 0u);
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, shortHdr), false);
        CHECK(!dec.Initialise());
    }
    {
        Bytes badRate = stereoData;
        badRate[4] = 0x80u;
        badRate[5] = 0x0Cu; // 3200 Hz (< 8000)
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, badRate), false);
        CHECK(!dec.Initialise());
    }
    {
        Bytes badCh = stereoData;
        badCh[6] = 3u;
        badCh[7] = 0u;
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, badCh), false);
        CHECK(!dec.Initialise());
    }
    {
        Bytes zeroFrames = stereoData;
        zeroFrames[8] = zeroFrames[9] = zeroFrames[10] = zeroFrames[11] = 0u;
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, zeroFrames), false);
        CHECK(!dec.Initialise());
    }
    {
        Bytes badChunk = stereoData;
        badChunk[12] = 24u;
        badChunk[13] = badChunk[14] = badChunk[15] = 0u;
        CAEPS2AdpcmDecoder dec(NewMemoryStream(1, badChunk), false);
        CHECK(!dec.Initialise());
    }
    {
        // Header claiming more payload bytes than stream->GetSize() is rejected at Initialise().
        Bytes trunc(stereoData.begin(), stereoData.begin() + 16 + 32 * 3);
        CAEPS2AdpcmDecoder dec(NewMemoryStream(5, trunc), false);
        CHECK(!dec.Initialise());
    }
    {
        // Mid-unit backing truncation (stream reports full size, file ends halfway through unit 4)
        // stops cleanly after complete units without looping forever.
        Bytes midTrunc(stereoData.begin(), stereoData.begin() + 16 + 32 * 3 + 16);
        CAEPS2AdpcmDecoder dec(NewMemoryStream(6, midTrunc, 0u, (unsigned int)stereoData.size()), false);
        CHECK(dec.Initialise());
        std::vector<int16_t> out(200u * 2u);
        long got = dec.FillBuffer(out.data(), (unsigned long)(out.size() * sizeof(int16_t)));
        CHECK(got == (long)(3u * 28u * 4u));
        CHECK(dec.FillBuffer(out.data(), 256u) == 0);
    }
    {
        // Initialise() fails when Seek(0, FILE_BEGIN) returns < 0.
        CAEPS2AdpcmDecoder badInitSeek(NewMemoryStream(-998, stereoData), false);
        CHECK(!badInitSeek.Initialise());
    }
    {
        // Reject P2AD headers whose payload span exceeds signed 32-bit / LONG_MAX seek limits
        // or pushes m_start + payload over kMaxSeekOffset.
        const uint64_t maxSeek = (uint64_t)LONG_MAX < (uint64_t)INT_MAX ? (uint64_t)LONG_MAX : (uint64_t)INT_MAX;
        const uint64_t maxUnits = (maxSeek - 16ULL) / 32ULL;

        Bytes hugeHdr = stereoData;
        hugeHdr.resize(16u);
        hugeHdr[8] = 0xFFu;
        hugeHdr[9] = 0xFFu;
        hugeHdr[10] = 0xFFu;
        hugeHdr[11] = 0xFFu;
        CAEPS2AdpcmDecoder hugeDec(NewMemoryStream(1, hugeHdr, 0u, (unsigned int)maxSeek), false);
        CHECK(!hugeDec.Initialise());

        const uint32_t overFrames = (uint32_t)(maxUnits * 28ULL + 1ULL);
        Bytes overHdr;
        overHdr.push_back('P');
        overHdr.push_back('2');
        overHdr.push_back('A');
        overHdr.push_back('D');
        AppendU16LE(overHdr, 24000u);
        AppendU16LE(overHdr, 2u);
        AppendU32LE(overHdr, overFrames);
        AppendU32LE(overHdr, 16u);
        CAEPS2AdpcmDecoder overDec(NewMemoryStream(1, overHdr, 0u, UINT_MAX - 1u), false);
        CHECK(!overDec.Initialise());

        const uint32_t edgeFrames = (uint32_t)(maxUnits * 28ULL);
        const unsigned int edgeBytes = (unsigned int)(16ULL + maxUnits * 32ULL);
        Bytes edgeHdr;
        edgeHdr.push_back('P');
        edgeHdr.push_back('2');
        edgeHdr.push_back('A');
        edgeHdr.push_back('D');
        AppendU16LE(edgeHdr, 24000u);
        AppendU16LE(edgeHdr, 2u);
        AppendU32LE(edgeHdr, edgeFrames);
        AppendU32LE(edgeHdr, 16u);
        CAEPS2AdpcmDecoder edgeDec(NewMemoryStream(1, edgeHdr, 0u, edgeBytes), false);
        CHECK(edgeDec.Initialise());

        // Same header with m_start > 0 overflows kMaxSeekOffset and must be rejected.
        CAEPS2AdpcmDecoder edgeStartOver(NewMemoryStream(1, edgeHdr, 32u, edgeBytes), false);
        CHECK(!edgeStartOver.Initialise());

        // Seek failure in SetCursor moves cursor cleanly to EOF without decoding stale bytes.
        CAEPS2AdpcmDecoder seekFailDec(NewMemoryStream(-999, stereoData), false);
        CHECK(seekFailDec.Initialise());
        seekFailDec.SetCursor(500u);
        CHECK(seekFailDec.GetStreamPlayTimeMs() == seekFailDec.GetStreamLengthMs());
        int16_t dummy[16];
        CHECK(seekFailDec.FillBuffer(dummy, sizeof(dummy)) == 0);
    }

    // Verify mock CAEDataStream Release() refcount deletion and Seek() error handling.
    {
        const int aliveBefore = gMockStreamsAlive;
        CAEDataStream *s = NewMemoryStream(77, stereoData, 100u);
        CHECK(gMockStreamsAlive == aliveBefore + 1);
        CHECK(s->GetStart() == 100u);
        CHECK(s->GetSize() == (unsigned int)stereoData.size());
        CHECK(s->Seek(16, FILE_BEGIN) == 16);
        CHECK(s->Seek(-1, FILE_BEGIN) == -1);
        CHECK(s->GetCurrentPosition() == 16);
        CHECK(s->AddRef() == 2u);
        CHECK(s->Release() == 0xbadu);
        CHECK(gMockStreamsAlive == aliveBefore + 1);
        CHECK(s->Release() == 0u);
        CHECK(gMockStreamsAlive == aliveBefore);
    }
}

} // namespace

// In-memory CAEDataStream implementation for host decoder tests.
CAEDataStream::CAEDataStream(int ID, char *file, int start, int size, bool encrypted)
    : m_File(nullptr), m_pFileName(file), m_bInitialised(true), m_cur((unsigned int)start), m_start((unsigned int)start),
      m_size((unsigned int)size), m_ID(ID), m_bEncrypted(encrypted), m_cRefs(1)
{
    gMockStreamsAlive++;
}
CAEDataStream::~CAEDataStream() { gMockStreamsAlive--; }
size_t CAEDataStream::FillBuffer(void *dest, size_t destSize)
{
    const Bytes &data = *reinterpret_cast<const Bytes *>(m_pFileName);
    const size_t rel = (size_t)(m_cur - m_start);
    const size_t limit = data.size() < (size_t)m_size ? data.size() : (size_t)m_size;
    if (rel >= limit)
        return 0u;
    const size_t left = limit - rel;
    const size_t n = destSize < left ? destSize : left;
    memcpy(dest, data.data() + rel, n);
    m_cur += (unsigned int)n;
    return n;
}
long CAEDataStream::GetCurrentPosition() { return (long)(m_cur - m_start); }
int CAEDataStream::Seek(long pos, int whence)
{
    if (m_ID == -998)
        return -1;
    if (m_ID == -999 && pos > 0)
        return -1;
    int64_t target = 0;
    if (whence == FILE_BEGIN)
        target = (int64_t)m_start + (int64_t)pos;
    else if (whence == FILE_CURRENT)
        target = (int64_t)m_cur + (int64_t)pos;
    else if (whence == FILE_END)
        target = (int64_t)m_start + (int64_t)m_size - (int64_t)pos;
    else
        return -1;
    if (target < (int64_t)m_start || target > (int64_t)INT_MAX || target > (int64_t)LONG_MAX)
        return -1;
    m_cur = (unsigned int)target;
    return (int)(m_cur - m_start);
}
void CAEDataStream::Close() {}
bool CAEDataStream::Initialise() { return true; }
HRESULT CAEDataStream::Read(void *, ULONG, ULONG *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Seek(LARGE_INTEGER, DWORD, ULARGE_INTEGER *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Stat(STATSTG *, DWORD) { return E_NOTIMPL; }
HRESULT CAEDataStream::QueryInterface(REFIID, void **) { return E_NOINTERFACE; }
ULONG CAEDataStream::AddRef() { return (ULONG)++m_cRefs; }
ULONG CAEDataStream::Release()
{
    if (--m_cRefs == 0) {
        delete this;
        return 0;
    }
    return 0xbad;
}

int main()
{
    TestAdpcmBlockHandVectors();
    TestAdpcmMonoAndConversions();
    TestAdpcmTerminatorsAndLoops();
    TestPs2AudioTableLoader();
    TestP2adDecoderStreamingAndSeek();

    if (gFailures == 0) {
        printf("ps2_adpcm_3ds: PASS\n");
        return 0;
    }
    printf("ps2_adpcm_3ds: FAIL (%d failures)\n", gFailures);
    return 1;
}
