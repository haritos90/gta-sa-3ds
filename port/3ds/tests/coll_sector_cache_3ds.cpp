// Host unit tests for per-sector collidable building world-AABB cache parity and invalidation.
#include "coll_sector_cache_3ds.h"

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

uint32_t rngState = 0xC0115F3Au;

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

struct MockBuilding {
    float minX, maxX, minY, maxY, minZ, maxZ;
    bool usesCollision;
};

void CheckArenaLifecycle()
{
    PortCollSectorArena<32, 3, 8> arena;
    memset(&arena, 0, sizeof(arena));

    const PortCollBuildingEntry *out = NULL;
    uint16_t count = 77;
    CHECK(!arena.Lookup(0, out, count));
    CHECK(!arena.Lookup(-1, out, count));
    CHECK(!arena.Lookup(32, out, count));

    // Empty sector sentinel uses zero slots and entries.
    CHECK(arena.BeginFill(4, 0) == NULL);
    CHECK(arena.Lookup(4, out, count) && out == NULL && count == 0);
    CHECK(arena.slotCount == 0 && arena.entryCount == 0);
    const uint32_t resetAfterInit = arena.resetEpoch;
    CHECK(resetAfterInit != 0);

    // Oversized request fails safely without mutating the sector.
    CHECK(arena.BeginFill(5, 9) == NULL);
    CHECK(!arena.Lookup(5, out, count));

    MockBuilding b[10];
    PortCollBuildingEntry *e1 = arena.BeginFill(1, 3);
    CHECK(e1 != NULL);
    for (int i = 0; i < 3; i++) {
        e1[i].entity = &b[i];
        e1[i].minX = (float)i - 2.0f;
        e1[i].maxX = (float)i + 2.0f;
        e1[i].minY = -2.0f;
        e1[i].maxY = 2.0f;
        e1[i].minZ = -2.0f;
        e1[i].maxZ = 2.0f;
        e1[i].flags = 0u;
    }
    PortCollBuildingEntry *e2 = arena.BeginFill(2, 4);
    CHECK(e2 != NULL);
    for (int i = 0; i < 4; i++) {
        e2[i].entity = &b[3 + i];
        e2[i].minX = 10.0f + (float)i - 3.0f;
        e2[i].maxX = 10.0f + (float)i + 3.0f;
        e2[i].minY = -3.0f;
        e2[i].maxY = 3.0f;
        e2[i].minZ = -3.0f;
        e2[i].maxZ = 3.0f;
        e2[i].flags = 0u;
    }

    CHECK(arena.Lookup(1, out, count) && count == 3 && out[2].entity == &b[2]);
    CHECK(arena.Lookup(2, out, count) && count == 4 && out[0].entity == &b[3]);

    const uint16_t sec1Before = arena.SectorEpoch(1);
    const uint16_t sec2Before = arena.SectorEpoch(2);
    arena.Invalidate(1);
    CHECK(arena.resetEpoch == resetAfterInit);
    CHECK(arena.SectorEpoch(1) != sec1Before && arena.SectorEpoch(1) != 0);
    CHECK(arena.SectorEpoch(2) == sec2Before);
    CHECK(!arena.Lookup(1, out, count));
    CHECK(arena.Lookup(2, out, count) && count == 4);

    // Overflowing EntryCap resets arena and advances resetEpoch.
    PortCollBuildingEntry *e3 = arena.BeginFill(3, 5);
    CHECK(e3 != NULL);
    CHECK(arena.resetEpoch != resetAfterInit);
    const uint32_t resetAfterOverflow = arena.resetEpoch;
    e3[0].entity = &b[9];
    CHECK(!arena.Lookup(2, out, count));
    CHECK(arena.Lookup(3, out, count) && count == 5 && out[0].entity == &b[9]);

    // Full Reset clears all sectors and advances resetEpoch.
    arena.Reset();
    CHECK(arena.resetEpoch != resetAfterOverflow);
    CHECK(!arena.Lookup(3, out, count));
    CHECK(!arena.Lookup(4, out, count));
}

void CheckSectorEpochBuckets()
{
    PortCollSectorArena<512, 8, 32> arena;
    memset(&arena, 0, sizeof(arena));
    arena.Reset();
    const uint32_t r0 = arena.resetEpoch;
    const uint16_t b17 = arena.SectorEpoch(17);
    const uint16_t b18 = arena.SectorEpoch(18);
    CHECK(arena.SectorEpoch(17 + 256) == b17);
    arena.Invalidate(17);
    CHECK(arena.resetEpoch == r0);
    CHECK(arena.SectorEpoch(17) != b17);
    CHECK(arena.SectorEpoch(17 + 256) == arena.SectorEpoch(17));
    CHECK(arena.SectorEpoch(18) == b18);
    // Verify wraparound skips zero.
    arena.sectorEpoch[17] = 0xFFFFu;
    arena.Invalidate(17);
    CHECK(arena.sectorEpoch[17] == 1u);
}

static void Cross3(const float a[3], const float b[3], float out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static void Reorth3x3(float m[3][3])
{
    float up[3] = {m[0][2], m[1][2], m[2][2]};
    float ul = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
    if (ul > 0.0f) {
        up[0] /= ul;
        up[1] /= ul;
        up[2] /= ul;
    }
    float fwd[3] = {m[0][1], m[1][1], m[2][1]};
    float right[3];
    Cross3(fwd, up, right);
    float rl = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (rl > 0.0f) {
        right[0] /= rl;
        right[1] /= rl;
        right[2] /= rl;
    }
    Cross3(up, right, fwd);
    for (int r = 0; r < 3; r++) {
        m[r][0] = right[r];
        m[r][1] = fwd[r];
        m[r][2] = up[r];
    }
}

void CheckSweptSphereFuzz()
{
    float cx, cy, cz, sr;
    CHECK(!PortComputeSweptSphere(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, false, 0.51f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, 0.0f, 0.0f, true, cx, cy, cz, sr));

    for (int iter = 0; iter < 5000; iter++) {
        const float rx = RandRange(-3.1f, 3.1f);
        const float ry = RandRange(-3.1f, 3.1f);
        const float rz = RandRange(-3.1f, 3.1f);
        const float crx = cosf(rx), srx = sinf(rx);
        const float cry = cosf(ry), sry = sinf(ry);
        const float crz = cosf(rz), srz = sinf(rz);
        float m0[3][3] = {
            {crz * cry, crz * sry * srx - srz * crx, crz * sry * crx + srz * srx},
            {srz * cry, srz * sry * srx + crz * crx, srz * sry * crx - crz * srx},
            {-sry, cry * srx, cry * crx}
        };
        const float p0[3] = {RandRange(-100.0f, 100.0f), RandRange(-100.0f, 100.0f), RandRange(-20.0f, 50.0f)};
        const float off[3] = {RandRange(-2.0f, 2.0f), RandRange(-2.0f, 2.0f), RandRange(-2.0f, 2.0f)};
        const float com[3] = {RandRange(-1.0f, 1.0f), RandRange(-1.0f, 1.0f), RandRange(-1.0f, 1.0f)};
        const float r0 = RandRange(0.2f, 3.0f);
        const bool isDoor = (NextU32() & 7u) == 0u;
        const bool hasComPivot = !isDoor && ((NextU32() & 1u) != 0u);
        const float mv[3] = {RandRange(-4.0f, 4.0f), RandRange(-4.0f, 4.0f), RandRange(-4.0f, 4.0f)};
        float w[3] = {RandRange(-0.4f, 0.4f), RandRange(-0.4f, 0.4f), RandRange(-0.4f, 0.4f)};
        const float wl = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        if (wl > 0.5f) {
            const float s = 0.499f / wl;
            w[0] *= s;
            w[1] *= s;
            w[2] *= s;
        }
        float c0[3];
        for (int r = 0; r < 3; r++)
            c0[r] = m0[r][0] * off[0] + m0[r][1] * off[1] + m0[r][2] * off[2] + p0[r];

        CHECK(PortComputeSweptSphere(c0[0], c0[1], c0[2], r0, mv[0], mv[1], mv[2], isDoor, w[0], w[1], w[2], off[0],
                                     off[1], off[2], com[0], com[1], com[2], hasComPivot, cx, cy, cz, sr));

        // Verify intermediate Euler substeps and final reorthogonalised sphere stay enclosed.
        for (int step = 0; step <= 4; step++) {
            const float t = (float)step * 0.25f;
            float m[3][3];
            memcpy(m, m0, sizeof(m));
            float p[3] = {p0[0] + (isDoor ? 0.0f : mv[0] * t), p0[1] + (isDoor ? 0.0f : mv[1] * t),
                          p0[2] + (isDoor ? 0.0f : mv[2] * t)};
            const float wt[3] = {w[0] * t, w[1] * t, w[2] * t};
            for (int col = 0; col < 3; col++) {
                const float v[3] = {m[0][col], m[1][col], m[2][col]};
                float dv[3];
                Cross3(wt, v, dv);
                m[0][col] += dv[0];
                m[1][col] += dv[1];
                m[2][col] += dv[2];
            }
            if (hasComPivot) {
                float negCom[3];
                for (int r = 0; r < 3; r++)
                    negCom[r] = -(m[r][0] * com[0] + m[r][1] * com[1] + m[r][2] * com[2]);
                float dp[3];
                Cross3(wt, negCom, dp);
                p[0] += dp[0];
                p[1] += dp[1];
                p[2] += dp[2];
            }
            if (step == 4)
                Reorth3x3(m);
            float ct[3];
            float maxScale = 0.0f;
            for (int r = 0; r < 3; r++)
                ct[r] = m[r][0] * off[0] + m[r][1] * off[1] + m[r][2] * off[2] + p[r];
            for (int col = 0; col < 3; col++) {
                const float cl = sqrtf(m[0][col] * m[0][col] + m[1][col] * m[1][col] + m[2][col] * m[2][col]);
                if (cl > maxScale)
                    maxScale = cl;
            }
            const float dx = ct[0] - cx, dy = ct[1] - cy, dz = ct[2] - cz;
            const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
            CHECK(dist + r0 * maxScale <= sr + 1.0e-3f);
        }
    }
}

void CheckBoundRectFuzz()
{
    const float pad = 1.0e-4f;
    for (int iter = 0; iter < 5000; iter++) {
        const float minX = RandRange(-10.0f, 5.0f);
        const float minY = RandRange(-10.0f, 5.0f);
        const float minZ = RandRange(-10.0f, 5.0f);
        const float maxX = minX + RandRange(0.0f, 15.0f);
        const float maxY = minY + RandRange(0.0f, 15.0f);
        const float maxZ = minZ + RandRange(0.0f, 15.0f);
        const float tx = RandRange(-500.0f, 500.0f);
        const float ty = RandRange(-500.0f, 500.0f);

        // Matrix orientation check against all 8 transformed box corners.
        const float rx = RandRange(-3.14f, 3.14f);
        const float ry = RandRange(-3.14f, 3.14f);
        const float rz = RandRange(-3.14f, 3.14f);
        const float crx = cosf(rx), srx = sinf(rx);
        const float cry = cosf(ry), sry = sinf(ry);
        const float crz = cosf(rz), srz = sinf(rz);
        const float xx = crz * cry, xy = crz * sry * srx - srz * crx, xz = crz * sry * crx + srz * srx;
        const float yx = srz * cry, yy = srz * sry * srx + crz * crx, yz = srz * sry * crx - crz * srx;
        float gl, gb, gr, gt;
        PortComputeBoundRect2DMat(xx, xy, xz, tx, yx, yy, yz, ty, minX, minY, minZ, maxX, maxY, maxZ, pad, gl, gb, gr,
                                  gt);
        float rl = 1.0e30f, rb = 1.0e30f, rr = -1.0e30f, rt = -1.0e30f;
        for (int mask = 0; mask < 8; mask++) {
            const float x = (mask & 1) ? maxX : minX;
            const float y = (mask & 2) ? maxY : minY;
            const float z = (mask & 4) ? maxZ : minZ;
            const float wx = xx * x + xy * y + xz * z + tx;
            const float wy = yx * x + yy * y + yz * z + ty;
            if (wx < rl) rl = wx;
            if (wx > rr) rr = wx;
            if (wy < rb) rb = wy;
            if (wy > rt) rt = wy;
        }
        CHECK(gl <= rl && gr >= rr && gb <= rb && gt >= rt);
        CHECK(fabsf((rl - gl) - pad) < 2.0e-3f && fabsf((gr - rr) - pad) < 2.0e-3f);
        CHECK(fabsf((rb - gb) - pad) < 2.0e-3f && fabsf((gt - rt) - pad) < 2.0e-3f);

        // Simple transform check (zero and non-zero heading).
        const bool zeroH = (iter & 1) == 0;
        const float h = zeroH ? 0.0f : RandRange(-3.14f, 3.14f);
        const float ch = cosf(h), sh = sinf(h);
        PortComputeBoundRect2DSimple(tx, ty, ch, sh, zeroH, minX, minY, maxX, maxY, pad, gl, gb, gr, gt);
        rl = 1.0e30f; rb = 1.0e30f; rr = -1.0e30f; rt = -1.0e30f;
        for (int mask = 0; mask < 4; mask++) {
            const float x = (mask & 1) ? maxX : minX;
            const float y = (mask & 2) ? maxY : minY;
            const float wx = ch * x - sh * y + tx;
            const float wy = sh * x + ch * y + ty;
            if (wx < rl) rl = wx;
            if (wx > rr) rr = wx;
            if (wy < rb) rb = wy;
            if (wy > rt) rt = wy;
        }
        CHECK(gl <= rl && gr >= rr && gb <= rb && gt >= rt);
        CHECK(fabsf((rl - gl) - pad) < 2.0e-3f && fabsf((gr - rr) - pad) < 2.0e-3f);
        CHECK(fabsf((rb - gb) - pad) < 2.0e-3f && fabsf((gt - rt) - pad) < 2.0e-3f);
    }
}

void CheckAabbWalkParity()
{
    static const int NUM_SECTORS = 16;
    static const int MAX_PER_SECTOR = 24;
    MockBuilding sectors[NUM_SECTORS][MAX_PER_SECTOR];
    int counts[NUM_SECTORS];

    PortCollSectorArena<NUM_SECTORS, 16, 512> arena;
    memset(&arena, 0, sizeof(arena));

    for (int s = 0; s < NUM_SECTORS; s++) {
        counts[s] = (int)(NextU32() % (MAX_PER_SECTOR + 1));
        for (int i = 0; i < counts[s]; i++) {
            const float cx = RandRange(-50.0f, 50.0f);
            const float cy = RandRange(-50.0f, 50.0f);
            const float cz = RandRange(-10.0f, 20.0f);
            const float ex = RandRange(0.5f, 18.0f);
            const float ey = RandRange(0.5f, 18.0f);
            const float ez = RandRange(0.5f, 12.0f);
            sectors[s][i].minX = cx - ex;
            sectors[s][i].maxX = cx + ex;
            sectors[s][i].minY = cy - ey;
            sectors[s][i].maxY = cy + ey;
            sectors[s][i].minZ = cz - ez;
            sectors[s][i].maxZ = cz + ez;
            sectors[s][i].usesCollision = (NextU32() % 4) != 0;
        }
    }

    for (int q = 0; q < 600; q++) {
        const int s = (int)(NextU32() % NUM_SECTORS);
        if ((q % 37) == 0 && counts[s] > 0) {
            const int idx = (int)(NextU32() % counts[s]);
            sectors[s][idx].usesCollision = !sectors[s][idx].usesCollision;
            arena.Invalidate(s);
        }

        const PortCollBuildingEntry *entries = NULL;
        uint16_t nEntries = 0;
        if (!arena.Lookup(s, entries, nEntries)) {
            uint16_t live = 0;
            for (int i = 0; i < counts[s]; i++) {
                if (sectors[s][i].usesCollision)
                    live++;
            }
            if (live == 0) {
                arena.BeginFill(s, 0);
                entries = NULL;
                nEntries = 0;
            } else {
                PortCollBuildingEntry *dst = arena.BeginFill(s, live);
                CHECK(dst != NULL);
                uint16_t k = 0;
                for (int i = 0; i < counts[s]; i++) {
                    if (!sectors[s][i].usesCollision)
                        continue;
                    dst[k].entity = &sectors[s][i];
                    dst[k].minX = sectors[s][i].minX;
                    dst[k].maxX = sectors[s][i].maxX;
                    dst[k].minY = sectors[s][i].minY;
                    dst[k].maxY = sectors[s][i].maxY;
                    dst[k].minZ = sectors[s][i].minZ;
                    dst[k].maxZ = sectors[s][i].maxZ;
                    dst[k].flags = 0u;
                    k++;
                }
                entries = dst;
                nEntries = live;
            }
        }

        const float qx = RandRange(-60.0f, 60.0f);
        const float qy = RandRange(-60.0f, 60.0f);
        const float qz = RandRange(-15.0f, 25.0f);
        const float qr = RandRange(0.5f, 12.0f);

        void *refHits[MAX_PER_SECTOR];
        void *gotHits[MAX_PER_SECTOR];
        int refCount = 0;
        int gotCount = 0;

        for (int i = 0; i < counts[s]; i++) {
            if (!sectors[s][i].usesCollision)
                continue;
            const MockBuilding &b = sectors[s][i];
            if (!(qx + qr < b.minX || qx - qr > b.maxX || qy + qr < b.minY || qy - qr > b.maxY ||
                  qz + qr < b.minZ || qz - qr > b.maxZ))
                refHits[refCount++] = &sectors[s][i];
        }

        for (uint16_t i = 0; i < nEntries; i++) {
            if (PortCollAabbIntersectsSphere(entries[i], qx, qy, qz, qr))
                gotHits[gotCount++] = entries[i].entity;
        }

        CHECK(gotCount == refCount);
        for (int i = 0; i < refCount && i < gotCount; i++)
            CHECK(gotHits[i] == refHits[i]);

        // Also verify asymmetric Z and box intersection helpers.
        const float qrZ = qr + 0.65f;
        for (uint16_t i = 0; i < nEntries; i++) {
            const bool zHit = PortCollAabbIntersectsSphereZ(entries[i], qx, qy, qz, qr, qrZ);
            const bool boxHit =
                PortCollAabbIntersectsBox(entries[i], qx - qr, qx + qr, qy - qr, qy + qr, qz - qrZ, qz + qrZ);
            CHECK(zHit == boxHit);
        }
    }
}

}  // namespace

int main()
{
    CheckArenaLifecycle();
    CheckSectorEpochBuckets();
    CheckAabbWalkParity();
    CheckSweptSphereFuzz();
    CheckBoundRectFuzz();
    if (!failures)
        printf("coll sector cache: all checks passed\n");
    return failures != 0;
}
