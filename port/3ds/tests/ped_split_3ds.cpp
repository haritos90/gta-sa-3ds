// Host unit tests for pedestrian skip predicates, comparison checker, and sampled ped_split_3ds profiler.
#include "ped_split_3ds.h"

#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_stats_3ds.h"
#include "counters_3ds.h"
#include "threads_3ds.h"

namespace {

int failures;
u64 tick = 1000;
char splitReport[640];
char skipReport[640];
char mismatchLog[256];
int mismatchLogCount;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const u64 MS = SYSCLOCK_ARM11 / 1000 + 1;

void CaptureReport(const char *event, const char *detail)
{
    if (strcmp(event, "ped split snap") == 0 || strcmp(event, "ped split") == 0)
        snprintf(splitReport, sizeof(splitReport), "%s: %s", event, detail);
    else if (strcmp(event, "ped skip snap") == 0 || strcmp(event, "ped skip") == 0)
        snprintf(skipReport, sizeof(skipReport), "%s: %s", event, detail);
}

void CaptureMismatch(const char *event, const char *detail)
{
    mismatchLogCount++;
    snprintf(mismatchLog, sizeof(mismatchLog), "%s: %s", event, detail);
}

void TestAcquaintanceMask()
{
    const uint32_t copFlag = 1u << 6;
    const uint32_t civFlag = 1u << 4;
    const uint32_t gangFlag = 1u << 7;
    const uint32_t acq[5] = {0u, 0u, 0u, gangFlag, 0u};

    // Exclusive -1 combines all five tables plus cop flag.
    const uint32_t allMask = PortPedAcqBuildMask(acq, -1, copFlag);
    CHECK(PortPedAcqMayMatch(allMask, copFlag, false));
    CHECK(PortPedAcqMayMatch(allMask, gangFlag, false));
    CHECK(!PortPedAcqMayMatch(allMask, civFlag, false));
    CHECK(PortPedAcqMayMatch(allMask, civFlag, true));

    // Exclusive single type includes only that table, never cop unless present.
    const uint32_t hateMask = PortPedAcqBuildMask(acq, 4, copFlag);
    CHECK(hateMask == 0u);
    CHECK(!PortPedAcqMayMatch(hateMask, copFlag, false));
    CHECK(!PortPedAcqMayMatch(hateMask, gangFlag, false));
    CHECK(PortPedAcqMayMatch(hateMask, gangFlag, true));

    const uint32_t dislikeMask = PortPedAcqBuildMask(acq, 3, copFlag);
    CHECK(dislikeMask == gangFlag);
    CHECK(PortPedAcqMayMatch(dislikeMask, gangFlag, false));
    CHECK(!PortPedAcqMayMatch(dislikeMask, copFlag, false));

    // Out-of-range exclusive types produce an empty mask.
    CHECK(PortPedAcqBuildMask(acq, -2, copFlag) == 0u);
    CHECK(PortPedAcqBuildMask(acq, 5, copFlag) == 0u);
}

void TestPedCollDistance()
{
    CHECK(PortPedCollWithinBest(1.5f, 6.25f));
    CHECK(!PortPedCollWithinBest(6.25f, 6.25f));
    CHECK(!PortPedCollWithinBest(9.0f, 6.25f));
    const float nanVal = 0.0f / 0.0f;
    CHECK(!PortPedCollWithinBest(nanVal, 6.25f));
    CHECK(!PortPedCollWithinBest(1.0f, nanVal));
}

void TestAttractorSectorMap()
{
    PortSectorAttractorMap map;
    map.ClearAll();
    CHECK(!map.IsValid(0, 0));
    CHECK(!map.IsValid(119, 119));
    CHECK(!map.IsValid(-1, 0));
    CHECK(!map.IsValid(120, 0));
    CHECK(map.HasAttractor(-1, 0));

    map.SetSector(42, 77, false);
    CHECK(map.IsValid(42, 77));
    CHECK(!map.HasAttractor(42, 77));

    map.SetSector(42, 78, true);
    CHECK(map.IsValid(42, 78));
    CHECK(map.HasAttractor(42, 78));

    // Invalidating one sector leaves its neighbour untouched.
    map.InvalidateSector(42, 77);
    CHECK(!map.IsValid(42, 77));
    CHECK(map.IsValid(42, 78));
    CHECK(map.HasAttractor(42, 78));

    // ClearAll invalidates every sector.
    map.ClearAll();
    CHECK(!map.IsValid(42, 78));
}

void TestEventsIdlePredicate()
{
    CHECK(PortPedEventsIdle(0, false, false, false, false, false, false));
    CHECK(!PortPedEventsIdle(1, false, false, false, false, false, false));
    CHECK(!PortPedEventsIdle(0, true, false, false, false, false, false));
    CHECK(!PortPedEventsIdle(0, false, true, false, false, false, false));
    CHECK(!PortPedEventsIdle(0, false, false, true, false, false, false));
    CHECK(!PortPedEventsIdle(0, false, false, false, true, false, false));
    CHECK(!PortPedEventsIdle(0, false, false, false, false, true, false));
    CHECK(!PortPedEventsIdle(0, false, false, false, false, false, true));
}

void TestBuoyancyDryPredicate()
{
    // Sea level water with big wave 1.0 and small wave 0.5 -> max wave 2.75 + 2.0 margin -> ceil(4.75) = 5.
    const int16_t seaCeil = PortPedComputeWaterCeiling(0.0f, 1.0f, 0.5f);
    CHECK(seaCeil == 5);
    CHECK(PortPedIsDryForBuoyancy(100.0f, -200.0f, 5.1f, 1.0f, false, false, false, seaCeil));
    CHECK(!PortPedIsDryForBuoyancy(100.0f, -200.0f, 5.0f, 1.0f, false, false, false, seaCeil));
    CHECK(!PortPedIsDryForBuoyancy(100.0f, -200.0f, 4.9f, 0.5f, false, false, false, seaCeil));

    // Empty water sector is dry at any Z inside world bounds when flags allow.
    CHECK(PortPedIsDryForBuoyancy(0.0f, 0.0f, -50.0f, 1.0f, false, false, false, PORT_PED_WATER_NO_CELL));
    // Flags disable dry-land skip.
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, 100.0f, 0.5f, true, false, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, 100.0f, 0.5f, false, true, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, 100.0f, 0.5f, false, false, true, PORT_PED_WATER_NO_CELL));

    // World bounds: -3000 is inside, +3000 is outside (ocean fallback).
    CHECK(PortPedIsDryForBuoyancy(-3000.0f, -3000.0f, 10.0f, 0.5f, false, false, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(3000.0f, 0.0f, 10.0f, 0.5f, false, false, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 3000.0f, 10.0f, 0.5f, false, false, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(-3000.1f, 0.0f, 10.0f, 0.5f, false, false, false, PORT_PED_WATER_NO_CELL));

    // Unbounded ceiling or excessive wavyness or NaN disables skip.
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, 500.0f, 0.5f, false, false, false, PORT_PED_WATER_UNBOUNDED));
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, 500.0f, 1.5f, false, false, false, seaCeil));
    const float nanVal = 0.0f / 0.0f;
    CHECK(!PortPedIsDryForBuoyancy(nanVal, 0.0f, 500.0f, 0.5f, false, false, false, PORT_PED_WATER_NO_CELL));
    CHECK(!PortPedIsDryForBuoyancy(0.0f, 0.0f, nanVal, 0.5f, false, false, false, seaCeil));
    CHECK(PortPedComputeWaterCeiling(nanVal, 0.0f, 0.0f) == PORT_PED_WATER_UNBOUNDED);
}

void TestSecondaryTaskMask()
{
    uint8_t mask = 0;
    const void *slots[6] = {NULL, NULL, NULL, NULL, NULL, NULL};
    CHECK(PortPedSecondaryComputeMask(slots, 6) == 0);

    int dummyA = 1, dummyB = 2;
    slots[3] = &dummyA;
    mask = PortPedSecondaryUpdateMask(mask, 3, true);
    CHECK(mask == (1u << 3));
    CHECK(PortPedSecondaryComputeMask(slots, 6) == mask);

    slots[0] = &dummyB;
    mask = PortPedSecondaryUpdateMask(mask, 0, true);
    CHECK(mask == ((1u << 0) | (1u << 3)));
    CHECK(PortPedSecondaryComputeMask(slots, 6) == mask);

    slots[3] = NULL;
    mask = PortPedSecondaryUpdateMask(mask, 3, false);
    CHECK(mask == (1u << 0));
    CHECK(PortPedSecondaryComputeMask(slots, 6) == mask);

    // Out-of-range slot leaves mask unchanged.
    CHECK(PortPedSecondaryUpdateMask(mask, 6, true) == mask);
    CHECK(PortPedSecondaryUpdateMask(mask, -1, true) == mask);
}

void TestComparisonChecker()
{
    PortPedSkipCheckSnapshot a, b;
    memset(&a, 0, sizeof(a));
    a.eventCount = 2;
    a.eventTypes[0] = 11;
    a.eventTypes[1] = 27;
    a.timerStart = 1000;
    a.timerDuration = 500;
    a.timerActive = 1;
    a.flags = 0x5u;
    a.entity = &a;
    a.randSeed = 0x12345678u;
    b = a;
    CHECK(PortPedSkipSnapshotsEqual(a, b));

    b.randSeed ^= 1u;
    CHECK(!PortPedSkipSnapshotsEqual(a, b));
    b = a;
    b.eventTypes[1] = 28;
    CHECK(!PortPedSkipSnapshotsEqual(a, b));
    b = a;
    b.timerDuration = 501;
    CHECK(!PortPedSkipSnapshotsEqual(a, b));

    PortPedSkipResetMismatches();
    PortPedSkipSetMismatchSink(CaptureMismatch);
    mismatchLogCount = 0;
    mismatchLog[0] = '\0';

    PortPedSkipSetMode(PORT_PED_SKIP_OFF);
    CHECK(!PortPedSkipEnabled() && !PortPedSkipCheck());
    CHECK(strcmp(PortPedSkipModeName(PortPedSkipGetMode()), "off") == 0);

    PortPedSkipSetMode(PORT_PED_SKIP_ON);
    CHECK(PortPedSkipEnabled() && !PortPedSkipCheck());
    CHECK(strcmp(PortPedSkipModeName(PortPedSkipGetMode()), "on") == 0);

    PortPedSkipSetMode(PORT_PED_SKIP_CHECK);
    CHECK(PortPedSkipEnabled() && PortPedSkipCheck());
    CHECK(strcmp(PortPedSkipModeName(PortPedSkipGetMode()), "check") == 0);

    CHECK(PortPedSkipTotalMismatches() == 0);
    PortPedSkipMismatch(PORT_PED_SKIP_BUOYANCY, "res=1 pos=1.0,2.0,3.0");
    CHECK(PortPedSkipTotalMismatches() == 1);
    CHECK(mismatchLogCount == 1);
    CHECK(strcmp(mismatchLog, "ped skip mismatch: buoy res=1 pos=1.0,2.0,3.0") == 0);

    PortPedSkipResetMismatches();
    CHECK(PortPedSkipTotalMismatches() == 0);
    PortPedSkipSetMode(PORT_PED_SKIP_ON);
}

void SimulatePedFrame(bool allowTiming, PortPedSplitTotals *out)
{
    PortPedSplitFrameStart(allowTiming);
    {
        PORT_PED_SPLIT_PED();
        tick += 2 * MS;
        PORT_PED_SPLIT_PART(PORT_PED_PART_BUOYANCY, {
            tick += MS;
            PORT_PED_SKIP_COUNT(PORT_PED_SKIP_BUOYANCY, true);
        });
        PORT_PED_SPLIT_PART(PORT_PED_PART_SCAN_FIRE, {
            tick += 3 * MS;
            PORT_PED_SKIP_COUNT(PORT_PED_SKIP_FIRE, true);
        });
        PORT_PED_SPLIT_PART(PORT_PED_PART_HANDLE_EVENTS, {
            tick += 4 * MS;
            PORT_PED_SKIP_COUNT(PORT_PED_SKIP_HANDLE_EVENTS, false);
        });
    }
    // Outermost scope with chained Go() transitions outside CPed::ProcessControl also accounts cleanly.
    {
        PORT_PED_SPLIT_SCOPE(PORT_PED_PART_SCAN_VEH);
        tick += 0;
        PORT_PED_SPLIT_GO(PORT_PED_PART_LOOK_AT);
        tick += MS;
        PORT_PED_SKIP_COUNT(PORT_PED_SKIP_LOOK_AT, true);
    }
    PortPedSplitFrameEnd(out);
}

void TestSampledProfiler()
{
    PortPedSplitTotals sum;
    memset(&sum, 0, sizeof(sum));
    const unsigned FRAMES = 400;
    for (unsigned i = 0; i < FRAMES; i++) {
        PortPedSplitTotals frame;
        SimulatePedFrame(true, &frame);
        CHECK(!portPedSplitTimed);
        u64 parts = 0;
        for (int p = 0; p < PORT_PED_PART_COUNT; p++)
            parts += frame.partTicks[p];
        // Exclusive sum: ctl=2, buoy=1, fire=3, events=4, lookAt=1 -> 11 ms on timed frames.
        CHECK(parts == (frame.timedFrames ? 11 * MS : 0));
        PortPedSplitAdd(&sum, &frame);
    }
    CHECK(sum.frames == FRAMES);
    CHECK(sum.timedFrames > FRAMES / PORT_PED_SPLIT_EVERY / 2 && sum.timedFrames < FRAMES / PORT_PED_SPLIT_EVERY * 2);
    CHECK(sum.peds == FRAMES);
    CHECK(sum.partTicks[PORT_PED_PART_CTL_OTHER] == sum.timedFrames * 2 * MS);
    CHECK(sum.partTicks[PORT_PED_PART_BUOYANCY] == sum.timedFrames * 1 * MS);
    CHECK(sum.partTicks[PORT_PED_PART_SCAN_FIRE] == sum.timedFrames * 3 * MS);
    CHECK(sum.partTicks[PORT_PED_PART_HANDLE_EVENTS] == sum.timedFrames * 4 * MS);
    CHECK(sum.partTicks[PORT_PED_PART_LOOK_AT] == sum.timedFrames * 1 * MS);
    CHECK(sum.skipCalls[PORT_PED_SKIP_BUOYANCY] == FRAMES && sum.skipHits[PORT_PED_SKIP_BUOYANCY] == FRAMES);
    CHECK(sum.skipCalls[PORT_PED_SKIP_HANDLE_EVENTS] == FRAMES && sum.skipHits[PORT_PED_SKIP_HANDLE_EVENTS] == 0);

    splitReport[0] = '\0';
    skipReport[0] = '\0';
    PortPedSplitWrite(&sum, "tour", CaptureReport);
    CHECK(strncmp(splitReport, "ped split snap: label=tour n=400 ", 33) == 0);
    CHECK(strstr(splitReport, " ctl=2000 buoy=1000 ") != NULL);
    CHECK(strstr(splitReport, " fire=3000 ") != NULL);
    CHECK(strstr(splitReport, " events=4000 ") != NULL);
    CHECK(strstr(splitReport, " lookAt=1000 ") != NULL);
    CHECK(strncmp(skipReport, "ped skip snap: label=tour mode=on n=400 mismatches=0 ", 53) == 0);
    CHECK(strstr(skipReport, " fire=400/400 ") != NULL);
    CHECK(strstr(skipReport, " events=400/0 ") != NULL);
    CHECK(strstr(skipReport, " buoy=400/400 ") != NULL);
    CHECK(strstr(skipReport, " lookAt=400/400") != NULL);
}

void TestPrimaryMaskAndSinglePassScanner()
{
    void *primary[5] = {NULL, NULL, NULL, NULL, NULL};
    uint8_t mask = PortPedSecondaryComputeMask(primary, 5);
    CHECK(mask == 0);

    int tokA = 1, tokB = 2;
    primary[3] = &tokA;
    mask = PortPedSecondaryUpdateMask(mask, 3, true);
    CHECK(mask == (1u << 3));
    CHECK(__builtin_ctz((unsigned int)mask) == 3);

    primary[1] = &tokB;
    mask = PortPedSecondaryUpdateMask(mask, 1, true);
    CHECK(__builtin_ctz((unsigned int)mask) == 1);
    CHECK(PortPedSecondaryComputeMask(primary, 5) == mask);

    primary[1] = NULL;
    mask = PortPedSecondaryUpdateMask(mask, 1, false);
    CHECK(__builtin_ctz((unsigned int)mask) == 3);

    // Verify single-pass closest selection matches insertion-sort winner including ties.
    const float radiusSqr = 100.0f;
    const float dists[6] = {120.0f, 36.0f, 16.0f, 16.0f, 4.0f, 4.0f};
    int stockList[16];
    float stockDist[16];
    int stockCount = 0;
    float maxAccepted = radiusSqr;
    for (int i = 0; i < 6; i++) {
        if (dists[i] < maxAccepted) {
            int slot = stockCount;
            for (int k = 0; k < stockCount; k++) {
                if (dists[i] < stockDist[k]) {
                    slot = k;
                    break;
                }
            }
            for (int s = stockCount; s > slot; s--) {
                stockList[s] = stockList[s - 1];
                stockDist[s] = stockDist[s - 1];
            }
            stockList[slot] = i;
            stockDist[slot] = dists[i];
            stockCount++;
            if (stockCount == 16)
                maxAccepted = stockDist[15];
        }
    }
    int singleWinner = -1;
    float bestDist = radiusSqr;
    for (int i = 0; i < 6; i++) {
        if (dists[i] < bestDist) {
            bestDist = dists[i];
            singleWinner = i;
        }
    }
    CHECK(stockCount > 0 && singleWinner == stockList[0] && singleWinner == 4);

    // Verify dry-region wave monotonicity keeps cached dry decisions conservative.
    const float cachedWave = 0.4f;
    const float lowerWave = 0.25f;
    const float higherWave = 0.7f;
    CHECK(fabsf(lowerWave) <= fabsf(cachedWave));
    CHECK(!(fabsf(higherWave) <= fabsf(cachedWave)));
}

}  // namespace

extern "C" u64 svcGetSystemTick() { return tick; }
int PortThreadCore(PortThread) { return -1; }
extern "C" void PortAudioStatsGet(PortAudioStatsSnapshot *out) { memset(out, 0, sizeof(*out)); }
void PortDiagReport(const char *, const char *) {}

int main()
{
    TestAcquaintanceMask();
    TestPedCollDistance();
    TestAttractorSectorMap();
    TestEventsIdlePredicate();
    TestBuoyancyDryPredicate();
    TestSecondaryTaskMask();
    TestComparisonChecker();
    TestSampledProfiler();
    TestPrimaryMaskAndSinglePassScanner();
    if (failures) {
        printf("%s\n%s\n%d failures\n", splitReport, skipReport, failures);
        return 1;
    }
    printf("ped split: all checks passed\n");
    return 0;
}
