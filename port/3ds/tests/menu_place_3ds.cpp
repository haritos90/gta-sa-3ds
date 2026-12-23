#include "menu_place_3ds.h"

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

static PortScreenBox Box(float left, float top, float right, float bottom)
{
    const PortScreenBox box = {left, top, right, bottom};
    return box;
}

// The help box as the HUD draws it with this many lines of text.
static PortScreenBox HelpBox(int lines)
{
    return Box(14.0f, 11.8f, 119.0f, (28.0f + 19.8f * lines + 4.0f) * UNIT + 1.0f);
}

// A shop's menu with a title, its border at this height, and this many rows.
static PortScreenBox ShopMenu(float y, int rows)
{
    return Box(54.5f, (y - 12.0f) * UNIT, 157.5f, (y + 25.0f + 16.0f * (rows - 1) + 20.0f) * UNIT);
}

static void TestMenusThatKeepTheirPlace()
{
    CHECK(PortMenuHelpShift(ShopMenu(145.0f, 7), HelpBox(2), SCREEN_HEIGHT) == 0.0f);
    CHECK(PortMenuHelpShift(ShopMenu(145.0f, 7), HelpBox(5), SCREEN_HEIGHT) == 0.0f);
    CHECK(PortMenuHelpShift(ShopMenu(95.0f, 1), HelpBox(2), SCREEN_HEIGHT) == 0.0f);
    // Beside the box, or above one that starts lower
    CHECK(PortMenuHelpShift(Box(119.0f, 20.0f, 300.0f, 90.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(PortMenuHelpShift(Box(0.0f, 20.0f, 14.0f, 90.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(PortMenuHelpShift(Box(20.0f, 10.0f, 90.0f, 60.0f), Box(14.0f, 60.0f, 119.0f, 90.0f), SCREEN_HEIGHT) == 0.0f);
}

static void TestMenusMoveBelowTheBox()
{
    for (int lines = 6; lines <= 8; lines++) {
        const PortScreenBox menu = ShopMenu(145.0f, 7);
        const PortScreenBox help = HelpBox(lines);
        const float shift = PortMenuHelpShift(menu, help, SCREEN_HEIGHT);
        CHECK(shift > 0.0f);
        CHECK(shift == floorf(shift));
        CHECK(menu.top + shift >= help.bottom);
        CHECK(menu.top + shift < help.bottom + 1.0f);
        CHECK(menu.bottom + shift <= SCREEN_HEIGHT);
    }
    // One more line of help moves the menu by that line
    CHECK(PortMenuHelpShift(ShopMenu(145.0f, 7), HelpBox(6), SCREEN_HEIGHT) == 11.0f);
    CHECK(PortMenuHelpShift(ShopMenu(145.0f, 7), HelpBox(7), SCREEN_HEIGHT) == 22.0f);
}

static void TestTheLastRowStaysOnTheScreen()
{
    for (int rows = 1; rows <= 12; rows++) {
        for (int lines = 1; lines <= 16; lines++) {
            const PortScreenBox menu = ShopMenu(145.0f, rows);
            const float shift = PortMenuHelpShift(menu, HelpBox(lines), SCREEN_HEIGHT);
            CHECK(shift >= 0.0f);
            CHECK(shift == floorf(shift));
            CHECK(menu.bottom + shift <= SCREEN_HEIGHT);
        }
    }
    // A menu that already leaves the screen does not move, up or down
    CHECK(PortMenuHelpShift(Box(54.0f, 70.0f, 157.0f, 240.5f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(PortMenuHelpShift(Box(54.0f, 70.0f, 157.0f, 300.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
}

int main()
{
    TestMenusThatKeepTheirPlace();
    TestMenusMoveBelowTheBox();
    TestTheLastRowStaysOnTheScreen();
    return failures ? 1 : 0;
}
