#include "bottom_ui_state_3ds.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "data_root_3ds.h"
#include "gyro_3ds.h"
#include "loc_3ds.h"

namespace {

const float ZOOM_PRESETS[] = {120.0f, 180.0f, 260.0f, 380.0f, 560.0f, 900.0f};
const int ZOOM_PRESET_COUNT = (int)(sizeof(ZOOM_PRESETS) / sizeof(ZOOM_PRESETS[0]));
PortBottomRect g_activeMapOverlays[PORT_BOTTOM_MAX_MAP_OVERLAYS];
int g_activeMapOverlayCount = 0;
float g_activeMapFrameInsetPx = 0.0f;
float g_activeMapFrameCornerRadiusPx = 0.0f;

PortBottomRect MakeRect(int x0, int y0, int x1, int y1)
{
    PortBottomRect r;
    r.x0 = x0;
    r.y0 = y0;
    r.x1 = x1;
    r.y1 = y1;
    return r;
}

bool IsLockedWeaponHit(const PortBottomUiState &state, PortBottomHitId id)
{
    return state.weaponsLocked && (id == PORT_BOTTOM_HIT_WEAPON_PREV || id == PORT_BOTTOM_HIT_WEAPON_NEXT ||
                                   id == PORT_BOTTOM_HIT_WEAPON_ICON || id == PORT_BOTTOM_HIT_QUICK_WEAPONS);
}

void AddButton(PortBottomLayout *layout, PortBottomHitId id, int x0, int y0, int x1, int y1, bool overlayOnMap,
               bool enabled)
{
    if (!layout || layout->buttonCount >= PORT_BOTTOM_MAX_BUTTONS)
        return;
    PortBottomButton &btn = layout->buttons[layout->buttonCount++];
    btn.id = id;
    btn.rect = MakeRect(x0, y0, x1, y1);
    btn.overlayOnMap = overlayOnMap;
    btn.enabled = enabled;
}

PortBottomAction HitToAction(PortBottomHitId id)
{
    switch (id) {
    case PORT_BOTTOM_HIT_ZOOM_OUT:
        return PORT_BOTTOM_ACT_ZOOM_OUT;
    case PORT_BOTTOM_HIT_ZOOM_IN:
        return PORT_BOTTOM_ACT_ZOOM_IN;
    case PORT_BOTTOM_HIT_CENTER:
        return PORT_BOTTOM_ACT_CENTER;
    case PORT_BOTTOM_HIT_FULL_TOGGLE:
        return PORT_BOTTOM_ACT_TOGGLE_FULL;
    case PORT_BOTTOM_HIT_CLEAR_WP:
        return PORT_BOTTOM_ACT_CLEAR_WP;
    case PORT_BOTTOM_HIT_WEAPON_PREV:
        return PORT_BOTTOM_ACT_WEAPON_PREV;
    case PORT_BOTTOM_HIT_WEAPON_NEXT:
        return PORT_BOTTOM_ACT_WEAPON_NEXT;
    case PORT_BOTTOM_HIT_WEAPON_ICON:
    case PORT_BOTTOM_HIT_QUICK_WEAPONS:
        return PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER;
    case PORT_BOTTOM_HIT_RADIO_CARD:
    case PORT_BOTTOM_HIT_QUICK_RADIO:
        return PORT_BOTTOM_ACT_OPEN_RADIO_PICKER;
    case PORT_BOTTOM_HIT_PICKER_CLOSE:
        return PORT_BOTTOM_ACT_CLOSE_PICKER;
    case PORT_BOTTOM_HIT_DIAG:
        return PORT_BOTTOM_ACT_OPEN_DIAG;
    case PORT_BOTTOM_HIT_DIAG_EXIT:
        return PORT_BOTTOM_ACT_EXIT_DIAG;
    default:
        return PORT_BOTTOM_ACT_NONE;
    }
}

void ViewportScale(const PortBottomRect &viewport, float *outCx, float *outCy, float *outScale)
{
    float w = (float)(viewport.x1 - viewport.x0);
    float h = (float)(viewport.y1 - viewport.y0);
    float maxDim = w > h ? w : h;
    *outCx = 0.5f * (float)(viewport.x0 + viewport.x1);
    *outCy = 0.5f * (float)(viewport.y0 + viewport.y1);
    *outScale = maxDim > 0.0f ? 0.5f * maxDim : 1.0f;
}

void PopulateHeaderAndDiag(PortBottomLayout *layout, bool diagCompiled)
{
    layout->hasHeader = true;
    layout->headerRect = MakeRect(0, 0, PORT_BOTTOM_SCREEN_WIDTH, 28);
    layout->districtX = 8;
    layout->districtY = 4;
    layout->districtMaxWidth = diagCompiled ? 196 : 252;
    layout->rangeX = diagCompiled ? 256 : 312;
    layout->rangeY = 9;
    layout->rangeRightAlign = true;
    layout->rangeMaxWidth = 44;
    if (diagCompiled)
        AddButton(layout, PORT_BOTTOM_HIT_DIAG, 264, 0, PORT_BOTTOM_SCREEN_WIDTH, 28, false, true);
}

void PopulateSplitFooter(PortBottomLayout *layout, bool radioTunable, int radioX0, int radioSingleCx, int radioMaxW)
{
    layout->hasFooter = true;
    layout->footerRect = MakeRect(0, 208, PORT_BOTTOM_SCREEN_WIDTH, PORT_BOTTOM_SCREEN_HEIGHT);
    AddButton(layout, PORT_BOTTOM_HIT_ZOOM_OUT, 0, 208, 32, 240, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_ZOOM_IN, 32, 208, 64, 240, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_CENTER, 64, 208, 136, 240, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_FULL_TOGGLE, 136, 208, 192, 240, false, true);

    layout->radioRect = MakeRect(radioX0, 208, PORT_BOTTOM_SCREEN_WIDTH, PORT_BOTTOM_SCREEN_HEIGHT);
    layout->radioSingleCenterX = radioSingleCx;
    layout->radioSingleY = 218;
    layout->radioLine1X = radioSingleCx;
    layout->radioLine1Y = 210;
    layout->radioLine2X = radioSingleCx;
    layout->radioLine2Y = 224;
    layout->radioMaxWidth = radioMaxW;
    if (radioTunable)
        AddButton(layout, PORT_BOTTOM_HIT_RADIO_CARD, radioX0, 208, PORT_BOTTOM_SCREEN_WIDTH, PORT_BOTTOM_SCREEN_HEIGHT,
                  false, true);
}

void PopulateWeaponSlot(PortBottomLayout *layout, int prevX0)
{
    const int iconHitX0 = prevX0 + 28;
    const int iconHitX1 = iconHitX0 + 56;
    const int nextX1 = iconHitX1 + 28;
    AddButton(layout, PORT_BOTTOM_HIT_WEAPON_PREV, prevX0, 32, iconHitX0, 88, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_WEAPON_ICON, iconHitX0, 32, iconHitX1, 88, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_WEAPON_NEXT, iconHitX1, 32, nextX1, 88, false, true);
    layout->weaponIconRect = MakeRect(iconHitX0 + 6, 32, iconHitX1 - 6, 76);
}

void PopulateMapPickerPills(PortBottomLayout *layout, bool diagCompiled, bool radioTunable)
{
    // Place quick picker pills below the top-right diagnostic trigger when present.
    const int pillY0 = diagCompiled ? 42 : 10;
    const int pillY1 = pillY0 + 28;
    if (radioTunable)
        AddButton(layout, PORT_BOTTOM_HIT_QUICK_RADIO, 234, pillY0, 270, pillY1, true, true);
    AddButton(layout, PORT_BOTTOM_HIT_QUICK_WEAPONS, 274, pillY0, 310, pillY1, true, true);
}

// Fill the 80-pixel column right of a full-height square map with its controls.
void PopulateMapSidePanel(PortBottomLayout *layout, bool diagCompiled, bool radioTunable)
{
    layout->mapViewport = MakeRect(0, 0, PORT_BOTTOM_SCREEN_HEIGHT, PORT_BOTTOM_SCREEN_HEIGHT);
    if (diagCompiled)
        AddButton(layout, PORT_BOTTOM_HIT_DIAG, 244, 10, 316, 38, false, true);
    // Place quick picker pills below the diagnostic trigger when present.
    const int pillY0 = diagCompiled ? 42 : 10;
    const int pillY1 = pillY0 + 28;
    if (radioTunable)
        AddButton(layout, PORT_BOTTOM_HIT_QUICK_RADIO, 244, pillY0, 278, pillY1, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_QUICK_WEAPONS, 282, pillY0, 316, pillY1, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_ZOOM_OUT, 244, 106, 280, 134, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_ZOOM_IN, 280, 106, 316, 134, false, true);
    AddButton(layout, PORT_BOTTOM_HIT_CENTER, 244, 134, 316, 162, false, true);
}

}  // namespace

void PortBottomStateInit(PortBottomUiState &state, bool diagCompiled)
{
    memset(&state, 0, sizeof(state));
    state.screenMode = PORT_BOTTOM_MODE_FULL_MAP;
    state.topHudMode = PORT_TOP_HUD_AUTO;
    state.gameplayStarted = false;
    state.inMenu = false;
    state.inGameplayScene = false;
    state.poolActive = false;
    state.diagCompiled = diagCompiled;
    state.diagActive = false;
    state.fullMapOverride = false;
    state.waypointActive = false;
    state.radioTunable = false;
    state.mapRange = PORT_BOTTOM_MAP_DEFAULT_RANGE;
    state.mapOriginX = 0.0f;
    state.mapOriginY = 0.0f;
    state.followPlayer = true;
    state.rotateWithCamera = true;
    state.pointerDown = false;
    state.pressedHit = PORT_BOTTOM_HIT_NONE;
    state.touchActionCounter = 0;
    state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
    state.pendingSelectionValue = -1;
    state.carriedWeaponMask = 1u;
    state.activeWeaponSlot = 0;
    state.activeRadioStation = PORT_RADIO_STATION_OFF;
    state.pressedPickerValue = -1;
}

int PortBottomClampScreenMode(int mode)
{
    if (mode < PORT_BOTTOM_MODE_FULL_MAP || mode >= PORT_BOTTOM_MODE_COUNT)
        return PORT_BOTTOM_MODE_FULL_MAP;
    return mode;
}

int PortBottomDefaultScreenMode(bool isOld3ds)
{
    return isOld3ds ? PORT_BOTTOM_MODE_OLD_3DS : PORT_BOTTOM_MODE_FULL_MAP;
}

int PortBottomClampTopHudMode(int mode)
{
    if (mode < PORT_TOP_HUD_AUTO || mode > PORT_TOP_HUD_MINIMAL)
        return PORT_TOP_HUD_AUTO;
    return mode;
}

float PortBottomClampRange(float range)
{
    if (range < PORT_BOTTOM_MAP_MIN_RANGE)
        return PORT_BOTTOM_MAP_MIN_RANGE;
    if (range > PORT_BOTTOM_MAP_MAX_RANGE)
        return PORT_BOTTOM_MAP_MAX_RANGE;
    return range;
}

float PortBottomClampWorldCoord(float coord)
{
    if (coord < -PORT_BOTTOM_WORLD_HALF_SIZE)
        return -PORT_BOTTOM_WORLD_HALF_SIZE;
    if (coord > PORT_BOTTOM_WORLD_HALF_SIZE)
        return PORT_BOTTOM_WORLD_HALF_SIZE;
    return coord;
}

float PortBottomStepZoom(float current, int delta)
{
    float clamped = PortBottomClampRange(current);
    if (delta < 0) {
        // Zoom in shrinks visible world range down to the nearest lower preset.
        for (int i = ZOOM_PRESET_COUNT - 1; i >= 0; i--) {
            if (ZOOM_PRESETS[i] < clamped - 1.0f)
                return ZOOM_PRESETS[i];
        }
        return PORT_BOTTOM_MAP_MIN_RANGE;
    }
    if (delta > 0) {
        // Zoom out expands visible world range up to the nearest higher preset.
        for (int i = 0; i < ZOOM_PRESET_COUNT; i++) {
            if (ZOOM_PRESETS[i] > clamped + 1.0f)
                return ZOOM_PRESETS[i];
        }
        return PORT_BOTTOM_MAP_MAX_RANGE;
    }
    return clamped;
}

void PortBottomStateSetScreenMode(PortBottomUiState &state, int mode)
{
    int cleanMode = PortBottomClampScreenMode(mode);
    if (state.screenMode != cleanMode) {
        state.screenMode = cleanMode;
        state.fullMapOverride = false;
        if (state.overlayMode != PORT_BOTTOM_OVERLAY_NONE) {
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
        }
    }
    PortBottomSanitizeOverlay(state);
}

void PortBottomStateSetTopHudMode(PortBottomUiState &state, int mode)
{
    state.topHudMode = PortBottomClampTopHudMode(mode);
}

PortBottomUiView PortBottomResolveView(const PortBottomUiState &state)
{
    if (state.diagActive)
        return PORT_BOTTOM_VIEW_NONE;
    if (!state.gameplayStarted)
        return PORT_BOTTOM_VIEW_NONE;
    if (state.inMenu)
        return PORT_BOTTOM_VIEW_MENU;
    if (state.screenMode == PORT_BOTTOM_MODE_OFF)
        return PORT_BOTTOM_VIEW_NONE;
    if (!state.inGameplayScene)
        return PORT_BOTTOM_VIEW_IDLE;
    if (state.poolActive)
        return PORT_BOTTOM_VIEW_POOL;
    if (state.screenMode == PORT_BOTTOM_MODE_FULL_MAP)
        return PORT_BOTTOM_VIEW_FULL_MAP;
    if (state.fullMapOverride)
        return PORT_BOTTOM_VIEW_EXPANDED_MAP;
    if (state.screenMode == PORT_BOTTOM_MODE_PANORAMA)
        return PORT_BOTTOM_VIEW_PANORAMA;
    if (state.screenMode == PORT_BOTTOM_MODE_TOUCH_STICKS)
        return PORT_BOTTOM_VIEW_TOUCH_STICKS;
    if (state.screenMode == PORT_BOTTOM_MODE_OLD_3DS)
        return state.swapCStickDpad ? PORT_BOTTOM_VIEW_OLD_3DS_DPAD : PORT_BOTTOM_VIEW_OLD_3DS;
    if (state.screenMode == PORT_BOTTOM_MODE_SHOULDER_MAP)
        return PORT_BOTTOM_VIEW_SHOULDER_MAP;
    return PORT_BOTTOM_VIEW_GROVE_SPLIT;
}

PortBottomOverlayMode PortBottomResolveOverlay(const PortBottomUiState &state)
{
    const PortBottomUiView view = PortBottomResolveView(state);
    if (!PortBottomViewHasMap(view))
        return PORT_BOTTOM_OVERLAY_NONE;
    if (state.overlayMode == PORT_BOTTOM_OVERLAY_RADIO)
        return state.radioTunable ? PORT_BOTTOM_OVERLAY_RADIO : PORT_BOTTOM_OVERLAY_NONE;
    if (state.overlayMode == PORT_BOTTOM_OVERLAY_WEAPONS)
        return state.weaponsLocked ? PORT_BOTTOM_OVERLAY_NONE : PORT_BOTTOM_OVERLAY_WEAPONS;
    return PORT_BOTTOM_OVERLAY_NONE;
}

void PortBottomSanitizeOverlay(PortBottomUiState &state)
{
    const PortBottomOverlayMode resolved = PortBottomResolveOverlay(state);
    if (state.overlayMode != resolved) {
        state.overlayMode = resolved;
        state.pendingSelectionValue = -1;
        state.pressedPickerValue = -1;
        state.touchActionCounter++;
        if (state.pointerDown &&
            (state.pressedHit == PORT_BOTTOM_HIT_PICKER_TILE || state.pressedHit == PORT_BOTTOM_HIT_PICKER_CLOSE)) {
            PortBottomTouchCancel(state);
        }
    }
}

bool PortBottomBuildActivePickerLayout(const PortBottomUiState &state, PortBottomPickerLayout *outLayout)
{
    if (!outLayout)
        return false;
    const PortBottomOverlayMode overlay = PortBottomResolveOverlay(state);
    if (overlay == PORT_BOTTOM_OVERLAY_WEAPONS) {
        PortBottomBuildWeaponPickerLayout(state.carriedWeaponMask, state.activeWeaponSlot, outLayout);
        return true;
    }
    if (overlay == PORT_BOTTOM_OVERLAY_RADIO) {
        PortBottomBuildRadioPickerLayout(state.activeRadioStation, state.hasUserTracks, outLayout);
        return true;
    }
    return false;
}

bool PortBottomViewHasMap(PortBottomUiView view)
{
    return view == PORT_BOTTOM_VIEW_FULL_MAP || view == PORT_BOTTOM_VIEW_GROVE_SPLIT ||
           view == PORT_BOTTOM_VIEW_PANORAMA || view == PORT_BOTTOM_VIEW_EXPANDED_MAP ||
           view == PORT_BOTTOM_VIEW_TOUCH_STICKS || view == PORT_BOTTOM_VIEW_OLD_3DS ||
           view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD || view == PORT_BOTTOM_VIEW_SHOULDER_MAP;
}

bool PortBottomViewHasHud(PortBottomUiView view)
{
    return view == PORT_BOTTOM_VIEW_GROVE_SPLIT || view == PORT_BOTTOM_VIEW_PANORAMA ||
           view == PORT_BOTTOM_VIEW_TOUCH_STICKS || view == PORT_BOTTOM_VIEW_OLD_3DS ||
           view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD || view == PORT_BOTTOM_VIEW_SHOULDER_MAP;
}

bool PortBottomWantsGpuOutput(const PortBottomUiState &state)
{
    return PortBottomResolveView(state) != PORT_BOTTOM_VIEW_NONE;
}

bool PortBottomWantsDiagConsole(const PortBottomUiState &state)
{
    if (!state.diagCompiled)
        return false;
    return !state.gameplayStarted || state.diagActive;
}

bool PortBottomShouldHideTopRadar(const PortBottomUiState &state)
{
    if (state.screenMode == PORT_BOTTOM_MODE_OFF)
        return false;
    PortBottomUiView view = PortBottomResolveView(state);
    if (!PortBottomViewHasMap(view))
        return false;
    return state.topHudMode != PORT_TOP_HUD_FULL;
}

bool PortBottomShouldHideTopStats(const PortBottomUiState &state)
{
    if (state.screenMode == PORT_BOTTOM_MODE_OFF)
        return false;
    PortBottomUiView view = PortBottomResolveView(state);
    if (!PortBottomViewHasMap(view))
        return false;
    if (state.topHudMode == PORT_TOP_HUD_FULL)
        return false;
    if (state.topHudMode == PORT_TOP_HUD_MINIMAL)
        return true;
    return PortBottomViewHasHud(view);
}

PortBottomRect PortBottomDiagExitRect()
{
    return MakeRect(256, 0, PORT_BOTTOM_SCREEN_WIDTH, 32);
}

bool PortBottomRectContains(const PortBottomRect &rect, int x, int y)
{
    return x >= rect.x0 && x < rect.x1 && y >= rect.y0 && y < rect.y1;
}

void PortBottomGetLayout(PortBottomUiView view, bool diagCompiled, bool waypointActive, bool radioTunable,
                         PortBottomLayout *outLayout)
{
    if (!outLayout)
        return;
    memset(outLayout, 0, sizeof(*outLayout));
    outLayout->view = view;
    outLayout->starsPerRow = PORT_BOTTOM_WANTED_STARS;

    if (view == PORT_BOTTOM_VIEW_FULL_MAP) {
        outLayout->hasMap = true;
        outLayout->hasFloatingPill = true;
        outLayout->mapViewport = MakeRect(0, 0, PORT_BOTTOM_SCREEN_WIDTH, PORT_BOTTOM_SCREEN_HEIGHT);
        outLayout->districtX = 15;
        outLayout->districtY = 11;
        const int rightLimit = radioTunable ? 230 : (diagCompiled ? 253 : 270);
        outLayout->districtMaxWidth = rightLimit - outLayout->districtX - 8;
        outLayout->rangeX = 15;
        outLayout->rangeY = 32;
        outLayout->rangeRightAlign = false;
        outLayout->rangeMaxWidth = 80;

        AddButton(outLayout, PORT_BOTTOM_HIT_ZOOM_OUT, 11, 201, 43, 229, true, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_ZOOM_IN, 43, 201, 75, 229, true, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_CENTER, 75, 201, 151, 229, true, true);
        if (waypointActive) {
            AddButton(outLayout, PORT_BOTTOM_HIT_CLEAR_WP, 151, 201, 215, 229, true, true);
            outLayout->footerRect = MakeRect(11, 201, 215, 229);
        } else {
            outLayout->footerRect = MakeRect(11, 201, 151, 229);
        }
        if (diagCompiled)
            AddButton(outLayout, PORT_BOTTOM_HIT_DIAG, 257, 10, 309, 38, true, true);
        PopulateMapPickerPills(outLayout, diagCompiled, radioTunable);
        return;
    }

    if (view == PORT_BOTTOM_VIEW_GROVE_SPLIT) {
        outLayout->hasMap = true;
        outLayout->hasHud = true;
        PopulateHeaderAndDiag(outLayout, diagCompiled);
        outLayout->mapViewport = MakeRect(6, 28, 186, 208);

        PopulateWeaponSlot(outLayout, 200);
        outLayout->healthBar = MakeRect(204, 96, 312, 108);
        outLayout->armourBar = MakeRect(204, 112, 312, 124);
        outLayout->oxygenBar = MakeRect(204, 128, 312, 140);
        outLayout->clockRect = MakeRect(204, 145, 312, 160);
        outLayout->cashRect = MakeRect(204, 165, 312, 180);

        const int stars[PORT_BOTTOM_WANTED_STARS] = {210, 229, 248, 267, 286, 305};
        for (int i = 0; i < PORT_BOTTOM_WANTED_STARS; i++)
            outLayout->starCenterX[i] = stars[i];
        outLayout->starY = 188;

        PopulateSplitFooter(outLayout, radioTunable, 200, 260, 104);
        return;
    }

    if (view == PORT_BOTTOM_VIEW_PANORAMA) {
        outLayout->hasMap = true;
        outLayout->hasHud = true;
        PopulateHeaderAndDiag(outLayout, diagCompiled);

        outLayout->mapViewport = MakeRect(70, 28, 250, 208);

        AddButton(outLayout, PORT_BOTTOM_HIT_WEAPON_ICON, 7, 34, 63, 92, false, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_WEAPON_PREV, 4, 96, 34, 126, false, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_WEAPON_NEXT, 36, 96, 66, 126, false, true);
        outLayout->weaponIconRect = MakeRect(13, 34, 57, 78);
        outLayout->clockRect = MakeRect(4, 140, 66, 156);
        outLayout->cashRect = MakeRect(4, 166, 66, 181);

        outLayout->healthBar = MakeRect(256, 40, 314, 52);
        outLayout->armourBar = MakeRect(256, 58, 314, 70);
        outLayout->oxygenBar = MakeRect(256, 76, 314, 88);
        const int stars[PORT_BOTTOM_WANTED_STARS] = {266, 285, 304, 266, 285, 304};
        for (int i = 0; i < PORT_BOTTOM_WANTED_STARS; i++)
            outLayout->starCenterX[i] = stars[i];
        outLayout->starY = 100;
        outLayout->starsPerRow = 3;
        outLayout->starRowStep = 18;

        PopulateSplitFooter(outLayout, radioTunable, 192, 256, 112);
        return;
    }

    if (view == PORT_BOTTOM_VIEW_EXPANDED_MAP) {
        outLayout->hasMap = true;
        PopulateMapSidePanel(outLayout, diagCompiled, radioTunable);
        outLayout->rangeX = 15;
        outLayout->rangeY = 12;
        outLayout->rangeRightAlign = false;
        outLayout->rangeMaxWidth = 80;
        outLayout->footerRect = MakeRect(244, 106, 316, 218);
        AddButton(outLayout, PORT_BOTTOM_HIT_CLEAR_WP, 244, 162, 316, 190, false, waypointActive);
        AddButton(outLayout, PORT_BOTTOM_HIT_FULL_TOGGLE, 244, 190, 316, 218, false, true);
        return;
    }

    if (view == PORT_BOTTOM_VIEW_TOUCH_STICKS) {
        outLayout->hasMap = true;
        outLayout->hasHud = true;
        outLayout->mapViewport = MakeRect(0, 0, PORT_TOUCH_STICK_TOP, PORT_TOUCH_STICK_TOP);
        outLayout->districtX = 128;
        outLayout->districtY = 2;
        outLayout->districtMaxWidth = diagCompiled ? 132 : 184;
        outLayout->rangeX = 128;
        outLayout->rangeY = 19;
        outLayout->rangeMaxWidth = 44;
        if (diagCompiled)
            AddButton(outLayout, PORT_BOTTOM_HIT_DIAG, 264, 0, PORT_BOTTOM_SCREEN_WIDTH, 28, false, true);

        PopulateWeaponSlot(outLayout, 122);
        outLayout->healthBar = MakeRect(240, 34, 312, 44);
        outLayout->armourBar = MakeRect(240, 48, 312, 58);
        outLayout->oxygenBar = MakeRect(240, 62, 312, 72);
        outLayout->clockRect = MakeRect(240, 77, 312, 92);
        outLayout->cashRect = MakeRect(128, 100, 214, 115);
        const int stars[PORT_BOTTOM_WANTED_STARS] = {228, 244, 260, 276, 292, 308};
        for (int i = 0; i < PORT_BOTTOM_WANTED_STARS; i++)
            outLayout->starCenterX[i] = stars[i];
        outLayout->starY = 100;

        // Map and radio controls fill the gap between the two stick zones.
        const int gapX0 = PORT_TOUCH_STICK_ZONE_WIDTH;
        const int gapX1 = PORT_BOTTOM_SCREEN_WIDTH - PORT_TOUCH_STICK_ZONE_WIDTH;
        outLayout->footerRect = MakeRect(gapX0, PORT_TOUCH_STICK_TOP, gapX1, PORT_BOTTOM_SCREEN_HEIGHT);
        AddButton(outLayout, PORT_BOTTOM_HIT_ZOOM_OUT, gapX0, 122, 160, 150, false, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_ZOOM_IN, 160, 122, gapX1, 150, false, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_CENTER, gapX0, 150, gapX1, 178, false, true);
        AddButton(outLayout, PORT_BOTTOM_HIT_FULL_TOGGLE, gapX0, 178, gapX1, 206, false, true);
        outLayout->radioRect = MakeRect(gapX0, 208, gapX1, PORT_BOTTOM_SCREEN_HEIGHT);
        outLayout->radioSingleCenterX = 160;
        outLayout->radioSingleY = 218;
        outLayout->radioLine1X = 160;
        outLayout->radioLine1Y = 210;
        outLayout->radioLine2X = 160;
        outLayout->radioLine2Y = 224;
        outLayout->radioMaxWidth = 80;
        if (radioTunable)
            AddButton(outLayout, PORT_BOTTOM_HIT_RADIO_CARD, gapX0, 208, gapX1, PORT_BOTTOM_SCREEN_HEIGHT, false, true);
        return;
    }

    if (view == PORT_BOTTOM_VIEW_OLD_3DS || view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD ||
        view == PORT_BOTTOM_VIEW_SHOULDER_MAP) {
        const int bandY0 = PORT_OLD_LAYOUT_STRIP_BOTTOM;
        const int mapW = view == PORT_BOTTOM_VIEW_SHOULDER_MAP
                             ? PORT_BOTTOM_SCREEN_WIDTH
                             : (view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD ? PORT_OLD_LAYOUT_DPAD_MAP_WIDTH
                                                                      : PORT_OLD_LAYOUT_MAP_SIDE);
        outLayout->hasMap = true;
        outLayout->hasHud = true;
        outLayout->mapViewport = MakeRect(0, PORT_OLD_LAYOUT_HUD_BOTTOM, mapW, PORT_BOTTOM_SCREEN_HEIGHT);
        AddButton(outLayout, PORT_BOTTOM_HIT_WEAPON_ICON, 0, bandY0, 106, PORT_OLD_LAYOUT_HUD_BOTTOM, false, true);
        // Tapping the minimap opens the expanded map with zoom and waypoint controls.
        AddButton(outLayout, PORT_BOTTOM_HIT_FULL_TOGGLE, 0, PORT_OLD_LAYOUT_HUD_BOTTOM, mapW,
                  PORT_BOTTOM_SCREEN_HEIGHT, true, true);
        outLayout->weaponIconRect = MakeRect(4, 35, 40, 71);
        outLayout->healthBar = MakeRect(112, 37, 212, 47);
        outLayout->armourBar = MakeRect(112, 49, 212, 59);
        outLayout->oxygenBar = MakeRect(112, 61, 212, 71);
        outLayout->clockRect = MakeRect(220, 36, 316, 46);
        outLayout->cashRect = MakeRect(220, 61, 316, 71);
        for (int i = 0; i < PORT_BOTTOM_WANTED_STARS; i++)
            outLayout->starCenterX[i] = 224 + 17 * i;
        outLayout->starY = 49;
        return;
    }

    if (view == PORT_BOTTOM_VIEW_IDLE || view == PORT_BOTTOM_VIEW_MENU) {
        outLayout->statusPanel = MakeRect(0, 0, PORT_BOTTOM_SCREEN_WIDTH, PORT_BOTTOM_SCREEN_HEIGHT);
        if (diagCompiled)
            AddButton(outLayout, PORT_BOTTOM_HIT_DIAG, 264, 0, PORT_BOTTOM_SCREEN_WIDTH, 28, false, true);
    }
}

PortBottomHitId PortBottomHitTest(PortBottomUiView view, bool diagCompiled, bool waypointActive, bool radioTunable, int x,
                                  int y)
{
    if (view == PORT_BOTTOM_VIEW_NONE)
        return PORT_BOTTOM_HIT_NONE;

    PortBottomLayout layout;
    PortBottomGetLayout(view, diagCompiled, waypointActive, radioTunable, &layout);
    for (int i = 0; i < layout.buttonCount; i++) {
        if (layout.buttons[i].enabled && PortBottomRectContains(layout.buttons[i].rect, x, y))
            return layout.buttons[i].id;
    }
    if (layout.hasMap && PortBottomRectContains(layout.mapViewport, x, y))
        return PORT_BOTTOM_HIT_MAP_VIEWPORT;
    if (view == PORT_BOTTOM_VIEW_TOUCH_STICKS && PortTouchStickAt(x, y) != PORT_TOUCH_STICK_NONE)
        return PORT_BOTTOM_HIT_TOUCH_STICK;
    return PORT_BOTTOM_HIT_NONE;
}

bool PortBottomFindButtonRect(const PortBottomLayout &layout, PortBottomHitId id, PortBottomRect *outRect)
{
    for (int i = 0; i < layout.buttonCount; i++) {
        if (layout.buttons[i].id == id) {
            if (outRect)
                *outRect = layout.buttons[i].rect;
            return true;
        }
    }
    return false;
}

bool PortBottomComputeMapPickerClearance(const PortBottomLayout &layout, PortBottomRect *outRect)
{
    PortBottomRect wpnRect;
    PortBottomRect radRect;
    const bool hasWpn = PortBottomFindButtonRect(layout, PORT_BOTTOM_HIT_QUICK_WEAPONS, &wpnRect);
    const bool hasRad = PortBottomFindButtonRect(layout, PORT_BOTTOM_HIT_QUICK_RADIO, &radRect);
    if (!hasWpn && !hasRad)
        return false;

    PortBottomRect combined = hasWpn ? wpnRect : radRect;
    if (hasWpn && hasRad) {
        if (radRect.x0 < combined.x0)
            combined.x0 = radRect.x0;
        if (radRect.y0 < combined.y0)
            combined.y0 = radRect.y0;
        if (radRect.x1 > combined.x1)
            combined.x1 = radRect.x1;
        if (radRect.y1 > combined.y1)
            combined.y1 = radRect.y1;
    }
    if (outRect)
        *outRect = combined;
    return true;
}

bool PortBottomGetAircraftCardRects(PortBottomUiView view, bool diagCompiled, PortBottomRect *outAlt,
                                    PortBottomRect *outHorizon)
{
    // Cards sit inside the map frame, clear of the controls drawn over the map.
    if (view == PORT_BOTTOM_VIEW_FULL_MAP) {
        *outAlt = MakeRect(287, diagCompiled ? 74 : 40, 309, 218);
        *outHorizon = MakeRect(218, 165, 283, 229);
    } else if (view == PORT_BOTTOM_VIEW_EXPANDED_MAP) {
        *outAlt = MakeRect(206, 40, 228, 200);
        *outHorizon = MakeRect(12, 165, 77, 228);
    } else if (view == PORT_BOTTOM_VIEW_GROVE_SPLIT) {
        *outAlt = MakeRect(152, 44, 176, 192);
        *outHorizon = MakeRect(16, 142, 78, 198);
    } else if (view == PORT_BOTTOM_VIEW_PANORAMA) {
        *outAlt = MakeRect(216, 44, 240, 192);
        *outHorizon = MakeRect(80, 142, 142, 198);
    } else if (view == PORT_BOTTOM_VIEW_TOUCH_STICKS) {
        *outAlt = MakeRect(90, 12, 112, 108);
        *outHorizon = MakeRect(8, 72, 66, 112);
    } else if (view == PORT_BOTTOM_VIEW_OLD_3DS) {
        *outAlt = MakeRect(169, 86, 191, 228);
        *outHorizon = MakeRect(10, 175, 72, 231);
    } else if (view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD) {
        *outAlt = MakeRect(189, 86, 211, 228);
        *outHorizon = MakeRect(10, 175, 72, 231);
    } else if (view == PORT_BOTTOM_VIEW_SHOULDER_MAP) {
        *outAlt = MakeRect(289, 86, 311, 228);
        *outHorizon = MakeRect(10, 175, 72, 231);
    } else {
        return false;
    }
    return true;
}

void PortBottomSetLiveOrigin(PortBottomUiState &state, float worldX, float worldY)
{
    if (!state.followPlayer)
        return;
    state.mapOriginX = worldX;
    state.mapOriginY = worldY;
}

void PortBottomWorldToScreen(const PortBottomRect &viewport, float originX, float originY, float range, float sinHeading,
                             float cosHeading, float worldX, float worldY, float *outScreenX, float *outScreenY)
{
    float safeRange = PortBottomClampRange(range);
    float cx = 0.0f;
    float cy = 0.0f;
    float scale = 1.0f;
    ViewportScale(viewport, &cx, &cy, &scale);

    float dx = (worldX - originX) / safeRange;
    float dy = (worldY - originY) / safeRange;
    float rx = cosHeading * dx + sinHeading * dy;
    float ry = -sinHeading * dx + cosHeading * dy;

    if (outScreenX)
        *outScreenX = cx + scale * rx;
    if (outScreenY)
        *outScreenY = cy - scale * ry;
}

void PortBottomScreenToWorld(const PortBottomRect &viewport, float originX, float originY, float range, float sinHeading,
                             float cosHeading, float screenX, float screenY, float *outWorldX, float *outWorldY)
{
    float safeRange = PortBottomClampRange(range);
    float cx = 0.0f;
    float cy = 0.0f;
    float scale = 1.0f;
    ViewportScale(viewport, &cx, &cy, &scale);

    float rx = (screenX - cx) / scale;
    float ry = (cy - screenY) / scale;
    float dx = cosHeading * rx - sinHeading * ry;
    float dy = sinHeading * rx + cosHeading * ry;

    if (outWorldX)
        *outWorldX = PortBottomClampWorldCoord(originX + dx * safeRange);
    if (outWorldY)
        *outWorldY = PortBottomClampWorldCoord(originY + dy * safeRange);
}

void PortBottomApplyMapPan(PortBottomUiState &state, const PortBottomRect &viewport, float sinHeading, float cosHeading,
                           int deltaScreenX, int deltaScreenY)
{
    float cx = 0.0f;
    float cy = 0.0f;
    float scale = 1.0f;
    ViewportScale(viewport, &cx, &cy, &scale);
    (void)cx;
    (void)cy;

    float safeRange = PortBottomClampRange(state.mapRange);
    float drx = -(float)deltaScreenX / scale;
    float dry = (float)deltaScreenY / scale;
    float dwx = (cosHeading * drx - sinHeading * dry) * safeRange;
    float dwy = (sinHeading * drx + cosHeading * dry) * safeRange;

    // Clamp off-map live origins onto the playable map before applying manual pan deltas.
    float baseX = PortBottomClampWorldCoord(state.mapOriginX);
    float baseY = PortBottomClampWorldCoord(state.mapOriginY);
    state.mapOriginX = PortBottomClampWorldCoord(baseX + dwx);
    state.mapOriginY = PortBottomClampWorldCoord(baseY + dwy);
}

void PortBottomTouchDown(PortBottomUiState &state, int x, int y, float sinHeading, float cosHeading)
{
    (void)sinHeading;
    (void)cosHeading;
    PortBottomTouchCancel(state);
    PortBottomSanitizeOverlay(state);

    if (state.diagCompiled && PortBottomWantsDiagConsole(state)) {
        if (state.gameplayStarted && PortBottomRectContains(PortBottomDiagExitRect(), x, y)) {
            state.pointerDown = true;
            state.pressedHit = PORT_BOTTOM_HIT_DIAG_EXIT;
            state.startX = x;
            state.startY = y;
            state.lastX = x;
            state.lastY = y;
            state.touchActionCounter++;
        }
        return;
    }

    PortBottomPickerLayout picker;
    if (PortBottomBuildActivePickerLayout(state, &picker)) {
        int hitValue = -1;
        const PortBottomPickerHitKind pHit = PortBottomHitTestPicker(picker, x, y, &hitValue);
        if (pHit == PORT_BOTTOM_PICKER_HIT_TILE) {
            state.pointerDown = true;
            state.pressedHit = PORT_BOTTOM_HIT_PICKER_TILE;
            state.pressedPickerValue = hitValue;
            state.startX = x;
            state.startY = y;
            state.lastX = x;
            state.lastY = y;
            state.draggingMap = false;
            state.touchActionCounter++;
        } else if (pHit == PORT_BOTTOM_PICKER_HIT_CLOSE) {
            state.pointerDown = true;
            state.pressedHit = PORT_BOTTOM_HIT_PICKER_CLOSE;
            state.pressedPickerValue = -1;
            state.startX = x;
            state.startY = y;
            state.lastX = x;
            state.lastY = y;
            state.draggingMap = false;
            state.touchActionCounter++;
        }
        // Isolate all touch input to the active overlay so map taps never bleed through.
        return;
    }

    PortBottomUiView view = PortBottomResolveView(state);
    PortBottomHitId hit = PortBottomHitTest(view, state.diagCompiled, state.waypointActive, state.radioTunable, x, y);
    const PortOldLayoutPage oldPage = PortBottomOldLayoutPage(state);
    if (hit == PORT_BOTTOM_HIT_NONE && PortOldLayoutAt(oldPage, x, y) != PORT_OLD_LAYOUT_NONE)
        hit = PORT_BOTTOM_HIT_OLD_LAYOUT;
    if (hit == PORT_BOTTOM_HIT_NONE || IsLockedWeaponHit(state, hit))
        return;

    state.pointerDown = true;
    state.pressedHit = hit;
    if (hit == PORT_BOTTOM_HIT_TOUCH_STICK)
        state.touchStick = PortTouchStickAt(x, y);
    if (hit == PORT_BOTTOM_HIT_OLD_LAYOUT)
        state.oldLayoutStartPage = oldPage;
    state.startX = x;
    state.startY = y;
    state.lastX = x;
    state.lastY = y;
    state.draggingMap = false;
    state.touchActionCounter++;
}

void PortBottomTouchMove(PortBottomUiState &state, int x, int y, float sinHeading, float cosHeading)
{
    (void)sinHeading;
    (void)cosHeading;
    PortBottomSanitizeOverlay(state);
    if (!state.pointerDown)
        return;

    if (PortBottomResolveOverlay(state) != PORT_BOTTOM_OVERLAY_NONE) {
        state.lastX = x;
        state.lastY = y;
        state.touchActionCounter++;
        return;
    }

    // A stick held still leaves the picture unchanged, so it needs no redraw.
    if (state.pressedHit == PORT_BOTTOM_HIT_TOUCH_STICK && x == state.lastX && y == state.lastY)
        return;
    if (state.pressedHit == PORT_BOTTOM_HIT_OLD_LAYOUT) {
        if (x == state.lastX && y == state.lastY)
            return;
        const PortOldLayoutControl prev = PortBottomActiveOldControl(state);
        state.lastX = x;
        state.lastY = y;
        const PortOldLayoutControl next = PortBottomActiveOldControl(state);
        if (prev == PORT_OLD_LAYOUT_STICK) {
            state.touchActionCounter++;
        } else if (next != prev) {
            // Keep non-stick controls released after slide-out so seam jitter cannot double-trigger.
            if (next == PORT_OLD_LAYOUT_NONE)
                state.oldLayoutStartPage = PORT_OLD_LAYOUT_PAGE_NONE;
            state.touchActionCounter++;
        }
        return;
    }

    if (state.pressedHit == PORT_BOTTOM_HIT_MAP_VIEWPORT) {
        bool wasDragging = state.draggingMap;
        if (!wasDragging) {
            int dx = x - state.startX;
            int dy = y - state.startY;
            if (dx * dx + dy * dy >= PORT_BOTTOM_DRAG_THRESHOLD_SQ) {
                state.draggingMap = true;
                state.followPlayer = false;
                state.rotateWithCamera = false;
            }
        }
        if (state.draggingMap) {
            PortBottomLayout layout;
            PortBottomGetLayout(PortBottomResolveView(state), state.diagCompiled, state.waypointActive,
                                state.radioTunable, &layout);
            if (layout.hasMap) {
                int refX = wasDragging ? state.lastX : state.startX;
                int refY = wasDragging ? state.lastY : state.startY;
                // Keep panning north-up once drag passes threshold.
                PortBottomApplyMapPan(state, layout.mapViewport, 0.0f, 1.0f, x - refX, y - refY);
            }
        }
    }

    state.lastX = x;
    state.lastY = y;
    state.touchActionCounter++;
}

PortBottomAction PortBottomTouchUp(PortBottomUiState &state, int x, int y)
{
    PortBottomSanitizeOverlay(state);
    if (!state.pointerDown)
        return PORT_BOTTOM_ACT_NONE;

    const PortBottomHitId hit = state.pressedHit;
    const int pressedVal = state.pressedPickerValue;
    const bool wasDrag = state.draggingMap;
    const int dx = x - state.startX;
    const int dy = y - state.startY;
    PortBottomTouchCancel(state);

    if (hit == PORT_BOTTOM_HIT_DIAG_EXIT) {
        if (state.diagCompiled && state.gameplayStarted && PortBottomWantsDiagConsole(state) &&
            PortBottomRectContains(PortBottomDiagExitRect(), x, y)) {
            state.diagActive = false;
            return PORT_BOTTOM_ACT_EXIT_DIAG;
        }
        return PORT_BOTTOM_ACT_NONE;
    }

    if (hit == PORT_BOTTOM_HIT_PICKER_TILE || hit == PORT_BOTTOM_HIT_PICKER_CLOSE) {
        PortBottomPickerLayout picker;
        if (!PortBottomBuildActivePickerLayout(state, &picker))
            return PORT_BOTTOM_ACT_NONE;
        int releasedVal = -1;
        const PortBottomPickerHitKind pHit = PortBottomHitTestPicker(picker, x, y, &releasedVal);
        if (hit == PORT_BOTTOM_HIT_PICKER_CLOSE)
            return (pHit == PORT_BOTTOM_PICKER_HIT_CLOSE) ? PORT_BOTTOM_ACT_CLOSE_PICKER : PORT_BOTTOM_ACT_NONE;
        if (pHit == PORT_BOTTOM_PICKER_HIT_TILE && releasedVal == pressedVal && releasedVal >= 0) {
            state.pendingSelectionValue = releasedVal;
            if (picker.mode == PORT_BOTTOM_OVERLAY_WEAPONS)
                return PORT_BOTTOM_ACT_SELECT_WEAPON_SLOT;
            if (picker.mode == PORT_BOTTOM_OVERLAY_RADIO)
                return PORT_BOTTOM_ACT_SELECT_RADIO_STATION;
        }
        return PORT_BOTTOM_ACT_NONE;
    }

    if (PortBottomResolveOverlay(state) != PORT_BOTTOM_OVERLAY_NONE)
        return PORT_BOTTOM_ACT_NONE;

    PortBottomUiView view = PortBottomResolveView(state);
    PortBottomHitId releasedHit =
        PortBottomHitTest(view, state.diagCompiled, state.waypointActive, state.radioTunable, x, y);

    if (hit == PORT_BOTTOM_HIT_MAP_VIEWPORT) {
        if (!wasDrag && dx * dx + dy * dy < PORT_BOTTOM_DRAG_THRESHOLD_SQ &&
            releasedHit == PORT_BOTTOM_HIT_MAP_VIEWPORT) {
            state.releaseX = x;
            state.releaseY = y;
            return PORT_BOTTOM_ACT_MAP_TAP;
        }
        return PORT_BOTTOM_ACT_NONE;
    }

    if (releasedHit == hit && !IsLockedWeaponHit(state, hit))
        return HitToAction(hit);

    return PORT_BOTTOM_ACT_NONE;
}

void PortBottomTouchCancel(PortBottomUiState &state)
{
    if (state.pointerDown)
        state.touchActionCounter++;
    state.pointerDown = false;
    state.pressedHit = PORT_BOTTOM_HIT_NONE;
    state.pressedPickerValue = -1;
    state.draggingMap = false;
    state.touchStick = PORT_TOUCH_STICK_NONE;
    state.oldLayoutStartPage = PORT_OLD_LAYOUT_PAGE_NONE;
}

void PortBottomFollowPlayer(PortBottomUiState &state)
{
    PortBottomTouchCancel(state);
    state.followPlayer = true;
    state.rotateWithCamera = true;
}

PortTouchStick PortBottomActiveTouchStick(const PortBottomUiState &state)
{
    if (!state.pointerDown || state.pressedHit != PORT_BOTTOM_HIT_TOUCH_STICK ||
        PortBottomResolveView(state) != PORT_BOTTOM_VIEW_TOUCH_STICKS ||
        PortBottomResolveOverlay(state) != PORT_BOTTOM_OVERLAY_NONE)
        return PORT_TOUCH_STICK_NONE;
    return state.touchStick;
}

PortOldLayoutPage PortBottomOldLayoutPage(const PortBottomUiState &state)
{
    if (PortBottomResolveOverlay(state) != PORT_BOTTOM_OVERLAY_NONE)
        return PORT_OLD_LAYOUT_PAGE_NONE;
    const PortBottomUiView view = PortBottomResolveView(state);
    if (view == PORT_BOTTOM_VIEW_OLD_3DS)
        return PORT_OLD_LAYOUT_PAGE_PLAY;
    if (view == PORT_BOTTOM_VIEW_OLD_3DS_DPAD)
        return PORT_OLD_LAYOUT_PAGE_PLAY_DPAD;
    if (view == PORT_BOTTOM_VIEW_SHOULDER_MAP)
        return PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS;
    if (view == PORT_BOTTOM_VIEW_MENU && state.oldLayoutPauseMap &&
        (state.screenMode == PORT_BOTTOM_MODE_OLD_3DS || state.screenMode == PORT_BOTTOM_MODE_SHOULDER_MAP ||
         state.oldConsole))
        return PORT_OLD_LAYOUT_PAGE_PAUSE_MAP;
    return PORT_OLD_LAYOUT_PAGE_NONE;
}

PortOldLayoutControl PortBottomActiveOldControl(const PortBottomUiState &state)
{
    if (!state.pointerDown || state.pressedHit != PORT_BOTTOM_HIT_OLD_LAYOUT)
        return PORT_OLD_LAYOUT_NONE;
    const PortOldLayoutPage page = PortBottomOldLayoutPage(state);
    if (page == PORT_OLD_LAYOUT_PAGE_NONE || page != state.oldLayoutStartPage)
        return PORT_OLD_LAYOUT_NONE;
    const PortOldLayoutControl started = PortOldLayoutAt(page, state.startX, state.startY);
    if (started != PORT_OLD_LAYOUT_STICK)
        return PortOldLayoutAt(page, state.lastX, state.lastY) == started ? started : PORT_OLD_LAYOUT_NONE;
    return started;
}

bool PortBottomApplyStateAction(PortBottomUiState &state, PortBottomAction action)
{
    switch (action) {
    case PORT_BOTTOM_ACT_ZOOM_OUT:
        state.mapRange = PortBottomStepZoom(state.mapRange, 1);
        state.touchActionCounter++;
        return true;
    case PORT_BOTTOM_ACT_ZOOM_IN:
        state.mapRange = PortBottomStepZoom(state.mapRange, -1);
        state.touchActionCounter++;
        return true;
    case PORT_BOTTOM_ACT_CENTER:
        state.followPlayer = true;
        state.rotateWithCamera = true;
        state.touchActionCounter++;
        return true;
    case PORT_BOTTOM_ACT_TOGGLE_FULL:
        if (state.screenMode == PORT_BOTTOM_MODE_OLD_3DS || state.screenMode == PORT_BOTTOM_MODE_SHOULDER_MAP) {
            state.fullMapOverride = !state.fullMapOverride;
            // The small map has no center button, so closing the expanded view resumes following.
            state.followPlayer = true;
            state.rotateWithCamera = true;
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        if (state.screenMode == PORT_BOTTOM_MODE_GROVE_SPLIT || state.screenMode == PORT_BOTTOM_MODE_PANORAMA ||
            state.screenMode == PORT_BOTTOM_MODE_TOUCH_STICKS) {
            state.fullMapOverride = !state.fullMapOverride;
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    case PORT_BOTTOM_ACT_OPEN_DIAG:
        if (state.diagCompiled) {
            state.diagActive = true;
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    case PORT_BOTTOM_ACT_EXIT_DIAG:
        state.diagActive = false;
        state.touchActionCounter++;
        return true;
    case PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER:
        if (PortBottomViewHasMap(PortBottomResolveView(state)) && !state.weaponsLocked) {
            state.overlayMode = PORT_BOTTOM_OVERLAY_WEAPONS;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    case PORT_BOTTOM_ACT_OPEN_RADIO_PICKER:
        if (PortBottomViewHasMap(PortBottomResolveView(state)) && state.radioTunable) {
            state.overlayMode = PORT_BOTTOM_OVERLAY_RADIO;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    case PORT_BOTTOM_ACT_CLOSE_PICKER:
        if (state.overlayMode != PORT_BOTTOM_OVERLAY_NONE) {
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pendingSelectionValue = -1;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    case PORT_BOTTOM_ACT_SELECT_WEAPON_SLOT: {
        const int slot = state.pendingSelectionValue;
        const uint16_t mask = (uint16_t)((state.carriedWeaponMask | 1u) & 0x1FFFu);
        if (PortBottomResolveOverlay(state) == PORT_BOTTOM_OVERLAY_WEAPONS && slot >= 0 &&
            slot < PORT_BOTTOM_WEAPON_SLOT_COUNT && (mask & (uint16_t)(1u << slot)) != 0) {
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    }
    case PORT_BOTTOM_ACT_SELECT_RADIO_STATION: {
        const int station = state.pendingSelectionValue;
        if (PortBottomResolveOverlay(state) == PORT_BOTTOM_OVERLAY_RADIO && state.radioTunable &&
            PortBottomIsValidRadioPickerStation(station, state.hasUserTracks)) {
            state.activeRadioStation = station;
            state.overlayMode = PORT_BOTTOM_OVERLAY_NONE;
            state.pressedPickerValue = -1;
            state.touchActionCounter++;
            return true;
        }
        return false;
    }
    default:
        return false;
    }
}

int PortBottomQuantizeMapCoord(float coord, bool stereoActive, bool coarse)
{
    const float stepMeters = (stereoActive || coarse) ? 4.0f : 1.5f;
    return (int)floorf(coord / stepMeters);
}

int PortBottomQuantizeHeading(float headingRad, bool rotateWithCamera, bool stereoActive, bool coarse)
{
    if (!rotateWithCamera)
        return 0;
    // Quantize camera rotation to 3 degrees in stereo or coarse mode and 1.5 degrees in 2D.
    const float radPerStep = (stereoActive || coarse) ? (3.14159265f / 60.0f) : (3.14159265f / 120.0f);
    return (int)floorf(headingRad / radPerStep);
}

int PortBottomQuantizeAltitude(float meters, bool stereoActive)
{
    // Round to nearest bucket so level flight jitter stays inside one bin.
    const float stepMeters = stereoActive ? 5.0f : 2.0f;
    return (int)floorf(meters / stepMeters + 0.5f);
}

int PortBottomQuantizeAttitudeDeg(float degrees, bool stereoActive)
{
    // Round around zero so steady level wings do not flip buckets.
    const float stepDeg = stereoActive ? 6.0f : 3.0f;
    return (int)floorf(degrees / stepDeg + 0.5f);
}

int PortBottomQuantizeAirspeed(float kmh, bool stereoActive)
{
    const float clampedKmh = kmh > 0.0f ? kmh : 0.0f;
    const float stepKmh = stereoActive ? 10.0f : 5.0f;
    return (int)floorf(clampedKmh / stepKmh + 0.5f);
}

void PortBottomThrottleReset(PortBottomThrottleState &throttle)
{
    memset(&throttle, 0, sizeof(throttle));
}

void PortBottomThrottleForceDirty(PortBottomThrottleState &throttle)
{
    throttle.idleCounter = 0;
    throttle.redrawFrames = PORT_BOTTOM_DOUBLE_BUFFER_FRAMES;
}

bool PortBottomFingerprintUrgentEqual(const PortBottomRenderFingerprint &a, const PortBottomRenderFingerprint &b)
{
    return a.stereoActive == b.stereoActive && a.screenMode == b.screenMode && a.view == b.view &&
           a.bottomOutputActive == b.bottomOutputActive && a.diagCompiled == b.diagCompiled &&
           a.diagButtonActive == b.diagButtonActive && a.hasPlayerPed == b.hasPlayerPed &&
           a.inInterior == b.inInterior && a.pointerDown == b.pointerDown &&
           a.touchActionCounter == b.touchActionCounter && a.mapRangeMeters == b.mapRangeMeters &&
           a.followPlayer == b.followPlayer && a.rotateWithCamera == b.rotateWithCamera &&
           a.waypointActive == b.waypointActive && a.topHudMode == b.topHudMode &&
           a.zoneNameHash == b.zoneNameHash && a.weaponType == b.weaponType && a.ammoTotal == b.ammoTotal &&
           a.ammoInClip == b.ammoInClip && a.health == b.health && a.armour == b.armour &&
           a.breathScaled == b.breathScaled && a.cash == b.cash && a.clockMinutePacked == b.clockMinutePacked &&
           a.wantedLevelPacked == b.wantedLevelPacked && a.radioStatePacked == b.radioStatePacked &&
           a.lowHealthFlash == b.lowHealthFlash && a.wantedFlash == b.wantedFlash && a.menuScreen == b.menuScreen &&
           a.menuOption == b.menuOption && a.menuItemId == b.menuItemId && a.menuMain == b.menuMain &&
           a.menuStateFlags == b.menuStateFlags &&
           a.updateState == b.updateState && a.updateCustom == b.updateCustom && a.updateIsCia == b.updateIsCia &&
           a.updateProgress == b.updateProgress && a.updateTextHash == b.updateTextHash &&
           a.aircraftTelemetryMode == b.aircraftTelemetryMode && a.landingGearState == b.landingGearState &&
           a.overlayMode == b.overlayMode && a.carriedWeaponMask == b.carriedWeaponMask &&
           a.activeWeaponSlot == b.activeWeaponSlot && a.activeRadioStation == b.activeRadioStation &&
           a.hasUserTracks == b.hasUserTracks && a.pressedPickerValue == b.pressedPickerValue &&
           a.weaponInventoryHash == b.weaponInventoryHash && a.radioTunable == b.radioTunable &&
           a.weaponsLocked == b.weaponsLocked && a.oldLayoutHash == b.oldLayoutHash && a.poolHash == b.poolHash &&
           a.retryPromptState == b.retryPromptState && a.locRevision == b.locRevision;
}

bool PortBottomFingerprintEqual(const PortBottomRenderFingerprint &a, const PortBottomRenderFingerprint &b)
{
    return PortBottomFingerprintUrgentEqual(a, b) && a.mapOriginXQ == b.mapOriginXQ && a.mapOriginYQ == b.mapOriginYQ &&
           a.headingQ == b.headingQ && a.playerHeadingQ == b.playerHeadingQ && a.altitudeQ == b.altitudeQ &&
           a.pitchQ == b.pitchQ && a.rollQ == b.rollQ && a.airspeedQ == b.airspeedQ;
}

bool PortBottomShouldRender(PortBottomThrottleState &throttle, bool stereoActive,
                            const PortBottomRenderFingerprint &fp, uint64_t nowMs, int movingMapRateHz)
{
    const PortBottomUiView view = (PortBottomUiView)fp.view;
    if (!fp.bottomOutputActive || view == PORT_BOTTOM_VIEW_NONE) {
        PortBottomThrottleReset(throttle);
        return true;
    }

    // Static menu, idle, and full-screen picker overlays refresh only on state changes.
    const bool hasMap = PortBottomViewHasMap(view) && fp.overlayMode == PORT_BOTTOM_OVERLAY_NONE;
    const int idleLimit = hasMap ? (stereoActive ? PORT_BOTTOM_STEREO_IDLE_FRAMES : PORT_BOTTOM_2D_MAP_IDLE_FRAMES) : 0;
    const bool idleExpired = (idleLimit > 0) && (throttle.idleCounter >= idleLimit);

    if (movingMapRateHz <= 0 || !hasMap || fp.pointerDown) {
        if (!throttle.initialized || !PortBottomFingerprintEqual(throttle.lastFingerprint, fp) || idleExpired) {
            throttle.initialized = true;
            throttle.lastFingerprint = fp;
            throttle.idleCounter = 0;
            throttle.redrawFrames = PORT_BOTTOM_DOUBLE_BUFFER_FRAMES;
            throttle.lastMapRenderMs = nowMs;
        }
    } else {
        const bool urgentChanged = !throttle.initialized || !PortBottomFingerprintUrgentEqual(throttle.lastFingerprint, fp);
        const bool motionChanged = !urgentChanged && !PortBottomFingerprintEqual(throttle.lastFingerprint, fp);
        if (urgentChanged) {
            throttle.initialized = true;
            throttle.lastFingerprint = fp;
            throttle.idleCounter = 0;
            throttle.redrawFrames = PORT_BOTTOM_DOUBLE_BUFFER_FRAMES;
            throttle.lastMapRenderMs = nowMs;
        } else if (throttle.redrawFrames > 0) {
            throttle.lastFingerprint = fp;
        } else if (motionChanged || idleExpired) {
            const int clampedHz =
                movingMapRateHz > PORT_BOTTOM_MAX_MAP_RATE_HZ ? PORT_BOTTOM_MAX_MAP_RATE_HZ : movingMapRateHz;
            const uint64_t intervalMs = (uint64_t)(1000 / clampedHz);
            if (nowMs < throttle.lastMapRenderMs || (nowMs - throttle.lastMapRenderMs) >= intervalMs) {
                throttle.lastFingerprint = fp;
                throttle.idleCounter = 0;
                throttle.redrawFrames = 1;
                throttle.lastMapRenderMs = nowMs;
            }
        }
    }

    if (throttle.redrawFrames > 0) {
        throttle.redrawFrames--;
        throttle.idleCounter = 0;
        return true;
    }

    if (idleLimit > 0)
        throttle.idleCounter++;
    return false;
}

void PortBottomGetMapBezelMetrics(PortBottomUiView view, float *outInsetPx, float *outCornerRadiusPx)
{
    float inset = 0.0f;
    float radius = 0.0f;
    switch (view) {
    case PORT_BOTTOM_VIEW_FULL_MAP:
        inset = 6.0f;
        radius = 12.0f;
        break;
    case PORT_BOTTOM_VIEW_EXPANDED_MAP:
        inset = 6.0f;
        radius = 11.0f;
        break;
    case PORT_BOTTOM_VIEW_GROVE_SPLIT:
    case PORT_BOTTOM_VIEW_PANORAMA:
    case PORT_BOTTOM_VIEW_TOUCH_STICKS:
    case PORT_BOTTOM_VIEW_OLD_3DS:
    case PORT_BOTTOM_VIEW_OLD_3DS_DPAD:
    case PORT_BOTTOM_VIEW_SHOULDER_MAP:
        inset = 5.0f;
        radius = 10.0f;
        break;
    default:
        break;
    }
    if (outInsetPx)
        *outInsetPx = inset;
    if (outCornerRadiusPx)
        *outCornerRadiusPx = radius;
}

void PortBottomSetMapFrameStyle(float insetPx, float cornerRadiusPx)
{
    g_activeMapFrameInsetPx = insetPx > 0.0f ? insetPx : 0.0f;
    g_activeMapFrameCornerRadiusPx = cornerRadiusPx > 0.0f ? cornerRadiusPx : 0.0f;
}

void PortBottomGetMapFrameStyle(float *outInsetPx, float *outCornerRadiusPx)
{
    if (outInsetPx)
        *outInsetPx = g_activeMapFrameInsetPx;
    if (outCornerRadiusPx)
        *outCornerRadiusPx = g_activeMapFrameCornerRadiusPx;
}

bool PortBottomClampToRoundedRect(float dx, float dy, float halfW, float halfH, float radius, float *outX, float *outY)
{
    if (halfW <= 0.0f || halfH <= 0.0f) {
        if (outX)
            *outX = 0.0f;
        if (outY)
            *outY = 0.0f;
        return false;
    }
    if (dx == 0.0f && dy == 0.0f) {
        if (outX)
            *outX = 0.0f;
        if (outY)
            *outY = 0.0f;
        return false;
    }

    const float maxR = halfW < halfH ? halfW : halfH;
    float r = radius;
    if (r < 0.0f)
        r = 0.0f;
    if (r > maxR)
        r = maxR;

    const float ax = fabsf(dx);
    const float ay = fabsf(dy);
    const float cx = halfW - r;
    const float cy = halfH - r;
    const float ox = ax > cx ? (ax - cx) : 0.0f;
    const float oy = ay > cy ? (ay - cy) : 0.0f;
    if (ax <= halfW && ay <= halfH && (ox * ox + oy * oy) <= r * r) {
        if (outX)
            *outX = dx;
        if (outY)
            *outY = dy;
        return false;
    }

    float tBox = 0.0f;
    if (ax > 0.0f && ay > 0.0f) {
        const float tx = halfW / ax;
        const float ty = halfH / ay;
        tBox = tx < ty ? tx : ty;
    } else if (ax > 0.0f) {
        tBox = halfW / ax;
    } else {
        tBox = halfH / ay;
    }

    float t = tBox;
    if (r > 0.0f && (tBox * ax) > cx && (tBox * ay) > cy) {
        // Solve ray-circle intersection on the active corner arc, preserving exact bearing.
        const float a = ax * ax + ay * ay;
        const float b = ax * cx + ay * cy;
        const float c = cx * cx + cy * cy - r * r;
        float disc = b * b - a * c;
        if (disc < 0.0f)
            disc = 0.0f;
        t = (b + sqrtf(disc)) / a;
    }

    if (outX)
        *outX = dx * t;
    if (outY)
        *outY = dy * t;
    return true;
}

void PortBottomSetMapOverlayClearance(int count, const PortBottomRect *rects)
{
    if (count <= 0 || !rects) {
        g_activeMapOverlayCount = 0;
        return;
    }
    if (count > PORT_BOTTOM_MAX_MAP_OVERLAYS)
        count = PORT_BOTTOM_MAX_MAP_OVERLAYS;
    for (int i = 0; i < count; i++)
        g_activeMapOverlays[i] = rects[i];
    g_activeMapOverlayCount = count;
}

void PortBottomAdjustCompassNorth(const PortBottomRect &viewport, float blipHalfSize, int overlayCount,
                                  const PortBottomRect *overlays, float *ioX, float *ioY, uint8_t *outAlpha)
{
    if (outAlpha)
        *outAlpha = 255;
    if (!ioX || !ioY)
        return;

    float pad = blipHalfSize + 4.0f;
    if (g_activeMapFrameInsetPx > 0.0f) {
        // Keep bezel-clamped north icons on the active frame instead of pulling inward.
        float insetPad = g_activeMapFrameInsetPx > blipHalfSize ? g_activeMapFrameInsetPx : blipHalfSize;
        if (insetPad < pad)
            pad = insetPad;
    }
    const float minX = (float)viewport.x0 + pad;
    const float maxX = (float)viewport.x1 - pad;
    const float minY = (float)viewport.y0 + pad;
    const float maxY = (float)viewport.y1 - pad;
    if (minX > maxX || minY > maxY)
        return;

    float x = *ioX;
    float y = *ioY;
    if (x < minX)
        x = minX;
    if (x > maxX)
        x = maxX;
    if (y < minY)
        y = minY;
    if (y > maxY)
        y = maxY;

    if (overlays && overlayCount > 0) {
        const float margin = blipHalfSize + 2.0f;
        for (int pass = 0; pass < 2; pass++) {
            bool moved = false;
            for (int i = 0; i < overlayCount; i++) {
                const PortBottomRect &r = overlays[i];
                const float ex0 = (float)r.x0 - margin;
                const float ey0 = (float)r.y0 - margin;
                const float ex1 = (float)r.x1 + margin;
                const float ey1 = (float)r.y1 + margin;
                if (x > ex0 && x < ex1 && y > ey0 && y < ey1) {
                    const int w = r.x1 - r.x0;
                    const int h = r.y1 - r.y0;
                    if (h > w) {
                        // Shift north horizontally clear of tall side strips like the altimeter.
                        const int leftDist = r.x0 - viewport.x0;
                        const int rightDist = viewport.x1 - r.x1;
                        x = (leftDist <= rightDist) ? ex1 : ex0;
                        if (x < minX)
                            x = minX;
                        if (x > maxX)
                            x = maxX;
                    } else {
                        // Shift north marker vertically away from top or bottom map overlays.
                        const int topDist = r.y0 - viewport.y0;
                        const int botDist = viewport.y1 - r.y1;
                        y = (topDist <= botDist) ? ey1 : ey0;
                        if (y < minY)
                            y = minY;
                        if (y > maxY)
                            y = maxY;
                    }
                    moved = true;
                }
            }
            if (!moved)
                break;
        }
        if (outAlpha) {
            for (int i = 0; i < overlayCount; i++) {
                const PortBottomRect &r = overlays[i];
                const float ex0 = (float)r.x0 - margin;
                const float ey0 = (float)r.y0 - margin;
                const float ex1 = (float)r.x1 + margin;
                const float ey1 = (float)r.y1 + margin;
                if (x > ex0 && x < ex1 && y > ey0 && y < ey1) {
                    *outAlpha = 180;
                    break;
                }
            }
        }
    }

    *ioX = x;
    *ioY = y;
}

void PortBottomApplyActiveNorthClearance(const PortBottomRect &viewport, float blipHalfSize, float *ioX, float *ioY,
                                         uint8_t *outAlpha)
{
    PortBottomAdjustCompassNorth(viewport, blipHalfSize, g_activeMapOverlayCount, g_activeMapOverlays, ioX, ioY,
                                 outAlpha);
}

PortBottomMenuItemId PortBottomGyroStepItem(int step)
{
    if (step < PORT_GYRO_CALIBRATION_PREPARE || step > PORT_GYRO_CALIBRATION_NO_SENSOR)
        return PORT_MENU_ITEM_NONE;
    return (PortBottomMenuItemId)(PORT_MENU_ITEM_GYRO_PREPARE + step - PORT_GYRO_CALIBRATION_PREPARE);
}

const char *PortBottomMenuBadgeLabel(PortBottomMenuBadge badge)
{
    switch (badge) {
    case PORT_MENU_BADGE_RESTART:
        return PortLocGet("badge.restart");
    case PORT_MENU_BADGE_20FPS:
        return PortLocGet("badge.20fps");
    case PORT_MENU_BADGE_2D_ONLY:
        return PortLocGet("badge.2d_only");
    case PORT_MENU_BADGE_CUSTOM_BUILD:
        return PortLocGet("badge.custom_build");
    default:
        return "";
    }
}

const char *PortBottomModeNote(int mode)
{
    if (mode == PORT_BOTTOM_MODE_TOUCH_STICKS)
        return PortLocGet("desc.mode_touch_sticks_note");
    if (mode == PORT_BOTTOM_MODE_OLD_3DS)
        return PortLocGet("desc.mode_old_3ds_note");
    if (mode == PORT_BOTTOM_MODE_SHOULDER_MAP)
        return PortLocGet("desc.mode_shoulder_map_note");
    return "";
}

void PortBottomDescribeMenuOption(PortBottomMenuItemId itemId, bool inMainMenu, bool customBranding,
                                  PortBottomMenuDescription *outDesc)
{
    if (!outDesc)
        return;

    const char *const customBuildWarning = PortLocGet("desc.warn.custom_build");

    memset(outDesc, 0, sizeof(*outDesc));
    outDesc->hasContent = true;
    outDesc->screenTitle = "";
    outDesc->optionTitle = "";
    outDesc->body = "";
    outDesc->warning = "";
    outDesc->badges = PORT_MENU_BADGE_NONE;

    switch (itemId) {
    case PORT_MENU_ITEM_MAIN_START_GAME:
        outDesc->screenTitle = PortLocGet("menu.title.main");
        outDesc->optionTitle = PortLocGet("menu.opt.start_game");
        outDesc->body = PortLocGet("desc.main.start_game");
        break;
    case PORT_MENU_ITEM_MAIN_OPTIONS:
        outDesc->screenTitle = PortLocGet("menu.title.main");
        outDesc->optionTitle = PortLocGet("menu.title.options");
        outDesc->body = PortLocGet("desc.main.options");
        break;
    case PORT_MENU_ITEM_MAIN_QUIT:
        outDesc->screenTitle = PortLocGet("menu.title.main");
        outDesc->optionTitle = PortLocGet("menu.opt.quit_game");
        outDesc->body = PortLocGet("desc.main.quit");
        break;
    case PORT_MENU_ITEM_MAIN_UPDATE_AVAILABLE:
        outDesc->screenTitle = PortLocGet("menu.title.main");
        outDesc->optionTitle = PortLocGet("menu.opt.update_available");
        outDesc->body = PortLocGet("desc.main.update_available");
        if (customBranding) {
            outDesc->badges |= PORT_MENU_BADGE_CUSTOM_BUILD;
            outDesc->warning = customBuildWarning;
        }
        break;
    case PORT_MENU_ITEM_PAUSE_RESUME:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.opt.resume");
        outDesc->body = PortLocGet("desc.pause.resume");
        break;
    case PORT_MENU_ITEM_PAUSE_GAME:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.opt.start_new_game");
        outDesc->body = PortLocGet("desc.pause.game");
        break;
    case PORT_MENU_ITEM_PAUSE_MAP:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.opt.map");
        outDesc->body = PortLocGet("desc.pause.map");
        break;
    case PORT_MENU_ITEM_PAUSE_STATS:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.title.stats");
        outDesc->body = PortLocGet("desc.pause.stats");
        break;
    case PORT_MENU_ITEM_PAUSE_BRIEF:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.title.brief");
        outDesc->body = PortLocGet("desc.pause.brief");
        break;
    case PORT_MENU_ITEM_PAUSE_OPTIONS:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.title.options");
        outDesc->body = PortLocGet("desc.pause.options");
        break;
    case PORT_MENU_ITEM_PAUSE_RETRY_MISSION:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.pause.retry_mission");
        outDesc->body = PortLocGet("desc.pause.retry_mission");
        outDesc->warning = PortLocGet("desc.warn.retry_mission");
        break;
    case PORT_MENU_ITEM_PAUSE_CHEATS:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.title.cheats");
        outDesc->body = PortLocGet("desc.pause.cheats");
        outDesc->warning = PortLocGet("desc.warn.cheats");
        break;
    case PORT_MENU_ITEM_PAUSE_QUIT:
        outDesc->screenTitle = PortLocGet("menu.title.pause");
        outDesc->optionTitle = PortLocGet("menu.opt.quit_game");
        outDesc->body = PortLocGet("desc.pause.quit");
        break;
    case PORT_MENU_ITEM_OPT_CONTROLS:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.controller_setup");
        outDesc->body = PortLocGet("desc.opt.controls");
        break;
    case PORT_MENU_ITEM_OPT_AUDIO:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.opt.audio_setup");
        outDesc->body = PortLocGet("desc.opt.audio");
        break;
    case PORT_MENU_ITEM_OPT_DISPLAY:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.display_hud");
        outDesc->body = PortLocGet("desc.opt.display");
        break;
    case PORT_MENU_ITEM_OPT_GRAPHICS:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.graphics");
        outDesc->body = PortLocGet("desc.opt.graphics");
        break;
    case PORT_MENU_ITEM_OPT_LANGUAGE:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.language");
        outDesc->body = PortLocGet("desc.opt.language");
        break;
    case PORT_MENU_ITEM_OPT_CHECK_UPDATES:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.opt.check_updates");
        outDesc->body = PortLocGet(inMainMenu ? "desc.opt.check_updates_main" : "desc.opt.check_updates_pause");
        if (customBranding) {
            outDesc->badges |= PORT_MENU_BADGE_CUSTOM_BUILD;
            outDesc->warning = customBuildWarning;
        }
        break;
    case PORT_MENU_ITEM_OPT_BANNER:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.banner");
        outDesc->body = PortLocGet("desc.opt.banner");
        break;
    case PORT_MENU_ITEM_BANNER_PRESET:
        outDesc->screenTitle = PortLocGet("menu.title.banner");
        outDesc->optionTitle = PortLocGet("menu.opt.banner_preset");
        outDesc->body = PortLocGet("desc.banner.preset");
        break;
    case PORT_MENU_ITEM_BANNER_APPLY:
        outDesc->screenTitle = PortLocGet("menu.title.banner");
        outDesc->optionTitle = PortLocGet("menu.opt.banner_apply");
        outDesc->body = PortLocGet("desc.banner.apply");
        outDesc->badges = PORT_MENU_BADGE_RESTART;
        outDesc->warning = PortLocGet("desc.banner.warn_restart");
        break;
    case PORT_MENU_ITEM_OPT_EDITION:
        outDesc->screenTitle = PortLocGet("menu.title.options");
        outDesc->optionTitle = PortLocGet("menu.title.edition");
        outDesc->body = PortLocGet("desc.opt.edition");
        break;
    case PORT_MENU_ITEM_EDITION_REMEMBER:
        outDesc->screenTitle = PortLocGet("menu.title.edition");
        outDesc->optionTitle = PortLocGet("menu.opt.edition_remember");
        outDesc->body = PortLocGet("desc.edition.remember");
        break;
    case PORT_MENU_ITEM_EDITION_SWITCH:
        outDesc->screenTitle = PortLocGet("menu.title.edition");
        outDesc->optionTitle = PortLocGet("menu.title.edition");
        outDesc->body = PortLocGet("desc.edition.switch");
        outDesc->badges = PORT_MENU_BADGE_RESTART;
        outDesc->warning = PortLocGet("desc.edition.warn_restart");
        break;
    case PORT_MENU_ITEM_DISPLAY_TOP_BRIGHTNESS:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.top_brightness");
        outDesc->body = PortLocGet("desc.display.top_brightness");
        break;
    case PORT_MENU_ITEM_DISPLAY_BOTTOM_BRIGHTNESS:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.bottom_brightness");
        outDesc->body = PortLocGet("desc.display.bottom_brightness");
        break;
    case PORT_MENU_ITEM_DISPLAY_LEGEND:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.map_legend");
        outDesc->body = PortLocGet("desc.display.legend");
        break;
    case PORT_MENU_ITEM_DISPLAY_RADAR_MODE:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.radar_mode");
        outDesc->body = PortLocGet("desc.display.radar_mode");
        break;
    case PORT_MENU_ITEM_DISPLAY_HUD_MODE:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.hud_mode");
        outDesc->body = PortLocGet("desc.display.hud_mode");
        break;
    case PORT_MENU_ITEM_DISPLAY_SUBTITLES:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.subtitles");
        outDesc->body = PortLocGet("desc.display.subtitles");
        break;
    case PORT_MENU_ITEM_DISPLAY_GALLERY:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.gallery");
        outDesc->body = PortLocGet("desc.display.gallery");
        break;
    case PORT_MENU_ITEM_DISPLAY_DEFAULTS:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.restore_defaults");
        outDesc->body = PortLocGet("desc.display.defaults");
        break;
    case PORT_MENU_ITEM_GFX_PRESET:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.gfx_preset");
        outDesc->body = PortLocGet("desc.gfx.preset");
        break;
    case PORT_MENU_ITEM_GAME_PRESET:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.game_preset");
        outDesc->body = PortLocGet("desc.gfx.gameplay_preset");
        break;
    case PORT_MENU_ITEM_ADV_DRAW_DISTANCE:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.draw_distance");
        outDesc->body = PortLocGet("desc.gfx.draw_distance");
        break;
    case PORT_MENU_ITEM_ADV_FRAME_LIMITER:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.frame_limiter");
        outDesc->body = PortLocGet("desc.gfx.frame_limiter");
        break;
    case PORT_MENU_ITEM_ADV_FX_QUALITY:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.fx_quality");
        outDesc->body = PortLocGet("desc.gfx.fx_quality");
        break;
    case PORT_MENU_ITEM_ADV_STEREO_3D:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.stereo_3d");
        outDesc->body = PortLocGet("desc.gfx.stereo_3d");
        break;
    case PORT_MENU_ITEM_ADV_FPS_COUNTER:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.fps_counter");
        outDesc->body = PortLocGet("desc.gfx.fps_counter");
        break;
    case PORT_MENU_ITEM_ADV_VISUAL_EFFECTS:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->body = PortLocGet("desc.gfx.visual_effects");
        break;
    case PORT_MENU_ITEM_ADV_WORLD_LIMITS:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.title.world_limits");
        outDesc->body = PortLocGet("desc.gfx.world_limits");
        break;
    case PORT_MENU_ITEM_ADV_3D_PERF:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.title.3d_performance");
        outDesc->body = PortLocGet("desc.gfx.3d_performance");
        break;
    case PORT_MENU_ITEM_GRAPHICS_DEFAULTS:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.restore_model_defaults");
        outDesc->body = PortLocGet("desc.gfx.defaults");
        break;
    case PORT_MENU_ITEM_GRAPHICS_CANCEL:
        outDesc->screenTitle = PortLocGet("menu.title.graphics");
        outDesc->optionTitle = PortLocGet("menu.opt.cancel_changes");
        outDesc->body = PortLocGet("desc.gfx.cancel_changes");
        break;
    case PORT_MENU_ITEM_VFX_BLOOM:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.bloom");
        outDesc->body = PortLocGet("desc.vfx.bloom");
        break;
    case PORT_MENU_ITEM_VFX_SHADOWS:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.shadows");
        outDesc->body = PortLocGet("desc.vfx.shadows");
        break;
    case PORT_MENU_ITEM_VFX_PLAYER_SHADOW:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.player_shadow");
        outDesc->body = PortLocGet("desc.vfx.player_shadow");
        outDesc->badges = PORT_MENU_BADGE_2D_ONLY;
        break;
    case PORT_MENU_ITEM_VFX_PED_FRAG_LIGHT:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.ped_frag_light");
        outDesc->body = PortLocGet("desc.vfx.ped_frag_light");
        outDesc->badges = PORT_MENU_BADGE_2D_ONLY;
        break;
    case PORT_MENU_ITEM_VFX_WORLD_SHADOWS:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.world_shadows");
        outDesc->body = PortLocGet("desc.vfx.world_shadows");
        outDesc->warning = PortLocGet("desc.warn.world_shadows_stencil");
        break;
    case PORT_MENU_ITEM_VFX_WORLD_REFLECTIONS:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.car_reflections");
        outDesc->body = PortLocGet("desc.vfx.world_reflections");
        outDesc->badges = PORT_MENU_BADGE_2D_ONLY;
        break;
    case PORT_MENU_ITEM_VFX_HEAT_HAZE:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.heat_haze");
        outDesc->body = PortLocGet("desc.vfx.heat_haze");
        break;
    case PORT_MENU_ITEM_VFX_SKY_CUT:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.sky_cut");
        outDesc->body = PortLocGet("desc.vfx.sky_cut");
        break;
    case PORT_MENU_ITEM_VFX_HQ_TEXTURES:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.hq_textures");
        outDesc->body = PortLocGet("desc.vfx.hq_textures");
        outDesc->badges = PORT_MENU_BADGE_RESTART;
        break;
    case PORT_MENU_ITEM_VFX_GPU_SKINNING:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.gpu_skinning");
        outDesc->body = PortLocGet("desc.vfx.gpu_skinning");
        break;
    case PORT_MENU_ITEM_VFX_LIGHTING:
        outDesc->screenTitle = PortLocGet("menu.title.effects_shadows");
        outDesc->optionTitle = PortLocGet("menu.opt.lighting");
        outDesc->body = PortLocGet("desc.vfx.lighting");
        break;
    case PORT_MENU_ITEM_VFX_BOTTOM_SCREEN:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.bottom_screen");
        outDesc->body = PortLocGet("desc.vfx.bottom_screen");
        break;
    case PORT_MENU_ITEM_VFX_TOP_HUD:
        outDesc->screenTitle = PortLocGet("menu.title.display_hud");
        outDesc->optionTitle = PortLocGet("menu.opt.top_hud");
        outDesc->body = PortLocGet("desc.vfx.top_hud");
        break;
    case PORT_MENU_ITEM_VFX_TOP_2D_MODE:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.top_2d_mode");
        outDesc->body = PortLocGet("desc.vfx.top_2d_mode");
        outDesc->badges = PORT_MENU_BADGE_2D_ONLY;
        outDesc->warning = PortLocGet("desc.warn.top2d_wide");
        break;
    case PORT_MENU_ITEM_WORLD_LIMITS:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.world_limits");
        outDesc->body = PortLocGet("desc.world.limits");
        outDesc->badges = PORT_MENU_BADGE_RESTART;
        outDesc->warning = PortLocGet("desc.warn.world_limits_restart");
        break;
    case PORT_MENU_ITEM_WORLD_PED_DENSITY:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.ped_density");
        outDesc->body = PortLocGet("desc.world.ped_density");
        break;
    case PORT_MENU_ITEM_WORLD_VEH_DENSITY:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.veh_density");
        outDesc->body = PortLocGet("desc.world.veh_density");
        break;
    case PORT_MENU_ITEM_WORLD_FAR_STAGGER:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.far_stagger");
        outDesc->body = PortLocGet("desc.world.far_stagger");
        break;
    case PORT_MENU_ITEM_WORLD_RESET_PC:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.reset_pc");
        outDesc->body = PortLocGet("desc.world.reset_pc");
        break;
    case PORT_MENU_ITEM_WORLD_RESET_PS2:
        outDesc->screenTitle = PortLocGet("menu.title.world_limits");
        outDesc->optionTitle = PortLocGet("menu.opt.reset_ps2");
        outDesc->body = PortLocGet("desc.world.reset_ps2");
        break;
    case PORT_MENU_ITEM_PERF_MIP_FILTER:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.mip_filter");
        outDesc->body = PortLocGet("desc.perf.mip_filter");
        break;
    case PORT_MENU_ITEM_PERF_BOTTOM_RATE:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.bottom_map_rate");
        outDesc->body = PortLocGet("desc.perf.bottom_map_rate");
        break;
    case PORT_MENU_ITEM_PERF_FONT_OUTLINE:
        outDesc->screenTitle = PortLocGet("menu.title.3d_performance");
        outDesc->optionTitle = PortLocGet("menu.opt.font_outline");
        outDesc->body = PortLocGet("desc.perf.font_outline");
        break;
    case PORT_MENU_ITEM_AUDIO_MUSIC_VOL:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.radio_vol");
        outDesc->body = PortLocGet("desc.audio.music_vol");
        break;
    case PORT_MENU_ITEM_AUDIO_SFX_VOL:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.sfx_vol");
        outDesc->body = PortLocGet("desc.audio.sfx_vol");
        break;
    case PORT_MENU_ITEM_AUDIO_RADIO_EQ:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.radio_eq");
        outDesc->body = PortLocGet("desc.audio.radio_eq");
        break;
    case PORT_MENU_ITEM_AUDIO_AUTO_TUNE:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.auto_tune");
        outDesc->body = PortLocGet("desc.audio.auto_tune");
        break;
    case PORT_MENU_ITEM_AUDIO_USER_TRACKS:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.title.user_tracks");
        outDesc->body = PortLocGet("desc.audio.user_tracks");
        break;
    case PORT_MENU_ITEM_AUDIO_RADIO_STATION:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.radio_station");
        outDesc->body = PortLocGet("desc.audio.radio_station");
        break;
    case PORT_MENU_ITEM_AUDIO_DEFAULTS:
        outDesc->screenTitle = PortLocGet("menu.title.audio");
        outDesc->optionTitle = PortLocGet("menu.opt.restore_defaults");
        outDesc->body = PortLocGet("desc.audio.defaults");
        break;
    case PORT_MENU_ITEM_USER_PLAY_MODE:
        outDesc->screenTitle = PortLocGet("menu.title.user_tracks");
        outDesc->optionTitle = PortLocGet("menu.opt.play_mode");
        outDesc->body = PortLocGet("desc.user.play_mode");
        break;
    case PORT_MENU_ITEM_USER_AUTO_SCAN:
        outDesc->screenTitle = PortLocGet("menu.title.user_tracks");
        outDesc->optionTitle = PortLocGet("menu.opt.auto_scan");
        outDesc->body = PortLocGet("desc.user.auto_scan");
        break;
    case PORT_MENU_ITEM_USER_SCAN:
        outDesc->screenTitle = PortLocGet("menu.title.user_tracks");
        outDesc->optionTitle = PortLocGet("menu.opt.scan_tracks");
        outDesc->body = PortLocGet("desc.user.scan");
        break;
    case PORT_MENU_ITEM_CTRL_JOYPAD:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->body = PortLocGet("desc.ctrl.joypad");
        break;
    case PORT_MENU_ITEM_CTRL_SWAP_CSTICK_DPAD:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.opt.swap_cstick_dpad");
        outDesc->body = PortLocGet("desc.ctrl.swap_cstick_dpad");
        break;
    case PORT_MENU_ITEM_CTRL_CIRCLE_PAD_PRO:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.opt.circle_pad_pro");
        outDesc->body = PortLocGet("desc.ctrl.circle_pad_pro");
        break;
    case PORT_MENU_ITEM_CTRL_TOUCH_DEBOUNCE:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.opt.touch_debounce");
        outDesc->body = PortLocGet("desc.ctrl.touch_debounce");
        break;
    case PORT_MENU_ITEM_CTRL_DEFAULTS:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.opt.restore_defaults");
        outDesc->body = PortLocGet("desc.ctrl.defaults");
        outDesc->warning = PortLocGet("desc.warn.ctrl_defaults");
        break;
    case PORT_MENU_ITEM_CTRL_CPAD_SENS:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.cpad_sens_full");
        outDesc->body = PortLocGet("desc.ctrl.cpad_sens");
        break;
    case PORT_MENU_ITEM_CTRL_CSTICK_SENS:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.cstick_sens_full");
        outDesc->body = PortLocGet("desc.ctrl.cstick_sens");
        break;
    case PORT_MENU_ITEM_CTRL_CSTICK_DEADZONE:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.cstick_deadzone");
        outDesc->body = PortLocGet("desc.ctrl.cstick_deadzone");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_CURVE:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.stick_curve");
        outDesc->body = PortLocGet("desc.ctrl.stick_curve");
        break;
    case PORT_MENU_ITEM_CTRL_VEHICLE_CAMERA:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.vehicle_camera");
        outDesc->body = PortLocGet("desc.ctrl.vehicle_camera");
        break;
    case PORT_MENU_ITEM_CTRL_FOOT_CAMERA:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.foot_camera");
        outDesc->body = PortLocGet("desc.ctrl.foot_camera");
        break;
    case PORT_MENU_ITEM_CTRL_GYRO_AIM:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.gyro_aim");
        outDesc->body = PortLocGet("desc.ctrl.gyro_aim");
        break;
    case PORT_MENU_ITEM_CTRL_GYRO_SENS:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.gyro_sens");
        outDesc->body = PortLocGet("desc.ctrl.gyro_sens");
        break;
    case PORT_MENU_ITEM_CTRL_GYRO_LOCK_BREAK:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.opt.gyro_lock_break");
        outDesc->body = PortLocGet("desc.ctrl.gyro_lock_break");
        break;
    case PORT_MENU_ITEM_CTRL_GYRO_CALIBRATE:
        outDesc->screenTitle = PortLocGet("menu.title.joypad_settings");
        outDesc->optionTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->body = PortLocGet("desc.ctrl.gyro_calibrate");
        outDesc->warning = PortLocGet("desc.warn.gyro_guided");
        break;
    case PORT_MENU_ITEM_GYRO_PREPARE:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_put_down");
        outDesc->body = PortLocGet("desc.gyro.prepare");
        outDesc->warning = PortLocGet("desc.warn.gyro_guided");
        break;
    case PORT_MENU_ITEM_GYRO_READY:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_hands_off");
        outDesc->body = PortLocGet("desc.gyro.ready");
        break;
    case PORT_MENU_ITEM_GYRO_MEASURE:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_measuring");
        outDesc->body = PortLocGet("desc.gyro.measure");
        break;
    case PORT_MENU_ITEM_GYRO_MOVED:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_moved");
        outDesc->body = PortLocGet("desc.gyro.moved");
        break;
    case PORT_MENU_ITEM_GYRO_GAVE_UP:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_gave_up");
        outDesc->body = PortLocGet("desc.gyro.gave_up");
        break;
    case PORT_MENU_ITEM_GYRO_DONE:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_done");
        outDesc->body = PortLocGet("desc.gyro.done");
        break;
    case PORT_MENU_ITEM_GYRO_NO_SENSOR:
        outDesc->screenTitle = PortLocGet("menu.title.calibrate_gyro");
        outDesc->optionTitle = PortLocGet("desc.title.gyro_no_sensor");
        outDesc->body = PortLocGet("desc.gyro.no_sensor");
        break;
    case PORT_MENU_ITEM_CTRL_BUTTON_MAP:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.title.buttons");
        outDesc->body = PortLocGet("desc.ctrl.button_map");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_MAP:
        outDesc->screenTitle = PortLocGet("menu.title.controller_setup");
        outDesc->optionTitle = PortLocGet("menu.title.stick_mapping");
        outDesc->body = PortLocGet("desc.ctrl.stick_map");
        break;
    case PORT_MENU_ITEM_CTRL_BUTTON_ROW:
        outDesc->screenTitle = PortLocGet("menu.title.buttons");
        outDesc->optionTitle = PortLocGet("menu.title.buttons");
        outDesc->body = PortLocGet("desc.ctrl.button_row");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_PRESET:
        outDesc->screenTitle = PortLocGet("menu.title.stick_mapping");
        outDesc->optionTitle = PortLocGet("menu.opt.stick_layout");
        outDesc->body = PortLocGet("desc.ctrl.stick_preset");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_AXIS:
        outDesc->screenTitle = PortLocGet("menu.title.stick_mapping");
        outDesc->optionTitle = PortLocGet("desc.title.axis_source");
        outDesc->body = PortLocGet("desc.ctrl.stick_axis");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_INVERT:
        outDesc->screenTitle = PortLocGet("menu.title.stick_mapping");
        outDesc->optionTitle = PortLocGet("desc.title.axis_inversion");
        outDesc->body = PortLocGet("desc.ctrl.stick_invert");
        break;
    case PORT_MENU_ITEM_CTRL_STICK_DEFAULTS:
        outDesc->screenTitle = PortLocGet("menu.title.stick_mapping");
        outDesc->optionTitle = PortLocGet("menu.opt.restore_defaults");
        outDesc->body = PortLocGet("desc.ctrl.stick_defaults");
        break;
    case PORT_MENU_ITEM_GAME_NEW:
        outDesc->screenTitle = PortLocGet("menu.title.game");
        outDesc->optionTitle = PortLocGet("menu.opt.new_game");
        outDesc->body = PortLocGet("desc.game.new");
        break;
    case PORT_MENU_ITEM_GAME_LOAD:
        outDesc->screenTitle = PortLocGet("menu.title.game");
        outDesc->optionTitle = PortLocGet("menu.title.load_game");
        outDesc->body = PortLocGet("desc.game.load");
        break;
    case PORT_MENU_ITEM_GAME_DELETE:
        outDesc->screenTitle = PortLocGet("menu.title.game");
        outDesc->optionTitle = PortLocGet("menu.title.delete_game");
        outDesc->body = PortLocGet("desc.game.delete");
        break;
    case PORT_MENU_ITEM_GAME_SLOTS:
        outDesc->screenTitle = "";
        outDesc->optionTitle = PortLocGet(PortDataIsPs2() ? "desc.title.ps2_saves" : "desc.title.pc_saves");
        outDesc->body = PortLocGet(PortDataIsPs2() ? "desc.game.slots_ps2" : "desc.game.slots");
        break;
    case PORT_MENU_ITEM_SCREEN_MAP:
        outDesc->screenTitle = PortLocGet("menu.title.map");
        outDesc->optionTitle = PortLocGet("desc.title.map_controls");
        outDesc->body = PortLocGet("desc.screen.map");
        break;
    case PORT_MENU_ITEM_SCREEN_STATS:
        outDesc->screenTitle = PortLocGet("menu.title.stats");
        outDesc->optionTitle = PortLocGet("desc.title.player_stats");
        outDesc->body = PortLocGet("desc.screen.stats");
        break;
    case PORT_MENU_ITEM_SCREEN_BRIEF:
        outDesc->screenTitle = PortLocGet("menu.title.brief");
        outDesc->optionTitle = PortLocGet("desc.title.mission_log");
        outDesc->body = PortLocGet("desc.screen.brief");
        break;
    case PORT_MENU_ITEM_SCREEN_LANGUAGE:
        outDesc->screenTitle = PortLocGet("menu.title.language");
        outDesc->optionTitle = PortLocGet("desc.title.text_language");
        outDesc->body = PortLocGet("desc.screen.language");
        break;
    case PORT_MENU_ITEM_SCREEN_UPDATE:
        outDesc->screenTitle = PortLocGet("menu.title.updates");
        outDesc->optionTitle = PortLocGet("desc.title.updater");
        outDesc->body = PortLocGet("desc.screen.update");
        if (customBranding) {
            outDesc->badges |= PORT_MENU_BADGE_CUSTOM_BUILD;
            outDesc->warning = customBuildWarning;
        }
        break;
    case PORT_MENU_ITEM_CONFIRM_DIALOG:
        outDesc->screenTitle = PortLocGet("common.confirm");
        outDesc->optionTitle = "";
        outDesc->body = PortLocGet("desc.confirm_dialog");
        break;
    case PORT_MENU_ITEM_BACK_GENERIC:
        outDesc->screenTitle = "";
        outDesc->optionTitle = PortLocGet("common.back");
        outDesc->body = PortLocGet("desc.back_generic");
        break;
    default:
        outDesc->hasContent = false;
        break;
    }
}

static int Utf8StepBytes(const char *p)
{
    const unsigned char b = (unsigned char)p[0];
    if (b < 0x80u)
        return 1;
    if (b >= 0xC2u && b <= 0xDFu && ((unsigned char)p[1] & 0xC0u) == 0x80u)
        return 2;
    if (b >= 0xE0u && b <= 0xEFu && ((unsigned char)p[1] & 0xC0u) == 0x80u && ((unsigned char)p[2] & 0xC0u) == 0x80u)
        return 3;
    if (b >= 0xF0u && b <= 0xF4u && ((unsigned char)p[1] & 0xC0u) == 0x80u && ((unsigned char)p[2] & 0xC0u) == 0x80u &&
        ((unsigned char)p[3] & 0xC0u) == 0x80u)
        return 4;
    return 1;
}

int PortBottomWrapText(const char *text, int maxCharsPerLine, int maxLines, char *outLines, int lineStride)
{
    if (!text || !text[0] || !outLines || maxCharsPerLine <= 0 || maxLines <= 0 || lineStride <= 1)
        return 0;

    const int maxBytes = lineStride - 1;
    int lineCount = 0;
    const char *p = text;
    while (*p && lineCount < maxLines) {
        while (*p == ' ')
            p++;
        if (!*p)
            break;
        if (*p == '\n') {
            p++;
            continue;
        }

        int len = 0;
        int chars = 0;
        int lastSpace = -1;
        while (p[len] && p[len] != '\n' && chars < maxCharsPerLine) {
            const int step = Utf8StepBytes(p + len);
            if (len + step > maxBytes)
                break;
            if (p[len] == ' ')
                lastSpace = len;
            len += step;
            chars++;
        }

        int take = len;
        const char *next = p + len;
        if (p[len] && p[len] != '\n' && p[len] != ' ') {
            if (lastSpace > 0) {
                take = lastSpace;
                next = p + lastSpace + 1;
            }
        } else if (p[len] == ' ' || p[len] == '\n') {
            next = p + len + 1;
        }

        while (take > 0 && p[take - 1] == ' ')
            take--;

        char *dst = outLines + lineCount * lineStride;
        if (take > 0)
            memcpy(dst, p, (size_t)take);
        dst[take] = '\0';
        lineCount++;
        p = next;
    }
    return lineCount;
}
