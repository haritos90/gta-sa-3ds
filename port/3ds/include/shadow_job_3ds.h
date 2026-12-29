#ifndef GTASA_3DS_SHADOW_JOB_H
#define GTASA_3DS_SHADOW_JOB_H

#include <stdint.h>
#include "core2_jobs_3ds.h"

struct PortShadowColVert {
    int16_t x;
    int16_t y;
    int16_t z;
};

struct PortShadowColTri {
    uint16_t idx1;
    uint16_t idx2;
    uint16_t idx3;
    uint8_t surfaceType;
    uint8_t lighting;
};

struct PortShadowColPlane {
    int16_t nx;
    int16_t ny;
    int16_t nz;
    int16_t offset;
    uint8_t principalAxis;
    uint8_t portFits;
};

struct PortShadowSection {
    float minX;
    float minY;
    float minZ;
    float maxX;
    float maxY;
    float maxZ;
    int16_t startIndex;
    int16_t endIndex;
};

struct PortShadowCandidate {
    float entRight[3];
    float entForward[3];
    float entUp[3];
    float entPos[3];
    uint8_t hasFullMat;
    uint8_t useSections;
    uint16_t numSections;
    int32_t firstSection;
    const PortShadowColVert *verts;
    const PortShadowColTri *tris;
    // Unused; worker computes triangle normals directly from decompressed vertices.
    const PortShadowColPlane *planes;
    int32_t numTris;
};

struct PortShadowSpec {
    float posX;
    float posY;
    float posZ;
    float forwardX;
    float forwardY;
    float sideX;
    float sideY;
    float shadowDepth;
    float textureScale;
    int16_t brightness;
    uint8_t shadowType;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t isMaskColor;
    uint8_t uniformShade;
    int8_t atlasSlotIndex;
    uint8_t pad;
    float uvMinU;
    float uvMinV;
    float uvMaxU;
    float uvMaxV;
    int32_t firstCandidate;
    int32_t numCandidates;
    uint8_t storedIndex;
    uint8_t pad2[3];
};

struct PortShadowVertex {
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

struct PortShadowPoly {
    uint16_t firstVert;
    uint8_t numVerts;
    uint8_t pad;
};

struct PortShadowResult {
    int32_t firstPoly;
    int32_t numPolys;
    uint8_t overflow;
};

struct PortShadowJobInput {
    float dayNightMult;
    float dayScale;
    float nightScale;
    float maskColorDaylight;
    int32_t maskColorMaxIndices;
    const PortShadowSpec *shadows;
    int32_t numShadows;
    const PortShadowCandidate *candidates;
    int32_t numCandidates;
    const PortShadowSection *sections;
    int32_t numSections;
};

struct PortShadowJobOutput {
    PortShadowResult *results;
    int32_t maxResults;
    int32_t numResults;
    PortShadowPoly *polys;
    int32_t maxPolys;
    int32_t numPolys;
    PortShadowVertex *verts;
    int32_t maxVerts;
    int32_t numVerts;
    uint8_t overflow;
};

// Pure thread-safe shadow polygon cutting mirroring CShadows::CastShadowEntityXY.
void PortShadowCutBatch(const PortShadowJobInput &in, PortShadowJobOutput &out);

struct PortShadowGroup {
    uint8_t shadowType;
    uint8_t pad[3];
    void *texturePtr;
    int32_t firstShadow;
    int32_t numShadows;
    // First and last stored shadow indices matched against the main-thread loop.
    uint8_t firstStoredIndex;
    uint8_t lastStoredIndex;
    uint8_t pad2[2];
};

const int PORT_SHADOW_MAX_GROUPS = 48;
const int PORT_SHADOW_MAX_STORED = 48;

struct PortShadowFrameBuffers {
    PortShadowJobInput input;
    PortShadowJobOutput output;
    PortShadowSpec *shadows;
    int32_t maxShadows;
    PortShadowCandidate *candidates;
    int32_t maxCandidates;
    PortShadowSection *sections;
    int32_t maxSections;
    PortShadowGroup groups[PORT_SHADOW_MAX_GROUPS];
    int32_t numGroups;
    // Stored indices flagged skipped by stereo/frustum culling before cutting.
    uint8_t culled[PORT_SHADOW_MAX_STORED];
    uint8_t overflowedShadow[PORT_SHADOW_MAX_STORED];
    int jobHandle;
    bool valid;
};

PortShadowFrameBuffers *PortShadowJobAcquireBuffers();
void PortShadowJobReleaseBuffers();
void PortShadowJobSubmit(PortShadowFrameBuffers *buf);
PortShadowFrameBuffers *PortShadowJobTakeAndJoin();
void PortShadowJobCancelPending();

#endif
