// Host unit tests verifying hoisted vehicle AI math, early-outs, and wheel-particle skip rules.
#include <math.h>
#include <stdio.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

bool StockCarAhead(float matXY, float matYY, float dx, float dy, float &outX, float &outY)
{
    float len = sqrtf(matXY * matXY + matYY * matYY);
    if (len != 0.0f) {
        outX = matXY / len;
        outY = matYY / len;
    } else {
        outX = 1.0f;
        outY = matYY;
    }
    return (dx * outX + dy * outY) >= 0.0f;
}

bool FastCarAhead(float matXY, float matYY, float dx, float dy, float &outX, float &outY)
{
    const float lenSq = matXY * matXY + matYY * matYY;
    if (lenSq != 0.0f) {
        if (dx * matXY + dy * matYY < 0.0f)
            return false;
        const float invLen = 1.0f / sqrtf(lenSq);
        outX = matXY * invLen;
        outY = matYY * invLen;
        return true;
    }
    outX = 1.0f;
    outY = matYY;
    return dx >= 0.0f;
}

bool CanSkipRollingDefaultWheel(bool dryWeather, int wheelState, int surfaceType, bool bloody, bool moreSkid,
                                bool forceWater, bool alwaysSkid, bool burst, bool surfaceSpecial)
{
    return dryWeather && !forceWater && !alwaysSkid && !surfaceSpecial && wheelState == 0 && surfaceType == 0 &&
           !bloody && !moreSkid && !burst;
}

void TestSlowCarAheadParity()
{
    const float mats[][2] = {{0.0f, 1.0f}, {0.6f, 0.8f}, {-0.7f, -0.3f}, {0.0f, 0.0f}, {2.0f, -1.5f}};
    const float deltas[][2] = {{1.0f, 5.0f}, {-3.0f, -2.0f}, {0.0f, 0.0f}, {-0.01f, 0.0f}, {10.0f, -4.0f}};
    for (int m = 0; m < 5; m++) {
        for (int d = 0; d < 5; d++) {
            float sx = 0.0f, sy = 0.0f, fx = 0.0f, fy = 0.0f;
            const bool stock = StockCarAhead(mats[m][0], mats[m][1], deltas[d][0], deltas[d][1], sx, sy);
            const bool fast = FastCarAhead(mats[m][0], mats[m][1], deltas[d][0], deltas[d][1], fx, fy);
            CHECK(stock == fast);
            if (stock) {
                CHECK(fabsf(sx - fx) < 1e-6f);
                CHECK(fabsf(sy - fy) < 1e-6f);
            }
        }
    }
}

void TestDistanceAndCadenceRules()
{
    // Squared speed thresholds match magnitude thresholds for positive non-negative speeds.
    const float speeds[4] = {0.0f, 0.299f, 0.301f, 0.45f};
    for (int i = 0; i < 4; i++) {
        const float s = speeds[i];
        CHECK((s > 0.3f) == (s * s > 0.3f * 0.3f));
        CHECK((s > 0.4f) == (s * s > 0.4f * 0.4f));
    }

    // Old-model simple car cadence switches from every 4 frames to every 8 beyond 45 m.
    int hitsNear = 0, hitsFar = 0;
    for (unsigned frame = 0; frame < 64; frame++) {
        if (((frame + 5u) & 3u) == 0u)
            hitsNear++;
        if (((frame + 5u) & 7u) == 0u)
            hitsFar++;
    }
    CHECK(hitsNear == 16 && hitsFar == 8);

    // Wheel-particle skip fires only for neutral dry rolling wheels.
    CHECK(CanSkipRollingDefaultWheel(true, 0, 0, false, false, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(false, 0, 0, false, false, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 1, 0, false, false, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 2, false, false, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, true, false, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, false, true, false, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, false, false, true, false, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, false, false, false, true, false, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, false, false, false, false, true, false));
    CHECK(!CanSkipRollingDefaultWheel(true, 0, 0, false, false, false, false, false, true));
}

}  // namespace

int main()
{
    TestSlowCarAheadParity();
    TestDistanceAndCadenceRules();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("car ai fast: all checks passed\n");
    return 0;
}
