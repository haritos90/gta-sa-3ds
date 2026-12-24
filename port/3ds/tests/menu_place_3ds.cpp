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

// The way one menu alone moves.
static float Shift(const PortScreenBox &menu, const PortScreenBox &help, float screenHeight)
{
    return PortMenusHelpShift(&menu, 1, help, screenHeight);
}

static void TestMenusThatKeepTheirPlace()
{
    CHECK(Shift(ShopMenu(145.0f, 7), HelpBox(2), SCREEN_HEIGHT) == 0.0f);
    CHECK(Shift(ShopMenu(145.0f, 7), HelpBox(5), SCREEN_HEIGHT) == 0.0f);
    CHECK(Shift(ShopMenu(95.0f, 1), HelpBox(2), SCREEN_HEIGHT) == 0.0f);
    // Beside the box, or above one that starts lower
    CHECK(Shift(Box(119.0f, 20.0f, 300.0f, 90.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(Shift(Box(0.0f, 20.0f, 14.0f, 90.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(Shift(Box(20.0f, 10.0f, 90.0f, 60.0f), Box(14.0f, 60.0f, 119.0f, 90.0f), SCREEN_HEIGHT) == 0.0f);
}

static void TestMenusMoveBelowTheBox()
{
    for (int lines = 6; lines <= 8; lines++) {
        const PortScreenBox menu = ShopMenu(145.0f, 7);
        const PortScreenBox help = HelpBox(lines);
        const float shift = Shift(menu, help, SCREEN_HEIGHT);
        CHECK(shift > 0.0f);
        CHECK(shift == floorf(shift));
        CHECK(menu.top + shift >= help.bottom);
        CHECK(menu.top + shift < help.bottom + 1.0f);
        CHECK(menu.bottom + shift <= SCREEN_HEIGHT);
    }
    // One more line of help moves the menu by that line
    CHECK(Shift(ShopMenu(145.0f, 7), HelpBox(6), SCREEN_HEIGHT) == 11.0f);
    CHECK(Shift(ShopMenu(145.0f, 7), HelpBox(7), SCREEN_HEIGHT) == 22.0f);
}

static void TestTheLastRowStaysOnTheScreen()
{
    for (int rows = 1; rows <= 12; rows++) {
        for (int lines = 1; lines <= 16; lines++) {
            const PortScreenBox menu = ShopMenu(145.0f, rows);
            const float shift = Shift(menu, HelpBox(lines), SCREEN_HEIGHT);
            CHECK(shift >= 0.0f);
            CHECK(shift == floorf(shift));
            CHECK(menu.bottom + shift <= SCREEN_HEIGHT);
        }
    }
    // A menu that already leaves the screen does not move, up or down
    CHECK(Shift(Box(54.0f, 70.0f, 157.0f, 240.5f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
    CHECK(Shift(Box(54.0f, 70.0f, 157.0f, 300.0f), HelpBox(6), SCREEN_HEIGHT) == 0.0f);
}

static bool Overlap(const PortScreenBox &a, const PortScreenBox &b)
{
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

// A price box of one row above a list of goods, both open at the shops' places.
static void TestPriceBoxAndList(float listY, int rows)
{
    const PortScreenBox pair[2] = {ShopMenu(95.0f, 1), ShopMenu(listY, rows)};
    const PortScreenBox swapped[2] = {pair[1], pair[0]};
    const float room = SCREEN_HEIGHT - pair[1].bottom;
    float before = 0.0f;
    for (int lines = 1; lines <= 8; lines++) {
        const PortScreenBox help = HelpBox(lines);
        const float shift = PortMenusHelpShift(pair, 2, help, SCREEN_HEIGHT);
        CHECK(shift == floorf(shift));
        CHECK(shift >= before);
        CHECK(shift == PortMenusHelpShift(swapped, 2, help, SCREEN_HEIGHT));
        CHECK(pair[1].bottom + shift <= SCREEN_HEIGHT);
        // Two lines and less leave both menus where the shop put them
        CHECK(lines > 2 || shift == 0.0f);
        // The help text covers a menu only when the list has reached the end of the screen
        CHECK(pair[0].top + shift >= help.bottom || shift == floorf(room));
        CHECK(pair[1].top + shift >= help.bottom);
        before = shift;
    }
}

static void TestMenusMoveTogether()
{
    for (int rows = 1; rows <= 12; rows++) {
        TestPriceBoxAndList(145.0f, rows);
        if (rows <= 10)
            TestPriceBoxAndList(165.0f, rows);
    }
    const PortScreenBox pair[2] = {ShopMenu(95.0f, 1), ShopMenu(145.0f, 7)};
    CHECK(PortMenusHelpShift(pair, 2, HelpBox(3), SCREEN_HEIGHT) == 6.0f);
    CHECK(PortMenusHelpShift(pair, 2, HelpBox(4), SCREEN_HEIGHT) == 17.0f);
    CHECK(PortMenusHelpShift(pair, 2, HelpBox(8), SCREEN_HEIGHT) == 59.0f);
    // A menu beside the box goes along with the one below it
    const PortScreenBox beside[2] = {ShopMenu(95.0f, 1), Box(200.0f, 40.0f, 300.0f, 120.0f)};
    CHECK(!Overlap(beside[1], HelpBox(4)));
    CHECK(PortMenusHelpShift(beside, 2, HelpBox(4), SCREEN_HEIGHT) == 17.0f);
    // A menu above the box is not pushed into it, but passes below it as well
    const PortScreenBox low = Box(14.0f, 60.0f, 119.0f, 90.0f);
    const PortScreenBox around[2] = {Box(20.0f, 30.0f, 90.0f, 55.0f), Box(20.0f, 80.0f, 90.0f, 110.0f)};
    const float shift = PortMenusHelpShift(around, 2, low, SCREEN_HEIGHT);
    CHECK(shift == 60.0f);
    // No menus, no shift
    CHECK(PortMenusHelpShift(pair, 0, HelpBox(8), SCREEN_HEIGHT) == 0.0f);
}

static void TestWhenTheHelpTextIsDrawn()
{
    CHECK(PortHelpBoxDrawn(false, false, false, false));
    CHECK(PortHelpBoxDrawn(false, false, true, false));
    CHECK(PortHelpBoxDrawn(false, true, false, false));
    CHECK(!PortHelpBoxDrawn(false, true, true, false));
    CHECK(!PortHelpBoxDrawn(false, false, false, true));
    // A statistic's bar shows beside other messages, but never in widescreen
    CHECK(PortHelpBoxDrawn(true, false, false, false));
    CHECK(PortHelpBoxDrawn(true, false, false, true));
    CHECK(!PortHelpBoxDrawn(true, true, false, false));
}

int main()
{
    TestMenusThatKeepTheirPlace();
    TestMenusMoveBelowTheBox();
    TestTheLastRowStaysOnTheScreen();
    TestMenusMoveTogether();
    TestWhenTheHelpTextIsDrawn();
    return failures ? 1 : 0;
}
