#ifndef GTASA_3DS_HEAT_HAZE_H
#define GTASA_3DS_HEAT_HAZE_H

// Patches of the haze of hot weather, spread over the whole screen, where PC draws 180.
const int PORT_HEAT_HAZE_WEATHER_PATCHES = 90;

// Picture height in lines for which the rise speeds are given in pixels.
const int PORT_HEAT_HAZE_SPEED_LINES = 480;

// Fill limit in screens for the patches behind fires, exhausts and jets.
const float PORT_HEAT_HAZE_MASK_SCREENS = 0.5f;

// One patch in pixels: the rectangle drawn, and the slightly smaller one it shows.
struct PortHeatHazePatch {
    float x, y, width, height;
    float scanX, scanY, scanWidth, scanHeight;
};

// Rectangle in pixels that patches are cut to, and the pixels they may still fill in it.
struct PortHeatHazeArea {
    float minX, minY, maxX, maxY;
    float pixelsLeft;
};

// Cut one axis of a patch, and the part of the picture it shows by the same share.
static inline void PortHeatHazeCutAxis(float low, float high, float *start, float *size, float *scanStart,
                                       float *scanSize)
{
    float from = *start > low ? *start : low;
    float to = *start + *size < high ? *start + *size : high;
    float scale = *scanSize / *size;
    *scanStart += (from - *start) * scale;
    *start = from;
    *size = to > from ? to - from : 0.0f;
    *scanSize = *size * scale;
}

// Cut a patch to the area and take its pixels, or return false for a patch left out:
// - what is cut off would have been filled for nothing, since the mask hides it
// - the first patch that no longer fits ends the drawing
static inline bool PortHeatHazeTake(PortHeatHazePatch *patch, PortHeatHazeArea *area)
{
    if (patch->width <= 0.0f || patch->height <= 0.0f)
        return false;
    PortHeatHazeCutAxis(area->minX, area->maxX, &patch->x, &patch->width, &patch->scanX, &patch->scanWidth);
    PortHeatHazeCutAxis(area->minY, area->maxY, &patch->y, &patch->height, &patch->scanY, &patch->scanHeight);
    float pixels = patch->width * patch->height;
    if (pixels <= 0.0f)
        return false;
    if (pixels > area->pixelsLeft) {
        area->pixelsLeft = 0.0f;
        return false;
    }
    area->pixelsLeft -= pixels;
    return true;
}

// Pixels a patch rises in a frame, so that it crosses a picture of any height in the same time.
static inline float PortHeatHazeRise(int speed, int screenHeight, float timeStep)
{
    return speed * (timeStep * 0.5f) * screenHeight / PORT_HEAT_HAZE_SPEED_LINES;
}

#ifdef GTASA_3DS_TEST_HARNESS
// Draw this many patches at most in either haze, or the built-in numbers for -1.
void PortHeatHazeSetPatches(int patches);
#endif

#endif
