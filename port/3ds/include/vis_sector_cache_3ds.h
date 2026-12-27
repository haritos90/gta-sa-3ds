#ifndef GTASA_3DS_VIS_SECTOR_CACHE_H
#define GTASA_3DS_VIS_SECTOR_CACHE_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Per-sector hot/cold static visibility caches for buildings, dummies, and LODs.
// Hot screening fields pack into one 32-byte cache line to avoid cold metadata reads.

static const uint16_t PORT_VIS_FLAG_TUNNEL = 1u << 0;
static const uint16_t PORT_VIS_FLAG_TUNNEL_TRANS = 1u << 1;
static const uint16_t PORT_VIS_FLAG_BIG_BUILDING = 1u << 2;
static const uint16_t PORT_VIS_FLAG_HAS_LOD = 1u << 3;
static const uint16_t PORT_VIS_FLAG_MULTI_LOD_PARENT = 1u << 4;
static const uint16_t PORT_VIS_FLAG_HAS_LOD_CHILDREN = 1u << 5;
static const uint16_t PORT_VIS_FLAG_TIME_MODEL = 1u << 6;
static const uint16_t PORT_VIS_FLAG_SPECIAL = 1u << 7;
static const uint16_t PORT_VIS_FLAG_PRERENDER_FX = 1u << 8;
static const uint16_t PORT_VIS_FLAG_PROC_OBJECT = 1u << 9;
static const uint16_t PORT_VIS_FLAG_SINGLE_SECTOR = 1u << 10;
static const uint16_t PORT_VIS_FLAG_TIME_SIMPLE = 1u << 11;

static const uint8_t PORT_VIS_AREA_ALL = 13;

// One 32-byte ARM11 cache line holding distance and frustum screening coordinates.
struct PortVisHot {
    float lodX;
    float lodY;
    float lodZ;
    float baseLodDist;
    float cx;
    float cy;
    float cz;
    float r;
} __attribute__((aligned(32)));

// Cold per-entry pointers and packed visibility flags, area code, and time window.
struct PortVisMeta {
    void *entity;
    void *modelInfo;
    void *lod;
    uint32_t packed;

    static inline uint32_t Pack(uint16_t flags, uint8_t areaCode, uint8_t timeOn, uint8_t timeOff)
    {
        return ((uint32_t)(flags & 0x0FFFu)) | ((uint32_t)areaCode << 12) | ((uint32_t)(timeOn & 0x3Fu) << 20) |
               ((uint32_t)(timeOff & 0x3Fu) << 26);
    }

    inline uint16_t Flags() const { return (uint16_t)(packed & 0x0FFFu); }
    inline uint8_t AreaCode() const { return (uint8_t)((packed >> 12) & 0xFFu); }
    inline uint8_t TimeOn() const { return (uint8_t)((packed >> 20) & 0x3Fu); }
    inline uint8_t TimeOff() const { return (uint8_t)((packed >> 26) & 0x3Fu); }
};

typedef char PortVisHotSizeCheck[sizeof(PortVisHot) == 32 ? 1 : -1] __attribute__((unused));

struct PortVisSectorSlot {
    uint16_t offset;
    uint16_t count;
    uint16_t normalCount;
    uint16_t pad;
    float cx;
    float cy;
    float cz;
    float r;
    float lodR;
    float maxLodDist;
};

struct PortVisHashBucket {
    uint16_t key;
    uint16_t slot;
};

static const uint16_t PORT_VIS_HASH_FREE = 0xFFFFu;
static const uint16_t PORT_VIS_SLOT_INVALID = 0xFFFFu;
static const uint16_t PORT_VIS_SLOT_EMPTY = 0xFFFEu;

// Computes a bounding sphere and max LOD distance over the normal partition [0..normalCount).
static inline void PortVisComputeNormalBounds(PortVisSectorSlot &slot, const PortVisHot *hot)
{
    const uint16_t n = slot.normalCount;
    if (n == 0) {
        slot.cx = 0.0f;
        slot.cy = 0.0f;
        slot.cz = 0.0f;
        slot.r = 0.0f;
        slot.lodR = 0.0f;
        slot.maxLodDist = 0.0f;
        return;
    }

    float minX = hot[0].cx, maxX = hot[0].cx;
    float minY = hot[0].cy, maxY = hot[0].cy;
    float minZ = hot[0].cz, maxZ = hot[0].cz;
    float maxLod = hot[0].baseLodDist;
    for (uint16_t i = 1; i < n; i++) {
        if (hot[i].cx < minX)
            minX = hot[i].cx;
        if (hot[i].cx > maxX)
            maxX = hot[i].cx;
        if (hot[i].cy < minY)
            minY = hot[i].cy;
        if (hot[i].cy > maxY)
            maxY = hot[i].cy;
        if (hot[i].cz < minZ)
            minZ = hot[i].cz;
        if (hot[i].cz > maxZ)
            maxZ = hot[i].cz;
        if (hot[i].baseLodDist > maxLod)
            maxLod = hot[i].baseLodDist;
    }

    const float cx = (minX + maxX) * 0.5f;
    const float cy = (minY + maxY) * 0.5f;
    const float cz = (minZ + maxZ) * 0.5f;
    float maxR = 0.0f;
    float maxLodR = 0.0f;
    for (uint16_t i = 0; i < n; i++) {
        const float dx = hot[i].cx - cx;
        const float dy = hot[i].cy - cy;
        const float dz = hot[i].cz - cz;
        const float reach = sqrtf(dx * dx + dy * dy + dz * dz) + hot[i].r;
        if (reach > maxR)
            maxR = reach;

        const float ldx = hot[i].lodX - cx;
        const float ldy = hot[i].lodY - cy;
        const float ldz = hot[i].lodZ - cz;
        const float lodDistSq = ldx * ldx + ldy * ldy + ldz * ldz;
        if (lodDistSq > maxLodR)
            maxLodR = lodDistSq;
    }

    slot.cx = cx;
    slot.cy = cy;
    slot.cz = cz;
    slot.r = maxR + 1e-3f;
    slot.lodR = sqrtf(maxLodR) + 1e-3f;
    slot.maxLodDist = maxLod;
}

template <int SectorCount, int HashCap, int MaxSlots, int EntryCap>
struct PortVisSectorArena {
    PortVisHashBucket hash[HashCap];
    PortVisSectorSlot slots[MaxSlots];
    PortVisHot hot[EntryCap];
    PortVisMeta meta[EntryCap];
    uint8_t origIdx[EntryCap];
    uint16_t slotCount;
    uint16_t entryCount;
    uint16_t usedBuckets;
    bool initialized;

    typedef char HashPow2Check[(HashCap > 0 && (HashCap & (HashCap - 1)) == 0) ? 1 : -1] __attribute__((unused));

    static inline unsigned HashIndex(int sectorIndex)
    {
        return (unsigned)(((unsigned)sectorIndex * 2654435761u) >> 16) & (unsigned)(HashCap - 1);
    }

    void Reset()
    {
        memset(hash, 0xFF, sizeof(hash));
        slotCount = 0;
        entryCount = 0;
        usedBuckets = 0;
        initialized = true;
    }

    void EnsureInit()
    {
        if (!initialized)
            Reset();
    }

    void InsertHash(int sectorIndex, uint16_t slot)
    {
        const uint16_t k = (uint16_t)sectorIndex;
        unsigned pos = HashIndex(sectorIndex);
        for (unsigned step = 0; step < (unsigned)HashCap; step++) {
            if (hash[pos].key == k) {
                hash[pos].slot = slot;
                return;
            }
            if (hash[pos].key == PORT_VIS_HASH_FREE) {
                hash[pos].key = k;
                hash[pos].slot = slot;
                usedBuckets++;
                return;
            }
            pos = (pos + 1u) & (unsigned)(HashCap - 1);
        }
    }

    // Removes one sector using backward-shift deletion so lookup chains stay tombstone-free.
    void Invalidate(int sectorIndex)
    {
        if (!initialized || sectorIndex < 0 || sectorIndex >= SectorCount)
            return;
        const uint16_t k = (uint16_t)sectorIndex;
        unsigned pos = HashIndex(sectorIndex);
        for (unsigned step = 0; step < (unsigned)HashCap; step++) {
            if (hash[pos].key == PORT_VIS_HASH_FREE)
                return;
            if (hash[pos].key == k) {
                unsigned hole = pos;
                unsigned cur = (pos + 1u) & (unsigned)(HashCap - 1);
                while (hash[cur].key != PORT_VIS_HASH_FREE) {
                    const unsigned ideal = HashIndex(hash[cur].key);
                    const unsigned distCur = (cur - ideal) & (unsigned)(HashCap - 1);
                    const unsigned distHole = (hole - ideal) & (unsigned)(HashCap - 1);
                    if (distHole < distCur) {
                        hash[hole] = hash[cur];
                        hole = cur;
                    }
                    cur = (cur + 1u) & (unsigned)(HashCap - 1);
                }
                hash[hole].key = PORT_VIS_HASH_FREE;
                hash[hole].slot = PORT_VIS_SLOT_INVALID;
                if (usedBuckets > 0)
                    usedBuckets--;
                return;
            }
            pos = (pos + 1u) & (unsigned)(HashCap - 1);
        }
    }

    bool Lookup(int sectorIndex, const PortVisSectorSlot *&outSlot, const PortVisHot *&outHot,
                const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx) const
    {
        if (!initialized || sectorIndex < 0 || sectorIndex >= SectorCount)
            return false;
        const uint16_t k = (uint16_t)sectorIndex;
        unsigned pos = HashIndex(sectorIndex);
        for (unsigned step = 0; step < (unsigned)HashCap; step++) {
            const uint16_t key = hash[pos].key;
            if (key == PORT_VIS_HASH_FREE)
                return false;
            if (key == k) {
                const uint16_t slot = hash[pos].slot;
                if (slot == PORT_VIS_SLOT_EMPTY) {
                    outSlot = NULL;
                    outHot = NULL;
                    outMeta = NULL;
                    outOrigIdx = NULL;
                    return true;
                }
                outSlot = &slots[slot];
                outHot = &hot[slots[slot].offset];
                outMeta = &meta[slots[slot].offset];
                outOrigIdx = &origIdx[slots[slot].offset];
                return true;
            }
            pos = (pos + 1u) & (unsigned)(HashCap - 1);
        }
        return false;
    }

    // Reserves contiguous hot and cold storage for one sector, resetting on arena or hash overflow.
    bool BeginFill(int sectorIndex, uint16_t needed, uint16_t &outSlotIndex, PortVisHot *&outHot, PortVisMeta *&outMeta,
                   uint8_t *&outOrigIdx)
    {
        EnsureInit();
        outSlotIndex = PORT_VIS_SLOT_INVALID;
        outHot = NULL;
        outMeta = NULL;
        outOrigIdx = NULL;
        if (sectorIndex < 0 || sectorIndex >= SectorCount)
            return false;
        if ((int)usedBuckets >= (HashCap * 3) / 4)
            Reset();
        if (needed == 0) {
            InsertHash(sectorIndex, PORT_VIS_SLOT_EMPTY);
            return true;
        }
        if ((int)needed > EntryCap)
            return false;
        if ((int)slotCount >= MaxSlots || (int)entryCount + (int)needed > EntryCap)
            Reset();
        const uint16_t slot = slotCount++;
        const uint16_t offset = entryCount;
        entryCount = (uint16_t)(entryCount + needed);
        slots[slot].offset = offset;
        slots[slot].count = needed;
        slots[slot].normalCount = 0;
        slots[slot].pad = 0;
        InsertHash(sectorIndex, slot);
        outSlotIndex = slot;
        outHot = &hot[offset];
        outMeta = &meta[offset];
        outOrigIdx = &origIdx[offset];
        return true;
    }

    void CommitFill(uint16_t slotIndex, uint16_t normalCount)
    {
        if (slotIndex >= slotCount)
            return;
        PortVisSectorSlot &slot = slots[slotIndex];
        slot.normalCount = normalCount;
        PortVisComputeNormalBounds(slot, &hot[slot.offset]);
    }
};

// L1-resident direct-mapped exact-pointer dedup table for multi-sector entities.
struct PortVisSeenSet {
    static const unsigned SIZE = 256;
    const void *entries[SIZE];

    static inline unsigned SlotIndex(const void *entity)
    {
        unsigned long addr = (unsigned long)entity;
        return (unsigned)(((addr >> 3) * 2654435761u) >> 24) & (SIZE - 1);
    }

    inline void Clear() { memset(entries, 0, sizeof(entries)); }

    inline bool Contains(const void *entity) const { return entries[SlotIndex(entity)] == entity; }

    inline void Insert(const void *entity) { entries[SlotIndex(entity)] = entity; }
};

// Tracks active parent LODs in a 128-byte bloom plus 128-byte LOD-sector mask without saturation.
struct PortLodRenderedBloom {
    static const unsigned WORDS = 32;
    static const unsigned MAX_ACTIVE = 128;

    struct ActiveLod {
        const void *lod;
        uint8_t minX;
        uint8_t maxX;
        uint8_t minY;
        uint8_t maxY;
    };

    uint32_t bits[WORDS];
    uint32_t sectorBits[WORDS];
    ActiveLod active[MAX_ACTIVE];
    int activeCount;
    int trackedCount;
    bool overflowed;

    static inline unsigned BitIndex(const void *lod)
    {
        unsigned long addr = (unsigned long)lod;
        return (unsigned)(((addr >> 3) * 2654435761u) >> 22) & (WORDS * 32 - 1);
    }

    void Clear()
    {
        memset(bits, 0, sizeof(bits));
        memset(sectorBits, 0, sizeof(sectorBits));
        activeCount = 0;
        trackedCount = 0;
        overflowed = false;
    }

    inline void MarkSectorRange(int minX, int maxX, int minY, int maxY)
    {
        if (minX < 0)
            minX = 0;
        if (minY < 0)
            minY = 0;
        if (maxX >= 30)
            maxX = 29;
        if (maxY >= 30)
            maxY = 29;
        for (int y = minY; y <= maxY; y++) {
            for (int x = minX; x <= maxX; x++) {
                const unsigned idx = (unsigned)(y * 30 + x);
                sectorBits[idx >> 5] |= (1u << (idx & 31));
            }
        }
    }

    void OnAdd(const void *lod, int oldRendered, int newRendered, int minX = 0, int maxX = 29, int minY = 0,
               int maxY = 29)
    {
        if (oldRendered <= 0 && newRendered > 0) {
            activeCount++;
            const unsigned bit = BitIndex(lod);
            bits[bit >> 5] |= (1u << (bit & 31));
            if (minX < 0)
                minX = 0;
            if (minY < 0)
                minY = 0;
            if (maxX >= 30)
                maxX = 29;
            if (maxY >= 30)
                maxY = 29;
            MarkSectorRange(minX, maxX, minY, maxY);
            if (!overflowed) {
                if (trackedCount < (int)MAX_ACTIVE) {
                    ActiveLod &dst = active[trackedCount++];
                    dst.lod = lod;
                    dst.minX = (uint8_t)minX;
                    dst.maxX = (uint8_t)maxX;
                    dst.minY = (uint8_t)minY;
                    dst.maxY = (uint8_t)maxY;
                } else {
                    overflowed = true;
                }
            }
        }
    }

    void OnReset(const void *lod, int oldRendered)
    {
        if (oldRendered > 0) {
            if (activeCount > 0)
                activeCount--;
            if (!overflowed) {
                for (int i = trackedCount - 1; i >= 0; i--) {
                    if (active[i].lod == lod) {
                        active[i] = active[--trackedCount];
                        break;
                    }
                }
            }
        }
    }

    // Rebuilds bloom and sector bitsets strictly from surviving active parent LODs.
    void EndFrame()
    {
        if (activeCount <= 0) {
            Clear();
            return;
        }
        if (!overflowed) {
            memset(bits, 0, sizeof(bits));
            memset(sectorBits, 0, sizeof(sectorBits));
            for (int i = 0; i < trackedCount; i++) {
                const unsigned bit = BitIndex(active[i].lod);
                bits[bit >> 5] |= (1u << (bit & 31));
                MarkSectorRange(active[i].minX, active[i].maxX, active[i].minY, active[i].maxY);
            }
        }
    }

    inline bool MayHaveRendered(const void *lod) const
    {
        if (activeCount <= 0)
            return false;
        const unsigned bit = BitIndex(lod);
        return (bits[bit >> 5] & (1u << (bit & 31))) != 0;
    }

    inline bool SectorMayHaveRendered(int blockX, int blockY) const
    {
        if (activeCount <= 0)
            return false;
        if (overflowed || blockX < 0 || blockY < 0 || blockX >= 30 || blockY >= 30)
            return true;
        const unsigned idx = (unsigned)(blockY * 30 + blockX);
        return (sectorBits[idx >> 5] & (1u << (idx & 31))) != 0;
    }
};

struct PortVisFrameParams {
    float camX;
    float camY;
    float camZ;
    float lodDistMult;
    float farClip;
    float lowLodDistScale;
    float streamMargin;
    uint8_t currArea;
    uint8_t clockHour;
    bool renderTunnels;
    bool renderOutsideTunnels;
    bool streamingDisabled;
};

enum PortVisFastResult {
    PORT_VIS_FAST_FALLBACK,
    PORT_VIS_FAST_REJECT_AREA_TUNNEL,
    PORT_VIS_FAST_REJECT_DIST,
    PORT_VIS_FAST_REJECT_FRUSTUM,
    PORT_VIS_FAST_PASS_ON_SCREEN,
    PORT_VIS_FAST_OFFSCREEN_PRIORITY,
    PORT_VIS_FAST_TIME_OUT_OF_RANGE
};

static inline bool PortVisIsTimeInRange(uint8_t currHour, uint8_t startHour, uint8_t endHour)
{
    if (startHour <= endHour)
        return currHour >= startHour && currHour < endHour;
    return currHour >= startHour || currHour < endHour;
}

static inline bool PortVisIsNormalNear(uint16_t flags, uint8_t areaCode)
{
    return areaCode == 0 &&
           (flags & (PORT_VIS_FLAG_TUNNEL | PORT_VIS_FLAG_TUNNEL_TRANS | PORT_VIS_FLAG_BIG_BUILDING |
                     PORT_VIS_FLAG_MULTI_LOD_PARENT | PORT_VIS_FLAG_TIME_MODEL | PORT_VIS_FLAG_SPECIAL |
                     PORT_VIS_FLAG_PRERENDER_FX)) == 0;
}

static inline bool PortVisIsNormalLod(uint16_t flags, uint8_t areaCode)
{
    return areaCode == 0 && (flags & PORT_VIS_FLAG_BIG_BUILDING) != 0 &&
           (flags & (PORT_VIS_FLAG_TUNNEL | PORT_VIS_FLAG_TUNNEL_TRANS | PORT_VIS_FLAG_HAS_LOD |
                     PORT_VIS_FLAG_MULTI_LOD_PARENT | PORT_VIS_FLAG_TIME_MODEL | PORT_VIS_FLAG_SPECIAL)) == 0;
}

// Returns true when every entry in [0..normalCount) is guaranteed beyond max distance.
static inline bool PortVisNormalPartitionOutOfRange(const PortVisSectorSlot &slot, const PortVisFrameParams &p,
                                                    bool bLodNormal)
{
    float maxLod = slot.maxLodDist * p.lodDistMult;
    if (maxLod > p.farClip) {
        const float cap = p.farClip + slot.r;
        if (maxLod > cap)
            maxLod = cap;
    }
    if (bLodNormal)
        maxLod *= p.lowLodDistScale;
    const float maxDist = maxLod + p.streamMargin;
    if (maxDist <= 0.0f)
        return true;
    const float limit = maxDist + 0.01f + slot.lodR;
    const float dx = slot.cx - p.camX;
    const float dy = slot.cy - p.camY;
    const float dz = slot.cz - p.camZ;
    return (dx * dx + dy * dy + dz * dz) >= limit * limit;
}

// Hot screening for normal near/dummy entries using only the 32-byte PortVisHot line.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenNearHot(const PortVisHot &h, const PortVisFrameParams &p,
                                                     const FrustumPred &frustum, float &outLodDist, float &outDistSq)
{
    float lodDist = h.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + h.r;
        if (lodDist > cap)
            lodDist = cap;
    }

    const float dx = h.lodX - p.camX;
    const float dy = h.lodY - p.camY;
    const float dz = h.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(h.cx, h.cy, h.cz, h.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

// Hot screening for normal top-level LOD entries using only the 32-byte PortVisHot line.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenLodHot(const PortVisHot &h, const PortVisFrameParams &p,
                                                    bool bPrioritySector, const FrustumPred &frustum, float &outLodDist,
                                                    float &outDistSq)
{
    float lodDist = h.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + h.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    lodDist *= p.lowLodDistScale;

    const float dx = h.lodX - p.camX;
    const float dy = h.lodY - p.camY;
    const float dz = h.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(h.cx, h.cy, h.cz, h.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;
    if (bPrioritySector && !p.streamingDisabled)
        return PORT_VIS_FAST_OFFSCREEN_PRIORITY;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

// Evaluates immutable area, tunnel, time, distance, and frustum filters for non-normal near/dummy entries.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenNearEntry(const PortVisHot &h, const PortVisMeta &m,
                                                       const PortVisFrameParams &p, const FrustumPred &frustum,
                                                       float &outLodDist, float &outDistSq)
{
    const uint16_t flags = m.Flags();
    if (flags & PORT_VIS_FLAG_SPECIAL)
        return PORT_VIS_FAST_FALLBACK;

    if (flags & PORT_VIS_FLAG_TIME_MODEL) {
        if (!(flags & PORT_VIS_FLAG_TIME_SIMPLE))
            return PORT_VIS_FAST_FALLBACK;
        if (!PortVisIsTimeInRange(p.clockHour, m.TimeOn(), m.TimeOff()))
            return PORT_VIS_FAST_TIME_OUT_OF_RANGE;
    }

    const uint8_t areaCode = m.AreaCode();
    if (areaCode != p.currArea && areaCode != PORT_VIS_AREA_ALL)
        return PORT_VIS_FAST_REJECT_AREA_TUNNEL;

    if (!(flags & PORT_VIS_FLAG_TUNNEL_TRANS)) {
        if (!p.renderTunnels && (flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
        if (!p.renderOutsideTunnels && !(flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
    }

    float lodDist = h.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + h.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    if (!(flags & PORT_VIS_FLAG_HAS_LOD) && (flags & PORT_VIS_FLAG_BIG_BUILDING))
        lodDist *= p.lowLodDistScale;

    const float dx = h.lodX - p.camX;
    const float dy = h.lodY - p.camY;
    const float dz = h.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(h.cx, h.cy, h.cz, h.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;

    // Off-screen multi-LOD children may still register unloaded parents, and prerender effects within 30 m stay active.
    if (flags & PORT_VIS_FLAG_MULTI_LOD_PARENT)
        return PORT_VIS_FAST_FALLBACK;
    if (flags & PORT_VIS_FLAG_PRERENDER_FX) {
        if (flags & PORT_VIS_FLAG_HAS_LOD)
            return PORT_VIS_FAST_FALLBACK;
        const float adx = dx < 0.0f ? -dx : dx;
        const float ady = dy < 0.0f ? -dy : dy;
        if (adx < 30.0f && ady < 30.0f)
            return PORT_VIS_FAST_FALLBACK;
    }
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenLodEntry(const PortVisHot &h, const PortVisMeta &m,
                                                      const PortVisFrameParams &p, const PortLodRenderedBloom &lodBloom,
                                                      bool bPrioritySector, const FrustumPred &frustum,
                                                      float &outLodDist, float &outDistSq)
{
    const uint16_t flags = m.Flags();
    const uint8_t areaCode = m.AreaCode();

    if (areaCode != p.currArea && areaCode != PORT_VIS_AREA_ALL)
        return PORT_VIS_FAST_REJECT_AREA_TUNNEL;

    if (flags & PORT_VIS_FLAG_SPECIAL)
        return PORT_VIS_FAST_FALLBACK;

    if (flags & PORT_VIS_FLAG_TIME_MODEL) {
        if (!(flags & PORT_VIS_FLAG_TIME_SIMPLE))
            return PORT_VIS_FAST_FALLBACK;
        if (!PortVisIsTimeInRange(p.clockHour, m.TimeOn(), m.TimeOff()))
            return PORT_VIS_FAST_TIME_OUT_OF_RANGE;
    }

    if ((flags & PORT_VIS_FLAG_HAS_LOD_CHILDREN) && lodBloom.MayHaveRendered(m.entity))
        return PORT_VIS_FAST_FALLBACK;

    if (!(flags & PORT_VIS_FLAG_TUNNEL_TRANS)) {
        if (!p.renderTunnels && (flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
        if (!p.renderOutsideTunnels && !(flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
    }

    float lodDist = h.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + h.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    if (!(flags & PORT_VIS_FLAG_HAS_LOD) && (flags & PORT_VIS_FLAG_BIG_BUILDING))
        lodDist *= p.lowLodDistScale;

    const float dx = h.lodX - p.camX;
    const float dy = h.lodY - p.camY;
    const float dz = h.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(h.cx, h.cy, h.cz, h.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;

    // Priority sectors stream unloaded off-screen LODs, and multi-LOD children may update parent state.
    if (flags & PORT_VIS_FLAG_MULTI_LOD_PARENT)
        return PORT_VIS_FAST_FALLBACK;
    if (bPrioritySector && !p.streamingDisabled)
        return PORT_VIS_FAST_OFFSCREEN_PRIORITY;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

#endif
