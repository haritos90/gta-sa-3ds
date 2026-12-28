// Host test for CCheat::SubmitCheatCode availability and validation results.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t bool8;
typedef int32_t int32;
typedef uint32_t uint32;

static int failures;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                                                             \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

enum { CHEAT_STRING_LEN = 30, CHEAT_MIN_LENGTH = 6, NUM_CHEATS = 92, REPLAY_MODE_NONE = 0, REPLAY_MODE_PLAYBACK = 1 };

static bool s_cutsceneRunning;
static bool s_cutsceneProcessing;
static int s_playerPedDummy;
static bool s_hasPlayerPed = true;
static int s_helpCalls;
static const char *s_lastHelpKey;
static int s_statIncrements;
static int s_activations;

struct CCutsceneMgr {
    static bool IsCutsceneRunning() { return s_cutsceneRunning; }
    static bool IsCutsceneProcessing() { return s_cutsceneProcessing; }
};

struct CReplay {
    static int Mode;
};
int CReplay::Mode = REPLAY_MODE_NONE;

struct CPlayerInfo {
    enum { PLAYERSTATE_PLAYING = 0, PLAYERSTATE_WASTED = 1, PLAYERSTATE_BUSTED = 2 };
    int PlayerState;
};

struct CWorld {
    static CPlayerInfo Players[1];
};
CPlayerInfo CWorld::Players[1];

static void *FindPlayerPed() { return s_hasPlayerPed ? &s_playerPedDummy : NULL; }

struct CText {
    const char *Get(const char *key) { return key; }
};
static CText TheText;

struct CHud {
    static void SetHelpMessage(const char *key, bool, bool, bool)
    {
        s_helpCalls++;
        s_lastHelpKey = key;
    }
};

static const int TIMES_CHEATED = 136;
struct CStats {
    static void IncrementStat(int, float) { s_statIncrements++; }
};

struct CKeyGen {
    static uint32 GetKey(const char *text)
    {
        uint32 crc = 0xffffffffu;
        for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
            crc ^= (uint32)(*p);
            for (int b = 0; b < 8; b++)
                crc = (crc & 1u) ? ((crc >> 1) ^ 0xedb88320u) : (crc >> 1);
        }
        return crc;
    }
};

struct CCheat {
    enum eCheatSubmitResult {
        CHEAT_SUBMIT_INVALID = 0,
        CHEAT_SUBMIT_ACTIVATED,
        CHEAT_SUBMIT_DEACTIVATED,
        CHEAT_SUBMIT_UNAVAILABLE
    };
    static uint32 m_aCheatHashKeys[NUM_CHEATS];
    static bool8 m_aCheatsActive[NUM_CHEATS];
    static bool8 m_bHasPlayerCheated;
    static char m_CheatString[CHEAT_STRING_LEN];
    static void ActivateCheat(int32 i)
    {
        s_activations++;
        m_aCheatsActive[i] = (bool8)!m_aCheatsActive[i];
    }
    static eCheatSubmitResult SubmitCheatCode(const char *code);
};

uint32 CCheat::m_aCheatHashKeys[NUM_CHEATS];
bool8 CCheat::m_aCheatsActive[NUM_CHEATS];
bool8 CCheat::m_bHasPlayerCheated;
char CCheat::m_CheatString[CHEAT_STRING_LEN];

#define PLATFORM_3DS
#include "cheat_submit_source.inc"

static void ResetState()
{
    s_cutsceneRunning = false;
    s_cutsceneProcessing = false;
    CReplay::Mode = REPLAY_MODE_NONE;
    CWorld::Players[0].PlayerState = CPlayerInfo::PLAYERSTATE_PLAYING;
    s_hasPlayerPed = true;
    s_helpCalls = 0;
    s_lastHelpKey = NULL;
    s_statIncrements = 0;
    s_activations = 0;
    memset(CCheat::m_aCheatsActive, 0, sizeof(CCheat::m_aCheatsActive));
    CCheat::m_bHasPlayerCheated = 0;
}

int main()
{
    // Register HESOYAM (reversed MAYOSEH) at index 0.
    CCheat::m_aCheatHashKeys[0] = CKeyGen::GetKey("MAYOSEH");

    ResetState();
    CHECK(CCheat::SubmitCheatCode(NULL) == CCheat::CHEAT_SUBMIT_INVALID);
    CHECK(CCheat::SubmitCheatCode("") == CCheat::CHEAT_SUBMIT_INVALID);
    CHECK(CCheat::SubmitCheatCode("SHORT") == CCheat::CHEAT_SUBMIT_INVALID);
    CHECK(CCheat::SubmitCheatCode("BAD!CODE") == CCheat::CHEAT_SUBMIT_INVALID);
    CHECK(CCheat::SubmitCheatCode("UNKNOWN1") == CCheat::CHEAT_SUBMIT_INVALID);

    // Valid code while unavailable must report unavailable rather than invalid.
    ResetState();
    CWorld::Players[0].PlayerState = CPlayerInfo::PLAYERSTATE_WASTED;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);
    CHECK(s_activations == 0 && s_statIncrements == 0);

    ResetState();
    CWorld::Players[0].PlayerState = CPlayerInfo::PLAYERSTATE_BUSTED;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);

    ResetState();
    s_cutsceneRunning = true;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);

    ResetState();
    s_cutsceneProcessing = true;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);

    ResetState();
    CReplay::Mode = REPLAY_MODE_PLAYBACK;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);

    ResetState();
    s_hasPlayerPed = false;
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_UNAVAILABLE);

    // Normal play toggles activation and deactivation cleanly.
    ResetState();
    CHECK(CCheat::SubmitCheatCode("hesoyam") == CCheat::CHEAT_SUBMIT_ACTIVATED);
    CHECK(s_activations == 1 && s_statIncrements == 1 && CCheat::m_bHasPlayerCheated == 1);
    CHECK(strcmp(s_lastHelpKey, "CHEAT1") == 0);
    CHECK(CCheat::SubmitCheatCode("HESOYAM") == CCheat::CHEAT_SUBMIT_DEACTIVATED);
    CHECK(s_activations == 2 && s_statIncrements == 2);
    CHECK(strcmp(s_lastHelpKey, "CHEAT8") == 0);

    if (failures) {
        printf("cheat_submit_3ds: %d failed\n", failures);
        return 1;
    }
    printf("cheat_submit_3ds: ok\n");
    return 0;
}
