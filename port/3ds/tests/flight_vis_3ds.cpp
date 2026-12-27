// Host unit tests for flight IPL lookahead, sky hysteresis, and foliage fade curves.
#include "flight_vis_3ds.h"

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

static bool NearFloat(float actual, float expected, float eps)
{
    float diff = actual - expected;
    if (diff < 0.0f)
        diff = -diff;
    return diff <= eps;
}

static void CheckIplLoadBoxSymmetryAndClamping()
{
    PortIplLoadBox box;

    // Stationary vehicles collapse the IPL load box to the exact vehicle position.
    PortComputeIplLoadBox(100.0f, -250.0f, 0.0f, 0.0f, false, &box);
    CHECK(NearFloat(box.left, 100.0f, 1e-4f));
    CHECK(NearFloat(box.right, 100.0f, 1e-4f));
    CHECK(NearFloat(box.bottom, -250.0f, 1e-4f));
    CHECK(NearFloat(box.top, -250.0f, 1e-4f));

    PortComputeIplLoadBox(100.0f, -250.0f, 0.0f, 0.0f, true, &box);
    CHECK(NearFloat(box.left, 100.0f, 1e-4f));
    CHECK(NearFloat(box.right, 100.0f, 1e-4f));
    CHECK(NearFloat(box.bottom, -250.0f, 1e-4f));
    CHECK(NearFloat(box.top, -250.0f, 1e-4f));

    // Ground vehicles clamp symmetrically to 40 m in both positive and negative headings.
    PortIplLoadBox eastGround, westGround, northGround, southGround;
    PortComputeIplLoadBox(0.0f, 0.0f, 1.4f, 0.0f, false, &eastGround);
    PortComputeIplLoadBox(0.0f, 0.0f, -1.4f, 0.0f, false, &westGround);
    PortComputeIplLoadBox(0.0f, 0.0f, 0.0f, 1.4f, false, &northGround);
    PortComputeIplLoadBox(0.0f, 0.0f, 0.0f, -1.4f, false, &southGround);

    CHECK(NearFloat(eastGround.left, 0.0f, 1e-4f) && NearFloat(eastGround.right, 40.0f, 1e-4f));
    CHECK(NearFloat(westGround.left, -40.0f, 1e-4f) && NearFloat(westGround.right, 0.0f, 1e-4f));
    CHECK(NearFloat(northGround.bottom, 0.0f, 1e-4f) && NearFloat(northGround.top, 40.0f, 1e-4f));
    CHECK(NearFloat(southGround.bottom, -40.0f, 1e-4f) && NearFloat(southGround.top, 0.0f, 1e-4f));

    // Aircraft clamp radially to 80 m and keep a symmetric 20 m trailing envelope.
    PortIplLoadBox eastAir, westAir, northAir, southAir;
    PortComputeIplLoadBox(500.0f, -300.0f, 1.5f, 0.0f, true, &eastAir);
    PortComputeIplLoadBox(500.0f, -300.0f, -1.5f, 0.0f, true, &westAir);
    PortComputeIplLoadBox(500.0f, -300.0f, 0.0f, 1.5f, true, &northAir);
    PortComputeIplLoadBox(500.0f, -300.0f, 0.0f, -1.5f, true, &southAir);

    CHECK(NearFloat(eastAir.left, 480.0f, 1e-4f) && NearFloat(eastAir.right, 580.0f, 1e-4f));
    CHECK(NearFloat(eastAir.bottom, -320.0f, 1e-4f) && NearFloat(eastAir.top, -280.0f, 1e-4f));
    CHECK(NearFloat(westAir.left, 420.0f, 1e-4f) && NearFloat(westAir.right, 520.0f, 1e-4f));
    CHECK(NearFloat(westAir.bottom, -320.0f, 1e-4f) && NearFloat(westAir.top, -280.0f, 1e-4f));
    CHECK(NearFloat(northAir.bottom, -320.0f, 1e-4f) && NearFloat(northAir.top, -220.0f, 1e-4f));
    CHECK(NearFloat(northAir.left, 480.0f, 1e-4f) && NearFloat(northAir.right, 520.0f, 1e-4f));
    CHECK(NearFloat(southAir.bottom, -380.0f, 1e-4f) && NearFloat(southAir.top, -280.0f, 1e-4f));
    CHECK(NearFloat(southAir.left, 480.0f, 1e-4f) && NearFloat(southAir.right, 520.0f, 1e-4f));

    // Exact reflection symmetry holds across opposite flight directions and diagonal headings.
    PortIplLoadBox neAir, swAir;
    PortComputeIplLoadBox(0.0f, 0.0f, 1.2f, 1.2f, true, &neAir);
    PortComputeIplLoadBox(0.0f, 0.0f, -1.2f, -1.2f, true, &swAir);
    const float diagLead = PORT_IPL_FLIGHT_MAX_LEAD * 0.70710678f;
    CHECK(NearFloat(neAir.right, diagLead, 1e-3f) && NearFloat(neAir.top, diagLead, 1e-3f));
    CHECK(NearFloat(neAir.left, -20.0f, 1e-4f) && NearFloat(neAir.bottom, -20.0f, 1e-4f));
    CHECK(NearFloat(swAir.left, -neAir.right, 1e-4f) && NearFloat(swAir.bottom, -neAir.top, 1e-4f));
    CHECK(NearFloat(swAir.right, -neAir.left, 1e-4f) && NearFloat(swAir.top, -neAir.bottom, 1e-4f));

    // Low aircraft speed scales the trailing margin proportionally without inflating stopped boxes.
    PortIplLoadBox slowAir;
    PortComputeIplLoadBox(0.0f, 0.0f, 0.25f, 0.0f, true, &slowAir);
    CHECK(NearFloat(slowAir.right, 20.0f, 1e-4f));
    CHECK(NearFloat(slowAir.left, -5.0f, 1e-4f));
    CHECK(NearFloat(slowAir.bottom, -5.0f, 1e-4f) && NearFloat(slowAir.top, 5.0f, 1e-4f));
}

static void CheckInTheSkyHysteresis()
{
    bool inSky = false;

    // Climbing from ground stays out of sky mode through 50 m and 55 m inclusive.
    inSky = PortUpdateInTheSky(inSky, true, 30.0f, 20.0f);
    CHECK(!inSky);
    inSky = PortUpdateInTheSky(inSky, true, 50.0f, 20.0f);
    CHECK(!inSky);
    inSky = PortUpdateInTheSky(inSky, true, 55.0f, 20.0f);
    CHECK(!inSky);

    // Entering sky mode requires exceeding both ground and building clearance thresholds.
    inSky = PortUpdateInTheSky(inSky, true, 56.0f, 12.0f);
    CHECK(!inSky);
    inSky = PortUpdateInTheSky(inSky, true, 56.0f, 13.0f);
    CHECK(inSky);

    // Oscillating around 50 m AGL causes zero chatter once in sky mode.
    const float rippleHeights[] = {52.0f, 48.0f, 51.0f, 45.0f, 54.0f, 41.0f, 49.0f, 50.0f};
    for (int i = 0; i < (int)(sizeof(rippleHeights) / sizeof(rippleHeights[0])); i++) {
        inSky = PortUpdateInTheSky(inSky, true, rippleHeights[i], 10.0f);
        CHECK(inSky);
    }

    // Skimming down to or below 40 m ground AGL exits sky mode cleanly.
    inSky = PortUpdateInTheSky(inSky, true, 40.0f, 15.0f);
    CHECK(!inSky);

    // Remaining around 50 m after exit does not re-trigger sky mode prematurely.
    for (int i = 0; i < (int)(sizeof(rippleHeights) / sizeof(rippleHeights[0])); i++) {
        inSky = PortUpdateInTheSky(inSky, true, rippleHeights[i], 20.0f);
        CHECK(!inSky);
    }

    // Dropping close to a rooftop exits sky mode even above 40 m ground AGL.
    inSky = PortUpdateInTheSky(false, true, 65.0f, 20.0f);
    CHECK(inSky);
    inSky = PortUpdateInTheSky(inSky, true, 60.0f, 7.0f);
    CHECK(inSky);
    inSky = PortUpdateInTheSky(inSky, true, 60.0f, 6.0f);
    CHECK(!inSky);

    // Exiting a vehicle or entering an interior clears sky mode immediately.
    inSky = PortUpdateInTheSky(true, false, 120.0f, 100.0f);
    CHECK(!inSky);

    // Streaming high-camera hysteresis mirrors the 40 m / 55 m deadband without chatter.
    bool highCam = false;
    highCam = PortUpdateHighCamera(highCam, 50.0f);
    CHECK(!highCam);
    highCam = PortUpdateHighCamera(highCam, 55.0f);
    CHECK(highCam);
    highCam = PortUpdateHighCamera(highCam, 48.0f);
    CHECK(highCam);
    highCam = PortUpdateHighCamera(highCam, 40.0f);
    CHECK(highCam);
    highCam = PortUpdateHighCamera(highCam, 39.9f);
    CHECK(!highCam);
    highCam = PortUpdateHighCamera(highCam, 52.0f);
    CHECK(!highCam);
}

static void CheckFoliageFadeCurves()
{
    const float treeLodDist = 117.0f;  // 150 m tree at 0.78 scale

    // Ground driving remains completely untouched (full 255) even when jumping off a ramp.
    const float rampHeights[] = {0.0f, 10.0f, 35.0f, 50.0f, 65.0f, 120.0f};
    for (int i = 0; i < (int)(sizeof(rampHeights) / sizeof(rampHeights[0])); i++) {
        const float altScale = PortFlightFoliageAltitudeScale(false, rampHeights[i]);
        const float blend = PortFlightFoliageFadeBlend(false, 55.0f, rampHeights[i]);
        const float fadeDist = PortFlightFoliageFadeWidth(PORT_FLIGHT_FOLIAGE_BASE_FADE, treeLodDist, blend);
        CHECK(NearFloat(altScale, 1.0f, 1e-6f));
        CHECK(NearFloat(blend, 0.0f, 1e-6f));
        CHECK(NearFloat(fadeDist, 20.0f, 1e-6f));
        CHECK(PortFlightFoliageAlpha(0.0f, treeLodDist, fadeDist, altScale, 255) == 255);
        CHECK(PortFlightFoliageAlpha(90.0f, treeLodDist, fadeDist, altScale, 255) == 255);
        CHECK(PortFlightFoliageAlpha(treeLodDist, treeLodDist, fadeDist, altScale, 255) == 255);
        CHECK(PortFlightFoliageAlpha(treeLodDist + 10.0f, treeLodDist, fadeDist, altScale, 255) == 127);
        CHECK(PortFlightFoliageAlpha(treeLodDist + 20.0f, treeLodDist, fadeDist, altScale, 255) == 0);
    }

    // Parked aircraft at low altitude keeps stock fade width and full ground-level opacity.
    CHECK(NearFloat(PortFlightFoliageAltitudeScale(true, 2.0f), 1.0f, 1e-6f));
    CHECK(NearFloat(PortFlightFoliageFadeBlend(true, 0.0f, 2.0f), 0.0f, 1e-6f));
    CHECK(NearFloat(PortFlightFoliageFadeWidth(20.0f, treeLodDist, 0.0f), 20.0f, 1e-6f));

    // Low-altitude fast flight widens the distance-fade band smoothly without extending draw range.
    const float fastBlend = PortFlightFoliageFadeBlend(true, 55.0f, 20.0f);
    CHECK(NearFloat(fastBlend, 1.0f, 1e-6f));
    const float wideFade = PortFlightFoliageFadeWidth(20.0f, treeLodDist, fastBlend);
    CHECK(wideFade > 50.0f && wideFade <= PORT_FLIGHT_FOLIAGE_MAX_FADE);
    CHECK(PortFlightFoliageAlpha(50.0f, treeLodDist, wideFade, 1.0f, 255) == 255);
    CHECK(PortFlightFoliageAlpha(treeLodDist + 20.0f, treeLodDist, wideFade, 1.0f, 255) == 0);

    // Distance fade in flight is monotonically non-increasing and stays clamped to [0, 255].
    int prevDistAlpha = 255;
    for (int d = 0; d <= 160; d++) {
        const int a = PortFlightFoliageAlpha((float)d, treeLodDist, wideFade, 1.0f, 255);
        CHECK(a >= 0 && a <= 255);
        CHECK(a <= prevDistAlpha);
        prevDistAlpha = a;
    }
    CHECK(prevDistAlpha == 0);

    // Altitude fade in aircraft is monotonically non-increasing from 255 at 35 m to 0 at 70 m.
    float prevScale = 1.0f;
    int prevAltAlpha = 255;
    for (int agl = 0; agl <= 100; agl++) {
        const float s = PortFlightFoliageAltitudeScale(true, (float)agl);
        CHECK(s >= 0.0f && s <= 1.0f);
        CHECK(s <= prevScale + 1e-6f);
        prevScale = s;
        const int a = PortFlightFoliageAlpha(40.0f, treeLodDist, wideFade, s, 255);
        CHECK(a >= 0 && a <= 255);
        CHECK(a <= prevAltAlpha);
        prevAltAlpha = a;
        if (agl <= 35)
            CHECK(a == 255);
        if (agl >= 70)
            CHECK(a == 0);
    }

    // Near-zero alpha triggers cull cleanly while visible mid-fade alpha stays rendered.
    CHECK(PortFlightFoliageShouldCull(0));
    CHECK(PortFlightFoliageShouldCull(4));
    CHECK(!PortFlightFoliageShouldCull(5));
    CHECK(!PortFlightFoliageShouldCull(255));

    // Extreme inputs remain strictly clamped within [0, 255].
    CHECK(PortFlightFoliageAlpha(-50.0f, treeLodDist, wideFade, 1.5f, 300) == 255);
    CHECK(PortFlightFoliageAlpha(5000.0f, treeLodDist, wideFade, 1.0f, 255) == 0);
    CHECK(PortFlightFoliageAlpha(10.0f, treeLodDist, wideFade, -0.5f, 255) == 0);
    CHECK(PortFlightFoliageAlpha(10.0f, treeLodDist, wideFade, 1.0f, -10) == 0);
    CHECK(PortFlightFoliageAlpha(10.0f, 0.0f, 20.0f, 1.0f, 255) == 127);

    // Temporal AGL smoothing damps sudden terrain steps, holds on pause, and snaps on warp.
    float smoothed = PortSmoothFlightAgl(false, 0.0f, 65.0f, 0.033f, false);
    CHECK(NearFloat(smoothed, 65.0f, 1e-4f));
    const float paused = PortSmoothFlightAgl(true, smoothed, 40.0f, 0.0f, false);
    CHECK(NearFloat(paused, 65.0f, 1e-4f));
    float prevSmooth = smoothed;
    for (int step = 0; step < 20; step++) {
        smoothed = PortSmoothFlightAgl(true, smoothed, 40.0f, 0.033f, false);
        CHECK(smoothed <= prevSmooth && smoothed >= 40.0f);
        prevSmooth = smoothed;
    }
    CHECK(smoothed < 45.0f && smoothed > 40.0f);
    const float snapped = PortSmoothFlightAgl(true, smoothed, 85.0f, 0.033f, true);
    CHECK(NearFloat(snapped, 85.0f, 1e-4f));
}

int main()
{
    CheckIplLoadBoxSymmetryAndClamping();
    CheckInTheSkyHysteresis();
    CheckFoliageFadeCurves();
    if (failures) {
        fprintf(stderr, "flight_vis_3ds: %d failures\n", failures);
        return 1;
    }
    return 0;
}
