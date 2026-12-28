#ifndef GTASA_3DS_CHEAT_PAD_H
#define GTASA_3DS_CHEAT_PAD_H

#include <stdint.h>

// Physical New 3DS button bits matching Port3dsButton in input_3ds.h.
enum Port3dsCheatButtonBit {
    PORT3DS_CHEAT_BTN_A = 1u << 0,
    PORT3DS_CHEAT_BTN_B = 1u << 1,
    PORT3DS_CHEAT_BTN_SELECT = 1u << 2,
    PORT3DS_CHEAT_BTN_START = 1u << 3,
    PORT3DS_CHEAT_BTN_DPAD_RIGHT = 1u << 4,
    PORT3DS_CHEAT_BTN_DPAD_LEFT = 1u << 5,
    PORT3DS_CHEAT_BTN_DPAD_UP = 1u << 6,
    PORT3DS_CHEAT_BTN_DPAD_DOWN = 1u << 7,
    PORT3DS_CHEAT_BTN_R = 1u << 8,
    PORT3DS_CHEAT_BTN_L = 1u << 9,
    PORT3DS_CHEAT_BTN_X = 1u << 10,
    PORT3DS_CHEAT_BTN_Y = 1u << 11,
    PORT3DS_CHEAT_BTN_ZL = 1u << 14,
    PORT3DS_CHEAT_BTN_ZR = 1u << 15,
};

const int PORT3DS_PAD_CHEAT_BUTTON_COUNT = 12;

struct Port3dsPadCheatButton {
    uint32_t bit;
    char code;
};

// PS2 DoCheats button order paired with positional New 3DS hardware inputs.
static inline const Port3dsPadCheatButton *Port3dsPadCheatButtons()
{
    static const Port3dsPadCheatButton kButtons[PORT3DS_PAD_CHEAT_BUTTON_COUNT] = {
        {PORT3DS_CHEAT_BTN_X, 'T'},
        {PORT3DS_CHEAT_BTN_A, 'C'},
        {PORT3DS_CHEAT_BTN_B, 'X'},
        {PORT3DS_CHEAT_BTN_Y, 'S'},
        {PORT3DS_CHEAT_BTN_DPAD_UP, 'U'},
        {PORT3DS_CHEAT_BTN_DPAD_DOWN, 'D'},
        {PORT3DS_CHEAT_BTN_DPAD_LEFT, 'L'},
        {PORT3DS_CHEAT_BTN_DPAD_RIGHT, 'R'},
        {PORT3DS_CHEAT_BTN_L, '1'},
        {PORT3DS_CHEAT_BTN_ZL, '2'},
        {PORT3DS_CHEAT_BTN_R, '3'},
        {PORT3DS_CHEAT_BTN_ZR, '4'},
    };
    return kButtons;
}

static inline uint32_t Port3dsPadCheatButtonBit(int idx)
{
    if (idx < 0 || idx >= PORT3DS_PAD_CHEAT_BUTTON_COUNT)
        return 0u;
    return Port3dsPadCheatButtons()[idx].bit;
}

static inline char Port3dsPadCheatButtonCode(int idx)
{
    if (idx < 0 || idx >= PORT3DS_PAD_CHEAT_BUTTON_COUNT)
        return '\0';
    return Port3dsPadCheatButtons()[idx].code;
}

// Latest raw post-harness physical button bitmask captured for pad 0.
uint32_t Port3dsGetRawCheatPadButtons();

#endif
