#include "heat_haze_3ds.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

int failures;

void Check(bool ok, const char *what, int line)
{
    if (!ok) {
        fprintf(stderr, "FAIL line %d: %s\n", line, what);
        failures++;
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

enum {
    SCREEN_WIDTH = 400,
    SCREEN_HEIGHT = 240,
    PATCH_WIDTH = 31,
    PATCH_HEIGHT = 26,
    PC_PATCHES = 180,
    ROUNDS = 50,
};

unsigned char covered[SCREEN_HEIGHT][SCREEN_WIDTH];
unsigned int seed = 1;

int Random(int limit)
{
    seed = seed * 1103515245u + 12345u;
    return (int)((seed >> 16) % (unsigned int)limit);
}

struct Coverage {
    // Shares of the area reached by a patch, screens filled, and patches drawn.
    float covered, screens, drawn;
};

// Average over many random placements of what the patches fill and cover inside an area.
Coverage Measure(int patches, float minX, float minY, float maxX, float maxY, float limit)
{
    Coverage result = {0.0f, 0.0f, 0.0f};
    for (int round = 0; round < ROUNDS; round++) {
        memset(covered, 0, sizeof(covered));
        PortHeatHazeArea area = {minX, minY, maxX, maxY, limit * SCREEN_WIDTH * SCREEN_HEIGHT};
        for (int i = 0; i < patches; i++) {
            PortHeatHazePatch patch = {(float)Random(SCREEN_WIDTH - PATCH_WIDTH), (float)Random(SCREEN_HEIGHT - PATCH_HEIGHT),
                                       PATCH_WIDTH, PATCH_HEIGHT, 0.0f, 0.0f, 29.0f, 25.0f};
            if (!PortHeatHazeTake(&patch, &area))
                continue;
            result.drawn += 1.0f;
            result.screens += patch.width * patch.height / (SCREEN_WIDTH * SCREEN_HEIGHT);
            for (int y = (int)patch.y; y < (int)(patch.y + patch.height); y++)
                for (int x = (int)patch.x; x < (int)(patch.x + patch.width); x++)
                    covered[y][x] = 1;
        }
        int count = 0;
        for (int y = (int)minY; y < (int)maxY; y++)
            for (int x = (int)minX; x < (int)maxX; x++)
                count += covered[y][x];
        result.covered += count / ((maxX - minX) * (maxY - minY));
    }
    result.covered /= ROUNDS;
    result.screens /= ROUNDS;
    result.drawn /= ROUNDS;
    return result;
}

// The haze of hot weather covers half the screen for less than a screen of pixels.
void CheckWeather()
{
    const Coverage now = Measure(PORT_HEAT_HAZE_WEATHER_PATCHES, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 1000.0f);
    const Coverage pc = Measure(PC_PATCHES, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 1000.0f);
    printf("weather: %d patches cover %.0f%% for %.2f screens, PC's %d cover %.0f%% for %.2f\n",
           PORT_HEAT_HAZE_WEATHER_PATCHES, now.covered * 100, now.screens, PC_PATCHES, pc.covered * 100, pc.screens);
    CHECK(now.covered >= 0.5f);
    CHECK(now.screens <= 0.8f);
    CHECK(now.drawn == PORT_HEAT_HAZE_WEATHER_PATCHES);
}

// Behind a small fire the patches cover as much as on PC, and pay only for pixels inside its area.
void CheckMask()
{
    const float limit = PORT_HEAT_HAZE_MASK_SCREENS;
    const Coverage fire = Measure(PC_PATCHES, 150, 60, 250, 160, limit);
    printf("fire of 100x100 pixels: %.0f%% covered for %.2f screens by %.1f patches\n", fire.covered * 100, fire.screens,
           fire.drawn);
    CHECK(fire.covered >= 0.78f);
    CHECK(fire.screens <= 0.2f);
    const Coverage wall = Measure(PC_PATCHES, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, limit);
    printf("fire over the whole screen: %.0f%% covered for %.2f screens\n", wall.covered * 100, wall.screens);
    CHECK(wall.screens <= limit && wall.screens > limit * 0.95f);
}

void CheckCut()
{
    // A patch cut at its left and lower edge shows the matching part of the picture at the same scale.
    PortHeatHazeArea area = {110.0f, 0.0f, 400.0f, 60.0f, 10000.0f};
    PortHeatHazePatch patch = {100.0f, 50.0f, 40.0f, 20.0f, 200.0f, 100.0f, 20.0f, 10.0f};
    CHECK(PortHeatHazeTake(&patch, &area));
    CHECK(patch.x == 110.0f && patch.width == 30.0f && patch.scanX == 205.0f && patch.scanWidth == 15.0f);
    CHECK(patch.y == 50.0f && patch.height == 10.0f && patch.scanY == 100.0f && patch.scanHeight == 5.0f);
    CHECK(area.pixelsLeft == 9700.0f);
    // A patch that only touches the area is left out.
    PortHeatHazePatch outside = {70.0f, 0.0f, 40.0f, 20.0f, 0.0f, 0.0f, 20.0f, 10.0f};
    CHECK(!PortHeatHazeTake(&outside, &area) && area.pixelsLeft == 9700.0f);
    // A patch that no longer fits ends the drawing for smaller ones as well.
    PortHeatHazePatch large = {200.0f, 0.0f, 200.0f, 60.0f, 0.0f, 0.0f, 20.0f, 10.0f};
    PortHeatHazePatch small = {200.0f, 0.0f, 2.0f, 2.0f, 0.0f, 0.0f, 2.0f, 2.0f};
    CHECK(!PortHeatHazeTake(&large, &area));
    CHECK(!PortHeatHazeTake(&small, &area));
}

// A patch crosses the console's 240 lines in the time that PC's crosses 480.
void CheckSpeed()
{
    const float timeStep = 50.0f / 30.0f;
    const float seconds = SCREEN_HEIGHT / PortHeatHazeRise(15, SCREEN_HEIGHT, timeStep) / 30.0f;
    const float pcSeconds = 480.0f / PortHeatHazeRise(15, 480, timeStep) / 30.0f;
    printf("a patch of mean speed crosses the screen in %.2f s, on PC in %.2f s\n", seconds, pcSeconds);
    CHECK(fabsf(seconds - 1.28f) < 0.01f);
    CHECK(fabsf(pcSeconds - 1.28f) < 0.01f);
}

} // namespace

int main()
{
    CheckWeather();
    CheckMask();
    CheckCut();
    CheckSpeed();
    if (failures)
        return 1;
    printf("heat_haze_3ds: ok\n");
    return 0;
}
