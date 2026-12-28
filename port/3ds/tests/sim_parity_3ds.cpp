// Host unit test comparing extracted automobile wheel math and script start order against the PC formulas.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

typedef int int32;
typedef unsigned char UInt8;
typedef signed char Int8;
typedef short Int16;
typedef int Int32;
typedef unsigned char Bool8;

const Bool8 TRUE = 1;
const Bool8 FALSE = 0;

uint32_t FloatBits(float value)
{
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

bool FloatsBitEqual(float a, float b)
{
    return FloatBits(a) == FloatBits(b);
}

int32_t UlpDistance(float a, float b)
{
    uint32_t ba = FloatBits(a);
    uint32_t bb = FloatBits(b);
    int32_t ia = (ba & 0x80000000u) ? (int32_t)(0x80000000u - ba) : (int32_t)ba;
    int32_t ib = (bb & 0x80000000u) ? (int32_t)(0x80000000u - bb) : (int32_t)bb;
    int32_t diff = ia - ib;
    return diff < 0 ? -diff : diff;
}

// Minimal layout matching the extracted CAutomobile wheel ratio and wheel height loops.
struct MockVector
{
    float z;
};

struct MockColLine
{
    MockVector m_vecStart;
};

struct MockColData
{
    MockColLine m_pLineArray[4];
};

struct MockAutomobile
{
    static const int MAX_WHEELS = 4;
    static const int MODEL_RCBARON = 1;

    struct Flags
    {
        bool bIsMonsterTruck;
    } m_nAutomobileFlags;

    float m_fSuspensionLength[MAX_WHEELS];
    float m_fLineLength[MAX_WHEELS];
    float m_aWheelRatios[MAX_WHEELS];
    MockColData colData;
    MockColData *pColData;

    MockAutomobile() : pColData(&colData)
    {
        memset(&m_nAutomobileFlags, 0, sizeof(m_nAutomobileFlags));
        memset(m_fSuspensionLength, 0, sizeof(m_fSuspensionLength));
        memset(m_fLineLength, 0, sizeof(m_fLineLength));
        memset(m_aWheelRatios, 0, sizeof(m_aWheelRatios));
        memset(&colData, 0, sizeof(colData));
    }

    int GetModelIndex() const
    {
        return 0;
    }

    void ProcessFlyingCarStuff() {}
    void DoBurstAndSoftGroundRatios() {}

    void ComputeWheelRatios()
    {
#include "wheel_ratio.inc"
    }

    void ComputeWheelHeights(float *outHeights)
    {
#include "wheel_height.inc"
            outHeights[i] = fHeight;
        }
    }
};

// Reference PC wheel ratio and wheel height formulas.
float ReferenceWheelRatio(float w, float s, float l)
{
    float ratio = 1.0f - s / l;
    return (w - ratio) / (1.0f - ratio);
}

float ReferenceWheelHeight(float startZ, float w, float s, float l)
{
    float ratio = 1.0f - s / l;
    ratio = (w - ratio) / (1.0f - ratio);
    float fHeight = startZ;
    if (ratio > 0.0f)
        fHeight -= s * ratio;
    return fHeight;
}

// Previously rewritten formulas kept here only to confirm rounding and zero-length differences.
float RewrittenWheelRatio(float w, float s, float l)
{
    if (s != 0.0f)
        return 1.0f + (w - 1.0f) * (l / s);
    return w;
}

float RewrittenWheelHeight(float startZ, float w, float s, float l)
{
    float fHeight = startZ;
    if (s > 0.0f) {
        float fOffset = s + (w - 1.0f) * l;
        if (fOffset > 0.0f)
            fHeight -= fOffset;
    } else if (s < 0.0f) {
        float ratio = 1.0f + (w - 1.0f) * (l / s);
        if (ratio > 0.0f)
            fHeight -= s * ratio;
    }
    return fHeight;
}

// Verify wheel ratio and wheel height match the PC expressions bit-for-bit across handling ranges.
void CheckWheelMath()
{
    // Suspension lengths covering ground and air entries of the handling table (upper - lower in metres).
    static const float susLengths[] = {
        0.05f, 0.10f, 0.14f, 0.15f, 0.20f, 0.25f, 0.28f, 0.29f, 0.30f, 0.32f, 0.34f, 0.35f,
        0.36f, 0.38f, 0.40f, 0.41f, 0.42f, 0.43f, 0.44f, 0.45f, 0.46f, 0.47f, 0.48f, 0.49f,
        0.50f, 0.52f, 0.53f, 0.54f, 0.55f, 0.56f, 0.58f, 0.60f, 0.64f, 0.65f, 0.70f, 0.75f,
        0.80f, 0.90f, 1.00f, 1.10f,
    };
    // Wheel scales spanning the vehicle definitions table (diameter in metres).
    static const float wheelScales[] = {
        0.25f, 0.26f, 0.30f, 0.40f, 0.45f, 0.50f, 0.52f, 0.56f, 0.60f, 0.62f, 0.64f, 0.65f,
        0.66f, 0.68f, 0.70f, 0.72f, 0.74f, 0.75f, 0.76f, 0.768f, 0.78f, 0.80f, 0.82f, 0.84f,
        0.85f, 0.86f, 0.864f, 0.894f, 0.90f, 0.914f, 0.92f, 0.936f, 0.95f, 1.00f, 1.06f,
        1.082f, 1.10f, 1.12f, 1.14f, 1.18f, 1.20f, 1.30f, 1.366f, 1.50f, 2.28f,
    };
    static const float startHeights[] = {-0.65f, -0.20f, 0.0f, 0.25f, 0.75f};

    const int numSus = (int)(sizeof(susLengths) / sizeof(susLengths[0]));
    const int numScales = (int)(sizeof(wheelScales) / sizeof(wheelScales[0]));
    const int numStarts = (int)(sizeof(startHeights) / sizeof(startHeights[0]));

    int totalCases = 0;
    int ratioRewrittenDiffs = 0;
    int heightRewrittenDiffs = 0;
    int32_t maxRatioUlps = 0;
    int32_t maxHeightUlps = 0;

    for (int si = 0; si < numSus; si++) {
        for (int wi = 0; wi < numScales; wi++) {
            const float s = susLengths[si];
            const float l = s + wheelScales[wi] * 0.5f;
            const float startZ = startHeights[(si + wi) % numStarts];

            for (int ri = 0; ri <= 200; ri++) {
                const float w = (float)ri / 200.0f;
                MockAutomobile car;
                for (int k = 0; k < 4; k++) {
                    car.m_fSuspensionLength[k] = s;
                    car.m_fLineLength[k] = l;
                    car.m_aWheelRatios[k] = w;
                    car.colData.m_pLineArray[k].m_vecStart.z = startZ;
                }

                float heights[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                car.ComputeWheelHeights(heights);
                const float refHeight = ReferenceWheelHeight(startZ, w, s, l);
                for (int k = 0; k < 4; k++)
                    CHECK(FloatsBitEqual(heights[k], refHeight));

                car.ComputeWheelRatios();
                const float refRatio = ReferenceWheelRatio(w, s, l);
                for (int k = 0; k < 4; k++)
                    CHECK(FloatsBitEqual(car.m_aWheelRatios[k], refRatio));

                if (ri == 200) {
                    CHECK(FloatsBitEqual(refRatio, 1.0f));
                    CHECK(FloatsBitEqual(car.m_aWheelRatios[0], 1.0f));
                }

                const float oldRatio = RewrittenWheelRatio(w, s, l);
                if (!FloatsBitEqual(oldRatio, refRatio)) {
                    ratioRewrittenDiffs++;
                    int32_t ulps = UlpDistance(oldRatio, refRatio);
                    if (ulps > maxRatioUlps)
                        maxRatioUlps = ulps;
                }

                const float oldHeight = RewrittenWheelHeight(startZ, w, s, l);
                if (!FloatsBitEqual(oldHeight, refHeight)) {
                    heightRewrittenDiffs++;
                    int32_t ulps = UlpDistance(oldHeight, refHeight);
                    if (ulps > maxHeightUlps)
                        maxHeightUlps = ulps;
                }

                totalCases++;
            }
        }
    }

    // Monster trucks bypass the suspension ratio rescaling loop.
    {
        MockAutomobile monster;
        monster.m_nAutomobileFlags.bIsMonsterTruck = true;
        for (int k = 0; k < 4; k++) {
            monster.m_fSuspensionLength[k] = 0.75f;
            monster.m_fLineLength[k] = 1.50f;
            monster.m_aWheelRatios[k] = 0.42f;
        }
        monster.ComputeWheelRatios();
        for (int k = 0; k < 4; k++)
            CHECK(FloatsBitEqual(monster.m_aWheelRatios[k], 0.42f));
    }

    // Zero suspension length divides by zero in the PC expression rather than leaving W unchanged.
    {
        MockAutomobile zeroSus;
        zeroSus.m_fSuspensionLength[0] = 0.0f;
        zeroSus.m_fLineLength[0] = 0.35f;
        zeroSus.m_aWheelRatios[0] = 0.50f;
        for (int k = 1; k < 4; k++) {
            zeroSus.m_fSuspensionLength[k] = 0.35f;
            zeroSus.m_fLineLength[k] = 0.70f;
            zeroSus.m_aWheelRatios[k] = 1.0f;
        }
        zeroSus.ComputeWheelRatios();
        CHECK(!isfinite(zeroSus.m_aWheelRatios[0]));
        CHECK(FloatsBitEqual(RewrittenWheelRatio(0.50f, 0.0f, 0.35f), 0.50f));
    }

    CHECK(ratioRewrittenDiffs > 0);
    CHECK(heightRewrittenDiffs > 0);
    printf("wheel parity: %d cases bit-equal; rewritten diffs ratio=%d (max %d ulps) height=%d (max %d ulps)\n",
           totalCases, ratioRewrittenDiffs, (int)maxRatioUlps, heightRewrittenDiffs, (int)maxHeightUlps);
}

// Minimal script list environment matching the extracted script.cpp functions and command case.
enum
{
    COMMAND_START_NEW_SCRIPT = 1,
    COMMAND_GOSUB = 2
};

}  // namespace

struct CRunningScript
{
    CRunningScript *pNext;
    CRunningScript *pPrevious;
    char ScriptName[8];
    UInt8 *PCPointer;
    Bool8 bActive;
    int pendingChildOffset;
    int childCount;
    int startCalls;

    void Init()
    {
        pNext = NULL;
        pPrevious = NULL;
        memset(ScriptName, 0, sizeof(ScriptName));
        PCPointer = NULL;
        bActive = FALSE;
        pendingChildOffset = -1;
        childCount = 0;
        startCalls = 0;
    }

    void RemoveScriptFromList(CRunningScript **ppList);
    void AddScriptToList(CRunningScript **ppList);
    void CollectParameters(Int16 count);
    void ReadParametersForNewlyStartedScript(CRunningScript *pNewOne);
    Int8 ProcessCommands0To99(Int32 CurrCommand);
};

Int32 ScriptParams[4];

struct CTheScripts
{
    static const int NUM_SCRIPTS = 8;
    static CRunningScript *pIdleScripts;
    static CRunningScript *pActiveScripts;
    static UInt8 ScriptSpace[64];

    static Bool8 AllScriptsRunning()
    {
        return pIdleScripts == NULL ? TRUE : FALSE;
    }

    static CRunningScript *StartNewScript(UInt8 *pStartPC);
};

CRunningScript *CTheScripts::pIdleScripts = NULL;
CRunningScript *CTheScripts::pActiveScripts = NULL;
UInt8 CTheScripts::ScriptSpace[64];

#include "script_list.inc"

void CRunningScript::CollectParameters(Int16 count)
{
    if (count == 1)
        ScriptParams[0] = pendingChildOffset;
}

void CRunningScript::ReadParametersForNewlyStartedScript(CRunningScript *pNewOne)
{
    if (pNewOne) {
        if (childCount == 0)
            strcpy(pNewOne->ScriptName, "child1");
        else
            strcpy(pNewOne->ScriptName, "child2");
        childCount++;
    }
}

Int8 CRunningScript::ProcessCommands0To99(Int32 CurrCommand)
{
    switch (CurrCommand) {
#include "script_start_cmd.inc"
    case COMMAND_GOSUB:
        return -1;
    }
    return -1;
}

namespace {

void CheckActiveListIntegrity(int expectedCount)
{
    int count = 0;
    CRunningScript *prev = NULL;
    for (CRunningScript *cur = CTheScripts::pActiveScripts; cur; cur = cur->pNext) {
        CHECK(cur->pPrevious == prev);
        CHECK(cur->bActive == TRUE);
        prev = cur;
        count++;
        CHECK(count <= CTheScripts::NUM_SCRIPTS);
    }
    CHECK(count == expectedCount);
}

void CheckStartOrderForName(const char *starterName)
{
    CRunningScript pool[CTheScripts::NUM_SCRIPTS];
    CTheScripts::pIdleScripts = NULL;
    CTheScripts::pActiveScripts = NULL;
    for (int i = CTheScripts::NUM_SCRIPTS - 1; i >= 0; i--) {
        pool[i].Init();
        pool[i].AddScriptToList(&CTheScripts::pIdleScripts);
    }

    CRunningScript *starter = CTheScripts::StartNewScript(&CTheScripts::ScriptSpace[0]);
    CHECK(starter != NULL);
    strcpy(starter->ScriptName, starterName);
    starter->pendingChildOffset = 8;

    // Frame N: walk active list as CTheScripts::Process does while starter starts child1 and child2.
    char frameNOrder[4][8];
    int frameNCount = 0;
    CRunningScript *cur = CTheScripts::pActiveScripts;
    while (cur) {
        CRunningScript *next = cur->pNext;
        strcpy(frameNOrder[frameNCount++], cur->ScriptName);
        if (cur == starter) {
            CHECK(cur->ProcessCommands0To99(COMMAND_START_NEW_SCRIPT) == 0);
            cur->pendingChildOffset = 16;
            CHECK(cur->ProcessCommands0To99(COMMAND_START_NEW_SCRIPT) == 0);
        }
        cur = next;
    }
    CHECK(frameNCount == 1);
    CHECK(strcmp(frameNOrder[0], starterName) == 0);
    CheckActiveListIntegrity(3);

    // Frame N+1: PC runs newly started scripts from the head before their starter in LIFO order.
    char frameNextOrder[4][8];
    int frameNextCount = 0;
    cur = CTheScripts::pActiveScripts;
    while (cur) {
        CRunningScript *next = cur->pNext;
        strcpy(frameNextOrder[frameNextCount++], cur->ScriptName);
        cur = next;
    }
    CHECK(frameNextCount == 3);
    CHECK(strcmp(frameNextOrder[0], "child2") == 0);
    CHECK(strcmp(frameNextOrder[1], "child1") == 0);
    CHECK(strcmp(frameNextOrder[2], starterName) == 0);
    CHECK(CTheScripts::pActiveScripts->PCPointer == &CTheScripts::ScriptSpace[16]);
    CHECK(CTheScripts::pActiveScripts->pNext->PCPointer == &CTheScripts::ScriptSpace[8]);
    CHECK(CTheScripts::pActiveScripts->pNext->pNext == starter);
}

void CheckScriptStartOrder()
{
    CheckStartOrderForName("dance");
    CheckStartOrderForName("main");
    printf("script start order: dance and main match PC head-insertion order\n");
}

}  // namespace

int main()
{
    CheckWheelMath();
    CheckScriptStartOrder();
    if (failures)
        fprintf(stderr, "%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
