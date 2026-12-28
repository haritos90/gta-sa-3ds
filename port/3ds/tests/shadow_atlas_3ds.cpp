#include "shadow_atlas_3ds.h"
#include "sharp_shadow_3ds.h"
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

static void CheckCombineSpheres()
{
    // Disjoint rider and bike spheres produce a minimal enclosing sphere covering both.
    const float riderCenter[3] = {0.0f, 0.0f, 1.3f};
    const float bikeCenter[3] = {0.0f, 0.2f, 0.6f};
    float outCenter[3];
    float outRadius = 0.0f;
    PortShadowCombineSpheres(riderCenter, 1.0f, bikeCenter, 1.4f, outCenter, &outRadius);

    const float distRider = sqrtf((outCenter[0] - riderCenter[0]) * (outCenter[0] - riderCenter[0]) +
                                  (outCenter[1] - riderCenter[1]) * (outCenter[1] - riderCenter[1]) +
                                  (outCenter[2] - riderCenter[2]) * (outCenter[2] - riderCenter[2]));
    const float distBike = sqrtf((outCenter[0] - bikeCenter[0]) * (outCenter[0] - bikeCenter[0]) +
                                 (outCenter[1] - bikeCenter[1]) * (outCenter[1] - bikeCenter[1]) +
                                 (outCenter[2] - bikeCenter[2]) * (outCenter[2] - bikeCenter[2]));
    CHECK(distRider + 1.0f <= outRadius + 1e-4f);
    CHECK(distBike + 1.4f <= outRadius + 1e-4f);
    CHECK(outRadius > 1.4f && outRadius < 2.0f);

    // A sphere fully contained inside another preserves the outer sphere exactly.
    const float inner[3] = {0.1f, -0.1f, 0.0f};
    const float outer[3] = {0.0f, 0.0f, 0.0f};
    PortShadowCombineSpheres(outer, 2.0f, inner, 0.5f, outCenter, &outRadius);
    CHECK(Near(outCenter[0], 0.0f, 1e-5f) && Near(outCenter[1], 0.0f, 1e-5f) && Near(outCenter[2], 0.0f, 1e-5f));
    CHECK(Near(outRadius, 2.0f, 1e-5f));

    PortShadowCombineSpheres(inner, 0.5f, outer, 2.0f, outCenter, &outRadius);
    CHECK(Near(outCenter[0], 0.0f, 1e-5f) && Near(outCenter[1], 0.0f, 1e-5f) && Near(outCenter[2], 0.0f, 1e-5f));
    CHECK(Near(outRadius, 2.0f, 1e-5f));
}

static void CheckTiltedBasisAndGroundAttachment()
{
    const float sunAngles[4][3] = {
        {0.0f, -0.70710678f, 0.70710678f},
        {0.8f, 0.5f, 0.33166248f},
        {-0.3f, 0.2f, 0.9327379f},
        {0.0f, 0.0f, 1.0f},
    };
    const float worldCenter[3] = {120.0f, -45.0f, 10.8f};
    const float groundZ = 10.0f;
    const float heightAboveGround = worldCenter[2] - groundZ;
    const float boundRadius = 2.4f;

    for (int s = 0; s < 4; s++) {
        float R[3], U[3], A[3], quadCenter[2], quadFwd[2], quadSide[2], frustum = 0.0f;
        PortShadowTiltedBasisAndQuad(sunAngles[s], worldCenter, boundRadius, heightAboveGround, R, U, A, quadCenter,
                                     quadFwd, quadSide, &frustum);

        // Verify basis is unit-length, mutually orthogonal, and right-handed (R x U = A).
        const float lenR = sqrtf(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
        const float lenU = sqrtf(U[0] * U[0] + U[1] * U[1] + U[2] * U[2]);
        const float lenA = sqrtf(A[0] * A[0] + A[1] * A[1] + A[2] * A[2]);
        CHECK(Near(lenR, 1.0f, 1e-5f));
        CHECK(Near(lenU, 1.0f, 1e-5f));
        CHECK(Near(lenA, 1.0f, 1e-5f));
        CHECK(Near(R[0] * U[0] + R[1] * U[1] + R[2] * U[2], 0.0f, 1e-5f));
        CHECK(Near(R[0] * A[0] + R[1] * A[1] + R[2] * A[2], 0.0f, 1e-5f));
        CHECK(Near(U[0] * A[0] + U[1] * A[1] + U[2] * A[2], 0.0f, 1e-5f));
        CHECK(Near(R[1] * U[2] - R[2] * U[1], A[0], 1e-5f));
        CHECK(Near(R[2] * U[0] - R[0] * U[2], A[1], 1e-5f));
        CHECK(Near(R[0] * U[1] - R[1] * U[0], A[2], 1e-5f));
        CHECK(Near(frustum, boundRadius * 1.1f, 1e-5f));

        // Verify a ground contact tire projects to identical UV in the camera and ground quad.
        const float tire[3] = {worldCenter[0] + 0.9f, worldCenter[1] - 1.2f, groundZ};
        const float d[3] = {tire[0] - worldCenter[0], tire[1] - worldCenter[1], tire[2] - worldCenter[2]};
        const float camU = 0.5f + 0.5f * (-(d[0] * R[0] + d[1] * R[1] + d[2] * R[2]) / frustum);
        const float camV = 0.5f + 0.5f * (-(d[0] * U[0] + d[1] * U[1] + d[2] * U[2]) / frustum);

        const float gx = tire[0] - quadCenter[0];
        const float gy = tire[1] - quadCenter[1];
        const float sideSqr = quadSide[0] * quadSide[0] + quadSide[1] * quadSide[1];
        const float fwdSqr = quadFwd[0] * quadFwd[0] + quadFwd[1] * quadFwd[1];
        const float groundU = 0.5f + 0.5f * ((gx * quadSide[0] + gy * quadSide[1]) / sideSqr);
        const float groundV = 0.5f - 0.5f * ((gx * quadFwd[0] + gy * quadFwd[1]) / fwdSqr);

        CHECK(Near(camU, groundU, 1e-4f));
        CHECK(Near(camV, groundV, 1e-4f));
    }
}

static void CheckVehicleSunShadowOffset()
{
    float dx = 0.0f, dy = 0.0f;
    // Night or below-horizon sun produces zero offset.
    PortVehicleSunShadowOffset(0.8f, 0.6f, 0.0f, 1.5f, false, &dx, &dy);
    CHECK(dx == 0.0f && dy == 0.0f);
    PortVehicleSunShadowOffset(0.8f, 0.6f, -0.2f, 1.5f, false, &dx, &dy);
    CHECK(dx == 0.0f && dy == 0.0f);

    // Daytime sun pushes shadow opposite the sun horizontal vector.
    PortVehicleSunShadowOffset(0.6f, -0.4f, 0.6928203f, 1.6f, false, &dx, &dy);
    CHECK(dx < 0.0f && dy > 0.0f);
    const float carShift = sqrtf(dx * dx + dy * dy);
    CHECK(carShift > 0.3f && carShift <= 1.35f + 1e-5f);

    // Low sun obeys strict maximum clamp for both cars and bikes.
    PortVehicleSunShadowOffset(0.99f, 0.0f, 0.14f, 3.0f, false, &dx, &dy);
    CHECK(Near(dx, -1.35f, 1e-4f) && Near(dy, 0.0f, 1e-5f));
    PortVehicleSunShadowOffset(0.99f, 0.0f, 0.14f, 1.4f, true, &dx, &dy);
    CHECK(Near(dx, -0.65f, 1e-4f) && Near(dy, 0.0f, 1e-5f));
}

static void CheckAtlasTilesAndUvRemap()
{
    CHECK(PortShadowAtlasSilSize(false) == 128 && PortShadowAtlasSoftSize(false) == 64);
    CHECK(PortShadowAtlasSilSize(true) == 256 && PortShadowAtlasSoftSize(true) == 128);

    for (int m = 0; m < 2; m++) {
        const bool newModel = (m != 0);
        const int silSize = PortShadowAtlasSilSize(newModel);
        const int softSize = PortShadowAtlasSoftSize(newModel);
        for (int i = 0; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++) {
            const PortShadowAtlasTile a = PortShadowAtlasGetTileForModel(i, newModel);
            // Verify PICA200 8-pixel Morton tile alignment and atlas bounds.
            CHECK((a.silX % 8) == 0 && (a.silY % 8) == 0 && (a.silSize % 8) == 0);
            CHECK((a.softX % 8) == 0 && (a.softY % 8) == 0 && (a.softSize % 8) == 0);
            CHECK(a.silX >= 0 && a.silY >= 0 && a.silX + a.silSize <= silSize);
            CHECK(a.softX >= 0 && a.softY >= 0 && a.softX + a.softSize <= softSize);
            CHECK(a.softSize * 2 == a.silSize);
            if (i < 3)
                CHECK(a.softSize == (newModel ? 64 : 32));
            else
                CHECK(a.softSize == (newModel ? 32 : 16));

            // Verify tiles do not overlap in silhouette or soft atlas space.
            for (int j = i + 1; j < PORT_SHADOW_ATLAS_MAX_SLOTS; j++) {
                const PortShadowAtlasTile b = PortShadowAtlasGetTileForModel(j, newModel);
                const bool silDisjoint = (a.silX + a.silSize <= b.silX) || (b.silX + b.silSize <= a.silX) ||
                                         (a.silY + a.silSize <= b.silY) || (b.silY + b.silSize <= a.silY);
                const bool softDisjoint = (a.softX + a.softSize <= b.softX) || (b.softX + b.softSize <= a.softX) ||
                                          (a.softY + a.softSize <= b.softY) || (b.softY + b.softSize <= a.softY);
                CHECK(silDisjoint);
                CHECK(softDisjoint);
            }

            // Verify half-texel inset keeps UV remapping strictly inside the tile border.
            float u0, v0, u1, v1, u, v;
            PortShadowAtlasTileUvRectForModel(i, true, newModel, &u0, &v0, &u1, &v1);
            CHECK(u0 > (float)a.softX / softSize);
            CHECK(u1 < (float)(a.softX + a.softSize) / softSize);
            CHECK(v0 > (float)a.softY / softSize);
            CHECK(v1 < (float)(a.softY + a.softSize) / softSize);
            PortShadowAtlasRemapUv(-0.25f, 1.5f, u0, v0, u1, v1, &u, &v);
            CHECK(Near(u, u0, 1e-6f) && Near(v, v1, 1e-6f));
            PortShadowAtlasRemapUv(0.5f, 0.5f, u0, v0, u1, v1, &u, &v);
            CHECK(Near(u, 0.5f * (u0 + u1), 1e-6f) && Near(v, 0.5f * (v0 + v1), 1e-6f));
        }
    }

    // Legacy base helper continues returning Old 3DS dimensions for compatibility.
    const PortShadowAtlasTile base0 = PortShadowAtlasGetTile(0);
    CHECK(base0.silSize == 64 && base0.softSize == 32);
    const PortShadowAtlasTile clamped = PortShadowAtlasGetTileForModel(99, true);
    CHECK(clamped.silX == 0 && clamped.silY == 0 && clamped.silSize == 128 && clamped.softSize == 64);
}

static void CheckAtlasSlotSelection()
{
    PortShadowAtlasCandidate cands[7];
    // 0: out-of-range car (40m)
    cands[0].id = 0; cands[0].distSqr = 40.0f * 40.0f; cands[0].radius = 2.5f;
    cands[0].isVehicle = true; cands[0].isPlayerVehicle = false; cands[0].alreadyActive = false;
    // 1: nearby NPC ped (8m)
    cands[1].id = 1; cands[1].distSqr = 8.0f * 8.0f; cands[1].radius = 1.1f;
    cands[1].isVehicle = false; cands[1].isPlayerVehicle = false; cands[1].alreadyActive = false;
    // 2: nearby car (10m)
    cands[2].id = 2; cands[2].distSqr = 10.0f * 10.0f; cands[2].radius = 2.5f;
    cands[2].isVehicle = true; cands[2].isPlayerVehicle = false; cands[2].alreadyActive = false;
    // 3: player vehicle (15m) -- must always rank first
    cands[3].id = 3; cands[3].distSqr = 15.0f * 15.0f; cands[3].radius = 2.5f;
    cands[3].isVehicle = true; cands[3].isPlayerVehicle = true; cands[3].alreadyActive = false;
    // 4: out-of-range ped (25m)
    cands[4].id = 4; cands[4].distSqr = 25.0f * 25.0f; cands[4].radius = 1.1f;
    cands[4].isVehicle = false; cands[4].isPlayerVehicle = false; cands[4].alreadyActive = false;
    // 5: mid-distance car (14m, active hysteresis)
    cands[5].id = 5; cands[5].distSqr = 14.0f * 14.0f; cands[5].radius = 2.5f;
    cands[5].isVehicle = true; cands[5].isPlayerVehicle = false; cands[5].alreadyActive = true;
    // 6: mid-distance car (13.5m, inactive -- should lose to active 14m car due to 0.85x hysteresis)
    cands[6].id = 6; cands[6].distSqr = 13.5f * 13.5f; cands[6].radius = 2.5f;
    cands[6].isVehicle = true; cands[6].isPlayerVehicle = false; cands[6].alreadyActive = false;

    int selected[PORT_SHADOW_ATLAS_MAX_SLOTS];
    const int count = PortShadowAtlasSelectSlots(cands, 7, PORT_SHADOW_ATLAS_MAX_SLOTS - 1, selected);
    CHECK(count == 5);
    CHECK(selected[0] == 3);
    CHECK(selected[1] == 2);
    CHECK(selected[2] == 5);
    CHECK(selected[3] == 6);
    CHECK(selected[4] == 1);

    // Stereo cap limits extra casters to PORT_SHADOW_ATLAS_STEREO_SLOTS - 1.
    const int stereoCount = PortShadowAtlasSelectSlots(cands, 7, PORT_SHADOW_ATLAS_STEREO_SLOTS - 1, selected);
    CHECK(stereoCount == PORT_SHADOW_ATLAS_STEREO_SLOTS - 1);
    CHECK(selected[0] == 3 && selected[1] == 2 && selected[2] == 5);
}

static void CheckVfxShadowAtlasRouting()
{
    PortVfxSetShadows(true);
    PortVfxSetStencilShadows(false);
    PortVfxSetShadowAtlasOverride(-1);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());

    // Enabling stencil shadows uses the fast multi-caster atlas by default.
    PortVfxSetStencilShadows(true);
    CHECK(PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());

    // Explicitly forcing shadowatlas off allows A/B testing legacy stencil shadows.
    PortVfxSetShadowAtlasOverride(0);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(PortVfxUseLegacyStencilShadows());

    // Explicitly forcing shadowatlas on enables the atlas even with stencil=0.
    PortVfxSetStencilShadows(false);
    PortVfxSetShadowAtlasOverride(1);
    CHECK(PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());

    // Disabling master shadows turns off both atlas and legacy stencil shadows.
    PortVfxSetShadows(false);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());

    PortVfxSetShadows(true);
    PortVfxSetShadowAtlasOverride(-1);
}

int main()
{
    CheckCombineSpheres();
    CheckTiltedBasisAndGroundAttachment();
    CheckVehicleSunShadowOffset();
    CheckAtlasTilesAndUvRemap();
    CheckAtlasSlotSelection();
    CheckVfxShadowAtlasRouting();
    if (failures)
        return 1;
    printf("shadow atlas 3ds ok\n");
    return 0;
}
