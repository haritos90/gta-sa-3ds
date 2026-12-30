#ifndef GTASA_3DS_TOUCH_DEBOUNCE_H
#define GTASA_3DS_TOUCH_DEBOUNCE_H

#include <stdint.h>

const int PORT_TOUCH_DEBOUNCE_COUNT = 12;
const int PORT_TOUCH_DEBOUNCE_DEFAULT = 2;

enum PortTouchDebouncePhase {
    PORT_TOUCH_DEBOUNCE_UP = 0,
    PORT_TOUCH_DEBOUNCE_DOWN = 1,
    PORT_TOUCH_DEBOUNCE_LOST = 2
};

enum PortTouchDebounceEvent {
    PORT_TOUCH_EVENT_NONE = 0,
    PORT_TOUCH_EVENT_DOWN = 1,
    PORT_TOUCH_EVENT_MOVE = 2,
    PORT_TOUCH_EVENT_UP = 3
};

struct PortTouchDebounceState {
    PortTouchDebouncePhase phase;
    uint64_t lostSinceMs;
    uint16_t lastX;
    uint16_t lastY;
};

int PortTouchDebounceClampStep(int step);
unsigned PortTouchDebounceStepMs(int step);
const char *PortTouchDebounceStepLabel(int step);
void PortTouchDebounceReset(PortTouchDebounceState *state);
PortTouchDebounceEvent PortTouchDebounceStep(PortTouchDebounceState *state,
                                             bool rawDown, uint16_t rawX, uint16_t rawY,
                                             uint64_t nowMs, unsigned delayMs,
                                             uint16_t *outX, uint16_t *outY);

#endif
