#ifndef GTASA_3DS_SHADOW_ATLAS_H
#define GTASA_3DS_SHADOW_ATLAS_H

#include <math.h>
#include <stdint.h>

enum {
    // Old 3DS shared silhouette atlas (128x128 RGB565 + D16 = 64 KiB VRAM).
    PORT_SHADOW_ATLAS_SIL_RES = 7,
    PORT_SHADOW_ATLAS_SIL_SIZE = 1 << PORT_SHADOW_ATLAS_SIL_RES,
    // Old 3DS shared soft-filtered shadow atlas (64x64 RGB565 = 8 KiB VRAM).
    PORT_SHADOW_ATLAS_SOFT_RES = 6,
    PORT_SHADOW_ATLAS_SOFT_SIZE = 1 << PORT_SHADOW_ATLAS_SOFT_RES,
    // New 3DS shared silhouette atlas (256x256 RGB565 + D16 = 256 KiB VRAM).
    PORT_SHADOW_ATLAS_NEW_SIL_RES = 8,
    PORT_SHADOW_ATLAS_NEW_SIL_SIZE = 1 << PORT_SHADOW_ATLAS_NEW_SIL_RES,
    // New 3DS shared soft-filtered shadow atlas (128x128 RGB565 = 32 KiB VRAM).
    PORT_SHADOW_ATLAS_NEW_SOFT_RES = 7,
    PORT_SHADOW_ATLAS_NEW_SOFT_SIZE = 1 << PORT_SHADOW_ATLAS_NEW_SOFT_RES,
    // Slot 0 holds CJ (with mounted bike); slots 1..5 hold nearby vehicles and peds.
    PORT_SHADOW_ATLAS_MAX_SLOTS = 6,
    // Stereo mode caps extra dynamic casters while preserving mono generation.
    PORT_SHADOW_ATLAS_STEREO_SLOTS = 4,
    // Per-shadow ground projection index cap so larger bike and car shadows never clip.
    PORT_SHADOW_MASKCOLOR_MAX_INDICES = 256,
};

// Maximum horizontal distances for dynamic vehicle and ped atlas casters.
static const float PORT_SHADOW_ATLAS_VEH_MAX_DIST = 32.0f;
static const float PORT_SHADOW_ATLAS_PED_MAX_DIST = 20.0f;

struct PortShadowAtlasTile {
    int silX;
    int silY;
    int silSize;
    int softX;
    int softY;
    int softSize;
};

struct PortShadowAtlasCandidate {
    int id;
    float distSqr;
    float radius;
    bool isVehicle;
    bool isPlayerVehicle;
    bool alreadyActive;
};

static inline int PortShadowAtlasSilRes(bool newModel)
{
    return newModel ? PORT_SHADOW_ATLAS_NEW_SIL_RES : PORT_SHADOW_ATLAS_SIL_RES;
}

static inline int PortShadowAtlasSoftRes(bool newModel)
{
    return newModel ? PORT_SHADOW_ATLAS_NEW_SOFT_RES : PORT_SHADOW_ATLAS_SOFT_RES;
}

static inline int PortShadowAtlasSilSize(bool newModel)
{
    return 1 << PortShadowAtlasSilRes(newModel);
}

static inline int PortShadowAtlasSoftSize(bool newModel)
{
    return 1 << PortShadowAtlasSoftRes(newModel);
}

// Return the quadtree tile rectangle for a shadow atlas slot (0..5) scaled by hardware model.
static inline PortShadowAtlasTile PortShadowAtlasGetTileForModel(int slot, bool newModel)
{
    static const PortShadowAtlasTile baseTiles[PORT_SHADOW_ATLAS_MAX_SLOTS] = {
        {0, 0, 64, 0, 0, 32},
        {64, 0, 64, 32, 0, 32},
        {0, 64, 64, 0, 32, 32},
        {64, 64, 32, 32, 32, 16},
        {96, 64, 32, 48, 32, 16},
        {64, 96, 32, 32, 48, 16},
    };
    const int idx = (slot < 0 || slot >= PORT_SHADOW_ATLAS_MAX_SLOTS) ? 0 : slot;
    PortShadowAtlasTile tile = baseTiles[idx];
    if (newModel) {
        tile.silX *= 2;
        tile.silY *= 2;
        tile.silSize *= 2;
        tile.softX *= 2;
        tile.softY *= 2;
        tile.softSize *= 2;
    }
    return tile;
}

// Return the Old 3DS base quadtree tile rectangle for a shadow atlas slot (0..5).
static inline PortShadowAtlasTile PortShadowAtlasGetTile(int slot)
{
    return PortShadowAtlasGetTileForModel(slot, false);
}

// Return half-texel-inset UV bounds so bilinear sampling stays inside each tile's black border.
static inline void PortShadowAtlasTileUvRectForModel(int slot, bool soft, bool newModel, float *u0, float *v0,
                                                     float *u1, float *v1)
{
    const PortShadowAtlasTile tile = PortShadowAtlasGetTileForModel(slot, newModel);
    const float atlasSize = (float)(soft ? PortShadowAtlasSoftSize(newModel) : PortShadowAtlasSilSize(newModel));
    const float x = (float)(soft ? tile.softX : tile.silX);
    const float y = (float)(soft ? tile.softY : tile.silY);
    const float size = (float)(soft ? tile.softSize : tile.silSize);
    const float invSize = 1.0f / atlasSize;
    *u0 = (x + 0.5f) * invSize;
    *v0 = (y + 0.5f) * invSize;
    *u1 = (x + size - 0.5f) * invSize;
    *v1 = (y + size - 0.5f) * invSize;
}

static inline void PortShadowAtlasTileUvRect(int slot, bool soft, float *u0, float *v0, float *u1, float *v1)
{
    PortShadowAtlasTileUvRectForModel(slot, soft, false, u0, v0, u1, v1);
}

// Clamp local [0, 1] shadow UVs and remap them into an atlas tile rectangle.
static inline void PortShadowAtlasRemapUv(float localU, float localV, float u0, float v0, float u1, float v1,
                                          float *outU, float *outV)
{
    if (localU < 0.0f)
        localU = 0.0f;
    else if (localU > 1.0f)
        localU = 1.0f;
    if (localV < 0.0f)
        localV = 0.0f;
    else if (localV > 1.0f)
        localV = 1.0f;
    *outU = u0 + localU * (u1 - u0);
    *outV = v0 + localV * (v1 - v0);
}

// Compute the minimal enclosing sphere containing two 3D bounding spheres.
static inline void PortShadowCombineSpheres(const float c1[3], float r1, const float c2[3], float r2,
                                            float outCenter[3], float *outRadius)
{
    if (r1 < 0.0f)
        r1 = 0.0f;
    if (r2 < 0.0f)
        r2 = 0.0f;
    const float dx = c2[0] - c1[0];
    const float dy = c2[1] - c1[1];
    const float dz = c2[2] - c1[2];
    const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (dist + r2 <= r1) {
        outCenter[0] = c1[0];
        outCenter[1] = c1[1];
        outCenter[2] = c1[2];
        *outRadius = r1;
        return;
    }
    if (dist + r1 <= r2) {
        outCenter[0] = c2[0];
        outCenter[1] = c2[1];
        outCenter[2] = c2[2];
        *outRadius = r2;
        return;
    }
    const float radius = 0.5f * (dist + r1 + r2);
    const float t = (dist > 1e-6f) ? ((radius - r1) / dist) : 0.0f;
    outCenter[0] = c1[0] + dx * t;
    outCenter[1] = c1[1] + dy * t;
    outCenter[2] = c1[2] + dz * t;
    *outRadius = radius;
}

// Build an orthonormal tilted sun-ray camera frame and exact ground projection quad.
static inline void PortShadowTiltedBasisAndQuad(const float sunToSky[3], const float worldCenter[3], float boundRadius,
                                                float heightAboveGround, float outRight[3], float outUp[3],
                                                float outAt[3], float outQuadCenter[2], float outForward[2],
                                                float outSide[2], float *outFrustumRadius)
{
    // Horizontal unit vector H points away from the sun in the shadow-cast direction.
    float hx = -sunToSky[0];
    float hy = -sunToSky[1];
    const float hLen = sqrtf(hx * hx + hy * hy);
    if (hLen > 1e-5f) {
        hx /= hLen;
        hy /= hLen;
    } else {
        hx = 0.0f;
        hy = 1.0f;
    }

    // Clamp effective sun elevation pitch between 30 deg (low sun) and 68 deg (noon).
    float sinPitch = sunToSky[2];
    if (sinPitch < 0.50f)
        sinPitch = 0.50f;
    else if (sinPitch > 0.92718385f)
        sinPitch = 0.92718385f;
    const float cosPitch = sqrtf(1.0f - sinPitch * sinPitch);

    // Right-handed RW frame matching SetupView: right x up = at.
    outRight[0] = hy;
    outRight[1] = -hx;
    outRight[2] = 0.0f;

    outUp[0] = -sinPitch * hx;
    outUp[1] = -sinPitch * hy;
    outUp[2] = -cosPitch;

    outAt[0] = cosPitch * hx;
    outAt[1] = cosPitch * hy;
    outAt[2] = -sinPitch;

    const float frustum = (boundRadius > 0.25f ? boundRadius : 0.25f) * 1.1f;
    *outFrustumRadius = frustum;

    if (heightAboveGround < 0.0f)
        heightAboveGround = 0.0f;
    const float invSin = 1.0f / sinPitch;
    const float cotPitch = cosPitch * invSin;
    const float groundShift = heightAboveGround * cotPitch;

    outQuadCenter[0] = worldCenter[0] + hx * groundShift;
    outQuadCenter[1] = worldCenter[1] + hy * groundShift;

    // Ground Forward points toward the sun (v=0 at +Forward, v=1 at -Forward).
    const float fwdLen = frustum * invSin;
    outForward[0] = -hx * fwdLen;
    outForward[1] = -hy * fwdLen;

    // Ground Side matches -outRight so u=0..1 maps 1:1 to camera width.
    outSide[0] = -hy * frustum;
    outSide[1] = hx * frustum;
}

// Compute sun-direction ground offset for static vehicle blob shadows outside atlas range.
static inline void PortVehicleSunShadowOffset(float sunX, float sunY, float sunZ, float vehHeight, bool isBike,
                                              float *outDx, float *outDy)
{
    if (sunZ <= 0.05f || vehHeight <= 0.0f) {
        *outDx = 0.0f;
        *outDy = 0.0f;
        return;
    }
    const float horizLen = sqrtf(sunX * sunX + sunY * sunY);
    if (horizLen <= 1e-5f) {
        *outDx = 0.0f;
        *outDy = 0.0f;
        return;
    }
    const float clampedSunZ = sunZ < 0.35f ? 0.35f : (sunZ > 1.0f ? 1.0f : sunZ);
    float shift = 0.42f * vehHeight * (horizLen / clampedSunZ);
    const float maxShiftByHeight = vehHeight * (isBike ? 0.55f : 0.65f);
    const float maxShiftHard = isBike ? 0.65f : 1.35f;
    const float maxShift = maxShiftByHeight < maxShiftHard ? maxShiftByHeight : maxShiftHard;
    if (shift > maxShift)
        shift = maxShift;
    const float scale = -shift / horizLen;
    *outDx = sunX * scale;
    *outDy = sunY * scale;
}

// Rank and select up to maxExtraSlots dynamic shadow atlas casters with active hysteresis.
static inline int PortShadowAtlasSelectSlots(const PortShadowAtlasCandidate *candidates, int numCandidates,
                                             int maxExtraSlots, int *outIndices)
{
    if (!candidates || !outIndices || numCandidates <= 0 || maxExtraSlots <= 0)
        return 0;
    const int limit = maxExtraSlots > (PORT_SHADOW_ATLAS_MAX_SLOTS - 1) ? (PORT_SHADOW_ATLAS_MAX_SLOTS - 1)
                                                                        : maxExtraSlots;
    const float vehMaxDistSqr = PORT_SHADOW_ATLAS_VEH_MAX_DIST * PORT_SHADOW_ATLAS_VEH_MAX_DIST;
    const float pedMaxDistSqr = PORT_SHADOW_ATLAS_PED_MAX_DIST * PORT_SHADOW_ATLAS_PED_MAX_DIST;

    float bestScores[PORT_SHADOW_ATLAS_MAX_SLOTS];
    int selected = 0;

    for (int i = 0; i < numCandidates; i++) {
        const PortShadowAtlasCandidate &cand = candidates[i];
        if (cand.distSqr < 0.0f)
            continue;
        const float maxDistSqr = cand.isVehicle ? vehMaxDistSqr : pedMaxDistSqr;
        if (!cand.isPlayerVehicle && cand.distSqr > maxDistSqr)
            continue;

        float score;
        if (cand.isPlayerVehicle) {
            score = -1.0f;
        } else {
            const float sizeWeight = cand.radius > 1.0f ? cand.radius : 1.0f;
            score = cand.distSqr / sizeWeight;
            if (!cand.isVehicle)
                score *= 1.35f;
            if (cand.alreadyActive)
                score *= 0.85f;
        }

        // Insert into sorted top-K list, breaking exact ties by candidate index.
        int pos = selected;
        while (pos > 0 && score < bestScores[pos - 1])
            pos--;
        if (pos >= limit)
            continue;
        if (selected < limit)
            selected++;
        for (int j = selected - 1; j > pos; j--) {
            bestScores[j] = bestScores[j - 1];
            outIndices[j] = outIndices[j - 1];
        }
        bestScores[pos] = score;
        outIndices[pos] = i;
    }
    return selected;
}

#endif
