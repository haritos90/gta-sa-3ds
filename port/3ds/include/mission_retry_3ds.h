#ifndef GTASA_3DS_MISSION_RETRY_H
#define GTASA_3DS_MISSION_RETRY_H

#include <stddef.h>
#include <stdint.h>

#include "bottom_pickers_3ds.h"

// Binary snapshot constants for the private pre-mission checkpoint file.
static const char PORT_MISSION_RETRY_MAGIC[4] = {'G', 'S', 'R', 'T'};
static const uint32_t PORT_MISSION_RETRY_VERSION = 1u;
static const uint32_t PORT_MISSION_RETRY_SAVE_BYTES = 0x31800u;
static const uint32_t PORT_MISSION_RETRY_FLAG_WAS_FADED_OUT = 1u << 0;
static const uint32_t PORT_MISSION_RETRY_PROMPT_TIMEOUT_MS = 15000u;
static const uint32_t PORT_MISSION_RETRY_BASE_OFFSET_NULL = 0xFFFFFFFFu;
static const size_t PORT_MISSION_RETRY_THREAD_NAME_LEN = 8;

// Metadata captured at the start of a mission launch before bytecode loads.
struct PortMissionRetryMeta {
    uint32_t missionId;
    uint32_t seekPosition;
    uint32_t starterThreadPcOffset;
    uint32_t starterThreadIndex;
    uint32_t starterThreadBaseOffset;
    char starterThreadName[PORT_MISSION_RETRY_THREAD_NAME_LEN];
    uint32_t flags;
};

// Fixed 64-byte header written ahead of the raw GTA SA save blocks in retry.bin.
struct PortMissionRetryHeader {
    char magic[4];
    uint32_t version;
    uint32_t missionId;
    uint32_t seekPosition;
    uint32_t starterThreadPcOffset;
    uint32_t starterThreadIndex;
    uint32_t starterThreadBaseOffset;
    char starterThreadName[PORT_MISSION_RETRY_THREAD_NAME_LEN];
    uint32_t flags;
    uint32_t saveBytes;
    uint32_t headerSize;
    uint32_t reserved[2];
    uint32_t payloadCrc32;
    uint32_t headerCrc32;
};

enum PortMissionRetryPromptState {
    PORT_MISSION_RETRY_PROMPT_HIDDEN = 0,
    PORT_MISSION_RETRY_PROMPT_ARMED = 1,
    PORT_MISSION_RETRY_PROMPT_VISIBLE = 2
};

enum PortMissionRetryPromptHit {
    PORT_MISSION_RETRY_HIT_NONE = 0,
    PORT_MISSION_RETRY_HIT_CARD = 1,
    PORT_MISSION_RETRY_HIT_RETRY = 2,
    PORT_MISSION_RETRY_HIT_DISMISS = 3
};

struct PortMissionRetryPromptLayout {
    PortBottomRect cardRect;
    PortBottomRect retryRect;
    PortBottomRect dismissRect;
    PortBottomRect progressTrackRect;
};

struct PortMissionRetryTickInput {
    uint32_t nowMs;
    bool inGameplayState;
    bool playerAliveAndPlaying;
    bool screenClear;
    bool inMenu;
    bool onMission;
    bool inCutscene;
    bool widescreenOn;
};

struct PortMissionRetryState {
    bool hasSnapshot;
    bool missionActive;
    bool missionPassedDuringRun;
    bool missionFailedDuringRun;
    bool loadPending;
    bool replaying;
    bool skippedInVehicle;
    bool hasLastMission;
    bool postMissionSawIdle;
    uint32_t snapshotMissionId;
    uint32_t lastMissionId;
    PortMissionRetryPromptState promptState;
    uint32_t promptShownAtMs;
};

// Incremental and one-shot IEEE CRC32 helpers for retry snapshot verification.
uint32_t PortMissionRetryCrc32Init();
uint32_t PortMissionRetryCrc32Update(uint32_t crc, const void *data, size_t size);
uint32_t PortMissionRetryCrc32Finish(uint32_t crc);
uint32_t PortMissionRetryCrc32Compute(const void *data, size_t size);

// Fill and validate the 64-byte snapshot header.
void PortMissionRetryFillHeader(PortMissionRetryHeader *outHeader, const PortMissionRetryMeta &meta, uint32_t saveBytes,
                                uint32_t payloadCrc32);
bool PortMissionRetryValidateHeader(const PortMissionRetryHeader &header, uint32_t expectedSaveBytes);

// Validate an on-disk retry snapshot file header, length, and streaming payload CRC32.
bool PortMissionRetryValidateFile(const char *path, uint32_t expectedSaveBytes, PortMissionRetryHeader *outHeader);

// Pure state-machine transitions for capture, failure, pass, retry, and prompt display.
void PortMissionRetryStateInit(PortMissionRetryState *state);
void PortMissionRetryStateOnCaptureSuccess(PortMissionRetryState *state, uint32_t missionId);
void PortMissionRetryStateOnCaptureSkipped(PortMissionRetryState *state);
void PortMissionRetryStateOnCaptureSkippedInVehicle(PortMissionRetryState *state);
void PortMissionRetryStateOnCaptureFailed(PortMissionRetryState *state);
void PortMissionRetryStateSetLastMission(PortMissionRetryState *state, uint32_t missionId);
void PortMissionRetryStateOnRelaunchLoaded(PortMissionRetryState *state, uint32_t missionId);
bool PortMissionRetryStateConsumeReplayLaunch(PortMissionRetryState *state, uint32_t missionId);
void PortMissionRetryStateOnFailCommand(PortMissionRetryState *state);
void PortMissionRetryStateOnDeatharrestUnwind(PortMissionRetryState *state);
void PortMissionRetryStateOnMissionCleanup(PortMissionRetryState *state);
void PortMissionRetryStateOnMissionPassed(PortMissionRetryState *state);
void PortMissionRetryStateOnNewGameOrManualLoad(PortMissionRetryState *state);
void PortMissionRetryStateClearSkippedInVehicle(PortMissionRetryState *state);
bool PortMissionRetryStateUpdateOtherActivity(PortMissionRetryState *state, bool activityActive);
void PortMissionRetryStateOnPauseMenuOpened(PortMissionRetryState *state);
void PortMissionRetryStateDismissPrompt(PortMissionRetryState *state);
bool PortMissionRetryStateRequestLoad(PortMissionRetryState *state);
bool PortMissionRetryStateConsumeLoadPending(PortMissionRetryState *state);
bool PortMissionRetryStateTickPrompt(PortMissionRetryState *state, const PortMissionRetryTickInput &input);
bool PortMissionRetryStateCanShowPauseEntry(const PortMissionRetryState &state);
bool PortMissionRetryStateIsSkippedInVehicle(const PortMissionRetryState &state);
bool PortMissionRetryStateHeaderMatches(const PortMissionRetryState &state, const PortMissionRetryHeader &header);
bool PortMissionRetryStateIsPromptVisible(const PortMissionRetryState &state);
uint32_t PortMissionRetryStatePromptRemainingMs(const PortMissionRetryState &state, uint32_t nowMs);
int PortMissionRetryStatePromptSecondsLeft(const PortMissionRetryState &state, uint32_t nowMs);

// Bottom-screen failure prompt banner layout and touch hit-testing.
void PortMissionRetryGetPromptLayout(PortMissionRetryPromptLayout *outLayout);
PortMissionRetryPromptHit PortMissionRetryHitTestPrompt(int x, int y);

// Runtime singleton accessors and private user-directory path helpers.
bool PortMissionRetryBuildPath(char *outPath, size_t outSize);
bool PortMissionRetryBuildTempPath(char *outPath, size_t outSize);
bool PortMissionRetryFileValid(uint32_t expectedSaveBytes, PortMissionRetryHeader *outHeader);
void PortMissionRetryRemoveFiles();

bool PortMissionRetryAvailable();
bool PortMissionRetryIsSkippedInVehicle();
bool PortMissionRetryIsMissionActive();
bool PortMissionRetryHeaderMatchesExpected(const PortMissionRetryHeader &header);
bool PortMissionRetryIsLoadPending();
bool PortMissionRetryConsumeLoadPending();
bool PortMissionRetryIsReplaying();
bool PortMissionRetryIsPromptVisible();
uint32_t PortMissionRetryCompletedLoads();
uint32_t PortMissionRetryPromptRemainingMs(uint32_t nowMs);
int PortMissionRetryPromptSecondsLeft(uint32_t nowMs);

void PortMissionRetryOnCaptureSuccess(uint32_t missionId);
void PortMissionRetryOnCaptureSkipped();
void PortMissionRetryOnCaptureSkippedInVehicle();
void PortMissionRetryOnCaptureFailed();
void PortMissionRetryRecordLastMission(uint32_t missionId);
void PortMissionRetryMarkJustRelaunched(uint32_t missionId);
bool PortMissionRetryConsumeReplayLaunch(uint32_t missionId);
void PortMissionRetryOnFailCommand();
void PortMissionRetryOnDeatharrestUnwind();
void PortMissionRetryOnMissionCleanup();
void PortMissionRetryOnMissionPassed();
void PortMissionRetryClearSnapshot();
void PortMissionRetryClearSkippedInVehicle();
bool PortMissionRetryUpdateOtherActivity(bool activityActive);
void PortMissionRetryOnPauseMenuOpened();
void PortMissionRetryDismissPrompt();
bool PortMissionRetryTickPrompt(const PortMissionRetryTickInput &input);
bool PortMissionRetryArmLoadPending(uint32_t expectedSaveBytes);

// Game-facing trigger implemented in frontend_3ds.cpp (reloads retry.bin via clean restart).
bool PortMissionRetryRequest();

#endif
