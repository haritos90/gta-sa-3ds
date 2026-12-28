#include "sharp_shadow_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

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
    SILHOUETTE = 64,
    SOFT = 1 << PORT_SHARP_SHADOW_SOFT_RES,
};

// PC multiplies the white silhouette by a picture whose 64 rows run from 128 down to 65.
int PcShade(int strength, int row)
{
    return strength * (128 - row) / 255;
}

void CheckStrength()
{
    int largest = 0;
    for (int strength = 0; strength <= 255; strength++) {
        for (int row = 0; row < SILHOUETTE; row++) {
            const int difference =
                abs(PortSharpShadowShade(strength, (row + 0.5f) / SILHOUETTE) - PcShade(strength, row));
            if (difference > largest)
                largest = difference;
        }
    }
    printf("strength: at most %d of 255 off PC's; at noon %d at the feet and %d at the head\n", largest,
           PortSharpShadowShade(236, 0.0f), PortSharpShadowShade(236, 1.0f));
    CHECK(largest <= 1);
    CHECK(PortSharpShadowShade(236, 0.0f) == 118);
    CHECK(PortSharpShadowShade(236, 1.0f) == 59);
    CHECK(PortSharpShadowShade(0, 0.0f) == 0);
    // Points a rounding step outside of the picture keep the shade of its edge.
    CHECK(PortSharpShadowShade(236, -0.01f) == 118);
    CHECK(PortSharpShadowShade(236, 1.01f) == 59);
}

float Texel(const float *line, int size, int i)
{
    return line[i < 0 ? 0 : i >= size ? size - 1 : i];
}

// Read a line of texels as the graphics processors do, blending the two nearest ones.
float Read(const float *line, int size, float coordinate)
{
    const float place = coordinate * size - 0.5f;
    const int left = (int)floorf(place);
    const float part = place - left;
    return Texel(line, size, left) * (1.0f - part) + Texel(line, size, left + 1) * part;
}

// Spread of an edge in silhouette texels: the standard deviation of its slope.
float EdgeSpread(const float *line, int size)
{
    const int steps = 6400;
    float sum = 0.0f, mean = 0.0f, square = 0.0f, before = Read(line, size, 0.0f);
    for (int i = 1; i <= steps; i++) {
        const float x = i / (float)steps;
        const float here = Read(line, size, x);
        const float slope = here - before;
        const float place = (x - 0.5f / steps) * SILHOUETTE;
        sum += slope;
        mean += slope * place;
        square += slope * place * place;
        before = here;
    }
    mean /= sum;
    return sqrtf(square / sum - mean * mean);
}

// The four copies are shifted to the four corners, so that the edge softens evenly.
void CheckCopies()
{
    float sumU = 0.0f, sumV = 0.0f, sumUV = 0.0f;
    int shade = 0;
    for (int copy = 0; copy < PORT_SHARP_SHADOW_COPIES; copy++) {
        float u, v;
        PortSharpShadowCopyOffset(copy, &u, &v);
        CHECK(fabsf(u) == 1.0f && fabsf(v) == 1.0f);
        sumU += u;
        sumV += v;
        sumUV += u * v;
        shade += PORT_SHARP_SHADOW_COPY_SHADE;
    }
    CHECK(sumU == 0.0f && sumV == 0.0f && sumUV == 0.0f);
    CHECK(shade == 256);
}

void CheckEdge()
{
    float hard[SILHOUETTE], soft[SOFT], pc[SILHOUETTE];
    for (int i = 0; i < SILHOUETTE; i++)
        pc[i] = hard[i] = i < SILHOUETTE / 2 ? 0.0f : 255.0f;

    for (int i = 0; i < SOFT; i++) {
        soft[i] = 0.0f;
        for (int copy = 0; copy < PORT_SHARP_SHADOW_COPIES; copy++) {
            float u, v;
            PortSharpShadowCopyOffset(copy, &u, &v);
            soft[i] += Read(hard, SILHOUETTE, (i + 0.5f) / SOFT + u / SILHOUETTE) * PORT_SHARP_SHADOW_COPY_SHADE / 255.0f;
        }
        if (soft[i] > 255.0f)
            soft[i] = 255.0f;
    }
    // PC averages neighbouring texels eight times, to one side and back.
    for (int pass = 0; pass < 8; pass++) {
        float next[SILHOUETTE];
        for (int i = 0; i < SILHOUETTE; i++)
            next[i] = (Texel(pc, SILHOUETTE, i) + Texel(pc, SILHOUETTE, i + (pass & 1 ? -1 : 1))) * 0.5f;
        for (int i = 0; i < SILHOUETTE; i++)
            pc[i] = next[i];
    }

    const float spread = EdgeSpread(soft, SOFT);
    const float pcSpread = EdgeSpread(pc, SILHOUETTE);
    printf("edge: spread %.2f texels, PC %.2f, bare silhouette %.2f\n", spread, pcSpread, EdgeSpread(hard, SILHOUETTE));
    CHECK(spread > pcSpread * 0.85f && spread < pcSpread * 1.15f);
    // The inside keeps its full strength and the outside stays clear.
    CHECK(soft[SOFT - 2] >= 254.0f && soft[1] == 0.0f);
}

void CheckResolutionsAndDaylightTint()
{
    CHECK(PortSharpShadowSilRes(false) == 6 && PortSharpShadowSoftRes(false) == 5);
    CHECK(PortSharpShadowSilRes(true) == 7 && PortSharpShadowSoftRes(true) == 6);

    CHECK(PortSharpShadowDaylightFactor(-0.2f, 236) == 0.0f);
    CHECK(PortSharpShadowDaylightFactor(0.05f, 236) == 0.0f);
    CHECK(PortSharpShadowDaylightFactor(0.85f, 0) == 0.0f);
    const float lowSun = PortSharpShadowDaylightFactor(0.20f, 180);
    CHECK(lowSun > 0.25f && lowSun < 0.35f);
    CHECK(PortSharpShadowDaylightFactor(0.85f, 236) == 1.0f);

    uint8_t r = 0, g = 0, b = 0;
    PortSharpShadowTintedShade(236, 0.0f, 0.0f, &r, &g, &b);
    CHECK(r == 118 && g == 118 && b == 118);
    PortSharpShadowTintedShade(236, 0.0f, 1.0f, &r, &g, &b);
    CHECK(r > g && g > b);
    CHECK(r == 125 && g == 118 && b == 104);
    // High daylight attenuation clamps cleanly without wrapping 8-bit channels.
    PortSharpShadowTintedShade(255, 0.0f, 1.5f, &r, &g, &b);
    CHECK(r == 136 && g == 128 && b == 113);
}

} // namespace

int main()
{
    CheckStrength();
    CheckCopies();
    CheckEdge();
    CheckResolutionsAndDaylightTint();
    if (failures)
        return 1;
    printf("sharp_shadow_3ds: ok\n");
    return 0;
}
