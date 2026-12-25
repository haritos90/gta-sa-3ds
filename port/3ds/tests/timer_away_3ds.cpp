// Host test of the game clock around a visit to the HOME Menu:
// - the first frame back is as long as any other
// - a visit inside a load that CTimer::Suspend leaves out is not left out twice
#include "Core/Timer.h"
#include "Renderer/specialfx.h"
#include "repeatable_3ds.h"

#include <windows.h>

#include <math.h>
#include <stdio.h>

bool CSpecialFX::bSnapShotActive;

namespace {

const int TICKS_PER_MS = 268111;
const int FRAME_MS = 33;
const int AWAY_MS = 5000;

int failures;
long long ticks = 1000LL * TICKS_PER_MS;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void Pass(int ms)
{
    ticks += (long long)ms * TICKS_PER_MS;
}

void VisitHome()
{
    CTimer::StartWindowAway();
    Pass(AWAY_MS);
    CTimer::EndWindowAway();
}

// Play a frame that began when the last one ended, and check the time that the game sees.
void CheckFrame(int ms)
{
    const uint32 clock = CTimer::GetTimeInMilliseconds();
    const uint32 nonClipped = CTimer::GetTimeInMillisecondsNonClipped();
    CTimer::Update();
    const float stepMs = CTimer::GetTimeStepNonClipped() * TIMER_MS_PER_STEP;
    if (fabsf(stepMs - ms) > 0.1f)
        printf("a frame of %d ms has an unclipped step of %.1f ms\n", ms, stepMs);
    CHECK(fabsf(stepMs - ms) <= 0.1f);
    // The clocks add whole milliseconds and carry the rest.
    CHECK(CTimer::GetTimeInMilliseconds() - clock <= (uint32)ms + 1);
    CHECK(CTimer::GetTimeInMillisecondsNonClipped() - nonClipped <= (uint32)ms + 1);
}

void TestVisitBetweenFrames()
{
    Pass(FRAME_MS);
    CheckFrame(FRAME_MS);
    VisitHome();
    Pass(FRAME_MS);
    CheckFrame(FRAME_MS);
    Pass(FRAME_MS);
    CheckFrame(FRAME_MS);
}

// A wait for sounds finds the HOME button in the middle of a frame.
void TestVisitInsideFrame()
{
    Pass(10);
    VisitHome();
    Pass(5);
    VisitHome();
    Pass(FRAME_MS - 15);
    CheckFrame(FRAME_MS);
}

void TestVisitInsideSuspendedLoad()
{
    Pass(10);
    CTimer::Suspend();
    Pass(200);
    VisitHome();
    Pass(300);
    CTimer::Suspend();
    VisitHome();
    CTimer::Resume();
    Pass(100);
    CTimer::Resume();
    Pass(FRAME_MS - 10);
    CheckFrame(FRAME_MS);

    // A visit after the load leaves the load's own time alone.
    CTimer::Suspend();
    Pass(200);
    CTimer::Resume();
    VisitHome();
    Pass(FRAME_MS);
    CheckFrame(FRAME_MS);
}

}  // namespace

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *count)
{
    count->QuadPart = ticks;
    return TRUE;
}

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *frequency)
{
    frequency->QuadPart = 1000LL * TICKS_PER_MS;
    return TRUE;
}

RwUInt32 RsTimer()
{
    return 0;
}

bool PortRepeatable()
{
    return false;
}

int main()
{
    CTimer::Initialise();
    TestVisitBetweenFrames();
    TestVisitInsideFrame();
    TestVisitInsideSuspendedLoad();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("timer_away_3ds: all checks passed\n");
    return 0;
}
