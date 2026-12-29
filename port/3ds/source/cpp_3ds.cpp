#include "cpp_3ds.h"

#include <math.h>
#include <string.h>

#include "input_3ds.h"

#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#include <stdlib.h>

#include "diagnostics_3ds.h"
#endif

namespace {

const int kCStickMax = 156;

uint16_t ReadLe16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t ReadLe32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t LoadAcquireU32(const uint8_t *p)
{
    if ((((uintptr_t)p) & 3u) == 0u) {
        const uint32_t *aligned = (const uint32_t *)(const void *)p;
        return __atomic_load_n(aligned, __ATOMIC_ACQUIRE);
    }
    const uint32_t value = ReadLe32(p);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return value;
}

bool IsFiniteFloat(float value)
{
    uint32_t bits = 0u;
    memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7F800000u) != 0x7F800000u;
}

bool ReadValidScaleFloat(const uint8_t *p, float *out)
{
    const uint32_t bits = ReadLe32(p);
    // Reject IEEE-754 NaN and Infinity explicitly before range checks.
    if ((bits & 0x7F800000u) == 0x7F800000u)
        return false;
    float value = 0.0f;
    memcpy(&value, &bits, sizeof(value));
    if (!(value > 0.05f && value < 8.0f))
        return false;
    *out = value;
    return true;
}

int ScaleAxis(int raw, uint16_t offset, float scale)
{
    const float scaled = ((float)(raw - (int)offset) * scale) / 8.0f;
    if (scaled != scaled)
        return 0;
    if (scaled <= (float)(-kCStickMax))
        return -kCStickMax;
    if (scaled >= (float)kCStickMax)
        return kCStickMax;
    // Match lroundf half-away-from-zero rounding cleanly under both C++98 and C++17.
    const int rounded = scaled >= 0.0f ? (int)floorf(scaled + 0.5f) : (int)ceilf(scaled - 0.5f);
    if (rounded < -kCStickMax)
        return -kCStickMax;
    if (rounded > kCStickMax)
        return kCStickMax;
    return rounded;
}

#ifdef __3DS__

const uint32_t kSharedMemSize = 0x1000u;
const uint32_t kRecvPacketCount = 0xA0u;
const uint32_t kRecvDataSize = 2000u;
const uint32_t kRecvBuffSize = kRecvDataSize + kRecvPacketCount * 8u;
const uint32_t kSendPacketCount = 0x10u;
const uint32_t kSendDataSize = 0x100u;
const uint32_t kSendBuffSize = kSendDataSize + kSendPacketCount * 8u;
const uint8_t kBaudRate = 4u;
const uint8_t kCppDeviceId = 1u;

const uint16_t kCalOffsetPrimary = 0x0000u;
const uint16_t kCalOffsetBackup = 0x0400u;

const uint64_t kBackoffInitialMs = 1000u;
const uint64_t kBackoffMaxMs = 8000u;
const uint64_t kConnectTimeoutMs = 150u;
const uint32_t kConnectMinFrames = 4u;
const uint64_t kCalTimeoutMs = 300u;
const uint64_t kPollIntervalMs = 32u;
const uint64_t kKeepAliveMs = 50u;
const uint64_t kStaleInputMs = 120u;
const uint64_t kRxTimeoutMs = 500u;
const uint32_t kMaxSendFailures = 3u;
const uint32_t kMaxQuarantines = 4u;
const uint32_t kMaxNew3dsChecks = 4u;
const uint64_t kNew3dsRetryDelayMs = 1000u;

enum CppState {
    STATE_IDLE = 0,
    STATE_BACKOFF,
    STATE_CONNECTING,
    STATE_CALIBRATING,
    STATE_POLLING
};

bool g_enabled = false;
bool g_suspended = false;
CppState g_state = STATE_IDLE;
uint64_t g_stateStartMs = 0u;
uint64_t g_backoffMs = 0u;
uint64_t g_lastRxMs = 0u;
uint64_t g_lastSendMs = 0u;
uint32_t g_connectFrames = 0u;
uint32_t g_calAttempt = 0u;
bool g_calRetried = false;
uint32_t g_sendFailures = 0u;
uint32_t g_quarantineCount = 0u;
bool g_irDisabled = false;

Handle g_irHandle = 0;
Handle g_sharedMemHandle = 0;
Handle g_connEvent = 0;
Handle g_recvEvent = 0;
uint8_t *g_sharedMem = NULL;
bool g_irInitialized = false;
bool g_connRequested = false;

PortCppCalibration g_calibration = {0x800u, 0x800u, 0.57f, 0.57f};
int g_lastX = 0;
int g_lastY = 0;
unsigned g_lastButtons = 0u;

uint64_t MonotonicMs()
{
    const u64 ticks = svcGetSystemTick();
    const u64 freq = (u64)SYSCLOCK_ARM11;
    return (ticks / freq) * 1000ULL + ((ticks % freq) * 1000ULL) / freq;
}

bool IsNew3dsCached()
{
    static int cached = -1;
    static uint32_t checkFailures = 0u;
    static uint64_t nextRetryMs = 0u;
    if (cached < 0) {
        if (checkFailures >= kMaxNew3dsChecks)
            return true;
        const uint64_t nowMs = MonotonicMs();
        if (checkFailures > 0u && nowMs < nextRetryMs)
            return true;
        bool isNew3ds = true;
        if (R_FAILED(APT_CheckNew3DS(&isNew3ds))) {
            checkFailures++;
            nextRetryMs = nowMs + kNew3dsRetryDelayMs;
            return true;
        }
        cached = isNew3ds ? 1 : 0;
    }
    return cached != 0;
}

uint64_t ElapsedMs(uint64_t nowMs, uint64_t *startMs)
{
    if (!startMs)
        return 0u;
    if (nowMs < *startMs) {
        *startMs = nowMs;
        return 0u;
    }
    return nowMs - *startMs;
}

bool HasOpenHandles()
{
    return g_irHandle != 0 || g_sharedMemHandle != 0 || g_connEvent != 0 || g_recvEvent != 0 || g_irInitialized;
}

bool SharedMemIsWritable(const uint8_t *ptr)
{
    if (!ptr || (((uintptr_t)ptr) & (kSharedMemSize - 1u)) != 0u)
        return false;
    MemInfo memInfo;
    PageInfo pageInfo;
    memset(&memInfo, 0, sizeof(memInfo));
    memset(&pageInfo, 0, sizeof(pageInfo));
    const u32 addr = (u32)(uintptr_t)ptr;
    if (R_FAILED(svcQueryMemory(&memInfo, &pageInfo, addr)))
        return false;
    if (memInfo.state == MEMSTATE_FREE)
        return false;
    if (addr < memInfo.base_addr || addr - memInfo.base_addr > memInfo.size ||
        memInfo.size - (addr - memInfo.base_addr) < kSharedMemSize)
        return false;
    return (memInfo.perm & MEMPERM_READWRITE) == MEMPERM_READWRITE;
}

void QuarantineSharedMem()
{
    g_sharedMem = NULL;
    g_quarantineCount++;
    if (g_quarantineCount >= kMaxQuarantines && !g_irDisabled) {
        g_irDisabled = true;
        PortDiagEvent("cpp ir", "shared memory quarantine cap reached");
    }
}

Result IrFinalizeIrnop(Handle handle)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x2, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrClearReceiveBuffer(Handle handle)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x3, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrClearSendBuffer(Handle handle)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x4, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrRequireConnection(Handle handle, u8 deviceId)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x6, 1, 0);
    cmdbuf[1] = (u32)deviceId;
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrDisconnect(Handle handle)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x9, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrGetReceiveEvent(Handle handle, Handle *outEvent)
{
    if (!outEvent)
        return (Result)-1;
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0xA, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    if (R_FAILED(ret))
        return ret;
    ret = (Result)cmdbuf[1];
    if (R_SUCCEEDED(ret))
        *outEvent = (Handle)cmdbuf[3];
    return ret;
}

Result IrGetConnectionStatusEvent(Handle handle, Handle *outEvent)
{
    if (!outEvent)
        return (Result)-1;
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0xC, 0, 0);
    Result ret = svcSendSyncRequest(handle);
    if (R_FAILED(ret))
        return ret;
    ret = (Result)cmdbuf[1];
    if (R_SUCCEEDED(ret))
        *outEvent = (Handle)cmdbuf[3];
    return ret;
}

Result IrSendIrnop(Handle handle, const uint8_t *buf, u32 size)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0xD, 1, 2);
    cmdbuf[1] = size;
    cmdbuf[2] = IPC_Desc_StaticBuffer(size, 0);
    cmdbuf[3] = (u32)buf;
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrInitializeIrnopShared(Handle handle, u32 sharedSize, u32 recvBuffSize, u32 recvPacketCount,
                               u32 sendBuffSize, u32 sendPacketCount, u8 baudRate, Handle sharedMemHandle)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x18, 6, 2);
    cmdbuf[1] = sharedSize;
    cmdbuf[2] = recvBuffSize;
    cmdbuf[3] = recvPacketCount;
    cmdbuf[4] = sendBuffSize;
    cmdbuf[5] = sendPacketCount;
    cmdbuf[6] = (u32)baudRate;
    cmdbuf[7] = IPC_Desc_SharedHandles(1);
    cmdbuf[8] = (u32)sharedMemHandle;
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

Result IrReleaseReceivedData(Handle handle, u32 count)
{
    u32 *cmdbuf = getThreadCommandBuffer();
    cmdbuf[0] = IPC_MakeHeader(0x19, 1, 0);
    cmdbuf[1] = count;
    Result ret = svcSendSyncRequest(handle);
    return R_SUCCEEDED(ret) ? (Result)cmdbuf[1] : ret;
}

uint8_t ReadConnStatus()
{
    if (!g_sharedMem)
        return 0u;
    return __atomic_load_n(g_sharedMem + 0x08u, __ATOMIC_ACQUIRE);
}

void TeardownSession(CppState nextState, uint64_t nowMs, bool releaseBuffer)
{
    g_lastX = 0;
    g_lastY = 0;
    g_lastButtons = 0u;
    g_connectFrames = 0u;
    g_calAttempt = 0u;
    g_calRetried = false;
    g_sendFailures = 0u;

    bool finalizeOk = true;
    if (g_irHandle != 0) {
        if (g_irInitialized) {
            if (g_connRequested)
                IrDisconnect(g_irHandle);
            IrClearReceiveBuffer(g_irHandle);
            IrClearSendBuffer(g_irHandle);
            if (R_FAILED(IrFinalizeIrnop(g_irHandle)))
                finalizeOk = false;
            g_irInitialized = false;
        }
    }
    g_connRequested = false;
    if (g_connEvent != 0) {
        svcCloseHandle(g_connEvent);
        g_connEvent = 0;
    }
    if (g_recvEvent != 0) {
        svcCloseHandle(g_recvEvent);
        g_recvEvent = 0;
    }
    if (g_sharedMemHandle != 0) {
        svcCloseHandle(g_sharedMemHandle);
        g_sharedMemHandle = 0;
    }
    if (g_irHandle != 0) {
        svcCloseHandle(g_irHandle);
        g_irHandle = 0;
    }
    // Reuse or free shared memory only after finalize succeeds and write permission returns.
    if (g_sharedMem != NULL) {
        if (!finalizeOk || !SharedMemIsWritable(g_sharedMem)) {
            QuarantineSharedMem();
        } else if (releaseBuffer) {
            free(g_sharedMem);
            g_sharedMem = NULL;
        }
    }

    if (nextState == STATE_BACKOFF && !g_irDisabled) {
        if (g_backoffMs < kBackoffInitialMs)
            g_backoffMs = kBackoffInitialMs;
        else if (g_backoffMs < kBackoffMaxMs)
            g_backoffMs = (g_backoffMs * 2u < kBackoffMaxMs) ? (g_backoffMs * 2u) : kBackoffMaxMs;
    } else {
        g_backoffMs = 0u;
    }
    g_state = g_irDisabled ? STATE_IDLE : nextState;
    g_stateStartMs = nowMs;
}

bool SendPollCommand(uint64_t nowMs)
{
    static const uint8_t kPollCmd[3] = {0x01u, 0x10u, 0x87u};
    g_lastSendMs = nowMs;
    return R_SUCCEEDED(IrSendIrnop(g_irHandle, kPollCmd, sizeof(kPollCmd)));
}

bool SendCalibrationRead(uint16_t offset)
{
    const uint8_t req[6] = {
        0x02u, 100u, (uint8_t)(offset & 0xFFu), (uint8_t)((offset >> 8) & 0xFFu), 0x40u, 0x00u,
    };
    return R_SUCCEEDED(IrSendIrnop(g_irHandle, req, sizeof(req)));
}

void BeginCalibration(uint64_t nowMs)
{
    g_calibration = PortCppDefaultCalibration();
    g_calAttempt = 0u;
    g_calRetried = false;
    g_state = STATE_CALIBRATING;
    g_stateStartMs = nowMs;
    if (!SendCalibrationRead(kCalOffsetPrimary))
        TeardownSession(STATE_BACKOFF, nowMs, false);
}

void StartConnecting(uint64_t nowMs)
{
    if (g_irDisabled)
        return;
    if (HasOpenHandles())
        TeardownSession(STATE_IDLE, nowMs, false);

    if (g_sharedMem != NULL && !SharedMemIsWritable(g_sharedMem))
        QuarantineSharedMem();
    if (g_irDisabled)
        return;
    if (g_sharedMem == NULL) {
        g_sharedMem = (uint8_t *)memalign(kSharedMemSize, kSharedMemSize);
        if (!g_sharedMem) {
            TeardownSession(STATE_BACKOFF, nowMs, false);
            return;
        }
        if (!SharedMemIsWritable(g_sharedMem)) {
            QuarantineSharedMem();
            TeardownSession(STATE_BACKOFF, nowMs, false);
            return;
        }
    }
    // Zero-fill before creating the memory block because our process permission becomes read-only.
    memset(g_sharedMem, 0, kSharedMemSize);

    if (R_FAILED(svcCreateMemoryBlock(&g_sharedMemHandle, (u32)(uintptr_t)g_sharedMem, kSharedMemSize, MEMPERM_READ,
                                      MEMPERM_READWRITE))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    if (R_FAILED(srvGetServiceHandle(&g_irHandle, "ir:USER"))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    if (R_FAILED(IrInitializeIrnopShared(g_irHandle, kSharedMemSize, kRecvBuffSize, kRecvPacketCount, kSendBuffSize,
                                         kSendPacketCount, kBaudRate, g_sharedMemHandle))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    g_irInitialized = true;

    if (R_FAILED(IrGetConnectionStatusEvent(g_irHandle, &g_connEvent)) ||
        R_FAILED(IrGetReceiveEvent(g_irHandle, &g_recvEvent)) ||
        R_FAILED(IrRequireConnection(g_irHandle, kCppDeviceId))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    g_connRequested = true;

    g_connectFrames = 0u;
    g_state = STATE_CONNECTING;
    g_stateStartMs = nowMs;
}

void PollConnecting(uint64_t nowMs)
{
    g_connectFrames++;
    if (g_connEvent != 0)
        svcWaitSynchronization(g_connEvent, 0);
    if (ReadConnStatus() == 2u) {
        BeginCalibration(nowMs);
        return;
    }
    if (g_connectFrames >= kConnectMinFrames && ElapsedMs(nowMs, &g_stateStartMs) >= kConnectTimeoutMs)
        TeardownSession(STATE_BACKOFF, nowMs, false);
}

void PollCalibrating(uint64_t nowMs)
{
    if (ReadConnStatus() != 2u) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    if (g_recvEvent != 0)
        svcWaitSynchronization(g_recvEvent, 0);

    uint32_t startIndex = 0u;
    uint32_t packetCount = 0u;
    if (!PortCppReadRingSnapshot(g_sharedMem, kSharedMemSize, kRecvPacketCount, &startIndex, &packetCount)) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    const uint16_t expectedOffset = g_calAttempt == 0u ? kCalOffsetPrimary : kCalOffsetBackup;
    bool gotCalibration = false;
    bool sawBadCalibration = false;
    uint8_t payload[128];
    for (uint32_t i = 0u; i < packetCount; i++) {
        const uint32_t idx = (startIndex + i) % kRecvPacketCount;
        size_t payloadLen = 0u;
        if (PortCppReadRingPacket(g_sharedMem, kSharedMemSize, idx, kRecvPacketCount, kRecvDataSize, payload,
                                  sizeof(payload), &payloadLen) &&
            payloadLen >= 3u && payload[0] == 0x11u &&
            ReadLe16(payload + 1u) == expectedOffset) {
            PortCppCalibration parsed;
            if (PortCppParseCalibrationResponse(payload, payloadLen, expectedOffset, &parsed)) {
                g_calibration = parsed;
                gotCalibration = true;
            } else {
                sawBadCalibration = true;
            }
        }
    }
    if (packetCount > 0u && R_FAILED(IrReleaseReceivedData(g_irHandle, packetCount))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    if (gotCalibration) {
        if (!SendPollCommand(nowMs)) {
            TeardownSession(STATE_BACKOFF, nowMs, false);
            return;
        }
        g_sendFailures = 0u;
        g_backoffMs = 0u;
        g_state = STATE_POLLING;
        g_stateStartMs = nowMs;
        g_lastRxMs = nowMs;
        return;
    }

    if (sawBadCalibration) {
        if (g_calAttempt == 0u) {
            g_calAttempt = 1u;
            g_calRetried = false;
            g_stateStartMs = nowMs;
            if (!SendCalibrationRead(kCalOffsetBackup))
                TeardownSession(STATE_BACKOFF, nowMs, false);
            return;
        }
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    if (ElapsedMs(nowMs, &g_stateStartMs) >= kCalTimeoutMs) {
        if (!g_calRetried) {
            g_calRetried = true;
            g_stateStartMs = nowMs;
            if (!SendCalibrationRead(expectedOffset))
                TeardownSession(STATE_BACKOFF, nowMs, false);
            return;
        }
        TeardownSession(STATE_BACKOFF, nowMs, false);
    }
}

void PollInput(uint64_t nowMs, Port3dsInputState *nativeInput)
{
    if (ReadConnStatus() != 2u) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    if (g_recvEvent != 0)
        svcWaitSynchronization(g_recvEvent, 0);

    uint32_t startIndex = 0u;
    uint32_t packetCount = 0u;
    if (!PortCppReadRingSnapshot(g_sharedMem, kSharedMemSize, kRecvPacketCount, &startIndex, &packetCount)) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    bool gotInput = false;
    int latestX = 0;
    int latestY = 0;
    unsigned latestButtons = 0u;
    uint8_t payload[128];
    for (uint32_t i = 0u; i < packetCount; i++) {
        const uint32_t idx = (startIndex + i) % kRecvPacketCount;
        size_t payloadLen = 0u;
        if (PortCppReadRingPacket(g_sharedMem, kSharedMemSize, idx, kRecvPacketCount, kRecvDataSize, payload,
                                  sizeof(payload), &payloadLen)) {
            int x = 0;
            int y = 0;
            unsigned buttons = 0u;
            if (PortCppDecodeInputPacket(payload, payloadLen, g_calibration, &x, &y, &buttons)) {
                latestX = x;
                latestY = y;
                latestButtons = buttons;
                gotInput = true;
            }
        }
    }
    if (packetCount > 0u && R_FAILED(IrReleaseReceivedData(g_irHandle, packetCount))) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    if (gotInput) {
        g_lastX = latestX;
        g_lastY = latestY;
        g_lastButtons = latestButtons;
        g_lastRxMs = nowMs;
        if (ElapsedMs(nowMs, &g_lastSendMs) >= kPollIntervalMs) {
            if (SendPollCommand(nowMs))
                g_sendFailures = 0u;
            else
                g_sendFailures++;
        }
    } else if (ElapsedMs(nowMs, &g_lastSendMs) >= kKeepAliveMs) {
        if (SendPollCommand(nowMs))
            g_sendFailures = 0u;
        else
            g_sendFailures++;
    }

    if (g_sendFailures >= kMaxSendFailures) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }

    const uint64_t rxAgeMs = ElapsedMs(nowMs, &g_lastRxMs);
    if (rxAgeMs > kRxTimeoutMs) {
        TeardownSession(STATE_BACKOFF, nowMs, false);
        return;
    }
    if (rxAgeMs >= kStaleInputMs) {
        g_lastX = 0;
        g_lastY = 0;
        g_lastButtons = 0u;
    }

    PortCppMergeIntoNativeInput(nativeInput, g_lastX, g_lastY, g_lastButtons);
}

#endif

}  // namespace

PortCppCalibration PortCppDefaultCalibration()
{
    PortCppCalibration cal;
    cal.xOffset = 0x800u;
    cal.yOffset = 0x800u;
    cal.xScale = 0.57f;
    cal.yScale = 0.57f;
    return cal;
}

uint8_t PortCppCrc8(const uint8_t *data, size_t len)
{
    if (!data)
        return 0u;
    uint8_t crc = 0x00u;
    for (size_t i = 0u; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
    }
    return crc;
}

uint8_t PortCppCrc8Ring(const uint8_t *ring, size_t ringSize, size_t offset, size_t len)
{
    if (!ring || ringSize == 0u)
        return 0u;
    uint8_t crc = 0x00u;
    size_t pos = offset % ringSize;
    for (size_t i = 0u; i < len; i++) {
        crc ^= ring[pos];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x07u) : (uint8_t)(crc << 1);
        pos++;
        if (pos == ringSize)
            pos = 0u;
    }
    return crc;
}

bool PortCppParseCalibrationBlock(const uint8_t block[16], PortCppCalibration *out)
{
    if (!block || !out)
        return false;
    if (PortCppCrc8(block, 15u) != block[15])
        return false;

    const uint32_t u24 = (uint32_t)block[1] | ((uint32_t)block[2] << 8) | ((uint32_t)block[3] << 16);
    float xScale = 0.0f;
    float yScale = 0.0f;
    if (!ReadValidScaleFloat(block + 4, &xScale) || !ReadValidScaleFloat(block + 8, &yScale))
        return false;

    out->xOffset = (uint16_t)(u24 & 0xFFFu);
    out->yOffset = (uint16_t)((u24 >> 12) & 0xFFFu);
    out->xScale = xScale;
    out->yScale = yScale;
    return true;
}

bool PortCppParseCalibrationResponse(const uint8_t *payload, size_t payloadLen, uint16_t expectedOffset,
                                     PortCppCalibration *out)
{
    if (!payload || !out || payloadLen < 5u + 16u || payload[0] != 0x11u)
        return false;
    const uint16_t echoedOffset = ReadLe16(payload + 1u);
    const uint16_t echoedSize = ReadLe16(payload + 3u);
    if (echoedOffset != expectedOffset || (size_t)echoedSize != payloadLen - 5u)
        return false;
    for (size_t pos = 5u; pos + 16u <= payloadLen; pos += 16u) {
        if (PortCppParseCalibrationBlock(payload + pos, out))
            return true;
    }
    return false;
}

bool PortCppDecodeInputPacket(const uint8_t *payload, size_t payloadLen, const PortCppCalibration &cal,
                              int *outCStickX, int *outCStickY, unsigned *outButtons)
{
    if (!payload || payloadLen < 6u || payload[0] != 0x10u)
        return false;
    if (!IsFiniteFloat(cal.xScale) || !IsFiniteFloat(cal.yScale) || cal.xScale <= 0.0f || cal.yScale <= 0.0f)
        return false;

    const int rawX = (int)((uint32_t)payload[1] | (((uint32_t)payload[2] & 0x0Fu) << 8));
    const int rawY = (int)((((uint32_t)payload[2] >> 4) & 0x0Fu) | ((uint32_t)payload[3] << 4));
    const int dx = ScaleAxis(rawX, cal.xOffset, cal.xScale);
    const int dy = ScaleAxis(rawY, cal.yOffset, cal.yScale);

    const uint8_t buttonByte = payload[4];
    unsigned buttons = 0u;
    if ((buttonByte & 0x20u) == 0u)
        buttons |= PORT3DS_BUTTON_ZL;
    if ((buttonByte & 0x40u) == 0u)
        buttons |= PORT3DS_BUTTON_ZR;
    if ((buttonByte & 0x80u) == 0u)
        buttons |= PORT3DS_BUTTON_R;

    if (outCStickX)
        *outCStickX = dx;
    if (outCStickY)
        *outCStickY = dy;
    if (outButtons)
        *outButtons = buttons;
    return true;
}

bool PortCppReadRingSnapshot(const uint8_t *sharedMem, size_t sharedMemSize, uint32_t maxPacketCount,
                             uint32_t *outStartIndex, uint32_t *outPacketCount)
{
    if (!sharedMem || !outStartIndex || !outPacketCount || sharedMemSize < 0x20u || maxPacketCount == 0u)
        return false;
    if ((size_t)maxPacketCount > (sharedMemSize - 0x20u) / 8u)
        return false;

    const int kMaxRetries = 8;
    for (int attempt = 0; attempt < kMaxRetries; attempt++) {
        const uint32_t start1 = LoadAcquireU32(sharedMem + 0x10u);
        const uint32_t count1 = LoadAcquireU32(sharedMem + 0x18u);
        const uint32_t start2 = LoadAcquireU32(sharedMem + 0x10u);
        const uint32_t count2 = LoadAcquireU32(sharedMem + 0x18u);
        if (start1 == start2 && count1 == count2) {
            if (start1 >= maxPacketCount || count1 > maxPacketCount)
                return false;
            *outStartIndex = start1;
            *outPacketCount = count1;
            return true;
        }
    }
    return false;
}

bool PortCppReadRingPacket(const uint8_t *sharedMem, size_t sharedMemSize, uint32_t packetIndex,
                           uint32_t maxPacketCount, uint32_t recvDataSize, uint8_t *outPayload, size_t outCapacity,
                           size_t *outPayloadLen)
{
    if (!sharedMem || !outPayload || !outPayloadLen || sharedMemSize < 0x20u || maxPacketCount == 0u ||
        packetIndex >= maxPacketCount || recvDataSize < 5u) {
        return false;
    }
    if ((size_t)maxPacketCount > (sharedMemSize - 0x20u) / 8u)
        return false;
    const size_t infoBytes = (size_t)maxPacketCount * 8u;
    if ((size_t)recvDataSize > sharedMemSize - 0x20u - infoBytes)
        return false;

    const size_t entryPos = 0x20u + (size_t)packetIndex * 8u;
    const uint32_t offset = LoadAcquireU32(sharedMem + entryPos);
    const uint32_t size = LoadAcquireU32(sharedMem + entryPos + 4u);
    if (offset >= recvDataSize || size < 5u || size > recvDataSize)
        return false;

    const uint8_t *dataStart = sharedMem + 0x20u + infoBytes;
    const size_t ringSize = (size_t)recvDataSize;
    if (PortCppCrc8Ring(dataStart, ringSize, (size_t)offset, (size_t)size) != 0u)
        return false;

    const uint8_t h0 = dataStart[(size_t)offset];
    if (h0 != 0xA5u)
        return false;

    const uint8_t h2 = dataStart[((size_t)offset + 2u) % ringSize];
    if ((h2 & 0x80u) != 0u)
        return false;
    size_t headerLen = 3u;
    size_t payloadLen = 0u;
    if ((h2 & 0x40u) != 0u) {
        const uint8_t h3 = dataStart[((size_t)offset + 3u) % ringSize];
        headerLen = 4u;
        payloadLen = (((size_t)(h2 & 0x3Fu)) << 8) | (size_t)h3;
    } else {
        payloadLen = (size_t)(h2 & 0x3Fu);
    }

    if (payloadLen == 0u || headerLen + payloadLen + 1u != (size_t)size || payloadLen > outCapacity)
        return false;

    size_t src = ((size_t)offset + headerLen) % ringSize;
    for (size_t i = 0u; i < payloadLen; i++) {
        outPayload[i] = dataStart[src];
        src++;
        if (src == ringSize)
            src = 0u;
    }
    *outPayloadLen = payloadLen;
    return true;
}

void PortCppMergeIntoNativeInput(Port3dsInputState *nativeInput, int cppX, int cppY, unsigned cppButtons)
{
    if (!nativeInput)
        return;
    nativeInput->buttons |= cppButtons;
    if (nativeInput->cStickX == 0 && nativeInput->cStickY == 0) {
        nativeInput->cStickX = cppX;
        nativeInput->cStickY = cppY;
    }
}

void PortCppSetEnabled(bool enabled)
{
#ifdef __3DS__
    const bool wasEnabled = g_enabled;
    g_enabled = enabled;
    if (IsNew3dsCached())
        return;
    if (!enabled) {
        TeardownSession(STATE_IDLE, 0u, true);
    } else if (!wasEnabled || g_state == STATE_BACKOFF) {
        g_backoffMs = 0u;
        if (g_state == STATE_BACKOFF)
            g_state = STATE_IDLE;
    }
#else
    (void)enabled;
#endif
}

void PortCppPoll(uint64_t nowMs, Port3dsInputState *nativeInput)
{
#ifdef __3DS__
    if (IsNew3dsCached())
        return;
    if (g_irDisabled) {
        if (HasOpenHandles() || g_state != STATE_IDLE)
            TeardownSession(STATE_IDLE, nowMs, false);
        return;
    }
    if (!g_enabled) {
        if (HasOpenHandles() || g_sharedMem != NULL || g_state != STATE_IDLE)
            TeardownSession(STATE_IDLE, nowMs, true);
        return;
    }
    if (g_suspended) {
        if (HasOpenHandles() || g_state != STATE_IDLE)
            TeardownSession(STATE_IDLE, nowMs, false);
        return;
    }

    switch (g_state) {
    case STATE_IDLE:
        StartConnecting(nowMs);
        if (g_state == STATE_CONNECTING && ReadConnStatus() == 2u)
            BeginCalibration(nowMs);
        break;
    case STATE_BACKOFF:
        if (ElapsedMs(nowMs, &g_stateStartMs) >= (g_backoffMs > 0u ? g_backoffMs : kBackoffInitialMs)) {
            StartConnecting(nowMs);
            if (g_state == STATE_CONNECTING && ReadConnStatus() == 2u)
                BeginCalibration(nowMs);
        }
        break;
    case STATE_CONNECTING:
        PollConnecting(nowMs);
        break;
    case STATE_CALIBRATING:
        PollCalibrating(nowMs);
        break;
    case STATE_POLLING:
        PollInput(nowMs, nativeInput);
        break;
    }
#else
    (void)nowMs;
    (void)nativeInput;
#endif
}

void PortCppSuspend()
{
#ifdef __3DS__
    g_suspended = true;
    if (IsNew3dsCached() && !HasOpenHandles() && g_sharedMem == NULL)
        return;
    TeardownSession(STATE_IDLE, 0u, false);
#endif
}

void PortCppOnResumeFrame()
{
#ifdef __3DS__
    g_suspended = false;
    if (IsNew3dsCached())
        return;
    if (HasOpenHandles())
        TeardownSession(STATE_IDLE, 0u, false);
    g_backoffMs = 0u;
    g_state = STATE_IDLE;
#endif
}

void PortCppShutdown()
{
#ifdef __3DS__
    g_enabled = false;
    g_suspended = true;
    if (IsNew3dsCached() && !HasOpenHandles() && g_sharedMem == NULL)
        return;
    TeardownSession(STATE_IDLE, 0u, true);
#endif
}

bool PortCppIsConnected()
{
#ifdef __3DS__
    if (IsNew3dsCached())
        return false;
    return g_state == STATE_POLLING;
#else
    return false;
#endif
}
