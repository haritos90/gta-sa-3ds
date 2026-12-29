// Host test of the code that writes, checks and lists saved games, with files, reads and memory that can fail
#include "SaveLoad/GenericGameStorage.h"
#include "SaveLoad/pcsave.h"

#include "Audio/AERadioTrackManager.h"
#include "Buildings/IplStore.h"
#include "Control/cheat.h"
#include "Control/entryexits.h"
#include "Control/gamelogic.h"
#include "Control/gangwars.h"
#include "Control/garages.h"
#include "Control/pathfind.h"
#include "Control/pickups.h"
#include "Control/restart.h"
#include "Control/commands.h"
#include "Control/script.h"
#include "Control/setpieces.h"
#include "Control/shopping.h"
#include "Control/stuntjump.h"
#include "Control/tag.h"
#include "Core/Camera.h"
#include "Core/FileMgr.h"
#include "Core/Game.h"
#include "Core/KeyGen.h"
#include "Core/Pad.h"
#include "Core/Pools.h"
#include "Core/Stats.h"
#include "Core/World.h"
#include "Core/player.h"
#include "Core/zones.h"
#include "FrontEnd/Radar.h"
#include "Peds/Gangs.h"
#include "Peds/PedType.h"
#include "Renderer/Streaming.h"
#include "Renderer/font.h"
#include "Renderer/specialfx.h"
#include "Text/messages.h"
#include "Text/text.h"
#include "Vehicles/cargen.h"

#include "../source/persistence_3ds.h"
#include "bottom_ui_3ds.h"
#include "memory_3ds.h"
#include "mission_retry_3ds.h"
#include "paths_public_3ds.h"

#include <algorithm>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <map>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" int PortBuildScriptFilePath(uint8 missionPack, char *outPath,
                                       size_t outSize);
extern "C" int PortReadMainScriptHeaderFromDisk(
    uint8 missionPack, Int32 *pGlobalsBytes, UInt32 *pMainSize,
    UInt32 *pLargestMissionSize, Int16 *pNumMissions,
    Int16 *pNumExclusiveMissions, UInt32 *pLargestMissionLocals);
extern "C" int PortPrecheckActiveBlockScriptsHeader(uint8 targetMissionPack);

static const int PORT_SCRIPT_HEADER_OK = 0;
static const int PORT_SCRIPT_HEADER_MISSING = 1;
static const int PORT_SCRIPT_HEADER_MALFORMED = 2;
static const int PORT_SCRIPT_HEADER_IO_ERROR = 3;

static const int PORT_BLOCK_SCRIPTS_PRECHECK_OK = 0;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_SKIPPED = 1;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_MISSING_PACK = 2;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET = 3;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR = 4;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT = 5;

// The test uses the host's own file calls.
#undef fopen
#undef mkdir

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

typedef std::vector<unsigned char> Bytes;

const size_t SAVE_SIZE = 0x31800;
// More than two work buffers, written in pieces that fit into one, so that a save takes several writes.
const int SCRIPT_BYTES = 120000;
const int PIECE_BYTES = 30000;

char userDirectory[] = "/tmp/gtasa-3ds-save-slots-XXXXXX";
// Names the game that the next save holds.
int gameNumber;
// The game whose data the last load brought.
int loadedNumber;
int deletedWorlds;
int beforeSaveCalls;
int fadeInCalls;
int followPlayerCalls;

// The operation that fails, for a file whose name contains `name`, once `after` others of its kind went well.
enum Operation {
    OPERATION_NONE,
    OPERATION_STAT,
    OPERATION_OPEN,
    OPERATION_SIZE,
    OPERATION_SIZE_NEG,
    OPERATION_READ,
    OPERATION_SHORT_READ,
    OPERATION_WRITE
};
struct Fault {
    Operation operation;
    std::string name;
    int after;
    int times;
};
Fault fault;
std::string openName;
std::map<s_native, std::string> openNames;
int openedToRead;
int statCalls;
bool useMissionKeyName;
int textLanguage;
bool failEntryExitLoad;
bool failRadioLoad;
bool cameraFading;
bool scriptCallsFadeOnLoad;
bool mutateStatsOnSave;
bool savingRetryObservedInGarages;
bool writeScriptWhole;
bool deactivateStarterOnLoad;
bool advanceStarterOnLoad;
UInt32 starterIndexForLoadHook;
bool useStructuredScriptBlock;
int simpleVarsExtractCalls;
int resetCheatsCalls;
int scriptInitCalls;
int scriptLoadCalls;
int checkMissionPackValidCalls;
bool simulateInitReadFailure;
bool simulateMissingPackGxt;
bool simulatePostPrecheckScriptFail;
int testGameClockHours;
Int16 testForcedWeather = -1;
float testTimeScale = 1.0f;
char testPadCheatString[CHEAT_STRING_LEN];
std::string testRootDirectory;

bool heapFull;
bool reserveHeld = true;

bool Fails(Operation operation, const std::string &name)
{
    if (fault.operation != operation || !fault.times || name.find(fault.name) == std::string::npos)
        return false;
    if (fault.after) {
        fault.after--;
        return false;
    }
    fault.times--;
    return true;
}

void SetFault(Operation operation, const char *name, int after = 0, int times = 1)
{
    fault.operation = operation;
    fault.name = name;
    fault.after = after;
    fault.times = times;
}

std::string HostPath(const char *path)
{
    std::string host = path;
    for (size_t i = 0; i < host.size(); i++)
        if (host[i] == '\\')
            host[i] = '/';
    return host;
}

std::string SlotPath(int slot, const char *suffix = "")
{
    char name[32];
    snprintf(name, sizeof(name), "/GTASAsf%d.b%s", slot + 1, suffix);
    return std::string(userDirectory) + name;
}

Bytes ReadWhole(const std::string &path)
{
    Bytes data;
    FILE *file = fopen(path.c_str(), "rb");
    if (!file)
        return data;
    data.resize(SAVE_SIZE + 1);
    data.resize(fread(&data[0], 1, data.size(), file));
    fclose(file);
    return data;
}

void WriteWhole(const std::string &path, const Bytes &data)
{
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file && (data.empty() || fwrite(&data[0], 1, data.size(), file) == data.size()) && fclose(file) == 0);
}

bool Exists(const std::string &path)
{
    return access(path.c_str(), F_OK) == 0;
}

Bytes ScriptBytes(int number)
{
    Bytes data(SCRIPT_BYTES);
    for (int i = 0; i < SCRIPT_BYTES; i++)
        data[i] = (unsigned char)(number + i * 37 + i / 251);
    return data;
}

FILE *Stream(s_native handle)
{
    return (FILE *)((u_native)handle << 1);
}

}  // namespace

uint32 CGenericGameStorage::ms_CheckSum;
char CGenericGameStorage::ms_SaveFileNameJustSaved[MAX_PATH];
char CGenericGameStorage::ms_LoadFileName[SAVE_FILE_NAME_LENGTH];
char CGenericGameStorage::ms_LoadFileNameWithPath[SAVE_FILE_NAME_LENGTH];
char CGenericGameStorage::ms_ValidSaveName[MAX_PATH];
char CGenericGameStorage::ms_BlockTagName[SAVE_BLOCK_TAG_LENGTH + 1] = "BLOCK";
uint8 *CGenericGameStorage::ms_WorkBuffer;
uint32 CGenericGameStorage::ms_WorkBufferPos;
uint32 CGenericGameStorage::ms_WorkBufferSize = SAVE_WORK_BUFFER_SIZE;
s_native CGenericGameStorage::ms_FileHandle;
UInt32 CGenericGameStorage::ms_FilePos;
UInt32 CGenericGameStorage::ms_FileSize;
bool CGenericGameStorage::ms_bFailed;
bool CGenericGameStorage::ms_bLoading;
bool JustLoadedDontFadeInYet;
bool StillToFadeOut;
void CGenericGameStorage::DoGameSpecificStuffBeforeSave() { beforeSaveCalls++; }
extern bool g_bPortLoadScriptCalledFade;
void CGenericGameStorage::DoGameSpecificStuffAfterSucessLoad()
{
    JustLoadedDontFadeInYet = true;
    StillToFadeOut = true;
    // Match the game's forced fade-out before the first script tick.
    TheCamera.Fade(0.0f, CCamera::FADE_OUT);
    const uint32 fadeCallsBefore = TheCamera.PortGetFadeCallCount();
    if (scriptCallsFadeOnLoad)
        TheCamera.Fade(0.5f, CCamera::FADE_OUT);
    g_bPortLoadScriptCalledFade =
        (TheCamera.PortGetFadeCallCount() != fadeCallsBefore);
    if (deactivateStarterOnLoad)
        CTheScripts::ScriptsArray[starterIndexForLoadHook].bActive = FALSE;
    if (advanceStarterOnLoad)
        CTheScripts::ScriptsArray[starterIndexForLoadHook].PCPointer += sizeof(Int16);
}

uint8 CGame::bMissionPackGame;
UInt8 CTheScripts::ScriptSpace[SIZE_SCRIPT_SPACE];
CRunningScript CTheScripts::ScriptsArray[NUM_SCRIPTS];
CRunningScript *CTheScripts::pActiveScripts;
multi_script_struct CTheScripts::MultiScriptArray[NUM_MULTI_SCRIPTS];
Bool8 CTheScripts::bScriptHasFadedOut;
UInt32 CTheScripts::MainScriptSize;
UInt32 CTheScripts::LargestMissionScriptSize;
Int16 CTheScripts::NumberOfMissionScripts;
Int16 CTheScripts::NumberOfExclusiveMissionScripts;
UInt32 CTheScripts::LargestNumberOfMissionScriptLocalVariables;
UInt32 CTheScripts::SavedScriptOffsetToLoaded(UInt32 Offset) { return Offset; }

CPlaceable::CPlaceable() {}
CPlaceable::~CPlaceable() {}
CMatrix::~CMatrix() {}
void CCam::Init() {}
CCamera::CCamera() { m_nPortFadeCallCount = 0; }
CCamera::~CCamera() {}
CCamera TheCamera;
Bool8 CCamera::GetFading() { return cameraFading; }
void CCamera::Fade(float, Int16 OutOrIn)
{
    m_nPortFadeCallCount++;
    if (OutOrIn == CCamera::FADE_IN)
        fadeInCalls++;
}
void PortBottomUiFollowPlayer() { followPlayerCalls++; }

static std::vector<CSaveSlotInfo> SaveList;
static std::vector<int32> SaveFilesFound;

static bool CompareSaveSlots(const CSaveSlotInfo &a, const CSaveSlotInfo &b)
{
    const SYSTEMTIME &ta = a.SaveTime, &tb = b.SaveTime;
    const WORD fa[] = {ta.wYear, ta.wMonth, ta.wDay, ta.wHour, ta.wMinute, ta.wSecond, ta.wMilliseconds};
    const WORD fb[] = {tb.wYear, tb.wMonth, tb.wDay, tb.wHour, tb.wMinute, tb.wSecond, tb.wMilliseconds};
    for (uint32 i = 0; i < sizeof(fa) / sizeof(fa[0]); i++)
    {
        if (fa[i] != fb[i])
            return fa[i] > fb[i];
    }
    return a.Slot < b.Slot;
}

int32 CGenericGameStorage::GetNumberOfSaves()
{
    return (int32)SaveList.size();
}

CSaveSlotInfo *CGenericGameStorage::GetSaveInList(int32 Entry)
{
    if (Entry < 0 || Entry >= (int32)SaveList.size())
        return NULL;
    return &SaveList[Entry];
}

CSaveSlotInfo *CGenericGameStorage::FindSaveSlot(int32 Slot)
{
    for (uint32 i = 0; i < SaveList.size(); i++)
    {
        if (SaveList[i].Slot == Slot)
            return &SaveList[i];
    }
    return NULL;
}

int CGenericGameStorage::GetSlot(int32 i)
{
    CSaveSlotInfo *pSave = FindSaveSlot(i);
    return pSave ? pSave->State : SLOT_FREE;
}

int32 CGenericGameStorage::GetFreeSaveSlot()
{
    int32 Slot = 0;
    for (uint32 i = 0; i < SaveFilesFound.size() && SaveFilesFound[i] <= Slot; i++)
    {
        if (SaveFilesFound[i] == Slot)
            Slot++;
    }
    return Slot;
}

void CGenericGameStorage::ClearSaveList()
{
    SaveList.clear();
    SaveFilesFound.clear();
}

void CGenericGameStorage::NoteSaveFile(int32 Slot)
{
    SaveFilesFound.insert(std::lower_bound(SaveFilesFound.begin(), SaveFilesFound.end(), Slot), Slot);
}

CSaveSlotInfo *CGenericGameStorage::AddSaveToList(int32 Slot)
{
    CSaveSlotInfo Save;
    memset(&Save, 0, sizeof(Save));
    Save.Slot = Slot;
    Save.State = SLOT_FILLED;
    SaveList.push_back(Save);
    return &SaveList.back();
}

void CGenericGameStorage::SortSaveList()
{
    std::sort(SaveList.begin(), SaveList.end(), CompareSaveSlots);
}

void CSimpleVariablesSaveStructure::Construct()
{
    memset(this, 0, sizeof(*this));
    m_MissionPackGame = CGame::bMissionPackGame;
    if (useMissionKeyName)
        CGenericGameStorage::MakeSaveMissionName((char *)m_MissionName, "ITBEG");
    else
        snprintf(m_MissionName, SAVE_MISSION_NAME_LENGTH, "Game %d", gameNumber);
    m_SaveTime.wYear = 2026;
    m_SaveTime.wMonth = 12;
    m_SaveTime.wDay = (WORD)gameNumber;
    m_bHasPlayerCheated = CCheat::m_bHasPlayerCheated;
    m_bTaxiNitroCheat = CCheat::IsCheatActive(CCheat::TAXINITRO_CHEAT);
    m_bPimpCheat = CCheat::IsCheatActive(CCheat::PIMP_CHEAT);
    m_GameClockHours = (UInt8)testGameClockHours;
    m_ForcedWeatherType = (UInt16)testForcedWeather;
    m_TimeScale = testTimeScale;
    m_PedZoom = ZOOM_ONE;
}
void CSimpleVariablesSaveStructure::Extract(uint32 &)
{
    CGame::bMissionPackGame = m_MissionPackGame;
    CCheat::m_bHasPlayerCheated = m_bHasPlayerCheated;
    testForcedWeather = (Int16)m_ForcedWeatherType;
    testTimeScale = m_TimeScale;
    if (m_bTaxiNitroCheat)
        CCheat::ActivateCheat(CCheat::TAXINITRO_CHEAT);
    if (m_bPimpCheat)
        CCheat::ActivateCheat(CCheat::PIMP_CHEAT);
    simpleVarsExtractCalls++;
}

void WriteScriptOpcode(UInt32 offset, UInt16 opcode)
{
    CTheScripts::ScriptSpace[offset] = (UInt8)(opcode & 0xFFu);
    CTheScripts::ScriptSpace[offset + 1u] = (UInt8)((opcode >> 8) & 0xFFu);
}

static const UInt32 TEST_SCRIPT_TABLES_BYTES = 2290u;

void CTheScripts::Save()
{
    if (useStructuredScriptBlock) {
        Int32 globalsBytes = GetExpectedGlobalVariablesSize();
        ScriptSpace[8] = (UInt8)gameNumber;
        CGenericGameStorage::SaveDataToWorkBuffer(&globalsBytes, sizeof(globalsBytes));
        CGenericGameStorage::SaveDataToWorkBuffer(ScriptSpace, globalsBytes);
        Bytes tables(TEST_SCRIPT_TABLES_BYTES, 0);
        CGenericGameStorage::SaveDataToWorkBuffer(&tables[0], (int32)tables.size());
        CGenericGameStorage::SaveDataToWorkBuffer(&MainScriptSize, sizeof(MainScriptSize));
        CGenericGameStorage::SaveDataToWorkBuffer(&LargestMissionScriptSize, sizeof(LargestMissionScriptSize));
        CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfMissionScripts, sizeof(NumberOfMissionScripts));
        CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfExclusiveMissionScripts,
                                                  sizeof(NumberOfExclusiveMissionScripts));
        CGenericGameStorage::SaveDataToWorkBuffer(&LargestNumberOfMissionScriptLocalVariables,
                                                  sizeof(LargestNumberOfMissionScriptLocalVariables));
        Int32 activeScripts = 0;
        CGenericGameStorage::SaveDataToWorkBuffer(&activeScripts, sizeof(activeScripts));
        return;
    }
    Bytes data = ScriptBytes(gameNumber);
    if (writeScriptWhole) {
        CGenericGameStorage::SaveDataToWorkBuffer(&data[0], SCRIPT_BYTES);
        return;
    }
    for (int done = 0; done < SCRIPT_BYTES; done += PIECE_BYTES)
        CGenericGameStorage::SaveDataToWorkBuffer(&data[done], PIECE_BYTES);
}
void CTheScripts::Load()
{
    scriptLoadCalls++;
    if (useStructuredScriptBlock) {
        const uint8 targetMissionPack = CGame::bMissionPackGame;
        const int precheck = PortPrecheckActiveBlockScriptsHeader(targetMissionPack);
        if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        if (targetMissionPack != 0) {
            char packScm[MAX_PATH];
            snprintf(packScm, sizeof(packScm), "%s/MPACK/MPACK%u/SCR.SCM",
                     userDirectory, (unsigned)targetMissionPack);
            if (!Exists(packScm) || simulateMissingPackGxt) {
                checkMissionPackValidCalls++;
                CGame::bMissionPackGame = 0;
                CGenericGameStorage::SetStorageFailed(true);
                return;
            }
        }

        // Simulate CTheScripts::Init() mutating globals only after header precheck passes.
        scriptInitCalls++;
        if (simulateInitReadFailure) {
            memset(ScriptSpace, 0, sizeof(ScriptSpace));
            MainScriptSize = 0;
            LargestMissionScriptSize = 0;
            NumberOfMissionScripts = 0;
            NumberOfExclusiveMissionScripts = 0;
            LargestNumberOfMissionScriptLocalVariables = 0;
        } else {
            Int32 diskGlobals = 0;
            UInt32 diskMain = 0;
            UInt32 diskMission = 0;
            Int16 diskNumMissions = 0;
            Int16 diskNumExclusive = 0;
            UInt32 diskLocals = 0;
            if (PortReadMainScriptHeaderFromDisk(targetMissionPack, &diskGlobals, &diskMain,
                                                 &diskMission, &diskNumMissions,
                                                 &diskNumExclusive, &diskLocals) ==
                PORT_SCRIPT_HEADER_OK) {
                memset(ScriptSpace, 0, sizeof(ScriptSpace));
                ScriptSpace[0] = 0x02;
                ScriptSpace[1] = 0x00;
                ScriptSpace[2] = 0x01;
                memcpy(&ScriptSpace[3], &diskGlobals, sizeof(diskGlobals));
                MainScriptSize = diskMain;
                LargestMissionScriptSize = diskMission;
                NumberOfMissionScripts = diskNumMissions;
                NumberOfExclusiveMissionScripts = diskNumExclusive;
                LargestNumberOfMissionScriptLocalVariables = diskLocals;
            } else {
                memset(&ScriptSpace[16], 0, 48);
            }
        }

        if (MainScriptSize == 0) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        if (simulatePostPrecheckScriptFail) {
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }

        Int32 globalsBytes = 0;
        CGenericGameStorage::LoadDataFromWorkBuffer(&globalsBytes, sizeof(globalsBytes));
        if (CGenericGameStorage::GetStorageFailed())
            return;
        if (MainScriptSize > 0 && globalsBytes != GetExpectedGlobalVariablesSize()) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        if (globalsBytes < 0 || (UInt32)globalsBytes > MainScriptSize) {
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        Bytes loadedGlobals((size_t)globalsBytes);
        if (globalsBytes > 0)
            CGenericGameStorage::LoadDataFromWorkBuffer(&loadedGlobals[0], globalsBytes);
        Bytes tables(TEST_SCRIPT_TABLES_BYTES);
        CGenericGameStorage::LoadDataFromWorkBuffer(&tables[0], (int32)tables.size());
        UInt32 savedMainSize = 0;
        UInt32 savedLargestMissionSize = 0;
        Int16 savedNumMissions = 0;
        Int16 savedNumExclusiveMissions = 0;
        UInt32 savedLargestMissionLocals = 0;
        CGenericGameStorage::LoadDataFromWorkBuffer(&savedMainSize, sizeof(savedMainSize));
        CGenericGameStorage::LoadDataFromWorkBuffer(&savedLargestMissionSize, sizeof(savedLargestMissionSize));
        CGenericGameStorage::LoadDataFromWorkBuffer(&savedNumMissions, sizeof(savedNumMissions));
        CGenericGameStorage::LoadDataFromWorkBuffer(&savedNumExclusiveMissions, sizeof(savedNumExclusiveMissions));
        CGenericGameStorage::LoadDataFromWorkBuffer(&savedLargestMissionLocals, sizeof(savedLargestMissionLocals));
        if (CGenericGameStorage::GetStorageFailed())
            return;
        if (MainScriptSize > 0 &&
            !MatchesLoadedScriptHeader(globalsBytes, savedMainSize, savedLargestMissionSize,
                                       savedNumMissions, savedNumExclusiveMissions,
                                       savedLargestMissionLocals)) {
            PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
            CGenericGameStorage::SetStorageFailed(true);
            return;
        }
        Int32 activeScripts = 0;
        CGenericGameStorage::LoadDataFromWorkBuffer(&activeScripts, sizeof(activeScripts));
        if (CGenericGameStorage::GetStorageFailed())
            return;
        if (globalsBytes > 8)
            loadedNumber = loadedGlobals[8];
        return;
    }
    Bytes data(SCRIPT_BYTES);
    CHECK(CGenericGameStorage::LoadDataFromWorkBuffer(&data[0], SCRIPT_BYTES));
    loadedNumber = data[0];
    CHECK(data == ScriptBytes(loadedNumber));
}
void CTheScripts::DoScriptSetupAfterPoolsHaveLoaded() {}

#define EMPTY_BLOCK(Owner) bool Owner::Save() { return true; } bool Owner::Load() { return true; }
bool CGarages::Save()
{
    savingRetryObservedInGarages = CGenericGameStorage::IsSavingMissionRetry();
    return true;
}
bool CGarages::Load() { return true; }
EMPTY_BLOCK(CGameLogic)
EMPTY_BLOCK(CPathFind)
EMPTY_BLOCK(CPickups)
EMPTY_BLOCK(CRestart)
EMPTY_BLOCK(CRadar)
EMPTY_BLOCK(CTheZones)
EMPTY_BLOCK(CGangs)
EMPTY_BLOCK(CTheCarGenerators)
EMPTY_BLOCK(CPlayerInfo)
Int32 CStats::StatTypesInt[MAX_INT_STATS];
Int32 CStats::FavoriteRadioStationList[14];
bool CStats::Save()
{
    if (mutateStatsOnSave) {
        StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT] +=
            StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT];
        StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT] = 0;
        FavoriteRadioStationList[0] = 777;
    }
    return true;
}
bool CStats::Load() { return true; }
EMPTY_BLOCK(CSetPieces)
EMPTY_BLOCK(CStreaming)
EMPTY_BLOCK(CPedType)
EMPTY_BLOCK(CTagManager)
EMPTY_BLOCK(CIplStore)
EMPTY_BLOCK(CShopping)
EMPTY_BLOCK(CGangWars)
EMPTY_BLOCK(CStuntJumpManager)
bool CEntryExitManager::Save() { return true; }
bool CEntryExitManager::Load()
{
    if (failEntryExitLoad)
    {
        char dummy[4];
        CGenericGameStorage::LoadDataFromWorkBuffer(dummy, sizeof(dummy));
        return false;
    }
    return true;
}
bool CAERadioTrackManager::Save() { return true; }
bool CAERadioTrackManager::Load()
{
    if (failRadioLoad)
    {
        char dummy[4];
        CGenericGameStorage::LoadDataFromWorkBuffer(dummy, sizeof(dummy));
        return false;
    }
    return true;
}
bool CPools::SavePedPool() { return true; }
bool CPools::LoadPedPool() { return true; }
bool CPools::SaveObjectPool() { return true; }
bool CPools::LoadObjectPool() { return true; }
bool C3dMarkers::SaveUser3dMarkers() { return true; }
bool C3dMarkers::LoadUser3dMarkers() { return true; }
void CStreaming::DeleteAllRwObjects() { deletedWorlds++; }
bool8 CCheat::m_bHasPlayerCheated;
bool8 CCheat::m_aCheatsActive[92];
char CCheat::m_CheatString[CHEAT_STRING_LEN];
CheatFunction CCheat::m_aCheatFunctions[92];
void CCheat::AddToCheatString(char NewChar)
{
    for (int i = CHEAT_STRING_LEN - 2; i >= 0; i--)
        m_CheatString[i + 1] = m_CheatString[i];
    m_CheatString[0] = NewChar;
    m_CheatString[CHEAT_STRING_LEN - 1] = '\0';
}
void CCheat::ResetCheats()
{
    resetCheatsCalls++;
    for (int i = 0; i < NUM_CHEATS; i++)
        m_aCheatsActive[i] = false;
    testForcedWeather = -1;
    testTimeScale = 1.0f;
    m_CheatString[0] = '\0';
    testPadCheatString[0] = '\0';
    m_bHasPlayerCheated = false;
}
struct CheatInspector : CCheat {
    static const char *CheatString() { return m_CheatString; }
};
void CPad::FixPadsAfterSave() {}
uint32 CKeyGen::GetKey(const char *) { return 0; }

CPathFind ThePaths;
CPlayerPedData::CPlayerPedData() {}
CPlayerPedData::~CPlayerPedData() {}
CPlayerInfo::CPlayerInfo() {}
CPlayerInfo CWorld::Players[WORLD_MAX_PLAYERS];
uint8 CWorld::PlayerInFocus;

void CData::Unload() {}
void CKeyArray::Unload() {}
CText::CText() {}
CText::~CText() {}
CText TheText;
char *CText::Get(const char *key)
{
    static char text[32];
    if (textLanguage == 1)
    {
        if (strcmp(key, "MONTH12") == 0)
            snprintf(text, sizeof(text), "MOIS12");
        else if (strcmp(key, "FEC_SLC") == 0)
            snprintf(text, sizeof(text), "ENDOMMAGE");
        else if (strcmp(key, "ITBEG") == 0)
            snprintf(text, sizeof(text), "Au debut");
        else
            snprintf(text, sizeof(text), "FR_%s", key);
    }
    else
    {
        if (strcmp(key, "ITBEG") == 0)
            snprintf(text, sizeof(text), "In the Beginning");
        else if (strcmp(key, "LATIN1") == 0)
            snprintf(text, sizeof(text), "Caf\x96");
        else if (strcmp(key, "LATBIG") == 0)
            snprintf(text, sizeof(text), "Misi\x96n numero uno alpha beta");
        else if (strcmp(key, "UTF8BIG") == 0)
            snprintf(text, sizeof(text), "A\xC3\xA9" "012345678901234567890");
        else
            snprintf(text, sizeof(text), "%s", key);
    }
    return text;
}
char *GxtCharToAsciiForSaveLoad(char *text) { return text; }
void AsciiToGxtChar(const char *text, char *output) { strcpy(output, text); }
void CMessages::InsertNumberInString(char *text, int32 number, int32, int32, int32, int32, int32, char *output)
{
    snprintf(output, SAVE_FILE_NAME_LENGTH, "%s %d", text, (int)number);
}

char CFileMgr::ms_rootDirName[FILEMGR_DIR_NAME_SIZE];
void CFileMgr::Initialise()
{
    snprintf(ms_rootDirName, sizeof(ms_rootDirName), "%s", testRootDirectory.c_str());
}

static const std::string &HandleName(s_native file)
{
    std::map<s_native, std::string>::const_iterator it = openNames.find(file);
    return it != openNames.end() ? it->second : openName;
}

s_native CFileMgr::OpenFile(const char *name, const char *mode)
{
    openName = HostPath(name);
    openedToRead += mode[0] == 'r';
    // A transient open failure fails silently in errno unless a fault sets it.
    if (Fails(OPERATION_OPEN, openName))
    {
        errno = EIO;
        return 0;
    }
    s_native handle = (s_native)((u_native)fopen(openName.c_str(), mode) >> 1);
    if (handle != 0)
        openNames[handle] = openName;
    return handle;
}
int32 CFileMgr::CloseFile(s_native file)
{
    openNames.erase(file);
    return fclose(Stream(file));
}
bool CFileMgr::Seek(s_native file, int32 offset, int32 origin) { return fseek(Stream(file), offset, origin); }
int32 CFileMgr::Read(s_native file, char *data, int32 size)
{
    const std::string &name = HandleName(file);
    if (Fails(OPERATION_READ, name))
        return 0;
    if (Fails(OPERATION_SHORT_READ, name))
        return size > 1 ? (int32)fread(data, 1, (size_t)(size - 1), Stream(file)) : 0;
    return (int32)fread(data, 1, size, Stream(file));
}
int32 CFileMgr::Write(s_native file, const char *data, int32 size)
{
    const std::string &name = HandleName(file);
    // A full card takes a part of the block.
    return (int32)fwrite(data, 1, Fails(OPERATION_WRITE, name) ? size / 2 : size, Stream(file));
}
int CFileMgr::GetErrorReadWrite(s_native file) { return ferror(Stream(file)); }
int32 CFileMgr::GetTotalSize(s_native file)
{
    const std::string &name = HandleName(file);
    if (Fails(OPERATION_SIZE_NEG, name))
        return -1;
    if (Fails(OPERATION_SIZE, name))
        return 0;
    struct stat info;
    return fstat(fileno(Stream(file)), &info) == 0 ? (int32)info.st_size : 0;
}

bool PortStatPath(const char *path, struct stat *info)
{
    statCalls++;
    std::string host = HostPath(path);
    if (Fails(OPERATION_STAT, host)) {
        errno = EIO;
        return false;
    }
    return stat(host.c_str(), info) == 0;
}

char *InitUserDirectories() { return userDirectory; }
const char *PortGameUserDirectory() { return userDirectory; }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
extern "C" char GxtErrorString[GXT_ERROR_STRING_LENGTH] = "";
extern "C" UInt16 foreign_table[128] = {0};

extern "C" BOOL WINAPI DeleteFileA(LPCSTR name) { return unlink(HostPath(name).c_str()) == 0; }
extern "C" BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags)
{
    return PortPersistReplace(HostPath(from).c_str(), HostPath(to).c_str(), (flags & MOVEFILE_WRITE_THROUGH) != 0);
}

namespace {

bool MatchWildcardNoCase(const char *pattern, const char *name)
{
    const char *star = NULL;
    const char *afterStar = NULL;
    while (*name) {
        if (*pattern == '*') {
            star = pattern++;
            afterStar = name;
        } else if (*pattern == '?' || tolower((unsigned char)*pattern) == tolower((unsigned char)*name)) {
            pattern++;
            name++;
        } else if (star) {
            pattern = star + 1;
            name = ++afterStar;
        } else {
            return false;
        }
    }
    while (*pattern == '*')
        pattern++;
    return *pattern == '\0';
}

struct HostFindHandle {
    std::vector<WIN32_FIND_DATAA> entries;
    size_t next;
};

}  // namespace

extern "C" HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA data)
{
    if (!pattern || !data)
        return INVALID_HANDLE_VALUE;
    std::string text = HostPath(pattern);
    size_t slash = text.find_last_of('/');
    std::string folder = slash == std::string::npos ? "." : text.substr(0, slash);
    std::string mask = slash == std::string::npos ? text : text.substr(slash + 1);
    DIR *dir = opendir(folder.c_str());
    if (!dir)
        return INVALID_HANDLE_VALUE;

    HostFindHandle *find = new HostFindHandle;
    find->next = 0;
    while (struct dirent *entry = readdir(dir)) {
        if (!MatchWildcardNoCase(mask.c_str(), entry->d_name))
            continue;
        WIN32_FIND_DATAA item;
        memset(&item, 0, sizeof(item));
        std::string full = folder + "/" + entry->d_name;
        struct stat info;
        if (stat(full.c_str(), &info) == 0 && S_ISDIR(info.st_mode))
            item.dwFileAttributes = FILE_ATTRIBUTE_DIRECTORY;
        else
            item.dwFileAttributes = FILE_ATTRIBUTE_NORMAL;
        snprintf(item.cFileName, sizeof(item.cFileName), "%s", entry->d_name);
        find->entries.push_back(item);
    }
    closedir(dir);
    if (find->entries.empty()) {
        delete find;
        return INVALID_HANDLE_VALUE;
    }
    *data = find->entries[find->next++];
    return (HANDLE)find;
}

extern "C" BOOL WINAPI FindNextFileA(HANDLE object, LPWIN32_FIND_DATAA data)
{
    if (!object || object == INVALID_HANDLE_VALUE || !data)
        return FALSE;
    HostFindHandle *find = (HostFindHandle *)object;
    if (find->next >= find->entries.size())
        return FALSE;
    *data = find->entries[find->next++];
    return TRUE;
}

extern "C" BOOL WINAPI FindClose(HANDLE object)
{
    if (!object || object == INVALID_HANDLE_VALUE)
        return FALSE;
    delete (HostFindHandle *)object;
    return TRUE;
}

// The work buffer is the only block taken this way: a full heap has room for it in the reserve alone.
void *operator new[](size_t size, const std::nothrow_t &) noexcept
{
    return heapFull && reserveHeld ? NULL : malloc(size);
}
void operator delete[](void *memory) noexcept { free(memory); }
void operator delete[](void *memory, size_t) noexcept { free(memory); }

bool PortMemoryReserveRelease()
{
    bool held = reserveHeld;
    reserveHeld = false;
    return held;
}
void PortMemoryReserveRefill(bool (*)(void *), bool (*)(void *)) { reserveHeld = true; }

namespace {

bool Save(int slot, int number)
{
    gameNumber = number;
    return PcSaveHelper.SaveSlot(slot) == NO_ERR_SUCCESS;
}

bool Lists(int slot, const char *name)
{
    return CGenericGameStorage::GetSlot(slot) == SLOT_FILLED &&
           strcmp(CGenericGameStorage::GetNameOfSavedGame(slot), name) == 0;
}

bool ListsFree(int slot)
{
    return CGenericGameStorage::GetSlot(slot) == SLOT_FREE;
}

bool IsChecked(int slot)
{
    CSaveSlotInfo *pSave = CGenericGameStorage::FindSaveSlot(slot);
    return pSave && pSave->bChecked;
}

// Changes one byte in the middle of a save, which its checksum notices.
void Damage(int slot)
{
    Bytes data = ReadWhole(SlotPath(slot));
    data[data.size() / 2] ^= 0x55;
    WriteWhole(SlotPath(slot), data);
}

void Clear()
{
    fault.operation = OPERATION_NONE;
    heapFull = false;
    reserveHeld = true;
    PcSaveHelper.InvalidateSlotCache();
    DIR *dir = opendir(userDirectory);
    if (dir) {
        std::vector<std::string> names;
        while (struct dirent *entry = readdir(dir)) {
            if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
                names.push_back(entry->d_name);
        }
        closedir(dir);
        for (size_t i = 0; i < names.size(); i++) {
            std::string full = std::string(userDirectory) + "/" + names[i];
            if (unlink(full.c_str()) != 0)
                rmdir(full.c_str());
        }
    }
    PcSaveHelper.PopulateSlotInfo();
    CHECK(CGenericGameStorage::GetNumberOfSaves() == 0);
}

// Three saves, the listing of which has read every file.
void SaveThree()
{
    Clear();
    for (int slot = 0; slot < 3; slot++)
        CHECK(Save(slot, slot + 1));
}

void CheckSaveListLoad()
{
    SaveThree();
    CHECK(ReadWhole(SlotPath(0)).size() == SAVE_SIZE);
    CHECK(!Exists(SlotPath(0, ".tmp")) && !Exists(SlotPath(0, ".bak")));
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3") && ListsFree(3) && ListsFree(7));
    CHECK(strcmp(GetSavedGameDateAndTime(1), "02 MONTH12 2026 00:00:00") == 0);
    CHECK(IsChecked(0) && IsChecked(1) && IsChecked(2));

    // A second listing makes no card open calls for cached checked slots.
    openedToRead = 0;
    statCalls = 0;
    PcSaveHelper.PopulateSlotInfo();
    PcSaveHelper.RetryUnreadSlots();
    CHECK(statCalls == 3);
    CHECK(openedToRead == 0);
    CHECK(Lists(1, "Game 2"));
    CHECK(ListsFree(3) && ListsFree(7));
    CHECK(openedToRead == 0);

    // Saving one slot re-reads only that slot's header and checksum on the next listing.
    CHECK(Save(1, 5));
    openedToRead = 0;
    statCalls = 0;
    PcSaveHelper.PopulateSlotInfo();
    CHECK(statCalls == 3);
    CHECK(openedToRead == 1);
    CHECK(Lists(1, "Game 5"));
    CHECK(openedToRead == 2);

    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(2));
    CHECK(deletedWorlds == 1);
    bool wrongVersion;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(loadedNumber == 3);
}

void CheckUnlimitedSlotsAndGaps()
{
    Clear();
    CHECK(Save(0, 1));
    CHECK(Save(2, 3));
    CHECK(Save(8, 9));
    CHECK(Save(14, 15));

    PcSaveHelper.PopulateSlotInfo();
    CHECK(CGenericGameStorage::GetNumberOfSaves() == 4);
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 1);
    CHECK(CGenericGameStorage::GetSaveInList(0)->Slot == 14);
    CHECK(CGenericGameStorage::GetSaveInList(1)->Slot == 8);
    CHECK(CGenericGameStorage::GetSaveInList(2)->Slot == 2);
    CHECK(CGenericGameStorage::GetSaveInList(3)->Slot == 0);
    CHECK(Lists(0, "Game 1") && Lists(2, "Game 3") && Lists(8, "Game 9") && Lists(14, "Game 15"));
    CHECK(ListsFree(1) && ListsFree(9) && ListsFree(13));
    CHECK(strcmp(GetSavedGameDateAndTime(8), "09 MONTH12 2026 00:00:00") == 0);
    CHECK(strcmp(GetSavedGameDateAndTime(14), "15 MONTH12 2026 00:00:00") == 0);

    // Filling the gap at slot 1 advances GetFreeSaveSlot past slot 2 to slot 3.
    CHECK(Save(1, 2));
    PcSaveHelper.PopulateSlotInfo();
    CHECK(CGenericGameStorage::GetNumberOfSaves() == 5);
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 3);
    CHECK(Lists(1, "Game 2"));
    CHECK(IsChecked(1));

    // Re-listing and drawing all slots > 8 hits the cache without opening any files.
    openedToRead = 0;
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3") && Lists(8, "Game 9") && Lists(14, "Game 15"));
    CHECK(openedToRead == 0);

    // Loading a high slot (> 8) succeeds.
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(14));
    CHECK(deletedWorlds == 1);
    bool wrongVersion = false;
    loadedNumber = 0;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(loadedNumber == 15);

    // Deleting a high slot removes GTASAsf15.b and leaves lower slots intact.
    CHECK(PcSaveHelper.DeleteSlot(14));
    CHECK(!Exists(SlotPath(14)));
    PcSaveHelper.PopulateSlotInfo();
    CHECK(CGenericGameStorage::GetNumberOfSaves() == 4);
    CHECK(ListsFree(14));
    CHECK(Lists(8, "Game 9"));

    // Occupying slots 0..8 advances GetFreeSaveSlot to slot 9 (GTASAsf10.b).
    for (int slot = 3; slot < 8; slot++)
        CHECK(Save(slot, slot + 1));
    PcSaveHelper.PopulateSlotInfo();
    CHECK(CGenericGameStorage::GetNumberOfSaves() == 9);
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 9);
}

void CheckGoodSaveAfterDamaged()
{
    SaveThree();
    Damage(1);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "FEC_SLC 2") && Lists(2, "Game 3"));
    CHECK(IsChecked(1));

    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(CGenericGameStorage::CheckSlotDataValid(2));
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));

    // Real damage is remembered, so the menu does not read the file again.
    openedToRead = 0;
    PcSaveHelper.PopulateSlotInfo();
    PcSaveHelper.RetryUnreadSlots();
    CHECK(openedToRead == 0);
    CHECK(Lists(1, "FEC_SLC 2"));
    CHECK(openedToRead == 0);
}

// A persistent transient failure leaves the slot unchecked and recovers once the fault clears.
void CheckPassingFailure(Operation operation, int after, int times, bool byMenuPage)
{
    SaveThree();
    SetFault(operation, "GTASAsf2.b", after, times);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "FEC_SLC 2") && Lists(2, "Game 3") && ListsFree(3));
    CHECK(!IsChecked(1));
    fault.operation = OPERATION_NONE;
    if (byMenuPage)
        PcSaveHelper.RetryUnreadSlots();
    else
        PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3") && ListsFree(3));
    CHECK(IsChecked(1));
    openedToRead = 0;
    PcSaveHelper.RetryUnreadSlots();
    CHECK(openedToRead == 0);
}

void CheckPassingFailures()
{
    for (int page = 0; page < 2; page++) {
        // Persistent header read, work-buffer read, open, and size failures leave bChecked false until retry.
        CheckPassingFailure(OPERATION_READ, 0, 8, page != 0);
        for (int read = 1; read < 5; read++)
            CheckPassingFailure(OPERATION_READ, read, 8, page != 0);
        CheckPassingFailure(OPERATION_OPEN, 0, 8, page != 0);
        CheckPassingFailure(OPERATION_OPEN, 1, 8, page != 0);
        CheckPassingFailure(OPERATION_SIZE, 0, 8, page != 0);
    }

    // A single transient header read failure in listing recovers immediately on first CheckSlot retry.
    SaveThree();
    SetFault(OPERATION_READ, "GTASAsf2.b", 0, 1);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(fault.times == 0);
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3"));
    CHECK(IsChecked(1));

    // A single transient work-buffer read failure during CheckSlot recovers on internal retry.
    SaveThree();
    SetFault(OPERATION_READ, "GTASAsf2.b", 2, 1);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3"));
    CHECK(fault.times == 0);
    CHECK(IsChecked(1));

    // A slot listed as damaged after persistent read errors recovers even on direct CheckSlot re-call.
    SaveThree();
    SetFault(OPERATION_READ, "GTASAsf2.b", 2, 4);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(1, "FEC_SLC 2"));
    CHECK(!IsChecked(1));
    CHECK(Lists(1, "Game 2"));
    CHECK(IsChecked(1));
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
}

void CheckUnknownSlotIsNotFree()
{
    SaveThree();
    // The state of the file stays unknown: its content tells what the slot holds.
    SetFault(OPERATION_STAT, "GTASAsf2.b", 0, 2);
    PcSaveHelper.PopulateSlotInfo();
    fault.operation = OPERATION_NONE;
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3") && ListsFree(3));
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 3);

    // Neither the state nor the content can be read: slot stays listed and unavailable for new saves.
    SaveThree();
    SetFault(OPERATION_STAT, "GTASAsf2.b", 0, 4);
    PcSaveHelper.PopulateSlotInfo();
    SetFault(OPERATION_OPEN, "GTASAsf2.b", 0, 4);
    CHECK(Lists(1, "FEC_SLC 2") && Lists(2, "Game 3") && ListsFree(3));
    CHECK(!IsChecked(1));
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 3);
    fault.operation = OPERATION_NONE;
    PcSaveHelper.RetryUnreadSlots();
    CHECK(Lists(1, "Game 2"));
    CHECK(IsChecked(1));

    // Removing the file frees the slot again.
    CHECK(unlink(SlotPath(1).c_str()) == 0);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(ListsFree(1));
    CHECK(CGenericGameStorage::GetFreeSaveSlot() == 1);
}

void CheckFullHeap()
{
    SaveThree();
    heapFull = true;
    CHECK(Save(1, 7));
    CHECK(reserveHeld);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 7") && Lists(2, "Game 3"));
    CHECK(reserveHeld);
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    bool wrongVersion;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(loadedNumber == 7);
    CHECK(reserveHeld);
}

void CheckLoadReadFailures()
{
    SaveThree();
    PcSaveHelper.PopulateSlotInfo();

    // A single transient read failure during check or load succeeds after retry.
    SetFault(OPERATION_READ, "GTASAsf2.b", 0, 1);
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(fault.times == 0);
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    bool wrongVersion = false;
    loadedNumber = 0;
    SetFault(OPERATION_READ, "GTASAsf2.b", 0, 1);
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(fault.times == 0);
    CHECK(loadedNumber == 2);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    // Persistent read failures are never misclassified as a corrupt save file.
    SetFault(OPERATION_READ, "GTASAsf2.b", 0, 4);
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(fault.times == 0);
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);

    SetFault(OPERATION_READ, "GTASAsf2.b", 0, 4);
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(fault.times == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);

    // A single transient open failure retries; persistent open failures report open error.
    SetFault(OPERATION_OPEN, "GTASAsf2.b", 0, 1);
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(fault.times == 0);
    CHECK(deletedWorlds == 1);

    SetFault(OPERATION_OPEN, "GTASAsf2.b", 0, 4);
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(fault.times == 0);
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_OPEN_ERR);
}

void CheckFailedSaveKeepsOldOne()
{
    SaveThree();
    const Bytes old = ReadWhole(SlotPath(1));
    int writes = 0;
    for (;; writes++) {
        SetFault(OPERATION_WRITE, "GTASAsf2.b.tmp", writes);
        if (Save(1, 9))
            break;
        CHECK(ReadWhole(SlotPath(1)) == old);
        CHECK(!Exists(SlotPath(1, ".tmp")) && !Exists(SlotPath(1, ".bak")));
        PcSaveHelper.PopulateSlotInfo();
        CHECK(Lists(1, "Game 2"));
    }
    CHECK(writes == 4);
    SetFault(OPERATION_OPEN, "GTASAsf3.b.tmp");
    CHECK(!Save(2, 9));
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(1, "Game 9") && Lists(2, "Game 3"));
}

void CheckLanguageRefresh()
{
    textLanguage = 0;
    SaveThree();
    Damage(1);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "FEC_SLC 2") && Lists(2, "Game 3"));
    CHECK(strcmp(GetSavedGameDateAndTime(0), "01 MONTH12 2026 00:00:00") == 0);

    // Changing language invalidates cached month names and damaged-slot labels.
    textLanguage = 1;
    PcSaveHelper.InvalidateSlotCache();
    PcSaveHelper.RetryUnreadSlots();
    CHECK(Lists(0, "Game 1") && Lists(1, "ENDOMMAGE 2") && Lists(2, "Game 3"));
    CHECK(strcmp(GetSavedGameDateAndTime(0), "01 MOIS12 2026 00:00:00") == 0);
    textLanguage = 0;

    // Key-tagged saves resolve their mission title in the active language.
    Clear();
    useMissionKeyName = true;
    CHECK(Save(0, 1));
    useMissionKeyName = false;
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "In the Beginning"));
    textLanguage = 1;
    PcSaveHelper.InvalidateSlotCache();
    PcSaveHelper.RetryUnreadSlots();
    CHECK(Lists(0, "Au debut"));
    textLanguage = 0;
}

void CheckReportErrorBlocks()
{
    // Trigger GenericLoad failure inside BLOCK_ENTRYEXIT and BLOCK_RADIO to exercise ReportError.
    SaveThree();
    bool wrongVersion = false;
    failEntryExitLoad = true;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    failEntryExitLoad = false;

    failRadioLoad = true;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    failRadioLoad = false;
}

void CheckBackupIsPutBack()
{
    SaveThree();
    CHECK(rename(SlotPath(1).c_str(), SlotPath(1, ".bak").c_str()) == 0);
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3"));

    // Force a fresh card probe after simulating an external crash between renames.
    CHECK(rename(SlotPath(1).c_str(), SlotPath(1, ".bak").c_str()) == 0);
    PcSaveHelper.InvalidateSlotCache();
    SetFault(OPERATION_STAT, "GTASAsf2.b");
    PcSaveHelper.PopulateSlotInfo();
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(1, "Game 2"));
    CHECK(Exists(SlotPath(1)) && !Exists(SlotPath(1, ".bak")));

    // Recovery triggered by a failing open must rescan and list restored backups.
    SaveThree();
    CHECK(rename(SlotPath(0).c_str(), SlotPath(0, ".bak").c_str()) == 0);
    CHECK(rename(SlotPath(1).c_str(), SlotPath(1, ".bak").c_str()) == 0);
    PcSaveHelper.InvalidateSlotCache();
    SetFault(OPERATION_OPEN, "GTASAsf3.b", 0, 1);
    PcSaveHelper.PopulateSlotInfo();
    fault.operation = OPERATION_NONE;
    CHECK(Lists(0, "Game 1") && Lists(1, "Game 2") && Lists(2, "Game 3"));
    CHECK(Exists(SlotPath(0)) && !Exists(SlotPath(0, ".bak")));
    CHECK(Exists(SlotPath(1)) && !Exists(SlotPath(1, ".bak")));
}

void CheckMissionRetrySnapshotRoundTrip()
{
    Clear();
    PortMissionRetryClearSnapshot();
    beforeSaveCalls = 0;
    fadeInCalls = 0;
    followPlayerCalls = 0;
    CTheScripts::bScriptHasFadedOut = FALSE;
    memset(CTheScripts::ScriptsArray, 0, sizeof(CTheScripts::ScriptsArray));
    memset(CTheScripts::MultiScriptArray, 0, sizeof(CTheScripts::MultiScriptArray));
    CTheScripts::pActiveScripts = NULL;

    // Seed manual slot 1 to confirm mission retry capture never touches GTASAsf1.b.
    gameNumber = 3;
    CHECK(PcSaveHelper.SaveSlot(0) == NO_ERR_SUCCESS);
    const Bytes manualBefore = ReadWhole(SlotPath(0));
    const int beforeSaveAfterManual = beforeSaveCalls;

    // Capture a pre-mission retry snapshot for starter thread slot 5.
    gameNumber = 9;
    PortMissionRetryMeta meta;
    memset(&meta, 0, sizeof(meta));
    meta.missionId = 18u;
    meta.seekPosition = 0x44000u;
    CTheScripts::MultiScriptArray[meta.missionId].StartOfScriptIndex =
        (Int32)meta.seekPosition;
    meta.starterThreadPcOffset = 0x12040u;
    meta.starterThreadIndex = 5u;
    meta.starterThreadBaseOffset = 0u;
    memcpy(meta.starterThreadName, "smoke1\0\0", 8);
    meta.flags = 0u;

    // Seed live stats to verify retry capture restores mutations on success and failure.
    CStats::StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT] = 7;
    CStats::StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT] = 42;
    CStats::FavoriteRadioStationList[0] = 123;
    mutateStatsOnSave = true;
    savingRetryObservedInGarages = false;
    CHECK(!CGenericGameStorage::IsSavingMissionRetry());

    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    CHECK(savingRetryObservedInGarages);
    CHECK(!CGenericGameStorage::IsSavingMissionRetry());
    CHECK(CStats::StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT] == 7);
    CHECK(CStats::StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT] == 42);
    CHECK(CStats::FavoriteRadioStationList[0] == 123);
    CHECK(beforeSaveCalls == beforeSaveAfterManual);
    CHECK(ReadWhole(SlotPath(0)) == manualBefore);
    {
        char retryPathCheck[260];
        CHECK(PortMissionRetryBuildPath(retryPathCheck, sizeof(retryPathCheck)));
        FILE *f = fopen(retryPathCheck, "rb");
        CHECK(f != NULL);
        if (f) {
            CHECK(fseek(f, (long)(sizeof(PortMissionRetryHeader) + 180000u), SEEK_SET) == 0);
            unsigned char pad[256];
            CHECK(fread(pad, 1, sizeof(pad), f) == sizeof(pad));
            bool allZero = true;
            for (size_t i = 0; i < sizeof(pad); i++) {
                if (pad[i] != 0)
                    allZero = false;
            }
            CHECK(allZero);
            fclose(f);
        }
    }

    // Failed retry capture still restores live kill and favorite radio stats.
    SetFault(OPERATION_WRITE, "retry.bin.tmp", 0, 1);
    CHECK(!CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    fault.operation = OPERATION_NONE;
    CHECK(CStats::StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT] == 7);
    CHECK(CStats::StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT] == 42);
    CHECK(CStats::FavoriteRadioStationList[0] == 123);
    mutateStatsOnSave = false;

    PortMissionRetryOnCaptureSuccess(meta.missionId);
    CHECK(PortMissionRetryAvailable());

    // Simulate active starter thread advanced past command before retry load.
    WriteScriptOpcode(meta.starterThreadPcOffset,
                      (UInt16)COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL);
    CRunningScript &starter = CTheScripts::ScriptsArray[5];
    starter.bActive = TRUE;
    starter.bIsThisAStreamedScript = FALSE;
    starter.ScriptBrainType = -1;
    memcpy(starter.ScriptName, "smoke1\0\0", 8);
    starter.BaseAddressOfThisScript = CTheScripts::ScriptSpace;
    starter.PCPointer = CTheScripts::ScriptSpace + 0x12050u;
    starter.ActivateTime = 99999u;
    CTheScripts::pActiveScripts = &starter;
    starterIndexForLoadHook = 5u;
    deactivateStarterOnLoad = false;
    advanceStarterOnLoad = false;

    // Arm and execute GenericLoad from retry.bin when the script sets its own fade.
    cameraFading = true;
    scriptCallsFadeOnLoad = true;
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    loadedNumber = 0;
    bool wrongVersion = false;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 9);
    CHECK(starter.PCPointer == CTheScripts::ScriptSpace + meta.starterThreadPcOffset);
    CHECK(starter.ActivateTime == 0u);
    CHECK(PortMissionRetryIsReplaying());
    CHECK(!JustLoadedDontFadeInYet && !StillToFadeOut);
    CHECK(fadeInCalls == 0);
    CHECK(followPlayerCalls == 1);
    CHECK(PortMissionRetryConsumeReplayLaunch(meta.missionId));
    CHECK(!PortMissionRetryIsReplaying());

    // Even when the post-load fade-out leaves GetFading() true, force fade-in if scripts stayed silent.
    cameraFading = true;
    scriptCallsFadeOnLoad = false;
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(fadeInCalls == 1);
    CHECK(followPlayerCalls == 2);
    CHECK(PortMissionRetryConsumeReplayLaunch(meta.missionId));

    char retryPath[260];
    CHECK(PortMissionRetryBuildPath(retryPath, sizeof(retryPath)));

    // Wrong opcode at starterThreadPcOffset rejects the snapshot cleanly.
    WriteScriptOpcode(meta.starterThreadPcOffset, (UInt16)COMMAND_NOP);
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));
    WriteScriptOpcode(meta.starterThreadPcOffset,
                      (UInt16)COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL);

    // Truncated opcode slot at SIZE_MAIN_SCRIPT - 1 rejects the snapshot cleanly.
    {
        PortMissionRetryMeta edgeMeta = meta;
        edgeMeta.starterThreadPcOffset = (uint32_t)(SIZE_MAIN_SCRIPT - 1u);
        CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(edgeMeta));
        PortMissionRetryOnCaptureSuccess(edgeMeta.missionId);
        CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(!PortMissionRetryAvailable());
        CHECK(!Exists(retryPath));
    }

    // Replaying clears if the starter dies or advances past its launch opcode during post-load script tick.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);
    deactivateStarterOnLoad = true;
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryIsReplaying());
    deactivateStarterOnLoad = false;
    starter.bActive = TRUE;

    advanceStarterOnLoad = true;
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryIsReplaying());
    advanceStarterOnLoad = false;

    // Restore valid snapshot for subsequent failure-path checks.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);

    // Corrupting retry.bin makes GenericLoad reject cleanly and clear snapshot.
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    {
        FILE *f = fopen(retryPath, "r+b");
        CHECK(f != NULL);
        if (f) {
            CHECK(fseek(f, 128L, SEEK_SET) == 0);
            int ch = fgetc(f);
            CHECK(fseek(f, 128L, SEEK_SET) == 0);
            CHECK(fputc(ch ^ 0xFF, f) != EOF);
            CHECK(fclose(f) == 0);
        }
    }
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));
    // Swapping retry.bin on disk to a different missionId after arming fails GenericLoad cleanly.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    {
        PortMissionRetryMeta staleMeta = meta;
        staleMeta.missionId = 99u;
        CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(staleMeta));
    }
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));

    // Mismatched mission table seekPosition rejects the snapshot cleanly.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CTheScripts::MultiScriptArray[meta.missionId].StartOfScriptIndex =
        (Int32)(meta.seekPosition + 4u);
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));
    CTheScripts::MultiScriptArray[meta.missionId].StartOfScriptIndex =
        (Int32)meta.seekPosition;

    // Mismatched starterThreadIndex fails without falling back to a name scan.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);
    CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
    CRunningScript &otherStarter = CTheScripts::ScriptsArray[6];
    memset(&otherStarter, 0, sizeof(otherStarter));
    otherStarter.bActive = TRUE;
    otherStarter.bIsThisAStreamedScript = FALSE;
    otherStarter.ScriptBrainType = -1;
    memcpy(otherStarter.ScriptName, "smoke1\0\0", 8);
    otherStarter.BaseAddressOfThisScript = CTheScripts::ScriptSpace;
    otherStarter.PCPointer = CTheScripts::ScriptSpace + 0x12050u;
    otherStarter.ActivateTime = 99999u;
    starter.bActive = FALSE;
    CTheScripts::pActiveScripts = &otherStarter;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));
    otherStarter.bActive = FALSE;
    starter.bActive = TRUE;
    CTheScripts::pActiveScripts = &starter;

    // Manual safehouse save clears any leftover pre-save retry.bin snapshot and leaves IsSavingMissionRetry false.
    CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
    PortMissionRetryOnCaptureSuccess(meta.missionId);
    CHECK(PortMissionRetryAvailable());
    CHECK(Exists(retryPath));
    savingRetryObservedInGarages = true;
    writeScriptWhole = true;
    CHECK(PcSaveHelper.SaveSlot(1) == NO_ERR_SUCCESS);
    writeScriptWhole = false;
    CHECK(!savingRetryObservedInGarages);
    CHECK(!PortMissionRetryAvailable());
    CHECK(!Exists(retryPath));
    CHECK(ReadWhole(SlotPath(0)) == manualBefore);
    loadedNumber = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(loadedNumber == 9);
    PortMissionRetryClearSnapshot();
}

void CheckSaveMissionNameTextUtf8()
{
    textLanguage = 0;
    foreign_table[0xE9 - 0x80] = 0x96;

    char raw[SAVE_MISSION_NAME_SIZE];
    char out[SAVE_FILE_NAME_LENGTH];

    // Legacy 1-byte Latin-1 text under a key-tagged save name converts to UTF-8.
    CGenericGameStorage::MakeSaveMissionName(raw, "LATIN1");
    CGenericGameStorage::SaveMissionNameText(raw, out, (int32)sizeof(out));
    CHECK(strcmp(out, "Caf\xC3\xA9") == 0);

    // Long legacy Latin-1 key text converts to UTF-8 and truncates at 18 chars plus "...".
    CGenericGameStorage::MakeSaveMissionName(raw, "LATBIG");
    CGenericGameStorage::SaveMissionNameText(raw, out, (int32)sizeof(out));
    CHECK(strcmp(out, "Misi\xC3\xA9n numero uno ...") == 0);

    // Valid UTF-8 text truncates cleanly on codepoint boundaries within tight buffers.
    CGenericGameStorage::MakeSaveMissionName(raw, "UTF8BIG");
    CGenericGameStorage::SaveMissionNameText(raw, out, (int32)sizeof(out));
    CHECK(strcmp(out, "A\xC3\xA9" "0123456789012345...") == 0);

    char tight[6];
    memset(tight, 0x5A, sizeof(tight));
    CGenericGameStorage::SaveMissionNameText(raw, tight, (int32)sizeof(tight));
    CHECK(strcmp(tight, "A...") == 0);

    foreign_table[0xE9 - 0x80] = 0;
}

struct ScriptDatasetProfile {
    Int32 globalsBytes;
    UInt32 mainSize;
    UInt32 largestMissionSize;
    Int16 numMissions;
    Int16 numExclusiveMissions;
    UInt32 largestMissionLocals;
};

void ConfigureLoadedScript(const ScriptDatasetProfile &profile)
{
    memset(CTheScripts::ScriptSpace, 0, sizeof(CTheScripts::ScriptSpace));
    CTheScripts::ScriptSpace[0] = 0x02;
    CTheScripts::ScriptSpace[1] = 0x00;
    CTheScripts::ScriptSpace[2] = 0x01;
    memcpy(&CTheScripts::ScriptSpace[3], &profile.globalsBytes, sizeof(profile.globalsBytes));
    CTheScripts::MainScriptSize = profile.mainSize;
    CTheScripts::LargestMissionScriptSize = profile.largestMissionSize;
    CTheScripts::NumberOfMissionScripts = profile.numMissions;
    CTheScripts::NumberOfExclusiveMissionScripts = profile.numExclusiveMissions;
    CTheScripts::LargestNumberOfMissionScriptLocalVariables = profile.largestMissionLocals;
}

void ResetLoadedScriptState()
{
    useStructuredScriptBlock = false;
    CGame::bMissionPackGame = 0;
    CTheScripts::MainScriptSize = 0;
    CTheScripts::LargestMissionScriptSize = 0;
    CTheScripts::NumberOfMissionScripts = 0;
    CTheScripts::NumberOfExclusiveMissionScripts = 0;
    CTheScripts::LargestNumberOfMissionScriptLocalVariables = 0;
}

void CheckScriptDataSetMismatchRejection()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};
    const ScriptDatasetProfile ps2Profile = {43792, 196586u, 68437u, 151, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;

    // Create a PC save in slot 0 and a PS2 save in slot 1.
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));
    ConfigureLoadedScript(ps2Profile);
    CHECK(Save(1, 22));

    // Both saves list normally and pass checksum validation without appearing corrupt.
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 11") && Lists(1, "Game 22"));
    CHECK(IsChecked(0) && IsChecked(1));
    CHECK(strcmp(GetSavedGameDateAndTime(0), "11 MONTH12 2026 00:00:00") == 0);
    CHECK(strcmp(GetSavedGameDateAndTime(1), "22 MONTH12 2026 00:00:00") == 0);

    // PS2-on-PS2 succeeds in both CheckSlotDataValid and GenericLoad.
    deletedWorlds = 0;
    loadedNumber = 0;
    bool wrongVersion = true;
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 22);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    // PC-on-PS2 fails Stage 1 without deleting the world and keeps the slot non-corrupt.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    PcSaveHelper.InvalidateSlotCache();
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 11") && Lists(1, "Game 22"));
    CHECK(IsChecked(0) && IsChecked(1));

    // PC-on-PC succeeds in both CheckSlotDataValid and GenericLoad.
    ConfigureLoadedScript(pcProfile);
    deletedWorlds = 0;
    loadedNumber = 0;
    wrongVersion = true;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 11);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    // PS2-on-PC fails Stage 1 without deleting the world and keeps the slot non-corrupt.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    PcSaveHelper.InvalidateSlotCache();
    PcSaveHelper.PopulateSlotInfo();
    CHECK(Lists(0, "Game 11") && Lists(1, "Game 22"));
    CHECK(IsChecked(0) && IsChecked(1));

    // Verify Stage 1 and direct Stage 2 GenericLoad reject every individual header field mismatch.
    const ScriptDatasetProfile fieldVariants[] = {
        {pcProfile.globalsBytes + 16, pcProfile.mainSize, pcProfile.largestMissionSize,
         pcProfile.numMissions, pcProfile.numExclusiveMissions, pcProfile.largestMissionLocals},
        {pcProfile.globalsBytes, pcProfile.mainSize + 4u, pcProfile.largestMissionSize,
         pcProfile.numMissions, pcProfile.numExclusiveMissions, pcProfile.largestMissionLocals},
        {pcProfile.globalsBytes, pcProfile.mainSize, pcProfile.largestMissionSize + 2u,
         pcProfile.numMissions, pcProfile.numExclusiveMissions, pcProfile.largestMissionLocals},
        {pcProfile.globalsBytes, pcProfile.mainSize, pcProfile.largestMissionSize,
         (Int16)(pcProfile.numMissions + 1), pcProfile.numExclusiveMissions, pcProfile.largestMissionLocals},
        {pcProfile.globalsBytes, pcProfile.mainSize, pcProfile.largestMissionSize,
         pcProfile.numMissions, (Int16)(pcProfile.numExclusiveMissions + 1), pcProfile.largestMissionLocals},
        {pcProfile.globalsBytes, pcProfile.mainSize, pcProfile.largestMissionSize,
         pcProfile.numMissions, pcProfile.numExclusiveMissions, pcProfile.largestMissionLocals + 4u},
    };
    for (size_t i = 0; i < sizeof(fieldVariants) / sizeof(fieldVariants[0]); i++) {
        ConfigureLoadedScript(fieldVariants[i]);
        CHECK(Save(2, (int)(30 + i)));

        ConfigureLoadedScript(pcProfile);
        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(2));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

        // CheckDataNotCorrupt left ms_LoadFileName pointing at slot 2 for direct Stage 2 load.
        memset(&CTheScripts::ScriptSpace[16], 0xA5, 48);
        wrongVersion = false;
        simpleVarsExtractCalls = 0;
        resetCheatsCalls = 0;
        scriptInitCalls = 0;
        scriptLoadCalls = 0;
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(wrongVersion);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
        // Header mismatch aborts before resetting cheats, applying simple vars, or running script Init.
        CHECK(simpleVarsExtractCalls == 0);
        CHECK(resetCheatsCalls == 0);
        CHECK(scriptInitCalls == 0);
        CHECK(scriptLoadCalls == 0);
        for (size_t b = 16; b < 64; b++)
            CHECK(CTheScripts::ScriptSpace[b] == 0xA5);
    }

    ResetLoadedScriptState();
}

void WriteMainScmFile(const std::string &path, const ScriptDatasetProfile &profile)
{
    const UInt32 seg0 = 0u;
    const UInt32 seg1 = (UInt32)profile.globalsBytes;
    const UInt32 seg2 = seg1 + 64u;
    const UInt32 seg3 = seg2 + 24u + (UInt32)profile.numMissions * 4u;
    const UInt32 seg4 = seg3 + 16u;
    const UInt32 seg5 = seg4 + 16u;
    const UInt32 seg6 = seg5 + 16u;
    Bytes scm(seg6 + 16u, 0);

    const UInt32 offsets[6] = {seg0, seg1, seg2, seg3, seg4, seg5};
    const Int32 targets[6] = {(Int32)seg1, (Int32)seg2, (Int32)seg3, (Int32)seg4, (Int32)seg5, (Int32)seg6};
    for (int i = 0; i < 6; i++) {
        scm[offsets[i] + 0u] = 0x02u;
        scm[offsets[i] + 1u] = 0x00u;
        scm[offsets[i] + 2u] = 0x01u;
        memcpy(&scm[offsets[i] + 3u], &targets[i], sizeof(targets[i]));
    }
    scm[seg2 + 7u] = 0x01u;
    memcpy(&scm[seg2 + 8u], &profile.mainSize, sizeof(profile.mainSize));
    memcpy(&scm[seg2 + 12u], &profile.largestMissionSize, sizeof(profile.largestMissionSize));
    memcpy(&scm[seg2 + 16u], &profile.numMissions, sizeof(profile.numMissions));
    memcpy(&scm[seg2 + 18u], &profile.numExclusiveMissions, sizeof(profile.numExclusiveMissions));
    memcpy(&scm[seg2 + 20u], &profile.largestMissionLocals, sizeof(profile.largestMissionLocals));
    WriteWhole(path, scm);
}

void WriteValidChecksumSave(const std::string &path, Bytes data)
{
    while ((data.size() & 3u) != 0u)
        data.push_back(0);
    if (data.size() < SAVE_CHECKSUM_SIZE)
        data.resize(SAVE_CHECKSUM_SIZE, 0);
    UInt32 sum = 0;
    for (size_t i = 0; i + SAVE_CHECKSUM_SIZE < data.size(); i++)
        sum += data[i];
    memcpy(&data[data.size() - SAVE_CHECKSUM_SIZE], &sum, SAVE_CHECKSUM_SIZE);
    WriteWhole(path, data);
}

void CheckMainMenuDiskScriptHeaderCheck()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};
    const ScriptDatasetProfile ps2Profile = {43792, 196586u, 68437u, 151, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;

    // Create PC save in slot 0, PS2 save in slot 1, and mission-pack save in slot 2.
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));
    ConfigureLoadedScript(ps2Profile);
    CHECK(Save(1, 22));
    CGame::bMissionPackGame = 1;
    CHECK(Save(2, 33));
    CGame::bMissionPackGame = 0;

    // Build a temporary game root holding data/script/main.scm.
    char gameRoot[] = "/tmp/gtasa-3ds-mainscm-XXXXXX";
    CHECK(mkdtemp(gameRoot) != NULL);
    const std::string dataDir = std::string(gameRoot) + "/data";
    const std::string scriptDir = dataDir + "/script";
    const std::string mainScmPath = scriptDir + "/main.scm";
    CHECK(mkdir(dataDir.c_str(), 0755) == 0);
    CHECK(mkdir(scriptDir.c_str(), 0755) == 0);
    testRootDirectory = std::string(gameRoot) + "/";
    CFileMgr::Initialise();

    // Simulate Main Menu state before scripts are loaded (MainScriptSize == 0).
    ResetLoadedScriptState();
    useStructuredScriptBlock = true;
    WriteMainScmFile(mainScmPath, pcProfile);

    // Matching PC save passes Stage 1 without mutating CTheScripts globals.
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(CTheScripts::MainScriptSize == 0);
    CHECK(CTheScripts::NumberOfMissionScripts == 0);

    // Cross-edition PS2 save is rejected at Stage 1 from Main Menu without deleting the world.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CHECK(CTheScripts::MainScriptSize == 0);

    // Missing mission pack is rejected cleanly at Stage 1 instead of skipping validation.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(2));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    // Switching data/script/main.scm to PS2 flips acceptance cleanly.
    WriteMainScmFile(mainScmPath, ps2Profile);
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    // A save differing only in a post-globals header field is also rejected from Main Menu.
    ScriptDatasetProfile numMissionsVariant = ps2Profile;
    numMissionsVariant.numMissions = (Int16)(ps2Profile.numMissions + 1);
    ConfigureLoadedScript(numMissionsVariant);
    CHECK(Save(3, 44));
    ResetLoadedScriptState();
    useStructuredScriptBlock = true;
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    // Malformed main.scm fails closed at Stage 1; missing main.scm falls back cleanly.
    WriteWhole(mainScmPath, Bytes(32, 0xFF));
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);

    CHECK(unlink(mainScmPath.c_str()) == 0);
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 1);

    CHECK(rmdir(scriptDir.c_str()) == 0);
    CHECK(rmdir(dataDir.c_str()) == 0);
    CHECK(rmdir(gameRoot) == 0);
    testRootDirectory.clear();
    CFileMgr::Initialise();
    ResetLoadedScriptState();
}

void CheckReadMainScriptHeaderBoundaryCases()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));

    char gameRoot[] = "/tmp/gtasa-3ds-hdrbound-XXXXXX";
    CHECK(mkdtemp(gameRoot) != NULL);
    const std::string dataDir = std::string(gameRoot) + "/data";
    const std::string scriptDir = dataDir + "/script";
    const std::string mainScmPath = scriptDir + "/main.scm";
    CHECK(mkdir(dataDir.c_str(), 0755) == 0);
    CHECK(mkdir(scriptDir.c_str(), 0755) == 0);

    Int32 globalsBytes = 0;
    UInt32 mainSize = 0;
    UInt32 largestMissionSize = 0;
    Int16 numMissions = 0;
    Int16 numExclusiveMissions = 0;
    UInt32 largestMissionLocals = 0;

    // Empty root directory returns missing immediately without opening a relative path.
    testRootDirectory.clear();
    CFileMgr::Initialise();
    openedToRead = 0;
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_MISSING);
    CHECK(openedToRead == 0);

    // Path buffer truncation and invalid output buffers report I/O error rather than missing.
    testRootDirectory = std::string(gameRoot);
    CFileMgr::Initialise();
    char tinyPath[12];
    CHECK(PortBuildScriptFilePath(0, tinyPath, sizeof(tinyPath)) == PORT_SCRIPT_HEADER_IO_ERROR);
    CHECK(PortBuildScriptFilePath(1, tinyPath, sizeof(tinyPath)) == PORT_SCRIPT_HEADER_IO_ERROR);
    CHECK(PortBuildScriptFilePath(0, tinyPath, 0) == PORT_SCRIPT_HEADER_IO_ERROR);
    CHECK(PortBuildScriptFilePath(0, NULL, sizeof(tinyPath)) == PORT_SCRIPT_HEADER_IO_ERROR);

    // Missing main.scm returns missing without retry on ENOENT.
    openedToRead = 0;
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_MISSING);
    CHECK(openedToRead == 1);

    WriteMainScmFile(mainScmPath, pcProfile);

    // Valid main.scm parses all six header fields accurately.
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_OK);
    CHECK(globalsBytes == pcProfile.globalsBytes);
    CHECK(mainSize == pcProfile.mainSize);
    CHECK(largestMissionSize == pcProfile.largestMissionSize);
    CHECK(numMissions == pcProfile.numMissions);
    CHECK(numExclusiveMissions == pcProfile.numExclusiveMissions);
    CHECK(largestMissionLocals == pcProfile.largestMissionLocals);

    // Transient open, read, and short-read faults recover via internal retries.
    SetFault(OPERATION_OPEN, "main.scm", 0, 1);
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_OK);
    CHECK(fault.times == 0);

    SetFault(OPERATION_READ, "main.scm", 0, 1);
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_OK);
    CHECK(fault.times == 0);

    SetFault(OPERATION_SHORT_READ, "main.scm", 0, 1);
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_OK);
    CHECK(fault.times == 0);

    // Persistent open, read, short-read, and negative-size I/O errors fail closed at Stage 1.
    ResetLoadedScriptState();
    useStructuredScriptBlock = true;
    const Operation ioOps[] = {
        OPERATION_OPEN,
        OPERATION_READ,
        OPERATION_SHORT_READ,
        OPERATION_SIZE_NEG,
    };
    for (size_t i = 0; i < sizeof(ioOps) / sizeof(ioOps[0]); i++) {
        const int failTimes = (ioOps[i] == OPERATION_SIZE_NEG) ? 1 : 4;
        SetFault(ioOps[i], "main.scm", 0, failTimes);
        CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                               &numMissions, &numExclusiveMissions,
                                               &largestMissionLocals) == PORT_SCRIPT_HEADER_IO_ERROR);
        CHECK(fault.times == 0);

        SetFault(ioOps[i], "main.scm", 0, failTimes);
        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(0));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);
        CHECK(fault.times == 0);
    }

    // totalSize < 7 is reported as malformed.
    WriteWhole(mainScmPath, Bytes(6, 0x02));
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_MALFORMED);

    // Bad jumpTo cases: non-advancing, negative, >= SIZE_MAIN_SCRIPT, and past EOF.
    const Int32 badJumps[] = {0, -16, SIZE_MAIN_SCRIPT, 90000};
    for (size_t i = 0; i < sizeof(badJumps) / sizeof(badJumps[0]); i++) {
        WriteMainScmFile(mainScmPath, pcProfile);
        Bytes scm = ReadWhole(mainScmPath);
        memcpy(&scm[3], &badJumps[i], sizeof(badJumps[i]));
        WriteWhole(mainScmPath, scm);
        CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                               &numMissions, &numExclusiveMissions,
                                               &largestMissionLocals) == PORT_SCRIPT_HEADER_MALFORMED);
    }

    // fieldsOffset + 16 > multiScriptEnd is reported as malformed.
    {
        const UInt32 seg0 = 0u;
        const UInt32 seg1 = 64u;
        const UInt32 seg2 = seg1 + 32u;
        const UInt32 seg3 = seg2 + 20u; // Less than 8 + 16 bytes for the five fields.
        const UInt32 seg4 = seg3 + 16u;
        const UInt32 seg5 = seg4 + 16u;
        const UInt32 seg6 = seg5 + 16u;
        Bytes scm(seg6 + 16u, 0);
        const UInt32 offsets[6] = {seg0, seg1, seg2, seg3, seg4, seg5};
        const Int32 targets[6] = {(Int32)seg1, (Int32)seg2, (Int32)seg3,
                                  (Int32)seg4, (Int32)seg5, (Int32)seg6};
        for (int i = 0; i < 6; i++) {
            scm[offsets[i] + 0u] = 0x02u;
            scm[offsets[i] + 1u] = 0x00u;
            scm[offsets[i] + 2u] = 0x01u;
            memcpy(&scm[offsets[i] + 3u], &targets[i], sizeof(targets[i]));
        }
        WriteWhole(mainScmPath, scm);
        CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                               &numMissions, &numExclusiveMissions,
                                               &largestMissionLocals) == PORT_SCRIPT_HEADER_MALFORMED);
    }

    // mainSize == 0 is reported as malformed.
    ScriptDatasetProfile zeroMainProfile = pcProfile;
    zeroMainProfile.mainSize = 0u;
    WriteMainScmFile(mainScmPath, zeroMainProfile);
    CHECK(PortReadMainScriptHeaderFromDisk(0, &globalsBytes, &mainSize, &largestMissionSize,
                                           &numMissions, &numExclusiveMissions,
                                           &largestMissionLocals) == PORT_SCRIPT_HEADER_MALFORMED);

    CHECK(unlink(mainScmPath.c_str()) == 0);
    CHECK(rmdir(scriptDir.c_str()) == 0);
    CHECK(rmdir(dataDir.c_str()) == 0);
    CHECK(rmdir(gameRoot) == 0);
    testRootDirectory.clear();
    CFileMgr::Initialise();
    ResetLoadedScriptState();
}

void CheckTruncatedAndMultiBufferScriptHeaders()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));
    const Bytes fullSave = ReadWhole(SlotPath(0));
    CHECK(fullSave.size() == SAVE_SIZE);

    // Truncated before scriptGlobalsOffset + 4 with valid checksum fails as corrupt.
    {
        Bytes shortBeforeGlobals(fullSave.begin(), fullSave.begin() + 200);
        WriteValidChecksumSave(SlotPath(1), shortBeforeGlobals);
        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);
    }

    // Truncated after matching savedGlobalsBytes and before headerOffset + 16 fails as corrupt.
    {
        const size_t truncateLen =
            SAVE_BLOCK_TAG_LENGTH + sizeof(CSimpleVariablesSaveStructure) +
            SAVE_BLOCK_TAG_LENGTH + sizeof(Int32) + (size_t)pcProfile.globalsBytes + 128u;
        Bytes shortBeforeHeader(fullSave.begin(), fullSave.begin() + truncateLen);
        WriteValidChecksumSave(SlotPath(1), shortBeforeHeader);

        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);

        // Direct Stage 2 GenericLoad also rejects truncated header before calling Init or ResetCheats.
        bool wrongVersion = false;
        scriptInitCalls = 0;
        resetCheatsCalls = 0;
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(!wrongVersion);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);
        CHECK(scriptInitCalls == 0);
        CHECK(resetCheatsCalls == 0);
    }

    // Negative savedGlobalsBytes with valid checksum fails as corrupt in Stage 1 and Stage 2.
    {
        Bytes negGlobals = fullSave;
        const size_t globalsOffset =
            SAVE_BLOCK_TAG_LENGTH + sizeof(CSimpleVariablesSaveStructure) + SAVE_BLOCK_TAG_LENGTH;
        const Int32 negative = -16;
        memcpy(&negGlobals[globalsOffset], &negative, sizeof(negative));
        WriteValidChecksumSave(SlotPath(1), negGlobals);

        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);

        bool wrongVersion = false;
        scriptInitCalls = 0;
        resetCheatsCalls = 0;
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(!wrongVersion);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_FILE_CORRUPT);
        CHECK(scriptInitCalls == 0);
        CHECK(resetCheatsCalls == 0);
    }

    // Verify Stage 2 work-buffer peek and rewind when header straddles 51200 or lies in chunk 2.
    const Int32 crossBoundaryGlobals[] = {
        48580, // Header starts at 51196 and straddles the 51200-byte work-buffer boundary.
        50000, // Header starts at 52616, completely inside the second work buffer.
    };
    for (size_t i = 0; i < sizeof(crossBoundaryGlobals) / sizeof(crossBoundaryGlobals[0]); i++) {
        const ScriptDatasetProfile wideProfile = {
            crossBoundaryGlobals[i], 194146u, 68439u, 135, 0, 964u};
        ScriptDatasetProfile mismatchProfile = wideProfile;
        mismatchProfile.numMissions = (Int16)(wideProfile.numMissions + 2);

        ConfigureLoadedScript(wideProfile);
        CHECK(Save(2, (int)(50 + i)));
        ConfigureLoadedScript(mismatchProfile);
        CHECK(Save(3, (int)(60 + i)));

        // Matching save across work-buffer boundary loads cleanly without cursor desync.
        ConfigureLoadedScript(wideProfile);
        deletedWorlds = 0;
        loadedNumber = 0;
        bool wrongVersion = true;
        scriptInitCalls = 0;
        CHECK(CGenericGameStorage::CheckSlotDataValid(2));
        CHECK(deletedWorlds == 1);
        CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(!wrongVersion);
        CHECK(loadedNumber == (int)(50 + i));
        CHECK(scriptInitCalls == 1);

        // Mismatched save across work-buffer boundary rejects cleanly before Init or ResetCheats.
        memset(&CTheScripts::ScriptSpace[16], 0x5A, 48);
        deletedWorlds = 0;
        CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
        CHECK(deletedWorlds == 0);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

        wrongVersion = false;
        scriptInitCalls = 0;
        resetCheatsCalls = 0;
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(wrongVersion);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
        CHECK(scriptInitCalls == 0);
        CHECK(resetCheatsCalls == 0);
        for (size_t b = 16; b < 64; b++)
            CHECK(CTheScripts::ScriptSpace[b] == 0x5A);
    }

    // Verify retry.bin (64-byte header offset) 51,200-straddling peek on both match and mismatch.
    {
        const ScriptDatasetProfile straddleProfile = {48580, 194146u, 68439u, 135, 0, 964u};
        ScriptDatasetProfile mismatchProfile = straddleProfile;
        mismatchProfile.numMissions = (Int16)(straddleProfile.numMissions + 3);

        ConfigureLoadedScript(straddleProfile);
        WriteScriptOpcode(0x12040u, (UInt16)COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL);
        memset(CTheScripts::MultiScriptArray, 0, sizeof(CTheScripts::MultiScriptArray));
        memset(CTheScripts::ScriptsArray, 0, sizeof(CTheScripts::ScriptsArray));
        PortMissionRetryMeta meta;
        memset(&meta, 0, sizeof(meta));
        meta.missionId = 18u;
        meta.seekPosition = 0x44000u;
        CTheScripts::MultiScriptArray[meta.missionId].StartOfScriptIndex = (Int32)meta.seekPosition;
        meta.starterThreadPcOffset = 0x12040u;
        meta.starterThreadIndex = 5u;
        memcpy(meta.starterThreadName, "smoke1\0\0", 8);

        CRunningScript &starter = CTheScripts::ScriptsArray[5];
        starter.bActive = TRUE;
        starter.bIsThisAStreamedScript = FALSE;
        starter.ScriptBrainType = -1;
        memcpy(starter.ScriptName, "smoke1\0\0", 8);
        starter.BaseAddressOfThisScript = CTheScripts::ScriptSpace;
        starter.PCPointer = CTheScripts::ScriptSpace + 0x12050u;
        CTheScripts::pActiveScripts = &starter;

        gameNumber = 77;
        CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
        PortMissionRetryOnCaptureSuccess(meta.missionId);
        CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
        loadedNumber = 0;
        bool wrongVersion = true;
        scriptInitCalls = 0;
        CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(!wrongVersion);
        CHECK(loadedNumber == 77);
        CHECK(scriptInitCalls == 1);
        CHECK(PortMissionRetryConsumeReplayLaunch(meta.missionId));

        // Capture with mismatchProfile and load while straddleProfile is active.
        ConfigureLoadedScript(mismatchProfile);
        WriteScriptOpcode(0x12040u, (UInt16)COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL);
        gameNumber = 88;
        CHECK(CGenericGameStorage::SaveMissionRetrySnapshot(meta));
        PortMissionRetryOnCaptureSuccess(meta.missionId);
        ConfigureLoadedScript(straddleProfile);
        memset(&CTheScripts::ScriptSpace[16], 0x3C, 48);
        CHECK(PortMissionRetryArmLoadPending(PORT_MISSION_RETRY_SAVE_BYTES));
        wrongVersion = false;
        scriptInitCalls = 0;
        resetCheatsCalls = 0;
        CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
        CHECK(wrongVersion);
        CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
        CHECK(scriptInitCalls == 0);
        CHECK(resetCheatsCalls == 0);
        for (size_t b = 16; b < 64; b++)
            CHECK(CTheScripts::ScriptSpace[b] == 0x3C);
        PortMissionRetryClearSnapshot();
        CTheScripts::pActiveScripts = NULL;
    }

    ResetLoadedScriptState();
}

void CheckStage2CheatAndScriptGlobalPreservation()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};
    const ScriptDatasetProfile ps2Profile = {43792, 196586u, 68437u, 151, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;

    // Save a matching PC game with PIMP_CHEAT active and weather 3, plus a mismatched PS2 save.
    CCheat::ResetCheats();
    CCheat::ActivateCheat(CCheat::PIMP_CHEAT);
    testForcedWeather = 3;
    testTimeScale = 1.0f;
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));

    CCheat::ResetCheats();
    ConfigureLoadedScript(ps2Profile);
    CHECK(Save(1, 22));

    // Seed active live cheats, cheat strings, weather, time scale, and ScriptSpace sentinels.
    ConfigureLoadedScript(pcProfile);
    memset(&CTheScripts::ScriptSpace[16], 0xC3, 48);
    CCheat::ResetCheats();
    CCheat::ActivateCheat(CCheat::FLYINGCARS_CHEAT);
    CCheat::ActivateCheat(CCheat::BULLETPROOF_CHEAT);
    CCheat::ActivateCheat(CCheat::TAXINITRO_CHEAT);
    CCheat::m_bHasPlayerCheated = true;
    const char *typed = "HESOYAM";
    for (const char *p = typed; *p; p++)
        CCheat::AddToCheatString(*p);
    snprintf(testPadCheatString, sizeof(testPadCheatString), "UDLR");
    testForcedWeather = 7;
    testTimeScale = 2.0f;
    const std::string cheatStrBefore = CheatInspector::CheatString();

    // Point ms_LoadFileName at the mismatched PS2 save via Stage 1 rejection.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    // Direct Stage 2 GenericLoad must preserve every active cheat, string, weather, and script byte.
    bool wrongVersion = false;
    resetCheatsCalls = 0;
    simpleVarsExtractCalls = 0;
    scriptInitCalls = 0;
    scriptLoadCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CHECK(resetCheatsCalls == 0);
    CHECK(simpleVarsExtractCalls == 0);
    CHECK(scriptInitCalls == 0);
    CHECK(scriptLoadCalls == 0);
    CHECK(CCheat::IsCheatActive(CCheat::FLYINGCARS_CHEAT));
    CHECK(CCheat::IsCheatActive(CCheat::BULLETPROOF_CHEAT));
    CHECK(CCheat::IsCheatActive(CCheat::TAXINITRO_CHEAT));
    CHECK(!CCheat::IsCheatActive(CCheat::PIMP_CHEAT));
    CHECK(CCheat::m_bHasPlayerCheated);
    CHECK(std::string(CheatInspector::CheatString()) == cheatStrBefore);
    CHECK(strcmp(testPadCheatString, "UDLR") == 0);
    CHECK(testForcedWeather == 7);
    CHECK(testTimeScale == 2.0f);
    for (size_t b = 16; b < 64; b++)
        CHECK(CTheScripts::ScriptSpace[b] == 0xC3);

    // Loading the matching PC save resets prior cheats and applies the saved state once.
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 1);
    wrongVersion = true;
    resetCheatsCalls = 0;
    simpleVarsExtractCalls = 0;
    scriptInitCalls = 0;
    loadedNumber = 0;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 11);
    CHECK(resetCheatsCalls == 1);
    CHECK(simpleVarsExtractCalls == 1);
    CHECK(scriptInitCalls == 1);
    CHECK(!CCheat::IsCheatActive(CCheat::FLYINGCARS_CHEAT));
    CHECK(!CCheat::IsCheatActive(CCheat::BULLETPROOF_CHEAT));
    CHECK(!CCheat::IsCheatActive(CCheat::TAXINITRO_CHEAT));
    CHECK(CCheat::IsCheatActive(CCheat::PIMP_CHEAT));
    CHECK(!CCheat::m_bHasPlayerCheated);
    CHECK(CheatInspector::CheatString()[0] == '\0');
    CHECK(testPadCheatString[0] == '\0');
    CHECK(testForcedWeather == 3);
    CHECK(testTimeScale == 1.0f);

    // If Init leaves MainScriptSize == 0, CTheScripts::Load reports LOAD_NOT_SUCCESS_READ_ERR.
    ResetLoadedScriptState();
    useStructuredScriptBlock = true;
    testRootDirectory.clear();
    CFileMgr::Initialise();
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    simulateInitReadFailure = true;
    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    simulateInitReadFailure = false;
    CHECK(!wrongVersion);
    CHECK(scriptInitCalls == 1);
    CHECK(resetCheatsCalls == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);

    CCheat::ResetCheats();
    ResetLoadedScriptState();
}

void CheckMissionPackValidationAndAbort()
{
    const ScriptDatasetProfile pcProfile = {43808, 194146u, 68439u, 135, 0, 964u};
    const ScriptDatasetProfile ps2Profile = {43792, 196586u, 68437u, 151, 0, 964u};

    Clear();
    useStructuredScriptBlock = true;
    CGame::bMissionPackGame = 0;

    // Create base PC save (slot 0), base PS2 save (slot 1), and Mission Pack 1 PS2 save (slot 3).
    ConfigureLoadedScript(pcProfile);
    CHECK(Save(0, 11));
    ConfigureLoadedScript(ps2Profile);
    CHECK(Save(1, 22));
    CGame::bMissionPackGame = 1;
    CHECK(Save(3, 44));
    CGame::bMissionPackGame = 0;

    char gameRoot[] = "/tmp/gtasa-3ds-mpack-XXXXXX";
    CHECK(mkdtemp(gameRoot) != NULL);
    const std::string dataDir = std::string(gameRoot) + "/data";
    const std::string scriptDir = dataDir + "/script";
    const std::string mainScmPath = scriptDir + "/main.scm";
    CHECK(mkdir(dataDir.c_str(), 0755) == 0);
    CHECK(mkdir(scriptDir.c_str(), 0755) == 0);
    testRootDirectory = std::string(gameRoot) + "/";
    CFileMgr::Initialise();
    WriteMainScmFile(mainScmPath, pcProfile);

    const std::string mpackRoot = std::string(userDirectory) + "/MPACK";
    const std::string mpack1Dir = mpackRoot + "/MPACK1";
    const std::string mpack1Scm = mpack1Dir + "/SCR.SCM";

    // Missing MPACK1 fails Stage 1 cleanly without deleting the world.
    ConfigureLoadedScript(pcProfile);
    CGame::bMissionPackGame = 0;
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    // Direct Stage 2 on missing MPACK1 caches MISSING_PACK, avoids re-reading SCR.SCM, and aborts before Init.
    CCheat::ResetCheats();
    CCheat::ActivateCheat(CCheat::FLYINGCARS_CHEAT);
    memset(&CTheScripts::ScriptSpace[16], 0x7E, 48);
    bool wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    checkMissionPackValidCalls = 0;
    openedToRead = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    // Expect 1 open for the save file plus 1 open for SCR.SCM (no redundant second SCR.SCM open).
    CHECK(openedToRead == 2);
    CHECK(!wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(checkMissionPackValidCalls == 1);
    CHECK(scriptInitCalls == 0);
    CHECK(resetCheatsCalls == 0);
    CHECK(CCheat::IsCheatActive(CCheat::FLYINGCARS_CHEAT));
    CHECK(CGame::bMissionPackGame == 0);
    for (size_t b = 16; b < 64; b++)
        CHECK(CTheScripts::ScriptSpace[b] == 0x7E);

    // Malformed MPACK1/SCR.SCM fails closed with LOAD_NOT_SUCCESS_READ_ERR in both Stage 1 and Stage 2.
    CHECK(mkdir(mpackRoot.c_str(), 0755) == 0);
    CHECK(mkdir(mpack1Dir.c_str(), 0755) == 0);
    WriteWhole(mpack1Scm, Bytes(32, 0xFF));

    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);

    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);
    CHECK(scriptInitCalls == 0);
    CHECK(resetCheatsCalls == 0);
    CHECK(CGame::bMissionPackGame == 0);

    // Mismatched MPACK1/SCR.SCM fails both Stage 1 and Stage 2 before Init or cheat reset.
    WriteMainScmFile(mpack1Scm, pcProfile);

    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CHECK(scriptInitCalls == 0);
    CHECK(resetCheatsCalls == 0);
    CHECK(CCheat::IsCheatActive(CCheat::FLYINGCARS_CHEAT));
    CHECK(CGame::bMissionPackGame == 0);
    for (size_t b = 16; b < 64; b++)
        CHECK(CTheScripts::ScriptSpace[b] == 0x7E);

    // Matching MPACK1/SCR.SCM passes Stage 1, fails closed on SD read error, and loads cleanly.
    WriteMainScmFile(mpack1Scm, ps2Profile);

    SetFault(OPERATION_READ, "SCR.SCM", 0, 4);
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);
    CHECK(fault.times == 0);

    SetFault(OPERATION_READ, "SCR.SCM", 0, 4);
    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_READ_ERR);
    CHECK(scriptInitCalls == 0);
    CHECK(resetCheatsCalls == 0);
    CHECK(fault.times == 0);

    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    // If TEXT.GXT is missing while SCR.SCM matches, Stage 2 still aborts before Init without 3DS_LSV.
    simulateMissingPackGxt = true;
    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    checkMissionPackValidCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    simulateMissingPackGxt = false;
    CHECK(!wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(checkMissionPackValidCalls == 1);
    CHECK(scriptInitCalls == 0);
    CHECK(resetCheatsCalls == 0);

    // Non-WRONG_DATA_SET / non-READ_ERR failure inside BLOCK_SCRIPTS rolls back bMissionPackGame.
    simulatePostPrecheckScriptFail = true;
    CGame::bMissionPackGame = 0;
    wrongVersion = false;
    scriptInitCalls = 0;
    resetCheatsCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    simulatePostPrecheckScriptFail = false;
    CHECK(!wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);
    CHECK(CGame::bMissionPackGame == 0);
    CHECK(resetCheatsCalls == 0);

    // Out-of-range simple variables fail before ResetCheats clears live cheats.
    ConfigureLoadedScript(pcProfile);
    CGame::bMissionPackGame = 0;
    testGameClockHours = 99;
    CHECK(Save(2, 55));
    testGameClockHours = 0;
    CCheat::ResetCheats();
    CCheat::ActivateCheat(CCheat::FLYINGCARS_CHEAT);
    CHECK(CGenericGameStorage::CheckSlotDataValid(2));
    wrongVersion = false;
    resetCheatsCalls = 0;
    simpleVarsExtractCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(resetCheatsCalls == 0);
    CHECK(simpleVarsExtractCalls == 0);
    CHECK(CCheat::IsCheatActive(CCheat::FLYINGCARS_CHEAT));

    // Complete MPACK1 loads cleanly and switches CGame::bMissionPackGame to 1.
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(3));
    CHECK(deletedWorlds == 1);
    wrongVersion = true;
    loadedNumber = 0;
    scriptInitCalls = 0;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 44);
    CHECK(CGame::bMissionPackGame == 1);
    CHECK(scriptInitCalls == 1);

    // From active MPACK1 (ps2Profile), a base PS2 save must still reject against PC main.scm.
    deletedWorlds = 0;
    CHECK(!CGenericGameStorage::CheckSlotDataValid(1));
    CHECK(deletedWorlds == 0);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);

    wrongVersion = false;
    scriptInitCalls = 0;
    CHECK(!CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(wrongVersion);
    CHECK(PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CHECK(scriptInitCalls == 0);
    CHECK(CGame::bMissionPackGame == 1);

    // From active MPACK1 (ps2Profile), a base PC save validates against main.scm and loads cleanly.
    deletedWorlds = 0;
    CHECK(CGenericGameStorage::CheckSlotDataValid(0));
    CHECK(deletedWorlds == 1);
    CHECK(PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS);

    wrongVersion = true;
    loadedNumber = 0;
    scriptInitCalls = 0;
    CHECK(CGenericGameStorage::GenericLoad(wrongVersion));
    CHECK(!wrongVersion);
    CHECK(loadedNumber == 11);
    CHECK(CGame::bMissionPackGame == 0);
    CHECK(scriptInitCalls == 1);

    CHECK(unlink(mpack1Scm.c_str()) == 0);
    CHECK(rmdir(mpack1Dir.c_str()) == 0);
    CHECK(rmdir(mpackRoot.c_str()) == 0);
    CHECK(unlink(mainScmPath.c_str()) == 0);
    CHECK(rmdir(scriptDir.c_str()) == 0);
    CHECK(rmdir(dataDir.c_str()) == 0);
    CHECK(rmdir(gameRoot) == 0);
    testRootDirectory.clear();
    CFileMgr::Initialise();
    CCheat::ResetCheats();
    ResetLoadedScriptState();
}

}  // namespace

char *GetSavedGameDateAndTime(int slot)
{
    static char NoDate[1];
    CSaveSlotInfo *pSave = CGenericGameStorage::FindSaveSlot(slot);
    if (!pSave)
        return NoDate;
    PcSaveHelper.CheckSlot(pSave);
    return pSave->Date;
}

int main()
{
    if (!mkdtemp(userDirectory)) {
        perror("save slot test directory");
        return 1;
    }
    C_PcSave::SetSaveDirectory(userDirectory);

    CheckSaveListLoad();
    CheckUnlimitedSlotsAndGaps();
    CheckGoodSaveAfterDamaged();
    CheckPassingFailures();
    CheckUnknownSlotIsNotFree();
    CheckFullHeap();
    CheckLoadReadFailures();
    CheckFailedSaveKeepsOldOne();
    CheckLanguageRefresh();
    CheckReportErrorBlocks();
    CheckBackupIsPutBack();
    CheckMissionRetrySnapshotRoundTrip();
    CheckSaveMissionNameTextUtf8();
    CheckScriptDataSetMismatchRejection();
    CheckMainMenuDiskScriptHeaderCheck();
    CheckReadMainScriptHeaderBoundaryCases();
    CheckTruncatedAndMultiBufferScriptHeaders();
    CheckStage2CheatAndScriptGlobalPreservation();
    CheckMissionPackValidationAndAbort();

    Clear();
    CHECK(rmdir(userDirectory) == 0);
    if (failures) {
        printf("save_slots_3ds: %d failed\n", failures);
        return 1;
    }
    printf("save_slots_3ds: ok\n");
    return 0;
}
