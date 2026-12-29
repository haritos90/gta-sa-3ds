#include "input_3ds.h"

#include "control_map_3ds.h"

#include <math.h>
#include <string.h>

namespace {

const int STICK_MAX = 156;
const int AXIS_MAX = 2000;
const unsigned char BUTTON_DOWN = 0x80;
const int START_SLOT = 11;

int ClampInt(int value, int low, int high)
{
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
}

float ClampFloat(float value, float low, float high)
{
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
}

int32_t RoundAxis(float value)
{
    int32_t rounded = value >= 0.0f ? (int32_t)(value + 0.5f) : (int32_t)(value - 0.5f);
    if (rounded > AXIS_MAX)
        rounded = AXIS_MAX;
    else if (rounded < -AXIS_MAX)
        rounded = -AXIS_MAX;
    return rounded;
}

int ScaleStick(int value)
{
    value = ClampInt(value, -STICK_MAX, STICK_MAX);
    return value * AXIS_MAX / STICK_MAX;
}

int g_cameraSensPctX = PORT_3DS_CSTICK_SENS_DEFAULT;
int g_cameraSensPctY = PORT_3DS_CSTICK_SENS_DEFAULT;

void MapStickAxes(int16_t rawX, int16_t rawY, const Port3dsStickConfig &cfg, bool isCirclePad,
                  bool preserveFullAuthority, int32_t *outX, int32_t *outY)
{
    float nx = ClampFloat((float)rawX / (float)STICK_MAX, -1.0f, 1.0f);
    float ny = ClampFloat((float)rawY / (float)STICK_MAX, -1.0f, 1.0f);
    float r = sqrtf(nx * nx + ny * ny);
    float dz = (float)Port3dsClampCStickDeadzone(cfg.deadzonePct) / 100.0f;

    if (r <= dz) {
        if (outX)
            *outX = 0;
        if (outY)
            *outY = 0;
        return;
    }

    // Rescale smoothly from zero at the deadzone edge to avoid a jump.
    float t = ClampFloat((r - dz) / (1.0f - dz), 0.0f, 1.0f);
    int curve = Port3dsClampStickCurve(cfg.curveMode);
    if (curve == PORT_3DS_STICK_CURVE_SMOOTH)
        t = t * sqrtf(t);
    else if (curve == PORT_3DS_STICK_CURVE_FINE)
        t = t * t;

    int clampedPct = isCirclePad ? Port3dsClampCirclePadSensitivity(cfg.sensitivityPct)
                                 : Port3dsClampCStickSensitivity(cfg.sensitivityPct);
    float sens = (float)clampedPct / 100.0f;
    // Shape low-sensitivity Circle Pad deflection with a power curve preserving full authority.
    float scaled = (preserveFullAuthority && sens < 1.0f) ? powf(t, 1.0f / sens) : ClampFloat(t * sens, 0.0f, 1.0f);
    float dirX = nx / r;
    // Invert Y so positive hardware deflection maps to negative pad up.
    float dirY = -ny / r;
    float magnitude = scaled * (float)AXIS_MAX;

    if (outX)
        *outX = RoundAxis(dirX * magnitude);
    if (outY)
        *outY = RoundAxis(dirY * magnitude);
}

}  // namespace

int Port3dsClampCStickSensitivity(int pct)
{
    return ClampInt(pct, PORT_3DS_CSTICK_SENS_MIN, PORT_3DS_CSTICK_SENS_MAX);
}

int Port3dsClampCirclePadSensitivity(int pct)
{
    return ClampInt(pct, PORT_3DS_CPAD_SENS_MIN, PORT_3DS_CPAD_SENS_MAX);
}

int Port3dsClampCStickDeadzone(int pct)
{
    return ClampInt(pct, PORT_3DS_CSTICK_DEADZONE_MIN, PORT_3DS_CSTICK_DEADZONE_MAX);
}

int Port3dsClampStickCurve(int mode)
{
    return ClampInt(mode, PORT_3DS_STICK_CURVE_LINEAR, PORT_3DS_STICK_CURVE_COUNT - 1);
}

int16_t Port3dsScaleLookAxis(int16_t stick, int16_t maxOutput)
{
    if (stick == 0 || maxOutput <= 0)
        return 0;
    float scaled = (float)stick * ((float)maxOutput / 128.0f);
    int32_t rounded = scaled >= 0.0f ? (int32_t)(scaled + 0.5f) : (int32_t)(scaled - 0.5f);
    if (rounded == 0)
        rounded = stick > 0 ? 1 : -1;
    if (rounded > maxOutput)
        rounded = maxOutput;
    else if (rounded < -maxOutput)
        rounded = -maxOutput;
    return (int16_t)rounded;
}

void Port3dsSetCameraSensitivity(int horizontalPct, int verticalPct)
{
    g_cameraSensPctX = Port3dsClampCStickSensitivity(horizontalPct);
    g_cameraSensPctY = Port3dsClampCStickSensitivity(verticalPct);
}

float Port3dsCameraScaleForPercent(int pct)
{
    return (float)Port3dsClampCStickSensitivity(pct) / 100.0f;
}

float Port3dsCameraScaleX()
{
    return Port3dsCameraScaleForPercent(g_cameraSensPctX);
}

float Port3dsCameraScaleY()
{
    return Port3dsCameraScaleForPercent(g_cameraSensPctY);
}

float Port3dsScaleCameraSpeedCap(float baseCap, float scale)
{
    return (scale > 1.0f) ? (baseCap * scale) : baseCap;
}

void Port3dsMapStick(int16_t rawX, int16_t rawY, const Port3dsStickConfig &cfg, int32_t *outX, int32_t *outY)
{
    MapStickAxes(rawX, rawY, cfg, true, true, outX, outY);
}

void Port3dsMapInput(const Port3dsInputState &input, Port3dsMappedState *output, const Port3dsCStickConfig *cstick,
                     const Port3dsStickConfig *circlePad, int cstickCurveMode)
{
    memset(output, 0, sizeof(*output));
    if (circlePad != NULL) {
        int32_t leftX = 0;
        int32_t leftY = 0;
        int16_t rawX = (int16_t)ClampInt(input.circleX, -STICK_MAX, STICK_MAX);
        int16_t rawY = (int16_t)ClampInt(input.circleY, -STICK_MAX, STICK_MAX);
        MapStickAxes(rawX, rawY, *circlePad, true, true, &leftX, &leftY);
        output->leftX = (int)leftX;
        output->leftY = (int)leftY;
    } else {
        output->leftX = ScaleStick(input.circleX);
        // libctru up is positive
        output->leftY = -ScaleStick(input.circleY);
    }
    if (cstick != NULL) {
        int32_t rightX = 0;
        int32_t rightY = 0;
        int16_t rawX = (int16_t)ClampInt(input.cStickX, -STICK_MAX, STICK_MAX);
        int16_t rawY = (int16_t)ClampInt(input.cStickY, -STICK_MAX, STICK_MAX);
        Port3dsStickConfig rightCfg;
        rightCfg.sensitivityPct = cstick->sensitivityPct;
        rightCfg.deadzonePct = cstick->deadzonePct;
        rightCfg.curveMode = cstickCurveMode;
        MapStickAxes(rawX, rawY, rightCfg, false, false, &rightX, &rightY);
        output->rightX = (int)rightX;
        output->rightY = (int)rightY;
    } else {
        output->rightX = ScaleStick(input.cStickX);
        output->rightY = -ScaleStick(input.cStickY);
    }

    if (input.buttons & PORT3DS_BUTTON_START) {
        output->buttons[START_SLOT] = BUTTON_DOWN;
        output->actions |= PORT3DS_ACTION_ESCAPE;
    }
}

void Port3dsFilterSwappedSelectDpad(Port3dsInputState *input, unsigned *swappedDpadHeld, bool enabled, bool inMenu,
                                    bool dpadTaken, bool yieldGameplay)
{
    if (!swappedDpadHeld)
        return;
    if (!input || !enabled || inMenu || dpadTaken || yieldGameplay) {
        *swappedDpadHeld = 0;
        return;
    }

    const unsigned dpadMask =
        PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_DOWN | PORT3DS_BUTTON_DPAD_LEFT | PORT3DS_BUTTON_DPAD_RIGHT;
    const unsigned physicalButtons = input->buttons;
    *swappedDpadHeld &= physicalButtons;
    if ((physicalButtons & PORT3DS_BUTTON_SELECT) == 0) {
        *swappedDpadHeld = physicalButtons & dpadMask;
    } else if (*swappedDpadHeld != 0) {
        input->buttons &= ~(*swappedDpadHeld);
    }
}

void Port3dsSwapCStickDpad(Port3dsInputState *input, bool enabled, bool inMenu, bool dpadTaken, bool yieldGameplay)
{
    if (!input || !enabled || inMenu || dpadTaken || yieldGameplay || (input->buttons & PORT3DS_BUTTON_SELECT) != 0)
        return;

    const unsigned dpadMask =
        PORT3DS_BUTTON_DPAD_UP | PORT3DS_BUTTON_DPAD_DOWN | PORT3DS_BUTTON_DPAD_LEFT | PORT3DS_BUTTON_DPAD_RIGHT;
    const unsigned physDpad = input->buttons & dpadMask;
    const int physCStickX = input->cStickX;
    const int physCStickY = input->cStickY;

    // Normalize diagonal D-Pad presses onto the unit circle for matching camera turn speed.
    const int dx = ((physDpad & PORT3DS_BUTTON_DPAD_RIGHT) ? 1 : 0) - ((physDpad & PORT3DS_BUTTON_DPAD_LEFT) ? 1 : 0);
    const int dy = ((physDpad & PORT3DS_BUTTON_DPAD_UP) ? 1 : 0) - ((physDpad & PORT3DS_BUTTON_DPAD_DOWN) ? 1 : 0);
    const int mag = (dx != 0 && dy != 0) ? 111 : STICK_MAX;
    input->cStickX = dx * mag;
    input->cStickY = dy * mag;

    // Pick the dominant physical C-Stick direction past threshold so nub bleed stays clean.
    const int absX = physCStickX < 0 ? -physCStickX : physCStickX;
    const int absY = physCStickY < 0 ? -physCStickY : physCStickY;
    unsigned cstickDpad = 0;
    if (absX >= PORT_3DS_CSTICK_DPAD_THRESHOLD || absY >= PORT_3DS_CSTICK_DPAD_THRESHOLD) {
        if (absX >= absY)
            cstickDpad = physCStickX > 0 ? PORT3DS_BUTTON_DPAD_RIGHT : PORT3DS_BUTTON_DPAD_LEFT;
        else
            cstickDpad = physCStickY > 0 ? PORT3DS_BUTTON_DPAD_UP : PORT3DS_BUTTON_DPAD_DOWN;
    }

    input->buttons = (input->buttons & ~dpadMask) | cstickDpad;
}

void Port3dsRouteSticks(const Port3dsInputState &input, const Port3dsControlMap &map, int set,
                        const Port3dsStickConfig &circlePad, const Port3dsStickConfig &cstick,
                        Port3dsMappedState *output)
{
    int *const targets[PORT3DS_AXES] = {&output->leftX, &output->leftY, &output->rightX, &output->rightY};
    // Map each physical stick and sensitivity mode once instead of once per output axis.
    bool mapped[2][2] = {{false, false}, {false, false}};
    int32_t mappedX[2][2] = {{0, 0}, {0, 0}};
    int32_t mappedY[2][2] = {{0, 0}, {0, 0}};

    for (int axis = 0; axis < PORT3DS_AXES; axis++) {
        const int source = map.axes[axis];
        const bool fromCStick = source >= PORT3DS_SOURCE_CSTICK_X;
        const bool vertical = source == PORT3DS_SOURCE_CIRCLE_Y || source == PORT3DS_SOURCE_CSTICK_Y;
        const int stickIdx = fromCStick ? 1 : 0;
        Port3dsStickConfig cfg = fromCStick ? cstick : circlePad;
        const bool cameraAxis = axis >= PORT3DS_AXIS_CAMERA_X;
        if (cameraAxis)
            cfg.sensitivityPct = PORT_3DS_CPAD_SENS_DEFAULT;
        const int modeIdx = (cameraAxis || cfg.sensitivityPct == PORT_3DS_CPAD_SENS_DEFAULT) ? 1 : 0;
        if (!mapped[stickIdx][modeIdx]) {
            const int16_t rawX = (int16_t)ClampInt(fromCStick ? input.cStickX : input.circleX, -STICK_MAX, STICK_MAX);
            const int16_t rawY = (int16_t)ClampInt(fromCStick ? input.cStickY : input.circleY, -STICK_MAX, STICK_MAX);
            Port3dsMapStick(rawX, rawY, cfg, &mappedX[stickIdx][modeIdx], &mappedY[stickIdx][modeIdx]);
            mapped[stickIdx][modeIdx] = true;
        }
        const int32_t value = vertical ? mappedY[stickIdx][modeIdx] : mappedX[stickIdx][modeIdx];
        *targets[axis] = (int)(Port3dsAxisInverted(map, set, axis) ? -value : value);
    }
}

bool Port3dsApplyRhythmDpad(Port3dsMappedState *output, Port3dsRhythmChallenge challenge, unsigned dpad)
{
    if (!output || challenge == PORT3DS_CHALLENGE_NONE)
        return false;
    const int dirX = (dpad & PORT3DS_BUTTON_DPAD_RIGHT ? 1 : 0) - (dpad & PORT3DS_BUTTON_DPAD_LEFT ? 1 : 0);
    const int dirY = (dpad & PORT3DS_BUTTON_DPAD_DOWN ? 1 : 0) - (dpad & PORT3DS_BUTTON_DPAD_UP ? 1 : 0);
    if (dirX == 0 && dirY == 0)
        return false;
    const bool dance = challenge == PORT3DS_CHALLENGE_DANCE;
    (dance ? output->leftX : output->rightX) = dirX * AXIS_MAX;
    (dance ? output->leftY : output->rightY) = dirY * AXIS_MAX;
    return true;
}

bool Port3dsMenuStep(Port3dsMenuRepeat *repeat, bool pressed, bool held, uint32_t nowMs)
{
    const uint32_t delayMs = 400;
    const uint32_t intervalMs = 120;
    // A longer gap means that the menu was closed meanwhile.
    const uint32_t gapMs = 1000;
    if (pressed) {
        repeat->armed = true;
        repeat->nextMs = nowMs + delayMs;
    } else if (!held || nowMs - repeat->lastMs > gapMs) {
        repeat->armed = false;
    }
    repeat->lastMs = nowMs;
    if (pressed || !repeat->armed || (int32_t)(nowMs - repeat->nextMs) < 0)
        return pressed;
    repeat->nextMs = nowMs + intervalMs;
    return true;
}
