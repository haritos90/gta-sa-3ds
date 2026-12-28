// Partial: declarations are added as decompiled units need them.
#pragma once

#include <string.h>
#include "../../../OSWrapper/arch64define.h"
#include "../../../OSWrapper/OS_BASE/OS/OSMutex.h"
#include "RQEnums.h"

// PC: defined in glue/rwmbr_os.cpp: the queue's thread sleeps until hasWork(), and the main thread wakes it (#4654)
void PortRenderQueueSleep(bool (*hasWork)());
void PortRenderQueueWake();

// The queue's alignment, a pointer's size: the arm64 original rounds its data to 8 bytes, in 64-bit arithmetic
// (`size_t`'s), armv7's to 4. The original's spelling is unconfirmed (no macros in the DWARF)
#define RQ_ALIGN_MASK (sizeof(u_native) - 1)

enum RQCommand
{
    rqVertexBufferSelect,
    rqVertexBufferCreate,
    rqVertexBufferUpdate,
    rqVertexBufferCPU,
    rqVertexBufferDelete,
    rqIndexBufferSelect,
    rqIndexBufferCreate,
    rqIndexBufferUpdate,
    rqIndexBufferCPU,
    rqIndexBufferDelete,
    rqVertexStateCreate,
    rqVertexStateApply,
    rqVertexStateDelete,
    rqSetVertexDescription,
    rqDrawIndexed,
    rqDrawNonIndexed,
    rqBuildShader,
    rqSelectShader,
    rqDeleteShader,
    rqInitTexture,
    rqTextureMipMode,
    rqTextureWrap,
    rqTextureMip,
    rqTextureAniso,
    rqSelectTexture,
    rqDeleteTexture,
    rqTargetCreate,
    rqTargetSelect,
    rqTargetDelete,
    rqTargetViewport,
    rqTargetClear,
    rqTargetScissor,
    rqEnableDepthRead,
    rqEnableDepthWrite,
    rqEnableBlend,
    rqBlendFunc,
    rqDepthFunc,
    // PC: the stencil test, which PC's stencil shadows set (D3D9's D3DRS_STENCIL*, through RenderWare's stencil
    // render states: driver/mbr/barstate.cpp). Android's game draws no stencil, so its queue has no such commands
    rqEnableStencil,
    rqStencilFunc,
    rqStencilOp,
    rqStencilWriteMask,
    rqSetCull,
    rqDisableCull,
    rqSetAlphaTest,
    rqSetZBias,
    rqSetWindingOrder,
    // PC (GTA_FIXES): the channels draws write (D3D9's D3DRS_COLORWRITEENABLE bits: red 1, green 2, blue 4, alpha
    // 8), for the moon's phases (driver/mbr/barstate.cpp's RwOpenGLSetColorWriteMask)
    rqColorWriteMask,
    // #5749: alpha to coverage, for the translucent edges of the map's textures with multisampling (D3D9's NVIDIA
    // D3DRS_ADAPTIVETESS_Y 'ATOC' through render_null.cpp; driver/mbr/barstate.cpp's RwOpenGLSetAlphaToCoverage)
    rqAlphaToCoverage,
    rqFree,
    rqCopy,
    rqInit,
    rqReadPixels,
    rqSwapBuffers,
    rqDebugMarker,
    rqShutdown,
    rqCleanup,
    rqTextureFromBackBuffer,  // PC: the camera's copy into a texture on the GPU (basprigl.cpp)
    // the port's Render Scale (#5816, bawines2.cpp's PortRenderScaleBeginScene): the frame's 3D scene drawn into a
    // back buffer of the scale (a float) times the video mode's size from rqSceneBegin on, filtered into the video
    // mode's back buffer at rqSceneEnd, where the HUD and the menus are drawn
    rqSceneBegin,
    rqSceneEnd,
    // F12's screenshot (#5829, src/Game/Core/Screenshot.h): queued at the swap, before Render Scale's scene ends, the
    // back buffer as it is then (the scene's while it's open) through the swap's pass, read and given to the writer
    rqScreenshot,
    RQC_MAX,
};

typedef void (*RQCommandFunction)(char *&);

// PC (#5786): the queue is a ring. Android's was a 1 MB buffer the main thread filled from the start: when it was full
// (Flush, from PrepareFor or ApplyQueued's last 1 KB) the main thread waited until the queue's thread had run all of it,
// and both threads took commandMutex at every command (heavy frames: 8-9 such waits and 2,000-3,700 locks a frame).
// Now the main thread (the only producer) publishes mainPointer with a release store, the queue's thread (the only
// consumer) publishes releasePointer, below which it needs nothing, the same way, and the main thread writes into what
// was released: at the queue's end it leaves RQ_WRAP and goes on from the start. It waits only when the queue's thread
// is a whole queue behind (Reserve). Flush and Finish keep their meanings: Flush runs everything, makes the client-side
// buffers safe and starts the queue over (readbacks, the renderer's close), Finish runs everything (each frame's end)
#define RQ_WRAP 0xffffffffu
// what ApplyQueued keeps free after it, for the commands queued without a PrepareFor (Android's: 1 KB, to the end)
#define RQ_FREE_AFTER_APPLY 0x4000u
// the room left at the end, for RQ_WRAP
#define RQ_END_ROOM 64u

struct RenderQueue
{
    // PC: RQC_MAX of each (was 50, Android's command count, which the stencil commands outgrow)
    RQCommandFunction commands[RQC_MAX];
    int commandSizes[RQC_MAX];
    const char *commandNames[RQC_MAX];
    bool multiThread;
    char *queueStart;
    char *queueEnd;
    char *renderPointer;  // the queue's thread's: its next command
    bool flushQueue;
    bool finishQueue;
    char *mainPointer;  // the main thread's, published: the end of what it has queued
    char *mainWorkPointer;  // the main thread's: where it writes
    RQCommand curQueueingCommand;
    // PC (#5786): the queue's thread's, published: what it no longer reads. Its renderPointer, or the last client-side
    // buffers' commands (rqVertexBufferCPU, rqIndexBufferCPU) before it: their draws read them from the queue until
    // SetSafe copies them out (pinnedVertex, pinnedIndex)
    char *releasePointer;
    char *pinnedVertex;
    char *pinnedIndex;
    // the main thread's wait for room (Reserve): how much, where, and whether it waits
    bool spaceWanted;
    char *spaceAt;
    unsigned int spaceSize;
    RenderQueue();
    ~RenderQueue();
    char *ProcessCommand(char *curPointer);
    bool Process();
    void Reset();
    void Flush();
    void Finish();
    void ApplyQueued()
    {
        // the commands' bytes reach the queue's thread before the pointer that covers them
        __atomic_store_n(&mainPointer, mainWorkPointer, __ATOMIC_RELEASE);

        if (!multiThread)
            Process();
        else
            PortRenderQueueWake();  // PC: Android's thread polls (#4654)

        // PC (#5786): room for what's queued next (Android's: a Flush in the queue's last 1 KB)
        Reserve(RQ_FREE_AFTER_APPLY);
    }
    void QueueCommand(RQCommand cmd)
    {
        curQueueingCommand = cmd;
        *(RQCommand *)mainWorkPointer = cmd;
        mainWorkPointer += sizeof(RQCommand);
    }
    void QueueDataAligned(const void *data, unsigned int bytes)
    {
        mainWorkPointer = (char *)(((u_native)mainWorkPointer + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
        memcpy(mainWorkPointer, data, bytes);
        // an if/else: the original's arm64 select tests (bytes & mask) == 0, and the merged add has line 0
        if (bytes & RQ_ALIGN_MASK)
            mainWorkPointer += (bytes + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK;
        else
            mainWorkPointer += bytes;
    }
    void QueueAlign() { mainWorkPointer = (char *)(((u_native)mainWorkPointer + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK); }
    // keeps the queue word-aligned: QueueImmCPUData queues byte sizes that aren't multiples of 4 back to back
    void QueueData(const void *data, unsigned int bytes)
    {
        memcpy(mainWorkPointer, data, bytes);
        mainWorkPointer += (bytes + sizeof(unsigned int) - 1) & ~(sizeof(unsigned int) - 1);
    }
    // PC (#5786): size bytes free at mainWorkPointer, for a command (Android's flushed when the end was nearer)
    void PrepareFor(unsigned int size) { Reserve(size + RQ_ALIGN_MASK); }
    // whether size bytes are free at mainWorkPointer, waiting for the queue's thread to free them when the queue can
    // hold them at all (Android's: whether they were free before the end). False for what's too big for the queue
    // (a large mip's pixels), which its caller hands over by pointer and flushes
    bool HasFree(unsigned int size)
    {
        if ((size_t)size + RQ_ALIGN_MASK > (size_t)(queueEnd - queueStart) / 2)
            return false;
        Reserve(size + RQ_ALIGN_MASK);
        return true;
    }
    // the main thread's: size bytes free from mainWorkPointer, before the end (RQ_WRAP and the queue's start when
    // they aren't); it waits for the queue's thread when they aren't released yet
    void Reserve(unsigned int size)
    {
        if (!RoomAt(mainWorkPointer, size, __atomic_load_n(&releasePointer, __ATOMIC_ACQUIRE), false))
            ReserveSlow(size);
    }
    // whether size bytes at at are free while the queue's thread needs what's from release on (both threads ask):
    // with release at or before at, what's before release and from at to the end is free (wrap: the start's, if
    // release isn't there: at == release would mean an empty queue); else what's between them, short of release
    bool RoomAt(char *at, unsigned int size, char *release, bool wrapping) const
    {
        if (release <= at)
            return wrapping ? release > queueStart : at + size <= queueEnd - RQ_END_ROOM;
        return at + size < release;
    }
    void ReserveSlow(unsigned int size);
    void ReleaseTo(char *at);
    void AnswerSpace();
    static void Initialize();
    static void Kill();
};

// defined in RenderQueue.cpp
extern RenderQueue *renderQueue;

// defined in RenderQueue.cpp
void RQ_CheckThread();

template <typename T>
inline T RQMax(T a, T b)
{
    return a > b ? a : b;
}

// defined in RenderQueue.cpp (PC: was es2/RQES2Misc.cpp)
extern "C" bool RQCaps[RQC_MAXCAP];

inline bool RQIsPowerOf2(unsigned int val)
{
    return (val & (val - 1)) == 0;
}

inline bool RQHasCap(RQCapability cap)
{
    return RQCaps[cap];
}

template <typename T>
inline T RQ_PopFromQueue(char *&data)
{
    T ret;
    memcpy(&ret, data, sizeof(T));
    data += sizeof(T);
    return ret;
}

template <typename T>
inline T RQ_PopFromQueueAligned(char *&data)
{
    data = (char *)(((u_native)data + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
    T ret;
    memcpy(&ret, data, sizeof(T));
    data += sizeof(T);
    return ret;
}

template <typename T>
inline T RQMin(T a, T b)
{
    return a < b ? a : b;
}

template <typename T>
inline const T *RQ_GetFromQueue(char *&data)
{
    const T *ret = (const T *)data;
    data += sizeof(T);
    return ret;
}

inline const char *RQ_GetDataQueue(char *&data, unsigned int size)
{
    const char *ret = (const char *)(((u_native)data + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
    if (size & RQ_ALIGN_MASK)
        size = (size + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK;
    data = (char *)ret + size;
    return ret;
}
