#include "shadow_job_3ds.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "shadow_atlas_3ds.h"
#include "sharp_shadow_3ds.h"

namespace {

const int32_t SHADOW_CLIP_MAX_POINTS = 10;
const int32_t SHAD_TYPE_ADDITIVE_VAL = 2;
const int32_t SHAD_TYPE_MASKCOLOR_VAL = 3;
const float COMPRESSED_TRANSLATION_SCALE = 128.0f;
const float COMPRESSED_NORMAL_SCALE = 4096.0f;
const int32_t MIN_NORMAL_Z = 409;
const float MIN_NORMAL_Z_RATIO = (float)(MIN_NORMAL_Z + 1) / COMPRESSED_NORMAL_SCALE;
const float MIN_NORMAL_Z_RATIO_SQ = MIN_NORMAL_Z_RATIO * MIN_NORMAL_Z_RATIO;
const float MIN_TRI_NORMAL_LEN_SQ = 1e-12f;

const int32_t POOL_MAX_SHADOWS = 48;
const int32_t POOL_MAX_CANDIDATES = 512;
const int32_t POOL_MAX_SECTIONS = 1024;
const int32_t POOL_MAX_POLYS = 512;
const int32_t POOL_MAX_VERTS = 2048;

PortShadowFrameBuffers gFrame;
bool gPoolTried;
bool gPoolReady;

struct Vec3 {
    float x;
    float y;
    float z;
};

enum { INOROUT_FIRST = 0, INOROUT_IN = 1, INOROUT_OUT = 2 };

static inline int32_t QuantizeMinBound(float val)
{
    const float scaled = val * COMPRESSED_TRANSLATION_SCALE;
    if (!(scaled > -32769.0f))
        return -32769;
    if (scaled >= 32768.0f)
        return 32768;
    return (int32_t)floorf(scaled) - 1;
}

static inline int32_t QuantizeMaxBound(float val)
{
    const float scaled = val * COMPRESSED_TRANSLATION_SCALE;
    if (!(scaled < 32768.0f))
        return 32768;
    if (scaled <= -32769.0f)
        return -32769;
    return (int32_t)ceilf(scaled) + 1;
}

static inline void DecompressVert(Vec3 &out, const PortShadowColVert &cv)
{
    out.x = cv.x / COMPRESSED_TRANSLATION_SCALE;
    out.y = cv.y / COMPRESSED_TRANSLATION_SCALE;
    out.z = cv.z / COMPRESSED_TRANSLATION_SCALE;
}

static inline void AffectColor(const PortShadowJobInput &in, uint8_t shadowType, uint8_t lightingMult, uint8_t origR,
                               uint8_t origG, uint8_t origB, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (shadowType == SHAD_TYPE_ADDITIVE_VAL) {
        *r = origR;
        *g = origG;
        *b = origB;
        return;
    }
    const int32_t day = lightingMult & 0xf;
    const int32_t night = lightingMult >> 4;
    const float polyMult = 0.3f + day * in.dayScale + night * in.nightScale;
    const float colMult = in.dayNightMult < polyMult ? in.dayNightMult : polyMult;
    *r = (uint8_t)(origR * colMult);
    *g = (uint8_t)(origG * colMult);
    *b = (uint8_t)(origB * colMult);
}

static inline int32_t ClipEdge(const Vec3 *fromList, const Vec3 *fromTex, int32_t fromCount, Vec3 *toList, Vec3 *toTex,
                               float ex0, float ey0, float ex1, float ey1)
{
    int32_t outCount = 0;
    if (fromCount <= 0)
        return 0;
    int inOrOut = INOROUT_FIRST;
    const float deltaX = ex1 - ex0;
    const float deltaY = ey1 - ey0;

    for (int32_t point = 0; point < fromCount; point++) {
        const float distance = (fromList[point].x - ex0) * deltaY - (fromList[point].y - ey0) * deltaX;
        if (distance > 0.0f) {
            if (inOrOut == INOROUT_OUT) {
                if (outCount >= SHADOW_CLIP_MAX_POINTS)
                    return outCount;
                const float oldDist = (fromList[point - 1].x - ex0) * deltaY - (fromList[point - 1].y - ey0) * deltaX;
                const float interp = fabsf(oldDist) / (fabsf(oldDist) + fabsf(distance));
                toTex[outCount].x = fromTex[point].x * interp + fromTex[point - 1].x * (1.0f - interp);
                toTex[outCount].y = fromTex[point].y * interp + fromTex[point - 1].y * (1.0f - interp);
                toList[outCount].x = fromList[point].x * interp + fromList[point - 1].x * (1.0f - interp);
                toList[outCount++].y = fromList[point].y * interp + fromList[point - 1].y * (1.0f - interp);
            }
            if (outCount >= SHADOW_CLIP_MAX_POINTS)
                return outCount;
            toTex[outCount].x = fromTex[point].x;
            toTex[outCount].y = fromTex[point].y;
            toList[outCount].x = fromList[point].x;
            toList[outCount++].y = fromList[point].y;
            inOrOut = INOROUT_IN;
        } else {
            if (inOrOut == INOROUT_IN) {
                if (outCount >= SHADOW_CLIP_MAX_POINTS)
                    return outCount;
                const float oldDist = (fromList[point - 1].x - ex0) * deltaY - (fromList[point - 1].y - ey0) * deltaX;
                const float interp = fabsf(oldDist) / (fabsf(oldDist) + fabsf(distance));
                toTex[outCount].x = fromTex[point].x * interp + fromTex[point - 1].x * (1.0f - interp);
                toTex[outCount].y = fromTex[point].y * interp + fromTex[point - 1].y * (1.0f - interp);
                toList[outCount].x = fromList[point].x * interp + fromList[point - 1].x * (1.0f - interp);
                toList[outCount++].y = fromList[point].y * interp + fromList[point - 1].y * (1.0f - interp);
            }
            inOrOut = INOROUT_OUT;
        }
    }

    const float closeDist = ((fromList[0].x - ex0) * deltaY) - (fromList[0].y - ey0) * deltaX;
    if ((closeDist > 0.0f && inOrOut == INOROUT_OUT) || (closeDist <= 0.0f && inOrOut == INOROUT_IN)) {
        if (outCount >= SHADOW_CLIP_MAX_POINTS)
            return outCount;
        const float oldDist =
            (fromList[fromCount - 1].x - ex0) * deltaY - (fromList[fromCount - 1].y - ey0) * deltaX;
        const float interp = fabsf(oldDist) / (fabsf(oldDist) + fabsf(closeDist));
        toTex[outCount].x = fromTex[0].x * interp + fromTex[fromCount - 1].x * (1.0f - interp);
        toTex[outCount].y = fromTex[0].y * interp + fromTex[fromCount - 1].y * (1.0f - interp);
        toList[outCount].x = fromList[0].x * interp + fromList[fromCount - 1].x * (1.0f - interp);
        toList[outCount++].y = fromList[0].y * interp + fromList[fromCount - 1].y * (1.0f - interp);
    }
    return outCount;
}

void CutShadowAgainstCandidate(const PortShadowJobInput &in, const PortShadowSpec &shad,
                               const PortShadowCandidate &cand, PortShadowJobOutput &out, PortShadowResult &res,
                               int32_t &maskIndicesEmitted)
{
    if (!cand.verts || !cand.tris || cand.numTris <= 0)
        return;

    // Keep all clipping scratch buffers on the stack so worker threads never share statics.
    Vec3 list[2][SHADOW_CLIP_MAX_POINTS];
    Vec3 tex[2][SHADOW_CLIP_MAX_POINTS];
    Vec3 points[4];

    const float fwdTX = shad.forwardX * cand.entRight[0] + shad.forwardY * cand.entRight[1];
    const float fwdTY = shad.forwardX * cand.entForward[0] + shad.forwardY * cand.entForward[1];
    const float sideTX = shad.sideX * cand.entRight[0] + shad.sideY * cand.entRight[1];
    const float sideTY = shad.sideX * cand.entForward[0] + shad.sideY * cand.entForward[1];
    const float baseX = shad.posX - cand.entPos[0];
    const float baseY = shad.posY - cand.entPos[1];
    const float baseTX = baseX * cand.entRight[0] + baseY * cand.entRight[1];
    const float baseTY = baseX * cand.entForward[0] + baseY * cand.entForward[1];

    points[0].x = baseTX + fwdTX - sideTX;
    points[0].y = baseTY + fwdTY - sideTY;
    points[1].x = baseTX + fwdTX + sideTX;
    points[1].y = baseTY + fwdTY + sideTY;
    points[2].x = baseTX - fwdTX + sideTX;
    points[2].y = baseTY - fwdTY + sideTY;
    points[3].x = baseTX - fwdTX - sideTX;
    points[3].y = baseTY - fwdTY - sideTY;

    const float shadowZ = shad.posZ - cand.entPos[2];
    const float shadowZMin = shadowZ - shad.shadowDepth;

    float minTX = points[0].x < points[1].x ? points[0].x : points[1].x;
    float minTX2 = points[2].x < points[3].x ? points[2].x : points[3].x;
    if (minTX2 < minTX)
        minTX = minTX2;
    float maxTX = points[0].x > points[1].x ? points[0].x : points[1].x;
    float maxTX2 = points[2].x > points[3].x ? points[2].x : points[3].x;
    if (maxTX2 > maxTX)
        maxTX = maxTX2;
    float minTY = points[0].y < points[1].y ? points[0].y : points[1].y;
    float minTY2 = points[2].y < points[3].y ? points[2].y : points[3].y;
    if (minTY2 < minTY)
        minTY = minTY2;
    float maxTY = points[0].y > points[1].y ? points[0].y : points[1].y;
    float maxTY2 = points[2].y > points[3].y ? points[2].y : points[3].y;
    if (maxTY2 > maxTY)
        maxTY = maxTY2;

    const int32_t qMinX = QuantizeMinBound(minTX);
    const int32_t qMaxX = QuantizeMaxBound(maxTX);
    const int32_t qMinY = QuantizeMinBound(minTY);
    const int32_t qMaxY = QuantizeMaxBound(maxTY);
    const int32_t qMinZ = QuantizeMinBound(shadowZMin);
    const int32_t qMaxZ = QuantizeMaxBound(shadowZ);

    const int32_t numSect = cand.useSections ? (int32_t)cand.numSections : 1;
    for (int32_t s = 0; s < numSect; s++) {
        int32_t startTri = 0;
        int32_t endTri = cand.numTris;
        if (cand.useSections) {
            if (!in.sections || cand.firstSection < 0 || cand.firstSection + s >= in.numSections)
                continue;
            const PortShadowSection &sec = in.sections[cand.firstSection + s];
            if (!(maxTX > sec.minX && minTX < sec.maxX && maxTY > sec.minY && minTY < sec.maxY && shadowZ > sec.minZ &&
                  shadowZMin < sec.maxZ)) {
                continue;
            }
            startTri = sec.startIndex;
            endTri = sec.endIndex + 1;
            if (startTri < 0)
                startTri = 0;
            if (endTri > cand.numTris)
                endTri = cand.numTris;
        }

        for (int32_t triIdx = startTri; triIdx < endTri; triIdx++) {
            if (shad.shadowType == SHAD_TYPE_MASKCOLOR_VAL && maskIndicesEmitted >= in.maskColorMaxIndices)
                return;
            const PortShadowColTri &tri = cand.tris[triIdx];
            const PortShadowColVert &cv1 = cand.verts[tri.idx1];
            const PortShadowColVert &cv2 = cand.verts[tri.idx2];
            const PortShadowColVert &cv3 = cand.verts[tri.idx3];
            if (!((cv1.x > qMinX || cv2.x > qMinX || cv3.x > qMinX) &&
                  (cv1.x < qMaxX || cv2.x < qMaxX || cv3.x < qMaxX) &&
                  (cv1.y > qMinY || cv2.y > qMinY || cv3.y > qMinY) &&
                  (cv1.y < qMaxY || cv2.y < qMaxY || cv3.y < qMaxY) &&
                  (cv1.z < qMaxZ || cv2.z < qMaxZ || cv3.z < qMaxZ) &&
                  (cv1.z > qMinZ || cv2.z > qMinZ || cv3.z > qMinZ))) {
                continue;
            }

            Vec3 v1, v2, v3;
            DecompressVert(v1, cv1);
            DecompressVert(v2, cv2);
            DecompressVert(v3, cv3);
            if (!((v1.x > minTX || v2.x > minTX || v3.x > minTX) && (v1.x < maxTX || v2.x < maxTX || v3.x < maxTX) &&
                  (v1.y > minTY || v2.y > minTY || v3.y > minTY) && (v1.y < maxTY || v2.y < maxTY || v3.y < maxTY) &&
                  (v1.z < shadowZ || v2.z < shadowZ || v3.z < shadowZ) &&
                  (v1.z > shadowZMin || v2.z > shadowZMin || v3.z > shadowZMin))) {
                continue;
            }

            // Match CColTrianglePlane::Set winding: cross(v3 - v1, v2 - v1).
            const float e1x = v3.x - v1.x;
            const float e1y = v3.y - v1.y;
            const float e1z = v3.z - v1.z;
            const float e2x = v2.x - v1.x;
            const float e2y = v2.y - v1.y;
            const float e2z = v2.z - v1.z;
            const float rawNx = e1y * e2z - e1z * e2y;
            const float rawNy = e1z * e2x - e1x * e2z;
            const float rawNz = e1x * e2y - e1y * e2x;
            const float lenSq = rawNx * rawNx + rawNy * rawNy + rawNz * rawNz;
            if (!(lenSq > MIN_TRI_NORMAL_LEN_SQ))
                continue;
            if (!(rawNz * rawNz >= lenSq * MIN_NORMAL_Z_RATIO_SQ))
                continue;

            for (int k = 0; k < 4; k++) {
                list[0][k].x = points[k].x;
                list[0][k].y = points[k].y;
            }
            tex[0][0].x = 0.0f;
            tex[0][0].y = 0.0f;
            tex[0][1].x = 1.0f;
            tex[0][1].y = 0.0f;
            tex[0][2].x = 1.0f;
            tex[0][2].y = 1.0f;
            tex[0][3].x = 0.0f;
            tex[0][3].y = 1.0f;

            int32_t count = ClipEdge(list[0], tex[0], 4, list[1], tex[1], v1.x, v1.y, v2.x, v2.y);
            count = ClipEdge(list[1], tex[1], count, list[0], tex[0], v2.x, v2.y, v3.x, v3.y);
            count = ClipEdge(list[0], tex[0], count, list[1], tex[1], v3.x, v3.y, v1.x, v1.y);
            if (count < 3)
                continue;

            const Vec3 *outList = list[1];
            const Vec3 *outTex = tex[1];
            const float invLen = 1.0f / sqrtf(lenSq);
            const float nx = rawNx * invLen;
            const float ny = rawNy * invLen;
            const float nz = rawNz * invLen;
            const float normOffset = nx * v1.x + ny * v1.y + nz * v1.z;
            const float invNormalZ = -1.0f / nz;

            const int32_t triIndices = (count - 2) * 3;
            if (shad.shadowType == SHAD_TYPE_MASKCOLOR_VAL &&
                maskIndicesEmitted + triIndices > in.maskColorMaxIndices) {
                return;
            }
            if (out.numPolys >= out.maxPolys || out.numVerts + count > out.maxVerts) {
                res.overflow = 1;
                out.overflow = 1;
                return;
            }

            uint8_t colR, colG, colB;
            AffectColor(in, shad.shadowType, tri.lighting, shad.red, shad.green, shad.blue, &colR, &colG, &colB);
            const uint8_t alpha = (uint8_t)shad.brightness;

            PortShadowPoly &poly = out.polys[out.numPolys++];
            poly.firstVert = (uint16_t)out.numVerts;
            poly.numVerts = (uint8_t)count;
            poly.pad = 0;
            res.numPolys++;

            for (int32_t c = 0; c < count; c++) {
                const float px = outList[c].x;
                const float py = outList[c].y;
                const float pz = (((px * nx) + (py * ny)) - normOffset) * invNormalZ;
                float wx, wy, wz;
                if (cand.hasFullMat) {
                    wx = cand.entRight[0] * px + cand.entForward[0] * py + cand.entUp[0] * pz + cand.entPos[0];
                    wy = cand.entRight[1] * px + cand.entForward[1] * py + cand.entUp[1] * pz + cand.entPos[1];
                    wz = cand.entRight[2] * px + cand.entForward[2] * py + cand.entUp[2] * pz + cand.entPos[2];
                } else {
                    wx = cand.entRight[0] * px + cand.entForward[0] * py + cand.entPos[0];
                    wy = cand.entRight[1] * px + cand.entForward[1] * py + cand.entPos[1];
                    wz = pz + cand.entPos[2];
                }
                float outU = outTex[c].x * shad.textureScale;
                float outV = outTex[c].y * shad.textureScale;
                if (shad.shadowType == SHAD_TYPE_MASKCOLOR_VAL) {
                    const float shadeV = shad.uniformShade ? 0.25f : outTex[c].y;
                    PortSharpShadowTintedShade(shad.red, shadeV, in.maskColorDaylight, &colR, &colG, &colB);
                    if (shad.atlasSlotIndex >= 0) {
                        PortShadowAtlasRemapUv(outU, outV, shad.uvMinU, shad.uvMinV, shad.uvMaxU, shad.uvMaxV, &outU,
                                               &outV);
                    }
                }
                PortShadowVertex &v = out.verts[out.numVerts++];
                v.x = wx;
                v.y = wy;
                v.z = wz + 0.06f;
                v.u = outU;
                v.v = outV;
                v.r = colR;
                v.g = colG;
                v.b = colB;
                v.a = alpha;
            }
            if (shad.shadowType == SHAD_TYPE_MASKCOLOR_VAL)
                maskIndicesEmitted += triIndices;
        }
    }
}

void ShadowJobEntry(void *arg)
{
    PortShadowFrameBuffers *buf = (PortShadowFrameBuffers *)arg;
    PortShadowCutBatch(buf->input, buf->output);
}

}  // namespace

void PortShadowCutBatch(const PortShadowJobInput &in, PortShadowJobOutput &out)
{
    out.numResults = 0;
    out.numPolys = 0;
    out.numVerts = 0;
    out.overflow = 0;
    if (!in.shadows || !out.results || in.numShadows <= 0)
        return;

    const int32_t count = in.numShadows <= out.maxResults ? in.numShadows : out.maxResults;
    if (count < in.numShadows)
        out.overflow = 1;

    for (int32_t s = 0; s < count; s++) {
        const PortShadowSpec &shad = in.shadows[s];
        PortShadowResult &res = out.results[s];
        const int32_t savedPolys = out.numPolys;
        const int32_t savedVerts = out.numVerts;
        memset(&res, 0, sizeof(res));
        res.firstPoly = savedPolys;
        int32_t maskIndicesEmitted = 0;
        for (int32_t c = 0; c < shad.numCandidates; c++) {
            const int32_t idx = shad.firstCandidate + c;
            if (!in.candidates || idx < 0 || idx >= in.numCandidates)
                break;
            CutShadowAgainstCandidate(in, shad, in.candidates[idx], out, res, maskIndicesEmitted);
            if (res.overflow) {
                // Rewind partial polygons so the main-thread fallback renders the entire shadow once.
                out.numPolys = savedPolys;
                out.numVerts = savedVerts;
                res.numPolys = 0;
                break;
            }
        }
    }
    out.numResults = count;
}

PortShadowFrameBuffers *PortShadowJobAcquireBuffers()
{
    if (gFrame.valid)
        PortShadowJobCancelPending();
    if (!gPoolTried) {
        gPoolTried = true;
        gFrame.shadows = (PortShadowSpec *)malloc((size_t)POOL_MAX_SHADOWS * sizeof(PortShadowSpec));
        gFrame.candidates = (PortShadowCandidate *)malloc((size_t)POOL_MAX_CANDIDATES * sizeof(PortShadowCandidate));
        gFrame.sections = (PortShadowSection *)malloc((size_t)POOL_MAX_SECTIONS * sizeof(PortShadowSection));
        gFrame.output.results = (PortShadowResult *)malloc((size_t)POOL_MAX_SHADOWS * sizeof(PortShadowResult));
        gFrame.output.polys = (PortShadowPoly *)malloc((size_t)POOL_MAX_POLYS * sizeof(PortShadowPoly));
        gFrame.output.verts = (PortShadowVertex *)malloc((size_t)POOL_MAX_VERTS * sizeof(PortShadowVertex));
        gPoolReady = gFrame.shadows && gFrame.candidates && gFrame.sections && gFrame.output.results &&
                     gFrame.output.polys && gFrame.output.verts;
        if (gPoolReady) {
            gFrame.maxShadows = POOL_MAX_SHADOWS;
            gFrame.maxCandidates = POOL_MAX_CANDIDATES;
            gFrame.maxSections = POOL_MAX_SECTIONS;
            gFrame.output.maxResults = POOL_MAX_SHADOWS;
            gFrame.output.maxPolys = POOL_MAX_POLYS;
            gFrame.output.maxVerts = POOL_MAX_VERTS;
        } else {
            PortShadowJobReleaseBuffers();
            gPoolTried = true;
        }
    }
    if (!gPoolReady)
        return NULL;
    gFrame.jobHandle = -1;
    gFrame.valid = false;
    gFrame.numGroups = 0;
    memset(gFrame.culled, 0, sizeof(gFrame.culled));
    memset(gFrame.overflowedShadow, 0, sizeof(gFrame.overflowedShadow));
    gFrame.input.shadows = gFrame.shadows;
    gFrame.input.candidates = gFrame.candidates;
    gFrame.input.sections = gFrame.sections;
    gFrame.input.numShadows = 0;
    gFrame.input.numCandidates = 0;
    gFrame.input.numSections = 0;
    return &gFrame;
}

void PortShadowJobReleaseBuffers()
{
    PortShadowJobCancelPending();
    free(gFrame.shadows);
    free(gFrame.candidates);
    free(gFrame.sections);
    free(gFrame.output.results);
    free(gFrame.output.polys);
    free(gFrame.output.verts);
    memset(&gFrame, 0, sizeof(gFrame));
    gFrame.jobHandle = -1;
    gPoolTried = false;
    gPoolReady = false;
}

void PortShadowJobSubmit(PortShadowFrameBuffers *buf)
{
    if (!buf)
        return;
    buf->valid = true;
    buf->jobHandle = PortCore2JobsSubmit(PORT_CORE2_JOB_SHADOW, ShadowJobEntry, buf);
    if (buf->jobHandle < 0)
        PortShadowCutBatch(buf->input, buf->output);
}

PortShadowFrameBuffers *PortShadowJobTakeAndJoin()
{
    if (!gFrame.valid)
        return NULL;
    if (gFrame.jobHandle >= 0) {
        PortCore2JobsJoin(gFrame.jobHandle);
        gFrame.jobHandle = -1;
    }
    gFrame.valid = false;
    return &gFrame;
}

void PortShadowJobCancelPending()
{
    if (!gFrame.valid)
        return;
    if (gFrame.jobHandle >= 0) {
        PortCore2JobsCancelOrJoin(gFrame.jobHandle);
        gFrame.jobHandle = -1;
    }
    gFrame.valid = false;
}
