#include "mission_retry_3ds.h"
#include "../source/persistence_3ds.h"
#include "platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

int g_failures = 0;
const char *g_userDir = NULL;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            g_failures++;                                                                                              \
        }                                                                                                              \
    } while (0)

PortMissionRetryMeta SampleMeta(uint32_t missionId)
{
    PortMissionRetryMeta meta;
    memset(&meta, 0, sizeof(meta));
    meta.missionId = missionId;
    meta.seekPosition = 0x123456u;
    meta.starterThreadPcOffset = 0x18ABC;
    meta.starterThreadIndex = 7u;
    meta.starterThreadBaseOffset = 0u;
    memcpy(meta.starterThreadName, "sweet1\0\0", 8);
    meta.flags = PORT_MISSION_RETRY_FLAG_WAS_FADED_OUT;
    return meta;
}

PortMissionRetryTickInput ReadyTick(uint32_t nowMs)
{
    PortMissionRetryTickInput input;
    input.nowMs = nowMs;
    input.inGameplayState = true;
    input.playerAliveAndPlaying = true;
    input.screenClear = true;
    input.inMenu = false;
    input.onMission = false;
    input.inCutscene = false;
    input.widescreenOn = false;
    return input;
}

bool WriteSnapshotFile(const std::string &path, const PortMissionRetryMeta &meta,
                       const std::vector<unsigned char> &payload, bool atomic)
{
    const uint32_t crc = PortMissionRetryCrc32Compute(&payload[0], payload.size());
    PortMissionRetryHeader header;
    PortMissionRetryFillHeader(&header, meta, (uint32_t)payload.size(), crc);

    const std::string writePath = atomic ? (path + ".tmp") : path;
    FILE *file = fopen(writePath.c_str(), "wb");
    if (!file)
        return false;
    bool ok = fwrite(&header, 1, sizeof(header), file) == sizeof(header);
    ok = ok && fwrite(&payload[0], 1, payload.size(), file) == payload.size();
    ok = (fclose(file) == 0) && ok;
    if (!ok) {
        unlink(writePath.c_str());
        return false;
    }
    if (atomic)
        return PortPersistReplace(writePath.c_str(), path.c_str(), true);
    return true;
}

void CheckCrc32AndHeaderValidation()
{
    // Standard IEEE 802.3 CRC32 check value for ASCII "123456789".
    const char *vectorText = "123456789";
    CHECK(PortMissionRetryCrc32Compute(vectorText, 9) == 0xCBF43926u);

    // Incremental update matches one-shot computation across arbitrary chunk boundaries.
    uint32_t inc = PortMissionRetryCrc32Init();
    inc = PortMissionRetryCrc32Update(inc, vectorText, 4);
    inc = PortMissionRetryCrc32Update(inc, vectorText + 4, 5);
    CHECK(PortMissionRetryCrc32Finish(inc) == 0xCBF43926u);
    CHECK(PortMissionRetryCrc32Compute(vectorText, 0) == 0x00000000u);

    // Nibble lookup table matches bit-by-bit IEEE CRC32 across all byte values.
    unsigned char allBytes[256];
    for (size_t i = 0; i < sizeof(allBytes); i++)
        allBytes[i] = (unsigned char)i;
    uint32_t refCrc = 0xFFFFFFFFu;
    for (size_t i = 0; i < sizeof(allBytes); i++) {
        refCrc ^= (uint32_t)allBytes[i];
        for (int bit = 0; bit < 8; bit++) {
            const uint32_t mask = -(refCrc & 1u);
            refCrc = (refCrc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    CHECK(PortMissionRetryCrc32Compute(allBytes, sizeof(allBytes)) == ~refCrc);

    CHECK(sizeof(PortMissionRetryHeader) == 64);

    const PortMissionRetryMeta meta = SampleMeta(14u);
    PortMissionRetryHeader header;
    PortMissionRetryFillHeader(&header, meta, PORT_MISSION_RETRY_SAVE_BYTES, 0xDEADBEEFu);
    CHECK(PortMissionRetryValidateHeader(header, PORT_MISSION_RETRY_SAVE_BYTES));
    CHECK(PortMissionRetryValidateHeader(header, 0u));
    CHECK(header.missionId == 14u);
    CHECK(header.seekPosition == 0x123456u);
    CHECK(header.starterThreadPcOffset == 0x18ABC);
    CHECK(header.starterThreadIndex == 7u);
    CHECK(header.starterThreadBaseOffset == 0u);
    CHECK(memcmp(header.starterThreadName, "sweet1\0\0", 8) == 0);
    CHECK(header.flags == PORT_MISSION_RETRY_FLAG_WAS_FADED_OUT);
    CHECK(header.saveBytes == PORT_MISSION_RETRY_SAVE_BYTES);
    CHECK(header.payloadCrc32 == 0xDEADBEEFu);

    // Reject mismatched save size, magic, version, header size, or any corrupted header bit.
    CHECK(!PortMissionRetryValidateHeader(header, PORT_MISSION_RETRY_SAVE_BYTES - 4u));

    PortMissionRetryHeader bad = header;
    bad.magic[0] = 'X';
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.version = 2u;
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.headerSize = 32u;
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.missionId ^= 1u;
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.payloadCrc32 ^= 1u;
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.headerCrc32 ^= 1u;
    CHECK(!PortMissionRetryValidateHeader(bad, PORT_MISSION_RETRY_SAVE_BYTES));

    bad = header;
    bad.saveBytes = 1023u;  // unaligned
    bad.headerCrc32 = PortMissionRetryCrc32Compute(&bad, offsetof(PortMissionRetryHeader, headerCrc32));
    CHECK(!PortMissionRetryValidateHeader(bad, 0u));
}

void CheckAtomicFileRoundTripAndCorruption()
{
    // Place a manual save beside retry.bin to ensure retry operations never touch GTASAsf*.b.
    const std::string manualSavePath = std::string(g_userDir) + "/GTASAsf1.b";
    const char manualMarker[] = "MANUAL_SAVE_UNTOUCHED_1234567890";
    {
        FILE *f = fopen(manualSavePath.c_str(), "wb");
        CHECK(f != NULL);
        if (f) {
            CHECK(fwrite(manualMarker, 1, sizeof(manualMarker), f) == sizeof(manualMarker));
            CHECK(fclose(f) == 0);
        }
    }

    char retryPath[260];
    char tmpPath[260];
    CHECK(PortMissionRetryBuildPath(retryPath, sizeof(retryPath)));
    CHECK(PortMissionRetryBuildTempPath(tmpPath, sizeof(tmpPath)));
    CHECK(strstr(retryPath, "/retry.bin") != NULL);
    CHECK(strstr(tmpPath, "/retry.bin.tmp") != NULL);

    std::vector<unsigned char> payload(4096u * 3u);
    for (size_t i = 0; i < payload.size(); i++)
        payload[i] = (unsigned char)((i * 73u + 19u) & 0xFFu);

    const PortMissionRetryMeta meta = SampleMeta(21u);
    CHECK(WriteSnapshotFile(retryPath, meta, payload, true));
    CHECK(access(tmpPath, F_OK) != 0);
    CHECK(access((std::string(retryPath) + ".bak").c_str(), F_OK) != 0);

    PortMissionRetryHeader loaded;
    CHECK(PortMissionRetryFileValid((uint32_t)payload.size(), &loaded));
    CHECK(loaded.missionId == 21u);
    CHECK(loaded.seekPosition == meta.seekPosition);
    CHECK(loaded.starterThreadPcOffset == meta.starterThreadPcOffset);
    CHECK(loaded.starterThreadIndex == meta.starterThreadIndex);
    CHECK(loaded.saveBytes == (uint32_t)payload.size());

    // Recover stranded backup and discard stale tmp via PortPersistRecoverUserFiles.
    const std::string bakPath = std::string(retryPath) + ".bak";
    CHECK(rename(retryPath, bakPath.c_str()) == 0);
    {
        FILE *f = fopen(tmpPath, "wb");
        CHECK(f != NULL);
        if (f) {
            fputs("partial", f);
            fclose(f);
        }
    }
    PortPersistRecoverUserFiles();
    CHECK(access(bakPath.c_str(), F_OK) != 0);
    CHECK(access(tmpPath, F_OK) != 0);
    CHECK(PortMissionRetryFileValid((uint32_t)payload.size(), &loaded));

    // Corrupt a single payload byte and verify rejection.
    {
        FILE *f = fopen(retryPath, "r+b");
        CHECK(f != NULL);
        if (f) {
            CHECK(fseek(f, (long)(sizeof(PortMissionRetryHeader) + 512u), SEEK_SET) == 0);
            int ch = fgetc(f);
            CHECK(ch != EOF);
            CHECK(fseek(f, (long)(sizeof(PortMissionRetryHeader) + 512u), SEEK_SET) == 0);
            CHECK(fputc(ch ^ 0x40, f) != EOF);
            CHECK(fclose(f) == 0);
        }
    }
    CHECK(!PortMissionRetryFileValid((uint32_t)payload.size(), NULL));

    // Arming load against a corrupt file rejects load and removes the broken snapshot.
    PortMissionRetryOnCaptureSuccess(21u);
    CHECK(PortMissionRetryAvailable());
    CHECK(!PortMissionRetryArmLoadPending((uint32_t)payload.size()));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!PortMissionRetryIsLoadPending());
    CHECK(access(retryPath, F_OK) != 0);

    // Truncated file is rejected.
    CHECK(WriteSnapshotFile(retryPath, meta, payload, false));
    CHECK(truncate(retryPath, (off_t)(sizeof(PortMissionRetryHeader) + payload.size() - 1u)) == 0);
    CHECK(!PortMissionRetryFileValid((uint32_t)payload.size(), NULL));

    // Trailing garbage byte is rejected.
    CHECK(WriteSnapshotFile(retryPath, meta, payload, false));
    {
        FILE *f = fopen(retryPath, "ab");
        CHECK(f != NULL);
        if (f) {
            CHECK(fputc(0x5A, f) != EOF);
            CHECK(fclose(f) == 0);
        }
    }
    CHECK(!PortMissionRetryFileValid((uint32_t)payload.size(), NULL));

    // Mismatched missionId inside retry.bin is rejected and deleted when arming load.
    CHECK(WriteSnapshotFile(retryPath, SampleMeta(77u), payload, true));
    PortMissionRetryOnCaptureSuccess(21u);
    CHECK(PortMissionRetryAvailable());
    CHECK(!PortMissionRetryArmLoadPending((uint32_t)payload.size()));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!PortMissionRetryIsLoadPending());
    CHECK(access(retryPath, F_OK) != 0);

    // Valid file arms load pending cleanly; callbacks while loadPending preserve state and retry.bin.
    CHECK(WriteSnapshotFile(retryPath, meta, payload, true));
    PortMissionRetryOnCaptureSuccess(21u);
    CHECK(PortMissionRetryArmLoadPending((uint32_t)payload.size()));
    CHECK(PortMissionRetryIsLoadPending());
    PortMissionRetryOnCaptureSuccess(99u);
    PortMissionRetryOnCaptureSkipped();
    PortMissionRetryOnCaptureSkippedInVehicle();
    PortMissionRetryOnCaptureFailed();
    PortMissionRetryOnMissionPassed();
    PortMissionRetryOnMissionCleanup();
    CHECK(PortMissionRetryIsLoadPending());
    CHECK(!PortMissionRetryIsSkippedInVehicle());
    CHECK(access(retryPath, F_OK) == 0);
    CHECK(PortMissionRetryFileValid((uint32_t)payload.size(), &loaded));
    CHECK(loaded.missionId == 21u);
    CHECK(PortMissionRetryConsumeLoadPending());
    CHECK(!PortMissionRetryIsLoadPending());

    // In-vehicle skip removes any stale retry.bin and flags skippedInVehicle until cleared.
    PortMissionRetryOnCaptureSkippedInVehicle();
    CHECK(!PortMissionRetryAvailable());
    CHECK(PortMissionRetryIsSkippedInVehicle());
    CHECK(access(retryPath, F_OK) != 0);
    PortMissionRetryOnMissionCleanup();
    CHECK(!PortMissionRetryIsSkippedInVehicle());

    PortMissionRetryOnMissionPassed();
    CHECK(!PortMissionRetryAvailable());
    CHECK(access(retryPath, F_OK) != 0);

    // Verify manual GTASAsf1.b remained byte-for-byte identical.
    {
        FILE *f = fopen(manualSavePath.c_str(), "rb");
        CHECK(f != NULL);
        if (f) {
            char buf[sizeof(manualMarker)];
            CHECK(fread(buf, 1, sizeof(buf), f) == sizeof(buf));
            CHECK(memcmp(buf, manualMarker, sizeof(manualMarker)) == 0);
            fclose(f);
        }
    }
    unlink(manualSavePath.c_str());
}

void CheckStateMachineLifecycle()
{
    PortMissionRetryState s;
    PortMissionRetryStateInit(&s);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    // 1. Capture -> active -> fail via COMMAND_FAIL_CURRENT_MISSION -> prompt waits for control.
    PortMissionRetryStateOnCaptureSuccess(&s, 5u);
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    PortMissionRetryStateOnFailCommand(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    // Still faded out / on mission / in cutscene -> prompt stays armed, not visible.
    PortMissionRetryTickInput blocked = ReadyTick(1000u);
    blocked.screenClear = false;
    CHECK(!PortMissionRetryStateTickPrompt(&s, blocked));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    blocked = ReadyTick(1100u);
    blocked.onMission = true;
    CHECK(!PortMissionRetryStateTickPrompt(&s, blocked));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    blocked = ReadyTick(1200u);
    blocked.inCutscene = true;
    CHECK(!PortMissionRetryStateTickPrompt(&s, blocked));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    blocked = ReadyTick(1300u);
    blocked.widescreenOn = true;
    CHECK(!PortMissionRetryStateTickPrompt(&s, blocked));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    // Control regained -> prompt becomes visible immediately for 15 seconds.
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(2000u)));
    CHECK(PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStatePromptRemainingMs(s, 2000u) == PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS);
    CHECK(PortMissionRetryStatePromptSecondsLeft(s, 2000u) == 15);
    CHECK(PortMissionRetryStatePromptSecondsLeft(s, 2001u) == 15);
    CHECK(PortMissionRetryStatePromptSecondsLeft(s, 3000u) == 14);
    CHECK(PortMissionRetryStatePromptSecondsLeft(s, 16999u) == 1);

    // Auto-dismisses at 15000 ms, while Pause Menu retry entry stays available.
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(17000u)));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));

    // 2. Retry request -> reload -> replay launch suppresses redundant rewrite.
    CHECK(PortMissionRetryStateRequestLoad(&s));
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));  // disabled while load is in flight
    CHECK(PortMissionRetryStateConsumeLoadPending(&s));
    CHECK(!PortMissionRetryStateConsumeLoadPending(&s));

    PortMissionRetryStateOnRelaunchLoaded(&s, 5u);
    CHECK(s.replaying);
    CHECK(PortMissionRetryStateConsumeReplayLaunch(&s, 5u));
    CHECK(!s.replaying);
    CHECK(s.missionActive);
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
    CHECK(!PortMissionRetryStateConsumeReplayLaunch(&s, 5u));

    // 3. Wasted/Busted unwind -> prompt armed -> hidden until respawn -> shown -> pause dismisses banner.
    PortMissionRetryStateOnDeatharrestUnwind(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    PortMissionRetryTickInput deadTick = ReadyTick(20000u);
    deadTick.inGameplayState = false;
    deadTick.playerAliveAndPlaying = false;
    CHECK(!PortMissionRetryStateTickPrompt(&s, deadTick));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(25000u)));
    CHECK(PortMissionRetryStateIsPromptVisible(s));
    PortMissionRetryStateOnPauseMenuOpened(&s);
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));

    // 4. Non-failing cleanup clears missionActive without arming the failure prompt.
    PortMissionRetryStateOnCaptureSuccess(&s, 8u);
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(!s.missionActive);
    CHECK(!s.missionFailedDuringRun);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_HIDDEN);
    CHECK(!PortMissionRetryStateTickPrompt(&s, ReadyTick(28000u)));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));

    // 4b. Fail + cleanup arms prompt -> starting another mission dismisses visible prompt.
    PortMissionRetryStateOnCaptureSuccess(&s, 9u);
    PortMissionRetryStateOnFailCommand(&s);
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(30000u)));
    CHECK(PortMissionRetryStateIsPromptVisible(s));
    PortMissionRetryTickInput startedAnother = ReadyTick(31000u);
    startedAnother.onMission = true;
    CHECK(PortMissionRetryStateTickPrompt(&s, startedAnother));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));

    // 5. Explicit dismiss hides banner without removing snapshot.
    PortMissionRetryStateOnCaptureSuccess(&s, 10u);
    PortMissionRetryStateOnFailCommand(&s);
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(40000u)));
    CHECK(PortMissionRetryStateIsPromptVisible(s));
    PortMissionRetryStateDismissPrompt(&s);
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));

    // 6. Mission pass clears snapshot; trailing CMissionCleanup does not re-arm prompt.
    PortMissionRetryStateOnCaptureSuccess(&s, 11u);
    PortMissionRetryStateOnMissionPassed(&s);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_HIDDEN);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));

    // 7. New game or manual save load clears snapshot; in-vehicle skip clears stale snapshot.
    PortMissionRetryStateOnCaptureSuccess(&s, 12u);
    PortMissionRetryStateOnNewGameOrManualLoad(&s);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));

    PortMissionRetryStateOnCaptureSuccess(&s, 13u);
    PortMissionRetryStateOnCaptureSkipped(&s);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));

    // 7a. In-vehicle skip clears snapshot, sets skippedInVehicle, and clears on cleanup/death/pass/capture.
    PortMissionRetryStateOnCaptureSuccess(&s, 13u);
    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(PortMissionRetryStateIsSkippedInVehicle(s));
    CHECK(!PortMissionRetryStateRequestLoad(&s));
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));

    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    CHECK(PortMissionRetryStateIsSkippedInVehicle(s));
    PortMissionRetryStateOnDeatharrestUnwind(&s);
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));

    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    CHECK(PortMissionRetryStateIsSkippedInVehicle(s));
    PortMissionRetryStateOnMissionPassed(&s);
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));

    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    CHECK(PortMissionRetryStateIsSkippedInVehicle(s));
    PortMissionRetryStateOnCaptureSuccess(&s, 16u);
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));
    PortMissionRetryHeader matchHdr;
    PortMissionRetryFillHeader(&matchHdr, SampleMeta(16u), PORT_MISSION_RETRY_SAVE_BYTES, 0x12345678u);
    PortMissionRetryHeader staleHdr;
    PortMissionRetryFillHeader(&staleHdr, SampleMeta(5u), PORT_MISSION_RETRY_SAVE_BYTES, 0x12345678u);
    CHECK(PortMissionRetryStateHeaderMatches(s, matchHdr));
    CHECK(!PortMissionRetryStateHeaderMatches(s, staleHdr));
    PortMissionRetryStateSetLastMission(&s, 42u);
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!PortMissionRetryStateHeaderMatches(s, matchHdr));

    // 7b. loadPending blocks capture, skip, fail, pass, cleanup, and skipped-in-vehicle clears.
    PortMissionRetryStateOnCaptureSuccess(&s, 14u);
    CHECK(PortMissionRetryStateRequestLoad(&s));
    PortMissionRetryStateOnCaptureSuccess(&s, 99u);
    PortMissionRetryStateOnCaptureSkipped(&s);
    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    PortMissionRetryStateOnCaptureFailed(&s);
    PortMissionRetryStateOnMissionPassed(&s);
    PortMissionRetryStateOnMissionCleanup(&s);
    PortMissionRetryStateClearSkippedInVehicle(&s);
    CHECK(s.loadPending);
    CHECK(s.hasSnapshot);
    CHECK(!s.skippedInVehicle);
    CHECK(s.snapshotMissionId == 14u);
    CHECK(PortMissionRetryStateConsumeLoadPending(&s));

    // 7c. ClearSkippedInVehicle clears flag when idle, but respects loadPending.
    PortMissionRetryStateOnCaptureSkippedInVehicle(&s);
    CHECK(PortMissionRetryStateIsSkippedInVehicle(s));
    PortMissionRetryStateClearSkippedInVehicle(&s);
    CHECK(!PortMissionRetryStateIsSkippedInVehicle(s));
    s.skippedInVehicle = true;
    s.loadPending = true;
    PortMissionRetryStateClearSkippedInVehicle(&s);
    CHECK(s.skippedInVehicle);
    s.loadPending = false;
    s.skippedInVehicle = false;

    // 7d. Idle-gated other-activity tracking preserves unwinding snapshots until idle then active.
    PortMissionRetryStateOnCaptureSuccess(&s, 17u);
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!s.postMissionSawIdle);

    // Unwinding immediately after deatharrest keeps snapshot and armed prompt while activityActive stays true.
    PortMissionRetryStateOnDeatharrestUnwind(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    // Once idle is observed, a subsequent activity clears the snapshot.
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, false));
    CHECK(s.postMissionSawIdle);
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!s.postMissionSawIdle);

    // Unwinding after mission cleanup likewise waits for idle before clearing on a new activity.
    PortMissionRetryStateOnCaptureSuccess(&s, 18u);
    PortMissionRetryStateOnFailCommand(&s);
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(s.promptState == PORT_MISSION_RETRY_PROMPT_ARMED);
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, false));
    CHECK(PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(!PortMissionRetryStateCanShowPauseEntry(s));

    // Active mission, replay launch, and loadPending never clear on activity updates.
    PortMissionRetryStateOnCaptureSuccess(&s, 19u);
    s.postMissionSawIdle = true;
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!s.postMissionSawIdle);

    PortMissionRetryStateOnRelaunchLoaded(&s, 19u);
    s.postMissionSawIdle = true;
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(s.replaying);
    CHECK(PortMissionRetryStateCanShowPauseEntry(s));
    CHECK(!s.postMissionSawIdle);
    CHECK(PortMissionRetryStateConsumeReplayLaunch(&s, 19u));
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, false));
    CHECK(s.postMissionSawIdle);
    CHECK(PortMissionRetryStateRequestLoad(&s));
    CHECK(!PortMissionRetryStateUpdateOtherActivity(&s, true));
    CHECK(s.loadPending);
    CHECK(s.hasSnapshot);
    CHECK(!s.postMissionSawIdle);
    CHECK(PortMissionRetryStateConsumeLoadPending(&s));

    // 7e. Runtime wrapper clears files only after idle followed by new activity.
    {
        char retryPath[260];
        CHECK(PortMissionRetryBuildPath(retryPath, sizeof(retryPath)));
        std::vector<unsigned char> payload(64u, 0xABu);
        CHECK(WriteSnapshotFile(retryPath, SampleMeta(22u), payload, true));
        PortMissionRetryOnCaptureSuccess(22u);
        PortMissionRetryOnMissionCleanup();
        CHECK(!PortMissionRetryUpdateOtherActivity(true));
        CHECK(PortMissionRetryAvailable());
        CHECK(access(retryPath, F_OK) == 0);
        CHECK(!PortMissionRetryUpdateOtherActivity(false));
        CHECK(PortMissionRetryUpdateOtherActivity(true));
        CHECK(!PortMissionRetryAvailable());
        CHECK(access(retryPath, F_OK) != 0);
    }

    // 8. Wrap-around timestamp safety near UINT32_MAX.
    PortMissionRetryStateOnCaptureSuccess(&s, 15u);
    PortMissionRetryStateOnFailCommand(&s);
    PortMissionRetryStateOnMissionCleanup(&s);
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(0xFFFFF000u)));
    CHECK(PortMissionRetryStateIsPromptVisible(s));
    CHECK(PortMissionRetryStatePromptSecondsLeft(s, 0xFFFFF000u + 5000u) == 10);
    CHECK(PortMissionRetryStateTickPrompt(&s, ReadyTick(0xFFFFF000u + PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS)));
    CHECK(!PortMissionRetryStateIsPromptVisible(s));
}

void CheckPromptLayoutAndHitTesting()
{
    PortMissionRetryPromptLayout layout;
    PortMissionRetryGetPromptLayout(&layout);

    // Card sits inside 320x240 and leaves Touch Sticks (y >= 120) and footer (y >= 201) clear.
    CHECK(layout.cardRect.x0 >= 0 && layout.cardRect.x1 <= 320);
    CHECK(layout.cardRect.y0 >= 0 && layout.cardRect.y1 <= 116);

    // Buttons stay inside card, non-overlapping, with comfortable touch height.
    CHECK(layout.retryRect.x0 > layout.cardRect.x0 && layout.retryRect.x1 < layout.dismissRect.x0);
    CHECK(layout.dismissRect.x1 < layout.cardRect.x1);
    CHECK(layout.retryRect.y0 > layout.cardRect.y0 && layout.retryRect.y1 < layout.cardRect.y1);
    CHECK(layout.dismissRect.y0 > layout.cardRect.y0 && layout.dismissRect.y1 < layout.cardRect.y1);
    CHECK((layout.retryRect.y1 - layout.retryRect.y0) >= 24);
    CHECK((layout.dismissRect.y1 - layout.dismissRect.y0) >= 24);

    // Hit testing distinguishes retry, dismiss, card chrome, and pass-through outside areas.
    CHECK(PortMissionRetryHitTestPrompt((layout.retryRect.x0 + layout.retryRect.x1) / 2,
                                        (layout.retryRect.y0 + layout.retryRect.y1) / 2) == PORT_MISSION_RETRY_HIT_RETRY);
    CHECK(PortMissionRetryHitTestPrompt((layout.dismissRect.x0 + layout.dismissRect.x1) / 2,
                                        (layout.dismissRect.y0 + layout.dismissRect.y1) / 2) ==
          PORT_MISSION_RETRY_HIT_DISMISS);
    CHECK(PortMissionRetryHitTestPrompt(layout.cardRect.x0 + 4, layout.cardRect.y0 + 4) == PORT_MISSION_RETRY_HIT_CARD);
    CHECK(PortMissionRetryHitTestPrompt(160, 180) == PORT_MISSION_RETRY_HIT_NONE);
    CHECK(PortMissionRetryHitTestPrompt(0, 0) == PORT_MISSION_RETRY_HIT_NONE);
}

}  // namespace

const char *PortUserDirectory()
{
    return g_userDir;
}

const char *PortGameUserDirectory()
{
    return g_userDir;
}

void PortDiagEvent(const char *, const char *) {}

void PortDiagFailure(const char *, const char *, int) {}

int main()
{
    char dirTmpl[] = "/tmp/gtasa-3ds-mission-retry-XXXXXX";
    g_userDir = mkdtemp(dirTmpl);
    CHECK(g_userDir != NULL);
    if (!g_userDir)
        return 1;

    CheckCrc32AndHeaderValidation();
    CheckAtomicFileRoundTripAndCorruption();
    CheckStateMachineLifecycle();
    CheckPromptLayoutAndHitTesting();

    PortMissionRetryRemoveFiles();
    rmdir(g_userDir);

    if (g_failures) {
        fprintf(stderr, "mission_retry_3ds: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("PASS mission_retry_3ds\n");
    return 0;
}
