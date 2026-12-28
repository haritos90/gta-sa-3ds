// Host test for mission pack SCR.SCM loading on empty, truncated, and invalid-seek files.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace {

int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

typedef unsigned char UInt8;
typedef unsigned char uint8;
typedef unsigned char bool8;
typedef unsigned char Bool8;
typedef int32_t Int32;
typedef int32_t int32;
typedef intptr_t s_native;

const Bool8 TRUE = 1;
const Int32 SIZE_MAIN_SCRIPT = 64;
const Int32 SIZE_MISSION_SCRIPT = 64;
const int PACK_CHECKS_MAX = 16;

struct FatalMessage {};
struct EndlessLoop {};

char gString[256];
std::string scriptFile;
bool packValid = true;
int packChecks;
int textLoads;
int openHandles;
int totalOpens;
int totalCloses;
int badCloses;
s_native nextHandle = 1;
s_native activeHandle;
size_t filePos;
std::string fatalText;

void psFatalErrorMessage(const char *text)
{
    fatalText = text ? text : "";
    throw FatalMessage();
}

struct CGame {
    static uint8 bMissionPackGame;
};
uint8 CGame::bMissionPackGame;

struct CMenuManager {
    bool8 CheckMissionPackValidMenu()
    {
        if (++packChecks > PACK_CHECKS_MAX)
            throw EndlessLoop();
        if (!packValid) {
            CGame::bMissionPackGame = 0;
            return 0;
        }
        return 1;
    }
};
CMenuManager FrontEndMenuManager;

struct CText {
    void Load(bool8) { textLoads++; }
};
CText TheText;

struct CFileMgr {
    static bool SetDirMyDocuments() { return true; }
    static void SetDir(const char *) {}
    static s_native OpenFile(const char *, const char *)
    {
        filePos = 0;
        openHandles++;
        totalOpens++;
        activeHandle = nextHandle++;
        return activeHandle;
    }
    static bool Seek(s_native id, int32 offset, int32 origin)
    {
        if (id <= 0 || id != activeHandle)
            return true;
        if (origin != 0 || offset < 0)
            return true;
        filePos = (size_t)offset;
        return false;
    }
    static int32 Read(s_native id, char *data, int32 size)
    {
        if (id <= 0 || id != activeHandle || size <= 0)
            return 0;
        if (filePos >= scriptFile.size())
            return 0;
        const size_t avail = scriptFile.size() - filePos;
        const size_t take = (size_t)size < avail ? (size_t)size : avail;
        memcpy(data, scriptFile.data() + filePos, take);
        filePos += take;
        return (int32)take;
    }
    static int32 CloseFile(s_native id)
    {
        if (id <= 0 || id != activeHandle || openHandles <= 0) {
            badCloses++;
            return -1;
        }
        openHandles--;
        totalCloses++;
        activeHandle = 0;
        return 0;
    }
};

struct CRunningScript {
    Bool8 IsThisAMissionScript;
    Bool8 ThisMustBeTheOnlyMissionRunning;
    UInt8 *BaseAddressOfThisScript;
};

struct CGameLogic {
    static int clearSkipCalls;
    static void ClearSkip(bool) { clearSkipCalls++; }
};
int CGameLogic::clearSkipCalls;

struct CTheScripts {
    static UInt8 ScriptSpace[SIZE_MAIN_SCRIPT + SIZE_MISSION_SCRIPT];
    static Bool8 bAlreadyRunningAMissionScript;
    static int wipeCalls;
    static int startCalls;
    static CRunningScript missionScript;

    static void WipeLocalVariableMemoryForMissionScript() { wipeCalls++; }
    static CRunningScript *StartNewScript(UInt8 *)
    {
        startCalls++;
        memset(&missionScript, 0, sizeof(missionScript));
        return &missionScript;
    }
    static void InitMissionPackPart()
    {
#include "script_init_pack.inc"
    }
};
UInt8 CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT + SIZE_MISSION_SCRIPT];
Bool8 CTheScripts::bAlreadyRunningAMissionScript;
int CTheScripts::wipeCalls;
int CTheScripts::startCalls;
CRunningScript CTheScripts::missionScript;

void LaunchMissionPackMission(Int32 SeekPosition)
{
    CRunningScript *pNewOne = NULL;
#include "script_mission_pack.inc"
    (void)pNewOne;
}

enum Outcome { OUTCOME_OK, OUTCOME_MESSAGE, OUTCOME_ENDLESS };

void Reset(uint8 packId, const std::string &content, bool valid)
{
    CGame::bMissionPackGame = packId;
    scriptFile = content;
    packValid = valid;
    packChecks = 0;
    textLoads = 0;
    openHandles = 0;
    totalOpens = 0;
    totalCloses = 0;
    badCloses = 0;
    activeHandle = 0;
    filePos = 0;
    fatalText.clear();
    memset(CTheScripts::ScriptSpace, 0, sizeof(CTheScripts::ScriptSpace));
    CTheScripts::bAlreadyRunningAMissionScript = 0;
    CTheScripts::wipeCalls = 0;
    CTheScripts::startCalls = 0;
    CGameLogic::clearSkipCalls = 0;
}

Outcome RunInit(uint8 packId, const std::string &content, bool valid)
{
    Reset(packId, content, valid);
    try {
        CTheScripts::InitMissionPackPart();
    } catch (const FatalMessage &) {
        return OUTCOME_MESSAGE;
    } catch (const EndlessLoop &) {
        return OUTCOME_ENDLESS;
    }
    return OUTCOME_OK;
}

Outcome RunLaunchMission(uint8 packId, const std::string &content, Int32 seekPos, bool valid)
{
    Reset(packId, content, valid);
    try {
        LaunchMissionPackMission(seekPos);
    } catch (const FatalMessage &) {
        return OUTCOME_MESSAGE;
    } catch (const EndlessLoop &) {
        return OUTCOME_ENDLESS;
    }
    return OUTCOME_OK;
}

void TestInitMissionPack()
{
    // Non-empty SCR.SCM loads main script bytes, loads pack text, and closes the file.
    CHECK(RunInit(3, "MAIN_CODE", true) == OUTCOME_OK);
    CHECK(packChecks == 1 && textLoads == 1);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(memcmp(CTheScripts::ScriptSpace, "MAIN_CODE", 9) == 0);

    // Empty SCR.SCM must end with a message naming the file instead of looping forever.
    CHECK(RunInit(3, "", true) == OUTCOME_MESSAGE);
    CHECK(packChecks == 1 && textLoads == 0);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(fatalText.find("MPACK3") != std::string::npos && fatalText.find("SCR.SCM") != std::string::npos);

    // Missing pack still exits cleanly through CheckMissionPackValidMenu so main.scm can load.
    CHECK(RunInit(3, "", false) == OUTCOME_OK);
    CHECK(packChecks == 1 && textLoads == 0 && CGame::bMissionPackGame == 0);
    CHECK(openHandles == 0 && totalOpens == 0 && totalCloses == 0 && badCloses == 0);
}

void TestLaunchMissionPack()
{
    // Valid mission bytes at SeekPosition launch the mission script and close SCR.SCM.
    std::string valid(16, 'A');
    valid += "MISSION_CODE";
    CHECK(RunLaunchMission(3, valid, 16, true) == OUTCOME_OK);
    CHECK(packChecks == 1 && CTheScripts::startCalls == 1 && CTheScripts::wipeCalls == 1);
    CHECK(CTheScripts::bAlreadyRunningAMissionScript == TRUE && CGameLogic::clearSkipCalls == 1);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(memcmp(&CTheScripts::ScriptSpace[SIZE_MAIN_SCRIPT], "MISSION_CODE", 12) == 0);

    // Empty SCR.SCM must end with a message instead of looping forever.
    CHECK(RunLaunchMission(3, "", 0, true) == OUTCOME_MESSAGE);
    CHECK(packChecks == 1 && CTheScripts::startCalls == 0);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(fatalText.find("MPACK3") != std::string::npos && fatalText.find("SCR.SCM") != std::string::npos);

    // Non-empty SCR.SCM truncated before SeekPosition must end with a message instead of looping.
    CHECK(RunLaunchMission(3, "SHORT", 32, true) == OUTCOME_MESSAGE);
    CHECK(packChecks == 1 && CTheScripts::startCalls == 0);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(fatalText.find("MPACK3") != std::string::npos && fatalText.find("SCR.SCM") != std::string::npos);

    // Failed seek must end with a message rather than reading offset zero.
    CHECK(RunLaunchMission(3, "MAIN_CODE", -1, true) == OUTCOME_MESSAGE);
    CHECK(packChecks == 1 && CTheScripts::startCalls == 0);
    CHECK(openHandles == 0 && totalOpens == 1 && totalCloses == 1 && badCloses == 0);
    CHECK(fatalText.find("MPACK3") != std::string::npos && fatalText.find("SCR.SCM") != std::string::npos);

    // Missing pack exits cleanly through CheckMissionPackValidMenu so main.scm can load.
    CHECK(RunLaunchMission(3, "", 0, false) == OUTCOME_OK);
    CHECK(packChecks == 1 && CTheScripts::startCalls == 0 && CGame::bMissionPackGame == 0);
    CHECK(openHandles == 0 && totalOpens == 0 && totalCloses == 0 && badCloses == 0);
}

}  // namespace

int main()
{
    TestInitMissionPack();
    TestLaunchMissionPack();
    if (failures) {
        printf("mission_pack_script_3ds: %d failed\n", failures);
        return 1;
    }
    printf("mission_pack_script_3ds: ok\n");
    return 0;
}
