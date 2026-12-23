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

// Return how many pixels a script's menu moves down to stay clear of the help box.
// - menu runs from the top of its title to the end of its last row
// - a menu beside, above, or already below the box keeps its place
// - the last row never leaves the screen for it
// - whole pixels keep the rows on the pixels they had
inline float PortMenuHelpShift(const PortScreenBox &menu, const PortScreenBox &help, float screenHeight)
{
    if (menu.left >= help.right || menu.right <= help.left || menu.top >= help.bottom || menu.bottom <= help.top)
        return 0.0f;
    const float shift = ceilf(help.bottom - menu.top);
    const float room = floorf(screenHeight - menu.bottom);
    if (room <= 0.0f)
        return 0.0f;
    return shift < room ? shift : room;
}

#endif
