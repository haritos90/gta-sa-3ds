#include <3ds.h>

#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "loc_3ds.h"
#include "malloc.h"
#include "memory_3ds.h"
#include "paths_3ds.h"
#include "progress_screen_3ds.h"
#include "suspend_3ds.h"
#include "texcache.h"
#include "texcache_faults.h"
#include "texcache_generate.h"
#include "texcache_generate_3ds.h"
#include "threads_3ds.h"

#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <vector>

void PortTexCacheGenerateSuspend();
void PortTexCacheGenerateResume();

// Run the console's conversion on a small libctru model:
// - one mutex and one condition stand for every lock and condition of the driver
// - threads can be held where they own no lock, so that a stop finds them in a known state
struct Thread_tag {
    pthread_t pthread;
    ThreadFunc entry;
    void *argument;
    // The first thread of a run reads and writes, the others convert
    bool writes;
    bool waiting;
    bool ownsLock;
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

pthread_mutex_t lightLock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
__thread Thread self;
Thread threads[8];
volatile int threadCount;

// Read by one thread while another sets it
struct Flag {
    int value;
    operator bool() const { return __atomic_load_n(&value, __ATOMIC_ACQUIRE) != 0; }
    void operator=(bool set) { __atomic_store_n(&value, set ? 1 : 0, __ATOMIC_RELEASE); }
};

// Gates, opened by the test's main thread
Flag holdWorkers;
Flag holdWriter;
Flag writerHeld;

bool sleepAllowed = true;
bool drawnWhileSleepAllowed;
int drawCount;
std::string lastSubtitle;
bool sdmcSpaceKnown;
uint64_t sdmcFreeBytes;
bool testTexCacheOff;
bool suspended, exiting;
std::vector<std::string> events;
bool (*pump)();
bool (*workerMemoryFault)(size_t bytes);

typedef std::vector<uint8_t> Bytes;

void *Begin(void *argument)
{
    self = (Thread)argument;
    self->entry(self->argument);
    return NULL;
}

void Nap()
{
    usleep(500);
}

// Threads that wait on a condition; the writer counts only when asked for
int Waiting(bool writer)
{
    int waiting = 0;
    pthread_mutex_lock(&lightLock);
    for (int i = 0; i < threadCount; i++)
        waiting += threads[i] && threads[i]->writes == writer && threads[i]->waiting;
    pthread_mutex_unlock(&lightLock);
    return waiting;
}

bool MemoryFault(size_t bytes)
{
    if (self && !self->writes)
        while (holdWorkers)
            Nap();
    return workerMemoryFault && workerMemoryFault(bytes);
}

bool HasEvent(const char *event, const char *text)
{
    for (size_t i = 0; i < events.size(); i++)
        if (!events[i].compare(0, strlen(event), event) && events[i].find(text) != std::string::npos)
            return true;
    return false;
}

}  // namespace

extern "C" {

void LightLock_Init(LightLock *) {}

void LightLock_Lock(LightLock *)
{
    pthread_mutex_lock(&lightLock);
    if (self)
        self->ownsLock = true;
}

void LightLock_Unlock(LightLock *)
{
    if (self)
        self->ownsLock = false;
    pthread_mutex_unlock(&lightLock);
}

void CondVar_Init(CondVar *) {}
void CondVar_Broadcast(CondVar *) { pthread_cond_broadcast(&changed); }
void CondVar_WakeUp(CondVar *, s32) { pthread_cond_broadcast(&changed); }

void CondVar_Wait(CondVar *, LightLock *)
{
    if (self)
        self->waiting = true;
    pthread_cond_wait(&changed, &lightLock);
    if (self)
        self->waiting = false;
}

int CondVar_WaitTimeout(CondVar *, LightLock *, s64 timeout)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += (time_t)(timeout / 1000000000);
    until.tv_nsec += (long)(timeout % 1000000000);
    if (until.tv_nsec >= 1000000000) {
        until.tv_nsec -= 1000000000;
        until.tv_sec++;
    }
    return pthread_cond_timedwait(&changed, &lightLock, &until) != 0;
}

Thread threadCreate(ThreadFunc entry, void *argument, size_t, int, int, bool)
{
    Thread thread = (Thread)calloc(1, sizeof(Thread_tag));
    thread->entry = entry;
    thread->argument = argument;
    thread->writes = threadCount == 0;
    threads[threadCount++] = thread;
    pthread_create(&thread->pthread, NULL, Begin, thread);
    return thread;
}

Handle threadGetHandle(Thread) { return 1; }
Result svcGetThreadPriority(s32 *priority, Handle) { return *priority = 0x30, 0; }
void svcSleepThread(int64_t) { Nap(); }

u64 osGetTime()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (u64)now.tv_sec * 1000u + (u64)now.tv_nsec / 1000000u;
}

// The writer takes the time without the lock only next to a read or a write
u64 svcGetSystemTick()
{
    if (self && self->writes && !self->ownsLock)
        while (holdWriter) {
            writerHeld = true;
            Nap();
        }
    return osGetTime() * (SYSCLOCK_ARM11 / 1000);
}

Result APT_CheckNew3DS(bool *out) { return *out = true, 0; }
Result APT_GetAppCpuTimeLimit(u32 *percent) { return *percent = 30, 0; }
Result APT_SetAppCpuTimeLimit(u32) { return 0; }
void aptSetSleepAllowed(bool allowed) { sleepAllowed = allowed; }

FS_Path fsMakePath(FS_PathType type, const void *path)
{
    FS_Path made = {type, 0, path};
    return made;
}

// Without the archive the plan lists folders with readdir
Result FSUSER_OpenArchive(FS_Archive *, FS_ArchiveID, FS_Path) { return -1; }
Result FSUSER_CloseArchive(FS_Archive) { return 0; }
Result FSUSER_GetSdmcArchiveResource(FS_ArchiveResource *resource)
{
    if (!sdmcSpaceKnown || !resource)
        return -1;
    resource->sectorSize = 512;
    resource->clusterSize = 4096;
    resource->totalClusters = 1024 * 1024;
    resource->freeClusters = (u32)(sdmcFreeBytes / resource->clusterSize);
    return 0;
}
Result FSUSER_OpenDirectory(u32 *, FS_Archive, FS_Path) { return -1; }
Result FSDIR_Read(u32, u32 *, u32, FS_DirectoryEntry *) { return -1; }
Result FSDIR_Close(u32) { return 0; }
ptrdiff_t utf16_to_utf8(u8 *, const u16 *, size_t) { return -1; }

struct mallinfo mallinfo()
{
    struct mallinfo info;
    memset(&info, 0, sizeof(info));
    return info;
}

}

// The driver waits for a thread's end only after it asked for the stop
bool PortThreadFreeEnded(Thread thread, uint32_t)
{
    holdWriter = false;
    holdWorkers = false;
    pthread_join(thread->pthread, NULL);
    pthread_mutex_lock(&lightLock);
    for (int i = 0; i < threadCount; i++)
        if (threads[i] == thread)
            threads[i] = NULL;
    pthread_mutex_unlock(&lightLock);
    free(thread);
    return true;
}

void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *, size_t) {}
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *) {}
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *) { return 0; }
void PortDiagMeasureBegin(const char *) {}
void PortDiagEvent(const char *event, const char *detail) { events.push_back(std::string(event) + ": " + detail); }
bool PortTestTexCacheRequested() { return false; }
bool PortTestTexCacheCore1Requested() { return false; }
bool PortTestTexCacheOffRequested() { return testTexCacheOff; }
bool PortTestCore0Requested() { return false; }

void PortProgressScreenBegin(bool) {}
void PortProgressScreenEnd() {}
void PortProgressScreenRender(const PortProgressState &state)
{
    drawnWhileSleepAllowed |= sleepAllowed;
    drawCount++;
    if (state.subtitle)
        lastSubtitle = state.subtitle;
}
bool PortProgressScreenShowNotice(const char *title, const char *const *lines, int lineCount, const char *, uint64_t)
{
    std::string text = std::string("notice: ") + title;
    for (int i = 0; i < lineCount; i++)
        text += std::string("\n") + lines[i];
    events.push_back(text);
    return true;
}

bool PortSuspendPumpApt() { return !pump || pump(); }
bool PortSuspendOnResumeFrame() { return false; }
bool PortSuspendActive() { return suspended; }
bool PortSuspendExiting() { return exiting; }

void PortSuspendOnExit()
{
    exiting = true;
    PortTexCacheGenerateResume();
}

namespace {

const std::string GAME = GTASA_3DS_ROOT_PATH;
const std::string CACHE = GAME + "/texcache/textures.cache";
const uint32_t DICTIONARIES = 9;
// Two workers and two entries read ahead
const uint32_t IN_FLIGHT = 5;
// Side of the last dictionary's texture; the others have 16
const unsigned LARGE = 64;

void Put(Bytes *bytes, uint32_t value, int count)
{
    for (int i = 0; i < count; i++)
        bytes->push_back((uint8_t)(value >> (8 * i)));
}

void PutChunk(Bytes *bytes, uint32_t type, const Bytes &payload)
{
    Put(bytes, type, 4);
    Put(bytes, (uint32_t)payload.size(), 4);
    Put(bytes, 0x1803ffff, 4);
    bytes->insert(bytes->end(), payload.begin(), payload.end());
}

// One dictionary with one square DXT1 texture
Bytes BuildTxd(unsigned size, uint8_t seed)
{
    Bytes texture, native, inner, info, txd;
    Put(&texture, 9, 4);
    Put(&texture, 0x1102, 4);
    texture.resize(texture.size() + 64);
    memcpy(&texture[8], "texture", 7);
    Put(&texture, 0x0200, 4);
    Put(&texture, 0x31545844, 4);
    Put(&texture, size, 2);
    Put(&texture, size, 2);
    Put(&texture, 16 | 1 << 8 | 4 << 16 | 8 << 24, 4);
    Put(&texture, size * size / 2, 4);
    for (unsigned i = 0; i < size * size / 2; i++)
        texture.push_back((uint8_t)(i * 7 + seed));
    PutChunk(&native, TexCache::RW_STRUCT, texture);
    PutChunk(&native, TexCache::RW_EXTENSION, Bytes());
    Put(&info, 1, 2);
    Put(&info, 2, 2);
    PutChunk(&inner, TexCache::RW_STRUCT, info);
    PutChunk(&inner, TexCache::RW_TEXTURENATIVE, native);
    PutChunk(&inner, TexCache::RW_EXTENSION, Bytes());
    PutChunk(&txd, TexCache::RW_TEXDICTIONARY, inner);
    return txd;
}

std::string DictionaryPath(uint32_t index)
{
    char name[32];
    snprintf(name, sizeof(name), "/models/d%u.txd", (unsigned)index);
    return GAME + name;
}

void WriteFile(const std::string &path, const Bytes &bytes)
{
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file && fwrite(&bytes[0], 1, bytes.size(), file) == bytes.size());
    if (file)
        fclose(file);
}

bool Exists(const std::string &path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0;
}

// The game directory without a cache
void MakeGame()
{
    CHECK(system("rm -rf sdmc:") == 0);
    const char *const folders[] = {"", "/3ds", GTASA_3DS_ROOT, GTASA_3DS_ROOT "/models", GTASA_3DS_ROOT "/user"};
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++)
        mkdir((std::string("sdmc:") + folders[i]).c_str(), 0755);
    for (uint32_t i = 0; i < DICTIONARIES; i++)
        WriteFile(DictionaryPath(i), BuildTxd(i + 1 < DICTIONARIES ? 16 : LARGE, (uint8_t)i));
}

// Entries that the game would use
uint32_t CachedEntries()
{
    FILE *file = fopen(CACHE.c_str(), "rb");
    if (!file)
        return 0;
    Bytes bytes;
    for (int value; (value = fgetc(file)) != EOF;)
        bytes.push_back((uint8_t)value);
    fclose(file);
    TexCache::PackHeader header;
    CHECK(TexCache::ReadHeader(&bytes[0], bytes.size(), &header) == TexCache::OK);
    uint32_t used = 0;
    for (uint32_t i = 0; i < header.slotCount; i++) {
        TexCache::PackSlot slot;
        CHECK(TexCache::ReadSlot(&bytes[header.slotTableSector * TexCache::SECTOR_BYTES + i * TexCache::SLOT_BYTES],
                                 &slot) == TexCache::OK);
        if (TexCache::SlotProblem(&slot, bytes.size()))
            continue;
        CHECK(TexCache::Crc32(0, &bytes[(size_t)slot.nativeSector * TexCache::SECTOR_BYTES], slot.nativeBytes) ==
              slot.nativeCrc);
        used++;
    }
    return used;
}

// One launch: true when the game goes on to its menu
bool Launch(bool (*pumpHook)(), bool expectNoNotice = true)
{
    events.clear();
    threadCount = 0;
    suspended = exiting = false;
    writerHeld = false;
    drawnWhileSleepAllowed = false;
    drawCount = 0;
    lastSubtitle.clear();
    pump = pumpHook;
    bool play = PortTexCachePlan() == PORT_TEXCACHE_DONE || PortTexCacheRun();
    pump = NULL;
    // Every way out allows sleep again
    CHECK(sleepAllowed && !drawnWhileSleepAllowed);
    if (expectNoNotice)
        CHECK(!HasEvent("notice", "") && !PortTexCacheCopiedBytes());
    return play;
}

void CheckNextLaunchCompletes()
{
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES);
    CHECK(!Exists(CACHE + ".tmp"));
    CHECK(Launch(NULL) && threadCount == 0);
}

// Workers start when the writer has read all it may read ahead
// - the writer then stops at its first write until the workers have nothing left
// - the player leaves at that moment
bool LeaveWithFinishedWork()
{
    if (holdWorkers && Waiting(true)) {
        holdWriter = true;
        holdWorkers = false;
    }
    return !(writerHeld && Waiting(false) == 2);
}

void TestCloseStoresFinishedWork()
{
    MakeGame();
    holdWorkers = true;
    CHECK(!Launch(LeaveWithFinishedWork));
    CHECK(CachedEntries() == IN_FLIGHT);
    CHECK(!Exists(CACHE + ".tmp"));
    CheckNextLaunchCompletes();
}

int homeSteps;

// Allow broadcast-woken sleeping threads to re-enter CondVar_Wait on busy hosts.
bool WaitUntilPaused(int expectedWriters, int expectedWorkers)
{
    u64 deadline = osGetTime() + 500u;
    while (osGetTime() < deadline) {
        if (Waiting(true) == expectedWriters && Waiting(false) == expectedWorkers)
            return true;
        Nap();
    }
    return Waiting(true) == expectedWriters && Waiting(false) == expectedWorkers;
}

// HOME while both workers are inside a dictionary, then the game is closed from there
bool CloseFromHome()
{
    if (!holdWorkers || !Waiting(true))
        return true;
    holdWorkers = false;
    suspended = true;
    u64 start = osGetTime();
    PortTexCacheGenerateSuspend();
    CHECK(osGetTime() - start < 1500);
    // Paused where they were, with nothing finished meanwhile
    CHECK(WaitUntilPaused(1, 2));
    homeSteps++;
    return false;
}

void TestCloseFromHome()
{
    MakeGame();
    holdWorkers = true;
    homeSteps = 0;
    CHECK(!Launch(CloseFromHome));
    CHECK(homeSteps == 1);
    CHECK(CachedEntries() == 0);
    CheckNextLaunchCompletes();
}

bool HomeAndBack()
{
    if (holdWorkers && Waiting(true)) {
        holdWorkers = false;
        suspended = true;
        PortTexCacheGenerateSuspend();
        CHECK(WaitUntilPaused(1, 2));
        suspended = false;
        PortTexCacheGenerateResume();
        homeSteps++;
    }
    return true;
}

void TestHomeAndBack()
{
    MakeGame();
    holdWorkers = true;
    homeSteps = 0;
    CHECK(Launch(HomeAndBack));
    CHECK(homeSteps == 1);
    CHECK(CachedEntries() == DICTIONARIES);
}

// A dictionary that cannot be read stays out until a later launch
void TestUnreadableDictionary()
{
    MakeGame();
    events.clear();
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
    const std::string lost = DictionaryPath(3);
    CHECK(remove(lost.c_str()) == 0);
    threadCount = 0;
    CHECK(PortTexCacheRun());
    CHECK(sleepAllowed);
    CHECK(HasEvent("texcache dictionary skipped", "models/d3.txd"));
    CHECK(CachedEntries() == DICTIONARIES - 1);
    WriteFile(lost, BuildTxd(16, 3));
    CheckNextLaunchCompletes();
}

const std::string ARCHIVE = GAME + "/models/gta3.img";
const uint32_t ARCHIVED = 4;

// An archive with one sector for its directory and one for each dictionary
Bytes BuildArchive()
{
    const char magic[] = "VER2";
    Bytes archive(magic, magic + 4);
    Put(&archive, ARCHIVED, 4);
    for (uint32_t i = 0; i < ARCHIVED; i++) {
        Put(&archive, 1 + i, 4);
        Put(&archive, 1, 4);
        char name[24] = "";
        snprintf(name, sizeof(name), "a%u.txd", (unsigned)i);
        archive.insert(archive.end(), name, name + sizeof(name));
    }
    for (uint32_t i = 0; i < ARCHIVED; i++) {
        archive.resize((1 + i) * TexCache::SECTOR_BYTES);
        const Bytes txd = BuildTxd(16, (uint8_t)(100 + i));
        archive.insert(archive.end(), txd.begin(), txd.end());
    }
    archive.resize((1 + ARCHIVED) * TexCache::SECTOR_BYTES);
    return archive;
}

// A launch that converts nothing, names the source on the screen and starts the game
void CheckNotice(const char *text)
{
    events.clear();
    threadCount = 0;
    const uint32_t entries = CachedEntries();
    const bool temporary = Exists(CACHE + ".tmp");
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
    CHECK(PortTexCacheRun());
    CHECK(sleepAllowed && threadCount == 0);
    CHECK(HasEvent("notice", (std::string("Texture Cache Notice\n") + text).c_str()));
    CHECK(HasEvent("texcache generate", "the cache stays as it is"));
    CHECK(CachedEntries() == entries && Exists(CACHE + ".tmp") == temporary);
}

// The copy of the archive to the card stopped early
void TestCutArchive()
{
    MakeGame();
    const Bytes whole = BuildArchive();
    const Bytes cut(whole.begin(), whole.begin() + 3 * TexCache::SECTOR_BYTES);
    WriteFile(ARCHIVE, cut);
    CheckNotice("models/gta3.img is incomplete. Copy it again.");
    CHECK(!Exists(CACHE));
    WriteFile(ARCHIVE, whole);
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED);
    WriteFile(ARCHIVE, cut);
    CheckNotice("models/gta3.img is incomplete. Copy it again.");
    WriteFile(ARCHIVE, whole);
    CHECK(Launch(NULL) && threadCount == 0);
}

// The archive is there without its directory, or not at all, at one launch
void TestLostArchive()
{
    MakeGame();
    const Bytes whole = BuildArchive();
    WriteFile(ARCHIVE, whole);
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED);
    WriteFile(ARCHIVE, Bytes(100, 'x'));
    CheckNotice("models/gta3.img is incomplete. Copy it again.");
    CHECK(remove(ARCHIVE.c_str()) == 0);
    WriteFile(GAME + "/models/extra.txd", BuildTxd(16, 200));
    CHECK(Launch(NULL));
    CHECK(HasEvent("texcache source absent", "models/gta3.img"));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED + 1);
    WriteFile(ARCHIVE, whole);
    CHECK(Launch(NULL) && threadCount == 0);
    CHECK(!HasEvent("texcache source absent", ""));
}

int faultsLeft;

bool FailSome(size_t)
{
    return self && !self->writes && __sync_sub_and_fetch(&faultsLeft, 1) >= 0;
}

bool FailLarge(size_t bytes)
{
    return self && bytes >= LARGE * LARGE * 4;
}

void TestShortMemory()
{
    // Too little beside the others: tried again alone in the same run
    MakeGame();
    faultsLeft = 2;
    workerMemoryFault = FailSome;
    CHECK(Launch(NULL));
    CHECK(!HasEvent("texcache dictionary skipped", ""));
    CHECK(CachedEntries() == DICTIONARIES);

    // Too large in any case: left out, and tried at the next launch
    MakeGame();
    workerMemoryFault = FailLarge;
    for (int launch = 0; launch < 2; launch++) {
        CHECK(Launch(NULL));
        CHECK(HasEvent("texcache dictionary skipped", "models/d8.txd"));
        CHECK(CachedEntries() == DICTIONARIES - 1);
    }
    workerMemoryFault = NULL;
    CheckNextLaunchCompletes();
}

// The file size limit fails a write, as a full card does
void TestFailedWrite()
{
    MakeGame();
    CHECK(Launch(NULL));
    struct stat whole;
    CHECK(stat(CACHE.c_str(), &whole) == 0);
    MakeGame();
    signal(SIGXFSZ, SIG_IGN);
    struct rlimit before, limit;
    getrlimit(RLIMIT_FSIZE, &before);
    limit = before;
    limit.rlim_cur = (rlim_t)whole.st_size - LARGE * LARGE / 2;
    CHECK(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    CHECK(Launch(NULL, false));
    CHECK(setrlimit(RLIMIT_FSIZE, &before) == 0);
    CHECK(HasEvent("texcache generate", "stopped: "));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.no_space_title")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.card_full_l1")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.card_full_l2")));
    CHECK(CachedEntries() > 0 && CachedEntries() < DICTIONARIES);
    CheckNextLaunchCompletes();
}

unsigned readFaultCountdown;

bool FailReadOnce(size_t)
{
    return readFaultCountdown && --readFaultCountdown == 0;
}

bool FailLargeRead(size_t bytes)
{
    return self && self->writes && bytes >= LARGE * LARGE / 2;
}

// Failing dictionaries stop bringing back the conversion screen after MAX_LAUNCH_RETRIES launches
void TestBoundedLaunchRetries()
{
    // Short memory on one dictionary across 3 launches -> given up on launch 4
    MakeGame();
    workerMemoryFault = FailLarge;
    for (uint32_t launch = 1; launch <= TexCache::MAX_LAUNCH_RETRIES; launch++) {
        CHECK(Launch(NULL));
        CHECK(drawCount > 0);
        CHECK(lastSubtitle == PortLocGet(launch == 1 ? "prog.tex.sub" : "prog.tex.sub_resume"));
        CHECK(launch == 1 || lastSubtitle.find("first launch only") == std::string::npos);
        CHECK(HasEvent("texcache dictionary skipped", "models/d8.txd"));
        if (launch == TexCache::MAX_LAUNCH_RETRIES)
            CHECK(HasEvent("texcache dictionary skipped", "given up"));
        CHECK(CachedEntries() == DICTIONARIES - 1);
    }
    // Launch 4 and 5: nothing pending, no conversion screen, no threads
    for (int extra = 0; extra < 2; extra++) {
        CHECK(Launch(NULL));
        CHECK(drawCount == 0 && threadCount == 0);
        CHECK(CachedEntries() == DICTIONARIES - 1);
    }
    workerMemoryFault = NULL;

    // Unreadable dictionary across 3 launches -> given up on launch 4
    MakeGame();
    texCacheReadFault = FailLargeRead;
    for (uint32_t launch = 1; launch <= TexCache::MAX_LAUNCH_RETRIES; launch++) {
        CHECK(Launch(NULL));
        CHECK(drawCount > 0);
        CHECK(lastSubtitle == PortLocGet(launch == 1 ? "prog.tex.sub" : "prog.tex.sub_resume"));
        CHECK(HasEvent("texcache dictionary skipped", "models/d8.txd"));
        CHECK(CachedEntries() == DICTIONARIES - 1);
    }
    CHECK(Launch(NULL));
    CHECK(drawCount == 0 && threadCount == 0);
    texCacheReadFault = NULL;

    // Clean resume after interruption also uses the resume subtitle
    MakeGame();
    holdWorkers = true;
    CHECK(!Launch(LeaveWithFinishedWork));
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub"));
    CHECK(Launch(NULL));
    CHECK(drawCount > 0 && lastSubtitle == PortLocGet("prog.tex.sub_resume"));
    CHECK(CachedEntries() == DICTIONARIES);
}

// A 0-byte, truncated, or corrupted cache header is replaced cleanly without a foreign notice
void TestCorruptCacheReplaced()
{
    MakeGame();
    mkdir((GAME + "/texcache").c_str(), 0755);

    // 0-byte file
    WriteFile(CACHE, Bytes());
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES);

    // Truncated header (64 bytes)
    Bytes partial(64, 0);
    WriteFile(CACHE, partial);
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES);

    // Corrupted header byte in an existing valid cache
    FILE *file = fopen(CACHE.c_str(), "rb");
    CHECK(file != NULL);
    Bytes bytes;
    for (int c; file && (c = fgetc(file)) != EOF;)
        bytes.push_back((uint8_t)c);
    if (file)
        fclose(file);
    CHECK(bytes.size() >= TexCache::HEADER_BYTES);
    bytes[20] ^= 0x55;
    WriteFile(CACHE, bytes);
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES);
}

// Failed plan, failed open/create, and full SD card each show an explicit PortLoc-localized notice
void TestFailureNotices()
{
    // Verify all notice and subtitle keys resolve cleanly across all 10 built-in languages
    static const char *const keys[] = {
        "prog.tex.sub",
        "prog.tex.sub_ps2",
        "prog.tex.sub_game",
        "prog.tex.sub_resume",
        "prog.tex.sub_resume_ps2",
        "prog.tex.sub_resume_game",
        "prog.tex.plan_fail_title",
        "prog.tex.plan_fail_l1",
        "prog.tex.plan_fail_l2",
        "prog.tex.open_fail_title",
        "prog.tex.open_fail_l1",
        "prog.tex.open_fail_l2",
        "prog.tex.no_space_title",
        "prog.tex.no_space_l1",
        "prog.tex.no_space_l2",
        "prog.tex.card_full_l1",
        "prog.tex.card_full_l2",
    };
    for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
        for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
            const char *val = PortLocGetForLanguage((PortLocLanguage)lang, keys[k]);
            CHECK(val != NULL && val[0] != '\0' && strcmp(val, keys[k]) != 0);
        }
    }

    // (a) Failed conversion plan (read fault during archive directory scan)
    MakeGame();
    WriteFile(ARCHIVE, BuildArchive());
    CHECK(Launch(NULL));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED);
    // Read 1 is IMG 8-byte header; read 2 is IMG directory (causes Plan() to return false)
    readFaultCountdown = 2;
    texCacheReadFault = FailReadOnce;
    CHECK(Launch(NULL, false));
    texCacheReadFault = NULL;
    CHECK(threadCount == 0 && drawCount == 0);
    CHECK(HasEvent("notice", PortLocGet("prog.tex.plan_fail_title")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.plan_fail_l1")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.plan_fail_l2")));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED);

    // (b1) Failed read-only cache open on existing cache (read fault on cache header)
    // Reads 1 & 2 scan gta3.img; read 3 reads textures.cache header
    readFaultCountdown = 3;
    texCacheReadFault = FailReadOnce;
    CHECK(Launch(NULL, false));
    texCacheReadFault = NULL;
    CHECK(threadCount == 0 && drawCount == 0);
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_title")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_l1")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_l2")));
    CHECK(CachedEntries() == DICTIONARIES + ARCHIVED);

    // (b2) Failed cache create (unwritable texcache directory)
    MakeGame();
    const std::string cacheDir = GAME + "/texcache";
    mkdir(cacheDir.c_str(), 0755);
    CHECK(chmod(cacheDir.c_str(), 0555) == 0);
    CHECK(Launch(NULL, false));
    CHECK(chmod(cacheDir.c_str(), 0755) == 0);
    CHECK(threadCount == 0 && drawCount == 0);
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_title")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_l1")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.open_fail_l2")));
    CHECK(!Exists(CACHE) && !Exists(CACHE + ".tmp"));

    // (c) Full SD card detected before CreateNew (0 free bytes)
    MakeGame();
    sdmcSpaceKnown = true;
    sdmcFreeBytes = 0;
    CHECK(Launch(NULL, false));
    sdmcSpaceKnown = false;
    CHECK(threadCount == 0 && drawCount == 0);
    CHECK(HasEvent("notice", PortLocGet("prog.tex.no_space_title")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.no_space_l1")));
    CHECK(HasEvent("notice", PortLocGet("prog.tex.no_space_l2")));
    CHECK(!Exists(CACHE) && !Exists(CACHE + ".tmp"));
}

// One dictionary with one square 4-bit or 8-bit palettised D3D9 texture
Bytes BuildPalettisedTxd(unsigned size, uint8_t seed, bool fourBit)
{
    Bytes texture, native, inner, info, txd;
    Put(&texture, 9, 4);
    Put(&texture, 0x1102, 4);
    texture.resize(texture.size() + 64);
    memcpy(&texture[8], "texture", 7);
    Put(&texture, 0x0600u | (fourBit ? 0x4000u : 0x2000u), 4);
    Put(&texture, 22u, 4);
    Put(&texture, size, 2);
    Put(&texture, size, 2);
    Put(&texture, (fourBit ? 4u : 8u) | (1u << 8) | (4u << 16), 4);
    unsigned paletteEntries = fourBit ? 32u : 256u;
    for (unsigned i = 0; i < paletteEntries; i++) {
        texture.push_back((uint8_t)(i * 11 + seed));
        texture.push_back((uint8_t)(i * 5 + seed));
        texture.push_back((uint8_t)(i * 3 + seed));
        texture.push_back(255u);
    }
    unsigned levelBytes = fourBit ? (size * size / 2u) : (size * size);
    Put(&texture, levelBytes, 4);
    for (unsigned i = 0; i < levelBytes; i++)
        texture.push_back((uint8_t)(fourBit ? ((i + seed) & 0x0Fu) | (((i + seed + 3u) & 0x0Fu) << 4)
                                            : ((i + seed) & 0xFFu)));
    PutChunk(&native, TexCache::RW_STRUCT, texture);
    PutChunk(&native, TexCache::RW_EXTENSION, Bytes());
    Put(&info, 1, 2);
    Put(&info, 2, 2);
    PutChunk(&inner, TexCache::RW_STRUCT, info);
    PutChunk(&inner, TexCache::RW_TEXTURENATIVE, native);
    PutChunk(&inner, TexCache::RW_EXTENSION, Bytes());
    PutChunk(&txd, TexCache::RW_TEXDICTIONARY, inner);
    return txd;
}

// One dictionary with one square 32-bit uncompressed D3D9 texture
Bytes BuildRaw32Txd(unsigned size, uint8_t seed)
{
    Bytes texture, native, inner, info, txd;
    Put(&texture, 9, 4);
    Put(&texture, 0x1102, 4);
    texture.resize(texture.size() + 64);
    memcpy(&texture[8], "texture", 7);
    Put(&texture, 0x0600u, 4);
    Put(&texture, 22u, 4);
    Put(&texture, size, 2);
    Put(&texture, size, 2);
    Put(&texture, 32u | (1u << 8) | (4u << 16), 4);
    unsigned levelBytes = size * size * 4u;
    Put(&texture, levelBytes, 4);
    for (unsigned i = 0; i < levelBytes; i++)
        texture.push_back((uint8_t)(i * 13 + seed));
    PutChunk(&native, TexCache::RW_STRUCT, texture);
    PutChunk(&native, TexCache::RW_EXTENSION, Bytes());
    Put(&info, 1, 2);
    Put(&info, 2, 2);
    PutChunk(&inner, TexCache::RW_STRUCT, info);
    PutChunk(&inner, TexCache::RW_TEXTURENATIVE, native);
    PutChunk(&inner, TexCache::RW_EXTENSION, Bytes());
    PutChunk(&txd, TexCache::RW_TEXDICTIONARY, inner);
    return txd;
}

Bytes BuildArchiveFromTxds(const std::vector<Bytes> &txds)
{
    const char magic[] = "VER2";
    Bytes archive(magic, magic + 4);
    Put(&archive, (uint32_t)txds.size(), 4);
    uint32_t dirSectors = (uint32_t)((8u + txds.size() * 32u + TexCache::SECTOR_BYTES - 1u) / TexCache::SECTOR_BYTES);
    uint32_t sector = dirSectors;
    std::vector<uint32_t> sectors;
    for (size_t i = 0; i < txds.size(); i++) {
        uint32_t entrySectors = (uint32_t)((txds[i].size() + TexCache::SECTOR_BYTES - 1u) / TexCache::SECTOR_BYTES);
        if (!entrySectors)
            entrySectors = 1;
        Put(&archive, sector, 4);
        Put(&archive, entrySectors, 4);
        char name[24] = "";
        snprintf(name, sizeof(name), "a%u.txd", (unsigned)i);
        archive.insert(archive.end(), name, name + sizeof(name));
        sectors.push_back(sector);
        sector += entrySectors;
    }
    for (size_t i = 0; i < txds.size(); i++) {
        archive.resize((size_t)sectors[i] * TexCache::SECTOR_BYTES);
        archive.insert(archive.end(), txds[i].begin(), txds[i].end());
    }
    archive.resize((size_t)sector * TexCache::SECTOR_BYTES);
    return archive;
}

void MakeEmptyGame()
{
    CHECK(system("rm -rf sdmc:") == 0);
    const char *const folders[] = {"", "/3ds", GTASA_3DS_ROOT, GTASA_3DS_ROOT "/models", GTASA_3DS_ROOT "/user"};
    for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++)
        mkdir((std::string("sdmc:") + folders[i]).c_str(), 0755);
}

// Subtitle names the detected data set (PC, PS2, or neutral fallback) across languages
void TestDataSetSubtitles()
{
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_PC, false), "prog.tex.sub") == 0);
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_PC, true), "prog.tex.sub_resume") == 0);
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_PS2, false), "prog.tex.sub_ps2") == 0);
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_PS2, true), "prog.tex.sub_resume_ps2") == 0);
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_UNKNOWN, false), "prog.tex.sub_game") == 0);
    CHECK(strcmp(PortTexCacheSubtitleKey(PORT_TEXCACHE_DATASET_UNKNOWN, true), "prog.tex.sub_resume_game") == 0);

    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub"),
                 "Converting PC textures for 3DS (first launch only).") == 0);
    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub_ps2"),
                 "Converting PS2 textures for 3DS (first launch only).") == 0);
    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub_game"),
                 "Converting game textures for 3DS (first launch only).") == 0);
    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub_resume"),
                 "Resuming PC texture conversion for 3DS.") == 0);
    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub_resume_ps2"),
                 "Resuming PS2 texture conversion for 3DS.") == 0);
    CHECK(strcmp(PortLocGetForLanguage(PORT_LOC_EN, "prog.tex.sub_resume_game"),
                 "Resuming game texture conversion for 3DS.") == 0);

    for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
        PortLocLanguage l = (PortLocLanguage)lang;
        const char *pc = PortLocGetForLanguage(l, "prog.tex.sub");
        const char *ps2 = PortLocGetForLanguage(l, "prog.tex.sub_ps2");
        const char *game = PortLocGetForLanguage(l, "prog.tex.sub_game");
        const char *pcRes = PortLocGetForLanguage(l, "prog.tex.sub_resume");
        const char *ps2Res = PortLocGetForLanguage(l, "prog.tex.sub_resume_ps2");
        const char *gameRes = PortLocGetForLanguage(l, "prog.tex.sub_resume_game");
        CHECK(strcmp(pc, ps2) != 0 && strcmp(pc, game) != 0 && strcmp(ps2, game) != 0);
        CHECK(strcmp(pcRes, ps2Res) != 0 && strcmp(pcRes, gameRes) != 0 && strcmp(ps2Res, gameRes) != 0);
        CHECK(strstr(ps2, "PS2") != NULL && strstr(ps2Res, "PS2") != NULL);
    }

    // PC DXT archive: initial launch, complete-cache plan, and resume all detect PC
    MakeEmptyGame();
    WriteFile(ARCHIVE, BuildArchive());
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PC);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub"));
    CHECK(HasEvent("texcache generate", "dataset=pc"));
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PC);
    WriteFile(GAME + "/models/extra.txd", BuildTxd(16, 42));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PC);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_resume"));

    // PS2 palettised archive beside PC loose TXDs: world archive decides PS2 on initial, complete-cache plan, and resume
    MakeEmptyGame();
    std::vector<Bytes> ps2Txds;
    ps2Txds.push_back(BuildPalettisedTxd(16, 1, true));
    ps2Txds.push_back(BuildPalettisedTxd(16, 2, false));
    ps2Txds.push_back(BuildPalettisedTxd(16, 3, true));
    ps2Txds.push_back(BuildPalettisedTxd(16, 4, false));
    WriteFile(ARCHIVE, BuildArchiveFromTxds(ps2Txds));
    for (uint32_t i = 0; i < 4; i++)
        WriteFile(DictionaryPath(i), BuildTxd(16, (uint8_t)(20 + i)));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_ps2"));
    CHECK(HasEvent("texcache generate", "dataset=ps2"));
    CHECK(CachedEntries() == 8);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    WriteFile(GAME + "/models/extra.txd", BuildTxd(16, 99));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_resume_ps2"));
    CHECK(CachedEntries() == 9);

    // Loose PS2 palettised TXDs with non-English active language and complete-cache plan detection
    MakeEmptyGame();
    WriteFile(DictionaryPath(0), BuildPalettisedTxd(16, 7, true));
    WriteFile(DictionaryPath(1), BuildPalettisedTxd(16, 8, false));
    PortLocSetPreference(PORT_LOC_PREF_FR);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    CHECK(PortTexCacheRun());
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    CHECK(lastSubtitle == PortLocGetForLanguage(PORT_LOC_FR, "prog.tex.sub_ps2"));
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    PortLocSetPreference(PORT_LOC_PREF_AUTO);

    // Uncompressed 32-bit textures only: neutral fallback on initial and resume
    MakeEmptyGame();
    WriteFile(DictionaryPath(0), BuildRaw32Txd(16, 1));
    WriteFile(DictionaryPath(1), BuildRaw32Txd(16, 2));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_game"));
    CHECK(HasEvent("texcache generate", "dataset=unknown"));
    WriteFile(DictionaryPath(2), BuildRaw32Txd(16, 3));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_resume_game"));

    // Ambiguous equal mix of DXT and palettised textures in archive: neutral fallback
    MakeEmptyGame();
    std::vector<Bytes> mixedTxds;
    mixedTxds.push_back(BuildTxd(16, 1));
    mixedTxds.push_back(BuildPalettisedTxd(16, 2, true));
    mixedTxds.push_back(BuildTxd(16, 3));
    mixedTxds.push_back(BuildPalettisedTxd(16, 4, false));
    WriteFile(ARCHIVE, BuildArchiveFromTxds(mixedTxds));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
    CHECK(lastSubtitle == PortLocGet("prog.tex.sub_game"));

    // TARGET_FOREIGN cache preserves detected PS2 dataset across both usable and notice paths.
    MakeEmptyGame();
    WriteFile(ARCHIVE, BuildArchiveFromTxds(ps2Txds));
    CHECK(Launch(NULL));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    {
        FILE *file = fopen(CACHE.c_str(), "rb");
        CHECK(file != NULL);
        Bytes cacheBytes;
        for (int c; file && (c = fgetc(file)) != EOF;)
            cacheBytes.push_back((uint8_t)c);
        if (file)
            fclose(file);
        TexCache::PackHeader hdr;
        CHECK(TexCache::ReadHeader(&cacheBytes[0], cacheBytes.size(), &hdr) == TexCache::OK);
        hdr.generator = TexCache::GENERATOR_HOST;
        TexCache::WriteHeader(hdr, &cacheBytes[0]);
        WriteFile(CACHE, cacheBytes);

        // Usable foreign cache with one missing loose TXD returns DONE silently while keeping PS2 detected.
        WriteFile(GAME + "/models/extra.txd", BuildPalettisedTxd(16, 55, true));
        CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
        CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);

        // Unusable foreign cache (truncated below slot table) requests UI notice while keeping PS2 detected.
        Bytes brokenForeign(cacheBytes.begin(), cacheBytes.begin() + TexCache::HEADER_BYTES);
        WriteFile(CACHE, brokenForeign);
        events.clear();
        CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
        CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
        CHECK(PortTexCacheRun());
        CHECK(HasEvent("notice", PortLocGet("prog.tex.notice_title")));
    }

    // texcache-off skips cache creation yet probes gta3.img when !PortDataIsPs2() so PS2 VFX stays active.
    MakeEmptyGame();
    WriteFile(ARCHIVE, BuildArchiveFromTxds(ps2Txds));
    testTexCacheOff = true;
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);

    WriteFile(ARCHIVE, BuildArchive());
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PC);

    // Absent, truncated, bad-magic, overflowing-count, and corrupt/non-TXD archives fall back to UNKNOWN.
    CHECK(unlink(ARCHIVE.c_str()) == 0);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);

    WriteFile(ARCHIVE, Bytes(7, 'V'));
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);

    Bytes badMagic(8, 0);
    memcpy(&badMagic[0], "NOPE", 4);
    badMagic[4] = 1;
    WriteFile(ARCHIVE, badMagic);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);

    Bytes overflowCount(8, 0);
    memcpy(&overflowCount[0], "VER2", 4);
    overflowCount[4] = 100;
    WriteFile(ARCHIVE, overflowCount);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);

    Bytes corruptImg(TexCache::SECTOR_BYTES * 2, 0xFF);
    memset(&corruptImg[0], 0, TexCache::SECTOR_BYTES);
    memcpy(&corruptImg[0], "VER2", 4);
    corruptImg[4] = 2;
    // Entry 0: non-TXD (.dff) entry
    corruptImg[8] = 1;
    corruptImg[12] = 1;
    memcpy(&corruptImg[16], "car.dff", 7);
    // Entry 1: TXD entry pointing to 0xFF garbage
    corruptImg[40] = 1;
    corruptImg[44] = 1;
    memcpy(&corruptImg[48], "bad.txd", 7);
    WriteFile(ARCHIVE, corruptImg);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(!Exists(CACHE));
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
#ifndef GTASA_3DS_SEPARATE_ROOT
    PortDataSetActive(true);
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_DONE);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
    PortDataSetActive(false);
#endif
    testTexCacheOff = false;

    // ERR_INCOMPLETE archive still reports PS2 dataset and leaves cache untouched.
    MakeEmptyGame();
    const Bytes ps2Archive = BuildArchiveFromTxds(ps2Txds);
    const Bytes cutPs2(ps2Archive.begin(), ps2Archive.begin() + 3 * TexCache::SECTOR_BYTES);
    WriteFile(ARCHIVE, cutPs2);
    events.clear();
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_PS2);
    CHECK(PortTexCacheRun());
    CHECK(HasEvent("notice", "models/gta3.img is incomplete. Copy it again."));
    CHECK(!Exists(CACHE));

    // Failed Plan() resets detectedDataSet to UNKNOWN rather than retaining a stale PS2 result.
    WriteFile(ARCHIVE, ps2Archive);
    readFaultCountdown = 2;
    texCacheReadFault = FailReadOnce;
    events.clear();
    CHECK(PortTexCachePlan() == PORT_TEXCACHE_NEEDS_UI);
    texCacheReadFault = NULL;
    CHECK(PortTexCacheDetectedDataSet() == PORT_TEXCACHE_DATASET_UNKNOWN);
    CHECK(PortTexCacheRun());
    CHECK(HasEvent("notice", PortLocGet("prog.tex.plan_fail_title")));
}

}  // namespace

int main(int argc, char **argv)
{
    const char *workDir = argc > 1 ? argv[1] : "texcache-generate-work";
    mkdir(workDir, 0755);
    CHECK(chdir(workDir) == 0);
    texCacheMemoryFault = MemoryFault;
    TestCloseStoresFinishedWork();
    TestCloseFromHome();
    TestHomeAndBack();
    TestUnreadableDictionary();
    TestCutArchive();
    TestLostArchive();
    TestShortMemory();
    TestFailedWrite();
    TestBoundedLaunchRetries();
    TestCorruptCacheReplaced();
    TestFailureNotices();
    TestDataSetSubtitles();
#ifdef GTASA_3DS_SEPARATE_ROOT
    CHECK(!Exists("sdmc:/3ds/gtasa"));
#endif
    if (failures)
        printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
