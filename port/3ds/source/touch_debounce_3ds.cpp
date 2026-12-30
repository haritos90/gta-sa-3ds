#include "touch_debounce_3ds.h"

#include <stddef.h>

namespace {

const unsigned kTouchDebounceMs[PORT_TOUCH_DEBOUNCE_COUNT] = {
    0u, 100u, 150u, 200u, 300u, 400u, 500u, 600u, 700u, 800u, 900u, 1000u,
};

const char *const kTouchDebounceLabels[PORT_TOUCH_DEBOUNCE_COUNT] = {
    NULL,     "0.10 s", "0.15 s", "0.20 s", "0.30 s", "0.40 s",
    "0.50 s", "0.60 s", "0.70 s", "0.80 s", "0.90 s", "1.00 s",
};

}  // namespace

int PortTouchDebounceClampStep(int step)
{
    if (step < 0 || step >= PORT_TOUCH_DEBOUNCE_COUNT)
        return PORT_TOUCH_DEBOUNCE_DEFAULT;
    return step;
}

unsigned PortTouchDebounceStepMs(int step)
{
    return kTouchDebounceMs[PortTouchDebounceClampStep(step)];
}

const char *PortTouchDebounceStepLabel(int step)
{
    return kTouchDebounceLabels[PortTouchDebounceClampStep(step)];
}

void PortTouchDebounceReset(PortTouchDebounceState *state)
{
    if (!state)
        return;
    state->phase = PORT_TOUCH_DEBOUNCE_UP;
    state->lostSinceMs = 0u;
    state->lastX = 0u;
    state->lastY = 0u;
}

PortTouchDebounceEvent PortTouchDebounceStep(PortTouchDebounceState *state,
                                             bool rawDown, uint16_t rawX, uint16_t rawY,
                                             uint64_t nowMs, unsigned delayMs,
                                             uint16_t *outX, uint16_t *outY)
{
    if (!state)
        return PORT_TOUCH_EVENT_NONE;

    if (rawDown) {
        const PortTouchDebouncePhase prevPhase = state->phase;
        state->phase = PORT_TOUCH_DEBOUNCE_DOWN;
        state->lastX = rawX;
        state->lastY = rawY;
        if (outX)
            *outX = rawX;
        if (outY)
            *outY = rawY;
        return prevPhase == PORT_TOUCH_DEBOUNCE_UP ? PORT_TOUCH_EVENT_DOWN : PORT_TOUCH_EVENT_MOVE;
    }

    if (state->phase == PORT_TOUCH_DEBOUNCE_UP)
        return PORT_TOUCH_EVENT_NONE;

    if (state->phase == PORT_TOUCH_DEBOUNCE_DOWN) {
        if (delayMs == 0u) {
            state->phase = PORT_TOUCH_DEBOUNCE_UP;
            if (outX)
                *outX = state->lastX;
            if (outY)
                *outY = state->lastY;
            return PORT_TOUCH_EVENT_UP;
        }
        state->phase = PORT_TOUCH_DEBOUNCE_LOST;
        state->lostSinceMs = nowMs;
        return PORT_TOUCH_EVENT_NONE;
    }

    // Restart the hold window if the monotonic timestamp regresses.
    if (nowMs < state->lostSinceMs)
        state->lostSinceMs = nowMs;
    if ((nowMs - state->lostSinceMs) < (uint64_t)delayMs)
        return PORT_TOUCH_EVENT_NONE;

    state->phase = PORT_TOUCH_DEBOUNCE_UP;
    if (outX)
        *outX = state->lastX;
    if (outY)
        *outY = state->lastY;
    return PORT_TOUCH_EVENT_UP;
}
