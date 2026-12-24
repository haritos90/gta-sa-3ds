#ifndef GTASA_3DS_COUNTER_ROWS_H
#define GTASA_3DS_COUNTER_ROWS_H

#include <math.h>

// Return the top of a mission counter's row on the screen, spacing being the rows' distance in pixels.
// - the distance is rounded up to whole pixels, so every row lands on the pixel grid alike
// - letters and bars with their black edges then stay clear of the next row
inline float PortCounterRowY(float firstRow, float spacing, int row)
{
    return firstRow + ceilf(spacing) * (float)row;
}

#endif
