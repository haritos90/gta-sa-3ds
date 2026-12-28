#include "ped_shading_3ds.h"
#include "vfx_settings_3ds.h"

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

static bool Near(float a, float b, float eps)
{
    return fabsf(a - b) <= eps;
}

static void CheckMatteBlackAndSkinMidday()
{
    const float matWhite[3] = {1.0f, 1.0f, 1.0f};
    const float ambient[3] = {0.45f, 0.45f, 0.48f};
    const float dirs[1][3] = {{0.55f, 0.52f, 0.48f}};
    const float ndlLit[1] = {1.0f};
    const float ndlShade[1] = {0.0f};

    const float darkCloth[3] = {0.08f, 0.08f, 0.09f};
    float out[3];
    PortPedEvaluateMatteShading(darkCloth, matWhite, ambient, 1.0f, dirs, ndlLit, 1, 1.0f, true, 0, out);
    CHECK(out[0] >= 0.075f && out[0] <= 0.095f);
    CHECK(out[1] >= 0.075f && out[1] <= 0.095f);
    CHECK(out[2] >= 0.080f && out[2] <= 0.100f);

    PortPedEvaluateMatteShading(darkCloth, matWhite, ambient, 1.0f, dirs, ndlShade, 1, 1.0f, true, 0, out);
    CHECK(out[0] < 0.05f && out[1] < 0.05f && out[2] < 0.055f);

    const float skin[3] = {0.42f, 0.28f, 0.20f};
    PortPedEvaluateMatteShading(skin, matWhite, ambient, 1.0f, dirs, ndlLit, 1, 1.0f, true, 0, out);
    CHECK(out[0] > out[1] && out[1] > out[2]);
    CHECK(Near(out[0] / out[1], skin[0] / skin[1], 0.05f));
    CHECK(Near(out[0] / out[2], skin[0] / skin[2], 0.08f));

    PortPedEvaluateMatteShading(skin, matWhite, ambient, 1.0f, dirs, ndlShade, 1, 1.0f, true, 0, out);
    CHECK(out[0] > out[1] && out[1] > out[2]);
    CHECK(Near(out[0] / out[1], skin[0] / skin[1], 0.05f));
}

static void CheckNightAndDynamicLightIsolation()
{
    const float matWhite[3] = {1.0f, 1.0f, 1.0f};
    const float nightAmbient[3] = {0.12f, 0.13f, 0.18f};
    const float headlightOnly[1][3] = {{1.0f, 0.92f, 0.70f}};
    float emission[3];

    PortPedComputeEmission(nightAmbient, 1.0f, matWhite, false, headlightOnly[0], emission);
    CHECK(Near(emission[0], 0.12f, 1e-6f));
    CHECK(Near(emission[1], 0.13f, 1e-6f));
    CHECK(Near(emission[2], 0.18f, 1e-6f));

    // When a headlight precedes the sun light, emission reads only sunIndex.
    const float dirs[2][3] = {
        {1.0f, 0.92f, 0.70f},
        {0.50f, 0.50f, 0.50f},
    };
    const float ndlZero[2] = {0.0f, 0.0f};
    const float whiteTex[3] = {1.0f, 1.0f, 1.0f};
    float outWithSun[3];
    float outWithWrongIdx[3];
    PortPedEvaluateMatteShading(whiteTex, matWhite, nightAmbient, 1.0f, dirs, ndlZero, 2, 1.0f, true, 1, outWithSun);
    PortPedEvaluateMatteShading(whiteTex, matWhite, nightAmbient, 1.0f, dirs, ndlZero, 2, 1.0f, true, -1, outWithWrongIdx);
    CHECK(Near(outWithWrongIdx[0], 0.12f, 1e-6f));
    CHECK(Near(outWithSun[0], 0.12f + 0.50f * 0.78f * 0.04f, 1e-5f));
    CHECK(Near(outWithSun[2], 0.18f + 0.50f * 1.00f * 0.04f, 1e-5f));
}

static void CheckVehicleSpecularTint()
{
    float r = 0.0f, g = 0.0f, b = 0.0f;
    PortVehicleSpecularTint(1.0f, 1.0f, 1.0f, &r, &g, &b);
    CHECK(Near(r, 0.50f, 1e-5f) && Near(g, 0.50f, 1e-5f) && Near(b, 0.50f, 1e-5f));

    PortVehicleSpecularTint(1.0f, 0.35f, 0.08f, &r, &g, &b);
    CHECK(r > g && g > b);
    CHECK(r < 0.45f && b > 0.10f);
    CHECK(r / b < 4.0f);

    PortVehicleSpecularTint(0.0f, 0.0f, 0.0f, &r, &g, &b);
    CHECK(r == 0.0f && g == 0.0f && b == 0.0f);

    PortVehicleSpecularTint(2.0f, 2.0f, 2.0f, &r, &g, &b);
    CHECK(r <= 0.55f && g <= 0.55f && b <= 0.55f);
}

int main()
{
    CheckMatteBlackAndSkinMidday();
    CheckNightAndDynamicLightIsolation();
    CheckVehicleSpecularTint();
    if (failures)
        return 1;
    printf("ped shading 3ds ok\n");
    return 0;
}
