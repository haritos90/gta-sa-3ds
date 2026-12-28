// Host unit test verifying integer-bound pruning in path node lookup never drops a valid candidate.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

namespace {

const float COORS_SCALE = 8.0f;
const float INV_COORS_SCALE = 1.0f / COORS_SCALE;
const float DIST_SCALE = 0.3f;

int failures;
uint32_t rngState = 0x13579bdfu;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

uint32_t NextRand()
{
    rngState = rngState * 1664525u + 1013904223u;
    return rngState;
}

float RandRange(float lo, float hi)
{
    const float t = (float)(NextRand() & 0x00ffffffu) / (float)0x01000000u;
    return lo + (hi - lo) * t;
}

bool StockRejects(int16_t nodeX, int16_t nodeY, float searchX, float searchY, float maxManhattan)
{
    const float dx = fabsf(nodeX * INV_COORS_SCALE - searchX);
    if (dx >= maxManhattan)
        return true;
    const float dy = fabsf(nodeY * INV_COORS_SCALE - searchY);
    return (dx + dy) >= maxManhattan;
}

bool IntPruneRejects(int16_t nodeX, int16_t nodeY, int32_t qX, int32_t qY, int32_t maxIntXY)
{
    int32_t idx = (int32_t)nodeX - qX;
    if (idx < 0)
        idx = -idx;
    if (idx >= maxIntXY)
        return true;
    int32_t idy = (int32_t)nodeY - qY;
    if (idy < 0)
        idy = -idy;
    return (idx + idy) >= maxIntXY;
}

}  // namespace

int main()
{
    int pruned = 0;
    int accepted = 0;
    for (int trial = 0; trial < 200; trial++) {
        const float searchX = RandRange(-3000.0f, 3000.0f);
        const float searchY = RandRange(-3000.0f, 3000.0f);
        const float closestDist = RandRange(0.05f, 150.0f);
        const float maxManhattan = closestDist * (1.0f / DIST_SCALE);
        const int32_t qX = (int32_t)floorf(searchX * COORS_SCALE + 0.5f);
        const int32_t qY = (int32_t)floorf(searchY * COORS_SCALE + 0.5f);
        const int32_t maxIntXY = (int32_t)ceilf(maxManhattan * COORS_SCALE) + 2;

        for (int n = 0; n < 500; n++) {
            // Mix near-boundary and distant node coordinates to stress rounding edges.
            int16_t nx = (n < 250) ? (int16_t)(qX + (int32_t)(NextRand() % 2049u) - 1024)
                                   : (int16_t)((int32_t)(NextRand() % 65536u) - 32768);
            int16_t ny = (n < 250) ? (int16_t)(qY + (int32_t)(NextRand() % 2049u) - 1024)
                                   : (int16_t)((int32_t)(NextRand() % 65536u) - 32768);
            const bool stockRej = StockRejects(nx, ny, searchX, searchY, maxManhattan);
            const bool intRej = IntPruneRejects(nx, ny, qX, qY, maxIntXY);
            if (intRej) {
                pruned++;
                CHECK(stockRej);
            } else {
                accepted++;
            }
        }
    }
    CHECK(pruned > 0 && accepted > 0);
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("pathfind int prune: all checks passed (pruned=%d accepted=%d)\n", pruned, accepted);
    return 0;
}
