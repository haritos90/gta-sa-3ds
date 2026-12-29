// Host parity and concurrency tests for Core 2 water, grass, and shadow jobs.
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "core2_jobs_3ds.h"
#include "grass_job_3ds.h"
#include "shadow_atlas_3ds.h"
#include "shadow_job_3ds.h"
#include "sharp_shadow_3ds.h"
#include "water_job_3ds.h"

namespace {

int failures;
pthread_mutex_t eventMutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t eventCond = PTHREAD_COND_INITIALIZER;
volatile unsigned long long hostTick;
volatile int wakeCount;
volatile bool hostWorkerAvail;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);                                                    \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

bool MemEqual(const void *a, const void *b, size_t n)
{
    return n == 0 || memcmp(a, b, n) == 0;
}

uint32_t TestRng(uint32_t &s)
{
    s = s * 214013u + 2531011u;
    return (s >> 16) & 0x7fffu;
}

float TestRandRange(uint32_t &s, float lo, float hi)
{
    return ((float)TestRng(s) / 32767.0f) * (hi - lo) + lo;
}

// Reference water mesh builder matching CWaterLevel's main-thread formulas.
namespace WaterRef {

const float PI_V = 3.1415927f;
const float TWOPI_V = PI_V * 2.0f;
const float SUN_DIR = 0.577f;
const float TEX_SCALE = 0.04f;
const int32_t MAX_POLY = 500;

PortWaterRenPar Interp(PortWaterRenPar a, PortWaterRenPar b, float t)
{
    PortWaterRenPar r;
    r.z = a.z * (1.0f - t) + b.z * t;
    r.bigWaves = a.bigWaves * (1.0f - t) + b.bigWaves * t;
    r.smallWaves = a.smallWaves * (1.0f - t) + b.smallWaves * t;
    r.flowX = 0;
    r.flowY = 0;
    return r;
}

struct State {
    const PortWaterJobInput *in;
    PortWaterJobOutput *out;
    PortWaterColor col;
    PortWaterColor dbg;
    int32_t curV;
    int32_t curI;
    int32_t fv;
    int32_t fi;

    void Flush()
    {
        if (out->overflow || curV <= 0)
            return;
        if (out->numBatches >= out->maxBatches) {
            out->overflow = 1;
            return;
        }
        PortWaterBatch &b = out->batches[out->numBatches++];
        b.firstVert = (uint16_t)fv;
        b.numVerts = (uint16_t)curV;
        b.firstIndex = (uint16_t)fi;
        b.numIndices = (uint16_t)curI;
        fv = out->numVerts;
        fi = out->numIndices;
        curV = 0;
        curI = 0;
    }

    void Fog(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
    {
        if (out->overflow)
            return;
        if (out->numFogRects >= out->maxFogRects) {
            out->overflow = 1;
            return;
        }
        PortWaterFogRect &r = out->fogRects[out->numFogRects++];
        r.minX = x0;
        r.minY = y0;
        r.maxX = x1;
        r.maxY = y1;
    }

    float WaveMult(float d) const
    {
        d /= (float)in->detailedWaterDist;
        if (d > 1.0f)
            return 0.0f;
        if (d > 0.75f)
            return (1.0f - d) * 4.0f;
        return 1.0f;
    }

    void Waves(int32_t x, int32_t y, float bigAmp, float smallAmp, float *hz, float *sh) const
    {
        if (x < 0)
            x = -x;
        if (y < 0)
            y = -y;
        const float mult = in->multX[(x / 2) & 7] * in->multY[(y / 2) & 7] * in->wavyness;
        const uint32_t t = in->timeMs - in->waterTimeOffset;
        float arg = (t % 4096u) * (TWOPI_V / 4096.0f) + x * (TWOPI_V / 50.0f) + y * (TWOPI_V / 50.0f);
        *hz += mult * 0.6f * bigAmp * in->sinTable[(int32_t)(arg * (256.0f / TWOPI_V)) & 0xff];
        float cs = mult * 0.6f * bigAmp * (TWOPI_V / 50.0f) *
                   in->sinTable[(int32_t)(arg * 256.0f / TWOPI_V + 64.0f) & 0xff];
        float nx = -cs;
        float ny = -cs;
        float nz = 1.0f;

        arg = (t % 3500u) * (TWOPI_V / 3500.0f) + x * (TWOPI_V / 24.0f) + y * (TWOPI_V / 21.0f);
        *hz += mult * 0.1f * smallAmp * in->sinTable[(int32_t)(arg * (256.0f / TWOPI_V)) & 0xff];
        cs = mult * 0.1f * smallAmp * (TWOPI_V / 24.0f) *
             in->sinTable[(int32_t)(arg * 256.0f / TWOPI_V + 64.0f) & 0xff];
        nx += cs;
        ny += cs;

        arg = (t % 2900u) * (TWOPI_V / 2900.0f) + y * (TWOPI_V / 17.0f);
        *hz += mult * 0.05f * smallAmp * in->sinTable[(int32_t)(arg * (256.0f / TWOPI_V)) & 0xff];
        cs = mult * 0.05f * smallAmp * (TWOPI_V / 17.0f) *
             in->sinTable[(int32_t)(arg * 256.0f / TWOPI_V + 64.0f) & 0xff];
        nx += cs;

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
        const float dot = SUN_DIR * nx + SUN_DIR * ny + SUN_DIR * nz;
        *sh = (dot > 0.0f ? dot : 0.0f) * in->shadingScale + in->shadingOffset;
    }

    void HighTri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2, int32_t x3,
                 int32_t y3, PortWaterRenPar p3)
    {
        if (out->overflow)
            return;
        if (!PortCore2IsSphereVisible(in->frustum, (x1 + x2 + x3) * 0.3333333f, (y1 + y2 + y3) * 0.3333333f, p1.z,
                                      (x2 - x1) * 0.71f))
            return;
        const int32_t n = (x2 - x1) / 2;
        int32_t vn = 0;
        for (int32_t c = 1; c <= n + 1; c++)
            vn += c;
        if (n * n * 3 >= PORT_WATER_BATCH_INDEX_LIMIT || vn >= PORT_WATER_BATCH_VERT_LIMIT) {
            SplitTriX(x1 + 2 * (n / 2), x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        Flush();
        if (out->numVerts + vn > out->maxVerts || out->numIndices + n * n * 3 > out->maxIndices) {
            out->overflow = 1;
            return;
        }
        const float inv = 1.0f / n;
        int32_t sx, sy, dx, dy;
        float sz, sb, ss, dzx, dzy, dbx, dby, dsx, dsy;
        if (x1 == x3) {
            sx = x1; sy = y1; sz = p1.z;
            dx = (x2 - x1) / n; dy = (y3 - y1) / n;
            dzx = (p2.z - p1.z) * inv; dzy = (p3.z - p1.z) * inv;
            sb = p1.bigWaves; ss = p1.smallWaves;
            dbx = (p2.bigWaves - p1.bigWaves) * inv; dby = (p3.bigWaves - p1.bigWaves) * inv;
            dsx = (p2.smallWaves - p1.smallWaves) * inv; dsy = (p3.smallWaves - p1.smallWaves) * inv;
        } else {
            sx = x2; sy = y2; sz = p2.z;
            dx = (x1 - x2) / n; dy = (y3 - y2) / n;
            dzx = (p1.z - p2.z) * inv; dzy = (p3.z - p2.z) * inv;
            sb = p2.bigWaves; ss = p2.smallWaves;
            dbx = (p1.bigWaves - p2.bigWaves) * inv; dby = (p3.bigWaves - p2.bigWaves) * inv;
            dsx = (p1.smallWaves - p2.smallWaves) * inv; dsy = (p3.smallWaves - p2.smallWaves) * inv;
        }
        float bu = sx * TEX_SCALE + in->textureShiftU;
        float bv = sy * TEX_SCALE + in->textureShiftV;
        bu -= floorf(bu);
        bv -= floorf(bv);
        for (int32_t yl = 0; yl <= n; yl++) {
            for (int32_t xl = 0; xl <= n - yl; xl++) {
                const int32_t vx = sx + xl * dx;
                const int32_t vy = sy + yl * dy;
                float vz = sz + xl * dzx + yl * dzy;
                const float big = sb + xl * dbx + yl * dby;
                const float sml = ss + xl * dsx + yl * dsy;
                const float amp = WaveMult(sqrtf((in->camPosX - vx) * (in->camPosX - vx) +
                                                 (in->camPosY - vy) * (in->camPosY - vy)));
                float sh = 0.0f;
                Waves(vx, vy, big * amp, sml * amp, &vz, &sh);
                sh = SUN_DIR;
                PortWaterVertex &v = out->verts[out->numVerts];
                v.x = (float)vx; v.y = (float)vy; v.z = vz;
                v.u = bu + xl * dx * TEX_SCALE; v.v = bv + yl * dy * TEX_SCALE;
                v.r = (uint8_t)(sh * col.r); v.g = (uint8_t)(sh * col.g); v.b = (uint8_t)(sh * col.b); v.a = in->alphaMain;
                if (yl != 0 && xl != 0) {
                    out->indices[out->numIndices + 0] = (uint16_t)curV;
                    out->indices[out->numIndices + 1] = (uint16_t)(curV - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curV - (n - yl + 3));
                    out->numIndices += 3; curI += 3;
                    out->indices[out->numIndices + 0] = (uint16_t)curV;
                    out->indices[out->numIndices + 1] = (uint16_t)(curV - (n - yl) - 2);
                    out->indices[out->numIndices + 2] = (uint16_t)(curV - (n - yl + 3));
                    out->numIndices += 3; curI += 3;
                }
                out->numVerts++; curV++;
            }
            if (yl != 0) {
                out->indices[out->numIndices + 0] = (uint16_t)(curV - 1);
                out->indices[out->numIndices + 1] = (uint16_t)(curV - (n - yl) - 2);
                out->indices[out->numIndices + 2] = (uint16_t)(curV - (n - yl) - 3);
                out->numIndices += 3; curI += 3;
            }
        }
    }

    void FlatTri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2, int32_t x3,
                 int32_t y3, PortWaterRenPar p3)
    {
        if (out->overflow)
            return;
        if (in->splitBigPolys && x2 - x1 > MAX_POLY) {
            SplitTriX((x1 + x2) / 2, x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        if (curI >= PORT_WATER_BATCH_INDEX_LIMIT - 3 || curV >= PORT_WATER_BATCH_VERT_LIMIT - 3)
            Flush();
        if (out->numVerts + 3 > out->maxVerts || out->numIndices + 3 > out->maxIndices) {
            out->overflow = 1;
            return;
        }
        float bu = x1 * TEX_SCALE + in->textureShiftU;
        float bv = y1 * TEX_SCALE + in->textureShiftV;
        bu = (bu - floorf(bu)) - 7;
        bv = (bv - floorf(bv)) + ((y3 - y1 > 0) ? -7 : 7);
        const uint8_t cr = (uint8_t)(dbg.r * SUN_DIR);
        const uint8_t cg = (uint8_t)(dbg.g * SUN_DIR);
        const uint8_t cb = (uint8_t)(dbg.b * SUN_DIR);
        PortWaterVertex *v = &out->verts[out->numVerts];
        v[0].x = (float)x1; v[0].y = (float)y1; v[0].z = p1.z; v[0].u = bu; v[0].v = bv;
        v[0].r = cr; v[0].g = cg; v[0].b = cb; v[0].a = in->alphaMain;
        v[1].x = (float)x2; v[1].y = (float)y2; v[1].z = p2.z;
        v[1].u = bu + (x2 - x1) * TEX_SCALE; v[1].v = bv + (y2 - y1) * TEX_SCALE;
        v[1].r = cr; v[1].g = cg; v[1].b = cb; v[1].a = in->alphaMain;
        v[2].x = (float)x3; v[2].y = (float)y3; v[2].z = p3.z;
        v[2].u = bu + (x3 - x1) * TEX_SCALE; v[2].v = bv + (y3 - y1) * TEX_SCALE;
        v[2].r = cr; v[2].g = cg; v[2].b = cb; v[2].a = in->alphaMain;
        out->indices[out->numIndices + 0] = (uint16_t)(curV + 0);
        out->indices[out->numIndices + 1] = (uint16_t)(curV + 1);
        out->indices[out->numIndices + 2] = (uint16_t)(curV + 2);
        out->numVerts += 3; out->numIndices += 3; curV += 3; curI += 3;
    }

    void HighRect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                  PortWaterRenPar p3, PortWaterRenPar p4)
    {
        if (out->overflow)
            return;
        const float dx = (maxX - minX) * 0.5f;
        const float dy = (y1 - y2) * 0.5f;
        if (!PortCore2IsSphereVisible(in->frustum, (minX + maxX) * 0.5f, (y1 + y2) * 0.5f, p1.z,
                                      sqrtf(dx * dx + dy * dy)))
            return;
        const int32_t minY = y1 < y2 ? y1 : y2;
        const int32_t maxY = y1 < y2 ? y2 : y1;
        const int32_t xp = (maxX - minX) / 2;
        const int32_t yp = (maxY - minY) / 2;
        if (xp * yp * 6 >= PORT_WATER_BATCH_INDEX_LIMIT || (xp + 1) * (yp + 1) >= PORT_WATER_BATCH_VERT_LIMIT) {
            if (xp > yp)
                SplitRectX(minX + (xp / 2) * 2, minX, maxX, y1, y2, p1, p2, p3, p4);
            else
                SplitRectY(minY + (yp / 2) * 2, minX, maxX, y1, y2, p1, p2, p3, p4);
            return;
        }
        Fog(minX, minY, maxX, maxY);
        Flush();
        if (out->numVerts + (xp + 1) * (yp + 1) > out->maxVerts ||
            out->numIndices + xp * yp * 6 > out->maxIndices) {
            out->overflow = 1;
            return;
        }
        const float ix = 1.0f / xp;
        const float iy = 1.0f / yp;
        const int32_t sx1 = (maxX - minX) / xp, sy1 = (y2 - y1) / yp;
        const int32_t sx2 = (minX - maxX) / xp, sy2 = (y1 - y2) / yp;
        float bu = minX * TEX_SCALE + in->textureShiftU;
        float bv = y1 * TEX_SCALE + in->textureShiftV;
        bu -= floorf(bu);
        bv -= floorf(bv);
        for (int32_t yl = 0; yl <= yp; yl++) {
            for (int32_t xl = 0; xl <= xp; xl++) {
                int32_t vx, vy;
                float vz, big, sml;
                if (xl * ix + yl * iy < 1.0f) {
                    vx = minX + xl * sx1; vy = y1 + yl * sy1;
                    vz = p1.z + xl * ((p2.z - p1.z) * ix) + yl * ((p3.z - p1.z) * iy);
                    big = p1.bigWaves + xl * ((p2.bigWaves - p1.bigWaves) * ix) + yl * ((p3.bigWaves - p1.bigWaves) * iy);
                    sml = p1.smallWaves + xl * ((p2.smallWaves - p1.smallWaves) * ix) +
                          yl * ((p3.smallWaves - p1.smallWaves) * iy);
                } else {
                    const int32_t rx = xp - xl, ry = yp - yl;
                    vx = maxX + rx * sx2; vy = y2 + ry * sy2;
                    vz = p4.z + rx * ((p3.z - p4.z) * ix) + ry * ((p2.z - p4.z) * iy);
                    big = p4.bigWaves + rx * ((p3.bigWaves - p4.bigWaves) * ix) + ry * ((p2.bigWaves - p4.bigWaves) * iy);
                    sml = p4.smallWaves + rx * ((p3.smallWaves - p4.smallWaves) * ix) +
                          ry * ((p2.smallWaves - p4.smallWaves) * iy);
                }
                const float amp = WaveMult(sqrtf((in->camPosX - vx) * (in->camPosX - vx) +
                                                 (in->camPosY - vy) * (in->camPosY - vy)));
                float sh = 0.0f;
                Waves(vx, vy, big * amp, sml * amp, &vz, &sh);
                PortWaterVertex &v = out->verts[out->numVerts];
                v.x = (float)vx; v.y = (float)vy; v.z = vz;
                v.u = bu + xl * sx1 * TEX_SCALE; v.v = bv + yl * sy1 * TEX_SCALE;
                v.r = (uint8_t)(sh * col.r); v.g = (uint8_t)(sh * col.g); v.b = (uint8_t)(sh * col.b); v.a = in->alphaMain;
                if (yl != 0 && xl != 0) {
                    out->indices[out->numIndices + 0] = (uint16_t)(curV - xp - 2);
                    out->indices[out->numIndices + 1] = (uint16_t)(curV - xp - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curV - 1);
                    out->numIndices += 3; curI += 3;
                    out->indices[out->numIndices + 0] = (uint16_t)curV;
                    out->indices[out->numIndices + 1] = (uint16_t)(curV - xp - 1);
                    out->indices[out->numIndices + 2] = (uint16_t)(curV - 1);
                    out->numIndices += 3; curI += 3;
                }
                out->numVerts++; curV++;
            }
        }
    }

    void FlatRect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                  PortWaterRenPar p3, PortWaterRenPar p4)
    {
        if (out->overflow)
            return;
        if (in->splitBigPolys) {
            if (maxX - minX > MAX_POLY) {
                const int32_t sx = (minX + maxX) / 2;
                FlatRect(minX, sx, y1, y2, p1, Interp(p1, p2, 0.5f), p3, Interp(p3, p4, 0.5f));
                FlatRect(sx, maxX, y1, y2, Interp(p1, p2, 0.5f), p2, Interp(p3, p4, 0.5f), p4);
                return;
            }
            if (y2 - y1 > MAX_POLY) {
                const int32_t sy = (y1 + y2) / 2;
                FlatRect(minX, maxX, y1, sy, p1, p2, Interp(p1, p3, 0.5f), Interp(p2, p4, 0.5f));
                FlatRect(minX, maxX, sy, y2, Interp(p1, p3, 0.5f), Interp(p2, p4, 0.5f), p2, p4);
                return;
            }
        }
        if (curI >= PORT_WATER_BATCH_INDEX_LIMIT - 6 || curV >= PORT_WATER_BATCH_VERT_LIMIT - 4)
            Flush();
        if (out->numVerts + 4 > out->maxVerts || out->numIndices + 6 > out->maxIndices) {
            out->overflow = 1;
            return;
        }
        float bu = minX * TEX_SCALE + in->textureShiftU;
        float bv = y1 * TEX_SCALE + in->textureShiftV;
        bu = (bu - floorf(bu)) - 7;
        bv = (bv - floorf(bv)) + ((y2 - y1 > 0) ? -7 : 7);
        const uint8_t cr = (uint8_t)(col.r * SUN_DIR);
        const uint8_t cg = (uint8_t)(col.g * SUN_DIR);
        const uint8_t cb = (uint8_t)(col.b * SUN_DIR);
        PortWaterVertex *v = &out->verts[out->numVerts];
        v[0].x = (float)minX; v[0].y = (float)y1; v[0].z = p1.z; v[0].u = bu; v[0].v = bv;
        v[0].r = cr; v[0].g = cg; v[0].b = cb; v[0].a = in->alphaMain;
        v[1].x = (float)maxX; v[1].y = (float)y1; v[1].z = p2.z; v[1].u = bu + (maxX - minX) * TEX_SCALE; v[1].v = bv;
        v[1].r = cr; v[1].g = cg; v[1].b = cb; v[1].a = in->alphaMain;
        v[2].x = (float)minX; v[2].y = (float)y2; v[2].z = p3.z; v[2].u = bu; v[2].v = bv + (y2 - y1) * TEX_SCALE;
        v[2].r = cr; v[2].g = cg; v[2].b = cb; v[2].a = in->alphaMain;
        v[3].x = (float)maxX; v[3].y = (float)y2; v[3].z = p4.z;
        v[3].u = bu + (maxX - minX) * TEX_SCALE; v[3].v = bv + (y2 - y1) * TEX_SCALE;
        v[3].r = cr; v[3].g = cg; v[3].b = cb; v[3].a = in->alphaMain;
        out->indices[out->numIndices + 0] = (uint16_t)(curV + 0);
        out->indices[out->numIndices + 1] = (uint16_t)(curV + 1);
        out->indices[out->numIndices + 2] = (uint16_t)(curV + 2);
        out->indices[out->numIndices + 3] = (uint16_t)(curV + 3);
        out->indices[out->numIndices + 4] = (uint16_t)(curV + 1);
        out->indices[out->numIndices + 5] = (uint16_t)(curV + 2);
        out->numVerts += 4; out->numIndices += 6; curV += 4; curI += 6;
    }

    void SplitTriX(int32_t sx, int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2,
                   int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (x1 == x3) {
            const int32_t sy = (y1 - y3) * (sx - x1) / (x2 - x1) + y3;
            const float t = (float)(sx - x1) / (x2 - x1);
            Tri(x1, sy, Interp(p3, p1, t), sx, sy, Interp(p3, p2, t), x3, y3, p3);
            Rect(x1, sx, y1, sy, p1, Interp(p1, p2, t), Interp(p3, p1, t), Interp(p3, p2, t));
            Tri(sx, y1, Interp(p1, p2, t), x2, y1, p2, sx, sy, Interp(p3, p2, t));
        } else {
            const int32_t sy = (y3 - y1) * (sx - x1) / (x2 - x1) + y1;
            const float t = (float)(sx - x1) / (x2 - x1);
            Tri(sx, sy, Interp(p1, p3, t), x2, sy, Interp(p2, p3, t), x2, y3, p3);
            Rect(sx, x2, y1, sy, Interp(p1, p2, t), p2, Interp(p1, p3, t), Interp(p2, p3, t));
            Tri(x1, y1, p1, sx, y1, Interp(p1, p2, t), sx, sy, Interp(p1, p3, t));
        }
    }

    void SplitTriY(int32_t sy, int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2,
                   int32_t x3, int32_t y3, PortWaterRenPar p3)
    {
        if (y1 < y3) {
            if (x1 == x3) {
                const int32_t sx = x2 + ((x1 - x2) * (sy - y1)) / (y3 - y1);
                const float t = (float)(sy - y1) / (y3 - y1);
                Tri(sx, y1, Interp(p2, p1, t), x2, y2, p2, sx, sy, Interp(p2, p3, t));
                Rect(x1, sx, y1, sy, p1, Interp(p2, p1, t), Interp(p1, p3, t), Interp(p2, p3, t));
                Tri(x1, sy, Interp(p1, p3, t), sx, sy, Interp(p2, p3, t), x3, y3, p3);
            } else {
                const int32_t sx = x1 + ((x2 - x1) * (sy - y1)) / (y3 - y1);
                const float t = (float)(sy - y1) / (y3 - y1);
                Tri(x1, y1, p1, sx, y1, Interp(p1, p2, t), sx, sy, Interp(p1, p3, t));
                Rect(sx, x2, y1, sy, Interp(p1, p2, t), p2, Interp(p1, p3, t), Interp(p2, p3, t));
                Tri(sx, sy, Interp(p1, p3, t), x2, sy, Interp(p2, p3, t), x3, y3, p3);
            }
        } else {
            if (x1 == x3) {
                const int32_t sx = x2 + ((x1 - x2) * (sy - y1)) / (y3 - y1);
                const float t = (float)(sy - y1) / (y3 - y1);
                Tri(sx, y1, Interp(p2, p1, t), x2, y2, p2, sx, sy, Interp(p2, p3, t));
                Rect(x1, sx, sy, y1, Interp(p1, p3, t), Interp(p2, p3, t), p1, Interp(p2, p1, t));
                Tri(x1, sy, Interp(p1, p3, t), sx, sy, Interp(p2, p3, t), x3, y3, p3);
            } else {
                const int32_t sx = x1 + ((x2 - x1) * (sy - y1)) / (y3 - y1);
                const float t = (float)(sy - y1) / (y3 - y1);
                Tri(x1, y1, p1, sx, y1, Interp(p1, p2, t), sx, sy, Interp(p1, p3, t));
                Rect(sx, x2, sy, y1, Interp(p1, p3, t), Interp(p1, p3, t), Interp(p1, p2, t), p2);
                Tri(sx, sy, Interp(p1, p3, t), x2, sy, Interp(p2, p3, t), x3, y3, p3);
            }
        }
    }

    void SplitRectX(int32_t sx, int32_t x0, int32_t x1, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                    PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const float t = (float)(sx - x0) / (float)(x1 - x0);
        Rect(x0, sx, y1, y2, p1, Interp(p1, p2, t), p3, Interp(p3, p4, t));
        Rect(sx, x1, y1, y2, Interp(p1, p2, t), p2, Interp(p3, p4, t), p4);
    }

    void SplitRectY(int32_t sy, int32_t x0, int32_t x1, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
                    PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const float t = (float)(sy - y1) / (float)(y2 - y1);
        Rect(x0, x1, y1, sy, p1, p2, Interp(p1, p3, t), Interp(p2, p4, t));
        Rect(x0, x1, sy, y2, Interp(p1, p3, t), Interp(p2, p4, t), p3, p4);
    }

    void Tri(int32_t x1, int32_t y1, PortWaterRenPar p1, int32_t x2, int32_t y2, PortWaterRenPar p2, int32_t x3,
             int32_t y3, PortWaterRenPar p3)
    {
        if (x1 >= in->camRangeMaxX || x2 <= in->camRangeMinX) {
            FlatTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
            return;
        }
        const int32_t minY = y1 < y3 ? y1 : y3;
        const int32_t maxY = y1 < y3 ? y3 : y1;
        if (minY >= in->camRangeMaxY || maxY <= in->camRangeMinY) {
            FlatTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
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
        HighTri(x1, y1, p1, x2, y2, p2, x3, y3, p3);
    }

    void Rect(int32_t minX, int32_t maxX, int32_t y1, int32_t y2, PortWaterRenPar p1, PortWaterRenPar p2,
              PortWaterRenPar p3, PortWaterRenPar p4)
    {
        const int32_t minY = y1 < y2 ? y1 : y2;
        const int32_t maxY = y1 < y2 ? y2 : y1;
        if (minX >= in->camRangeMaxX || maxX <= in->camRangeMinX || minY >= in->camRangeMaxY ||
            maxY <= in->camRangeMinY) {
            FlatRect(minX, maxX, y1, y2, p1, p2, p3, p4);
            Fog(minX, minY, maxX, maxY);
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
        HighRect(minX, maxX, y1, y2, p1, p2, p3, p4);
    }
};

void Build(const PortWaterJobInput &in, PortWaterJobOutput &out)
{
    out.numVerts = 0; out.numIndices = 0; out.numBatches = 0; out.numFogRects = 0; out.overflow = 0;
    State st = {&in, &out, in.waterColor, in.waterColorDebug, 0, 0, 0, 0};
    for (int32_t i = 0; i < in.numTris && !out.overflow; i++) {
        const PortWaterTriIn &t = in.tris[i];
        st.Tri(t.x1, t.y1, t.p1, t.x2, t.y2, t.p2, t.x3, t.y3, t.p3);
    }
    for (int32_t i = 0; i < in.numQuads && !out.overflow; i++) {
        const PortWaterQuadIn &q = in.quads[i];
        if (in.viewPolys) {
            st.col.r = (uint8_t)(255.0f * ((q.quadIndex & 15) / 16.0f));
            st.col.g = (uint8_t)(255.0f * (((q.quadIndex / 16) & 15) / 16.0f));
            st.col.b = (uint8_t)(255.0f * (((q.quadIndex / 256) & 15) / 16.0f));
            st.col.a = in.waterAlphaRaw;
            st.dbg = st.col;
        }
        st.Rect(q.minX, q.maxX, q.y1, q.y2, q.p1, q.p2, q.p3, q.p4);
    }
    PortWaterRenPar outside = {0.0f, 1.0f, 0.0f, 0, 0};
    for (int32_t i = 0; i < in.numBlocks && !out.overflow; i++) {
        const PortWaterBlockIn &b = in.blocks[i];
        st.Rect(b.minX, b.maxX, b.y1, b.y2, outside, outside, outside, outside);
    }
    st.Flush();
}

}  // namespace

PortCore2Frustum MakeWideFrustum()
{
    PortCore2Frustum f;
    memset(&f, 0, sizeof(f));
    f.invRight[0] = 1.0f;
    f.invUp[1] = 1.0f;
    f.invAt[2] = 1.0f;
    f.nearClip = -1000.0f;
    f.farClip = 1000.0f;
    f.leftNormalX = 0.0f;
    f.leftNormalY = 0.0f;
    f.topNormalY = 0.0f;
    f.topNormalZ = 0.0f;
    return f;
}

void ReferenceGrass(const PortGrassJobInput &in, PortGrassJobOutput &out)
{
    out.numTris = 0;
    out.numPlants = 0;
    out.overflow = 0;
    const float farFadeLimit = in.farDist + in.fadeLength;
    const float nearFadeLimit = in.closeDist - 2.0f;
    for (int32_t i = 0; i < in.numTris; i++) {
        const PortGrassTriIn &src = in.tris[i];
        PortGrassTriOut &dst = out.tris[i];
        memset(&dst, 0, sizeof(dst));
        dst.firstPlant = -1;
        if (!PortCore2IsSphereVisible(in.frustum, src.center[0], src.center[1], src.center[2], src.sphereRadius))
            continue;
        const float dx = src.center[0] - in.camPos[0];
        const float dy = src.center[1] - in.camPos[1];
        const float dz = src.center[2] - in.camPos[2];
        const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist > farFadeLimit)
            continue;
        dst.visible = 1;
        if (dist < in.farDist) {
            dst.a = src.baseA;
        } else {
            float alpha = (float)(int32_t)floorf((farFadeLimit - dist) / in.fadeLength * src.baseA);
            if (alpha > 255.0f)
                alpha = 255.0f;
            if (alpha < 0.0f)
                alpha = 0.0f;
            dst.a = (uint8_t)(int32_t)alpha;
        }
        dst.r = (uint8_t)((src.baseR * src.intensity) >> 8);
        dst.g = (uint8_t)((src.baseG * src.intensity) >> 8);
        dst.b = (uint8_t)((src.baseB * src.intensity) >> 8);
        if (out.numPlants + src.numPlants > out.maxPlants) {
            out.overflow = 1;
            continue;
        }
        dst.firstPlant = out.numPlants;
        uint32_t rng = (uint32_t)src.seed;
        for (int32_t p = 0; p < src.numPlants; p++) {
            float s = (float)(int32_t)TestRng(rng) / 32767.0f;
            float t = (float)(int32_t)TestRng(rng) / 32767.0f;
            if (s + t > 1.0f) {
                s = 1.0f - s;
                t = 1.0f - t;
            }
            const float a = 1.0f - s - t;
            const float px = a * src.v1[0] + s * src.v2[0] + t * src.v3[0];
            const float py = a * src.v1[1] + s * src.v2[1] + t * src.v3[1];
            const float pz = a * src.v1[2] + s * src.v2[2] + t * src.v3[2];
            const float pd = sqrtf((px - in.camPos[0]) * (px - in.camPos[0]) +
                                   (py - in.camPos[1]) * (py - in.camPos[1]) +
                                   (pz - in.camPos[2]) * (pz - in.camPos[2]));
            const float rxy = (float)(int32_t)TestRng(rng) / 32767.0f;
            const float rz = (float)(int32_t)TestRng(rng) / 32767.0f;
            const float rb = (float)(int32_t)TestRng(rng) / 32767.0f;
            PortGrassPlantOut &po = out.plants[out.numPlants++];
            po.x = px; po.y = py; po.z = pz;
            po.scaleXY = src.scaleX + src.scaleVarXY * rxy;
            po.scaleZ = src.scaleY + src.scaleVarZ * rz;
            po.bend = (1.0f + (src.windBendVar * rb)) * src.windBendScale;
            po.bending = (1.0f + (src.windBendVar * rb)) * (in.windBending * src.windBendScale);
            po.nearCulled = pd < nearFadeLimit ? 1 : 0;
            po.pad[0] = po.pad[1] = po.pad[2] = 0;
        }
    }
    out.numTris = in.numTris;
}

// Reference shadow clipper mirroring CShadows::CastShadowEntityXY.
struct RefVec { float x, y, z; };

int32_t RefClip(const RefVec *f, const RefVec *ft, int32_t n, RefVec *o, RefVec *ot, float x0, float y0, float x1,
                float y1)
{
    if (n <= 0)
        return 0;
    int32_t outN = 0;
    int state = 0;
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    for (int32_t p = 0; p < n; p++) {
        const float d = (f[p].x - x0) * dy - (f[p].y - y0) * dx;
        if (d > 0.0f) {
            if (state == 2) {
                const float od = (f[p - 1].x - x0) * dy - (f[p - 1].y - y0) * dx;
                const float it = fabsf(od) / (fabsf(od) + fabsf(d));
                ot[outN].x = ft[p].x * it + ft[p - 1].x * (1.0f - it);
                ot[outN].y = ft[p].y * it + ft[p - 1].y * (1.0f - it);
                o[outN].x = f[p].x * it + f[p - 1].x * (1.0f - it);
                o[outN++].y = f[p].y * it + f[p - 1].y * (1.0f - it);
            }
            ot[outN].x = ft[p].x; ot[outN].y = ft[p].y;
            o[outN].x = f[p].x; o[outN++].y = f[p].y;
            state = 1;
        } else {
            if (state == 1) {
                const float od = (f[p - 1].x - x0) * dy - (f[p - 1].y - y0) * dx;
                const float it = fabsf(od) / (fabsf(od) + fabsf(d));
                ot[outN].x = ft[p].x * it + ft[p - 1].x * (1.0f - it);
                ot[outN].y = ft[p].y * it + ft[p - 1].y * (1.0f - it);
                o[outN].x = f[p].x * it + f[p - 1].x * (1.0f - it);
                o[outN++].y = f[p].y * it + f[p - 1].y * (1.0f - it);
            }
            state = 2;
        }
    }
    const float cd = ((f[0].x - x0) * dy) - (f[0].y - y0) * dx;
    if ((cd > 0.0f && state == 2) || (cd <= 0.0f && state == 1)) {
        const float od = (f[n - 1].x - x0) * dy - (f[n - 1].y - y0) * dx;
        const float it = fabsf(od) / (fabsf(od) + fabsf(cd));
        ot[outN].x = ft[0].x * it + ft[n - 1].x * (1.0f - it);
        ot[outN].y = ft[0].y * it + ft[n - 1].y * (1.0f - it);
        o[outN].x = f[0].x * it + f[n - 1].x * (1.0f - it);
        o[outN++].y = f[0].y * it + f[n - 1].y * (1.0f - it);
    }
    return outN;
}

void ReferenceShadows(const PortShadowJobInput &in, PortShadowJobOutput &out)
{
    out.numResults = 0; out.numPolys = 0; out.numVerts = 0; out.overflow = 0;
    for (int32_t s = 0; s < in.numShadows; s++) {
        const PortShadowSpec &sh = in.shadows[s];
        PortShadowResult &res = out.results[s];
        const int32_t sp = out.numPolys, sv = out.numVerts;
        res.firstPoly = sp; res.numPolys = 0; res.overflow = 0;
        int32_t maskEmitted = 0;
        for (int32_t ci = 0; ci < sh.numCandidates && !res.overflow; ci++) {
            const PortShadowCandidate &c = in.candidates[sh.firstCandidate + ci];
            const float ftx = sh.forwardX * c.entRight[0] + sh.forwardY * c.entRight[1];
            const float fty = sh.forwardX * c.entForward[0] + sh.forwardY * c.entForward[1];
            const float stx = sh.sideX * c.entRight[0] + sh.sideY * c.entRight[1];
            const float sty = sh.sideX * c.entForward[0] + sh.sideY * c.entForward[1];
            const float bx = sh.posX - c.entPos[0], by = sh.posY - c.entPos[1];
            const float btx = bx * c.entRight[0] + by * c.entRight[1];
            const float bty = bx * c.entForward[0] + by * c.entForward[1];
            RefVec pts[4] = {
                {btx + ftx - stx, bty + fty - sty, 0.0f},
                {btx + ftx + stx, bty + fty + sty, 0.0f},
                {btx - ftx + stx, bty - fty + sty, 0.0f},
                {btx - ftx - stx, bty - fty - sty, 0.0f},
            };
            const float sz = sh.posZ - c.entPos[2], szMin = sz - sh.shadowDepth;
            float minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
            for (int k = 1; k < 4; k++) {
                if (pts[k].x < minX) minX = pts[k].x;
                if (pts[k].x > maxX) maxX = pts[k].x;
                if (pts[k].y < minY) minY = pts[k].y;
                if (pts[k].y > maxY) maxY = pts[k].y;
            }
            const int32_t ns = c.useSections ? c.numSections : 1;
            for (int32_t si = 0; si < ns && !res.overflow; si++) {
                int32_t t0 = 0, t1 = c.numTris;
                if (c.useSections) {
                    const PortShadowSection &sec = in.sections[c.firstSection + si];
                    if (!(maxX > sec.minX && minX < sec.maxX && maxY > sec.minY && minY < sec.maxY && sz > sec.minZ &&
                          szMin < sec.maxZ))
                        continue;
                    t0 = sec.startIndex; t1 = sec.endIndex + 1;
                }
                for (int32_t ti = t0; ti < t1; ti++) {
                    if (sh.shadowType == 3 && maskEmitted >= in.maskColorMaxIndices)
                        goto next_shadow;
                    const PortShadowColTri &tri = c.tris[ti];
                    RefVec v1 = {c.verts[tri.idx1].x / 128.0f, c.verts[tri.idx1].y / 128.0f, c.verts[tri.idx1].z / 128.0f};
                    RefVec v2 = {c.verts[tri.idx2].x / 128.0f, c.verts[tri.idx2].y / 128.0f, c.verts[tri.idx2].z / 128.0f};
                    RefVec v3 = {c.verts[tri.idx3].x / 128.0f, c.verts[tri.idx3].y / 128.0f, c.verts[tri.idx3].z / 128.0f};
                    if (!((v1.x > minX || v2.x > minX || v3.x > minX) && (v1.x < maxX || v2.x < maxX || v3.x < maxX) &&
                          (v1.y > minY || v2.y > minY || v3.y > minY) && (v1.y < maxY || v2.y < maxY || v3.y < maxY) &&
                          (v1.z < sz || v2.z < sz || v3.z < sz) && (v1.z > szMin || v2.z > szMin || v3.z > szMin)))
                        continue;
                    const float e1x = v3.x - v1.x, e1y = v3.y - v1.y, e1z = v3.z - v1.z;
                    const float e2x = v2.x - v1.x, e2y = v2.y - v1.y, e2z = v2.z - v1.z;
                    const float rnx = e1y * e2z - e1z * e2y;
                    const float rny = e1z * e2x - e1x * e2z;
                    const float rnz = e1x * e2y - e1y * e2x;
                    const float lenSq = rnx * rnx + rny * rny + rnz * rnz;
                    const float minRatio = 410.0f / 4096.0f;
                    if (!(lenSq > 1e-12f) || !(rnz * rnz >= lenSq * (minRatio * minRatio)))
                        continue;
                    RefVec l0[10], l1[10], t0u[10], t1u[10];
                    for (int k = 0; k < 4; k++) l0[k] = pts[k];
                    t0u[0].x = 0; t0u[0].y = 0; t0u[1].x = 1; t0u[1].y = 0;
                    t0u[2].x = 1; t0u[2].y = 1; t0u[3].x = 0; t0u[3].y = 1;
                    int32_t cnt = RefClip(l0, t0u, 4, l1, t1u, v1.x, v1.y, v2.x, v2.y);
                    cnt = RefClip(l1, t1u, cnt, l0, t0u, v2.x, v2.y, v3.x, v3.y);
                    cnt = RefClip(l0, t0u, cnt, l1, t1u, v3.x, v3.y, v1.x, v1.y);
                    if (cnt < 3)
                        continue;
                    const int32_t triIdx = (cnt - 2) * 3;
                    if (sh.shadowType == 3 && maskEmitted + triIdx > in.maskColorMaxIndices)
                        goto next_shadow;
                    if (out.numPolys >= out.maxPolys || out.numVerts + cnt > out.maxVerts) {
                        out.numPolys = sp; out.numVerts = sv; res.numPolys = 0; res.overflow = 1; out.overflow = 1;
                        goto next_shadow;
                    }
                    const float invLen = 1.0f / sqrtf(lenSq);
                    const float nx = rnx * invLen;
                    const float ny = rny * invLen;
                    const float nz = rnz * invLen;
                    const float noff = nx * v1.x + ny * v1.y + nz * v1.z;
                    uint8_t cr = sh.red, cg = sh.green, cb = sh.blue;
                    if (sh.shadowType != 2) {
                        const float pm = 0.3f + (tri.lighting & 0xf) * in.dayScale + (tri.lighting >> 4) * in.nightScale;
                        const float cm = in.dayNightMult < pm ? in.dayNightMult : pm;
                        cr = (uint8_t)(sh.red * cm); cg = (uint8_t)(sh.green * cm); cb = (uint8_t)(sh.blue * cm);
                    }
                    PortShadowPoly &poly = out.polys[out.numPolys++];
                    poly.firstVert = (uint16_t)out.numVerts; poly.numVerts = (uint8_t)cnt; poly.pad = 0;
                    res.numPolys++;
                    for (int32_t k = 0; k < cnt; k++) {
                        const float px = l1[k].x, py = l1[k].y;
                        const float pz = (((px * nx) + (py * ny)) - noff) * (-1.0f / nz);
                        float wx, wy, wz;
                        if (c.hasFullMat) {
                            wx = c.entRight[0] * px + c.entForward[0] * py + c.entUp[0] * pz + c.entPos[0];
                            wy = c.entRight[1] * px + c.entForward[1] * py + c.entUp[1] * pz + c.entPos[1];
                            wz = c.entRight[2] * px + c.entForward[2] * py + c.entUp[2] * pz + c.entPos[2];
                        } else {
                            wx = c.entRight[0] * px + c.entForward[0] * py + c.entPos[0];
                            wy = c.entRight[1] * px + c.entForward[1] * py + c.entPos[1];
                            wz = pz + c.entPos[2];
                        }
                        float u = t1u[k].x * sh.textureScale, v = t1u[k].y * sh.textureScale;
                        if (sh.shadowType == 3) {
                            PortSharpShadowTintedShade(sh.red, sh.uniformShade ? 0.25f : t1u[k].y, in.maskColorDaylight,
                                                       &cr, &cg, &cb);
                            if (sh.atlasSlotIndex >= 0)
                                PortShadowAtlasRemapUv(u, v, sh.uvMinU, sh.uvMinV, sh.uvMaxU, sh.uvMaxV, &u, &v);
                        }
                        PortShadowVertex &ov = out.verts[out.numVerts++];
                        ov.x = wx; ov.y = wy; ov.z = wz + 0.06f; ov.u = u; ov.v = v;
                        ov.r = cr; ov.g = cg; ov.b = cb; ov.a = (uint8_t)sh.brightness;
                    }
                    if (sh.shadowType == 3)
                        maskEmitted += triIdx;
                }
            }
        }
    next_shadow:;
    }
    out.numResults = in.numShadows;
}

volatile int stopWorker;
volatile int workerRanCount;

void TestWake()
{
    pthread_mutex_lock(&eventMutex);
    __sync_fetch_and_add(&wakeCount, 1);
    pthread_cond_broadcast(&eventCond);
    pthread_mutex_unlock(&eventMutex);
}

bool TestAvail()
{
    return hostWorkerAvail;
}

void *WorkerLoop(void *)
{
    while (!__atomic_load_n(&stopWorker, __ATOMIC_ACQUIRE)) {
        if (PortCore2JobsRunOne()) {
            __sync_fetch_and_add(&workerRanCount, 1);
            continue;
        }
        pthread_mutex_lock(&eventMutex);
        if (!__atomic_load_n(&stopWorker, __ATOMIC_ACQUIRE)) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 2000000L;
            if (ts.tv_nsec >= 1000000000L) {
                ts.tv_sec += 1;
                ts.tv_nsec -= 1000000000L;
            }
            pthread_cond_timedwait(&eventCond, &eventMutex, &ts);
        }
        pthread_mutex_unlock(&eventMutex);
    }
    return NULL;
}

PortWaterRenPar MakePar(float z, float big, float small)
{
    PortWaterRenPar p;
    p.z = z;
    p.bigWaves = big;
    p.smallWaves = small;
    p.flowX = 0;
    p.flowY = 0;
    return p;
}

PortWaterColor MakeCol(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    PortWaterColor c;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

void CheckWaterParityAndOverflow()
{
    PortWaterTriIn tris[3];
    tris[0].x1 = 0; tris[0].y1 = 0; tris[0].x2 = 16; tris[0].y2 = 0; tris[0].x3 = 0; tris[0].y3 = 16;
    tris[0].p1 = MakePar(1.5f, 1.0f, 0.5f);
    tris[0].p2 = MakePar(1.5f, 0.8f, 0.6f);
    tris[0].p3 = MakePar(1.5f, 0.9f, 0.4f);

    tris[1].x1 = -12; tris[1].y1 = 0; tris[1].x2 = 4; tris[1].y2 = 0; tris[1].x3 = 4; tris[1].y3 = 16;
    tris[1].p1 = MakePar(0.0f, 1.0f, 0.3f);
    tris[1].p2 = MakePar(0.5f, 0.7f, 0.2f);
    tris[1].p3 = MakePar(-0.5f, 0.5f, 0.8f);

    tris[2].x1 = 200; tris[2].y1 = -100; tris[2].x2 = 900; tris[2].y2 = -100; tris[2].x3 = 200; tris[2].y3 = 300;
    tris[2].p1 = MakePar(0.0f, 1.0f, 0.0f);
    tris[2].p2 = MakePar(0.0f, 1.0f, 0.0f);
    tris[2].p3 = MakePar(0.0f, 1.0f, 0.0f);

    PortWaterQuadIn quads[3];
    quads[0].minX = -10; quads[0].maxX = 14; quads[0].y1 = -12; quads[0].y2 = 12; quads[0].quadIndex = 17;
    quads[0].p1 = MakePar(2.0f, 1.0f, 0.7f);
    quads[0].p2 = MakePar(2.2f, 0.8f, 0.4f);
    quads[0].p3 = MakePar(1.8f, 0.6f, 0.5f);
    quads[0].p4 = MakePar(2.1f, 0.9f, 0.6f);

    quads[1].minX = -100; quads[1].maxX = 100; quads[1].y1 = -100; quads[1].y2 = 100; quads[1].quadIndex = 291;
    quads[1].p1 = quads[1].p2 = quads[1].p3 = quads[1].p4 = MakePar(0.0f, 1.0f, 0.2f);

    quads[2].minX = 300; quads[2].maxX = 1200; quads[2].y1 = 300; quads[2].y2 = 1200; quads[2].quadIndex = 4095;
    quads[2].p1 = MakePar(0.0f, 1.0f, 0.0f);
    quads[2].p2 = MakePar(1.0f, 0.8f, 0.0f);
    quads[2].p3 = MakePar(2.0f, 0.6f, 0.0f);
    quads[2].p4 = MakePar(3.0f, 0.4f, 0.0f);

    PortWaterBlockIn blocks[1] = {{-500, 0, -500, 0}};

    PortWaterJobInput in;
    memset(&in, 0, sizeof(in));
    in.frustum = MakeWideFrustum();
    in.camPosX = 2.5f;
    in.camPosY = -1.5f;
    in.camRangeMinX = -24;
    in.camRangeMaxX = 24;
    in.camRangeMinY = -24;
    in.camRangeMaxY = 24;
    in.detailedWaterDist = 24;
    in.timeMs = 123456;
    in.waterTimeOffset = 1000;
    in.wavyness = 0.8f;
    in.shadingOffset = 0.27f;
    in.shadingScale = 0.65f;
    const float mx[8] = {1.0f, 0.85f, 0.73f, 0.77f, 0.75f, 0.8f, 0.73f, 0.8f};
    const float my[8] = {0.75f, 0.9f, 0.95f, 0.82f, 0.7f, 0.75f, 0.9f, 1.0f};
    memcpy(in.multX, mx, sizeof(mx));
    memcpy(in.multY, my, sizeof(my));
    for (int i = 0; i < 256; i++)
        in.sinTable[i] = sinf(i * (2.0f * 3.1415927f / 256.0f));
    in.textureShiftU = 0.31f;
    in.textureShiftV = 0.77f;
    in.waterColor = MakeCol(40, 120, 190, 0);
    in.waterColorDebug = in.waterColor;
    in.alphaMain = 180;
    in.waterAlphaRaw = 160;
    in.splitBigPolys = 1;
    in.viewPolys = 1;
    in.tris = tris;
    in.numTris = 3;
    in.quads = quads;
    in.numQuads = 3;
    in.blocks = blocks;
    in.numBlocks = 1;

    static PortWaterVertex vA[4096], vB[4096];
    static uint16_t iA[16384], iB[16384];
    static PortWaterBatch bA[128], bB[128];
    static PortWaterFogRect fA[512], fB[512];
    PortWaterJobOutput outJob = {vA, 4096, 0, iA, 16384, 0, bA, 128, 0, fA, 512, 0, 0};
    PortWaterJobOutput outRef = {vB, 4096, 0, iB, 16384, 0, bB, 128, 0, fB, 512, 0, 0};

    PortWaterBuildMesh(in, outJob);
    WaterRef::Build(in, outRef);

    CHECK(outJob.overflow == 0 && outRef.overflow == 0);
    CHECK(outJob.numVerts > 0 && outJob.numVerts == outRef.numVerts);
    CHECK(outJob.numIndices > 0 && outJob.numIndices == outRef.numIndices);
    CHECK(outJob.numBatches > 0 && outJob.numBatches == outRef.numBatches);
    CHECK(outJob.numFogRects > 0 && outJob.numFogRects == outRef.numFogRects);
    CHECK(MemEqual(vA, vB, (size_t)outJob.numVerts * sizeof(PortWaterVertex)));
    CHECK(MemEqual(iA, iB, (size_t)outJob.numIndices * sizeof(uint16_t)));
    CHECK(MemEqual(bA, bB, (size_t)outJob.numBatches * sizeof(PortWaterBatch)));
    CHECK(MemEqual(fA, fB, (size_t)outJob.numFogRects * sizeof(PortWaterFogRect)));

    // Tight capacity must trigger overflow cleanly.
    PortWaterJobOutput tiny = {vA, 16, 0, iA, 48, 0, bA, 4, 0, fA, 4, 0, 0};
    PortWaterBuildMesh(in, tiny);
    CHECK(tiny.overflow == 1);
}

void CheckGrassParityAndOverflow()
{
    uint32_t seed = 42;
    PortGrassTriIn tris[16];
    for (int i = 0; i < 16; i++) {
        memset(&tris[i], 0, sizeof(tris[i]));
        float cx = (float)(i * 6 - 30);
        float cy = (float)((i % 4) * 8);
        tris[i].v1[0] = cx - 2.0f; tris[i].v1[1] = cy - 2.0f; tris[i].v1[2] = 0.0f;
        tris[i].v2[0] = cx + 2.0f; tris[i].v2[1] = cy - 2.0f; tris[i].v2[2] = 0.5f;
        tris[i].v3[0] = cx;        tris[i].v3[1] = cy + 2.0f; tris[i].v3[2] = 1.0f;
        tris[i].center[0] = cx; tris[i].center[1] = cy; tris[i].center[2] = 0.5f;
        tris[i].sphereRadius = 3.5f;
        tris[i].numPlants = (uint16_t)(8 + (i % 3) * 8);
        tris[i].intensity = (uint8_t)(120 + i * 7);
        tris[i].baseR = 140; tris[i].baseG = 190; tris[i].baseB = 90; tris[i].baseA = 240;
        tris[i].scaleX = 0.8f; tris[i].scaleY = 1.1f;
        tris[i].seed = (float)(100 + i * 37);
        tris[i].scaleVarXY = 0.35f; tris[i].scaleVarZ = 0.45f;
        tris[i].windBendScale = 0.25f; tris[i].windBendVar = 0.5f;
        (void)TestRandRange(seed, 0.0f, 1.0f);
    }

    PortGrassJobInput in;
    memset(&in, 0, sizeof(in));
    in.frustum = MakeWideFrustum();
    in.camPos[0] = 0.0f; in.camPos[1] = 8.0f; in.camPos[2] = 0.5f;
    in.closeDist = 6.0f;
    in.farDist = 20.0f;
    in.fadeLength = 15.0f;
    in.windBending = 0.018f;
    in.tris = tris;
    in.numTris = 16;

    PortGrassTriOut tA[16], tB[16];
    PortGrassPlantOut pA[512], pB[512];
    PortGrassJobOutput outJob = {tA, 16, 0, pA, 512, 0, 0};
    PortGrassJobOutput outRef = {tB, 16, 0, pB, 512, 0, 0};

    PortGrassComputePlacements(in, outJob);
    ReferenceGrass(in, outRef);

    CHECK(outJob.overflow == 0 && outRef.overflow == 0);
    CHECK(outJob.numTris == outRef.numTris);
    CHECK(outJob.numPlants > 0 && outJob.numPlants == outRef.numPlants);
    CHECK(MemEqual(tA, tB, (size_t)outJob.numTris * sizeof(PortGrassTriOut)));
    CHECK(MemEqual(pA, pB, (size_t)outJob.numPlants * sizeof(PortGrassPlantOut)));

    // Verify at least one near-culled and one distance-culled triangle ran.
    bool sawNear = false, sawCulled = false;
    for (int i = 0; i < outJob.numPlants; i++)
        if (pA[i].nearCulled)
            sawNear = true;
    for (int i = 0; i < outJob.numTris; i++)
        if (!tA[i].visible)
            sawCulled = true;
    CHECK(sawNear);
    CHECK(sawCulled);

    // Overflow fallback marks later triangles with firstPlant == -1.
    PortGrassJobOutput tiny = {tA, 16, 0, pA, 20, 0, 0};
    PortGrassComputePlacements(in, tiny);
    CHECK(tiny.overflow == 1);
    bool sawFallbackTri = false;
    for (int i = 0; i < tiny.numTris; i++)
        if (tA[i].visible && tA[i].firstPlant < 0)
            sawFallbackTri = true;
    CHECK(sawFallbackTri);
}

void CheckShadowParityAndOverflow()
{
    PortShadowColVert verts[6] = {
        {-512, -512, 0},
        {512, -512, 0},
        {512, 512, 128},
        {-512, 512, 128},
        {-512, -512, -256},
        {512, -512, -256},
    };
    PortShadowColTri tris[3] = {
        {0, 2, 1, 0, 0x8a},
        {0, 3, 2, 0, 0x5c},
        {0, 4, 5, 0, 0x33},
    };
    PortShadowSection sections[2] = {
        {-5.0f, -5.0f, -1.0f, 5.0f, 5.0f, 2.0f, 0, 1},
        {-5.0f, -5.0f, -3.0f, 5.0f, 1.0f, 1.0f, 2, 2},
    };

    PortShadowCandidate cands[2];
    memset(cands, 0, sizeof(cands));
    // Full matrix tilted slightly around X
    cands[0].entRight[0] = 1.0f;
    cands[0].entForward[1] = 0.98f; cands[0].entForward[2] = 0.199f;
    cands[0].entUp[1] = -0.199f; cands[0].entUp[2] = 0.98f;
    cands[0].entPos[0] = 10.0f; cands[0].entPos[1] = 20.0f; cands[0].entPos[2] = 5.0f;
    cands[0].hasFullMat = 1;
    cands[0].useSections = 1;
    cands[0].numSections = 2;
    cands[0].firstSection = 0;
    cands[0].verts = verts; cands[0].tris = tris; cands[0].planes = NULL; cands[0].numTris = 3;

    // Heading-only transform
    cands[1].entRight[0] = 0.8f; cands[1].entRight[1] = 0.6f;
    cands[1].entForward[0] = -0.6f; cands[1].entForward[1] = 0.8f;
    cands[1].entUp[2] = 1.0f;
    cands[1].entPos[0] = 10.0f; cands[1].entPos[1] = 20.0f; cands[1].entPos[2] = 5.0f;
    cands[1].hasFullMat = 0;
    cands[1].useSections = 0;
    cands[1].verts = verts; cands[1].tris = tris; cands[1].planes = NULL; cands[1].numTris = 3;

    PortShadowSpec specs[3];
    memset(specs, 0, sizeof(specs));
    specs[0].posX = 10.5f; specs[0].posY = 20.2f; specs[0].posZ = 7.0f;
    specs[0].forwardX = 2.0f; specs[0].forwardY = 0.5f; specs[0].sideX = -0.5f; specs[0].sideY = 2.0f;
    specs[0].shadowDepth = 6.0f; specs[0].textureScale = 1.0f;
    specs[0].brightness = 140; specs[0].shadowType = 1; specs[0].red = 200; specs[0].green = 180; specs[0].blue = 160;
    specs[0].atlasSlotIndex = -1; specs[0].firstCandidate = 0; specs[0].numCandidates = 2;

    specs[1] = specs[0];
    specs[1].shadowType = 2; // additive
    specs[1].storedIndex = 1;

    specs[2] = specs[0];
    specs[2].shadowType = 3; // maskcolor with atlas remap
    specs[2].isMaskColor = 1;
    specs[2].uniformShade = 0;
    specs[2].atlasSlotIndex = 1;
    specs[2].uvMinU = 0.0f; specs[2].uvMinV = 0.0f; specs[2].uvMaxU = 0.5f; specs[2].uvMaxV = 0.5f;
    specs[2].red = 128;
    specs[2].storedIndex = 2;

    PortShadowJobInput in;
    in.dayNightMult = 0.9f;
    in.dayScale = 0.02f;
    in.nightScale = 0.01f;
    in.maskColorDaylight = 0.7f;
    in.maskColorMaxIndices = 12; // force index budget cutoff inside shadow 2
    in.shadows = specs; in.numShadows = 3;
    in.candidates = cands; in.numCandidates = 2;
    in.sections = sections; in.numSections = 2;

    PortShadowResult rA[3], rB[3];
    memset(rA, 0, sizeof(rA));
    memset(rB, 0, sizeof(rB));
    PortShadowPoly pA[64], pB[64];
    PortShadowVertex vA[512], vB[512];
    PortShadowJobOutput outJob = {rA, 3, 0, pA, 64, 0, vA, 512, 0, 0};
    PortShadowJobOutput outRef = {rB, 3, 0, pB, 64, 0, vB, 512, 0, 0};

    PortShadowCutBatch(in, outJob);
    ReferenceShadows(in, outRef);

    CHECK(outJob.overflow == 0 && outRef.overflow == 0);
    CHECK(outJob.numResults == 3);
    CHECK(outJob.numPolys > 0 && outJob.numPolys == outRef.numPolys);
    CHECK(outJob.numVerts > 0 && outJob.numVerts == outRef.numVerts);
    CHECK(MemEqual(rA, rB, sizeof(rA)));
    CHECK(MemEqual(pA, pB, (size_t)outJob.numPolys * sizeof(PortShadowPoly)));
    CHECK(MemEqual(vA, vB, (size_t)outJob.numVerts * sizeof(PortShadowVertex)));

    // Tight vertex buffer rewinds partial polygons cleanly on overflow.
    PortShadowJobOutput tiny = {rA, 3, 0, pA, 64, 0, vA, 12, 0, 0};
    PortShadowCutBatch(in, tiny);
    CHECK(tiny.overflow == 1);
    for (int s = 0; s < tiny.numResults; s++) {
        if (rA[s].overflow)
            CHECK(rA[s].numPolys == 0);
    }

    // Collinear, downward-facing, and near-threshold normal-Z triangles match reference filtering.
    PortShadowColVert edgeVerts[6] = {
        {0, 0, 0},       {256, 0, 0},     {512, 0, 0},
        {0, 512, 0},
        {0, 409, 4075},  {0, 410, 4075},
    };
    PortShadowColTri edgeTris[4] = {
        {0, 1, 2, 0, 0x88}, // collinear (lenSq == 0)
        {0, 1, 3, 0, 0x88}, // downward-facing (rawNz < 0)
        {0, 4, 2, 0, 0x88}, // ratio ~0.099866: above 409/4096, below 410/4096
        {0, 5, 2, 0, 0x88}, // ratio ~0.100108: above 410/4096
    };
    PortShadowCandidate edgeCand;
    memset(&edgeCand, 0, sizeof(edgeCand));
    edgeCand.entRight[0] = 1.0f; edgeCand.entForward[1] = 1.0f; edgeCand.entUp[2] = 1.0f;
    edgeCand.verts = edgeVerts; edgeCand.tris = edgeTris; edgeCand.planes = NULL; edgeCand.numTris = 4;

    PortShadowSpec edgeSpec;
    memset(&edgeSpec, 0, sizeof(edgeSpec));
    edgeSpec.posX = 1.0f; edgeSpec.posY = 1.0f; edgeSpec.posZ = 7.0f;
    edgeSpec.forwardX = 2.0f; edgeSpec.sideY = 2.0f; edgeSpec.shadowDepth = 8.0f;
    edgeSpec.textureScale = 1.0f; edgeSpec.brightness = 128; edgeSpec.shadowType = 1;
    edgeSpec.red = 200; edgeSpec.green = 200; edgeSpec.blue = 200;
    edgeSpec.atlasSlotIndex = -1; edgeSpec.firstCandidate = 0; edgeSpec.numCandidates = 1;

    PortShadowJobInput edgeIn;
    edgeIn.dayNightMult = 1.0f; edgeIn.dayScale = 0.01f; edgeIn.nightScale = 0.01f;
    edgeIn.maskColorDaylight = 0.0f; edgeIn.maskColorMaxIndices = 256;
    edgeIn.shadows = &edgeSpec; edgeIn.numShadows = 1;
    edgeIn.candidates = &edgeCand; edgeIn.numCandidates = 1;
    edgeIn.sections = NULL; edgeIn.numSections = 0;

    PortShadowResult erA[1], erB[1];
    memset(erA, 0, sizeof(erA));
    memset(erB, 0, sizeof(erB));
    PortShadowJobOutput edgeJob = {erA, 1, 0, pA, 64, 0, vA, 512, 0, 0};
    PortShadowJobOutput edgeRef = {erB, 1, 0, pB, 64, 0, vB, 512, 0, 0};
    PortShadowCutBatch(edgeIn, edgeJob);
    ReferenceShadows(edgeIn, edgeRef);
    CHECK(edgeJob.overflow == 0 && edgeRef.overflow == 0);
    CHECK(edgeJob.numPolys == 1 && edgeRef.numPolys == 1);
    CHECK(edgeJob.numVerts > 0 && edgeJob.numVerts == edgeRef.numVerts);
    CHECK(MemEqual(erA, erB, sizeof(erA)));
    CHECK(MemEqual(pA, pB, (size_t)edgeJob.numPolys * sizeof(PortShadowPoly)));
    CHECK(MemEqual(vA, vB, (size_t)edgeJob.numVerts * sizeof(PortShadowVertex)));
}

void DummyJobFn(void *arg)
{
    (*(int *)arg)++;
}

void CheckGenerationHandlesAndEndFrameCancel()
{
    PortCore2JobQueue q;
    PortCore2QueueInit(&q);
    hostWorkerAvail = true;
    PortCore2QueueSetHooks(&q, TestWake, TestAvail);

    int firstCount = 0;
    int secondCount = 0;
    const int h1 = PortCore2QueueSubmit(&q, PORT_CORE2_JOB_WATER, DummyJobFn, &firstCount);
    CHECK(h1 >= 16);
    CHECK((h1 & 0x0F) == 0);
    PortCore2QueueCancelOrJoin(&q, h1);
    CHECK(firstCount == 0);

    // Reusing the same slot issues a new generation handle, so stale handles are ignored.
    const int h2 = PortCore2QueueSubmit(&q, PORT_CORE2_JOB_WATER, DummyJobFn, &secondCount);
    CHECK(h2 >= 16 && (h2 & 0x0F) == 0 && h2 != h1);
    PortCore2QueueCancelOrJoin(&q, h1);
    CHECK(q.slots[0].state == PORT_CORE2_STATE_QUEUED);
    PortCore2QueueJoin(&q, h1);
    CHECK(q.slots[0].state == PORT_CORE2_STATE_QUEUED && secondCount == 0);
    PortCore2QueueJoin(&q, h2);
    CHECK(q.slots[0].state == PORT_CORE2_STATE_FREE && secondCount == 1);

    // EndFrame cancels pending job wrappers so gFrame.valid and jobHandle are cleared.
    hostWorkerAvail = true;
    PortCore2JobsSetWorkerHooks(TestWake, TestAvail);
    PortWaterFrameBuffers *wb = PortWaterJobAcquireBuffers();
    PortShadowFrameBuffers *sb = PortShadowJobAcquireBuffers();
    PortGrassFrameBuffers *gb = PortGrassJobAcquireBuffers();
    CHECK(wb && sb && gb);
    memset(&wb->input, 0, sizeof(wb->input));
    wb->input.tris = wb->tris; wb->input.quads = wb->quads; wb->input.blocks = wb->blocks;
    sb->input.numShadows = 0;
    gb->input.numTris = 0;
    PortWaterJobSubmit(wb);
    PortShadowJobSubmit(sb);
    PortGrassJobSubmit(gb);
    CHECK(wb->valid && wb->jobHandle >= 16);
    CHECK(sb->valid && sb->jobHandle >= 16);
    CHECK(gb->valid && gb->jobHandle >= 16);
    PortCore2JobsEndFrame();
    CHECK(!wb->valid && wb->jobHandle == -1);
    CHECK(!sb->valid && sb->jobHandle == -1);
    CHECK(!gb->valid && gb->jobHandle == -1);
    PortWaterJobReleaseBuffers();
    PortShadowJobReleaseBuffers();
    PortGrassJobReleaseBuffers();
    PortCore2JobsSetWorkerHooks(NULL, NULL);
}

void CheckConcurrentDispatchAndFallback()
{
    // Unavailable worker falls back cleanly without queueing.
    hostWorkerAvail = false;
    PortCore2JobsSetWorkerHooks(TestWake, TestAvail);
    CHECK(!PortCore2JobsAvailable());
    PortWaterFrameBuffers *wb = PortWaterJobAcquireBuffers();
    CHECK(wb != NULL);
    wb->input.numTris = 0; wb->input.numQuads = 0; wb->input.numBlocks = 0;
    PortWaterJobSubmit(wb);
    CHECK(wb->jobHandle == -1);
    CHECK(PortWaterJobTakeAndJoin() == wb);

    // Enable pthread worker and execute water, grass, and shadow jobs concurrently.
    hostWorkerAvail = true;
    __atomic_store_n(&stopWorker, 0, __ATOMIC_RELEASE);
    workerRanCount = 0;
    pthread_t worker;
    CHECK(pthread_create(&worker, NULL, WorkerLoop, NULL) == 0);

    PortWaterBlockIn blk = {-500, -100, -500, -100};
    PortGrassTriIn gtri;
    memset(&gtri, 0, sizeof(gtri));
    gtri.v2[0] = 4.0f; gtri.v3[1] = 4.0f; gtri.center[0] = 1.0f; gtri.center[1] = 1.0f; gtri.sphereRadius = 4.0f;
    gtri.numPlants = 8; gtri.intensity = 200; gtri.baseR = 120; gtri.baseG = 180; gtri.baseB = 80; gtri.baseA = 255;
    gtri.seed = 77.0f; gtri.scaleX = 1.0f; gtri.scaleY = 1.0f;

    PortShadowColVert sv[3] = {{0, 0, 0}, {256, 0, 0}, {0, 256, 0}};
    PortShadowColTri st[1] = {{0, 2, 1, 0, 0x88}};
    PortShadowCandidate sc;
    memset(&sc, 0, sizeof(sc));
    sc.entRight[0] = 1.0f; sc.entForward[1] = 1.0f; sc.entUp[2] = 1.0f;
    sc.verts = sv; sc.tris = st; sc.planes = NULL; sc.numTris = 1;
    PortShadowSpec ss;
    memset(&ss, 0, sizeof(ss));
    ss.posX = 0.5f; ss.posY = 0.5f; ss.posZ = 1.0f;
    ss.forwardX = 2.0f; ss.sideY = 2.0f; ss.shadowDepth = 4.0f; ss.textureScale = 1.0f;
    ss.brightness = 128; ss.shadowType = 1; ss.red = 255; ss.green = 255; ss.blue = 255;
    ss.atlasSlotIndex = -1; ss.numCandidates = 1;

    for (int round = 0; round < 100; round++) {
        PortWaterFrameBuffers *w = PortWaterJobAcquireBuffers();
        memset(&w->input, 0, sizeof(w->input));
        w->input.frustum = MakeWideFrustum();
        w->input.tris = w->tris; w->input.quads = w->quads; w->input.blocks = w->blocks;
        w->blocks[0] = blk; w->input.numBlocks = 1; w->input.alphaMain = 180;
        w->input.camRangeMinX = -24; w->input.camRangeMaxX = 24;
        w->input.camRangeMinY = -24; w->input.camRangeMaxY = 24;
        PortWaterJobSubmit(w);

        PortShadowFrameBuffers *sh = PortShadowJobAcquireBuffers();
        sh->shadows[0] = ss; sh->candidates[0] = sc;
        sh->input.dayNightMult = 1.0f; sh->input.dayScale = 0.01f; sh->input.nightScale = 0.01f;
        sh->input.maskColorDaylight = 0.0f; sh->input.maskColorMaxIndices = 256;
        sh->input.numShadows = 1; sh->input.numCandidates = 1; sh->input.numSections = 0;
        PortShadowJobSubmit(sh);

        PortGrassFrameBuffers *gr = PortGrassJobAcquireBuffers();
        memset(&gr->input, 0, sizeof(gr->input));
        gr->input.frustum = MakeWideFrustum();
        gr->input.tris = gr->tris;
        gr->tris[0] = gtri; gr->tris[0].seed = (float)(round + 1);
        gr->input.numTris = 1; gr->input.farDist = 50.0f; gr->input.fadeLength = 20.0f;
        PortGrassJobSubmit(gr);

        // Give the worker thread a chance to claim jobs as main-thread draw passes do.
        if (round == 0) {
            for (int wait = 0; wait < 20000 && __atomic_load_n(&workerRanCount, __ATOMIC_ACQUIRE) == 0; wait++)
                usleep(50);
        } else if ((round & 1) == 0) {
            sched_yield();
        }

        PortWaterFrameBuffers *wj = PortWaterJobTakeAndJoin();
        PortShadowFrameBuffers *sj = PortShadowJobTakeAndJoin();
        PortGrassFrameBuffers *gj = PortGrassJobTakeAndJoin();
        CHECK(wj && wj->output.numVerts == 4 && wj->output.numIndices == 6);
        CHECK(sj && sj->output.numPolys == 1 && sj->output.numVerts == 3);
        CHECK(gj && gj->output.numTris == 1 && gj->output.numPlants == 8);
        PortCore2JobsEndFrame();
    }

    __atomic_store_n(&stopWorker, 1, __ATOMIC_RELEASE);
    TestWake();
    pthread_join(worker, NULL);
    CHECK(workerRanCount > 0);
    PortWaterJobReleaseBuffers();
    PortGrassJobReleaseBuffers();
    PortShadowJobReleaseBuffers();
    PortCore2JobsSetWorkerHooks(NULL, NULL);
    printf("concurrent rounds=100 workerRuns=%d\n", (int)workerRanCount);
}

}  // namespace

extern "C" void LightEvent_Init(LightEvent *event, ResetType resetType)
{
    event->signaled = 0;
    event->resetType = resetType;
}

extern "C" void LightEvent_Signal(LightEvent *event)
{
    pthread_mutex_lock(&eventMutex);
    event->signaled = 1;
    pthread_cond_broadcast(&eventCond);
    pthread_mutex_unlock(&eventMutex);
}

extern "C" void LightEvent_Wait(LightEvent *event)
{
    pthread_mutex_lock(&eventMutex);
    while (!event->signaled)
        pthread_cond_wait(&eventCond, &eventMutex);
    if (event->resetType == RESET_ONESHOT)
        event->signaled = 0;
    pthread_mutex_unlock(&eventMutex);
}

extern "C" u64 svcGetSystemTick()
{
    return __sync_add_and_fetch(&hostTick, 100ULL);
}

void PortDiagReport(const char *, const char *) {}

int main()
{
    CheckWaterParityAndOverflow();
    CheckGrassParityAndOverflow();
    CheckShadowParityAndOverflow();
    CheckGenerationHandlesAndEndFrameCancel();
    CheckConcurrentDispatchAndFallback();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("core2 jobs 3ds ok\n");
    return 0;
}
