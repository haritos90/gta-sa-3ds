#include "mission_retry_3ds.h"

#include "paths_public_3ds.h"
#include "platform/platform.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#undef fopen

namespace {

typedef char PortMissionRetryHeaderSizeCheck[sizeof(PortMissionRetryHeader) == 64 ? 1 : -1];

PortMissionRetryState g_retryState;
bool g_retryStateInit = false;
uint32_t g_retryCompletedLoads = 0;

PortMissionRetryState &GlobalState()
{
    if (!g_retryStateInit) {
        PortMissionRetryStateInit(&g_retryState);
        g_retryStateInit = true;
    }
    return g_retryState;
}

uint32_t ComputeHeaderCrc(const PortMissionRetryHeader &header)
{
    return PortMissionRetryCrc32Compute(&header, offsetof(PortMissionRetryHeader, headerCrc32));
}

bool RectContains(const PortBottomRect &r, int x, int y)
{
    return x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1;
}

const uint32_t kCrc32NibbleTable[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};

}  // namespace

uint32_t PortMissionRetryCrc32Init()
{
    return 0xFFFFFFFFu;
}

uint32_t PortMissionRetryCrc32Update(uint32_t crc, const void *data, size_t size)
{
    if (!data || size == 0)
        return crc;
    const unsigned char *bytes = (const unsigned char *)data;
    for (size_t i = 0; i < size; i++) {
        crc ^= (uint32_t)bytes[i];
        crc = (crc >> 4) ^ kCrc32NibbleTable[crc & 0x0Fu];
        crc = (crc >> 4) ^ kCrc32NibbleTable[crc & 0x0Fu];
    }
    return crc;
}

uint32_t PortMissionRetryCrc32Finish(uint32_t crc)
{
    return ~crc;
}

uint32_t PortMissionRetryCrc32Compute(const void *data, size_t size)
{
    return PortMissionRetryCrc32Finish(PortMissionRetryCrc32Update(PortMissionRetryCrc32Init(), data, size));
}

void PortMissionRetryFillHeader(PortMissionRetryHeader *outHeader, const PortMissionRetryMeta &meta, uint32_t saveBytes,
                                uint32_t payloadCrc32)
{
    if (!outHeader)
        return;
    memset(outHeader, 0, sizeof(*outHeader));
    memcpy(outHeader->magic, PORT_MISSION_RETRY_MAGIC, sizeof(outHeader->magic));
    outHeader->version = PORT_MISSION_RETRY_VERSION;
    outHeader->missionId = meta.missionId;
    outHeader->seekPosition = meta.seekPosition;
    outHeader->starterThreadPcOffset = meta.starterThreadPcOffset;
    outHeader->starterThreadIndex = meta.starterThreadIndex;
    outHeader->starterThreadBaseOffset = meta.starterThreadBaseOffset;
    memcpy(outHeader->starterThreadName, meta.starterThreadName, sizeof(outHeader->starterThreadName));
    outHeader->flags = meta.flags;
    outHeader->saveBytes = saveBytes;
    outHeader->headerSize = (uint32_t)sizeof(PortMissionRetryHeader);
    outHeader->payloadCrc32 = payloadCrc32;
    outHeader->headerCrc32 = ComputeHeaderCrc(*outHeader);
}

bool PortMissionRetryValidateHeader(const PortMissionRetryHeader &header, uint32_t expectedSaveBytes)
{
    if (memcmp(header.magic, PORT_MISSION_RETRY_MAGIC, sizeof(header.magic)) != 0)
        return false;
    if (header.version != PORT_MISSION_RETRY_VERSION)
        return false;
    if (header.headerSize != (uint32_t)sizeof(PortMissionRetryHeader))
        return false;
    if (header.saveBytes == 0 || (header.saveBytes & 3u) != 0)
        return false;
    if (expectedSaveBytes != 0 && header.saveBytes != expectedSaveBytes)
        return false;
    if (header.headerCrc32 != ComputeHeaderCrc(header))
        return false;
    return true;
}

bool PortMissionRetryValidateFile(const char *path, uint32_t expectedSaveBytes, PortMissionRetryHeader *outHeader)
{
    if (!path || !path[0])
        return false;
    FILE *file = fopen(path, "rb");
    if (!file)
        return false;

    PortMissionRetryHeader header;
    memset(&header, 0, sizeof(header));
    bool ok = fread(&header, 1, sizeof(header), file) == sizeof(header);
    if (ok)
        ok = PortMissionRetryValidateHeader(header, expectedSaveBytes);

    if (ok) {
        uint32_t crc = PortMissionRetryCrc32Init();
        unsigned char chunk[4096];
        uint32_t remaining = header.saveBytes;
        while (remaining > 0) {
            const size_t want = remaining > sizeof(chunk) ? sizeof(chunk) : (size_t)remaining;
            const size_t got = fread(chunk, 1, want, file);
            if (got != want) {
                ok = false;
                break;
            }
            crc = PortMissionRetryCrc32Update(crc, chunk, got);
            remaining -= (uint32_t)got;
        }
        // Reject trailing bytes beyond the declared payload length.
        unsigned char extra = 0;
        if (ok && fread(&extra, 1, 1, file) != 0)
            ok = false;
        if (ok && PortMissionRetryCrc32Finish(crc) != header.payloadCrc32)
            ok = false;
    }

    fclose(file);
    if (ok && outHeader)
        *outHeader = header;
    return ok;
}

void PortMissionRetryStateInit(PortMissionRetryState *state)
{
    if (!state)
        return;
    memset(state, 0, sizeof(*state));
    state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
}

void PortMissionRetryStateOnCaptureSuccess(PortMissionRetryState *state, uint32_t missionId)
{
    if (!state || state->loadPending)
        return;
    state->hasSnapshot = true;
    state->missionActive = true;
    state->missionPassedDuringRun = false;
    state->missionFailedDuringRun = false;
    state->loadPending = false;
    state->replaying = false;
    state->skippedInVehicle = false;
    state->hasLastMission = true;
    state->postMissionSawIdle = false;
    state->snapshotMissionId = missionId;
    state->lastMissionId = missionId;
    state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
    state->promptShownAtMs = 0;
}

void PortMissionRetryStateOnCaptureSkipped(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    PortMissionRetryStateInit(state);
}

void PortMissionRetryStateOnCaptureSkippedInVehicle(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    PortMissionRetryStateInit(state);
    state->skippedInVehicle = true;
}

void PortMissionRetryStateOnCaptureFailed(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    PortMissionRetryStateInit(state);
}

void PortMissionRetryStateSetLastMission(PortMissionRetryState *state, uint32_t missionId)
{
    if (!state || state->loadPending)
        return;
    state->hasLastMission = true;
    state->lastMissionId = missionId;
}

void PortMissionRetryStateOnRelaunchLoaded(PortMissionRetryState *state, uint32_t missionId)
{
    if (!state)
        return;
    state->hasSnapshot = true;
    state->missionActive = false;
    state->missionPassedDuringRun = false;
    state->missionFailedDuringRun = false;
    state->loadPending = false;
    state->replaying = true;
    state->skippedInVehicle = false;
    state->hasLastMission = true;
    state->postMissionSawIdle = false;
    state->snapshotMissionId = missionId;
    state->lastMissionId = missionId;
    state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
    state->promptShownAtMs = 0;
}

bool PortMissionRetryStateConsumeReplayLaunch(PortMissionRetryState *state, uint32_t missionId)
{
    if (!state || !state->replaying)
        return false;
    state->replaying = false;
    state->postMissionSawIdle = false;
    if (state->hasSnapshot && state->snapshotMissionId == missionId) {
        state->missionActive = true;
        state->missionPassedDuringRun = false;
        state->missionFailedDuringRun = false;
        state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
        state->promptShownAtMs = 0;
        return true;
    }
    return false;
}

void PortMissionRetryStateOnFailCommand(PortMissionRetryState *state)
{
    if (!state || !state->hasSnapshot || !state->missionActive || state->missionPassedDuringRun)
        return;
    state->missionFailedDuringRun = true;
    state->postMissionSawIdle = false;
    if (state->promptState == PORT_MISSION_RETRY_PROMPT_HIDDEN)
        state->promptState = PORT_MISSION_RETRY_PROMPT_ARMED;
}

void PortMissionRetryStateOnDeatharrestUnwind(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    state->skippedInVehicle = false;
    state->postMissionSawIdle = false;
    if (!state->hasSnapshot || !state->missionActive || state->missionPassedDuringRun)
        return;
    state->missionFailedDuringRun = true;
    state->missionActive = false;
    if (state->promptState == PORT_MISSION_RETRY_PROMPT_HIDDEN)
        state->promptState = PORT_MISSION_RETRY_PROMPT_ARMED;
}

void PortMissionRetryStateOnMissionCleanup(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    state->skippedInVehicle = false;
    if (!state->hasSnapshot)
        return;
    state->postMissionSawIdle = false;
    if (state->missionPassedDuringRun) {
        PortMissionRetryStateInit(state);
        return;
    }
    if (state->missionFailedDuringRun) {
        state->missionActive = false;
        if (state->promptState == PORT_MISSION_RETRY_PROMPT_HIDDEN)
            state->promptState = PORT_MISSION_RETRY_PROMPT_ARMED;
    } else if (state->missionActive) {
        // Clear active tracking without showing a failure prompt on normal exits.
        state->missionActive = false;
    }
}

void PortMissionRetryStateOnMissionPassed(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    PortMissionRetryStateInit(state);
}

void PortMissionRetryStateOnNewGameOrManualLoad(PortMissionRetryState *state)
{
    if (!state)
        return;
    PortMissionRetryStateInit(state);
}

void PortMissionRetryStateClearSkippedInVehicle(PortMissionRetryState *state)
{
    if (!state || state->loadPending)
        return;
    state->skippedInVehicle = false;
}

bool PortMissionRetryStateUpdateOtherActivity(PortMissionRetryState *state, bool activityActive)
{
    if (!state)
        return false;
    if (!PortMissionRetryStateCanShowPauseEntry(*state) || state->missionActive || state->replaying) {
        state->postMissionSawIdle = false;
        return false;
    }
    if (!activityActive) {
        state->postMissionSawIdle = true;
        return false;
    }
    if (state->postMissionSawIdle) {
        PortMissionRetryStateOnNewGameOrManualLoad(state);
        return true;
    }
    return false;
}

void PortMissionRetryStateOnPauseMenuOpened(PortMissionRetryState *state)
{
    if (!state)
        return;
    if (state->promptState == PORT_MISSION_RETRY_PROMPT_VISIBLE) {
        state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
        state->promptShownAtMs = 0;
    }
}

void PortMissionRetryStateDismissPrompt(PortMissionRetryState *state)
{
    if (!state)
        return;
    state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
    state->promptShownAtMs = 0;
}

bool PortMissionRetryStateRequestLoad(PortMissionRetryState *state)
{
    if (!state || !state->hasSnapshot || state->loadPending)
        return false;
    state->loadPending = true;
    state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
    state->promptShownAtMs = 0;
    return true;
}

bool PortMissionRetryStateConsumeLoadPending(PortMissionRetryState *state)
{
    if (!state || !state->loadPending)
        return false;
    state->loadPending = false;
    return true;
}

bool PortMissionRetryStateTickPrompt(PortMissionRetryState *state, const PortMissionRetryTickInput &input)
{
    if (!state)
        return false;

    const PortMissionRetryPromptState prev = state->promptState;
    if (!state->hasSnapshot || state->loadPending) {
        state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
        state->promptShownAtMs = 0;
        return state->promptState != prev;
    }

    const bool readyForPrompt = input.inGameplayState && input.playerAliveAndPlaying && input.screenClear &&
                                !input.inMenu && !input.onMission && !input.inCutscene && !input.widescreenOn;

    if (state->promptState == PORT_MISSION_RETRY_PROMPT_ARMED) {
        if (readyForPrompt) {
            state->promptState = PORT_MISSION_RETRY_PROMPT_VISIBLE;
            state->promptShownAtMs = input.nowMs;
        }
    } else if (state->promptState == PORT_MISSION_RETRY_PROMPT_VISIBLE) {
        const uint32_t elapsed = input.nowMs - state->promptShownAtMs;
        if (!readyForPrompt || elapsed >= PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS) {
            state->promptState = PORT_MISSION_RETRY_PROMPT_HIDDEN;
            state->promptShownAtMs = 0;
        }
    }

    return state->promptState != prev;
}

bool PortMissionRetryStateCanShowPauseEntry(const PortMissionRetryState &state)
{
    return state.hasSnapshot && state.hasLastMission && state.snapshotMissionId == state.lastMissionId &&
           !state.loadPending;
}

bool PortMissionRetryStateIsSkippedInVehicle(const PortMissionRetryState &state)
{
    return state.skippedInVehicle && !state.hasSnapshot && !state.loadPending;
}

bool PortMissionRetryStateHeaderMatches(const PortMissionRetryState &state, const PortMissionRetryHeader &header)
{
    return state.hasSnapshot && state.hasLastMission && state.snapshotMissionId == state.lastMissionId &&
           header.missionId == state.snapshotMissionId;
}

bool PortMissionRetryStateIsPromptVisible(const PortMissionRetryState &state)
{
    return state.hasSnapshot && state.promptState == PORT_MISSION_RETRY_PROMPT_VISIBLE;
}

uint32_t PortMissionRetryStatePromptRemainingMs(const PortMissionRetryState &state, uint32_t nowMs)
{
    if (!PortMissionRetryStateIsPromptVisible(state))
        return 0;
    const uint32_t elapsed = nowMs - state.promptShownAtMs;
    if (elapsed >= PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS)
        return 0;
    return PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS - elapsed;
}

int PortMissionRetryStatePromptSecondsLeft(const PortMissionRetryState &state, uint32_t nowMs)
{
    const uint32_t rem = PortMissionRetryStatePromptRemainingMs(state, nowMs);
    if (rem == 0)
        return 0;
    return (int)((rem + 999u) / 1000u);
}

void PortMissionRetryGetPromptLayout(PortMissionRetryPromptLayout *outLayout)
{
    if (!outLayout)
        return;
    outLayout->cardRect.x0 = 12;
    outLayout->cardRect.y0 = 6;
    outLayout->cardRect.x1 = 308;
    outLayout->cardRect.y1 = 64;

    outLayout->retryRect.x0 = 22;
    outLayout->retryRect.y0 = 30;
    outLayout->retryRect.x1 = 160;
    outLayout->retryRect.y1 = 56;

    outLayout->dismissRect.x0 = 168;
    outLayout->dismissRect.y0 = 30;
    outLayout->dismissRect.x1 = 300;
    outLayout->dismissRect.y1 = 56;

    outLayout->progressTrackRect.x0 = 16;
    outLayout->progressTrackRect.y0 = 60;
    outLayout->progressTrackRect.x1 = 307;
    outLayout->progressTrackRect.y1 = 62;
}

PortMissionRetryPromptHit PortMissionRetryHitTestPrompt(int x, int y)
{
    PortMissionRetryPromptLayout layout;
    PortMissionRetryGetPromptLayout(&layout);
    if (!RectContains(layout.cardRect, x, y))
        return PORT_MISSION_RETRY_HIT_NONE;
    if (RectContains(layout.retryRect, x, y))
        return PORT_MISSION_RETRY_HIT_RETRY;
    if (RectContains(layout.dismissRect, x, y))
        return PORT_MISSION_RETRY_HIT_DISMISS;
    return PORT_MISSION_RETRY_HIT_CARD;
}

bool PortMissionRetryBuildPath(char *outPath, size_t outSize)
{
    if (!outPath || outSize == 0)
        return false;
    const char *userDir = PortGameUserDirectory();
    if (!userDir || !userDir[0])
        return false;
    const int written = snprintf(outPath, outSize, "%s/retry.bin", userDir);
    return written > 0 && (size_t)written < outSize;
}

bool PortMissionRetryBuildTempPath(char *outPath, size_t outSize)
{
    if (!outPath || outSize == 0)
        return false;
    const char *userDir = PortGameUserDirectory();
    if (!userDir || !userDir[0])
        return false;
    const int written = snprintf(outPath, outSize, "%s/retry.bin.tmp", userDir);
    return written > 0 && (size_t)written < outSize;
}

bool PortMissionRetryFileValid(uint32_t expectedSaveBytes, PortMissionRetryHeader *outHeader)
{
    char path[260];
    if (!PortMissionRetryBuildPath(path, sizeof(path)))
        return false;
    return PortMissionRetryValidateFile(path, expectedSaveBytes, outHeader);
}

void PortMissionRetryRemoveFiles()
{
    char path[260];
    if (!PortMissionRetryBuildPath(path, sizeof(path)))
        return;
    unlink(path);
    PortPersistRemoveSidecars(path);
}

bool PortMissionRetryAvailable()
{
    return PortMissionRetryStateCanShowPauseEntry(GlobalState());
}

bool PortMissionRetryIsSkippedInVehicle()
{
    return PortMissionRetryStateIsSkippedInVehicle(GlobalState());
}

bool PortMissionRetryIsMissionActive()
{
    const PortMissionRetryState &state = GlobalState();
    return state.hasSnapshot && state.missionActive && !state.loadPending;
}

bool PortMissionRetryHeaderMatchesExpected(const PortMissionRetryHeader &header)
{
    return PortMissionRetryStateHeaderMatches(GlobalState(), header);
}

bool PortMissionRetryIsLoadPending()
{
    return GlobalState().loadPending;
}

bool PortMissionRetryConsumeLoadPending()
{
    return PortMissionRetryStateConsumeLoadPending(&GlobalState());
}

bool PortMissionRetryIsReplaying()
{
    return GlobalState().replaying;
}

bool PortMissionRetryIsPromptVisible()
{
    return PortMissionRetryStateIsPromptVisible(GlobalState());
}

uint32_t PortMissionRetryCompletedLoads()
{
    return g_retryCompletedLoads;
}

uint32_t PortMissionRetryPromptRemainingMs(uint32_t nowMs)
{
    return PortMissionRetryStatePromptRemainingMs(GlobalState(), nowMs);
}

int PortMissionRetryPromptSecondsLeft(uint32_t nowMs)
{
    return PortMissionRetryStatePromptSecondsLeft(GlobalState(), nowMs);
}

void PortMissionRetryOnCaptureSuccess(uint32_t missionId)
{
    PortMissionRetryStateOnCaptureSuccess(&GlobalState(), missionId);
}

void PortMissionRetryOnCaptureSkipped()
{
    if (GlobalState().loadPending)
        return;
    PortMissionRetryStateOnCaptureSkipped(&GlobalState());
    PortMissionRetryRemoveFiles();
}

void PortMissionRetryOnCaptureSkippedInVehicle()
{
    if (GlobalState().loadPending)
        return;
    PortMissionRetryStateOnCaptureSkippedInVehicle(&GlobalState());
    PortMissionRetryRemoveFiles();
}

void PortMissionRetryOnCaptureFailed()
{
    if (GlobalState().loadPending)
        return;
    PortMissionRetryStateOnCaptureFailed(&GlobalState());
    PortMissionRetryRemoveFiles();
}

void PortMissionRetryRecordLastMission(uint32_t missionId)
{
    PortMissionRetryStateSetLastMission(&GlobalState(), missionId);
}

void PortMissionRetryMarkJustRelaunched(uint32_t missionId)
{
    g_retryCompletedLoads++;
    PortMissionRetryStateOnRelaunchLoaded(&GlobalState(), missionId);
}

bool PortMissionRetryConsumeReplayLaunch(uint32_t missionId)
{
    return PortMissionRetryStateConsumeReplayLaunch(&GlobalState(), missionId);
}

void PortMissionRetryOnFailCommand()
{
    PortMissionRetryStateOnFailCommand(&GlobalState());
}

void PortMissionRetryOnDeatharrestUnwind()
{
    PortMissionRetryStateOnDeatharrestUnwind(&GlobalState());
}

void PortMissionRetryOnMissionCleanup()
{
    PortMissionRetryStateOnMissionCleanup(&GlobalState());
}

void PortMissionRetryOnMissionPassed()
{
    if (GlobalState().loadPending)
        return;
    PortMissionRetryStateOnMissionPassed(&GlobalState());
    PortMissionRetryRemoveFiles();
}

void PortMissionRetryClearSnapshot()
{
    PortMissionRetryStateOnNewGameOrManualLoad(&GlobalState());
    PortMissionRetryRemoveFiles();
}

void PortMissionRetryClearSkippedInVehicle()
{
    PortMissionRetryStateClearSkippedInVehicle(&GlobalState());
}

bool PortMissionRetryUpdateOtherActivity(bool activityActive)
{
    if (!PortMissionRetryStateUpdateOtherActivity(&GlobalState(), activityActive))
        return false;
    PortMissionRetryRemoveFiles();
    return true;
}

void PortMissionRetryOnPauseMenuOpened()
{
    PortMissionRetryStateOnPauseMenuOpened(&GlobalState());
}

void PortMissionRetryDismissPrompt()
{
    PortMissionRetryStateDismissPrompt(&GlobalState());
}

bool PortMissionRetryTickPrompt(const PortMissionRetryTickInput &input)
{
    return PortMissionRetryStateTickPrompt(&GlobalState(), input);
}

bool PortMissionRetryArmLoadPending(uint32_t expectedSaveBytes)
{
    PortMissionRetryState &state = GlobalState();
    if (!PortMissionRetryStateCanShowPauseEntry(state))
        return false;
    PortMissionRetryHeader header;
    memset(&header, 0, sizeof(header));
    if (!PortMissionRetryFileValid(expectedSaveBytes, &header) ||
        !PortMissionRetryStateHeaderMatches(state, header)) {
        PortMissionRetryClearSnapshot();
        return false;
    }
    return PortMissionRetryStateRequestLoad(&state);
}
