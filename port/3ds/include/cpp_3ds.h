#ifndef GTASA_3DS_CPP_H
#define GTASA_3DS_CPP_H

#include <stddef.h>
#include <stdint.h>

struct Port3dsInputState;

// Calibration center offsets and axis scales read from Circle Pad Pro EEPROM.
struct PortCppCalibration {
    uint16_t xOffset;
    uint16_t yOffset;
    float xScale;
    float yScale;
};

// Return default Circle Pad Pro calibration values used before EEPROM calibration completes.
PortCppCalibration PortCppDefaultCalibration();

// Compute MSB-first CRC-8 with polynomial 0x07 and initial value 0x00.
uint8_t PortCppCrc8(const uint8_t *data, size_t len);

// Compute CRC-8 across a circular buffer slice wrapping modulo ringSize.
uint8_t PortCppCrc8Ring(const uint8_t *ring, size_t ringSize, size_t offset, size_t len);

// Validate and decode one 16-byte Circle Pad Pro EEPROM calibration block.
bool PortCppParseCalibrationBlock(const uint8_t block[16], PortCppCalibration *out);

// Validate echoed header metadata and scan a 0x11 calibration response for a valid block.
bool PortCppParseCalibrationResponse(const uint8_t *payload, size_t payloadLen, uint16_t expectedOffset,
                                     PortCppCalibration *out);

// Decode a 0x10 input packet into scaled C-Stick axes and native button bits.
bool PortCppDecodeInputPacket(const uint8_t *payload, size_t payloadLen, const PortCppCalibration &cal,
                              int *outCStickX, int *outCStickY, unsigned *outButtons);

// Snapshot receive-ring start index and packet count from ir:USER shared memory.
bool PortCppReadRingSnapshot(const uint8_t *sharedMem, size_t sharedMemSize, uint32_t maxPacketCount,
                             uint32_t *outStartIndex, uint32_t *outPacketCount);

// Validate CRC and extract one payload from an ir:USER shared-memory receive ring.
bool PortCppReadRingPacket(const uint8_t *sharedMem, size_t sharedMemSize, uint32_t packetIndex,
                           uint32_t maxPacketCount, uint32_t recvDataSize, uint8_t *outPayload, size_t outCapacity,
                           size_t *outPayloadLen);

// Merge Circle Pad Pro buttons and C-Stick deflection into scanned native input.
void PortCppMergeIntoNativeInput(Port3dsInputState *nativeInput, int cppX, int cppY, unsigned cppButtons);

// Runtime lifecycle and per-frame non-blocking polling hooks for Old 3DS IR.
void PortCppSetEnabled(bool enabled);
void PortCppPoll(uint64_t nowMs, Port3dsInputState *nativeInput);
void PortCppSuspend();
void PortCppOnResumeFrame();
void PortCppShutdown();
bool PortCppIsConnected();

#endif
