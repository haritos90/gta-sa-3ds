// Host test of the streaming's own load functions while memory is short:
// - they are cut out of streaming.cpp, which needs the whole game to compile
// - the rescue behind the allocations is the real one, on a model heap
#include "Animation/AnimManager.h"
#include "Animation/CutsceneMgr.h"
#include "Buildings/IplStore.h"
#include "Clothes/clothes.h"
#include "Collision/ColStore.h"
#include "Control/pathfind.h"
#include "Control/record.h"
#include "Control/script.h"
#include "Core/FileLoader.h"
#include "Core/ModelIds.h"
#include "Core/Timer.h"
#include "IOP/cdstream/CdStream.h"
#include "ModelInfo/AtomicModelInfo.h"
#include "ModelInfo/ModelInfo.h"
#include "Renderer/Streaming.h"
#include "RwStuff/TxdStore.h"

#include "geocache_3ds.h"
#include "heap_model_3ds.h"
#include "heap_rescue_3ds.h"
#include "memory_3ds.h"
#include "stream_counters_3ds.h"
#include "stream_purge_3ds.h"
#include "stream_shortage_3ds.h"
#include "stream_tuning_3ds.h"
#include "texcache_3ds.h"

#include <rpuvanim.h>
#include <rtdict.h>
#include <stdio.h>
#include <string.h>
#include <vector>

// A friend of the clothes, which keep the number of their archive to themselves
class CClothesBuilder
{
public:
    static void SetArchive(int32 image) { CClothes::ms_clothesImageId = image; }
};

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const int MAP_IMAGE = 0;
const int CLOTHES_IMAGE = 5;
const int CACHE_IMAGE = 6;
const size_t KIB = 1024;
// The dictionary that every model here uses
const int SHARED_TXD = 0;

int reads[NUM_RESOURCE_IDS];
// Memory that the conversion of a file asks for, and files that are damaged
size_t needs[NUM_RESOURCE_IDS];
bool damaged[NUM_RESOURCE_IDS];
bool cached[NUM_RESOURCE_IDS];
PortGeoCacheBuild cachedBuild;
int fallbacks;
int removals;

bool Convert(int index)
{
    if (needs[index] && !PortMemoryMalloc(needs[index], PORT_MEMORY_RETRIED))
        return false;
    return !damaged[index];
}

}  // namespace

// What the cut out functions share with the rest of streaming.cpp
#define STREAMING_LARGE_FILE_SECTORS 200
#define STREAMING_MAX_LOAD_FAILURES 5
#define STREAMING_GIVEN_UP 0xff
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
static int32 gPartsIndex = -1;
static bool gHintOrder;
static bool gPerFrameRead;
static bool gbForceLayerRead;
static float gPlayerHorizSpeedMps;
static bool gLastRingScanValid;
static RwStream gStreamingStream;

static int32 HintKey(int32) { return 0; }
static uint8 DictionaryStateOf(int32, int32) { return 0; }
static bool ChargesStreamingCounter(int32) { return false; }
static bool HasLoadingDependency(int32) { return false; }
static bool LeaveTexCacheEntry(int32, unsigned int *) { return false; }
static bool IsPendingStatus(int32 status) { return status != STRINFO_NOTLOADED && status != STRINFO_LOADED; }
static int gRgba8Depth;
static int gRgba8SeenAtTxd[TXDSTORE_SIZE];
struct PortTxdBufferScope {
    PortTxdBufferScope(const char *, uint32) {}
};
struct PortScopedRgba8Txd {
    bool active;
    PortScopedRgba8Txd(bool enable) : active(enable)
    {
        if (active)
            gRgba8Depth++;
    }
    ~PortScopedRgba8Txd()
    {
        if (active)
            gRgba8Depth--;
    }
};

#include "stream_memory_source.inc"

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

// Reads and converts a channel's files at once
bool CStreaming::ProcessLoadingChannel(int32 ch)
{
    static char buffer[CDSTREAM_SECTOR_SIZE];
    ms_channel[ch].status = STATUS_IDLE;
    for (int32 i = 0; i < NUM_STREAMING_CHANNEL_MODELS; i++) {
        int32 index = ms_channel[ch].currentLoading[i];
        ms_channel[ch].currentLoading[i] = -1;
        if (index == -1)
            continue;
        reads[index]++;
        ConvertBufferToObject(buffer, index, ch);
    }
    return true;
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
    removals++;
    if (info.InList())
        info.RemoveFromList();
    info.SetStatus(STRINFO_NOTLOADED);
}

void CStreaming::GiveUpOnModel(int32 index, const char *) { gLoadFailures[index] = STREAMING_GIVEN_UP; }
void CStreaming::ClearLoadFailures(int32 index) { gLoadFailures[index] = 0; }
void CStreaming::CountPendingModel(int32, bool) {}
bool CStreaming::IsTxdUsedByRequestedModels(int32) { return true; }
bool CStreaming::AreAnimsUsedByRequestedModels(int32) { return true; }
bool CStreaming::EvictUnusedFileForRescue(void *) { return HeapModelEvict(NULL); }
bool CStreaming::AddToLoadedVehiclesList(int32) { return true; }

bool CFileLoader::LoadAtomicFile(RwStream *, uint32 index) { return Convert(index); }
bool CFileLoader::LoadClumpFile(RwStream *, uint32 index) { return Convert(index); }
bool CTxdStore::LoadTxd(int32 txd, RwStream *)
{
    if (txd >= 0 && txd < TXDSTORE_SIZE)
        gRgba8SeenAtTxd[txd] = gRgba8Depth;
    return Convert(txd + RESOURCE_ID_TXD);
}

// What the cut out functions call for other kinds of files, or for reports
CPool<TxdDef, TxdDef> *CTxdStore::ms_pTxdPool;
bool CTxdStore::StartLoadTxd(int32, RwStream *) { return false; }
bool CTxdStore::StartLoadTxdParts(int32, RwStream *) { return false; }
void CTxdStore::SetCurrentTxd(int32) {}
void CTxdStore::AddRef(int32) {}
void CTxdStore::RemoveRefWithoutDelete(int32) {}
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
CBaseModelInfo::CBaseModelInfo() {}
void CBaseModelInfo::Init() {}
void CBaseModelInfo::Shutdown() {}
void CBaseModelInfo::SetTexDictionary(const char *) { m_txdIndex = SHARED_TXD; }
CAnimBlock CAnimManager::ms_aAnimBlocks[NUM_ANIM_BLOCKS];
void CAnimManager::AddAnimBlockRef(int32) {}
void CAnimManager::RemoveAnimBlockRefWithoutDelete(int32) {}
void CAnimManager::CreateAnimAssocGroups() {}
void CAnimManager::LoadAnimFile(RwStream *, bool, const char (*)[32]) {}
bool CCutsceneMgr::ms_cutsceneProcessing;
uint32 CTimer::m_FrameCounter;
int32 CClothes::ms_clothesImageId;
CPathFind ThePaths;
void CPathFind::LoadPathFindData(RwStream *, Int32) {}
CStreamedScripts CTheScripts::StreamedScripts;
bool CStreamedScripts::LoadStreamedScript(RwStream *, int32) { return true; }
void CVehicleRecording::Load(RwStream *, Int32, Int32) {}
bool CColStore::LoadCol(int32, uint8 *, int32) { return true; }
bool CIplStore::LoadIpl(int32, uint8 *, int32) { return true; }
int CdStreamRead(int, void *, unsigned int, unsigned int) { return 1; }
int CdStreamSync(int) { return 0; }
int CdStreamGetLastPosn() { return 0; }
unsigned int PortStreamMs() { return 0; }
unsigned int PortStreamUs() { return 0; }
void PortMemoryStreamingResident(int) {}
RwStream *PortTexCacheOpenArchive(const char *, unsigned int) { return NULL; }
bool PortTexCacheDictionaryWhole(int, const void *, unsigned int) { return true; }
void PortGeoCacheExcludeModel(int) {}
void PortGeoCacheSetLoadedCharge(int, uint32_t) {}
void PortGeoCacheRecordCachedAtomicLoad(int, uint32_t, uint32_t, uint32_t) {}
void PortGeoCacheRecordUncachedAtomicLoad(int, uint32_t) {}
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
RwStream *_rwStreamInitialize(RwStream *stream, RwBool, RwStreamType, RwStreamAccessType, const void *)
{
    return stream;
}
}

bool PortGeoCacheIsRemapped(int index) { return cached[index]; }
PortGeoCacheBuild PortGeoCacheBuildAtomic(int, const uint8_t *, uint32_t, uint32_t *, uint32_t *)
{
    return cachedBuild;
}
bool PortGeoCacheFallback(int index, int *image, uint32_t *sector, uint32_t *sectors)
{
    fallbacks++;
    cached[index] = false;
    *image = MAP_IMAGE;
    *sector = 9000;
    *sectors = 1;
    return true;
}

struct MapModel : public CBaseModelInfo {
    uint8 GetModelType() { return MI_TYPE_ATOMIC; }
    int32 GetRwModelType() { return rpATOMIC; }
    void DeleteRwObject() {}
    RwObject *CreateInstance() { return NULL; }
    RwObject *CreateInstance(RwMatrix *) { return NULL; }
};

void CModelInfo::Initialise()
{
    static MapModel model;
    model.SetTexDictionary("shared");
    for (int32 i = 0; i < NUM_MODEL_INFOS; i++)
        ms_modelInfoPtrs[i] = &model;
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

// The game's own set-up fills the file table from the archives; here every file gets a sector of its own
void CStreaming::Init2()
{
    CStreamingInfo::SetArrayBase(ms_aInfoForModel);
    for (int32 i = 0; i < NUM_RESOURCE_IDS; i++) {
        ms_aInfoForModel[i].Init();
        ms_aInfoForModel[i].ClearFlags();
        ms_aInfoForModel[i].SetCdPosnAndSize(i, 1);
        ms_aInfoForModel[i].SetNextModelOnCd(i + 1 < RESOURCE_ID_LISTS ? i + 1 : -1);
    }
    ms_pStartLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS];
    ms_pEndLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 1];
    ms_pStartRequestedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 2];
    ms_pEndRequestedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 3];
    ms_pStartLoadedList->m_nextIndex = RESOURCE_ID_LISTS + 1;
    ms_pEndLoadedList->m_prevIndex = RESOURCE_ID_LISTS;
    ms_pStartRequestedList->m_nextIndex = RESOURCE_ID_LISTS + 3;
    ms_pEndRequestedList->m_prevIndex = RESOURCE_ID_LISTS + 2;
    ms_numModelsRequested = ms_numPriorityRequests = 0;
    ms_streamingBufferSize = 64;
    for (int32 ch = 0; ch < NUM_STREAMING_CHANNELS; ch++) {
        ms_channel[ch].status = STATUS_IDLE;
        for (int32 i = 0; i < NUM_STREAMING_CHANNEL_MODELS; i++)
            ms_channel[ch].currentLoading[i] = -1;
    }
    ms_aInfoForModel[SHARED_TXD + RESOURCE_ID_TXD].SetStatus(STRINFO_LOADED);
}

namespace {

void Reset(size_t freeBytes, int unusedFiles, size_t fileBytes)
{
    HeapModelReset(freeBytes, unusedFiles, fileBytes);
    memset(reads, 0, sizeof(reads));
    memset(needs, 0, sizeof(needs));
    memset(damaged, 0, sizeof(damaged));
    memset(cached, 0, sizeof(cached));
    memset(gLoadFailures, 0, sizeof(gLoadFailures));
    PortStreamShortageReset(&gShortage);
    fallbacks = 0;
    CTimer::m_FrameCounter += 1000;
    CStreaming::Init2();
}

int Status(int index) { return CStreaming::ms_aInfoForModel[index].GetStatus(); }

// One frame of the game's loop, which starts a read and converts it
void Frame()
{
    CTimer::m_FrameCounter++;
    gPerFrameRead = true;
    CStreaming::RequestModelStream(0);
    gPerFrameRead = false;
    CStreaming::ProcessLoadingChannel(0);
}

void TestBlockingLoadTriesOnce()
{
    // More files than one read holds, none of which finds memory
    const int FILES = 40;
    Reset(0, 0, 0);
    for (int i = 0; i < FILES; i++) {
        needs[100 + i] = 4 * KIB;
        CStreaming::RequestModel(100 + i, STRFLAG_FORCE_LOAD);
    }
    CStreaming::LoadAllRequestedModels(false);
    int once = 0;
    for (int i = 0; i < FILES; i++)
        once += reads[100 + i] == 1 && Status(100 + i) == STRINFO_LOADREQUESTED;
    CHECK(once == FILES && CStreaming::GetNumberModelsRequested() == FILES);

    // The frame loop takes them over: not at once, and all of them when there is room again
    HeapModelReset(1024 * KIB, 0, 0);
    Frame();
    CHECK(reads[100] == 1 && reads[100 + FILES - 1] == 1);
    for (int frame = 0; frame < 20; frame++)
        Frame();
    int loaded = 0;
    for (int i = 0; i < FILES; i++)
        loaded += reads[100 + i] == 2 && Status(100 + i) == STRINFO_LOADED;
    CHECK(loaded == FILES);
}

void TestBlockingLoadGoesOn()
{
    // A file that does not fit keeps none of the others from loading, whatever comes first
    for (int large = 0; large < 3; large++) {
        Reset(64 * KIB, 0, 0);
        for (int i = 0; i < 3; i++) {
            needs[200 + i] = i == large ? 512 * KIB : 4 * KIB;
            CStreaming::RequestModel(200 + i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
        }
        CStreaming::LoadAllRequestedModels(true);
        for (int i = 0; i < 3; i++)
            CHECK(reads[200 + i] == 1 && Status(200 + i) == (i == large ? STRINFO_LOADREQUESTED : STRINFO_LOADED));

        // The next blocking load tries it again, without waiting for the frame loop
        HeapModelReset(1024 * KIB, 0, 0);
        CStreaming::LoadAllRequestedModels(false);
        CHECK(reads[200 + large] == 2 && Status(200 + large) == STRINFO_LOADED);
    }

    // Damage is still tried five times, then the file is given up
    Reset(64 * KIB, 0, 0);
    damaged[210] = true;
    CStreaming::RequestModel(210, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(reads[210] == 5 && gLoadFailures[210] == STREAMING_GIVEN_UP);
}

void TestCachedModel()
{
    // Without memory the cached entry stays in use, and is read again after the wait
    Reset(64 * KIB, 0, 0);
    CStreaming::ms_aInfoForModel[300].SetCdImage(CACHE_IMAGE);
    cached[300] = true;
    cachedBuild = PORT_GEOCACHE_NO_MEMORY;
    CStreaming::RequestModel(300, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(fallbacks == 0 && cached[300] && CStreaming::ms_aInfoForModel[300].GetCdImage() == CACHE_IMAGE);
    CHECK(reads[300] == 1 && Status(300) == STRINFO_LOADREQUESTED && gLoadFailures[300] == 0);
    cachedBuild = PORT_GEOCACHE_BUILT;
    for (int frame = 0; frame < 20; frame++)
        Frame();
    CHECK(reads[300] == 2 && Status(300) == STRINFO_LOADED && fallbacks == 0);

    // A damaged entry is replaced by the original file at once
    Reset(64 * KIB, 0, 0);
    CStreaming::ms_aInfoForModel[300].SetCdImage(CACHE_IMAGE);
    cached[300] = true;
    cachedBuild = PORT_GEOCACHE_DAMAGED;
    CStreaming::RequestModel(300, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);
    CHECK(fallbacks == 1 && CStreaming::ms_aInfoForModel[300].GetCdImage() == MAP_IMAGE);
    CHECK(reads[300] == 2 && Status(300) == STRINFO_LOADED);
}

void TestClothes()
{
    const int CLOTHES_TXD = 400;
    const int files[] = {MODEL_CLOTHES01, CLOTHES_TXD + RESOURCE_ID_TXD};
    const int others[] = {500, 401 + RESOURCE_ID_TXD};
    for (int i = 0; i < 2; i++) {
        // Unused files make room first
        Reset(0, 3, 64 * KIB);
        gRgba8SeenAtTxd[CLOTHES_TXD] = -1;
        gRgba8SeenAtTxd[401] = -1;
        needs[files[i]] = 100 * KIB;
        CStreaming::ms_aInfoForModel[files[i]].SetCdImage(CLOTHES_IMAGE);
        CStreaming::RequestModel(files[i], STRFLAG_DONTDELETE | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
        CHECK(reads[files[i]] == 1 && Status(files[i]) == STRINFO_LOADED);
        CHECK(heapModel.evictions == 2 && heapModel.reserveBytes != 0);
        if (i == 1)
            CHECK(gRgba8SeenAtTxd[CLOTHES_TXD] == 1 && gRgba8Depth == 0);

        // Non-clothes TXDs never enter the clothes RGBA8 scope.
        if (i == 1) {
            Reset(512 * KIB, 0, 0);
            gRgba8SeenAtTxd[401] = -1;
            needs[others[1]] = 64 * KIB;
            CStreaming::RequestModel(others[1], STRFLAG_PRIORITY_LOAD);
            CStreaming::LoadAllRequestedModels(true);
            CHECK(Status(others[1]) == STRINFO_LOADED && gRgba8SeenAtTxd[401] == 0 && gRgba8Depth == 0);
        }

        // Then the reserve, which a file of the map may not take
        Reset(0, 0, 0);
        needs[files[i]] = needs[others[i]] = 100 * KIB;
        CStreaming::ms_aInfoForModel[files[i]].SetCdImage(CLOTHES_IMAGE);
        CStreaming::RequestModel(others[i], STRFLAG_DONTDELETE | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
        CHECK(Status(others[i]) == STRINFO_LOADREQUESTED && heapModel.reserveBytes != 0);
        CStreaming::RequestModel(files[i], STRFLAG_DONTDELETE | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
        CHECK(reads[files[i]] == 1 && Status(files[i]) == STRINFO_LOADED && heapModel.reserveBytes == 0);
    }

    // With nothing left the game ends with its message, before the clothes builder meets a missing file.
    // The message is final for the process, so this comes last.
    Reset(0, 0, 0);
    needs[files[1]] = 200 * KIB;
    CStreaming::ms_aInfoForModel[files[1]].SetCdImage(CLOTHES_IMAGE);
    CStreaming::RequestModel(files[1], STRFLAG_DONTDELETE | STRFLAG_PRIORITY_LOAD);
    bool ended = false;
    try {
        CStreaming::LoadAllRequestedModels(true);
    } catch (const HeapModelGameEnded &) {
        ended = true;
    }
    CHECK(ended);
}

}  // namespace

int main()
{
    CModelInfo::Initialise();
    CTxdStore::Initialise();
    CClothesBuilder::SetArchive(CLOTHES_IMAGE);
    CHECK(PORT_STREAM_SHORTAGE_FILES >= NUM_RESOURCE_IDS);

    TestBlockingLoadTriesOnce();
    TestBlockingLoadGoesOn();
    TestCachedModel();
    TestClothes();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all short memory streaming checks passed\n");
    return 0;
}
