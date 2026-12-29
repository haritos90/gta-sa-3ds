#include <3ds.h>

#include "diagnostics_3ds.h"
#include "gpu_release_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"
#ifdef __3DS__
#include "rw_resources_3ds.h"
#endif

#include <errno.h>
#include <malloc.h>
#include <new>
#ifdef __3DS__
#include <reent.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char __start__[];
extern char __end__[];
extern unsigned char __tls_start[];
extern unsigned char __tls_end[];

struct _reent;

extern "C" {
extern unsigned char *portMainStackBottom;
extern unsigned char *portMainStackTop;
void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *memory, size_t size);
void __real_free(void *memory);
void *__real_memalign(size_t alignment, size_t size);
void *__real__malloc_r(struct _reent *reent, size_t size);
void *__real__calloc_r(struct _reent *reent, size_t count, size_t size);
void *__real__realloc_r(struct _reent *reent, void *memory, size_t size);
void *__real__memalign_r(struct _reent *reent, size_t alignment, size_t size);
void __real__free_r(struct _reent *reent, void *memory);
#if defined(__3DS__) && defined(GTASA_3DS_COUNTERS)
void __real___malloc_lock(struct _reent *reent);
#endif
}

namespace {

#if PORT_MEMORY_USE_HEADER
const uint32_t ALLOCATION_MAGIC = 0x47544d33;

enum AllocationKind {
    ALLOCATION_HEAP,
    ALLOCATION_DECODER,
};

struct AllocationHeader {
    uint32_t magic;
    void *base;
    size_t charge;
    size_t payload;
    uint32_t kind;
    size_t alignment;
};
#endif

// Separate high-churn allocator counters from mostly-read wrapped address bounds.
struct AllocCounters {
    volatile uint32_t heapCurrent;
    volatile uint32_t heapHighWater;
    volatile uint32_t heapRejected;
    volatile uint32_t heapFailed;
    volatile uint32_t decoderCurrent;
    volatile uint32_t decoderHighWater;
    volatile uint32_t decoderRejected;
    volatile uint32_t lastFailedBytes;
} __attribute__((aligned(32)));

#if PORT_MEMORY_USE_HEADER
struct WrappedBounds {
    uintptr_t min;
    uintptr_t max;
} __attribute__((aligned(32)));
#endif

AllocCounters allocCounters;
#if PORT_MEMORY_USE_HEADER
WrappedBounds wrappedBounds = {~(uintptr_t)0, 0};
#endif
__thread unsigned int decoderDepth;
// Guard depth preventing wrapped free hooks from recursing on real allocator calls.
__thread unsigned int realAllocatorDepth;
__thread bool memoryMainThread;
__thread PortWorkerStackWatermark *workerStackPending;
__thread size_t workerStackPendingBytes;
void *rescueReserve;
const uint64_t MALLOC_LOCK_SLOW_US = 2000u;
volatile uint32_t mallocLockSlowWaits;
volatile uint32_t mallocLockMaxWaitUs;
volatile uint64_t mallocLockTotalSlowUs;
#ifndef __3DS__
size_t (*hostUsableSizeHook)(void *memory);
#endif

volatile uint32_t streamingBufferCurrent;
volatile uint32_t streamingBufferHighWater;
volatile uint32_t streamingResidentCurrent;
volatile uint32_t streamingResidentHighWater;
volatile uint32_t textureLinearCurrent;
volatile uint32_t textureLinearHighWater;
volatile uint32_t textureVramCurrent;
volatile uint32_t textureVramHighWater;
volatile uint32_t textureDegradedCount;
volatile uint32_t textureDegradedBytes;
volatile uint32_t textureSubstitutedNow;
volatile uint32_t textureQueuedCurrent;
uint32_t textureBudget = GTASA_3DS_TEXTURE_BUDGET;
uint32_t streamingBudget = GTASA_3DS_STREAMING_MEMORY_BUDGET;
volatile uint32_t rasterCurrent;
volatile uint32_t rasterHighWater;
volatile uint32_t renderTargetCurrent;
volatile uint32_t renderTargetHighWater;
volatile uint32_t workerCurrent;
volatile uint32_t workerHighWater;
volatile uint32_t workerUsedHighWater;
uint32_t workerLastUsed;
volatile uint32_t mainStackHighWater;
// Cached result of the last main-stack watermark scan for periodic reports.
uint32_t mainStackLastUsed;
#ifdef __3DS__
volatile uint32_t rwResHighWater;
volatile uint32_t rwResPinnedHighWater;
#endif

void RaiseHighWater(volatile uint32_t *highWater, uint32_t value)
{
    uint32_t previous;
    do {
        previous = *highWater;
        if (previous >= value)
            return;
    } while (!__sync_bool_compare_and_swap(highWater, previous, value));
}

size_t MeasureMainStack()
{
    if (!portMainStackBottom || portMainStackTop <= portMainStackBottom)
        return 0;
    size_t size = (size_t)(portMainStackTop - portMainStackBottom);
    size_t unused = 0;
    while (unused < size && portMainStackBottom[unused] == 0xa5)
        unused++;
    size_t used = size - unused;
    RaiseHighWater(&mainStackHighWater, (uint32_t)used);
    mainStackLastUsed = (uint32_t)used;
    return used;
}

void CountFailure(size_t bytes)
{
    __sync_add_and_fetch(&allocCounters.heapFailed, 1);
    allocCounters.lastFailedBytes = (uint32_t)bytes;
}

bool AddCurrent(volatile uint32_t *current, uint32_t amount, uint32_t limit)
{
    uint32_t previous;
    do {
        previous = *current;
        if (previous > limit || amount > limit - previous)
            return false;
    } while (!__sync_bool_compare_and_swap(current, previous, previous + amount));
    return true;
}

#if PORT_MEMORY_USE_HEADER
bool ReserveAllocation(size_t charge, AllocationKind kind)
{
    if (charge > 0xffffffffu)
        return false;
    if (kind == ALLOCATION_DECODER && !AddCurrent(&allocCounters.decoderCurrent, (uint32_t)charge, GTASA_3DS_DECODER_BUDGET)) {
        __sync_add_and_fetch(&allocCounters.decoderRejected, 1);
        return false;
    }
    if (!AddCurrent(&allocCounters.heapCurrent, (uint32_t)charge, 0xffffffffu)) {
        if (kind == ALLOCATION_DECODER)
            __sync_sub_and_fetch(&allocCounters.decoderCurrent, (uint32_t)charge);
        if (kind == ALLOCATION_DECODER)
            __sync_add_and_fetch(&allocCounters.decoderRejected, 1);
        else
            __sync_add_and_fetch(&allocCounters.heapRejected, 1);
        return false;
    }
    return true;
}

void RecordAllocation(AllocationKind kind)
{
    RaiseHighWater(&allocCounters.heapHighWater, allocCounters.heapCurrent);
    if (kind == ALLOCATION_DECODER)
        RaiseHighWater(&allocCounters.decoderHighWater, allocCounters.decoderCurrent);
}

void ReleaseAllocation(const AllocationHeader *header)
{
    __sync_sub_and_fetch(&allocCounters.heapCurrent, (uint32_t)header->charge);
    if (header->kind == ALLOCATION_DECODER)
        __sync_sub_and_fetch(&allocCounters.decoderCurrent, (uint32_t)header->charge);
}

AllocationHeader *HeaderFrom(void *memory)
{
    return (AllocationHeader *)((unsigned char *)memory - sizeof(AllocationHeader));
}

// Compute aligned header prefix size without double-padding memalign requests.
bool HeaderPrefixSize(size_t alignment, size_t *outPrefix)
{
    if (alignment == 0) {
        *outPrefix = sizeof(AllocationHeader);
        return true;
    }
    if ((alignment & (alignment - 1)) != 0)
        return false;
    if (alignment - 1 > 0xffffffffu - sizeof(AllocationHeader))
        return false;
    size_t prefix = (sizeof(AllocationHeader) + alignment - 1) & ~(alignment - 1);
    if (prefix > 0xffffffffu)
        return false;
    *outPrefix = prefix;
    return true;
}

#ifndef __3DS__
// Track live wrapped pointers on host builds where malloc zones have unmapped guard pages.
const size_t HOST_WRAPPED_INITIAL_CAP = 4096;
void *hostWrappedInline[HOST_WRAPPED_INITIAL_CAP];
void **hostWrappedAddrs = hostWrappedInline;
size_t hostWrappedCount;
size_t hostWrappedCap = HOST_WRAPPED_INITIAL_CAP;
volatile int hostWrappedLock;

bool HostWrappedEnsureCapacityLocked()
{
    if (hostWrappedCount < hostWrappedCap)
        return true;
    size_t nextCap = hostWrappedCap * 2;
    if (nextCap <= hostWrappedCap || nextCap > ((size_t)-1) / sizeof(void *))
        return false;
    realAllocatorDepth++;
    void **grown;
    if (hostWrappedAddrs == hostWrappedInline) {
        grown = (void **)__real_realloc(NULL, nextCap * sizeof(void *));
        if (grown)
            memcpy(grown, hostWrappedInline, hostWrappedCount * sizeof(void *));
    } else {
        grown = (void **)__real_realloc(hostWrappedAddrs, nextCap * sizeof(void *));
    }
    realAllocatorDepth--;
    if (!grown)
        return false;
    hostWrappedAddrs = grown;
    hostWrappedCap = nextCap;
    return true;
}

bool HostWrappedTrackLocked(void *memory)
{
    for (size_t i = 0; i < hostWrappedCount; i++) {
        if (hostWrappedAddrs[i] == memory)
            return true;
    }
    if (!HostWrappedEnsureCapacityLocked())
        return false;
    hostWrappedAddrs[hostWrappedCount++] = memory;
    return true;
}

bool HostWrappedTrack(void *memory)
{
    while (__sync_lock_test_and_set(&hostWrappedLock, 1))
        ;
    bool tracked = HostWrappedTrackLocked(memory);
    __sync_lock_release(&hostWrappedLock);
    return tracked;
}

bool HostWrappedPrepareReplace(void *oldMemory)
{
    while (__sync_lock_test_and_set(&hostWrappedLock, 1))
        ;
    for (size_t i = 0; i < hostWrappedCount; i++) {
        if (hostWrappedAddrs[i] == oldMemory) {
            __sync_lock_release(&hostWrappedLock);
            return true;
        }
    }
    bool ready = HostWrappedEnsureCapacityLocked();
    __sync_lock_release(&hostWrappedLock);
    return ready;
}

bool HostWrappedReplace(void *oldMemory, void *newMemory)
{
    while (__sync_lock_test_and_set(&hostWrappedLock, 1))
        ;
    for (size_t i = 0; i < hostWrappedCount; i++) {
        if (hostWrappedAddrs[i] == oldMemory) {
            hostWrappedAddrs[i] = newMemory;
            __sync_lock_release(&hostWrappedLock);
            return true;
        }
    }
    bool tracked = HostWrappedTrackLocked(newMemory);
    __sync_lock_release(&hostWrappedLock);
    return tracked;
}

void HostWrappedUntrack(void *memory)
{
    void **toFree = NULL;
    while (__sync_lock_test_and_set(&hostWrappedLock, 1))
        ;
    for (size_t i = 0; i < hostWrappedCount; i++) {
        if (hostWrappedAddrs[i] == memory) {
            hostWrappedAddrs[i] = hostWrappedAddrs[--hostWrappedCount];
            if (hostWrappedCount == 0 && hostWrappedAddrs != hostWrappedInline) {
                toFree = hostWrappedAddrs;
                hostWrappedAddrs = hostWrappedInline;
                hostWrappedCap = HOST_WRAPPED_INITIAL_CAP;
            }
            break;
        }
    }
    __sync_lock_release(&hostWrappedLock);
    if (toFree) {
        realAllocatorDepth++;
        __real_free(toFree);
        realAllocatorDepth--;
    }
}

bool HostWrappedContains(void *memory)
{
    while (__sync_lock_test_and_set(&hostWrappedLock, 1))
        ;
    bool found = false;
    for (size_t i = 0; i < hostWrappedCount; i++) {
        if (hostWrappedAddrs[i] == memory) {
            found = true;
            break;
        }
    }
    __sync_lock_release(&hostWrappedLock);
    return found;
}
#endif

void UpdateWrappedBounds(void *memory)
{
    uintptr_t addr = (uintptr_t)memory;
    uintptr_t previous = __atomic_load_n(&wrappedBounds.min, __ATOMIC_ACQUIRE);
    while (previous > addr &&
           !__atomic_compare_exchange_n(&wrappedBounds.min, &previous, addr, false, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE))
        ;
    previous = __atomic_load_n(&wrappedBounds.max, __ATOMIC_ACQUIRE);
    while (previous < addr &&
           !__atomic_compare_exchange_n(&wrappedBounds.max, &previous, addr, false, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE))
        ;
}

// Track address bounds of wrapped allocations to speed up header validation.
bool TrackWrappedAddress(void *memory)
{
#ifndef __3DS__
    if (!HostWrappedTrack(memory))
        return false;
#endif
    UpdateWrappedBounds(memory);
    return true;
}

bool ReplaceWrappedAddress(void *oldMemory, void *newMemory)
{
#ifndef __3DS__
    if (!HostWrappedReplace(oldMemory, newMemory))
        return false;
#else
    (void)oldMemory;
#endif
    UpdateWrappedBounds(newMemory);
    return true;
}

void UntrackWrappedAddress(void *memory)
{
#ifndef __3DS__
    HostWrappedUntrack(memory);
#else
    (void)memory;
#endif
}

// Verify allocation header integrity before stripping wrapper and freeing base pointer.
bool IsWrappedHeader(void *memory)
{
    uintptr_t addr = (uintptr_t)memory;
    uintptr_t minAddr = __atomic_load_n(&wrappedBounds.min, __ATOMIC_ACQUIRE);
    uintptr_t maxAddr = __atomic_load_n(&wrappedBounds.max, __ATOMIC_ACQUIRE);
    if (addr < sizeof(AllocationHeader) || addr < minAddr || addr > maxAddr)
        return false;
#ifndef __3DS__
    if (!HostWrappedContains(memory))
        return false;
#endif
    const AllocationHeader *header = HeaderFrom(memory);
    if (header->magic != ALLOCATION_MAGIC)
        return false;
    if (header->kind != ALLOCATION_HEAP && header->kind != ALLOCATION_DECODER)
        return false;
    size_t alignment = header->alignment;
    if (alignment && ((alignment & (alignment - 1)) != 0 || (addr & (alignment - 1)) != 0))
        return false;
    size_t prefix = 0;
    if (!HeaderPrefixSize(alignment, &prefix))
        return false;
    uintptr_t headerAddr = (uintptr_t)header;
    uintptr_t baseAddr = (uintptr_t)header->base;
    if (baseAddr > headerAddr || headerAddr - baseAddr != prefix - sizeof(AllocationHeader))
        return false;
    if (alignment && (baseAddr & (alignment - 1)) != 0)
        return false;
    if (header->payload > 0xffffffffu - prefix)
        return false;
    if (header->charge != header->payload + prefix)
        return false;
    return true;
}

void *Allocate(size_t size, size_t alignment, AllocationKind kind)
{
    size_t prefix = 0;
    if (!HeaderPrefixSize(alignment, &prefix) || size > 0xffffffffu - prefix) {
        errno = ENOMEM;
        return NULL;
    }
    size_t charge = prefix + size;
    if (!ReserveAllocation(charge, kind)) {
        errno = ENOMEM;
        return NULL;
    }

    size_t total = prefix + size;
    realAllocatorDepth++;
    void *base = alignment ? __real_memalign(alignment, total) : __real_malloc(total);
    realAllocatorDepth--;
    if (!base) {
        CountFailure(size);
        AllocationHeader failed;
        failed.charge = charge;
        failed.kind = kind;
        ReleaseAllocation(&failed);
        errno = ENOMEM;
        return NULL;
    }

    uintptr_t aligned = (uintptr_t)base + prefix;
    AllocationHeader *header = (AllocationHeader *)(aligned - sizeof(AllocationHeader));
    header->magic = ALLOCATION_MAGIC;
    header->base = base;
    header->charge = charge;
    header->payload = size;
    header->kind = kind;
    header->alignment = alignment;
    if (!TrackWrappedAddress((void *)aligned)) {
        CountFailure(size);
        header->magic = 0;
        ReleaseAllocation(header);
        realAllocatorDepth++;
        __real_free(base);
        realAllocatorDepth--;
        errno = ENOMEM;
        return NULL;
    }
    RecordAllocation(kind);
    return (void *)aligned;
}
#endif

void PaintWorkerStack(void *memory, size_t payload)
{
    if (!workerStackPending)
        return;

    PortWorkerStackWatermark *watermark = workerStackPending;
    size_t stackBytes = workerStackPendingBytes;
    workerStackPending = NULL;
    workerStackPendingBytes = 0;
    if (!memory)
        return;

    size_t tlsBytes = (size_t)(__tls_end - __tls_start);
    if (payload < tlsBytes + stackBytes)
        return;
    unsigned char *base = (unsigned char *)memory;
    unsigned char *top = base + payload - tlsBytes;
    unsigned char *bottom = top - stackBytes;
    if (bottom < base || top > base + payload)
        return;

    watermark->bottom = bottom;
    watermark->entry = top;
    watermark->measured = stackBytes;
    watermark->reserve = 0;
    memset(bottom, 0xa5, stackBytes);
}

#if !PORT_MEMORY_USE_HEADER || !defined(__3DS__)
void AddCurrentSaturating(volatile uint32_t *current, volatile uint32_t *highWater, size_t bytes)
{
    if (!bytes)
        return;
    uint32_t amount = bytes > 0xffffffffu ? 0xffffffffu : (uint32_t)bytes;
    uint32_t previous;
    uint32_t next;
    do {
        previous = *current;
        next = amount > 0xffffffffu - previous ? 0xffffffffu : previous + amount;
    } while (!__sync_bool_compare_and_swap(current, previous, next));
    if (highWater)
        RaiseHighWater(highWater, next);
}

// Saturate at zero so freeing unwrapped runtime allocations never underflows live counters.
void SubCurrentSaturating(volatile uint32_t *current, size_t bytes)
{
    if (!bytes)
        return;
    uint32_t amount = bytes > 0xffffffffu ? 0xffffffffu : (uint32_t)bytes;
    uint32_t previous;
    uint32_t next;
    do {
        previous = *current;
        next = previous > amount ? previous - amount : 0u;
    } while (!__sync_bool_compare_and_swap(current, previous, next));
}

size_t QueryUsableSize(void *memory)
{
    if (!memory)
        return 0;
#ifdef __3DS__
    return malloc_usable_size(memory);
#else
    return hostUsableSizeHook ? hostUsableSizeHook(memory) : 0;
#endif
}

bool HeaderlessReserveDecoder(size_t bytes, bool *outDecoder)
{
    if (bytes > 0xffffffffu) {
        errno = ENOMEM;
        return false;
    }
    bool decoder = decoderDepth != 0;
    *outDecoder = decoder;
    if (decoder && !AddCurrent(&allocCounters.decoderCurrent, (uint32_t)bytes, GTASA_3DS_DECODER_BUDGET)) {
        __sync_add_and_fetch(&allocCounters.decoderRejected, 1);
        errno = ENOMEM;
        return false;
    }
    return true;
}

void *HeaderlessFinishAlloc(void *memory, size_t requestedBytes, bool decoder)
{
    if (!memory) {
        CountFailure(requestedBytes);
        if (decoder)
            SubCurrentSaturating(&allocCounters.decoderCurrent, requestedBytes);
        errno = ENOMEM;
        return NULL;
    }
    size_t usable = QueryUsableSize(memory);
    AddCurrentSaturating(&allocCounters.heapCurrent, &allocCounters.heapHighWater, usable);
    if (decoder) {
        if (usable > requestedBytes)
            AddCurrentSaturating(&allocCounters.decoderCurrent, &allocCounters.decoderHighWater,
                                 usable - requestedBytes);
        else if (requestedBytes > usable)
            SubCurrentSaturating(&allocCounters.decoderCurrent, requestedBytes - usable);
        RaiseHighWater(&allocCounters.decoderHighWater, allocCounters.decoderCurrent);
    }
    return memory;
}

void *HeaderlessMalloc(size_t size)
{
    bool decoder = false;
    if (!HeaderlessReserveDecoder(size, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real_malloc(size);
    realAllocatorDepth--;
    return HeaderlessFinishAlloc(memory, size, decoder);
}

void *HeaderlessCalloc(size_t count, size_t size)
{
    if (count && size > (size_t)-1 / count) {
        errno = ENOMEM;
        return NULL;
    }
    size_t bytes = count * size;
    bool decoder = false;
    if (!HeaderlessReserveDecoder(bytes, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real_calloc(count, size);
    realAllocatorDepth--;
    return HeaderlessFinishAlloc(memory, bytes, decoder);
}

void *HeaderlessMemalign(size_t alignment, size_t size)
{
    if (!alignment || (alignment & (alignment - 1))) {
        errno = EINVAL;
        return NULL;
    }
    bool decoder = false;
    if (!HeaderlessReserveDecoder(size, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real_memalign(alignment, size);
    realAllocatorDepth--;
    memory = HeaderlessFinishAlloc(memory, size, decoder);
    PaintWorkerStack(memory, size);
    return memory;
}

void HeaderlessFree(void *memory)
{
    if (!memory)
        return;
    if (realAllocatorDepth) {
        __real_free(memory);
        return;
    }
    size_t usable = QueryUsableSize(memory);
    SubCurrentSaturating(&allocCounters.heapCurrent, usable);
    if (decoderDepth)
        SubCurrentSaturating(&allocCounters.decoderCurrent, usable);
    realAllocatorDepth++;
    __real_free(memory);
    realAllocatorDepth--;
}

void HeaderlessFreeR(struct _reent *reent, void *memory)
{
    if (!memory)
        return;
    if (realAllocatorDepth) {
        __real__free_r(reent, memory);
        return;
    }
    size_t usable = QueryUsableSize(memory);
    SubCurrentSaturating(&allocCounters.heapCurrent, usable);
    if (decoderDepth)
        SubCurrentSaturating(&allocCounters.decoderCurrent, usable);
    realAllocatorDepth++;
    __real__free_r(reent, memory);
    realAllocatorDepth--;
}

void *HeaderlessRealloc(void *memory, size_t size)
{
    if (!memory)
        return HeaderlessMalloc(size);
    if (!size) {
        HeaderlessFree(memory);
        return NULL;
    }
    if (size > 0xffffffffu) {
        errno = ENOMEM;
        return NULL;
    }
    // Query usable size before realloc so moved or shrunk blocks keep counters exact.
    size_t oldUsable = QueryUsableSize(memory);
    bool decoder = decoderDepth != 0;
    size_t reservedDecoder = 0;
    if (decoder && size > oldUsable) {
        reservedDecoder = size - oldUsable;
        if (!AddCurrent(&allocCounters.decoderCurrent, (uint32_t)reservedDecoder, GTASA_3DS_DECODER_BUDGET)) {
            __sync_add_and_fetch(&allocCounters.decoderRejected, 1);
            errno = ENOMEM;
            return NULL;
        }
    }
    realAllocatorDepth++;
    void *replacement = __real_realloc(memory, size);
    realAllocatorDepth--;
    if (!replacement) {
        CountFailure(size);
        if (reservedDecoder)
            SubCurrentSaturating(&allocCounters.decoderCurrent, reservedDecoder);
        errno = ENOMEM;
        return NULL;
    }
    size_t newUsable = QueryUsableSize(replacement);
    if (newUsable > oldUsable)
        AddCurrentSaturating(&allocCounters.heapCurrent, &allocCounters.heapHighWater, newUsable - oldUsable);
    else if (oldUsable > newUsable)
        SubCurrentSaturating(&allocCounters.heapCurrent, oldUsable - newUsable);
    if (decoder) {
        size_t accounted = reservedDecoder ? size : oldUsable;
        if (newUsable > accounted)
            AddCurrentSaturating(&allocCounters.decoderCurrent, &allocCounters.decoderHighWater,
                                 newUsable - accounted);
        else if (accounted > newUsable)
            SubCurrentSaturating(&allocCounters.decoderCurrent, accounted - newUsable);
        RaiseHighWater(&allocCounters.decoderHighWater, allocCounters.decoderCurrent);
    }
    return replacement;
}

void *HeaderlessMallocR(struct _reent *reent, size_t size)
{
    if (realAllocatorDepth)
        return __real__malloc_r(reent, size);
    bool decoder = false;
    if (!HeaderlessReserveDecoder(size, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real__malloc_r(reent, size);
    realAllocatorDepth--;
    return HeaderlessFinishAlloc(memory, size, decoder);
}

void *HeaderlessCallocR(struct _reent *reent, size_t count, size_t size)
{
    if (realAllocatorDepth)
        return __real__calloc_r(reent, count, size);
    if (count && size > (size_t)-1 / count) {
        errno = ENOMEM;
        return NULL;
    }
    size_t bytes = count * size;
    bool decoder = false;
    if (!HeaderlessReserveDecoder(bytes, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real__calloc_r(reent, count, size);
    realAllocatorDepth--;
    return HeaderlessFinishAlloc(memory, bytes, decoder);
}

void *HeaderlessMemalignR(struct _reent *reent, size_t alignment, size_t size)
{
    if (realAllocatorDepth)
        return __real__memalign_r(reent, alignment, size);
    if (!alignment || (alignment & (alignment - 1))) {
        errno = EINVAL;
        return NULL;
    }
    bool decoder = false;
    if (!HeaderlessReserveDecoder(size, &decoder))
        return NULL;
    realAllocatorDepth++;
    void *memory = __real__memalign_r(reent, alignment, size);
    realAllocatorDepth--;
    memory = HeaderlessFinishAlloc(memory, size, decoder);
    PaintWorkerStack(memory, size);
    return memory;
}

void *HeaderlessReallocR(struct _reent *reent, void *memory, size_t size)
{
    if (realAllocatorDepth)
        return __real__realloc_r(reent, memory, size);
    if (!memory)
        return HeaderlessMallocR(reent, size);
    if (!size) {
        HeaderlessFreeR(reent, memory);
        return NULL;
    }
    if (size > 0xffffffffu) {
        errno = ENOMEM;
        return NULL;
    }
    size_t oldUsable = QueryUsableSize(memory);
    bool decoder = decoderDepth != 0;
    size_t reservedDecoder = 0;
    if (decoder && size > oldUsable) {
        reservedDecoder = size - oldUsable;
        if (!AddCurrent(&allocCounters.decoderCurrent, (uint32_t)reservedDecoder, GTASA_3DS_DECODER_BUDGET)) {
            __sync_add_and_fetch(&allocCounters.decoderRejected, 1);
            errno = ENOMEM;
            return NULL;
        }
    }
    realAllocatorDepth++;
    void *replacement = __real__realloc_r(reent, memory, size);
    realAllocatorDepth--;
    if (!replacement) {
        CountFailure(size);
        if (reservedDecoder)
            SubCurrentSaturating(&allocCounters.decoderCurrent, reservedDecoder);
        errno = ENOMEM;
        return NULL;
    }
    size_t newUsable = QueryUsableSize(replacement);
    if (newUsable > oldUsable)
        AddCurrentSaturating(&allocCounters.heapCurrent, &allocCounters.heapHighWater, newUsable - oldUsable);
    else if (oldUsable > newUsable)
        SubCurrentSaturating(&allocCounters.heapCurrent, oldUsable - newUsable);
    if (decoder) {
        size_t accounted = reservedDecoder ? size : oldUsable;
        if (newUsable > accounted)
            AddCurrentSaturating(&allocCounters.decoderCurrent, &allocCounters.decoderHighWater,
                                 newUsable - accounted);
        else if (accounted > newUsable)
            SubCurrentSaturating(&allocCounters.decoderCurrent, accounted - newUsable);
        RaiseHighWater(&allocCounters.decoderHighWater, allocCounters.decoderCurrent);
    }
    return replacement;
}
#endif

void RecordMallocLockWait(uint64_t elapsedTicks, bool isMain)
{
    if (!isMain)
        return;
    uint64_t elapsedUs = (elapsedTicks * 1000000ULL) / SYSCLOCK_ARM11;
    if (elapsedUs < MALLOC_LOCK_SLOW_US)
        return;
    uint32_t us32 = elapsedUs > 0xffffffffu ? 0xffffffffu : (uint32_t)elapsedUs;
    __sync_add_and_fetch(&mallocLockSlowWaits, 1u);
    __sync_add_and_fetch(&mallocLockTotalSlowUs, elapsedUs);
    RaiseHighWater(&mallocLockMaxWaitUs, us32);
}

void TrackAlloc(volatile uint32_t *current, volatile uint32_t *highWater, size_t bytes)
{
    uint32_t value = __sync_add_and_fetch(current, (uint32_t)bytes);
    RaiseHighWater(highWater, value);
}

}  // namespace

#if PORT_MEMORY_USE_HEADER
extern "C" void *__wrap_malloc(size_t size)
{
    return Allocate(size, 0, decoderDepth ? ALLOCATION_DECODER : ALLOCATION_HEAP);
}

extern "C" void *__wrap_calloc(size_t count, size_t size)
{
    if (count && size > (size_t)-1 / count) {
        errno = ENOMEM;
        return NULL;
    }
    size_t bytes = count * size;
    void *memory = __wrap_malloc(bytes);
    if (memory)
        memset(memory, 0, bytes);
    return memory;
}

extern "C" void *__wrap_memalign(size_t alignment, size_t size)
{
    if (!alignment || (alignment & (alignment - 1))) {
        errno = EINVAL;
        return NULL;
    }
    void *memory = Allocate(size, alignment, decoderDepth ? ALLOCATION_DECODER : ALLOCATION_HEAP);
    PaintWorkerStack(memory, size);
    return memory;
}

extern "C" void __wrap_free(void *memory)
{
    if (!memory)
        return;
    if (!IsWrappedHeader(memory)) {
        realAllocatorDepth++;
        __real_free(memory);
        realAllocatorDepth--;
        return;
    }
    AllocationHeader *header = HeaderFrom(memory);
    void *base = header->base;
    ReleaseAllocation(header);
    header->magic = 0;
    UntrackWrappedAddress(memory);
    realAllocatorDepth++;
    __real_free(base);
    realAllocatorDepth--;
}

// Forward newlib internal allocations unwrapped in header mode because IsWrappedHeader skips them.
extern "C" void *__wrap__malloc_r(struct _reent *reent, size_t size)
{
    realAllocatorDepth++;
    void *memory = __real__malloc_r(reent, size);
    realAllocatorDepth--;
    return memory;
}

extern "C" void *__wrap__calloc_r(struct _reent *reent, size_t count, size_t size)
{
    realAllocatorDepth++;
    void *memory = __real__calloc_r(reent, count, size);
    realAllocatorDepth--;
    return memory;
}

extern "C" void *__wrap__memalign_r(struct _reent *reent, size_t alignment, size_t size)
{
    realAllocatorDepth++;
    void *memory = __real__memalign_r(reent, alignment, size);
    realAllocatorDepth--;
    return memory;
}

extern "C" void *__wrap_realloc(void *memory, size_t size);

extern "C" void *__wrap__realloc_r(struct _reent *reent, void *memory, size_t size)
{
    if (!realAllocatorDepth && memory && IsWrappedHeader(memory))
        return __wrap_realloc(memory, size);
    realAllocatorDepth++;
    void *replacement = __real__realloc_r(reent, memory, size);
    realAllocatorDepth--;
    return replacement;
}

// Intercept newlib _free_r to release wrapped headers unless inside real allocator.
extern "C" void __wrap__free_r(struct _reent *reent, void *memory)
{
    if (!memory)
        return;
    if (realAllocatorDepth || !IsWrappedHeader(memory)) {
        realAllocatorDepth++;
        __real__free_r(reent, memory);
        realAllocatorDepth--;
        return;
    }
    AllocationHeader *header = HeaderFrom(memory);
    void *base = header->base;
    ReleaseAllocation(header);
    header->magic = 0;
    UntrackWrappedAddress(memory);
    realAllocatorDepth++;
    __real__free_r(reent, base);
    realAllocatorDepth--;
}

extern "C" void *__wrap_realloc(void *memory, size_t size)
{
    if (!memory)
        return __wrap_malloc(size);
    if (!size) {
        __wrap_free(memory);
        return NULL;
    }

    if (!IsWrappedHeader(memory)) {
        realAllocatorDepth++;
        void *result = __real_realloc(memory, size);
        realAllocatorDepth--;
        return result;
    }
    AllocationHeader *header = HeaderFrom(memory);

    if (header->alignment) {
        void *replacement = Allocate(size, header->alignment, (AllocationKind)header->kind);
        if (!replacement)
            return NULL;
        memcpy(replacement, memory, size < header->payload ? size : header->payload);
        __wrap_free(memory);
        return replacement;
    }

    size_t charge = size + sizeof(AllocationHeader);
    size_t oldCharge = header->charge;
    AllocationKind kind = (AllocationKind)header->kind;
    if (charge < size) {
        errno = ENOMEM;
        return NULL;
    }
#ifndef __3DS__
    if (!HostWrappedPrepareReplace(memory)) {
        CountFailure(size);
        errno = ENOMEM;
        return NULL;
    }
#endif
    if (charge > oldCharge && !ReserveAllocation(charge - oldCharge, kind)) {
        errno = ENOMEM;
        return NULL;
    }

    // Clear magic before reallocating so moved old blocks never match wrapped-header checks.
    void *base = header->base;
    header->magic = 0;
    realAllocatorDepth++;
    AllocationHeader *replacement = (AllocationHeader *)__real_realloc(base, charge);
    realAllocatorDepth--;
    if (!replacement) {
        header->magic = ALLOCATION_MAGIC;
        CountFailure(size);
        if (charge > oldCharge) {
            AllocationHeader failed;
            failed.charge = charge - oldCharge;
            failed.kind = kind;
            ReleaseAllocation(&failed);
        }
        errno = ENOMEM;
        return NULL;
    }
    if (charge < oldCharge) {
        AllocationHeader released;
        released.charge = oldCharge - charge;
        released.kind = kind;
        ReleaseAllocation(&released);
    }
    replacement->magic = ALLOCATION_MAGIC;
    replacement->base = replacement;
    replacement->charge = charge;
    replacement->payload = size;
    replacement->kind = kind;
    replacement->alignment = 0;
    if (!ReplaceWrappedAddress(memory, replacement + 1)) {
        CountFailure(size);
        replacement->magic = 0;
        ReleaseAllocation(replacement);
        realAllocatorDepth++;
        __real_free(replacement);
        realAllocatorDepth--;
        errno = ENOMEM;
        return NULL;
    }
    RecordAllocation(kind);
    return replacement + 1;
}
#else
extern "C" void *__wrap_malloc(size_t size)
{
    return HeaderlessMalloc(size);
}

extern "C" void *__wrap_calloc(size_t count, size_t size)
{
    return HeaderlessCalloc(count, size);
}

extern "C" void *__wrap_memalign(size_t alignment, size_t size)
{
    return HeaderlessMemalign(alignment, size);
}

extern "C" void __wrap_free(void *memory)
{
    HeaderlessFree(memory);
}

// Intercept newlib reentrant allocators so internal buffers balance against _free_r.
extern "C" void *__wrap__malloc_r(struct _reent *reent, size_t size)
{
    return HeaderlessMallocR(reent, size);
}

extern "C" void *__wrap__calloc_r(struct _reent *reent, size_t count, size_t size)
{
    return HeaderlessCallocR(reent, count, size);
}

extern "C" void *__wrap__memalign_r(struct _reent *reent, size_t alignment, size_t size)
{
    return HeaderlessMemalignR(reent, alignment, size);
}

extern "C" void *__wrap_realloc(void *memory, size_t size);

extern "C" void *__wrap__realloc_r(struct _reent *reent, void *memory, size_t size)
{
    return HeaderlessReallocR(reent, memory, size);
}

// Intercept newlib _free_r to update usable-size counters unless inside real allocator.
extern "C" void __wrap__free_r(struct _reent *reent, void *memory)
{
    HeaderlessFreeR(reent, memory);
}

extern "C" void *__wrap_realloc(void *memory, size_t size)
{
    return HeaderlessRealloc(memory, size);
}
#endif

#if defined(__3DS__) && defined(GTASA_3DS_COUNTERS)
extern "C" void __wrap___malloc_lock(struct _reent *reent)
{
    if (!memoryMainThread) {
        __real___malloc_lock(reent);
        return;
    }
    u64 start = svcGetSystemTick();
    __real___malloc_lock(reent);
    RecordMallocLockWait(svcGetSystemTick() - start, true);
}
#endif

namespace {

__attribute__((noinline, cold)) void *MallocShort(size_t size, uint32_t need)
{
    void *memory = PortHeapShort(size, need);
    if (!memory && need == PORT_MEMORY_NEW)
        abort();
    return memory;
}

}  // namespace

// Inlining the allocator keeps one failure test and one call on the successful path.
__attribute__((flatten)) void *PortMemoryMalloc(size_t size, uint32_t need)
{
    void *memory = __wrap_malloc(size);
    return memory ? memory : MallocShort(size, need);
}

#ifdef __3DS__
#if __cplusplus < 201103L
void *operator new(size_t size) throw(std::bad_alloc)
#else
void *operator new(size_t size)
#endif
{
    return PortMemoryMalloc(size ? size : 1, PORT_MEMORY_NEW);
}

#if __cplusplus < 201103L
void *operator new[](size_t size) throw(std::bad_alloc)
#else
void *operator new[](size_t size)
#endif
{
    return PortMemoryMalloc(size ? size : 1, PORT_MEMORY_NEW);
}

void *operator new(size_t size, const std::nothrow_t &)
#if __cplusplus < 201103L
    throw()
#else
    noexcept
#endif
{
    return malloc(size ? size : 1);
}

void *operator new[](size_t size, const std::nothrow_t &)
#if __cplusplus < 201103L
    throw()
#else
    noexcept
#endif
{
    return malloc(size ? size : 1);
}
#endif

void PortMemoryReserveRefill(bool (*evictOne)(void *), bool (*releaseDeferred)(void *))
{
    static const unsigned int MAX_EVICTS = 8u;
    if (__atomic_load_n(&rescueReserve, __ATOMIC_ACQUIRE))
        return;
    void *block;
    for (unsigned int evicted = 0u;; evicted++) {
        realAllocatorDepth++;
        block = __real_malloc(GTASA_3DS_HEAP_RESCUE_RESERVE);
        realAllocatorDepth--;
        if (block || !evictOne || evicted == MAX_EVICTS || !evictOne(NULL))
            break;
        if (releaseDeferred)
            releaseDeferred(NULL);
    }
    __atomic_store_n(&rescueReserve, block, __ATOMIC_RELEASE);
}

bool PortMemoryReserveRelease()
{
    void *block = __atomic_exchange_n(&rescueReserve, (void *)NULL, __ATOMIC_ACQ_REL);
    if (!block)
        return false;
    realAllocatorDepth++;
    __real_free(block);
    realAllocatorDepth--;
    return true;
}

bool PortMemoryDecoderRefuses(size_t bytes)
{
#if PORT_MEMORY_USE_HEADER
    if (bytes > (size_t)-1 - sizeof(AllocationHeader))
        return decoderDepth != 0;
    bytes += sizeof(AllocationHeader);
#endif
    uint32_t used = allocCounters.decoderCurrent;
    return decoderDepth && (used >= GTASA_3DS_DECODER_BUDGET || bytes > GTASA_3DS_DECODER_BUDGET - used);
}

size_t PortMemoryHeapUsed()
{
    return allocCounters.heapCurrent;
}

uint32_t PortMemoryFailedCount(size_t *lastBytes)
{
    *lastBytes = allocCounters.lastFailedBytes;
    return allocCounters.heapFailed;
}

#ifdef GTASA_3DS_TEST_HARNESS
namespace {

// Blocks taken by PortMemoryTestFill, each holding the address of the next.
void *testBlocks;
size_t testBlockBytes;

}  // namespace

size_t PortMemoryTestFill(size_t keepBytes)
{
    size_t taken = 0;
    realAllocatorDepth++;
    void *kept = keepBytes ? __real_malloc(keepBytes) : NULL;
    if (kept || !keepBytes) {
        for (size_t block = 1024 * 1024; block >= 16; block /= 2)
            while (void *memory = __real_malloc(block)) {
                *(void **)memory = testBlocks;
                testBlocks = memory;
                taken += block;
            }
    }
    if (kept)
        __real_free(kept);
    realAllocatorDepth--;
    testBlockBytes += taken;
    return taken;
}

size_t PortMemoryTestFree()
{
    size_t freed = testBlockBytes;
    realAllocatorDepth++;
    while (testBlocks) {
        void *next = *(void **)testBlocks;
        __real_free(testBlocks);
        testBlocks = next;
    }
    realAllocatorDepth--;
    testBlockBytes = 0;
    return freed;
}

namespace {

uint64_t testPoolHoldUntilTick;
uint32_t testPoolHoldExpiredPending;

bool TestPoolHoldActive()
{
    uint64_t until = __atomic_load_n(&testPoolHoldUntilTick, __ATOMIC_ACQUIRE);
    if (!until)
        return false;
    if (svcGetSystemTick() < until)
        return true;
    uint64_t expected = until;
    if (__atomic_compare_exchange_n(&testPoolHoldUntilTick, &expected, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        __atomic_store_n(&testPoolHoldExpiredPending, 1, __ATOMIC_RELEASE);
    return false;
}

}  // namespace

size_t PortMemoryTestPoolFillForMs(uint32_t durationMs)
{
    __atomic_store_n(&testPoolHoldExpiredPending, 0, __ATOMIC_RELEASE);
    if (!durationMs) {
        __atomic_store_n(&testPoolHoldUntilTick, 0, __ATOMIC_RELEASE);
        return 0;
    }
    uint64_t until = svcGetSystemTick() + ((uint64_t)durationMs * SYSCLOCK_ARM11) / 1000ULL;
    // Reserve zero as the inactive sentinel even if the tick sum wraps.
    if (!until)
        until = 1;
    __atomic_store_n(&testPoolHoldUntilTick, until, __ATOMIC_RELEASE);
    return textureBudget;
}

bool PortMemoryTestPoolHeld()
{
    return TestPoolHoldActive();
}

bool PortMemoryTestPoolPollExpired()
{
    TestPoolHoldActive();
    return __atomic_exchange_n(&testPoolHoldExpiredPending, 0, __ATOMIC_ACQ_REL) != 0;
}
#endif

#ifndef __3DS__
void PortMemorySetHostUsableSize(size_t (*hook)(void *memory))
{
    hostUsableSizeHook = hook;
}

void *PortMemoryHostHeaderlessMalloc(size_t size)
{
    return HeaderlessMalloc(size);
}

void *PortMemoryHostHeaderlessCalloc(size_t count, size_t size)
{
    return HeaderlessCalloc(count, size);
}

void *PortMemoryHostHeaderlessMemalign(size_t alignment, size_t size)
{
    return HeaderlessMemalign(alignment, size);
}

void *PortMemoryHostHeaderlessRealloc(void *memory, size_t size)
{
    return HeaderlessRealloc(memory, size);
}

void PortMemoryHostHeaderlessFree(void *memory)
{
    HeaderlessFree(memory);
}

void *PortMemoryHostHeaderlessMallocR(void *reent, size_t size)
{
    return HeaderlessMallocR(static_cast<struct _reent *>(reent), size);
}

void *PortMemoryHostHeaderlessCallocR(void *reent, size_t count, size_t size)
{
    return HeaderlessCallocR(static_cast<struct _reent *>(reent), count, size);
}

void *PortMemoryHostHeaderlessMemalignR(void *reent, size_t alignment, size_t size)
{
    return HeaderlessMemalignR(static_cast<struct _reent *>(reent), alignment, size);
}

void *PortMemoryHostHeaderlessReallocR(void *reent, void *memory, size_t size)
{
    return HeaderlessReallocR(static_cast<struct _reent *>(reent), memory, size);
}

void PortMemoryHostHeaderlessFreeR(void *reent, void *memory)
{
    HeaderlessFreeR(static_cast<struct _reent *>(reent), memory);
}

void PortMemoryHostRecordMallocLockWait(uint64_t elapsedTicks, bool mainThread)
{
    RecordMallocLockWait(elapsedTicks, mainThread);
}

void PortMemoryHostResetMallocLockStats()
{
    __atomic_store_n(&mallocLockSlowWaits, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&mallocLockMaxWaitUs, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&mallocLockTotalSlowUs, 0ull, __ATOMIC_RELEASE);
}
#endif

void PortMemoryMallocLockStatsGet(PortMallocLockStats *out)
{
    if (!out)
        return;
    out->slowWaits = __atomic_load_n(&mallocLockSlowWaits, __ATOMIC_ACQUIRE);
    out->maxWaitUs = __atomic_load_n(&mallocLockMaxWaitUs, __ATOMIC_ACQUIRE);
    out->totalSlowUs = __atomic_load_n(&mallocLockTotalSlowUs, __ATOMIC_ACQUIRE);
}

void PortMemoryInit()
{
    memoryMainThread = true;
    PortMemoryReserveRefill();
    PortMemorySnapshot("startup");
}

namespace {

// Periodic memory snapshots use batched report lines instead of immediate flush.
void Emit(const char *event, const char *detail, bool periodic)
{
    if (periodic)
        PortDiagReport(event, detail);
    else
        PortDiagEvent(event, detail);
}

size_t MainStackSize()
{
    return portMainStackBottom && portMainStackTop > portMainStackBottom
               ? (size_t)(portMainStackTop - portMainStackBottom) : 0;
}

// Compute remaining unclaimed sbrk bytes after subtracting the reserved main stack region.
size_t EffectiveHeapCeiling()
{
    size_t heapSize = envGetHeapSize();
    size_t mainStackSize = MainStackSize();
    return heapSize > mainStackSize ? heapSize - mainStackSize : 0;
}

size_t HeapUnclaimedFromSystem(const struct mallinfo &info)
{
    size_t effectiveCeiling = EffectiveHeapCeiling();
    return effectiveCeiling > info.arena ? effectiveCeiling - info.arena : 0;
}

u64 SystemTicks()
{
#ifdef __3DS__
    return svcGetSystemTick();
#else
    return 0;
#endif
}

const size_t BLOCK_PROBE_STEP = 4096;

// Keeps other threads out of the heap, so none of them misses a block that is only tried.
struct HeapProbeLock {
    HeapProbeLock()
    {
#ifdef __3DS__
        __malloc_lock(_REENT);
#endif
        realAllocatorDepth++;
    }
    ~HeapProbeLock()
    {
        realAllocatorDepth--;
#ifdef __3DS__
        __malloc_unlock(_REENT);
#endif
    }
};

// Tries a block and gives it back at once.
bool HeapHasBlock(size_t bytes)
{
    HeapProbeLock lock;
    void *block = __real_malloc(bytes);
    if (!block)
        return false;
    __real_free(block);
    return true;
}

// Halves the range between a size that fits and one that does not, in about 13 tries.
size_t LargestBlock(const struct mallinfo &info)
{
    HeapProbeLock lock;
    size_t fits = 0;
    size_t fails = (info.fordblks + HeapUnclaimedFromSystem(info)) / BLOCK_PROBE_STEP + 1;
    while (fails - fits > 1) {
        size_t middle = fits + (fails - fits) / 2;
        if (HeapHasBlock(middle * BLOCK_PROBE_STEP))
            fits = middle;
        else
            fails = middle;
    }
    return fits * BLOCK_PROBE_STEP;
}

void Snapshot(const char *stage, bool periodic)
{
    char detail[320];
    struct mallinfo info = mallinfo();
    size_t staticBytes = (size_t)(__end__ - __start__);
    size_t mainStackSize = MainStackSize();
    // Periodic reports reuse cached stack usage because a full scan costs 23 to 30 ms.
    size_t mainStackUsed = periodic ? mainStackLastUsed : MeasureMainStack();
    u64 probeStart = SystemTicks();
    size_t largestBlock = LargestBlock(info);
    unsigned long probeUs = (unsigned long)((SystemTicks() - probeStart) * 1000000ull / SYSCLOCK_ARM11);

    snprintf(detail, sizeof(detail), "%s static=%lu/%u appFree=%lu heapSize=%lu linearSize=%lu heap=%lu heapHW=%lu/%u arena=%lu inUse=%lu free=%lu failed=%lu largest=%lu probeUs=%lu",
             stage, (unsigned long)staticBytes, GTASA_3DS_STATIC_IMAGE_BUDGET,
             (unsigned long)osGetMemRegionFree(MEMREGION_APPLICATION), (unsigned long)envGetHeapSize(),
             (unsigned long)envGetLinearHeapSize(), (unsigned long)allocCounters.heapCurrent,
             (unsigned long)allocCounters.heapHighWater, GTASA_3DS_HEAP_BUDGET, (unsigned long)info.arena,
             (unsigned long)info.uordblks, (unsigned long)info.fordblks, (unsigned long)allocCounters.heapFailed,
             (unsigned long)largestBlock, probeUs);
    Emit("memory heap", detail, periodic);

    snprintf(detail, sizeof(detail), "%s resident=%lu residentHW=%lu/%lu buffers=%lu buffersHW=%lu/%u rejected=%lu",
             stage, (unsigned long)streamingResidentCurrent, (unsigned long)streamingResidentHighWater,
             (unsigned long)streamingBudget, (unsigned long)streamingBufferCurrent,
             (unsigned long)streamingBufferHighWater, GTASA_3DS_STREAMING_BUFFER_SECTORS * 2048,
             (unsigned long)allocCounters.heapRejected);
    Emit("memory streaming", detail, periodic);

    snprintf(detail, sizeof(detail), "%s decoder=%lu decoderHW=%lu/%u rejected=%lu stack=%u",
             stage, (unsigned long)allocCounters.decoderCurrent, (unsigned long)allocCounters.decoderHighWater,
             GTASA_3DS_DECODER_BUDGET, (unsigned long)allocCounters.decoderRejected, GTASA_3DS_DECODER_STACK_SIZE);
    Emit("memory decoder", detail, periodic);

    snprintf(detail, sizeof(detail), "%s texture=%lu textureHW=%lu/%lu queued=%lu degraded=%lu/%lu vram=%lu vramHW=%lu raster=%lu rasterHW=%lu target=%lu targetHW=%lu/%u",
             stage, (unsigned long)textureLinearCurrent, (unsigned long)textureLinearHighWater,
             (unsigned long)textureBudget, (unsigned long)textureQueuedCurrent, (unsigned long)textureDegradedCount,
             (unsigned long)textureDegradedBytes,
             (unsigned long)textureVramCurrent, (unsigned long)textureVramHighWater,
             (unsigned long)rasterCurrent, (unsigned long)rasterHighWater, (unsigned long)renderTargetCurrent,
             (unsigned long)renderTargetHighWater, GTASA_3DS_RENDER_TARGET_BUDGET);
    Emit("memory renderer", detail, periodic);

#ifdef __3DS__
    RwUInt32 rwResCurrent = 0;
    RwUInt32 rwResArena = 0;
    RwUInt32 rwResEvictions = 0;
    RwUInt32 rwResPinned = 0;
    PortRwResourcesGetStats(&rwResCurrent, &rwResArena, &rwResEvictions, &rwResPinned);
    RaiseHighWater(&rwResHighWater, rwResCurrent);
    RaiseHighWater(&rwResPinnedHighWater, rwResPinned);
    snprintf(detail, sizeof(detail), "%s current=%lu hw=%lu/%lu pinned=%lu pinnedHW=%lu evictions=%lu",
             stage, (unsigned long)rwResCurrent, (unsigned long)rwResHighWater, (unsigned long)rwResArena,
             (unsigned long)rwResPinned, (unsigned long)rwResPinnedHighWater, (unsigned long)rwResEvictions);
    Emit("memory rwres", detail, periodic);
#endif

    snprintf(detail, sizeof(detail), "%s stacks=%lu stacksHW=%lu/%u usedLast=%lu usedHW=%lu mainUsed=%lu mainHW=%lu mainSize=%lu linearFree=%lu vramFree=%lu",
             stage, (unsigned long)workerCurrent, (unsigned long)workerHighWater, GTASA_3DS_WORKER_STACK_BUDGET,
             (unsigned long)__atomic_load_n(&workerLastUsed, __ATOMIC_ACQUIRE), (unsigned long)workerUsedHighWater,
             (unsigned long)mainStackUsed, (unsigned long)mainStackHighWater, (unsigned long)mainStackSize,
             (unsigned long)linearSpaceFree(), (unsigned long)vramSpaceFree());
    Emit("memory workers", detail, periodic);
#ifdef GTASA_3DS_COUNTERS
    PortMallocLockStats lockStats;
    PortMemoryMallocLockStatsGet(&lockStats);
    snprintf(detail, sizeof(detail), "%s slowWaits=%u maxUs=%u totalUs=%llu", stage, lockStats.slowWaits,
             lockStats.maxWaitUs, (unsigned long long)lockStats.totalSlowUs);
    Emit("memory lock", detail, periodic);
#endif
}

}  // namespace

void PortMemorySnapshot(const char *stage)
{
    Snapshot(stage, false);
}

void PortMemoryReport(const char *stage)
{
    Snapshot(stage, true);
}

void PortMemoryStackCheck()
{
    MeasureMainStack();
}

void PortMemoryGetUsage(PortMemoryUsage *usage)
{
    struct mallinfo info = mallinfo();
    // Unclaimed heap plus free arena chunks
    usage->freeHeap = HeapUnclaimedFromSystem(info) + info.fordblks;
    usage->freeLinear = linearSpaceFree();
    usage->freeVram = vramSpaceFree();
    usage->streamingResident = streamingResidentCurrent;
    usage->streamingBuffers = streamingBufferCurrent;
    usage->streamingBudget = streamingBudget;
#ifdef GTASA_3DS_TEST_HARNESS
    usage->textureUsed = PortMemoryTestPoolHeld() && textureLinearCurrent < textureBudget
                             ? textureBudget
                             : textureLinearCurrent;
#else
    usage->textureUsed = textureLinearCurrent;
#endif
    usage->textureQueued = textureQueuedCurrent;
    usage->textureBudget = textureBudget;
    usage->failedAllocations = allocCounters.heapFailed;
    usage->degradedTextures = textureDegradedCount;
    usage->degradedBytes = textureDegradedBytes;
    usage->substitutedNow = textureSubstitutedNow;
}

unsigned int PortMemoryCapStreamingBuffer(unsigned int sectors)
{
    if (sectors <= GTASA_3DS_STREAMING_BUFFER_SECTORS)
        return sectors;
    char detail[96];
    snprintf(detail, sizeof(detail), "requested=%u cap=%u", sectors, GTASA_3DS_STREAMING_BUFFER_SECTORS);
    PortDiagEvent("streaming buffer capped", detail);
    return GTASA_3DS_STREAMING_BUFFER_SECTORS;
}

void PortMemoryStreamingBufferAlloc(size_t bytes)
{
    TrackAlloc(&streamingBufferCurrent, &streamingBufferHighWater, bytes);
}

void PortMemoryStreamingBufferFree(size_t bytes)
{
    __sync_sub_and_fetch(&streamingBufferCurrent, (uint32_t)bytes);
}

void PortMemoryStreamingResident(int bytes)
{
    streamingResidentCurrent = bytes > 0 ? (uint32_t)bytes : 0;
    RaiseHighWater(&streamingResidentHighWater, streamingResidentCurrent);
}

void PortMemoryDecoderEnter()
{
    decoderDepth++;
}

void PortMemoryDecoderLeave()
{
    if (decoderDepth)
        decoderDepth--;
}

int PortMemoryWorkerStackAlloc(size_t bytes)
{
    if (bytes <= 0xffffffffu && AddCurrent(&workerCurrent, (uint32_t)bytes, GTASA_3DS_WORKER_STACK_BUDGET)) {
        RaiseHighWater(&workerHighWater, workerCurrent);
        return 1;
    }
    return 0;
}

void PortMemoryWorkerStackFree(size_t bytes)
{
    __sync_sub_and_fetch(&workerCurrent, (uint32_t)bytes);
}

void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *watermark, size_t stackBytes)
{
    memset(watermark, 0, sizeof(*watermark));
    workerStackPending = watermark;
    workerStackPendingBytes = stackBytes;
}

void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *watermark)
{
    if (workerStackPending == watermark) {
        workerStackPending = NULL;
        workerStackPendingBytes = 0;
    }
    memset(watermark, 0, sizeof(*watermark));
}

size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *watermark)
{
    if (!watermark->bottom || !watermark->measured)
        return 0;
    size_t unused = 0;
    while (unused < watermark->measured && watermark->bottom[unused] == 0xa5)
        unused++;
    size_t used = watermark->reserve + watermark->measured - unused;
    __atomic_store_n(&workerLastUsed, (uint32_t)used, __ATOMIC_RELEASE);
    RaiseHighWater(&workerUsedHighWater, (uint32_t)used);
    return used;
}

void PortMemorySetBudgets(size_t texture, size_t streaming)
{
    textureBudget = (uint32_t)texture;
    streamingBudget = (uint32_t)streaming;
}

size_t PortMemoryTextureBudget()
{
    return textureBudget;
}

size_t PortMemoryStreamingBudget()
{
    return streamingBudget;
}

void PortMemoryTextureQueued(size_t bytes)
{
    __sync_add_and_fetch(&textureQueuedCurrent, (uint32_t)bytes);
}

void PortMemoryTextureDequeued(size_t bytes)
{
    __sync_sub_and_fetch(&textureQueuedCurrent, (uint32_t)bytes);
}

size_t PortMemoryTexturePoolFree()
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (PortMemoryTestPoolHeld())
        return 0;
#endif
    // Queued storage is freed before reuse
    uint32_t used = textureLinearCurrent > textureQueuedCurrent ? textureLinearCurrent - textureQueuedCurrent : 0;
    size_t room = used < textureBudget ? textureBudget - used : 0;
    // Clamp texture pool headroom by available linear memory reserved for geometry.
    size_t linear = PortMemoryLinearRoom();
    return linear < room ? linear : room;
}

namespace {

const unsigned int LINEAR_RECOVER_MAX_EVICTS = 32u;
const unsigned int LINEAR_RECOVER_FLUSH_BATCH = 4u;
const size_t LINEAR_RECOVER_MAX_BYTES = 4u * 1024u * 1024u;
const unsigned int HEAP_RECOVER_MAX_EVICTS = 16u;
const unsigned int HEAP_RECOVER_FLUSH_BATCH = 4u;
const size_t HEAP_FULL_GRANT_THRESHOLD = 48u * 1024u * 1024u;
const size_t HEAP_COMPACT_GRANT_THRESHOLD = 38u * 1024u * 1024u;
// Back off ten guard intervals (300 frames) when evictions free zero app-heap bytes.
const unsigned int HEAP_RECOVER_COOLDOWN_CHECKS = 10u;
// The wait doubles to 160 intervals while evictions free no large block.
const unsigned int HEAP_RECOVER_PIECES_COOLDOWN_MAX = 160u;
// Minimum net app-heap drop required so tiny metadata frees preserve backoff.
const size_t HEAP_RECOVER_MIN_PROGRESS_BYTES = 64u * 1024u;

// Tracked on the main thread only without synchronization.
size_t linearShortfall;
size_t linearShortfallLargest;
unsigned int heapEvictCooldown;
// Checks left to wait after evictions that freed no large block, and the next wait.
unsigned int heapPiecesCooldown;
unsigned int heapPiecesNextCooldown = HEAP_RECOVER_COOLDOWN_CHECKS;
// Cached arena bytes outside tracked allocations, refreshed on mallinfo passes.
volatile uint32_t cachedArenaOverhead;
volatile uint32_t heapPressurePending;
#ifndef __3DS__
bool (*hostLinearCanAllocHook)(size_t bytes);
size_t (*hostHeapUnclaimedHook)();
bool (*hostHeapTrimHook)();
#endif

size_t SaturatingAdd(size_t a, size_t b)
{
    return a > ((size_t)-1) - b ? (size_t)-1 : a + b;
}

void ResetHeapCooldowns()
{
    heapEvictCooldown = 0u;
    heapPiecesCooldown = 0u;
    heapPiecesNextCooldown = HEAP_RECOVER_COOLDOWN_CHECKS;
}

void UpdateCachedArenaOverhead(const struct mallinfo &info)
{
    uint32_t tracked = __atomic_load_n(&allocCounters.heapCurrent, __ATOMIC_ACQUIRE);
    uint32_t overhead = info.uordblks > tracked ? (uint32_t)(info.uordblks - tracked) : 0u;
    __atomic_store_n(&cachedArenaOverhead, overhead, __ATOMIC_RELEASE);
}

void QueryHeapState(struct mallinfo *infoOut, size_t *unclaimedOut)
{
    struct mallinfo info = mallinfo();
    if (infoOut)
        *infoOut = info;
    if (unclaimedOut) {
#ifndef __3DS__
        if (hostHeapUnclaimedHook) {
            *unclaimedOut = hostHeapUnclaimedHook();
            return;
        }
#endif
        *unclaimedOut = HeapUnclaimedFromSystem(info);
    }
}

size_t EffectiveAppHeapUsed(const struct mallinfo *info)
{
    size_t tracked = __atomic_load_n(&allocCounters.heapCurrent, __ATOMIC_ACQUIRE);
    if (info)
        return info->uordblks > tracked ? info->uordblks : tracked;
    size_t overhead = __atomic_load_n(&cachedArenaOverhead, __ATOMIC_ACQUIRE);
    return SaturatingAdd(tracked, overhead);
}

size_t HeapFreePauseMin()
{
    size_t heapSize = envGetHeapSize();
    if (heapSize > 0 && heapSize < HEAP_FULL_GRANT_THRESHOLD)
        return GTASA_3DS_HEAP_FREE_PAUSE_MIN_COMPACT;
    return GTASA_3DS_HEAP_FREE_PAUSE_MIN;
}

size_t HeapFreeResumeMin()
{
    size_t heapSize = envGetHeapSize();
    if (heapSize > 0 && heapSize < HEAP_FULL_GRANT_THRESHOLD)
        return GTASA_3DS_HEAP_FREE_RESUME_MIN_COMPACT;
    return GTASA_3DS_HEAP_FREE_RESUME_MIN;
}

bool AppHeapOverSoftCeiling(const struct mallinfo &info)
{
    size_t ceiling = PortMemoryHeapSoftCeiling();
    return ceiling > 0 && EffectiveAppHeapUsed(&info) > ceiling;
}

// Keep capture running and skip urgent eviction while total free bytes and one 512 KiB block remain.
bool HeapHasRoomInside(size_t unclaimed, const struct mallinfo &info)
{
    return SaturatingAdd(unclaimed, info.fordblks) >= HeapFreePauseMin() &&
           HeapHasBlock(GTASA_3DS_HEAP_LARGE_BLOCK);
}

// Require wider total free headroom and a contiguous 1 MiB block before resuming capture.
bool HeapHasResumeRoom(size_t unclaimed, const struct mallinfo &info)
{
    return SaturatingAdd(unclaimed, info.fordblks) >= HeapFreeResumeMin() &&
           HeapHasBlock(GTASA_3DS_HEAP_RESUME_BLOCK);
}

}  // namespace

void PortMemoryLinearShortfall(size_t bytes)
{
    if (bytes == 0)
        return;
    linearShortfall = bytes > ((size_t)-1) - linearShortfall ? (size_t)-1 : linearShortfall + bytes;
    if (bytes > linearShortfallLargest)
        linearShortfallLargest = bytes;
}

size_t PortMemoryDrainLinearShortfall(size_t *largestOut)
{
    size_t bytes = linearShortfall;
    size_t largest = linearShortfallLargest;
    linearShortfall = 0;
    linearShortfallLargest = 0;
    if (largestOut)
        *largestOut = largest;
    return bytes;
}

size_t PortMemoryTakeLinearShortfall()
{
    return PortMemoryDrainLinearShortfall(NULL);
}

size_t PortMemoryLinearSpare()
{
    const size_t linearSize = envGetLinearHeapSize();
    if (linearSize > 0 && linearSize < 36u * 1024u * 1024u)
        return GTASA_3DS_LINEAR_SPARE_COMPACT;
    return GTASA_3DS_LINEAR_SPARE;
}

size_t PortMemoryLinearRoom()
{
    PortGpuReleaseStats release;
    PortGpuReleaseStatsGet(&release);
    const size_t spare = PortMemoryLinearSpare();
    size_t free = linearSpaceFree() + release.pendingLinearBytes;
    return free > spare ? free - spare : 0;
}

#ifndef __3DS__
void PortMemorySetHostLinearCanAlloc(bool (*hook)(size_t bytes))
{
    hostLinearCanAllocHook = hook;
}
#endif

bool PortMemoryLinearCanAlloc(size_t bytes)
{
    if (bytes == 0)
        return true;
#ifdef __3DS__
    void *probe = linearMemAlign(bytes, 128);
    if (!probe)
        return false;
    linearFree(probe);
    return true;
#else
    if (hostLinearCanAllocHook)
        return hostLinearCanAllocHook(bytes);
    return linearSpaceFree() >= bytes;
#endif
}

bool PortMemoryRecoverLinearSpace(size_t needBytes, size_t probeBytes, bool (*evictOne)(void *),
                                  bool (*releaseDeferred)(void *), void *user)
{
    if (probeBytes == 0) {
        while (PortMemoryLinearRoom() < needBytes) {
            if (!evictOne || !evictOne(user))
                return false;
        }
        return true;
    }

    if (PortMemoryLinearRoom() >= needBytes && PortMemoryLinearCanAlloc(probeBytes))
        return true;

    // Drain any already-queued GPU releases before evicting resident assets.
    if (releaseDeferred && releaseDeferred(user)) {
        if (PortMemoryLinearRoom() >= needBytes && PortMemoryLinearCanAlloc(probeBytes))
            return true;
    }

    size_t startFree = linearSpaceFree();
    unsigned int evicted = 0u;
    unsigned int sinceFlush = 0u;
    bool stalled = false;
    while (evicted < LINEAR_RECOVER_MAX_EVICTS) {
        if (!evictOne || !evictOne(user)) {
            stalled = true;
            break;
        }
        evicted++;
        sinceFlush++;
        // Flush deferred GPU frees in small batches so released blocks coalesce before probing.
        if (sinceFlush >= LINEAR_RECOVER_FLUSH_BATCH || evicted == LINEAR_RECOVER_MAX_EVICTS) {
            if (releaseDeferred)
                releaseDeferred(user);
            sinceFlush = 0u;
            if (PortMemoryLinearRoom() >= needBytes && PortMemoryLinearCanAlloc(probeBytes))
                return true;
            size_t currentFree = linearSpaceFree();
            if (currentFree > startFree && currentFree - startFree >= LINEAR_RECOVER_MAX_BYTES)
                break;
        }
    }

    if (sinceFlush > 0u && releaseDeferred)
        releaseDeferred(user);
    if (PortMemoryLinearRoom() >= needBytes && PortMemoryLinearCanAlloc(probeBytes))
        return true;

    // Re-arm shortfall when capped mid-recovery so the next frame continues coalescing.
    if (!stalled)
        PortMemoryLinearShortfall(probeBytes);
    return false;
}

#ifndef __3DS__
void PortMemorySetHostHeapUnclaimed(size_t (*hook)())
{
    hostHeapUnclaimedHook = hook;
}

void PortMemorySetHostHeapTrim(bool (*hook)())
{
    hostHeapTrimHook = hook;
}

void PortMemoryHostResetHeadroomState()
{
    ResetHeapCooldowns();
    __atomic_store_n(&cachedArenaOverhead, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&heapPressurePending, 0u, __ATOMIC_RELEASE);
}
#endif

size_t PortMemoryHeapSoftCeiling()
{
    size_t heapSize = envGetHeapSize();
    size_t effectiveCeiling = EffectiveHeapCeiling();
    size_t reserve;
    if (heapSize >= HEAP_FULL_GRANT_THRESHOLD) {
        reserve = GTASA_3DS_HEAP_SOFT_RESERVE;
    } else if (heapSize <= HEAP_COMPACT_GRANT_THRESHOLD) {
        reserve = GTASA_3DS_HEAP_SOFT_RESERVE_COMPACT;
    } else {
        size_t span = heapSize - HEAP_COMPACT_GRANT_THRESHOLD;
        reserve = GTASA_3DS_HEAP_SOFT_RESERVE_COMPACT +
                  (size_t)(((uint64_t)span * (GTASA_3DS_HEAP_SOFT_RESERVE - GTASA_3DS_HEAP_SOFT_RESERVE_COMPACT)) /
                           (HEAP_FULL_GRANT_THRESHOLD - HEAP_COMPACT_GRANT_THRESHOLD));
    }
    size_t ceiling = effectiveCeiling > reserve ? effectiveCeiling - reserve : 0;
    if (ceiling > GTASA_3DS_HEAP_SOFT_CEILING_MAX)
        ceiling = GTASA_3DS_HEAP_SOFT_CEILING_MAX;
    return ceiling;
}

size_t PortMemoryAppHeapPressureBytes(size_t pendingBytes)
{
    size_t ceiling = PortMemoryHeapSoftCeiling();
    if (ceiling == 0)
        return 0;
    size_t projected = SaturatingAdd(EffectiveAppHeapUsed(NULL), pendingBytes);
    return projected > ceiling ? projected - ceiling : 0;
}

void PortMemoryRefreshHeapOverhead()
{
    struct mallinfo info = mallinfo();
    UpdateCachedArenaOverhead(info);
}

void PortMemoryNoteHeapPressure()
{
    __atomic_store_n(&heapPressurePending, 1u, __ATOMIC_RELEASE);
}

bool PortMemoryHeapPressureDue()
{
    return __atomic_load_n(&heapPressurePending, __ATOMIC_ACQUIRE) != 0u;
}

size_t PortMemoryHeapUnclaimed()
{
#ifndef __3DS__
    if (hostHeapUnclaimedHook)
        return hostHeapUnclaimedHook();
#endif
    struct mallinfo info = mallinfo();
    return HeapUnclaimedFromSystem(info);
}

bool PortMemoryHeapTrim()
{
#ifdef __3DS__
    realAllocatorDepth++;
    int trimmed = malloc_trim(0);
    realAllocatorDepth--;
    return trimmed != 0;
#else
    if (hostHeapTrimHook)
        return hostHeapTrimHook();
    return false;
#endif
}

bool PortMemoryRecoverHeapHeadroom(bool *capturePausedInOut, bool (*evictOne)(void *),
                                   bool (*releaseDeferred)(void *), void *user)
{
    const bool pressureSignaled = __atomic_exchange_n(&heapPressurePending, 0u, __ATOMIC_ACQ_REL) != 0u;
    if (pressureSignaled)
        heapEvictCooldown = 0u;

    size_t initialUnclaimed = 0u;
    struct mallinfo initialInfo;
    QueryHeapState(&initialInfo, &initialUnclaimed);
    UpdateCachedArenaOverhead(initialInfo);
    bool overSoftCeiling = AppHeapOverSoftCeiling(initialInfo);

    if (!overSoftCeiling && !pressureSignaled) {
        if (initialUnclaimed >= GTASA_3DS_HEAP_HEADROOM_RESUME) {
            ResetHeapCooldowns();
            if (capturePausedInOut)
                *capturePausedInOut = false;
            return false;
        }
        if (initialUnclaimed >= GTASA_3DS_HEAP_HEADROOM_LOW) {
            ResetHeapCooldowns();
            // Resume a paused capture only when total free bytes and contiguous space are solid.
            if (capturePausedInOut && *capturePausedInOut && HeapHasResumeRoom(initialUnclaimed, initialInfo))
                *capturePausedInOut = false;
            return false;
        }
    }

    const bool trimReported = PortMemoryHeapTrim();
    size_t currentUnclaimed = 0u;
    struct mallinfo beforeInfo;
    QueryHeapState(&beforeInfo, &currentUnclaimed);
    const bool trimmed = trimReported && currentUnclaimed >= GTASA_3DS_HEAP_HEADROOM_LOW;
    UpdateCachedArenaOverhead(beforeInfo);
    overSoftCeiling = AppHeapOverSoftCeiling(beforeInfo);
    const size_t heapUsedBefore = __atomic_load_n(&allocCounters.heapCurrent, __ATOMIC_ACQUIRE);
    const bool roomInside = HeapHasRoomInside(currentUnclaimed, beforeInfo);

    if (capturePausedInOut) {
        if (*capturePausedInOut) {
            if (!overSoftCeiling && (currentUnclaimed >= GTASA_3DS_HEAP_HEADROOM_RESUME ||
                                     HeapHasResumeRoom(currentUnclaimed, beforeInfo)))
                *capturePausedInOut = false;
        } else if (initialUnclaimed < GTASA_3DS_HEAP_HEADROOM_LOW &&
                   currentUnclaimed < GTASA_3DS_HEAP_HEADROOM_RESUME && !roomInside) {
            *capturePausedInOut = true;
        }
    }

    if (trimmed && !overSoftCeiling && !pressureSignaled) {
        ResetHeapCooldowns();
        return true;
    }

    const bool needHeadroom = currentUnclaimed < GTASA_3DS_HEAP_HEADROOM_LOW && !roomInside;
    if (!needHeadroom && !overSoftCeiling && !pressureSignaled) {
        heapPiecesCooldown = 0u;
        heapPiecesNextCooldown = HEAP_RECOVER_COOLDOWN_CHECKS;
        return false;
    }

    // Total free bytes are sufficient when only a contiguous 512 KiB block is missing.
    const bool inPieces =
        !overSoftCeiling && !pressureSignaled && SaturatingAdd(currentUnclaimed, beforeInfo.fordblks) >= HeapFreePauseMin();

    unsigned int *cooldown = inPieces ? &heapPiecesCooldown : &heapEvictCooldown;
    if (*cooldown > 0u) {
        --*cooldown;
        return false;
    }

    size_t unclaimedBeforeEvict = currentUnclaimed;
    size_t afterUnclaimed = currentUnclaimed;
    struct mallinfo afterInfo = beforeInfo;
    unsigned int evicted = 0u;
    unsigned int sinceFlush = 0u;
    while (evicted < HEAP_RECOVER_MAX_EVICTS) {
        if (!evictOne || !evictOne(user))
            break;
        evicted++;
        sinceFlush++;
        // Flush deferred releases in small batches before trimming freed heap arena space.
        if (sinceFlush >= HEAP_RECOVER_FLUSH_BATCH || evicted == HEAP_RECOVER_MAX_EVICTS) {
            if (releaseDeferred)
                releaseDeferred(user);
            sinceFlush = 0u;
            PortMemoryHeapTrim();
            QueryHeapState(&afterInfo, &afterUnclaimed);
            UpdateCachedArenaOverhead(afterInfo);
            const bool headroomOk =
                afterUnclaimed >= GTASA_3DS_HEAP_HEADROOM_LOW || HeapHasRoomInside(afterUnclaimed, afterInfo);
            const bool ceilingOk = !AppHeapOverSoftCeiling(afterInfo);
            if (headroomOk && ceilingOk) {
                ResetHeapCooldowns();
                if (capturePausedInOut && *capturePausedInOut &&
                    (afterUnclaimed >= GTASA_3DS_HEAP_HEADROOM_RESUME || HeapHasResumeRoom(afterUnclaimed, afterInfo)))
                    *capturePausedInOut = false;
                return true;
            }
        }
    }

    if (sinceFlush > 0u) {
        if (releaseDeferred)
            releaseDeferred(user);
        PortMemoryHeapTrim();
        QueryHeapState(&afterInfo, &afterUnclaimed);
        UpdateCachedArenaOverhead(afterInfo);
    }

    const bool headroomOk =
        afterUnclaimed >= GTASA_3DS_HEAP_HEADROOM_LOW || HeapHasRoomInside(afterUnclaimed, afterInfo);
    const bool ceilingOk = !AppHeapOverSoftCeiling(afterInfo);
    if (headroomOk && ceilingOk) {
        ResetHeapCooldowns();
        if (capturePausedInOut && *capturePausedInOut &&
            (afterUnclaimed >= GTASA_3DS_HEAP_HEADROOM_RESUME || HeapHasResumeRoom(afterUnclaimed, afterInfo)))
            *capturePausedInOut = false;
        return true;
    }

    if (inPieces) {
        heapPiecesCooldown = heapPiecesNextCooldown;
        if (heapPiecesNextCooldown < HEAP_RECOVER_PIECES_COOLDOWN_MAX)
            heapPiecesNextCooldown *= 2u;
    } else if (evicted > 0u) {
        // Require arena shrink or 64 KiB reclaimed so tiny frees keep cooldown backoff.
        const size_t heapUsedAfter = __atomic_load_n(&allocCounters.heapCurrent, __ATOMIC_ACQUIRE);
        const bool uordDropped =
            beforeInfo.uordblks > afterInfo.uordblks &&
            (size_t)(beforeInfo.uordblks - afterInfo.uordblks) >= HEAP_RECOVER_MIN_PROGRESS_BYTES;
        const bool fordGrew =
            afterInfo.fordblks > beforeInfo.fordblks &&
            (size_t)(afterInfo.fordblks - beforeInfo.fordblks) >= HEAP_RECOVER_MIN_PROGRESS_BYTES;
        const bool trackedDropped =
            heapUsedBefore > heapUsedAfter &&
            (heapUsedBefore - heapUsedAfter) >= HEAP_RECOVER_MIN_PROGRESS_BYTES;
        bool madeProgress = afterInfo.arena < beforeInfo.arena || uordDropped || fordGrew || trackedDropped;
#ifndef __3DS__
        if (hostHeapUnclaimedHook && afterUnclaimed > unclaimedBeforeEvict)
            madeProgress = true;
#else
        (void)unclaimedBeforeEvict;
#endif
        heapEvictCooldown = madeProgress ? 0u : HEAP_RECOVER_COOLDOWN_CHECKS;
    }

    return true;
}

void PortMemoryTextureAlloc(size_t bytes, int onVram)
{
    if (onVram)
        TrackAlloc(&textureVramCurrent, &textureVramHighWater, bytes);
    else
        TrackAlloc(&textureLinearCurrent, &textureLinearHighWater, bytes);
}

void PortMemoryTextureFree(size_t bytes, int onVram)
{
    __sync_sub_and_fetch(onVram ? &textureVramCurrent : &textureLinearCurrent, (uint32_t)bytes);
}

void PortMemoryTextureDegraded(size_t bytes)
{
    __sync_add_and_fetch(&textureDegradedCount, 1);
    __sync_add_and_fetch(&textureDegradedBytes, (uint32_t)bytes);
}

void PortMemoryTextureSubstituted(int delta)
{
    if (delta > 0)
        __sync_add_and_fetch(&textureSubstitutedNow, (uint32_t)delta);
    else if (delta < 0)
        __sync_sub_and_fetch(&textureSubstitutedNow, (uint32_t)(-delta));
}

void PortMemoryRasterAlloc(size_t bytes)
{
    TrackAlloc(&rasterCurrent, &rasterHighWater, bytes);
}

void PortMemoryRasterFree(size_t bytes)
{
    __sync_sub_and_fetch(&rasterCurrent, (uint32_t)bytes);
}

void PortMemoryRenderTargetAlloc(size_t bytes)
{
    TrackAlloc(&renderTargetCurrent, &renderTargetHighWater, bytes);
}

void PortMemoryRenderTargetFree(size_t bytes)
{
    __sync_sub_and_fetch(&renderTargetCurrent, (uint32_t)bytes);
}
