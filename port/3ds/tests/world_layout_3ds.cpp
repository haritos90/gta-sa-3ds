#include "world_layout_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                            \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

static bool Near(float a, float b, float eps)
{
    return fabsf(a - b) <= eps;
}

static void TestPackedLayouts()
{
    uint32_t perm, config, stride, fetched;
    PortWorldLayoutBuffer(PORT_WORLD_LAYOUT_FLOAT_5, &perm, &config, &stride, &fetched);
    CHECK(perm == 0x43210u && stride == 32u && fetched == 32u && config == ((32u << 16) | (5u << 28)));
    CHECK(!PortWorldLayoutPacked(PORT_WORLD_LAYOUT_FLOAT_5) && !PortWorldLayoutFour(PORT_WORLD_LAYOUT_FLOAT_5));

    PortWorldLayoutBuffer(PORT_WORLD_LAYOUT_FLOAT_4, &perm, &config, &stride, &fetched);
    CHECK(perm == 0x4320u && stride == 32u && fetched == 32u && config == ((32u << 16) | (4u << 28)));
    CHECK(!PortWorldLayoutPacked(PORT_WORLD_LAYOUT_FLOAT_4) && PortWorldLayoutFour(PORT_WORLD_LAYOUT_FLOAT_4));

    PortWorldLayoutBuffer(PORT_WORLD_LAYOUT_PACKED_20, &perm, &config, &stride, &fetched);
    CHECK(perm == 0x4320u && stride == 20u && fetched == 20u && config == ((20u << 16) | (4u << 28)));
    CHECK(PortWorldLayoutPacked(PORT_WORLD_LAYOUT_PACKED_20) && PortWorldLayoutFour(PORT_WORLD_LAYOUT_PACKED_20));

    PortWorldLayoutBuffer(PORT_WORLD_LAYOUT_PACKED_24, &perm, &config, &stride, &fetched);
    CHECK(perm == 0x43210u && stride == 24u && fetched == 24u && config == ((24u << 16) | (5u << 28)));
    CHECK(PortWorldLayoutPacked(PORT_WORLD_LAYOUT_PACKED_24) && !PortWorldLayoutFour(PORT_WORLD_LAYOUT_PACKED_24));
}

// Verify packed vertex bounds preserve precision at far origins and large UVs
static void TestPackPrecision()
{
    const float positions[4 * 3] = {
        300.0f, -410.0f, 12.5f,
        320.0f, -380.0f, 12.5f,
        305.5f, -395.25f, 42.5f,
        312.75f, -390.125f, 27.5f,
    };
    const float uvs[4 * 2] = {
        -120.0f, 40.0f,
        60.0f, 180.0f,
        -15.25f, 95.5f,
        33.75f, 128.125f,
    };
    PortWorldPackTransform pack;
    CHECK(PortWorldPackBounds(positions, 3, uvs, 2, 4, &pack));
    CHECK(pack.packed && pack.hasBox);
    CHECK(Near(pack.boxCentre[0], 310.0f, 1e-5f) && Near(pack.boxCentre[1], -395.0f, 1e-5f) &&
          Near(pack.boxCentre[2], 27.5f, 1e-5f));
    CHECK(Near(pack.boxExtent[0], 10.001f, 1e-5f) && Near(pack.boxExtent[1], 15.001f, 1e-5f) &&
          Near(pack.boxExtent[2], 15.001f, 1e-5f));

    // Check CPU matrix fold + 16-bit dequantization round-trip
    const float model[3][3] = {
        {0.0f, 1.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f},
    };
    const float translation[3] = {100.0f, -50.0f, 20.0f};
    float composedModel[3][3], composedTranslation[3];
    PortWorldComposeModel(model, translation, pack.posOffset, pack.posScale, composedModel, composedTranslation);

    for (int i = 0; i < 4; i++) {
        int16_t qx = PortWorldPackShort(positions[i * 3 + 0], pack.posOffset[0], pack.posScale[0]);
        int16_t qy = PortWorldPackShort(positions[i * 3 + 1], pack.posOffset[1], pack.posScale[1]);
        int16_t qz = PortWorldPackShort(positions[i * 3 + 2], pack.posOffset[2], pack.posScale[2]);
        for (int k = 0; k < 3; k++) {
            float expected = translation[k] + model[0][k] * positions[i * 3 + 0] +
                             model[1][k] * positions[i * 3 + 1] + model[2][k] * positions[i * 3 + 2];
            float actual = composedTranslation[k] + composedModel[0][k] * qx +
                           composedModel[1][k] * qy + composedModel[2][k] * qz;
            CHECK(Near(actual, expected, 0.001f));
        }
        int16_t qu = PortWorldPackShort(uvs[i * 2 + 0], pack.uvOffset[0], pack.uvScale[0]);
        int16_t qv = PortWorldPackShort(uvs[i * 2 + 1], pack.uvOffset[1], pack.uvScale[1]);
        float actualU = (float)qu * pack.uvScale[0] + pack.uvOffset[0];
        float actualV = (float)qv * pack.uvScale[1] + pack.uvOffset[1];
        CHECK(Near(actualU, uvs[i * 2 + 0], 0.003f));
        CHECK(Near(actualV, uvs[i * 2 + 1], 0.003f));
    }

    // Flat model (zero extent on Z) and untextured model
    const float flatPos[2 * 3] = {10.0f, 20.0f, 5.0f, 14.0f, 26.0f, 5.0f};
    CHECK(PortWorldPackBounds(flatPos, 3, NULL, 0, 2, &pack));
    CHECK(pack.packed && pack.posScale[2] == 0.0f && Near(pack.posOffset[2], 5.0f, 1e-6f));
    CHECK(pack.uvScale[0] == 0.0f && pack.uvOffset[0] == 0.0f);
    CHECK(PortWorldPackShort(5.0f, pack.posOffset[2], pack.posScale[2]) == 0);

    // Reject corrupted UV outliers (e.g. roads14_lan.dff 27M UV) and huge spans
    const float badUv[2 * 2] = {0.0f, 0.0f, 27062702.0f, 1.0f};
    CHECK(!PortWorldPackBounds(flatPos, 3, badUv, 2, 2, &pack));
    CHECK(!pack.packed && !pack.hasBox && pack.posScale[0] == 1.0f && pack.uvScale[0] == 1.0f);

    const float hugePos[2 * 3] = {0.0f, 0.0f, 0.0f, 2000.0f, 0.0f, 0.0f};
    CHECK(!PortWorldPackBounds(hugePos, 3, NULL, 0, 2, &pack));
    CHECK(!pack.packed && !pack.hasBox);
}

static void TestLayoutTableAndFoldedMvp()
{
    // Verify precomputable table entries stay consistent across every layout enum value.
    const uint32_t expectedPerm[PORT_WORLD_LAYOUT_COUNT] = {0x43210u, 0x4320u, 0x4320u, 0x43210u};
    const uint32_t expectedStride[PORT_WORLD_LAYOUT_COUNT] = {32u, 32u, 20u, 24u};
    const bool expectedFour[PORT_WORLD_LAYOUT_COUNT] = {false, true, true, false};
    const bool expectedPacked[PORT_WORLD_LAYOUT_COUNT] = {false, false, true, true};
    for (int layout = 0; layout < PORT_WORLD_LAYOUT_COUNT; layout++) {
        uint32_t perm = 0u, cfg = 0u, stride = 0u, fetched = 0u;
        PortWorldLayoutBuffer(layout, &perm, &cfg, &stride, &fetched);
        const uint32_t count = expectedFour[layout] ? 4u : 5u;
        CHECK(perm == expectedPerm[layout]);
        CHECK(stride == expectedStride[layout] && fetched == expectedStride[layout]);
        CHECK(cfg == ((expectedStride[layout] << 16) | (count << 28)));
        CHECK(PortWorldLayoutFour(layout) == expectedFour[layout]);
        CHECK(PortWorldLayoutPacked(layout) == expectedPacked[layout]);
    }

    // Verify folded viewProj * composedModel matches P * (V * (M * q)).
    const float proj[4][4] = {
        {0.0f, 1.6f, 0.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.01f, -1.01f},
        {0.0f, 0.0f, 1.0f, 0.0f},
    };
    const float viewRot[3][3] = {
        {0.8f, -0.6f, 0.0f},
        {0.0f, 0.0f, 1.0f},
        {0.6f, 0.8f, 0.0f},
    };
    const float viewOrigin[3] = {10.0f, -25.0f, 4.0f};
    const float model[3][3] = {
        {0.0f, 1.0f, 0.0f},
        {-1.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 1.0f},
    };
    const float pos[3] = {12.5f, -15.0f, 7.0f};
    const float offset[3] = {1.0f, -2.0f, 3.0f};
    const float scale[3] = {0.01f, 0.02f, 0.005f};
    const float q[3] = {120.0f, -45.0f, 300.0f};

    float vp[3][3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            vp[i][j] = proj[i][0] * viewRot[0][j] + proj[i][1] * viewRot[1][j] + proj[i][2] * viewRot[2][j];

    float compR[3][3], compT[3];
    PortWorldComposeModel(model, pos, offset, scale, compR, compT);
    const float rel[3] = {compT[0] - viewOrigin[0], compT[1] - viewOrigin[1], compT[2] - viewOrigin[2]};
    float mvp[4][4];
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            mvp[i][j] = vp[i][0] * compR[j][0] + vp[i][1] * compR[j][1] + vp[i][2] * compR[j][2];
        mvp[i][3] = vp[i][0] * rel[0] + vp[i][1] * rel[1] + vp[i][2] * rel[2] + proj[i][3];
    }
    for (int j = 0; j < 3; j++)
        mvp[3][j] = viewRot[2][0] * compR[j][0] + viewRot[2][1] * compR[j][1] + viewRot[2][2] * compR[j][2];
    mvp[3][3] = viewRot[2][0] * rel[0] + viewRot[2][1] * rel[1] + viewRot[2][2] * rel[2];

    const float local[3] = {offset[0] + scale[0] * q[0], offset[1] + scale[1] * q[1], offset[2] + scale[2] * q[2]};
    const float world[3] = {
        pos[0] + model[0][0] * local[0] + model[1][0] * local[1] + model[2][0] * local[2] - viewOrigin[0],
        pos[1] + model[0][1] * local[0] + model[1][1] * local[1] + model[2][1] * local[2] - viewOrigin[1],
        pos[2] + model[0][2] * local[0] + model[1][2] * local[1] + model[2][2] * local[2] - viewOrigin[2],
    };
    const float cam[3] = {
        viewRot[0][0] * world[0] + viewRot[0][1] * world[1] + viewRot[0][2] * world[2],
        viewRot[1][0] * world[0] + viewRot[1][1] * world[1] + viewRot[1][2] * world[2],
        viewRot[2][0] * world[0] + viewRot[2][1] * world[1] + viewRot[2][2] * world[2],
    };
    for (int i = 0; i < 4; i++) {
        const float expected = proj[i][0] * cam[0] + proj[i][1] * cam[1] + proj[i][2] * cam[2] + proj[i][3];
        const float actual = mvp[i][0] * q[0] + mvp[i][1] * q[1] + mvp[i][2] * q[2] + mvp[i][3];
        CHECK(Near(actual, expected, 1e-4f));
    }
}

int main()
{
    uint32_t permutation, config;
    PortWorldComponentLayout(true, &permutation, &config);
    CHECK(permutation == 0x4320u);
    CHECK(config == ((32u << 16) | (4u << 28)));
    PortWorldComponentLayout(false, &permutation, &config);
    CHECK(permutation == 0x43210u);
    CHECK(config == ((32u << 16) | (5u << 28)));

    // Pack constant normal (0, 0, 127) where f32tof24(127) equals 0x45fc00
    const uint32_t normal[4] = {0, 0, 0x45fc00u, 0};
    uint32_t packed[3];
    PortWorldPackFixed(normal, packed);
    CHECK(packed[0] == 0x00000045u);
    CHECK(packed[1] == 0xfc000000u);
    CHECK(packed[2] == 0x00000000u);

    TestPackedLayouts();
    TestPackPrecision();
    TestLayoutTableAndFoldedMvp();

    printf("world_layout_3ds: ok\n");
    return 0;
}
