// Host test for New 3DS positional button-sequence cheat mapping and edge triggers.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cheat_pad_3ds.h"

static int failures;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                                                             \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// Same JamCRC algorithm as CKeyGen::GetKey in src/Game/Core/KeyGen.cpp.
static uint32_t JamCrc(const char *text)
{
    uint32_t crc = 0xffffffffu;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        crc ^= (uint32_t)(*p);
        for (int b = 0; b < 8; b++)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xedb88320u) : (crc >> 1);
    }
    return crc;
}

static const int PAD_CHEAT_STRING_LEN = 12;
static const int CHEAT_MIN_LENGTH = 6;

static char s_buffer[PAD_CHEAT_STRING_LEN + 1];
static bool s_held[PORT3DS_PAD_CHEAT_BUTTON_COUNT];
static uint32_t s_lastFrame;
static int s_matchedSlot;
static uint32_t s_matchedHash;
static int s_matchCount;

struct ExpectedCheat {
    const char *name;
    uint32_t hashKey;
    int slot;
    int len;
    uint32_t buttons[PAD_CHEAT_STRING_LEN];
};

static const ExpectedCheat kExpectedCheats[] = {
    {"MONEYARMOURHEALTH",
     0x207be5a5u,
     3,
     12,
     {PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_ZR, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_B,
      PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_DOWN, PORT3DS_CHEAT_BTN_DPAD_RIGHT,
      PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_DOWN,
      PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_DPAD_UP}},
    {"WEAPON1",
     0x518bad1eu,
     0,
     12,
     {PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_ZR, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_ZR,
      PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_DOWN, PORT3DS_CHEAT_BTN_DPAD_RIGHT,
      PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_DOWN,
      PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_DPAD_UP}},
    {"JETPACK",
     0xb40e31e5u,
     64,
     10,
     {PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_ZL,
      PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_ZR, PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_DOWN,
      PORT3DS_CHEAT_BTN_DPAD_LEFT, PORT3DS_CHEAT_BTN_DPAD_RIGHT}},
    {"FLYBOY",
     0x103fb71cu,
     50,
     9,
     {PORT3DS_CHEAT_BTN_X, PORT3DS_CHEAT_BTN_X, PORT3DS_CHEAT_BTN_Y, PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_B,
      PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_DPAD_DOWN, PORT3DS_CHEAT_BTN_DPAD_UP}},
    {"TANK",
     0x9454290du,
     17,
     12,
     {PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_A,
      PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_L, PORT3DS_CHEAT_BTN_ZL, PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_X,
      PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_X}},
    {"WANTEDLEVELDOWN",
     0x4dcf6ee5u,
     5,
     10,
     {PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_ZR,
      PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_DOWN, PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_DOWN,
      PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_DOWN}},
    {"STOCKCAR2",
     0xe5bb7de4u,
     19,
     8,
     {PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_L,
      PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_Y, PORT3DS_CHEAT_BTN_ZL}},
    {"BACKTOTHEFUTURE",
     0xfd27f498u,
     34,
     8,
     {PORT3DS_CHEAT_BTN_DPAD_RIGHT, PORT3DS_CHEAT_BTN_ZR, PORT3DS_CHEAT_BTN_A, PORT3DS_CHEAT_BTN_R,
      PORT3DS_CHEAT_BTN_ZL, PORT3DS_CHEAT_BTN_Y, PORT3DS_CHEAT_BTN_R, PORT3DS_CHEAT_BTN_ZR}},
    {"TAXINITRO",
     0x77c91c9bu,
     91,
     9,
     {PORT3DS_CHEAT_BTN_DPAD_UP, PORT3DS_CHEAT_BTN_B, PORT3DS_CHEAT_BTN_X, PORT3DS_CHEAT_BTN_B, PORT3DS_CHEAT_BTN_X,
      PORT3DS_CHEAT_BTN_B, PORT3DS_CHEAT_BTN_Y, PORT3DS_CHEAT_BTN_ZR, PORT3DS_CHEAT_BTN_DPAD_RIGHT}},
};

static void ResetPadState()
{
    memset(s_buffer, 0, sizeof(s_buffer));
    memset(s_held, 0, sizeof(s_held));
    s_lastFrame = 1;
    s_matchedSlot = -1;
    s_matchedHash = 0;
    s_matchCount = 0;
}

static void PushCheatCode(char ch, uint32_t expectedHash, int expectedSlot)
{
    for (int i = PAD_CHEAT_STRING_LEN - 2; i >= 0; i--)
        s_buffer[i + 1] = s_buffer[i];
    s_buffer[0] = ch;
    s_buffer[PAD_CHEAT_STRING_LEN] = '\0';

    const int len = (int)strlen(s_buffer);
    if (len < CHEAT_MIN_LENGTH)
        return;

    char testStr[PAD_CHEAT_STRING_LEN + 1];
    strcpy(testStr, s_buffer);
    for (int j = len; j >= CHEAT_MIN_LENGTH; j--) {
        const uint32_t hash = JamCrc(testStr);
        if (hash == expectedHash) {
            s_matchedHash = hash;
            s_matchedSlot = expectedSlot;
            s_matchCount++;
            s_buffer[0] = '\0';
            return;
        }
        testStr[j - 1] = '\0';
    }
}

static void StepPadFrame(uint32_t frameCounter, uint32_t rawMask, uint32_t expectedHash, int expectedSlot)
{
    const bool takePresses = frameCounter == s_lastFrame + 1;
    s_lastFrame = frameCounter;
    for (int i = 0; i < PORT3DS_PAD_CHEAT_BUTTON_COUNT; i++) {
        const bool held = (rawMask & Port3dsPadCheatButtonBit(i)) != 0;
        if (held && !s_held[i] && takePresses)
            PushCheatCode(Port3dsPadCheatButtonCode(i), expectedHash, expectedSlot);
        s_held[i] = held;
    }
}

static void TestMappingTable()
{
    const char expectedOrder[] = "TCXSUDLR1234";
    uint32_t seenBits = 0;
    CHECK(Port3dsPadCheatButtonBit(-1) == 0u);
    CHECK(Port3dsPadCheatButtonBit(PORT3DS_PAD_CHEAT_BUTTON_COUNT) == 0u);
    CHECK(Port3dsPadCheatButtonCode(-1) == '\0');
    CHECK(Port3dsPadCheatButtonCode(PORT3DS_PAD_CHEAT_BUTTON_COUNT) == '\0');

    for (int i = 0; i < PORT3DS_PAD_CHEAT_BUTTON_COUNT; i++) {
        const uint32_t bit = Port3dsPadCheatButtonBit(i);
        CHECK(bit != 0u);
        CHECK((bit & (bit - 1u)) == 0u);
        CHECK((seenBits & bit) == 0u);
        seenBits |= bit;
        CHECK(Port3dsPadCheatButtonCode(i) == expectedOrder[i]);
    }
}

static void TestCheatSequences()
{
    const int count = (int)(sizeof(kExpectedCheats) / sizeof(kExpectedCheats[0]));
    for (int c = 0; c < count; c++) {
        const ExpectedCheat &cheat = kExpectedCheats[c];
        ResetPadState();
        uint32_t frame = 2;
        for (int i = 0; i < cheat.len; i++) {
            StepPadFrame(frame++, cheat.buttons[i], cheat.hashKey, cheat.slot);
            StepPadFrame(frame++, 0u, cheat.hashKey, cheat.slot);
        }
        if (s_matchCount != 1 || s_matchedHash != cheat.hashKey || s_matchedSlot != cheat.slot) {
            printf("FAIL cheat %s: count=%d hash=0x%08x slot=%d\n", cheat.name, s_matchCount, s_matchedHash,
                   s_matchedSlot);
            failures++;
        }
    }
}

static void TestPauseEdgeSuppressionAndOrder()
{
    ResetPadState();
    // Initial idle frame establishes frame continuity.
    StepPadFrame(2, 0u, 0u, -1);
    CHECK(s_buffer[0] == '\0');

    // Frame gap simulates pause/menu: holding R records held state without firing.
    StepPadFrame(10, PORT3DS_CHEAT_BTN_R, 0u, -1);
    CHECK(s_buffer[0] == '\0');

    // Continued hold on the next active frame must remain suppressed.
    StepPadFrame(11, PORT3DS_CHEAT_BTN_R, 0u, -1);
    CHECK(s_buffer[0] == '\0');

    // Release and press again fires the button code.
    StepPadFrame(12, 0u, 0u, -1);
    StepPadFrame(13, PORT3DS_CHEAT_BTN_R, 0u, -1);
    CHECK(strcmp(s_buffer, "3") == 0);

    // Simultaneous presses append in PS2 DoCheats order (X then A then ZR).
    StepPadFrame(14, 0u, 0u, -1);
    StepPadFrame(15, PORT3DS_CHEAT_BTN_ZR | PORT3DS_CHEAT_BTN_A | PORT3DS_CHEAT_BTN_X, 0u, -1);
    CHECK(strcmp(s_buffer, "4CT3") == 0);
}

int main()
{
    TestMappingTable();
    TestCheatSequences();
    TestPauseEdgeSuppressionAndOrder();

    if (failures) {
        printf("cheat_pad_3ds: %d failed\n", failures);
        return 1;
    }
    printf("cheat_pad_3ds: ok\n");
    return 0;
}
