#include "touch_debounce_3ds.h"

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

void CheckStepTable()
{
    static const unsigned kExpectedMs[PORT_TOUCH_DEBOUNCE_COUNT] = {
        0u, 100u, 150u, 200u, 300u, 400u, 500u, 600u, 700u, 800u, 900u, 1000u,
    };
    static const char *const kExpectedLabels[PORT_TOUCH_DEBOUNCE_COUNT] = {
        NULL,     "0.10 s", "0.15 s", "0.20 s", "0.30 s", "0.40 s",
        "0.50 s", "0.60 s", "0.70 s", "0.80 s", "0.90 s", "1.00 s",
    };

    CHECK(PORT_TOUCH_DEBOUNCE_COUNT == 12);
    CHECK(PORT_TOUCH_DEBOUNCE_DEFAULT == 2);
    CHECK(PortTouchDebounceStepMs(PORT_TOUCH_DEBOUNCE_DEFAULT) == 150u);
    CHECK(strcmp(PortTouchDebounceStepLabel(PORT_TOUCH_DEBOUNCE_DEFAULT), "0.15 s") == 0);

    for (int i = 0; i < PORT_TOUCH_DEBOUNCE_COUNT; i++) {
        CHECK(PortTouchDebounceClampStep(i) == i);
        CHECK(PortTouchDebounceStepMs(i) == kExpectedMs[i]);
        const char *label = PortTouchDebounceStepLabel(i);
        if (kExpectedLabels[i] == NULL)
            CHECK(label == NULL);
        else
            CHECK(label != NULL && strcmp(label, kExpectedLabels[i]) == 0);
    }

    CHECK(PortTouchDebounceClampStep(-1) == PORT_TOUCH_DEBOUNCE_DEFAULT);
    CHECK(PortTouchDebounceClampStep(12) == PORT_TOUCH_DEBOUNCE_DEFAULT);
    CHECK(PortTouchDebounceClampStep(999) == PORT_TOUCH_DEBOUNCE_DEFAULT);
    CHECK(PortTouchDebounceStepMs(-5) == 150u);
    CHECK(PortTouchDebounceStepMs(99) == 150u);
    CHECK(strcmp(PortTouchDebounceStepLabel(-1), "0.15 s") == 0);
    CHECK(strcmp(PortTouchDebounceStepLabel(12), "0.15 s") == 0);
}

void CheckShortGapJoinsIntoOneTouch()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 10u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, true, 40u, 80u, 20u, 150u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(x == 40u && y == 80u);

    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 100u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_LOST);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 249u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_LOST);

    CHECK(PortTouchDebounceStep(&state, true, 55u, 95u, 249u, 150u, &x, &y) == PORT_TOUCH_EVENT_MOVE);
    CHECK(x == 55u && y == 95u);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_DOWN);

    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 300u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 450u, 150u, &x, &y) == PORT_TOUCH_EVENT_UP);
    CHECK(x == 55u && y == 95u);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_UP);
}

void CheckLongGapFiresUpOnceThenFreshDown()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, true, 120u, 60u, 1000u, 150u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 1010u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 1159u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 1160u, 150u, &x, &y) == PORT_TOUCH_EVENT_UP);
    CHECK(x == 120u && y == 60u);

    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 1200u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, true, 200u, 140u, 1210u, 150u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(x == 200u && y == 140u);
}

void CheckResumeFromNewPoint()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, true, 10u, 20u, 50u, 200u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 60u, 200u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, true, 300u, 220u, 150u, 200u, &x, &y) == PORT_TOUCH_EVENT_MOVE);
    CHECK(x == 300u && y == 220u);
    CHECK(PortTouchDebounceStep(&state, true, 301u, 221u, 160u, 200u, &x, &y) == PORT_TOUCH_EVENT_MOVE);
    CHECK(x == 301u && y == 221u);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 170u, 200u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 370u, 200u, &x, &y) == PORT_TOUCH_EVENT_UP);
    CHECK(x == 301u && y == 221u);
}

void CheckZeroDelayPassesImmediately()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, true, 12u, 34u, 100u, 0u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(x == 12u && y == 34u);
    CHECK(PortTouchDebounceStep(&state, true, 15u, 38u, 116u, 0u, &x, &y) == PORT_TOUCH_EVENT_MOVE);
    CHECK(x == 15u && y == 38u);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 117u, 0u, &x, &y) == PORT_TOUCH_EVENT_UP);
    CHECK(x == 15u && y == 38u);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 118u, 0u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, true, 90u, 100u, 119u, 0u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(x == 90u && y == 100u);
}

void CheckClockJumpBackward()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, true, 70u, 80u, 5000u, 150u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 5010u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 200u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_LOST);
    CHECK(state.lostSinceMs == 200u);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 349u, 150u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 350u, 150u, &x, &y) == PORT_TOUCH_EVENT_UP);
    CHECK(x == 70u && y == 80u);
}

void CheckResetClearsLostTouch()
{
    PortTouchDebounceState state;
    PortTouchDebounceReset(&state);
    uint16_t x = 0u, y = 0u;

    CHECK(PortTouchDebounceStep(&state, true, 10u, 10u, 100u, 500u, &x, &y) == PORT_TOUCH_EVENT_DOWN);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 110u, 500u, &x, &y) == PORT_TOUCH_EVENT_NONE);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_LOST);
    PortTouchDebounceReset(&state);
    CHECK(state.phase == PORT_TOUCH_DEBOUNCE_UP);
    CHECK(state.lostSinceMs == 0u);
    CHECK(state.lastX == 0u && state.lastY == 0u);
    CHECK(PortTouchDebounceStep(&state, false, 0u, 0u, 900u, 500u, &x, &y) == PORT_TOUCH_EVENT_NONE);
}

}  // namespace

int main()
{
    CheckStepTable();
    CheckShortGapJoinsIntoOneTouch();
    CheckLongGapFiresUpOnceThenFreshDown();
    CheckResumeFromNewPoint();
    CheckZeroDelayPassesImmediately();
    CheckClockJumpBackward();
    CheckResetClearsLostTouch();
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("PASS\n");
    return 0;
}
