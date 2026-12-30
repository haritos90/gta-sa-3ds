// Host unit tests for the Old 3DS bottom-screen touch layout, defaults, stick, latches, and views.
#include "../source/input_3ds.h"
#include "bottom_ui_state_3ds.h"
#include "gyro_3ds.h"
#include "old_layout_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const int RAW_MAX = PORT_TOUCH_STICK_RAW_MAX;

PortBottomUiState Playing()
{
    PortBottomUiState state;
    PortBottomStateInit(state, false);
    PortBottomStateSetScreenMode(state, PORT_BOTTOM_MODE_OLD_3DS);
    state.gameplayStarted = true;
    state.inGameplayScene = true;
    return state;
}

bool RectInsideRoundedBezel(PortBottomUiView view, const PortBottomRect &map, const PortBottomRect &rect)
{
    float inset = 0.0f;
    float radius = 0.0f;
    PortBottomGetMapBezelMetrics(view, &inset, &radius);
    // Match the inner stroke edge of the rounded bezel (1.75 px inside the outer clip).
    inset += 1.75f;
    radius = radius > 1.75f ? radius - 1.75f : 0.0f;
    const float cx = 0.5f * (float)(map.x0 + map.x1);
    const float cy = 0.5f * (float)(map.y0 + map.y1);
    const float halfW = 0.5f * (float)(map.x1 - map.x0) - inset;
    const float halfH = 0.5f * (float)(map.y1 - map.y0) - inset;
    const float xs[2] = {(float)rect.x0, (float)rect.x1};
    const float ys[2] = {(float)rect.y0, (float)rect.y1};
    for (int ix = 0; ix < 2; ix++) {
        for (int iy = 0; iy < 2; iy++) {
            float clampedX = 0.0f;
            float clampedY = 0.0f;
            if (PortBottomClampToRoundedRect(xs[ix] - cx, ys[iy] - cy, halfW, halfH, radius, &clampedX, &clampedY))
                return false;
        }
    }
    return true;
}

PortBottomAction Tap(PortBottomUiState &state, int x, int y)
{
    PortBottomTouchDown(state, x, y, 0.0f, 1.0f);
    return PortBottomTouchUp(state, x, y);
}

void CheckDefaults()
{
    CHECK(PortBottomDefaultScreenMode(true) == PORT_BOTTOM_MODE_OLD_3DS);
    CHECK(PortBottomDefaultScreenMode(false) == PORT_BOTTOM_MODE_FULL_MAP);
    CHECK(PortOldLayoutDefaultGyroMode(true) == PORT_GYRO_ON_FOOT);
    CHECK(PortOldLayoutDefaultGyroMode(false) == PORT_GYRO_OFF);
    CHECK(PortBottomClampScreenMode(PORT_BOTTOM_MODE_OLD_3DS) == PORT_BOTTOM_MODE_OLD_3DS);
    CHECK(PortBottomClampScreenMode(PORT_BOTTOM_MODE_SHOULDER_MAP) == PORT_BOTTOM_MODE_SHOULDER_MAP);
    CHECK(PortBottomClampScreenMode(PORT_BOTTOM_MODE_COUNT) == PORT_BOTTOM_MODE_FULL_MAP);
}

void CheckZones()
{
    const PortOldLayoutPage play = PORT_OLD_LAYOUT_PAGE_PLAY;
    CHECK(PortOldLayoutAt(play, 0, 0) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(play, 106, 33) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(play, 107, 0) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(play, 212, 33) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(play, 213, 0) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(play, 319, 33) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(play, 160, 34) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(play, 200, 73) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(play, 199, 157) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(play, 200, 74) == PORT_OLD_LAYOUT_STICK);
    CHECK(PortOldLayoutAt(play, 319, 239) == PORT_OLD_LAYOUT_STICK);
    CHECK(PortOldLayoutAt(play, 320, 157) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_NONE, 10, 10) == PORT_OLD_LAYOUT_NONE);

    // Pause Map touch zoom strip sits below the compacted card and waypoint bar.
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 10, 190) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 159, 233) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 160, 190) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 309, 233) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 85, 189) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 235, 234) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(PORT_OLD_LAYOUT_PAGE_PAUSE_MAP, 160, 26) == PORT_OLD_LAYOUT_NONE);
    CHECK(PORT_OLD_LAYOUT_PAUSE_ZOOM_Y0 > 187);
    CHECK(PORT_OLD_LAYOUT_PAUSE_ZOOM_Y1 <= PORT_BOTTOM_SCREEN_HEIGHT);

    // The fixed stick matches the Touch Sticks dimensions and keeps its full knob sweep inside the right panel.
    CHECK(PORT_OLD_LAYOUT_STRIP_BOTTOM == 34 && PORT_OLD_LAYOUT_HUD_BOTTOM == 74);
    CHECK(PORT_OLD_LAYOUT_MAP_SIDE == 200);
    CHECK(PORT_OLD_LAYOUT_STICK_X == PORT_TOUCH_STICK_RIGHT_CENTER_X && PORT_OLD_LAYOUT_STICK_Y == 157);
    CHECK(PORT_OLD_LAYOUT_STICK_RADIUS == PORT_TOUCH_STICK_BASE_RADIUS &&
          PORT_OLD_LAYOUT_KNOB_RADIUS == PORT_TOUCH_STICK_KNOB_RADIUS &&
          PORT_OLD_LAYOUT_STICK_TRAVEL == PORT_TOUCH_STICK_TRAVEL);
    CHECK(PORT_OLD_LAYOUT_STICK_X - PORT_OLD_LAYOUT_STICK_RADIUS > PORT_OLD_LAYOUT_MAP_SIDE);
    CHECK(PORT_OLD_LAYOUT_STICK_X + PORT_OLD_LAYOUT_STICK_RADIUS < PORT_BOTTOM_SCREEN_WIDTH);
    CHECK(PORT_OLD_LAYOUT_STICK_X - PORT_OLD_LAYOUT_STICK_TRAVEL - PORT_OLD_LAYOUT_KNOB_RADIUS >=
          PORT_OLD_LAYOUT_MAP_SIDE);
    CHECK(PORT_OLD_LAYOUT_STICK_X + PORT_OLD_LAYOUT_STICK_TRAVEL + PORT_OLD_LAYOUT_KNOB_RADIUS <=
          PORT_BOTTOM_SCREEN_WIDTH);
    CHECK(PORT_OLD_LAYOUT_STICK_Y - PORT_OLD_LAYOUT_STICK_TRAVEL - PORT_OLD_LAYOUT_KNOB_RADIUS >=
          PORT_OLD_LAYOUT_HUD_BOTTOM);
    CHECK(PORT_OLD_LAYOUT_STICK_Y + PORT_OLD_LAYOUT_STICK_TRAVEL + PORT_OLD_LAYOUT_KNOB_RADIUS <=
          PORT_BOTTOM_SCREEN_HEIGHT);
    CHECK(PORT_BOTTOM_SCREEN_HEIGHT - PORT_OLD_LAYOUT_HUD_BOTTOM == 166);

    // No button in the play layout overlaps any Old 3DS touch control, and every HUD item stays clear.
    PortBottomLayout layout;
    PortBottomGetLayout(PORT_BOTTOM_VIEW_OLD_3DS, true, true, true, &layout);
    CHECK(layout.hasMap && layout.hasHud && layout.buttonCount == 2);
    CHECK(layout.starsPerRow == PORT_BOTTOM_WANTED_STARS);
    CHECK(layout.mapViewport.x0 == 0 && layout.mapViewport.y0 == 74 && layout.mapViewport.x1 == 200 &&
          layout.mapViewport.y1 == 240);
    CHECK(layout.weaponIconRect.x0 == 4 && layout.weaponIconRect.y0 == 35 && layout.weaponIconRect.x1 == 40 &&
          layout.weaponIconRect.y1 == 71);
    CHECK(layout.healthBar.y0 == 37 && layout.healthBar.y1 == 47);
    CHECK(layout.armourBar.y0 == 49 && layout.armourBar.y1 == 59);
    CHECK(layout.oxygenBar.y0 == 61 && layout.oxygenBar.y1 == 71);
    CHECK(layout.healthBar.y1 + 2 <= layout.armourBar.y0 && layout.armourBar.y1 + 2 <= layout.oxygenBar.y0);
    CHECK(layout.oxygenBar.y1 <= PORT_OLD_LAYOUT_HUD_BOTTOM - 2);
    CHECK(layout.clockRect.y0 == 36 && layout.clockRect.y1 == 46 && layout.starY == 49);
    CHECK(layout.cashRect.y0 == 61 && layout.cashRect.y1 == 71);
    // Verify clock, wanted stars, and cash glyph cells plus +/-1 px outlines stay strictly separated.
    const int hudEdge = 1;
    const int clockTall = 10;
    const int starTall = 9;
    const int cashTall = 10;
    CHECK(layout.clockRect.y0 - hudEdge > PORT_OLD_LAYOUT_STRIP_BOTTOM);
    CHECK(layout.clockRect.y0 + clockTall + hudEdge < layout.starY - hudEdge);
    CHECK(layout.starY + starTall + hudEdge < layout.cashRect.y0 - hudEdge);
    CHECK(layout.cashRect.y0 + cashTall + hudEdge < PORT_OLD_LAYOUT_HUD_BOTTOM - 1);
    CHECK(layout.clockRect.y1 < layout.cashRect.y0 && layout.cashRect.y1 <= PORT_OLD_LAYOUT_HUD_BOTTOM - 2);
    // Verify all six wanted stars clear the bars horizontally, each other, and the screen edge.
    const int starHalfW = 5;
    CHECK(layout.starCenterX[0] - starHalfW - hudEdge > layout.armourBar.x1);
    CHECK(layout.starCenterX[PORT_BOTTOM_WANTED_STARS - 1] + starHalfW + hudEdge < PORT_BOTTOM_SCREEN_WIDTH);
    for (int i = 1; i < PORT_BOTTOM_WANTED_STARS; i++)
        CHECK(layout.starCenterX[i] - layout.starCenterX[i - 1] > 2 * (starHalfW + hudEdge));
    for (int i = 0; i < layout.buttonCount; i++) {
        const PortBottomRect &r = layout.buttons[i].rect;
        CHECK(r.x0 >= 0 && r.y0 >= 0 && r.x1 <= PORT_BOTTOM_SCREEN_WIDTH && r.y1 <= PORT_BOTTOM_SCREEN_HEIGHT);
        for (int y = r.y0; y < r.y1; y++) {
            for (int x = r.x0; x < r.x1; x++) {
                if (PortOldLayoutAt(play, x, y) != PORT_OLD_LAYOUT_NONE) {
                    CHECK(!"a button covers a touch control");
                    return;
                }
            }
        }
    }

    // Aircraft telemetry cards and MAP badge fit strictly inside the rounded bezel and clear the player arrow.
    PortBottomRect alt;
    PortBottomRect horizon;
    CHECK(PortBottomGetAircraftCardRects(PORT_BOTTOM_VIEW_OLD_3DS, true, &alt, &horizon));
    CHECK(alt.x0 == 169 && alt.y0 == 86 && alt.x1 == 191 && alt.y1 == 228);
    CHECK(horizon.x0 == 10 && horizon.y0 == 175 && horizon.x1 == 72 && horizon.y1 == 231);
    CHECK(alt.x0 >= layout.mapViewport.x0 && alt.y0 >= layout.mapViewport.y0 && alt.x1 <= layout.mapViewport.x1 &&
          alt.y1 <= layout.mapViewport.y1);
    CHECK(horizon.x0 >= layout.mapViewport.x0 && horizon.y0 >= layout.mapViewport.y0 &&
          horizon.x1 <= layout.mapViewport.x1 && horizon.y1 <= layout.mapViewport.y1);
    const PortBottomRect mapBadge = {10, 84, 44, 102};
    const PortBottomRect interiorBadge = {layout.mapViewport.x1 - 76, layout.mapViewport.y1 - 28,
                                          layout.mapViewport.x1 - 10, layout.mapViewport.y1 - 10};
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS, layout.mapViewport, mapBadge));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS, layout.mapViewport, interiorBadge));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS, layout.mapViewport, alt));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS, layout.mapViewport, horizon));
}

void CheckStick()
{
    const int cx = PORT_OLD_LAYOUT_STICK_X;
    const int cy = PORT_OLD_LAYOUT_STICK_Y;
    const int travel = PORT_OLD_LAYOUT_STICK_TRAVEL;
    const int dead = PORT_TOUCH_STICK_DEAD_CENTER;
    int x = 0;
    int y = 0;
    float shareX = 0.0f;
    float shareY = 0.0f;

    // Deflection measures from the fixed center and keeps a dead zone around rest.
    PortOldLayoutStickAxes(cx, cy, &x, &y);
    CHECK(x == 0 && y == 0);
    PortOldLayoutStickAxes(cx + dead, cy, &x, &y);
    CHECK(x == 0 && y == 0);
    PortOldLayoutStickAxes(cx, cy - dead, &x, &y);
    CHECK(x == 0 && y == 0);
    PortOldLayoutStickAxes(cx + 2, cy + 2, &x, &y);
    CHECK(x == 0 && y == 0);

    // Just outside the dead zone yields a small directional output without jumping.
    PortOldLayoutDeflection(cx + dead + 1, cy, &shareX, &shareY);
    CHECK(shareX > 0.0f && shareX < 0.1f && shareY == 0.0f);

    // Deflection reaches full range at knob travel and stays clamped past the rim.
    PortOldLayoutStickAxes(cx + travel, cy, &x, &y);
    CHECK(x == RAW_MAX && y == 0);
    PortOldLayoutStickAxes(cx - travel, cy, &x, &y);
    CHECK(x == -RAW_MAX && y == 0);
    PortOldLayoutStickAxes(cx, cy - travel, &x, &y);
    CHECK(x == 0 && y == RAW_MAX);
    PortOldLayoutStickAxes(cx, cy + travel, &x, &y);
    CHECK(x == 0 && y == -RAW_MAX);
    PortOldLayoutStickAxes(0, cy, &x, &y);
    CHECK(x == -RAW_MAX && y == 0);
    PortOldLayoutStickAxes(319, cy, &x, &y);
    CHECK(x == RAW_MAX && y == 0);
    PortOldLayoutStickAxes(cx, 0, &x, &y);
    CHECK(x == 0 && y == RAW_MAX);
    PortOldLayoutStickAxes(cx, 239, &x, &y);
    CHECK(x == 0 && y == -RAW_MAX);

    // Physical C-Stick and touch stick coexist cleanly with the larger deflection winning.
    int mergedX = 120;
    int mergedY = 0;
    PortOldLayoutStickAxes(cx + 10, cy, &x, &y);
    PortTouchStickMerge(x, y, &mergedX, &mergedY);
    CHECK(mergedX == 120 && mergedY == 0);
    PortOldLayoutStickAxes(cx, cy - travel, &x, &y);
    PortTouchStickMerge(x, y, &mergedX, &mergedY);
    CHECK(mergedX == 0 && mergedY == RAW_MAX);

    // Knob offset matches Touch Sticks smooth center-pill drag clamped to travel radius.
    int knobDx = 99;
    int knobDy = 99;
    PortOldLayoutStickKnob(cx, cy, &knobDx, &knobDy);
    CHECK(knobDx == 0 && knobDy == 0);
    PortOldLayoutStickKnob(cx + 3, cy - 2, &knobDx, &knobDy);
    CHECK(knobDx == 3 && knobDy == -2);
    PortOldLayoutStickKnob(cx + 100, cy, &knobDx, &knobDy);
    CHECK(knobDx == travel && knobDy == 0);
    PortOldLayoutStickKnob(cx, cy - 100, &knobDx, &knobDy);
    CHECK(knobDx == 0 && knobDy == -travel);
    int touchDx = 0;
    int touchDy = 0;
    PortOldLayoutStickKnob(cx + 25, cy - 15, &knobDx, &knobDy);
    PortTouchStickKnob(PORT_TOUCH_STICK_RIGHT, PORT_TOUCH_STICK_RIGHT_CENTER_X + 25,
                       PORT_TOUCH_STICK_CENTER_Y - 15, &touchDx, &touchDy);
    CHECK(knobDx == touchDx && knobDy == touchDy);

    // Diagonal deflections stay clamped to the circular stick range and keep the knob inside the travel circle.
    for (int d = 0; d <= 80; d += 4) {
        PortOldLayoutDeflection(cx + d, cy - d, &shareX, &shareY);
        const float magSq = shareX * shareX + shareY * shareY;
        CHECK(magSq <= 1.0001f);
        PortOldLayoutStickAxes(cx + d, cy - d, &x, &y);
        CHECK(x == y && x * x + y * y <= (RAW_MAX + 1) * (RAW_MAX + 1));
    }
}

void CheckLatch()
{
    PortOldLayoutLatch latch;
    memset(&latch, 0, sizeof(latch));
    const PortOldLayoutControl none = PORT_OLD_LAYOUT_NONE;
    const PortOldLayoutControl zl = PORT_OLD_LAYOUT_ZL;
    const PortOldLayoutControl zr = PORT_OLD_LAYOUT_ZR;

    // On foot buttons act only while held.
    CHECK(PortOldLayoutStep(&latch, zl, 1000, false) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 1050, false) == none);
    // In a vehicle a short tap latches look until the next touch of that button.
    CHECK(PortOldLayoutStep(&latch, zl, 2000, true) == zl);
    CHECK(PortOldLayoutStep(&latch, zl, 2100, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 2200, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 60000, true) == zl);
    CHECK(PortOldLayoutStep(&latch, zl, 60100, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 60150, true) == none);
    CHECK(PortOldLayoutStep(&latch, none, 60200, true) == none);
    // A hold longer than the tap threshold does not latch.
    CHECK(PortOldLayoutStep(&latch, zr, 61000, true) == zr);
    CHECK(PortOldLayoutStep(&latch, none, 61000 + PORT_OLD_LAYOUT_TAP_MS + 1, true) == none);
    // Another shoulder button replaces the latch, and touching the stick clears it.
    CHECK(PortOldLayoutStep(&latch, zl, 62000, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 62100, true) == zl);
    CHECK(PortOldLayoutStep(&latch, zr, 62200, true) == zr);
    CHECK(PortOldLayoutStep(&latch, none, 62300, true) == zr);
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_STICK, 62400, true) == PORT_OLD_LAYOUT_STICK);
    CHECK(PortOldLayoutStep(&latch, none, 62450, true) == none);
    // Exiting a vehicle clears a latched look-back permanently.
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_BACK, 63000, true) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutStep(&latch, none, 63100, true) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutStep(&latch, none, 63200, false) == none);
    CHECK(PortOldLayoutStep(&latch, none, 63300, true) == none);
    // Unsigned millisecond wraparound still classifies a short tap correctly.
    CHECK(PortOldLayoutStep(&latch, zl, 0xFFFFFFF0u, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 0x40u, true) == zl);
    // Sliding off a short tap cancels it without latching look ON.
    memset(&latch, 0, sizeof(latch));
    CHECK(PortOldLayoutStep(&latch, zl, 70000, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 70080, true, true) == none);
    CHECK(PortOldLayoutStep(&latch, none, 70120, true) == none);
    // Wobbling off a long hold leaves it unlatched without resetting timing state.
    CHECK(PortOldLayoutStep(&latch, zr, 71000, true) == zr);
    CHECK(PortOldLayoutStep(&latch, zr, 71000 + PORT_OLD_LAYOUT_TAP_MS + 50, true) == zr);
    CHECK(PortOldLayoutStep(&latch, none, 71000 + PORT_OLD_LAYOUT_TAP_MS + 60, true, true) == none);
    CHECK(PortOldLayoutStep(&latch, none, 71000 + PORT_OLD_LAYOUT_TAP_MS + 70, true) == none);
    CHECK(latch.touched == none && latch.latched == none && !latch.ending);
    // Wobbling off an unlatch tap completes the unlatch without re-latching.
    CHECK(PortOldLayoutStep(&latch, zl, 72000, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 72080, true) == zl);
    CHECK(PortOldLayoutStep(&latch, zl, 72200, true) == zl);
    CHECK(PortOldLayoutStep(&latch, none, 72250, true, true) == none);
    CHECK(PortOldLayoutStep(&latch, none, 72300, true) == none);
    CHECK(!latch.ending && latch.latched == none);
}

void CheckViews()
{
    PortBottomUiState state = Playing();
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_OLD_3DS);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY);
    CHECK(PortBottomShouldHideTopRadar(state) && PortBottomShouldHideTopStats(state));
    state.topHudMode = PORT_TOP_HUD_FULL;
    CHECK(!PortBottomShouldHideTopRadar(state) && !PortBottomShouldHideTopStats(state));
    state.topHudMode = PORT_TOP_HUD_AUTO;

    // Active stick touches keep ownership until release even if dragged outside their zone.
    PortBottomTouchDown(state, 250, 170, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK);
    PortBottomTouchMove(state, 20, 20, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK && state.lastX == 20 && state.startX == 250);
    CHECK(PortBottomTouchUp(state, 20, 20) == PORT_BOTTOM_ACT_NONE);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);

    // Holding still on an Old 3DS control requests no redundant redraw.
    PortBottomTouchDown(state, 50, 20, 0.0f, 1.0f);
    const uint32_t drawn = state.touchActionCounter;
    PortBottomTouchMove(state, 50, 20, 0.0f, 1.0f);
    CHECK(state.touchActionCounter == drawn && PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL);
    PortBottomTouchCancel(state);

    // Tapping the square minimap opens the expanded map; closing restores live tracking.
    CHECK(Tap(state, 70, 170) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_EXPANDED_MAP);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    PortBottomTouchDown(state, 120, 120, 0.0f, 1.0f);
    PortBottomTouchMove(state, 60, 120, 0.0f, 1.0f);
    PortBottomTouchUp(state, 60, 120);
    CHECK(!state.followPlayer && !state.rotateWithCamera);
    CHECK(Tap(state, 280, 204) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_OLD_3DS && state.followPlayer && state.rotateWithCamera);

    // Opening the weapon picker claims the full bottom screen.
    CHECK(Tap(state, 30, 54) == PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER));
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_CLOSE_PICKER));

    // Pool and regular menus disable play controls, while Pause Map enables zoom buttons.
    state.poolActive = true;
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_POOL);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    state.poolActive = false;
    state.inMenu = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    state.oldLayoutPauseMap = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
    PortBottomTouchDown(state, 235, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZR);
    PortBottomTouchUp(state, 235, 212);
    PortBottomTouchDown(state, 85, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL);
    PortBottomTouchUp(state, 85, 212);

    // Pause Map touch zoom buttons respect slide-out release without activating the sibling button.
    PortBottomTouchDown(state, 85, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL);
    const uint32_t pauseBeforeSlide = state.touchActionCounter;
    PortBottomTouchMove(state, 86, 211, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL && state.touchActionCounter == pauseBeforeSlide);
    PortBottomTouchMove(state, 235, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE &&
          state.touchActionCounter == pauseBeforeSlide + 1);
    PortBottomTouchMove(state, 85, 160, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE &&
          state.touchActionCounter == pauseBeforeSlide + 1);
    // Sliding back onto the originally pressed button stays released until touch-up.
    PortBottomTouchMove(state, 85, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE &&
          state.touchActionCounter == pauseBeforeSlide + 1);
    PortBottomTouchUp(state, 85, 212);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);

    PortBottomTouchDown(state, 235, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZR);
    PortBottomTouchMove(state, 85, 212, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    PortBottomTouchUp(state, 85, 212);

    // An active touch never transfers onto a different Old 3DS page after a transition.
    state = Playing();
    PortBottomTouchDown(state, 240, 200, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK);
    state.inMenu = true;
    state.oldLayoutPauseMap = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    PortBottomTouchCancel(state);
    CHECK(state.oldLayoutStartPage == PORT_OLD_LAYOUT_PAGE_NONE);
    PortBottomTouchDown(state, 240, 200, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZR);
    state.inMenu = false;
    state.oldLayoutPauseMap = false;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    PortBottomTouchCancel(state);

    // Non-shoulder modes before Old 3DS never activate Old 3DS controls on New 3DS, even on Pause Map.
    for (int mode = 0; mode < PORT_BOTTOM_MODE_OLD_3DS; mode++) {
        state = Playing();
        state.oldLayoutPauseMap = true;
        state.oldConsole = false;
        PortBottomStateSetScreenMode(state, mode);
        CHECK(PortBottomResolveView(state) != PORT_BOTTOM_VIEW_OLD_3DS);
        CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
        state.inMenu = true;
        CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
        // On Old 3DS hardware, Pause Map touch zoom stays available for every mode.
        state.oldConsole = true;
        CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
        state.inMenu = false;
        CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    }

    // Mode note and fingerprint tracking stay wired for Old 3DS.
    CHECK(PortBottomModeNote(PORT_BOTTOM_MODE_OLD_3DS)[0] != '\0');
    PortBottomRenderFingerprint a;
    PortBottomRenderFingerprint b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    CHECK(PortBottomFingerprintEqual(a, b));
    b.oldLayoutHash = 1u;
    CHECK(!PortBottomFingerprintUrgentEqual(a, b));
    CHECK(!PortBottomFingerprintEqual(a, b));
}

void CheckSwappedDpadAutoAdjust()
{
    const PortOldLayoutPage dpadPage = PORT_OLD_LAYOUT_PAGE_PLAY_DPAD;
    PortBottomLayout stickLayout;
    PortBottomLayout dpadLayout;
    PortBottomGetLayout(PORT_BOTTOM_VIEW_OLD_3DS, true, true, true, &stickLayout);
    PortBottomGetLayout(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, true, true, true, &dpadLayout);

    // Compact touch D-Pad uses a narrower panel than the virtual stick, widening the minimap further.
    PortBottomRect stickZone;
    CHECK(PortOldLayoutRect(PORT_OLD_LAYOUT_PAGE_PLAY, PORT_OLD_LAYOUT_STICK, &stickZone));
    const int stickZoneW = stickZone.x1 - stickZone.x0;
    const int stickZoneH = stickZone.y1 - stickZone.y0;
    const int dpadPanelW = PORT_BOTTOM_SCREEN_WIDTH - PORT_OLD_LAYOUT_DPAD_MAP_WIDTH;
    const int dpadPanelH = PORT_BOTTOM_SCREEN_HEIGHT - PORT_OLD_LAYOUT_HUD_BOTTOM;
    CHECK(PORT_OLD_LAYOUT_DPAD_MAP_WIDTH == 220 && dpadPanelW == 100);
    CHECK(PORT_OLD_LAYOUT_DPAD_X == 270 && PORT_OLD_LAYOUT_DPAD_Y == 157);
    CHECK(PORT_OLD_LAYOUT_DPAD_ARM == 28 && PORT_OLD_LAYOUT_DPAD_SIZE == 84);
    CHECK(dpadPanelW < stickZoneW && dpadPanelH == stickZoneH);

    // Bottom-left minimap widens from 200x166 to 220x166 when switching to the compact touch D-Pad.
    const int stickMapW = stickLayout.mapViewport.x1 - stickLayout.mapViewport.x0;
    const int stickMapH = stickLayout.mapViewport.y1 - stickLayout.mapViewport.y0;
    const int dpadMapW = dpadLayout.mapViewport.x1 - dpadLayout.mapViewport.x0;
    const int dpadMapH = dpadLayout.mapViewport.y1 - dpadLayout.mapViewport.y0;
    CHECK(stickMapW == 200 && stickMapH == 166);
    CHECK(dpadMapW == 220 && dpadMapH == 166);
    CHECK(dpadMapW > stickMapW && dpadMapH == stickMapH);
    CHECK(dpadLayout.mapViewport.x0 == 0 && dpadLayout.mapViewport.y0 == PORT_OLD_LAYOUT_HUD_BOTTOM);
    CHECK(dpadLayout.mapViewport.x1 == PORT_OLD_LAYOUT_DPAD_MAP_WIDTH &&
          dpadLayout.mapViewport.y1 == PORT_BOTTOM_SCREEN_HEIGHT);

    // All four touch D-Pad arms sit inside the right panel, match exact 28x28 cross bounds, and never overlap.
    const PortOldLayoutControl dirs[4] = {
        PORT_OLD_LAYOUT_DPAD_UP,
        PORT_OLD_LAYOUT_DPAD_DOWN,
        PORT_OLD_LAYOUT_DPAD_LEFT,
        PORT_OLD_LAYOUT_DPAD_RIGHT,
    };
    const unsigned expectedBits[4] = {
        PORT3DS_BUTTON_DPAD_UP,
        PORT3DS_BUTTON_DPAD_DOWN,
        PORT3DS_BUTTON_DPAD_LEFT,
        PORT3DS_BUTTON_DPAD_RIGHT,
    };
    const PortBottomRect expectedRects[4] = {
        {256, 115, 284, 143},
        {256, 171, 284, 199},
        {228, 143, 256, 171},
        {284, 143, 312, 171},
    };
    PortBottomRect dirRects[4];
    int minX = PORT_BOTTOM_SCREEN_WIDTH;
    int maxX = 0;
    int minY = PORT_BOTTOM_SCREEN_HEIGHT;
    int maxY = 0;
    for (int i = 0; i < 4; i++) {
        CHECK(PortOldLayoutRect(dpadPage, dirs[i], &dirRects[i]));
        CHECK(dirRects[i].x0 == expectedRects[i].x0 && dirRects[i].y0 == expectedRects[i].y0 &&
              dirRects[i].x1 == expectedRects[i].x1 && dirRects[i].y1 == expectedRects[i].y1);
        CHECK(dirRects[i].x1 - dirRects[i].x0 == 28 && dirRects[i].y1 - dirRects[i].y0 == 28);
        CHECK(dirRects[i].x0 > PORT_OLD_LAYOUT_DPAD_MAP_WIDTH && dirRects[i].x1 < PORT_BOTTOM_SCREEN_WIDTH);
        CHECK(dirRects[i].y0 > PORT_OLD_LAYOUT_HUD_BOTTOM && dirRects[i].y1 < PORT_BOTTOM_SCREEN_HEIGHT);
        CHECK(PortOldLayoutDpadButton(dirs[i]) == expectedBits[i]);
        const int cx = (dirRects[i].x0 + dirRects[i].x1) / 2;
        const int cy = (dirRects[i].y0 + dirRects[i].y1) / 2;
        CHECK(PortOldLayoutAt(dpadPage, cx, cy) == dirs[i]);
        if (dirRects[i].x0 < minX)
            minX = dirRects[i].x0;
        if (dirRects[i].x1 > maxX)
            maxX = dirRects[i].x1;
        if (dirRects[i].y0 < minY)
            minY = dirRects[i].y0;
        if (dirRects[i].y1 > maxY)
            maxY = dirRects[i].y1;
    }
    CHECK(minX == 228 && maxX == 312 && minY == 115 && maxY == 199);
    CHECK(maxX - minX == PORT_OLD_LAYOUT_DPAD_SIZE && maxY - minY == PORT_OLD_LAYOUT_DPAD_SIZE);
    for (int i = 0; i < 4; i++) {
        for (int j = i + 1; j < 4; j++) {
            const bool disjoint = dirRects[i].x1 <= dirRects[j].x0 || dirRects[j].x1 <= dirRects[i].x0 ||
                                  dirRects[i].y1 <= dirRects[j].y0 || dirRects[j].y1 <= dirRects[i].y0;
            CHECK(disjoint);
        }
    }
    // Center hub (256..284, 143..171), panel padding, and corners remain neutral; stick control is absent on PLAY_DPAD.
    CHECK(PortOldLayoutAt(dpadPage, PORT_OLD_LAYOUT_DPAD_X, PORT_OLD_LAYOUT_DPAD_Y) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, 256, 143) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, 283, 170) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, 224, 157) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, 315, 157) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, minX + 2, minY + 2) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(dpadPage, maxX - 2, maxY - 2) == PORT_OLD_LAYOUT_NONE);
    PortBottomRect unused;
    CHECK(!PortOldLayoutRect(dpadPage, PORT_OLD_LAYOUT_STICK, &unused));
    CHECK(!PortOldLayoutRect(PORT_OLD_LAYOUT_PAGE_PLAY, PORT_OLD_LAYOUT_DPAD_UP, &unused));
    CHECK(PortOldLayoutDpadButton(PORT_OLD_LAYOUT_ZL) == 0 && PortOldLayoutDpadButton(PORT_OLD_LAYOUT_STICK) == 0);

    // No button in the swapped layout covers any touch control, and aircraft cards fit inside the wider map.
    CHECK(dpadLayout.hasMap && dpadLayout.hasHud && dpadLayout.buttonCount == 2);
    for (int i = 0; i < dpadLayout.buttonCount; i++) {
        const PortBottomRect &r = dpadLayout.buttons[i].rect;
        for (int y = r.y0; y < r.y1; y++) {
            for (int x = r.x0; x < r.x1; x++) {
                if (PortOldLayoutAt(dpadPage, x, y) != PORT_OLD_LAYOUT_NONE) {
                    CHECK(!"a swapped-layout button covers a touch control");
                    return;
                }
            }
        }
    }
    PortBottomRect alt;
    PortBottomRect horizon;
    CHECK(PortBottomGetAircraftCardRects(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, true, &alt, &horizon));
    CHECK(alt.x0 == 189 && alt.y0 == 86 && alt.x1 == 211 && alt.y1 == 228);
    CHECK(horizon.x0 == 10 && horizon.y0 == 175 && horizon.x1 == 72 && horizon.y1 == 231);
    CHECK(alt.x0 >= dpadLayout.mapViewport.x0 && alt.y0 >= dpadLayout.mapViewport.y0 &&
          alt.x1 <= dpadLayout.mapViewport.x1 && alt.y1 <= dpadLayout.mapViewport.y1);
    CHECK(horizon.x0 >= dpadLayout.mapViewport.x0 && horizon.y0 >= dpadLayout.mapViewport.y0 &&
          horizon.x1 <= dpadLayout.mapViewport.x1 && horizon.y1 <= dpadLayout.mapViewport.y1);
    const PortBottomRect dpadBadge = {10, 84, 44, 102};
    const PortBottomRect dpadInterior = {dpadLayout.mapViewport.x1 - 76, dpadLayout.mapViewport.y1 - 28,
                                         dpadLayout.mapViewport.x1 - 10, dpadLayout.mapViewport.y1 - 10};
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, dpadLayout.mapViewport, dpadBadge));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, dpadLayout.mapViewport, dpadInterior));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, dpadLayout.mapViewport, alt));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_OLD_3DS_DPAD, dpadLayout.mapViewport, horizon));

    // Touch D-Pad buttons never latch in a vehicle and clear an existing shoulder look latch.
    PortOldLayoutLatch latch;
    memset(&latch, 0, sizeof(latch));
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_ZL, 1000, true) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_NONE, 1100, true) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_DPAD_UP, 1200, true) == PORT_OLD_LAYOUT_DPAD_UP);
    CHECK(PortOldLayoutStep(&latch, PORT_OLD_LAYOUT_NONE, 1250, true) == PORT_OLD_LAYOUT_NONE);

    // Old 3DS mode automatically switches views when Swap C-Stick & D-Pad toggles.
    PortBottomUiState state = Playing();
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_OLD_3DS);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY);
    state.swapCStickDpad = true;
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_OLD_3DS_DPAD);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY_DPAD);
    CHECK(PortBottomShouldHideTopRadar(state) && PortBottomShouldHideTopStats(state));

    // Touching the compact touch D-Pad activates each direction cleanly without leaking across page transitions.
    for (int i = 0; i < 4; i++) {
        const int cx = (dirRects[i].x0 + dirRects[i].x1) / 2;
        const int cy = (dirRects[i].y0 + dirRects[i].y1) / 2;
        PortBottomTouchDown(state, cx, cy, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == dirs[i]);
        CHECK(PortBottomTouchUp(state, cx, cy) == PORT_BOTTOM_ACT_NONE);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    }

    // Sliding off a pressed touch D-Pad arm releases it immediately without activating another arm.
    for (int i = 0; i < 4; i++) {
        const int cx = (dirRects[i].x0 + dirRects[i].x1) / 2;
        const int cy = (dirRects[i].y0 + dirRects[i].y1) / 2;
        const int other = (i + 1) % 4;
        const int ox = (dirRects[other].x0 + dirRects[other].x1) / 2;
        const int oy = (dirRects[other].y0 + dirRects[other].y1) / 2;
        PortBottomTouchDown(state, cx, cy, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == dirs[i]);
        // Small resistive jitter inside the pressed arm keeps it active without forcing redraws.
        const uint32_t beforeJitter = state.touchActionCounter;
        PortBottomTouchMove(state, cx + 1, cy - 1, 0.0f, 1.0f);
        PortBottomTouchMove(state, cx - 1, cy + 1, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == dirs[i]);
        CHECK(state.touchActionCounter == beforeJitter);
        // Sliding into the center hub releases the button and requests one urgent redraw.
        PortBottomTouchMove(state, PORT_OLD_LAYOUT_DPAD_X, PORT_OLD_LAYOUT_DPAD_Y, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == beforeJitter + 1);
        // Sliding onto an adjacent arm or outside stays released with no extra redraws.
        const uint32_t afterSlideOut = state.touchActionCounter;
        PortBottomTouchMove(state, ox, oy, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == afterSlideOut);
        PortBottomTouchMove(state, 100, 150, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == afterSlideOut);
        // Sliding back onto the originally pressed arm stays released until touch-up.
        PortBottomTouchMove(state, cx, cy, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == afterSlideOut);
        CHECK(PortBottomTouchUp(state, cx, cy) == PORT_BOTTOM_ACT_NONE);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    }

    // Shoulder strip buttons skip jitter redraws and release immediately when sliding off-button.
    const int shoulderX[3] = {50, 160, 260};
    const PortOldLayoutControl shoulderCtrl[3] = {PORT_OLD_LAYOUT_ZL, PORT_OLD_LAYOUT_BACK, PORT_OLD_LAYOUT_ZR};
    for (int i = 0; i < 3; i++) {
        const int otherX = shoulderX[(i + 1) % 3];
        PortBottomTouchDown(state, shoulderX[i], 16, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == shoulderCtrl[i]);
        const uint32_t beforeJitter = state.touchActionCounter;
        PortBottomTouchMove(state, shoulderX[i] + 1, 17, 0.0f, 1.0f);
        PortBottomTouchMove(state, shoulderX[i] - 1, 15, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == shoulderCtrl[i]);
        CHECK(state.touchActionCounter == beforeJitter);
        // Sliding onto a neighboring shoulder button or below the strip releases immediately.
        PortBottomTouchMove(state, otherX, 16, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == beforeJitter + 1);
        PortBottomTouchMove(state, shoulderX[i], PORT_OLD_LAYOUT_STRIP_BOTTOM + 10, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == beforeJitter + 1);
        // Sliding back onto the originally pressed shoulder button stays released until touch-up.
        PortBottomTouchMove(state, shoulderX[i], 16, 0.0f, 1.0f);
        CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
        CHECK(state.touchActionCounter == beforeJitter + 1);
        PortBottomTouchCancel(state);
    }

    // Resistive jitter across the zero-gap ZL/BACK seam latches release until a fresh touchdown.
    PortBottomTouchDown(state, 106, 16, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL);
    const uint32_t beforeSeamJitter = state.touchActionCounter;
    PortBottomTouchMove(state, 107, 16, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    CHECK(state.touchActionCounter == beforeSeamJitter + 1);
    PortBottomTouchMove(state, 106, 16, 0.0f, 1.0f);
    PortBottomTouchMove(state, 107, 16, 0.0f, 1.0f);
    PortBottomTouchMove(state, 106, 16, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    CHECK(state.touchActionCounter == beforeSeamJitter + 1);
    PortBottomTouchUp(state, 106, 16);
    PortBottomTouchDown(state, 106, 16, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZL);
    PortBottomTouchCancel(state);

    // Virtual camera stick drags keep requesting redraws so the knob tracks thumb motion.
    PortBottomUiState stickState = Playing();
    PortBottomTouchDown(stickState, 270, 157, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(stickState) == PORT_OLD_LAYOUT_STICK);
    const uint32_t beforeStickDrag = stickState.touchActionCounter;
    PortBottomTouchMove(stickState, 270, 157, 0.0f, 1.0f);
    CHECK(stickState.touchActionCounter == beforeStickDrag);
    PortBottomTouchMove(stickState, 271, 157, 0.0f, 1.0f);
    CHECK(stickState.touchActionCounter == beforeStickDrag + 1);
    PortBottomTouchMove(stickState, 280, 152, 0.0f, 1.0f);
    CHECK(stickState.touchActionCounter == beforeStickDrag + 2);
    PortBottomTouchCancel(stickState);

    // Tapping the newly expanded right region of the minimap opens Expanded Map and closes back to D-Pad view.
    CHECK(Tap(state, 224, 170) == PORT_BOTTOM_ACT_NONE);
    CHECK(Tap(state, 215, 170) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_EXPANDED_MAP);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    CHECK(Tap(state, 280, 204) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_OLD_3DS_DPAD && state.followPlayer &&
          state.rotateWithCamera);

    // Pause Map touch zoom strip stays enabled and active touches never cross page boundaries.
    PortBottomTouchDown(state, PORT_OLD_LAYOUT_DPAD_X, dirRects[0].y0 + 10, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_DPAD_UP);
    state.swapCStickDpad = false;
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    state.swapCStickDpad = true;
    PortBottomTouchCancel(state);
    state.inMenu = true;
    state.oldLayoutPauseMap = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
}

void CheckShoulderMapLayout()
{
    const PortOldLayoutPage page = PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS;
    CHECK(PortOldLayoutAt(page, 0, 0) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(page, 106, 33) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(page, 107, 0) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(page, 212, 33) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(page, 213, 0) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(page, 319, 33) == PORT_OLD_LAYOUT_ZR);
    // Neither stick nor D-Pad controls exist below the shoulder strip.
    CHECK(PortOldLayoutAt(page, 240, 150) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(page, PORT_OLD_LAYOUT_DPAD_X, PORT_OLD_LAYOUT_DPAD_Y - PORT_OLD_LAYOUT_DPAD_ARM) ==
          PORT_OLD_LAYOUT_NONE);
    PortBottomRect unused;
    CHECK(!PortOldLayoutRect(page, PORT_OLD_LAYOUT_STICK, &unused));
    CHECK(!PortOldLayoutRect(page, PORT_OLD_LAYOUT_DPAD_UP, &unused));
    CHECK(!PortOldLayoutRect(page, PORT_OLD_LAYOUT_DPAD_DOWN, &unused));
    CHECK(!PortOldLayoutRect(page, PORT_OLD_LAYOUT_DPAD_LEFT, &unused));
    CHECK(!PortOldLayoutRect(page, PORT_OLD_LAYOUT_DPAD_RIGHT, &unused));

    PortBottomLayout layout;
    PortBottomGetLayout(PORT_BOTTOM_VIEW_SHOULDER_MAP, true, true, true, &layout);
    CHECK(layout.hasMap && layout.hasHud && layout.buttonCount == 2);
    CHECK(layout.mapViewport.x0 == 0 && layout.mapViewport.y0 == PORT_OLD_LAYOUT_HUD_BOTTOM &&
          layout.mapViewport.x1 == PORT_BOTTOM_SCREEN_WIDTH && layout.mapViewport.y1 == PORT_BOTTOM_SCREEN_HEIGHT);
    CHECK(layout.mapViewport.x1 - layout.mapViewport.x0 == 320 && layout.mapViewport.y1 - layout.mapViewport.y0 == 166);
    for (int i = 0; i < layout.buttonCount; i++) {
        const PortBottomRect &r = layout.buttons[i].rect;
        for (int y = r.y0; y < r.y1; y++) {
            for (int x = r.x0; x < r.x1; x++) {
                if (PortOldLayoutAt(page, x, y) != PORT_OLD_LAYOUT_NONE) {
                    CHECK(!"a shoulder-map button covers a touch control");
                    return;
                }
            }
        }
    }

    PortBottomRect alt;
    PortBottomRect horizon;
    CHECK(PortBottomGetAircraftCardRects(PORT_BOTTOM_VIEW_SHOULDER_MAP, true, &alt, &horizon));
    CHECK(alt.x0 == 289 && alt.y0 == 86 && alt.x1 == 311 && alt.y1 == 228);
    CHECK(horizon.x0 == 10 && horizon.y0 == 175 && horizon.x1 == 72 && horizon.y1 == 231);
    CHECK(alt.x0 >= layout.mapViewport.x0 && alt.y0 >= layout.mapViewport.y0 && alt.x1 <= layout.mapViewport.x1 &&
          alt.y1 <= layout.mapViewport.y1);
    CHECK(horizon.x0 >= layout.mapViewport.x0 && horizon.y0 >= layout.mapViewport.y0 &&
          horizon.x1 <= layout.mapViewport.x1 && horizon.y1 <= layout.mapViewport.y1);
    const PortBottomRect shoulderBadge = {10, 84, 44, 102};
    const PortBottomRect shoulderInterior = {layout.mapViewport.x1 - 76, layout.mapViewport.y1 - 28,
                                             layout.mapViewport.x1 - 10, layout.mapViewport.y1 - 10};
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_SHOULDER_MAP, layout.mapViewport, shoulderBadge));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_SHOULDER_MAP, layout.mapViewport, shoulderInterior));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_SHOULDER_MAP, layout.mapViewport, alt));
    CHECK(RectInsideRoundedBezel(PORT_BOTTOM_VIEW_SHOULDER_MAP, layout.mapViewport, horizon));

    // Shoulder-map view ignores Swap C-Stick & D-Pad, toggles Expanded Map from anywhere on the map, and keeps Pause Map zoom.
    PortBottomUiState state = Playing();
    PortBottomStateSetScreenMode(state, PORT_BOTTOM_MODE_SHOULDER_MAP);
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_SHOULDER_MAP);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS);
    state.swapCStickDpad = true;
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_SHOULDER_MAP);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY_SHOULDERS);
    CHECK(PortBottomShouldHideTopRadar(state) && PortBottomShouldHideTopStats(state));

    CHECK(Tap(state, 280, 170) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_EXPANDED_MAP);
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    PortBottomTouchDown(state, 120, 120, 0.0f, 1.0f);
    PortBottomTouchMove(state, 60, 120, 0.0f, 1.0f);
    PortBottomTouchUp(state, 60, 120);
    CHECK(!state.followPlayer && !state.rotateWithCamera);
    CHECK(Tap(state, 280, 204) == PORT_BOTTOM_ACT_TOGGLE_FULL);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_TOGGLE_FULL));
    CHECK(PortBottomResolveView(state) == PORT_BOTTOM_VIEW_SHOULDER_MAP && state.followPlayer &&
          state.rotateWithCamera);

    CHECK(Tap(state, 30, 54) == PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER));
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_NONE);
    CHECK(PortBottomApplyStateAction(state, PORT_BOTTOM_ACT_CLOSE_PICKER));

    state.inMenu = true;
    state.oldLayoutPauseMap = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
    CHECK(PortBottomModeNote(PORT_BOTTOM_MODE_SHOULDER_MAP)[0] != '\0');
}

}  // namespace

int main()
{
    CheckDefaults();
    CheckZones();
    CheckStick();
    CheckLatch();
    CheckViews();
    CheckSwappedDpadAutoAdjust();
    CheckShoulderMapLayout();
    printf(failures ? "FAIL %d\n" : "PASS old_layout_3ds\n", failures);
    return failures ? 1 : 0;
}
