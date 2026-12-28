#include "water_tuning_3ds.h"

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

static void CheckDetailedWaterDist()
{
    // Verify detailed water radius is 24m and an even multiple of 2m stride.
    CHECK(PORT_3DS_DETAILED_WATER_DIST == 24);
    CHECK((PORT_3DS_DETAILED_WATER_DIST % 2) == 0);
    CHECK(((PORT_3DS_DETAILED_WATER_DIST / 2) % 2) == 0);
}

static void CheckSingleLayerAlphaMatchesTwoPass()
{
    const double tolerance = 2.0 / 255.0;
    for (int a = 0; a <= 255; a++) {
        int alphaSecond = (int)(a * 0.5f);
        int rawAlpha = (alphaSecond << 8) / (256 - alphaSecond);
        int alphaMain = rawAlpha <= 255 ? rawAlpha : 255;

        double twoPassOpacity = 1.0 - (1.0 - alphaMain / 255.0) * (1.0 - alphaSecond / 255.0);
        int singleAlpha = Port3dsWaterSingleLayerAlpha((float)a);
        double singleOpacity = singleAlpha / 255.0;
        double diff = singleOpacity - twoPassOpacity;
        if (diff < 0.0)
            diff = -diff;

        CHECK(singleAlpha >= 0 && singleAlpha <= 255);
        CHECK(diff <= tolerance);
    }
}

static void CheckSingleLayerAlphaClamping()
{
    CHECK(Port3dsWaterSingleLayerAlpha(-100.0f) == 0);
    CHECK(Port3dsWaterSingleLayerAlpha(-0.1f) == 0);
    CHECK(Port3dsWaterSingleLayerAlpha(0.0f) == 0);
    CHECK(Port3dsWaterSingleLayerAlpha(0.4f) == 0);
    CHECK(Port3dsWaterSingleLayerAlpha(0.6f) == 1);
    CHECK(Port3dsWaterSingleLayerAlpha(127.5f) == 128);
    CHECK(Port3dsWaterSingleLayerAlpha(255.0f) == 255);
    CHECK(Port3dsWaterSingleLayerAlpha(255.4f) == 255);
    CHECK(Port3dsWaterSingleLayerAlpha(300.0f) == 255);
    CHECK(Port3dsWaterSingleLayerAlpha(1e9f) == 255);
    CHECK(Port3dsWaterSingleLayerAlpha(-1e9f) == 0);
}

static void CheckExteriorOceanGuard()
{
    const int areaMainMap = 0;
    CHECK(Port3dsWaterDrawsExteriorOcean(areaMainMap, areaMainMap) == true);
    CHECK(Port3dsWaterDrawsExteriorOcean(3, 3) == true);
    CHECK(Port3dsWaterDrawsExteriorOcean(5, areaMainMap) == false);
    CHECK(Port3dsWaterDrawsExteriorOcean(1, areaMainMap) == false);
}

static void CheckDualLayerWaterUvOffsetAndCombiner()
{
    CHECK(Port3dsWaterDualLayerBlendConst() == 0x80808080u);
    CHECK(Port3dsWaterShouldRenderSunReflection(true) == true);
    CHECK(Port3dsWaterShouldRenderSunReflection(false) == false);

    // Verify camera-relative TU2 UV matches world-space second ripple UV modulo 1.0.
    const float scale = 1.0f / 25.0f;
    const float camXs[4] = {-2456.75f, 0.0f, 123.4f, 2987.25f};
    const float camYs[4] = {1842.5f, -0.25f, -512.8f, 999.1f};
    const float shiftUs[4] = {0.0f, 0.148f, 0.5f, 0.996f};
    const float shiftVs[4] = {0.0f, -0.37f, 0.25f, 0.88f};
    for (int i = 0; i < 4; i++) {
        float offU = 0.0f;
        float offV = 0.0f;
        Port3dsWaterSecondLayerUvOffset(camXs[i], camYs[i], scale, shiftUs[i], shiftVs[i], &offU, &offV);
        CHECK(offU >= 0.0f && offU < 1.0f);
        CHECK(offV >= 0.0f && offV < 1.0f);

        const float relX = 17.5f;
        const float relY = -11.25f;
        const float tu2U = relX * scale + offU;
        const float tu2V = relY * scale + offV;
        const float expectedU = (camXs[i] + relX) * scale + shiftUs[i];
        const float expectedV = (camYs[i] + relY) * scale + shiftVs[i];
        float diffU = fabsf((tu2U - floorf(tu2U)) - (expectedU - floorf(expectedU)));
        if (diffU > 0.5f)
            diffU = 1.0f - diffU;
        float diffV = fabsf((tu2V - floorf(tu2V)) - (expectedV - floorf(expectedV)));
        if (diffV > 0.5f)
            diffV = 1.0f - diffV;
        CHECK(diffU < 1e-4f);
        CHECK(diffV < 1e-4f);
    }
}

static void CheckSparkleAndSkyTint()
{
    CHECK(Port3dsWaterSparkleColor(255.0f, 240.0f, 200.0f, 80.0f, 140.0f, 220.0f, -0.2f) == 0u);
    CHECK(Port3dsWaterSparkleColor(255.0f, 240.0f, 200.0f, 80.0f, 140.0f, 220.0f, -0.05f) == 0u);

    const uint32_t noon = Port3dsWaterSparkleColor(255.0f, 250.0f, 235.0f, 80.0f, 140.0f, 220.0f, 0.85f);
    CHECK((noon >> 24) == 0xffu);
    const uint32_t nr = noon & 0xffu;
    const uint32_t ng = (noon >> 8) & 0xffu;
    const uint32_t nb = (noon >> 16) & 0xffu;
    CHECK(nr > 20u && ng > 20u && nb > nr && nb < 60u);

    const uint32_t sunset = Port3dsWaterSparkleColor(255.0f, 160.0f, 80.0f, 200.0f, 110.0f, 70.0f, 0.15f);
    const uint32_t sr = sunset & 0xffu;
    const uint32_t sg = (sunset >> 8) & 0xffu;
    const uint32_t sb = (sunset >> 16) & 0xffu;
    CHECK(sr > sg && sg > sb && sb > 0u);

    uint8_t r = 0, g = 0, b = 0;
    Port3dsWaterModulateVertexColor(48.0f, 96.0f, 98.0f, 60.0f, 120.0f, 220.0f, 0.85f, false, &r, &g, &b);
    CHECK(r == 48 && g == 96 && b == 98);

    Port3dsWaterModulateVertexColor(48.0f, 96.0f, 98.0f, 60.0f, 120.0f, 220.0f, 0.85f, true, &r, &g, &b);
    CHECK(b > 98 && r <= 48);
    const float baseLuma = 0.299f * 48.0f + 0.587f * 96.0f + 0.114f * 98.0f;
    const float noonLuma = 0.299f * r + 0.587f * g + 0.114f * b;
    CHECK(fabsf(noonLuma - baseLuma) < 2.0f);

    Port3dsWaterModulateVertexColor(48.0f, 82.0f, 92.0f, 220.0f, 125.0f, 75.0f, 0.15f, true, &r, &g, &b);
    CHECK(r > 48 && b < 92);

    Port3dsWaterModulateVertexColor(0.0f, 0.0f, 0.0f, 255.0f, 255.0f, 255.0f, 0.85f, true, &r, &g, &b);
    CHECK(r == 0 && g == 0 && b == 0);
}

int main()
{
    CheckDetailedWaterDist();
    CheckSingleLayerAlphaMatchesTwoPass();
    CheckSingleLayerAlphaClamping();
    CheckExteriorOceanGuard();
    CheckDualLayerWaterUvOffsetAndCombiner();
    CheckSparkleAndSkyTint();
    if (failures)
        return 1;
    printf("water tuning 3ds ok\n");
    return 0;
}
