#include "threads_3ds.h"

#include <3ds.h>

#include <stdio.h>
#include <string.h>

#include "diagnostics_3ds.h"
#include "diagnostics_screen_3ds.h"
#include "memory_3ds.h"
#include "paths_3ds.h"

namespace {

// System core shared under the application CPU time limit.
const int CORE_1 = 1;
const u32 CORE_1_CPU_LIMIT = 30;
// Second application core of a New 3DS
const int CORE_2 = 2;
// Fourth core on New 3DS, shared with system services and gated at runtime.
const int CORE_3 = 3;
const s64 CORE_3_VERIFY_WAIT_NS = 200000000LL;
// Core 0 cap: above the polling 0x30 main thread
const int CORE_0_PRIORITY = 0x2f;
const char *const NAMES[PORT_THREADS] = {"mixer", "reader", "stream", "skin", "worker2"};
// Bottom-screen labels
const char *const LABELS[PORT_THREADS] = {"mix", "cd", "ogg", "sk", "w2"};

int cores[PORT_THREADS] = {-1, -1, -1, -1, -1};
// Marker state: 0 unread, 1 absent, 2 present
int core0Marker;
// Core 1 time-limit state: 0 unrequested, 1 denied, 2 granted.
int core1LimitState;
#ifdef __3DS__
// Cached hardware New 3DS flag: -1 unread, 0 Old 3DS, 1 New 3DS.
int cachedHardwareNew3ds = -1;
#endif
#ifndef __3DS__
int (*hostCore1LimitHook)(uint32_t percent);
u32 hostCore1Limit;
#endif

bool IsNew3dsHardware()
{
#ifdef __3DS__
    if (cachedHardwareNew3ds < 0) {
        bool new3ds = false;
        cachedHardwareNew3ds = (R_SUCCEEDED(APT_CheckNew3DS(&new3ds)) && new3ds) ? 1 : 0;
    }
    return cachedHardwareNew3ds == 1;
#else
    bool new3ds = false;
    return R_SUCCEEDED(APT_CheckNew3DS(&new3ds)) && new3ds;
#endif
}

bool Core0Forced()
{
    if (!core0Marker)
        core0Marker = PortTestCore0Requested() ? 2 : 1;
    return core0Marker == 2;
}

bool PrefersCore1(PortThread which)
{
    return which == PORT_THREAD_READER || which == PORT_THREAD_STREAM;
}

bool RequestCore1Limit()
{
    if (core1LimitState)
        return core1LimitState == 2;
    Result result;
#ifdef __3DS__
    result = APT_SetAppCpuTimeLimit(CORE_1_CPU_LIMIT);
#else
    result = hostCore1LimitHook ? (Result)hostCore1LimitHook(CORE_1_CPU_LIMIT) : -1;
    if (R_SUCCEEDED(result))
        hostCore1Limit = CORE_1_CPU_LIMIT;
#endif
    core1LimitState = R_SUCCEEDED(result) ? 2 : 1;
    return core1LimitState == 2;
}

int Core1LimitHeld()
{
    u32 held = 0;
#ifdef __3DS__
    if (R_FAILED(APT_GetAppCpuTimeLimit(&held)))
        return -1;
#else
    held = hostCore1Limit;
#endif
    return (int)held;
}

// Cores row, then the busy row if given
void Show(const char *busy)
{
    char text[128];
    size_t used = (size_t)snprintf(text, sizeof(text), "cores:");
    for (int i = 0; i < PORT_THREADS && used < sizeof(text); i++) {
        if (cores[i] < 0)
            used += (size_t)snprintf(text + used, sizeof(text) - used, " %s -", LABELS[i]);
        else
            used += (size_t)snprintf(text + used, sizeof(text) - used, " %s %d", LABELS[i], cores[i]);
    }
    if (busy && used < sizeof(text))
        snprintf(text + used, sizeof(text) - used, "\n%s", busy);
    PortDiagScreenThreads(text);
}

// Retired threads awaiting kernel exit before threadFree can run:
// - kernel handle is captured while running because threadGetHandle returns ~0 once finished
// - higher-priority workers may run before the creator stores the handle
struct RetiredThread {
    Thread thread;
    Handle handle;
};
const int RETIRED_SLOTS = 16;
LightLock retiredLock;
RetiredThread retired[RETIRED_SLOTS];

// Frees the thread once the kernel ended it
bool FreeEnded(const RetiredThread &entry, s64 timeoutNs)
{
    // Not threadJoin: it trusts the flag set before exit
    // - a timeout is 0x09401BFE, not a failure code
    if (svcWaitSynchronization(entry.handle, timeoutNs) != 0)
        return false;
    threadFree(entry.thread);
    return true;
}

enum {
    CORE3_VERIFY_IDLE,
    CORE3_VERIFY_WAITS,
    CORE3_VERIFY_RUNS,
    CORE3_VERIFY_WRONG_CORE,
    CORE3_VERIFY_DROPPED,
    CORE3_VERIFY_DONE
};

// Handshake verifying a Core 3 thread wakes and reports processor ID 3 before working.
struct Core3Verify {
    ThreadFunc entry;
    void *argument;
    volatile int state;
    LightEvent ran;
    LightLock exitGate;
    Thread droppedThread;
    Handle droppedHandle;
    bool droppedRetired;
    bool settling;
};

const int CORE3_VERIFY_SLOTS = 8;
Core3Verify core3Verify[CORE3_VERIFY_SLOTS];

bool TryReclaimCore3SlotLocked(Core3Verify &verify)
{
    if (verify.settling)
        return false;
    int state = __atomic_load_n(&verify.state, __ATOMIC_ACQUIRE);
    if (state == CORE3_VERIFY_IDLE || state == CORE3_VERIFY_DONE)
        return true;
    if ((state == CORE3_VERIFY_DROPPED || state == CORE3_VERIFY_WRONG_CORE) &&
        verify.droppedThread != NULL) {
        if (verify.droppedRetired) {
            for (int i = 0; i < RETIRED_SLOTS; i++) {
                if (retired[i].thread != verify.droppedThread)
                    continue;
                if (!FreeEnded(retired[i], 0))
                    return false;
                retired[i].thread = NULL;
                break;
            }
            verify.droppedThread = NULL;
            verify.droppedHandle = 0;
            verify.droppedRetired = false;
            verify.state = CORE3_VERIFY_IDLE;
            return true;
        }
        if (verify.droppedHandle != 0 && verify.droppedHandle != ~(Handle)0) {
            RetiredThread entry = {verify.droppedThread, verify.droppedHandle};
            if (FreeEnded(entry, 0)) {
                verify.droppedThread = NULL;
                verify.droppedHandle = 0;
                verify.state = CORE3_VERIFY_IDLE;
                return true;
            }
        }
    }
    return false;
}

Core3Verify *AcquireCore3VerifySlot(ThreadFunc entry, void *argument)
{
    Core3Verify *chosen = NULL;
    LightLock_Lock(&retiredLock);
    for (int i = 0; i < CORE3_VERIFY_SLOTS; i++) {
        if (TryReclaimCore3SlotLocked(core3Verify[i])) {
            chosen = &core3Verify[i];
            chosen->entry = entry;
            chosen->argument = argument;
            __atomic_store_n(&chosen->state, CORE3_VERIFY_WAITS, __ATOMIC_RELEASE);
            chosen->droppedThread = NULL;
            chosen->droppedHandle = 0;
            chosen->droppedRetired = false;
            chosen->settling = true;
            break;
        }
    }
    LightLock_Unlock(&retiredLock);
    return chosen;
}

void Core3VerifyEntry(void *parameter)
{
    Core3Verify *verify = (Core3Verify *)parameter;
    if (svcGetProcessorID() != CORE_3) {
        __sync_bool_compare_and_swap(&verify->state, CORE3_VERIFY_WAITS, CORE3_VERIFY_WRONG_CORE);
        LightEvent_Signal(&verify->ran);
        LightLock_Lock(&verify->exitGate);
        LightLock_Unlock(&verify->exitGate);
        return;
    }
    ThreadFunc entry = verify->entry;
    void *argument = verify->argument;
    if (!__sync_bool_compare_and_swap(&verify->state, CORE3_VERIFY_WAITS, CORE3_VERIFY_RUNS)) {
        LightLock_Lock(&verify->exitGate);
        LightLock_Unlock(&verify->exitGate);
        return;
    }
    LightEvent_Signal(&verify->ran);
    // Mark slot reusable only after signaling finishes to avoid overwriting ran.
    __atomic_store_n(&verify->state, CORE3_VERIFY_DONE, __ATOMIC_RELEASE);
    entry(argument);
}

// Try core 1 when requested, fall back to core 2 on New 3DS, then optionally core 0.
Thread Create(PortThread which, ThreadFunc entry, void *argument, size_t stackBytes, int priority, bool detached,
              PortWorkerStackWatermark *watermark, bool allowCore1, bool allowCore0)
{
    if ((unsigned)which >= (unsigned)PORT_THREADS)
        return NULL;

    // Why the preferred off-main core was not used.
    const char *reason = NULL;
    const bool isNew3ds = IsNew3dsHardware();
    if (Core0Forced())
        reason = "core0-only test switch";

    Thread thread = NULL;
    int core = CORE_2;
    if (!reason) {
        if (allowCore1) {
            if (RequestCore1Limit()) {
                thread = threadCreate(entry, argument, stackBytes, priority, CORE_1, detached);
                if (thread) {
                    core = CORE_1;
                } else {
                    reason = "core 1 refused";
                    // Each failed try consumes the pending stack paint request.
                    if (watermark)
                        PortMemoryWorkerStackPrepare(watermark, stackBytes);
                }
            } else {
                reason = "core 1 limit refused";
            }
        }
        if (!thread) {
            if (isNew3ds) {
                thread = threadCreate(entry, argument, stackBytes, priority, CORE_2, detached);
                if (thread) {
                    core = CORE_2;
                } else {
                    reason = "core 2 refused";
                    if (watermark)
                        PortMemoryWorkerStackPrepare(watermark, stackBytes);
                }
            } else if (!reason) {
                reason = "not a New 3DS";
            }
        }
    }
    if (!thread && allowCore0) {
        core = 0;
        if (priority > CORE_0_PRIORITY)
            priority = CORE_0_PRIORITY;
        thread = threadCreate(entry, argument, stackBytes, priority, 0, detached);
    }

    char detail[96];
    if (!thread && !allowCore0 && reason)
        snprintf(detail, sizeof(detail), "%s not started, %s", NAMES[which], reason);
    else if (!thread)
        snprintf(detail, sizeof(detail), "%s not started", NAMES[which]);
    else if (reason)
        snprintf(detail, sizeof(detail), "%s on core %d priority 0x%x, %s", NAMES[which], core, priority, reason);
    else
        snprintf(detail, sizeof(detail), "%s on core %d priority 0x%x", NAMES[which], core, priority);
    cores[which] = thread ? core : -1;
    PortDiagEvent("thread", detail);
    Show(NULL);
    return thread;
}

}  // namespace

Thread PortThreadCreate(PortThread which, ThreadFunc entry, void *argument, size_t stackBytes, int priority,
                        bool detached, PortWorkerStackWatermark *watermark)
{
    return Create(which, entry, argument, stackBytes, priority, detached, watermark, PrefersCore1(which), true);
}

Thread PortThreadCreateCore2Only(PortThread which, ThreadFunc entry, void *argument, size_t stackBytes, int priority,
                                 bool detached, PortWorkerStackWatermark *watermark)
{
    return Create(which, entry, argument, stackBytes, priority, detached, watermark, false, false);
}

Thread PortThreadCreateCore3Only(PortThread which, ThreadFunc entry, void *argument, size_t stackBytes, int priority,
                                 bool detached, PortWorkerStackWatermark *watermark)
{
    if ((unsigned)which >= (unsigned)PORT_THREADS)
        return NULL;

    const char *reason = NULL;
    const bool isNew3ds = IsNew3dsHardware();
    if (Core0Forced())
        reason = "core0-only test switch";
    else if (!isNew3ds)
        reason = "not a New 3DS";
    else if (detached)
        reason = "detached unsupported";

    Thread thread = NULL;
    if (!reason) {
        Core3Verify *verify = AcquireCore3VerifySlot(entry, argument);
        if (!verify) {
            reason = "core 3 refused";
        } else {
            LightEvent_Init(&verify->ran, RESET_ONESHOT);
            LightLock_Init(&verify->exitGate);
            // Hold exit gate until creator reads the thread handle for safe retirement.
            LightLock_Lock(&verify->exitGate);
            thread = threadCreate(Core3VerifyEntry, verify, stackBytes, priority, CORE_3, detached);
            if (thread) {
                Handle handle = threadGetHandle(thread);
                LightEvent_WaitTimeout(&verify->ran, CORE_3_VERIFY_WAIT_NS);
                if (__sync_bool_compare_and_swap(&verify->state, CORE3_VERIFY_WAITS, CORE3_VERIFY_DROPPED)) {
                    bool retiredOk = PortThreadRetire(thread);
                    LightLock_Unlock(&verify->exitGate);
                    LightLock_Lock(&retiredLock);
                    if (retiredOk || (handle != 0 && handle != ~(Handle)0)) {
                        verify->droppedThread = thread;
                        verify->droppedHandle = handle;
                        verify->droppedRetired = retiredOk;
                    }
                    verify->settling = false;
                    LightLock_Unlock(&retiredLock);
                    thread = NULL;
                    reason = "core 3 refused";
                } else if (__atomic_load_n(&verify->state, __ATOMIC_ACQUIRE) == CORE3_VERIFY_WRONG_CORE) {
                    LightLock_Unlock(&verify->exitGate);
                    bool freed = PortThreadFreeEnded(thread, handle);
                    bool retiredOk = !freed ? PortThreadRetire(thread) : false;
                    LightLock_Lock(&retiredLock);
                    if (freed) {
                        __atomic_store_n(&verify->state, CORE3_VERIFY_IDLE, __ATOMIC_RELEASE);
                    } else if (retiredOk || (handle != 0 && handle != ~(Handle)0)) {
                        verify->droppedThread = thread;
                        verify->droppedHandle = handle;
                        verify->droppedRetired = retiredOk;
                    }
                    verify->settling = false;
                    LightLock_Unlock(&retiredLock);
                    thread = NULL;
                    reason = "core 3 refused";
                } else {
                    LightLock_Unlock(&verify->exitGate);
                    LightLock_Lock(&retiredLock);
                    verify->settling = false;
                    LightLock_Unlock(&retiredLock);
                }
            } else {
                LightLock_Unlock(&verify->exitGate);
                LightLock_Lock(&retiredLock);
                verify->state = CORE3_VERIFY_IDLE;
                verify->settling = false;
                LightLock_Unlock(&retiredLock);
                reason = "core 3 refused";
            }
        }
        if (!thread && watermark)
            PortMemoryWorkerStackPrepare(watermark, stackBytes);
    }

    char detail[96];
    if (thread)
        snprintf(detail, sizeof(detail), "%s on core %d priority 0x%x", NAMES[which], CORE_3, priority);
    else if (reason)
        snprintf(detail, sizeof(detail), "%s not started, %s", NAMES[which], reason);
    else
        snprintf(detail, sizeof(detail), "%s not started", NAMES[which]);
    cores[which] = thread ? CORE_3 : -1;
    PortDiagEvent("thread", detail);
    Show(NULL);
    return thread;
}

int PortThreadCore(PortThread which)
{
    if ((unsigned)which >= (unsigned)PORT_THREADS)
        return -1;
    return cores[which];
}

bool PortThreadsAnyOnCore2()
{
    for (int i = 0; i < PORT_THREADS; i++)
        if (cores[i] == CORE_2)
            return true;
    return false;
}

bool PortThreadsIsOldCoreMode()
{
    if (PortThreadsAnyOnCore2())
        return false;
    if (Core0Forced())
        return true;
    return !IsNew3dsHardware();
}

int PortThreadsCore1SharePct()
{
    return Core1LimitHeld();
}

#ifndef __3DS__
void PortThreadsSetHostCore1Limit(int (*hook)(uint32_t percent))
{
    hostCore1LimitHook = hook;
    core1LimitState = 0;
    hostCore1Limit = 0;
}
#endif

bool PortThreadRetire(Thread thread)
{
    if (!thread)
        return false;
    RetiredThread entry = {thread, threadGetHandle(thread)};
    // No wait could end on these
    // - 0: the creator has not stored it yet
    // - ~0: finished already set
    if (entry.handle == 0 || entry.handle == ~(Handle)0)
        return false;
    bool listed = false;
    LightLock_Lock(&retiredLock);
    for (int i = 0; i < RETIRED_SLOTS && !listed; i++) {
        if (!retired[i].thread) {
            retired[i] = entry;
            listed = true;
        }
    }
    if (!listed) {
        for (int i = 0; i < RETIRED_SLOTS; i++) {
            if (retired[i].thread && FreeEnded(retired[i], 0)) {
                retired[i].thread = NULL;
                if (!listed) {
                    retired[i] = entry;
                    listed = true;
                }
            }
        }
    }
    LightLock_Unlock(&retiredLock);
    if (!listed)
        PortDiagEvent("thread", "retire list full");
    return listed;
}

void PortThreadReap(Thread waitFor)
{
    RetiredThread waited = {NULL, 0};
    LightLock_Lock(&retiredLock);
    for (int i = 0; i < RETIRED_SLOTS; i++) {
        if (!retired[i].thread)
            continue;
        if (retired[i].thread == waitFor) {
            waited = retired[i];
            retired[i].thread = NULL;
        } else if (FreeEnded(retired[i], 0)) {
            retired[i].thread = NULL;
        }
    }
    LightLock_Unlock(&retiredLock);
    // Listed, so only its exit remains
    if (waited.thread)
        FreeEnded(waited, -1);
}

bool PortThreadFreeEnded(Thread thread, uint32_t handle)
{
    if (!thread || handle == 0 || handle == ~(uint32_t)0)
        return false;
    RetiredThread entry = {thread, (Handle)handle};
    return FreeEnded(entry, -1);
}

#ifdef GTASA_3DS_COUNTERS

namespace {

// Padded per thread to keep worker counters on separate cache lines.
struct ThreadStat {
    volatile unsigned busyUs;
    volatile unsigned wakes;
} __attribute__((aligned(32)));

typedef char ThreadStatSizeCheck[sizeof(ThreadStat) == 32 ? 1 : -1] __attribute__((unused));

// Added by each thread, drained per interval
ThreadStat threadStats[PORT_THREADS];
// Sums for the log line, main thread
unsigned long long loggedUs[PORT_THREADS];
unsigned long long loggedWakes[PORT_THREADS];
unsigned long long loggedTicks;

unsigned long long TicksToUs(unsigned long long ticks)
{
    return ticks * 1000000ULL / SYSCLOCK_ARM11;
}

}  // namespace

unsigned long long PortThreadsNow()
{
    return svcGetSystemTick();
}

void PortThreadsBusy(PortThread which, unsigned long long start)
{
    if ((unsigned)which >= (unsigned)PORT_THREADS)
        return;
    __sync_fetch_and_add(&threadStats[which].busyUs, (unsigned)TicksToUs(svcGetSystemTick() - start));
    __sync_fetch_and_add(&threadStats[which].wakes, 1u);
}

void PortThreadsInterval(unsigned long long ticks, bool log)
{
    unsigned long long intervalUs = TicksToUs(ticks);
    char busy[80];
    size_t used = (size_t)snprintf(busy, sizeof(busy), "busy %%:");
    for (int i = 0; i < PORT_THREADS; i++) {
        unsigned threadUs = __sync_lock_test_and_set(&threadStats[i].busyUs, 0u);
        loggedUs[i] += threadUs;
        loggedWakes[i] += __sync_lock_test_and_set(&threadStats[i].wakes, 0u);
        // Tenths of a percent of one core
        unsigned long tenths = intervalUs ? (unsigned long)(threadUs * 1000ULL / intervalUs) : 0;
        if (used < sizeof(busy))
            used += (size_t)snprintf(busy + used, sizeof(busy) - used, " %s %lu.%lu", LABELS[i], tenths / 10,
                                     tenths % 10);
    }
    loggedTicks += ticks;
    Show(busy);
    if (!log)
        return;

    // Per second: core, busy microseconds, wakes
    unsigned long long loggedTotalUs = TicksToUs(loggedTicks);
    char detail[300];
    used = 0;
    for (int i = 0; i < PORT_THREADS && used < sizeof(detail); i++) {
        unsigned long perSecond = loggedTotalUs ? (unsigned long)(loggedUs[i] * 1000000ULL / loggedTotalUs) : 0;
        unsigned long wakeTenths = loggedTotalUs ? (unsigned long)(loggedWakes[i] * 10000000ULL / loggedTotalUs) : 0;
        used += (size_t)snprintf(detail + used, sizeof(detail) - used, "%s%s core=%d busy=%luus/s wakes=%lu.%lu/s",
                                 i ? "; " : "", NAMES[i], cores[i], perSecond, wakeTenths / 10, wakeTenths % 10);
        loggedUs[i] = 0;
        loggedWakes[i] = 0;
    }
    loggedTicks = 0;
    PortDiagReport("threads", detail);
}

#endif
