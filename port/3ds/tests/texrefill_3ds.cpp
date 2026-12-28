#include <stdio.h>

#include "texrefill_3ds.h"

namespace {

int gFailures = 0;

void Check(bool cond, const char *label, int line)
{
    if (!cond) {
        fprintf(stderr, "FAIL line %d: %s\n", line, label);
        gFailures++;
    }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

int gSlotRasters[1030];

struct SlotTable {
    int32_t slots[1030];
    uint32_t moveCalls;
};

int RasterIndex(const void *raster)
{
    const int *p = (const int *)raster;
    if (p < gSlotRasters || p >= gSlotRasters + 1030)
        return -1;
    return (int)(p - gSlotRasters);
}

void RecordSlotMove(void *raster, int32_t slot, void *user)
{
    SlotTable *table = (SlotTable *)user;
    int idx = RasterIndex(raster);
    if (idx >= 0)
        table->slots[idx] = slot;
    table->moveCalls++;
}

PortTexRefillEntry MakeEntry(int rasterIdx, uint32_t cdPosn, uint16_t skip, uint32_t bytes)
{
    PortTexRefillEntry entry;
    entry.raster = &gSlotRasters[rasterIdx];
    entry.cdPosn = cdPosn;
    entry.bytes = bytes;
    entry.seq = 0;
    entry.width = 64;
    entry.height = 64;
    entry.skip = skip;
    entry.levels = 1;
    entry.flags = 0;
    entry.attempts = 0;
    return entry;
}

void CheckLocationCalculation()
{
    uint32_t cdPosn = 0;
    uint16_t skip = 0;

    CHECK(PortTexRefillComputeLocation((3u << 24) | 100u, 0u, 4096u, &cdPosn, &skip));
    CHECK(cdPosn == ((3u << 24) | 100u));
    CHECK(skip == 0u);

    CHECK(PortTexRefillComputeLocation((3u << 24) | 100u, 2048u * 5u + 317u, 1000u, &cdPosn, &skip));
    CHECK(cdPosn == ((3u << 24) | 105u));
    CHECK(skip == 317u);

    // Reject missing inputs or offsets overflowing the 24-bit sector field.
    CHECK(!PortTexRefillComputeLocation(0u, 0u, 2048u, &cdPosn, &skip));
    CHECK(!PortTexRefillComputeLocation((1u << 24) | 10u, 0u, 0u, &cdPosn, &skip));
    CHECK(!PortTexRefillComputeLocation((1u << 24) | 10u, 0u, 2048u, NULL, &skip));
    CHECK(!PortTexRefillComputeLocation((1u << 24) | 10u, 0u, 2048u, &cdPosn, NULL));
    CHECK(!PortTexRefillComputeLocation((1u << 24) | 0xffffffu, 2048u, 512u, &cdPosn, &skip));
    CHECK(!PortTexRefillComputeLocation((1u << 24) | 0xffffffu, 100u, 2048u, &cdPosn, &skip));

    // Exact boundary spanning sectors 0xfffffe and 0xffffff remains valid.
    CHECK(PortTexRefillComputeLocation((1u << 24) | 0xfffffeu, 0u, 4096u, &cdPosn, &skip));
    CHECK(cdPosn == ((1u << 24) | 0xfffffeu));
    CHECK(skip == 0u);
}

void CheckQueueAndSwapRemove()
{
    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();
    SlotTable table;
    for (int i = 0; i < 1030; i++)
        table.slots[i] = -1;
    table.moveCalls = 0;

    // Reject refill entries missing a raster, location, dimensions, or payload size.
    PortTexRefillEntry bad = MakeEntry(0, (1u << 24) | 10u, 0u, 1024u);
    bad.raster = NULL;
    CHECK(queue->Enqueue(bad) == -1);
    bad = MakeEntry(0, 0u, 0u, 1024u);
    CHECK(queue->Enqueue(bad) == -1);
    bad = MakeEntry(0, (1u << 24) | 10u, 2048u, 1024u);
    CHECK(queue->Enqueue(bad) == -1);
    bad = MakeEntry(0, (1u << 24) | 10u, 0u, 0u);
    CHECK(queue->Enqueue(bad) == -1);
    CHECK(queue->count == 0u);

    table.slots[0] = queue->Enqueue(MakeEntry(0, (1u << 24) | 10u, 0u, 1024u));
    table.slots[1] = queue->Enqueue(MakeEntry(1, (1u << 24) | 20u, 0u, 1024u));
    table.slots[2] = queue->Enqueue(MakeEntry(2, (1u << 24) | 30u, 0u, 1024u));
    CHECK(table.slots[0] == 0);
    CHECK(table.slots[1] == 1);
    CHECK(table.slots[2] == 2);

    // Removing the middle slot swaps the tail entry into slot 1 and notifies it.
    CHECK(queue->RemoveSlot((uint32_t)table.slots[1], RecordSlotMove, &table));
    table.slots[1] = -1;
    CHECK(queue->count == 2u);
    CHECK(table.moveCalls == 1u);
    CHECK(table.slots[2] == 1);
    CHECK(queue->FindByRaster(&gSlotRasters[2]) == 1);

    CHECK(queue->RemoveSlot((uint32_t)table.slots[0], RecordSlotMove, &table));
    table.slots[0] = -1;
    CHECK(queue->count == 1u);
    CHECK(table.moveCalls == 2u);
    CHECK(table.slots[2] == 0);

    CHECK(queue->RemoveSlot((uint32_t)table.slots[2], RecordSlotMove, &table));
    table.slots[2] = -1;
    CHECK(queue->count == 0u);
    CHECK(table.moveCalls == 2u);
    CHECK(!queue->RemoveSlot(0u, RecordSlotMove, &table));

    delete queue;
}

void CheckQueueBound1024()
{
    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();

    for (uint32_t i = 0; i < GTASA_3DS_TEXREFILL_MAX; i++) {
        int32_t slot = queue->Enqueue(MakeEntry((int)i, (1u << 24) | (100u + i * 2u), 0u, 2048u));
        CHECK(slot == (int32_t)i);
    }
    CHECK(queue->count == GTASA_3DS_TEXREFILL_MAX);
    CHECK(queue->droppedFull == 0u);

    CHECK(queue->Enqueue(MakeEntry(1024, (1u << 24) | 5000u, 0u, 2048u)) == -1);
    CHECK(queue->count == GTASA_3DS_TEXREFILL_MAX);
    CHECK(queue->droppedFull == 1u);

    CHECK(queue->Enqueue(MakeEntry(1025, (1u << 24) | 5002u, 0u, 2048u)) == -1);
    CHECK(queue->droppedFull == 2u);

    CHECK(queue->RemoveSlot(500u, NULL, NULL));
    CHECK(queue->count == GTASA_3DS_TEXREFILL_MAX - 1u);
    CHECK(queue->Enqueue(MakeEntry(1024, (1u << 24) | 5000u, 0u, 2048u)) ==
          (int32_t)(GTASA_3DS_TEXREFILL_MAX - 1u));
    CHECK(queue->count == GTASA_3DS_TEXREFILL_MAX);

    delete queue;
}

void CheckStalePointerProtection()
{
    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();

    int32_t slotA = queue->Enqueue(MakeEntry(5, (1u << 24) | 40u, 0u, 2048u));
    CHECK(slotA == 0);
    uint32_t seqA = queue->entries[0].seq;
    CHECK(seqA != 0u);

    CHECK(queue->RemoveSlot((uint32_t)slotA, NULL, NULL));

    // Reuse the same pointer address for a newly substituted texture.
    int32_t slotB = queue->Enqueue(MakeEntry(5, (1u << 24) | 80u, 0u, 2048u));
    CHECK(slotB == 0);
    uint32_t seqB = queue->entries[0].seq;
    CHECK(seqB != seqA);

    CHECK(queue->FindSlot(&gSlotRasters[5], seqA, 0u) == -1);
    CHECK(queue->FindSlot(&gSlotRasters[5], seqB, 0u) == 0);
    CHECK(queue->FindSlot(&gSlotRasters[5], seqB, 999u) == 0);

    delete queue;
}

void CheckBatchCoalescingAndOffsets()
{
    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();

    // Seed at sector 10, nearby entries within 128 sectors, one beyond cap, one in image 2.
    queue->Enqueue(MakeEntry(0, (2u << 24) | 500u, 0u, 2048u));
    queue->Enqueue(MakeEntry(1, (1u << 24) | 20u, 100u, 4000u));
    queue->Enqueue(MakeEntry(2, (1u << 24) | 10u, 512u, 2000u));
    queue->Enqueue(MakeEntry(3, (1u << 24) | 138u, 0u, 2048u));
    queue->Enqueue(MakeEntry(4, (1u << 24) | 137u, 0u, 2048u));

    PortTexRefillBatch batch;
    CHECK(PortTexRefillBuildBatch(*queue, 64u * 1024u, 2u * 1024u * 1024u, &batch));
    CHECK(batch.startCdPosn == ((1u << 24) | 10u));
    CHECK(batch.sectorCount == 128u);
    CHECK(batch.readBytes == 128u * 2048u);
    CHECK(batch.readBytes == GTASA_3DS_TEXREFILL_STAGING_BYTES);
    CHECK(PortTexRefillFitsReusableStaging(batch, GTASA_3DS_TEXREFILL_STAGING_BYTES));
    CHECK(!PortTexRefillFitsReusableStaging(batch, 0u));
    CHECK(batch.count == 3u);

    size_t offset = 0;
    CHECK(PortTexRefillItemOffset(batch, queue->entries[2], &offset));
    CHECK(offset == 512u);
    CHECK(PortTexRefillItemOffset(batch, queue->entries[1], &offset));
    CHECK(offset == 10u * 2048u + 100u);
    CHECK(PortTexRefillItemOffset(batch, queue->entries[4], &offset));
    CHECK(offset == 127u * 2048u);

    // Entries outside the coalesced image or 128-sector span fail offset checks cleanly.
    CHECK(!PortTexRefillItemOffset(batch, queue->entries[0], &offset));
    CHECK(!PortTexRefillItemOffset(batch, queue->entries[3], &offset));

    // Skip an oversized lower-sector entry when pool room fits only smaller textures.
    queue->Init();
    queue->Enqueue(MakeEntry(10, (1u << 24) | 10u, 0u, 64u * 1024u));
    queue->Enqueue(MakeEntry(11, (1u << 24) | 50u, 0u, 8192u));
    CHECK(PortTexRefillBuildBatch(*queue, 16u * 1024u, 1024u * 1024u, &batch));
    CHECK(batch.count == 1u);
    CHECK(batch.items[0].raster == &gSlotRasters[11]);
    CHECK(batch.sectorCount == 4u);
    CHECK(PortTexRefillFitsReusableStaging(batch, GTASA_3DS_TEXREFILL_STAGING_BYTES));

    // Allow a single 512x512 ETC1A4 entry exceeding 256 KiB without pulling nearby entries.
    const uint32_t etc1a4MipBytes = 349504u;
    queue->Init();
    queue->Enqueue(MakeEntry(12, (1u << 24) | 10u, 0u, etc1a4MipBytes));
    queue->Enqueue(MakeEntry(13, (1u << 24) | 185u, 0u, 2048u));
    CHECK(PortTexRefillBuildBatch(*queue, 512u * 1024u, 2u * 1024u * 1024u, &batch));
    CHECK(batch.count == 1u);
    CHECK(batch.sectorCount == 171u);
    CHECK(batch.readBytes == 171u * 2048u);
    CHECK(!PortTexRefillFitsReusableStaging(batch, GTASA_3DS_TEXREFILL_STAGING_BYTES));
    CHECK(PortTexRefillPoolTargetBytes(*queue, 64u * 1024u, 2u * 1024u * 1024u) == 0u);
    queue->RemoveSlot(1u, NULL, NULL);
    CHECK(PortTexRefillPoolTargetBytes(*queue, 64u * 1024u, 2u * 1024u * 1024u) == etc1a4MipBytes);

    // Allow a single entry exceeding 512 KiB without pulling additional entries.
    queue->Init();
    queue->Enqueue(MakeEntry(14, (1u << 24) | 10u, 0u, 600u * 1024u));
    queue->Enqueue(MakeEntry(15, (1u << 24) | 320u, 0u, 2048u));
    CHECK(PortTexRefillBuildBatch(*queue, 1024u * 1024u, 2u * 1024u * 1024u, &batch));
    CHECK(batch.count == 1u);
    CHECK(batch.sectorCount == 300u);
    CHECK(batch.readBytes == 600u * 1024u);
    CHECK(!PortTexRefillFitsReusableStaging(batch, GTASA_3DS_TEXREFILL_STAGING_BYTES));

    delete queue;
}

void CheckGatingAndBudget()
{
    const size_t reserve = 1024u * 1024u;
    const uint64_t t0 = (uint64_t)5000000u;

    CHECK(!PortTexRefillTimeLeft(0u, 100u));
    CHECK(PortTexRefillTimeLeft(1000u, 900u));
    CHECK(!PortTexRefillTimeLeft(1000u, 1000u));
    CHECK(!PortTexRefillTimeLeft(1000u, 1200u));
    CHECK(PortTexRefillTimeLeft(50u, 0xffffff00u));
    CHECK(!PortTexRefillTimeLeft(0xffffff00u, 50u));

    CHECK(!PortTexRefillPressureCooldownActive(false, t0, t0 + 10u));
    CHECK(PortTexRefillPressureCooldownActive(true, t0, t0 + 999999u));
    CHECK(!PortTexRefillPressureCooldownActive(true, t0, t0 + GTASA_3DS_TEXREFILL_COOLDOWN_US));

    CHECK(PortTexRefillCanApply(reserve + 4096u, reserve, 4096u, false, false, 0u, t0));
    CHECK(!PortTexRefillCanApply(reserve + 4095u, reserve, 4096u, false, false, 0u, t0));
    CHECK(!PortTexRefillCanApply(reserve + 4096u, reserve, 4096u, true, false, 0u, t0));
    CHECK(!PortTexRefillCanApply(reserve + 4096u, reserve, 4096u, false, true, t0, t0 + 500u));
    CHECK(PortTexRefillCanApply(reserve + 4096u, reserve, 4096u, false, true, t0, t0 + GTASA_3DS_TEXREFILL_COOLDOWN_US));

    const size_t minHeap = GTASA_3DS_TEXREFILL_HEAP_RESERVE + 65536u;
    CHECK(PortTexRefillCanStartRead(0, minHeap, 65536u, false, false, 0u, t0));
    CHECK(!PortTexRefillCanStartRead(1, minHeap, 65536u, false, false, 0u, t0));
    CHECK(!PortTexRefillCanStartRead(0, minHeap - 1u, 65536u, false, false, 0u, t0));
    CHECK(!PortTexRefillCanStartRead(0, minHeap, 65536u, true, false, 0u, t0));
    CHECK(!PortTexRefillCanStartRead(0, minHeap, 65536u, false, true, t0, t0 + 500000u));
    CHECK(PortTexRefillCanStartRead(0, minHeap, 65536u, false, true, t0, t0 + GTASA_3DS_TEXREFILL_COOLDOWN_US));

    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();
    CHECK(PortTexRefillPoolTargetBytes(*queue, 0u, 65536u) == 0u);
    queue->Enqueue(MakeEntry(0, (1u << 24) | 10u, 0u, 32768u));
    queue->Enqueue(MakeEntry(1, (1u << 24) | 40u, 0u, 8192u));
    CHECK(PortTexRefillPoolTargetBytes(*queue, 0u, 4096u) == 0u);
    CHECK(PortTexRefillPoolTargetBytes(*queue, 4096u, 8192u) == 8192u);
    CHECK(PortTexRefillPoolTargetBytes(*queue, 4096u, 65536u) == 40960u);
    CHECK(PortTexRefillPoolTargetBytes(*queue, 8192u, 65536u) == 0u);
    // Multi-item pool target caps at the 256 KiB batch staging budget.
    queue->Init();
    queue->Enqueue(MakeEntry(0, (1u << 24) | 10u, 0u, 160u * 1024u));
    queue->Enqueue(MakeEntry(1, (1u << 24) | 100u, 0u, 160u * 1024u));
    CHECK(PortTexRefillPoolTargetBytes(*queue, 64u * 1024u, 1024u * 1024u) == GTASA_3DS_TEXREFILL_STAGING_BYTES);
    delete queue;
}

size_t gLinearMaxContig;
size_t gLinearAfterDrain;
int gLinearDrainCalls;

bool FakeLinearCanAlloc(size_t bytes)
{
    return gLinearMaxContig >= bytes;
}

bool FakeLinearReleaseDeferred()
{
    gLinearDrainCalls++;
    if (gLinearAfterDrain > gLinearMaxContig) {
        gLinearMaxContig = gLinearAfterDrain;
        return true;
    }
    return false;
}

void CheckLinearReadiness()
{
    PortTexRefillBatch batch;
    memset(&batch, 0, sizeof(batch));
    CHECK(PortTexRefillBatchProbeBytes(batch) == 0u);

    batch.items[0] = MakeEntry(0, (1u << 24) | 10u, 0u, 4096u);
    batch.items[1] = MakeEntry(1, (1u << 24) | 20u, 0u, 65536u);
    batch.items[2] = MakeEntry(2, (1u << 24) | 40u, 0u, 16384u);
    batch.count = 3u;
    CHECK(PortTexRefillBatchProbeBytes(batch) == 65536u);

    // Direct contiguous fit passes without draining deferred releases.
    size_t shortfall = 123u;
    gLinearMaxContig = 65536u;
    gLinearAfterDrain = 65536u;
    gLinearDrainCalls = 0;
    CHECK(PortTexRefillLinearReady(batch, FakeLinearCanAlloc, FakeLinearReleaseDeferred, &shortfall));
    CHECK(shortfall == 0u && gLinearDrainCalls == 0);

    // Fragmentation resolved by draining pending deferred releases succeeds cleanly.
    gLinearMaxContig = 16384u;
    gLinearAfterDrain = 65536u;
    gLinearDrainCalls = 0;
    CHECK(PortTexRefillLinearReady(batch, FakeLinearCanAlloc, FakeLinearReleaseDeferred, &shortfall));
    CHECK(shortfall == 0u && gLinearDrainCalls == 1);

    // Unresolved fragmentation blocks SD read and reports the largest item shortfall.
    gLinearMaxContig = 16384u;
    gLinearAfterDrain = 32768u;
    gLinearDrainCalls = 0;
    CHECK(!PortTexRefillLinearReady(batch, FakeLinearCanAlloc, FakeLinearReleaseDeferred, &shortfall));
    CHECK(shortfall == 65536u && gLinearDrainCalls == 1);
}

struct FakePoolModel {
    size_t poolFree;
    bool poolHeld;
    size_t linearSpareFree;
    size_t maxContigLinear;
    uint32_t allocCalls;
};

bool FakeTryAllocMip(const PortTexMipSpec &spec, bool allowOverBudget, void *user)
{
    FakePoolModel *m = (FakePoolModel *)user;
    m->allocCalls++;
    if (!allowOverBudget) {
        if (m->poolHeld || m->poolFree < spec.bytes)
            return false;
    }
    if (m->linearSpareFree < spec.bytes || m->maxContigLinear < spec.bytes)
        return false;
    return true;
}

void CheckCachedMipFallback()
{
    // Verify ETC1 and ETC1A4 mip offset and chain byte math across square and non-square textures.
    PortTexMipSpec spec;
    const uint32_t full128Etc1 = PortTexEtcChainBytes(PortTexEtcLevel0Bytes(128u, 128u, false), 5u);
    CHECK(full128Etc1 == 8192u + 2048u + 512u + 128u + 32u);
    CHECK(PortTexMipCompute(128u, 128u, 5u, 5u, false, 0u, false, &spec));
    CHECK(spec.width == 128u && spec.height == 128u && spec.levels == 5u && spec.drop == 0u &&
          spec.skipBytes == 0u && spec.bytes == full128Etc1);
    CHECK(PortTexMipCompute(128u, 128u, 5u, 5u, false, 1u, false, &spec));
    CHECK(spec.width == 64u && spec.height == 64u && spec.levels == 4u && spec.drop == 1u &&
          spec.skipBytes == 8192u && spec.bytes == 2720u && spec.skipBytes + spec.bytes == full128Etc1);
    CHECK(PortTexMipCompute(128u, 128u, 5u, 5u, false, 2u, true, &spec));
    CHECK(spec.width == 32u && spec.height == 32u && spec.levels == 1u && spec.drop == 2u &&
          spec.skipBytes == 10240u && spec.bytes == 512u && spec.skipBytes + spec.bytes <= full128Etc1);
    CHECK(PortTexMipCompute(128u, 128u, 5u, 1u, true, 3u, true, &spec));
    CHECK(spec.width == 16u && spec.height == 16u && spec.levels == 1u && spec.drop == 3u &&
          spec.skipBytes == 16384u + 4096u + 1024u && spec.bytes == 256u);
    CHECK(!PortTexMipCompute(128u, 128u, 5u, 5u, false, 5u, false, &spec));
    CHECK(!PortTexMipCompute(8u, 8u, 1u, 1u, false, 1u, false, &spec));

    // Plenty of pool room loads full level 0 in one attempt without touching the fallback reserve.
    FakePoolModel pool = {64u * 1024u, false, 4u * 1024u * 1024u, 4u * 1024u * 1024u, 0u};
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 0u && spec.width == 128u && spec.height == 128u && spec.levels == 5u &&
          !spec.fromReserve && pool.allocCalls == 1u);

    // Partial budget pressure selects the largest mip chain or single mip that fits the remaining pool.
    pool.poolFree = 3000u;
    pool.allocCalls = 0u;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 1u && spec.width == 64u && spec.height == 64u && spec.levels == 4u &&
          spec.bytes == 2720u && !spec.fromReserve);

    pool.poolFree = 2200u;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 1u && spec.width == 64u && spec.height == 64u && spec.levels == 1u &&
          spec.bytes == 2048u && !spec.fromReserve);

    pool.poolFree = 100u;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 4u && spec.width == 8u && spec.height == 8u && spec.levels == 1u &&
          spec.bytes == 32u && !spec.fromReserve);

    // Pool held full (as under texpoolfill) draws a smaller cached mip from the bounded reserve instead of white.
    pool.poolFree = 0u;
    pool.poolHeld = true;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 2u && spec.width == 32u && spec.height == 32u && spec.levels == 1u &&
          spec.bytes == 512u && spec.fromReserve);

    // ETC1A4 texture under a held pool drops to 16x16 (256 B) within the item cap.
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 1u, true, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 3u && spec.width == 16u && spec.height == 16u && spec.levels == 1u &&
          spec.bytes == 256u && spec.fromReserve);

    // Thin non-square texture whose smallest stored mip exceeds the item cap still uses that smallest mip.
    CHECK(PortTexSelectCachedMip(256u, 16u, 2u, 2u, true, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 1u && spec.width == 128u && spec.height == 8u && spec.levels == 1u &&
          spec.bytes == 1024u && spec.fromReserve);

    // Tight remaining fallback reserve steps further down from 32x32 to 16x16 and 8x8, then refuses cleanly.
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, GTASA_3DS_TEX_FALLBACK_RESERVE - 200u,
                                 GTASA_3DS_TEX_FALLBACK_RESERVE, FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 3u && spec.width == 16u && spec.height == 16u && spec.bytes == 128u && spec.fromReserve);

    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, GTASA_3DS_TEX_FALLBACK_RESERVE - 64u,
                                 GTASA_3DS_TEX_FALLBACK_RESERVE, FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 4u && spec.width == 8u && spec.height == 8u && spec.bytes == 32u && spec.fromReserve);

    CHECK(!PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                  GTASA_3DS_TEX_FALLBACK_RESERVE, FakeTryAllocMip, &pool, &spec));

    // Exhausted real linear spare, single-level 8x8 textures, and ETC refusal fall back to white cleanly.
    pool.linearSpareFree = 16u;
    CHECK(!PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                  FakeTryAllocMip, &pool, &spec));
    pool.linearSpareFree = 4u * 1024u * 1024u;
    CHECK(!PortTexSelectCachedMip(8u, 8u, 1u, 1u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                  FakeTryAllocMip, &pool, &spec));
    CHECK(!PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, true, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                  FakeTryAllocMip, &pool, &spec));

    // Fragmented linear memory drops from level 0 to level 1 even when pool budget covers level 0.
    pool.poolHeld = false;
    pool.poolFree = 64u * 1024u;
    pool.maxContigLinear = 4096u;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, 0u, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    CHECK(spec.drop == 1u && spec.width == 64u && spec.height == 64u && spec.levels == 4u && !spec.fromReserve);
}

struct MockRaster {
    uint16_t logicalW;
    uint16_t logicalH;
    uint16_t gpuW;
    uint16_t gpuH;
    uint8_t gpuLevels;
    uint32_t gpuBytes;
    bool allocated;
    bool levelsDropped;
    bool substituted;
    bool fromReserve;
    int32_t refillSlot;
    uint32_t gaveUpCalls;
};

void MockOnMove(void *raster, int32_t slot, void *)
{
    ((MockRaster *)raster)->refillSlot = slot;
}

void MockOnGiveUp(void *raster, void *)
{
    MockRaster *r = (MockRaster *)raster;
    r->refillSlot = -1;
    r->gaveUpCalls++;
}

void CheckPromotionAndAttemptLimit()
{
    PortTexRefillQueue *queue = new PortTexRefillQueue;
    queue->Init();

    // Load a 128x128 ETC1 texture while the pool is held full; it draws from 32x32 and queues level-0 refill.
    const uint32_t fullBytes = PortTexEtcChainBytes(PortTexEtcLevel0Bytes(128u, 128u, false), 5u);
    FakePoolModel pool = {0u, true, 2u * 1024u * 1024u, 2u * 1024u * 1024u, 0u};
    size_t reserveUsed = 0u;
    PortTexMipSpec spec;
    CHECK(PortTexSelectCachedMip(128u, 128u, 5u, 5u, false, false, reserveUsed, GTASA_3DS_TEX_FALLBACK_RESERVE,
                                 FakeTryAllocMip, &pool, &spec));
    MockRaster r0;
    memset(&r0, 0, sizeof(r0));
    r0.logicalW = 128u;
    r0.logicalH = 128u;
    r0.gpuW = spec.width;
    r0.gpuH = spec.height;
    r0.gpuLevels = spec.levels;
    r0.gpuBytes = spec.bytes;
    r0.allocated = true;
    r0.levelsDropped = spec.drop > 0u;
    r0.substituted = spec.drop > 0u;
    r0.fromReserve = spec.fromReserve;
    if (r0.fromReserve)
        reserveUsed += r0.gpuBytes;
    CHECK(r0.allocated && r0.levelsDropped && r0.substituted && r0.gpuW == 32u && r0.gpuH == 32u);

    PortTexRefillEntry entry;
    memset(&entry, 0, sizeof(entry));
    entry.raster = &r0;
    entry.cdPosn = (1u << 24) | 20u;
    entry.bytes = fullBytes;
    entry.width = 128u;
    entry.height = 128u;
    entry.levels = 5u;
    r0.refillSlot = queue->Enqueue(entry);
    CHECK(r0.refillSlot == 0 && queue->entries[0].attempts == 0u);

    // Waiting while pool room stays zero does not build a batch or consume retry attempts.
    PortTexRefillBatch batch;
    for (int i = 0; i < 10; i++)
        CHECK(!PortTexRefillBuildBatch(*queue, 0u, 1024u * 1024u, &batch));
    CHECK(queue->count == 1u && queue->entries[0].attempts == 0u && queue->gaveUp == 0u);

    // Once pool room returns, the texture promotes back to full level 0 and releases fallback reserve.
    CHECK(PortTexRefillBuildBatch(*queue, 64u * 1024u, 1024u * 1024u, &batch));
    CHECK(batch.count == 1u && batch.items[0].raster == &r0 && batch.items[0].bytes == fullBytes);
    if (r0.fromReserve) {
        reserveUsed -= r0.gpuBytes;
        r0.fromReserve = false;
    }
    r0.gpuW = batch.items[0].width;
    r0.gpuH = batch.items[0].height;
    r0.gpuLevels = batch.items[0].levels;
    r0.gpuBytes = batch.items[0].bytes;
    r0.levelsDropped = false;
    r0.substituted = false;
    r0.refillSlot = -1;
    CHECK(queue->RemoveSlot(batch.itemSlots[0], MockOnMove, NULL));
    CHECK(queue->count == 0u && reserveUsed == 0u && r0.gpuW == 128u && r0.gpuH == 128u && r0.gpuLevels == 5u &&
          !r0.levelsDropped && !r0.substituted);

    // Permanent refill apply failure stops cleanly after GTASA_3DS_TEXREFILL_MAX_ATTEMPTS.
    MockRaster rFail;
    memset(&rFail, 0, sizeof(rFail));
    rFail.logicalW = 128u;
    rFail.logicalH = 128u;
    rFail.gpuW = 32u;
    rFail.gpuH = 32u;
    rFail.allocated = true;
    rFail.levelsDropped = true;
    rFail.substituted = true;
    entry.raster = &rFail;
    rFail.refillSlot = queue->Enqueue(entry);
    CHECK(rFail.refillSlot == 0);
    for (uint8_t attempt = 1u; attempt < GTASA_3DS_TEXREFILL_MAX_ATTEMPTS; attempt++) {
        CHECK(!queue->NoteAttemptFailed((uint32_t)rFail.refillSlot, MockOnMove, MockOnGiveUp, NULL));
        CHECK(queue->count == 1u && queue->entries[0].attempts == attempt && queue->gaveUp == 0u &&
              rFail.refillSlot == 0 && rFail.gaveUpCalls == 0u);
    }
    CHECK(queue->NoteAttemptFailed((uint32_t)rFail.refillSlot, MockOnMove, MockOnGiveUp, NULL));
    CHECK(queue->count == 0u && queue->gaveUp == 1u && rFail.refillSlot == -1 && rFail.gaveUpCalls == 1u);
    CHECK(rFail.allocated && rFail.levelsDropped && rFail.gpuW == 32u);
    CHECK(!PortTexRefillBuildBatch(*queue, 64u * 1024u, 1024u * 1024u, &batch));

    // Mixed linear shortfall only penalizes oversized entries so smaller entries promote once the blocker drops.
    queue->Init();
    MockRaster rBig, rSmall;
    memset(&rBig, 0, sizeof(rBig));
    memset(&rSmall, 0, sizeof(rSmall));
    PortTexRefillEntry eBig = entry;
    eBig.raster = &rBig;
    eBig.cdPosn = (1u << 24) | 10u;
    eBig.bytes = 65536u;
    PortTexRefillEntry eSmall = entry;
    eSmall.raster = &rSmall;
    eSmall.cdPosn = (1u << 24) | 50u;
    eSmall.bytes = 4096u;
    rBig.refillSlot = queue->Enqueue(eBig);
    rSmall.refillSlot = queue->Enqueue(eSmall);
    gLinearMaxContig = 16384u;
    gLinearAfterDrain = 16384u;
    for (uint8_t attempt = 1u; attempt <= GTASA_3DS_TEXREFILL_MAX_ATTEMPTS; attempt++) {
        CHECK(PortTexRefillBuildBatch(*queue, 256u * 1024u, 2u * 1024u * 1024u, &batch));
        CHECK(batch.count == 2u);
        size_t shortfall = 0u;
        CHECK(!PortTexRefillLinearReady(batch, FakeLinearCanAlloc, FakeLinearReleaseDeferred, &shortfall));
        CHECK(shortfall == 65536u);
        uint32_t removed = PortTexRefillNoteBatchFailed(*queue, batch, 0u, shortfall, MockOnMove, MockOnGiveUp, NULL);
        CHECK(removed == (attempt == GTASA_3DS_TEXREFILL_MAX_ATTEMPTS ? 1u : 0u));
    }
    CHECK(queue->count == 1u && queue->gaveUp == 1u && rBig.refillSlot == -1 && rBig.gaveUpCalls == 1u);
    CHECK(rSmall.refillSlot == 0 && queue->entries[0].raster == &rSmall && queue->entries[0].attempts == 0u);
    CHECK(PortTexRefillBuildBatch(*queue, 256u * 1024u, 2u * 1024u * 1024u, &batch));
    size_t smallShortfall = 123u;
    CHECK(PortTexRefillLinearReady(batch, FakeLinearCanAlloc, FakeLinearReleaseDeferred, &smallShortfall));
    CHECK(smallShortfall == 0u && batch.count == 1u && batch.items[0].raster == &rSmall);

    // Full-batch read failures drop every item after the attempt cap even as swap-removal shifts slots.
    queue->Init();
    MockRaster rA, rB;
    memset(&rA, 0, sizeof(rA));
    memset(&rB, 0, sizeof(rB));
    eSmall.raster = &rA;
    eSmall.cdPosn = (1u << 24) | 10u;
    rA.refillSlot = queue->Enqueue(eSmall);
    eSmall.raster = &rB;
    eSmall.cdPosn = (1u << 24) | 14u;
    rB.refillSlot = queue->Enqueue(eSmall);
    for (uint8_t attempt = 1u; attempt <= GTASA_3DS_TEXREFILL_MAX_ATTEMPTS; attempt++) {
        CHECK(PortTexRefillBuildBatch(*queue, 256u * 1024u, 2u * 1024u * 1024u, &batch));
        CHECK(batch.count == 2u);
        uint32_t removed = PortTexRefillNoteBatchFailed(*queue, batch, 0u, 0u, MockOnMove, MockOnGiveUp, NULL);
        CHECK(removed == (attempt == GTASA_3DS_TEXREFILL_MAX_ATTEMPTS ? 2u : 0u));
    }
    CHECK(queue->count == 0u && queue->gaveUp == 2u && rA.refillSlot == -1 && rB.refillSlot == -1);
    CHECK(rA.gaveUpCalls == 1u && rB.gaveUpCalls == 1u);

    delete queue;
}

} // namespace

int main()
{
    CheckLocationCalculation();
    CheckQueueAndSwapRemove();
    CheckQueueBound1024();
    CheckStalePointerProtection();
    CheckBatchCoalescingAndOffsets();
    CheckGatingAndBudget();
    CheckLinearReadiness();
    CheckCachedMipFallback();
    CheckPromotionAndAttemptLimit();
    if (gFailures != 0) {
        fprintf(stderr, "texrefill_3ds_test: %d failure(s)\n", gFailures);
        return 1;
    }
    return 0;
}
