#ifndef GTASA_3DS_CORE2_JOBS_H
#define GTASA_3DS_CORE2_JOBS_H

#include <3ds.h>
#include <math.h>
#include <stdint.h>

// Shared frustum snapshot matching the handheld sphere visibility check without touching TheCamera.
struct PortCore2Frustum {
    float invRight[3];
    float invUp[3];
    float invAt[3];
    float invPos[3];
    float mirrorRight[3];
    float mirrorUp[3];
    float mirrorAt[3];
    float mirrorPos[3];
    float nearClip;
    float farClip;
    float leftNormalX;
    float leftNormalY;
    float topNormalY;
    float topNormalZ;
    uint8_t mirrorActive;
};

static inline bool PortCore2SphereInMatrix(const PortCore2Frustum &f, const float right[3], const float up[3],
                                           const float at[3], const float pos[3], float x, float y, float z,
                                           float radius)
{
    const float cy = x * right[1] + y * up[1] + z * at[1] + pos[1];
    if (cy + radius < f.nearClip)
        return false;
    if (cy - radius > f.farClip)
        return false;
    const float cx = x * right[0] + y * up[0] + z * at[0] + pos[0];
    if (fabsf(cx) * f.leftNormalX + cy * f.leftNormalY > radius)
        return false;
    const float cz = x * right[2] + y * up[2] + z * at[2] + pos[2];
    if (fabsf(cz) * f.topNormalZ + cy * f.topNormalY > radius)
        return false;
    return true;
}

static inline bool PortCore2IsSphereVisible(const PortCore2Frustum &f, float x, float y, float z, float radius)
{
    if (PortCore2SphereInMatrix(f, f.invRight, f.invUp, f.invAt, f.invPos, x, y, z, radius))
        return true;
    if (f.mirrorActive)
        return PortCore2SphereInMatrix(f, f.mirrorRight, f.mirrorUp, f.mirrorAt, f.mirrorPos, x, y, z, radius);
    return false;
}

enum PortCore2JobKind {
    PORT_CORE2_JOB_WATER = 0,
    PORT_CORE2_JOB_SHADOW,
    PORT_CORE2_JOB_GRASS,
    PORT_CORE2_JOB_KINDS
};

enum PortCore2JobState {
    PORT_CORE2_STATE_FREE = 0,
    PORT_CORE2_STATE_QUEUED,
    PORT_CORE2_STATE_RUNNING,
    PORT_CORE2_STATE_DONE
};

const int PORT_CORE2_QUEUE_SLOTS = 8;

typedef void (*PortCore2JobFn)(void *arg);
typedef void (*PortCore2WakeFn)(void);
typedef bool (*PortCore2AvailFn)(void);

struct PortCore2JobSlot {
    volatile int state __attribute__((aligned(32)));
    PortCore2JobFn fn;
    void *arg;
    int generation;
    unsigned char kind;
} __attribute__((aligned(32)));

struct PortCore2JobStats {
    volatile unsigned workerRuns[PORT_CORE2_JOB_KINDS];
    volatile unsigned inlineRuns[PORT_CORE2_JOB_KINDS];
    volatile unsigned cancelledRuns[PORT_CORE2_JOB_KINDS];
    volatile unsigned workerTicks[PORT_CORE2_JOB_KINDS];
    volatile unsigned waitTicks[PORT_CORE2_JOB_KINDS];
};

// Lock-free fixed-size compute queue drained strictly on the Core 2 worker thread.
struct PortCore2JobQueue {
    PortCore2JobSlot slots[PORT_CORE2_QUEUE_SLOTS];
    LightEvent done __attribute__((aligned(32)));
    PortCore2WakeFn wake;
    PortCore2AvailFn avail;
    unsigned nextGeneration;
    bool initialized;
    PortCore2JobStats stats;
} __attribute__((aligned(32)));

void PortCore2QueueInit(PortCore2JobQueue *queue);
void PortCore2QueueSetHooks(PortCore2JobQueue *queue, PortCore2WakeFn wake, PortCore2AvailFn avail);
bool PortCore2QueueAvailable(const PortCore2JobQueue *queue);
int PortCore2QueueSubmit(PortCore2JobQueue *queue, PortCore2JobKind kind, PortCore2JobFn fn, void *arg);
bool PortCore2QueueRunOne(PortCore2JobQueue *queue);
void PortCore2QueueJoin(PortCore2JobQueue *queue, int handle);
void PortCore2QueueCancelOrJoin(PortCore2JobQueue *queue, int handle);
void PortCore2QueueCancelAll(PortCore2JobQueue *queue);

// Global Core 2 compute queue bound to the skinning worker on New 3DS Core 2.
void PortCore2JobsSetWorkerHooks(PortCore2WakeFn wake, PortCore2AvailFn avail);
bool PortCore2JobsAvailable();
int PortCore2JobsSubmit(PortCore2JobKind kind, PortCore2JobFn fn, void *arg);
bool PortCore2JobsRunOne();
void PortCore2JobsJoin(int handle);
void PortCore2JobsCancelOrJoin(int handle);
void PortCore2JobsCancelAll();
void PortCore2JobsEndFrame();
void PortCore2JobsReport();

#endif
