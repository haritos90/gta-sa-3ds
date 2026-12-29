// Console texture cache generation driver with background I/O and workers:
// - before the game: plan, keep finished entries, fill the rest
// - one I/O thread reads and commits; workers only encode
// - the main thread draws progress and watches for exit
// - a dictionary that fails is left out until the next launch
// - an unfinished cache is used by the game and continued at the next launch

#include "texcache_generate.h"

#include <3ds.h>

#include <dirent.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "build_id_3ds.h"
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "dxt_3ds.h"
#include "loc_3ds.h"
#include "memory_3ds.h"
#include "paths_3ds.h"
#include "progress_screen_3ds.h"
#include "suspend_3ds.h"
#include "texcache_generate_3ds.h"
#include "threads_3ds.h"
#include "../../../thirdparty/rg_etc1/rg_etc1.h"

namespace {

// Path buffers populated dynamically from the active data root.
char g_tempPathBuf[96];
char g_retryPathBuf[96];
const long CARD_LOG_MAX_BYTES = 256 * 1024;

void FormatDataSubpath(char *out, size_t size, const char *suffix)
{
    snprintf(out, size, "%s/%s", PortDataRootPath(), suffix);
}

void FormatUserSubpath(char *out, size_t size, const char *suffix)
{
    snprintf(out, size, "%s/%s", PortDataUserPath(), suffix);
}
// ETC1 encoder preset used during console cache generation.
const int ENCODER = TexCache::ENCODER_MEDIUM;
// Core 2, core 0, and core 1 behind a switch
const int WORKERS = 3;
const int WORKER_CORES[WORKERS] = {2, 0, 1};
// Entries in flight: one per worker, two read ahead
const int WORK_SLOTS = WORKERS + 2;
// Measured use is logged
const size_t STACK_BYTES = 32 * 1024;
// Core 0: I/O above main, worker below
const s32 IO_PRIORITY = 0x2f;
// Application share of core 1 for its worker
const u32 CORE1_LIMIT = 80;
const u64 DRAW_MS = 300;
// A message about a file left as is
const u64 FOREIGN_MESSAGE_MS = 10000;
const unsigned MAX_SKIP_REPORTS = 16;
const u64 LOG_MS = 60000;
const s64 POLL_NS = 100 * 1000 * 1000LL;
// Free space: native output against source, and margin
const uint64_t OUTPUT_PER_SOURCE_NUM = 5;
const uint64_t OUTPUT_PER_SOURCE_DEN = 4;
const uint64_t SPACE_MARGIN = 16 * 1024 * 1024;

enum WorkState {
    WORK_FREE,
    WORK_READING,
    WORK_READY,
    WORK_CONVERTING,
    WORK_CONVERTED,
    WORK_COMMITTING,
};

// A dictionary left out of this run, for the log
struct SkippedWork {
    uint32_t index;
    int status;
    uint32_t attempts;
};

enum PendingNotice {
    NOTICE_NONE = 0,
    NOTICE_PLAN_FAILED,
    NOTICE_OPEN_FAILED,
    NOTICE_CARD_FULL,
};

struct WorkSlot {
    int state;
    uint64_t sourceBytes;
    TexCache::GenerateWork work;
};

struct Progress {
    unsigned dictionaries;
    unsigned textures;
    unsigned unsupported;
    uint64_t pixels;
    uint64_t sourceBytes;
    uint64_t convertedSourceBytes;
    uint64_t cacheBytes;
    // Stage times, for the limiting stage
    u64 readTicks;
    u64 writeTicks;
    u64 ioWaitTicks;
    u64 convertTicks[WORKERS];
    u64 waitTicks[WORKERS];
};

struct Runner {
    Thread thread;
    Handle handle;
    int core;
    s32 priority;
    volatile bool finished;
    size_t stackUsed;
    PortWorkerStackWatermark watermark;
};

TexCache::CacheGenerator *generator;
// Guards the slots, progress and flags below
LightLock lock;
CondVar changed;
CondVar idle;
WorkSlot slots[WORK_SLOTS];
bool readDone;
// Entries that found no memory are tried once more, one at a time
bool readAlone;
volatile bool stopRequested;
volatile bool suspendRequested;
bool ioBusy;
int workersBusy;
volatile bool generationActive;
// The cache cannot be written: the run ends
volatile int failure;
unsigned skippedCount;
SkippedWork skippedWork[MAX_SKIP_REPORTS];
Progress progress;
Runner ioThread;
Runner workers[WORKERS];
int testMode = -1;
unsigned skippedSources;
// Usable bytes of a cache whose copy stopped, else 0
uint64_t copiedBytes;
PendingNotice pendingNotice;
int pendingNoticeStatus;
PortTexCacheDataSet detectedDataSet = PORT_TEXCACHE_DATASET_UNKNOWN;
#ifdef GTASA_3DS_TEST_HARNESS
// Entries after which a test run stops as the player would, 0: none
unsigned testStopAfter;
#endif

// Keeps the console awake with the lid closed, since sleep would stop the conversion
struct SleepHold {
    SleepHold() { aptSetSleepAllowed(false); }
    ~SleepHold() { aptSetSleepAllowed(true); }
};

bool Stopping()
{
    return __atomic_load_n(&stopRequested, __ATOMIC_ACQUIRE) || __atomic_load_n(&failure, __ATOMIC_ACQUIRE);
}

void ResetSlots()
{
    for (int i = 0; i < WORK_SLOTS; i++) {
        slots[i].state = WORK_FREE;
        slots[i].sourceBytes = 0;
        slots[i].work.index = 0;
        slots[i].work.input.Release();
        slots[i].work.native.Release();
        slots[i].work.sourceHash = 0;
        slots[i].work.status = TexCache::OK;
        slots[i].work.textures = 0;
        memset(&slots[i].work.stats, 0, sizeof(slots[i].work.stats));
    }
}

bool TestMode()
{
    if (testMode < 0)
        testMode = PortTestTexCacheRequested() ? 1 : 0;
    return testMode == 1;
}

u64 TicksToMs(u64 ticks)
{
    return ticks / (SYSCLOCK_ARM11 / 1000);
}

// headless.log, and the card log with the date
void Report(const char *event, const char *detail)
{
    PortDiagEvent(event, detail);
    char cardLog[128];
    FormatUserSubpath(cardLog, sizeof(cardLog), "texcache.log");
    struct stat info;
    bool reset = stat(cardLog, &info) == 0 && info.st_size >= CARD_LOG_MAX_BYTES;
    FILE *file = fopen(cardLog, reset ? "w" : "a");
    if (!file)
        return;
    time_t now = time(NULL);
    struct tm *local = gmtime(&now);
    char stamp[24] = "";
    if (local)
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", local);
    fprintf(file, "%s %s: %s\n", stamp, event, detail);
    fclose(file);
}

int FindSlot(int state)
{
    for (int i = 0; i < WORK_SLOTS; i++)
        if (slots[i].state == state)
            return i;
    return -1;
}

bool InFlight()
{
    for (int i = 0; i < WORK_SLOTS; i++)
        if (slots[i].state != WORK_FREE)
            return true;
    return false;
}

// Under the lock: one committed entry's counts
void Account(const WorkSlot &slot)
{
    const TexCache::GenerateItem &item = generator->Item(slot.work.index);
    bool converted = item.action == TexCache::GENERATE_CONVERT;
    progress.dictionaries++;
    progress.textures += slot.work.textures;
    progress.unsupported += slot.work.status != TexCache::OK;
    progress.pixels += slot.work.stats.pixels;
    progress.sourceBytes += slot.sourceBytes;
    if (converted)
        progress.convertedSourceBytes += (uint64_t)item.slot.sourceSectors * TexCache::SECTOR_BYTES;
    progress.cacheBytes += (uint64_t)item.slot.nativeSectors * TexCache::SECTOR_BYTES;
}

// Under the lock: a slot whose entry could not be read or converted
// - out of memory: again when nothing else is in flight
void LeaveOut(WorkSlot *slot, int status)
{
    if (status == TexCache::ERR_MEMORY && !readAlone) {
        generator->Postpone(slot->work.index);
    } else if (status != TexCache::ERR_CANCELLED) {
        uint32_t attempts = generator->RecordFailure(slot->work.index);
        if (skippedCount < MAX_SKIP_REPORTS) {
            skippedWork[skippedCount].index = slot->work.index;
            skippedWork[skippedCount].status = status;
            skippedWork[skippedCount].attempts = attempts;
        }
        skippedCount++;
    }
    slot->work.input.Release();
    slot->work.native.Release();
    slot->state = WORK_FREE;
}

// Reads ahead and commits; the only caller of Next, Read, Commit
// - a stop still commits what the workers have finished
void IoMain(void *)
{
    LightLock_Lock(&lock);
    while (!failure) {
        bool stopping = Stopping();
        if (suspendRequested && !stopping) {
            CondVar_Wait(&changed, &lock);
            continue;
        }
        // Commits first: they free a slot
        int i = FindSlot(WORK_CONVERTED);
        if (i >= 0 && (slots[i].work.status == TexCache::ERR_MEMORY ||
                       slots[i].work.status == TexCache::ERR_CANCELLED)) {
            LeaveOut(&slots[i], slots[i].work.status);
            continue;
        }
        if (i >= 0) {
            WorkSlot &slot = slots[i];
            slot.state = WORK_COMMITTING;
            ioBusy = true;
            LightLock_Unlock(&lock);
            u64 start = svcGetSystemTick();
            int status = generator->Commit(&slot.work);
            u64 ticks = svcGetSystemTick() - start;
            slot.work.input.Release();
            slot.work.native.Release();
            LightLock_Lock(&lock);
            ioBusy = false;
            progress.writeTicks += ticks;
            if (status != TexCache::OK)
                __atomic_store_n(&failure, status, __ATOMIC_RELEASE);
            else if (slot.work.status == TexCache::STATUS_RETRY)
                readDone = false;
            else
                Account(slot);
            slot.state = WORK_FREE;
            CondVar_Broadcast(&changed);
            CondVar_Broadcast(&idle);
            continue;
        }
        if (stopping) {
            if (FindSlot(WORK_CONVERTING) < 0)
                break;
            CondVar_Wait(&changed, &lock);
            continue;
        }
        i = readDone || (readAlone && InFlight()) ? -1 : FindSlot(WORK_FREE);
        if (i >= 0) {
            WorkSlot &slot = slots[i];
            uint32_t index = 0;
            if (!generator->Next(&index)) {
                readDone = true;
                continue;
            }
            slot.state = WORK_READING;
            slot.work.index = index;
            memset(&slot.work.stats, 0, sizeof(slot.work.stats));
            ioBusy = true;
            LightLock_Unlock(&lock);
            u64 start = svcGetSystemTick();
            int status = generator->Read(&slot.work);
            u64 ticks = svcGetSystemTick() - start;
            LightLock_Lock(&lock);
            ioBusy = false;
            progress.readTicks += ticks;
            slot.sourceBytes = slot.work.input.Size();
            if (status == TexCache::OK)
                slot.state = WORK_READY;
            else
                LeaveOut(&slot, status);
            CondVar_Broadcast(&changed);
            CondVar_Broadcast(&idle);
            continue;
        }
        if (readDone && !InFlight()) {
            if (readAlone || !generator->RetryPostponed())
                break;
            readAlone = true;
            readDone = false;
            continue;
        }
        u64 start = svcGetSystemTick();
        CondVar_Wait(&changed, &lock);
        progress.ioWaitTicks += svcGetSystemTick() - start;
    }
    ioThread.stackUsed = PortMemoryWorkerStackLeave(&ioThread.watermark);
    __atomic_store_n(&ioThread.finished, true, __ATOMIC_RELEASE);
    CondVar_Broadcast(&changed);
    CondVar_Broadcast(&idle);
    LightLock_Unlock(&lock);
}

// Called by a worker inside a dictionary, which can take a minute:
// - waits there while the console shows the HOME Menu
// - false: the player stops, or the cache cannot be written
bool ProceedConverting()
{
    if (__atomic_load_n(&suspendRequested, __ATOMIC_ACQUIRE)) {
        LightLock_Lock(&lock);
        if (--workersBusy == 0)
            CondVar_Broadcast(&idle);
        while (suspendRequested && !Stopping())
            CondVar_Wait(&changed, &lock);
        workersBusy++;
        LightLock_Unlock(&lock);
    }
    return !Stopping();
}

// Converts read entries; no file access
void WorkerMain(void *argument)
{
    int index = (int)(intptr_t)argument;
    Runner &self = workers[index];
    LightLock_Lock(&lock);
    // The I/O thread may requeue until it ends
    while (!Stopping() && !__atomic_load_n(&ioThread.finished, __ATOMIC_ACQUIRE)) {
        if (suspendRequested) {
            CondVar_Wait(&changed, &lock);
            continue;
        }
        int i = FindSlot(WORK_READY);
        if (i < 0) {
            u64 start = svcGetSystemTick();
            CondVar_Wait(&changed, &lock);
            progress.waitTicks[index] += svcGetSystemTick() - start;
            continue;
        }
        WorkSlot &slot = slots[i];
        slot.state = WORK_CONVERTING;
        workersBusy++;
        LightLock_Unlock(&lock);
        u64 start = svcGetSystemTick();
        generator->Convert(&slot.work);
        u64 ticks = svcGetSystemTick() - start;
        LightLock_Lock(&lock);
        workersBusy--;
        progress.convertTicks[index] += ticks;
        slot.state = WORK_CONVERTED;
        CondVar_Broadcast(&changed);
        if (workersBusy == 0)
            CondVar_Broadcast(&idle);
    }
    LightLock_Unlock(&lock);
    self.stackUsed = PortMemoryWorkerStackLeave(&self.watermark);
    __atomic_store_n(&self.finished, true, __ATOMIC_RELEASE);
}

void FormatDuration(char *text, size_t size, u64 seconds)
{
    if (seconds >= 3600)
        snprintf(text, size, "%lu h %02lu min", (unsigned long)(seconds / 3600), (unsigned long)(seconds / 60 % 60));
    else
        snprintf(text, size, "%lu min %02lu s", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
}

struct Totals {
    unsigned dictionaries;
    unsigned textures;
    uint64_t sourceBytes;
};

struct Rates {
    double seconds;
    double texturesPerSecond;
    double megapixelsPerSecond;
    double readPerSecond;
    double writtenPerSecond;
    double remainingSeconds;
    double fraction;
};

Rates ComputeRates(const Progress &now, const Totals &totals, u64 startMs)
{
    Rates rates;
    memset(&rates, 0, sizeof(rates));
    rates.remainingSeconds = -1;
    rates.fraction = totals.sourceBytes ? (double)now.convertedSourceBytes / totals.sourceBytes
                     : totals.dictionaries ? (double)now.dictionaries / totals.dictionaries
                                           : 0;
    rates.seconds = (osGetTime() - startMs) / 1000.0;
    if (rates.seconds <= 0)
        return rates;
    rates.texturesPerSecond = now.textures / rates.seconds;
    rates.megapixelsPerSecond = now.pixels / 1e6 / rates.seconds;
    rates.readPerSecond = now.sourceBytes / rates.seconds;
    rates.writtenPerSecond = now.cacheBytes / rates.seconds;
    // From the source bytes still to convert
    double perSecond = now.convertedSourceBytes / rates.seconds;
    if (rates.seconds >= 10 && now.convertedSourceBytes >= 1024 * 1024 && perSecond > 0 &&
        totals.sourceBytes >= now.convertedSourceBytes)
        rates.remainingSeconds = (totals.sourceBytes - now.convertedSourceBytes) / perSecond;
    return rates;
}

struct Stages {
    u64 readMs, writeMs, ioIdleMs;
    unsigned ioBusy, encoderBusy, workersWaiting;
    const char *limit;
};

// Workers waiting for reads: the card limits
Stages ComputeStages(const Progress &now, double seconds)
{
    Stages stages;
    u64 elapsedMs = (u64)(seconds * 1000);
    u64 convertMs = 0, waitMs = 0;
    int running = 0;
    for (int i = 0; i < WORKERS; i++) {
        if (workers[i].core < 0)
            continue;
        convertMs += TicksToMs(now.convertTicks[i]);
        waitMs += TicksToMs(now.waitTicks[i]);
        running++;
    }
    stages.readMs = TicksToMs(now.readTicks);
    stages.writeMs = TicksToMs(now.writeTicks);
    stages.ioIdleMs = TicksToMs(now.ioWaitTicks);
    stages.ioBusy = elapsedMs ? (unsigned)((stages.readMs + stages.writeMs) * 100 / elapsedMs) : 0;
    stages.encoderBusy = elapsedMs && running ? (unsigned)(convertMs * 100 / (elapsedMs * running)) : 0;
    stages.workersWaiting = elapsedMs && running ? (unsigned)(waitMs * 100 / (elapsedMs * running)) : 0;
    stages.limit = stages.workersWaiting > 10 ? "card" : "encoder";
    return stages;
}

enum SampleFormat {
    SAMPLE_NONE = 0,
    SAMPLE_DXT = 1,
    SAMPLE_PALETTISED = 2,
};

// Classify the first texture header inside a RenderWare dictionary prefix.
SampleFormat ClassifyTxdHead(const uint8_t *data, size_t bytes)
{
    const size_t CHUNK_HEAD = 12;
    const size_t TEXTURE_HEAD = 88;
    if (bytes < 2 * CHUNK_HEAD + 4)
        return SAMPLE_NONE;
    if (TexCache::Read32(data) != TexCache::RW_TEXDICTIONARY)
        return SAMPLE_NONE;
    if (TexCache::Read32(data + CHUNK_HEAD) != TexCache::RW_STRUCT)
        return SAMPLE_NONE;
    uint32_t dictStructLen = TexCache::Read32(data + CHUNK_HEAD + 4);
    if (dictStructLen < 4 || dictStructLen > bytes - 2 * CHUNK_HEAD)
        return SAMPLE_NONE;
    if (!TexCache::Read16(data + 2 * CHUNK_HEAD))
        return SAMPLE_NONE;
    size_t offset = 2 * CHUNK_HEAD + dictStructLen;
    while (offset + CHUNK_HEAD <= bytes) {
        uint32_t type = TexCache::Read32(data + offset);
        uint32_t len = TexCache::Read32(data + offset + 4);
        if (type == TexCache::RW_TEXTURENATIVE) {
            size_t structOff = offset + CHUNK_HEAD;
            if (structOff + CHUNK_HEAD + TEXTURE_HEAD > bytes)
                return SAMPLE_NONE;
            if (TexCache::Read32(data + structOff) != TexCache::RW_STRUCT)
                return SAMPLE_NONE;
            if (TexCache::Read32(data + structOff + 4) < TEXTURE_HEAD)
                return SAMPLE_NONE;
            const uint8_t *hdr = data + structOff + CHUNK_HEAD;
            uint32_t platform = TexCache::Read32(hdr);
            uint32_t rasterFormat = TexCache::Read32(hdr + 72);
            uint32_t d3dFormat = TexCache::Read32(hdr + 76);
            uint8_t flags = hdr[87];
            if (PortNativePaletteFormat(platform, rasterFormat, d3dFormat, flags) != PORT_PAL_NONE)
                return SAMPLE_PALETTISED;
            if (platform == PORT_NATIVE_PLATFORM_D3D9) {
                if (d3dFormat == PORT_DXT_FMT_DXT1 || d3dFormat == PORT_DXT_FMT_DXT2 ||
                    d3dFormat == PORT_DXT_FMT_DXT3 || d3dFormat == PORT_DXT_FMT_DXT4 ||
                    d3dFormat == PORT_DXT_FMT_DXT5)
                    return SAMPLE_DXT;
                return SAMPLE_NONE;
            }
            if (platform == PORT_NATIVE_PLATFORM_D3D8) {
                if (flags >= 1u && flags <= 5u)
                    return SAMPLE_DXT;
                return SAMPLE_NONE;
            }
            return SAMPLE_NONE;
        }
        if (len > bytes - (offset + CHUNK_HEAD))
            return SAMPLE_NONE;
        offset += CHUNK_HEAD + len;
    }
    return SAMPLE_NONE;
}

// Sample texture headers from one source kind to distinguish PC from PS2 assets.
void SampleSourceKind(const TexCache::CacheGenerator &plan, uint32_t targetKind, unsigned *dxtCount,
                      unsigned *palCount)
{
    const unsigned MAX_DECISIVE = 16;
    const unsigned MAX_PROBED = 64;
    unsigned probed = 0;
    uint8_t head[256];
    for (uint32_t s = 0; s < plan.SourceCount() && probed < MAX_PROBED && (*dxtCount + *palCount) < MAX_DECISIVE;
         s++) {
        const TexCache::GenerateSource &source = plan.Source(s);
        if (source.kind != targetKind || source.absent)
            continue;
        if (source.kind == TexCache::SECTION_IMG && !source.file)
            continue;
        for (uint32_t i = 0;
             i < source.itemCount && probed < MAX_PROBED && (*dxtCount + *palCount) < MAX_DECISIVE; i++) {
            const TexCache::GenerateItem &item = plan.Item(source.firstItem + i);
            size_t got = 0;
            if (source.kind == TexCache::SECTION_IMG) {
                uint64_t offset = (uint64_t)item.slot.sourceSector * TexCache::SECTOR_BYTES;
                uint64_t avail = offset < source.bytes ? source.bytes - offset : 0;
                uint64_t entryBytes = (uint64_t)item.slot.sourceSectors * TexCache::SECTOR_BYTES;
                if (entryBytes < avail)
                    avail = entryBytes;
                size_t want = avail < sizeof(head) ? (size_t)avail : sizeof(head);
                long seekPos = (long)offset;
                if (want > 0 && seekPos >= 0 && (uint64_t)seekPos == offset &&
                    fseek(source.file, seekPos, SEEK_SET) == 0)
                    got = fread(head, 1, want, source.file);
                if (ferror(source.file))
                    clearerr(source.file);
            } else if (source.fullPath) {
                FILE *file = fopen(source.fullPath, "rb");
                if (file) {
                    got = fread(head, 1, sizeof(head), file);
                    fclose(file);
                }
            }
            probed++;
            SampleFormat sample = ClassifyTxdHead(head, got);
            if (sample == SAMPLE_DXT)
                (*dxtCount)++;
            else if (sample == SAMPLE_PALETTISED)
                (*palCount)++;
        }
    }
}

PortTexCacheDataSet DecideDataSet(unsigned dxt, unsigned pal)
{
    if (dxt > 0 && dxt >= pal * 4)
        return PORT_TEXCACHE_DATASET_PC;
    if (pal > 0 && pal >= dxt * 4)
        return PORT_TEXCACHE_DATASET_PS2;
    return PORT_TEXCACHE_DATASET_UNKNOWN;
}

// Identify PC DXT versus converted PS2 palettised textures from planned sources.
PortTexCacheDataSet DetectDataSet(const TexCache::CacheGenerator &plan)
{
    unsigned dxt = 0;
    unsigned pal = 0;
    // Check IMG archives first so mixed folders follow the world archive set.
    SampleSourceKind(plan, TexCache::SECTION_IMG, &dxt, &pal);
    if (!dxt && !pal)
        SampleSourceKind(plan, TexCache::SECTION_LOOSE, &dxt, &pal);
    return DecideDataSet(dxt, pal);
}

// Probe a small TXD header sample inside models/gta3.img without full cache planning.
PortTexCacheDataSet ProbeArchiveDataSet()
{
    const uint32_t IMG_HEAD_BYTES = 8;
    const uint32_t IMG_REC_BYTES = 32;
    char archivePath[128];
    FormatDataSubpath(archivePath, sizeof(archivePath), "models/gta3.img");
    FILE *file = fopen(archivePath, "rb");
    if (!file)
        return PORT_TEXCACHE_DATASET_UNKNOWN;
    struct stat info;
    if (fstat(fileno(file), &info) != 0 || info.st_size < (off_t)IMG_HEAD_BYTES) {
        fclose(file);
        return PORT_TEXCACHE_DATASET_UNKNOWN;
    }
    const uint64_t fileBytes = (uint64_t)info.st_size;
    uint8_t imgHead[IMG_HEAD_BYTES];
    uint32_t entryCount = 0;
    if (fread(imgHead, 1, sizeof(imgHead), file) != sizeof(imgHead) ||
        TexCache::ReadImgCount(imgHead, sizeof(imgHead), &entryCount) != TexCache::OK ||
        (uint64_t)TexCache::ImgDirectoryBytes(entryCount) > fileBytes) {
        fclose(file);
        return PORT_TEXCACHE_DATASET_UNKNOWN;
    }

    const unsigned MAX_DECISIVE = 16;
    const unsigned MAX_PROBED = 64;
    const uint32_t DIR_BATCH = 64;
    uint8_t dirBuf[DIR_BATCH * IMG_REC_BYTES];
    uint8_t head[256];
    unsigned dxt = 0;
    unsigned pal = 0;
    unsigned probed = 0;

    for (uint32_t base = 0; base < entryCount && probed < MAX_PROBED && (dxt + pal) < MAX_DECISIVE;
         base += DIR_BATCH) {
        uint32_t batch = entryCount - base;
        if (batch > DIR_BATCH)
            batch = DIR_BATCH;
        const uint64_t dirOffset = IMG_HEAD_BYTES + (uint64_t)base * IMG_REC_BYTES;
        const size_t dirBytes = (size_t)batch * IMG_REC_BYTES;
        long dirPos = (long)dirOffset;
        if (dirPos < 0 || (uint64_t)dirPos != dirOffset || fseek(file, dirPos, SEEK_SET) != 0 ||
            fread(dirBuf, 1, dirBytes, file) != dirBytes)
            break;
        for (uint32_t i = 0; i < batch && probed < MAX_PROBED && (dxt + pal) < MAX_DECISIVE; i++) {
            const uint8_t *entry = dirBuf + (size_t)i * IMG_REC_BYTES;
            char name[25];
            memcpy(name, entry + 8, 24);
            name[24] = '\0';
            if (!TexCache::IsTxdName(name))
                continue;
            const uint32_t sector = TexCache::Read32(entry);
            const uint16_t streaming = TexCache::Read16(entry + 4);
            const uint16_t archive = TexCache::Read16(entry + 6);
            const uint32_t sectors = archive ? archive : streaming;
            const uint64_t offset = (uint64_t)sector * TexCache::SECTOR_BYTES;
            const uint64_t avail = offset < fileBytes ? fileBytes - offset : 0;
            const uint64_t entryBytes = (uint64_t)sectors * TexCache::SECTOR_BYTES;
            const uint64_t limit = entryBytes < avail ? entryBytes : avail;
            const size_t want = limit < sizeof(head) ? (size_t)limit : sizeof(head);
            size_t got = 0;
            long seekPos = (long)offset;
            if (want > 0 && seekPos >= 0 && (uint64_t)seekPos == offset && fseek(file, seekPos, SEEK_SET) == 0)
                got = fread(head, 1, want, file);
            if (ferror(file))
                clearerr(file);
            probed++;
            SampleFormat sample = ClassifyTxdHead(head, got);
            if (sample == SAMPLE_DXT)
                dxt++;
            else if (sample == SAMPLE_PALETTISED)
                pal++;
        }
    }
    fclose(file);
    return DecideDataSet(dxt, pal);
}

const char *DataSetName(PortTexCacheDataSet dataSet)
{
    switch (dataSet) {
    case PORT_TEXCACHE_DATASET_PC:
        return "pc";
    case PORT_TEXCACHE_DATASET_PS2:
        return "ps2";
    default:
        return "unknown";
    }
}

void Draw(const Progress &now, const Totals &totals, const Rates &rates, bool counting, bool resuming,
          PortTexCacheDataSet dataSet)
{
    char textures[48], dictionaries[48], elapsed[48], eta[48], duration[24];
    if (counting)
        snprintf(textures, sizeof(textures), PortLocGet("prog.tex.found_fmt"), totals.textures);
    else
        snprintf(textures, sizeof(textures), "%u / %u", now.textures, totals.textures);
    snprintf(dictionaries, sizeof(dictionaries), "%u / %u", now.dictionaries, totals.dictionaries);
    FormatDuration(duration, sizeof(duration), (u64)rates.seconds);
    snprintf(elapsed, sizeof(elapsed), "%s", duration);
    if (counting) {
        snprintf(eta, sizeof(eta), "%s", PortLocGet("prog.tex.counting"));
    } else if (rates.remainingSeconds < 0) {
        snprintf(eta, sizeof(eta), "%s", PortLocGet("prog.tex.estimating"));
    } else {
        FormatDuration(duration, sizeof(duration), (u64)rates.remainingSeconds);
        snprintf(eta, sizeof(eta), PortLocGet("prog.tex.about_fmt"), duration);
    }

    const PortProgressRow rows[] = {
        {PortLocGet("prog.tex.row_textures"), textures},
        {PortLocGet("prog.tex.row_dicts"), dictionaries},
        {PortLocGet("prog.row.elapsed"), elapsed},
        {PortLocGet("prog.tex.row_eta"), eta},
    };

    // Populate top-screen progress card with texture conversion status.
    PortProgressState state;
    memset(&state, 0, sizeof(state));
    state.title = PortLocGet("prog.tex.title");
    state.subtitle = PortLocGet(PortTexCacheSubtitleKey(dataSet, resuming));
    state.fraction = counting ? -1.0f : (float)rates.fraction;
    state.rows = rows;
    state.rowCount = (int)(sizeof(rows) / sizeof(rows[0]));
    state.footer = PortLocGet("prog.tex.footer");
    PortProgressScreenRender(state);
}

// Rates, for the screen's figures and measure.log
void RateLine(char *text, size_t size, const char *state, const Progress &now, const Rates &rates, const char *cores,
              size_t peakHeap)
{
    snprintf(text, size,
             "%s dictionaries=%u textures=%u unsupported=%u Mpx=%.1f inMB=%.1f outMB=%.1f s=%.1f tex/s=%.2f "
             "Mpx/s=%.3f inMB/s=%.3f outMB/s=%.3f encoder=%s cores=%s peakHeapKB=%u",
             state, now.dictionaries, now.textures, now.unsupported, now.pixels / 1e6, now.sourceBytes / 1e6,
             now.cacheBytes / 1e6, rates.seconds, rates.texturesPerSecond, rates.megapixelsPerSecond,
             rates.readPerSecond / 1e6, rates.writtenPerSecond / 1e6, TexCache::EncoderName(ENCODER), cores,
             (unsigned)(peakHeap / 1024));
}

// Painted stack scanned; the end value once ended
unsigned StackUsed(Runner &runner)
{
    if (runner.core < 0 && &runner != &ioThread)
        return 0;
    return (unsigned)(__atomic_load_n(&runner.finished, __ATOMIC_ACQUIRE)
                          ? runner.stackUsed
                          : PortMemoryWorkerStackLeave(&runner.watermark));
}

// Stage times and shares, worker by worker
void StageLine(char *text, size_t size, const Progress &now, double seconds)
{
    Stages stages = ComputeStages(now, seconds);
    snprintf(text, size,
             "readMs=%llu writeMs=%llu ioIdleMs=%llu convertMs=%llu,%llu,%llu waitMs=%llu,%llu,%llu ioBusy=%u%% "
             "encoderBusy=%u%% workersWaiting=%u%% limit=%s stackB=%u,%u,%u,%u",
             (unsigned long long)stages.readMs, (unsigned long long)stages.writeMs,
             (unsigned long long)stages.ioIdleMs, (unsigned long long)TicksToMs(now.convertTicks[0]),
             (unsigned long long)TicksToMs(now.convertTicks[1]), (unsigned long long)TicksToMs(now.convertTicks[2]),
             (unsigned long long)TicksToMs(now.waitTicks[0]), (unsigned long long)TicksToMs(now.waitTicks[1]),
             (unsigned long long)TicksToMs(now.waitTicks[2]), stages.ioBusy, stages.encoderBusy,
             stages.workersWaiting, stages.limit, StackUsed(ioThread), StackUsed(workers[0]), StackUsed(workers[1]),
             StackUsed(workers[2]));
}

size_t HeapInUse()
{
    struct mallinfo info = mallinfo();
    return (size_t)info.uordblks;
}

bool StartRunner(Runner *runner, ThreadFunc entry, void *argument, int core, s32 priority)
{
    runner->thread = NULL;
    runner->handle = 0;
    runner->core = -1;
    runner->priority = priority;
    __atomic_store_n(&runner->finished, false, __ATOMIC_RELEASE);
    runner->stackUsed = 0;
    PortMemoryWorkerStackPrepare(&runner->watermark, STACK_BYTES);
    runner->thread = threadCreate(entry, argument, STACK_BYTES, priority, core, false);
    if (!runner->thread) {
        PortMemoryWorkerStackCancel(&runner->watermark);
        __atomic_store_n(&runner->finished, true, __ATOMIC_RELEASE);
        return false;
    }
    // Stored by the creator; the lock holds the thread
    runner->handle = threadGetHandle(runner->thread);
    runner->core = core;
    return true;
}

// Under the lock, so no thread passes its first wait
// - core 2 on a New 3DS, unless core0-only
// - core 1 only with texcache-core1, under a time limit
bool StartThreads(char *cores, size_t size, u32 *core1Limit, bool *core1LimitSet)
{
    s32 mainPriority = 0x30;
    svcGetThreadPriority(&mainPriority, CUR_THREAD_HANDLE);
    if (!StartRunner(&ioThread, IoMain, NULL, 0, IO_PRIORITY))
        return false;
    bool new3ds = false;
    bool core0Only = PortTestCore0Requested();
    bool allowed[WORKERS] = {R_SUCCEEDED(APT_CheckNew3DS(&new3ds)) && new3ds && !core0Only, true,
                             !core0Only && PortTestTexCacheCore1Requested()};
    *core1Limit = 0;
    *core1LimitSet = false;
    if (allowed[2]) {
        APT_GetAppCpuTimeLimit(core1Limit);
        allowed[2] = R_SUCCEEDED(APT_SetAppCpuTimeLimit(CORE1_LIMIT));
        *core1LimitSet = allowed[2];
    }
    int started = 0;
    size_t used = 0;
    cores[0] = '\0';
    for (int i = 0; i < WORKERS; i++) {
        s32 priority = WORKER_CORES[i] == 0 ? mainPriority + 1 : mainPriority;
        workers[i].core = -1;
        workers[i].priority = priority;
        __atomic_store_n(&workers[i].finished, true, __ATOMIC_RELEASE);
        if (!allowed[i] || !StartRunner(&workers[i], WorkerMain, (void *)(intptr_t)i, WORKER_CORES[i], priority))
            continue;
        used += snprintf(cores + used, size - used, "%s%d", started ? "," : "", WORKER_CORES[i]);
        if (used >= size)
            used = size - 1;
        started++;
    }
    return started > 0;
}

// After the stop or the end: the kernel's end, then the free
bool FreeRunner(Runner *runner)
{
    if (!runner->thread)
        return true;
    if (PortThreadFreeEnded(runner->thread, runner->handle)) {
        runner->thread = NULL;
        runner->handle = 0;
        return true;
    }
    PortDiagEvent("texcache generate", "thread block kept");
    return false;
}

bool ThreadsFinished()
{
    if (!__atomic_load_n(&ioThread.finished, __ATOMIC_ACQUIRE))
        return false;
    for (int i = 0; i < WORKERS; i++)
        if (!__atomic_load_n(&workers[i].finished, __ATOMIC_ACQUIRE))
            return false;
    return true;
}

// SD archive handle kept open during initial cache planning.
FS_Archive listArchive;
bool listArchiveOpen;
// One directory read: up to this many entries
const u32 LIST_BATCH = 32;

// List SD directory entries with sizes to avoid per-file stat:
// - readdir drops the size; stat opens the file
// - false: unlisted, the plan uses readdir
bool ListWithSizes(const char *path, TexCache::ListAdd add, void *context)
{
    static const char DEVICE[] = "sdmc:";
    if (strncmp(path, DEVICE, sizeof(DEVICE) - 1) != 0)
        return false;
    // An ASCII path, or readdir
    for (const char *c = path; *c; c++)
        if ((unsigned char)*c >= 0x80)
            return false;
    if (!listArchiveOpen)
        return false;
    Handle directory;
    bool ok = R_SUCCEEDED(
        FSUSER_OpenDirectory(&directory, listArchive, fsMakePath(PATH_ASCII, path + sizeof(DEVICE) - 1)));
    bool opened = ok;
    static FS_DirectoryEntry entries[LIST_BATCH];
    while (ok) {
        u32 count = 0;
        ok = R_SUCCEEDED(FSDIR_Read(directory, &count, LIST_BATCH, entries));
        if (!ok || !count)
            break;
        for (u32 i = 0; ok && i < count; i++) {
            uint8_t name[256 * 3 + 1];
            ssize_t units = utf16_to_utf8(name, entries[i].name, sizeof(name) - 1);
            ok = units > 0 && (size_t)units < sizeof(name) - 1;
            if (!ok)
                break;
            name[units] = '\0';
            bool folder = (entries[i].attributes & FS_ATTRIBUTE_DIRECTORY) != 0;
            ok = add(context, (const char *)name, folder, entries[i].fileSize);
        }
    }
    if (opened)
        FSDIR_Close(directory);
    return ok;
}

// Test switch content: one source path a line
// - stop=N ends the run after N dictionaries, and the game starts
void ReadTestSources(TexCache::CacheGenerator *plan)
{
    char testMarker[128];
    FormatUserSubpath(testMarker, sizeof(testMarker), "texcache-test");
    FILE *file = fopen(testMarker, "rb");
    char line[128], detail[160];
    while (file && fgets(line, sizeof(line), file)) {
        size_t length = strlen(line);
        while (length && (line[length - 1] == '\n' || line[length - 1] == '\r' || line[length - 1] == ' '))
            line[--length] = '\0';
        if (!length)
            continue;
#ifdef GTASA_3DS_TEST_HARNESS
        if (sscanf(line, "stop=%u", &testStopAfter) == 1)
            continue;
#endif
        snprintf(detail, sizeof(detail), "texcache test source %s%s", line, plan->Only(line) ? "" : " not kept");
        PortDiagEvent("test switch", detail);
    }
    if (file)
        fclose(file);
}

// Bytes the pending entries may append
uint64_t NeededBytes(const TexCache::CacheGenerator &plan)
{
    uint64_t bytes = SPACE_MARGIN;
    for (uint32_t i = 0; i < plan.ItemCount(); i++) {
        const TexCache::GenerateItem &item = plan.Item(i);
        if (item.action == TexCache::GENERATE_CONVERT)
            bytes += (uint64_t)item.slot.sourceSectors * TexCache::SECTOR_BYTES * OUTPUT_PER_SOURCE_NUM /
                     OUTPUT_PER_SOURCE_DEN;
        else if (item.action == TexCache::GENERATE_COPY)
            bytes += (uint64_t)item.copy.nativeSectors * TexCache::SECTOR_BYTES;
    }
    return bytes;
}

// Modal notice on top screen; false: exit requested
bool ShowNoSpace(uint64_t needed, uint64_t available)
{
    char line1[64], line2[64];
    snprintf(line1, sizeof(line1), PortLocGet("prog.tex.no_space_need_fmt"), (unsigned long long)(needed / 1000000));
    snprintf(line2, sizeof(line2), PortLocGet("prog.tex.no_space_free_fmt"),
             (unsigned long long)(available / 1000000));
    const char *lines[] = {PortLocGet("prog.tex.no_space_l1"),
                           "",
                           line1,
                           line2,
                           "",
                           PortLocGet("prog.tex.no_space_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.no_space_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_continue"), 0);
}

// A file of another maker the game cannot use
bool ShowForeign(const char *path, const char *reason)
{
    char line1[96], line2[96];
    const char *shown = strncmp(path, "sdmc:", 5) == 0 ? path + 5 : path;
    snprintf(line1, sizeof(line1), "%s", shown);
    snprintf(line2, sizeof(line2), "(%s)", reason);
    const char *lines[] = {PortLocGet("prog.tex.foreign_l1"),
                           "",
                           line1,
                           line2,
                           "",
                           PortLocGet("prog.tex.foreign_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.notice_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_start_now"),
                                        FOREIGN_MESSAGE_MS);
}

// The start of a cache whose copy stopped; its finished entries are used
bool ShowIncomplete(const char *path)
{
    const char *lines[] = {PortLocGet("prog.tex.incomplete_l1"),
                           "",
                           strncmp(path, "sdmc:", 5) == 0 ? path + 5 : path,
                           "",
                           PortLocGet("prog.tex.incomplete_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.notice_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_start_now"),
                                        FOREIGN_MESSAGE_MS);
}

// A game file that has to be copied again; the cache keeps its entries
bool ShowBadSource(const char *path, const char *reason)
{
    char line[128];
    snprintf(line, sizeof(line), PortLocGet("prog.tex.bad_source_fmt"), path, reason);
    const char *lines[] = {line};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.notice_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_start_now"),
                                        FOREIGN_MESSAGE_MS);
}

// Game texture archives could not be scanned during planning
bool ShowPlanFailed()
{
    const char *lines[] = {PortLocGet("prog.tex.plan_fail_l1"), "", PortLocGet("prog.tex.plan_fail_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.plan_fail_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_start_now"),
                                        FOREIGN_MESSAGE_MS);
}

// Texture cache could not be opened, created, or updated
bool ShowOpenFailed(int status)
{
    char detail[96];
    snprintf(detail, sizeof(detail), "(%s)", TexCache::StatusText(status));
    const char *lines[] = {PortLocGet("prog.tex.open_fail_l1"), "", detail, "", PortLocGet("prog.tex.open_fail_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.open_fail_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_start_now"),
                                        FOREIGN_MESSAGE_MS);
}

// SD card ran out of free space while creating or writing the cache
bool ShowCardFull(bool savedProgress)
{
    const char *lines[] = {PortLocGet("prog.tex.card_full_l1"), "",
                           PortLocGet(savedProgress ? "prog.tex.card_full_l2" : "prog.tex.no_space_l2")};
    return PortProgressScreenShowNotice(PortLocGet("prog.tex.no_space_title"), lines,
                                        (int)(sizeof(lines) / sizeof(lines[0])), PortLocGet("prog.press_continue"), 0);
}

// Log a file that stays uncached, with a limit for folders full of them.
void ReportSkippedSource(const char *path, const char *reason)
{
    char detail[320];
    if (skippedSources++ < MAX_SKIP_REPORTS) {
        snprintf(detail, sizeof(detail), "%s: %s; it stays uncached", path, reason);
        PortDiagEvent("texcache source skipped", detail);
    }
}

// Closes the files and drops the plan
// - the reader stays within the copied part of a cache until its lost entries are cleared
int FinishPlan()
{
    if (!generator)
        return TexCache::OK;
    int status = generator->Finish();
    copiedBytes = generator->CopyStopped() ? generator->CopiedBytes() : 0;
    delete generator;
    generator = NULL;
    return status;
}

// Logs the dictionaries left out since the last call; returns their count
unsigned ReportSkippedWork(const TexCache::CacheGenerator &plan, unsigned reported)
{
    LightLock_Lock(&lock);
    unsigned count = skippedCount;
    LightLock_Unlock(&lock);
    for (; reported < count; reported++) {
        if (reported >= MAX_SKIP_REPORTS)
            return count;
        const SkippedWork &work = skippedWork[reported];
        const TexCache::GenerateItem &item = plan.Item(work.index);
        char detail[360];
        if (work.attempts >= TexCache::MAX_LAUNCH_RETRIES) {
            snprintf(detail, sizeof(detail), "%s %.*s: %s; given up after %u failed launches",
                     plan.Source(item.source).path, (int)sizeof(item.slot.name), item.slot.name,
                     TexCache::StatusText(work.status), (unsigned)work.attempts);
        } else {
            snprintf(detail, sizeof(detail), "%s %.*s: %s; tried again at the next launch (attempt %u of %u)",
                     plan.Source(item.source).path, (int)sizeof(item.slot.name), item.slot.name,
                     TexCache::StatusText(work.status), (unsigned)work.attempts,
                     (unsigned)TexCache::MAX_LAUNCH_RETRIES);
        }
        Report("texcache dictionary skipped", detail);
    }
    return count;
}

}  // namespace

const char *PortTexCacheSubtitleKey(PortTexCacheDataSet dataSet, bool resuming)
{
    switch (dataSet) {
    case PORT_TEXCACHE_DATASET_PC:
        return resuming ? "prog.tex.sub_resume" : "prog.tex.sub";
    case PORT_TEXCACHE_DATASET_PS2:
        return resuming ? "prog.tex.sub_resume_ps2" : "prog.tex.sub_ps2";
    default:
        return resuming ? "prog.tex.sub_resume_game" : "prog.tex.sub_game";
    }
}

PortTexCacheDataSet PortTexCacheDetectedDataSet()
{
    return detectedDataSet;
}

const char *PortTexCachePath()
{
    if (TestMode()) {
        return PortDataIsPs2() ? GTASA_3DS_PS2_USER_PATH "/textures.cache"
                               : GTASA_3DS_USER_PATH "/textures.cache";
    }
    return PortDataIsPs2() ? GTASA_3DS_PS2_ROOT_PATH "/texcache/textures.cache"
                           : GTASA_3DS_ROOT_PATH "/texcache/textures.cache";
}

uint64_t PortTexCacheCopiedBytes()
{
    return copiedBytes;
}

PortTexCachePlanResult PortTexCachePlan()
{
    if (__atomic_load_n(&generationActive, __ATOMIC_ACQUIRE))
        return PORT_TEXCACHE_DONE;
    u64 planStart = osGetTime();
    copiedBytes = 0;
    pendingNotice = NOTICE_NONE;
    pendingNoticeStatus = TexCache::OK;
    detectedDataSet = PORT_TEXCACHE_DATASET_UNKNOWN;
    if (generator) {
        delete generator;
        generator = NULL;
    }
    // Skip cache planning and generation when texcache-off switch is set.
    if (PortTestTexCacheOffRequested()) {
        if (!PortDataIsPs2())
            detectedDataSet = ProbeArchiveDataSet();
        PortDiagEvent("texcache generate", "texcache-off switch; not run");
        return PORT_TEXCACHE_DONE;
    }
    bool test = TestMode();
    if (test)
        PortDiagEvent("test switch", "texcache test, user/textures.cache");
    else {
        char cacheDirectory[96];
        FormatDataSubpath(cacheDirectory, sizeof(cacheDirectory), "texcache");
        // An open costs less than a failed mkdir
        DIR *existing = opendir(cacheDirectory);
        if (existing)
            closedir(existing);
        else
            mkdir(cacheDirectory, 0777);
    }
    const char *cachePath = PortTexCachePath();
    if (test) {
        FormatUserSubpath(g_tempPathBuf, sizeof(g_tempPathBuf), "textures.cache.tmp");
        FormatUserSubpath(g_retryPathBuf, sizeof(g_retryPathBuf), "textures.cache.retries");
    } else {
        FormatDataSubpath(g_tempPathBuf, sizeof(g_tempPathBuf), "texcache/textures.cache.tmp");
        FormatDataSubpath(g_retryPathBuf, sizeof(g_retryPathBuf), "texcache/textures.cache.retries");
    }
    const char *temporaryPath = g_tempPathBuf;
    const char *retryPath = g_retryPathBuf;
    // Kept on exit: workers may still hold it
    generator = new TexCache::CacheGenerator(ENCODER, TexCache::GENERATOR_CONSOLE);
    TexCache::CacheGenerator &plan = *generator;
    if (test)
        ReadTestSources(&plan);
    plan.SetLister(ListWithSizes);
    plan.SetSkipReport(ReportSkippedSource);
    plan.SetProceed(ProceedConverting);
    plan.SetPublishUnfinished(true);
    plan.SetKeepAbsent(true);
    plan.SetRetryFile(retryPath, GTASA_3DS_VERSION);
    char detail[360];
    listArchiveOpen = R_SUCCEEDED(FSUSER_OpenArchive(&listArchive, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")));
    bool planned = plan.Plan(PortDataRootPath());
    if (listArchiveOpen)
        FSUSER_CloseArchive(listArchive);
    listArchiveOpen = false;
    if (!planned) {
        copiedBytes = TexCache::ProbeForeignCopyBytes(cachePath, TexCache::GENERATOR_CONSOLE);
        Report("texcache generate", "sources unreadable; the cache stays as it is");
        delete generator;
        generator = NULL;
        pendingNotice = NOTICE_PLAN_FAILED;
        return PORT_TEXCACHE_NEEDS_UI;
    }
    detectedDataSet = DetectDataSet(plan);
    u64 openStart = osGetTime();
    int status = plan.Open(cachePath, temporaryPath, true);
    u64 planMs = openStart - planStart, openMs = osGetTime() - openStart;
    if (status == TexCache::ERR_INCOMPLETE) {
        snprintf(detail, sizeof(detail), "%s is %s; the cache stays as it is", plan.BadSource(),
                 plan.BadSourceReason());
        Report("texcache generate", detail);
        return PORT_TEXCACHE_NEEDS_UI;
    }
    if (status != TexCache::OK) {
        copiedBytes = TexCache::ProbeForeignCopyBytes(cachePath, TexCache::GENERATOR_CONSOLE);
        snprintf(detail, sizeof(detail), "cache not opened: %s; it stays as it is", TexCache::StatusText(status));
        Report("texcache generate", detail);
        delete generator;
        generator = NULL;
        pendingNotice = NOTICE_OPEN_FAILED;
        pendingNoticeStatus = status;
        return PORT_TEXCACHE_NEEDS_UI;
    }
    for (uint32_t i = 0; i < plan.SourceCount(); i++)
        if (plan.Source(i).absent) {
            snprintf(detail, sizeof(detail), "%s is not usable at this launch; its entries stay in the cache",
                     plan.Source(i).path);
            PortDiagEvent("texcache source absent", detail);
        }
    // This console completes its own file, so only another maker's needs a new copy
    bool copyStopped = plan.CopyStopped();
    if (copyStopped && plan.Target() == TexCache::TARGET_FOREIGN)
        copiedBytes = plan.CopiedBytes();
    static const char *const targets[] = {"complete", "fill in place", "new file", "left as is"};
    snprintf(detail, sizeof(detail),
             "%u sources, %u dictionaries, %u pending (%llu source bytes), %s: %s; plan %llu ms, open %llu ms",
             (unsigned)plan.SourceCount(), (unsigned)plan.ItemCount(), (unsigned)plan.PendingCount(),
             (unsigned long long)plan.PendingSourceBytes(), targets[plan.Target()],
             copyStopped ? "the copy stopped early" : plan.TargetReason(), (unsigned long long)planMs,
             (unsigned long long)openMs);
    // Another maker's file: never written or removed
    if (plan.Target() == TexCache::TARGET_FOREIGN) {
        if (plan.CacheUsable() && !copiedBytes) {
            // The reader uses its current entries
            PortDiagEvent("texcache plan", detail);
            FinishPlan();
            return PORT_TEXCACHE_DONE;
        }
        Report("texcache plan", detail);
        return PORT_TEXCACHE_NEEDS_UI;
    }
    // Complete or all remaining entries given up: one headless line, cleanup only
    if (!plan.PendingCount()) {
        PortDiagEvent("texcache plan", detail);
        int target = plan.Target();
        int writeStatus = plan.BeginWrite();
        int finishStatus = writeStatus == TexCache::OK ? plan.Finish() : writeStatus;
        if (finishStatus != TexCache::OK) {
            snprintf(detail, sizeof(detail), "cache not opened: %s; it stays as it is",
                     TexCache::StatusText(finishStatus));
            Report("texcache generate", detail);
            copiedBytes = plan.CopyStopped() ? plan.CopiedBytes() : 0;
            delete generator;
            generator = NULL;
            if (target == TexCache::TARGET_NEW) {
                pendingNotice = finishStatus == TexCache::ERR_NO_SPACE ? NOTICE_CARD_FULL : NOTICE_OPEN_FAILED;
                pendingNoticeStatus = finishStatus;
                return PORT_TEXCACHE_NEEDS_UI;
            }
            return PORT_TEXCACHE_DONE;
        }
        // Our leftover temporary file: the complete one wins
        if (plan.RemovedTemporary())
            Report("texcache generate", "removed textures.cache.tmp; the complete cache wins");
        copiedBytes = plan.CopyStopped() ? plan.CopiedBytes() : 0;
        delete generator;
        generator = NULL;
        return PORT_TEXCACHE_DONE;
    }
    Report("texcache plan", detail);
    return PORT_TEXCACHE_NEEDS_UI;
}

bool PortTexCacheRun()
{
    if (__atomic_load_n(&generationActive, __ATOMIC_ACQUIRE))
        return false;
    if (pendingNotice != NOTICE_NONE) {
        PendingNotice notice = pendingNotice;
        int noticeStatus = pendingNoticeStatus;
        pendingNotice = NOTICE_NONE;
        pendingNoticeStatus = TexCache::OK;
        PortProgressScreenBegin(true);
        bool play = notice == NOTICE_PLAN_FAILED ? ShowPlanFailed()
                    : notice == NOTICE_CARD_FULL ? ShowCardFull(false)
                                                 : ShowOpenFailed(noticeStatus);
        PortProgressScreenEnd();
        if (!play)
            PortDiagEvent("exit requested", "Home");
        return play;
    }
    if (!generator)
        return true;
    TexCache::CacheGenerator &plan = *generator;
    char detail[360];

    // Incomplete game file, incomplete or unusable foreign cache: show modal notice and leave files untouched
    if (plan.BadSource() || plan.Target() == TexCache::TARGET_FOREIGN) {
        PortProgressScreenBegin(true);
        bool play = plan.BadSource() ? ShowBadSource(plan.BadSource(), plan.BadSourceReason())
                    : copiedBytes    ? ShowIncomplete(PortTexCachePath())
                                     : ShowForeign(plan.ForeignPath(), plan.TargetReason());
        PortProgressScreenEnd();
        FinishPlan();
        if (!play)
            PortDiagEvent("exit requested", "Home");
        return play;
    }

    // Before creating or modifying any file: room for the output
    uint64_t needed = NeededBytes(plan), available = 0;
    FS_ArchiveResource resource;
    if (R_SUCCEEDED(FSUSER_GetSdmcArchiveResource(&resource)))
        available = (uint64_t)resource.freeClusters * resource.clusterSize;
    else
        available = needed;
    snprintf(detail, sizeof(detail), "space: %llu bytes needed, %llu free", (unsigned long long)needed,
             (unsigned long long)available);
    Report("texcache generate", detail);
    if (available < needed) {
        PortProgressScreenBegin(true);
        bool play = ShowNoSpace(needed, available);
        PortProgressScreenEnd();
        FinishPlan();
        if (!play)
            PortDiagEvent("exit requested", "Home");
        return play;
    }

    int openStatus = plan.BeginWrite();
    if (openStatus != TexCache::OK) {
        snprintf(detail, sizeof(detail), "cache not opened: %s; it stays as it is", TexCache::StatusText(openStatus));
        Report("texcache generate", detail);
        PortProgressScreenBegin(true);
        bool play = openStatus == TexCache::ERR_NO_SPACE ? ShowCardFull(false) : ShowOpenFailed(openStatus);
        PortProgressScreenEnd();
        FinishPlan();
        if (!play)
            PortDiagEvent("exit requested", "Home");
        return play;
    }

    // Initialize ETC1 encoder lookup tables once writing is open.
    TexCache::Initialise();

    bool resuming = plan.IsResuming();
    PortProgressScreenBegin(true);

    LightLock_Init(&lock);
    CondVar_Init(&changed);
    CondVar_Init(&idle);
    ResetSlots();
    memset(&progress, 0, sizeof(progress));
    readDone = false;
    readAlone = false;
    skippedCount = 0;
    __atomic_store_n(&stopRequested, false, __ATOMIC_RELEASE);
    __atomic_store_n(&suspendRequested, false, __ATOMIC_RELEASE);
    ioBusy = false;
    workersBusy = 0;
    __atomic_store_n(&generationActive, false, __ATOMIC_RELEASE);
    failure = TexCache::OK;
    size_t baseHeap = HeapInUse(), peakHeap = 0;
    u64 startMs = osGetTime();

    Totals totals;
    memset(&totals, 0, sizeof(totals));
    totals.dictionaries = plan.PendingCount();
    totals.sourceBytes = plan.PendingSourceBytes();
    char cores[16] = "-";
    Rates rates;
    memset(&rates, 0, sizeof(rates));
    rates.remainingSeconds = -1;
    bool exitRequested = false;
    bool started = false;
    bool stoppedEarly = false;
    bool allStopped = true;
    unsigned skipsReported = 0;
    Progress now = progress;

    {
        SleepHold sleepHold;
        // Draw initial counting frame immediately
        Draw(progress, totals, rates, true, resuming, detectedDataSet);
        u64 drawnMs = osGetTime();
        for (uint32_t i = 0; i < plan.ItemCount() && !exitRequested; i++) {
            if (plan.Item(i).action != TexCache::GENERATE_KEEP)
                totals.textures += plan.CountTextures(i);
            if (osGetTime() - drawnMs >= DRAW_MS) {
                if (!PortSuspendPumpApt()) {
                    PortSuspendOnExit();
                    exitRequested = true;
                    break;
                }
                PortSuspendOnResumeFrame();
                Draw(progress, totals, rates, true, resuming, detectedDataSet);
                drawnMs = osGetTime();
            }
        }
        snprintf(detail, sizeof(detail),
                 "%u dictionaries, %u textures to convert or copy (dataset=%s); counted in %llu ms",
                 totals.dictionaries, totals.textures, DataSetName(detectedDataSet),
                 (unsigned long long)(osGetTime() - startMs));
        Report("texcache generate", detail);

        startMs = osGetTime();
        u32 core1Limit = 0;
        bool core1LimitSet = false;
        if (!exitRequested) {
            LightLock_Lock(&lock);
            __atomic_store_n(&suspendRequested, PortSuspendActive() && !PortSuspendExiting(), __ATOMIC_RELEASE);
            started = StartThreads(cores, sizeof(cores), &core1Limit, &core1LimitSet);
            if (!started) {
                __atomic_store_n(&stopRequested, true, __ATOMIC_RELEASE);
                __atomic_store_n(&suspendRequested, false, __ATOMIC_RELEASE);
                CondVar_Broadcast(&changed);
            } else {
                __atomic_store_n(&generationActive, true, __ATOMIC_RELEASE);
            }
            LightLock_Unlock(&lock);
            // I/O thread without a worker: stopped; no Core 1 worker was started.
            if (!started) {
                if (!FreeRunner(&ioThread))
                    allStopped = false;
                if (core1LimitSet && core1Limit >= 5) {
                    APT_SetAppCpuTimeLimit(core1Limit);
                    core1LimitSet = false;
                }
            }
            snprintf(detail, sizeof(detail),
                     "I/O thread core 0 priority 0x%lx; workers on cores %s (core 2 0x%lx, core 0 0x%lx, core 1 0x%lx "
                     "limit %u%% %s); stacks %u; encoder %s",
                     (unsigned long)ioThread.priority, cores, (unsigned long)workers[0].priority,
                     (unsigned long)workers[1].priority, (unsigned long)workers[2].priority, (unsigned)CORE1_LIMIT,
                     workers[2].core >= 0 ? "used" : "unused", (unsigned)STACK_BYTES, TexCache::EncoderName(ENCODER));
            Report("texcache generate", started ? detail : "threads not started; the game decodes textures");
        }
        u64 loggedMs = startMs;
        unsigned minute = 0;
        if (started && !exitRequested) {
            rates = ComputeRates(now, totals, startMs);
            Draw(now, totals, rates, false, resuming, detectedDataSet);
            drawnMs = osGetTime();
        }
        while (started && !ThreadsFinished()) {
            if (!PortSuspendPumpApt()) {
                PortSuspendOnExit();
                exitRequested = true;
                break;
            }
            PortSuspendOnResumeFrame();
            LightLock_Lock(&lock);
            now = progress;
            LightLock_Unlock(&lock);
#ifdef GTASA_3DS_TEST_HARNESS
            if (testStopAfter && now.dictionaries >= testStopAfter) {
                stoppedEarly = true;
                break;
            }
#endif
            skipsReported = ReportSkippedWork(plan, skipsReported);
            rates = ComputeRates(now, totals, startMs);
            size_t heap = HeapInUse();
            if (heap > baseHeap && heap - baseHeap > peakHeap)
                peakHeap = heap - baseHeap;
            if (osGetTime() - drawnMs >= DRAW_MS) {
                Draw(now, totals, rates, false, resuming, detectedDataSet);
                drawnMs = osGetTime();
            }
            if (osGetTime() - loggedMs >= LOG_MS) {
                char state[24];
                snprintf(state, sizeof(state), "progress minute=%u", ++minute);
                RateLine(detail, sizeof(detail), state, now, rates, cores, peakHeap);
                Report("texcache generate", detail);
                StageLine(detail, sizeof(detail), now, rates.seconds);
                Report("texcache generate", detail);
                loggedMs = osGetTime();
            }
            svcSleepThread(POLL_NS);
        }
        if (started) {
            // No effect on threads that have ended by themselves
            LightLock_Lock(&lock);
            __atomic_store_n(&stopRequested, true, __ATOMIC_RELEASE);
            __atomic_store_n(&suspendRequested, false, __ATOMIC_RELEASE);
            CondVar_Broadcast(&changed);
            LightLock_Unlock(&lock);
            if (!FreeRunner(&ioThread))
                allStopped = false;
            for (int i = 0; i < WORKERS; i++) {
                if (!FreeRunner(&workers[i]))
                    allStopped = false;
            }
            if (allStopped) {
                __atomic_store_n(&generationActive, false, __ATOMIC_RELEASE);
                // Restore core 1 application share on both completion and exit.
                if (core1LimitSet && core1Limit >= 5)
                    APT_SetAppCpuTimeLimit(core1Limit);
            }
        }
        if (allStopped)
            ResetSlots();
        LightLock_Lock(&lock);
        now = progress;
        LightLock_Unlock(&lock);
        rates = ComputeRates(now, totals, startMs);
        if (allStopped && !exitRequested && !stoppedEarly && started && !failure) {
            rates.fraction = 1.0;
            Draw(now, totals, rates, false, resuming, detectedDataSet);
        }
    }
    int status = TexCache::OK;
    if (allStopped) {
        ReportSkippedWork(plan, skipsReported);
        status = FinishPlan();
        rg_etc1::pack_etc1_block_shutdown();
    } else {
        PortDiagEvent("texcache generate", "plan, slots, and etc1 table kept for live thread");
    }
    const char *state = exitRequested            ? "stopped, exit requested"
                        : stoppedEarly           ? "stopped, test limit"
                        : !allStopped            ? "stopped, live thread"
                        : !started || failure    ? "stopped, failure"
                        : status != TexCache::OK ? "finished, rename failed"
                                                 : "finished";
    // The run's rate starts measure.log
    PortDiagMeasureBegin("texcache=1");
    RateLine(detail, sizeof(detail), state, now, rates, cores, peakHeap);
    Report("texcache rate", detail);
    StageLine(detail, sizeof(detail), now, rates.seconds);
    Report("texcache stages", detail);
    if (failure) {
        snprintf(detail, sizeof(detail), "stopped: %s; the rest decodes", TexCache::StatusText(failure));
        Report("texcache generate", detail);
    }
    if (skippedCount) {
        snprintf(detail, sizeof(detail), "%u dictionaries skipped in this launch", skippedCount);
        Report("texcache generate", detail);
    }
    bool play = true;
    if (!exitRequested) {
        int writeFailure = failure ? failure : (status != TexCache::OK ? status : TexCache::OK);
        if (writeFailure != TexCache::OK) {
            bool outOfSpace = writeFailure == TexCache::ERR_NO_SPACE;
            if (!outOfSpace) {
                FS_ArchiveResource postResource;
                if (R_SUCCEEDED(FSUSER_GetSdmcArchiveResource(&postResource))) {
                    uint64_t freeBytes = (uint64_t)postResource.freeClusters * postResource.clusterSize;
                    outOfSpace = freeBytes < SPACE_MARGIN;
                }
            }
            play = outOfSpace ? ShowCardFull(now.dictionaries > 0) : ShowOpenFailed(writeFailure);
        } else if (!started) {
            play = ShowOpenFailed(TexCache::ERR_MEMORY);
        }
    }
    PortProgressScreenEnd();
    if (!allStopped) {
        PortDiagEvent("texcache generate", "live thread remained after stop");
        return false;
    }
    if (exitRequested || !play) {
        PortDiagEvent("exit requested", "Home");
        return false;
    }
    return true;
}

// Quiesce texture cache I/O and worker threads within a bounded deadline before suspend.
void PortTexCacheGenerateSuspend()
{
    if (!__atomic_load_n(&generationActive, __ATOMIC_ACQUIRE))
        return;
    LightLock_Lock(&lock);
    __atomic_store_n(&suspendRequested, true, __ATOMIC_RELEASE);
    CondVar_Broadcast(&changed);
    const u64 startedMs = osGetTime();
    while (ioBusy || workersBusy > 0) {
        u64 elapsedMs = osGetTime() - startedMs;
        if (elapsedMs >= 1500u)
            break;
        s64 remainingNs = (s64)((1500u - elapsedMs) * 1000000ULL);
        if (CondVar_WaitTimeout(&idle, &lock, remainingNs) != 0)
            break;
    }
    LightLock_Unlock(&lock);
}

// Wake paused texture cache threads on resume, or stop them immediately on exit.
void PortTexCacheGenerateResume()
{
    if (!__atomic_load_n(&generationActive, __ATOMIC_ACQUIRE))
        return;
    LightLock_Lock(&lock);
    if (PortSuspendExiting())
        __atomic_store_n(&stopRequested, true, __ATOMIC_RELEASE);
    __atomic_store_n(&suspendRequested, false, __ATOMIC_RELEASE);
    CondVar_Broadcast(&changed);
    LightLock_Unlock(&lock);
}
