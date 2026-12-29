#ifndef GTASA_3DS_BOTTOM_UI_H
#define GTASA_3DS_BOTTOM_UI_H

#include "bottom_ui_state_3ds.h"

void PortBottomUiInit();
void PortBottomUiSyncState(bool uiReady, bool inMenu, bool inGameplayScene, int screenMode, int topHudMode);
void PortBottomUiOnMenuTransition(bool menuOpen);
void PortBottomUiClearForTransition();
void PortBottomUiSetScreenMode(int mode);
void PortBottomUiSetTopHudMode(int mode);
int PortBottomUiGetScreenMode();
int PortBottomUiGetTopHudMode();
bool PortBottomUiIsDiagActive();
bool PortBottomUiIsPoolViewActive();
bool PortBottomUiIsRetryBannerActive(void);
void PortBottomUiResetForMenu();
// Call after a death or an arrest has moved the player.
void PortBottomUiFollowPlayer();
void PortBottomUiMarkDirty(void);
void PortBottomUiSetMovingMapRateHz(int hz);
int PortBottomUiGetMovingMapRateHz();

bool PortHudShouldHideTopRadar();
bool PortHudShouldHideTopStats();
bool PortBottomUiGetMapStreamWindow(float *outOriginX, float *outOriginY, float *outRange, bool *outRotated,
                                    float *outAspectRatio);

void PortBottomUiTouchDown(int x, int y);
void PortBottomUiTouchMove(int x, int y);
void PortBottomUiTouchUp(int x, int y);
void PortBottomUiTouchCancel();
// Merge the held on-screen stick into raw Circle Pad and C-Stick axes.
void PortBottomUiMergeTouchSticks(int *ioLeftX, int *ioLeftY, int *ioRightX, int *ioRightY);
struct Port3dsInputState;
// Merge active Old 3DS touch controls into input buttons and C-Stick axes.
// Returns extra control-map function bits to run alongside mapped physical buttons.
unsigned PortBottomUiOldLayoutInput(Port3dsInputState *input);

void PortBottomUiRender();

#endif
