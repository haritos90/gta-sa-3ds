#include "heap_model_3ds.h"
#include "diagnostics_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"

#include <3ds.h>

#include <stdlib.h>
#include <string.h>

HeapModel heapModel;

static uint32_t failedCount;
static size_t lastFailedBytes;

void HeapModelReset(size_t freeBytes, int unusedFiles, size_t fileBytes)
{
    heapModel.freeBytes = freeBytes;
    heapModel.reserveBytes = GTASA_3DS_HEAP_RESCUE_RESERVE;
    heapModel.unusedFiles = unusedFiles;
    heapModel.fileBytes = fileBytes;
    heapModel.evictions = 0;
    heapModel.refused = 0;
}

bool HeapModelEvict(void *)
{
    if (!heapModel.unusedFiles)
        return false;
    heapModel.unusedFiles--;
    heapModel.evictions++;
    heapModel.freeBytes += heapModel.fileBytes;
    return true;
}

extern "C" void *__wrap_malloc(size_t size)
{
    if (size > heapModel.freeBytes) {
        failedCount++;
        lastFailedBytes = size;
        return NULL;
    }
    heapModel.freeBytes -= size;
    return calloc(1, size);
}

void *PortMemoryMalloc(size_t size, uint32_t need)
{
    void *memory = __wrap_malloc(size);
    if (!memory)
        memory = PortHeapShort(size, need);
    if (!memory)
        heapModel.refused++;
    return memory;
}

bool PortMemoryReserveRelease()
{
    if (!heapModel.reserveBytes)
        return false;
    heapModel.freeBytes += heapModel.reserveBytes;
    heapModel.reserveBytes = 0;
    return true;
}

void PortMemoryReserveRefill(bool (*)(void *), bool (*)(void *))
{
    if (heapModel.reserveBytes || heapModel.freeBytes < GTASA_3DS_HEAP_RESCUE_RESERVE)
        return;
    heapModel.freeBytes -= GTASA_3DS_HEAP_RESCUE_RESERVE;
    heapModel.reserveBytes = GTASA_3DS_HEAP_RESCUE_RESERVE;
}

uint32_t PortMemoryFailedCount(size_t *lastBytes)
{
    *lastBytes = lastFailedBytes;
    return failedCount;
}

extern "C" void PortMemoryGetUsage(PortMemoryUsage *usage)
{
    memset(usage, 0, sizeof(*usage));
}

void psFatalErrorMessage(const char *) { throw HeapModelGameEnded(); }

bool PortMemoryDecoderRefuses(size_t) { return false; }
size_t PortMemoryHeapUsed() { return 0; }
size_t PortMemoryHeapUnclaimed() { return 0; }
bool PortRenderReleaseDeferred() { return false; }
bool PortDiagHeldHere() { return true; }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFlush() {}
extern "C" u64 osGetTime() { return 1000; }
extern "C" Thread threadGetCurrent() { return NULL; }
extern "C" void svcSleepThread(int64_t) {}
