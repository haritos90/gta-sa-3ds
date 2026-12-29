#include "cpp_3ds.h"
#include "../source/input_3ds.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

int failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void WriteLe32(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFFu);
    dst[1] = (uint8_t)((value >> 8) & 0xFFu);
    dst[2] = (uint8_t)((value >> 16) & 0xFFu);
    dst[3] = (uint8_t)((value >> 24) & 0xFFu);
}

void WriteFloatLe(uint8_t *dst, float value)
{
    uint32_t bits = 0u;
    memcpy(&bits, &value, sizeof(bits));
    WriteLe32(dst, bits);
}

void BuildCalibrationBlock(uint8_t block[16], uint16_t xOff, uint16_t yOff, float xScale, float yScale)
{
    memset(block, 0, 16);
    block[0] = 0x01u;
    const uint32_t u24 = ((uint32_t)(xOff & 0xFFFu)) | (((uint32_t)(yOff & 0xFFFu)) << 12);
    block[1] = (uint8_t)(u24 & 0xFFu);
    block[2] = (uint8_t)((u24 >> 8) & 0xFFu);
    block[3] = (uint8_t)((u24 >> 16) & 0xFFu);
    WriteFloatLe(block + 4, xScale);
    WriteFloatLe(block + 8, yScale);
    block[15] = PortCppCrc8(block, 15u);
}

void BuildInputPayload(uint8_t payload[6], uint16_t rawX, uint16_t rawY, uint8_t buttonByte)
{
    payload[0] = 0x10u;
    payload[1] = (uint8_t)(rawX & 0xFFu);
    payload[2] = (uint8_t)(((rawX >> 8) & 0x0Fu) | ((rawY & 0x0Fu) << 4));
    payload[3] = (uint8_t)((rawY >> 4) & 0xFFu);
    payload[4] = buttonByte;
    payload[5] = 0x00u;
}

void WriteRingBytes(uint8_t *ring, size_t ringSize, size_t offset, const uint8_t *src, size_t len)
{
    size_t pos = offset % ringSize;
    for (size_t i = 0; i < len; i++) {
        ring[pos] = src[i];
        pos = (pos + 1u) % ringSize;
    }
}

void WriteRingPacket(uint8_t *sharedMem, uint32_t packetIndex, uint32_t maxPacketCount, uint32_t recvDataSize,
                     uint32_t offset, const uint8_t *payload, size_t payloadLen, bool forceExtendedHeader)
{
    uint8_t packet[256];
    size_t headerLen = 3u;
    packet[0] = 0xA5u;
    packet[1] = 0x01u;
    if (forceExtendedHeader || payloadLen > 63u) {
        headerLen = 4u;
        packet[2] = (uint8_t)(0x40u | ((payloadLen >> 8) & 0x3Fu));
        packet[3] = (uint8_t)(payloadLen & 0xFFu);
    } else {
        packet[2] = (uint8_t)(payloadLen & 0x3Fu);
    }
    memcpy(packet + headerLen, payload, payloadLen);
    const size_t totalSize = headerLen + payloadLen + 1u;
    packet[headerLen + payloadLen] = PortCppCrc8(packet, headerLen + payloadLen);

    uint8_t *entry = sharedMem + 0x20u + (size_t)packetIndex * 8u;
    WriteLe32(entry, offset);
    WriteLe32(entry + 4u, (uint32_t)totalSize);

    uint8_t *dataStart = sharedMem + 0x20u + (size_t)maxPacketCount * 8u;
    WriteRingBytes(dataStart, recvDataSize, offset, packet, totalSize);
}

void TestCrc8()
{
    const uint8_t checkMsg[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(PortCppCrc8(checkMsg, sizeof(checkMsg)) == 0xF4u);
    CHECK(PortCppCrc8(checkMsg, 0u) == 0x00u);
    CHECK(PortCppCrc8(NULL, 4u) == 0x00u);

    uint8_t withCrc[10];
    memcpy(withCrc, checkMsg, 9);
    withCrc[9] = 0xF4u;
    CHECK(PortCppCrc8(withCrc, sizeof(withCrc)) == 0x00u);

    // Verify ring CRC matches linear CRC across wraparound boundaries and modulo offsets.
    uint8_t ring[16];
    memset(ring, 0xCC, sizeof(ring));
    WriteRingBytes(ring, sizeof(ring), 12u, withCrc, sizeof(withCrc));
    CHECK(PortCppCrc8Ring(ring, sizeof(ring), 12u, 9u) == 0xF4u);
    CHECK(PortCppCrc8Ring(ring, sizeof(ring), 12u, 10u) == 0x00u);
    CHECK(PortCppCrc8Ring(ring, sizeof(ring), 12u + 32u, 10u) == 0x00u);
    CHECK(PortCppCrc8Ring(NULL, sizeof(ring), 0u, 4u) == 0x00u);
    CHECK(PortCppCrc8Ring(ring, 0u, 0u, 4u) == 0x00u);
}

void TestCalibrationParsing()
{
    const PortCppCalibration def = PortCppDefaultCalibration();
    CHECK(def.xOffset == 0x800u && def.yOffset == 0x800u);
    CHECK(fabsf(def.xScale - 0.57f) < 1e-6f && fabsf(def.yScale - 0.57f) < 1e-6f);

    // Real 0x800 / 0x800 / 0.57f / 0.57f calibration block.
    uint8_t block[16];
    BuildCalibrationBlock(block, 0x800u, 0x800u, 0.57f, 0.57f);
    CHECK(block[1] == 0x00u && block[2] == 0x08u && block[3] == 0x80u);
    PortCppCalibration parsed;
    memset(&parsed, 0, sizeof(parsed));
    CHECK(PortCppParseCalibrationBlock(block, &parsed));
    CHECK(parsed.xOffset == 0x800u && parsed.yOffset == 0x800u);
    CHECK(fabsf(parsed.xScale - 0.57f) < 1e-6f && fabsf(parsed.yScale - 0.57f) < 1e-6f);

    // Asymmetric valid calibration values.
    BuildCalibrationBlock(block, 0x7D5u, 0x82Au, 0.63f, 0.51f);
    CHECK(PortCppParseCalibrationBlock(block, &parsed));
    CHECK(parsed.xOffset == 0x7D5u && parsed.yOffset == 0x82Au);
    CHECK(fabsf(parsed.xScale - 0.63f) < 1e-6f && fabsf(parsed.yScale - 0.51f) < 1e-6f);

    // Corrupted CRC leaves output untouched.
    const PortCppCalibration saved = parsed;
    block[15] ^= 0x01u;
    CHECK(!PortCppParseCalibrationBlock(block, &parsed));
    CHECK(parsed.xOffset == saved.xOffset && parsed.yOffset == saved.yOffset);
    block[15] ^= 0x01u;

    // Corrupted payload byte fails CRC.
    block[2] ^= 0x10u;
    CHECK(!PortCppParseCalibrationBlock(block, &parsed));

    // Reject out-of-range, zero, negative, NaN, and Infinity scales even with valid CRC.
    const float badScales[] = {0.0f, -0.57f, 0.05f, 8.0f, 12.0f};
    for (size_t i = 0; i < sizeof(badScales) / sizeof(badScales[0]); i++) {
        BuildCalibrationBlock(block, 0x800u, 0x800u, badScales[i], 0.57f);
        CHECK(!PortCppParseCalibrationBlock(block, &parsed));
        BuildCalibrationBlock(block, 0x800u, 0x800u, 0.57f, badScales[i]);
        CHECK(!PortCppParseCalibrationBlock(block, &parsed));
    }

    const uint32_t nonFiniteBits[] = {0x7FC00000u, 0x7F800000u, 0xFF800000u};
    for (size_t i = 0; i < sizeof(nonFiniteBits) / sizeof(nonFiniteBits[0]); i++) {
        BuildCalibrationBlock(block, 0x800u, 0x800u, 0.57f, 0.57f);
        WriteLe32(block + 4, nonFiniteBits[i]);
        block[15] = PortCppCrc8(block, 15u);
        CHECK(!PortCppParseCalibrationBlock(block, &parsed));

        BuildCalibrationBlock(block, 0x800u, 0x800u, 0.57f, 0.57f);
        WriteLe32(block + 8, nonFiniteBits[i]);
        block[15] = PortCppCrc8(block, 15u);
        CHECK(!PortCppParseCalibrationBlock(block, &parsed));
    }

    CHECK(!PortCppParseCalibrationBlock(NULL, &parsed));
    CHECK(!PortCppParseCalibrationBlock(block, NULL));

    // Scan 0x11 calibration response across 4 blocks (0x40 bytes) when earlier slots are invalid.
    uint8_t resp[5 + 64];
    memset(resp, 0xFF, sizeof(resp));
    resp[0] = 0x11u;
    resp[1] = 0x00u;
    resp[2] = 0x00u;
    resp[3] = 0x40u;
    resp[4] = 0x00u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));

    BuildCalibrationBlock(resp + 5 + 32, 0x7F0u, 0x810u, 0.61f, 0.59f);
    CHECK(PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    CHECK(parsed.xOffset == 0x7F0u && parsed.yOffset == 0x810u);
    CHECK(fabsf(parsed.xScale - 0.61f) < 1e-6f && fabsf(parsed.yScale - 0.59f) < 1e-6f);

    // Backup EEPROM bank offset (0x0400) validates when expectedOffset matches.
    resp[1] = 0x00u;
    resp[2] = 0x04u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    CHECK(PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0400u, &parsed));

    // Reject echoed offset mismatch and echoed dataSize mismatch.
    resp[1] = 0x10u;
    resp[2] = 0x00u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    resp[1] = 0x00u;
    resp[2] = 0x00u;
    resp[3] = 0x30u;
    resp[4] = 0x00u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    resp[3] = 0x41u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    resp[3] = 0x40u;

    // Reject wrong response command byte or truncated payload.
    resp[0] = 0x10u;
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, &parsed));
    resp[0] = 0x11u;
    CHECK(!PortCppParseCalibrationResponse(resp, 20u, 0x0000u, &parsed));
    CHECK(!PortCppParseCalibrationResponse(NULL, sizeof(resp), 0x0000u, &parsed));
    CHECK(!PortCppParseCalibrationResponse(resp, sizeof(resp), 0x0000u, NULL));
}

void TestInputPacketDecoding()
{
    const PortCppCalibration cal = PortCppDefaultCalibration();
    uint8_t payload[6];
    int x = 999;
    int y = 999;
    unsigned buttons = 999u;

    // Center stick and no buttons pressed (all active-low bits high, battery bits ignored).
    BuildInputPayload(payload, 0x800u, 0x800u, 0xE0u | 0x1Au);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(x == 0 && y == 0 && buttons == 0u);

    // Full positive and negative extremes with default 0.57 scale.
    BuildInputPayload(payload, 0xFFFu, 0x000u, 0xFFu);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(x == 146 && y == -146 && buttons == 0u);

    BuildInputPayload(payload, 0x000u, 0xFFFu, 0xE0u);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(x == -146 && y == 146 && buttons == 0u);

    // Asymmetric 12-bit packing verifies nibble split in payload[2].
    const uint16_t asymX = 0xA53u;
    const uint16_t asymY = 0x5C9u;
    BuildInputPayload(payload, asymX, asymY, 0xE0u);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(x == 42 && y == -40);

    // Scale clamping to native [-156, +156] bounds.
    PortCppCalibration highScale = cal;
    highScale.xScale = 1.5f;
    highScale.yScale = 1.5f;
    BuildInputPayload(payload, 0xFFFu, 0x000u, 0xE0u);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), highScale, &x, &y, &buttons));
    CHECK(x == 156 && y == -156);

    // Active-low button decoding for ZL (0x20), ZR (0x40), and R (0x80).
    BuildInputPayload(payload, 0x800u, 0x800u, (uint8_t)(0xFFu & ~0x20u));
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(buttons == PORT3DS_BUTTON_ZL);

    BuildInputPayload(payload, 0x800u, 0x800u, (uint8_t)(0xFFu & ~0x40u));
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(buttons == PORT3DS_BUTTON_ZR);

    BuildInputPayload(payload, 0x800u, 0x800u, (uint8_t)(0xFFu & ~0x80u));
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(buttons == PORT3DS_BUTTON_R);

    BuildInputPayload(payload, 0x800u, 0x800u, 0x00u);
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(buttons == (PORT3DS_BUTTON_ZL | PORT3DS_BUTTON_ZR | PORT3DS_BUTTON_R));

    // Reject invalid calibration scale values (NaN, Infinity, zero, negative).
    BuildInputPayload(payload, 0x900u, 0x700u, 0xE0u);
    const uint32_t badScaleBits[] = {0x7FC00000u, 0x7F800000u, 0xFF800000u, 0x00000000u, 0x80000000u, 0xBF11EB85u};
    for (size_t i = 0; i < sizeof(badScaleBits) / sizeof(badScaleBits[0]); i++) {
        float badScale = 0.0f;
        memcpy(&badScale, &badScaleBits[i], sizeof(badScale));

        PortCppCalibration badX = cal;
        badX.xScale = badScale;
        x = 77;
        y = 88;
        buttons = 99u;
        CHECK(!PortCppDecodeInputPacket(payload, sizeof(payload), badX, &x, &y, &buttons));
        CHECK(x == 77 && y == 88 && buttons == 99u);

        PortCppCalibration badY = cal;
        badY.yScale = badScale;
        CHECK(!PortCppDecodeInputPacket(payload, sizeof(payload), badY, &x, &y, &buttons));
        CHECK(x == 77 && y == 88 && buttons == 99u);
    }

    // Optional NULL output pointers succeed safely; invalid headers and short lengths fail.
    CHECK(PortCppDecodeInputPacket(payload, sizeof(payload), cal, NULL, NULL, NULL));
    CHECK(!PortCppDecodeInputPacket(payload, 5u, cal, &x, &y, &buttons));
    payload[0] = 0x11u;
    CHECK(!PortCppDecodeInputPacket(payload, sizeof(payload), cal, &x, &y, &buttons));
    CHECK(!PortCppDecodeInputPacket(NULL, sizeof(payload), cal, &x, &y, &buttons));
}

void TestRingSnapshotAndWraparound()
{
    uint32_t sharedWords[0x1000 / 4];
    uint8_t *sharedMem = (uint8_t *)sharedWords;
    memset(sharedMem, 0, sizeof(sharedWords));
    const uint32_t maxPackets = 0xA0u;
    const uint32_t recvDataSize = 2000u;

    uint32_t startIdx = 999u;
    uint32_t pktCount = 999u;
    CHECK(PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    CHECK(startIdx == 0u && pktCount == 0u);

    // Populate four packets wrapping across the end of the PacketInfo descriptor ring.
    const uint32_t wrapStart = maxPackets - 2u;
    WriteLe32(sharedMem + 0x10u, wrapStart);
    WriteLe32(sharedMem + 0x18u, 4u);
    CHECK(PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    CHECK(startIdx == wrapStart && pktCount == 4u);

    uint8_t payloads[4][6];
    for (uint32_t i = 0u; i < 4u; i++) {
        BuildInputPayload(payloads[i], (uint16_t)(0x800u + i * 0x40u), (uint16_t)(0x800u - i * 0x30u),
                          (uint8_t)(0xFFu & ~(0x20u << (i % 3u))));
        const uint32_t idx = (startIdx + i) % maxPackets;
        WriteRingPacket(sharedMem, idx, maxPackets, recvDataSize, (uint32_t)(i * 32u), payloads[i],
                        sizeof(payloads[i]), false);
    }
    for (uint32_t i = 0u; i < pktCount; i++) {
        const uint32_t idx = (startIdx + i) % maxPackets;
        uint8_t out[64];
        size_t outLen = 0u;
        CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), idx, maxPackets, recvDataSize, out, sizeof(out),
                                    &outLen));
        CHECK(outLen == sizeof(payloads[i]) && memcmp(out, payloads[i], sizeof(payloads[i])) == 0);
    }

    // Boundary valid snapshot at last index with full packet count succeeds.
    WriteLe32(sharedMem + 0x10u, maxPackets - 1u);
    WriteLe32(sharedMem + 0x18u, maxPackets);
    CHECK(PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    CHECK(startIdx == maxPackets - 1u && pktCount == maxPackets);

    // Reject out-of-range start_index or valid_packet_count instead of clamping.
    WriteLe32(sharedMem + 0x10u, maxPackets);
    WriteLe32(sharedMem + 0x18u, 1u);
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    WriteLe32(sharedMem + 0x10u, 0u);
    WriteLe32(sharedMem + 0x18u, maxPackets + 1u);
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    WriteLe32(sharedMem + 0x18u, 0xFFFFFFFFu);
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));

    // Reject invalid snapshot arguments and maxPacketCount overflow.
    WriteLe32(sharedMem + 0x10u, 0u);
    WriteLe32(sharedMem + 0x18u, 0u);
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), 0u, &startIdx, &pktCount));
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), 0x20000001u, &startIdx, &pktCount));
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), 0xFFFFFFFFu, &startIdx, &pktCount));
    CHECK(!PortCppReadRingSnapshot(sharedMem, 0x1Fu, 1u, &startIdx, &pktCount));
    CHECK(!PortCppReadRingSnapshot(NULL, sizeof(sharedWords), maxPackets, &startIdx, &pktCount));
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, NULL, &pktCount));
    CHECK(!PortCppReadRingSnapshot(sharedMem, sizeof(sharedWords), maxPackets, &startIdx, NULL));

    // Unaligned sharedMem exercises the bytewise LoadAcquireU32 fallback path.
    uint8_t rawUnaligned[0x1000 + 3];
    memset(rawUnaligned, 0, sizeof(rawUnaligned));
    uint8_t *unaligned = rawUnaligned + 1;
    CHECK((((uintptr_t)unaligned) & 3u) != 0u);
    WriteLe32(unaligned + 0x10u, 3u);
    WriteLe32(unaligned + 0x18u, 2u);
    CHECK(PortCppReadRingSnapshot(unaligned, 0x1000u, maxPackets, &startIdx, &pktCount));
    CHECK(startIdx == 3u && pktCount == 2u);
}

void TestRingPacketExtraction()
{
    uint32_t sharedWords[0x1000 / 4];
    uint8_t *sharedMem = (uint8_t *)sharedWords;
    memset(sharedMem, 0, sizeof(sharedWords));
    const uint32_t maxPackets = 0xA0u;
    const uint32_t recvDataSize = 2000u;

    // 3-byte header packet wrapping across the end of the receive ring.
    uint8_t inputPayload[6];
    BuildInputPayload(inputPayload, 0x920u, 0x6E0u, (uint8_t)(0xFFu & ~0x60u));
    WriteRingPacket(sharedMem, 7u, maxPackets, recvDataSize, recvDataSize - 4u, inputPayload, sizeof(inputPayload),
                    false);

    uint8_t out[128];
    size_t outLen = 0u;
    CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 7u, maxPackets, recvDataSize, out, sizeof(out),
                                &outLen));
    CHECK(outLen == sizeof(inputPayload));
    CHECK(memcmp(out, inputPayload, sizeof(inputPayload)) == 0);

    // Header wrapping right at recvDataSize - 1 for both short and extended headers.
    WriteRingPacket(sharedMem, 11u, maxPackets, recvDataSize, recvDataSize - 1u, inputPayload, sizeof(inputPayload),
                    false);
    memset(out, 0, sizeof(out));
    outLen = 0u;
    CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 11u, maxPackets, recvDataSize, out, sizeof(out),
                                &outLen));
    CHECK(outLen == sizeof(inputPayload) && memcmp(out, inputPayload, sizeof(inputPayload)) == 0);

    WriteRingPacket(sharedMem, 12u, maxPackets, recvDataSize, recvDataSize - 1u, inputPayload, sizeof(inputPayload),
                    true);
    memset(out, 0, sizeof(out));
    outLen = 0u;
    CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 12u, maxPackets, recvDataSize, out, sizeof(out),
                                &outLen));
    CHECK(outLen == sizeof(inputPayload) && memcmp(out, inputPayload, sizeof(inputPayload)) == 0);

    // 4-byte extended 14-bit length header (69-byte calibration response) wrapping across ring end.
    uint8_t calResp[5 + 64];
    memset(calResp, 0xEE, sizeof(calResp));
    calResp[0] = 0x11u;
    calResp[1] = 0x00u;
    calResp[2] = 0x00u;
    calResp[3] = 0x40u;
    calResp[4] = 0x00u;
    BuildCalibrationBlock(calResp + 5 + 48, 0x7FAu, 0x805u, 0.58f, 0.56f);
    WriteRingPacket(sharedMem, 42u, maxPackets, recvDataSize, recvDataSize - 17u, calResp, sizeof(calResp), false);

    memset(out, 0, sizeof(out));
    outLen = 0u;
    CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 42u, maxPackets, recvDataSize, out, sizeof(out),
                                &outLen));
    CHECK(outLen == sizeof(calResp));
    CHECK(memcmp(out, calResp, sizeof(calResp)) == 0);
    PortCppCalibration cal;
    CHECK(PortCppParseCalibrationResponse(out, outLen, 0x0000u, &cal));
    CHECK(cal.xOffset == 0x7FAu && cal.yOffset == 0x805u);

    // Forced extended header on a small packet still decodes properly.
    WriteRingPacket(sharedMem, 8u, maxPackets, recvDataSize, 100u, inputPayload, sizeof(inputPayload), true);
    CHECK(PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 8u, maxPackets, recvDataSize, out, sizeof(out),
                                &outLen));
    CHECK(outLen == sizeof(inputPayload) && memcmp(out, inputPayload, sizeof(inputPayload)) == 0);

    // Reject zero-length extended header packet even with valid CRC and size 5.
    uint8_t *dataStart = sharedMem + 0x20u + (size_t)maxPackets * 8u;
    uint8_t emptyExt[5];
    emptyExt[0] = 0xA5u;
    emptyExt[1] = 0x01u;
    emptyExt[2] = 0x40u;
    emptyExt[3] = 0x00u;
    emptyExt[4] = PortCppCrc8(emptyExt, 4u);
    WriteLe32(sharedMem + 0x20u + 13u * 8u, 300u);
    WriteLe32(sharedMem + 0x20u + 13u * 8u + 4u, 5u);
    WriteRingBytes(dataStart, recvDataSize, 300u, emptyExt, sizeof(emptyExt));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 13u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject packet with reserved bit 7 (0x80) set in header size byte.
    uint8_t reservedBitPkt[10];
    reservedBitPkt[0] = 0xA5u;
    reservedBitPkt[1] = 0x01u;
    reservedBitPkt[2] = (uint8_t)(0x80u | 6u);
    memcpy(reservedBitPkt + 3, inputPayload, 6u);
    reservedBitPkt[9] = PortCppCrc8(reservedBitPkt, 9u);
    WriteLe32(sharedMem + 0x20u + 14u * 8u, 320u);
    WriteLe32(sharedMem + 0x20u + 14u * 8u + 4u, 10u);
    WriteRingBytes(dataStart, recvDataSize, 320u, reservedBitPkt, sizeof(reservedBitPkt));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 14u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject zero-length short header packet even with valid CRC and size 5.
    uint8_t emptyShort[5];
    emptyShort[0] = 0xA5u;
    emptyShort[1] = 0x01u;
    emptyShort[2] = 0x00u;
    emptyShort[3] = 0x00u;
    emptyShort[4] = PortCppCrc8(emptyShort, 4u);
    WriteLe32(sharedMem + 0x20u + 15u * 8u, 340u);
    WriteLe32(sharedMem + 0x20u + 15u * 8u + 4u, 5u);
    WriteRingBytes(dataStart, recvDataSize, 340u, emptyShort, sizeof(emptyShort));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 15u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject recvDataSize < 5 and PacketInfo.size > recvDataSize.
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 7u, maxPackets, 4u, out, sizeof(out), &outLen));
    WriteLe32(sharedMem + 0x20u + 16u * 8u, 0u);
    WriteLe32(sharedMem + 0x20u + 16u * 8u + 4u, recvDataSize + 1u);
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 16u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject small outCapacity.
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 7u, maxPackets, recvDataSize, out, 5u, &outLen));

    // Reject corrupted CRC inside ring.
    dataStart[(recvDataSize - 4u + 5u) % recvDataSize] ^= 0x04u;
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 7u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject wrong magic byte (even with recomputed valid CRC).
    uint8_t badMagic[10];
    badMagic[0] = 0xA4u;
    badMagic[1] = 0x01u;
    badMagic[2] = 6u;
    memcpy(badMagic + 3, inputPayload, 6u);
    badMagic[9] = PortCppCrc8(badMagic, 9u);
    WriteLe32(sharedMem + 0x20u + 9u * 8u, 200u);
    WriteLe32(sharedMem + 0x20u + 9u * 8u + 4u, 10u);
    WriteRingBytes(dataStart, recvDataSize, 200u, badMagic, sizeof(badMagic));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 9u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject length mismatch between PacketInfo.size and header payload length.
    WriteLe32(sharedMem + 0x20u + 8u * 8u + 4u, 12u);
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 8u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));

    // Reject out-of-bounds packetIndex, offset, size, maxPacketCount == 0 / overflow, or sharedMemSize.
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), maxPackets, maxPackets, recvDataSize, out,
                                 sizeof(out), &outLen));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 0u, 0u, recvDataSize, out, sizeof(out), &outLen));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 0u, 0x20000001u, recvDataSize, out, sizeof(out),
                                 &outLen));
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 0u, 0xFFFFFFFFu, recvDataSize, out, sizeof(out),
                                 &outLen));
    WriteLe32(sharedMem + 0x20u + 10u * 8u, recvDataSize);
    WriteLe32(sharedMem + 0x20u + 10u * 8u + 4u, 10u);
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 10u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));
    WriteLe32(sharedMem + 0x20u + 10u * 8u, 0u);
    WriteLe32(sharedMem + 0x20u + 10u * 8u + 4u, 4u);
    CHECK(!PortCppReadRingPacket(sharedMem, sizeof(sharedWords), 10u, maxPackets, recvDataSize, out, sizeof(out),
                                 &outLen));
    CHECK(!PortCppReadRingPacket(sharedMem, 0x400u, 7u, maxPackets, recvDataSize, out, sizeof(out), &outLen));
    CHECK(!PortCppReadRingPacket(NULL, sizeof(sharedWords), 7u, maxPackets, recvDataSize, out, sizeof(out), &outLen));
}

void TestMergeIntoNativeInputAndHostStubs()
{
    Port3dsInputState native;
    memset(&native, 0, sizeof(native));
    native.buttons = PORT3DS_BUTTON_A | PORT3DS_BUTTON_L;
    native.circleX = 50;
    native.circleY = -40;

    // When native C-Stick is centered, Circle Pad Pro supplies axes and merges buttons.
    PortCppMergeIntoNativeInput(&native, 110, -85, PORT3DS_BUTTON_ZL | PORT3DS_BUTTON_R);
    CHECK(native.buttons == (PORT3DS_BUTTON_A | PORT3DS_BUTTON_L | PORT3DS_BUTTON_ZL | PORT3DS_BUTTON_R));
    CHECK(native.circleX == 50 && native.circleY == -40);
    CHECK(native.cStickX == 110 && native.cStickY == -85);

    // When native C-Stick is already deflected, buttons merge while native axes stay intact.
    PortCppMergeIntoNativeInput(&native, -50, 60, PORT3DS_BUTTON_ZR);
    CHECK(native.buttons ==
          (PORT3DS_BUTTON_A | PORT3DS_BUTTON_L | PORT3DS_BUTTON_ZL | PORT3DS_BUTTON_ZR | PORT3DS_BUTTON_R));
    CHECK(native.cStickX == 110 && native.cStickY == -85);

    // Non-zero Y alone also preserves native C-Stick axes.
    native.cStickX = 0;
    native.cStickY = 12;
    PortCppMergeIntoNativeInput(&native, 90, -90, 0u);
    CHECK(native.cStickX == 0 && native.cStickY == 12);

    PortCppMergeIntoNativeInput(NULL, 10, 20, PORT3DS_BUTTON_ZL);

    // Host runtime stubs are safe no-ops and always report disconnected.
    PortCppSetEnabled(true);
    PortCppPoll(1000u, &native);
    CHECK(!PortCppIsConnected());
    PortCppSuspend();
    PortCppOnResumeFrame();
    PortCppShutdown();
    CHECK(!PortCppIsConnected());
}

}  // namespace

int main()
{
    TestCrc8();
    TestCalibrationParsing();
    TestInputPacketDecoding();
    TestRingSnapshotAndWraparound();
    TestRingPacketExtraction();
    TestMergeIntoNativeInputAndHostStubs();
    if (failures) {
        fprintf(stderr, "cpp_3ds: %d failure(s)\n", failures);
        return 1;
    }
    printf("PASS cpp_3ds\n");
    return 0;
}
