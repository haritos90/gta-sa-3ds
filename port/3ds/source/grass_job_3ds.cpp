#include "grass_job_3ds.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

const int32_t POOL_MAX_TRIS = 512;
const int32_t POOL_MAX_PLANTS = 3072;

PortGrassFrameBuffers gFrame;
bool gPoolTried;
bool gPoolReady;

// Match the port's MSVC-compatible 32-bit LCG (port/linux/platform/crt.c) without global state.
static inline uint32_t RngNext(uint32_t &state)
{
    state = state * 214013u + 2531011u;
    return (state >> 16) & 0x7fffu;
}

static inline float RngUnit(uint32_t &state)
{
    const float num = (int32_t)RngNext(state) / 32767.0f;
    return num;
}

static inline void GenPointInTri(float out[3], const float v1[3], const float v2[3], const float v3[3], float s,
                                 float t)
{
    if (s + t > 1.0f) {
        s = 1.0f - s;
        t = 1.0f - t;
    }
    const float a = 1.0f - s - t;
    out[0] = a * v1[0] + s * v2[0] + t * v3[0];
    out[1] = a * v1[1] + s * v2[1] + t * v3[1];
    out[2] = a * v1[2] + s * v2[2] + t * v3[2];
}

void GrassJobEntry(void *arg)
{
    PortGrassFrameBuffers *buf = (PortGrassFrameBuffers *)arg;
    PortGrassComputePlacements(buf->input, buf->output);
}

}  // namespace

void PortGrassComputePlacements(const PortGrassJobInput &in, PortGrassJobOutput &out)
{
    out.numTris = 0;
    out.numPlants = 0;
    out.overflow = 0;
    if (!in.tris || !out.tris || in.numTris <= 0)
        return;

    const int32_t triCount = in.numTris <= out.maxTris ? in.numTris : out.maxTris;
    if (triCount < in.numTris)
        out.overflow = 1;
    const float farFadeLimit = in.farDist + in.fadeLength;
    const float nearFadeLimit = in.closeDist - 2.0f;

    for (int32_t idx = 0; idx < triCount; idx++) {
        const PortGrassTriIn &src = in.tris[idx];
        PortGrassTriOut &dst = out.tris[idx];
        dst.visible = 0;
        dst.r = 0;
        dst.g = 0;
        dst.b = 0;
        dst.a = 0;
        dst.pad[0] = dst.pad[1] = dst.pad[2] = 0;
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
        uint16_t intensity = src.intensity;
        if ((float)intensity > 255.0f)
            intensity = 255;
        dst.r = (uint8_t)((src.baseR * intensity) >> 8);
        dst.g = (uint8_t)((src.baseG * intensity) >> 8);
        dst.b = (uint8_t)((src.baseB * intensity) >> 8);

        const int32_t count = (int32_t)src.numPlants;
        if (count == 0) {
            dst.firstPlant = out.numPlants;
            continue;
        }
        if (!out.plants || out.numPlants + count > out.maxPlants) {
            out.overflow = 1;
            continue;
        }

        dst.firstPlant = out.numPlants;
        uint32_t rng = (uint32_t)src.seed;
        for (int32_t i = 0; i < count; i++) {
            const float s = RngUnit(rng);
            const float t = RngUnit(rng);
            float pos[3];
            GenPointInTri(pos, src.v1, src.v2, src.v3, s, t);
            const float pdx = pos[0] - in.camPos[0];
            const float pdy = pos[1] - in.camPos[1];
            const float pdz = pos[2] - in.camPos[2];
            const float pDist = sqrtf(pdx * pdx + pdy * pdy + pdz * pdz);
            const float rScaleXY = RngUnit(rng);
            const float rScaleZ = RngUnit(rng);
            const float rBend = RngUnit(rng);

            PortGrassPlantOut &p = out.plants[out.numPlants++];
            p.x = pos[0];
            p.y = pos[1];
            p.z = pos[2];
            p.scaleXY = src.scaleX + src.scaleVarXY * rScaleXY;
            p.scaleZ = src.scaleY + src.scaleVarZ * rScaleZ;
            p.bend = (1.0f + (src.windBendVar * rBend)) * src.windBendScale;
            p.bending = (1.0f + (src.windBendVar * rBend)) * (in.windBending * src.windBendScale);
            p.nearCulled = pDist < nearFadeLimit ? 1 : 0;
            p.pad[0] = p.pad[1] = p.pad[2] = 0;
        }
    }
    out.numTris = triCount;
}

PortGrassFrameBuffers *PortGrassJobAcquireBuffers()
{
    if (gFrame.valid)
        PortGrassJobCancelPending();
    if (!gPoolTried) {
        gPoolTried = true;
        gFrame.tris = (PortGrassTriIn *)malloc((size_t)POOL_MAX_TRIS * sizeof(PortGrassTriIn));
        gFrame.output.tris = (PortGrassTriOut *)malloc((size_t)POOL_MAX_TRIS * sizeof(PortGrassTriOut));
        gFrame.output.plants = (PortGrassPlantOut *)malloc((size_t)POOL_MAX_PLANTS * sizeof(PortGrassPlantOut));
        gPoolReady = gFrame.tris && gFrame.output.tris && gFrame.output.plants;
        if (gPoolReady) {
            gFrame.maxTris = POOL_MAX_TRIS;
            gFrame.output.maxTris = POOL_MAX_TRIS;
            gFrame.output.maxPlants = POOL_MAX_PLANTS;
        } else {
            PortGrassJobReleaseBuffers();
            gPoolTried = true;
        }
    }
    if (!gPoolReady)
        return NULL;
    gFrame.jobHandle = -1;
    gFrame.valid = false;
    gFrame.input.tris = gFrame.tris;
    gFrame.input.numTris = 0;
    return &gFrame;
}

void PortGrassJobReleaseBuffers()
{
    PortGrassJobCancelPending();
    free(gFrame.tris);
    free(gFrame.output.tris);
    free(gFrame.output.plants);
    memset(&gFrame, 0, sizeof(gFrame));
    gFrame.jobHandle = -1;
    gPoolTried = false;
    gPoolReady = false;
}

void PortGrassJobSubmit(PortGrassFrameBuffers *buf)
{
    if (!buf)
        return;
    buf->valid = true;
    buf->jobHandle = PortCore2JobsSubmit(PORT_CORE2_JOB_GRASS, GrassJobEntry, buf);
    if (buf->jobHandle < 0)
        PortGrassComputePlacements(buf->input, buf->output);
}

PortGrassFrameBuffers *PortGrassJobTakeAndJoin()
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

void PortGrassJobCancelPending()
{
    if (!gFrame.valid)
        return;
    if (gFrame.jobHandle >= 0) {
        PortCore2JobsCancelOrJoin(gFrame.jobHandle);
        gFrame.jobHandle = -1;
    }
    gFrame.valid = false;
}
