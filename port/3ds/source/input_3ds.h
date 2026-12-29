#ifndef GTASA_INPUT_3DS_H
#define GTASA_INPUT_3DS_H

#include <stddef.h>
#include <stdint.h>

struct Port3dsControlMap;

enum Port3dsButton
{
    PORT3DS_BUTTON_A = 1u << 0,
    PORT3DS_BUTTON_B = 1u << 1,
    PORT3DS_BUTTON_SELECT = 1u << 2,
    PORT3DS_BUTTON_START = 1u << 3,
    PORT3DS_BUTTON_DPAD_RIGHT = 1u << 4,
    PORT3DS_BUTTON_DPAD_LEFT = 1u << 5,
    PORT3DS_BUTTON_DPAD_UP = 1u << 6,
    PORT3DS_BUTTON_DPAD_DOWN = 1u << 7,
    PORT3DS_BUTTON_R = 1u << 8,
    PORT3DS_BUTTON_L = 1u << 9,
    PORT3DS_BUTTON_X = 1u << 10,
    PORT3DS_BUTTON_Y = 1u << 11,
    PORT3DS_BUTTON_ZL = 1u << 14,
    PORT3DS_BUTTON_ZR = 1u << 15,
};

enum Port3dsAction
{
    PORT3DS_ACTION_ESCAPE = 1u << 0,
    PORT3DS_ACTION_WALK = 1u << 1,
    PORT3DS_ACTION_RADIO_TRACK_SKIP = 1u << 2,
    // Lower-screen diagnostic actions triggered by Select chords rather than game inputs.
    PORT3DS_ACTION_SCREEN_PAGE = 1u << 3,
    PORT3DS_ACTION_SCREEN_LOG = 1u << 4,
};

// Sensitivity, deadzone, and response curve bounds for Circle Pad and C-Stick tuning.
const int PORT_3DS_CSTICK_SENS_MIN = 25;
const int PORT_3DS_CSTICK_SENS_MAX = 300;
const int PORT_3DS_CSTICK_SENS_DEFAULT = 100;
const int PORT_3DS_CSTICK_SENS_STEP = 5;

const int PORT_3DS_CPAD_SENS_MIN = 25;
const int PORT_3DS_CPAD_SENS_MAX = 300;
const int PORT_3DS_CPAD_SENS_DEFAULT = 100;
const int PORT_3DS_CPAD_SENS_STEP = 5;
const int PORT_3DS_CPAD_DEADZONE_DEFAULT = 12;

const int PORT_3DS_CSTICK_DEADZONE_MIN = 5;
const int PORT_3DS_CSTICK_DEADZONE_MAX = 40;
const int PORT_3DS_CSTICK_DEADZONE_DEFAULT = 15;
const int PORT_3DS_CSTICK_DEADZONE_STEP = 5;
// Minimum physical C-Stick throw that fires a digital D-Pad press when swapped.
const int PORT_3DS_CSTICK_DPAD_THRESHOLD = 64;

enum Port3dsStickCurve
{
    PORT_3DS_STICK_CURVE_LINEAR = 0,
    PORT_3DS_STICK_CURVE_SMOOTH = 1,
    PORT_3DS_STICK_CURVE_FINE = 2,
    PORT_3DS_STICK_CURVE_COUNT = 3,
    PORT_3DS_STICK_CURVE_DEFAULT = PORT_3DS_STICK_CURVE_SMOOTH,
};

struct Port3dsCStickConfig
{
    int sensitivityPct;
    int deadzonePct;
};

struct Port3dsStickConfig
{
    int sensitivityPct;
    int deadzonePct;
    int curveMode;
};

struct Port3dsInputState
{
    unsigned buttons;
    int circleX, circleY;
    int cStickX, cStickY;
};

struct Port3dsMappedState
{
    int leftX, leftY, rightX, rightY;
    unsigned char buttons[16];
    unsigned actions;
};

int Port3dsClampCStickSensitivity(int pct);
int Port3dsClampCirclePadSensitivity(int pct);
int Port3dsClampCStickDeadzone(int pct);
int Port3dsClampStickCurve(int mode);
// Scale a continuous [-128, 128] stick axis smoothly into camera look output range.
int16_t Port3dsScaleLookAxis(int16_t stick, int16_t maxOutput);
// Store and query the camera rotation scale of each axis, set from the stick driving it.
void Port3dsSetCameraSensitivity(int horizontalPct, int verticalPct);
float Port3dsCameraScaleForPercent(int pct);
float Port3dsCameraScaleX();
float Port3dsCameraScaleY();
float Port3dsScaleCameraSpeedCap(float baseCap, float scale);
// Map raw stick axes with radial deadzone, response curve, and sensitivity into pad range.
void Port3dsMapStick(int16_t rawX, int16_t rawY, const Port3dsStickConfig &cfg, int32_t *outX, int32_t *outY);
// Map the sticks and Start; the other buttons depend on the control map.
void Port3dsMapInput(const Port3dsInputState &input, Port3dsMappedState *output,
                     const Port3dsCStickConfig *cstick = NULL, const Port3dsStickConfig *circlePad = NULL,
                     int cstickCurveMode = PORT_3DS_STICK_CURVE_LINEAR);
// Clear latched swap, chord-suppression, and C-Stick hysteresis state.
void Port3dsResetSwapState(void);
// Strip D-Pad bits held for camera panning before Select so they never trigger Select chords.
void Port3dsFilterSwappedSelectDpad(Port3dsInputState *input, unsigned *swappedDpadHeld, bool enabled, bool inMenu,
                                    bool dpadTaken, bool yieldGameplay);
// Swap physical D-Pad and C-Stick during gameplay while yielding for menus, rhythm, and Select chords.
void Port3dsSwapCStickDpad(Port3dsInputState *input, bool enabled, bool inMenu, bool dpadTaken, bool yieldGameplay);
// Replace all four axes with the stick axes the control map assigns to them.
// - deadzone, curve, and sensitivity belong to the physical stick
// - sensitivity shapes movement, while camera axes stay full-range
void Port3dsRouteSticks(const Port3dsInputState &input, const Port3dsControlMap &map, int set,
                        const Port3dsStickConfig &circlePad, const Port3dsStickConfig &cstick,
                        Port3dsMappedState *output);
// Rhythm challenge that takes the D-Pad next to the stick it was made for.
enum Port3dsRhythmChallenge {
    PORT3DS_CHALLENGE_NONE,
    // The club dance moves by the walking stick.
    PORT3DS_CHALLENGE_DANCE,
    // The lowrider challenge works the hydraulics by the camera stick.
    PORT3DS_CHALLENGE_LOWRIDER,
};
// Overlay 8-way D-Pad directions onto the stick of the running rhythm challenge.
bool Port3dsApplyRhythmDpad(Port3dsMappedState *output, Port3dsRhythmChallenge challenge, unsigned dpad);

// Repeats a step of a menu while its direction stays held.
struct Port3dsMenuRepeat
{
    bool armed;
    uint32_t lastMs;
    uint32_t nextMs;
};

// Returns whether to take a step now:
// - pressed is the first frame of a press, which steps at once and begins the repetition
// - a direction that was held before the menu read it never repeats
bool Port3dsMenuStep(Port3dsMenuRepeat *repeat, bool pressed, bool held, uint32_t nowMs);

#endif
