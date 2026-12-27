// Host unit tests for direct kernel data-cache flush routing and fallback latching.
#include <3ds.h>

#include "cache_flush_3ds.h"

#include <stdint.h>
#include <stdio.h>

namespace {

int failures;
bool fakeHomebrew;
Result fakeSvcResult;
unsigned int svcCalls;
unsigned int gspCalls;
unsigned int dspCalls;
Handle lastSvcHandle;
u32 lastSvcSize;
u32 lastGspSize;
u32 lastDspSize;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void Reset(bool homebrew, Result svcResult)
{
    fakeHomebrew = homebrew;
    fakeSvcResult = svcResult;
    svcCalls = gspCalls = dspCalls = 0;
    lastSvcHandle = 0;
    lastSvcSize = lastGspSize = lastDspSize = 0;
    PortFlushResetHost();
}

void TestCiaDirectAndModeSwitch()
{
    unsigned char buf[256];
    Reset(false, 0);
    CHECK(PortFlushGetMode() == PORT_FLUSH_DIRECT);
    CHECK(PortFlushDirectActive());

    // Default CIA mode flushes via SVC 0x54 for both GPU and DSP buffers.
    PortFlushDataCache(buf, 128, false);
    CHECK(svcCalls == 1 && gspCalls == 0 && dspCalls == 0);
    CHECK(lastSvcHandle == CUR_PROCESS_HANDLE && lastSvcSize == 128);

    PortFlushDataCache(buf, 64, true);
    CHECK(svcCalls == 2 && gspCalls == 0 && dspCalls == 0);
    CHECK(lastSvcSize == 64);

    // Null or zero-byte requests issue no flush calls.
    PortFlushDataCache(NULL, 64, false);
    PortFlushDataCache(buf, 0, true);
    CHECK(svcCalls == 2 && gspCalls == 0 && dspCalls == 0);

    // Switching to service mode routes GPU to GSP and audio to DSP.
    PortFlushSetMode(PORT_FLUSH_SERVICE);
    CHECK(PortFlushGetMode() == PORT_FLUSH_SERVICE);
    CHECK(!PortFlushDirectActive());

    PortFlushDataCache(buf, 96, false);
    CHECK(svcCalls == 2 && gspCalls == 1 && dspCalls == 0 && lastGspSize == 96);

    PortFlushDataCache(buf, 48, true);
    CHECK(svcCalls == 2 && gspCalls == 1 && dspCalls == 1 && lastDspSize == 48);

    // Switching back to direct mode restores SVC calls when unlatched.
    PortFlushSetMode(PORT_FLUSH_DIRECT);
    CHECK(PortFlushDirectActive());
    PortFlushDataCache(buf, 32, false);
    CHECK(svcCalls == 3 && gspCalls == 1 && dspCalls == 1 && lastSvcSize == 32);
}

void TestHomebrewNeverCallsSvc()
{
    unsigned char buf[128];
    Reset(true, 0);
    CHECK(!PortFlushDirectActive());

    PortFlushDataCache(buf, 80, false);
    CHECK(svcCalls == 0 && gspCalls == 1 && dspCalls == 0 && lastGspSize == 80);

    PortFlushDataCache(buf, 40, true);
    CHECK(svcCalls == 0 && gspCalls == 1 && dspCalls == 1 && lastDspSize == 40);

    // Even explicit direct mode selection stays on service IPC under 3DSX.
    PortFlushSetMode(PORT_FLUSH_DIRECT);
    CHECK(!PortFlushDirectActive());
    PortFlushDataCache(buf, 16, false);
    CHECK(svcCalls == 0 && gspCalls == 2);
}

void TestFailedSvcLatchesFallbackPermanently()
{
    unsigned char buf[128];
    Reset(false, (Result)0xd8e007f5);
    CHECK(PortFlushDirectActive());

    // First failed SVC call immediately falls back to GSP and latches permanently.
    PortFlushDataCache(buf, 100, false);
    CHECK(svcCalls == 1 && gspCalls == 1 && dspCalls == 0 && lastGspSize == 100);
    CHECK(!PortFlushDirectActive());

    // Subsequent calls skip SVC even if the kernel would later return success.
    fakeSvcResult = 0;
    PortFlushDataCache(buf, 50, true);
    CHECK(svcCalls == 1 && gspCalls == 1 && dspCalls == 1 && lastDspSize == 50);

    // Re-requesting direct mode cannot clear the permanent failure latch.
    PortFlushSetMode(PORT_FLUSH_DIRECT);
    CHECK(!PortFlushDirectActive());
    PortFlushDataCache(buf, 24, false);
    CHECK(svcCalls == 1 && gspCalls == 2 && lastGspSize == 24);
}

}  // namespace

extern "C" {
bool envIsHomebrew(void)
{
    return fakeHomebrew;
}
Result svcFlushProcessDataCache(Handle process, u32, u32 size)
{
    svcCalls++;
    lastSvcHandle = process;
    lastSvcSize = size;
    return fakeSvcResult;
}
Result GSPGPU_FlushDataCache(const void *, u32 size)
{
    gspCalls++;
    lastGspSize = size;
    return 0;
}
Result DSP_FlushDataCache(const void *, u32 size)
{
    dspCalls++;
    lastDspSize = size;
    return 0;
}
}

int main()
{
    TestCiaDirectAndModeSwitch();
    TestHomebrewNeverCallsSvc();
    TestFailedSvcLatchesFallbackPermanently();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("cache_flush_3ds: all checks passed\n");
    return 0;
}
