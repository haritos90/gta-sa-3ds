#ifndef GTASA_3DS_COLL_SECTOR_CACHE_H
#define GTASA_3DS_COLL_SECTOR_CACHE_H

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

template <int SectorCount, int MaxSlots, int EntryCap>
struct PortCollSectorArena {
    uint16_t sectorToSlot[SectorCount];
    PortCollSectorSlot slots[MaxSlots];
    PortCollBuildingEntry entries[EntryCap];
    uint32_t epoch;
    uint16_t slotCount;
    uint16_t entryCount;
    bool initialized;

    void Reset()
    {
        memset(sectorToSlot, 0xFF, sizeof(sectorToSlot));
        slotCount = 0;
        entryCount = 0;
        epoch++;
        if (epoch == 0)
            epoch = 1;
        initialized = true;
    }

    void EnsureInit()
    {
        if (!initialized)
            Reset();
    }

    void Invalidate(int sectorIndex)
    {
        if (initialized && sectorIndex >= 0 && sectorIndex < SectorCount) {
            sectorToSlot[sectorIndex] = PORT_COLL_SLOT_INVALID;
            epoch++;
            if (epoch == 0)
                epoch = 1;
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

#endif
