// Host unit tests verifying compact 2-way occluder cache geometry matches stock matrix math.
#include "occluder_cache_3ds.h"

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

uint32_t rngState = 0x0CC10DE5u;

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

struct Vec3 {
    float x, y, z;
};

struct Mat3 {
    float xx, yx, zx;
    float xy, yy, zy;
    float xz, yz, zz;
};

// Stock CMatrix::SetRotateX/Y/Z and operator* from src/Game/Maths/Matrix.cpp.
Mat3 StockRotateX(float a)
{
    const float c = cosf(a), s = sinf(a);
    Mat3 m = {1.0f, 0.0f, 0.0f, 0.0f, c, s, 0.0f, -s, c};
    return m;
}

Mat3 StockRotateY(float a)
{
    const float c = cosf(a), s = sinf(a);
    Mat3 m = {c, 0.0f, -s, 0.0f, 1.0f, 0.0f, s, 0.0f, c};
    return m;
}

Mat3 StockRotateZ(float a)
{
    const float c = cosf(a), s = sinf(a);
    Mat3 m = {c, s, 0.0f, -s, c, 0.0f, 0.0f, 0.0f, 1.0f};
    return m;
}

Mat3 StockMul(const Mat3 &a, const Mat3 &b)
{
    Mat3 r;
    r.xx = a.xx * b.xx + a.xy * b.yx + a.xz * b.zx;
    r.yx = a.yx * b.xx + a.yy * b.yx + a.yz * b.zx;
    r.zx = a.zx * b.xx + a.zy * b.yx + a.zz * b.zx;
    r.xy = a.xx * b.xy + a.xy * b.yy + a.xz * b.zy;
    r.yy = a.yx * b.xy + a.yy * b.yy + a.yz * b.zy;
    r.zy = a.zx * b.xy + a.zy * b.yy + a.zz * b.zy;
    r.xz = a.xx * b.xz + a.xy * b.yz + a.xz * b.zz;
    r.yz = a.yx * b.xz + a.yy * b.yz + a.yz * b.zz;
    r.zz = a.zx * b.xz + a.zy * b.yz + a.zz * b.zz;
    return r;
}

Vec3 TransformVec(const Mat3 &m, float x, float y, float z)
{
    Vec3 v;
    v.x = m.xx * x + m.xy * y + m.xz * z;
    v.y = m.yx * x + m.yy * y + m.yz * z;
    v.z = m.zx * x + m.zy * y + m.zz * z;
    return v;
}

Vec3 Add(const Vec3 &a, const Vec3 &b)
{
    Vec3 r = {a.x + b.x, a.y + b.y, a.z + b.z};
    return r;
}

Vec3 Sub(const Vec3 &a, const Vec3 &b)
{
    Vec3 r = {a.x - b.x, a.y - b.y, a.z - b.z};
    return r;
}

Vec3 Cross(const Vec3 &a, const Vec3 &b)
{
    Vec3 r = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    return r;
}

float Dot(const Vec3 &a, const Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 Normalize(const Vec3 &v)
{
    const float len = sqrtf(Dot(v, v));
    if (len <= 0.0f) {
        Vec3 fallback = {1.0f, 0.0f, 0.0f};
        return fallback;
    }
    Vec3 r = {v.x / len, v.y / len, v.z / len};
    return r;
}

bool Close(float a, float b, float tol = 1e-3f)
{
    const float diff = fabsf(a - b);
    const float scale = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
    return diff <= tol * (1.0f + scale * 1e-3f);
}

void CheckBoxParity()
{
    PortOccluderCache cache;
    memset(&cache, 0, sizeof(cache));
    int owners[32];

    for (int i = 0; i < 200; i++) {
        const float cx = RandRange(-2500.0f, 2500.0f);
        const float cy = RandRange(-2500.0f, 2500.0f);
        const float cz = RandRange(-20.0f, 200.0f);
        const float length = RandRange(2.0f, 120.0f);
        const float width = RandRange(2.0f, 120.0f);
        const float height = RandRange(2.0f, 120.0f);
        const float rotX = RandRange(-3.14159f, 3.14159f);
        const float rotY = RandRange(-3.14159f, 3.14159f);
        const float rotZ = RandRange(-3.14159f, 3.14159f);

        // Stock matrix calculation from ProcessOneOccluder.
        const Mat3 full = StockMul(StockMul(StockRotateY(rotY), StockRotateX(rotX)), StockRotateZ(rotZ));
        const Vec3 pos = {cx, cy, cz};
        const Vec3 vx = TransformVec(full, 0.0f, length * 0.5f, 0.0f);
        const Vec3 vy = TransformVec(full, width * 0.5f, 0.0f, 0.0f);
        const Vec3 vz = TransformVec(full, 0.0f, 0.0f, height * 0.5f);

        Vec3 refCorners[8];
        refCorners[0] = Add(Add(Add(pos, vx), vy), vz);
        refCorners[1] = Add(Add(Sub(pos, vx), vy), vz);
        refCorners[2] = Add(Sub(Add(pos, vx), vy), vz);
        refCorners[3] = Add(Sub(Sub(pos, vx), vy), vz);
        refCorners[4] = Sub(Add(Add(pos, vx), vy), vz);
        refCorners[5] = Sub(Add(Sub(pos, vx), vy), vz);
        refCorners[6] = Sub(Sub(Add(pos, vx), vy), vz);
        refCorners[7] = Sub(Sub(Sub(pos, vx), vy), vz);

        cache.InvalidateAll();
        const PortOccluderGeom &geom =
            PortOccluderGetGeom(cache, &owners[i & 31], cx, cy, cz, length, width, height, rotX, rotY, rotZ);

        CHECK(geom.isFlat == 0);
        CHECK(Close(geom.halfDiag, sqrtf(length * length + width * width + height * height), 1e-4f));
        float gotCorners[8][3];
        PortOccluderBoxCorners(geom, gotCorners);
        for (int c = 0; c < 8; c++) {
            CHECK(Close(gotCorners[c][0], refCorners[c].x));
            CHECK(Close(gotCorners[c][1], refCorners[c].y));
            CHECK(Close(gotCorners[c][2], refCorners[c].z));
        }

        const Vec3 cam = {cx + RandRange(-200.0f, 200.0f), cy + RandRange(-200.0f, 200.0f),
                          cz + RandRange(-100.0f, 100.0f)};
        const Vec3 axes[3] = {vx, vy, vz};
        bool refFacing[6];
        for (int a = 0; a < 3; a++) {
            const Vec3 posFace = Add(pos, axes[a]);
            const Vec3 negFace = Sub(pos, axes[a]);
            const Vec3 posNormal = Normalize(axes[a]);
            const Vec3 negNormal = {-posNormal.x, -posNormal.y, -posNormal.z};
            const float posOff = Dot(posFace, posNormal);
            const float negOff = Dot(negFace, negNormal);

            float pnx, pny, pnz, poff;
            PortOccluderBoxFacePlane(geom, a * 2 + 0, pnx, pny, pnz, poff);
            CHECK(Close(pnx, posNormal.x, 1e-5f));
            CHECK(Close(pny, posNormal.y, 1e-5f));
            CHECK(Close(pnz, posNormal.z, 1e-5f));
            CHECK(Close(poff, posOff, 1e-2f));

            float nnx, nny, nnz, noff;
            PortOccluderBoxFacePlane(geom, a * 2 + 1, nnx, nny, nnz, noff);
            CHECK(Close(nnx, negNormal.x, 1e-5f));
            CHECK(Close(nny, negNormal.y, 1e-5f));
            CHECK(Close(nnz, negNormal.z, 1e-5f));
            CHECK(Close(noff, negOff, 1e-2f));

            refFacing[a * 2 + 0] = Dot(Sub(posFace, cam), axes[a]) < 0.0f;
            refFacing[a * 2 + 1] = Dot(Sub(negFace, cam), axes[a]) > 0.0f;
        }

        bool gotFacing[6];
        PortOccluderBoxFacing(geom, cam.x, cam.y, cam.z, gotFacing);
        for (int f = 0; f < 6; f++) {
            // Skip tie-breaking within floating-point noise right on the face plane.
            float fnx, fny, fnz, foff;
            PortOccluderBoxFacePlane(geom, f, fnx, fny, fnz, foff);
            const float signedDist = foff - (fnx * cam.x + fny * cam.y + fnz * cam.z);
            if (fabsf(signedDist) > 1e-2f)
                CHECK(gotFacing[f] == refFacing[f]);
        }
    }
}

void CheckFlatParity()
{
    PortOccluderCache cache;
    memset(&cache, 0, sizeof(cache));
    int owner = 0;

    for (int zeroAxis = 0; zeroAxis < 3; zeroAxis++) {
        for (int i = 0; i < 50; i++) {
            const float cx = RandRange(-1500.0f, 1500.0f);
            const float cy = RandRange(-1500.0f, 1500.0f);
            const float cz = RandRange(-10.0f, 150.0f);
            const float length = (zeroAxis == 0) ? 0.0f : RandRange(4.0f, 80.0f);
            const float width = (zeroAxis == 1) ? 0.0f : RandRange(4.0f, 80.0f);
            const float height = (zeroAxis == 2) ? 0.0f : RandRange(4.0f, 80.0f);
            const float rotX = RandRange(-3.14159f, 3.14159f);
            const float rotY = RandRange(-3.14159f, 3.14159f);
            const float rotZ = RandRange(-3.14159f, 3.14159f);

            const Mat3 full = StockMul(StockMul(StockRotateY(rotY), StockRotateX(rotX)), StockRotateZ(rotZ));
            const Vec3 pos = {cx, cy, cz};
            Vec3 vx, vy;
            if (length == 0.0f) {
                vx = TransformVec(full, width * 0.5f, 0.0f, 0.0f);
                vy = TransformVec(full, 0.0f, 0.0f, height * 0.5f);
            } else if (width == 0.0f) {
                vx = TransformVec(full, 0.0f, length * 0.5f, 0.0f);
                vy = TransformVec(full, 0.0f, 0.0f, height * 0.5f);
            } else {
                vx = TransformVec(full, 0.0f, length * 0.5f, 0.0f);
                vy = TransformVec(full, width * 0.5f, 0.0f, 0.0f);
            }
            Vec3 refCorners[4];
            refCorners[0] = Add(Add(pos, vx), vy);
            refCorners[1] = Add(Sub(pos, vx), vy);
            refCorners[2] = Sub(Sub(pos, vx), vy);
            refCorners[3] = Sub(Add(pos, vx), vy);
            const Vec3 refNorm = Normalize(Cross(vx, vy));
            const float refOff = Dot(pos, refNorm);

            cache.InvalidateAll();
            const PortOccluderGeom &geom =
                PortOccluderGetGeom(cache, &owner, cx, cy, cz, length, width, height, rotX, rotY, rotZ);

            CHECK(geom.isFlat == 1);
            float gotCorners[4][3];
            PortOccluderFlatCorners(geom, gotCorners);
            for (int c = 0; c < 4; c++) {
                CHECK(Close(gotCorners[c][0], refCorners[c].x));
                CHECK(Close(gotCorners[c][1], refCorners[c].y));
                CHECK(Close(gotCorners[c][2], refCorners[c].z));
            }
            CHECK(Close(geom.halfAxes[2][0], refNorm.x, 1e-5f));
            CHECK(Close(geom.halfAxes[2][1], refNorm.y, 1e-5f));
            CHECK(Close(geom.halfAxes[2][2], refNorm.z, 1e-5f));
            CHECK(Close(geom.axisLen[0], refOff, 1e-2f));
        }
    }
}

void CheckCacheTwoWayAndWrap()
{
    PortOccluderCache cache;
    memset(&cache, 0, sizeof(cache));
    int owners[1024];

    // Find three distinct owners hashing to the same 2-way set.
    const unsigned targetSet = cache.SetIndex(&owners[0]);
    int colliding[3] = {0, -1, -1};
    int found = 1;
    for (int i = 1; i < 1024 && found < 3; i++) {
        if (cache.SetIndex(&owners[i]) == targetSet)
            colliding[found++] = i;
    }
    CHECK(found == 3);

    const void *ownerA = &owners[colliding[0]];
    const void *ownerB = &owners[colliding[1]];
    const void *ownerC = &owners[colliding[2]];

    const PortOccluderGeom &gA1 = PortOccluderGetGeom(cache, ownerA, 10.0f, 20.0f, 30.0f, 4.0f, 6.0f, 8.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gA1.owner == ownerA && gA1.generation == 1);
    const float diagA = gA1.halfDiag;

    const PortOccluderGeom &gB1 = PortOccluderGetGeom(cache, ownerB, 1.0f, 2.0f, 3.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gB1.owner == ownerB && gB1.generation == 1);
    const float diagB = gB1.halfDiag;

    // Both colliding owners stay resident simultaneously without thrashing.
    const PortOccluderGeom &gA2 = PortOccluderGetGeom(cache, ownerA, 99.0f, 99.0f, 99.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gA2.halfDiag == diagA);
    const PortOccluderGeom &gB2 = PortOccluderGetGeom(cache, ownerB, 99.0f, 99.0f, 99.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gB2.halfDiag == diagB);

    // Touch ownerA so ownerB becomes LRU, then insert ownerC and confirm ownerA survives.
    (void)PortOccluderGetGeom(cache, ownerA, 99.0f, 99.0f, 99.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    const PortOccluderGeom &gC1 = PortOccluderGetGeom(cache, ownerC, 0.0f, 0.0f, 0.0f, 6.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gC1.owner == ownerC && Close(gC1.halfDiag, 10.0f, 1e-4f));
    const PortOccluderGeom &gA3 = PortOccluderGetGeom(cache, ownerA, 99.0f, 99.0f, 99.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    CHECK(gA3.halfDiag == diagA);

    // After invalidation, geometry rebuilds cleanly.
    cache.InvalidateAll();
    const PortOccluderGeom &g3 = PortOccluderGetGeom(cache, ownerA, 99.0f, 99.0f, 99.0f, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(g3.generation == 2 && g3.isFlat == 1 && Close(g3.halfDiag, 5.0f, 1e-4f));

    // Generation wraparound from UINT32_MAX clears slots and restarts at 1.
    cache.generation = 0xFFFFFFFFu;
    cache.InvalidateAll();
    CHECK(cache.generation == 1);
    const PortOccluderGeom &g4 = PortOccluderGetGeom(cache, ownerA, 0.0f, 0.0f, 0.0f, 6.0f, 8.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    CHECK(g4.generation == 1 && Close(g4.halfDiag, 10.0f, 1e-4f));
}

}  // namespace

int main()
{
    CheckBoxParity();
    CheckFlatParity();
    CheckCacheTwoWayAndWrap();
    if (!failures)
        printf("occluder cache: all checks passed\n");
    return failures != 0;
}
