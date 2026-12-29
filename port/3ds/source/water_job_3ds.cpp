#include "water_job_3ds.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

const float WATER_PI = 3.1415927f;
const float WATER_TWOPI = WATER_PI * 2.0f;
const float WATER_SIN_TABLE_SIZE = 256.0f;
const float WATER_SUN_DIR = 0.577f;
const float WATER_TEXTURE_SCALE = 0.04f;
const int32_t WATER_MAX_POLY_SIZE = 500;
const int32_t WATER_TRI_INDICES = 3;
const int32_t WATER_TRI_VERTICES = 3;
const int32_t WATER_QUAD_INDICES = 6;
const int32_t WATER_QUAD_VERTICES = 4;

const uint32_t BIG_WAVES_PERIOD = 4096;
const float BIG_WAVES_PERIOD_F = 4096.0f;
const float BIG_WAVES_LENGTH = 50.0f;
const float BIG_WAVES_MULT = 0.6f;
const uint32_t SMALL_WAVES1_PERIOD = 3500;
const float SMALL_WAVES1_PERIOD_F = 3500.0f;
const float SMALL_WAVES1_LENGTH_X = 24.0f;
const float SMALL_WAVES1_LENGTH_Y = 21.0f;
const float SMALL_WAVES1_MULT = 0.1f;
const uint32_t SMALL_WAVES2_PERIOD = 2900;
const float SMALL_WAVES2_PERIOD_F = 2900.0f;
const float SMALL_WAVES2_LENGTH = 17.0f;
const float SMALL_WAVES2_MULT = 0.05f;

const int32_t POOL_MAX_TRIS = 512;
const int32_t POOL_MAX_QUADS = 512;
const int32_t POOL_MAX_BLOCKS = 256;
const int32_t POOL_MAX_VERTS = 3072;
const int32_t POOL_MAX_INDICES = 9216;
const int32_t POOL_MAX_BATCHES = 128;
const int32_t POOL_MAX_FOG_RECTS = 512;

PortWaterFrameBuffers gFrame;
bool gPoolTried;
bool gPoolReady;

static inline PortWaterRenPar InterpPar(PortWaterRenPar p1, PortWaterRenPar p2, float i)
{
    PortWaterRenPar r;
    r.z = p1.z * (1.0f - i) + p2.z * i;
    r.bigWaves = p1.bigWaves * (1.0f - i) + p2.bigWaves * i;
    r.smallWaves = p1.smallWaves * (1.0f - i) + p2.smallWaves * i;
    r.flowX = 0;
    r.flowY = 0;
    return r;
}

static inline float FindWaveMult(float distToCam, int32_t detailedDist)
{
    float result = 1.0f;
    distToCam /= (float)detailedDist;
    if (distToCam > 1.0f)
        result = 0.0f;
    else if (distToCam > 0.75f)
        result = (1.0f - distToCam) * 4.0f;
    return result;
}

static inline float SinTabel(const float sinTable[256], float arg)
{
    return sinTable[(int32_t)(arg * (WATER_SIN_TABLE_SIZE / WATER_TWOPI)) & 0xff];
}

struct WaterBuilder {
    const PortWaterJobInput *in;
    PortWaterJobOutput *out;
    PortWaterColor waterColor;
    PortWaterColor waterColorDebug;
    int32_t curVerts;
    int32_t curIndices;
    int32_t curBatchFirstVert;
    int32_t curBatchFirstIndex;

    void FlushBatch()
    {
        if (out->overflow || curVerts <= 0)
            return;
        if (out->numBatches >= out->maxBatches) {
            out->overflow = 1;
            return;
        }
        PortWaterBatch &b = out->batches[out->numBatches++];
        b.firstVert = (uint16_t)curBatchFirstVert;
        b.numVerts = (uint16_t)curVerts;
        b.firstIndex = (uint16_t)curBatchFirstIndex;
        b.numIndices = (uint16_t)curIndices;
        curBatchFirstVert = out->numVerts;
        curBatchFirstIndex = out->numIndices;
        curVerts = 0;
        curIndices = 0;
    }

    bool Reserve(int32_t verts, int32_t indices)
    {
        if (out->overflow)
            return false;
        if (out->numVerts + verts > out->maxVerts || out->numIndices + indices > out->maxIndices) {
            out->overflow = 1;
            return false;
        }
        return true;
    }

    void PushFogRect(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY)
    {
        if (out->overflow)
            return;
        if (out->numFogRects >= out->maxFogRects) {
            out->overflow = 1;
            return;
        }
        PortWaterFogRect &r = out->fogRects[out->numFogRects++];
        r.minX = minX;
        r.minY = minY;
        r.maxX = maxX;
        r.maxY = maxY;
    }

    void CalcWaves(int32_t x, int32_t y, float bigAmp, float smallAmp, float *outHeight, float *outShading) const
    {
        if (x < 0)
            x = -x;
        if (y < 0)
            y = -y;
        const float mult = in->multX[(x / 2) & 7] * in->multY[(y / 2) & 7] * in->wavyness;
        const uint32_t t = in->timeMs - in->waterTimeOffset;

        float arg = (t % BIG_WAVES_PERIOD) * (WATER_TWOPI / BIG_WAVES_PERIOD_F) +
                    x * (WATER_TWOPI / BIG_WAVES_LENGTH) + y * (WATER_TWOPI / BIG_WAVES_LENGTH);
        *outHeight += mult * BIG_WAVES_MULT * bigAmp * SinTabel(in->sinTable, arg);
        float c = mult * BIG_WAVES_MULT * bigAmp * (WATER_TWOPI / BIG_WAVES_LENGTH) *
                  in->sinTable[(int32_t)(arg * WATER_SIN_TABLE_SIZE / WATER_TWOPI + WATER_SIN_TABLE_SIZE / 4.0f) & 0xff];
        float nx = -c;
        float ny = -c;
        float nz = 1.0f;

        arg = (t % SMALL_WAVES1_PERIOD) * (WATER_TWOPI / SMALL_WAVES1_PERIOD_F) +
              x * (WATER_TWOPI / SMALL_WAVES1_LENGTH_X) + y * (WATER_TWOPI / SMALL_WAVES1_LENGTH_Y);
        *outHeight += mult * SMALL_WAVES1_MULT * smallAmp * SinTabel(in->sinTable, arg);
        c = mult * SMALL_WAVES1_MULT * smallAmp * (WATER_TWOPI / SMALL_WAVES1_LENGTH_X) *
            in->sinTable[(int32_t)(arg * WATER_SIN_TABLE_SIZE / WATER_TWOPI + WATER_SIN_TABLE_SIZE / 4.0f) & 0xff];
        nx += c;
        ny += c;

        arg = (t % SMALL_WAVES2_PERIOD) * (WATER_TWOPI / SMALL_WAVES2_PERIOD_F) +
              y * (WATER_TWOPI / SMALL_WAVES2_LENGTH);
        *outHeight += mult * SMALL_WAVES2_MULT * smallAmp * SinTabel(in->sinTable, arg);
        c = mult * SMALL_WAVES2_MULT * smallAmp * (WATER_TWOPI / SMALL_WAVES2_LENGTH) *
            in->sinTable[(int32_t)(arg * WATER_SIN_TABLE_SIZE / WATER_TWOPI + WATER_SIN_TABLE_SIZE / 4.0f) & 0xff];
        nx += c;

        const float magSq = nx * nx + ny * ny + nz * nz;
        if (magSq > 0.0f) {
            const float inv = 1.0f / sqrtf(magSq);
            nx *= inv;
            ny *= inv;
            nz *= inv;
        } else {
            nx = 1.0f;
            ny = 0.0f;
            nz = 0.0f;
        }

        const float dot = WATER_SUN_DIR * nx + WATER_SUN_DIR * ny + WATER_SUN_DIR * nz;
        const float clamped = dot > 0.0f ? dot : 0.0f;
        *outShading = clamped * in->shadingScale + in->shadingOffset;
    }

    void RenderHighDetailTri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2,
                             int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (out->overflow)
            return;
        const float cx = (x1 + x2 + x3) * 0.3333333f;
        const float cy = (y1 + y2 + y3) * 0.3333333f;
        if (!PortCore2IsSphereVisible(in->frustum, cx, cy, p1.z, (x2 - x1) * 0.71f))
            return;
        const int32_t sizeInPolys = (x2 - x1) / 2;
        if (sizeInPolys <= 0)
            return;
        const int32_t polysNeeded = sizeInPolys * sizeInPolys;
        int32_t vertsNeeded = 0;
        for (int32_t c = 1; c <= sizeInPolys + 1; c++)
            vertsNeeded += c;
        if (polysNeeded * WATER_TRI_INDICES >= PORT_WATER_BATCH_INDEX_LIMIT ||
            vertsNeeded >= PORT_WATER_BATCH_VERT_LIMIT) {
            SplitTriX(x1 + 2 * (sizeInPolys / 2), x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }

        FlushBatch();
        if (!Reserve(vertsNeeded, polysNeeded * WATER_TRI_INDICES))
            return;

        const float invSize = 1.0f / sizeInPolys;
        int32_t startX, startY, stepX, stepY;
        float startZ, startBig, startSmall, dzX, dzY, dbX, dbY, dsX, dsY;
        if (x1 == x3) {
            startX = x1;
            startY = y1;
            startZ = p1.z;
            stepX = (x2 - x1) / sizeInPolys;
            stepY = (y3 - y1) / sizeInPolys;
            dzX = (p2.z - p1.z) * invSize;
            dzY = (p3.z - p1.z) * invSize;
            startBig = p1.bigWaves;
            startSmall = p1.smallWaves;
            dbX = (p2.bigWaves - p1.bigWaves) * invSize;
            dbY = (p3.bigWaves - p1.bigWaves) * invSize;
            dsX = (p2.smallWaves - p1.smallWaves) * invSize;
            dsY = (p3.smallWaves - p1.smallWaves) * invSize;
        } else {
            startX = x2;
            startY = y2;
            startZ = p2.z;
            stepX = (x1 - x2) / sizeInPolys;
            stepY = (y3 - y2) / sizeInPolys;
            dzX = (p1.z - p2.z) * invSize;
            dzY = (p3.z - p2.z) * invSize;
            startBig = p2.bigWaves;
            startSmall = p2.smallWaves;
            dbX = (p1.bigWaves - p2.bigWaves) * invSize;
            dbY = (p3.bigWaves - p2.bigWaves) * invSize;
            dsX = (p1.smallWaves - p2.smallWaves) * invSize;
            dsY = (p3.smallWaves - p2.smallWaves) * invSize;
        }
        float baseU = startX * WATER_TEXTURE_SCALE + in->textureShiftU;
        float baseV = startY * WATER_TEXTURE_SCALE + in->textureShiftV;
        baseU = baseU - floorf(baseU);
        baseV = baseV - floorf(baseV);

        for (int32_t yLoop = 0; yLoop <= sizeInPolys; yLoop++) {
            for (int32_t xLoop = 0; xLoop <= sizeInPolys - yLoop; xLoop++) {
                const int32_t vx = startX + xLoop * stepX;
                const int32_t vy = startY + yLoop * stepY;
                float vz = startZ + xLoop * dzX + yLoop * dzY;
                const float big = startBig + xLoop * dbX + yLoop * dbY;
                const float small = startSmall + xLoop * dsX + yLoop * dsY;
                const float dx = in->camPosX - (float)vx;
                const float dy = in->camPosY - (float)vy;
                const float amp = FindWaveMult(sqrtf(dx * dx + dy * dy), in->detailedWaterDist);
                float shading = WATER_SUN_DIR;
                CalcWaves(vx, vy, big * amp, small * amp, &vz, &shading);
                shading = WATER_SUN_DIR;
                PortWaterVertex &v = out->verts[out->numVerts];
                v.x = (float)vx;
                v.y = (float)vy;
                v.z = vz;
                v.u = baseU + xLoop * stepX * WATER_TEXTURE_SCALE;
                v.v = baseV + yLoop * stepY * WATER_TEXTURE_SCALE;
                v.r = (uint8_t)(shading * waterColor.r);
                v.g = (uint8_t)(shading * waterColor.g);
                v.b = (uint8_t)(shading * waterColor.b);
                v.a = in->alphaMain;

                if (yLoop != 0 && xLoop != 0) {
                    out->indices[out->numIndices + 0] = (uint16_t)curVerts;
                    out->indices[out->numIndices + 1] = (uint16_t)(curVerts - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curVerts - (sizeInPolys - yLoop + 3));
                    out->numIndices += WATER_TRI_INDICES;
                    curIndices += WATER_TRI_INDICES;
                    out->indices[out->numIndices + 0] = (uint16_t)curVerts;
                    out->indices[out->numIndices + 1] = (uint16_t)(curVerts - (sizeInPolys - yLoop) - 2);
                    out->indices[out->numIndices + 2] = (uint16_t)(curVerts - (sizeInPolys - yLoop + 3));
                    out->numIndices += WATER_TRI_INDICES;
                    curIndices += WATER_TRI_INDICES;
                }
                out->numVerts++;
                curVerts++;
            }
            if (yLoop != 0) {
                out->indices[out->numIndices + 0] = (uint16_t)(curVerts - 1);
                out->indices[out->numIndices + 1] = (uint16_t)(curVerts - (sizeInPolys - yLoop) - 2);
                out->indices[out->numIndices + 2] = (uint16_t)(curVerts - (sizeInPolys - yLoop) - 3);
                out->numIndices += WATER_TRI_INDICES;
                curIndices += WATER_TRI_INDICES;
            }
        }
    }

    void RenderFlatTri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2,
                       int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (out->overflow)
            return;
        if (in->splitBigPolys && x2 - x1 > WATER_MAX_POLY_SIZE) {
            SplitTriX((x1 + x2) / 2, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (curIndices >= PORT_WATER_BATCH_INDEX_LIMIT - WATER_TRI_INDICES ||
            curVerts >= PORT_WATER_BATCH_VERT_LIMIT - WATER_TRI_VERTICES) {
            FlushBatch();
        }
        if (!Reserve(WATER_TRI_VERTICES, WATER_TRI_INDICES))
            return;
        float baseU = x1 * WATER_TEXTURE_SCALE + in->textureShiftU;
        float baseV = y1 * WATER_TEXTURE_SCALE + in->textureShiftV;
        baseU = baseU - floorf(baseU);
        baseV = baseV - floorf(baseV);
        const int32_t tile = 7;
        baseU -= tile;
        baseV += (y3 - y1 > 0) ? -tile : tile;
        const float shading = WATER_SUN_DIR;
        const uint8_t cr = (uint8_t)(waterColorDebug.r * shading);
        const uint8_t cg = (uint8_t)(waterColorDebug.g * shading);
        const uint8_t cb = (uint8_t)(waterColorDebug.b * shading);
        const uint8_t ca = in->alphaMain;

        PortWaterVertex *v = &out->verts[out->numVerts];
        v[0].x = (float)x1;
        v[0].y = (float)y1;
        v[0].z = p1.z;
        v[0].u = baseU;
        v[0].v = baseV;
        v[0].r = cr;
        v[0].g = cg;
        v[0].b = cb;
        v[0].a = ca;

        v[1].x = (float)x2;
        v[1].y = (float)y2;
        v[1].z = p2.z;
        v[1].u = baseU + (x2 - x1) * WATER_TEXTURE_SCALE;
        v[1].v = baseV + (y2 - y1) * WATER_TEXTURE_SCALE;
        v[1].r = cr;
        v[1].g = cg;
        v[1].b = cb;
        v[1].a = ca;

        v[2].x = (float)x3;
        v[2].y = (float)y3;
        v[2].z = p3.z;
        v[2].u = baseU + (x3 - x1) * WATER_TEXTURE_SCALE;
        v[2].v = baseV + (y3 - y1) * WATER_TEXTURE_SCALE;
        v[2].r = cr;
        v[2].g = cg;
        v[2].b = cb;
        v[2].a = ca;

        out->indices[out->numIndices + 0] = (uint16_t)(curVerts + 0);
        out->indices[out->numIndices + 1] = (uint16_t)(curVerts + 1);
        out->indices[out->numIndices + 2] = (uint16_t)(curVerts + 2);
        out->numVerts += WATER_TRI_VERTICES;
        out->numIndices += WATER_TRI_INDICES;
        curVerts += WATER_TRI_VERTICES;
        curIndices += WATER_TRI_INDICES;
    }

    void RenderHighDetailRect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1,
                              PortWaterRenPar p2, PortWaterRenPar p3, PortWaterRenPar p4)
    {
        if (out->overflow)
            return;
        const float cx = (minX + maxX) * 0.5f;
        const float cy = (y1 + y2) * 0.5f;
        const float dx = (maxX - minX) * 0.5f;
        const float dy = (y1 - y2) * 0.5f;
        if (!PortCore2IsSphereVisible(in->frustum, cx, cy, p1.z, sqrtf(dx * dx + dy * dy)))
            return;
        const int32_t minY = y1 < y2 ? y1 : y2;
        const int32_t maxY = y1 < y2 ? y2 : y1;
        const int32_t xPolys = (maxX - minX) / 2;
        const int32_t yPolys = (maxY - minY) / 2;
        if (xPolys <= 0 || yPolys <= 0)
            return;
        const int32_t polysNeeded = xPolys * yPolys * 2;
        const int32_t vertsNeeded = (xPolys + 1) * (yPolys + 1);
        if (polysNeeded * WATER_TRI_INDICES >= PORT_WATER_BATCH_INDEX_LIMIT ||
            vertsNeeded >= PORT_WATER_BATCH_VERT_LIMIT) {
            if (xPolys > yPolys)
                SplitRectX(minX + (xPolys / 2) * 2, minX, maxX, y1, y2, p1, p2, p3, p4);
            else
                SplitRectY(minY + (yPolys / 2) * 2, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }

        PushFogRect(minX, minY, maxX, maxY);
        FlushBatch();
        if (!Reserve(vertsNeeded, polysNeeded * WATER_TRI_INDICES))
            return;

        const float invX = 1.0f / xPolys;
        const float invY = 1.0f / yPolys;
        const int32_t stepX1 = (maxX - minX) / xPolys;
        const int32_t stepY1 = (y2 - y1) / yPolys;
        const float dzX1 = (p2.z - p1.z) * invX;
        const float dzY1 = (p3.z - p1.z) * invY;
        const float dbX1 = (p2.bigWaves - p1.bigWaves) * invX;
        const float dbY1 = (p3.bigWaves - p1.bigWaves) * invY;
        const float dsX1 = (p2.smallWaves - p1.smallWaves) * invX;
        const float dsY1 = (p3.smallWaves - p1.smallWaves) * invY;

        const int32_t stepX2 = (minX - maxX) / xPolys;
        const int32_t stepY2 = (y1 - y2) / yPolys;
        const float dzX2 = (p3.z - p4.z) * invX;
        const float dzY2 = (p2.z - p4.z) * invY;
        const float dbX2 = (p3.bigWaves - p4.bigWaves) * invX;
        const float dbY2 = (p2.bigWaves - p4.bigWaves) * invY;
        const float dsX2 = (p3.smallWaves - p4.smallWaves) * invX;
        const float dsY2 = (p2.smallWaves - p4.smallWaves) * invY;

        float baseU = minX * WATER_TEXTURE_SCALE + in->textureShiftU;
        float baseV = y1 * WATER_TEXTURE_SCALE + in->textureShiftV;
        baseU = baseU - floorf(baseU);
        baseV = baseV - floorf(baseV);

        for (int32_t yLoop = 0; yLoop <= yPolys; yLoop++) {
            for (int32_t xLoop = 0; xLoop <= xPolys; xLoop++) {
                int32_t vx, vy;
                float vz, big, small;
                if (xLoop * invX + yLoop * invY < 1.0f) {
                    vx = minX + xLoop * stepX1;
                    vy = y1 + yLoop * stepY1;
                    vz = p1.z + xLoop * dzX1 + yLoop * dzY1;
                    big = p1.bigWaves + xLoop * dbX1 + yLoop * dbY1;
                    small = p1.smallWaves + xLoop * dsX1 + yLoop * dsY1;
                } else {
                    const int32_t rx = xPolys - xLoop;
                    const int32_t ry = yPolys - yLoop;
                    vx = maxX + rx * stepX2;
                    vy = y2 + ry * stepY2;
                    vz = p4.z + rx * dzX2 + ry * dzY2;
                    big = p4.bigWaves + rx * dbX2 + ry * dbY2;
                    small = p4.smallWaves + rx * dsX2 + ry * dsY2;
                }
                const float cdx = in->camPosX - (float)vx;
                const float cdy = in->camPosY - (float)vy;
                const float amp = FindWaveMult(sqrtf(cdx * cdx + cdy * cdy), in->detailedWaterDist);
                float shading = WATER_SUN_DIR;
                CalcWaves(vx, vy, big * amp, small * amp, &vz, &shading);

                PortWaterVertex &v = out->verts[out->numVerts];
                v.x = (float)vx;
                v.y = (float)vy;
                v.z = vz;
                v.u = baseU + xLoop * stepX1 * WATER_TEXTURE_SCALE;
                v.v = baseV + yLoop * stepY1 * WATER_TEXTURE_SCALE;
                v.r = (uint8_t)(shading * waterColor.r);
                v.g = (uint8_t)(shading * waterColor.g);
                v.b = (uint8_t)(shading * waterColor.b);
                v.a = in->alphaMain;

                if (yLoop != 0 && xLoop != 0) {
                    out->indices[out->numIndices + 0] = (uint16_t)(curVerts - xPolys - 2);
                    out->indices[out->numIndices + 1] = (uint16_t)(curVerts - xPolys - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curVerts - 1);
                    out->numIndices += WATER_TRI_INDICES;
                    curIndices += WATER_TRI_INDICES;
                    out->indices[out->numIndices + 0] = (uint16_t)curVerts;
                    out->indices[out->numIndices + 1] = (uint16_t)(curVerts - xPolys - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curVerts - 1);
                    out->numIndices += WATER_TRI_INDICES;
                    curIndices += WATER_TRI_INDICES;
                }
                out->numVerts++;
                curVerts++;
            }
        }
    }

    void RenderFlatRect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                        PortWaterRenPar p3, PortWaterRenPar p4)
    {
        if (out->overflow)
            return;
        if (in->splitBigPolys) {
            if (maxX - minX > WATER_MAX_POLY_SIZE) {
                const int32_t splitX = (minX + maxX) / 2;
                RenderFlatRect(minX, splitX, y1, y2, p1, InterpPar(p1, p2, 0.5f), p3, InterpPar(p3, p4, 0.5f));
                RenderFlatRect(splitX, maxX, y1, y2, InterpPar(p1, p2, 0.5f), p2, InterpPar(p3, p4, 0.5f), p4);
                return;
            }
            if (y2 - y1 > WATER_MAX_POLY_SIZE) {
                const int32_t splitY = (y1 + y2) / 2;
                RenderFlatRect(minX, maxX, y1, splitY, p1, p2, InterpPar(p1, p3, 0.5f), InterpPar(p2, p4, 0.5f));
                // Match main-thread split behavior which forwards p2 as the third corner.
                RenderFlatRect(minX, maxX, splitY, y2, InterpPar(p1, p3, 0.5f), InterpPar(p2, p4, 0.5f), p2, p4);
                return;
            }
        }
        if (curIndices >= PORT_WATER_BATCH_INDEX_LIMIT - WATER_QUAD_INDICES ||
            curVerts >= PORT_WATER_BATCH_VERT_LIMIT - WATER_QUAD_VERTICES) {
            FlushBatch();
        }
        if (!Reserve(WATER_QUAD_VERTICES, WATER_QUAD_INDICES))
            return;
        float baseU = minX * WATER_TEXTURE_SCALE + in->textureShiftU;
        float baseV = y1 * WATER_TEXTURE_SCALE + in->textureShiftV;
        baseU = baseU - floorf(baseU);
        baseV = baseV - floorf(baseV);
        const int32_t tile = 7;
        baseU -= tile;
        baseV += (y2 - y1 > 0) ? -tile : tile;
        const float shading = WATER_SUN_DIR;
        const uint8_t cr = (uint8_t)(waterColor.r * shading);
        const uint8_t cg = (uint8_t)(waterColor.g * shading);
        const uint8_t cb = (uint8_t)(waterColor.b * shading);
        const uint8_t ca = in->alphaMain;

        PortWaterVertex *v = &out->verts[out->numVerts];
        v[0].x = (float)minX;
        v[0].y = (float)y1;
        v[0].z = p1.z;
        v[0].u = baseU;
        v[0].v = baseV;
        v[0].r = cr;
        v[0].g = cg;
        v[0].b = cb;
        v[0].a = ca;

        v[1].x = (float)maxX;
        v[1].y = (float)y1;
        v[1].z = p2.z;
        v[1].u = baseU + (maxX - minX) * WATER_TEXTURE_SCALE;
        v[1].v = baseV;
        v[1].r = cr;
        v[1].g = cg;
        v[1].b = cb;
        v[1].a = ca;

        v[2].x = (float)minX;
        v[2].y = (float)y2;
        v[2].z = p3.z;
        v[2].u = baseU;
        v[2].v = baseV + (y2 - y1) * WATER_TEXTURE_SCALE;
        v[2].r = cr;
        v[2].g = cg;
        v[2].b = cb;
        v[2].a = ca;

        v[3].x = (float)maxX;
        v[3].y = (float)y2;
        v[3].z = p4.z;
        v[3].u = baseU + (maxX - minX) * WATER_TEXTURE_SCALE;
        v[3].v = baseV + (y2 - y1) * WATER_TEXTURE_SCALE;
        v[3].r = cr;
        v[3].g = cg;
        v[3].b = cb;
        v[3].a = ca;

        out->indices[out->numIndices + 0] = (uint16_t)(curVerts + 0);
        out->indices[out->numIndices + 1] = (uint16_t)(curVerts + 1);
        out->indices[out->numIndices + 2] = (uint16_t)(curVerts + 2);
        out->indices[out->numIndices + 3] = (uint16_t)(curVerts + 3);
        out->indices[out->numIndices + 4] = (uint16_t)(curVerts + 1);
        out->indices[out->numIndices + 5] = (uint16_t)(curVerts + 2);
        out->numVerts += WATER_QUAD_VERTICES;
        out->numIndices += WATER_QUAD_INDICES;
        curVerts += WATER_QUAD_VERTICES;
        curIndices += WATER_QUAD_INDICES;
    }

    void SplitTriX(int32_t splitX, int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2,
                   PortWaterRenPar p2, int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (x1 == x3) {
            const int32_t splitY = (y1 - y3) * (splitX - x1) / (x2 - x1) + y3;
            const float i = (float)(splitX - x1) / (x2 - x1);
            RenderTri(x1, splitY, InterpPar(p3, p1, i), splitX, splitY, InterpPar(p3, p2, i), x3, y3, p3);
            RenderRect(x1, splitX, y1, splitY, p1, InterpPar(p1, p2, i), InterpPar(p3, p1, i), InterpPar(p3, p2, i));
            RenderTri(splitX, y1, InterpPar(p1, p2, i), x2, y1, p2, splitX, splitY, InterpPar(p3, p2, i));
        } else {
            const int32_t splitY = (y3 - y1) * (splitX - x1) / (x2 - x1) + y1;
            const float i = (float)(splitX - x1) / (x2 - x1);
            RenderTri(splitX, splitY, InterpPar(p1, p3, i), x2, splitY, InterpPar(p2, p3, i), x2, y3, p3);
            RenderRect(splitX, x2, y1, splitY, InterpPar(p1, p2, i), p2, InterpPar(p1, p3, i), InterpPar(p2, p3, i));
            RenderTri(x1, y1, p1, splitX, y1, InterpPar(p1, p2, i), splitX, splitY, InterpPar(p1, p3, i));
        }
    }

    void SplitTriY(int32_t splitY, int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2,
                   PortWaterRenPar p2, int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (y1 < y3) {
            if (x1 == x3) {
                const int32_t splitX = x2 + ((x1 - x2) * (splitY - y1)) / (y3 - y1);
                const float i = (float)(splitY - y1) / (y3 - y1);
                RenderTri(splitX, y1, InterpPar(p2, p1, i), x2, y2, p2, splitX, splitY, InterpPar(p2, p3, i));
                RenderRect(x1, splitX, y1, splitY, p1, InterpPar(p2, p1, i), InterpPar(p1, p3, i),
                           InterpPar(p2, p3, i));
                RenderTri(x1, splitY, InterpPar(p1, p3, i), splitX, splitY, InterpPar(p2, p3, i), x3, y3, p3);
            } else {
                const int32_t splitX = x1 + ((x2 - x1) * (splitY - y1)) / (y3 - y1);
                const float i = (float)(splitY - y1) / (y3 - y1);
                RenderTri(x1, y1, p1, splitX, y1, InterpPar(p1, p2, i), splitX, splitY, InterpPar(p1, p3, i));
                RenderRect(splitX, x2, y1, splitY, InterpPar(p1, p2, i), p2, InterpPar(p1, p3, i),
                           InterpPar(p2, p3, i));
                RenderTri(splitX, splitY, InterpPar(p1, p3, i), x2, splitY, InterpPar(p2, p3, i), x3, y3, p3);
            }
        } else {
            if (x1 == x3) {
                const int32_t splitX = x2 + ((x1 - x2) * (splitY - y1)) / (y3 - y1);
                const float i = (float)(splitY - y1) / (y3 - y1);
                RenderTri(splitX, y1, InterpPar(p2, p1, i), x2, y2, p2, splitX, splitY, InterpPar(p2, p3, i));
                RenderRect(x1, splitX, splitY, y1, InterpPar(p1, p3, i), InterpPar(p2, p3, i), p1,
                           InterpPar(p2, p1, i));
                RenderTri(x1, splitY, InterpPar(p1, p3, i), splitX, splitY, InterpPar(p2, p3, i), x3, y3, p3);
            } else {
                const int32_t splitX = x1 + ((x2 - x1) * (splitY - y1)) / (y3 - y1);
                const float i = (float)(splitY - y1) / (y3 - y1);
                RenderTri(x1, y1, p1, splitX, y1, InterpPar(p1, p2, i), splitX, splitY, InterpPar(p1, p3, i));
                RenderRect(splitX, x2, splitY, y1, InterpPar(p1, p3, i), InterpPar(p1, p3, i), InterpPar(p1, p2, i),
                           p2);
                RenderTri(splitX, splitY, InterpPar(p1, p3, i), x2, splitY, InterpPar(p2, p3, i), x3, y3, p3);
            }
        }
    }

    void SplitRectX(int32_t splitX, int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1,
                    PortWaterRenPar p2, PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const float i = (float)(splitX - minX) / (float)(maxX - minX);
        RenderRect(minX, splitX, y1, y2, p1, InterpPar(p1, p2, i), p3, InterpPar(p3, p4, i));
        RenderRect(splitX, maxX, y1, y2, InterpPar(p1, p2, i), p2, InterpPar(p3, p4, i), p4);
    }

    void SplitRectY(int32_t splitY, int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1,
                    PortWaterRenPar p2, PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const float i = (float)(splitY - y1) / (float)(y2 - y1);
        RenderRect(minX, maxX, y1, splitY, p1, p2, InterpPar(p1, p3, i), InterpPar(p2, p4, i));
        RenderRect(minX, maxX, splitY, y2, InterpPar(p1, p3, i), InterpPar(p2, p4, i), p3, p4);
    }

    void RenderTri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2, int32_t x3,
                   int32_t y3, PortWaterRenPar p3)
    {
        if (x1 >= in->camRangeMaxX || x2 <= in->camRangeMinX) {
            RenderFlatTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        const int32_t minY = y1 < y3 ? y1 : y3;
        const int32_t maxY = y1 < y3 ? y3 : y1;
        if (minY >= in->camRangeMaxY || maxY <= in->camRangeMinY) {
            RenderFlatTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (x2 > in->camRangeMaxX && x1 < in->camRangeMaxX) {
            SplitTriX(in->camRangeMaxX, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (x1 < in->camRangeMinX && x2 > in->camRangeMinX) {
            SplitTriX(in->camRangeMinX, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (maxY > in->camRangeMaxY && minY < in->camRangeMaxY) {
            SplitTriY(in->camRangeMaxY, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (minY < in->camRangeMinY && maxY > in->camRangeMinY) {
            SplitTriY(in->camRangeMinY, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        RenderHighDetailTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
    }

    void RenderRect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                    PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const int32_t minY = y1 < y2 ? y1 : y2;
        const int32_t maxY = y1 < y2 ? y2 : y1;
        if (minX >= in->camRangeMaxX || maxX <= in->camRangeMinX) {
            RenderFlatRect(minX, maxX, y1, y2, p1, p2, p3, p4);
            PushFogRect(minX, minY, maxX, maxY);
            return;
        }
        if (minY >= in->camRangeMaxY || maxY <= in->camRangeMinY) {
            RenderFlatRect(minX, maxX, y1, y2, p1, p2, p3, p4);
            PushFogRect(minX, minY, maxX, maxY);
            return;
        }
        if (maxX > in->camRangeMaxX && minX < in->camRangeMaxX) {
            SplitRectX(in->camRangeMaxX, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }
        if (minX < in->camRangeMinX && maxX > in->camRangeMinX) {
            SplitRectX(in->camRangeMinX, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }
        if (minY < in->camRangeMinY && maxY > in->camRangeMinY) {
            SplitRectY(in->camRangeMinY, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }
        if (maxY > in->camRangeMaxY && minY < in->camRangeMaxY) {
            SplitRectY(in->camRangeMaxY, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }
        RenderHighDetailRect(minX, maxX, y1, y2, p1, p2, p3, p4);
    }
};

void WaterJobEntry(void *arg)
{
    PortWaterFrameBuffers *buf = (PortWaterFrameBuffers *)arg;
    PortWaterBuildMesh(buf->input, buf->output);
}

}  // namespace

void PortWaterBuildMesh(const PortWaterJobInput &in, PortWaterJobOutput &out)
{
    out.numVerts = 0;
    out.numIndices = 0;
    out.numBatches = 0;
    out.numFogRects = 0;
    out.overflow = 0;

    WaterBuilder b;
    b.in = &in;
    b.out = &out;
    b.waterColor = in.waterColor;
    b.waterColorDebug = in.waterColorDebug;
    b.curVerts = 0;
    b.curIndices = 0;
    b.curBatchFirstVert = 0;
    b.curBatchFirstIndex = 0;

    for (int32_t i = 0; i < in.numTris && !out.overflow; i++) {
        const PortWaterTriIn &t = in.tris[i];
        b.RenderTri(t.x1, t.y1, t.p1, t.x2, t.y2, t.p2, t.x3, t.y3, t.p3);
    }
    for (int32_t i = 0; i < in.numQuads && !out.overflow; i++) {
        const PortWaterQuadIn &q = in.quads[i];
        if (in.viewPolys) {
            b.waterColor.r = (uint8_t)(255.0f * ((q.quadIndex & 15) / 16.0f));
            b.waterColor.g = (uint8_t)(255.0f * (((q.quadIndex / 16) & 15) / 16.0f));
            b.waterColor.b = (uint8_t)(255.0f * (((q.quadIndex / 256) & 15) / 16.0f));
            b.waterColor.a = in.waterAlphaRaw;
            b.waterColorDebug = b.waterColor;
        }
        b.RenderRect(q.minX, q.maxX, q.y1, q.y2, q.p1, q.p2, q.p3, q.p4);
    }
    PortWaterRenPar outside = {0.0f, 1.0f, 0.0f, 0, 0};
    for (int32_t i = 0; i < in.numBlocks && !out.overflow; i++) {
        const PortWaterBlockIn &blk = in.blocks[i];
        b.RenderRect(blk.minX, blk.maxX, blk.y1, blk.y2, outside, outside, outside, outside);
    }
    b.FlushBatch();
}

PortWaterFrameBuffers *PortWaterJobAcquireBuffers()
{
    if (gFrame.valid)
        PortWaterJobCancelPending();
    if (!gPoolTried) {
        gPoolTried = true;
        gFrame.tris = (PortWaterTriIn *)malloc((size_t)POOL_MAX_TRIS * sizeof(PortWaterTriIn));
        gFrame.quads = (PortWaterQuadIn *)malloc((size_t)POOL_MAX_QUADS * sizeof(PortWaterQuadIn));
        gFrame.blocks = (PortWaterBlockIn *)malloc((size_t)POOL_MAX_BLOCKS * sizeof(PortWaterBlockIn));
        gFrame.output.verts = (PortWaterVertex *)malloc((size_t)POOL_MAX_VERTS * sizeof(PortWaterVertex));
        gFrame.output.indices = (uint16_t *)malloc((size_t)POOL_MAX_INDICES * sizeof(uint16_t));
        gFrame.output.batches = (PortWaterBatch *)malloc((size_t)POOL_MAX_BATCHES * sizeof(PortWaterBatch));
        gFrame.output.fogRects = (PortWaterFogRect *)malloc((size_t)POOL_MAX_FOG_RECTS * sizeof(PortWaterFogRect));
        gPoolReady = gFrame.tris && gFrame.quads && gFrame.blocks && gFrame.output.verts && gFrame.output.indices &&
                     gFrame.output.batches && gFrame.output.fogRects;
        if (gPoolReady) {
            gFrame.maxTris = POOL_MAX_TRIS;
            gFrame.maxQuads = POOL_MAX_QUADS;
            gFrame.maxBlocks = POOL_MAX_BLOCKS;
            gFrame.output.maxVerts = POOL_MAX_VERTS;
            gFrame.output.maxIndices = POOL_MAX_INDICES;
            gFrame.output.maxBatches = POOL_MAX_BATCHES;
            gFrame.output.maxFogRects = POOL_MAX_FOG_RECTS;
        } else {
            PortWaterJobReleaseBuffers();
            gPoolTried = true;
        }
    }
    if (!gPoolReady)
        return NULL;
    gFrame.jobHandle = -1;
    gFrame.valid = false;
    gFrame.input.tris = gFrame.tris;
    gFrame.input.quads = gFrame.quads;
    gFrame.input.blocks = gFrame.blocks;
    gFrame.input.numTris = 0;
    gFrame.input.numQuads = 0;
    gFrame.input.numBlocks = 0;
    return &gFrame;
}

void PortWaterJobReleaseBuffers()
{
    PortWaterJobCancelPending();
    free(gFrame.tris);
    free(gFrame.quads);
    free(gFrame.blocks);
    free(gFrame.output.verts);
    free(gFrame.output.indices);
    free(gFrame.output.batches);
    free(gFrame.output.fogRects);
    memset(&gFrame, 0, sizeof(gFrame));
    gFrame.jobHandle = -1;
    gPoolTried = false;
    gPoolReady = false;
}

void PortWaterJobSubmit(PortWaterFrameBuffers *buf)
{
    if (!buf)
        return;
    buf->valid = true;
    buf->jobHandle = PortCore2JobsSubmit(PORT_CORE2_JOB_WATER, WaterJobEntry, buf);
    if (buf->jobHandle < 0)
        PortWaterBuildMesh(buf->input, buf->output);
}

PortWaterFrameBuffers *PortWaterJobTakeAndJoin()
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

void PortWaterJobCancelPending()
{
    if (!gFrame.valid)
        return;
    if (gFrame.jobHandle >= 0) {
        PortCore2JobsCancelOrJoin(gFrame.jobHandle);
        gFrame.jobHandle = -1;
    }
    gFrame.valid = false;
}
