#ifndef GTASA_3DS_UPDATER_H
#define GTASA_3DS_UPDATER_H

#include <stddef.h>
#include <stdint.h>

// State machine and background worker interface for checking and installing releases.
enum PortUpdateState {
    PORT_UPDATE_IDLE,
    PORT_UPDATE_CHECKING,
    PORT_UPDATE_UP_TO_DATE,
    PORT_UPDATE_AVAILABLE,
    PORT_UPDATE_DOWNLOADING,
    PORT_UPDATE_VERIFYING,
    PORT_UPDATE_INSTALLING,
    PORT_UPDATE_READY_RESTART,
    PORT_UPDATE_STAGED_CIA,
    PORT_UPDATE_ERROR
};

enum PortUpdateChannel {
    PORT_UPDATE_CHANNEL_STABLE = 0,
    PORT_UPDATE_CHANNEL_UNSTABLE = 1
};

struct PortUpdateStatus {
    PortUpdateState state;
    PortUpdateChannel channel;
    bool isCia;
    bool customBranding;
    bool isDowngrade;
    char currentVersion[65];
    char latestVersion[65];
    char releaseTag[48];
    char assetName[96];
    char detail[160];
    // What to do after a failed install, and the system's code or 0.
    char nextStep[160];
    uint32_t installResult;
    char releaseNotes[512];
    uint32_t bytesDone;
    uint32_t bytesTotal;
};

static inline bool PortUpdateShowsMainMenuEntry(enum PortUpdateState state)
{
    return state == PORT_UPDATE_AVAILABLE ||
           state == PORT_UPDATE_STAGED_CIA ||
           state == PORT_UPDATE_READY_RESTART;
}

typedef enum {
    PORT_UPDATE_BANNER_PASSTHROUGH = 0,
    PORT_UPDATE_BANNER_INSTALLED = 1,
    PORT_UPDATE_BANNER_FAILED = 2,
    PORT_UPDATE_BANNER_CANCELLED = 3
} PortUpdateBannerResult;

typedef void (*PortUpdateBannerStageFn)(enum PortUpdateState state, const char *detail, void *user);
typedef void (*PortUpdateBannerProgressFn)(uint32_t done, uint32_t total, void *user);
typedef int (*PortUpdateBannerCancelFn)(void *user);
typedef PortUpdateBannerResult (*PortUpdateBannerInstallFn)(
    const char *ciaPath, const char *targetVersion,
    PortUpdateBannerStageFn onStage, PortUpdateBannerProgressFn onProgress,
    PortUpdateBannerCancelFn shouldCancel, void *user,
    uint32_t *resultOut, char *errorOut, size_t errorSize);

#ifdef __cplusplus
extern "C" {
#endif

void PortUpdateInit(int argc, char **argv, bool installedCia);
PortUpdateChannel PortUpdateDefaultChannel();
PortUpdateChannel PortUpdateGetChannel();
void PortUpdateSetChannel(PortUpdateChannel channel);
void PortUpdateSetBannerInstallHook(PortUpdateBannerInstallFn hook);
#ifdef __3DS__
PortUpdateBannerResult PortBannerDefaultUpdaterHook(
    const char *ciaPath, const char *targetVersion,
    PortUpdateBannerStageFn onStage, PortUpdateBannerProgressFn onProgress,
    PortUpdateBannerCancelFn shouldCancel, void *user,
    uint32_t *resultOut, char *errorOut, size_t errorSize);
#endif
void PortUpdateStartBackgroundCheck();
void PortUpdateCheckNow();
void PortUpdateStartInstall();
void PortUpdateCancel();
void PortUpdatePoll();
void PortUpdateShutdown();
void PortUpdateGetStatus(PortUpdateStatus *out);
bool PortUpdateHasAvailable();
// Return the running build's version string, as compared against releases.
const char *PortUpdateCurrentVersion();
bool PortUpdateConsumeAutoOpen();
bool PortUpdateAutoRestartReady();
void PortUpdateRequestRestart();
void PortUpdateMarkRestartSkip();
bool PortUpdateRestartPending();
bool PortUpdateSkipInitialBanner();
void PortUpdateFinishRestart(uint64_t titleId);

#ifdef __cplusplus
}
#endif

#endif
