#include "stream_shortage_3ds.h"

#include <stdio.h>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const unsigned char LIMIT = 5;
const unsigned char GIVEN_UP = 0xff;

void TestHold()
{
    static PortStreamShortage state;
    CHECK(!PortStreamShortageHeld(&state, 0, 0));

    // A held file waits the whole time, and no other file waits with it
    PortStreamShortageHold(&state, 0, 100);
    for (unsigned int frame = 100; frame < 100 + PORT_STREAM_SHORTAGE_FRAMES; frame++) {
        CHECK(PortStreamShortageHeld(&state, 0, frame));
        CHECK(!PortStreamShortageHeld(&state, 7, frame));
    }
    CHECK(!PortStreamShortageHeld(&state, 0, 100 + PORT_STREAM_SHORTAGE_FRAMES) && state.held == 0);

    // Files that fail later wait for what is left, and one failure more changes nothing
    PortStreamShortageHold(&state, 7, 200);
    PortStreamShortageHold(&state, 7, 210);
    PortStreamShortageHold(&state, 8, 210);
    CHECK(state.held == 2 && PortStreamShortageHeld(&state, 7, 214) && PortStreamShortageHeld(&state, 8, 214));
    CHECK(!PortStreamShortageHeld(&state, 8, 200 + PORT_STREAM_SHORTAGE_FRAMES) && state.held == 0);
    // The next failure starts a whole wait
    PortStreamShortageHold(&state, 8, 215);
    CHECK(PortStreamShortageHeld(&state, 8, 229) && !PortStreamShortageHeld(&state, 7, 229));
    PortStreamShortageReset(&state);
    CHECK(!PortStreamShortageHeld(&state, 8, 216));

    // The counter wraps, and a counter that starts again ends the wait
    PortStreamShortageHold(&state, 3, 0xfffffffeu);
    CHECK(PortStreamShortageHeld(&state, 3, 0xfffffffeu) && PortStreamShortageHeld(&state, 3, 5));
    CHECK(!PortStreamShortageHeld(&state, 3, 0xfffffffeu + PORT_STREAM_SHORTAGE_FRAMES));
    PortStreamShortageHold(&state, 3, 90000);
    CHECK(!PortStreamShortageHeld(&state, 3, 1) && state.held == 0);
}

void TestManyFiles()
{
    // However many files fail in one frame, each of them waits
    static PortStreamShortage state;
    for (int i = 0; i < PORT_STREAM_SHORTAGE_FILES; i += 3)
        PortStreamShortageHold(&state, i, 50);
    for (int i = 0; i < PORT_STREAM_SHORTAGE_FILES; i++)
        CHECK(PortStreamShortageHeld(&state, i, 64) == (i % 3 == 0));

    // An index outside the resources is neither held nor written
    PortStreamShortageHold(&state, -1, 50);
    PortStreamShortageHold(&state, PORT_STREAM_SHORTAGE_FILES, 50);
    CHECK(!PortStreamShortageHeld(&state, -1, 50));
    CHECK(!PortStreamShortageHeld(&state, PORT_STREAM_SHORTAGE_FILES, 50));
    CHECK(state.held == (PORT_STREAM_SHORTAGE_FILES + 2) / 3);
}

void TestRetry()
{
    // Damage is counted up to the limit
    unsigned char count = 0;
    for (int i = 1; i < LIMIT; i++)
        CHECK(PortStreamMayRetry(&count, LIMIT, GIVEN_UP, false) && count == i);
    CHECK(!PortStreamMayRetry(&count, LIMIT, GIVEN_UP, false));

    // A shortage is not, and a file that was given up stays so
    count = 4;
    for (int i = 0; i < 1000; i++)
        CHECK(PortStreamMayRetry(&count, LIMIT, GIVEN_UP, true) && count == 4);
    count = GIVEN_UP;
    CHECK(!PortStreamMayRetry(&count, LIMIT, GIVEN_UP, true) && count == GIVEN_UP);
    CHECK(!PortStreamMayRetry(&count, LIMIT, GIVEN_UP, false) && count == GIVEN_UP);
}

int dropped[4];
int drops;
void DropStandIn(int index)
{
    if (drops < 4)
        dropped[drops] = index;
    drops++;
}

void TestNewGame()
{
    // Every file starts again, and only those given up can have a stand-in
    unsigned char counts[8] = {0, 1, GIVEN_UP, 4, 0, 0, GIVEN_UP, 3};
    PortStreamForgetFailures(counts, 8, GIVEN_UP, DropStandIn);
    CHECK(drops == 2 && dropped[0] == 2 && dropped[1] == 6);
    for (int i = 0; i < 8; i++)
        CHECK(counts[i] == 0);
}

}  // namespace

int main()
{
    TestHold();
    TestManyFiles();
    TestRetry();
    TestNewGame();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all stream shortage checks passed\n");
    return 0;
}
