#ifndef GTASA_3DS_FRONTEND_H
#define GTASA_3DS_FRONTEND_H

#include "Game/Core/dma.h"
#include "settings_presets_3ds.h"
#include "ui_typography_3ds.h"

class CMenuManager;
struct sMenuEntry;
struct PortCheatKbLayout;
struct PortCheatKbState;

// Frontend TXD slots that need texture-pool and linear headroom before loading.
enum PortFrontendTxdKind {
    PORT_FRONTEND_TXD_1,
    PORT_FRONTEND_TXD_PC,
    PORT_FRONTEND_TXD_2,
    PORT_FRONTEND_TXD_3
};

// Persisted 3DS display, graphics, HUD, and visual-effect settings.
int32 GetFrameLimit();
void SetFrameLimit(int32 limit);
void PortFrontendChangeFrameLimit(int32 step);

bool8 GetFpsCounter();
void SetFpsCounter(bool8 on);
bool8 GetStereo3D();
void SetStereo3D(bool8 on);

bool8 GetVfxBloom();
void SetVfxBloom(bool8 on);
bool8 GetVfxShadows();
void SetVfxShadows(bool8 on);
bool8 GetVfxRealTimeShadow();
void SetVfxRealTimeShadow(bool8 on);
bool8 GetVfxFragLighting();
void SetVfxFragLighting(bool8 on);
bool8 GetVfxStencilShadows();
void SetVfxStencilShadows(bool8 on);
int32 GetWorldShadows();
void SetWorldShadows(int32 mode);
bool8 GetVfxMatFxEnv();
void SetVfxMatFxEnv(bool8 on);
bool8 GetVfxHeatHaze();
void SetVfxHeatHaze(bool8 on);
int32 GetSkyCut();
void SetSkyCut(int32 mode);
int32 GetMipFilter();
void SetMipFilter(int32 mode);
int32 GetBottomMapRate();
void SetBottomMapRate(int32 rateHz);
int32 GetFontOutline();
void SetFontOutline(int32 ways);
bool8 GetVfxHqTextures();
void SetVfxHqTextures(bool8 on);
bool8 GetVfxGpuSkinning();
void SetVfxGpuSkinning(bool8 on);
int32 GetLighting();
void SetLighting(int32 value);

// Persisted 3DS gameplay world-limit and population density settings.
int32 GetWorldLimits();
void SetWorldLimits(int32 mode);
int32 GetPedDensity();
void SetPedDensity(int32 percent);
int32 GetVehicleDensity();
void SetVehicleDensity(int32 percent);
bool8 GetFarStagger();
void SetFarStagger(bool8 on);

// Hardware-model detection and Graphics/Gameplay preset helpers.
PortConsoleModel PortFrontendConsoleModel();
PortSettingsProfile PortFrontendCurrentSettingsProfile(const CMenuManager *menu);
PortSettingsPreset PortFrontendDetectGraphicsPreset(const CMenuManager *menu);
PortSettingsPreset PortFrontendDetectGameplayPreset();
void PortFrontendApplyGraphicsPreset(CMenuManager *menu, PortSettingsPreset preset);
void PortFrontendApplyGameplayPreset(PortSettingsPreset preset);
void PortFrontendRestoreModelDefaults(CMenuManager *menu);
bool PortFrontendSettingsNeedRestart();

int32 GetBottomScreenMode();
void SetBottomScreenMode(int32 mode);
int32 GetTopHudMode();
void SetTopHudMode(int32 mode);
int32 GetTop2DMode();
void SetTop2DMode(int32 mode);
int32 GetBottomBrightness();
void SetBottomBrightness(int32 level);
int32 GetBannerPreset();
void SetBannerPreset(int32 preset);
int32 GetUpdateChannel();
void SetUpdateChannel(int32 channel);

// Persisted 3DS Circle Pad, C-Stick response curve, and gyroscope aiming settings.
int32 GetCirclePadSensitivity();
void SetCirclePadSensitivity(int32 pct);
int32 GetCStickSensitivity();
void SetCStickSensitivity(int32 pct);
int32 GetCStickDeadzone();
void SetCStickDeadzone(int32 pct);
int32 GetStickCurve();
void SetStickCurve(int32 mode);
int32 GetVehicleCamera();
void SetVehicleCamera(int32 value);
int32 GetFootCamera();
void SetFootCamera(int32 value);
bool GetSwapCStickDpad();
void SetSwapCStickDpad(bool enabled);
bool GetCirclePadPro();
void SetCirclePadPro(bool enabled);
int32 GetTouchDebounce();
void SetTouchDebounce(int32 step);
int32 GetGyroAimMode();
void SetGyroAimMode(int32 mode);
int32 GetGyroSensitivity();
void SetGyroSensitivity(int32 level);

// Bottom-screen card for the control map pages.
struct PortControlMapCard
{
    const char *title;
    char body[512];
    char warning[384];
};

// Describe one row of the button page, or the active stick axes when selection is negative.
void PortFrontendDescribeControlMap(int selection, PortControlMapCard *card);

// Shared frontend typography helpers for 3DS menu screens.
void PortSetMenuTierScale(PortUiFrontendTier tier, bool useLangScale);
void PortPrintFitInBox(float x, float y, char *text, PortUiFrontendTier tier, float maxWidth);

// Dispatch hooks called from Frontend_PC.cpp.
void PortFrontendInitScreens();
void PortFrontendOnLoadSettings(CMenuManager *menu);
bool PortFrontendHandleOption(CMenuManager *menu, uint8 action, int8 leftRight);
bool PortFrontendConsumeSuppressSelect();
void PortFrontendResetDisplayHudDefaults();
void PortFrontendResetGraphicsDefaults();
void PortFrontendResetControlsDefaults();
// Write the learned gyroscope bias to sa.ini when it is due; a write blocks for the SD card.
void PortFrontendStoreGyroBias();
// Ends the gyroscope calibration as soon as its screen is no longer the one shown.
void PortFrontendSyncGyroCalibration(bool inMenu);
bool PortFrontendDrawHelperText(CMenuManager *menu, char *passedHelper);
// Print the build version in the bottom-left corner of the main menu.
void PortFrontendDrawVersionLabel(CMenuManager *menu);
bool8 PortFrontendScanMissionPacks(CMenuManager *menu);
void PortFrontendHandleCancelButton(CMenuManager *menu, bool8 *goBackOneMenu);

// Dispatch hooks called from Frontend.cpp.
void PortFrontendReserveTxdSpace(PortFrontendTxdKind kind);
char *PortFrontendGetScreenTitle(const char *titleKey);
char *PortFrontendGetTextOverride(const char *textKey);
void PortFrontendSetEntryFont(Int8 screen, int8 textType, uint8 action);
bool PortFrontendGetEntryLabel(const CMenuManager *menu, Int32 optionIndex, char **outLabel);
char *PortFrontendGetOptionValue(uint8 action, char *printBuf);
void PortFrontendDrawEntryStrings(CMenuManager *menu, const sMenuEntry &entry, char *mainStr, char *extraStr);
void PortFrontendDrawSlider(CMenuManager *menu, const sMenuEntry &entry);
void PortFrontendPrintRadioStationList(CMenuManager *menu);
// Whether to move up or down now, which repeats while the D-Pad or the stick is held.
bool PortFrontendStepInput(bool up);
void PortFrontendSetDefaultPreferences(CMenuManager *menu, int8 screenToDefault);
bool PortFrontendShouldSaveOnScreenSwitch(int8 prevScreen, int8 newScreen);
void PortFrontendOnScreenSwitch(CMenuManager *menu, int8 prevScreen, int8 newScreen);
bool PortFrontendHasPendingGraphicsEdit();
void PortFrontendDiscardPendingGraphicsEdit();

// Shared Cheats touch-keyboard state and touch hooks bridging frontend and bottom UI.
bool PortCheatsIsKeyboardMode();
const PortCheatKbLayout &PortCheatsKeyboardLayout();
PortCheatKbState &PortCheatsKeyboardState();
bool PortCheatsIsScreenActive();
void PortCheatsHandleTouchDown(int x, int y);
void PortCheatsHandleTouchMove(int x, int y);
void PortCheatsHandleTouchUp(int x, int y);
void PortCheatsHandleTouchCancel();

#endif
