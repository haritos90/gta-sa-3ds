#ifndef GTASA_3DS_MEMORY_H
#define GTASA_3DS_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#ifndef PORT_MEMORY_USE_HEADER
#if defined(__3DS__) && !defined(GTASA_3DS_COUNTERS) && !defined(GTASA_3DS_TEST_HARNESS)
#define PORT_MEMORY_USE_HEADER 0
#else
#define PORT_MEMORY_USE_HEADER 1
#endif
#endif

#define GTASA_3DS_STATIC_IMAGE_BUDGET (12 * 1024 * 1024)
#define GTASA_3DS_MAIN_STACK_SIZE (256 * 1024)
#define GTASA_3DS_HEAP_BUDGET (48 * 1024 * 1024)
// Unclaimed sbrk headroom below which the guard trims and may pause capture.
#define GTASA_3DS_HEAP_HEADROOM_LOW (3u * 1024u * 1024u)
// Unclaimed sbrk headroom required to resume geometry cache capture after pressure.
#define GTASA_3DS_HEAP_HEADROOM_RESUME (4u * 1024u * 1024u)
#define GTASA_3DS_LINEAR_HEAP_SIZE (60 * 1024 * 1024)
// Maximum streaming pool budget; smaller memory grants scale this down.
#define GTASA_3DS_STREAMING_MEMORY_BUDGET (22 * 1024 * 1024)
#define GTASA_3DS_STREAMING_BUFFER_SECTORS 1536
#define GTASA_3DS_DECODER_BUDGET (4 * 1024 * 1024)
#define GTASA_3DS_DECODER_STACK_SIZE (128 * 1024)
#define GTASA_3DS_WORKER_STACK_SIZE (64 * 1024)
#define GTASA_3DS_MIXER_STACK_SIZE (16 * 1024)
// Skinning workers only run shallow call stacks.
#define GTASA_3DS_SKIN_STACK_SIZE (16 * 1024)
#define GTASA_3DS_WORKER_STACK_BUDGET (512 * 1024)
#define GTASA_3DS_AUDIO_OUTPUT_FRAMES 512
// Six buffers provide a 93.9 ms NDSP queue at 32728 Hz.
#define GTASA_3DS_AUDIO_OUTPUT_BUFFERS 6
// One stream, 23 static channels, and a stop fade for each of the 24.
#define GTASA_3DS_AUDIO_MAX_BUFFERS 48
#define GTASA_3DS_AUDIO_MAX_BUFFER_BYTES (1024 * 1024)
#define GTASA_3DS_AUDIO_PCM_BUDGET (4 * 1024 * 1024)
// Buffer creation flag skipping zero-fill when the caller writes every byte.
#define GTASA_3DS_DSBCAPS_UNCLEARED 0x80000000u
// Each 96 KiB stream slot holds 512 ms of 48 kHz stereo audio.
#define GTASA_3DS_AUDIO_STREAM_SLOT_SIZE 0x18000
// Maximum texture pool budget; smaller memory grants scale this down.
#define GTASA_3DS_TEXTURE_BUDGET (34 * 1024 * 1024)
// Texture pool headroom reserved for non-streamed textures.
#define GTASA_3DS_TEXTURE_POOL_RESERVE (1024 * 1024)
// Minimum free linear memory kept available outside the texture pool.
#define GTASA_3DS_LINEAR_SPARE (8 * 1024 * 1024)
#define GTASA_3DS_LINEAR_SPARE_COMPACT (4 * 1024 * 1024)
#define GTASA_3DS_LOCKED_TEXTURE_BUDGET (8 * 1024 * 1024)
#define GTASA_3DS_TEXTURE_CONVERSION_BUDGET (4 * 1024 * 1024)
#define GTASA_3DS_RENDER_TARGET_BUDGET (3 * 1024 * 1024)
// Heap block given back when a caller that cannot go on finds no memory.
#define GTASA_3DS_HEAP_RESCUE_RESERVE (128 * 1024)
// Block that the heap guard keeps available, since a free total may lie in pieces.
#define GTASA_3DS_HEAP_LARGE_BLOCK (512 * 1024)
// Contiguous free block required before resuming geometry cache capture after pressure.
#define GTASA_3DS_HEAP_RESUME_BLOCK (1024u * 1024u)
// Total free app heap margins for pausing and resuming geometry capture on pinned arenas.
#define GTASA_3DS_HEAP_FREE_PAUSE_MIN (6u * 1024u * 1024u)
#define GTASA_3DS_HEAP_FREE_RESUME_MIN (8u * 1024u * 1024u)
#define GTASA_3DS_HEAP_FREE_PAUSE_MIN_COMPACT (4608u * 1024u)
#define GTASA_3DS_HEAP_FREE_RESUME_MIN_COMPACT (6u * 1024u * 1024u)
// Soft app-heap free reserves and full-grant ceiling for proactive streaming eviction.
#define GTASA_3DS_HEAP_SOFT_RESERVE (9u * 1024u * 1024u)
#define GTASA_3DS_HEAP_SOFT_RESERVE_COMPACT (6u * 1024u * 1024u)
#define GTASA_3DS_HEAP_SOFT_CEILING_MAX (42u * 1024u * 1024u)

// What a caller of PortMemoryMalloc does when the heap has no room.
enum PortMemoryNeed {
    // Uses the block without a check; game code passes 0 by default
    PORT_MEMORY_REQUIRED = 0,
    // Checks for NULL and goes on without the block
    PORT_MEMORY_OPTIONAL = 1,
    // Gives up its load, which streaming requests again
    PORT_MEMORY_RETRIED = 2,
    // operator new, which must not return NULL
    PORT_MEMORY_NEW = 3
};

struct PortWorkerStackWatermark {
    unsigned char *bottom;
    unsigned char *entry;
    size_t measured;
    size_t reserve;
};

struct PortMemoryUsage {
    size_t freeHeap;
    size_t freeLinear;
    size_t freeVram;
    size_t streamingResident;
    size_t streamingBuffers;
    size_t streamingBudget;
    // Texture pool: in use, awaiting release, limit
    size_t textureUsed;
    size_t textureQueued;
    size_t textureBudget;
    unsigned int failedAllocations;
    unsigned int degradedTextures;
    size_t degradedBytes;
    unsigned int substitutedNow;
};

#ifdef __cplusplus
extern "C" {
#endif

void PortMemoryInit();
void PortMemorySnapshot(const char *stage);
// Batched snapshot logged periodically without scanning the main stack.
void PortMemoryReport(const char *stage);
// Scan the main stack watermark at key lifecycle checkpoints.
void PortMemoryStackCheck();
void PortMemoryGetUsage(PortMemoryUsage *usage);

unsigned int PortMemoryCapStreamingBuffer(unsigned int sectors);
void PortMemoryStreamingBufferAlloc(size_t bytes);
void PortMemoryStreamingBufferFree(size_t bytes);
void PortMemoryStreamingResident(int bytes);

void PortMemoryDecoderEnter();
void PortMemoryDecoderLeave();

int PortMemoryWorkerStackAlloc(size_t bytes);
void PortMemoryWorkerStackFree(size_t bytes);
void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *watermark, size_t stackBytes);
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *watermark);
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *watermark);

void PortMemorySetBudgets(size_t texture, size_t streaming);
size_t PortMemoryTextureBudget();
size_t PortMemoryStreamingBudget();
// Texture storage awaiting deferred release
void PortMemoryTextureQueued(size_t bytes);
void PortMemoryTextureDequeued(size_t bytes);
// Remaining texture pool budget treating queued deferred frees as available, capped by linear room.
size_t PortMemoryTexturePoolFree();
// Minimum free linear memory floor for the active linear heap size.
size_t PortMemoryLinearSpare();
// Free linear memory above the spare threshold, including bytes pending deferred GPU release.
size_t PortMemoryLinearRoom();
// Accumulate and drain linear allocation shortfalls within a frame before streaming updates.
void PortMemoryLinearShortfall(size_t bytes);
size_t PortMemoryTakeLinearShortfall();

void PortMemoryTextureAlloc(size_t bytes, int onVram);
void PortMemoryTextureFree(size_t bytes, int onVram);
void PortMemoryTextureDegraded(size_t bytes);
void PortMemoryTextureSubstituted(int delta);
void PortMemoryRasterAlloc(size_t bytes);
void PortMemoryRasterFree(size_t bytes);
void PortMemoryRenderTargetAlloc(size_t bytes);
void PortMemoryRenderTargetFree(size_t bytes);
uint32_t linearSpaceFree(void);

#ifdef __cplusplus
}

// Allocate for a caller of the given PortMemoryNeed; only a failure costs more than malloc.
void *PortMemoryMalloc(size_t size, uint32_t need);
// Take the rescue reserve again when it was given back; main thread only:
// - while no block of its size is free, evictOne removes up to eight files for it
void PortMemoryReserveRefill(bool (*evictOne)(void *) = NULL, bool (*releaseDeferred)(void *) = NULL);
// Give the rescue reserve back to the heap; returns false when it is already gone.
bool PortMemoryReserveRelease();
// Return true when the decoder budget, not the heap, refuses this size on this thread.
bool PortMemoryDecoderRefuses(size_t bytes);
// Bytes in live wrapped allocations.
size_t PortMemoryHeapUsed();
// Failed heap allocations since start-up, and the size of the last one.
uint32_t PortMemoryFailedCount(size_t *lastBytes);
#ifdef GTASA_3DS_TEST_HARNESS
// Take all heap except keepBytes; returns the bytes taken by this call.
size_t PortMemoryTestFill(size_t keepBytes);
// Give back all that PortMemoryTestFill has taken; returns its bytes.
size_t PortMemoryTestFree();
// Hold texture pool free room at zero for durationMs milliseconds (0 clears).
size_t PortMemoryTestPoolFillForMs(uint32_t durationMs);
// Return true while a test texture-pool hold is active, clearing it once expired.
bool PortMemoryTestPoolHeld();
// Return true once after an active test texture-pool hold expires.
bool PortMemoryTestPoolPollExpired();
#endif

// Return true when linear RAM can satisfy a 128-byte-aligned contiguous allocation.
bool PortMemoryLinearCanAlloc(size_t bytes);
// Drain accumulated linear shortfall bytes and return the largest single failed allocation.
size_t PortMemoryDrainLinearShortfall(size_t *largestOut);
// Evict LRU assets and drain deferred frees until room and contiguous probe succeed.
bool PortMemoryRecoverLinearSpace(size_t needBytes, size_t probeBytes, bool (*evictOne)(void *),
                                  bool (*releaseDeferred)(void *), void *user);
// Return unclaimed sbrk heap headroom remaining below the effective process heap ceiling.
size_t PortMemoryHeapUnclaimed();
// Release free top-of-heap arena space back to sbrk; returns true if arena shrank.
bool PortMemoryHeapTrim();
// Trim heap and evict LRU models below low sbrk headroom or above the soft ceiling:
// - pause capture below the low headroom margin and resume only above the wider hysteresis margin
bool PortMemoryRecoverHeapHeadroom(bool *capturePausedInOut, bool (*evictOne)(void *),
                                   bool (*releaseDeferred)(void *), void *user);
// Return the active app-heap soft ceiling scaled to the process heap grant.
size_t PortMemoryHeapSoftCeiling();
// Return bytes by which app heap plus pendingBytes exceeds the soft ceiling.
size_t PortMemoryAppHeapPressureBytes(size_t pendingBytes = 0);
// Refresh cached arena overhead from one mallinfo snapshot before soft eviction.
void PortMemoryRefreshHeapOverhead();
// Signal that an app-heap allocation failed so the headroom guard runs promptly.
void PortMemoryNoteHeapPressure();
// Return true when an app-heap failure requested an immediate headroom guard pass.
bool PortMemoryHeapPressureDue();
// Reclaim pending deferred GPU releases between frames; returns false if none pending.
bool PortRenderReleaseDeferred();
struct PortMallocLockStats {
    uint32_t slowWaits;
    uint32_t maxWaitUs;
    uint64_t totalSlowUs;
};
// Return main-thread allocator lock wait statistics exceeding two milliseconds.
void PortMemoryMallocLockStatsGet(PortMallocLockStats *out);
#ifndef __3DS__
// Install a host-test callback overriding contiguous linear allocation probes.
void PortMemorySetHostLinearCanAlloc(bool (*hook)(size_t bytes));
// Install a host-test callback overriding unclaimed sbrk heap headroom queries.
void PortMemorySetHostHeapUnclaimed(size_t (*hook)());
// Install a host-test callback overriding heap trim reclamation.
void PortMemorySetHostHeapTrim(bool (*hook)());
// Install a host-test callback overriding usable-size queries for headerless accounting.
void PortMemorySetHostUsableSize(size_t (*hook)(void *memory));
// Host-test entry points exercising the production headerless allocator path.
void *PortMemoryHostHeaderlessMalloc(size_t size);
void *PortMemoryHostHeaderlessCalloc(size_t count, size_t size);
void *PortMemoryHostHeaderlessMemalign(size_t alignment, size_t size);
void *PortMemoryHostHeaderlessRealloc(void *memory, size_t size);
void PortMemoryHostHeaderlessFree(void *memory);
void *PortMemoryHostHeaderlessMallocR(void *reent, size_t size);
void *PortMemoryHostHeaderlessCallocR(void *reent, size_t count, size_t size);
void *PortMemoryHostHeaderlessMemalignR(void *reent, size_t alignment, size_t size);
void *PortMemoryHostHeaderlessReallocR(void *reent, void *memory, size_t size);
void PortMemoryHostHeaderlessFreeR(void *reent, void *memory);
void PortMemoryHostRecordMallocLockWait(uint64_t elapsedTicks, bool mainThread);
void PortMemoryHostResetMallocLockStats();
void PortMemoryHostResetHeadroomState();
#endif

class PortMemoryDecoderScope
{
public:
    PortMemoryDecoderScope() { PortMemoryDecoderEnter(); }
    ~PortMemoryDecoderScope() { PortMemoryDecoderLeave(); }
};
#endif

#endif
