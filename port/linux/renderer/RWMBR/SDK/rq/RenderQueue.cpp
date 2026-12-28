#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "RenderQueue.h"
#include "RQBuffer.h"
#include "RQBackend.h"
#include "../../../OSWrapper/OS_BASE/OS/OSSemaphore.h"
#include "../../../OSWrapper/OS_BASE/OS/OSThread.h"
#include "../../../../platform/portlog.h"  // PortLog: the ports' log, written by its own thread (#5733)

// defined in src/texdb/batexdb_runtime.cpp
bool IsLowSpecDevice();
// defined in OS_AND/ANDMain.cpp
extern "C" int IsAndroidPaused;

// PC: the commands are the selected backend's (RQBackend.h, #4685), but for rqFree and rqCopy, this file's
void RQ_Command_rqFree(char *&qData);
void RQ_Command_rqCopy(char *&qData);

bool commandLog;
OSThreadHandle GraphicsThreadHandle;
OSSemaphore GraphicsFlushSemaphore;
OSSemaphore GraphicsFinishSemaphore;
OSSemaphore GraphicsSpaceSemaphore;  // PC (#5786): the main thread's wait for room in the queue (Reserve)
bool KillGraphicsThread;
RenderQueue *renderQueue;
// PC: the backend's caps and bone count, set by its rqInit (rq/es2/RQES2Misc.cpp's or rq/vulkan/RQVKDevice.cpp's), here
// so the backends share them (were RQES2Misc.cpp's)
bool RQCaps[RQC_MAXCAP];
int RQMaxBones;

// PC: $GTASA_PORT_RATE's counters (#4654): what the main thread waited on the queue's thread (flushes, finishes), and
// what the queue's thread spent drawing, swapping (rwmbr_os.cpp's OS_ScreenSwapBuffers) and idle, printed once a real
// second by the queue's thread
static bool rateTrace;
static unsigned int rateFlushes, rateFinishes, rateSleeps, rateSpaceWaits;
static unsigned long long rateMainWait, rateIdle;
unsigned long long rqRateSwap;
// PC: platform/platform.h's, for the rate trace's long frames: totals the main thread waited
extern unsigned long long portRateQueueWait;
extern unsigned portRateQueueFlushes, portRateQueueFinishes;

#if defined(_WIN32)
extern "C" __declspec(dllimport) int __stdcall QueryPerformanceCounter(long long *count);
extern "C" __declspec(dllimport) int __stdcall QueryPerformanceFrequency(long long *frequency);
#endif

unsigned long long RQ_Nanoseconds()
{
#if defined(_WIN32)
    // the clang-built Windows exe's (#4688)
    static long long frequency;
    long long count;
    if (!frequency)
        QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&count);
    return (unsigned long long)(count / frequency) * 1000000000ull +
           (unsigned long long)(count % frequency) * 1000000000ull / frequency;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000000000ull + now.tv_nsec;
#endif
}

static void TraceRate()
{
    static unsigned long long start;
    unsigned long long now = RQ_Nanoseconds();
    if (!start)
        start = now;
    if (now - start < 1000000000ull)
        return;
    double real = (now - start) / 1e9, ms = 1e6 * real;
    unsigned long long busy = (now - start) - rateIdle - rqRateSwap;
    PortLogInfo("rq: %.0f flushes %.0f finishes %.0f waits for room a second; main thread waited %.0f ms; queue's "
                "thread drew %.0f ms, swapped %.0f ms, idle %.0f ms (%.0f sleeps)\n",
                rateFlushes / real, rateFinishes / real, rateSpaceWaits / real, rateMainWait / ms, busy / ms,
                rqRateSwap / ms, rateIdle / ms, rateSleeps / real);
    start = now;
    rateFlushes = rateFinishes = rateSleeps = rateSpaceWaits = 0;
    rateMainWait = rateIdle = rqRateSwap = 0;
}

RenderQueue::RenderQueue()
    : multiThread(true)
{
    // PC (#5786): 8 MB of commands, a ring (RenderQueue.h); 512 KB on low-spec devices. Android's: 1 MB (512 KB), which a
    // heavy frame of PC's (about 8-9 MB at draw distance 4) filled eight or nine times, a full wait each. 8 MB is a few
    // frames' lead, and small beside a 32-bit build's address space
    size_t size = IsLowSpecDevice() ? 0x80000 : 0x800000;
    queueStart = (char *)malloc(size);
    queueEnd = queueStart + size;
    renderPointer = queueStart;
    mainPointer = queueStart;
    mainWorkPointer = queueStart;
    releasePointer = queueStart;
    pinnedVertex = NULL;
    pinnedIndex = NULL;
    spaceWanted = false;
    spaceAt = queueStart;
    spaceSize = 0;
    flushQueue = false;
    finishQueue = false;
    RQSelectedBackend();  // PC: the first linked, if none was selected
#define RQCOMMAND(name, size) \
    commands[name] = rqBackend.commands[name]; \
    commandSizes[name] = size; \
    commandNames[name] = #name;
#include "RQCommands.inl"
#undef RQCOMMAND
}

RenderQueue::~RenderQueue()
{
    free(queueStart);
    queueStart = queueEnd = NULL;
}

char *RenderQueue::ProcessCommand(char *curPointer)
{
    unsigned int command = *(unsigned int *)curPointer;
    curPointer += sizeof(unsigned int);
    unsigned short flags = command >> 16;
    RQCommand cmd = (RQCommand)(command & 0xffff);
    commands[cmd](curPointer);
    return curPointer;
}

// the queue's thread's (the main thread's while it has the queue to itself): everything queued has run; the queue
// starts over
void RenderQueue::Reset()
{
    renderPointer = queueStart;
    pinnedVertex = NULL;
    pinnedIndex = NULL;
    __atomic_store_n(&releasePointer, queueStart, __ATOMIC_RELEASE);
    mainWorkPointer = queueStart;
    __atomic_store_n(&mainPointer, queueStart, __ATOMIC_RELEASE);
}

// PC (#5786): Android's took commandMutex for each command's look at mainPointer; the main thread's release store of it
// (ApplyQueued) is what makes the commands' bytes visible, so one acquire load covers every command before it
bool RenderQueue::Process()
{
    bool ret = false;
    char *end = __atomic_load_n(&mainPointer, __ATOMIC_ACQUIRE);
    while (renderPointer != end)
    {
        unsigned int command = *(unsigned int *)renderPointer;
        if (command == RQ_WRAP)
            renderPointer = queueStart;  // the rest is at the start (ReserveSlow)
        else
        {
            // the client-side vertices and indices that draws read in the queue (RQ*Buffer::SetSafe)
            RQCommand cmd = (RQCommand)(command & 0xffff);
            if (cmd == rqVertexBufferCPU)
                pinnedVertex = renderPointer;
            else if (cmd == rqIndexBufferCPU)
                pinnedIndex = renderPointer;
            renderPointer = ProcessCommand(renderPointer);
            ret = true;
        }
        ReleaseTo(renderPointer);
        if (__atomic_load_n(&spaceWanted, __ATOMIC_ACQUIRE))
            AnswerSpace();
        if (renderPointer == end)
            end = __atomic_load_n(&mainPointer, __ATOMIC_ACQUIRE);
    }
    return ret;
}

// the queue's thread's: what it has run, up to at, is the main thread's to write again, but the client-side buffers'
// commands it still reads (pinnedVertex, pinnedIndex: the earliest of them, going back from at round the ring)
void RenderQueue::ReleaseTo(char *at)
{
    char *release = at;
    size_t back = 0;
    char *pins[2] = {pinnedVertex, pinnedIndex};
    for (int i = 0; i < 2; i++)
    {
        if (!pins[i])
            continue;
        size_t distance = pins[i] <= at ? (size_t)(at - pins[i]) : (size_t)(at - pins[i]) + (queueEnd - queueStart);
        if (distance > back)
        {
            back = distance;
            release = pins[i];
        }
    }
    __atomic_store_n(&releasePointer, release, __ATOMIC_RELEASE);
}

// the queue's thread's, while the main thread waits for room (ReserveSlow): it's woken when there is, or when the
// queue's thread has run everything (it then looks again). When only the client-side buffers' commands are in the way,
// they're copied out (SetSafe, as a Flush does), so a wait never outlasts the commands queued before it
void RenderQueue::AnswerSpace()
{
    char *at = spaceAt;
    unsigned int size = spaceSize;
    char *release = __atomic_load_n(&releasePointer, __ATOMIC_RELAXED);
    bool caughtUp = renderPointer == __atomic_load_n(&mainPointer, __ATOMIC_ACQUIRE);
    if (!RoomAt(at, size, release, false) && !RoomAt(at, size, release, true) && (pinnedVertex || pinnedIndex) &&
        (caughtUp || RoomAt(at, size, renderPointer, false) || RoomAt(at, size, renderPointer, true)))
    {
        RQIndexBuffer::SetSafe();
        RQVertexBuffer::SetSafe();
        pinnedVertex = NULL;
        pinnedIndex = NULL;
        ReleaseTo(renderPointer);
        release = renderPointer;
    }
    if (caughtUp || RoomAt(at, size, release, false) || (release <= at && RoomAt(at, size, release, true)))
    {
        __atomic_store_n(&spaceWanted, false, __ATOMIC_SEQ_CST);
        OS_SemaphorePost(GraphicsSpaceSemaphore);
    }
}

// the main thread's, when Reserve's size bytes aren't free yet: past the end, RQ_WRAP and on from the start (when the
// queue's thread isn't there); before what the queue's thread still needs, a wait for it
void RenderQueue::ReserveSlow(unsigned int size)
{
    // one thread: everything queued has run (ApplyQueued), and the queue starts over as Android's did
    if (!multiThread)
    {
        Flush();
        return;
    }
    // more than the ring could give (half of it): the queue runs out and starts over first, as Android's Flush
    if ((size_t)size > (size_t)(queueEnd - queueStart) / 2 - RQ_END_ROOM)
    {
        Flush();
        return;
    }
    while (true)
    {
        char *release = __atomic_load_n(&releasePointer, __ATOMIC_ACQUIRE);
        char *at = mainWorkPointer;
        if (RoomAt(at, size, release, false))
            return;
        if (release <= at && RoomAt(at, size, release, true))
        {
            // what's queued is all published here (a command's bytes are reserved before it's queued), so the
            // queue's thread meets RQ_WRAP after the last of it
            if (at != mainPointer || at + sizeof(unsigned int) > queueEnd)
            {
                PortLogError("renderer: the render queue overran its reservation\n");
                PortLogFlush();
                abort();
            }
            *(unsigned int *)at = RQ_WRAP;
            mainWorkPointer = queueStart;
            __atomic_store_n(&mainPointer, queueStart, __ATOMIC_RELEASE);
            PortRenderQueueWake();
            continue;
        }
        unsigned long long start = rateTrace ? RQ_Nanoseconds() : 0;
        spaceAt = at;
        spaceSize = size;
        __atomic_store_n(&spaceWanted, true, __ATOMIC_SEQ_CST);
        PortRenderQueueWake();
        OS_SemaphoreWait(GraphicsSpaceSemaphore);
        if (rateTrace)
        {
            unsigned long long waited = RQ_Nanoseconds() - start;
            rateSpaceWaits++;
            rateMainWait += waited;
            portRateQueueFlushes++;
            portRateQueueWait += waited;
        }
    }
}

void RenderQueue::Flush()
{
    if (multiThread)
    {
        unsigned long long start = rateTrace ? RQ_Nanoseconds() : 0;
        // PC: seen by the queue's thread before it sleeps, or it's woken (#4654)
        __atomic_store_n(&flushQueue, true, __ATOMIC_SEQ_CST);
        PortRenderQueueWake();
        OS_SemaphoreWait(GraphicsFlushSemaphore);
        if (rateTrace)
        {
            unsigned long long waited = RQ_Nanoseconds() - start;
            rateFlushes++;
            rateMainWait += waited;
            portRateQueueFlushes++;
            portRateQueueWait += waited;
        }
    }
    else
        Reset();
}

void RenderQueue::Finish()
{
    if (multiThread)
    {
        unsigned long long start = rateTrace ? RQ_Nanoseconds() : 0;
        // PC: seen by the queue's thread before it sleeps, or it's woken (#4654)
        __atomic_store_n(&finishQueue, true, __ATOMIC_SEQ_CST);
        PortRenderQueueWake();
        OS_SemaphoreWait(GraphicsFinishSemaphore);
        if (rateTrace)
        {
            unsigned long long waited = RQ_Nanoseconds() - start;
            rateFinishes++;
            rateMainWait += waited;
            portRateQueueFinishes++;
            portRateQueueWait += waited;
        }
    }
}

// PC (#5786): how long the queue's thread looks for commands before it sleeps, and the CPU's pause in that loop
#define RQ_SPIN_NS 50000ull
static inline void RQ_Pause()
{
#if defined(_MSC_VER) && !defined(__clang__)
    _mm_pause();  // win32_compat.h includes <intrin.h>
#elif defined(__i386__) || defined(__x86_64__)
    __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ __volatile__("yield");
#endif
}

// PC: what wakes the queue's thread (rwmbr_os.cpp's PortRenderQueueSleep, #4654): commands, a flush, a finish, a wait
// for room (#5786) or the kill, each stored before the main thread's PortRenderQueueWake
static bool GraphicsThreadHasWork()
{
    return __atomic_load_n(&KillGraphicsThread, __ATOMIC_SEQ_CST) ||
           __atomic_load_n(&renderQueue->flushQueue, __ATOMIC_SEQ_CST) ||
           __atomic_load_n(&renderQueue->finishQueue, __ATOMIC_SEQ_CST) ||
           __atomic_load_n(&renderQueue->spaceWanted, __ATOMIC_SEQ_CST) ||
           renderQueue->renderPointer != __atomic_load_n(&renderQueue->mainPointer, __ATOMIC_SEQ_CST);
}

unsigned int GraphicsThread(void *data)
{
    OS_ThreadMakeCurrent();
    OS_ThreadSetValue(renderQueue);
    while (!__atomic_load_n(&KillGraphicsThread, __ATOMIC_SEQ_CST))
    {
        if (IsAndroidPaused)
        {
            OS_ThreadUnmakeCurrent();
            while (IsAndroidPaused)
                OS_ThreadSleep(10000);
            OS_ThreadMakeCurrent();
        }
        bool processed = renderQueue->Process();
        if (__atomic_load_n(&renderQueue->flushQueue, __ATOMIC_SEQ_CST))
        {
            renderQueue->Process();
            RQIndexBuffer::SetSafe();
            RQVertexBuffer::SetSafe();
            renderQueue->Reset();
            __atomic_store_n(&renderQueue->flushQueue, false, __ATOMIC_SEQ_CST);
            OS_SemaphorePost(GraphicsFlushSemaphore);
        }
        if (__atomic_load_n(&renderQueue->finishQueue, __ATOMIC_SEQ_CST))
        {
            renderQueue->Process();
            __atomic_store_n(&renderQueue->finishQueue, false, __ATOMIC_SEQ_CST);
            OS_SemaphorePost(GraphicsFinishSemaphore);
        }
        if (__atomic_load_n(&renderQueue->spaceWanted, __ATOMIC_ACQUIRE))
            renderQueue->AnswerSpace();  // PC (#5786): everything queued has run, and the main thread waits for room
        if (!processed)
        {
            // PC (#5786): a short spin before the sleep. Without the lock the queue's thread keeps up with the main
            // thread, so it ran out of commands between two of them and slept up to 1,250 times a frame, and the main
            // thread's wake of each (a futex call per command) cost it 10-20 ms of those frames
            unsigned long long spinUntil = RQ_Nanoseconds() + RQ_SPIN_NS;
            while (!GraphicsThreadHasWork() && RQ_Nanoseconds() < spinUntil)
                RQ_Pause();
            if (GraphicsThreadHasWork())
                continue;
            unsigned long long start = rateTrace ? RQ_Nanoseconds() : 0;
            // PC: sleeps until there is work (Android's: OS_ThreadSleep(30))
            PortRenderQueueSleep(GraphicsThreadHasWork);
            if (rateTrace)
            {
                rateSleeps++;
                rateIdle += RQ_Nanoseconds() - start;
            }
        }
        if (rateTrace)
            TraceRate();
    }
    OS_ThreadUnmakeCurrent();
    return 0;
}

void RenderQueue::Initialize()
{
    renderQueue = new RenderQueue();
    rateTrace = getenv("GTASA_PORT_RATE") != NULL;
    if (renderQueue->multiThread)
    {
        OS_ThreadUnmakeCurrent();
        GraphicsFlushSemaphore = OS_SemaphoreCreate();
        GraphicsFinishSemaphore = OS_SemaphoreCreate();
        GraphicsSpaceSemaphore = OS_SemaphoreCreate();
        GraphicsThreadHandle = OS_ThreadLaunch(GraphicsThread, NULL, 2, "RenderQueue", 0, OSTP_MAX);
    }
}

void RenderQueue::Kill()
{
    if (renderQueue->multiThread)
    {
        __atomic_store_n(&KillGraphicsThread, true, __ATOMIC_SEQ_CST);
        PortRenderQueueWake();  // PC: #4654
        OS_ThreadWait(GraphicsThreadHandle);
        OS_ThreadClose(GraphicsThreadHandle);
        GraphicsThreadHandle = NULL;
    }
    delete renderQueue;
}

void RQ_CheckThread()
{
}

void RQ_Command_rqFree(char *&qData)
{
    void *ptr = RQ_PopFromQueue<void *>(qData);
    free(ptr);
}

void RQ_Command_rqCopy(char *&qData)
{
    void *destPtr = RQ_PopFromQueue<void *>(qData);
    void *srcPtr = RQ_PopFromQueue<void *>(qData);
    unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
    memcpy(destPtr, srcPtr, size);
}
