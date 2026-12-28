#include "ped_shading_3ds.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static bool Near(float a, float b, float eps)
{
    return fabsf(a - b) <= eps;
}

static const int MAX_DIRS = 2;
static const int MAX_LOCALS = 2;
static const int TOTAL_SLOTS = MAX_DIRS + MAX_LOCALS;

struct FakeLight {
    bool enabled;
    bool distAttn;
    float position[4];
    float ambient[3];
    float diffuse[3];
    float specular0[3];
};

static void InitFakeLights(FakeLight lights[TOTAL_SLOTS])
{
    // Match citro3d C3D_LightInit defaults: disabled slots start with white colours.
    memset(lights, 0, sizeof(FakeLight) * TOTAL_SLOTS);
    for (int i = 0; i < TOTAL_SLOTS; i++) {
        for (int c = 0; c < 3; c++) {
            lights[i].ambient[c] = 1.0f;
            lights[i].diffuse[c] = 1.0f;
            lights[i].specular0[c] = 1.0f;
        }
    }
}

static void ApplyPlannedLights(FakeLight lights[TOTAL_SLOTS], int dirCount, const float dirColors[][3], int localCount,
                               const float localColors[][3])
{
    PortPedLightSlot slots[TOTAL_SLOTS];
    PortPedPlanLightSlots(MAX_DIRS, MAX_LOCALS, dirCount, localCount, slots);
    for (int s = 0; s < TOTAL_SLOTS; s++) {
        const PortPedLightSlot &slot = slots[s];
        if (!slot.enabled) {
            lights[s].enabled = false;
            continue;
        }
        lights[s].enabled = true;
        if (slot.clearZero) {
            lights[s].position[0] = 0.0f;
            lights[s].position[1] = 0.0f;
            lights[s].position[2] = 1.0f;
            lights[s].position[3] = 0.0f;
            lights[s].distAttn = false;
            memset(lights[s].ambient, 0, sizeof(lights[s].ambient));
            memset(lights[s].diffuse, 0, sizeof(lights[s].diffuse));
            memset(lights[s].specular0, 0, sizeof(lights[s].specular0));
            continue;
        }
        const float *src = slot.isLocal ? localColors[slot.sourceIndex] : dirColors[slot.sourceIndex];
        lights[s].position[0] = 0.0f;
        lights[s].position[1] = 0.0f;
        lights[s].position[2] = -1.0f;
        lights[s].position[3] = slot.isLocal ? 1.0f : 0.0f;
        lights[s].distAttn = slot.isLocal;
        memset(lights[s].ambient, 0, sizeof(lights[s].ambient));
        memcpy(lights[s].diffuse, src, sizeof(lights[s].diffuse));
        memset(lights[s].specular0, 0, sizeof(lights[s].specular0));
    }
}

// Mirror C3Di_LightEnvUpdate and PICA200 fragment lighting:
// numLights=0 and permutation=0 still evaluate hardware slot zero.
static void EvaluateHardwareLights(const FakeLight lights[TOTAL_SLOTS], const float ambient[3], float outRgb[3])
{
    int enabledCount = 0;
    int permutation[TOTAL_SLOTS] = {0, 0, 0, 0};
    for (int i = 0; i < TOTAL_SLOTS; i++) {
        if (lights[i].enabled) {
            permutation[enabledCount] = i;
            enabledCount++;
        }
    }
    const int numLightsReg = enabledCount > 0 ? enabledCount - 1 : 0;
    const int evaluatedCount = numLightsReg + 1;
    outRgb[0] = ambient[0];
    outRgb[1] = ambient[1];
    outRgb[2] = ambient[2];
    for (int k = 0; k < evaluatedCount; k++) {
        const FakeLight &light = lights[permutation[k]];
        for (int c = 0; c < 3; c++)
            outRgb[c] += light.ambient[c] + light.diffuse[c] + light.specular0[c];
    }
    for (int c = 0; c < 3; c++)
        outRgb[c] = PortPedClamp01(outRgb[c]);
}

int main()
{
    const float ambient[3] = {0.12f, 0.13f, 0.18f};
    const float oneDir[1][3] = {{0.85f, 0.25f, 0.10f}};
    const float oneLocal[1][3] = {{0.20f, 0.50f, 0.70f}};
    const float twoDirs[3][3] = {{0.30f, 0.20f, 0.10f}, {0.10f, 0.20f, 0.30f}, {0.40f, 0.40f, 0.40f}};
    const float threeLocals[3][3] = {{0.10f, 0.10f, 0.10f}, {0.20f, 0.20f, 0.20f}, {0.30f, 0.30f, 0.30f}};
    FakeLight lights[TOTAL_SLOTS];
    float rgb[3];

    // First draw with zero lights must clear citro3d's default white slot zero.
    InitFakeLights(lights);
    ApplyPlannedLights(lights, 0, 0, 0, 0);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(Near(rgb[0], ambient[0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2], 1e-6f));

    // Draw a lit person occupying slot zero, then a person with no extra light.
    ApplyPlannedLights(lights, 1, oneDir, 0, 0);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(Near(rgb[0], ambient[0] + oneDir[0][0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1] + oneDir[0][1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2] + oneDir[0][2], 1e-6f));

    ApplyPlannedLights(lights, 0, 0, 0, 0);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(lights[0].enabled && !lights[0].distAttn);
    CHECK(!lights[1].enabled && !lights[2].enabled && !lights[3].enabled);
    CHECK(Near(rgb[0], ambient[0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2], 1e-6f));

    // A local-only draw must skip slot zero and evaluate only slot two.
    ApplyPlannedLights(lights, 0, 0, 1, oneLocal);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(!lights[0].enabled && !lights[1].enabled && lights[2].enabled && !lights[3].enabled);
    CHECK(Near(rgb[0], ambient[0] + oneLocal[0][0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1] + oneLocal[0][1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2] + oneLocal[0][2], 1e-6f));

    // A following directional draw re-populates slot zero and disables slot two.
    ApplyPlannedLights(lights, 1, oneDir, 0, 0);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(lights[0].enabled && !lights[1].enabled && !lights[2].enabled && !lights[3].enabled);
    CHECK(Near(rgb[0], ambient[0] + oneDir[0][0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1] + oneDir[0][1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2] + oneDir[0][2], 1e-6f));

    // Out-of-range counts clamp cleanly without leaking into the empty fallback.
    ApplyPlannedLights(lights, -2, 0, -1, 0);
    EvaluateHardwareLights(lights, ambient, rgb);
    CHECK(Near(rgb[0], ambient[0], 1e-6f));
    CHECK(Near(rgb[1], ambient[1], 1e-6f));
    CHECK(Near(rgb[2], ambient[2], 1e-6f));

    ApplyPlannedLights(lights, 3, twoDirs, 3, threeLocals);
    CHECK(lights[0].enabled && lights[1].enabled && lights[2].enabled && lights[3].enabled);
    CHECK(Near(lights[0].diffuse[0], twoDirs[0][0], 1e-6f));
    CHECK(Near(lights[1].diffuse[2], twoDirs[1][2], 1e-6f));
    CHECK(Near(lights[2].diffuse[0], threeLocals[0][0], 1e-6f));
    CHECK(Near(lights[3].diffuse[0], threeLocals[1][0], 1e-6f));

    if (failures)
        return 1;
    printf("ped light clear 3ds ok\n");
    return 0;
}
