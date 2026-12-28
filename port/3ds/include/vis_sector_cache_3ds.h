#ifndef GTASA_3DS_VIS_SECTOR_CACHE_H
#define GTASA_3DS_VIS_SECTOR_CACHE_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Per-sector split hot/cold static visibility caches for buildings, dummies, and LODs.
// Distance screening fields pack two entries per 32-byte L1 cache line to stay cache-resident.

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

// First 16-byte hot half holding LOD anchor and base draw distance.
struct PortVisHotDist {
    float lodX;
    float lodY;
    float lodZ;
    float baseLodDist;
} __attribute__((aligned(16)));

// Second 16-byte hot half holding bounding sphere, touched only on range hits.
struct PortVisHotSphere {
    float cx;
    float cy;
    float cz;
    float r;
} __attribute__((aligned(16)));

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

typedef char PortVisHotDistSizeCheck[sizeof(PortVisHotDist) == 16 ? 1 : -1] __attribute__((unused));
typedef char PortVisHotSphereSizeCheck[sizeof(PortVisHotSphere) == 16 ? 1 : -1] __attribute__((unused));

struct PortVisSectorSlot {
    uint16_t offset;
    uint16_t count;
    uint16_t normalCount;
    uint16_t pad;
    float minX;
    float minY;
    float minZ;
    float maxX;
    float maxY;
    float maxZ;
    float lodMinX;
    float lodMinY;
    float lodMinZ;
    float lodMaxX;
    float lodMaxY;
    float lodMaxZ;
    float maxLodDist;
    float maxEntryR;
} __attribute__((aligned(32)));

typedef char PortVisSectorSlotSizeCheck[sizeof(PortVisSectorSlot) == 64 ? 1 : -1] __attribute__((unused));

struct PortVisHashBucket {
    uint16_t key;
    uint16_t slot;
};

static const uint16_t PORT_VIS_HASH_FREE = 0xFFFFu;
static const uint16_t PORT_VIS_SLOT_INVALID = 0xFFFFu;
static const uint16_t PORT_VIS_SLOT_EMPTY = 0xFFFEu;

// Computes tight sphere AABB, LOD anchor AABB, max radius, and max LOD over [0..normalCount).
static inline void PortVisComputeNormalBounds(PortVisSectorSlot &slot, const PortVisHotDist *hotDist,
                                              const PortVisHotSphere *hotSphere)
{
    const uint16_t n = slot.normalCount;
    if (n == 0) {
        slot.minX = slot.minY = slot.minZ = 0.0f;
        slot.maxX = slot.maxY = slot.maxZ = 0.0f;
        slot.lodMinX = slot.lodMinY = slot.lodMinZ = 0.0f;
        slot.lodMaxX = slot.lodMaxY = slot.lodMaxZ = 0.0f;
        slot.maxLodDist = 0.0f;
        slot.maxEntryR = 0.0f;
        return;
    }

    float minX = hotSphere[0].cx - hotSphere[0].r;
    float maxX = hotSphere[0].cx + hotSphere[0].r;
    float minY = hotSphere[0].cy - hotSphere[0].r;
    float maxY = hotSphere[0].cy + hotSphere[0].r;
    float minZ = hotSphere[0].cz - hotSphere[0].r;
    float maxZ = hotSphere[0].cz + hotSphere[0].r;
    float maxEntryR = hotSphere[0].r;

    float lodMinX = hotDist[0].lodX, lodMaxX = hotDist[0].lodX;
    float lodMinY = hotDist[0].lodY, lodMaxY = hotDist[0].lodY;
    float lodMinZ = hotDist[0].lodZ, lodMaxZ = hotDist[0].lodZ;
    float maxLod = hotDist[0].baseLodDist;

    for (uint16_t i = 1; i < n; i++) {
        const float r = hotSphere[i].r;
        const float sx0 = hotSphere[i].cx - r;
        const float sx1 = hotSphere[i].cx + r;
        const float sy0 = hotSphere[i].cy - r;
        const float sy1 = hotSphere[i].cy + r;
        const float sz0 = hotSphere[i].cz - r;
        const float sz1 = hotSphere[i].cz + r;
        if (sx0 < minX) minX = sx0;
        if (sx1 > maxX) maxX = sx1;
        if (sy0 < minY) minY = sy0;
        if (sy1 > maxY) maxY = sy1;
        if (sz0 < minZ) minZ = sz0;
        if (sz1 > maxZ) maxZ = sz1;
        if (r > maxEntryR) maxEntryR = r;

        if (hotDist[i].lodX < lodMinX) lodMinX = hotDist[i].lodX;
        if (hotDist[i].lodX > lodMaxX) lodMaxX = hotDist[i].lodX;
        if (hotDist[i].lodY < lodMinY) lodMinY = hotDist[i].lodY;
        if (hotDist[i].lodY > lodMaxY) lodMaxY = hotDist[i].lodY;
        if (hotDist[i].lodZ < lodMinZ) lodMinZ = hotDist[i].lodZ;
        if (hotDist[i].lodZ > lodMaxZ) lodMaxZ = hotDist[i].lodZ;
        if (hotDist[i].baseLodDist > maxLod) maxLod = hotDist[i].baseLodDist;
    }

    slot.minX = minX;
    slot.minY = minY;
    slot.minZ = minZ;
    slot.maxX = maxX;
    slot.maxY = maxY;
    slot.maxZ = maxZ;
    slot.lodMinX = lodMinX;
    slot.lodMinY = lodMinY;
    slot.lodMinZ = lodMinZ;
    slot.lodMaxX = lodMaxX;
    slot.lodMaxY = lodMaxY;
    slot.lodMaxZ = lodMaxZ;
    slot.maxLodDist = maxLod;
    slot.maxEntryR = maxEntryR;
}

template <int SectorCount, int HashCap, int MaxSlots, int EntryCap>
struct PortVisSectorArena {
    PortVisHashBucket hash[HashCap];
    PortVisSectorSlot slots[MaxSlots];
    PortVisHotDist hotDist[EntryCap];
    PortVisHotSphere hotSphere[EntryCap];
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

    bool Lookup(int sectorIndex, const PortVisSectorSlot *&outSlot, const PortVisHotDist *&outHotDist,
                const PortVisHotSphere *&outHotSphere, const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx) const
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
                    outHotDist = NULL;
                    outHotSphere = NULL;
                    outMeta = NULL;
                    outOrigIdx = NULL;
                    return true;
                }
                outSlot = &slots[slot];
                outHotDist = &hotDist[slots[slot].offset];
                outHotSphere = &hotSphere[slots[slot].offset];
                outMeta = &meta[slots[slot].offset];
                outOrigIdx = &origIdx[slots[slot].offset];
                return true;
            }
            pos = (pos + 1u) & (unsigned)(HashCap - 1);
        }
        return false;
    }

    // Reserves contiguous hot and cold storage for one sector, resetting on arena or hash overflow.
    bool BeginFill(int sectorIndex, uint16_t needed, uint16_t &outSlotIndex, PortVisHotDist *&outHotDist,
                   PortVisHotSphere *&outHotSphere, PortVisMeta *&outMeta, uint8_t *&outOrigIdx)
    {
        EnsureInit();
        outSlotIndex = PORT_VIS_SLOT_INVALID;
        outHotDist = NULL;
        outHotSphere = NULL;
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
        outHotDist = &hotDist[offset];
        outHotSphere = &hotSphere[offset];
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
        PortVisComputeNormalBounds(slot, &hotDist[slot.offset], &hotSphere[slot.offset]);
    }
};

// Exact 512-slot linear-probe dedup table with sparse clear and scan-code overflow fallback.
struct PortVisSeenSet {
    static const unsigned SIZE = 512;
    static const unsigned MAX_EXACT = 384;
    static const unsigned SPARSE_CLEAR_LIMIT = 192;
    const void *entries[SIZE];
    uint16_t usedSlots[SPARSE_CLEAR_LIMIT];
    uint16_t count;
    bool overflowed;

    static inline unsigned SlotIndex(const void *entity)
    {
        unsigned long addr = (unsigned long)entity;
        return (unsigned)(((addr >> 3) * 2654435761u) >> 23) & (SIZE - 1);
    }

    inline void Clear()
    {
        if (count <= SPARSE_CLEAR_LIMIT && !overflowed) {
            for (uint16_t i = 0; i < count; i++)
                entries[usedSlots[i]] = NULL;
        } else {
            memset(entries, 0, sizeof(entries));
        }
        count = 0;
        overflowed = false;
    }

    inline bool Contains(const void *entity) const
    {
        if (overflowed || entity == NULL)
            return false;
        unsigned pos = SlotIndex(entity);
        for (unsigned step = 0; step < SIZE; step++) {
            const void *cur = entries[pos];
            if (cur == NULL)
                return false;
            if (cur == entity)
                return true;
            pos = (pos + 1u) & (SIZE - 1);
        }
        return false;
    }

    // Returns false when already seen; sets outNeedScanCodeFallback when capacity overflows.
    inline bool TryInsert(const void *entity, bool &outNeedScanCodeFallback)
    {
        if (overflowed) {
            outNeedScanCodeFallback = true;
            return true;
        }
        unsigned pos = SlotIndex(entity);
        for (unsigned step = 0; step < SIZE; step++) {
            const void *cur = entries[pos];
            if (cur == entity) {
                outNeedScanCodeFallback = false;
                return false;
            }
            if (cur == NULL) {
                if (count >= MAX_EXACT) {
                    overflowed = true;
                    outNeedScanCodeFallback = true;
                    return true;
                }
                entries[pos] = entity;
                if (count < SPARSE_CLEAR_LIMIT)
                    usedSlots[count] = (uint16_t)pos;
                count++;
                outNeedScanCodeFallback = false;
                return true;
            }
            pos = (pos + 1u) & (SIZE - 1);
        }
        overflowed = true;
        outNeedScanCodeFallback = true;
        return true;
    }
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
        uint8_t isNormalLod;
        uint8_t pad[3];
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
               int maxY = 29, bool isNormalLod = false)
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
                    dst.isNormalLod = isNormalLod ? 1u : 0u;
                    dst.pad[0] = dst.pad[1] = dst.pad[2] = 0;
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

    // Confirms exact membership after a bloom bit hit to eliminate false-positive fallbacks.
    inline bool ContainsExact(const void *lod) const
    {
        if (activeCount <= 0)
            return false;
        if (overflowed)
            return true;
        for (int i = 0; i < trackedCount; i++) {
            if (active[i].lod == lod)
                return true;
        }
        return false;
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

static const uint8_t PORT_FRUSTUM_MASK_LEFT = 1u << 0;
static const uint8_t PORT_FRUSTUM_MASK_RIGHT = 1u << 1;
static const uint8_t PORT_FRUSTUM_MASK_BOTTOM = 1u << 2;
static const uint8_t PORT_FRUSTUM_MASK_TOP = 1u << 3;
static const uint8_t PORT_FRUSTUM_MASK_NEAR = 1u << 4;
static const uint8_t PORT_FRUSTUM_MASK_FAR = 1u << 5;
static const uint8_t PORT_FRUSTUM_MASK_H = PORT_FRUSTUM_MASK_LEFT | PORT_FRUSTUM_MASK_RIGHT;
static const uint8_t PORT_FRUSTUM_MASK_V = PORT_FRUSTUM_MASK_BOTTOM | PORT_FRUSTUM_MASK_TOP;
static const uint8_t PORT_FRUSTUM_MASK_ALL = 0x3Fu;

enum PortVisFrustumClass {
    PORT_VIS_FRUSTUM_OUTSIDE,
    PORT_VIS_FRUSTUM_STRADDLED,
    PORT_VIS_FRUSTUM_ALL_INSIDE
};

// Camera-space and world-space frustum snapshot supporting masked sphere and AABB tests.
struct PortFrustumSnapshot {
    float rx, ux, ax, px;
    float ry, uy, ay, py;
    float rz, uz, az, pz;
    float nearZ, farZ;
    float cosH, negSinH;
    float cosV, negSinV;
    float hMargin, vMargin;
    float wnX[4], wnY[4], wnZ[4];
    float wOff[4];

    inline void LoadRaw(float r00, float r01, float r02, float r03, float r10, float r11, float r12, float r13, float r20,
                        float r21, float r22, float r23, float nearPlane, float farPlane, float leftCos, float leftNegSin,
                        float topCos, float topNegSin, const float worldNX[4], const float worldNY[4],
                        const float worldNZ[4], const float worldOffsets[4])
    {
        rx = r00;
        ux = r01;
        ax = r02;
        px = r03;
        ry = r10;
        uy = r11;
        ay = r12;
        py = r13;
        rz = r20;
        uz = r21;
        az = r22;
        pz = r23;
        nearZ = nearPlane;
        farZ = farPlane;
        cosH = leftCos;
        negSinH = leftNegSin;
        cosV = topCos;
        negSinV = topNegSin;
        const float hLen = sqrtf(cosH * cosH + negSinH * negSinH);
        const float vLen = sqrtf(cosV * cosV + negSinV * negSinV);
        hMargin = (hLen < 1.0f) ? (1.0f - hLen) : 0.0f;
        vMargin = (vLen < 1.0f) ? (1.0f - vLen) : 0.0f;
        for (int i = 0; i < 4; i++) {
            wnX[i] = worldNX[i];
            wnY[i] = worldNY[i];
            wnZ[i] = worldNZ[i];
            wOff[i] = worldOffsets[i];
        }
    }

    inline bool Test(float cx, float cy, float cz, float r) const
    {
        const float y = cx * ry + cy * uy + cz * ay + py;
        if (y + r < nearZ)
            return false;
        if (y - r > farZ)
            return false;
        const float x = cx * rx + cy * ux + cz * ax + px;
        if (fabsf(x) * cosH + y * negSinH > r)
            return false;
        const float z = cx * rz + cy * uz + cz * az + pz;
        if (fabsf(z) * cosV + y * negSinV > r)
            return false;
        return true;
    }

    inline bool TestMasked(float cx, float cy, float cz, float r, uint8_t mask) const
    {
        if (mask == 0u)
            return true;
        const float y = cx * ry + cy * uy + cz * ay + py;
        if ((mask & PORT_FRUSTUM_MASK_NEAR) && y + r < nearZ)
            return false;
        if ((mask & PORT_FRUSTUM_MASK_FAR) && y - r > farZ)
            return false;
        if (mask & PORT_FRUSTUM_MASK_H) {
            const float x = cx * rx + cy * ux + cz * ax + px;
            if (fabsf(x) * cosH + y * negSinH > r)
                return false;
        }
        if (mask & PORT_FRUSTUM_MASK_V) {
            const float z = cx * rz + cy * uz + cz * az + pz;
            if (fabsf(z) * cosV + y * negSinV > r)
                return false;
        }
        return true;
    }

    // Classifies an enclosing world AABB using n-vertex/p-vertex tests against all six planes.
    inline PortVisFrustumClass TestAABB(float minX, float minY, float minZ, float maxX, float maxY, float maxZ,
                                        float maxEntryR, uint8_t &outMask) const
    {
        uint8_t mask = 0u;
        const float dMin = ((ry >= 0.0f) ? ry * minX : ry * maxX) + ((uy >= 0.0f) ? uy * minY : uy * maxY) +
                           ((ay >= 0.0f) ? ay * minZ : ay * maxZ) + py;
        const float dMax = ((ry >= 0.0f) ? ry * maxX : ry * minX) + ((uy >= 0.0f) ? uy * maxY : uy * minY) +
                           ((ay >= 0.0f) ? ay * maxZ : ay * minZ) + py;
        const float depthEps = 1e-3f * (1.0f + fabsf(py));
        if (dMax + depthEps < nearZ) {
            outMask = 0u;
            return PORT_VIS_FRUSTUM_OUTSIDE;
        }
        if (dMin - depthEps < nearZ)
            mask |= PORT_FRUSTUM_MASK_NEAR;
        if (dMin - depthEps > farZ) {
            outMask = 0u;
            return PORT_VIS_FRUSTUM_OUTSIDE;
        }
        if (dMax + depthEps > farZ)
            mask |= PORT_FRUSTUM_MASK_FAR;

        for (int i = 0; i < 4; i++) {
            const float nx = wnX[i];
            const float ny = wnY[i];
            const float nz = wnZ[i];
            const float off = wOff[i];
            const float nvx = (nx >= 0.0f) ? minX : maxX;
            const float nvy = (ny >= 0.0f) ? minY : maxY;
            const float nvz = (nz >= 0.0f) ? minZ : maxZ;
            const float pvx = (nx >= 0.0f) ? maxX : minX;
            const float pvy = (ny >= 0.0f) ? maxY : minY;
            const float pvz = (nz >= 0.0f) ? maxZ : minZ;
            const float eps = 1e-4f * (1.0f + fabsf(off));
            const float nonUnitMargin = ((i < 2) ? hMargin : vMargin) * maxEntryR;
            const float dN = nx * nvx + ny * nvy + nz * nvz - off;
            if (dN > eps + nonUnitMargin) {
                outMask = 0u;
                return PORT_VIS_FRUSTUM_OUTSIDE;
            }
            const float dP = nx * pvx + ny * pvy + nz * pvz - off;
            if (dP > -eps)
                mask |= (uint8_t)(1u << i);
        }

        outMask = mask;
        return (mask == 0u) ? PORT_VIS_FRUSTUM_ALL_INSIDE : PORT_VIS_FRUSTUM_STRADDLED;
    }
};

// Two-frame stationary gate preventing static-view cache writes while the camera moves.
template <typename Key>
struct PortStaticCaptureGate {
    Key prevKey;
    bool prevValid;

    inline void Reset() { prevValid = false; }

    inline bool ShouldCapture(const Key &nowKey)
    {
        const bool match = prevValid && memcmp(&prevKey, &nowKey, sizeof(Key)) == 0;
        prevKey = nowKey;
        prevValid = true;
        return match;
    }
};

struct PortVisFrameParams {
    float camX;
    float camY;
    float camZ;
    float lodDistMult;
    float bigLodDistMult;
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
    if (slot.normalCount == 0)
        return true;
    const float distMult = bLodNormal ? p.bigLodDistMult : p.lodDistMult;
    if (distMult < 0.0f || (bLodNormal && p.lowLodDistScale < 0.0f))
        return false;
    float maxLod = slot.maxLodDist * distMult;
    if (maxLod > p.farClip) {
        const float cap = p.farClip + slot.maxEntryR;
        if (maxLod > cap)
            maxLod = cap;
    }
    if (bLodNormal)
        maxLod *= p.lowLodDistScale;
    const float maxDist = maxLod + p.streamMargin;
    if (maxDist <= 0.0f)
        return true;
    const float limit = maxDist + 0.01f;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    if (p.camX < slot.lodMinX)
        dx = slot.lodMinX - p.camX;
    else if (p.camX > slot.lodMaxX)
        dx = p.camX - slot.lodMaxX;
    if (p.camY < slot.lodMinY)
        dy = slot.lodMinY - p.camY;
    else if (p.camY > slot.lodMaxY)
        dy = p.camY - slot.lodMaxY;
    if (p.camZ < slot.lodMinZ)
        dz = slot.lodMinZ - p.camZ;
    else if (p.camZ > slot.lodMaxZ)
        dz = p.camZ - slot.lodMaxZ;
    return (dx * dx + dy * dy + dz * dz) >= limit * limit;
}

// Hot screening for normal near/dummy entries loading sphere half only on range hits.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenNearHot(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                     const PortVisFrameParams &p, const FrustumPred &frustum,
                                                     float &outLodDist, float &outDistSq)
{
    float lodDist = hd.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(hs.cx, hs.cy, hs.cz, hs.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

// Hot screening for normal near/dummy entries when the sector AABB is wholly inside frustum.
static inline PortVisFastResult PortVisScreenNearHotInside(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                           const PortVisFrameParams &p, float &outLodDist,
                                                           float &outDistSq)
{
    float lodDist = hd.baseLodDist * p.lodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;
    return PORT_VIS_FAST_PASS_ON_SCREEN;
}

// Hot screening for normal top-level LOD entries loading sphere half only on range hits.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenLodHot(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                    const PortVisFrameParams &p, bool bPrioritySector,
                                                    const FrustumPred &frustum, float &outLodDist, float &outDistSq)
{
    float lodDist = hd.baseLodDist * p.bigLodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    lodDist *= p.lowLodDistScale;

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(hs.cx, hs.cy, hs.cz, hs.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;
    if (bPrioritySector && !p.streamingDisabled)
        return PORT_VIS_FAST_OFFSCREEN_PRIORITY;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

// Hot screening for normal top-level LOD entries when the sector AABB is wholly inside frustum.
static inline PortVisFastResult PortVisScreenLodHotInside(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                          const PortVisFrameParams &p, float &outLodDist,
                                                          float &outDistSq)
{
    float lodDist = hd.baseLodDist * p.bigLodDistMult;
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    lodDist *= p.lowLodDistScale;

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;
    return PORT_VIS_FAST_PASS_ON_SCREEN;
}

// Evaluates immutable area, tunnel, time, distance, and frustum filters for non-normal near/dummy entries.
template <typename FrustumPred>
static inline PortVisFastResult PortVisScreenNearEntry(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                       const PortVisMeta &m, const PortVisFrameParams &p,
                                                       const FrustumPred &frustum, float &outLodDist, float &outDistSq)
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

    const bool isTopLevelBigLod = !(flags & PORT_VIS_FLAG_HAS_LOD) && (flags & PORT_VIS_FLAG_BIG_BUILDING);
    float lodDist = hd.baseLodDist * (isTopLevelBigLod ? p.bigLodDistMult : p.lodDistMult);
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    if (isTopLevelBigLod)
        lodDist *= p.lowLodDistScale;

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(hs.cx, hs.cy, hs.cz, hs.r))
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
static inline PortVisFastResult PortVisScreenLodEntry(const PortVisHotDist &hd, const PortVisHotSphere &hs,
                                                      const PortVisMeta &m, const PortVisFrameParams &p,
                                                      const PortLodRenderedBloom &lodBloom, bool bPrioritySector,
                                                      const FrustumPred &frustum, float &outLodDist, float &outDistSq)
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

    if ((flags & PORT_VIS_FLAG_HAS_LOD_CHILDREN) && lodBloom.MayHaveRendered(m.entity) &&
        lodBloom.ContainsExact(m.entity))
        return PORT_VIS_FAST_FALLBACK;

    if (!(flags & PORT_VIS_FLAG_TUNNEL_TRANS)) {
        if (!p.renderTunnels && (flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
        if (!p.renderOutsideTunnels && !(flags & PORT_VIS_FLAG_TUNNEL))
            return PORT_VIS_FAST_REJECT_AREA_TUNNEL;
    }

    const bool isTopLevelBigLod = !(flags & PORT_VIS_FLAG_HAS_LOD) && (flags & PORT_VIS_FLAG_BIG_BUILDING);
    float lodDist = hd.baseLodDist * (isTopLevelBigLod ? p.bigLodDistMult : p.lodDistMult);
    if (lodDist > p.farClip) {
        const float cap = p.farClip + hs.r;
        if (lodDist > cap)
            lodDist = cap;
    }
    if (isTopLevelBigLod)
        lodDist *= p.lowLodDistScale;

    const float dx = hd.lodX - p.camX;
    const float dy = hd.lodY - p.camY;
    const float dz = hd.lodZ - p.camZ;
    const float distSq = dx * dx + dy * dy + dz * dz;
    const float maxDist = lodDist + p.streamMargin;
    const float limit = maxDist + 0.01f;
    if (maxDist <= 0.0f || distSq >= limit * limit)
        return PORT_VIS_FAST_REJECT_DIST;

    outLodDist = lodDist;
    outDistSq = distSq;

    if (frustum(hs.cx, hs.cy, hs.cz, hs.r))
        return PORT_VIS_FAST_PASS_ON_SCREEN;

    // Priority sectors stream unloaded off-screen LODs, and multi-LOD children may update parent state.
    if (flags & PORT_VIS_FLAG_MULTI_LOD_PARENT)
        return PORT_VIS_FAST_FALLBACK;
    if (bPrioritySector && !p.streamingDisabled)
        return PORT_VIS_FAST_OFFSCREEN_PRIORITY;
    return PORT_VIS_FAST_REJECT_FRUSTUM;
}

#endif
