// Host unit tests for ARM11 clock probe classification and top-screen diagnostic HUD formatting.
#include "cpu_clock_3ds.h"
#include "diag_hud_3ds.h"

#include <math.h>
#include <stdio.h>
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

bool IsStandardFontSafe(const char *text)
{
    for (const char *p = text; *p; p++) {
        const char c = *p;
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '(' ||
                        c == ')' || c == '?' || c == ':';
        if (!ok)
            return false;
    }
    return true;
}

PortDiagHudSnapshot MakeSnapshot(float fps, float frameMs, bool cpuOld, uint32_t measured, uint32_t classified,
                                 PortCpuClockStatus status, bool coreOld, unsigned int ramMib,
                                 unsigned int grantedKib)
{
    PortDiagHudSnapshot s;
    s.fps = fps;
    s.frameMs = frameMs;
    s.cpuOldMode = cpuOld;
    s.measuredMhz = measured;
    s.classifiedMhz = classified;
    s.clockStatus = status;
    s.coreOldMode = coreOld;
    s.ramLimitMib = ramMib;
    s.grantedKib = grantedKib;
    return s;
}

void TestClockMeasure()
{
    // 384 iterations * 32 cycles/iter = 12288 cycles timed in 268.111856 MHz ticks.
    CHECK(PortCpuClockMeasureMhz(12288u, 12288ULL) == 268u);
    // Unfolded branch loop (33 cycles/iter) yields ~260 MHz at 268 MHz clock.
    CHECK(PortCpuClockMeasureMhz(12288u, 12672ULL) == 260u);
    // LGR1 (2x) and LGR2 (3x) clock ratios.
    CHECK(PortCpuClockMeasureMhz(12288u, 6144ULL) == 536u);
    CHECK(PortCpuClockMeasureMhz(12288u, 4096ULL) == 804u);
    CHECK(PortCpuClockMeasureMhz(12288u, 4224ULL) == 780u);
    // Zero cycles or zero ticks return zero without dividing by zero.
    CHECK(PortCpuClockMeasureMhz(0u, 12288ULL) == 0u);
    CHECK(PortCpuClockMeasureMhz(12288u, 0ULL) == 0u);
    CHECK(PortCpuClockMeasureMhz(0u, 0ULL) == 0u);
    // Extreme inputs saturate safely without overflowing 64-bit intermediate products.
    CHECK(PortCpuClockMeasureMhz(0xFFFFFFFFu, 1ULL) == 0xFFFFFFFFu);
}

void TestClockClassify()
{
    // CTR 268 MHz band: [180, 380].
    CHECK(PortCpuClockClassifyMhz(0u) == 0u);
    CHECK(PortCpuClockClassifyMhz(179u) == 0u);
    CHECK(PortCpuClockClassifyMhz(180u) == 268u);
    CHECK(PortCpuClockClassifyMhz(260u) == 268u);
    CHECK(PortCpuClockClassifyMhz(268u) == 268u);
    CHECK(PortCpuClockClassifyMhz(380u) == 268u);
    CHECK(PortCpuClockClassifyMhz(381u) == 0u);

    // LGR1 536 MHz band: [430, 630].
    CHECK(PortCpuClockClassifyMhz(429u) == 0u);
    CHECK(PortCpuClockClassifyMhz(430u) == 536u);
    CHECK(PortCpuClockClassifyMhz(536u) == 536u);
    CHECK(PortCpuClockClassifyMhz(630u) == 536u);
    CHECK(PortCpuClockClassifyMhz(631u) == 0u);

    // LGR2 804 MHz band: [650, 980].
    CHECK(PortCpuClockClassifyMhz(649u) == 0u);
    CHECK(PortCpuClockClassifyMhz(650u) == 804u);
    CHECK(PortCpuClockClassifyMhz(780u) == 804u);
    CHECK(PortCpuClockClassifyMhz(804u) == 804u);
    CHECK(PortCpuClockClassifyMhz(980u) == 804u);
    CHECK(PortCpuClockClassifyMhz(981u) == 0u);
    CHECK(PortCpuClockClassifyMhz(50000u) == 0u);
    CHECK(PortCpuClockClassifyMhz(0xFFFFFFFFu) == 0u);
}

void TestClockEvaluateAndGetters()
{
    // Verified Old 3DS 268 MHz mode.
    PortCpuClockProbe probe = PortCpuClockEvaluate(12288u, 12288ULL, true, true);
    CHECK(probe.measuredMhz == 268u);
    CHECK(probe.classifiedMhz == 268u);
    CHECK(probe.status == PORT_CPU_CLOCK_VERIFIED);

    // Verified New 3DS 804 MHz mode.
    probe = PortCpuClockEvaluate(12288u, 4096ULL, false, true);
    CHECK(probe.measuredMhz == 804u);
    CHECK(probe.classifiedMhz == 804u);
    CHECK(probe.status == PORT_CPU_CLOCK_VERIFIED);

    // Mismatch: requested Old 268 MHz, physically still running at 804 MHz.
    probe = PortCpuClockEvaluate(12288u, 4096ULL, true, true);
    CHECK(probe.measuredMhz == 804u);
    CHECK(probe.classifiedMhz == 804u);
    CHECK(probe.status == PORT_CPU_CLOCK_MISMATCH);

    // Mismatch: requested New 804 MHz, measured 268 MHz (boost failed or 1:1 emulator ticks).
    probe = PortCpuClockEvaluate(12288u, 12288ULL, false, true);
    CHECK(probe.measuredMhz == 268u);
    CHECK(probe.classifiedMhz == 268u);
    CHECK(probe.status == PORT_CPU_CLOCK_MISMATCH);

    // Unverified: PTM service call failed even if ticks happened to land in the band.
    probe = PortCpuClockEvaluate(12288u, 12288ULL, true, false);
    CHECK(probe.classifiedMhz == 268u);
    CHECK(probe.status == PORT_CPU_CLOCK_UNVERIFIED);

    // Unverified: zero ticks or non-3DS emulator tick ratio.
    probe = PortCpuClockEvaluate(12288u, 0ULL, true, true);
    CHECK(probe.measuredMhz == 0u && probe.classifiedMhz == 0u && probe.status == PORT_CPU_CLOCK_UNVERIFIED);
    probe = PortCpuClockEvaluate(12288u, 10ULL, false, true);
    CHECK(probe.classifiedMhz == 0u && probe.status == PORT_CPU_CLOCK_UNVERIFIED);

    // Host runtime getters report requested mode with zero verified MHz.
    PortCpuClockApply(true);
    CHECK(PortCpuClockIsOldMode());
    CHECK(PortCpuClockVerifiedMhz() == 0u);
    CHECK(PortCpuClockMeasuredMhz() == 0u);
    CHECK(PortCpuClockClassifiedMhz() == 0u);
    CHECK(PortCpuClockGetStatus() == PORT_CPU_CLOCK_UNVERIFIED);
    CHECK(!PortCpuClockIsNew3dsHardware());

    PortCpuClockApply(false);
    CHECK(!PortCpuClockIsOldMode());
    CHECK(PortCpuClockVerifiedMhz() == 0u);
    CHECK(PortCpuClockGetStatus() == PORT_CPU_CLOCK_UNVERIFIED);

    // Log detail formatting reports verified, mismatch, and unverified cleanly.
    PortCpuClockInfo info;
    memset(&info, 0, sizeof(info));
    info.oldMode = true;
    info.new3dsKnown = true;
    info.isNew3ds = true;
    info.ptmApplied = true;
    info.probe = PortCpuClockEvaluate(12288u, 12288ULL, true, true);
    char detail[192];
    PortCpuClockFormatDetail(info, detail, sizeof(detail));
    CHECK(strcmp(detail, "mode=old hw=new3ds ptmInit=0x00000000 ptmCpu=0x00000000 cycles=12288 ticks=12288 "
                         "mhz=268 class=268 status=verified") == 0);
    PortCpuClockFormatDetail(info, NULL, 16u);
    PortCpuClockFormatDetail(info, detail, 0u);
}

void TestHudFormatting()
{
    char text[64];

    // Old 3DS verified 268M / Old cores / 80M ceiling.
    PortDiagHudFormat(MakeSnapshot(30.0f, 33.3f, true, 268u, 268u, PORT_CPU_CLOCK_VERIFIED, true, 80u, 69632u), text,
                      sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 33.3MS OLD 268M O 80M") == 0);
    CHECK(IsStandardFontSafe(text));
    CHECK(strlen(text) <= 36u);

    // Old 3DS verified 268M / Old cores / 96M ceiling.
    PortDiagHudFormat(MakeSnapshot(24.8f, 40.2f, true, 265u, 268u, PORT_CPU_CLOCK_VERIFIED, true, 96u, 86016u), text,
                      sizeof(text));
    CHECK(strcmp(text, "24.8 FPS 40.2MS OLD 268M O 96M") == 0);
    CHECK(IsStandardFontSafe(text));

    // New 3DS verified 804M / New cores / 124M ceiling.
    PortDiagHudFormat(MakeSnapshot(30.0f, 18.4f, false, 803u, 804u, PORT_CPU_CLOCK_VERIFIED, false, 124u, 117664u),
                      text, sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 18.4MS NEW 804M N 124M") == 0);
    CHECK(IsStandardFontSafe(text));
    CHECK(strlen(text) <= 36u);

    // Mixed Old CPU with New cores and 124M ceiling.
    PortDiagHudFormat(MakeSnapshot(28.5f, 35.1f, true, 268u, 268u, PORT_CPU_CLOCK_VERIFIED, false, 124u, 117664u), text,
                      sizeof(text));
    CHECK(strcmp(text, "28.5 FPS 35.1MS OLD 268M N 124M") == 0);
    CHECK(IsStandardFontSafe(text));

    // Unverified/emulator fallback uses nominal clock plus (?).
    PortDiagHudFormat(MakeSnapshot(30.0f, 33.3f, true, 0u, 0u, PORT_CPU_CLOCK_UNVERIFIED, true, 80u, 69632u), text,
                      sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 33.3MS OLD 268M(?) O 80M") == 0);
    CHECK(IsStandardFontSafe(text));
    CHECK(strlen(text) <= 36u);

    PortDiagHudFormat(MakeSnapshot(30.0f, 18.4f, false, 0u, 0u, PORT_CPU_CLOCK_UNVERIFIED, false, 124u, 117664u), text,
                      sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 18.4MS NEW 804M(?) N 124M") == 0);
    CHECK(IsStandardFontSafe(text));
    CHECK(strlen(text) <= 36u);

    // Mismatch displays actual classified clock plus (?) to flag failed switch or 1:1 emulator ticks.
    PortDiagHudFormat(MakeSnapshot(30.0f, 18.4f, true, 804u, 804u, PORT_CPU_CLOCK_MISMATCH, true, 80u, 69632u), text,
                      sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 18.4MS OLD 804M(?) O 80M") == 0);
    CHECK(IsStandardFontSafe(text));

    PortDiagHudFormat(MakeSnapshot(30.0f, 33.3f, false, 268u, 268u, PORT_CPU_CLOCK_MISMATCH, false, 124u, 117664u),
                      text, sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 33.3MS NEW 268M(?) N 124M") == 0);
    CHECK(IsStandardFontSafe(text));

    // RAM limit fallback uses rounded granted KiB when limit is unknown, or ?M when both are zero.
    PortDiagHudFormat(MakeSnapshot(30.0f, 20.0f, false, 804u, 804u, PORT_CPU_CLOCK_VERIFIED, false, 0u, 80u * 1024u),
                      text, sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 20.0MS NEW 804M N 80M") == 0);

    PortDiagHudFormat(MakeSnapshot(30.0f, 20.0f, true, 0u, 0u, PORT_CPU_CLOCK_UNVERIFIED, true, 0u, 0u), text,
                      sizeof(text));
    CHECK(strcmp(text, "30.0 FPS 20.0MS OLD 268M(?) O ?M") == 0);
    CHECK(IsStandardFontSafe(text));

    // Negative, NaN, and oversized FPS or frame-time values clamp cleanly.
    const float nanVal = 0.0f / 0.0f;
    PortDiagHudFormat(MakeSnapshot(nanVal, -12.5f, true, 268u, 268u, PORT_CPU_CLOCK_VERIFIED, true, 80u, 0u), text,
                      sizeof(text));
    CHECK(strcmp(text, "0.0 FPS 0.0MS OLD 268M O 80M") == 0);

    PortDiagHudFormat(MakeSnapshot(2500.0f, 9999.0f, false, 804u, 804u, PORT_CPU_CLOCK_VERIFIED, false, 124u, 0u), text,
                      sizeof(text));
    CHECK(strcmp(text, "999.9 FPS 999.9MS NEW 804M N 124M") == 0);
    CHECK(IsStandardFontSafe(text));

    // Live helper on host safely formats unverified fallback.
    PortCpuClockApply(true);
    PortDiagHudFormatLive(29.5f, 33.9f, text, sizeof(text));
    CHECK(strcmp(text, "29.5 FPS 33.9MS OLD 268M(?) N ?M") == 0);
}

void TestTruncationSafety()
{
    const PortDiagHudSnapshot snap =
        MakeSnapshot(30.0f, 33.3f, true, 268u, 268u, PORT_CPU_CLOCK_VERIFIED, true, 80u, 69632u);

    // Null or zero-sized output buffers never write or crash.
    PortDiagHudFormat(snap, NULL, 64u);
    char untouched[8];
    memset(untouched, 0x5A, sizeof(untouched));
    PortDiagHudFormat(snap, untouched, 0u);
    for (size_t i = 0; i < sizeof(untouched); i++)
        CHECK(untouched[i] == 0x5A);

    // Small buffers always NUL-terminate and leave trailing guard bytes untouched.
    static const size_t sizes[] = {1u, 2u, 8u, 16u, 30u, 31u, 64u};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        const size_t limit = sizes[i];
        char guarded[80];
        memset(guarded, 0x5A, sizeof(guarded));
        PortDiagHudFormat(snap, guarded, limit);
        CHECK(strlen(guarded) < limit);
        CHECK(guarded[limit - 1u] == '\0' || strlen(guarded) < limit - 1u);
        for (size_t j = limit; j < sizeof(guarded); j++)
            CHECK(guarded[j] == 0x5A);
    }
}

}  // namespace

int main()
{
    TestClockMeasure();
    TestClockClassify();
    TestClockEvaluateAndGetters();
    TestHudFormatting();
    TestTruncationSafety();
    if (failures) {
        printf("FAIL %d\n", failures);
        return 1;
    }
    printf("PASS diag_hud_3ds\n");
    return 0;
}
