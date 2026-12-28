// Host test of evictions that are asked for before the streaming is set up:
// - the menu loads its textures before the list of loaded models exists
// - the functions are cut out of the game's sources, which need the whole game to compile
#include "Animation/AnimManager.h"
#include "Control/script.h"
#include "Core/Game.h"
#include "Core/Timer.h"
#include "ModelInfo/ModelInfo.h"
#include "Peds/population.h"
#include "Renderer/Streaming.h"
#include "RwStuff/TxdStore.h"

#include "decoded_tex_3ds.h"
#include "memory_3ds.h"
#include "stream_tuning_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const size_t MIB = 1024 * 1024;
// Free bytes of the texture pool, and what each removed dictionary gives back
size_t poolFree;
size_t poolPerFile;
size_t appHeapPressure;
size_t appHeapPressureFresh;
bool useFreshAppHeapPressure;
size_t appHeapFreedPerFile;
int refreshOverheadCalls;
bool entityDeleteSucceeds;
int entityDeletes;
int zoneRemovals;
int vehicleRemovals;
int32 txdRefs[TXDSTORE_SIZE];
int extraLoadedTxds;
int removals;
int lastRemoved;
// Dictionaries that the set-up lists, the one used longest ago first
const int FILES = 3;
const int32 USED[FILES] = {RESOURCE_ID_TXD + 3, RESOURCE_ID_TXD + 7, RESOURCE_ID_TXD + 5};
// Looks at the map, its camera and its people, none of which exist before the set-up
int worldLooks;
int linearRecoveries;

struct Camera {
    CVector GetPosition() { worldLooks++; return CVector(0.0f, 0.0f, 0.0f); }
    float CalculateGroundHeight(int) { worldLooks++; return 0.0f; }
} testCamera;

}  // namespace

#define TheCamera testCamera

// What the cut out functions share with the rest of their files
#define STREAMING_HIGH_CAMERA_HEIGHT 50.0f
#define STREAMING_MIN_ZONE_PEDS 4
#define STREAMING_MIN_VEHICLES 7
#define STREAMING_MIN_VEHICLES_HIGH 4
static bool gPreferNonTxdEvict;
static bool gPreferTxdEvict;
static bool gOnlyFreeTxdEvict;
static bool gOnlyUnusedEvict;
static bool gSkipNonTxdFallback;
static uint32 gTxdLoadedFrame[TXDSTORE_SIZE];
static uint32 gConvertDeadlineUs;
static bool gEvictCursorActive;
static int32 gEvictCursorIndex = -1;
static int convertTimeLeftCalls;
static int convertTimeLeftBudget = -1;

static bool ConvertTimeLeft()
{
    convertTimeLeftCalls++;
    if (convertTimeLeftBudget < 0)
        return true;
    return convertTimeLeftCalls <= convertTimeLeftBudget;
}

bool PortTexCacheHoldsFile(const char *) { return true; }
bool PortRenderReleaseDeferred() { return false; }
static bool ReleaseDeferredForMemory(void *) { return false; }
static bool ReleaseFrontendDeferred(void *) { return false; }

#include "stream_evict_source.inc"
#include "frontend_evict_source.inc"

size_t PortMemoryTexturePoolFree() { return poolFree; }
size_t PortMemoryAppHeapPressureBytes(size_t pendingBytes)
{
    if (!appHeapPressure)
        return 0u;
    return appHeapPressure + pendingBytes;
}
void PortMemoryRefreshHeapOverhead()
{
    refreshOverheadCalls++;
    if (useFreshAppHeapPressure)
        appHeapPressure = appHeapPressureFresh;
}

// Linear memory never suffices here, so every eviction that is offered is asked for
bool PortMemoryRecoverLinearSpace(size_t, size_t, bool (*evictOne)(void *), bool (*)(void *), void *user)
{
    linearRecoveries++;
    while (evictOne(user))
        ;
    return false;
}

CStreamingInfo *CStreamingInfo::ms_pArrayBase;
CStreamingInfo CStreaming::ms_aInfoForModel[NUM_RESOURCE_IDS];
CStreamingInfo *CStreaming::ms_pStartLoadedList;
CStreamingInfo *CStreaming::ms_pEndLoadedList;
int32 CStreaming::ms_memoryUsed;
uint32 CStreaming::ms_memoryAvailable = 25600000;
int32 CStreaming::ms_numPedsLoaded;
CLoadedCarGroup CStreaming::ms_vehiclesLoaded;
bool bLoadingScene;

void CStreamingInfo::SetStatus(int32 status) { m_status = (uint8)status; }

// The game's own set-up fills the whole table from the archives; the list alone matters here
void CStreaming::Init2()
{
    CStreamingInfo::SetArrayBase(ms_aInfoForModel);
    for (int32 i = 0; i < NUM_RESOURCE_IDS; i++)
        ms_aInfoForModel[i].Init();
    ms_pStartLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS];
    ms_pEndLoadedList = &ms_aInfoForModel[RESOURCE_ID_LISTS + 1];
    ms_pStartLoadedList->m_nextIndex = RESOURCE_ID_LISTS + 1;
    ms_pEndLoadedList->m_prevIndex = RESOURCE_ID_LISTS;
    // The first one was used longest ago
    ms_memoryUsed = 0;
    for (int32 i = 0; i < FILES; i++) {
        ms_aInfoForModel[USED[i]].SetStatus(STRINFO_LOADED);
        ms_aInfoForModel[USED[i]].AddToList(ms_pStartLoadedList);
    }
    for (int32 i = 0; i < extraLoadedTxds; i++) {
        ms_aInfoForModel[RESOURCE_ID_TXD + 20 + i].SetStatus(STRINFO_LOADED);
        ms_aInfoForModel[RESOURCE_ID_TXD + 20 + i].AddToList(ms_pStartLoadedList);
    }
}

void CStreaming::RemoveModel(int32 index)
{
    removals++;
    lastRemoved = index;
    ms_aInfoForModel[index].SetStatus(STRINFO_NOTLOADED);
    ms_aInfoForModel[index].RemoveFromList();
    poolFree += poolPerFile;
    if (appHeapFreedPerFile >= appHeapPressure)
        appHeapPressure = 0u;
    else
        appHeapPressure -= appHeapFreedPerFile;
}

void CStreaming::DeleteRwObjectsBehindCamera(int32) { worldLooks++; }
bool CStreaming::DeleteLeastUsedEntityRwObject(bool, uint32)
{
    worldLooks++;
    if (entityDeleteSucceeds) {
        entityDeletes++;
        if (appHeapFreedPerFile >= appHeapPressure)
            appHeapPressure = 0u;
        else
            appHeapPressure -= appHeapFreedPerFile;
        return true;
    }
    return false;
}
bool CStreaming::RemoveLoadedZoneModel()
{
    worldLooks++;
    zoneRemovals++;
    return false;
}
bool CStreaming::RemoveLoadedVehicle(bool)
{
    worldLooks++;
    vehicleRemovals++;
    return false;
}
bool CStreaming::IsTxdUsedByRequestedModels(int32) { return false; }
bool CStreaming::AreAnimsUsedByRequestedModels(int32) { return false; }
Int32 CLoadedCarGroup::CountMembers() { worldLooks++; return 0; }
int32 CTxdStore::GetNumRefs(int32 index)
{
    return (index >= 0 && index < TXDSTORE_SIZE) ? txdRefs[index] : 0;
}
int32 CAnimManager::GetNumRefsToAnimBlock(int32) { return 0; }
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
CStreamedScripts CTheScripts::StreamedScripts;
uint32 CTimer::m_FrameCounter = 1000;
Int32 CGame::currArea;

namespace {

void Short()
{
    poolFree = 0;
    poolPerFile = 0;
    appHeapPressure = 0;
    appHeapPressureFresh = 0;
    useFreshAppHeapPressure = false;
    appHeapFreedPerFile = 0;
    refreshOverheadCalls = 0;
    entityDeleteSucceeds = false;
    entityDeletes = zoneRemovals = vehicleRemovals = 0;
    gConvertDeadlineUs = 0u;
    convertTimeLeftCalls = 0;
    convertTimeLeftBudget = -1;
    memset(txdRefs, 0, sizeof(txdRefs));
    removals = worldLooks = linearRecoveries = 0;
}

bool FlagsDown()
{
    return !gPreferNonTxdEvict && !gPreferTxdEvict && !gOnlyFreeTxdEvict && !gOnlyUnusedEvict && !gSkipNonTxdFallback;
}

// Every way to an eviction, with no list of loaded models
void CheckBeforeSetUp()
{
    Short();
    CHECK(!CStreaming::RemoveLeastUsedModel(0));
    CHECK(!CStreaming::RemoveLeastUsedModel(STRFLAG_LOADSCENE));

    // The menu's own request, which goes on to load the textures afterwards
    ReserveFrontendTextureSpace("models/fronten2.txd", MIB, MIB);
    CHECK(linearRecoveries == 1);

    CHECK(!EvictLeastUsedModelForMemory(NULL));
    CHECK(!EvictLeastUsedModelForHeap(NULL));
    CHECK(!CStreaming::EvictUnusedFileForRescue(NULL));
    MakeLinearSpaceFor(MIB, 0);
    MakeTexturePoolSpaceFor(MIB);
    CStreaming::MakeTexturePoolRoom(MIB);
    CHECK(FlagsDown());
    CHECK(removals == 0 && worldLooks == 0);

    // The budget before the set-up is never used up by a file of the menu
    CStreaming::MakeSpaceFor((int32)MIB);
    CHECK(removals == 0 && worldLooks == 0);
}

// The same requests find the file that was used longest ago once the list exists
void CheckAfterSetUp()
{
    CStreaming::Init2();
    Short();
    CHECK(CStreaming::RemoveLeastUsedModel(STRFLAG_LOADSCENE));
    CHECK(removals == 1 && lastRemoved == USED[0]);

    poolPerFile = 8 * MIB;
    CStreaming::MakeTexturePoolRoom(MIB);
    CHECK(removals == 2 && lastRemoved == USED[1]);

    poolFree = 0;
    ReserveFrontendTextureSpace("models/fronten2.txd", MIB, MIB);
    CHECK(removals == 3 && lastRemoved == USED[2]);

    // An empty list goes on to the map, as it always did
    CHECK(worldLooks > 0);
    CHECK(!CStreaming::RemoveLeastUsedModel(0));
    CHECK(removals == 3 && FlagsDown());
}

// Verify hysteresis evictions stop once conversion budget expires after freeing required space.
void CheckHysteresisBudgetCap()
{
    CStreaming::Init2();
    Short();
    // Each eviction frees enough for minNeed, leaving the 512 KiB hysteresis band unfilled.
    poolPerFile = GTASA_3DS_TEXTURE_POOL_RESERVE + 64 * 1024;
    gConvertDeadlineUs = 1u;
    convertTimeLeftCalls = 0;
    convertTimeLeftBudget = 0;

    MakeTexturePoolSpaceFor(64 * 1024);
    CHECK(removals == 1 && lastRemoved == USED[0]);
    CHECK(convertTimeLeftCalls == 1);
    CHECK(FlagsDown());

    // Without an active frame deadline, hysteresis continues evicting extra unused TXDs.
    gConvertDeadlineUs = 0u;
    convertTimeLeftCalls = 0;
    convertTimeLeftBudget = -1;
    poolFree = 0;
    poolPerFile = 256 * 1024;
    CStreaming::Init2();
    removals = 0;
    MakeTexturePoolSpaceFor(0);
    // Reserve (1 MiB) takes 4 evictions if available, so all 3 loaded TXDs are evicted.
    CHECK(removals == FILES && FlagsDown());
}

// Verify MakeSpaceFor and MakeTexturePoolSpaceFor enforce the app-heap soft ceiling safely.
void CheckAppHeapSoftCeilingEviction()
{
    // MakeSpaceFor evicts unreferenced TXDs under app-heap pressure even when ms_memoryUsed == 0.
    extraLoadedTxds = 0;
    CStreaming::Init2();
    Short();
    appHeapPressure = 2u * MIB;
    appHeapFreedPerFile = MIB;
    CStreaming::MakeSpaceFor(64 * 1024);
    CHECK(removals == 2 && appHeapPressure == 0u && FlagsDown());

    // MakeTexturePoolSpaceFor evicts under app-heap pressure even when linear texture pool is full free.
    CStreaming::Init2();
    Short();
    poolFree = 20u * MIB;
    appHeapPressure = MIB;
    appHeapFreedPerFile = MIB;
    MakeTexturePoolSpaceFor(64 * 1024);
    CHECK(removals == 1 && lastRemoved == USED[0] && appHeapPressure == 0u && FlagsDown());

    // Protected flags and referenced TXDs are never evicted by soft-ceiling pressure.
    CStreaming::Init2();
    Short();
    CStreaming::ms_aInfoForModel[USED[0]].SetFlag(STRFLAG_DONTDELETE);
    CStreaming::ms_aInfoForModel[USED[1]].SetFlag(STRFLAG_MISSION_REQUIRED);
    txdRefs[USED[2] - RESOURCE_ID_TXD] = 1;
    appHeapPressure = 2u * MIB;
    appHeapFreedPerFile = MIB;
    CStreaming::MakeSpaceFor(0);
    CHECK(removals == 0 && FlagsDown());

    // Early abort stops immediately when an eviction fails to reduce app-heap pressure.
    extraLoadedTxds = 24;
    CStreaming::Init2();
    Short();
    appHeapPressure = 4u * MIB;
    appHeapFreedPerFile = 0u;
    CStreaming::MakeSpaceFor(0);
    CHECK(removals == 1 && refreshOverheadCalls == 1 && FlagsDown());

    CStreaming::Init2();
    Short();
    poolFree = 20u * MIB;
    appHeapPressure = 4u * MIB;
    appHeapFreedPerFile = 0u;
    MakeTexturePoolSpaceFor(0);
    CHECK(removals == 1 && refreshOverheadCalls == 1 && FlagsDown());

    // Soft-ceiling eviction prefers entity, vehicle, and ped eviction before falling back to TXDs.
    extraLoadedTxds = 0;
    CStreaming::Init2();
    Short();
    appHeapPressure = MIB;
    appHeapFreedPerFile = MIB;
    entityDeleteSucceeds = true;
    CStreaming::MakeSpaceFor(0);
    CHECK(entityDeletes == 1 && removals == 0 && appHeapPressure == 0u && FlagsDown());

    // Stale overhead refresh clears false pressure without evicting any resident asset.
    CStreaming::Init2();
    Short();
    appHeapPressure = 2u * MIB;
    useFreshAppHeapPressure = true;
    appHeapPressureFresh = 0u;
    CStreaming::MakeSpaceFor(0);
    CHECK(refreshOverheadCalls == 1 && removals == 0 && worldLooks == 0 && FlagsDown());

    // Active conversion deadline prevents soft-ceiling eviction loops from overrunning frame budget.
    CStreaming::Init2();
    Short();
    poolFree = 20u * MIB;
    appHeapPressure = 2u * MIB;
    appHeapFreedPerFile = MIB;
    gConvertDeadlineUs = 1u;
    convertTimeLeftBudget = 0;
    MakeTexturePoolSpaceFor(0);
    CHECK(removals == 0 && convertTimeLeftCalls == 1 && FlagsDown());
    extraLoadedTxds = 0;
}

}  // namespace

int main()
{
    CheckBeforeSetUp();
    CheckAfterSetUp();
    CheckHysteresisBudgetCap();
    CheckAppHeapSoftCeilingEviction();
    printf(failures ? "FAIL %d\n" : "PASS stream_evict_3ds\n", failures);
    return failures ? 1 : 0;
}
