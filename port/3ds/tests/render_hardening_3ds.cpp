#include "render_hardening_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

int failures;

#define CHECK(condition)                                                                \
    do {                                                                                \
        if (!(condition)) {                                                             \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                \
            failures++;                                                                 \
        }                                                                               \
    } while (0)

void TestCmdBufferHasRoom()
{
    CHECK(PortCmdBufferHasRoom(0, 10000, 4096, 1024));
    CHECK(PortCmdBufferHasRoom(4880, 10000, 4096, 1024));
    CHECK(!PortCmdBufferHasRoom(4881, 10000, 4096, 1024));
    // Reject out-of-range offsets and overflowing sums without wrapping.
    CHECK(!PortCmdBufferHasRoom(10001, 10000, 1, 0));
    CHECK(!PortCmdBufferHasRoom(9500, 10000, 1, 1024));
    CHECK(!PortCmdBufferHasRoom(0, 10000, 0xffffffffu, 1024));
}

void TestResolveTopClear()
{
    const uint32_t beginCol = 0x000000ffu;
    const uint32_t callerCol = 0x112233ffu;

    // After an offscreen pass opened the frame, a depth-only clear also clears colour.
    PortTopClearPlan p = PortResolveTopClear(true, false, true, callerCol, beginCol);
    CHECK(p.clearColor && p.clearDepth && p.color == beginCol);

    // After an offscreen pass, an explicit image+depth clear keeps the caller colour.
    p = PortResolveTopClear(true, true, true, callerCol, beginCol);
    CHECK(p.clearColor && p.clearDepth && p.color == callerCol);

    // Normal mid-frame depth-only clear preserves colour.
    p = PortResolveTopClear(false, false, true, callerCol, beginCol);
    CHECK(!p.clearColor && p.clearDepth);

    // Normal image-only clear preserves depth.
    p = PortResolveTopClear(false, true, false, callerCol, beginCol);
    CHECK(p.clearColor && !p.clearDepth && p.color == callerCol);
}

void TestStereoOutputReady()
{
    CHECK(PortStereoOutputReady(true, true, true, true));
    CHECK(!PortStereoOutputReady(true, true, true, false));
    CHECK(!PortStereoOutputReady(true, false, true, true));
    CHECK(!PortStereoOutputReady(true, true, false, true));
    CHECK(!PortStereoOutputReady(false, true, true, true));
}

struct WaitSim {
    int calls;
    int doneOnCall;
    int abortOnCall;
    int64_t lastTimeout;
};

bool FakeWaitStep(int64_t timeoutNs, void *user)
{
    WaitSim *sim = (WaitSim *)user;
    sim->calls++;
    sim->lastTimeout = timeoutNs;
    return sim->doneOnCall > 0 && sim->calls >= sim->doneOnCall;
}

bool FakeCanContinue(void *user)
{
    WaitSim *sim = (WaitSim *)user;
    return sim->abortOnCall <= 0 || sim->calls < sim->abortOnCall;
}

void TestWaitGpuQueueBounded()
{
    WaitSim sim = {0, 1, 0, 0};
    CHECK(PortWaitGpuQueueBounded(FakeWaitStep, FakeCanContinue, &sim, 5, 1000) == PORT_GPU_WAIT_DONE);
    CHECK(sim.calls == 1 && sim.lastTimeout == 1000);

    sim.calls = 0;
    sim.doneOnCall = 3;
    sim.abortOnCall = 0;
    CHECK(PortWaitGpuQueueBounded(FakeWaitStep, FakeCanContinue, &sim, 5, 1000) == PORT_GPU_WAIT_DONE);
    CHECK(sim.calls == 3);

    sim.calls = 0;
    sim.doneOnCall = 0;
    sim.abortOnCall = 2;
    CHECK(PortWaitGpuQueueBounded(FakeWaitStep, FakeCanContinue, &sim, 5, 1000) == PORT_GPU_WAIT_ABORTED);
    CHECK(sim.calls == 2);

    sim.calls = 0;
    sim.doneOnCall = 0;
    sim.abortOnCall = 0;
    CHECK(PortWaitGpuQueueBounded(FakeWaitStep, FakeCanContinue, &sim, 5, 1000) == PORT_GPU_WAIT_STALLED);
    CHECK(sim.calls == 5);
}

struct RtDrainLog {
    int count;
    int order[64];
    size_t totalBytes;
};

void RecordRtFree(void *target, void *colorVram, size_t rtBytes, void *user)
{
    RtDrainLog *log = (RtDrainLog *)user;
    if (log->count < 64)
        log->order[log->count] = (int)(uintptr_t)target;
    log->count++;
    log->totalBytes += rtBytes;
    CHECK(colorVram == target);
}

void TestRtDeleteQueue()
{
    PortRtDeleteQueue q;
    q.Init();
    CHECK(q.Count() == 0);
    // Push more than 32 targets to exercise the dynamic overflow list without dropping any.
    for (int i = 1; i <= 48; i++) {
        void *tag = (void *)(uintptr_t)i;
        CHECK(q.Push(tag, tag, (size_t)i * 1024u));
    }
    CHECK(q.Count() == 48);

    RtDrainLog log;
    memset(&log, 0, sizeof(log));
    q.Drain(RecordRtFree, &log);
    CHECK(q.Count() == 0);
    CHECK(log.count == 48);
    CHECK(log.totalBytes == (size_t)(48 * 49 / 2) * 1024u);
    for (int i = 0; i < 48; i++)
        CHECK(log.order[i] == i + 1);

    // Queue remains reusable after draining overflow entries.
    void *reuse = (void *)(uintptr_t)7;
    CHECK(q.Push(reuse, reuse, 2048));
    memset(&log, 0, sizeof(log));
    q.Drain(RecordRtFree, &log);
    CHECK(log.count == 1 && log.order[0] == 7 && log.totalBytes == 2048);
}

void TestFrameNoGpuState()
{
    PortFrameNoGpuState s;
    s.Reset();
    CHECK(s.Begin(true));
    CHECK(s.frameActive && s.c3dInFrame && !s.deferredNoGpu);

    // Losing GPU access before Show leaves citro3d's frame open until access returns.
    CHECK(!s.Show(false));
    CHECK(s.frameActive && s.c3dInFrame && s.deferredNoGpu);
    CHECK(!s.FinishDeferred(false));

    // Regaining GPU access closes the deferred frame before opening the next one.
    CHECK(s.Begin(true));
    CHECK(s.frameActive && s.c3dInFrame && !s.deferredNoGpu);
    CHECK(s.Show(true));
    CHECK(!s.frameActive && !s.c3dInFrame && !s.deferredNoGpu);
}

void TestConvertRwImageToBgra()
{
    // 32-bit RGBA input with row stride padding converts red (255,0,0,128) to BGRA (0,0,255,128).
    const uint8_t src32[2 * 12] = {
        255, 0, 0, 128,   0, 255, 0, 64,   99, 99, 99, 99,
        0, 0, 255, 255,   10, 20, 30, 40,  88, 88, 88, 88,
    };
    uint8_t dst[2 * 2 * 4];
    memset(dst, 0xaa, sizeof(dst));
    CHECK(PortConvertRwImageToBgra(src32, 2, 2, 12, 32, NULL, dst));
    CHECK(dst[0] == 0 && dst[1] == 0 && dst[2] == 255 && dst[3] == 128);
    CHECK(dst[4] == 0 && dst[5] == 255 && dst[6] == 0 && dst[7] == 64);
    CHECK(dst[8] == 255 && dst[9] == 0 && dst[10] == 0 && dst[11] == 255);
    CHECK(dst[12] == 30 && dst[13] == 20 && dst[14] == 10 && dst[15] == 40);

    // 24-bit RGB input swaps red and blue and fills alpha with 255.
    const uint8_t src24[8] = {255, 16, 32, 0, 128, 255, 77, 77};
    memset(dst, 0xaa, sizeof(dst));
    CHECK(PortConvertRwImageToBgra(src24, 2, 1, 8, 24, NULL, dst));
    CHECK(dst[0] == 32 && dst[1] == 16 && dst[2] == 255 && dst[3] == 255);
    CHECK(dst[4] == 255 && dst[5] == 128 && dst[6] == 0 && dst[7] == 255);

    // 8-bit and 4-bit palettised inputs map RGBA palette entries into BGRA.
    const uint8_t pal[4 * 4] = {
        255, 0, 0, 200,
        0, 0, 255, 100,
        12, 34, 56, 78,
        0, 0, 0, 0,
    };
    const uint8_t src8[2] = {0, 1};
    CHECK(PortConvertRwImageToBgra(src8, 2, 1, 2, 8, pal, dst));
    CHECK(dst[0] == 0 && dst[1] == 0 && dst[2] == 255 && dst[3] == 200);
    CHECK(dst[4] == 255 && dst[5] == 0 && dst[6] == 0 && dst[7] == 100);

    const uint8_t src4[1] = {0x20};
    CHECK(PortConvertRwImageToBgra(src4, 2, 1, 1, 4, pal, dst));
    CHECK(dst[0] == 0 && dst[1] == 0 && dst[2] == 255 && dst[3] == 200);
    CHECK(dst[4] == 56 && dst[5] == 34 && dst[6] == 12 && dst[7] == 78);

    // Invalid depth or missing palette fails cleanly.
    CHECK(!PortConvertRwImageToBgra(src8, 2, 1, 2, 8, NULL, dst));
    CHECK(!PortConvertRwImageToBgra(src8, 2, 1, 2, 16, pal, dst));
}

bool DemoteSucceed(void *user)
{
    int *calls = (int *)user;
    (*calls)++;
    return true;
}

bool DemoteFail(void *user)
{
    int *calls = (int *)user;
    (*calls)++;
    return false;
}

void TestRasterLockPrepare()
{
    bool demoted = false;
    bool etcRejected = false;
    int calls = 0;

    // Degraded unallocated raster still opens a zeroed lock buffer.
    CHECK(PortRasterLockPrepare(false, PORT_LOCK_FMT_UNSUPPORTED, false, false, false, NULL, NULL, &demoted,
                                &etcRejected));
    CHECK(!demoted && !etcRejected);

    // Linear RGBA8/RGB565/RGBA4 succeeds without demotion.
    CHECK(PortRasterLockPrepare(true, PORT_LOCK_FMT_RGBA_OR_RGB16, false, false, false, DemoteFail, &calls, &demoted,
                                &etcRejected));
    CHECK(calls == 0 && !demoted && !etcRejected);

    // Compressed ETC formats fail with etcRejected set.
    CHECK(!PortRasterLockPrepare(true, PORT_LOCK_FMT_ETC, false, false, false, NULL, NULL, &demoted, &etcRejected));
    CHECK(etcRejected);

    // Unsupported formats such as GPU_A8 and camera-copy rasters fail cleanly.
    CHECK(!PortRasterLockPrepare(true, PORT_LOCK_FMT_UNSUPPORTED, false, false, false, NULL, NULL, &demoted,
                                 &etcRejected));
    CHECK(!etcRejected);
    CHECK(!PortRasterLockPrepare(true, PORT_LOCK_FMT_RGBA_OR_RGB16, false, false, true, NULL, NULL, &demoted,
                                 &etcRejected));

    // VRAM game textures succeed only when demotion succeeds.
    calls = 0;
    CHECK(!PortRasterLockPrepare(true, PORT_LOCK_FMT_RGBA_OR_RGB16, true, true, false, DemoteFail, &calls, &demoted,
                                 &etcRejected));
    CHECK(calls == 1 && !demoted);

    calls = 0;
    CHECK(PortRasterLockPrepare(true, PORT_LOCK_FMT_RGBA_OR_RGB16, true, true, false, DemoteSucceed, &calls, &demoted,
                                &etcRejected));
    CHECK(calls == 1 && demoted);

    // Non-game VRAM textures (such as offscreen targets) cannot be demoted or locked.
    CHECK(!PortRasterLockPrepare(true, PORT_LOCK_FMT_RGBA_OR_RGB16, true, false, false, DemoteSucceed, &calls, &demoted,
                                 &etcRejected));
}

struct FakeRaster {
    FakeRaster *parent;
};

void TestForgetRasterSlot()
{
    FakeRaster root = {NULL};
    FakeRaster child = {&root};
    FakeRaster other = {NULL};
    FakeRaster cyclic = {NULL};
    cyclic.parent = &cyclic;

    FakeRaster *slot = &root;
    CHECK(PortForgetRasterSlot(&slot, &root));
    CHECK(slot == NULL);

    slot = &child;
    CHECK(PortForgetRasterSlot(&slot, &root));
    CHECK(slot == NULL);

    slot = &other;
    CHECK(!PortForgetRasterSlot(&slot, &root));
    CHECK(slot == &other);

    slot = &cyclic;
    CHECK(!PortForgetRasterSlot(&slot, &root));
    CHECK(slot == &cyclic);
}

}  // namespace

int main()
{
    TestCmdBufferHasRoom();
    TestResolveTopClear();
    TestStereoOutputReady();
    TestWaitGpuQueueBounded();
    TestRtDeleteQueue();
    TestFrameNoGpuState();
    TestConvertRwImageToBgra();
    TestRasterLockPrepare();
    TestForgetRasterSlot();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("render_hardening_3ds: all checks passed\n");
    return 0;
}
