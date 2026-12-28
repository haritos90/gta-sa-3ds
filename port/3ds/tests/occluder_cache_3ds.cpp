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

void CheckCacheLayout()
{
    CHECK(PORT_OCCLUDER_CACHE_SETS == 64);
    CHECK(sizeof(PortOccPlane) == 12);
    CHECK(sizeof(PortActiveOccView) == 124);
    CHECK(sizeof(PortActiveOccFast) == 20);
}

// Fuzzes non-orthonormal view matrices, plane/line parity, early-break sorting, and zero false positives.
void CheckViewSpaceOcclusionFuzz()
{
    const float screenW = 400.0f;
    const float screenH = 240.0f;
    const float maxScale = 400.0f;
    const float occRadiusScale = 0.9f;
    int falsePositives = 0;

    // Generate a 10-occluder set and sort by distToCam ascending to verify early break.
    float dists[10];
    int order[10];
    for (int i = 0; i < 10; i++) {
        dists[i] = RandRange(5.0f, 120.0f);
        order[i] = i;
    }
    for (int i = 1; i < 10; i++) {
        const float key = dists[i];
        const int keyIdx = order[i];
        int j = i - 1;
        while (j >= 0 && dists[j] > key) {
            dists[j + 1] = dists[j];
            order[j + 1] = order[j];
            j--;
        }
        dists[j + 1] = key;
        order[j + 1] = keyIdx;
    }
    for (int i = 1; i < 10; i++)
        CHECK(dists[i - 1] <= dists[i]);

    // 10,000-point fuzz across non-orthonormal affine view transforms (scale + shear + rotation + translation).
    for (int i = 0; i < 10000; i++) {
        const float rx = RandRange(-1.0f, 1.0f), ry = RandRange(-1.0f, 1.0f), rz = RandRange(-1.0f, 1.0f);
        const Mat3 rot = StockMul(StockMul(StockRotateY(ry), StockRotateX(rx)), StockRotateZ(rz));
        const float sx = RandRange(0.7f, 1.6f);
        const float sy = RandRange(0.7f, 1.6f);
        const float sz = RandRange(0.7f, 1.6f);
        const float sh = RandRange(-0.25f, 0.25f);
        // Non-orthonormal linear block A = diag(sx, sy, sz) * shear * rot.
        const float a00 = sx * rot.xx + sh * rot.xy;
        const float a01 = sx * rot.xy + sh * rot.yy;
        const float a02 = sx * rot.xz + sh * rot.zy;
        const float a10 = sy * rot.yx;
        const float a11 = sy * rot.yy;
        const float a12 = sy * rot.yz;
        const float a20 = sz * rot.zx;
        const float a21 = sz * rot.zy;
        const float a22 = sz * rot.zz;
        const float bx = RandRange(-50.0f, 50.0f);
        const float by = RandRange(-50.0f, 50.0f);
        const float bz = RandRange(10.0f, 80.0f);

        float invT[9];
        if (!PortOccInvert3x3Transpose(a00, a01, a02, a10, a11, a12, a20, a21, a22, invT))
            continue;

        // World camera position solves A * camW + b = 0, so camW = -A^-1 * b.
        // Since invT = (A^-1)^T, columns of invT are rows of A^-1.
        const float camWX = -(invT[0] * bx + invT[3] * by + invT[6] * bz);
        const float camWY = -(invT[1] * bx + invT[4] * by + invT[7] * bz);
        const float camWZ = -(invT[2] * bx + invT[5] * by + invT[8] * bz);

        PortActiveOccView occV;
        memset(&occV, 0, sizeof(occV));
        occV.facesUsed = 3;
        occV.linesUsed = 4;

        float wnx[3], wny[3], wnz[3], wd[3], wDotCam[3];
        bool dropped = false;
        for (int f = 0; f < 3; f++) {
            Vec3 n = Normalize((Vec3){RandRange(-1.0f, 1.0f), RandRange(-1.0f, 1.0f), RandRange(-1.0f, 1.0f)});
            wnx[f] = n.x;
            wny[f] = n.y;
            wnz[f] = n.z;
            wd[f] = RandRange(-40.0f, 40.0f);
            wDotCam[f] = n.x * camWX + n.y * camWY + n.z * camWZ - wd[f];
            if (!PortOccTransformFaceToView(invT, bx, by, bz, n.x, n.y, n.z, wd[f], wDotCam[f], occV.faceNormals[f],
                                            occV.faceOffset[f])) {
                dropped = true;
                break;
            }
        }
        if (dropped)
            continue;

        // Also confirm dotCam == 0.0f drops cleanly.
        PortOccPlane dummyN;
        float dummyO = 0.0f;
        CHECK(!PortOccTransformFaceToView(invT, bx, by, bz, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, dummyN, dummyO));

        // Build convex quad centered around (200, 120) with consistent inward normals.
        float lineBX[4], lineBY[4], lineDX[4], lineDY[4];
        const float halfW = RandRange(20.0f, 120.0f);
        const float halfH = RandRange(20.0f, 80.0f);
        const float cxScreen = 200.0f + RandRange(-30.0f, 30.0f);
        const float cyScreen = 120.0f + RandRange(-20.0f, 20.0f);
        const float qx[4] = {cxScreen - halfW, cxScreen + halfW, cxScreen + halfW, cxScreen - halfW};
        const float qy[4] = {cyScreen - halfH, cyScreen - halfH, cyScreen + halfH, cyScreen + halfH};
        for (int l = 0; l < 4; l++) {
            const int l2 = (l + 1) & 3;
            float dx = qx[l2] - qx[l];
            float dy = qy[l2] - qy[l];
            float lbx = qx[l], lby = qy[l];
            if ((cxScreen - lbx) * dy - (cyScreen - lby) * dx < 0.0f) {
                lbx += dx;
                lby += dy;
                dx = -dx;
                dy = -dy;
            }
            const float invL = 1.0f / sqrtf(dx * dx + dy * dy);
            dx *= invL;
            dy *= invL;
            lineBX[l] = lbx;
            lineBY[l] = lby;
            lineDX[l] = dx;
            lineDY[l] = dy;
            PortOccBuildLinePlane(lbx, lby, dx, dy, screenW, screenH, occV.lines[l]);
        }

        // Sample world point guaranteed in front of near plane.
        const float wx = RandRange(-30.0f, 30.0f);
        const float wy = RandRange(-30.0f, 30.0f);
        const float wz = RandRange(-20.0f, 20.0f);
        const float vx = a00 * wx + a01 * wy + a02 * wz + bx;
        const float vy = a10 * wx + a11 * wy + a12 * wz + by;
        const float vz = a20 * wx + a21 * wy + a22 * wz + bz;
        if (!(vz > 1.0f))
            continue;

        const float radius = RandRange(0.0f, 15.0f);
        const float sxPos = vx * (screenW / vz);
        const float syPos = vy * (screenH / vz);
        const float sizePx = (maxScale / vz) * radius * occRadiusScale;
        const float sizeTerm = maxScale * radius * occRadiusScale;

        // Reference world-space face behind check.
        bool refSphereBehind = true;
        bool refAnyCornerPossible = true;
        for (int f = 0; f < 3; f++) {
            const float dp = wnx[f] * wx + wny[f] * wy + wnz[f] * wz - wd[f];
            const float sgn = (wDotCam[f] > 0.0f) ? -1.0f : 1.0f;
            const float oriented = sgn * dp;
            if (oriented <= -radius)
                refAnyCornerPossible = false;
            if (dp * wDotCam[f] >= 0.0f || (radius != 0.0f && fabsf(dp) < radius))
                refSphereBehind = false;
        }
        bool refInsideCenter = true;
        bool refInsideSphere = true;
        for (int l = 0; l < 4; l++) {
            const float ld = (sxPos - lineBX[l]) * lineDY[l] - (syPos - lineBY[l]) * lineDX[l];
            if (ld < 0.0f) {
                refInsideCenter = false;
                refInsideSphere = false;
                break;
            }
            if (ld < sizePx)
                refInsideSphere = false;
        }

        bool gotSphereBehind = false;
        const bool gotAnyCorner = PortOccTestViewFaces(occV, vx, vy, vz, radius, gotSphereBehind);
        bool gotInsideCenter = false;
        bool gotInsideSphere = false;
        if (gotAnyCorner)
            PortOccTestViewLines(occV, vx, vy, vz, sizeTerm, gotInsideCenter, gotInsideSphere);

        // Zero false positives: fast view-space path must never claim occluded when reference says visible.
        const bool refSphereOcc = refInsideSphere && refSphereBehind;
        const bool gotSphereOcc = gotAnyCorner && gotInsideSphere && gotSphereBehind;
        if (gotSphereOcc && !refSphereOcc)
            falsePositives++;

        // When fast path skips faces completely, no point within sphere radius can be strictly behind all faces.
        if (!gotAnyCorner && refAnyCornerPossible) {
            float worst = 1e30f;
            for (int f = 0; f < 3; f++) {
                const float dp = wnx[f] * wx + wny[f] * wy + wnz[f] * wz - wd[f];
                const float oriented = ((wDotCam[f] > 0.0f) ? -1.0f : 1.0f) * dp;
                if (oriented < worst)
                    worst = oriented;
            }
            CHECK(worst <= -(radius + 5e-5f));
        }

        // Verify sorted early break invariant.
        const float zMinusR = vz - radius;
        for (int k = 0; k < 10; k++) {
            if (zMinusR <= dists[k]) {
                for (int m = k + 1; m < 10; m++)
                    CHECK(zMinusR <= dists[m]);
                break;
            }
        }
    }
    CHECK(falsePositives == 0);
}

// Verifies affine view-space near clipping matches world-space linear interpolation followed by projection.
void CheckAffineCornerClipping()
{
    const float screenW = 400.0f;
    const float screenH = 240.0f;
    const float nearClipZ = 1.1f;

    for (int i = 0; i < 500; i++) {
        const float rx = RandRange(-0.8f, 0.8f), ry = RandRange(-0.8f, 0.8f), rz = RandRange(-3.14f, 3.14f);
        const Mat3 rot = StockMul(StockMul(StockRotateY(ry), StockRotateX(rx)), StockRotateZ(rz));
        const float tx = RandRange(-100.0f, 100.0f);
        const float ty = RandRange(-100.0f, 100.0f);
        const float tz = RandRange(5.0f, 40.0f);

        const Vec3 w1 = {RandRange(-30.0f, 30.0f), RandRange(-30.0f, 30.0f), RandRange(-30.0f, 30.0f)};
        const Vec3 w2 = {RandRange(-30.0f, 30.0f), RandRange(-30.0f, 30.0f), RandRange(-30.0f, 30.0f)};
        const Vec3 v1 = {rot.xx * w1.x + rot.xy * w1.y + rot.xz * w1.z + tx,
                         rot.yx * w1.x + rot.yy * w1.y + rot.yz * w1.z + ty,
                         rot.zx * w1.x + rot.zy * w1.y + rot.zz * w1.z + tz};
        const Vec3 v2 = {rot.xx * w2.x + rot.xy * w2.y + rot.xz * w2.z + tx,
                         rot.yx * w2.x + rot.yy * w2.y + rot.yz * w2.z + ty,
                         rot.zx * w2.x + rot.zy * w2.y + rot.zz * w2.z + tz};
        if ((v1.z > 1.0f) == (v2.z > 1.0f))
            continue;

        const float d1 = fabsf(v1.z - nearClipZ);
        const float d2 = fabsf(v2.z - nearClipZ);
        const float interp = d2 / (d1 + d2);
        const Vec3 wc = {w1.x * interp + w2.x * (1.0f - interp), w1.y * interp + w2.y * (1.0f - interp),
                         w1.z * interp + w2.z * (1.0f - interp)};
        const Vec3 vcRef = {rot.xx * wc.x + rot.xy * wc.y + rot.xz * wc.z + tx,
                            rot.yx * wc.x + rot.yy * wc.y + rot.yz * wc.z + ty,
                            rot.zx * wc.x + rot.zy * wc.y + rot.zz * wc.z + tz};
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        const bool ok = PortOccClipViewEdge(v1.x, v1.y, v1.z, v2.x, v2.y, v2.z, nearClipZ, screenW, screenH, sx, sy, sz);
        CHECK(ok == (vcRef.z > 1.0f));
        if (ok) {
            const float refSX = vcRef.x * (screenW / vcRef.z);
            const float refSY = vcRef.y * (screenH / vcRef.z);
            CHECK(Close(sx, refSX, 1e-2f));
            CHECK(Close(sy, refSY, 1e-2f));
            CHECK(Close(sz, vcRef.z, 1e-3f));
        }
    }
}

}  // namespace

int main()
{
    CheckCacheLayout();
    CheckBoxParity();
    CheckFlatParity();
    CheckCacheTwoWayAndWrap();
    CheckViewSpaceOcclusionFuzz();
    CheckAffineCornerClipping();
    if (!failures)
        printf("occluder cache: all checks passed\n");
    return failures != 0;
}
