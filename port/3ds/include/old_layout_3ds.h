#ifndef GTASA_3DS_OLD_LAYOUT_H
#define GTASA_3DS_OLD_LAYOUT_H

#include "bottom_pickers_3ds.h"
#include "touch_sticks_3ds.h"

// Touch controls standing in for ZL, ZR, and the C-Stick or D-Pad on Old 3DS.
enum PortOldLayoutControl {
    PORT_OLD_LAYOUT_NONE,
    PORT_OLD_LAYOUT_ZL,
    // ZL and ZR together, since the resistive screen reports one touch point.
    PORT_OLD_LAYOUT_BACK,
    PORT_OLD_LAYOUT_ZR,
    PORT_OLD_LAYOUT_STICK,
    PORT_OLD_LAYOUT_DPAD_UP,
    PORT_OLD_LAYOUT_DPAD_DOWN,
    PORT_OLD_LAYOUT_DPAD_LEFT,
    PORT_OLD_LAYOUT_DPAD_RIGHT
};

// Pages exposing touch shoulder controls; Pause Map offers ZL and ZR zoom only.
enum PortOldLayoutPage {
    PORT_OLD_LAYOUT_PAGE_NONE,
    PORT_OLD_LAYOUT_PAGE_PLAY,
    PORT_OLD_LAYOUT_PAGE_PLAY_DPAD,
    PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS,
    PORT_OLD_LAYOUT_PAGE_PAUSE_MAP
};

// Pixel bounds dividing the play screen into button strip, HUD band, map, and lower control zone.
const int PORT_OLD_LAYOUT_STRIP_BOTTOM = 34;
const int PORT_OLD_LAYOUT_HUD_BOTTOM = 74;
const int PORT_OLD_LAYOUT_MAP_SIDE = 200;
// Wider minimap used when the bottom-right control switches to the compact touch D-Pad.
const int PORT_OLD_LAYOUT_DPAD_MAP_WIDTH = 220;

// Compact touch D-Pad center, arm size, and outer square size in pixels.
const int PORT_OLD_LAYOUT_DPAD_X = 270;
const int PORT_OLD_LAYOUT_DPAD_Y = 157;
const int PORT_OLD_LAYOUT_DPAD_ARM = 28;
const int PORT_OLD_LAYOUT_DPAD_SIZE = 84;

// Fixed virtual stick circle matching the Touch Sticks view geometry and knob travel.
const int PORT_OLD_LAYOUT_STICK_X = PORT_TOUCH_STICK_RIGHT_CENTER_X;
const int PORT_OLD_LAYOUT_STICK_Y = 157;
const int PORT_OLD_LAYOUT_STICK_RADIUS = PORT_TOUCH_STICK_BASE_RADIUS;
const int PORT_OLD_LAYOUT_KNOB_RADIUS = PORT_TOUCH_STICK_KNOB_RADIUS;
const int PORT_OLD_LAYOUT_STICK_TRAVEL = PORT_TOUCH_STICK_TRAVEL;

// Pause Map touch zoom strip bounds beneath the controls card and waypoint bar.
const int PORT_OLD_LAYOUT_PAUSE_ZOOM_X0 = 10;
const int PORT_OLD_LAYOUT_PAUSE_ZOOM_MID_X = 160;
const int PORT_OLD_LAYOUT_PAUSE_ZOOM_X1 = 310;
const int PORT_OLD_LAYOUT_PAUSE_ZOOM_Y0 = 190;
const int PORT_OLD_LAYOUT_PAUSE_ZOOM_Y1 = 234;

// Maximum touch duration counted as a tap for latched vehicle looks.
const unsigned PORT_OLD_LAYOUT_TAP_MS = 300;

// Return the rectangle of a control, or false if the page omits it.
bool PortOldLayoutRect(PortOldLayoutPage page, PortOldLayoutControl control, PortBottomRect *outRect);
// Return the control owning a touch starting at the given coordinates.
PortOldLayoutControl PortOldLayoutAt(PortOldLayoutPage page, int x, int y);
// Return the native D-Pad button bit for a touch D-Pad control, or zero.
unsigned PortOldLayoutDpadButton(PortOldLayoutControl control);

// Knob offset in screen pixels from the fixed center, clamped to the travel circle.
void PortOldLayoutStickKnob(int x, int y, int *outDx, int *outDy);
// Normalized stick deflection from the fixed center, right and down positive, clamped to radius one.
void PortOldLayoutDeflection(int x, int y, float *outX, float *outY);
// Raw C-Stick axis values from the fixed center, right and up positive.
void PortOldLayoutStickAxes(int x, int y, int *outX, int *outY);

// State tracking a vehicle look latched by a short tap.
struct PortOldLayoutLatch {
    PortOldLayoutControl touched;
    unsigned sinceMs;
    PortOldLayoutControl latched;
    // Set when the current touch started to clear an existing latch.
    bool ending;
};

// Advance latch state for one frame and return the active control.
PortOldLayoutControl PortOldLayoutStep(PortOldLayoutLatch *latch, PortOldLayoutControl touched, unsigned nowMs,
                                       bool keepsLooks, bool cancelledBySlide = false);

// Default Gyro Aim mode for the console model when sa.ini omits it.
int PortOldLayoutDefaultGyroMode(bool isOld3ds);

#endif
