#ifndef GTASA_3DS_OCCLUDER_CACHE_H
#define GTASA_3DS_OCCLUDER_CACHE_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Lazy 2-way set-associative cache of compact static occluder geometry.
// Stores center, three half-axes, and axis lengths to avoid per-frame trig and cache thrashing.

struct PortOccluderGeom {
    const void *owner;
    uint32_t generation;
    float halfDiag;
    float center[3];
    // For box occluders: half-extents VecX, VecY, VecZ; for flat occluders: VecX, VecY, and unit normal.
    float halfAxes[3][3];
    // For box occluders: lengths of VecX, VecY, VecZ; for flat occluders: [0] is Dot(Pos, unitNormal).
    float axisLen[3];
    uint8_t isFlat;
    uint8_t pad[3];
};

static const unsigned PORT_OCCLUDER_CACHE_SETS = 64;
static const unsigned PORT_OCCLUDER_CACHE_WAYS = 2;
static const unsigned PORT_OCCLUDER_CACHE_SLOTS = PORT_OCCLUDER_CACHE_SETS * PORT_OCCLUDER_CACHE_WAYS;

static const unsigned PORT_OCC_MAX_LINES = 6;
static const unsigned PORT_OCC_MAX_FACES = 3;

// Homogeneous silhouette edge plane or oriented view-space face normal (12 bytes).
struct PortOccPlane {
    float nx;
    float ny;
    float nz;

    inline float Eval(float x, float y, float z) const { return nx * x + ny * y + nz * z; }
};

// Division-free view-space occluder planes and oriented faces matching world-metre scale.
struct PortActiveOccView {
    PortOccPlane lines[PORT_OCC_MAX_LINES];
    PortOccPlane faceNormals[PORT_OCC_MAX_FACES];
    float faceOffset[PORT_OCC_MAX_FACES];
    uint8_t linesUsed;
    uint8_t facesUsed;
    uint8_t pad[2];
};

// Compact distance and normalized view-ratio screen bounds for each active occluder.
struct PortActiveOccFast {
    float distToCam;
    float minXZ;
    float maxXZ;
    float minYZ;
    float maxYZ;
};

typedef char PortOccPlaneSizeCheck[sizeof(PortOccPlane) == 12 ? 1 : -1] __attribute__((unused));
typedef char PortActiveOccViewSizeCheck[sizeof(PortActiveOccView) == 124 ? 1 : -1] __attribute__((unused));

// Computes (A^-1)^T from row-major 3x3 linear block A; returns false when singular.
static inline bool PortOccInvert3x3Transpose(float xx, float xy, float xz, float yx, float yy, float yz, float zx,
                                             float zy, float zz, float outInvT[9])
{
    const float c00 = yy * zz - yz * zy;
    const float c01 = yz * zx - yx * zz;
    const float c02 = yx * zy - yy * zx;
    const float det = xx * c00 + xy * c01 + xz * c02;
    if (fabsf(det) < 1e-12f)
        return false;
    const float invDet = 1.0f / det;
    outInvT[0] = c00 * invDet;
    outInvT[1] = c01 * invDet;
    outInvT[2] = c02 * invDet;
    outInvT[3] = (xz * zy - xy * zz) * invDet;
    outInvT[4] = (xx * zz - xz * zx) * invDet;
    outInvT[5] = (xy * zx - xx * zy) * invDet;
    outInvT[6] = (xy * yz - xz * yy) * invDet;
    outInvT[7] = (xz * yx - xx * yz) * invDet;
    outInvT[8] = (xx * yy - xy * yx) * invDet;
    return true;
}

// Transforms a world face plane into view space oriented so behind-occluder points are positive.
static inline bool PortOccTransformFaceToView(const float invT[9], float bx, float by, float bz, float nwx, float nwy,
                                              float nwz, float dw, float dotCam, PortOccPlane &outNormal,
                                              float &outOffset)
{
    if (dotCam == 0.0f)
        return false;
    const float mx = invT[0] * nwx + invT[1] * nwy + invT[2] * nwz;
    const float my = invT[3] * nwx + invT[4] * nwy + invT[5] * nwz;
    const float mz = invT[6] * nwx + invT[7] * nwy + invT[8] * nwz;
    const float sign = (dotCam > 0.0f) ? -1.0f : 1.0f;
    outNormal.nx = sign * mx;
    outNormal.ny = sign * my;
    outNormal.nz = sign * mz;
    outOffset = sign * (dw + mx * bx + my * by + mz * bz);
    return true;
}

// Builds a division-free homogeneous silhouette plane equal to viewZ * pixelSignedDist.
static inline void PortOccBuildLinePlane(float baseX, float baseY, float deltaX, float deltaY, float screenW,
                                         float screenH, PortOccPlane &outPlane)
{
    outPlane.nx = deltaY * screenW;
    outPlane.ny = -deltaX * screenH;
    outPlane.nz = baseY * deltaX - baseX * deltaY;
}

// Screens oriented view-space faces before silhouette checks; rejects spheres fully on camera side.
static inline bool PortOccTestViewFaces(const PortActiveOccView &occV, float vx, float vy, float vz, float radius,
                                        bool &outSphereBehind)
{
    bool sphereBehind = true;
    const float eps = 1e-4f;
    const float camSideLimit = -(radius + eps);
    const float behindLimit = (radius > 0.0f) ? (radius + eps) : eps;
    for (unsigned f = 0; f < occV.facesUsed; f++) {
        const float d = occV.faceNormals[f].Eval(vx, vy, vz) - occV.faceOffset[f];
        if (d <= camSideLimit) {
            outSphereBehind = false;
            return false;
        }
        if (d < behindLimit)
            sphereBehind = false;
    }
    outSphereBehind = sphereBehind;
    return true;
}

// Evaluates homogeneous silhouette planes with conservative slack so borderline edges stay visible.
static inline void PortOccTestViewLines(const PortActiveOccView &occV, float vx, float vy, float vz, float sizeTerm,
                                        bool &outInsideCenter, bool &outInsideSphere)
{
    bool insideCenter = true;
    bool insideSphere = true;
    const float edgeSlack = 1e-4f * vz;
    const float sphereThresh = sizeTerm + edgeSlack;
    for (unsigned line = 0; line < occV.linesUsed; line++) {
        const float d = occV.lines[line].Eval(vx, vy, vz);
        if (d < edgeSlack) {
            insideCenter = false;
            insideSphere = false;
            break;
        }
        if (d < sphereThresh)
            insideSphere = false;
    }
    outInsideCenter = insideCenter;
    outInsideSphere = insideSphere;
}

// Tests one view-space corner against homogeneous lines and oriented faces with fail-open slack.
static inline bool PortOccIsViewPointOccluded(const PortActiveOccView &occV, float vx, float vy, float vz)
{
    if (!(vz > 1.0f))
        return false;
    const float edgeSlack = 1e-4f * vz;
    for (unsigned line = 0; line < occV.linesUsed; line++) {
        if (occV.lines[line].Eval(vx, vy, vz) < edgeSlack)
            return false;
    }
    for (unsigned f = 0; f < occV.facesUsed; f++) {
        if (occV.faceNormals[f].Eval(vx, vy, vz) - occV.faceOffset[f] <= 1e-4f)
            return false;
    }
    return true;
}

// Clips a view-space segment against nearClipZ and projects the clipped endpoint to screen space.
static inline bool PortOccClipViewEdge(float x1, float y1, float z1, float x2, float y2, float z2, float nearClipZ,
                                       float screenW, float screenH, float &outSX, float &outSY, float &outSZ)
{
    const float diff1 = fabsf(z1 - nearClipZ);
    const float diff2 = fabsf(z2 - nearClipZ);
    const float denom = diff1 + diff2;
    if (!(denom > 0.0f))
        return false;
    const float interp = diff2 / denom;
    const float oneMinus = 1.0f - interp;
    const float cz = z1 * interp + z2 * oneMinus;
    if (!(cz > 1.0f))
        return false;
    const float cx = x1 * interp + x2 * oneMinus;
    const float cy = y1 * interp + y2 * oneMinus;
    const float recipZ = 1.0f / cz;
    outSX = cx * (recipZ * screenW);
    outSY = cy * (recipZ * screenH);
    outSZ = cz;
    return true;
}

struct PortOccluderCache {
    PortOccluderGeom slots[PORT_OCCLUDER_CACHE_SLOTS];
    uint32_t lruBits[(PORT_OCCLUDER_CACHE_SETS + 31) / 32];
    uint32_t generation;

    void InvalidateAll()
    {
        generation++;
        if (generation == 0) {
            memset(slots, 0, sizeof(slots));
            memset(lruBits, 0, sizeof(lruBits));
            generation = 1;
        }
    }

    inline unsigned SetIndex(const void *owner) const
    {
        unsigned long addr = (unsigned long)owner;
        return (unsigned)(((addr >> 1) * 2654435761u) >> 24) & (PORT_OCCLUDER_CACHE_SETS - 1);
    }
};

// Builds compact world-space occluder geometry matching CMatrix::SetRotateX/Y/Z and YRot * XRot * ZRot.
static inline void PortOccluderBuildGeom(PortOccluderGeom &out, const void *owner, uint32_t generation, float cx,
                                         float cy, float cz, float length, float width, float height, float rotX,
                                         float rotY, float rotZ)
{
    out.owner = owner;
    out.generation = generation;
    out.halfDiag = sqrtf(length * length + width * width + height * height);
    out.center[0] = cx;
    out.center[1] = cy;
    out.center[2] = cz;

    const float sx = sinf(rotX);
    const float cax = cosf(rotX);
    const float sy = sinf(rotY);
    const float cay = cosf(rotY);
    const float sz = sinf(rotZ);
    const float caz = cosf(rotZ);

    // First compute YX = YRot * XRot, matching Matrix.cpp's column basis layout.
    const float yx_xx = cay;
    const float yx_yx = 0.0f;
    const float yx_zx = -sy;
    const float yx_xy = sy * sx;
    const float yx_yy = cax;
    const float yx_zy = cay * sx;
    const float yx_xz = sy * cax;
    const float yx_yz = -sx;
    const float yx_zz = cay * cax;

    // Then Full = YX * ZRot, matching operator*(const CMatrix &, const CMatrix &).
    const float f_xx = yx_xx * caz + yx_xy * sz;
    const float f_yx = yx_yx * caz + yx_yy * sz;
    const float f_zx = yx_zx * caz + yx_zy * sz;
    const float f_xy = yx_xx * (-sz) + yx_xy * caz;
    const float f_yy = yx_yx * (-sz) + yx_yy * caz;
    const float f_zy = yx_zx * (-sz) + yx_zy * caz;
    const float f_xz = yx_xz;
    const float f_yz = yx_yz;
    const float f_zz = yx_zz;

    if (length == 0.0f || width == 0.0f || height == 0.0f) {
        out.isFlat = 1;
        float vx0 = 0.0f, vx1 = 0.0f, vx2 = 0.0f;
        float vy0 = 0.0f, vy1 = 0.0f, vy2 = 0.0f;
        if (length == 0.0f) {
            const float hw = width * 0.5f;
            const float hh = height * 0.5f;
            vx0 = f_xx * hw;
            vx1 = f_yx * hw;
            vx2 = f_zx * hw;
            vy0 = f_xz * hh;
            vy1 = f_yz * hh;
            vy2 = f_zz * hh;
        } else if (width == 0.0f) {
            const float hl = length * 0.5f;
            const float hh = height * 0.5f;
            vx0 = f_xy * hl;
            vx1 = f_yy * hl;
            vx2 = f_zy * hl;
            vy0 = f_xz * hh;
            vy1 = f_yz * hh;
            vy2 = f_zz * hh;
        } else {
            const float hl = length * 0.5f;
            const float hw = width * 0.5f;
            vx0 = f_xy * hl;
            vx1 = f_yy * hl;
            vx2 = f_zy * hl;
            vy0 = f_xx * hw;
            vy1 = f_yx * hw;
            vy2 = f_zx * hw;
        }

        out.halfAxes[0][0] = vx0;
        out.halfAxes[0][1] = vx1;
        out.halfAxes[0][2] = vx2;
        out.halfAxes[1][0] = vy0;
        out.halfAxes[1][1] = vy1;
        out.halfAxes[1][2] = vy2;

        float nx = vx1 * vy2 - vx2 * vy1;
        float ny = vx2 * vy0 - vx0 * vy2;
        float nz = vx0 * vy1 - vx1 * vy0;
        const float nlenSq = nx * nx + ny * ny + nz * nz;
        if (nlenSq > 0.0f) {
            const float invLen = 1.0f / sqrtf(nlenSq);
            nx *= invLen;
            ny *= invLen;
            nz *= invLen;
        } else {
            nx = 1.0f;
            ny = 0.0f;
            nz = 0.0f;
        }
        out.halfAxes[2][0] = nx;
        out.halfAxes[2][1] = ny;
        out.halfAxes[2][2] = nz;
        out.axisLen[0] = cx * nx + cy * ny + cz * nz;
        out.axisLen[1] = 0.0f;
        out.axisLen[2] = 0.0f;
        return;
    }

    out.isFlat = 0;
    const float hl = length * 0.5f;
    const float hw = width * 0.5f;
    const float hh = height * 0.5f;

    out.halfAxes[0][0] = f_xy * hl;
    out.halfAxes[0][1] = f_yy * hl;
    out.halfAxes[0][2] = f_zy * hl;
    out.halfAxes[1][0] = f_xx * hw;
    out.halfAxes[1][1] = f_yx * hw;
    out.halfAxes[1][2] = f_zx * hw;
    out.halfAxes[2][0] = f_xz * hh;
    out.halfAxes[2][1] = f_yz * hh;
    out.halfAxes[2][2] = f_zz * hh;

    for (int a = 0; a < 3; a++) {
        const float ax = out.halfAxes[a][0];
        const float ay = out.halfAxes[a][1];
        const float az = out.halfAxes[a][2];
        out.axisLen[a] = sqrtf(ax * ax + ay * ay + az * az);
    }
}

static inline const PortOccluderGeom &PortOccluderGetGeom(PortOccluderCache &cache, const void *owner, float cx,
                                                          float cy, float cz, float length, float width, float height,
                                                          float rotX, float rotY, float rotZ)
{
    if (cache.generation == 0)
        cache.generation = 1;
    const unsigned set = cache.SetIndex(owner);
    const unsigned base = set * PORT_OCCLUDER_CACHE_WAYS;
    const uint32_t bit = 1u << (set & 31u);
    uint32_t &lruWord = cache.lruBits[set >> 5];

    PortOccluderGeom &way0 = cache.slots[base];
    if (way0.owner == owner && way0.generation == cache.generation) {
        lruWord |= bit;
        return way0;
    }
    PortOccluderGeom &way1 = cache.slots[base + 1u];
    if (way1.owner == owner && way1.generation == cache.generation) {
        lruWord &= ~bit;
        return way1;
    }

    const unsigned victim = (lruWord & bit) ? 1u : 0u;
    if (victim == 0u)
        lruWord |= bit;
    else
        lruWord &= ~bit;
    PortOccluderGeom &dst = cache.slots[base + victim];
    PortOccluderBuildGeom(dst, owner, cache.generation, cx, cy, cz, length, width, height, rotX, rotY, rotZ);
    return dst;
}

// Reconstructs the 4 world-space corners of a flat occluder from center and two half-axes.
static inline void PortOccluderFlatCorners(const PortOccluderGeom &geom, float outCorners[4][3])
{
    const float cx = geom.center[0], cy = geom.center[1], cz = geom.center[2];
    const float vx0 = geom.halfAxes[0][0], vx1 = geom.halfAxes[0][1], vx2 = geom.halfAxes[0][2];
    const float vy0 = geom.halfAxes[1][0], vy1 = geom.halfAxes[1][1], vy2 = geom.halfAxes[1][2];

    outCorners[0][0] = cx + vx0 + vy0;
    outCorners[0][1] = cy + vx1 + vy1;
    outCorners[0][2] = cz + vx2 + vy2;
    outCorners[1][0] = cx - vx0 + vy0;
    outCorners[1][1] = cy - vx1 + vy1;
    outCorners[1][2] = cz - vx2 + vy2;
    outCorners[2][0] = cx - vx0 - vy0;
    outCorners[2][1] = cy - vx1 - vy1;
    outCorners[2][2] = cz - vx2 - vy2;
    outCorners[3][0] = cx + vx0 - vy0;
    outCorners[3][1] = cy + vx1 - vy1;
    outCorners[3][2] = cz + vx2 - vy2;
}

// Reconstructs the 8 world-space corners of a box occluder from center and three half-axes.
static inline void PortOccluderBoxCorners(const PortOccluderGeom &geom, float outCorners[8][3])
{
    const float cx = geom.center[0], cy = geom.center[1], cz = geom.center[2];
    const float vx0 = geom.halfAxes[0][0], vx1 = geom.halfAxes[0][1], vx2 = geom.halfAxes[0][2];
    const float vy0 = geom.halfAxes[1][0], vy1 = geom.halfAxes[1][1], vy2 = geom.halfAxes[1][2];
    const float vz0 = geom.halfAxes[2][0], vz1 = geom.halfAxes[2][1], vz2 = geom.halfAxes[2][2];

    const float pxy0 = cx + vx0 + vy0, pxy1 = cy + vx1 + vy1, pxy2 = cz + vx2 + vy2;
    const float mxy0 = cx - vx0 + vy0, mxy1 = cy - vx1 + vy1, mxy2 = cz - vx2 + vy2;
    const float pmy0 = cx + vx0 - vy0, pmy1 = cy + vx1 - vy1, pmy2 = cz + vx2 - vy2;
    const float mmy0 = cx - vx0 - vy0, mmy1 = cy - vx1 - vy1, mmy2 = cz - vx2 - vy2;

    outCorners[0][0] = pxy0 + vz0;
    outCorners[0][1] = pxy1 + vz1;
    outCorners[0][2] = pxy2 + vz2;
    outCorners[1][0] = mxy0 + vz0;
    outCorners[1][1] = mxy1 + vz1;
    outCorners[1][2] = mxy2 + vz2;
    outCorners[2][0] = pmy0 + vz0;
    outCorners[2][1] = pmy1 + vz1;
    outCorners[2][2] = pmy2 + vz2;
    outCorners[3][0] = mmy0 + vz0;
    outCorners[3][1] = mmy1 + vz1;
    outCorners[3][2] = mmy2 + vz2;
    outCorners[4][0] = pxy0 - vz0;
    outCorners[4][1] = pxy1 - vz1;
    outCorners[4][2] = pxy2 - vz2;
    outCorners[5][0] = mxy0 - vz0;
    outCorners[5][1] = mxy1 - vz1;
    outCorners[5][2] = mxy2 - vz2;
    outCorners[6][0] = pmy0 - vz0;
    outCorners[6][1] = pmy1 - vz1;
    outCorners[6][2] = pmy2 - vz2;
    outCorners[7][0] = mmy0 - vz0;
    outCorners[7][1] = mmy1 - vz1;
    outCorners[7][2] = mmy2 - vz2;
}

// Evaluates which of the six box faces face the camera directly from center and half-axes.
static inline void PortOccluderBoxFacing(const PortOccluderGeom &geom, float camX, float camY, float camZ,
                                         bool outFacing[6])
{
    const float dx = camX - geom.center[0];
    const float dy = camY - geom.center[1];
    const float dz = camZ - geom.center[2];
    for (int a = 0; a < 3; a++) {
        const float dot = dx * geom.halfAxes[a][0] + dy * geom.halfAxes[a][1] + dz * geom.halfAxes[a][2];
        const float lenSq = geom.axisLen[a] * geom.axisLen[a];
        outFacing[a * 2 + 0] = (lenSq - dot) < 0.0f;
        outFacing[a * 2 + 1] = (lenSq + dot) < 0.0f;
    }
}

// Computes unit outward normal and plane offset for one active box face (0..5).
static inline void PortOccluderBoxFacePlane(const PortOccluderGeom &geom, int face, float &outNx, float &outNy,
                                            float &outNz, float &outOffset)
{
    const int a = face >> 1;
    const float sign = (face & 1) ? -1.0f : 1.0f;
    const float len = geom.axisLen[a];
    float nx = sign, ny = 0.0f, nz = 0.0f;
    if (len > 0.0f) {
        const float invLen = sign / len;
        nx = geom.halfAxes[a][0] * invLen;
        ny = geom.halfAxes[a][1] * invLen;
        nz = geom.halfAxes[a][2] * invLen;
    }
    outNx = nx;
    outNy = ny;
    outNz = nz;
    outOffset = geom.center[0] * nx + geom.center[1] * ny + geom.center[2] * nz + len;
}

#endif
