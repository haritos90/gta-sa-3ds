#include "counter_rows_3ds.h"

#include <math.h>
#include <stdio.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const float SCREEN_HEIGHT = 240.0f;
// The HUD's 448 lines on the 240 of the top screen.
const float UNIT = SCREEN_HEIGHT / 448.0f;
const int ROWS = 4;
const float SPACING = 20.0f * UNIT;
// A letter's cell at the counters' scale, with a black edge of one pixel on both sides.
const float LETTER_HEIGHT = 16.0f * UNIT;
const float EDGE = 1.0f;
// A bar begins this far down its row, and its black border lies inside it.
const float BAR_TOP = 6.0f * UNIT;
const float BAR_HEIGHT = 9.0f * UNIT;
// The highest lines of a subtitle and of the vehicle name at the bottom right.
const float SUBTITLE_TOP = SCREEN_HEIGHT - 107.0f * UNIT;
const float VEHICLE_NAME_TOP = SCREEN_HEIGHT - 104.0f * UNIT;

// Letters are drawn from the pixel row nearest to their place.
static float Pixel(float y)
{
    return floorf(y + 0.5f);
}

static void TestRowsFrom(float first)
{
    CHECK(PortCounterRowY(first, SPACING, 0) == first);
    for (int row = 1; row < ROWS; row++) {
        const float above = PortCounterRowY(first, SPACING, row - 1);
        const float here = PortCounterRowY(first, SPACING, row);
        CHECK(here - above > LETTER_HEIGHT);
        CHECK(Pixel(above) + LETTER_HEIGHT + EDGE <= Pixel(here) - EDGE);
        // A bar stays clear of letters below it, and letters above stay clear of a bar
        CHECK(above + BAR_TOP + BAR_HEIGHT <= Pixel(here) - EDGE);
        CHECK(Pixel(above) + LETTER_HEIGHT + EDGE <= here + BAR_TOP);
        // Every row has the distance of the one before it
        CHECK(Pixel(here) - Pixel(above) == Pixel(PortCounterRowY(first, SPACING, 1)) - Pixel(first));
    }
    const float end = Pixel(PortCounterRowY(first, SPACING, ROWS - 1)) + LETTER_HEIGHT + EDGE;
    CHECK(end < SUBTITLE_TOP);
    CHECK(end < VEHICLE_NAME_TOP);
}

int main()
{
    // The timer's place falls by 12 lines for each player with the default maximum health.
    for (int players = 0; players <= 2; players++) {
        const float timer = (148.0f - 12.0f * players) * UNIT;
        // Without a timer the first counter takes its place
        TestRowsFrom(timer);
        TestRowsFrom(timer + SPACING);
        CHECK(Pixel(timer) + LETTER_HEIGHT + EDGE <= Pixel(timer + SPACING) - EDGE);
    }
    return failures ? 1 : 0;
}
