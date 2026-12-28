#ifndef GTASA_3DS_WATER_JOB_H
#define GTASA_3DS_WATER_JOB_H

#include <stdint.h>
#include "core2_jobs_3ds.h"

struct PortWaterRenPar {
    float z;
    float bigWaves;
    float smallWaves;
    int8_t flowX;
    int8_t flowY;
};

struct PortWaterTriIn {
    int32_t x1, y1;
    PortWaterRenPar p1;
    int32_t x2, y2;
    PortWaterRenPar p2;
    int32_t x3, y3;
    PortWaterRenPar p3;
};

struct PortWaterQuadIn {
    int32_t minX, maxX, y1, y2;
    PortWaterRenPar p1, p2, p3, p4;
    int32_t quadIndex;
};

struct PortWaterBlockIn {
    int32_t minX, maxX, y1, y2;
};

struct PortWaterColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};

struct PortWaterVertex {
    float x;
    float y;
    float z;
    float u;
    float v;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};

struct PortWaterBatch {
    uint16_t firstVert;
    uint16_t numVerts;
    uint16_t firstIndex;
    uint16_t numIndices;
};

struct PortWaterFogRect {
    int32_t minX;
    int32_t minY;
    int32_t maxX;
    int32_t maxY;
};

const int PORT_WATER_BATCH_VERT_LIMIT = 2048;
const int PORT_WATER_BATCH_INDEX_LIMIT = 4096;

struct PortWaterJobInput {
    PortCore2Frustum frustum;
    float camPosX;
    float camPosY;
    int32_t camRangeMinX;
    int32_t camRangeMaxX;
    int32_t camRangeMinY;
    int32_t camRangeMaxY;
    int32_t detailedWaterDist;
    uint32_t timeMs;
    uint32_t waterTimeOffset;
    float wavyness;
    float sunGlare;
    float shadingOffset;
    float shadingScale;
    float multX[8];
    float multY[8];
    float sinTable[256];
    float textureShiftU;
    float textureShiftV;
    PortWaterColor waterColor;
    PortWaterColor waterColorDebug;
    uint8_t alphaMain;
    uint8_t waterAlphaRaw;
    uint8_t splitBigPolys;
    uint8_t viewPolys;
    const PortWaterTriIn *tris;
    int32_t numTris;
    const PortWaterQuadIn *quads;
    int32_t numQuads;
    const PortWaterBlockIn *blocks;
    int32_t numBlocks;
};

struct PortWaterJobOutput {
    PortWaterVertex *verts;
    int32_t maxVerts;
    int32_t numVerts;
    uint16_t *indices;
    int32_t maxIndices;
    int32_t numIndices;
    PortWaterBatch *batches;
    int32_t maxBatches;
    int32_t numBatches;
    PortWaterFogRect *fogRects;
    int32_t maxFogRects;
    int32_t numFogRects;
    uint8_t overflow;
};

// Build water triangles, quads, ocean blocks, and fog volumes into caller-owned buffers.
void PortWaterBuildMesh(const PortWaterJobInput &in, PortWaterJobOutput &out);

// Runtime single-slot frame job state managed by CWaterLevel.
struct PortWaterFrameBuffers {
    PortWaterJobInput input;
    PortWaterJobOutput output;
    PortWaterTriIn *tris;
    int32_t maxTris;
    PortWaterQuadIn *quads;
    int32_t maxQuads;
    PortWaterBlockIn *blocks;
    int32_t maxBlocks;
    // Saved shifts and colors committed on the main thread when RenderWater executes.
    float currentShiftU;
    float currentShiftV;
    float currentShiftSecondU;
    float currentShiftSecondV;
    float textureShiftU;
    float textureShiftV;
    float textureShiftSecondU;
    float textureShiftSecondV;
    PortWaterColor waterColor;
    PortWaterColor waterColorDebug;
    uint8_t alphaMain;
    uint32_t sparkleColor;
    int jobHandle;
    bool valid;
};

PortWaterFrameBuffers *PortWaterJobAcquireBuffers();
void PortWaterJobReleaseBuffers();
void PortWaterJobSubmit(PortWaterFrameBuffers *buf);
PortWaterFrameBuffers *PortWaterJobTakeAndJoin();
void PortWaterJobCancelPending();

#endif
