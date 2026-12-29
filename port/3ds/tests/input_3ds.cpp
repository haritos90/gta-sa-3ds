#include "../source/input_3ds.h"
#include "control_map_3ds.h"
#include "special_stick_3ds.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// One frame of play with the default layout.
static Port3dsMappedState MapStep(Port3dsRemapState *remap, unsigned buttons = 0, int circleX = 0, int circleY = 0,
                                  int cStickX = 0, int cStickY = 0,
                                  Port3dsRhythmChallenge challenge = PORT3DS_CHALLENGE_NONE, bool *cue = NULL,
                                  int set = PORT3DS_SET_ON_FOOT)
{
    Port3dsInputState input = {buttons, circleX, circleY, cStickX, cStickY};
    Port3dsMappedState output;
    Port3dsMapInput(input, &output);
    const unsigned dpad = Port3dsRemapButtons(Port3dsDefaultControlMap(), set, buttons, false,
                                              challenge != PORT3DS_CHALLENGE_NONE, remap, &output);
    const bool played = Port3dsApplyRhythmDpad(&output, challenge, dpad);
    if (cue)
        *cue = played;
    return output;
}

static Port3dsMappedState Map(unsigned buttons = 0, int circleX = 0, int circleY = 0, int cStickX = 0, int cStickY = 0)
{
    Port3dsRemapState remap = {};
    return MapStep(&remap, buttons, circleX, circleY, cStickX, cStickY);
}

static void CheckNeutral()
{
    Port3dsMappedState output = Map();
    CHECK(output.leftX == 0 && output.leftY == 0);
    CHECK(output.rightX == 0 && output.rightY == 0);
    CHECK(output.actions == 0);
    for (int i = 0; i < 16; i++)
        CHECK(output.buttons[i] == 0);
}

static void CheckButtons()
{
    const unsigned native[] = {
        PORT3DS_BUTTON_B, PORT3DS_BUTTON_A, PORT3DS_BUTTON_X, PORT3DS_BUTTON_Y,
        PORT3DS_BUTTON_ZL, PORT3DS_BUTTON_ZR, PORT3DS_BUTTON_L, PORT3DS_BUTTON_R,
        PORT3DS_BUTTON_START, PORT3DS_BUTTON_DPAD_UP, PORT3DS_BUTTON_DPAD_RIGHT,
        PORT3DS_BUTTON_DPAD_DOWN, PORT3DS_BUTTON_DPAD_LEFT,
    };
    const int logical[] = {0, 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15};
    for (int nativeIndex = 0; nativeIndex < 13; nativeIndex++) {
        Port3dsMappedState output = Map(native[nativeIndex]);
        for (int button = 0; button < 16; button++) {
            if (button == logical[nativeIndex])
                CHECK(output.buttons[button] == 0x80);
            else
                CHECK(output.buttons[button] == 0);
        }
    }
    CHECK((Map(PORT3DS_BUTTON_START).actions & PORT3DS_ACTION_ESCAPE) != 0);

    // Select fires one pulse on release
    Port3dsRemapState remap = {};
    Port3dsMappedState held = MapStep(&remap, PORT3DS_BUTTON_SELECT);
    for (int button = 0; button < 16; button++)
        CHECK(held.buttons[button] == 0);
    Port3dsMappedState released = MapStep(&remap, 0);
    for (int button = 0; button < 16; button++)
        CHECK(released.buttons[button] == (button == 8 ? 0x80 : 0));
    Port3dsMappedState after = MapStep(&remap, 0);
    for (int button = 0; button < 16; button++)
        CHECK(after.buttons[button] == 0);
}

static void CheckSticks()
{
    // libctru up is positive; pad up is negative
    Port3dsMappedState output = Map(0, 156, 156, -156, -156);
    CHECK(output.leftX == 2000 && output.leftY == -2000);
    CHECK(output.rightX == -2000 && output.rightY == 2000);

    output = Map(0, 78, 78, 39, 39);
    CHECK(output.leftX == 1000 && output.leftY == -1000);
    CHECK(output.rightX == 500 && output.rightY == -500);

    output = Map(0, 1000, 1000, 1000, 1000);
    CHECK(output.leftX == 2000 && output.leftY == -2000);
    CHECK(output.rightX == 2000 && output.rightY == -2000);

    output = Map(0, 0, -1000, 0, -78);
    CHECK(output.leftX == 0 && output.leftY == 2000);
    CHECK(output.rightX == 0 && output.rightY == 1000);
}

static void CheckSelectTap()
{
    // Multi-frame clean hold then release
    Port3dsRemapState remap = {};
    CHECK(MapStep(&remap, PORT3DS_BUTTON_SELECT).buttons[8] == 0);
    CHECK(MapStep(&remap, PORT3DS_BUTTON_SELECT).buttons[8] == 0);
    CHECK(MapStep(&remap, PORT3DS_BUTTON_SELECT).buttons[8] == 0);
    CHECK(MapStep(&remap, 0).buttons[8] == 0x80);
    CHECK(MapStep(&remap, 0).buttons[8] == 0);

    // Rapid consecutive taps
    CHECK(MapStep(&remap, PORT3DS_BUTTON_SELECT).buttons[8] == 0);
    CHECK(MapStep(&remap, 0).buttons[8] == 0x80);
    CHECK(MapStep(&remap, PORT3DS_BUTTON_SELECT).buttons[8] == 0);
    CHECK(MapStep(&remap, 0).buttons[8] == 0x80);
    CHECK(MapStep(&remap, 0).buttons[8] == 0);

    // Select tap while holding A and Circle Pad
    Port3dsMappedState out = MapStep(&remap, PORT3DS_BUTTON_A | PORT3DS_BUTTON_SELECT, 156, -78);
    CHECK(out.buttons[1] == 0x80 && out.buttons[8] == 0);
    CHECK(out.leftX == 2000 && out.leftY == 1000);
    out = MapStep(&remap, PORT3DS_BUTTON_A, 156, -78);
    CHECK(out.buttons[1] == 0x80 && out.buttons[8] == 0x80);
    CHECK(out.leftX == 2000 && out.leftY == 1000);
    out = MapStep(&remap, PORT3DS_BUTTON_A, 156, -78);
    CHECK(out.buttons[1] == 0x80 && out.buttons[8] == 0);
}

struct SelectChordCase
{
    int set;
    unsigned partner;
    int bareButton;
    int chordButton;
    unsigned chordAction;
};

static void CheckChordOutput(const Port3dsMappedState &output, const SelectChordCase &c, bool active)
{
    CHECK(output.buttons[8] == 0);
    CHECK(output.buttons[c.bareButton] == 0);
    if (c.chordButton >= 0) {
        CHECK(output.buttons[c.chordButton] == (active ? 0x80 : 0));
        CHECK(output.actions == 0);
    } else {
        for (int button = 0; button < 16; button++)
            CHECK(output.buttons[button] == 0);
        CHECK(output.actions == (active ? c.chordAction : 0));
    }
}

// Only these buttons are down, -1 for none, and no action is sent.
static void CheckOnly(const Port3dsMappedState &output, int first, int second)
{
    for (int button = 0; button < 16; button++)
        CHECK(output.buttons[button] == (button == first || button == second ? 0x80 : 0));
    CHECK(output.actions == 0);
}

static Port3dsMappedState ChordStep(Port3dsRemapState *remap, const SelectChordCase &c, unsigned buttons)
{
    return MapStep(remap, buttons, 0, 0, 0, 0, PORT3DS_CHALLENGE_NONE, NULL, c.set);
}

static void CheckSelectChords()
{
    const int foot = PORT3DS_SET_ON_FOOT, vehicle = PORT3DS_SET_IN_VEHICLE;
    const SelectChordCase cases[] = {
        {foot, PORT3DS_BUTTON_L, 6, 9, 0},
        {foot, PORT3DS_BUTTON_R, 7, 10, 0},
        {foot, PORT3DS_BUTTON_DPAD_UP, 12, -1, PORT3DS_ACTION_WALK},
        {vehicle, PORT3DS_BUTTON_DPAD_DOWN, 14, -1, PORT3DS_ACTION_RADIO_TRACK_SKIP},
        // Their functions belong to the other set, so these run nothing
        {vehicle, PORT3DS_BUTTON_DPAD_UP, 12, -1, 0},
        {foot, PORT3DS_BUTTON_DPAD_DOWN, 14, -1, 0},
        // Lower-screen Select chords map only to port actions, never buttons
        {foot, PORT3DS_BUTTON_DPAD_RIGHT, 13, -1, PORT3DS_ACTION_SCREEN_PAGE},
        {vehicle, PORT3DS_BUTTON_DPAD_LEFT, 15, -1, PORT3DS_ACTION_SCREEN_LOG},
    };

    // Builds without the diagnostic pages leave the last two to the player
    for (int i = 0; i < (PORT3DS_SCREEN_COMBINATIONS ? 8 : 6); i++) {
        const SelectChordCase &c = cases[i];

        // Select first, partner released first
        Port3dsRemapState remap = {};
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, 0), c, false);
        CheckChordOutput(ChordStep(&remap, c, 0), c, false);

        // Multiple partner taps under one Select hold
        remap = Port3dsRemapState();
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, 0), c, false);

        // Select released before partner stays suppressed until release
        remap = Port3dsRemapState();
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), c, false);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
        CheckChordOutput(ChordStep(&remap, c, c.partner), c, false);
        CheckChordOutput(ChordStep(&remap, c, c.partner), c, false);
        CheckChordOutput(ChordStep(&remap, c, 0), c, false);
        Port3dsMappedState fresh = ChordStep(&remap, c, c.partner);
        CHECK(fresh.buttons[c.bareButton] == 0x80 && fresh.buttons[8] == 0 && fresh.actions == 0);

        // A partner down before Select keeps its own function, and Select stays a tap
        remap = Port3dsRemapState();
        CheckOnly(ChordStep(&remap, c, c.partner), c.bareButton, -1);
        CheckOnly(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c.bareButton, -1);
        CheckOnly(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c.bareButton, -1);
        CheckOnly(ChordStep(&remap, c, c.partner), c.bareButton, 8);
        CheckOnly(ChordStep(&remap, c, c.partner), c.bareButton, -1);
        CheckOnly(ChordStep(&remap, c, 0), -1, -1);

        // Released during Select and pressed again, it forms the chord
        ChordStep(&remap, c, c.partner);
        CheckOnly(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c.bareButton, -1);
        CheckOnly(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT), -1, -1);
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
        CheckChordOutput(ChordStep(&remap, c, c.partner), c, false);
        // Select pressed again finds it down, so it neither chords nor acts alone
        CheckOnly(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), -1, -1);
        CheckOnly(ChordStep(&remap, c, 0), -1, 8);

        // Pressed on the same frame as Select, it forms the chord
        remap = Port3dsRemapState();
        CheckChordOutput(ChordStep(&remap, c, PORT3DS_BUTTON_SELECT | c.partner), c, true);
    }

    // One shoulder held first keeps working while the other forms a chord
    const unsigned select = PORT3DS_BUTTON_SELECT, left = PORT3DS_BUTTON_L, right = PORT3DS_BUTTON_R;
    Port3dsRemapState remap = {};
    CheckOnly(MapStep(&remap, right), 7, -1);
    CheckOnly(MapStep(&remap, select | right), 7, -1);
    CheckOnly(MapStep(&remap, select | right | left), 7, 9);
    CheckOnly(MapStep(&remap, right | left), 7, -1);
    remap = Port3dsRemapState();
    MapStep(&remap, left);
    CheckOnly(MapStep(&remap, select | left | right), 6, 10);
    CheckOnly(MapStep(&remap, select | left), 6, -1);
    CheckOnly(MapStep(&remap, left), 6, -1);

    // Both held first keep both functions
    remap = Port3dsRemapState();
    MapStep(&remap, left | right);
    CheckOnly(MapStep(&remap, select | left | right), 6, 7);
    Port3dsMappedState both = MapStep(&remap, left | right);
    CHECK(both.buttons[6] == 0x80 && both.buttons[7] == 0x80 && both.buttons[8] == 0x80);

    // Suppressed L does not block unrelated R
    remap = Port3dsRemapState();
    MapStep(&remap, PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_L);
    Port3dsMappedState mixed = MapStep(&remap, PORT3DS_BUTTON_L | PORT3DS_BUTTON_R);
    CHECK(mixed.buttons[6] == 0 && mixed.buttons[7] == 0x80 && mixed.buttons[8] == 0 && mixed.buttons[9] == 0);

    // D-pad left and right alone stay game buttons
    Port3dsMappedState output = Map(PORT3DS_BUTTON_DPAD_LEFT);
    CHECK(output.buttons[15] == 0x80 && output.actions == 0);
}

static void CheckButtonNames()
{
    // The function of each joypad button is named after the input that runs it
    const char *names[] = {
        "B",      "A",        "X",        "Y",  "ZL",       "ZR",          "L",          "R",
        "Select", "Select+L", "Select+R", NULL, "D-Pad Up", "D-Pad Right", "D-Pad Down", "D-Pad Left",
    };
    const Port3dsButtonSet &set = Port3dsDefaultControlMap().sets[PORT3DS_SET_ON_FOOT];
    for (int button = 0; button < 16; button++) {
        const int function = Port3dsJoyButtonFunction(button + 1);
        CHECK((function < 0) == (names[button] == NULL));
        if (function < 0)
            continue;
        char name[PORT3DS_INPUT_NAME];
        CHECK(strcmp(Port3dsInputName(set.inputs[function], name, sizeof(name)), names[button]) == 0);
        Port3dsRemapState remap = {};
        Port3dsMappedState output = MapStep(&remap, set.inputs[function]);
        if (set.inputs[function] == PORT3DS_BUTTON_SELECT)
            output = MapStep(&remap, 0);
        CheckOnly(output, button, -1);
    }
    CHECK(Port3dsJoyButtonFunction(0) == -1);
    CHECK(Port3dsJoyButtonFunction(17) == -1);
}

// Check special-vehicle C-Stick axis dominance filter cases
static void CheckSpecialStickCase(int rightX, int rightY, int expectCamX, int expectSpecialY, int expectYawX)
{
    int camX = 999, specialY = 999, yawX = 999;
    Port3dsFilterSpecialVehicleStick(rightX, rightY, &camX, &specialY, &yawX);
    CHECK(camX == expectCamX);
    CHECK(specialY == expectSpecialY);
    CHECK(yawX == expectYawX);
    CHECK(Port3dsSpecialVehicleCameraX(rightX, rightY) == expectCamX);
    CHECK(Port3dsSpecialVehicleUpDown(rightX, rightY) == expectSpecialY);
    CHECK(Port3dsSpecialVehicleYawX(rightX, rightY) == expectYawX);
}

static void CheckSpecialVehicleStick()
{
    // Neutral input yields all zeroes
    CheckSpecialStickCase(0, 0, 0, 0, 0);
    // Null output pointers are ignored safely
    Port3dsFilterSpecialVehicleStick(120, 40, NULL, NULL, NULL);

    // Pure vertical up/down: special wins, camera and yaw zeroed
    CheckSpecialStickCase(0, 128, 0, 128, 0);
    CheckSpecialStickCase(0, -128, 0, -128, 0);
    CheckSpecialStickCase(0, 1, 0, 1, 0);
    CheckSpecialStickCase(0, -1, 0, -1, 0);

    // Sloppy nub diagonals (|X| <= 1.5 * |Y|): vertical special wins
    const int diagPairs[][2] = {
        {60, 100},
        {90, 90},
        {110, 80},
        {150, 100},
        {3, 2},
    };
    const int signs[] = {-1, 1};
    for (int i = 0; i < 5; i++) {
        for (int sx = 0; sx < 2; sx++) {
            for (int sy = 0; sy < 2; sy++) {
                int x = diagPairs[i][0] * signs[sx];
                int y = diagPairs[i][1] * signs[sy];
                CheckSpecialStickCase(x, y, 0, y, 0);
            }
        }
    }

    // Pure horizontal look: camera and yaw win, special zeroed
    CheckSpecialStickCase(128, 0, 128, 0, 128);
    CheckSpecialStickCase(-128, 0, -128, 0, -128);
    CheckSpecialStickCase(1, 0, 1, 0, 1);
    CheckSpecialStickCase(-1, 0, -1, 0, -1);

    // Deliberate horizontal look (|X| > 1.5 * |Y|): horizontal wins
    const int horizPairs[][2] = {
        {120, 40},
        {100, 60},
        {151, 100},
        {4, 2},
    };
    for (int i = 0; i < 4; i++) {
        for (int sx = 0; sx < 2; sx++) {
            for (int sy = 0; sy < 2; sy++) {
                int x = horizPairs[i][0] * signs[sx];
                int y = horizPairs[i][1] * signs[sy];
                CheckSpecialStickCase(x, y, x, 0, x);
            }
        }
    }
}

static int32_t Abs32(int32_t value)
{
    return value < 0 ? -value : value;
}

static void MapCStick(int16_t rawX, int16_t rawY, const Port3dsCStickConfig &cfg, int32_t *outX, int32_t *outY)
{
    Port3dsInputState input = {0, 0, 0, rawX, rawY};
    Port3dsMappedState mapped;
    Port3dsMapInput(input, &mapped, &cfg);
    if (outX)
        *outX = mapped.rightX;
    if (outY)
        *outY = mapped.rightY;
}

static void CheckCStickConfigClamp()
{
    CHECK(PORT_3DS_CSTICK_SENS_MIN == 25);
    CHECK(PORT_3DS_CSTICK_SENS_MAX == 300);
    CHECK(PORT_3DS_CSTICK_SENS_DEFAULT == 100);
    CHECK(PORT_3DS_CSTICK_SENS_STEP == 5);
    CHECK(PORT_3DS_CPAD_SENS_MIN == 25);
    CHECK(PORT_3DS_CPAD_SENS_MAX == 300);
    CHECK(PORT_3DS_CPAD_SENS_DEFAULT == 100);
    CHECK(PORT_3DS_CPAD_SENS_STEP == 5);
    CHECK(PORT_3DS_CSTICK_DEADZONE_MIN == 5);
    CHECK(PORT_3DS_CSTICK_DEADZONE_MAX == 40);
    CHECK(PORT_3DS_CSTICK_DEADZONE_DEFAULT == 15);
    CHECK(PORT_3DS_CSTICK_DEADZONE_STEP == 5);

    CHECK(Port3dsClampCStickSensitivity(10) == PORT_3DS_CSTICK_SENS_MIN);
    CHECK(Port3dsClampCStickSensitivity(-100) == PORT_3DS_CSTICK_SENS_MIN);
    CHECK(Port3dsClampCStickSensitivity(25) == 25);
    CHECK(Port3dsClampCStickSensitivity(50) == 50);
    CHECK(Port3dsClampCStickSensitivity(100) == 100);
    CHECK(Port3dsClampCStickSensitivity(135) == 135);
    CHECK(Port3dsClampCStickSensitivity(200) == 200);
    CHECK(Port3dsClampCStickSensitivity(300) == 300);
    CHECK(Port3dsClampCStickSensitivity(500) == PORT_3DS_CSTICK_SENS_MAX);
    CHECK(Port3dsClampCirclePadSensitivity(10) == PORT_3DS_CPAD_SENS_MIN);
    CHECK(Port3dsClampCirclePadSensitivity(65) == 65);
    CHECK(Port3dsClampCirclePadSensitivity(300) == 300);
    CHECK(Port3dsClampCirclePadSensitivity(500) == PORT_3DS_CPAD_SENS_MAX);
    CHECK(Port3dsClampStickCurve(-1) == PORT_3DS_STICK_CURVE_LINEAR);
    CHECK(Port3dsClampStickCurve(PORT_3DS_STICK_CURVE_SMOOTH) == PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(Port3dsClampStickCurve(9) == PORT_3DS_STICK_CURVE_FINE);

    CHECK(Port3dsClampCStickDeadzone(0) == PORT_3DS_CSTICK_DEADZONE_MIN);
    CHECK(Port3dsClampCStickDeadzone(-20) == PORT_3DS_CSTICK_DEADZONE_MIN);
    CHECK(Port3dsClampCStickDeadzone(5) == 5);
    CHECK(Port3dsClampCStickDeadzone(15) == 15);
    CHECK(Port3dsClampCStickDeadzone(27) == 27);
    CHECK(Port3dsClampCStickDeadzone(40) == 40);
    CHECK(Port3dsClampCStickDeadzone(99) == PORT_3DS_CSTICK_DEADZONE_MAX);

    // Out-of-range configuration values clamp cleanly inside the C-Stick mapper itself.
    const Port3dsCStickConfig lowRaw = {10, 0};
    const Port3dsCStickConfig lowClamped = {25, 5};
    const Port3dsCStickConfig highRaw = {500, 99};
    const Port3dsCStickConfig highClamped = {300, 40};
    const int16_t samples[][2] = {{7, 0}, {10, 0}, {62, 0}, {80, 40}, {156, 0}};
    for (int i = 0; i < 5; i++) {
        int32_t xA = 0, yA = 0, xB = 0, yB = 0;
        MapCStick(samples[i][0], samples[i][1], lowRaw, &xA, &yA);
        MapCStick(samples[i][0], samples[i][1], lowClamped, &xB, &yB);
        CHECK(xA == xB && yA == yB);

        MapCStick(samples[i][0], samples[i][1], highRaw, &xA, &yA);
        MapCStick(samples[i][0], samples[i][1], highClamped, &xB, &yB);
        CHECK(xA == xB && yA == yB);
    }
}

static void CheckCStickDeadzoneAndRamp()
{
    const Port3dsCStickConfig def = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT};
    int32_t outX = 999, outY = 999;

    // Neutral input and null output pointers stay safe and produce zero.
    const Port3dsStickConfig defStick = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT,
                                         PORT_3DS_STICK_CURVE_LINEAR};
    MapCStick(0, 0, def, &outX, &outY);
    CHECK(outX == 0 && outY == 0);
    Port3dsMapStick(100, 50, defStick, NULL, NULL);
    outX = 999;
    Port3dsMapStick(156, 0, defStick, &outX, NULL);
    CHECK(outX == 2000);
    outY = 999;
    Port3dsMapStick(0, 156, defStick, NULL, &outY);
    CHECK(outY == -2000);

    // Reject cardinal and diagonal drift inside the 15 percent radial deadzone.
    const int16_t inside[][2] = {
        {23, 0}, {-23, 0}, {0, 23}, {0, -23},
        {16, 16}, {-16, 16}, {16, -16}, {-16, -16},
    };
    for (int i = 0; i < 8; i++) {
        outX = 999;
        outY = 999;
        MapCStick(inside[i][0], inside[i][1], def, &outX, &outY);
        CHECK(outX == 0 && outY == 0);
    }

    // Start smoothly near zero right past the cardinal and diagonal deadzone boundary.
    MapCStick(24, 0, def, &outX, &outY);
    CHECK(outX > 0 && outX < 25 && outY == 0);
    MapCStick(17, 17, def, &outX, &outY);
    CHECK(outX > 0 && outX < 25 && outY == -outX);

    // Confirm monotonic ramp without a sudden jump across the full travel range.
    int32_t prevX = 0;
    for (int16_t raw = 24; raw <= 156; raw++) {
        MapCStick(raw, 0, def, &outX, &outY);
        CHECK(outX >= prevX);
        CHECK(outX - prevX <= 25);
        CHECK(outY == 0);
        prevX = outX;
    }
    CHECK(prevX == 2000);

    // Verify minimum and maximum deadzone thresholds reject inputs inside each radius.
    const Port3dsCStickConfig minDz = {100, PORT_3DS_CSTICK_DEADZONE_MIN};
    MapCStick(7, 0, minDz, &outX, &outY);
    CHECK(outX == 0 && outY == 0);
    MapCStick(8, 0, minDz, &outX, &outY);
    CHECK(outX > 0 && outX < 25 && outY == 0);

    const Port3dsCStickConfig maxDz = {100, PORT_3DS_CSTICK_DEADZONE_MAX};
    MapCStick(62, 0, maxDz, &outX, &outY);
    CHECK(outX == 0 && outY == 0);
    MapCStick(44, 44, maxDz, &outX, &outY);
    CHECK(outX == 0 && outY == 0);
    MapCStick(63, 0, maxDz, &outX, &outY);
    CHECK(outX > 0 && outX < 25 && outY == 0);
}

static void CheckCStickAngleAndSign()
{
    const Port3dsCStickConfig def = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT};
    int32_t outX = 0, outY = 0;

    // Preserve legacy Y-axis sign inversion where positive hardware Y maps negative.
    MapCStick(0, 156, def, &outX, &outY);
    CHECK(outX == 0 && outY == -2000);
    CHECK(outY == Map(0, 0, 0, 0, 156).rightY);

    MapCStick(0, -156, def, &outX, &outY);
    CHECK(outX == 0 && outY == 2000);
    CHECK(outY == Map(0, 0, 0, 0, -156).rightY);

    MapCStick(156, 0, def, &outX, &outY);
    CHECK(outX == 2000 && outY == 0);
    MapCStick(-156, 0, def, &outX, &outY);
    CHECK(outX == -2000 && outY == 0);

    // Preserve exact 45-degree radial symmetry across quadrants, magnitudes, and sensitivities.
    const int sensitivities[] = {50, 100, 150, 200};
    const int16_t mags[] = {40, 80, 120, 156};
    const int16_t signs[] = {-1, 1};
    for (int s = 0; s < 4; s++) {
        Port3dsCStickConfig cfg = {sensitivities[s], 15};
        for (int m = 0; m < 4; m++) {
            for (int sx = 0; sx < 2; sx++) {
                for (int sy = 0; sy < 2; sy++) {
                    int16_t rx = (int16_t)(mags[m] * signs[sx]);
                    int16_t ry = (int16_t)(mags[m] * signs[sy]);
                    MapCStick(rx, ry, cfg, &outX, &outY);
                    CHECK(Abs32(outX) == Abs32(outY));
                    CHECK(outX != 0);
                    CHECK((rx > 0) == (outX > 0));
                    CHECK((ry > 0) == (outY < 0));
                    CHECK(outX >= -2000 && outX <= 2000);
                    CHECK(outY >= -2000 && outY <= 2000);
                }
            }
        }
    }

    // Saturate full diagonal throw onto the circular radius rather than square corners.
    MapCStick(156, 156, def, &outX, &outY);
    CHECK(outX == 1414 && outY == -1414);

    // Preserve non-45-degree ratios between horizontal and vertical deflection components.
    MapCStick(120, 40, def, &outX, &outY);
    CHECK(outX > 0 && outY < 0);
    CHECK(Abs32(Abs32(outX) - 3 * Abs32(outY)) <= 3);
}

static void CheckCStickSensitivity()
{
    const Port3dsCStickConfig sens50 = {50, 15};
    const Port3dsCStickConfig sens100 = {100, 15};
    const Port3dsCStickConfig sens150 = {150, 15};
    const Port3dsCStickConfig sens200 = {200, 15};
    int32_t x50 = 0, x100 = 0, x150 = 0, x200 = 0, outY = 0;

    // Scale mid-throw linearly by sensitivity percentage and clamp cleanly at maximum.
    MapCStick(90, 0, sens50, &x50, &outY);
    MapCStick(90, 0, sens100, &x100, &outY);
    MapCStick(90, 0, sens150, &x150, &outY);
    MapCStick(90, 0, sens200, &x200, &outY);
    CHECK(x50 > 495 && x50 < 510);
    CHECK(x100 > 995 && x100 < 1015);
    CHECK(x150 > 1495 && x150 < 1520);
    CHECK(x200 == 2000);
    CHECK(Abs32(x100 - 2 * x50) <= 2);

    // Check full-throw output across sensitivity settings without exceeding pad bounds.
    MapCStick(156, 0, sens50, &x50, &outY);
    MapCStick(156, 0, sens100, &x100, &outY);
    MapCStick(156, 0, sens150, &x150, &outY);
    MapCStick(156, 0, sens200, &x200, &outY);
    CHECK(x50 == 1000 && x100 == 2000 && x150 == 2000 && x200 == 2000);

    // Allow worn nubs with reduced physical throw to saturate at 150 percent sensitivity.
    int32_t worn100 = 0, worn150 = 0, sat150 = 0;
    MapCStick(102, 0, sens100, &worn100, &outY);
    MapCStick(102, 0, sens150, &worn150, &outY);
    CHECK(worn100 < 1200 && worn150 > 1750 && worn150 <= 2000);
    MapCStick(112, 0, sens150, &sat150, &outY);
    CHECK(sat150 == 2000);

    const Port3dsCStickConfig sens150LowDz = {150, 5};
    MapCStick(107, 0, sens150LowDz, &sat150, &outY);
    CHECK(sat150 == 2000);

    // Clamp extreme out-of-range raw inputs cleanly within [-2000, 2000] at 200 percent.
    int32_t outX = 0;
    MapCStick(32767, 0, sens200, &outX, &outY);
    CHECK(outX == 2000 && outY == 0);
    MapCStick(-32768, 0, sens200, &outX, &outY);
    CHECK(outX == -2000 && outY == 0);
    MapCStick(0, 32767, sens200, &outX, &outY);
    CHECK(outX == 0 && outY == -2000);
    MapCStick(0, -32768, sens200, &outX, &outY);
    CHECK(outX == 0 && outY == 2000);
}

static void CheckCStickMapInputAndSpecialStick()
{
    Port3dsInputState input = {PORT3DS_BUTTON_START, 78, 78, 16, 16};
    Port3dsMappedState legacyDefault;
    Port3dsMappedState legacyNull;
    Port3dsMappedState curved;

    // Passing NULL preserves legacy linear stick scaling for backward compatibility.
    Port3dsMapInput(input, &legacyDefault);
    Port3dsMapInput(input, &legacyNull, NULL);
    CHECK(legacyDefault.rightX == 205 && legacyDefault.rightY == -205);
    CHECK(legacyNull.rightX == legacyDefault.rightX && legacyNull.rightY == legacyDefault.rightY);

    // Passing a C-Stick configuration applies radial deadzone without altering left pad or buttons.
    const Port3dsCStickConfig def = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT};
    Port3dsMapInput(input, &curved, &def);
    CHECK(curved.leftX == 1000 && curved.leftY == -1000);
    CHECK(curved.rightX == 0 && curved.rightY == 0);
    CHECK(curved.buttons[11] == 0x80);

    // Route sensitivity scaling and over-range integer inputs safely through Port3dsMapInput.
    const Port3dsCStickConfig sens150 = {150, 15};
    Port3dsInputState satInput = {0, 0, 0, 112, 0};
    Port3dsMapInput(satInput, &curved, &sens150);
    CHECK(curved.rightX == 2000 && curved.rightY == 0);

    Port3dsInputState extremeInput = {0, 0, 0, 100000, -100000};
    Port3dsMapInput(extremeInput, &curved, &def);
    CHECK(curved.rightX == 1414 && curved.rightY == 1414);

    // Confirm radial C-Stick output composes cleanly with the special-vehicle axis filter.
    int32_t cx = 0, cy = 0;
    int camX = 999, specialY = 999, yawX = 999;
    MapCStick(16, 16, def, &cx, &cy);
    Port3dsFilterSpecialVehicleStick((int)cx, (int)cy, &camX, &specialY, &yawX);
    CHECK(camX == 0 && specialY == 0 && yawX == 0);

    MapCStick(120, 40, def, &cx, &cy);
    Port3dsFilterSpecialVehicleStick((int)cx, (int)cy, &camX, &specialY, &yawX);
    CHECK(camX == (int)cx && specialY == 0 && yawX == (int)cx && camX > 0);

    MapCStick(80, 80, def, &cx, &cy);
    Port3dsFilterSpecialVehicleStick((int)cx, (int)cy, &camX, &specialY, &yawX);
    CHECK(camX == 0 && specialY == (int)cy && yawX == 0 && specialY < 0);

    // Response curves soften small deflections while preserving full-throw saturation.
    const Port3dsStickConfig lin = {100, 12, PORT_3DS_STICK_CURVE_LINEAR};
    const Port3dsStickConfig smooth = {100, 12, PORT_3DS_STICK_CURVE_SMOOTH};
    const Port3dsStickConfig fine = {100, 12, PORT_3DS_STICK_CURVE_FINE};
    int32_t linMid = 0, smoothMid = 0, fineMid = 0, dummyY = 0;
    Port3dsMapStick(87, 0, lin, &linMid, &dummyY);
    Port3dsMapStick(87, 0, smooth, &smoothMid, &dummyY);
    Port3dsMapStick(87, 0, fine, &fineMid, &dummyY);
    CHECK(fineMid > 0 && fineMid < smoothMid && smoothMid < linMid);

    int32_t linFull = 0, smoothFull = 0, fineFull = 0;
    Port3dsMapStick(156, 0, lin, &linFull, &dummyY);
    Port3dsMapStick(156, 0, smooth, &smoothFull, &dummyY);
    Port3dsMapStick(156, 0, fine, &fineFull, &dummyY);
    CHECK(linFull == 2000 && smoothFull == 2000 && fineFull == 2000);

    // Circle Pad config softens mid-throw below 100% while preserving full steering authority.
    const Port3dsStickConfig cpadCfg = {50, 12, PORT_3DS_STICK_CURVE_SMOOTH};
    const Port3dsStickConfig cpadCfg25 = {25, 12, PORT_3DS_STICK_CURVE_FINE};
    Port3dsInputState cpadIn = {0, 18, 0, 87, 0};
    Port3dsMapInput(cpadIn, &curved, &def, &cpadCfg, PORT_3DS_STICK_CURVE_FINE);
    CHECK(curved.leftX == 0 && curved.leftY == 0);
    CHECK(curved.rightX > 0 && curved.rightX < linMid);

    cpadIn.circleX = 87;
    Port3dsMapInput(cpadIn, &curved, &def, &cpadCfg, PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(curved.leftX > 0 && curved.leftX < smoothMid && curved.leftY == 0);

    cpadIn.circleX = 156;
    Port3dsMapInput(cpadIn, &curved, &def, &cpadCfg, PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(curved.leftX == 2000 && curved.leftY == 0);

    Port3dsMapInput(cpadIn, &curved, &def, &cpadCfg25, PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(curved.leftX == 2000 && curved.leftY == 0);

    // Low-sensitivity Circle Pad clamping uses Circle Pad bounds and reaches full authority.
    const Port3dsStickConfig cpadLowRaw = {5, 12, PORT_3DS_STICK_CURVE_LINEAR};
    const Port3dsStickConfig cpadLowClamped = {PORT_3DS_CPAD_SENS_MIN, 12, PORT_3DS_STICK_CURVE_LINEAR};
    int32_t cpRawX = 0, cpClampedX = 0;
    Port3dsMapStick(87, 0, cpadLowRaw, &cpRawX, &dummyY);
    Port3dsMapStick(87, 0, cpadLowClamped, &cpClampedX, &dummyY);
    CHECK(cpRawX == cpClampedX && cpRawX > 0 && cpRawX < linMid);
    Port3dsMapStick(156, 0, cpadLowRaw, &cpRawX, &dummyY);
    CHECK(cpRawX == 2000);

    // Continuous look scaling preserves micro-deflections without a 100/128 threshold jump.
    CHECK(Port3dsScaleLookAxis(0, 78) == 0);
    CHECK(Port3dsScaleLookAxis(1, 78) == 1);
    CHECK(Port3dsScaleLookAxis(-1, 78) == -1);
    CHECK(Port3dsScaleLookAxis(32, 78) == 20);
    CHECK(Port3dsScaleLookAxis(64, 78) == 39);
    CHECK(Port3dsScaleLookAxis(128, 78) == 78);
    CHECK(Port3dsScaleLookAxis(-128, 78) == -78);
}

static bool FloatNear(float a, float b, float eps = 1e-5f)
{
    float diff = a - b;
    return (diff < 0.0f ? -diff : diff) <= eps;
}

static void CheckCameraSensitivity()
{
    // Verify default state and clamping across the supported sensitivity percentage bounds.
    CHECK(FloatNear(Port3dsCameraScaleY(), Port3dsCameraScaleForPercent(PORT_3DS_CSTICK_SENS_DEFAULT)));
    CHECK(FloatNear(Port3dsCameraScaleX(), 1.0f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(-100), 0.25f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(0), 0.25f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(24), 0.25f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(25), 0.25f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(50), 0.5f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(100), 1.0f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(150), 1.5f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(200), 2.0f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(300), 3.0f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(301), 3.0f));
    CHECK(FloatNear(Port3dsCameraScaleForPercent(500), 3.0f));
    // The highest speed of the camera grows along, so full tilt turns faster too.
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.5f, Port3dsCameraScaleForPercent(300)), 1.5f));

    Port3dsSetCameraSensitivity(10, 10);
    CHECK(FloatNear(Port3dsCameraScaleY(), Port3dsCameraScaleForPercent(PORT_3DS_CSTICK_SENS_MIN)));
    CHECK(FloatNear(Port3dsCameraScaleX(), 0.25f));
    Port3dsSetCameraSensitivity(500, 500);
    CHECK(FloatNear(Port3dsCameraScaleY(), Port3dsCameraScaleForPercent(PORT_3DS_CSTICK_SENS_MAX)));
    CHECK(FloatNear(Port3dsCameraScaleX(), 3.0f));

    Port3dsSetCameraSensitivity(50, 150);
    CHECK(FloatNear(Port3dsCameraScaleX(), 0.5f) && FloatNear(Port3dsCameraScaleY(), 1.5f));

    // Confirm full-throw pad axes stay unclipped while camera rates scale cleanly.
    const int pcts[] = {25, 50, 100, 150, 200};
    const float expectedScales[] = {0.25f, 0.5f, 1.0f, 1.5f, 2.0f};
    const Port3dsCStickConfig padCStick = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT};
    const float pedBaseBeta = 0.007f * 0.007f * 128.0f * 128.0f * ((70.0f / 80.0f) * 0.0714285746f);
    for (int i = 0; i < 5; i++) {
        Port3dsSetCameraSensitivity(pcts[i], pcts[i]);
        CHECK(FloatNear(Port3dsCameraScaleY(), Port3dsCameraScaleForPercent(pcts[i])));
        const float scale = Port3dsCameraScaleX();
        CHECK(FloatNear(scale, expectedScales[i]));

        Port3dsMappedState mapped;
        Port3dsInputState fullRight = {0, 0, 0, 156, 0};
        Port3dsMapInput(fullRight, &mapped, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
        CHECK(mapped.rightX == 2000 && mapped.rightY == 0);
        const float padRightX = mapped.rightX * 0.0005f * 128.0f;
        CHECK(FloatNear(padRightX, 128.0f));

        Port3dsInputState fullLeft = {0, 0, 0, -156, 0};
        Port3dsMapInput(fullLeft, &mapped, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
        CHECK(mapped.rightX == -2000 && mapped.rightY == 0);
        CHECK(FloatNear(mapped.rightX * 0.0005f * 128.0f, -128.0f));

        Port3dsInputState fullUp = {0, 0, 0, 0, 156};
        Port3dsMapInput(fullUp, &mapped, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
        CHECK(mapped.rightX == 0 && mapped.rightY == -2000);
        CHECK(FloatNear(mapped.rightY * 0.0005f * 128.0f, -128.0f));

        Port3dsInputState fullDown = {0, 0, 0, 0, -156};
        Port3dsMapInput(fullDown, &mapped, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
        CHECK(mapped.rightX == 0 && mapped.rightY == 2000);
        CHECK(FloatNear(mapped.rightY * 0.0005f * 128.0f, 128.0f));

        const float scaledBeta = pedBaseBeta * scale;
        CHECK(FloatNear(scaledBeta / pedBaseBeta, expectedScales[i]));
        CHECK(scaledBeta <= Port3dsScaleCameraSpeedCap(0.1f, scale));
    }

    // Preserve radial deadzone and stick curves regardless of camera sensitivity.
    Port3dsSetCameraSensitivity(200, 200);
    Port3dsMappedState dzIn;
    Port3dsInputState driftInput = {0, 0, 0, 23, 0};
    Port3dsMapInput(driftInput, &dzIn, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(dzIn.rightX == 0 && dzIn.rightY == 0);

    Port3dsMappedState edgeIn;
    Port3dsInputState edgeInput = {0, 0, 0, 24, 0};
    Port3dsMapInput(edgeInput, &edgeIn, &padCStick, NULL, PORT_3DS_STICK_CURVE_LINEAR);
    CHECK(edgeIn.rightX > 0 && edgeIn.rightX < 25 && edgeIn.rightY == 0);

    Port3dsMappedState linOut, smoothOut, fineOut, smoothLowSens;
    Port3dsInputState midInput = {0, 0, 0, 87, 0};
    Port3dsMapInput(midInput, &linOut, &padCStick, NULL, PORT_3DS_STICK_CURVE_LINEAR);
    Port3dsMapInput(midInput, &smoothOut, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
    Port3dsMapInput(midInput, &fineOut, &padCStick, NULL, PORT_3DS_STICK_CURVE_FINE);
    CHECK(fineOut.rightX > 0 && fineOut.rightX < smoothOut.rightX && smoothOut.rightX < linOut.rightX);

    Port3dsSetCameraSensitivity(25, 25);
    Port3dsMapInput(midInput, &smoothLowSens, &padCStick, NULL, PORT_3DS_STICK_CURVE_SMOOTH);
    CHECK(smoothLowSens.rightX == smoothOut.rightX && smoothLowSens.rightY == smoothOut.rightY);

    // Expand ped and vehicle speed caps above unity without shrinking below.
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.1f, 0.25f), 0.1f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.1f, 0.5f), 0.1f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.1f, 1.0f), 0.1f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.1f, 1.5f), 0.15f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.1f, 2.0f), 0.2f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.05f, 0.25f), 0.05f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.05f, 0.5f), 0.05f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.05f, 1.0f), 0.05f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.05f, 1.5f), 0.075f));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(0.05f, 2.0f), 0.10f));

    // Expand vertical fDiffAlphaCap at 200% so fTargetAlpha cannot outrun Alpha.
    const float pedTimeStep = 1.6666667f;
    const float baseAlphaDiffCap = pedTimeStep * 0.1f;
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(baseAlphaDiffCap, 0.5f), baseAlphaDiffCap));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(baseAlphaDiffCap, 1.0f), baseAlphaDiffCap));
    CHECK(FloatNear(Port3dsScaleCameraSpeedCap(baseAlphaDiffCap, 2.0f), baseAlphaDiffCap * 2.0f));

    // Keep expanded cap during post-release EMA decay so vertical look decelerates smoothly.
    const float baseSpeedCap = 0.1f;
    const float scale200 = Port3dsCameraScaleForPercent(200);
    const float expandedCap = Port3dsScaleCameraSpeedCap(baseSpeedCap, scale200);
    const float emaKeep = 0.76f;
    float alphaSpeed = 0.19f;
    // Frame 1 after stick release: previous speed exceeds base cap, so EMA decays without snapping.
    float prevSpeed = alphaSpeed;
    bool decelerating = scale200 > 1.0f && (prevSpeed > baseSpeedCap || prevSpeed < -baseSpeedCap);
    CHECK(decelerating);
    float activeCap = decelerating ? expandedCap : baseSpeedCap;
    alphaSpeed = emaKeep * prevSpeed;
    if (alphaSpeed > activeCap)
        alphaSpeed = activeCap;
    CHECK(FloatNear(alphaSpeed, 0.1444f));
    CHECK(alphaSpeed > baseSpeedCap && alphaSpeed < prevSpeed);

    // Frame 2 after stick release: still above base cap, continues smooth EMA decay.
    prevSpeed = alphaSpeed;
    decelerating = scale200 > 1.0f && (prevSpeed > baseSpeedCap || prevSpeed < -baseSpeedCap);
    CHECK(decelerating);
    activeCap = decelerating ? expandedCap : baseSpeedCap;
    alphaSpeed = emaKeep * prevSpeed;
    if (alphaSpeed > activeCap)
        alphaSpeed = activeCap;
    CHECK(FloatNear(alphaSpeed, 0.109744f));

    // Frame 3 decays below base cap; subsequent frames return to the unexpanded cap.
    prevSpeed = alphaSpeed;
    alphaSpeed = emaKeep * prevSpeed;
    CHECK(alphaSpeed < baseSpeedCap);
    decelerating = scale200 > 1.0f && (alphaSpeed > baseSpeedCap || alphaSpeed < -baseSpeedCap);
    CHECK(!decelerating);

    Port3dsSetCameraSensitivity(PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_SENS_DEFAULT);
}

// Return whether the axes of one stick hold these values.
static bool AxesAre(const Port3dsMappedState &out, bool left, int x, int y)
{
    return left ? out.leftX == x && out.leftY == y : out.rightX == x && out.rightY == y;
}

static void CheckRhythmDpad(Port3dsRhythmChallenge challenge)
{
    const bool dance = challenge == PORT3DS_CHALLENGE_DANCE;
    Port3dsRemapState remap = {};
    bool cue = true;

    // Without a challenge the D-Pad buttons and both sticks stay untouched.
    Port3dsMappedState before = MapStep(&remap, 0, 100, 0, 100, 0);
    Port3dsMappedState out = MapStep(&remap, PORT3DS_BUTTON_DPAD_UP, 100, 0, 100, 0, PORT3DS_CHALLENGE_NONE, &cue);
    CHECK(!cue && out.buttons[12] == 0x80);
    CHECK(AxesAre(out, true, before.leftX, before.leftY) && AxesAre(out, false, before.rightX, before.rightY));

    // All 4 cardinals and 4 diagonals become exact full-scale axes of the challenge's stick.
    struct Case {
        unsigned buttons;
        int expectX;
        int expectY;
    };
    const Case cases[] = {
        {PORT3DS_BUTTON_DPAD_UP, 0, -2000},
        {PORT3DS_BUTTON_DPAD_DOWN, 0, 2000},
        {PORT3DS_BUTTON_DPAD_LEFT, -2000, 0},
        {PORT3DS_BUTTON_DPAD_RIGHT, 2000, 0},
        {PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_RIGHT, 2000, -2000},
        {PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_LEFT, -2000, -2000},
        {PORT3DS_BUTTON_DPAD_DOWN | PORT3DS_BUTTON_DPAD_RIGHT, 2000, 2000},
        {PORT3DS_BUTTON_DPAD_DOWN | PORT3DS_BUTTON_DPAD_LEFT, -2000, 2000},
    };
    before = MapStep(&remap, 0, 60, -40, 60, -40);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        out = MapStep(&remap, cases[i].buttons, 60, -40, 60, -40, challenge, &cue);
        CHECK(cue);
        CHECK(AxesAre(out, dance, cases[i].expectX, cases[i].expectY));
        CHECK(dance ? AxesAre(out, false, before.rightX, before.rightY) : AxesAre(out, true, before.leftX, before.leftY));
        CHECK(out.buttons[12] == 0 && out.buttons[13] == 0 && out.buttons[14] == 0 && out.buttons[15] == 0);
    }

    // An idle D-Pad leaves the sticks to play the challenge.
    remap = Port3dsRemapState();
    before = MapStep(&remap, 0, 120, -90, 120, -90);
    out = MapStep(&remap, 0, 120, -90, 120, -90, challenge, &cue);
    CHECK(!cue);
    CHECK(AxesAre(out, true, before.leftX, before.leftY) && AxesAre(out, false, before.rightX, before.rightY));
    CHECK(before.leftX > 0 && before.rightX > 0);

    // Select+D-Pad chords keep their actions without playing a cue or pressing a button.
    out = MapStep(&remap, PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0, challenge, &cue);
    CHECK(!cue && out.actions == PORT3DS_ACTION_SCREEN_PAGE);
    CHECK(AxesAre(out, dance, 0, 0));
    CHECK(out.buttons[13] == 0);

    // Releasing Select while D-Pad Right stays held plays nothing until the release.
    out = MapStep(&remap, PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0, challenge, &cue);
    CHECK(!cue && AxesAre(out, dance, 0, 0));

    // Opposite D-Pad directions cancel cleanly without leaking D-Pad buttons.
    remap = Port3dsRemapState();
    out = MapStep(&remap, PORT3DS_BUTTON_DPAD_LEFT | PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0, challenge, &cue);
    CHECK(!cue && AxesAre(out, dance, 0, 0));
    CHECK(out.buttons[13] == 0 && out.buttons[15] == 0);
}

static void CheckMenuSteps()
{
    // One step at once, a pause, then a steady pace until the release, at 30 frames a second.
    Port3dsMenuRepeat repeat = {};
    int steps = 0;
    for (uint32_t ms = 5000; ms < 5400; ms += 33)
        steps += Port3dsMenuStep(&repeat, ms == 5000, true, ms);
    CHECK(steps == 1);
    for (uint32_t ms = 5400; ms < 6400; ms += 33)
        steps += Port3dsMenuStep(&repeat, false, true, ms);
    CHECK(steps >= 8 && steps <= 9);
    CHECK(!Port3dsMenuStep(&repeat, false, false, 6400) && !Port3dsMenuStep(&repeat, false, true, 7000));

    // A short press is one step, and two reads of a frame do not step twice.
    CHECK(Port3dsMenuStep(&repeat, true, true, 8000) && !Port3dsMenuStep(&repeat, false, true, 8000));
    CHECK(!Port3dsMenuStep(&repeat, false, false, 8150));

    // Held since before the menu opened, or through a time without a menu, nothing repeats.
    CHECK(!Port3dsMenuStep(&repeat, false, true, 9000) && !Port3dsMenuStep(&repeat, false, true, 9900));
    CHECK(Port3dsMenuStep(&repeat, true, true, 10000) && !Port3dsMenuStep(&repeat, false, true, 20000));
    CHECK(!Port3dsMenuStep(&repeat, false, true, 20500));

    // The clock may wrap around while the direction is held.
    repeat = Port3dsMenuRepeat();
    CHECK(Port3dsMenuStep(&repeat, true, true, 0xFFFFFF00u) && !Port3dsMenuStep(&repeat, false, true, 0xFFFFFFF0u));
    CHECK(Port3dsMenuStep(&repeat, false, true, 200));
}

static void CheckSwapCStickDpad()
{
    const Port3dsControlMap &defMap = Port3dsDefaultControlMap();
    const Port3dsStickConfig circleCfg = {PORT_3DS_CPAD_SENS_DEFAULT, PORT_3DS_CPAD_DEADZONE_DEFAULT,
                                          PORT_3DS_STICK_CURVE_SMOOTH};
    const Port3dsStickConfig cstickCfg = {PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_DEADZONE_DEFAULT,
                                          PORT_3DS_STICK_CURVE_SMOOTH};

    // Disabled swap leaves physical buttons and C-Stick axes completely untouched.
    Port3dsInputState unchanged = {PORT3DS_BUTTON_DPAD_RIGHT | PORT3DS_BUTTON_A, 10, -20, 120, -40};
    Port3dsSwapCStickDpad(&unchanged, false, false, false, false);
    CHECK(unchanged.buttons == (PORT3DS_BUTTON_DPAD_RIGHT | PORT3DS_BUTTON_A));
    CHECK(unchanged.circleX == 10 && unchanged.circleY == -20);
    CHECK(unchanged.cStickX == 120 && unchanged.cStickY == -40);

    // Cardinal physical D-Pad drives full C-Stick camera throw and strips physical D-Pad button bits.
    const unsigned dirs[4] = {
        PORT3DS_BUTTON_DPAD_RIGHT,
        PORT3DS_BUTTON_DPAD_LEFT,
        PORT3DS_BUTTON_DPAD_UP,
        PORT3DS_BUTTON_DPAD_DOWN,
    };
    const int expectX[4] = {2000, -2000, 0, 0};
    const int expectY[4] = {0, 0, -2000, 2000};
    for (int i = 0; i < 4; i++) {
        Port3dsInputState in = {dirs[i] | PORT3DS_BUTTON_A, 0, 0, 0, 0};
        Port3dsSwapCStickDpad(&in, true, false, false, false);
        CHECK((in.buttons & dirs[i]) == 0 && (in.buttons & PORT3DS_BUTTON_A) != 0);
        Port3dsMappedState out = {};
        Port3dsRemapState remap = {};
        Port3dsRouteSticks(in, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, in.buttons, false, false, &remap, &out);
        CHECK(out.rightX == expectX[i] && out.rightY == expectY[i]);
        // Regular D-Pad functions (slots 12..15) stay silent while A still fires sprint (slot 1).
        CHECK(out.buttons[1] == 0x80);
        for (int slot = 12; slot <= 15; slot++)
            CHECK(out.buttons[slot] == 0);
    }

    // Diagonal physical D-Pad stays inside the circular stick radius across all deadzones and curves.
    for (int curve = 0; curve < PORT_3DS_STICK_CURVE_COUNT; curve++) {
        for (int dz = PORT_3DS_CSTICK_DEADZONE_MIN; dz <= PORT_3DS_CSTICK_DEADZONE_MAX; dz += 35) {
            const Port3dsStickConfig cfg = {PORT_3DS_CSTICK_SENS_DEFAULT, dz, curve};
            Port3dsInputState diag = {PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0};
            Port3dsSwapCStickDpad(&diag, true, false, false, false);
            CHECK(diag.buttons == 0 && diag.cStickX == 110 && diag.cStickY == 110);
            CHECK(diag.cStickX * diag.cStickX + diag.cStickY * diag.cStickY <= 156 * 156);
            Port3dsMappedState out = {};
            Port3dsRouteSticks(diag, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cfg, &out);
            CHECK(out.rightX == -out.rightY && out.rightX >= 1400 && out.rightX <= 1414);
        }
    }

    // Opposite physical D-Pad presses cancel cleanly to zero camera deflection.
    Port3dsInputState opposed = {PORT3DS_BUTTON_DPAD_LEFT | PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0};
    Port3dsSwapCStickDpad(&opposed, true, false, false, false);
    CHECK(opposed.buttons == 0 && opposed.cStickX == 0 && opposed.cStickY == 0);

    // Camera sensitivity scales D-Pad camera rotation speed proportionally without clipping full axes.
    const int sensValues[3] = {50, 100, 200};
    float rates[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 3; i++) {
        Port3dsSetCameraSensitivity(sensValues[i], sensValues[i]);
        Port3dsInputState in = {PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0};
        Port3dsSwapCStickDpad(&in, true, false, false, false);
        Port3dsMappedState out = {};
        Port3dsRouteSticks(in, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &out);
        CHECK(out.rightX == 2000 && out.rightY == 0);
        rates[i] = (float)out.rightX * Port3dsCameraScaleX();
    }
    CHECK(FloatNear(rates[0] * 2.0f, rates[1]) && FloatNear(rates[1] * 2.0f, rates[2]));
    Port3dsSetCameraSensitivity(PORT_3DS_CSTICK_SENS_DEFAULT, PORT_3DS_CSTICK_SENS_DEFAULT);

    // Camera axis inversion per set (on foot vs in vehicle) applies to D-Pad camera automatically.
    Port3dsControlMap invMap = defMap;
    invMap.inverted[PORT3DS_AXIS_CAMERA_X] = 1 << PORT3DS_SET_ON_FOOT;
    invMap.inverted[PORT3DS_AXIS_CAMERA_Y] = 1 << PORT3DS_SET_IN_VEHICLE;
    Port3dsInputState invIn = {PORT3DS_BUTTON_DPAD_RIGHT | PORT3DS_BUTTON_DPAD_UP, 0, 0, 0, 0};
    Port3dsSwapCStickDpad(&invIn, true, false, false, false);
    Port3dsMappedState footOut = {};
    Port3dsMappedState vehOut = {};
    Port3dsRouteSticks(invIn, invMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &footOut);
    Port3dsRouteSticks(invIn, invMap, PORT3DS_SET_IN_VEHICLE, circleCfg, cstickCfg, &vehOut);
    CHECK(footOut.rightX == -1407 && footOut.rightY == -1407);
    CHECK(vehOut.rightX == 1407 && vehOut.rightY == 1407);

    // Swapped sticks preset composes cleanly with Swap C-Stick & D-Pad.
    Port3dsControlMap swappedSticksMap = defMap;
    Port3dsSetStickPreset(&swappedSticksMap, PORT3DS_STICKS_SWAPPED);
    Port3dsInputState swapSticksIn = {PORT3DS_BUTTON_DPAD_RIGHT, 0, 0, 0, 0};
    Port3dsSwapCStickDpad(&swapSticksIn, true, false, false, false);
    Port3dsMappedState swappedOut = {};
    Port3dsRouteSticks(swapSticksIn, swappedSticksMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &swappedOut);
    CHECK(swappedOut.leftX == 2000 && swappedOut.rightX == 0);

    // Physical C-Stick past threshold fires dominant digital D-Pad buttons and ignores deadzone drift.
    Port3dsInputState drift = {0, 0, 0, PORT_3DS_CSTICK_DPAD_THRESHOLD - 1, -(PORT_3DS_CSTICK_DPAD_THRESHOLD - 1)};
    Port3dsSwapCStickDpad(&drift, true, false, false, false);
    CHECK(drift.buttons == 0 && drift.cStickX == 0 && drift.cStickY == 0);

    const int nubCases[4][2] = {
        {100, 35},
        {-90, -40},
        {30, 95},
        {-25, -80},
    };
    const unsigned nubButtons[4] = {
        PORT3DS_BUTTON_DPAD_RIGHT,
        PORT3DS_BUTTON_DPAD_LEFT,
        PORT3DS_BUTTON_DPAD_UP,
        PORT3DS_BUTTON_DPAD_DOWN,
    };
    for (int i = 0; i < 4; i++) {
        Port3dsInputState nub = {0, 0, 0, nubCases[i][0], nubCases[i][1]};
        Port3dsSwapCStickDpad(&nub, true, false, false, false);
        CHECK(nub.buttons == nubButtons[i] && nub.cStickX == 0 && nub.cStickY == 0);
    }

    // Menus, rhythm minigames, Pool/diag views, and Select chords yield physical D-Pad cleanly.
    const bool yieldCases[3][3] = {
        {true, false, false},
        {false, true, false},
        {false, false, true},
    };
    for (int i = 0; i < 3; i++) {
        Port3dsInputState yielded = {PORT3DS_BUTTON_DPAD_UP, 0, 0, 120, 0};
        Port3dsSwapCStickDpad(&yielded, true, yieldCases[i][0], yieldCases[i][1], yieldCases[i][2]);
        CHECK(yielded.buttons == PORT3DS_BUTTON_DPAD_UP && yielded.cStickX == 120 && yielded.cStickY == 0);
    }
    // Rhythm challenge receives physical D-Pad cues rather than panning camera.
    Port3dsInputState rhythmIn = {PORT3DS_BUTTON_DPAD_LEFT, 0, 0, 0, 0};
    Port3dsSwapCStickDpad(&rhythmIn, true, false, true, false);
    CHECK(rhythmIn.buttons == PORT3DS_BUTTON_DPAD_LEFT && rhythmIn.cStickX == 0);
    Port3dsMappedState rhythmOut = {};
    Port3dsRemapState rhythmRemap = {};
    const unsigned rhythmDpad = Port3dsRemapButtons(defMap, PORT3DS_SET_IN_VEHICLE, rhythmIn.buttons, false, true,
                                                    &rhythmRemap, &rhythmOut);
    CHECK(Port3dsApplyRhythmDpad(&rhythmOut, PORT3DS_CHALLENGE_LOWRIDER, rhythmDpad));
    CHECK(rhythmOut.rightX == -2000 && rhythmOut.buttons[15] == 0);

    // Select+D-Pad chords keep firing without panning camera or leaking held C-Stick tilt.
    Port3dsInputState chordIn = {PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_UP, 0, 0, 120, 0};
    Port3dsSwapCStickDpad(&chordIn, true, false, false, false);
    CHECK(chordIn.buttons == (PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_UP) && chordIn.cStickX == 0 &&
          chordIn.cStickY == 0);
    Port3dsMappedState chordOut = {};
    Port3dsRemapState chordRemap = {};
    Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, chordIn.buttons, false, false, &chordRemap, &chordOut);
    CHECK((chordOut.actions & PORT3DS_ACTION_WALK) != 0 && chordOut.buttons[12] == 0);

    // Touch D-Pad injected after swap fires D-Pad actions while physical D-Pad pans camera simultaneously.
    Port3dsInputState combo = {PORT3DS_BUTTON_DPAD_LEFT, 0, 0, 0, 0};
    Port3dsSwapCStickDpad(&combo, true, false, false, false);
    combo.buttons |= PORT3DS_BUTTON_DPAD_UP;
    Port3dsMappedState comboOut = {};
    Port3dsRemapState comboRemap = {};
    Port3dsRouteSticks(combo, defMap, PORT3DS_SET_IN_VEHICLE, circleCfg, cstickCfg, &comboOut);
    Port3dsRemapButtons(defMap, PORT3DS_SET_IN_VEHICLE, combo.buttons, false, false, &comboRemap, &comboOut);
    CHECK(comboOut.rightX == -2000 && comboOut.rightY == 0);
    CHECK(comboOut.buttons[12] == 0x80 && comboOut.buttons[15] == 0);

    // Pressing Select while panning camera with the physical D-Pad never fires spurious Select+D-Pad chords.
    const struct SwappedSelectCase {
        int set;
        unsigned dpad;
        unsigned chordAction;
    } swappedCases[] = {
        {PORT3DS_SET_ON_FOOT, PORT3DS_BUTTON_DPAD_UP, PORT3DS_ACTION_WALK},
        {PORT3DS_SET_IN_VEHICLE, PORT3DS_BUTTON_DPAD_DOWN, PORT3DS_ACTION_RADIO_TRACK_SKIP},
        {PORT3DS_SET_ON_FOOT, PORT3DS_BUTTON_DPAD_RIGHT, PORT3DS_ACTION_SCREEN_PAGE},
        {PORT3DS_SET_IN_VEHICLE, PORT3DS_BUTTON_DPAD_LEFT, PORT3DS_ACTION_SCREEN_LOG},
    };
    const int swappedCount = PORT3DS_SCREEN_COMBINATIONS ? 4 : 2;
    for (int i = 0; i < swappedCount; i++) {
        const SwappedSelectCase &c = swappedCases[i];
        Port3dsRemapState remap = {};
        unsigned swappedHeld = 0;

        // Frame 1: pan camera with physical D-Pad alone.
        Port3dsInputState frame = {c.dpad, 0, 0, 0, 0};
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        Port3dsMappedState out = {};
        Port3dsRouteSticks(frame, defMap, c.set, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK((out.rightX != 0 || out.rightY != 0) && out.actions == 0 && out.buttons[8] == 0);
        CHECK(swappedHeld == c.dpad);

        // Frame 2: press Select while still holding physical D-Pad -> no chord, pan continues smoothly.
        frame = Port3dsInputState();
        frame.buttons = c.dpad | PORT3DS_BUTTON_SELECT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRouteSticks(frame, defMap, c.set, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK(frame.buttons == PORT3DS_BUTTON_SELECT);
        CHECK((out.rightX != 0 || out.rightY != 0) && out.actions == 0 && out.buttons[8] == 0);

        // Frame 3: release Select while still holding physical D-Pad -> Select tap fires and pan resumes.
        frame = Port3dsInputState();
        frame.buttons = c.dpad;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRouteSticks(frame, defMap, c.set, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK(out.buttons[8] == 0x80 && out.actions == 0);
        CHECK(out.rightX != 0 || out.rightY != 0);

        // Frame 4..6: hold D-Pad -> press Select -> release D-Pad -> press D-Pad again triggers chord cleanly.
        frame = Port3dsInputState();
        frame.buttons = c.dpad | PORT3DS_BUTTON_SELECT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK(out.actions == 0);

        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK(swappedHeld == 0 && out.actions == 0);

        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT | c.dpad;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK((out.actions & c.chordAction) != 0 && out.buttons[8] == 0);

        // Release Select after using the chord: no stray Select tap fires.
        frame = Port3dsInputState();
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRemapButtons(defMap, c.set, frame.buttons, false, false, &remap, &out);
        CHECK(out.buttons[8] == 0 && out.actions == 0);
    }

    // Pressing Select+L or a different D-Pad arm while holding a camera-pan D-Pad arm still fires the new chord.
    {
        Port3dsRemapState remap = {};
        unsigned swappedHeld = 0;
        Port3dsInputState frame = {PORT3DS_BUTTON_DPAD_UP, 0, 0, 0, 0};
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        Port3dsMappedState out = {};
        Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, frame.buttons, false, false, &remap, &out);

        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_L;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRouteSticks(frame, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, frame.buttons, false, false, &remap, &out);
        CHECK(out.buttons[9] == 0x80 && out.actions == 0 && out.rightY == -2000 && out.rightX == 0);

        // Pressing a fresh non-preheld D-Pad chord arm pauses pre-held pan and fires the chord cleanly.
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_RIGHT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == (PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_RIGHT));
        CHECK(frame.cStickX == 0 && frame.cStickY == 0);

        // Release Select while still holding the chord arm -> chord arm stays suppressed until released.
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_RIGHT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0 && frame.cStickX == 0 && frame.cStickY == 0 && swappedHeld == 0);

        // Re-pressing Select before releasing the suppressed chord arm neither re-fires chord nor pans.
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_RIGHT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_SELECT && frame.cStickX == 0 && frame.cStickY == 0);

        // Releasing all buttons clears suppression so the next press pans camera normally.
        frame = Port3dsInputState();
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        frame.buttons = PORT3DS_BUTTON_DPAD_RIGHT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0 && frame.cStickX == 156 && frame.cStickY == 0);
    }

    // Held physical C-Stick / CPP tilt never leaks into camera axes across Select press and release.
    {
        Port3dsRemapState remap = {};
        unsigned swappedHeld = 0;

        Port3dsInputState frame = {0, 0, 0, 120, 0};
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT && frame.cStickX == 0 && frame.cStickY == 0);

        // Holding Select while C-Stick stays tilted neither moves camera nor fires a D-Pad chord.
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT;
        frame.cStickX = 120;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        Port3dsMappedState out = {};
        Port3dsRouteSticks(frame, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, frame.buttons, false, false, &remap, &out);
        CHECK(frame.buttons == PORT3DS_BUTTON_SELECT && frame.cStickX == 0 && frame.cStickY == 0);
        CHECK(out.rightX == 0 && out.rightY == 0 && out.actions == 0);

        // Releasing Select fires the Select tap and restores C-Stick->D-Pad cleanly.
        frame = Port3dsInputState();
        frame.cStickX = 120;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        out = Port3dsMappedState();
        Port3dsRouteSticks(frame, defMap, PORT3DS_SET_ON_FOOT, circleCfg, cstickCfg, &out);
        Port3dsRemapButtons(defMap, PORT3DS_SET_ON_FOOT, frame.buttons, false, false, &remap, &out);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT && frame.cStickX == 0 && frame.cStickY == 0);
        CHECK(out.buttons[8] == 0x80 && out.rightX == 0 && out.rightY == 0);

        // Reset C-Stick to neutral before hysteresis checks.
        frame = Port3dsInputState();
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
    }

    // C-Stick->D-Pad release hysteresis and diagonal dead-band prevent threshold and 45-degree chatter.
    {
        Port3dsInputState frame = {0, 0, 0, PORT_3DS_CSTICK_DPAD_THRESHOLD, 0};
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        // Hold steady above the release threshold (48) without dropping out.
        frame = Port3dsInputState();
        frame.cStickX = 56;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        frame = Port3dsInputState();
        frame.cStickX = 48;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        // Drop below 48 releases cleanly, and re-entry requires crossing 64 again.
        frame = Port3dsInputState();
        frame.cStickX = 47;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0);

        frame = Port3dsInputState();
        frame.cStickX = 63;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0);

        // Diagonal dead-band holds the active direction until the orthogonal axis leads by > 16.
        frame = Port3dsInputState();
        frame.cStickX = 70;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        frame = Port3dsInputState();
        frame.cStickX = 64;
        frame.cStickY = 80;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        frame = Port3dsInputState();
        frame.cStickX = 64;
        frame.cStickY = 81;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_UP);

        // Yielding clears latched C-Stick hysteresis state.
        frame = Port3dsInputState();
        frame.cStickY = 55;
        Port3dsSwapCStickDpad(&frame, true, true, false, false);
        frame = Port3dsInputState();
        frame.cStickY = 55;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0);
    }

    // Yielding swap (menu, rhythm, pool/diag, or disabled) clears tracked pre-held D-Pad bits.
    {
        unsigned swappedHeld = PORT3DS_BUTTON_DPAD_UP;
        Port3dsInputState frame = {PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_SELECT, 0, 0, 0, 0};
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, false, false, false, false);
        CHECK(swappedHeld == 0 && frame.buttons == (PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_SELECT));
        swappedHeld = PORT3DS_BUTTON_DPAD_DOWN;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, true, false, false);
        CHECK(swappedHeld == 0);
        swappedHeld = PORT3DS_BUTTON_DPAD_LEFT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, true, false);
        CHECK(swappedHeld == 0);
        swappedHeld = PORT3DS_BUTTON_DPAD_RIGHT;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, true);
        CHECK(swappedHeld == 0);
    }

    // Tilting C-Stick from neutral under Select does not arm hysteresis, while releasing an active tilt does.
    {
        Port3dsResetSwapState();
        Port3dsInputState frame = {PORT3DS_BUTTON_SELECT, 0, 0, 120, 0};
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_SELECT);
        frame = Port3dsInputState();
        frame.cStickX = 55;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0);

        frame = Port3dsInputState();
        frame.cStickX = 120;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        frame = Port3dsInputState();
        frame.cStickX = 55;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.buttons == 0);
    }

    // Port3dsResetSwapState clears chord tracking, suppression, pan carry-over, and C-Stick hysteresis.
    {
        unsigned swappedHeld = 0;
        Port3dsInputState frame = {PORT3DS_BUTTON_DPAD_UP, 0, 0, 0, 0};
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_SELECT | PORT3DS_BUTTON_DPAD_RIGHT;
        frame.cStickX = 120;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_RIGHT;
        frame.cStickX = 120;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.cStickX == 0 && frame.buttons == PORT3DS_BUTTON_DPAD_RIGHT);

        Port3dsResetSwapState();
        swappedHeld = 0;
        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_DPAD_RIGHT;
        frame.cStickX = 55;
        Port3dsFilterSwappedSelectDpad(&frame, &swappedHeld, true, false, false, false);
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.cStickX == 156 && frame.buttons == 0);

        frame = Port3dsInputState();
        frame.buttons = PORT3DS_BUTTON_SELECT;
        Port3dsSwapCStickDpad(&frame, true, false, false, false);
        CHECK(frame.cStickX == 0 && frame.cStickY == 0);
    }
}

int main()
{
    CheckMenuSteps();
    CheckNeutral();
    CheckButtons();
    CheckSticks();
    CheckSelectTap();
    CheckSelectChords();
    CheckButtonNames();
    CheckSpecialVehicleStick();
    CheckCStickConfigClamp();
    CheckCStickDeadzoneAndRamp();
    CheckCStickAngleAndSign();
    CheckCStickSensitivity();
    CheckCStickMapInputAndSpecialStick();
    CheckCameraSensitivity();
    CheckRhythmDpad(PORT3DS_CHALLENGE_LOWRIDER);
    CheckRhythmDpad(PORT3DS_CHALLENGE_DANCE);
    CheckSwapCStickDpad();
    return failures ? 1 : 0;
}
