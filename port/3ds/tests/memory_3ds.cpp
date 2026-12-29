#include "memory_3ds.h"
#include "gpu_release_3ds.h"
#include "heap_rescue_3ds.h"

#include <3ds.h>
#include <malloc.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct _reent;

extern "C" {
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *memory, size_t size);
void __wrap_free(void *memory);
void *__wrap_memalign(size_t alignment, size_t size);
void *__wrap__malloc_r(struct _reent *reent, size_t size);
void *__wrap__calloc_r(struct _reent *reent, size_t count, size_t size);
void *__wrap__realloc_r(struct _reent *reent, void *memory, size_t size);
void *__wrap__memalign_r(struct _reent *reent, size_t alignment, size_t size);
void __wrap__free_r(struct _reent *reent, void *memory);
char __start__[1];
char __end__[1];
const size_t __tdata_align = 8;
unsigned char *portMainStackBottom;
unsigned char *portMainStackTop;
}

// Mach-O targets prefix C linkage symbols with a leading underscore
#ifdef __APPLE__
asm(".globl ___tls_start\n"
    ".globl ___tls_end\n"
    "___tls_start:\n"
    ".space 64\n"
    "___tls_end:\n");
#else
asm(".section .bss\n"
    ".globl __tls_start\n"
    ".globl __tls_end\n"
    "__tls_start:\n"
    ".space 64\n"
    "__tls_end:\n"
    ".previous\n");
#endif

namespace {

const size_t STRUCT_BYTES = 256;
const size_t TLS_BYTES = 64;
const size_t STACK_BYTES = 16 * 1024;
const size_t TOTAL_BYTES = STRUCT_BYTES + STACK_BYTES + TLS_BYTES;
const unsigned char SENTINEL = 0x5a;
int failures;
char lastEvent[512];
char heapEvent[512];
char streamingEvent[512];
char rendererEvent[512];
char decoderEvent[512];
// Track live allocator base pointers and detect invalid or nested frees
void *liveBases[64];
size_t liveBaseCount;
struct HostAllocSize {
    void *ptr;
    size_t usable;
};
HostAllocSize hostAllocSizes[64];
size_t hostAllocSizeCount;
size_t hostCallocFallbackUsable;
size_t hostMallocLastSize;
bool hostReallocNestedHeaderless;
int badFreeCount;
int freeRCount;
void *nestedFreeProbe;
int nestedFreeHits;
size_t hostMemalignLastSize;
bool hostReallocForceFail;
bool hostMallocForceFail;
// Largest block that the simulated heap can serve, however much is free in total
size_t hostMallocLimit = SIZE_MAX;
int hostMallocCalls;
int rescueCalls;
size_t rescueSize;
uint32_t rescueNeed;
void *rescueAnswer;
uint32_t hostReallocObservedMagic;
size_t fakeMallinfoArena = 1024 * 1024;
size_t fakeMallinfoUordblks = 0;
size_t fakeMallinfoFordblks = 12345;
u32 fakeHeapSize = 56 * 1024 * 1024;

size_t AlignUsableSize(size_t size)
{
    size_t aligned = (size + 7u) & ~(size_t)7u;
    return aligned < 8u ? 8u : aligned;
}

void RecordHostUsable(void *ptr, size_t usable)
{
    if (!ptr)
        return;
    for (size_t i = 0; i < hostAllocSizeCount; i++) {
        if (hostAllocSizes[i].ptr == ptr) {
            hostAllocSizes[i].usable = usable;
            return;
        }
    }
    if (hostAllocSizeCount < sizeof(hostAllocSizes) / sizeof(hostAllocSizes[0])) {
        hostAllocSizes[hostAllocSizeCount].ptr = ptr;
        hostAllocSizes[hostAllocSizeCount].usable = usable;
        hostAllocSizeCount++;
    }
}

void RemoveHostUsable(void *ptr)
{
    for (size_t i = 0; i < hostAllocSizeCount; i++) {
        if (hostAllocSizes[i].ptr == ptr) {
            hostAllocSizes[i] = hostAllocSizes[--hostAllocSizeCount];
            return;
        }
    }
}

size_t HostUsableSize(void *ptr)
{
    if (!ptr)
        return 0;
    for (size_t i = 0; i < hostAllocSizeCount; i++) {
        if (hostAllocSizes[i].ptr == ptr)
            return hostAllocSizes[i].usable;
    }
    return hostCallocFallbackUsable;
}

void TrackLiveBase(void *ptr)
{
    if (ptr && liveBaseCount < sizeof(liveBases) / sizeof(liveBases[0]))
        liveBases[liveBaseCount++] = ptr;
}

bool UntrackLiveBase(void *ptr)
{
    for (size_t i = 0; i < liveBaseCount; i++) {
        if (liveBases[i] == ptr) {
            liveBases[i] = liveBases[--liveBaseCount];
            return true;
        }
    }
    return false;
}

#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

void CheckRange(const unsigned char *memory, size_t size, unsigned char expected)
{
    for (size_t i = 0; i < size; i++)
        CHECK(memory[i] == expected);
}

void TestMainWatermark()
{
    static unsigned char stack[STACK_BYTES];
    memset(stack, 0xa5, sizeof(stack));
    portMainStackBottom = stack;
    portMainStackTop = stack + sizeof(stack);

    PortMemorySnapshot("main-empty");
    CHECK(strstr(lastEvent, "mainUsed=0 mainHW=0 mainSize=16384") != NULL);
    stack[sizeof(stack) - 4096] = 0;
    PortMemorySnapshot("main-partial");
    CHECK(strstr(lastEvent, "mainUsed=4096 mainHW=4096 mainSize=16384") != NULL);
    // Periodic reports reuse last stack watermark scan until re-checked
    stack[sizeof(stack) - 8192] = 0;
    PortMemoryReport("main-periodic");
    CHECK(strstr(lastEvent, "mainUsed=4096 mainHW=4096 mainSize=16384") != NULL);
    PortMemoryStackCheck();
    PortMemoryReport("main-checked");
    CHECK(strstr(lastEvent, "mainUsed=8192 mainHW=8192 mainSize=16384") != NULL);
    stack[0] = 0;
    PortMemorySnapshot("main-full");
    CHECK(strstr(lastEvent, "mainUsed=16384 mainHW=16384 mainSize=16384") != NULL);
    portMainStackBottom = NULL;
    portMainStackTop = NULL;
}

void TestWorkerWatermarks()
{
    PortWorkerStackWatermark watermark;
    PortMemoryWorkerStackPrepare(&watermark, STACK_BYTES);
    unsigned char *memory = (unsigned char *)__wrap_memalign(8, TOTAL_BYTES);
    CHECK(memory != NULL);
    CHECK(watermark.bottom == memory + STRUCT_BYTES);
    CHECK(watermark.entry == memory + STRUCT_BYTES + STACK_BYTES);
    CHECK(watermark.measured == STACK_BYTES);
    CHECK(watermark.reserve == 0);
    CheckRange(memory, STRUCT_BYTES, SENTINEL);
    CheckRange(watermark.bottom, STACK_BYTES, 0xa5);
    CheckRange(watermark.entry, TLS_BYTES, SENTINEL);
    watermark.bottom[0] = SENTINEL;
    CHECK(PortMemoryWorkerStackLeave(&watermark) == STACK_BYTES);
    __wrap_free(memory);

    PortMemoryWorkerStackPrepare(&watermark, STACK_BYTES);
    memory = (unsigned char *)__wrap_memalign(8, TOTAL_BYTES);
    CHECK(memory != NULL);
    watermark.entry[-4096] = 0;
    CHECK(PortMemoryWorkerStackLeave(&watermark) == 4096);
    PortMemorySnapshot("host-test");
    CHECK(strstr(lastEvent, "usedLast=4096 usedHW=16384") != NULL);
    __wrap_free(memory);

    PortMemoryWorkerStackPrepare(&watermark, STACK_BYTES);
    PortMemoryWorkerStackCancel(&watermark);
    memory = (unsigned char *)__wrap_memalign(8, TOTAL_BYTES);
    CHECK(memory != NULL);
    CHECK(watermark.bottom == NULL);
    CheckRange(memory, TOTAL_BYTES, SENTINEL);
    CHECK(PortMemoryWorkerStackLeave(&watermark) == 0);
    __wrap_free(memory);
}

void TestReservationBudgets()
{
    const size_t referenceHeapSize = (124 - 8 - 60) * 1024 * 1024;
    CHECK(referenceHeapSize == 56 * 1024 * 1024);
    CHECK(GTASA_3DS_LINEAR_HEAP_SIZE == 60 * 1024 * 1024);
    CHECK(GTASA_3DS_TEXTURE_BUDGET == 34 * 1024 * 1024);
    CHECK(GTASA_3DS_STREAMING_MEMORY_BUDGET == 22 * 1024 * 1024);
    CHECK(GTASA_3DS_LINEAR_SPARE == 8 * 1024 * 1024);
    CHECK(GTASA_3DS_HEAP_BUDGET + GTASA_3DS_MAIN_STACK_SIZE <= referenceHeapSize);
    CHECK(GTASA_3DS_STREAMING_MEMORY_BUDGET + GTASA_3DS_DECODER_BUDGET +
              GTASA_3DS_AUDIO_PCM_BUDGET + GTASA_3DS_LOCKED_TEXTURE_BUDGET +
              GTASA_3DS_TEXTURE_CONVERSION_BUDGET + GTASA_3DS_WORKER_STACK_BUDGET <=
          GTASA_3DS_HEAP_BUDGET);
    CHECK(GTASA_3DS_TEXTURE_BUDGET +
              GTASA_3DS_AUDIO_OUTPUT_FRAMES * GTASA_3DS_AUDIO_OUTPUT_BUFFERS * 4 + 256 * 1024 <=
          GTASA_3DS_LINEAR_HEAP_SIZE);
    CHECK(GTASA_3DS_TEXTURE_BUDGET + GTASA_3DS_LINEAR_SPARE <= GTASA_3DS_LINEAR_HEAP_SIZE);
    PortMemorySnapshot("reservations");
    CHECK(strstr(heapEvent, "heapSize=58720256 linearSize=62914560") != NULL);
    CHECK(strstr(heapEvent, "/50331648") != NULL);
    CHECK(strstr(streamingEvent, "residentHW=0/23068672") != NULL);
    CHECK(strstr(rendererEvent, "textureHW=0/35651584") != NULL);
}

void TestAllocator()
{
    unsigned char *memory = (unsigned char *)__wrap_malloc(100);
    CHECK(memory != NULL);
    memset(memory, 0x33, 100);
    memory = (unsigned char *)__wrap_realloc(memory, 200);
    CHECK(memory != NULL);
    for (int i = 0; i < 100; i++)
        CHECK(memory[i] == 0x33);
    __wrap_free(memory);

    unsigned char *zeroed = (unsigned char *)__wrap_calloc(32, 4);
    CHECK(zeroed != NULL);
    for (int i = 0; i < 128; i++)
        CHECK(zeroed[i] == 0);
    __wrap_free(zeroed);

    void *aligned = __wrap_memalign(64, 333);
    CHECK(aligned != NULL);
    CHECK(((uintptr_t)aligned & 63) == 0);
    __wrap_free(aligned);

    CHECK(PortMemoryCapStreamingBuffer(1536) == 1536);
    CHECK(PortMemoryCapStreamingBuffer(1537) == 1536);

    PortMemoryStreamingResident(2048);
    PortMemoryStreamingBufferAlloc(4096);
    PortMemoryTextureDegraded(4096);
    PortMemoryTextureDegraded(1024);
    PortMemoryUsage usage;
    PortMemoryGetUsage(&usage);
    CHECK(usage.degradedTextures == 2);
    CHECK(usage.degradedBytes == 5120);
    size_t mainStack = portMainStackTop > portMainStackBottom && portMainStackBottom
                           ? (size_t)(portMainStackTop - portMainStackBottom) : 0;
    CHECK(usage.freeHeap == 55 * 1024 * 1024 - mainStack + 12345);
    CHECK(usage.freeLinear == 60 * 1024 * 1024);
    CHECK(usage.freeVram == 4 * 1024 * 1024);
    CHECK(usage.streamingResident == 2048);
    CHECK(usage.streamingBuffers == 4096);
    PortMemoryStreamingBufferFree(4096);

    PortMemoryDecoderEnter();
    void *decoder = __wrap_malloc(3 * 1024 * 1024);
    CHECK(decoder != NULL);
    errno = 0;
    CHECK(__wrap_malloc(2 * 1024 * 1024) == NULL);
    CHECK(errno == ENOMEM);
    __wrap_free(decoder);
    PortMemoryDecoderLeave();
}

}  // namespace

// Simulate newlib free routing through _free_r and validate live base pointers
extern "C" void *hostMalloc(size_t size)
{
    hostMallocCalls++;
    if (hostMallocForceFail || size > hostMallocLimit)
        return NULL;
    hostMallocLastSize = size;
    void *memory = malloc(size);
    TrackLiveBase(memory);
    RecordHostUsable(memory, AlignUsableSize(size));
    return memory;
}

extern "C" void *hostMemalign(size_t alignment, size_t size)
{
    hostMemalignLastSize = size;
    void *memory = NULL;
    if (posix_memalign(&memory, alignment, size) != 0)
        return NULL;
    memset(memory, SENTINEL, size);
    TrackLiveBase(memory);
    RecordHostUsable(memory, AlignUsableSize(size));
    return memory;
}

extern "C" void *hostRealloc(void *memory, size_t size)
{
    hostReallocObservedMagic = memory ? *(const uint32_t *)memory : 0xffffffffu;
    if (hostReallocForceFail)
        return NULL;
    if (memory && !UntrackLiveBase(memory))
        badFreeCount++;
    if (nestedFreeProbe) {
        if (hostReallocNestedHeaderless)
            PortMemoryHostHeaderlessFreeR(NULL, nestedFreeProbe);
        else
            __wrap__free_r(NULL, nestedFreeProbe);
    }
    size_t oldUsable = memory ? HostUsableSize(memory) : 0;
    if (memory)
        RemoveHostUsable(memory);
    void *replacement = realloc(memory, size);
    if (replacement) {
        TrackLiveBase(replacement);
        RecordHostUsable(replacement, AlignUsableSize(size));
    } else if (memory) {
        TrackLiveBase(memory);
        RecordHostUsable(memory, oldUsable);
    }
    return replacement;
}

extern "C" void hostFree(void *memory)
{
    __wrap__free_r(NULL, memory);
}

extern "C" void hostFreeR(struct _reent *, void *memory)
{
    if (!memory)
        return;
    freeRCount++;
    if (memory == nestedFreeProbe) {
        nestedFreeHits++;
        return;
    }
    RemoveHostUsable(memory);
    if (!UntrackLiveBase(memory)) {
        badFreeCount++;
        return;
    }
    free(memory);
}

extern "C" void *hostMallocR(struct _reent *, size_t size)
{
    return hostMalloc(size);
}

extern "C" void *hostCallocR(struct _reent *, size_t count, size_t size)
{
    if (count && size > SIZE_MAX / count)
        return NULL;
    size_t total = count * size;
    void *memory = calloc(count, size);
    if (memory) {
        TrackLiveBase(memory);
        RecordHostUsable(memory, AlignUsableSize(total));
    }
    return memory;
}

extern "C" void *hostReallocR(struct _reent *, void *memory, size_t size)
{
    return hostRealloc(memory, size);
}

extern "C" void *hostMemalignR(struct _reent *, size_t alignment, size_t size)
{
    return hostMemalign(alignment, size);
}

extern "C" struct mallinfo mallinfo()
{
    struct mallinfo info = {};
    info.arena = fakeMallinfoArena;
    info.uordblks = fakeMallinfoUordblks;
    info.fordblks = fakeMallinfoFordblks;
    return info;
}

extern "C" u32 osGetMemRegionFree(MemRegion) { return 96 * 1024 * 1024; }
extern "C" u32 envGetHeapSize() { return fakeHeapSize; }
u32 fakeLinearHeapSize = 60 * 1024 * 1024;
extern "C" u32 envGetLinearHeapSize() { return fakeLinearHeapSize; }
// Configurable fake linear free space for linear room tests
u32 fakeLinearFree = 60 * 1024 * 1024;
extern "C" u32 linearSpaceFree() { return fakeLinearFree; }
extern "C" u32 vramSpaceFree() { return 4 * 1024 * 1024; }

void PortDiagEvent(const char *event, const char *detail)
{
    snprintf(lastEvent, sizeof(lastEvent), "%s: %s", event, detail);
    if (strcmp(event, "memory heap") == 0)
        snprintf(heapEvent, sizeof(heapEvent), "%s: %s", event, detail);
    if (strcmp(event, "memory streaming") == 0)
        snprintf(streamingEvent, sizeof(streamingEvent), "%s: %s", event, detail);
    if (strcmp(event, "memory renderer") == 0)
        snprintf(rendererEvent, sizeof(rendererEvent), "%s: %s", event, detail);
    if (strcmp(event, "memory decoder") == 0)
        snprintf(decoderEvent, sizeof(decoderEvent), "%s: %s", event, detail);
}

void PortDiagFailure(const char *, const char *, int) {}

void *PortHeapShort(size_t size, uint32_t need)
{
    rescueCalls++;
    rescueSize = size;
    rescueNeed = need;
    return rescueAnswer;
}

void PortDiagReport(const char *event, const char *detail)
{
    PortDiagEvent(event, detail);
}

// Verify texture pool headroom includes queued GPU releases
void TestTexturePool()
{
    CHECK(PortMemoryTextureBudget() == GTASA_3DS_TEXTURE_BUDGET);
    CHECK(PortMemoryStreamingBudget() == GTASA_3DS_STREAMING_MEMORY_BUDGET);
    CHECK(PortMemoryTextureBudget() == 34 * 1024 * 1024);
    CHECK(PortMemoryStreamingBudget() == 22 * 1024 * 1024);
    CHECK(PortMemoryTexturePoolFree() == 34 * 1024 * 1024);
    PortMemorySetBudgets(17494016, 21 * 1024 * 1024);
    CHECK(PortMemoryTextureBudget() == 17494016 && PortMemoryStreamingBudget() == 21 * 1024 * 1024);
    CHECK(PortMemoryTexturePoolFree() == 17494016);
    PortMemorySetBudgets(1000, 500);
    CHECK(PortMemoryTextureBudget() == 1000 && PortMemoryStreamingBudget() == 500);
    PortMemoryTextureAlloc(800, 0);
    CHECK(PortMemoryTexturePoolFree() == 200);
    PortMemoryTextureQueued(300);
    CHECK(PortMemoryTexturePoolFree() == 500);
    PortMemoryUsage usage;
    PortMemoryGetUsage(&usage);
    CHECK(usage.textureUsed == 800 && usage.textureQueued == 300 && usage.textureBudget == 1000);
    CHECK(usage.streamingBudget == 500);
    PortMemoryTextureDequeued(300);
    PortMemoryTextureFree(300, 0);
    CHECK(PortMemoryTexturePoolFree() == 500);
    // Over the limit leaves no room
    PortMemoryTextureAlloc(700, 0);
    CHECK(PortMemoryTexturePoolFree() == 0);
    PortMemoryTextureFree(1200, 0);
    PortMemorySnapshot("pool");
    CHECK(strstr(lastEvent, "memory workers") != NULL);
    PortMemorySetBudgets(GTASA_3DS_TEXTURE_BUDGET, GTASA_3DS_STREAMING_MEMORY_BUDGET);
}

void KeepStorage(void *, size_t) {}

// Verify texture pool caps available room to spare linear memory
void TestLinearRoom()
{
    PortMemorySetBudgets(1000, 500);
    PortMemoryTextureAlloc(200, 0);
    CHECK(PortMemoryTexturePoolFree() == 800);
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 300;
    CHECK(PortMemoryLinearRoom() == 300);
    CHECK(PortMemoryTexturePoolFree() == 300);
    // Pending linear releases count as free linear room; pending VRAM releases do not.
    CHECK(PortGpuReleaseDefer(KeepStorage, NULL, 400));
    CHECK(PortMemoryLinearRoom() == 700);
    CHECK(PortMemoryTexturePoolFree() == 700);
    CHECK(PortGpuReleaseDeferVram(KeepStorage, NULL, 1024));
    CHECK(PortMemoryLinearRoom() == 700);
    CHECK(PortMemoryTexturePoolFree() == 700);
    PortGpuReleaseFrameBegin();
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE - 1;
    CHECK(PortMemoryLinearRoom() == 0 && PortMemoryTexturePoolFree() == 0);
    // Compact linear heap sizes lower the linear spare floor to 4 MiB.
    CHECK(PortMemoryLinearSpare() == GTASA_3DS_LINEAR_SPARE);
    fakeLinearHeapSize = 29 * 1024 * 1024 + 768 * 1024;
    CHECK(PortMemoryLinearSpare() == GTASA_3DS_LINEAR_SPARE_COMPACT);
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE_COMPACT + 512;
    CHECK(PortMemoryLinearRoom() == 512);
    fakeLinearHeapSize = 60 * 1024 * 1024;
    fakeLinearFree = 60 * 1024 * 1024;
    CHECK(PortMemoryTexturePoolFree() == 800);
    PortMemoryTextureFree(200, 0);
    PortMemorySetBudgets(GTASA_3DS_TEXTURE_BUDGET, GTASA_3DS_STREAMING_MEMORY_BUDGET);
}

struct FragRecoverySim {
    size_t maxContig;
    size_t bytesPerEvict;
    size_t pendingReleaseBytes;
    unsigned int evictBudget;
    unsigned int evicts;
    unsigned int flushes;
    unsigned int flushToCoalesce;
    size_t coalescedContig;
    unsigned int probeCalls;
};

FragRecoverySim *activeFragSim;

bool FakeCanAllocProbe(size_t bytes)
{
    if (!activeFragSim)
        return fakeLinearFree >= bytes;
    activeFragSim->probeCalls++;
    return activeFragSim->maxContig >= bytes;
}

void ReleaseSimulatedLinear(void *, size_t bytes)
{
    fakeLinearFree += (u32)bytes;
}

bool FakeEvictOne(void *user)
{
    FragRecoverySim *sim = (FragRecoverySim *)user;
    if (sim->evicts >= sim->evictBudget)
        return false;
    sim->evicts++;
    if (sim->bytesPerEvict) {
        PortGpuReleaseDefer(ReleaseSimulatedLinear, NULL, sim->bytesPerEvict);
        sim->pendingReleaseBytes += sim->bytesPerEvict;
    }
    return true;
}

bool FakeReleaseDeferred(void *user)
{
    FragRecoverySim *sim = (FragRecoverySim *)user;
    PortGpuReleaseStats stats;
    PortGpuReleaseStatsGet(&stats);
    if (!stats.pending)
        return false;
    PortGpuReleaseFrameBegin();
    sim->pendingReleaseBytes = 0;
    sim->flushes++;
    if (sim->flushToCoalesce && sim->flushes >= sim->flushToCoalesce)
        sim->maxContig = sim->coalescedContig;
    return true;
}

// Verify shortfall draining, contiguous probing, and bounded fragmentation recovery
void TestLinearFragmentationRecovery()
{
    size_t largest = 999;
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 0 && largest == 0);
    PortMemoryLinearShortfall(0);
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 0 && largest == 0);
    PortMemoryLinearShortfall(32768);
    PortMemoryLinearShortfall(131072);
    PortMemoryLinearShortfall(65536);
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 32768 + 131072 + 65536);
    CHECK(largest == 131072);
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 0 && largest == 0);

    // Default host probe uses linearSpaceFree when no hook is installed
    fakeLinearFree = 128 * 1024;
    CHECK(PortMemoryLinearCanAlloc(0));
    CHECK(PortMemoryLinearCanAlloc(128 * 1024));
    CHECK(!PortMemoryLinearCanAlloc(128 * 1024 + 1));

    // Fragmented heap with plenty of total room still evicts and flushes until contiguous block coalesces
    FragRecoverySim sim;
    memset(&sim, 0, sizeof(sim));
    activeFragSim = &sim;
    PortMemorySetHostLinearCanAlloc(FakeCanAllocProbe);
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 4 * 1024 * 1024;
    sim.maxContig = 32 * 1024;
    sim.bytesPerEvict = 256 * 1024;
    sim.evictBudget = 40;
    sim.flushToCoalesce = 2;
    sim.coalescedContig = 256 * 1024;
    CHECK(PortMemoryLinearRoom() == 4 * 1024 * 1024);
    CHECK(!PortMemoryLinearCanAlloc(131072));
    CHECK(PortMemoryRecoverLinearSpace(131072, 131072, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 8);
    CHECK(sim.flushes == 2);
    CHECK(PortMemoryTakeLinearShortfall() == 0);

    // Pending deferred frees clear fragmentation on initial drain with zero evictions
    memset(&sim, 0, sizeof(sim));
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 2 * 1024 * 1024;
    sim.maxContig = 16 * 1024;
    sim.evictBudget = 16;
    sim.flushToCoalesce = 1;
    sim.coalescedContig = 131072;
    CHECK(PortGpuReleaseDefer(ReleaseSimulatedLinear, NULL, 131072));
    CHECK(PortMemoryRecoverLinearSpace(131072, 131072, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 0);
    CHECK(sim.flushes == 1);
    CHECK(PortMemoryTakeLinearShortfall() == 0);

    // Per-frame eviction cap (32 models) stops cleanly and re-arms shortfall for the next frame
    memset(&sim, 0, sizeof(sim));
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 2 * 1024 * 1024;
    sim.maxContig = 16 * 1024;
    sim.bytesPerEvict = 64 * 1024;
    sim.evictBudget = 100;
    sim.flushToCoalesce = 0;
    CHECK(!PortMemoryRecoverLinearSpace(131072, 131072, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 32);
    CHECK(sim.flushes == 8);
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 131072 && largest == 131072);

    // Per-frame 4 MiB byte cap stops mid-recovery and re-arms shortfall
    memset(&sim, 0, sizeof(sim));
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 1024 * 1024;
    sim.maxContig = 16 * 1024;
    sim.bytesPerEvict = 512 * 1024;
    sim.evictBudget = 100;
    sim.flushToCoalesce = 0;
    CHECK(!PortMemoryRecoverLinearSpace(131072, 131072, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 8);
    CHECK(sim.flushes == 2);
    CHECK(PortMemoryDrainLinearShortfall(&largest) == 131072 && largest == 131072);

    // Evictor stall flushes trailing partial batch and avoids infinite shortfall re-arm
    memset(&sim, 0, sizeof(sim));
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 1024 * 1024;
    sim.maxContig = 16 * 1024;
    sim.bytesPerEvict = 64 * 1024;
    sim.evictBudget = 2;
    sim.flushToCoalesce = 0;
    CHECK(!PortMemoryRecoverLinearSpace(131072, 131072, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 2);
    CHECK(sim.flushes == 1);
    CHECK(PortMemoryTakeLinearShortfall() == 0);

    // Zero probe bytes keeps proactive streaming fast path free of contiguous probe overhead
    memset(&sim, 0, sizeof(sim));
    fakeLinearFree = GTASA_3DS_LINEAR_SPARE + 512 * 1024;
    sim.maxContig = 0;
    sim.evictBudget = 10;
    CHECK(PortMemoryRecoverLinearSpace(256 * 1024, 0, FakeEvictOne, FakeReleaseDeferred, &sim));
    CHECK(sim.evicts == 0 && sim.flushes == 0 && sim.probeCalls == 0);

    PortMemorySetHostLinearCanAlloc(NULL);
    activeFragSim = NULL;
    PortGpuReleaseFrameBegin();
    fakeLinearFree = 60 * 1024 * 1024;
}

struct HeapRecoverySim {
    size_t unclaimed;
    size_t trimGain;
    size_t trimGainPerEvict;
    size_t pendingTrimGain;
    size_t heapFreePerEvict;
    unsigned int evictBudget;
    unsigned int evicts;
    // Evictions until a large block is free, or 0 for never
    unsigned int evictsForBlock;
    unsigned int flushes;
    unsigned int trims;
};

HeapRecoverySim *activeHeapSim;

size_t FakeHeapUnclaimed()
{
    return activeHeapSim ? activeHeapSim->unclaimed : 0;
}

bool FakeHeapTrim()
{
    if (!activeHeapSim)
        return false;
    activeHeapSim->trims++;
    if (activeHeapSim->pendingTrimGain > 0) {
        activeHeapSim->unclaimed += activeHeapSim->pendingTrimGain;
        activeHeapSim->pendingTrimGain = 0;
        return true;
    }
    if (activeHeapSim->trimGain > 0) {
        activeHeapSim->unclaimed += activeHeapSim->trimGain;
        activeHeapSim->trimGain = 0;
        return true;
    }
    return false;
}

bool FakeHeapEvictOne(void *user)
{
    HeapRecoverySim *sim = (HeapRecoverySim *)user;
    if (sim->evicts >= sim->evictBudget)
        return false;
    sim->evicts++;
    sim->pendingTrimGain += sim->trimGainPerEvict;
    if (sim->heapFreePerEvict) {
        if (fakeMallinfoUordblks >= sim->heapFreePerEvict)
            fakeMallinfoUordblks -= sim->heapFreePerEvict;
        else
            fakeMallinfoUordblks = 0;
        fakeMallinfoFordblks += sim->heapFreePerEvict;
    }
    if (sim->evicts == sim->evictsForBlock)
        hostMallocLimit = SIZE_MAX;
    return true;
}

bool FakeHeapReleaseDeferred(void *user)
{
    HeapRecoverySim *sim = (HeapRecoverySim *)user;
    sim->flushes++;
    return true;
}

// Verify unclaimed sbrk ceiling math, hysteresis thresholds, trim-only, and bounded eviction recovery.
void TestHeapHeadroomRecovery()
{
    CHECK(GTASA_3DS_HEAP_HEADROOM_LOW == 3u * 1024u * 1024u);
    CHECK(GTASA_3DS_HEAP_HEADROOM_RESUME == 4u * 1024u * 1024u);
    CHECK(GTASA_3DS_HEAP_HEADROOM_RESUME > GTASA_3DS_HEAP_HEADROOM_LOW);

    // Default host queries subtract main stack and arena from heapSize and leave trim inactive.
    CHECK(PortMemoryHeapUnclaimed() == 55u * 1024u * 1024u);
    static unsigned char fakeStack[STACK_BYTES];
    portMainStackBottom = fakeStack;
    portMainStackTop = fakeStack + sizeof(fakeStack);
    CHECK(PortMemoryHeapUnclaimed() == 55u * 1024u * 1024u - STACK_BYTES);
    portMainStackBottom = NULL;
    portMainStackTop = NULL;
    CHECK(!PortMemoryHeapTrim());

    HeapRecoverySim sim;
    activeHeapSim = &sim;
    PortMemorySetHostHeapUnclaimed(FakeHeapUnclaimed);
    PortMemorySetHostHeapTrim(FakeHeapTrim);

    // Normal headroom at or above resume threshold stays unpaused with zero recovery work.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 8u * 1024u * 1024u;
    sim.evictBudget = 32u;
    bool paused = false;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    // Hysteresis band preserves capture pause state in both directions without trimming or evicting.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_LOW + 512u * 1024u;
    sim.evictBudget = 32u;
    paused = false;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    paused = true;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_LOW;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME - 1u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.trims == 0 && sim.evicts == 0 && sim.flushes == 0);

    // Low headroom recoverable by heap trim alone pauses capture without evicting resident models.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 2u * 1024u * 1024u + 512u * 1024u;
    sim.trimGain = 1024u * 1024u;
    sim.evictBudget = 32u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused);
    CHECK(sim.unclaimed == 3u * 1024u * 1024u + 512u * 1024u);
    CHECK(sim.trims == 1u && sim.evicts == 0u && sim.flushes == 0u);

    // Exact byte below low watermark triggers pause and trim recovery.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_LOW - 1u;
    sim.trimGain = 4096u;
    sim.evictBudget = 16u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.trims == 1u && sim.evicts == 0u && sim.flushes == 0u);

    // Insufficient initial trim runs batched LRU evictions with deferred flushes and trims until recovered.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 2u * 1024u * 1024u;
    sim.trimGain = 256u * 1024u;
    sim.trimGainPerEvict = 128u * 1024u;
    sim.evictBudget = 40u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused);
    CHECK(sim.evicts == 8u && sim.flushes == 2u && sim.trims == 3u);
    CHECK(sim.unclaimed == 3u * 1024u * 1024u + 256u * 1024u);

    // Evictor running dry mid-batch flushes and trims the trailing partial eviction batch.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 2u * 1024u * 1024u + 768u * 1024u;
    sim.trimGainPerEvict = 256u * 1024u;
    sim.evictBudget = 2u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused);
    CHECK(sim.evicts == 2u && sim.flushes == 1u && sim.trims == 2u);
    CHECK(sim.unclaimed == 3u * 1024u * 1024u + 256u * 1024u);

    // Pinned sbrk heap stops after 16 bounded evictions across four flush-and-trim batches.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 1024u * 1024u + 512u * 1024u;
    sim.evictBudget = 100u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused);
    CHECK(sim.evicts == 16u && sim.flushes == 4u && sim.trims == 5u);
    CHECK(sim.unclaimed == 1024u * 1024u + 512u * 1024u);

    // Capture stays paused inside hysteresis zone and resumes once unclaimed reaches 4 MiB.
    sim.evicts = 0u;
    sim.flushes = 0u;
    sim.trims = 0u;
    sim.unclaimed = 3u * 1024u * 1024u + 768u * 1024u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.trims == 0u && sim.evicts == 0u && sim.flushes == 0u);

    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 0u && sim.evicts == 0u && sim.flushes == 0u);

    // Null output state and null callbacks run trim safely without dereferencing null pointers.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 2u * 1024u * 1024u;
    CHECK(PortMemoryRecoverHeapHeadroom(NULL, NULL, NULL, NULL));
    CHECK(sim.trims == 1u && sim.evicts == 0u && sim.flushes == 0u);

    // Ample internal free arena chunks suppress LRU evictions and the pause below low sbrk headroom.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 1024u * 1024u;
    sim.evictBudget = 32u;
    fakeMallinfoFordblks = 5u * 1024u * 1024u;
    paused = false;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 1u && sim.evicts == 0u && sim.flushes == 0u);
    fakeMallinfoFordblks = 15u * 1024u * 1024u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused && sim.trims == 2u && sim.evicts == 0u && sim.flushes == 0u);
    fakeMallinfoFordblks = 12345;

    // The same amount of free memory without one large block starts batches that end with the block.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 256u * 1024u;
    sim.evictBudget = 32u;
    sim.evictsForBlock = 6u;
    hostMallocLimit = GTASA_3DS_HEAP_LARGE_BLOCK - 1u;
    fakeMallinfoFordblks = 9u * 1024u * 1024u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 8u && sim.flushes == 2u && hostMallocLimit == SIZE_MAX);
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 8u);

    // The last file of a short list counts too.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 256u * 1024u;
    sim.evictBudget = sim.evictsForBlock = 3u;
    hostMallocLimit = GTASA_3DS_HEAP_LARGE_BLOCK - 1u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 3u && sim.flushes == 1u && hostMallocLimit == SIZE_MAX);

    // Evictions that never free a block come less and less often, up to every 160 intervals.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 256u * 1024u;
    sim.evictBudget = 1000u;
    hostMallocLimit = GTASA_3DS_HEAP_LARGE_BLOCK - 1u;
    const unsigned int waits[] = {10u, 20u, 40u, 80u, 160u, 160u};
    for (unsigned int pass = 0u; pass < 6u; pass++) {
        CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
        CHECK(sim.evicts == (pass + 1u) * 16u);
        for (unsigned int check = 0u; check < waits[pass]; check++)
            CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
        CHECK(sim.evicts == (pass + 1u) * 16u);
    }

    // That wait does not hold back the guard once few bytes are free at all.
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 7u * 16u);
    fakeMallinfoFordblks = 1024u * 1024u;
    sim.evicts = 0u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);

    // A block found in between ends the long wait.
    fakeMallinfoFordblks = 9u * 1024u * 1024u;
    hostMallocLimit = SIZE_MAX;
    sim.evicts = 0u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    hostMallocLimit = GTASA_3DS_HEAP_LARGE_BLOCK - 1u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);
    hostMallocLimit = SIZE_MAX;
    fakeMallinfoFordblks = 12345;
    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));

    // Pinned top-of-heap backs off for ten guard intervals after trim fails to shrink arena.
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 1024u * 1024u;
    sim.evictBudget = 100u;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.evicts == 16u && sim.flushes == 4u && sim.trims == 5u);
    for (int i = 0; i < 10; i++) {
        sim.evicts = 0u;
        sim.flushes = 0u;
        sim.trims = 0u;
        CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
        CHECK(paused && sim.evicts == 0u && sim.flushes == 0u && sim.trims == 1u);
    }
    sim.evicts = 0u;
    sim.flushes = 0u;
    sim.trims = 0u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.evicts == 16u && sim.flushes == 4u && sim.trims == 5u);

    // Recovering unclaimed headroom resets the pinned-heap cooldown immediately.
    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused);
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 1024u * 1024u;
    sim.evictBudget = 32u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(paused && sim.evicts == 16u);
    sim.unclaimed = GTASA_3DS_HEAP_HEADROOM_RESUME;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused);

    PortMemorySetHostHeapUnclaimed(NULL);
    PortMemorySetHostHeapTrim(NULL);
    activeHeapSim = NULL;
}

// One guard pass over a heap whose top never moves, in which no file can be freed
bool PausedAfterPass(bool paused, size_t unclaimed, size_t freeInside, size_t largestBlock)
{
    HeapRecoverySim sim;
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = unclaimed;
    activeHeapSim = &sim;
    PortMemoryHostResetHeadroomState();
    fakeMallinfoFordblks = freeInside;
    hostMallocLimit = largestBlock;
    PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim);
    CHECK(sim.unclaimed == unclaimed);
    hostMallocLimit = SIZE_MAX;
    fakeMallinfoFordblks = 12345;
    activeHeapSim = NULL;
    return paused;
}

// Verify pause and resume hysteresis on a pinned arena prevents geocache capture flapping.
void TestCapturePauseWithPinnedTop()
{
    const size_t MIB = 1024u * 1024u;
    const size_t pauseBlock = GTASA_3DS_HEAP_LARGE_BLOCK;
    const size_t resumeBlock = GTASA_3DS_HEAP_RESUME_BLOCK;
    PortMemorySetHostHeapUnclaimed(FakeHeapUnclaimed);
    PortMemorySetHostHeapTrim(FakeHeapTrim);

    // Tiny unclaimed headroom (96 KiB) with 5 MiB arena free must not resume a paused capture.
    const size_t pinnedTiny = 98304u;
    CHECK(PausedAfterPass(true, pinnedTiny, 5u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(true, pinnedTiny, 6u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(true, pinnedTiny, 7u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(true, pinnedTiny, 8u * MIB, pauseBlock));
    CHECK(PausedAfterPass(true, pinnedTiny, 8u * MIB, resumeBlock - 1u));
    CHECK(!PausedAfterPass(true, pinnedTiny, 8u * MIB, resumeBlock));

    // Running capture pauses below 6 MiB total free or below 512 KiB contiguous block.
    CHECK(PausedAfterPass(false, pinnedTiny, 5u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(false, pinnedTiny, 6u * MIB - pinnedTiny - 1u, SIZE_MAX));
    CHECK(PausedAfterPass(false, pinnedTiny, 6u * MIB, pauseBlock - 1u));
    // Inside the hysteresis band [6 MiB, 8 MiB) running stays running and paused stays paused.
    CHECK(!PausedAfterPass(false, pinnedTiny, 6u * MIB, pauseBlock));
    CHECK(PausedAfterPass(true, pinnedTiny, 6u * MIB, SIZE_MAX));

    const size_t tops[] = {pinnedTiny, MIB, GTASA_3DS_HEAP_HEADROOM_LOW - 1u, GTASA_3DS_HEAP_HEADROOM_LOW,
                           GTASA_3DS_HEAP_HEADROOM_RESUME - 1u};
    for (size_t i = 0; i < sizeof(tops) / sizeof(tops[0]); i++) {
        size_t top = tops[i];
        size_t shortOfResume = GTASA_3DS_HEAP_FREE_RESUME_MIN - top - 1u;
        size_t exactResume = GTASA_3DS_HEAP_FREE_RESUME_MIN - top;
        CHECK(PausedAfterPass(true, top, shortOfResume, SIZE_MAX));
        CHECK(PausedAfterPass(true, top, exactResume, resumeBlock - 1u));
        CHECK(PausedAfterPass(true, top, 20u * MIB, resumeBlock - 1u));
        CHECK(!PausedAfterPass(true, top, exactResume, resumeBlock));
        CHECK(!PausedAfterPass(false, top, exactResume, resumeBlock));
    }

    // Without room inside, a running capture pauses below the low headroom and not above it.
    CHECK(PausedAfterPass(false, GTASA_3DS_HEAP_HEADROOM_LOW - 1u, 3u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(false, GTASA_3DS_HEAP_HEADROOM_LOW - 1u, 6u * MIB, pauseBlock - 1u));
    CHECK(!PausedAfterPass(false, GTASA_3DS_HEAP_HEADROOM_LOW, 0u, pauseBlock - 1u));

    // Compact 38 MiB Old 3DS heap scales pause and resume margins to 4.5 MiB and 6 MiB.
    fakeHeapSize = 38u * MIB;
    CHECK(PausedAfterPass(true, pinnedTiny, 5u * MIB, SIZE_MAX));
    CHECK(PausedAfterPass(true, pinnedTiny, 6u * MIB, resumeBlock - 1u));
    CHECK(!PausedAfterPass(true, pinnedTiny, 6u * MIB, resumeBlock));
    CHECK(!PausedAfterPass(false, pinnedTiny, 4608u * 1024u, pauseBlock));
    CHECK(PausedAfterPass(false, pinnedTiny, 4u * MIB, SIZE_MAX));
    fakeHeapSize = 56u * MIB;

    PortMemoryHostResetHeadroomState();
    PortMemorySetHostHeapUnclaimed(NULL);
    PortMemorySetHostHeapTrim(NULL);
}

// Verify pinned-arena progress skips eviction blackouts and soft ceiling scales across grants.
void TestPinnedProgressAndSoftCeiling()
{
    const size_t MIB = 1024u * 1024u;
    const size_t KIB = 1024u;
    PortMemorySetHostHeapUnclaimed(FakeHeapUnclaimed);
    PortMemorySetHostHeapTrim(FakeHeapTrim);
    PortMemoryHostResetHeadroomState();

    // Soft ceiling caps full N3DS heaps at 42 MiB and scales smoothly down to 31.75 MiB on O3DS.
    static unsigned char fakeStack[GTASA_3DS_MAIN_STACK_SIZE];
    portMainStackBottom = fakeStack;
    portMainStackTop = fakeStack + sizeof(fakeStack);
    fakeHeapSize = 56u * MIB;
    CHECK(PortMemoryHeapSoftCeiling() == 42u * MIB);
    fakeHeapSize = 53528u * KIB;
    CHECK(PortMemoryHeapSoftCeiling() == 42u * MIB);
    fakeHeapSize = 49u * MIB + 256u * KIB;
    CHECK(PortMemoryHeapSoftCeiling() == 40u * MIB);
    // Mid-range grants must interpolate without 32-bit multiplication overflow on ARM11.
    fakeHeapSize = 38u * MIB + 512u * KIB;
    const size_t ceiling38_5 = PortMemoryHeapSoftCeiling();
    CHECK(ceiling38_5 == 33659290u);
    fakeHeapSize = 40u * MIB;
    const size_t ceiling40 = PortMemoryHeapSoftCeiling();
    CHECK(ceiling40 == 34760295u);
    fakeHeapSize = 44u * MIB;
    const size_t ceiling44 = PortMemoryHeapSoftCeiling();
    CHECK(ceiling44 == 37696308u);
    fakeHeapSize = 47u * MIB;
    const size_t ceiling47 = PortMemoryHeapSoftCeiling();
    CHECK(ceiling47 == 39898317u);
    CHECK(31u * MIB + 768u * KIB < ceiling38_5 && ceiling38_5 < ceiling40 && ceiling40 < ceiling44 &&
          ceiling44 < ceiling47 && ceiling47 < 42u * MIB);
    fakeHeapSize = 38u * MIB;
    CHECK(PortMemoryHeapSoftCeiling() == 31u * MIB + 768u * KIB);
    fakeHeapSize = 56u * MIB;
    portMainStackBottom = NULL;
    portMainStackTop = NULL;

    // Pinned sbrk top where eviction reduces uordblks and grows fordblks must NOT enter cooldown.
    HeapRecoverySim sim;
    memset(&sim, 0, sizeof(sim));
    activeHeapSim = &sim;
    sim.unclaimed = 98304u;
    sim.evictBudget = 100u;
    sim.heapFreePerEvict = 128u * KIB;
    fakeMallinfoArena = 55u * MIB;
    fakeMallinfoUordblks = 53u * MIB;
    fakeMallinfoFordblks = 2u * MIB;
    bool paused = true;

    // Pass 1 evicts 16 models freeing 2 MiB into fordblks (still over ceiling and < 6 MiB free).
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);
    CHECK(fakeMallinfoUordblks == 51u * MIB);
    CHECK(fakeMallinfoFordblks == 4u * MIB);
    CHECK(paused);

    // Pass 2 immediately continues evicting with zero 10-interval blackout because uordblks fell.
    sim.evicts = 0u;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);
    CHECK(fakeMallinfoUordblks == 49u * MIB);
    CHECK(fakeMallinfoFordblks == 6u * MIB);

    // Tiny metadata frees below 64 KiB must still enter cooldown backoff on a pinned arena.
    PortMemoryHostResetHeadroomState();
    memset(&sim, 0, sizeof(sim));
    activeHeapSim = &sim;
    sim.unclaimed = 98304u;
    sim.evictBudget = 100u;
    sim.heapFreePerEvict = 350u;
    fakeMallinfoArena = 55u * MIB;
    fakeMallinfoUordblks = 53u * MIB;
    fakeMallinfoFordblks = 2u * MIB;
    paused = true;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);
    sim.evicts = 0u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 0u);

    // High uordblks above soft ceiling triggers eviction even when unclaimed exceeds 4 MiB.
    PortMemoryHostResetHeadroomState();
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 5u * MIB;
    sim.evictBudget = 32u;
    sim.heapFreePerEvict = 512u * KIB;
    fakeMallinfoArena = 51u * MIB;
    fakeMallinfoUordblks = 45u * MIB;
    fakeMallinfoFordblks = 6u * MIB;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!paused);
    CHECK(sim.evicts == 8u);
    CHECK(fakeMallinfoUordblks == 41u * MIB);
    CHECK(PortMemoryAppHeapPressureBytes(0u) == 0u);
    CHECK(PortMemoryAppHeapPressureBytes(2u * MIB) == MIB);

    // Signaled heap pressure wakes guard immediately and clears an active eviction cooldown.
    PortMemoryHostResetHeadroomState();
    memset(&sim, 0, sizeof(sim));
    sim.unclaimed = 1u * MIB;
    sim.evictBudget = 100u;
    fakeMallinfoArena = 55u * MIB;
    fakeMallinfoUordblks = 30u * MIB;
    fakeMallinfoFordblks = 1u * MIB;
    paused = false;
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 16u);
    sim.evicts = 0u;
    CHECK(!PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(sim.evicts == 0u);
    CHECK(!PortMemoryHeapPressureDue());
    PortMemoryNoteHeapPressure();
    CHECK(PortMemoryHeapPressureDue());
    CHECK(PortMemoryRecoverHeapHeadroom(&paused, FakeHeapEvictOne, FakeHeapReleaseDeferred, &sim));
    CHECK(!PortMemoryHeapPressureDue());
    CHECK(sim.evicts == 16u);

    fakeMallinfoArena = MIB;
    fakeMallinfoUordblks = 0u;
    fakeMallinfoFordblks = 12345u;
    PortMemoryHostResetHeadroomState();
    PortMemorySetHostHeapUnclaimed(NULL);
    PortMemorySetHostHeapTrim(NULL);
    activeHeapSim = NULL;
}

// The heap line names the largest block, and measuring it leaves no trace
void TestLargestBlock()
{
    size_t lastBytes;
    const uint32_t failedBefore = PortMemoryFailedCount(&lastBytes);
    const size_t liveBefore = liveBaseCount;

    fakeMallinfoFordblks = 7u * 1024u * 1024u;
    hostMallocLimit = 700u * 1024u + 100u;
    hostMallocCalls = 0;
    PortMemoryReport("pieces");
    CHECK(strstr(heapEvent, "free=7340032") != NULL && strstr(heapEvent, "largest=716800 probeUs=") != NULL);
    CHECK(hostMallocCalls <= 14);

    hostMallocLimit = 0;
    PortMemoryReport("full");
    CHECK(strstr(heapEvent, "largest=0 probeUs=") != NULL);

    // In a heap of one piece it is the whole free memory
    hostMallocLimit = SIZE_MAX;
    PortMemoryReport("whole");
    CHECK(strstr(heapEvent, "largest=65011712 probeUs=") != NULL);
    fakeMallinfoFordblks = 12345;

    CHECK(PortMemoryFailedCount(&lastBytes) == failedBefore && liveBaseCount == liveBefore && rescueCalls == 0);
}

// Verify realloc clears magic before moving blocks and memalign avoids double-padding waste.
void TestReallocMagicAndMemalignPadding()
{
    unsigned char *block = (unsigned char *)__wrap_malloc(128);
    CHECK(block != NULL);
    memset(block, 0x42, 128);

    hostReallocObservedMagic = 0xffffffffu;
    block = (unsigned char *)__wrap_realloc(block, 512);
    CHECK(block != NULL);
    CHECK(hostReallocObservedMagic == 0);
    for (int i = 0; i < 128; i++)
        CHECK(block[i] == 0x42);

    // Failed realloc clears magic before calling real realloc and restores it on NULL return.
    hostReallocForceFail = true;
    hostReallocObservedMagic = 0xffffffffu;
    errno = 0;
    CHECK(__wrap_realloc(block, 1024) == NULL);
    CHECK(errno == ENOMEM);
    CHECK(hostReallocObservedMagic == 0);
    hostReallocForceFail = false;

    __wrap_free(block);
    CHECK(badFreeCount == 0 && liveBaseCount == 0);
    PortMemorySnapshot("realloc-magic");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Measure header size from an 8-byte-aligned empty allocation, then check larger alignments.
    void *probe = __wrap_memalign(8, 0);
    CHECK(probe != NULL);
    size_t headerSize = hostMemalignLastSize;
    CHECK(headerSize > 0 && (headerSize & 7u) == 0);
    __wrap_free(probe);

    const size_t alignments[] = {8, 16, 32, 64, 128, 4096};
    for (size_t i = 0; i < sizeof(alignments) / sizeof(alignments[0]); i++) {
        size_t align = alignments[i];
        size_t expectedPrefix = (headerSize + align - 1) & ~(align - 1);
        unsigned char *aligned = (unsigned char *)__wrap_memalign(align, 333);
        CHECK(aligned != NULL);
        CHECK(((uintptr_t)aligned & (align - 1)) == 0);
        CHECK(hostMemalignLastSize == expectedPrefix + 333);
        memset(aligned, (unsigned char)(0x10 + i), 333);

        aligned = (unsigned char *)__wrap_realloc(aligned, 777);
        CHECK(aligned != NULL);
        CHECK(((uintptr_t)aligned & (align - 1)) == 0);
        CHECK(hostMemalignLastSize == expectedPrefix + 777);
        for (int j = 0; j < 333; j++)
            CHECK(aligned[j] == (unsigned char)(0x10 + i));

        if (i & 1)
            __wrap__free_r(NULL, aligned);
        else
            __wrap_free(aligned);
    }
    CHECK(badFreeCount == 0 && liveBaseCount == 0);
    PortMemorySnapshot("memalign-padding");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);
}

// Verify newlib stdio and tzset allocations free cleanly via _free_r
void TestNewlibFreeR()
{
    // Buffered setvbuf(NULL) takes wrapped malloc; fclose calls _free_r
    unsigned char *stdioBuf = (unsigned char *)__wrap_malloc(65536);
    CHECK(stdioBuf != NULL);
    memset(stdioBuf, 0x77, 65536);
    int beforeFreeR = freeRCount;
    __wrap__free_r(NULL, stdioBuf);
    CHECK(freeRCount == beforeFreeR + 1);
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    PortMemorySnapshot("free-r-stdio");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Aligned wrapped block freed via _free_r
    void *aligned = __wrap_memalign(64, 1024);
    CHECK(aligned != NULL);
    __wrap__free_r(NULL, aligned);
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    PortMemorySnapshot("free-r-aligned");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Decoder-tagged wrapped block freed via _free_r
    PortMemoryDecoderEnter();
    void *decBuf = __wrap_malloc(4096);
    PortMemoryDecoderLeave();
    CHECK(decBuf != NULL);
    __wrap__free_r(NULL, decBuf);
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    PortMemorySnapshot("free-r-decoder");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);
    CHECK(strstr(decoderEvent, "decoder=0 ") != NULL);

    // Unwrapped _malloc_r freed via _free_r and via free (tzset)
    void *anchorLo = __wrap_malloc(128);
    void *rawA = hostMalloc(256);
    void *rawB = hostMalloc(64);
    void *anchorHi = __wrap_malloc(128);
    CHECK(anchorLo && rawA && rawB && anchorHi);
    __wrap__free_r(NULL, rawA);
    __wrap_free(rawB);
    __wrap_free(anchorLo);
    __wrap_free(anchorHi);
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    PortMemorySnapshot("free-r-unwrapped");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Nested _free_r inside real realloc bypasses header stripping
    unsigned char *probe = (unsigned char *)__wrap_malloc(64);
    unsigned char *growing = (unsigned char *)__wrap_malloc(64);
    CHECK(probe && growing);
    nestedFreeProbe = probe;
    nestedFreeHits = 0;
    growing = (unsigned char *)__wrap_realloc(growing, 256);
    nestedFreeProbe = NULL;
    CHECK(growing != NULL);
    CHECK(nestedFreeHits == 1);
    __wrap_free(growing);
    __wrap_free(probe);
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    PortMemorySnapshot("free-r-nested");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    __wrap__free_r(NULL, NULL);
    __wrap_free(NULL);
    CHECK(badFreeCount == 0);
}

// Verify headerless usable-size accounting, zero prefix overhead, realloc, and underflow safety.
void TestHeaderlessAllocator()
{
    PortMemorySetHostUsableSize(HostUsableSize);

    // Malloc forwards exact requested size without any AllocationHeader prefix.
    hostMallocLastSize = 0;
    unsigned char *block = (unsigned char *)PortMemoryHostHeaderlessMalloc(100);
    CHECK(block != NULL);
    CHECK(hostMallocLastSize == 100);
    memset(block, 0x2a, 100);
    PortMemorySnapshot("hdrless-malloc");
    CHECK(strstr(heapEvent, "heap=104 ") != NULL);

    // Realloc grow and shrink update live bytes using pre- and post-realloc usable sizes.
    block = (unsigned char *)PortMemoryHostHeaderlessRealloc(block, 200);
    CHECK(block != NULL);
    for (int i = 0; i < 100; i++)
        CHECK(block[i] == 0x2a);
    PortMemorySnapshot("hdrless-grow");
    CHECK(strstr(heapEvent, "heap=200 ") != NULL);

    block = (unsigned char *)PortMemoryHostHeaderlessRealloc(block, 48);
    CHECK(block != NULL);
    for (int i = 0; i < 48; i++)
        CHECK(block[i] == 0x2a);
    PortMemorySnapshot("hdrless-shrink");
    CHECK(strstr(heapEvent, "heap=48 ") != NULL);

    // Failed realloc leaves live counter intact and increments failed allocation count.
    PortMemoryUsage beforeFail;
    PortMemoryGetUsage(&beforeFail);
    hostReallocForceFail = true;
    errno = 0;
    CHECK(PortMemoryHostHeaderlessRealloc(block, 4096) == NULL);
    CHECK(errno == ENOMEM);
    hostReallocForceFail = false;
    PortMemoryUsage afterFail;
    PortMemoryGetUsage(&afterFail);
    CHECK(afterFail.failedAllocations == beforeFail.failedAllocations + 1);
    PortMemorySnapshot("hdrless-realloc-fail");
    CHECK(strstr(heapEvent, "heap=48 ") != NULL);

    // Nested _free_r inside real realloc skips double accounting while realAllocatorDepth is active.
    unsigned char *probe = (unsigned char *)PortMemoryHostHeaderlessMalloc(64);
    CHECK(probe != NULL);
    nestedFreeProbe = probe;
    nestedFreeHits = 0;
    hostReallocNestedHeaderless = true;
    block = (unsigned char *)PortMemoryHostHeaderlessRealloc(block, 128);
    hostReallocNestedHeaderless = false;
    nestedFreeProbe = NULL;
    CHECK(block != NULL);
    CHECK(nestedFreeHits == 1);
    PortMemorySnapshot("hdrless-nested");
    CHECK(strstr(heapEvent, "heap=192 ") != NULL);

    // Realloc to zero frees the block; realloc(NULL, n) allocates cleanly.
    CHECK(PortMemoryHostHeaderlessRealloc(block, 0) == NULL);
    PortMemoryHostHeaderlessFreeR(NULL, probe);
    PortMemorySnapshot("hdrless-freed");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    void *fromNull = PortMemoryHostHeaderlessRealloc(NULL, 72);
    CHECK(fromNull != NULL);
    PortMemorySnapshot("hdrless-realloc-null");
    CHECK(strstr(heapEvent, "heap=72 ") != NULL);
    PortMemoryHostHeaderlessFree(fromNull);
    PortMemorySnapshot("hdrless-realloc-null-free");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Calloc forwards directly, rejects overflow, and accounts usable bytes accurately.
    errno = 0;
    CHECK(PortMemoryHostHeaderlessCalloc((size_t)-1, 2) == NULL);
    CHECK(errno == ENOMEM);
    hostCallocFallbackUsable = 128;
    unsigned char *zeroed = (unsigned char *)PortMemoryHostHeaderlessCalloc(32, 4);
    CHECK(zeroed != NULL);
    for (int i = 0; i < 128; i++)
        CHECK(zeroed[i] == 0);
    PortMemorySnapshot("hdrless-calloc");
    CHECK(strstr(heapEvent, "heap=128 ") != NULL);
    TrackLiveBase(zeroed);
    PortMemoryHostHeaderlessFree(zeroed);
    hostCallocFallbackUsable = 0;
    PortMemorySnapshot("hdrless-calloc-free");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Memalign requests exact size with zero header prefix and still paints worker stacks.
    errno = 0;
    CHECK(PortMemoryHostHeaderlessMemalign(0, 64) == NULL && errno == EINVAL);
    errno = 0;
    CHECK(PortMemoryHostHeaderlessMemalign(24, 64) == NULL && errno == EINVAL);
    PortWorkerStackWatermark watermark;
    PortMemoryWorkerStackPrepare(&watermark, STACK_BYTES);
    hostMemalignLastSize = 0;
    unsigned char *stackMem = (unsigned char *)PortMemoryHostHeaderlessMemalign(64, TOTAL_BYTES);
    CHECK(stackMem != NULL);
    CHECK(((uintptr_t)stackMem & 63u) == 0);
    CHECK(hostMemalignLastSize == TOTAL_BYTES);
    CHECK(watermark.bottom == stackMem + STRUCT_BYTES);
    CHECK(watermark.entry == stackMem + STRUCT_BYTES + STACK_BYTES);
    CHECK(watermark.measured == STACK_BYTES);
    CheckRange(stackMem, STRUCT_BYTES, SENTINEL);
    CheckRange(watermark.bottom, STACK_BYTES, 0xa5);
    CheckRange(watermark.entry, TLS_BYTES, SENTINEL);
    watermark.entry[-2048] = 0;
    CHECK(PortMemoryWorkerStackLeave(&watermark) == 2048);
    PortMemoryHostHeaderlessFree(stackMem);
    PortMemorySnapshot("hdrless-memalign-free");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Freeing unwrapped allocations when heap=0 saturates cleanly at zero without underflow.
    void *unwrappedA = hostMalloc(256);
    void *unwrappedB = hostMalloc(128);
    CHECK(unwrappedA && unwrappedB);
    PortMemoryHostHeaderlessFree(unwrappedA);
    PortMemoryHostHeaderlessFreeR(NULL, unwrappedB);
    PortMemoryHostHeaderlessFree(NULL);
    PortMemoryHostHeaderlessFreeR(NULL, NULL);
    PortMemorySnapshot("hdrless-underflow-guard");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Reentrant newlib allocation wrappers stay balanced with _free_r in headerless mode.
    void *rMalloc = PortMemoryHostHeaderlessMallocR(NULL, 96);
    CHECK(rMalloc != NULL);
    void *rCalloc = PortMemoryHostHeaderlessCallocR(NULL, 8, 16);
    CHECK(rCalloc != NULL);
    void *rAligned = PortMemoryHostHeaderlessMemalignR(NULL, 32, 64);
    CHECK(rAligned != NULL && ((uintptr_t)rAligned & 31u) == 0);
    PortMemorySnapshot("hdrless-reent-live");
    CHECK(strstr(heapEvent, "heap=288 ") != NULL);
    rMalloc = PortMemoryHostHeaderlessReallocR(NULL, rMalloc, 160);
    CHECK(rMalloc != NULL);
    PortMemorySnapshot("hdrless-reent-grown");
    CHECK(strstr(heapEvent, "heap=352 ") != NULL);
    PortMemoryHostHeaderlessFreeR(NULL, rMalloc);
    PortMemoryHostHeaderlessFreeR(NULL, rCalloc);
    PortMemoryHostHeaderlessFreeR(NULL, rAligned);
    PortMemorySnapshot("hdrless-reent-free");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);

    // Header-mode reentrant wrappers pass straight through to newlib without header prefixes.
    void *hdrReent = __wrap__malloc_r(NULL, 48);
    CHECK(hdrReent != NULL);
    hdrReent = __wrap__realloc_r(NULL, hdrReent, 96);
    CHECK(hdrReent != NULL);
    __wrap__free_r(NULL, hdrReent);
    void *hdrReentCalloc = __wrap__calloc_r(NULL, 4, 16);
    CHECK(hdrReentCalloc != NULL);
    __wrap__free_r(NULL, hdrReentCalloc);
    void *hdrReentAlign = __wrap__memalign_r(NULL, 32, 64);
    CHECK(hdrReentAlign != NULL);
    __wrap__free_r(NULL, hdrReentAlign);

    // Decoder scope enforces 4 MiB budget on malloc and realloc growth and releases cleanly.
    PortMemoryDecoderEnter();
    void *dec = PortMemoryHostHeaderlessMalloc(3u * 1024u * 1024u);
    CHECK(dec != NULL);
    errno = 0;
    CHECK(PortMemoryHostHeaderlessMalloc(2u * 1024u * 1024u) == NULL);
    CHECK(errno == ENOMEM);
    errno = 0;
    CHECK(PortMemoryHostHeaderlessRealloc(dec, 5u * 1024u * 1024u) == NULL);
    CHECK(errno == ENOMEM);
    dec = PortMemoryHostHeaderlessRealloc(dec, 3u * 1024u * 1024u + 512u * 1024u);
    CHECK(dec != NULL);
    dec = PortMemoryHostHeaderlessRealloc(dec, 1024u * 1024u);
    CHECK(dec != NULL);
    PortMemorySnapshot("hdrless-decoder-live");
    CHECK(strstr(decoderEvent, "decoder=1048576 ") != NULL);
    PortMemoryHostHeaderlessFree(dec);
    PortMemoryDecoderLeave();
    PortMemorySnapshot("hdrless-decoder-free");
    CHECK(strstr(heapEvent, "heap=0 ") != NULL);
    CHECK(strstr(decoderEvent, "decoder=0 ") != NULL);

    CHECK(badFreeCount == 0 && liveBaseCount == 0);
    PortMemorySetHostUsableSize(NULL);
}

int reserveFiles;
int reserveEvicts;
int reserveFlushes;
bool EvictForReserve(void *)
{
    if (reserveFiles == 0)
        return false;
    reserveFiles--;
    // The third file leaves the block that the reserve needs
    if (++reserveEvicts == 3)
        hostMallocForceFail = false;
    return true;
}
bool FlushForReserve(void *)
{
    reserveFlushes++;
    return true;
}

// The reserve is worth unused files, but only as many as it takes, and never more than eight.
void TestReserveEviction()
{
    reserveFiles = 20;
    hostMallocForceFail = true;
    PortMemoryReserveRefill(EvictForReserve, FlushForReserve);
    CHECK(reserveEvicts == 3 && reserveFlushes == 3 && liveBaseCount == 1);
    PortMemoryReserveRefill(EvictForReserve, FlushForReserve);
    CHECK(reserveEvicts == 3 && PortMemoryReserveRelease() && liveBaseCount == 0);

    hostMallocForceFail = true;
    reserveEvicts = 10;
    PortMemoryReserveRefill(EvictForReserve, FlushForReserve);
    CHECK(reserveEvicts == 18 && !PortMemoryReserveRelease());
    reserveFiles = 1;
    PortMemoryReserveRefill(EvictForReserve, FlushForReserve);
    CHECK(reserveEvicts == 19 && !PortMemoryReserveRelease());
    hostMallocForceFail = false;
}

// A failure reaches the rescue once with its size and need; a success never does.
void TestRescueHook()
{
    size_t lastBytes = 0;
    uint32_t failedBefore = PortMemoryFailedCount(&lastBytes);
    rescueCalls = 0;
    rescueAnswer = NULL;

    void *memory = PortMemoryMalloc(64, PORT_MEMORY_REQUIRED);
    CHECK(memory != NULL && rescueCalls == 0);
    __wrap_free(memory);

    hostMallocForceFail = true;
    CHECK(PortMemoryMalloc(100, PORT_MEMORY_RETRIED) == NULL);
    CHECK(rescueCalls == 1 && rescueSize == 100 && rescueNeed == PORT_MEMORY_RETRIED);
    CHECK(PortMemoryFailedCount(&lastBytes) == failedBefore + 1 && lastBytes == 100);
    unsigned char block[8];
    rescueAnswer = block;
    CHECK(PortMemoryMalloc(8, PORT_MEMORY_NEW) == block && rescueCalls == 2);
    // The plain allocator only counts, so its callers keep their own fallback.
    CHECK(__wrap_malloc(24) == NULL && rescueCalls == 2);
    CHECK(PortMemoryFailedCount(&lastBytes) == failedBefore + 3 && lastBytes == 24);
    PortMemoryReserveRefill();
    CHECK(!PortMemoryReserveRelease());
    hostMallocForceFail = false;

    PortMemoryReserveRefill();
    size_t live = liveBaseCount;
    CHECK(live == 1);
    PortMemoryReserveRefill();
    CHECK(liveBaseCount == live);
    CHECK(PortMemoryReserveRelease() && liveBaseCount == 0);
    CHECK(!PortMemoryReserveRelease());

    CHECK(!PortMemoryDecoderRefuses(64u * 1024u * 1024u));
    PortMemoryDecoderEnter();
    CHECK(!PortMemoryDecoderRefuses(1024) && PortMemoryDecoderRefuses(GTASA_3DS_DECODER_BUDGET));
    PortMemoryDecoderLeave();
}

#ifdef GTASA_3DS_TEST_HARNESS
uint64_t fakeTick = 1000;
extern "C" u64 svcGetSystemTick() { return fakeTick; }

void TestTexturePoolHold()
{
    PortMemorySetBudgets(1000, 500);
    PortMemoryTextureAlloc(200, 0);
    CHECK(PortMemoryTexturePoolFree() == 800);
    CHECK(!PortMemoryTestPoolHeld());
    CHECK(!PortMemoryTestPoolPollExpired());

    // Holding pool room zeroes free room and reports the budget as used.
    fakeTick = 1000;
    CHECK(PortMemoryTestPoolFillForMs(500) == 1000);
    CHECK(PortMemoryTestPoolHeld());
    CHECK(PortMemoryTexturePoolFree() == 0);
    PortMemoryUsage usage;
    PortMemoryGetUsage(&usage);
    CHECK(usage.textureUsed == 1000 && usage.textureBudget == 1000);

    // One tick before expiry keeps the hold active.
    uint64_t span = (500ULL * SYSCLOCK_ARM11) / 1000ULL;
    fakeTick = 1000 + span - 1;
    CHECK(PortMemoryTestPoolHeld() && PortMemoryTexturePoolFree() == 0);
    CHECK(!PortMemoryTestPoolPollExpired());

    // Reaching the deadline releases room and reports expiry exactly once.
    fakeTick = 1000 + span;
    CHECK(PortMemoryTexturePoolFree() == 800);
    CHECK(!PortMemoryTestPoolHeld());
    CHECK(PortMemoryTestPoolPollExpired());
    CHECK(!PortMemoryTestPoolPollExpired());

    // Explicit clear releases immediately without reporting an expiry event.
    CHECK(PortMemoryTestPoolFillForMs(1000) == 1000);
    CHECK(PortMemoryTexturePoolFree() == 0);
    CHECK(PortMemoryTestPoolFillForMs(0) == 0);
    CHECK(!PortMemoryTestPoolHeld() && PortMemoryTexturePoolFree() == 800);
    CHECK(!PortMemoryTestPoolPollExpired());

    PortMemoryTextureFree(200, 0);
    PortMemorySetBudgets(GTASA_3DS_TEXTURE_BUDGET, GTASA_3DS_STREAMING_MEMORY_BUDGET);
}
#endif

void TestMallocLockStats()
{
    PortMemoryHostResetMallocLockStats();
    PortMallocLockStats stats;
    PortMemoryMallocLockStatsGet(&stats);
    CHECK(stats.slowWaits == 0 && stats.maxWaitUs == 0 && stats.totalSlowUs == 0);

    // Non-main threads and short main-thread waits under 2 ms are not counted.
    const uint64_t ticksPerMs = SYSCLOCK_ARM11 / 1000ULL;
    PortMemoryHostRecordMallocLockWait(ticksPerMs * 5ULL, false);
    PortMemoryHostRecordMallocLockWait((1999ULL * SYSCLOCK_ARM11) / 1000000ULL, true);
    PortMemoryMallocLockStatsGet(&stats);
    CHECK(stats.slowWaits == 0 && stats.maxWaitUs == 0 && stats.totalSlowUs == 0);

    // Main-thread waits at or above 2 ms increment the counter and update the peak.
    PortMemoryHostRecordMallocLockWait((2000ULL * SYSCLOCK_ARM11 + 999999ULL) / 1000000ULL, true);
    PortMemoryHostRecordMallocLockWait((4500ULL * SYSCLOCK_ARM11 + 999999ULL) / 1000000ULL, true);
    PortMemoryHostRecordMallocLockWait((3100ULL * SYSCLOCK_ARM11 + 999999ULL) / 1000000ULL, true);
    PortMemoryMallocLockStatsGet(&stats);
    CHECK(stats.slowWaits == 3 && stats.maxWaitUs == 4500 && stats.totalSlowUs == 9600);
    PortMemoryHostResetMallocLockStats();
}

int main()
{
    TestLargestBlock();
    TestRescueHook();
    TestReserveEviction();
    TestReservationBudgets();
    TestTexturePool();
#ifdef GTASA_3DS_TEST_HARNESS
    TestTexturePoolHold();
#endif
    TestLinearRoom();
    TestLinearFragmentationRecovery();
    TestHeapHeadroomRecovery();
    TestCapturePauseWithPinnedTop();
    TestPinnedProgressAndSoftCeiling();
    TestAllocator();
    TestReallocMagicAndMemalignPadding();
    TestNewlibFreeR();
    TestHeaderlessAllocator();
    TestMallocLockStats();
    TestMainWatermark();
    TestWorkerWatermarks();
    CHECK(badFreeCount == 0);
    CHECK(liveBaseCount == 0);
    CHECK(PortMemoryWorkerStackAlloc(GTASA_3DS_WORKER_STACK_BUDGET));
    CHECK(!PortMemoryWorkerStackAlloc(1));
    PortMemoryWorkerStackFree(GTASA_3DS_WORKER_STACK_BUDGET);
    CHECK(PortMemoryWorkerStackAlloc(GTASA_3DS_MIXER_STACK_SIZE));
    PortMemoryWorkerStackFree(GTASA_3DS_MIXER_STACK_SIZE);

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all memory and non-destructive stack watermark checks passed\n");
    return 0;
}
