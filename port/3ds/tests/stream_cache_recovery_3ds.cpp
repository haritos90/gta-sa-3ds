// End-to-end host test for main archive sizing and unreadable geometry cache sector recovery.
// Exercises extracted CStreaming routines against the real 3DS CD stream and geometry cache.
#include "Animation/AnimManager.h"
#include "Animation/CutsceneMgr.h"
#include "Buildings/IplStore.h"
#include "Clothes/clothes.h"
#include "Collision/ColStore.h"
#include "Control/pathfind.h"
#include "Control/record.h"
#include "Control/script.h"
#include "Core/FileLoader.h"
#include "Core/FileMgr.h"
#include "Core/ModelIds.h"
#include "Core/Pad.h"
#include "Core/Timer.h"
#include "FrontEnd/loadingscreen.h"
#include "IOP/cdstream/CdStream.h"
#include "ModelInfo/AtomicModelInfo.h"
#include "ModelInfo/ModelInfo.h"
#include "Peds/population.h"
#include "Renderer/Streaming.h"
#include "RwStuff/TxdStore.h"

#include "3ds.h"
#include "diagnostics_3ds.h"
#include "geocache.h"
#include "geocache_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"
#include "stream_counters_3ds.h"
#include "stream_purge_3ds.h"
#include "stream_shortage_3ds.h"
#include "stream_tuning_3ds.h"
#include "texcache.h"
#include "texcache_faults.h"
#include "threads_3ds.h"

#include <pthread.h>
#include <rpuvanim.h>
#include <rtdict.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <vector>

#undef fopen
#undef mkdir
#undef chdir
#undef getcwd

extern "C" {
void PortCdStreamSuspend();
void PortCdStreamResume();
}
int PortCdStreamOpenCount();
bool PortCdStreamIsOpen(int slot);
const char *PortTexCachePath();
void PortTexCacheOpen();
void PortTexCacheDirectoriesLoaded();
void PortTexCacheFindWorldDictionaries();
size_t PortTexCachePoolDemand(int txd, int image, const void *data, unsigned int bytes);
RwStream *PortTexCacheOpenArchive(const char *archive, unsigned int posn);
bool PortTexCacheDictionaryWhole(int txd, const void *data, unsigned int bytes);

struct Thread_tag {
    pthread_t pthread;
    ThreadFunc entry;
    void *argument;
    int index;
    volatile bool finished;
    volatile bool ended;
    volatile Handle handle;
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

struct FatalErrorThrown {
    std::string message;
};

pthread_mutex_t registryLock = PTHREAD_MUTEX_INITIALIZER;
std::vector<Thread_tag *> threadRegistry;
__thread Thread_tag *currentThread;
const Result WAIT_TIMED_OUT = 0x09401BFE;
const Result INVALID_HANDLE = (Result)0xD8E007F7;

unsigned long long NowNs()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (unsigned long long)now.tv_sec * 1000000000ull + (unsigned long long)now.tv_nsec;
}

void *ThreadStart(void *argument)
{
    Thread_tag *thread = static_cast<Thread_tag *>(argument);
    currentThread = thread;
    thread->entry(thread->argument);
    threadExit(0);
    return NULL;
}

Thread_tag *LookupThread(Handle handle)
{
    pthread_mutex_lock(&registryLock);
    Thread_tag *thread = handle >= 1 && handle <= threadRegistry.size() ? threadRegistry[handle - 1] : NULL;
    pthread_mutex_unlock(&registryLock);
    return thread;
}

std::string resolveRoot;
int fatalErrorCount;
std::string lastFatalMessage;

const int SHARED_TXD = 0;
const int FIRST_MODEL = 700;
const int TEST_MODELS = 2;
const uint32_t SECTOR = CDSTREAM_SECTOR_SIZE;
const uint32_t MODEL_SECTORS = 2;
const uint32_t MODEL_START_SECTOR[TEST_MODELS] = {4u, 8u};

int archiveLoadCount[NUM_RESOURCE_IDS];
int cachedBuildCalls[NUM_RESOURCE_IDS];
int cachedBuildDamaged[NUM_RESOURCE_IDS];
int cachedBuildOk[NUM_RESOURCE_IDS];
const uint8_t *lastStreamData;
uint32_t lastStreamLength;

std::vector<uint8_t> gta3Directory;
uint8_t streamBuffer0[64 * CDSTREAM_SECTOR_SIZE];
uint8_t streamBuffer1[64 * CDSTREAM_SECTOR_SIZE];

unsigned readFaultCalls;
bool readFaultEnabled;

bool FailCacheReads(size_t)
{
    if (!readFaultEnabled)
        return false;
    readFaultCalls++;
    return true;
}

uint8_t ArchiveByte(int m, uint32_t i)
{
    return (uint8_t)(0x30u + (uint32_t)m * 29u + i * 11u + i / 199u);
}

void WriteFilledFile(const std::string &path, int seed, uint32_t sectors)
{
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file != NULL);
    if (!file)
        return;
    std::vector<uint8_t> buf(sectors * SECTOR);
    for (size_t i = 0; i < buf.size(); i++)
        buf[i] = (uint8_t)((seed * 31u + (unsigned)i * 7u) % 251u);
    CHECK(fwrite(&buf[0], 1, buf.size(), file) == buf.size());
    fclose(file);
}

void WriteGta3Archive(const std::string &path, uint32_t totalSectors)
{
    gta3Directory.assign(8 + TEST_MODELS * 32, 0);
    memcpy(&gta3Directory[0], "VER2", 4);
    TexCache::Write32(&gta3Directory[4], TEST_MODELS);
    for (int m = 0; m < TEST_MODELS; m++) {
        uint8_t *entry = &gta3Directory[8 + m * 32];
        TexCache::Write32(entry, MODEL_START_SECTOR[m]);
        TexCache::Write16(entry + 4, (uint16_t)MODEL_SECTORS);
        snprintf((char *)entry + 8, 24, "house_%d.dff", m);
    }

    std::vector<uint8_t> image(totalSectors * SECTOR, 0);
    memcpy(&image[0], &gta3Directory[0], gta3Directory.size());
    for (int m = 0; m < TEST_MODELS; m++) {
        uint32_t base = MODEL_START_SECTOR[m] * SECTOR;
        for (uint32_t i = 0; i < MODEL_SECTORS * SECTOR; i++)
            image[base + i] = ArchiveByte(m, i);
    }
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file != NULL);
    if (!file)
        return;
    CHECK(fwrite(&image[0], 1, image.size(), file) == image.size());
    fclose(file);
}

bool BuildValidGeoEntry(int m, TexCache::Buffer *outBuf)
{
    GeoCache::EntryInfo info;
    memset(&info, 0, sizeof(info));
    info.flags = GeoCache::ENTRY_NORMALS;
    info.geometryFlags = 0;
    info.pipeline = 0;
    info.vertexCount = 3;
    info.vertexStride = GeoCache::VERTEX_STRIDE;
    info.indexCount = 3;
    info.sphere[0] = (float)m;
    info.sphere[3] = 5.0f;

    GeoCache::Group group;
    memset(&group, 0, sizeof(group));
    group.firstIndex = 0;
    group.indexCount = 3;
    group.primitive = GeoCache::PRIMITIVE_TRIANGLES;
    group.color[0] = 255;
    group.color[1] = 255;
    group.color[2] = 255;
    group.color[3] = 255;
    group.diffuse = 1.0f;
    snprintf(group.texture, sizeof(group.texture), "tex_%d", m);

    std::vector<uint8_t> vertices(info.vertexCount * info.vertexStride, (uint8_t)(0x41 + m));
    uint16_t indices[3] = {0, 1, 2};
    return GeoCache::BuildEntry(info, &group, 1, NULL, 0, 0, &vertices[0], indices, outBuf) == GeoCache::REASON_OK;
}

TexCache::PackSlot ReadCacheSlot(int m)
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

}  // namespace

extern "C" {

Thread threadCreate(ThreadFunc entry, void *argument, size_t, int, int, bool)
{
    Thread_tag *thread = new Thread_tag();
    thread->entry = entry;
    thread->argument = argument;
    thread->finished = false;
    thread->ended = false;
    pthread_mutex_lock(&registryLock);
    threadRegistry.push_back(thread);
    thread->index = (int)threadRegistry.size();
    pthread_mutex_unlock(&registryLock);
    if (pthread_create(&thread->pthread, NULL, ThreadStart, thread) != 0)
        return NULL;
    pthread_detach(thread->pthread);
    thread->handle = (Handle)thread->index;
    return thread;
}

Thread threadGetCurrent() { return currentThread; }
s32 svcGetProcessorID() { return 0; }
void LightEvent_Init(LightEvent *event, ResetType) { event->signaled = 0; }
void LightEvent_Signal(LightEvent *event) { event->signaled = 1; }
int LightEvent_WaitTimeout(LightEvent *event, s64) { return event->signaled ? 0 : 1; }

void threadExit(int)
{
    Thread_tag *thread = currentThread;
    thread->finished = true;
    __sync_synchronize();
    thread->ended = true;
    pthread_exit(NULL);
}

void threadFree(Thread) {}

Handle threadGetHandle(Thread thread)
{
    return (!thread || thread->finished) ? ~(Handle)0 : thread->handle;
}

Result svcWaitSynchronization(Handle handle, s64 nanoseconds)
{
    Thread_tag *thread = LookupThread(handle);
    if (!thread)
        return INVALID_HANDLE;
    unsigned long long start = NowNs();
    while (!thread->ended) {
        if (nanoseconds >= 0 && NowNs() - start >= (unsigned long long)nanoseconds)
            return WAIT_TIMED_OUT;
        usleep(50);
    }
    return 0;
}

Result threadJoin(Thread thread, u64 timeout_ns)
{
    if (!thread || thread->finished)
        return 0;
    return svcWaitSynchronization(thread->handle, (s64)timeout_ns);
}

void svcSleepThread(int64_t nanoseconds) { usleep((useconds_t)(nanoseconds / 1000)); }
u64 svcGetSystemTick() { return NowNs() / 1000 * (SYSCLOCK_ARM11 / 1000000); }
void LightLock_Init(LightLock *lock) { __sync_lock_release(lock); }
void LightLock_Lock(LightLock *lock)
{
    while (__sync_lock_test_and_set(lock, 1))
        sched_yield();
}
void LightLock_Unlock(LightLock *lock) { __sync_lock_release(lock); }
void CondVar_Init(CondVar *cv) { *cv = 0; }

int CondVar_WaitTimeout(CondVar *cv, LightLock *lock, s64 timeout_ns)
{
    int seen = __sync_fetch_and_add(cv, 0);
    __sync_lock_release(lock);
    unsigned long long start = NowNs();
    int timedOut = 0;
    while (__sync_fetch_and_add(cv, 0) == seen) {
        if (timeout_ns >= 0 && NowNs() - start >= (unsigned long long)timeout_ns) {
            timedOut = 1;
            break;
        }
        usleep(50);
    }
    LightLock_Lock(lock);
    return timedOut;
}

void CondVar_Wait(CondVar *cv, LightLock *lock) { CondVar_WaitTimeout(cv, lock, -1); }
void CondVar_WakeUp(CondVar *cv, s32) { __sync_fetch_and_add(cv, 1); }
void CondVar_Broadcast(CondVar *cv) { __sync_fetch_and_add(cv, 1); }
Result APT_CheckNew3DS(bool *out)
{
    *out = true;
    return 0;
}
int PortMemoryWorkerStackAlloc(size_t) { return 1; }
void PortMemoryWorkerStackFree(size_t) {}
void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *, size_t) {}
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *) {}
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *) { return 0; }
u32 linearSpaceFree() { return 64u * 1024u * 1024u; }

}  // extern "C"

bool PortTestCore0Requested() { return false; }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
bool PortPersistReplace(const char *, const char *, bool) { return false; }

std::string ResolvePath(const char *path)
{
    if (resolveRoot.empty() || !path || path[0] == '/')
        return path ? path : "";
    std::string normalized(path);
    for (size_t i = 0; i < normalized.size(); i++)
        if (normalized[i] == '\\')
            normalized[i] = '/';
    return resolveRoot + "/" + normalized;
}

void psFatalErrorMessage(const char *message)
{
    fatalErrorCount++;
    lastFatalMessage = message ? message : "";
    FatalErrorThrown err;
    err.message = lastFatalMessage;
    throw err;
}

// Shared state and helper stubs required by the extracted CStreaming functions.
#define STREAMING_LARGE_FILE_SECTORS 200
#define STREAMING_MAX_LOAD_FAILURES 5
#define STREAMING_GIVEN_UP 0xff
#define STREAMING_MAX_READ_ATTEMPTS 8

enum ConvertPath {
    CONVERT_PATH_LOAD,
    CONVERT_PATH_LOAD_PARTS,
    CONVERT_PATH_LOAD_START,
    CONVERT_PATH_LOAD_FINISH,
    CONVERT_PATH_TXD,
    CONVERT_PATH_TXD_PARTS,
    CONVERT_PATH_ANIM,
    CONVERT_PATH_PARENT,
    CONVERT_PATH_UNUSED,
    CONVERT_PATH_ROOM,
};

static int32 gGta3ImageIndex;
static int32 gGtaIntImageIndex;
static PortStreamPurgeState gPurgeState;
static PortStreamShortage gShortage;
static uint8 gLoadFailures[NUM_RESOURCE_IDS];
static uint8 gDictionaryStateOf[RESOURCE_ID_TXD];
static uint32 gTxdLoadedFrame[TXDSTORE_SIZE];
static uint32 gReadSerialOf[NUM_STREAMING_CHANNELS];
static uint32 gReadSerial;
static uint8 gConvertStates;
static int gConvertPath;
static uint32 gConvertDeadlineUs;
static uint32 gConvertCount;
static int32 gPartsIndex = -1;
static int32 gPartsChannel = -1;
static int32 gPartsSlot = -1;
static int gRequestHintOf[NUM_RESOURCE_IDS];
static bool gHintOrder;
static bool gPerFrameRead;
static bool gbForceLayerRead;
static float gPlayerHorizSpeedMps;
static bool gLastRingScanValid;
static RwStream gStreamingStream;

static int32 HintKey(int32) { return 0; }
static uint8 DictionaryStateOf(int32, int32) { return 0; }
static bool ChargesStreamingCounter(int32) { return true; }
static bool HasLoadingDependency(int32) { return false; }
static bool LeaveTexCacheEntry(int32, unsigned int *) { return false; }
static bool IsPendingStatus(int32 status) { return status != STRINFO_NOTLOADED && status != STRINFO_LOADED; }
static bool ConvertBudgetSpent() { return false; }
static int StreamKind(int32) { return PORT_STREAM_MAP; }
static unsigned int TakeRequestAge(int32) { return 0; }
static void ReportConvertFailed(int32, int32) {}
static void MakeTexturePoolSpaceFor(size_t) {}
static void MakeLinearSpaceFor(size_t, size_t) {}
static void PruneDeferredRequests(CStreamingInfo *, CStreamingInfo *) {}

struct PortTxdBufferScope {
    PortTxdBufferScope(const void *, int32) {}
};
struct PortScopedRgba8Txd {
    explicit PortScopedRgba8Txd(bool) {}
};

#include "streaming_source.inc"
#include "fileloader_source.inc"

CStreamingInfo *CStreamingInfo::ms_pArrayBase;
CStreamingInfo CStreaming::ms_aInfoForModel[NUM_RESOURCE_IDS];
int32 CStreaming::ms_numModelsRequested;
int32 CStreaming::ms_memoryUsed;
char *CStreaming::ms_pStreamingBuffer[NUM_STREAMING_CHANNELS];
int32 CStreaming::ms_streamingBufferSize;
CStreamingInfo *CStreaming::ms_pStartLoadedList;
CStreamingInfo *CStreaming::ms_pEndLoadedList;
CStreamingInfo *CStreaming::ms_pStartRequestedList;
CStreamingInfo *CStreaming::ms_pEndRequestedList;
int32 CStreaming::ms_numPriorityRequests;
CStreaming::StreamChannel CStreaming::ms_channel[NUM_STREAMING_CHANNELS];
bool CStreaming::ms_bLoadingBigModel;
CStreamingFile CStreaming::ms_files[NUM_STREAMING_FILES];
uint32 CStreaming::ms_imageOffsets[NUM_STREAMING_IMAGES];
uint32 CStreaming::ms_imageSize;
uint32 CStreaming::ms_lastImageRead;
int32 CStreaming::ms_channelError = -1;
int32 CStreaming::desiredNumVehiclesLoaded = 22;
CLoadedCarGroup CStreaming::ms_vehiclesLoaded;

int32 CFileMgr::ms_dualLayer;
uint32 CFileMgr::ms_layerStart;

void CStreaming::LoadCdDirectory(const char *pDirName, int32 imgIndex)
{
    if (!pDirName || imgIndex != gGta3ImageIndex || gta3Directory.empty())
        return;
    PortGeoCacheRegisterArchive(pDirName, imgIndex, &gta3Directory[0], (uint32_t)gta3Directory.size());
    for (int m = 0; m < TEST_MODELS; m++) {
        int modelIndex = FIRST_MODEL + m;
        ms_aInfoForModel[modelIndex].SetCdImage(imgIndex);
        ms_aInfoForModel[modelIndex].SetCdPosnAndSize(MODEL_START_SECTOR[m], MODEL_SECTORS);
        ms_aInfoForModel[modelIndex].SetNextModelOnCd(-1);
        char name[24];
        snprintf(name, sizeof(name), "house_%d.dff", m);
        PortGeoCacheRegisterModel(modelIndex, imgIndex, (uint32_t)m, name, MODEL_START_SECTOR[m], MODEL_SECTORS);
    }
}

void CStreaming::RequestModel(int32 index, int32 flags)
{
    CStreamingInfo &info = ms_aInfoForModel[index];
    if (gLoadFailures[index] == STREAMING_GIVEN_UP || info.GetStatus() != STRINFO_NOTLOADED)
        return;
    info.ClearFlags();
    info.SetFlag(flags);
    info.AddToList(ms_pStartRequestedList);
    info.SetStatus(STRINFO_LOADREQUESTED);
    ms_numModelsRequested++;
    if (flags & STRFLAG_PRIORITY_LOAD)
        ms_numPriorityRequests++;
}

void CStreaming::RemoveModel(int32 index)
{
    CStreamingInfo &info = ms_aInfoForModel[index];
    if (info.InList()) {
        if (info.GetStatus() == STRINFO_LOADREQUESTED) {
            ms_numModelsRequested--;
            if (info.IsFlagSet(STRFLAG_PRIORITY_LOAD)) {
                info.ClearFlag(STRFLAG_PRIORITY_LOAD);
                ms_numPriorityRequests--;
            }
        }
        info.RemoveFromList();
    } else if (info.GetStatus() == STRINFO_LOADING) {
        for (int32 i = 0; i < NUM_STREAMING_CHANNEL_MODELS; i++) {
            if (ms_channel[0].currentLoading[i] == index)
                ms_channel[0].currentLoading[i] = -1;
            if (ms_channel[1].currentLoading[i] == index)
                ms_channel[1].currentLoading[i] = -1;
        }
    }
    if (index < RESOURCE_ID_TXD)
        PortGeoCacheNoteRemoved(index);
    info.SetStatus(STRINFO_NOTLOADED);
}

void CStreaming::GiveUpOnModel(int32 index, const char *) { gLoadFailures[index] = STREAMING_GIVEN_UP; }
void CStreaming::ClearLoadFailures(int32 index) { gLoadFailures[index] = 0; }
void CStreaming::CountPendingModel(int32, bool) {}
bool CStreaming::IsTxdUsedByRequestedModels(int32) { return true; }
bool CStreaming::AreAnimsUsedByRequestedModels(int32) { return true; }
bool CStreaming::EvictUnusedFileForRescue(void *) { return false; }
bool CStreaming::AddToLoadedVehiclesList(int32) { return true; }
bool CStreaming::FinishLoadingLargeFile(char *, int32) { return true; }
bool CStreaming::ContinueTxdParts(int32, int32) { return true; }
bool CStreaming::RemoveLoadedVehicle(bool) { return false; }
void CStreaming::MakeSpaceFor(int32) {}
uint32 CStreaming::LargestEntryInImage(const char *) { return 0; }
void CStreaming::FitStreamingBuffer(const char *) {}

bool CFileLoader::LoadAtomicFile(RwStream *, uint32 index)
{
    archiveLoadCount[index]++;
    int m = (int)index - FIRST_MODEL;
    if (m >= 0 && m < TEST_MODELS) {
        CHECK(lastStreamData != NULL && lastStreamLength == MODEL_SECTORS * SECTOR);
        for (uint32_t i = 0; lastStreamData && i < lastStreamLength; i++) {
            if (lastStreamData[i] != ArchiveByte(m, i)) {
                CHECK(lastStreamData[i] == ArchiveByte(m, i));
                return false;
            }
        }
    }
    return true;
}
bool CFileLoader::LoadClumpFile(RwStream *, uint32) { return true; }

CPool<TxdDef, TxdDef> *CTxdStore::ms_pTxdPool;
bool CTxdStore::LoadTxd(int32, RwStream *) { return true; }
bool CTxdStore::StartLoadTxd(int32, RwStream *) { return false; }
bool CTxdStore::StartLoadTxdParts(int32, RwStream *) { return false; }
void CTxdStore::SetCurrentTxd(int32) {}
void CTxdStore::AddRef(int32) {}
void CTxdStore::RemoveRefWithoutDelete(int32) {}
int32 CTxdStore::GetNumRefs(int32) { return 1; }

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
CBaseModelInfo::CBaseModelInfo() {}
void CBaseModelInfo::Init() {}
void CBaseModelInfo::Shutdown() {}
void CBaseModelInfo::SetTexDictionary(const char *) { m_txdIndex = SHARED_TXD; }
void CAtomicModelInfo::Init() {}
RwObject *CAtomicModelInfo::CreateInstance() { return NULL; }
RwObject *CAtomicModelInfo::CreateInstance(RwMatrix *) { return NULL; }
void CAtomicModelInfo::DeleteRwObject() {}
void CAtomicModelInfo::SetAtomic(RpAtomic *) {}

CAnimBlock CAnimManager::ms_aAnimBlocks[NUM_ANIM_BLOCKS];
void CAnimManager::AddAnimBlockRef(int32) {}
void CAnimManager::RemoveAnimBlockRefWithoutDelete(int32) {}
void CAnimManager::CreateAnimAssocGroups() {}
void CAnimManager::LoadAnimFile(RwStream *, bool, const char (*)[32]) {}
bool CCutsceneMgr::ms_cutsceneProcessing;
uint32 CTimer::m_FrameCounter;
int32 CClothes::ms_clothesImageId = -1;
CPathFind ThePaths;
void CPathFind::LoadPathFindData(RwStream *, Int32) {}
CStreamedScripts CTheScripts::StreamedScripts;
bool CStreamedScripts::LoadStreamedScript(RwStream *, int32) { return true; }
void CVehicleRecording::Load(RwStream *, Int32, Int32) {}
bool CColStore::LoadCol(int32, uint8 *, int32) { return true; }
bool CIplStore::LoadIpl(int32, uint8 *, int32) { return true; }
void CPad::StopPadsShaking() {}
void CLoadingScreen::Pause() {}
void CLoadingScreen::Continue() {}
int32 CLoadedCarGroup::CountMembers() { return 0; }

unsigned int PortStreamMs() { return 0; }
unsigned int PortStreamUs() { return 0; }
bool PortStreamOldLimitsActive() { return false; }
void PortMemoryStreamingResident(int) {}
PortHeapEvictScope::PortHeapEvictScope(PortHeapEvictOne) {}
PortHeapEvictScope::~PortHeapEvictScope() {}
PortHeapRequiredScope::PortHeapRequiredScope(bool, bool) {}
PortHeapRequiredScope::~PortHeapRequiredScope() {}
bool PortHeapLoadShort() { return false; }
const char *PortTexCachePath() { return "sdmc:/3ds/gtasa/cache/textures.pack"; }
void PortTexCacheOpen() {}
void PortTexCacheDirectoriesLoaded() {}
void PortTexCacheFindWorldDictionaries() {}
size_t PortTexCachePoolDemand(int, int, const void *, unsigned int) { return 0; }
RwStream *PortTexCacheOpenArchive(const char *, unsigned int) { return NULL; }
bool PortTexCacheDictionaryWhole(int, const void *, unsigned int) { return true; }

// Validate cached geometry buffers with the real GeoCache entry parser and CRC check.
PortGeoCacheBuild PortGeoCacheBuildAtomic(int modelIndex, const uint8_t *buffer, uint32_t bufferBytes,
                                          uint32_t *outHeapBytes, uint32_t *outBlockBytes)
{
    cachedBuildCalls[modelIndex]++;
    uint32_t nativeBytes = 0;
    uint32_t nativeCrc = 0;
    if (!buffer || bufferBytes < GeoCache::ENTRY_HEADER_BYTES ||
        !PortGeoCacheGetEntryMeta(modelIndex, &nativeBytes, &nativeCrc) ||
        nativeBytes < GeoCache::ENTRY_HEADER_BYTES || nativeBytes > bufferBytes) {
        cachedBuildDamaged[modelIndex]++;
        return PORT_GEOCACHE_DAMAGED;
    }
    GeoCache::EntryView view;
    if (GeoCache::ParseEntry(buffer, nativeBytes, &view) != GeoCache::REASON_OK ||
        TexCache::Crc32(0, buffer, nativeBytes) != nativeCrc) {
        cachedBuildDamaged[modelIndex]++;
        return PORT_GEOCACHE_DAMAGED;
    }
    if (outHeapBytes)
        *outHeapBytes = 128u;
    if (outBlockBytes)
        *outBlockBytes = view.blockBytes;
    cachedBuildOk[modelIndex]++;
    return PORT_GEOCACHE_BUILT;
}

extern "C" {
RtDictSchema _rpUVAnimDictSchema;
RwBool RtDictDestroy(RtDict *) { return TRUE; }
RtDictSchema *RtDictSchemaSetCurrentDict(RtDictSchema *schema, RtDict *) { return schema; }
RtDict *RtDictSchemaStreamReadDict(RtDictSchema *, RwStream *) { return NULL; }
RwBool RwStreamClose(RwStream *, void *) { return TRUE; }
RwStream *RwStreamReadChunkHeaderInfo(RwStream *stream, RwChunkHeaderInfo *header)
{
    header->type = rwID_CLUMP;
    return stream;
}
RwStream *_rwStreamInitialize(RwStream *stream, RwBool, RwStreamType, RwStreamAccessType, const void *data)
{
    const RwMemory *mem = static_cast<const RwMemory *>(data);
    lastStreamData = mem ? mem->start : NULL;
    lastStreamLength = mem ? mem->length : 0u;
    return stream;
}
}

void CModelInfo::Initialise()
{
    static CAtomicModelInfo models[TEST_MODELS];
    for (int32 i = 0; i < NUM_MODEL_INFOS; i++)
        ms_modelInfoPtrs[i] = NULL;
    for (int m = 0; m < TEST_MODELS; m++) {
        models[m].SetTexDictionary("shared");
        ms_modelInfoPtrs[FIRST_MODEL + m] = &models[m];
    }
}

void CTxdStore::Initialise()
{
    static RwTexDictionary dictionary;
    ms_pTxdPool = new CPool<TxdDef, TxdDef>(TXDSTORE_SIZE, "TexDictionary");
    for (int32 i = 0; i < TXDSTORE_SIZE; i++) {
        TxdDef *pSlot = ms_pTxdPool->New();
        pSlot->pTxd = i == SHARED_TXD ? &dictionary : NULL;
        pSlot->parentId = -1;
    }
}

static uint32_t gObservedImageSize;
static int32 gObservedGta3Lsn;

void CStreaming::Init2()
{
    CStreamingInfo::SetArrayBase(ms_aInfoForModel);
    for (int32 i = 0; i < NUM_RESOURCE_IDS; i++) {
        ms_aInfoForModel[i].Init();
        ms_aInfoForModel[i].ClearFlags();
        ms_aInfoForModel[i].SetNextModelOnCd(-1);
    }
    ms_pStartLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS];
    ms_pEndLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 1];
    ms_pStartRequestedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 2];
    ms_pEndRequestedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 3];
    ms_pStartLoadedList->m_nextIndex = RESOURCE_ID_LISTS + 1;
    ms_pEndLoadedList->m_prevIndex = RESOURCE_ID_LISTS;
    ms_pStartRequestedList->m_nextIndex = RESOURCE_ID_LISTS + 3;
    ms_pEndRequestedList->m_prevIndex = RESOURCE_ID_LISTS + 2;
    ms_numModelsRequested = 0;
    ms_numPriorityRequests = 0;
    ms_memoryUsed = 0;
    ms_streamingBufferSize = 64;
    ms_pStreamingBuffer[0] = (char *)streamBuffer0;
    ms_pStreamingBuffer[1] = (char *)streamBuffer1;
    ms_bLoadingBigModel = false;
    ms_channelError = -1;
    ms_imageSize = 0;
    ms_lastImageRead = 0;
    for (int32 ch = 0; ch < NUM_STREAMING_CHANNELS; ch++) {
        memset(&ms_channel[ch], 0, sizeof(ms_channel[ch]));
        ms_channel[ch].status = STATUS_IDLE;
        for (int32 i = 0; i < NUM_STREAMING_CHANNEL_MODELS; i++)
            ms_channel[ch].currentLoading[i] = -1;
    }
    ms_aInfoForModel[SHARED_TXD + RESOURCE_ID_TXD].SetStatus(STRINFO_LOADED);
}

void CStreaming::ReadIniFile()
{
    gObservedImageSize = ms_imageSize;
    gObservedGta3Lsn = ms_files[gGta3ImageIndex].m_lsn;
}

void CStreaming::Init()
{
    gObservedImageSize = ms_imageSize;
    ms_imageOffsets[0] = 0;
    ms_imageOffsets[1] = 30;
    ms_lastImageRead = 0;
}

namespace {

void ResetStreamingState()
{
    CStreaming::Init2();
    gObservedImageSize = 0;
    gObservedGta3Lsn = -1;
    memset(gLoadFailures, 0, sizeof(gLoadFailures));
    memset(archiveLoadCount, 0, sizeof(archiveLoadCount));
    memset(cachedBuildCalls, 0, sizeof(cachedBuildCalls));
    memset(cachedBuildDamaged, 0, sizeof(cachedBuildDamaged));
    memset(cachedBuildOk, 0, sizeof(cachedBuildOk));
    PortStreamShortageReset(&gShortage);
    PortStreamPurgeReset(&gPurgeState);
    fatalErrorCount = 0;
    lastFatalMessage.clear();
    readFaultCalls = 0;
    readFaultEnabled = false;
    texCacheReadFault = NULL;
}

void OpenSoundPacks(int count)
{
    const char *names[] = {"FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"};
    for (int i = 0; i < count; i++) {
        std::string rel = std::string("AUDIO\\SFX\\") + names[i];
        CHECK(CdStreamOpen(rel.c_str(), false) == (i << CDSTREAM_IMAGE_SHIFT));
    }
}

void CaptureModel(int m)
{
    int model = FIRST_MODEL + m;
    CHECK(PortGeoCacheShouldCapture(model));
    TexCache::Buffer *buf = PortGeoCacheAllocBuffer();
    CHECK(buf != NULL);
    CHECK(BuildValidGeoEntry(m, buf));
    PortGeoCacheEnqueue(model, buf);
}

// Verify CStreaming::ms_imageSize uses gta3.img even when sound packs occupy slot zero.
void TestMainArchiveSizeWithSoundPackInSlot0(const std::string &workDir)
{
    const uint32_t PACK_SECTORS = 3;
    const uint32_t GTA3_SECTORS = 27;
    const uint32_t GTA_INT_SECTORS = 11;

    mkdir((workDir + "/AUDIO").c_str(), 0755);
    mkdir((workDir + "/AUDIO/SFX").c_str(), 0755);
    mkdir((workDir + "/MODELS").c_str(), 0755);

    const char *packNames[] = {"FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"};
    for (int i = 0; i < 9; i++)
        WriteFilledFile(workDir + "/AUDIO/SFX/" + packNames[i], i, PACK_SECTORS);
    WriteGta3Archive(workDir + "/MODELS/GTA3.IMG", GTA3_SECTORS);
    WriteFilledFile(workDir + "/MODELS/GTA_INT.IMG", 21, GTA_INT_SECTORS);
    for (int i = 0; i < 7; i++) {
        char extra[32];
        snprintf(extra, sizeof(extra), "extra_%02d.img", i);
        WriteFilledFile(workDir + "/" + extra, 30 + i, 4);
    }

    remove(PortGeoCachePath());
    resolveRoot = workDir;
    ResetStreamingState();
    CdStreamInit(2);

    // Sound packs occupy slots 0..8 before streaming opens MODELS\GTA3.IMG in slot 9.
    OpenSoundPacks(9);
    CStreaming::InitImageList();
    CStreaming::ReadIniFile();
    CHECK(gObservedGta3Lsn == (9 << CDSTREAM_IMAGE_SHIFT));

    // Evict gta3.img from the seven-handle LRU pool before LoadCdDirectory queries its size.
    for (int i = 0; i < 7; i++) {
        char extra[32];
        snprintf(extra, sizeof(extra), "extra_%02d.img", i);
        CHECK(CdStreamOpen(extra, false) == ((11 + i) << CDSTREAM_IMAGE_SHIFT));
    }
    CHECK(PortCdStreamOpenCount() == 7);
    CHECK(!PortCdStreamIsOpen(9));

    CStreaming::LoadCdDirectory();
    CStreaming::Init();
    CHECK(gObservedImageSize == GTA3_SECTORS);
    CHECK(gObservedImageSize != PACK_SECTORS);
    CHECK(gObservedImageSize != GTA_INT_SECTORS);

    // Sectors inside gta3.img stay within the active image span during offset selection.
    CHECK(CStreaming::GetCdImageOffset(20) == 0);

    PortGeoCacheShutdown();
    PortCdStreamClearDelegates();
    CdStreamShutdown();
    resolveRoot.clear();
}

// Verify unreadable geometry cache sectors fall back to gta3.img and rebuild cleanly.
void TestUnreadableGeoCacheSectorRebuildsEntry(const std::string &workDir)
{
    const uint32_t GTA3_SECTORS = 27;
    const uint32_t GTA_INT_SECTORS = 11;
    const int MODEL0 = FIRST_MODEL + 0;
    const int MODEL1 = FIRST_MODEL + 1;

    WriteGta3Archive(workDir + "/MODELS/GTA3.IMG", GTA3_SECTORS);
    WriteFilledFile(workDir + "/MODELS/GTA_INT.IMG", 21, GTA_INT_SECTORS);
    remove(PortGeoCachePath());

    // Session 1: load both models from gta3.img and capture valid geometry cache entries.
    resolveRoot = workDir;
    ResetStreamingState();
    CdStreamInit(2);
    OpenSoundPacks(2);
    CStreaming::InitImageList();
    CStreaming::LoadCdDirectory();
    CStreaming::ReadIniFile();
    CHECK(gObservedImageSize == GTA3_SECTORS);

    CStreaming::RequestModel(MODEL0, STRFLAG_FORCE_LOAD);
    CStreaming::RequestModel(MODEL1, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(CStreaming::ms_aInfoForModel[MODEL0].GetStatus() == STRINFO_LOADED);
    CHECK(CStreaming::ms_aInfoForModel[MODEL1].GetStatus() == STRINFO_LOADED);
    CHECK(archiveLoadCount[MODEL0] == 1 && archiveLoadCount[MODEL1] == 1);
    CaptureModel(0);
    CaptureModel(1);
    PortGeoCacheShutdown();
    PortCdStreamClearDelegates();
    CdStreamShutdown();

    TexCache::PackSlot initialSlot0 = ReadCacheSlot(0);
    CHECK(initialSlot0.state == TexCache::SLOT_CONVERTED && initialSlot0.status == 0);
    uint32_t oldSector = initialSlot0.nativeSector;

    // Session 2: fail every sector read for model 0 and verify fallback plus entry rebuild.
    ResetStreamingState();
    CdStreamInit(2);
    OpenSoundPacks(2);
    CStreaming::InitImageList();
    CStreaming::LoadCdDirectory();
    CHECK(PortGeoCacheIsRemapped(MODEL0));
    CHECK(PortGeoCacheIsRemapped(MODEL1));
    CHECK(CStreaming::ms_aInfoForModel[MODEL0].GetCdImage() == PortGeoCacheImageIndex());

    // Pre-fill channel zero with valid cached bytes so stale contents cannot hide missing clears.
    TexCache::Buffer validEntry;
    CHECK(BuildValidGeoEntry(0, &validEntry));
    CHECK(validEntry.Size() <= sizeof(streamBuffer0));
    memcpy(streamBuffer0, validEntry.Data(), validEntry.Size());

    texCacheReadFault = FailCacheReads;
    readFaultCalls = 0;
    readFaultEnabled = true;

    CStreaming::RequestModel(MODEL0, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);

    readFaultEnabled = false;
    texCacheReadFault = NULL;

    CHECK(fatalErrorCount == 0);
    CHECK(readFaultCalls == STREAMING_MAX_READ_ATTEMPTS);
    CHECK(cachedBuildCalls[MODEL0] == 1 && cachedBuildDamaged[MODEL0] == 1 && cachedBuildOk[MODEL0] == 0);
    CHECK(!PortGeoCacheIsRemapped(MODEL0));
    CHECK(CStreaming::ms_aInfoForModel[MODEL0].GetCdImage() == CStreaming::GetGta3ImageIndex());
    CHECK(archiveLoadCount[MODEL0] == 1);
    CHECK(CStreaming::ms_aInfoForModel[MODEL0].GetStatus() == STRINFO_LOADED);

    // Other cached models continue loading from geometry.cache without falling back.
    CStreaming::RequestModel(MODEL1, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(CStreaming::ms_aInfoForModel[MODEL1].GetStatus() == STRINFO_LOADED);
    CHECK(cachedBuildOk[MODEL1] == 1 && archiveLoadCount[MODEL1] == 0);

    // Capture the rebuilt entry from the archive-loaded model.
    CaptureModel(0);
    PortGeoCacheShutdown();
    PortCdStreamClearDelegates();
    CdStreamShutdown();

    TexCache::PackSlot rebuiltSlot0 = ReadCacheSlot(0);
    CHECK(rebuiltSlot0.state == TexCache::SLOT_CONVERTED);
    CHECK(rebuiltSlot0.status == 1);
    CHECK(rebuiltSlot0.nativeSector != oldSector);

    // Session 3: confirm model 0 loads cleanly from its rebuilt geometry cache sector.
    ResetStreamingState();
    CdStreamInit(2);
    OpenSoundPacks(2);
    CStreaming::InitImageList();
    CStreaming::LoadCdDirectory();
    CHECK(PortGeoCacheIsRemapped(MODEL0));
    uint32_t newSector = 0, newSectors = 0;
    CHECK(PortGeoCacheGetRemap(MODEL0, &newSector, &newSectors));
    CHECK(newSector == rebuiltSlot0.nativeSector && newSector != oldSector);

    CStreaming::RequestModel(MODEL0, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(CStreaming::ms_aInfoForModel[MODEL0].GetStatus() == STRINFO_LOADED);
    CHECK(cachedBuildOk[MODEL0] == 1 && cachedBuildDamaged[MODEL0] == 0 && archiveLoadCount[MODEL0] == 0);

    PortGeoCacheShutdown();
    PortCdStreamClearDelegates();
    CdStreamShutdown();
    CHECK(ReadCacheSlot(0).status == 0);

    // Contrast: an unreadable sector inside gta3.img still triggers a fatal read error.
    ResetStreamingState();
    CdStreamInit(2);
    OpenSoundPacks(2);
    CStreaming::InitImageList();
    CStreaming::LoadCdDirectory();
    CStreaming::ms_aInfoForModel[MODEL0].SetCdImage(CStreaming::GetGta3ImageIndex());
    CStreaming::ms_aInfoForModel[MODEL0].SetCdPosnAndSize(GTA3_SECTORS + 100u, MODEL_SECTORS);
    bool threwFatal = false;
    try {
        CStreaming::RequestModel(MODEL0, STRFLAG_FORCE_LOAD);
        CStreaming::LoadAllRequestedModels(false);
    } catch (const FatalErrorThrown &) {
        threwFatal = true;
    }
    CHECK(threwFatal && fatalErrorCount == 1);

    PortGeoCacheShutdown();
    PortCdStreamClearDelegates();
    CdStreamShutdown();
    resolveRoot.clear();
}

}  // namespace

int main(int argc, char **argv)
{
    std::string workDir = argc > 1 ? argv[1] : "stream-cache-recovery-work";
    mkdir(workDir.c_str(), 0755);
    if (chdir(workDir.c_str()) != 0) {
        printf("no work directory %s\n", workDir.c_str());
        return 1;
    }
    char absDir[512];
    if (!getcwd(absDir, sizeof(absDir))) {
        printf("getcwd failed\n");
        return 1;
    }
    mkdir("sdmc:", 0755);
    mkdir("sdmc:/3ds", 0755);

    CModelInfo::Initialise();
    CTxdStore::Initialise();

    TestMainArchiveSizeWithSoundPackInSlot0(absDir);
    TestUnreadableGeoCacheSectorRebuildsEntry(absDir);

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("stream_cache_recovery_3ds: all checks passed\n");
    return 0;
}
