// Host test of the background geometry cache writer thread on a libctru model:
// - verifies SD free-space reserve enforcement off the main thread with a single diagnostic event
// - verifies periodic free-space re-checks and in-place slot updates under low free space

#include <3ds.h>

#include "audio_stats_3ds.h"
#include "diagnostics_3ds.h"
#include "geocache.h"
#include "geocache_3ds.h"
#include "memory_3ds.h"
#include "render_3ds.h"
#include "stream_counters_3ds.h"
#include "suspend_3ds.h"
#include "texcache.h"
#include "threads_3ds.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <string>
#include <vector>

struct Thread_tag {
    pthread_t pthread;
    ThreadFunc entry;
    void *argument;
};

namespace {

int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

typedef std::vector<uint8_t> Bytes;

const int MAX_MODELS = 64;
const int FIRST_MODEL = 700;
const uint32_t SECTOR = TexCache::SECTOR_BYTES;
const uint32_t CLUSTER_BYTES = 4096u;

pthread_mutex_t poolGuard = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t lockPool[16];
int lockCount = 1;
pthread_cond_t condPool[16];
int condCount = 1;

pthread_t mainThread;
pthread_mutex_t stateLock = PTHREAD_MUTEX_INITIALIZER;
uint64_t stubFreeBytes = 256ull << 20;
bool stubTrackFileGrowth = false;
uint64_t stubBaseFileBytes = 0;
bool stubQueryFail = false;
int freeSpaceQueries = 0;
bool queriedOnMainThread = false;
int lowSpaceDiagEvents = 0;

Bytes directory;

uint32_t SourceSector(int m) { return 100u + (uint32_t)m * 10u; }
uint32_t SourceSectors(int m) { return 3u + (uint32_t)(m % 5); }

uint64_t CurrentFileBytes()
{
    struct stat st;
    if (stat(PortGeoCachePath(), &st) != 0)
        return 0;
    return (uint64_t)st.st_size;
}

void ResetDiagnostics()
{
    pthread_mutex_lock(&stateLock);
    freeSpaceQueries = 0;
    queriedOnMainThread = false;
    lowSpaceDiagEvents = 0;
    stubTrackFileGrowth = false;
    stubBaseFileBytes = 0;
    stubQueryFail = false;
    pthread_mutex_unlock(&stateLock);
}

void SetFreeBytes(uint64_t bytes, bool trackFileGrowth)
{
    pthread_mutex_lock(&stateLock);
    stubFreeBytes = bytes;
    stubTrackFileGrowth = trackFileGrowth;
    stubBaseFileBytes = trackFileGrowth ? CurrentFileBytes() : 0;
    stubQueryFail = false;
    pthread_mutex_unlock(&stateLock);
}

void MakeDirectory(int count)
{
    directory.assign(8 + count * 32, 0);
    memcpy(&directory[0], "VER2", 4);
    TexCache::Write32(&directory[4], (uint32_t)count);
    for (int m = 0; m < count; m++) {
        uint8_t *entry = &directory[8 + m * 32];
        TexCache::Write32(entry, SourceSector(m));
        TexCache::Write16(entry + 4, (uint16_t)SourceSectors(m));
        snprintf((char *)entry + 8, 24, "worker_%02d.dff", m);
    }
}

void Start(int count)
{
    MakeDirectory(count);
    PortGeoCacheRegisterArchive("MODELS\\GTA3.IMG", 0, &directory[0], (uint32_t)directory.size());
    for (int m = 0; m < count; m++)
        PortGeoCacheRegisterModel(FIRST_MODEL + m, 0, (uint32_t)m, (const char *)&directory[8 + m * 32 + 8],
                                  SourceSector(m), SourceSectors(m));
    PortGeoCacheDirectoriesLoaded();
}

void Quit()
{
    PortGeoCacheShutdown();
}

bool CaptureSize(int m, uint32_t bytes)
{
    if (!PortGeoCacheShouldCapture(FIRST_MODEL + m))
        return false;
    TexCache::Buffer *buffer = PortGeoCacheAllocBuffer();
    if (!buffer)
        return false;
    uint8_t *data = buffer->Grow(bytes);
    if (!data) {
        PortGeoCacheFreeBuffer(buffer);
        return false;
    }
    for (uint32_t i = 0; i < bytes; i++)
        data[i] = (uint8_t)(m * 31 + i * 5 + 3);
    PortGeoCacheEnqueue(FIRST_MODEL + m, buffer);
    return true;
}

TexCache::PackSlot SlotOf(int m)
{
    GeoCache::Cache cache;
    GeoCache::Init(&cache);
    FILE *file = fopen(PortGeoCachePath(), "rb");
    CHECK(file != NULL);
    TexCache::PackSlot slot;
    memset(&slot, 0, sizeof(slot));
    if (file) {
        CHECK(GeoCache::Open(file, &cache) == GeoCache::REASON_OK);
        CHECK(GeoCache::ReadSlot(file, cache, 0, (uint32_t)m, &slot) == GeoCache::REASON_OK);
        GeoCache::Release(&cache);
        fclose(file);
    }
    return slot;
}

void SleepMs(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

bool WaitForQueries(int minQueries, int timeoutMs)
{
    for (int elapsed = 0; elapsed < timeoutMs; elapsed += 2) {
        pthread_mutex_lock(&stateLock);
        int got = freeSpaceQueries;
        pthread_mutex_unlock(&stateLock);
        if (got >= minQueries)
            return true;
        SleepMs(2);
    }
    return false;
}

void *ThreadTrampoline(void *arg)
{
    Thread thread = (Thread)arg;
    thread->entry(thread->argument);
    return NULL;
}

bool WaitForLowSpaceEvent(int timeoutMs)
{
    for (int elapsed = 0; elapsed < timeoutMs; elapsed += 2) {
        pthread_mutex_lock(&stateLock);
        int got = lowSpaceDiagEvents;
        pthread_mutex_unlock(&stateLock);
        if (got >= 1)
            return true;
        SleepMs(2);
    }
    return false;
}

// Below reserve at startup: worker checks off main thread, writes nothing, and logs one event.
void TestBelowReserveAtStartup()
{
    remove(PortGeoCachePath());
    ResetDiagnostics();
    SetFreeBytes(PORT_GEOCACHE_FREE_SPACE_RESERVE - (10ull << 20), false);
    Start(4);
    CHECK(WaitForLowSpaceEvent(2000));
    uint64_t initialBytes = CurrentFileBytes();
    for (int m = 0; m < 4; m++)
        CHECK(!CaptureSize(m, 3000u));
    Quit();

    CHECK(!queriedOnMainThread);
    CHECK(freeSpaceQueries == 1);
    CHECK(lowSpaceDiagEvents == 1);
    CHECK(CurrentFileBytes() == initialBytes);
    for (int m = 0; m < 4; m++)
        CHECK(SlotOf(m).state == TexCache::SLOT_EMPTY);
}

// Starting slightly above the reserve writes until the reserve boundary and then stops with one event.
void TestStopsAtReserveBoundary()
{
    remove(PortGeoCachePath());
    ResetDiagnostics();
    // Create the cache file first with plenty of space so table size is fixed before testing appends.
    SetFreeBytes(256ull << 20, false);
    Start(6);
    Quit();

    ResetDiagnostics();
    // Exactly 12 KiB headroom above the 64 MiB reserve fits three 4 KiB (2-sector) entries.
    SetFreeBytes(PORT_GEOCACHE_FREE_SPACE_RESERVE + 3ull * 4096ull, true);
    Start(6);
    CHECK(WaitForQueries(1, 2000));
    for (int m = 0; m < 6; m++)
        CaptureSize(m, 3000u);
    Quit();

    CHECK(!queriedOnMainThread);
    CHECK(lowSpaceDiagEvents == 1);
    int converted = 0;
    for (int m = 0; m < 6; m++) {
        if (SlotOf(m).state == TexCache::SLOT_CONVERTED)
            converted++;
    }
    CHECK(converted == 3);
}

// Periodic re-check detects free space dropping below the reserve after writing 4 MiB.
void TestPeriodicRecheckStopsWrites()
{
    remove(PortGeoCachePath());
    ResetDiagnostics();
    SetFreeBytes(256ull << 20, false);
    Start(48);
    CHECK(WaitForQueries(1, 2000));

    // Enqueue 128 KiB entries so 32 entries cross the 4 MiB recheck interval without overflowing the 1 MiB ring.
    const uint32_t ENTRY_LEN = 128u * 1024u;
    const uint64_t baseBytes = CurrentFileBytes();
    // Drop reported free space right after the startup query completes.
    SetFreeBytes(PORT_GEOCACHE_FREE_SPACE_RESERVE - (4ull << 20), false);
    for (int m = 0; m < 48; m++) {
        if (m >= 4) {
            uint64_t wantWritten = (uint64_t)(m - 3) * ENTRY_LEN;
            for (int wait = 0; wait < 2000; wait += 2) {
                pthread_mutex_lock(&stateLock);
                int stopped = lowSpaceDiagEvents;
                pthread_mutex_unlock(&stateLock);
                if (stopped > 0 || CurrentFileBytes() >= baseBytes + wantWritten)
                    break;
                SleepMs(2);
            }
        }
        CaptureSize(m, ENTRY_LEN);
    }
    Quit();

    CHECK(!queriedOnMainThread);
    CHECK(freeSpaceQueries == 2);
    CHECK(lowSpaceDiagEvents == 1);
    int converted = 0;
    for (int m = 0; m < 48; m++) {
        if (SlotOf(m).state == TexCache::SLOT_CONVERTED)
            converted++;
    }
    CHECK(converted == 32);
}

// Worker persists give-up slot updates even when free space is below reserve, and resets rewrites on clean load.
void TestWorkerSlotUpdates()
{
    remove(PortGeoCachePath());
    ResetDiagnostics();
    SetFreeBytes(256ull << 20, false);
    Start(4);
    for (int m = 0; m < 4; m++)
        CHECK(CaptureSize(m, 3000u));
    Quit();

    // Rewrite model 1 three times so its on-disk rewrite counter reaches 3, and model 2 once.
    for (int r = 0; r < 3; r++) {
        Start(4);
        PortGeoCacheMarkRemapped(FIRST_MODEL + 1);
        CHECK(PortGeoCacheFallback(FIRST_MODEL + 1, NULL, NULL, NULL));
        CHECK(CaptureSize(1, 3000u));
        if (r == 0) {
            PortGeoCacheMarkRemapped(FIRST_MODEL + 2);
            CHECK(PortGeoCacheFallback(FIRST_MODEL + 2, NULL, NULL, NULL));
            CHECK(CaptureSize(2, 3000u));
        }
        Quit();
    }
    CHECK(SlotOf(1).status == 3);
    CHECK(SlotOf(2).status == 1);
    uint64_t sizeBeforeGiveUp = CurrentFileBytes();

    // Even below the 64 MiB reserve, in-place give-up and clean-load status resets still persist on disk.
    ResetDiagnostics();
    SetFreeBytes(PORT_GEOCACHE_FREE_SPACE_RESERVE - (30ull << 20), false);
    Start(4);
    CHECK(WaitForLowSpaceEvent(2000));
    PortGeoCacheMarkRemapped(FIRST_MODEL + 1);
    CHECK(PortGeoCacheFallback(FIRST_MODEL + 1, NULL, NULL, NULL));
    PortGeoCacheMarkRemapped(FIRST_MODEL + 2);
    PortGeoCacheRecordCachedAtomicLoad(FIRST_MODEL + 2, 10u, 100u, 100u);
    Quit();

    CHECK(!queriedOnMainThread);
    CHECK(lowSpaceDiagEvents == 1);
    CHECK(CurrentFileBytes() == sizeBeforeGiveUp);
    TexCache::PackSlot slot1 = SlotOf(1);
    TexCache::PackSlot slot2 = SlotOf(2);
    CHECK(slot1.state == TexCache::SLOT_EMPTY && slot1.status == 4);
    CHECK(slot2.state == TexCache::SLOT_CONVERTED && slot2.status == 0);

    // Next session excludes model 1 immediately and remaps models 0, 2, and 3.
    SetFreeBytes(256ull << 20, false);
    Start(4);
    CHECK(!PortGeoCacheGetRemap(FIRST_MODEL + 1, NULL, NULL));
    CHECK(!PortGeoCacheShouldCapture(FIRST_MODEL + 1));
    CHECK(PortGeoCacheGetRemap(FIRST_MODEL + 0, NULL, NULL));
    CHECK(PortGeoCacheGetRemap(FIRST_MODEL + 2, NULL, NULL));
    CHECK(PortGeoCacheGetRemap(FIRST_MODEL + 3, NULL, NULL));
    Quit();
}

}  // namespace

extern "C" {

void LightLock_Init(LightLock *lock)
{
    pthread_mutex_lock(&poolGuard);
    int id = lockCount < 16 ? lockCount++ : 15;
    pthread_mutex_init(&lockPool[id], NULL);
    *lock = id;
    pthread_mutex_unlock(&poolGuard);
}

void LightLock_Lock(LightLock *lock) { pthread_mutex_lock(&lockPool[*lock]); }
void LightLock_Unlock(LightLock *lock) { pthread_mutex_unlock(&lockPool[*lock]); }

void CondVar_Init(CondVar *cv)
{
    pthread_mutex_lock(&poolGuard);
    int id = condCount < 16 ? condCount++ : 15;
    pthread_cond_init(&condPool[id], NULL);
    *cv = id;
    pthread_mutex_unlock(&poolGuard);
}

void CondVar_Wait(CondVar *cv, LightLock *lock) { pthread_cond_wait(&condPool[*cv], &lockPool[*lock]); }

int CondVar_WaitTimeout(CondVar *cv, LightLock *lock, s64 timeout_ns)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += (time_t)(timeout_ns / 1000000000LL);
    ts.tv_nsec += (long)(timeout_ns % 1000000000LL);
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    return pthread_cond_timedwait(&condPool[*cv], &lockPool[*lock], &ts) == 0 ? 0 : -1;
}

void CondVar_WakeUp(CondVar *cv, s32) { pthread_cond_signal(&condPool[*cv]); }
void CondVar_Broadcast(CondVar *cv) { pthread_cond_broadcast(&condPool[*cv]); }

Thread threadCreate(ThreadFunc entry, void *arg, size_t, int, int, bool)
{
    Thread thread = (Thread)calloc(1, sizeof(Thread_tag));
    if (!thread)
        return NULL;
    thread->entry = entry;
    thread->argument = arg;
    if (pthread_create(&thread->pthread, NULL, ThreadTrampoline, thread) != 0) {
        free(thread);
        return NULL;
    }
    return thread;
}

Handle threadGetHandle(Thread) { return 1u; }
void svcSleepThread(int64_t ns) { SleepMs((int)(ns / 1000000LL > 0 ? ns / 1000000LL : 1)); }
u64 osGetTime() { return 1000u; }

Result FSUSER_GetSdmcArchiveResource(FS_ArchiveResource *resource)
{
    pthread_mutex_lock(&stateLock);
    freeSpaceQueries++;
    if (pthread_equal(pthread_self(), mainThread))
        queriedOnMainThread = true;
    bool fail = stubQueryFail;
    uint64_t available = stubFreeBytes;
    if (stubTrackFileGrowth) {
        uint64_t nowBytes = CurrentFileBytes();
        uint64_t grown = nowBytes > stubBaseFileBytes ? nowBytes - stubBaseFileBytes : 0u;
        available = available > grown ? available - grown : 0u;
    }
    pthread_mutex_unlock(&stateLock);
    if (fail)
        return -1;
    memset(resource, 0, sizeof(*resource));
    resource->sectorSize = SECTOR;
    resource->clusterSize = CLUSTER_BYTES;
    resource->totalClusters = (u32)((4ull << 30) / CLUSTER_BYTES);
    resource->freeClusters = (u32)(available / CLUSTER_BYTES);
    return 0;
}

}  // extern "C"

void PortCdStreamRegisterDelegate(const char *, PortCdStreamDelegateReadFn) {}
bool PortAudioStreamReading(void) { return false; }
bool PortSuspendActive() { return false; }
bool PortSuspendExiting() { return false; }
int PortMemoryWorkerStackAlloc(size_t) { return 1; }
void PortMemoryWorkerStackFree(size_t) {}
void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *, size_t) {}
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *) {}
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *) { return 0u; }
RwUInt32 PortRenderFrameSerial() { return 1u; }
unsigned int PortStreamUs() { return 100u; }
int PortThreadCore(PortThread) { return 1; }
bool PortThreadFreeEnded(Thread thread, uint32_t)
{
    if (!thread)
        return true;
    pthread_join(thread->pthread, NULL);
    free(thread);
    return true;
}
void PortDiagEvent(const char *event, const char *detail)
{
    pthread_mutex_lock(&stateLock);
    if (event && detail && strcmp(event, "geometry cache") == 0 && strstr(detail, "writes stopped") != NULL)
        lowSpaceDiagEvents++;
    pthread_mutex_unlock(&stateLock);
}
void PortDiagFailure(const char *, const char *, int) {}
void PortDiagReport(const char *, const char *) {}

int main(int argc, char **argv)
{
    mainThread = pthread_self();
    std::string dir = argc > 1 ? argv[1] : "geocache-worker-work";
    mkdir(dir.c_str(), 0755);
    if (chdir(dir.c_str()) != 0) {
        printf("no work directory %s\n", dir.c_str());
        return 1;
    }
    mkdir("sdmc:", 0755);
    mkdir("sdmc:/3ds", 0755);

    TestBelowReserveAtStartup();
    TestStopsAtReserveBoundary();
    TestPeriodicRecheckStopsWrites();
    TestWorkerSlotUpdates();

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all geometry cache worker checks passed\n");
    return 0;
}
