#include "ps2_dist_3ds.h"
#include "draw_distance_3ds.h"
#include "settings_presets_3ds.h"

#include <math.h>
#include <stdio.h>

namespace {

int failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

bool Near(float a, float b, float eps = 0.01f)
{
    return fabsf(a - b) <= eps;
}

void CheckFarClipBoxes()
{
    int count = 0;
    const PortPs2TimeCycleBox *boxes = PortPs2FarClipBoxes(&count);
    CHECK(boxes != NULL);
    CHECK(count == PORT_PS2_FAR_CLIP_BOX_COUNT);
    CHECK(count == 8);

    // Matching tolerance checks coordinates and range.
    CHECK(PortPs2BoxMatches(boxes[0], boxes[0].minX + 0.5f, boxes[0].minY, boxes[0].minZ, boxes[0].maxX,
                            boxes[0].maxY, boxes[0].maxZ, boxes[0].range));
    CHECK(!PortPs2BoxMatches(boxes[0], boxes[0].minX + 5.0f, boxes[0].minY, boxes[0].minZ, boxes[0].maxX,
                             boxes[0].maxY, boxes[0].maxZ, boxes[0].range));

    // Inside Los Santos box: full strength 1.0, farClip pulled down to 450.
    CHECK(Near(PortPs2BoxStrength(boxes[0], 1500.0f, -1500.0f, 15.0f), 1.0f));
    float farClip = 1000.0f;
    float lodMult = 1.0f;
    PortPs2ApplyFarClipBoxes(1500.0f, -1500.0f, 15.0f, 0u, &farClip, &lodMult);
    CHECK(Near(farClip, 450.0f));
    CHECK(Near(lodMult, 1.0f));

    // Skipping the LS box via skipMask leaves farClip unchanged.
    farClip = 1000.0f;
    PortPs2ApplyFarClipBoxes(1500.0f, -1500.0f, 15.0f, 1u << 0, &farClip, &lodMult);
    CHECK(Near(farClip, 1000.0f));

    // Nested San Fierro downtown box (450m) wins over outer San Fierro box (550m).
    farClip = 1000.0f;
    PortPs2ApplyFarClipBoxes(-2000.0f, 300.0f, 20.0f, 0u, &farClip, &lodMult);
    CHECK(Near(farClip, 450.0f));

    // Outside downtown but inside outer San Fierro box uses 550m.
    farClip = 1000.0f;
    PortPs2ApplyFarClipBoxes(-2800.0f, -500.0f, 20.0f, 0u, &farClip, &lodMult);
    CHECK(Near(farClip, 550.0f));

    // Flint County box (index 7) applies lodMult = 28 / 32 = 0.875.
    farClip = 1200.0f;
    lodMult = 1.0f;
    PortPs2ApplyFarClipBoxes(-1100.0f, -1200.0f, 50.0f, 0u, &farClip, &lodMult);
    CHECK(Near(farClip, 1000.0f));
    CHECK(Near(lodMult, 28.0f / 32.0f));

    // Outside box edge by half range along X gives strength 0.5 and linear blend.
    const float halfRangeX = boxes[0].maxX + boxes[0].range * 0.5f;
    CHECK(Near(PortPs2BoxStrength(boxes[0], halfRangeX, -1500.0f, 15.0f), 0.5f));
    farClip = 1000.0f;
    PortPs2ApplyFarClipBoxes(halfRangeX, -1500.0f, 15.0f, 0u, &farClip, NULL);
    CHECK(Near(farClip, 725.0f));

    // High altitude above boxes keeps original farClip.
    farClip = 1000.0f;
    PortPs2ApplyFarClipBoxes(1500.0f, -1500.0f, 500.0f, 0u, &farClip, NULL);
    CHECK(Near(farClip, 1000.0f));

    // Never pushes an already shorter farClip upward.
    farClip = 300.0f;
    PortPs2ApplyFarClipBoxes(1500.0f, -1500.0f, 15.0f, 0u, &farClip, NULL);
    CHECK(Near(farClip, 300.0f));
}

void CheckLiveSwitchesAndScaling()
{
    PortPs2DistResetTrials();
    PortDrawDistanceSet(1.0f);
    PortSettingsSetLiveDrawDistance(PORT_DRAW_DISTANCE_PC_DEFAULT);
    PortGameplaySettings pcGame = PortSettingsGameplayPresetRow(PORT_PRESET_PC);
    PortSettingsSetLiveGameplay(pcGame, true);

    CHECK(!PortPs2FarClipActive());
    CHECK(!PortPs2VisibilityActive());
    CHECK(!PortPs2SectorScanClampActive());

    // Lowering draw distance below PC minimum enables sector-scan clamp without turning on PS2 boxes/visibility.
    PortSettingsSetLiveDrawDistance(PORT_DRAW_DISTANCE_PS2);
    CHECK(!PortPs2FarClipActive());
    CHECK(!PortPs2VisibilityActive());
    CHECK(PortPs2SectorScanClampActive());

    // Switching gameplay world limits to PS2 enables PS2 far-clip boxes, visibility scaling, and sector-scan clamp.
    PortSettingsSetLiveDrawDistance(PORT_DRAW_DISTANCE_PC_DEFAULT);
    PortGameplaySettings ps2Game = PortSettingsGameplayPresetRow(PORT_PRESET_PS2);
    PortSettingsSetLiveGameplay(ps2Game, false);
    CHECK(PortPs2FarClipActive());
    CHECK(PortPs2VisibilityActive());
    CHECK(PortPs2SectorScanClampActive());

    // Runtime trial overrides take precedence until reset.
    PortPs2FarClipSetTrial(false);
    PortPs2VisibilitySetTrial(false);
    CHECK(!PortPs2FarClipActive());
    CHECK(!PortPs2VisibilityActive());
    PortPs2DistResetTrials();
    CHECK(PortPs2FarClipActive());
    CHECK(PortPs2VisibilityActive());

    // Visibility scaling halves all six squared distance thresholds.
    float v0 = 100.0f, v1 = 200.0f, v2 = 300.0f, v3 = 400.0f, v4 = 500.0f, v5 = 600.0f;
    PortPs2ApplyVisibilityScale(&v0, &v1, &v2, &v3, &v4, &v5);
    CHECK(Near(v0, 50.0f));
    CHECK(Near(v1, 100.0f));
    CHECK(Near(v2, 150.0f));
    CHECK(Near(v3, 200.0f));
    CHECK(Near(v4, 250.0f));
    CHECK(Near(v5, 300.0f));

    // Sector scan clamp applies drawDistScale, farClipPlane cap, and PORT_PS2_SECTOR_SCAN_MIN floor.
    CHECK(Near(PortPs2ClampSectorScanDist(300.0f, 500.0f, 0.5f), 150.0f));
    CHECK(Near(PortPs2ClampSectorScanDist(300.0f, 180.0f, 1.0f), 180.0f));
    CHECK(Near(PortPs2ClampSectorScanDist(200.0f, 500.0f, 0.5f), PORT_PS2_SECTOR_SCAN_MIN));
    CHECK(Near(PortPs2ClampSectorScanDist(80.0f, 500.0f, 0.5f), 80.0f));
}

}  // namespace

int main()
{
    CheckFarClipBoxes();
    CheckLiveSwitchesAndScaling();

    if (failures) {
        fprintf(stderr, "ps2_dist_3ds_test: %d failed\n", failures);
        return 1;
    }
    printf("ps2_dist_3ds_test: ok\n");
    return 0;
}
