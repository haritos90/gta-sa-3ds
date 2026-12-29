#ifndef GTASA_3DS_OLD_LAYOUT_H
#define GTASA_3DS_OLD_LAYOUT_H

#include "bottom_pickers_3ds.h"

// Touch controls standing in for ZL, ZR, and the C-Stick on Old 3DS.
enum PortOldLayoutControl {
    PORT_OLD_LAYOUT_NONE,
    PORT_OLD_LAYOUT_ZL,
    // ZL and ZR together, since the resistive screen reports one touch point.
    PORT_OLD_LAYOUT_BACK,
    PORT_OLD_LAYOUT_ZR,
    PORT_OLD_LAYOUT_STICK
};

// Pages exposing touch shoulder controls; Pause Map offers ZL and ZR zoom only.
enum PortOldLayoutPage {
    PORT_OLD_LAYOUT_PAGE_NONE,
    PORT_OLD_LAYOUT_PAGE_PLAY,
    PORT_OLD_LAYOUT_PAGE_PAUSE_MAP
};

// Pixel bounds dividing the play screen into button strip, HUD band, map, and stick zone.
const int PORT_OLD_LAYOUT_STRIP_BOTTOM = 52;
const int PORT_OLD_LAYOUT_HUD_BOTTOM = 100;
const int PORT_OLD_LAYOUT_MAP_SIDE = 140;

// Resting stick circle center and radii; active touches recenter at touchdown.
const int PORT_OLD_LAYOUT_STICK_X = 248;
const int PORT_OLD_LAYOUT_STICK_Y = 170;
const int PORT_OLD_LAYOUT_STICK_RADIUS = 54;
const int PORT_OLD_LAYOUT_KNOB_RADIUS = 20;
// Thumb travel in pixels that yields full stick deflection.
const int PORT_OLD_LAYOUT_STICK_TRAVEL = 36;
// Minimum travel distance kept when touchdown happens near a screen edge.
const int PORT_OLD_LAYOUT_STICK_TRAVEL_LEAST = 12;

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

// Normalized stick deflection from touchdown, right and down positive, clamped to radius one.
void PortOldLayoutDeflection(int startX, int startY, int x, int y, float *outX, float *outY);
// Raw C-Stick axis values from touchdown, right and up positive.
void PortOldLayoutStickAxes(int startX, int startY, int x, int y, int *outX, int *outY);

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
                                       bool keepsLooks);

// Default Gyro Aim mode for the console model when sa.ini omits it.
int PortOldLayoutDefaultGyroMode(bool isOld3ds);

#endif
