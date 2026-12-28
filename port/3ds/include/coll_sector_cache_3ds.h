#ifndef GTASA_3DS_COLL_SECTOR_CACHE_H
#define GTASA_3DS_COLL_SECTOR_CACHE_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Per-sector contiguous array of collidable static building world AABBs.
// Replaces linked-list pointer chasing and bound-sphere cache lookups.

static const uint32_t PORT_COLL_BLDG_MAY_BE_EMPTY = 1u;

struct PortCollBuildingEntry {
    void *entity;
    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
    uint32_t flags;
};

struct PortCollSectorSlot {
    uint16_t offset;
    uint16_t count;
};

static const uint16_t PORT_COLL_SLOT_INVALID = 0xFFFFu;
static const uint16_t PORT_COLL_SLOT_EMPTY = 0xFFFEu;
static const int PORT_COLL_SECTOR_EPOCH_BUCKETS = 256;

template <int SectorCount, int MaxSlots, int EntryCap>
struct PortCollSectorArena {
    uint16_t sectorToSlot[SectorCount];
    PortCollSectorSlot slots[MaxSlots];
    PortCollBuildingEntry entries[EntryCap];
    uint32_t resetEpoch;
    uint16_t sectorEpoch[PORT_COLL_SECTOR_EPOCH_BUCKETS];
    uint16_t slotCount;
    uint16_t entryCount;
    bool initialized;

    void Reset()
    {
        memset(sectorToSlot, 0xFF, sizeof(sectorToSlot));
        slotCount = 0;
        entryCount = 0;
        resetEpoch++;
        if (resetEpoch == 0)
            resetEpoch = 1;
        initialized = true;
    }

    void EnsureInit()
    {
        if (!initialized)
            Reset();
    }

    uint16_t SectorEpoch(int sectorIndex) const
    {
        return sectorEpoch[sectorIndex & (PORT_COLL_SECTOR_EPOCH_BUCKETS - 1)];
    }

    void Invalidate(int sectorIndex)
    {
        if (initialized && sectorIndex >= 0 && sectorIndex < SectorCount) {
            sectorToSlot[sectorIndex] = PORT_COLL_SLOT_INVALID;
            uint16_t &bucket = sectorEpoch[sectorIndex & (PORT_COLL_SECTOR_EPOCH_BUCKETS - 1)];
            bucket++;
            if (bucket == 0)
                bucket = 1;
        }
    }

    bool Lookup(int sectorIndex, const PortCollBuildingEntry *&outEntries, uint16_t &outCount) const
    {
        if (!initialized || sectorIndex < 0 || sectorIndex >= SectorCount)
            return false;
        const uint16_t slot = sectorToSlot[sectorIndex];
        if (slot == PORT_COLL_SLOT_INVALID)
            return false;
        if (slot == PORT_COLL_SLOT_EMPTY) {
            outEntries = NULL;
            outCount = 0;
            return true;
        }
        outEntries = &entries[slots[slot].offset];
        outCount = slots[slot].count;
        return true;
    }

    // Reserves contiguous storage for one sector, resetting the arena on overflow.
    PortCollBuildingEntry *BeginFill(int sectorIndex, uint16_t needed)
    {
        EnsureInit();
        if (sectorIndex < 0 || sectorIndex >= SectorCount)
            return NULL;
        if (needed == 0) {
            sectorToSlot[sectorIndex] = PORT_COLL_SLOT_EMPTY;
            return NULL;
        }
        if ((int)needed > EntryCap)
            return NULL;
        if ((int)slotCount >= MaxSlots || (int)entryCount + (int)needed > EntryCap)
            Reset();
        const uint16_t slot = slotCount++;
        const uint16_t offset = entryCount;
        entryCount = (uint16_t)(entryCount + needed);
        slots[slot].offset = offset;
        slots[slot].count = needed;
        sectorToSlot[sectorIndex] = slot;
        return &entries[offset];
    }
};

static inline bool PortCollAabbIntersectsSphere(const PortCollBuildingEntry &e, float cx, float cy, float cz,
                                                float radius)
{
    if (cx + radius < e.minX || cx - radius > e.maxX)
        return false;
    if (cy + radius < e.minY || cy - radius > e.maxY)
        return false;
    if (cz + radius < e.minZ || cz - radius > e.maxZ)
        return false;
    return true;
}

static inline bool PortCollAabbIntersectsSphereZ(const PortCollBuildingEntry &e, float cx, float cy, float cz,
                                                 float radiusXY, float radiusZ)
{
    if (cx + radiusXY < e.minX || cx - radiusXY > e.maxX)
        return false;
    if (cy + radiusXY < e.minY || cy - radiusXY > e.maxY)
        return false;
    if (cz + radiusZ < e.minZ || cz - radiusZ > e.maxZ)
        return false;
    return true;
}

static inline bool PortCollAabbIntersectsBox(const PortCollBuildingEntry &e, float minX, float maxX, float minY,
                                             float maxY, float minZ, float maxZ)
{
    if (maxX < e.minX || minX > e.maxX)
        return false;
    if (maxY < e.minY || minY > e.maxY)
        return false;
    if (maxZ < e.minZ || minZ > e.maxZ)
        return false;
    return true;
}

// Compute conservative sphere enclosing a moving object over one substepped frame.
// Returns false when angular speed exceeds the linearised bound threshold.
static inline bool PortComputeSweptSphere(float c0x, float c0y, float c0z, float r0, float moveDx, float moveDy,
                                          float moveDz, bool isDoor, float wx, float wy, float wz, float boundOffX,
                                          float boundOffY, float boundOffZ, float comX, float comY, float comZ,
                                          bool hasComPivot, float &outCx, float &outCy, float &outCz, float &outR)
{
    const float wSqr = wx * wx + wy * wy + wz * wz;
    if (wSqr > 0.25f)
        return false;
    float moveLen = 0.0f;
    if (isDoor) {
        moveDx = 0.0f;
        moveDy = 0.0f;
        moveDz = 0.0f;
    } else {
        const float mSqr = moveDx * moveDx + moveDy * moveDy + moveDz * moveDz;
        if (mSqr > 0.0f)
            moveLen = sqrtf(mSqr);
    }
    float rotArc = 1.0e-3f;
    if (wSqr > 0.0f) {
        const float wLen = sqrtf(wSqr);
        const float ox = hasComPivot ? (boundOffX - comX) : boundOffX;
        const float oy = hasComPivot ? (boundOffY - comY) : boundOffY;
        const float oz = hasComPivot ? (boundOffZ - comZ) : boundOffZ;
        const float offSqr = ox * ox + oy * oy + oz * oz;
        const float offMag = (offSqr > 0.0f) ? sqrtf(offSqr) : 0.0f;
        float comExtra = 0.0f;
        if (hasComPivot) {
            const float comSqr = comX * comX + comY * comY + comZ * comZ;
            if (comSqr > 0.0f)
                comExtra = wSqr * sqrtf(comSqr);
        }
        // Cover Euler rotation step, post-step reorthogonalisation, and column stretch.
        rotArc = (wLen + 0.5f * wSqr) * offMag + comExtra + 0.5f * wSqr * r0 + 1.0e-3f;
    }
    outCx = c0x + 0.5f * moveDx;
    outCy = c0y + 0.5f * moveDy;
    outCz = c0z + 0.5f * moveDz;
    outR = r0 + 0.5f * moveLen + rotArc;
    return true;
}

// Compute analytical 2D world bounding rectangle for an oriented matrix transform.
static inline void PortComputeBoundRect2DMat(float xx, float xy, float xz, float tx, float yx, float yy, float yz,
                                             float ty, float minX, float minY, float minZ, float maxX, float maxY,
                                             float maxZ, float pad, float &outLeft, float &outBottom, float &outRight,
                                             float &outTop)
{
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float cz = 0.5f * (minZ + maxZ);
    const float ex = 0.5f * (maxX - minX);
    const float ey = 0.5f * (maxY - minY);
    const float ez = 0.5f * (maxZ - minZ);
    const float wx = xx * cx + xy * cy + xz * cz + tx;
    const float wy = yx * cx + yy * cy + yz * cz + ty;
    const float hx = fabsf(xx) * ex + fabsf(xy) * ey + fabsf(xz) * ez + pad;
    const float hy = fabsf(yx) * ex + fabsf(yy) * ey + fabsf(yz) * ez + pad;
    outLeft = wx - hx;
    outRight = wx + hx;
    outBottom = wy - hy;
    outTop = wy + hy;
}

// Compute analytical 2D world bounding rectangle for a heading-only transform.
static inline void PortComputeBoundRect2DSimple(float posX, float posY, float cosH, float sinH, bool zeroHeading,
                                                float minX, float minY, float maxX, float maxY, float pad,
                                                float &outLeft, float &outBottom, float &outRight, float &outTop)
{
    const float cx = 0.5f * (minX + maxX);
    const float cy = 0.5f * (minY + maxY);
    const float ex = 0.5f * (maxX - minX);
    const float ey = 0.5f * (maxY - minY);
    float wx, wy, hx, hy;
    if (zeroHeading) {
        wx = cx + posX;
        wy = cy + posY;
        hx = ex + pad;
        hy = ey + pad;
    } else {
        const float ac = fabsf(cosH);
        const float as = fabsf(sinH);
        wx = cosH * cx - sinH * cy + posX;
        wy = sinH * cx + cosH * cy + posY;
        hx = ac * ex + as * ey + pad;
        hy = as * ex + ac * ey + pad;
    }
    outLeft = wx - hx;
    outRight = wx + hx;
    outBottom = wy - hy;
    outTop = wy + hy;
}

#endif
