#ifndef GTASA_3DS_BANNER_BUILDER_H
#define GTASA_3DS_BANNER_BUILDER_H

#include <stdint.h>

#include <vector>

#include "banner_assets_3ds.h"
#include "banner_repack_3ds.h"

struct PortBannerState {
    bool prompted;
    bool declined;
    int wantedPreset;
    int appliedPreset;
    char appliedVersion[65];
    uint32_t appliedHash;
    char failedVersion[65];
    uint32_t failedAssetSig;
};

enum PortBannerLaunchAction {
    PORT_BANNER_LAUNCH_NONE = 0,
    PORT_BANNER_LAUNCH_PROMPT = 1,
    PORT_BANNER_LAUNCH_RESUME = 2
};

int PortBannerClampPreset(int preset);
const char *PortBannerPresetLocKey(int preset);
const char *PortBannerPresetDescLocKey(int preset);

// Build CBMD and SMDH payloads for a banner preset; preset 0 produces a neutral plaque.
bool PortBannerBuildPayload(const char *gameRootDir, int preset,
                            const char *shortTitle, const char *longTitle, const char *publisher,
                            std::vector<uint8_t> *outCbmd, std::vector<uint8_t> *outSmdh,
                            uint32_t *outHash);

// Read and atomically persist <userDir>/banner-state.ini via PortPersistReplace/Recover.
bool PortBannerLoadState(const char *userDir, PortBannerState *outState);
bool PortBannerSaveState(const char *userDir, const PortBannerState &state);
bool PortBannerMirrorState(const char *otherUserDir, const PortBannerState &state);
bool PortBannerSyncFromOtherRoot(const char *activeUserDir, const char *otherUserDir,
                                 const char *currentVersion, int *outAppliedPreset);
bool PortBannerShouldPromptFirstLaunch(bool installedCia, bool customBrandingBuild,
                                       const char *userDir, int savedPreset);
PortBannerLaunchAction PortBannerEvaluateLaunch(bool installedCia, bool customBrandingBuild,
                                                const char *gameRootDir, const char *userDir,
                                                int savedPreset, const char *currentVersion);

// Inspect a staged release CIA header and decide whether streaming patch or version bump is needed.
bool PortBannerReadCiaTmdVersion(const char *ciaPath, uint16_t *outVersion);
bool PortBannerShouldPatchUpdaterCia(int preset, bool haveInstalledVer, uint16_t installedVer,
                                     bool haveReleaseVer, uint16_t releaseVer);

// High-level console apply and updater streaming CIA patching routines.
PortBannerStatus PortBannerApplySelfRepack(uint64_t titleId, const char *gameRootDir,
                                           const char *userDir, int preset,
                                           const char *appVersion,
                                           PortBannerProgressFn progressCb, void *progressCtx,
                                           uint32_t *outResult);

PortBannerStatus PortBannerPatchAndInstallUpdaterCia(const char *ciaPath, uint64_t titleId,
                                                     const char *gameRootDir, const char *userDir,
                                                     int preset, const char *targetVersion,
                                                     PortBannerProgressFn progressCb, void *progressCtx,
                                                     uint32_t *outResult);

#endif
