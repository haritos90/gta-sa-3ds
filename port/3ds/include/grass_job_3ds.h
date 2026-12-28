#ifndef GTASA_3DS_GRASS_JOB_H
#define GTASA_3DS_GRASS_JOB_H

#include <stdint.h>
#include "core2_jobs_3ds.h"

struct PortGrassTriIn {
    float v1[3];
    float v2[3];
    float v3[3];
    float center[3];
    float sphereRadius;
    uint16_t modelId;
    uint16_t numPlants;
    int16_t keptSlot;
    uint8_t slot;
    uint8_t intensity;
    uint8_t intensityVar;
    uint8_t baseR;
    uint8_t baseG;
    uint8_t baseB;
    uint8_t baseA;
    float scaleX;
    float scaleY;
    float seed;
    float scaleVarXY;
    float scaleVarZ;
    float windBendScale;
    float windBendVar;
    void *texturePtr;
    void *atomicPtr;
};

struct PortGrassPlantOut {
    float x;
    float y;
    float z;
    float scaleXY;
    float scaleZ;
    float bend;
    float bending;
    uint8_t nearCulled;
    uint8_t pad[3];
};

struct PortGrassTriOut {
    uint8_t visible;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
    uint8_t pad[3];
    // Negative when placement buffer filled up and this triangle should run inline on main thread.
    int32_t firstPlant;
};

struct PortGrassJobInput {
    PortCore2Frustum frustum;
    float camPos[3];
    float closeDist;
    float farDist;
    float fadeLength;
    float windBending;
    const PortGrassTriIn *tris;
    int32_t numTris;
};

struct PortGrassJobOutput {
    PortGrassTriOut *tris;
    int32_t maxTris;
    int32_t numTris;
    PortGrassPlantOut *plants;
    int32_t maxPlants;
    int32_t numPlants;
    uint8_t overflow;
};

// Pure deterministic grass culling, fade color, and per-plant placement matching CGrassRenderer.
void PortGrassComputePlacements(const PortGrassJobInput &in, PortGrassJobOutput &out);

// Runtime single-slot frame job state managed by CPlantMgr.
struct PortGrassFrameBuffers {
    PortGrassJobInput input;
    PortGrassJobOutput output;
    PortGrassTriIn *tris;
    int32_t maxTris;
    int jobHandle;
    bool valid;
};

PortGrassFrameBuffers *PortGrassJobAcquireBuffers();
void PortGrassJobReleaseBuffers();
void PortGrassJobSubmit(PortGrassFrameBuffers *buf);
PortGrassFrameBuffers *PortGrassJobTakeAndJoin();
void PortGrassJobCancelPending();

#endif
