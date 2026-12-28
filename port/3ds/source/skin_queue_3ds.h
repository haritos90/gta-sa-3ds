#ifndef GTASA_3DS_SKIN_QUEUE_H
#define GTASA_3DS_SKIN_QUEUE_H

#include <3ds.h>

// Fixed-size lock-free queue coordinating main and worker skinning jobs:
// - the main thread reserves, publishes, joins, ends
// - workers claim queued jobs atomically in slot order
// - a queued job the main thread reaches runs inline
// - slots are written only while free or claimed
const int PORT_SKIN_QUEUE_JOBS = 32;
const int PORT_SKIN_WORKERS = 2;

enum PortSkinJobState {
    PORT_SKIN_JOB_FREE,
    PORT_SKIN_JOB_QUEUED,
    // Claimed by a worker or the main thread
    PORT_SKIN_JOB_RUNNING,
    PORT_SKIN_JOB_DONE
};

// Cache-line-isolated wakeup event preventing cross-core false sharing.
struct PortSkinWorkerWake {
    LightEvent event __attribute__((aligned(32)));
} __attribute__((aligned(32)));

struct PortSkinQueue {
    volatile int state[PORT_SKIN_QUEUE_JOBS] __attribute__((aligned(32)));
    // Main thread: slots used by this batch and active worker count, isolated on one cache line.
    int used __attribute__((aligned(32)));
    int activeWorkers;
    // Main to workers: dedicated per-worker wakeup events so no signal is lost.
    PortSkinWorkerWake work[PORT_SKIN_WORKERS];
    // Workers to main: a job finished.
    LightEvent done __attribute__((aligned(32)));
} __attribute__((aligned(32)));

void PortSkinQueueInit(PortSkinQueue *queue);
// Main: no slot left this batch
bool PortSkinQueueFull(const PortSkinQueue *queue);
// Main: next slot, -1 when full
int PortSkinQueueReserve(PortSkinQueue *queue);
// Main: the job is written; wakes active workers
void PortSkinQueuePublish(PortSkinQueue *queue, int job);
// Main: multiple jobs are written; publishes all and wakes active workers once
void PortSkinQueuePublishBatch(PortSkinQueue *queue, const int *jobs, int count);
// Main: configures how many worker slots PortSkinQueueWake signals
void PortSkinQueueSetActiveWorkers(PortSkinQueue *queue, int count);
// Main: wakes one worker slot or all active worker slots without publishing a job
void PortSkinQueueWakeWorker(PortSkinQueue *queue, int worker);
void PortSkinQueueWake(PortSkinQueue *queue);
// Worker: claims the first queued job, -1 if none
int PortSkinQueueTake(PortSkinQueue *queue);
// Worker: sleeps until its dedicated wakeup event is signaled
void PortSkinQueueSleep(PortSkinQueue *queue, int worker = 0);
// Worker: output written and flushed
void PortSkinQueueDone(PortSkinQueue *queue, int job);
// Main, before the job's draw or submission
// - true: claimed; run inline, then Finish
// - false: done; waits while the worker runs it
// - waited: ticks spent waiting, added
bool PortSkinQueueJoin(PortSkinQueue *queue, int job, unsigned long long *waited);
// Main: an inline job's output is written
void PortSkinQueueFinish(PortSkinQueue *queue, int job);
// Cancel a still-queued job on the main thread before execution:
// - true: cancelled; false: taken already
bool PortSkinQueueCancel(PortSkinQueue *queue, int job);
// Main: cancels queued jobs, waits for running ones
// - every slot is free afterwards
// - returns the jobs cancelled
int PortSkinQueueEnd(PortSkinQueue *queue, unsigned long long *waited);

#endif
