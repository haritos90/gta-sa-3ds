#ifndef GTASA_3DS_CHEAT_MENU_H
#define GTASA_3DS_CHEAT_MENU_H

#include <stdint.h>

#include "bottom_pickers_3ds.h"

const int PORT_CHEAT_MENU_WIDTH = 320;
const int PORT_CHEAT_MENU_HEIGHT = 240;
const int PORT_CHEAT_PICKER_VISIBLE_ROWS = 5;
const int PORT_CHEAT_PICKER_TAB_ROWS = 2;
const int PORT_CHEAT_PICKER_TAB_COLS = 3;
const int PORT_CHEAT_PICKER_TAB_COUNT = PORT_CHEAT_PICKER_TAB_ROWS * PORT_CHEAT_PICKER_TAB_COLS;
const int PORT_CHEAT_PICKER_ROW_HEIGHT = 31;

enum PortCheatCategory {
    PORT_CHEAT_CAT_PLAYER = 0,
    PORT_CHEAT_CAT_WEAPONS = 1,
    PORT_CHEAT_CAT_VEHICLES = 2,
    PORT_CHEAT_CAT_DRIVING = 3,
    PORT_CHEAT_CAT_WEATHER = 4,
    PORT_CHEAT_CAT_WORLD = 5,
    PORT_CHEAT_CAT_COUNT = 6
};

struct PortCheatMenuItem {
    uint8_t cheatId;
    uint8_t category;
    bool isToggle;
    const char *nameKey;
    const char *pcCode;
    const char *ps2Buttons;
};

enum PortCheatPickerRegion {
    PORT_CHEAT_PICKER_REGION_NONE = 0,
    PORT_CHEAT_PICKER_REGION_TAB,
    PORT_CHEAT_PICKER_REGION_ROW,
    PORT_CHEAT_PICKER_REGION_SCROLL_UP,
    PORT_CHEAT_PICKER_REGION_SCROLL_TRACK,
    PORT_CHEAT_PICKER_REGION_SCROLL_DOWN,
    PORT_CHEAT_PICKER_REGION_BACK,
    PORT_CHEAT_PICKER_REGION_KEYBOARD,
    PORT_CHEAT_PICKER_REGION_ACTIVATE
};

enum PortCheatPickerEvent {
    PORT_CHEAT_PICKER_EVENT_NONE = 0,
    PORT_CHEAT_PICKER_EVENT_CATEGORY,
    PORT_CHEAT_PICKER_EVENT_ACTIVATE,
    PORT_CHEAT_PICKER_EVENT_SCROLL,
    PORT_CHEAT_PICKER_EVENT_BACK,
    PORT_CHEAT_PICKER_EVENT_KEYBOARD
};

struct PortCheatPickerLayout {
    PortBottomRect tabRects[PORT_CHEAT_PICKER_TAB_COUNT];
    PortBottomRect listAreaRect;
    PortBottomRect rowRects[PORT_CHEAT_PICKER_VISIBLE_ROWS];
    PortBottomRect scrollUpRect;
    PortBottomRect scrollTrackRect;
    PortBottomRect scrollDownRect;
    PortBottomRect backRect;
    PortBottomRect keyboardRect;
    PortBottomRect activateRect;
};

struct PortCheatPickerState {
    int category;
    int selectedIndex;
    int scrollTop;
    PortCheatPickerRegion pressedRegion;
    int pressedIndex;
    bool touchDown;
    int pendingActivateCheatId;
    bool pendingSwitchKeyboard;
    bool pendingBack;
    uint32_t editCounter;
};

int PortCheatMenuCount();
const PortCheatMenuItem *PortCheatMenuItemAt(int idx);
const PortCheatMenuItem *PortCheatMenuFindByCheatId(uint8_t cheatId);

int PortCheatMenuCategoryCount(int cat);
const PortCheatMenuItem *PortCheatMenuCategoryItem(int cat, int indexInCat);
const char *PortCheatMenuCategoryKey(int cat);

void PortCheatPickerBuildLayout(PortCheatPickerLayout *out);
void PortCheatPickerComputeThumbRect(const PortCheatPickerLayout &layout, const PortCheatPickerState &state,
                                     PortBottomRect *outThumb);

void PortCheatPickerInit(PortCheatPickerState *state);
void PortCheatPickerResetOnOpen(PortCheatPickerState *state);

bool PortCheatPickerMoveSelection(PortCheatPickerState *state, int delta);
bool PortCheatPickerStepCategory(PortCheatPickerState *state, int delta);
bool PortCheatPickerSetCategory(PortCheatPickerState *state, int cat);
bool PortCheatPickerScroll(PortCheatPickerState *state, int delta);

PortCheatPickerRegion PortCheatPickerHitTest(const PortCheatPickerLayout &layout, int x, int y, int *outIndex);
void PortCheatPickerTouchDown(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x, int y);
void PortCheatPickerTouchMove(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x, int y);
PortCheatPickerEvent PortCheatPickerTouchUp(const PortCheatPickerLayout &layout, PortCheatPickerState *state, int x,
                                            int y);
void PortCheatPickerTouchCancel(PortCheatPickerState *state);

uint32_t PortCheatPickerRenderHash(const PortCheatPickerState &state, uint64_t activeMaskLo, uint64_t activeMaskHi,
                                   bool statusVisible);

#endif
