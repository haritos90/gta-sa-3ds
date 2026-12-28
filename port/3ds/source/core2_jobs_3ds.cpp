#include "core2_jobs_3ds.h"

#include <stdio.h>
#include <string.h>

#ifdef GTASA_3DS_RUN_REPORTS
#include "diagnostics_3ds.h"
#endif

namespace {

PortCore2JobQueue gQueue;

#ifdef GTASA_3DS_RUN_REPORTS
const char *const KIND_NAMES[PORT_CORE2_JOB_KINDS] = {"water", "shadow", "grass"};

unsigned long long TicksToUs(unsigned long long ticks)
{
    return ticks * 1000000ULL / SYSCLOCK_ARM11;
}
#endif

void WaitSlotDone(PortCore2JobQueue *queue, int handle, unsigned char kind)
{
    if (queue->slots[handle].state != PORT_CORE2_STATE_RUNNING)
        return;
    const u64 start = svcGetSystemTick();
    while (queue->slots[handle].state == PORT_CORE2_STATE_RUNNING)
        LightEvent_Wait(&queue->done);
    const u64 elapsed = svcGetSystemTick() - start;
    if (kind < PORT_CORE2_JOB_KINDS)
        __sync_fetch_and_add(&queue->stats.waitTicks[kind], (unsigned)elapsed);
}

void EnsureGlobalInit()
{
    if (!gQueue.initialized)
        PortCore2QueueInit(&gQueue);
}

}  // namespace

void PortCore2QueueInit(PortCore2JobQueue *queue)
{
    memset(queue, 0, sizeof(*queue));
    for (int i = 0; i < PORT_CORE2_QUEUE_SLOTS; i++)
        queue->slots[i].state = PORT_CORE2_STATE_FREE;
    LightEvent_Init(&queue->done, RESET_ONESHOT);
    queue->initialized = true;
}

void PortCore2QueueSetHooks(PortCore2JobQueue *queue, PortCore2WakeFn wake, PortCore2AvailFn avail)
{
    if (!queue->initialized)
        PortCore2QueueInit(queue);
    queue->wake = wake;
    queue->avail = avail;
}

bool PortCore2QueueAvailable(const PortCore2JobQueue *queue)
{
    return queue && queue->initialized && queue->avail && queue->avail();
}

int PortCore2QueueSubmit(PortCore2JobQueue *queue, PortCore2JobKind kind, PortCore2JobFn fn, void *arg)
{
    if (!queue || !fn || !PortCore2QueueAvailable(queue))
        return -1;
    int slot = -1;
    for (int i = 0; i < PORT_CORE2_QUEUE_SLOTS; i++) {
        if (queue->slots[i].state == PORT_CORE2_STATE_FREE) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return -1;
    PortCore2JobSlot &entry = queue->slots[slot];
    entry.fn = fn;
    entry.arg = arg;
    entry.kind = (unsigned char)kind;
    // Publish payload fields before exposing QUEUED state to the Core 2 worker.
    __sync_synchronize();
    entry.state = PORT_CORE2_STATE_QUEUED;
    __sync_synchronize();
    if (queue->wake)
        queue->wake();
    return slot;
}

bool PortCore2QueueRunOne(PortCore2JobQueue *queue)
{
    if (!queue || !queue->initialized)
        return false;
    for (int i = 0; i < PORT_CORE2_QUEUE_SLOTS; i++) {
        PortCore2JobSlot &entry = queue->slots[i];
        if (entry.state == PORT_CORE2_STATE_QUEUED &&
            __sync_bool_compare_and_swap(&entry.state, PORT_CORE2_STATE_QUEUED, PORT_CORE2_STATE_RUNNING)) {
            __sync_synchronize();
            const u64 start = svcGetSystemTick();
            entry.fn(entry.arg);
            const u64 elapsed = svcGetSystemTick() - start;
            if (entry.kind < PORT_CORE2_JOB_KINDS) {
                __sync_fetch_and_add(&queue->stats.workerRuns[entry.kind], 1u);
                __sync_fetch_and_add(&queue->stats.workerTicks[entry.kind], (unsigned)elapsed);
            }
            // Ensure job outputs are visible before signaling completion to the main thread.
            __sync_synchronize();
            entry.state = PORT_CORE2_STATE_DONE;
            __sync_synchronize();
            LightEvent_Signal(&queue->done);
            return true;
        }
    }
    return false;
}

void PortCore2QueueJoin(PortCore2JobQueue *queue, int handle)
{
    if (!queue || !queue->initialized || (unsigned)handle >= (unsigned)PORT_CORE2_QUEUE_SLOTS)
        return;
    PortCore2JobSlot &entry = queue->slots[handle];
    const unsigned char kind = entry.kind;
    if (__sync_bool_compare_and_swap(&entry.state, PORT_CORE2_STATE_QUEUED, PORT_CORE2_STATE_RUNNING)) {
        __sync_synchronize();
        entry.fn(entry.arg);
        if (kind < PORT_CORE2_JOB_KINDS)
            __sync_fetch_and_add(&queue->stats.inlineRuns[kind], 1u);
        __sync_synchronize();
        entry.state = PORT_CORE2_STATE_FREE;
        return;
    }
    WaitSlotDone(queue, handle, kind);
    __sync_synchronize();
    entry.state = PORT_CORE2_STATE_FREE;
}

void PortCore2QueueCancelOrJoin(PortCore2JobQueue *queue, int handle)
{
    if (!queue || !queue->initialized || (unsigned)handle >= (unsigned)PORT_CORE2_QUEUE_SLOTS)
        return;
    PortCore2JobSlot &entry = queue->slots[handle];
    const unsigned char kind = entry.kind;
    if (__sync_bool_compare_and_swap(&entry.state, PORT_CORE2_STATE_QUEUED, PORT_CORE2_STATE_FREE)) {
        if (kind < PORT_CORE2_JOB_KINDS)
            __sync_fetch_and_add(&queue->stats.cancelledRuns[kind], 1u);
        return;
    }
    if (entry.state == PORT_CORE2_STATE_FREE)
        return;
    WaitSlotDone(queue, handle, kind);
    __sync_synchronize();
    entry.state = PORT_CORE2_STATE_FREE;
}

void PortCore2QueueCancelAll(PortCore2JobQueue *queue)
{
    if (!queue || !queue->initialized)
        return;
    for (int i = 0; i < PORT_CORE2_QUEUE_SLOTS; i++)
        PortCore2QueueCancelOrJoin(queue, i);
}

void PortCore2JobsSetWorkerHooks(PortCore2WakeFn wake, PortCore2AvailFn avail)
{
    EnsureGlobalInit();
    PortCore2QueueSetHooks(&gQueue, wake, avail);
}

bool PortCore2JobsAvailable()
{
    return PortCore2QueueAvailable(&gQueue);
}

int PortCore2JobsSubmit(PortCore2JobKind kind, PortCore2JobFn fn, void *arg)
{
    EnsureGlobalInit();
    return PortCore2QueueSubmit(&gQueue, kind, fn, arg);
}

bool PortCore2JobsRunOne()
{
    return PortCore2QueueRunOne(&gQueue);
}

void PortCore2JobsJoin(int handle)
{
    PortCore2QueueJoin(&gQueue, handle);
}

void PortCore2JobsCancelOrJoin(int handle)
{
    PortCore2QueueCancelOrJoin(&gQueue, handle);
}

void PortCore2JobsCancelAll()
{
    PortCore2QueueCancelAll(&gQueue);
}

void PortCore2JobsEndFrame()
{
    PortCore2JobsCancelAll();
}

void PortCore2JobsReport()
{
#ifdef GTASA_3DS_RUN_REPORTS
    if (!gQueue.initialized)
        return;
    unsigned any = 0;
    char detail[256];
    size_t used = 0;
    for (int k = 0; k < PORT_CORE2_JOB_KINDS && used < sizeof(detail); k++) {
        const unsigned worker = __sync_lock_test_and_set(&gQueue.stats.workerRuns[k], 0u);
        const unsigned inlined = __sync_lock_test_and_set(&gQueue.stats.inlineRuns[k], 0u);
        const unsigned cancelled = __sync_lock_test_and_set(&gQueue.stats.cancelledRuns[k], 0u);
        const unsigned wTicks = __sync_lock_test_and_set(&gQueue.stats.workerTicks[k], 0u);
        const unsigned waitTicks = __sync_lock_test_and_set(&gQueue.stats.waitTicks[k], 0u);
        any += worker + inlined + cancelled;
        const unsigned long wUs = worker ? (unsigned long)(TicksToUs(wTicks) / worker) : 0ul;
        const unsigned long waitUs = worker ? (unsigned long)(TicksToUs(waitTicks) / worker) : 0ul;
        used += (size_t)snprintf(detail + used, sizeof(detail) - used,
                                 "%s%s=%u/%u/%u(%lu/%luus)",
                                 k ? " " : "", KIND_NAMES[k], worker, inlined, cancelled, wUs, waitUs);
    }
    if (any)
        PortDiagReport("core2 jobs", detail);
#endif
}
