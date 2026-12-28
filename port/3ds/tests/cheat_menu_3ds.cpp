#include "cheat_menu_3ds.h"
#include "loc_3ds.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            g_failures++;                                                                                              \
        }                                                                                                              \
    } while (0)

uint32_t JamCrcReversed(const char *s)
{
    uint32_t crc = 0xFFFFFFFFu;
    const size_t len = strlen(s);
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint8_t)s[len - 1 - i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return crc;
}

bool RectInsideScreen(const PortBottomRect &r)
{
    return r.x0 >= 0 && r.y0 >= 0 && r.x1 <= PORT_CHEAT_MENU_WIDTH && r.y1 <= PORT_CHEAT_MENU_HEIGHT && r.x0 < r.x1 &&
           r.y0 < r.y1;
}

int CenterX(const PortBottomRect &r)
{
    return (r.x0 + r.x1) / 2;
}

int CenterY(const PortBottomRect &r)
{
    return (r.y0 + r.y1) / 2;
}

void TestCatalogCompletenessAndLocKeys()
{
    CHECK(PortCheatMenuCount() == 90);
    bool seen[92];
    memset(seen, 0, sizeof(seen));
    int toggleCount = 0;
    int catSum = 0;

    for (int i = 0; i < PortCheatMenuCount(); i++) {
        const PortCheatMenuItem *item = PortCheatMenuItemAt(i);
        CHECK(item != NULL);
        if (!item)
            continue;
        CHECK(item->cheatId < 92);
        CHECK(item->cheatId != 59);
        CHECK(item->cheatId != 90);
        CHECK(!seen[item->cheatId]);
        seen[item->cheatId] = true;
        CHECK(item->category < PORT_CHEAT_CAT_COUNT);
        CHECK(PortCheatMenuFindByCheatId(item->cheatId) == item);
        CHECK(item->pcCode != NULL || item->ps2Buttons != NULL);
        if (item->pcCode != NULL) {
            CHECK(strlen(item->pcCode) >= 6);
            CHECK(JamCrcReversed(item->pcCode) != 0);
        }
        if (item->ps2Buttons != NULL) {
            for (const char *p = item->ps2Buttons; *p; p++) {
                const bool ok = (*p >= 'A' && *p <= 'Z') || *p == ' ';
                CHECK(ok);
            }
        }
        CHECK(item->nameKey != NULL && item->nameKey[0] != '\0');
        const char *en = PortLocGetForLanguage(PORT_LOC_EN, item->nameKey);
        CHECK(en != NULL && en[0] != '\0');
        CHECK(strcmp(en, item->nameKey) != 0);
        if (item->isToggle)
            toggleCount++;
    }

    CHECK(!seen[59]);
    CHECK(!seen[90]);
    CHECK(toggleCount == 47);
    CHECK(PortCheatMenuFindByCheatId(59) == NULL);
    CHECK(PortCheatMenuFindByCheatId(90) == NULL);
    CHECK(PortCheatMenuItemAt(-1) == NULL);
    CHECK(PortCheatMenuItemAt(90) == NULL);

    for (int c = 0; c < PORT_CHEAT_CAT_COUNT; c++) {
        const char *catKey = PortCheatMenuCategoryKey(c);
        CHECK(catKey != NULL && catKey[0] != '\0');
        CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, catKey), catKey) != 0);
        const int count = PortCheatMenuCategoryCount(c);
        CHECK(count > 0);
        catSum += count;
        CHECK(PortCheatMenuCategoryItem(c, -1) == NULL);
        CHECK(PortCheatMenuCategoryItem(c, count) == NULL);
    }
    CHECK(catSum == 90);
    CHECK(PortCheatMenuCategoryCount(-1) == 0);
    CHECK(PortCheatMenuCategoryCount(PORT_CHEAT_CAT_COUNT) == 0);

    // Verify UI chrome keys exist in English too.
    const char *const kChromeKeys[] = {
        "cheat.mode.list",        "cheat.mode.keyboard",      "cheat.btn.activate",
        "cheat.state.on",         "cheat.state.off",          "cheat.label.pc_code",
        "cheat.label.ps2_buttons", "hint.cheat_picker_footer", "hint.cheats_mode_switch",
    };
    for (size_t i = 0; i < sizeof(kChromeKeys) / sizeof(kChromeKeys[0]); i++) {
        const char *en = PortLocGetForLanguage(PORT_LOC_EN, kChromeKeys[i]);
        CHECK(en != NULL && en[0] != '\0' && strcmp(en, kChromeKeys[i]) != 0);
    }
}

void TestLayoutAndNavigation()
{
    PortCheatPickerLayout layout;
    PortCheatPickerBuildLayout(&layout);

    for (int i = 0; i < PORT_CHEAT_PICKER_TAB_COUNT; i++)
        CHECK(RectInsideScreen(layout.tabRects[i]));
    CHECK(RectInsideScreen(layout.listAreaRect));
    for (int i = 0; i < PORT_CHEAT_PICKER_VISIBLE_ROWS; i++)
        CHECK(RectInsideScreen(layout.rowRects[i]));
    CHECK(RectInsideScreen(layout.scrollUpRect));
    CHECK(RectInsideScreen(layout.scrollTrackRect));
    CHECK(RectInsideScreen(layout.scrollDownRect));
    CHECK(RectInsideScreen(layout.backRect));
    CHECK(RectInsideScreen(layout.keyboardRect));
    CHECK(RectInsideScreen(layout.activateRect));

    PortCheatPickerState state;
    PortCheatPickerInit(&state);
    CHECK(state.category == PORT_CHEAT_CAT_PLAYER);
    CHECK(state.selectedIndex == 0 && state.scrollTop == 0);
    CHECK(state.pendingActivateCheatId == -1);

    const int playerCount = PortCheatMenuCategoryCount(PORT_CHEAT_CAT_PLAYER);
    CHECK(playerCount > PORT_CHEAT_PICKER_VISIBLE_ROWS);

    // Wrap backwards from 0 -> last item and scroll to bottom.
    CHECK(PortCheatPickerMoveSelection(&state, -1));
    CHECK(state.selectedIndex == playerCount - 1);
    CHECK(state.scrollTop == playerCount - PORT_CHEAT_PICKER_VISIBLE_ROWS);

    // Wrap forwards from last -> 0 and scroll back to top.
    CHECK(PortCheatPickerMoveSelection(&state, 1));
    CHECK(state.selectedIndex == 0);
    CHECK(state.scrollTop == 0);

    // Step down past visible window auto-scrolls.
    for (int i = 0; i < PORT_CHEAT_PICKER_VISIBLE_ROWS; i++)
        CHECK(PortCheatPickerMoveSelection(&state, 1));
    CHECK(state.selectedIndex == PORT_CHEAT_PICKER_VISIBLE_ROWS);
    CHECK(state.scrollTop == 1);

    // Scroll clamps at bounds and keeps selection visible.
    CHECK(!PortCheatPickerScroll(&state, -10) || state.scrollTop == 0);
    CHECK(state.scrollTop == 0);
    CHECK(state.selectedIndex >= state.scrollTop &&
          state.selectedIndex < state.scrollTop + PORT_CHEAT_PICKER_VISIBLE_ROWS);
    CHECK(PortCheatPickerScroll(&state, 100));
    CHECK(state.scrollTop == playerCount - PORT_CHEAT_PICKER_VISIBLE_ROWS);
    CHECK(state.selectedIndex >= state.scrollTop);
    CHECK(!PortCheatPickerScroll(&state, 1));

    // Thumb stays inside scroll track.
    PortBottomRect thumb;
    PortCheatPickerComputeThumbRect(layout, state, &thumb);
    CHECK(thumb.y0 >= layout.scrollTrackRect.y0 && thumb.y1 <= layout.scrollTrackRect.y1);

    // Category stepping wraps cleanly and resets selection/scroll.
    CHECK(PortCheatPickerStepCategory(&state, -1));
    CHECK(state.category == PORT_CHEAT_CAT_WORLD);
    CHECK(state.selectedIndex == 0 && state.scrollTop == 0);
    CHECK(PortCheatPickerStepCategory(&state, 1));
    CHECK(state.category == PORT_CHEAT_CAT_PLAYER);
}

void TestTouchEventsAndRenderHash()
{
    PortCheatPickerLayout layout;
    PortCheatPickerBuildLayout(&layout);
    PortCheatPickerState state;
    PortCheatPickerInit(&state);

    // Tap Weapons tab.
    int tabIdx = -1;
    CHECK(PortCheatPickerHitTest(layout, CenterX(layout.tabRects[1]), CenterY(layout.tabRects[1]), &tabIdx) ==
          PORT_CHEAT_PICKER_REGION_TAB);
    CHECK(tabIdx == PORT_CHEAT_CAT_WEAPONS);
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.tabRects[1]), CenterY(layout.tabRects[1]));
    CHECK(state.touchDown && state.pressedRegion == PORT_CHEAT_PICKER_REGION_TAB && state.pressedIndex == 1);
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.tabRects[1]), CenterY(layout.tabRects[1])) ==
          PORT_CHEAT_PICKER_EVENT_CATEGORY);
    CHECK(state.category == PORT_CHEAT_CAT_WEAPONS && !state.touchDown);

    // Tap second visible row (Weapon Set 2, id 1).
    const int rx = CenterX(layout.rowRects[1]);
    const int ry = CenterY(layout.rowRects[1]);
    PortCheatPickerTouchDown(layout, &state, rx, ry);
    CHECK(PortCheatPickerTouchUp(layout, &state, rx, ry) == PORT_CHEAT_PICKER_EVENT_ACTIVATE);
    CHECK(state.selectedIndex == 1);
    CHECK(state.pendingActivateCheatId == 1);
    state.pendingActivateCheatId = -1;

    // Tap Scroll Down and verify scroll changes.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.scrollDownRect), CenterY(layout.scrollDownRect));
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.scrollDownRect), CenterY(layout.scrollDownRect)) ==
          PORT_CHEAT_PICKER_EVENT_SCROLL);
    CHECK(state.scrollTop == 1);

    // Tap Scroll Up back to top.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.scrollUpRect), CenterY(layout.scrollUpRect));
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.scrollUpRect), CenterY(layout.scrollUpRect)) ==
          PORT_CHEAT_PICKER_EVENT_SCROLL);
    CHECK(state.scrollTop == 0);

    // Tap ACTIVATE button for currently selected row.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.activateRect), CenterY(layout.activateRect));
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.activateRect), CenterY(layout.activateRect)) ==
          PORT_CHEAT_PICKER_EVENT_ACTIVATE);
    CHECK(state.pendingActivateCheatId == 1);

    // Tap KEYBOARD button.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.keyboardRect), CenterY(layout.keyboardRect));
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.keyboardRect), CenterY(layout.keyboardRect)) ==
          PORT_CHEAT_PICKER_EVENT_KEYBOARD);
    CHECK(state.pendingSwitchKeyboard);

    // Tap BACK button.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.backRect), CenterY(layout.backRect));
    CHECK(PortCheatPickerTouchUp(layout, &state, CenterX(layout.backRect), CenterY(layout.backRect)) ==
          PORT_CHEAT_PICKER_EVENT_BACK);
    CHECK(state.pendingBack);

    // Touch move & cancel clear pressed state cleanly.
    PortCheatPickerTouchDown(layout, &state, CenterX(layout.backRect), CenterY(layout.backRect));
    PortCheatPickerTouchMove(layout, &state, CenterX(layout.keyboardRect), CenterY(layout.keyboardRect));
    CHECK(state.pressedRegion == PORT_CHEAT_PICKER_REGION_KEYBOARD);
    PortCheatPickerTouchCancel(&state);
    CHECK(!state.touchDown && state.pressedRegion == PORT_CHEAT_PICKER_REGION_NONE);

    // Render hash responds to state, active masks, and status flag.
    const uint32_t h0 = PortCheatPickerRenderHash(state, 0ULL, 0ULL, false);
    const uint32_t h1 = PortCheatPickerRenderHash(state, 1ULL << 11, 0ULL, false);
    const uint32_t h2 = PortCheatPickerRenderHash(state, 0ULL, 1ULL << 8, false);
    const uint32_t h3 = PortCheatPickerRenderHash(state, 0ULL, 0ULL, true);
    CHECK(h0 != h1 && h0 != h2 && h0 != h3);

    // ResetOnOpen clears transient flags and returns to Player[0].
    PortCheatPickerResetOnOpen(&state);
    CHECK(state.category == PORT_CHEAT_CAT_PLAYER && state.selectedIndex == 0 && state.scrollTop == 0);
    CHECK(state.pendingActivateCheatId == -1 && !state.pendingSwitchKeyboard && !state.pendingBack);
}

}  // namespace

int main()
{
    TestCatalogCompletenessAndLocKeys();
    TestLayoutAndNavigation();
    TestTouchEventsAndRenderHash();

    if (g_failures != 0) {
        fprintf(stderr, "cheat_menu_3ds_test FAILED with %d failure(s)\n", g_failures);
        return 1;
    }
    printf("PASS cheat_menu_3ds\n");
    return 0;
}
