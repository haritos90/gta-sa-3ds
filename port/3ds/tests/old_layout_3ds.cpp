// Host unit tests for the Old 3DS bottom-screen touch layout, defaults, stick, latches, and views.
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
    CHECK(PortBottomClampScreenMode(PORT_BOTTOM_MODE_COUNT) == PORT_BOTTOM_MODE_FULL_MAP);
}

void CheckZones()
{
    const PortOldLayoutPage play = PORT_OLD_LAYOUT_PAGE_PLAY;
    CHECK(PortOldLayoutAt(play, 0, 0) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(play, 106, 51) == PORT_OLD_LAYOUT_ZL);
    CHECK(PortOldLayoutAt(play, 107, 0) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(play, 212, 51) == PORT_OLD_LAYOUT_BACK);
    CHECK(PortOldLayoutAt(play, 213, 0) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(play, 319, 51) == PORT_OLD_LAYOUT_ZR);
    CHECK(PortOldLayoutAt(play, 160, 52) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(play, 139, 170) == PORT_OLD_LAYOUT_NONE);
    CHECK(PortOldLayoutAt(play, 140, 100) == PORT_OLD_LAYOUT_STICK);
    CHECK(PortOldLayoutAt(play, 319, 239) == PORT_OLD_LAYOUT_STICK);
    CHECK(PortOldLayoutAt(play, 320, 170) == PORT_OLD_LAYOUT_NONE);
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

    // The resting stick ring lies inside the stick zone and the minimap is square.
    CHECK(PORT_OLD_LAYOUT_STICK_X - PORT_OLD_LAYOUT_STICK_RADIUS > PORT_OLD_LAYOUT_MAP_SIDE);
    CHECK(PORT_OLD_LAYOUT_STICK_X + PORT_OLD_LAYOUT_STICK_RADIUS < PORT_BOTTOM_SCREEN_WIDTH);
    CHECK(PORT_OLD_LAYOUT_STICK_Y - PORT_OLD_LAYOUT_STICK_RADIUS > PORT_OLD_LAYOUT_HUD_BOTTOM);
    CHECK(PORT_OLD_LAYOUT_STICK_Y + PORT_OLD_LAYOUT_STICK_RADIUS < PORT_BOTTOM_SCREEN_HEIGHT);
    CHECK(PORT_OLD_LAYOUT_HUD_BOTTOM + PORT_OLD_LAYOUT_MAP_SIDE == PORT_BOTTOM_SCREEN_HEIGHT);

    // No button in the play layout overlaps any Old 3DS touch control.
    PortBottomLayout layout;
    PortBottomGetLayout(PORT_BOTTOM_VIEW_OLD_3DS, true, true, true, &layout);
    CHECK(layout.hasMap && layout.hasHud && layout.buttonCount == 2);
    CHECK(layout.starsPerRow == PORT_BOTTOM_WANTED_STARS);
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

    // Aircraft telemetry cards fit strictly inside the square minimap.
    PortBottomRect alt;
    PortBottomRect horizon;
    CHECK(PortBottomGetAircraftCardRects(PORT_BOTTOM_VIEW_OLD_3DS, true, &alt, &horizon));
    CHECK(alt.x0 >= layout.mapViewport.x0 && alt.y0 >= layout.mapViewport.y0 && alt.x1 <= layout.mapViewport.x1 &&
          alt.y1 <= layout.mapViewport.y1);
    CHECK(horizon.x0 >= layout.mapViewport.x0 && horizon.y0 >= layout.mapViewport.y0 &&
          horizon.x1 <= layout.mapViewport.x1 && horizon.y1 <= layout.mapViewport.y1);
}

void CheckStick()
{
    int x = 0;
    int y = 0;
    // The floating stick centers at touchdown, so initial contact reports zero deflection.
    PortOldLayoutStickAxes(150, 110, 150, 110, &x, &y);
    CHECK(x == 0 && y == 0);
    PortOldLayoutStickAxes(230, 170, 230 + PORT_OLD_LAYOUT_STICK_TRAVEL, 170, &x, &y);
    CHECK(x == RAW_MAX && y == 0);
    PortOldLayoutStickAxes(230, 170, 230, 170 - PORT_OLD_LAYOUT_STICK_TRAVEL, &x, &y);
    CHECK(x == 0 && y == RAW_MAX);
    PortOldLayoutStickAxes(230, 170, 230 - PORT_OLD_LAYOUT_STICK_TRAVEL / 2, 170, &x, &y);
    CHECK(x == -RAW_MAX / 2 && y == 0);
    PortOldLayoutStickAxes(230, 170, 0, 170, &x, &y);
    CHECK(x == -RAW_MAX && y == 0);

    // Physical C-Stick and touch stick coexist cleanly with the larger deflection winning.
    int mergedX = 120;
    int mergedY = 0;
    PortOldLayoutStickAxes(230, 170, 230 + 10, 170, &x, &y);
    PortTouchStickMerge(x, y, &mergedX, &mergedY);
    CHECK(mergedX == 120 && mergedY == 0);
    PortOldLayoutStickAxes(230, 170, 230, 170 - PORT_OLD_LAYOUT_STICK_TRAVEL, &x, &y);
    PortTouchStickMerge(x, y, &mergedX, &mergedY);
    CHECK(mergedX == 0 && mergedY == RAW_MAX);

    // Every landing point can reach full deflection before the screen edge.
    for (int startX = PORT_OLD_LAYOUT_MAP_SIDE; startX <= 303; startX++) {
        for (int startY = PORT_OLD_LAYOUT_HUD_BOTTOM; startY <= 223; startY++) {
            PortOldLayoutStickAxes(startX, startY, 315, startY, &x, &y);
            const bool right = x == RAW_MAX && y == 0;
            PortOldLayoutStickAxes(startX, startY, startX, 235, &x, &y);
            if (!right || x != 0 || y != -RAW_MAX) {
                CHECK(!"full deflection out of reach");
                return;
            }
        }
    }

    // Diagonal deflections stay clamped to the circular stick range.
    for (int d = 0; d <= 80; d += 4) {
        PortOldLayoutStickAxes(230, 170, 230 + d, 170 - d, &x, &y);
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

    // Active controls keep ownership until release even if dragged outside their zone.
    PortBottomTouchDown(state, 230, 170, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK);
    PortBottomTouchMove(state, 20, 20, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK && state.lastX == 20 && state.startX == 230);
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
    CHECK(Tap(state, 30, 76) == PORT_BOTTOM_ACT_OPEN_WEAPON_PICKER);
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

    // An active touch never transfers onto a different Old 3DS page after a transition.
    state = Playing();
    PortBottomTouchDown(state, 200, 200, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_STICK);
    state.inMenu = true;
    state.oldLayoutPauseMap = true;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PAUSE_MAP);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    PortBottomTouchCancel(state);
    CHECK(state.oldLayoutStartPage == PORT_OLD_LAYOUT_PAGE_NONE);
    PortBottomTouchDown(state, 200, 200, 0.0f, 1.0f);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_ZR);
    state.inMenu = false;
    state.oldLayoutPauseMap = false;
    CHECK(PortBottomOldLayoutPage(state) == PORT_OLD_LAYOUT_PAGE_PLAY);
    CHECK(PortBottomActiveOldControl(state) == PORT_OLD_LAYOUT_NONE);
    PortBottomTouchCancel(state);

    // Non-Old-3DS modes on New 3DS never activate Old 3DS controls, even on Pause Map.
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

}  // namespace

int main()
{
    CheckDefaults();
    CheckZones();
    CheckStick();
    CheckLatch();
    CheckViews();
    printf(failures ? "FAIL %d\n" : "PASS old_layout_3ds\n", failures);
    return failures ? 1 : 0;
}
