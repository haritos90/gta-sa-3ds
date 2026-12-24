#ifndef GTASA_3DS_MENU_PLACE_H
#define GTASA_3DS_MENU_PLACE_H

#include <math.h>

// A rectangle on the screen in its logical pixels, y down.
struct PortScreenBox {
    float left;
    float top;
    float right;
    float bottom;
};

// Return true while the help text is really drawn, so that a menu has to stay clear of it.
// - a statistic's bar is left out in widescreen, and nothing else hides it
// - a help text gives way to an odd job or garage message, and does not appear in widescreen
inline bool PortHelpBoxDrawn(bool statistic, bool wideScreen, bool appearing, bool otherMessage)
{
    if (statistic)
        return !wideScreen;
    return !otherMessage && !(wideScreen && appearing);
}

// Return how many pixels the scripts' menus move down together to stay clear of the help box.
// - a menu runs from the top of its title to the end of its last row
// - one shift for all keeps the distance that the scripts gave them
// - menus that are beside, above, or already below the box keep their place
// - the last row never leaves the screen, so a very long text covers the top of the upper menu
// - whole pixels keep the rows on the pixels they had
inline float PortMenusHelpShift(const PortScreenBox *menus, int count, const PortScreenBox &help, float screenHeight)
{
    float shift = 0.0f;
    float bottom = 0.0f;
    // A menu above the box can be moved into it by another, so look again after each move
    for (bool moved = true; moved;) {
        moved = false;
        for (int i = 0; i < count; i++) {
            const PortScreenBox &menu = menus[i];
            const float clear = ceilf(help.bottom - menu.top);
            if (menu.bottom > bottom)
                bottom = menu.bottom;
            if (menu.left < help.right && menu.right > help.left && menu.bottom + shift > help.top && clear > shift) {
                shift = clear;
                moved = true;
            }
        }
    }
    const float room = floorf(screenHeight - bottom);
    if (room <= 0.0f)
        return 0.0f;
    return shift < room ? shift : room;
}

#endif
