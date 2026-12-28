// Host unit tests for per-sector visibility cache invalidation, bloom tracking, and screening parity.
#include "vis_sector_cache_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                                               \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

uint32_t rngState = 0x5EED1234u;

uint32_t NextU32()
{
    rngState = rngState * 1664525u + 1013904223u;
    return rngState;
}

float RandRange(float lo, float hi)
{
    const float t = (float)(NextU32() & 0xFFFFu) / 65535.0f;
    return lo + t * (hi - lo);
}

struct MockFrustum {
    float camX;
    float camY;
    float camZ;
    float fwdX;
    float fwdY;
    float fwdZ;
    float rightX;
    float rightY;
    float rightZ;
    float upX;
    float upY;
    float upZ;
    float nearZ;
    float farZ;
    float cosH;
    float negSinH;
    float cosV;
    float negSinV;

    void Init(float cx, float cy, float cz, float yaw)
    {
        camX = cx;
        camY = cy;
        camZ = cz;
        fwdX = cosf(yaw);
        fwdY = sinf(yaw);
        fwdZ = 0.0f;
        rightX = sinf(yaw);
        rightY = -cosf(yaw);
        rightZ = 0.0f;
        upX = 0.0f;
        upY = 0.0f;
        upZ = 1.0f;
        nearZ = 0.9f;
        farZ = 600.0f;
        cosH = 0.70710678f;
        negSinH = -0.70710678f;
        cosV = 0.8f;
        negSinV = -0.6f;
    }

    bool operator()(float cx, float cy, float cz, float r) const
    {
        const float dx = cx - camX;
        const float dy = cy - camY;
        const float dz = cz - camZ;
        const float y = dx * fwdX + dy * fwdY + dz * fwdZ;
        if (y + r < nearZ || y - r > farZ)
            return false;
        const float x = dx * rightX + dy * rightY + dz * rightZ;
        if (fabsf(x) * cosH + y * negSinH > r)
            return false;
        const float z = dx * upX + dy * upY + dz * upZ;
        if (fabsf(z) * cosV + y * negSinV > r)
            return false;
        return true;
    }
};

void CheckStructSizes()
{
    CHECK(sizeof(PortVisHotDist) == 16);
    CHECK(sizeof(PortVisHotSphere) == 16);
    CHECK(sizeof(PortVisSectorSlot) == 64);
}

void CheckArenaLifecycle()
{
    PortVisSectorArena<64, 8, 4, 10> arena;
    memset(&arena, 0, sizeof(arena));

    const PortVisSectorSlot *outSlot = NULL;
    const PortVisHotDist *outHotDist = NULL;
    const PortVisHotSphere *outHotSphere = NULL;
    const PortVisMeta *outMeta = NULL;
    const uint8_t *outOrig = NULL;
    CHECK(!arena.Lookup(3, outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(!arena.Lookup(-1, outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(!arena.Lookup(64, outSlot, outHotDist, outHotSphere, outMeta, outOrig));

    // Empty sector records a valid empty sentinel without consuming arena entries.
    uint16_t slotIdx = PORT_VIS_SLOT_INVALID;
    PortVisHotDist *hotDistDst = NULL;
    PortVisHotSphere *hotSphereDst = NULL;
    PortVisMeta *metaDst = NULL;
    uint8_t *origDst = NULL;
    CHECK(arena.BeginFill(5, 0, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(hotDistDst == NULL && hotSphereDst == NULL && metaDst == NULL && origDst == NULL);
    CHECK(arena.Lookup(5, outSlot, outHotDist, outHotSphere, outMeta, outOrig) && outSlot == NULL &&
          outHotDist == NULL);
    CHECK(arena.slotCount == 0 && arena.entryCount == 0);

    // Oversized sector returns false so caller falls back safely.
    CHECK(!arena.BeginFill(7, 11, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(!arena.Lookup(7, outSlot, outHotDist, outHotSphere, outMeta, outOrig));

    int dummy[12];
    CHECK(arena.BeginFill(1, 3, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst) && hotDistDst != NULL);
    for (int i = 0; i < 3; i++) {
        memset(&hotDistDst[i], 0, sizeof(hotDistDst[i]));
        memset(&hotSphereDst[i], 0, sizeof(hotSphereDst[i]));
        memset(&metaDst[i], 0, sizeof(metaDst[i]));
        hotDistDst[i].baseLodDist = 100.0f + (float)i;
        hotSphereDst[i].cx = (float)i * 10.0f;
        hotSphereDst[i].r = 5.0f;
        metaDst[i].entity = &dummy[i];
        origDst[i] = (uint8_t)i;
    }
    arena.CommitFill(slotIdx, 3);

    CHECK(arena.BeginFill(2, 4, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst) && hotDistDst != NULL);
    for (int i = 0; i < 4; i++) {
        memset(&hotDistDst[i], 0, sizeof(hotDistDst[i]));
        memset(&hotSphereDst[i], 0, sizeof(hotSphereDst[i]));
        memset(&metaDst[i], 0, sizeof(metaDst[i]));
        hotDistDst[i].baseLodDist = 200.0f + (float)i;
        metaDst[i].entity = &dummy[3 + i];
        origDst[i] = (uint8_t)i;
    }
    arena.CommitFill(slotIdx, 2);

    CHECK(arena.Lookup(1, outSlot, outHotDist, outHotSphere, outMeta, outOrig) && outSlot->count == 3 &&
          outSlot->normalCount == 3 && outMeta[0].entity == &dummy[0] && outHotDist[2].baseLodDist == 102.0f &&
          outSlot->maxLodDist == 102.0f && outSlot->maxEntryR == 5.0f);
    CHECK(arena.Lookup(2, outSlot, outHotDist, outHotSphere, outMeta, outOrig) && outSlot->count == 4 &&
          outSlot->normalCount == 2 && outMeta[3].entity == &dummy[6]);

    // Find three keys sharing a hash bucket to exercise backward-shift deletion.
    int colliding[3] = {-1, -1, -1};
    int found = 0;
    const unsigned targetBucket = arena.HashIndex(10);
    for (int k = 10; k < 64 && found < 3; k++) {
        if (arena.HashIndex(k) == targetBucket)
            colliding[found++] = k;
    }
    CHECK(found == 3);
    arena.Reset();
    for (int i = 0; i < 3; i++)
        CHECK(arena.BeginFill(colliding[i], 0, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    arena.Invalidate(colliding[0]);
    CHECK(!arena.Lookup(colliding[0], outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(arena.Lookup(colliding[1], outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(arena.Lookup(colliding[2], outSlot, outHotDist, outHotSphere, outMeta, outOrig));

    // Reaching 75% hash load (6 of 8 buckets) resets the arena cleanly.
    arena.Reset();
    for (int k = 0; k < 6; k++)
        CHECK(arena.BeginFill(k, 0, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.usedBuckets == 6);
    CHECK(arena.BeginFill(20, 0, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.usedBuckets == 1);
    CHECK(!arena.Lookup(0, outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(arena.Lookup(20, outSlot, outHotDist, outHotSphere, outMeta, outOrig));

    // Overflowing EntryCap resets cleanly while preserving the newly reserved sector.
    arena.Reset();
    CHECK(arena.BeginFill(1, 6, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.BeginFill(2, 5, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(!arena.Lookup(1, outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(arena.Lookup(2, outSlot, outHotDist, outHotSphere, outMeta, outOrig) && outSlot->count == 5);

    // Overflowing MaxSlots also resets cleanly.
    arena.Reset();
    CHECK(arena.BeginFill(10, 1, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.BeginFill(11, 1, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.BeginFill(12, 1, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.BeginFill(13, 1, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst));
    CHECK(arena.slotCount == 4);
    CHECK(arena.BeginFill(14, 1, slotIdx, hotDistDst, hotSphereDst, metaDst, origDst) && arena.slotCount == 1);
    CHECK(!arena.Lookup(10, outSlot, outHotDist, outHotSphere, outMeta, outOrig));
    CHECK(arena.Lookup(14, outSlot, outHotDist, outHotSphere, outMeta, outOrig) && outSlot->count == 1);
}

void CheckSeenSet()
{
    PortVisSeenSet seen;
    memset(&seen, 0, sizeof(seen));
    seen.Clear();

    int objs[400];
    bool needFallback = false;
    CHECK(!seen.Contains(&objs[0]));
    CHECK(seen.TryInsert(&objs[0], needFallback) && !needFallback);
    CHECK(seen.Contains(&objs[0]));
    CHECK(!seen.TryInsert(&objs[0], needFallback) && !needFallback);
    CHECK(!seen.Contains(&objs[1]));
    seen.Clear();
    CHECK(!seen.Contains(&objs[0]) && seen.count == 0 && !seen.overflowed);

    // Exercise sparse clear boundary at 192 entries.
    for (int i = 0; i < (int)PortVisSeenSet::SPARSE_CLEAR_LIMIT; i++)
        CHECK(seen.TryInsert(&objs[i], needFallback) && !needFallback);
    CHECK(seen.count == PortVisSeenSet::SPARSE_CLEAR_LIMIT);
    seen.Clear();
    for (int i = 0; i < (int)PortVisSeenSet::SPARSE_CLEAR_LIMIT; i++)
        CHECK(!seen.Contains(&objs[i]));

    // Exercise dense clear path (193 entries), exact cap (384), and overflow (385).
    for (int i = 0; i < (int)PortVisSeenSet::MAX_EXACT; i++) {
        CHECK(seen.TryInsert(&objs[i], needFallback) && !needFallback);
        CHECK(seen.Contains(&objs[i]));
    }
    CHECK(!seen.overflowed && seen.count == PortVisSeenSet::MAX_EXACT);
    // Re-inserting an already present entry at capacity stays exact without overflowing.
    CHECK(!seen.TryInsert(&objs[17], needFallback) && !needFallback);
    CHECK(!seen.overflowed);
    // Inserting the 385th unique entity flips overflowed and requests scan-code fallback.
    CHECK(seen.TryInsert(&objs[384], needFallback) && needFallback && seen.overflowed);
    CHECK(!seen.Contains(&objs[0]));
    seen.Clear();
    CHECK(!seen.overflowed && seen.count == 0);
}

void CheckLodBloom()
{
    PortLodRenderedBloom bloom;
    bloom.Clear();

    int lodA = 0, lodB = 0;
    CHECK(!bloom.MayHaveRendered(&lodA));
    CHECK(!bloom.ContainsExact(&lodA));
    CHECK(!bloom.SectorMayHaveRendered(5, 5));

    // Incrementing from 0 to 1 marks the LOD and its sector range active.
    bloom.OnAdd(&lodA, 0, 1, 4, 5, 6, 7, true);
    CHECK(bloom.activeCount == 1 && bloom.MayHaveRendered(&lodA) && bloom.ContainsExact(&lodA));
    CHECK(bloom.active[0].isNormalLod == 1);
    CHECK(bloom.SectorMayHaveRendered(4, 6) && bloom.SectorMayHaveRendered(5, 7));
    CHECK(!bloom.SectorMayHaveRendered(10, 10));
    bloom.OnAdd(&lodA, 1, 2, 4, 5, 6, 7, true);
    CHECK(bloom.activeCount == 1);

    // Negative counter (LOD_CHILD_CANNOT_RENDER = -128) incrementing to -127 stays inactive.
    bloom.OnAdd(&lodB, -128, -127, 10, 10, 10, 10, false);
    CHECK(bloom.activeCount == 1 && !bloom.SectorMayHaveRendered(10, 10));

    // Unreset LOD persists across EndFrame.
    bloom.EndFrame();
    CHECK(bloom.activeCount == 1 && bloom.MayHaveRendered(&lodA) && bloom.SectorMayHaveRendered(4, 6));

    // Resetting lodA while lodB stays active rebuilds bloom without saturation.
    bloom.OnAdd(&lodB, 0, 1, 12, 12, 14, 14, false);
    CHECK(bloom.activeCount == 2 && bloom.MayHaveRendered(&lodB) && bloom.SectorMayHaveRendered(12, 14));
    bloom.OnReset(&lodA, 2);
    CHECK(bloom.activeCount == 1);
    bloom.EndFrame();
    CHECK(bloom.MayHaveRendered(&lodB) && bloom.SectorMayHaveRendered(12, 14));
    CHECK(!bloom.SectorMayHaveRendered(4, 6));
    if (PortLodRenderedBloom::BitIndex(&lodA) != PortLodRenderedBloom::BitIndex(&lodB))
        CHECK(!bloom.MayHaveRendered(&lodA));

    // Force a bloom bit collision and verify ContainsExact rejects the non-member.
    char pool[32768];
    const unsigned targetBit = PortLodRenderedBloom::BitIndex(&lodB);
    const void *collider = NULL;
    for (int offset = 8; offset < 32768; offset += 8) {
        const void *cand = &pool[offset];
        if (cand != &lodB && PortLodRenderedBloom::BitIndex(cand) == targetBit) {
            collider = cand;
            break;
        }
    }
    CHECK(collider != NULL);
    CHECK(bloom.MayHaveRendered(collider));
    CHECK(!bloom.ContainsExact(collider));

    bloom.OnReset(&lodB, 1);
    CHECK(bloom.activeCount == 0);
    bloom.EndFrame();
    CHECK(!bloom.MayHaveRendered(&lodA) && !bloom.MayHaveRendered(&lodB));
    CHECK(!bloom.SectorMayHaveRendered(12, 14));

    // Overflowing MAX_ACTIVE falls back conservatively until activeCount drains to zero.
    int many[PortLodRenderedBloom::MAX_ACTIVE + 4];
    for (unsigned i = 0; i < PortLodRenderedBloom::MAX_ACTIVE + 2; i++)
        bloom.OnAdd(&many[i], 0, 1, 1, 1, 1, 1, true);
    CHECK(bloom.overflowed && bloom.SectorMayHaveRendered(25, 25) && bloom.ContainsExact(&lodA));
    for (unsigned i = 0; i < PortLodRenderedBloom::MAX_ACTIVE + 2; i++)
        bloom.OnReset(&many[i], 1);
    bloom.EndFrame();
    CHECK(!bloom.overflowed && bloom.activeCount == 0 && !bloom.SectorMayHaveRendered(25, 25));
}

void CheckWholeSectorSkipSoundness()
{
    for (int trial = 0; trial < 500; trial++) {
        const uint16_t n = (uint16_t)(1 + (NextU32() % 24));
        PortVisHotDist hotDist[24];
        PortVisHotSphere hotSphere[24];
        const float baseX = RandRange(-1500.0f, 1500.0f);
        const float baseY = RandRange(-1500.0f, 1500.0f);
        const float baseZ = RandRange(0.0f, 100.0f);
        for (uint16_t i = 0; i < n; i++) {
            hotSphere[i].cx = baseX + RandRange(-25.0f, 25.0f);
            hotSphere[i].cy = baseY + RandRange(-25.0f, 25.0f);
            hotSphere[i].cz = baseZ + RandRange(-15.0f, 15.0f);
            hotSphere[i].r = RandRange(1.0f, 40.0f);
            hotDist[i].lodX = hotSphere[i].cx + RandRange(-15.0f, 15.0f);
            hotDist[i].lodY = hotSphere[i].cy + RandRange(-15.0f, 15.0f);
            hotDist[i].lodZ = hotSphere[i].cz + RandRange(-10.0f, 10.0f);
            hotDist[i].baseLodDist = RandRange(20.0f, 400.0f);
        }

        PortVisSectorSlot slot;
        memset(&slot, 0, sizeof(slot));
        slot.count = n;
        slot.normalCount = n;
        PortVisComputeNormalBounds(slot, hotDist, hotSphere);

        PortVisFrameParams params;
        params.camX = baseX + RandRange(-800.0f, 800.0f);
        params.camY = baseY + RandRange(-800.0f, 800.0f);
        params.camZ = baseZ + RandRange(-100.0f, 150.0f);
        params.lodDistMult = RandRange(0.5f, 1.8f);
        params.bigLodDistMult = params.lodDistMult / 0.65f;
        params.farClip = RandRange(150.0f, 900.0f);
        params.lowLodDistScale = RandRange(0.8f, 2.2f);
        params.streamMargin = 50.0f + RandRange(0.0f, 40.0f);
        params.currArea = 0;
        params.clockHour = 12;
        params.renderTunnels = true;
        params.renderOutsideTunnels = true;
        params.streamingDisabled = false;

        MockFrustum frustum;
        frustum.Init(params.camX, params.camY, params.camZ, RandRange(-3.14159f, 3.14159f));

        const bool bLod = (trial & 1) != 0;
        if (PortVisNormalPartitionOutOfRange(slot, params, bLod)) {
            for (uint16_t i = 0; i < n; i++) {
                float lodDist = 0.0f, distSq = 0.0f;
                const PortVisFastResult r =
                    bLod ? PortVisScreenLodHot(hotDist[i], hotSphere[i], params, false, frustum, lodDist, distSq)
                         : PortVisScreenNearHot(hotDist[i], hotSphere[i], params, frustum, lodDist, distSq);
                CHECK(r == PORT_VIS_FAST_REJECT_DIST);
            }
        }
    }
}

// Fuzzes 50,000 entities for AABB frustum/distance classification and TestMasked parity (0.6 aspect).
void CheckFrustumAABBAndMaskedFuzz()
{
    int entitiesTested = 0;
    while (entitiesTested < 50000) {
        const float camX = RandRange(-2000.0f, 2000.0f);
        const float camY = RandRange(-2000.0f, 2000.0f);
        const float camZ = RandRange(0.0f, 200.0f);
        const float yaw = RandRange(-3.14159f, 3.14159f);
        const float pitch = RandRange(-0.5f, 0.5f);
        const float cy = cosf(yaw), sy = sinf(yaw);
        const float cp = cosf(pitch), sp = sinf(pitch);

        // Camera basis: right, forward (y), up (z), orthonormal.
        const float rx = cy, ry = sy, rz = 0.0f;
        const float fx = -sy * cp, fy = cy * cp, fz = sp;
        const float ux = sy * sp, uy = -cy * sp, uz = cp;

        // Inverse matrix rows are camera axes; translation is -dot(axis, cam).
        const float p0 = -(rx * camX + ry * camY + rz * camZ);
        const float p1 = -(fx * camX + fy * camY + fz * camZ);
        const float p2 = -(ux * camX + uy * camY + uz * camZ);

        const float cosH = 0.70710678f;
        const float negSinH = -0.70710678f;
        const float aspect = 240.0f / 400.0f;  // 0.6 non-unit vertical plane normals.
        const float cosV = cosH * aspect;
        const float negSinV = negSinH * aspect;

        const float localN[4][3] = {
            {cosH, negSinH, 0.0f},
            {-cosH, negSinH, 0.0f},
            {0.0f, negSinV, -cosV},
            {0.0f, negSinV, cosV},
        };
        float wnX[4], wnY[4], wnZ[4], wOff[4];
        for (int i = 0; i < 4; i++) {
            wnX[i] = rx * localN[i][0] + fx * localN[i][1] + ux * localN[i][2];
            wnY[i] = ry * localN[i][0] + fy * localN[i][1] + uy * localN[i][2];
            wnZ[i] = rz * localN[i][0] + fz * localN[i][1] + uz * localN[i][2];
            wOff[i] = wnX[i] * camX + wnY[i] * camY + wnZ[i] * camZ;
        }

        PortFrustumSnapshot snap;
        snap.LoadRaw(rx, ry, rz, p0, fx, fy, fz, p1, ux, uy, uz, p2, 0.9f, 500.0f, cosH, negSinH, cosV, negSinV, wnX,
                     wnY, wnZ, wOff);

        // Generate a random sector of 25 entities.
        const uint16_t n = 25;
        PortVisHotDist hd[25];
        PortVisHotSphere hs[25];
        const float secX = camX + RandRange(-600.0f, 600.0f);
        const float secY = camY + RandRange(-600.0f, 600.0f);
        const float secZ = camZ + RandRange(-80.0f, 120.0f);
        for (uint16_t i = 0; i < n; i++) {
            hs[i].cx = secX + RandRange(-30.0f, 30.0f);
            hs[i].cy = secY + RandRange(-30.0f, 30.0f);
            hs[i].cz = secZ + RandRange(-20.0f, 20.0f);
            hs[i].r = RandRange(1.0f, 35.0f);
            hd[i].lodX = hs[i].cx + RandRange(-10.0f, 10.0f);
            hd[i].lodY = hs[i].cy + RandRange(-10.0f, 10.0f);
            hd[i].lodZ = hs[i].cz + RandRange(-10.0f, 10.0f);
            hd[i].baseLodDist = RandRange(40.0f, 350.0f);
        }

        PortVisSectorSlot slot;
        memset(&slot, 0, sizeof(slot));
        slot.count = n;
        slot.normalCount = n;
        PortVisComputeNormalBounds(slot, hd, hs);

        uint8_t mask = 0u;
        const PortVisFrustumClass cls =
            snap.TestAABB(slot.minX, slot.minY, slot.minZ, slot.maxX, slot.maxY, slot.maxZ, slot.maxEntryR, mask);

        for (uint16_t i = 0; i < n; i++) {
            const bool full = snap.Test(hs[i].cx, hs[i].cy, hs[i].cz, hs[i].r);
            if (cls == PORT_VIS_FRUSTUM_OUTSIDE) {
                CHECK(!full);
            } else if (cls == PORT_VIS_FRUSTUM_ALL_INSIDE) {
                CHECK(mask == 0u);
                CHECK(full);
            } else {
                CHECK(snap.TestMasked(hs[i].cx, hs[i].cy, hs[i].cz, hs[i].r, mask) == full);
            }
        }
        entitiesTested += n;
    }
}

struct GateDummyKey {
    uint32_t a;
    uint32_t b;
};

void CheckStaticCaptureGate()
{
    PortStaticCaptureGate<GateDummyKey> gate;
    gate.Reset();

    const GateDummyKey k1 = {1, 2};
    const GateDummyKey k2 = {1, 3};

    // Moving frame N: do not capture.
    CHECK(!gate.ShouldCapture(k1));
    // Stationary frame N+1 (matches N): capture now.
    CHECK(gate.ShouldCapture(k1));
    // Camera moves on frame N+2: do not capture.
    CHECK(!gate.ShouldCapture(k2));
    // Stationary again on frame N+3: capture now.
    CHECK(gate.ShouldCapture(k2));
    // Reset clears previous key.
    gate.Reset();
    CHECK(!gate.ShouldCapture(k2));
}

enum RefExpectation {
    REF_REJECT_AREA_TUNNEL,
    REF_REJECT_DIST,
    REF_REJECT_FRUSTUM,
    REF_TIME_OUT_OF_RANGE,
    REF_MUST_VISIT_ENTITY
};

RefExpectation RefNearDecision(const PortVisHotDist &hd, const PortVisHotSphere &hs, const PortVisMeta &m,
                               const PortVisFrameParams &p, const MockFrustum &frustum, float &outLodDist,
                               float &outDistSq)
{
    const uint16_t flags = m.Flags();
    if (flags & PORT_VIS_FLAG_SPECIAL)
        return REF_MUST_VISIT_ENTITY;
    if (flags & PORT_VIS_FLAG_TIME_MODEL) {
        if (!(flags & PORT_VIS_FLAG_TIME_SIMPLE))
            return REF_MUST_VISIT_ENTITY;
        if (!PortVisIsTimeInRange(p.clockHour, m.TimeOn(), m.TimeOff()))
            return REF_TIME_OUT_OF_RANGE;
    }
    const uint8_t areaCode = m.AreaCode();
    if (areaCode != p.currArea && areaCode != PORT_VIS_AREA_ALL)
        return REF_REJECT_AREA_TUNNEL;
    if (!(flags & PORT_VIS_FLAG_TUNNEL_TRANS)) {
        if (!p.renderTunnels && (flags & PORT_VIS_FLAG_TUNNEL))
            return REF_REJECT_AREA_TUNNEL;
        if (!p.renderOutsideTunnels && !(flags & PORT_VIS_FLAG_TUNNEL))
            return REF_REJECT_AREA_TUNNEL;
    }
    const bool isTopLevelBigLod = !(flags & PORT_VIS_FLAG_HAS_LOD) && (flags & PORT_VIS_FLAG_BIG_BUILDING);
    float lodDist = hd.baseLodDist * (isTopLevelBigLod ? p.bigLodDistMult : p.lodDistMult);
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    if (isTopLevelBigLod)
        lodDist *= p.lowLodDistScale;
    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    if (maxDist <= 0.0f || distSq >= (maxDist + 0.01f) * (maxDist + 0.01f))
        return REF_REJECT_DIST;
    outLodDist = lodDist;
    outDistSq = distSq;
    if (frustum(hs.cx, hs.cy, hs.cz, hs.r))
        return REF_MUST_VISIT_ENTITY;
    if (flags & PORT_VIS_FLAG_MULTI_LOD_PARENT)
        return REF_MUST_VISIT_ENTITY;
    if (flags & PORT_VIS_FLAG_PRERENDER_FX) {
        if (flags & PORT_VIS_FLAG_HAS_LOD)
            return REF_MUST_VISIT_ENTITY;
        if (fabsf(dx) < 30.0f && fabsf(dy) < 30.0f)
            return REF_MUST_VISIT_ENTITY;
    }
    return REF_REJECT_FRUSTUM;
}

void CheckScreeningParity()
{
    int entities[64];
    PortLodRenderedBloom bloom;
    bloom.Clear();
    bloom.OnAdd(&entities[5], 0, 1, 2, 2, 2, 2, false);

    // Explicit time-window edge checks including overnight wrap.
    CHECK(PortVisIsTimeInRange(20, 20, 6));
    CHECK(PortVisIsTimeInRange(5, 20, 6));
    CHECK(!PortVisIsTimeInRange(6, 20, 6));
    CHECK(!PortVisIsTimeInRange(19, 20, 6));
    CHECK(PortVisIsTimeInRange(12, 8, 18));
    CHECK(!PortVisIsTimeInRange(18, 8, 18));

    for (int trial = 0; trial < 2000; trial++) {
        PortVisFrameParams params;
        params.camX = RandRange(-2000.0f, 2000.0f);
        params.camY = RandRange(-2000.0f, 2000.0f);
        params.camZ = RandRange(0.0f, 300.0f);
        params.lodDistMult = RandRange(0.5f, 1.8f);
        params.bigLodDistMult = params.lodDistMult / 0.65f;
        params.farClip = RandRange(150.0f, 900.0f);
        params.lowLodDistScale = RandRange(0.8f, 2.2f);
        params.streamMargin = 50.0f + RandRange(0.0f, 40.0f);
        params.currArea = (uint8_t)(NextU32() % 4);
        params.clockHour = (uint8_t)(NextU32() % 24);
        params.renderTunnels = (NextU32() & 1u) != 0;
        params.renderOutsideTunnels = (NextU32() & 1u) != 0;
        params.streamingDisabled = (NextU32() & 1u) != 0;

        MockFrustum frustum;
        frustum.Init(params.camX, params.camY, params.camZ, RandRange(-3.14159f, 3.14159f));

        PortVisHotDist hd;
        PortVisHotSphere hs;
        PortVisMeta m;
        memset(&hd, 0, sizeof(hd));
        memset(&hs, 0, sizeof(hs));
        memset(&m, 0, sizeof(m));
        m.entity = &entities[NextU32() % 64];
        hd.lodX = params.camX + RandRange(-600.0f, 600.0f);
        hd.lodY = params.camY + RandRange(-600.0f, 600.0f);
        hd.lodZ = params.camZ + RandRange(-100.0f, 100.0f);
        hs.cx = hd.lodX + RandRange(-20.0f, 20.0f);
        hs.cy = hd.lodY + RandRange(-20.0f, 20.0f);
        hs.cz = hd.lodZ + RandRange(-10.0f, 10.0f);
        hs.r = RandRange(1.0f, 80.0f);
        hd.baseLodDist = RandRange(20.0f, 450.0f);
        uint16_t flags = (uint16_t)(NextU32() & 0x0FFFu);
        if (!(flags & PORT_VIS_FLAG_TIME_MODEL))
            flags &= (uint16_t)~PORT_VIS_FLAG_TIME_SIMPLE;
        uint8_t areaCode = ((NextU32() % 6) == 0) ? PORT_VIS_AREA_ALL : (uint8_t)(NextU32() % 4);
        const uint8_t timeOn = (uint8_t)(NextU32() % 24);
        const uint8_t timeOff = (uint8_t)(NextU32() % 24);
        m.packed = PortVisMeta::Pack(flags, areaCode, timeOn, timeOff);

        CHECK(m.Flags() == flags && m.AreaCode() == areaCode && m.TimeOn() == timeOn && m.TimeOff() == timeOff);

        // Near building screening parity.
        float gotLod = 0.0f, gotDistSq = 0.0f;
        float refLod = 0.0f, refDistSq = 0.0f;
        const PortVisFastResult got = PortVisScreenNearEntry(hd, hs, m, params, frustum, gotLod, gotDistSq);
        const RefExpectation ref = RefNearDecision(hd, hs, m, params, frustum, refLod, refDistSq);

        if (ref == REF_REJECT_AREA_TUNNEL)
            CHECK(got == PORT_VIS_FAST_REJECT_AREA_TUNNEL);
        else if (ref == REF_REJECT_DIST)
            CHECK(got == PORT_VIS_FAST_REJECT_DIST);
        else if (ref == REF_REJECT_FRUSTUM)
            CHECK(got == PORT_VIS_FAST_REJECT_FRUSTUM);
        else if (ref == REF_TIME_OUT_OF_RANGE)
            CHECK(got == PORT_VIS_FAST_TIME_OUT_OF_RANGE);
        else
            CHECK(got == PORT_VIS_FAST_PASS_ON_SCREEN || got == PORT_VIS_FAST_FALLBACK);

        if (got == PORT_VIS_FAST_PASS_ON_SCREEN) {
            CHECK(gotLod == refLod);
            CHECK(gotDistSq == refDistSq);
            CHECK(frustum(hs.cx, hs.cy, hs.cz, hs.r));
        }

        // Hot near screening matches full near screening whenever PortVisIsNormalNear holds.
        if (PortVisIsNormalNear(flags, areaCode) && params.currArea == 0 && params.renderOutsideTunnels) {
            float hotLod = 0.0f, hotDistSq = 0.0f;
            const PortVisFastResult hotRes = PortVisScreenNearHot(hd, hs, params, frustum, hotLod, hotDistSq);
            CHECK(hotRes == got);
            if (hotRes == PORT_VIS_FAST_PASS_ON_SCREEN) {
                CHECK(hotLod == gotLod);
                CHECK(hotDistSq == gotDistSq);
            }
        }

        // LOD screening: area rejection runs before time/special; priority off-screen returns OFFSCREEN_PRIORITY.
        const bool bPriority = (NextU32() & 1u) != 0;
        const PortVisFastResult lodRes =
            PortVisScreenLodEntry(hd, hs, m, params, bloom, bPriority, frustum, gotLod, gotDistSq);
        if (areaCode != params.currArea && areaCode != PORT_VIS_AREA_ALL) {
            CHECK(lodRes == PORT_VIS_FAST_REJECT_AREA_TUNNEL);
        } else if (flags & PORT_VIS_FLAG_SPECIAL) {
            CHECK(lodRes == PORT_VIS_FAST_FALLBACK);
        } else if (flags & PORT_VIS_FLAG_TIME_MODEL) {
            if (!(flags & PORT_VIS_FLAG_TIME_SIMPLE))
                CHECK(lodRes == PORT_VIS_FAST_FALLBACK);
            else if (!PortVisIsTimeInRange(params.clockHour, timeOn, timeOff))
                CHECK(lodRes == PORT_VIS_FAST_TIME_OUT_OF_RANGE);
        } else if ((flags & PORT_VIS_FLAG_HAS_LOD_CHILDREN) && bloom.MayHaveRendered(m.entity) &&
                   bloom.ContainsExact(m.entity)) {
            CHECK(lodRes == PORT_VIS_FAST_FALLBACK);
        } else if (lodRes == PORT_VIS_FAST_REJECT_FRUSTUM) {
            CHECK(!frustum(hs.cx, hs.cy, hs.cz, hs.r));
            CHECK(!(flags & PORT_VIS_FLAG_MULTI_LOD_PARENT));
            CHECK(!(bPriority && !params.streamingDisabled));
        } else if (lodRes == PORT_VIS_FAST_OFFSCREEN_PRIORITY) {
            CHECK(!frustum(hs.cx, hs.cy, hs.cz, hs.r));
            CHECK(bPriority && !params.streamingDisabled);
            CHECK(!(flags & PORT_VIS_FLAG_MULTI_LOD_PARENT));
        } else if (lodRes == PORT_VIS_FAST_PASS_ON_SCREEN) {
            CHECK(frustum(hs.cx, hs.cy, hs.cz, hs.r));
        }

        // Hot LOD screening matches full LOD screening for normal non-bloom entries.
        if (PortVisIsNormalLod(flags, areaCode) && params.currArea == 0 && params.renderOutsideTunnels &&
            !((flags & PORT_VIS_FLAG_HAS_LOD_CHILDREN) && bloom.MayHaveRendered(m.entity) &&
              bloom.ContainsExact(m.entity))) {
            float hotLod = 0.0f, hotDistSq = 0.0f;
            const PortVisFastResult hotRes =
                PortVisScreenLodHot(hd, hs, params, bPriority, frustum, hotLod, hotDistSq);
            CHECK(hotRes == lodRes);
            if (hotRes == PORT_VIS_FAST_PASS_ON_SCREEN || hotRes == PORT_VIS_FAST_OFFSCREEN_PRIORITY) {
                CHECK(hotLod == gotLod);
                CHECK(hotDistSq == gotDistSq);
            }
        }
    }
}

void CheckBigLodDistMultiplierDecoupled()
{
    PortVisFrameParams params;
    memset(&params, 0, sizeof(params));
    params.lodDistMult = 0.65f;
    params.bigLodDistMult = 1.0f;
    params.farClip = 800.0f;
    params.lowLodDistScale = 1.0f;
    params.streamMargin = 0.0f;
    params.currArea = 0;
    params.clockHour = 12;
    params.renderTunnels = true;
    params.renderOutsideTunnels = true;

    MockFrustum frustum;
    frustum.Init(0.0f, 0.0f, 0.0f, 0.0f);

    PortVisHotDist hd = {400.0f, 0.0f, 0.0f, 500.0f};
    PortVisHotSphere hs = {400.0f, 0.0f, 0.0f, 10.0f};
    PortLodRenderedBloom bloom;
    bloom.Clear();

    int obj = 0;
    PortVisMeta detailWithLod = {&obj, NULL, &obj, PortVisMeta::Pack(PORT_VIS_FLAG_HAS_LOD, 0, 0, 24)};
    PortVisMeta bigTopLevelLod = {&obj, NULL, NULL, PortVisMeta::Pack(PORT_VIS_FLAG_BIG_BUILDING, 0, 0, 24)};
    PortVisMeta bigWithParentLod = {
        &obj, NULL, &obj, PortVisMeta::Pack(PORT_VIS_FLAG_BIG_BUILDING | PORT_VIS_FLAG_HAS_LOD, 0, 0, 24)};

    float lodDist = 0.0f, distSq = 0.0f;
    // At 400 m with baseLodDist 500 m, lodDistMult 0.65 gives 325 m (rejected) while bigLodDistMult 1.0 gives 500 m (accepted).
    CHECK(PortVisScreenNearEntry(hd, hs, detailWithLod, params, frustum, lodDist, distSq) == PORT_VIS_FAST_REJECT_DIST);
    CHECK(PortVisScreenNearEntry(hd, hs, bigWithParentLod, params, frustum, lodDist, distSq) ==
          PORT_VIS_FAST_REJECT_DIST);
    CHECK(PortVisScreenNearEntry(hd, hs, bigTopLevelLod, params, frustum, lodDist, distSq) ==
          PORT_VIS_FAST_PASS_ON_SCREEN);
    CHECK(fabsf(lodDist - 500.0f) < 1e-3f);

    CHECK(PortVisScreenLodEntry(hd, hs, bigTopLevelLod, params, bloom, false, frustum, lodDist, distSq) ==
          PORT_VIS_FAST_PASS_ON_SCREEN);
    CHECK(fabsf(lodDist - 500.0f) < 1e-3f);
    CHECK(PortVisScreenLodHot(hd, hs, params, false, frustum, lodDist, distSq) == PORT_VIS_FAST_PASS_ON_SCREEN);
    CHECK(fabsf(lodDist - 500.0f) < 1e-3f);
    CHECK(PortVisScreenLodHotInside(hd, hs, params, lodDist, distSq) == PORT_VIS_FAST_PASS_ON_SCREEN);
    CHECK(fabsf(lodDist - 500.0f) < 1e-3f);
    CHECK(PortVisScreenLodEntry(hd, hs, bigWithParentLod, params, bloom, false, frustum, lodDist, distSq) ==
          PORT_VIS_FAST_REJECT_DIST);

    PortVisSectorSlot slot;
    memset(&slot, 0, sizeof(slot));
    slot.count = 1;
    slot.normalCount = 1;
    PortVisComputeNormalBounds(slot, &hd, &hs);
    CHECK(PortVisNormalPartitionOutOfRange(slot, params, false));
    CHECK(!PortVisNormalPartitionOutOfRange(slot, params, true));
}

}  // namespace

int main()
{
    CheckStructSizes();
    CheckArenaLifecycle();
    CheckSeenSet();
    CheckLodBloom();
    CheckWholeSectorSkipSoundness();
    CheckFrustumAABBAndMaskedFuzz();
    CheckStaticCaptureGate();
    CheckScreeningParity();
    CheckBigLodDistMultiplierDecoupled();
    if (!failures)
        printf("vis sector cache: all checks passed\n");
    return failures != 0;
}
