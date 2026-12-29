#include "suspend_3ds.h"
#include "cpp_3ds.h"
#include "gyro_3ds.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    APTHOOK_ONSUSPEND = 0,
    APTHOOK_ONRESTORE,
    APTHOOK_ONSLEEP,
    APTHOOK_ONWAKEUP,
    APTHOOK_ONEXIT,
    APTHOOK_COUNT
} APT_HookType;

typedef void (*aptHookFn)(APT_HookType hook, void *param);

typedef struct tag_aptHookCookie {
    struct tag_aptHookCookie *next;
    aptHookFn callback;
    void *param;
} aptHookCookie;

namespace {

int failures;
aptHookCookie *hookHead;
int hookCount;
char callLog[64][32];
int callCount;
int renderResumeCalls;
int gammaResumeCalls;
int gyroSuspendCalls;
int gyroResumeCalls;
int cppSuspendCalls;
int cppResumeCalls;
bool lastRenderHomeSuspend;
// Stops and starts of the game clock, and the calls logged before the last of each.
int clockStops, clockStarts;
int clockStopAt, clockStartAt;

// Answers of the system to the next read of its requests.
bool homePressed;
bool closeAsked;
int requestReads;
jmp_buf processEnd;
bool exitingAtEnd;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void Record(const char *entry)
{
    if (callCount < 64) {
        snprintf(callLog[callCount], sizeof(callLog[callCount]), "%s", entry);
        callCount++;
    }
}

void ResetLog()
{
    callCount = 0;
    renderResumeCalls = 0;
    gammaResumeCalls = 0;
    gyroSuspendCalls = 0;
    gyroResumeCalls = 0;
    cppSuspendCalls = 0;
    cppResumeCalls = 0;
    lastRenderHomeSuspend = false;
    clockStops = clockStarts = 0;
    clockStopAt = clockStartAt = -1;
}

void TriggerHook(APT_HookType type)
{
    for (aptHookCookie *cookie = hookHead; cookie; cookie = cookie->next) {
        if (cookie->callback)
            cookie->callback(type, cookie->param);
    }
}

}  // namespace

extern "C" void aptHook(aptHookCookie *cookie, aptHookFn callback, void *param)
{
    cookie->callback = callback;
    cookie->param = param;
    cookie->next = hookHead;
    hookHead = cookie;
    hookCount++;
}

extern "C" bool aptShouldJumpToHome(void)
{
    return homePressed;
}

extern "C" bool aptMainLoop(void)
{
    requestReads++;
    if (homePressed) {
        homePressed = false;
        TriggerHook(APTHOOK_ONSUSPEND);
        // Close in the HOME Menu comes back without a restore.
        if (!closeAsked)
            TriggerHook(APTHOOK_ONRESTORE);
    }
    return !closeAsked;
}

extern "C" void aptUnhook(aptHookCookie *cookie)
{
    aptHookCookie **link = &hookHead;
    while (*link) {
        if (*link == cookie) {
            *link = cookie->next;
            cookie->next = NULL;
            hookCount--;
            return;
        }
        link = &(*link)->next;
    }
}

void PortClockSuspend()
{
    clockStops++;
    clockStopAt = callCount;
}
void PortClockResume()
{
    clockStarts++;
    clockStartAt = callCount;
}
void PortSkinSuspend() { Record("skin:suspend"); }
void PortSkinResume() { Record("skin:resume"); }
void PortRenderSuspend(bool isHomeSuspend)
{
    lastRenderHomeSuspend = isHomeSuspend;
    Record(isHomeSuspend ? "render:suspend:home" : "render:suspend:sleep");
}
void PortRenderOnResumeFrame()
{
    renderResumeCalls++;
    Record("render:resume");
}
void PortStreamThreadSuspend() { Record("stream:suspend"); }
void PortStreamThreadResume() { Record("stream:resume"); }
void PortSmoothFadeSuspend() { Record("smoothfade:suspend"); }
void PortSmoothFadeResume() { Record("smoothfade:resume"); }
void PortAudioSuspend() { Record("audio:suspend"); }
void PortAudioResume() { Record("audio:resume"); }
void PortCdStreamSuspend() { Record("cdstream:suspend"); }
void PortCdStreamResume() { Record("cdstream:resume"); }
void PortGeoCacheSuspend() { Record("geocache:suspend"); }
void PortGeoCacheResume() { Record("geocache:resume"); }
void PortPlayerCacheSuspend() { Record("playercache:suspend"); }
void PortSettingsSuspend() { Record("settings:suspend"); }
void PortUpdateSuspend() { Record("updater:suspend"); }
void PortDiagSuspend() { Record("diag:suspend"); }
void PortDiagResume() { Record("diag:resume"); }
void PortGammaSuspend() { Record("gamma:suspend"); }
void PortGammaOnResumeFrame()
{
    gammaResumeCalls++;
    Record("gamma:resume");
}
void PortGyroSuspend()
{
    gyroSuspendCalls++;
    Record("gyro:suspend");
}
void PortGyroOnResumeFrame()
{
    gyroResumeCalls++;
    Record("gyro:resume");
}
void PortCppSuspend()
{
    cppSuspendCalls++;
    Record("cpp:suspend");
}
void PortCppOnResumeFrame()
{
    cppResumeCalls++;
    Record("cpp:resume");
}

namespace {

void TestSuspendAndResumeOrder()
{
    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);
    CHECK(!PortSuspendActive());
    CHECK(!PortSuspendExiting());

    // Fast-path frame check does nothing before any suspend occurs.
    CHECK(!PortSuspendOnResumeFrame());
    CHECK(callCount == 0);

    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(PortSuspendActive());
    CHECK(lastRenderHomeSuspend);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 14);
    CHECK(strcmp(callLog[0], "render:suspend:home") == 0);
    CHECK(strcmp(callLog[1], "skin:suspend") == 0);
    CHECK(strcmp(callLog[2], "stream:suspend") == 0);
    CHECK(strcmp(callLog[3], "smoothfade:suspend") == 0);
    CHECK(strcmp(callLog[4], "audio:suspend") == 0);
    CHECK(strcmp(callLog[5], "cdstream:suspend") == 0);
    CHECK(strcmp(callLog[6], "geocache:suspend") == 0);
    CHECK(strcmp(callLog[7], "playercache:suspend") == 0);
    CHECK(strcmp(callLog[8], "updater:suspend") == 0);
    CHECK(strcmp(callLog[9], "settings:suspend") == 0);
    CHECK(strcmp(callLog[10], "gamma:suspend") == 0);
    CHECK(strcmp(callLog[11], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[12], "cpp:suspend") == 0);
    CHECK(strcmp(callLog[13], "diag:suspend") == 0);

    // Duplicate sleep or suspend hooks while already suspended are idempotent.
    TriggerHook(APTHOOK_ONSLEEP);
    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(callCount == 14);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(PortSuspendActive());
    CHECK(lastRenderHomeSuspend);

    // Restore and wakeup hooks defer worker wakeup until the main frame returns.
    TriggerHook(APTHOOK_ONWAKEUP);
    TriggerHook(APTHOOK_ONRESTORE);
    CHECK(callCount == 14);
    CHECK(PortSuspendActive());
    CHECK(renderResumeCalls == 0);
    CHECK(gammaResumeCalls == 0);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);

    ResetLog();
    CHECK(PortSuspendResumeGeneration() == 0);
    CHECK(PortSuspendOnResumeFrame());
    CHECK(PortSuspendResumeGeneration() == 1);
    CHECK(!PortSuspendActive());
    CHECK(renderResumeCalls == 1);
    CHECK(gammaResumeCalls == 1);
    CHECK(gyroResumeCalls == 1);
    CHECK(cppResumeCalls == 1);
    CHECK(callCount == 11);
    CHECK(strcmp(callLog[0], "diag:resume") == 0);
    CHECK(strcmp(callLog[1], "geocache:resume") == 0);
    CHECK(strcmp(callLog[2], "cdstream:resume") == 0);
    CHECK(strcmp(callLog[3], "audio:resume") == 0);
    CHECK(strcmp(callLog[4], "smoothfade:resume") == 0);
    CHECK(strcmp(callLog[5], "stream:resume") == 0);
    CHECK(strcmp(callLog[6], "skin:resume") == 0);
    CHECK(strcmp(callLog[7], "render:resume") == 0);
    CHECK(strcmp(callLog[8], "gamma:resume") == 0);
    CHECK(strcmp(callLog[9], "gyro:resume") == 0);
    CHECK(strcmp(callLog[10], "cpp:resume") == 0);

    // Subsequent frame resume checks hit the fast path without repeating callbacks.
    CHECK(!PortSuspendOnResumeFrame());
    CHECK(PortSuspendResumeGeneration() == 1);
    CHECK(callCount == 11);

    PortSuspendShutdown();
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);
}

void TestSleepAndWakeCycle()
{
    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);

    TriggerHook(APTHOOK_ONSLEEP);
    CHECK(PortSuspendActive());
    CHECK(!lastRenderHomeSuspend);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 14);
    CHECK(strcmp(callLog[0], "render:suspend:sleep") == 0);
    CHECK(strcmp(callLog[1], "skin:suspend") == 0);
    CHECK(strcmp(callLog[2], "stream:suspend") == 0);
    CHECK(strcmp(callLog[3], "smoothfade:suspend") == 0);
    CHECK(strcmp(callLog[4], "audio:suspend") == 0);
    CHECK(strcmp(callLog[5], "cdstream:suspend") == 0);
    CHECK(strcmp(callLog[6], "geocache:suspend") == 0);
    CHECK(strcmp(callLog[7], "playercache:suspend") == 0);
    CHECK(strcmp(callLog[8], "updater:suspend") == 0);
    CHECK(strcmp(callLog[9], "settings:suspend") == 0);
    CHECK(strcmp(callLog[10], "gamma:suspend") == 0);
    CHECK(strcmp(callLog[11], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[12], "cpp:suspend") == 0);
    CHECK(strcmp(callLog[13], "diag:suspend") == 0);

    TriggerHook(APTHOOK_ONWAKEUP);
    CHECK(PortSuspendActive());
    CHECK(callCount == 14);
    CHECK(renderResumeCalls == 0);
    CHECK(gammaResumeCalls == 0);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);

    ResetLog();
    CHECK(PortSuspendResumeGeneration() == 0);
    CHECK(PortSuspendOnResumeFrame());
    CHECK(PortSuspendResumeGeneration() == 1);
    CHECK(!PortSuspendActive());
    CHECK(callCount == 11);
    CHECK(renderResumeCalls == 1);
    CHECK(gammaResumeCalls == 1);
    CHECK(gyroResumeCalls == 1);
    CHECK(cppResumeCalls == 1);
    CHECK(strcmp(callLog[0], "diag:resume") == 0);
    CHECK(strcmp(callLog[1], "geocache:resume") == 0);
    CHECK(strcmp(callLog[4], "smoothfade:resume") == 0);
    CHECK(strcmp(callLog[7], "render:resume") == 0);
    CHECK(strcmp(callLog[8], "gamma:resume") == 0);
    CHECK(strcmp(callLog[9], "gyro:resume") == 0);
    CHECK(strcmp(callLog[10], "cpp:resume") == 0);

    PortSuspendShutdown();
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);
}

void TestExitWhileSuspended()
{
    ResetLog();
    PortSuspendInit();
    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(PortSuspendActive());
    CHECK(callCount == 14);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);

    // Exit hook unparks workers for clean shutdown without reloading render or gamma.
    ResetLog();
    TriggerHook(APTHOOK_ONEXIT);
    CHECK(PortSuspendExiting());
    CHECK(renderResumeCalls == 0);
    CHECK(gammaResumeCalls == 0);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 9);
    CHECK(strcmp(callLog[0], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[1], "cpp:suspend") == 0);
    CHECK(strcmp(callLog[2], "diag:resume") == 0);
    CHECK(strcmp(callLog[3], "geocache:resume") == 0);
    CHECK(strcmp(callLog[4], "cdstream:resume") == 0);
    CHECK(strcmp(callLog[5], "audio:resume") == 0);
    CHECK(strcmp(callLog[6], "smoothfade:resume") == 0);
    CHECK(strcmp(callLog[7], "stream:resume") == 0);
    CHECK(strcmp(callLog[8], "skin:resume") == 0);

    // Resume frame and repeated exit or shutdown calls must not double-resume.
    CHECK(!PortSuspendOnResumeFrame());
    PortSuspendOnExit();
    PortSuspendShutdown();
    CHECK(callCount == 9);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(renderResumeCalls == 0);
    CHECK(gammaResumeCalls == 0);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);
    CHECK(hookCount == 0);
}

void TestMainLoopExitWithoutHook()
{
    ResetLog();
    PortSuspendInit();
    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(PortSuspendActive());

    // Closing from HOME Menu returns false from aptMainLoop before ONEXIT fires.
    ResetLog();
    PortSuspendOnExit();
    CHECK(PortSuspendExiting());
    CHECK(renderResumeCalls == 0);
    CHECK(gammaResumeCalls == 0);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 9);
    CHECK(strcmp(callLog[0], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[1], "cpp:suspend") == 0);
    CHECK(strcmp(callLog[2], "diag:resume") == 0);
    CHECK(strcmp(callLog[3], "geocache:resume") == 0);
    CHECK(strcmp(callLog[6], "smoothfade:resume") == 0);
    CHECK(strcmp(callLog[8], "skin:resume") == 0);

    TriggerHook(APTHOOK_ONEXIT);
    PortSuspendShutdown();
    CHECK(callCount == 9);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);
}

void TestDirectExitWithoutSuspend()
{
    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);

    // Direct exit hook without prior suspend still disables gyroscope and IR hardware once.
    TriggerHook(APTHOOK_ONEXIT);
    CHECK(PortSuspendExiting());
    CHECK(callCount == 2);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);
    CHECK(strcmp(callLog[0], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[1], "cpp:suspend") == 0);

    PortSuspendOnExit();
    PortSuspendShutdown();
    CHECK(callCount == 2);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);

    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);

    // Direct main-loop exit without prior suspend also disables gyroscope and IR hardware once.
    PortSuspendOnExit();
    CHECK(PortSuspendExiting());
    CHECK(callCount == 2);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(gyroResumeCalls == 0);
    CHECK(cppResumeCalls == 0);
    CHECK(strcmp(callLog[0], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[1], "cpp:suspend") == 0);

    TriggerHook(APTHOOK_ONEXIT);
    PortSuspendShutdown();
    CHECK(callCount == 2);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);
}

void TestPrepareHomeBeforeAptHook()
{
    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);

    // Pre-suspending before aptJumpToHomeMenu makes the later ONSUSPEND hook idempotent.
    PortSuspendPrepareHome();
    CHECK(PortSuspendActive());
    CHECK(lastRenderHomeSuspend);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 14);
    CHECK(strcmp(callLog[0], "render:suspend:home") == 0);
    CHECK(strcmp(callLog[10], "gamma:suspend") == 0);
    CHECK(strcmp(callLog[11], "gyro:suspend") == 0);
    CHECK(strcmp(callLog[12], "cpp:suspend") == 0);
    CHECK(strcmp(callLog[13], "diag:suspend") == 0);

    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(callCount == 14);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);

    TriggerHook(APTHOOK_ONRESTORE);
    ResetLog();
    CHECK(PortSuspendResumeGeneration() == 0);
    CHECK(PortSuspendOnResumeFrame());
    CHECK(PortSuspendResumeGeneration() == 1);
    CHECK(!PortSuspendActive());
    CHECK(callCount == 11);
    CHECK(renderResumeCalls == 1);
    CHECK(gammaResumeCalls == 1);
    CHECK(gyroResumeCalls == 1);
    CHECK(cppResumeCalls == 1);
    CHECK(strcmp(callLog[9], "gyro:resume") == 0);
    CHECK(strcmp(callLog[10], "cpp:resume") == 0);

    PortSuspendShutdown();
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(hookCount == 0);
}

void TestSleepUpgradeToHome()
{
    ResetLog();
    PortSuspendInit();
    CHECK(hookCount == 1);

    // Sleep suspend leaves homeSuspended unset until a HOME transition upgrades display teardown.
    TriggerHook(APTHOOK_ONSLEEP);
    CHECK(PortSuspendActive());
    CHECK(!lastRenderHomeSuspend);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 14);
    CHECK(strcmp(callLog[0], "render:suspend:sleep") == 0);

    // Duplicate sleep hooks stay idempotent without calling render suspend again.
    TriggerHook(APTHOOK_ONSLEEP);
    CHECK(callCount == 14);

    // Jumping to HOME after sleep wakeup before a resume frame upgrades only render teardown.
    TriggerHook(APTHOOK_ONWAKEUP);
    PortSuspendPrepareHome();
    CHECK(PortSuspendActive());
    CHECK(lastRenderHomeSuspend);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);
    CHECK(callCount == 15);
    CHECK(strcmp(callLog[14], "render:suspend:home") == 0);

    // Later ONSUSPEND hook after upgrade stays idempotent.
    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(callCount == 15);
    CHECK(gyroSuspendCalls == 1);
    CHECK(cppSuspendCalls == 1);

    TriggerHook(APTHOOK_ONRESTORE);
    ResetLog();
    CHECK(PortSuspendResumeGeneration() == 0);
    CHECK(PortSuspendOnResumeFrame());
    CHECK(PortSuspendResumeGeneration() == 1);
    CHECK(!PortSuspendActive());
    CHECK(callCount == 11);
    CHECK(renderResumeCalls == 1);

    // Verify homeSuspended resets on resume so a later sleep-to-HOME cycle upgrades again.
    ResetLog();
    TriggerHook(APTHOOK_ONSLEEP);
    CHECK(callCount == 14);
    CHECK(!lastRenderHomeSuspend);
    TriggerHook(APTHOOK_ONSUSPEND);
    CHECK(callCount == 15);
    CHECK(lastRenderHomeSuspend);
    CHECK(strcmp(callLog[14], "render:suspend:home") == 0);

    PortSuspendShutdown();
    CHECK(hookCount == 0);
}

// Stands for the end of the process, which a load never continues from.
void EndProcess()
{
    Record("process:end");
    exitingAtEnd = PortSuspendExiting();
    longjmp(processEnd, 1);
}

void TestLoadAnswersHome()
{
    ResetLog();
    PortSuspendInit();

    // Outside a load the reads between two steps do nothing.
    requestReads = 0;
    homePressed = true;
    PortSuspendPumpLoad();
    CHECK(requestReads == 0 && callCount == 0);

    PortSuspendBeginLoad(EndProcess);
    PortSuspendPumpLoad();
    CHECK(requestReads == 1);
    CHECK(callCount == 25);
    CHECK(strcmp(callLog[0], "render:suspend:home") == 0);
    CHECK(strcmp(callLog[8], "updater:suspend") == 0);
    CHECK(strcmp(callLog[9], "settings:suspend") == 0);
    CHECK(strcmp(callLog[23], "gyro:resume") == 0);
    CHECK(strcmp(callLog[24], "cpp:resume") == 0);
    CHECK(!PortSuspendActive() && !PortSuspendExiting());

    // Without a request the workers stay at work.
    ResetLog();
    PortSuspendPumpLoad();
    CHECK(requestReads == 2 && callCount == 0);

    PortSuspendEndLoad();
    PortSuspendPumpLoad();
    CHECK(requestReads == 2);
    PortSuspendShutdown();
}

// Closes the game during a load, from the HOME Menu or without it, and by either way of reading.
void CheckCloseDuringLoad(bool fromHome, bool betweenSteps)
{
    ResetLog();
    PortSuspendInit();
    PortSuspendBeginLoad(EndProcess);
    homePressed = fromHome;
    closeAsked = true;
    volatile bool loadWentOn = false;
    if (setjmp(processEnd) == 0) {
        if (betweenSteps)
            PortSuspendPumpLoad();
        else
            PortSuspendPumpApt();
        loadWentOn = true;
    }
    CHECK(!loadWentOn);
    // All rest and the settings are written before the end, and nothing works again.
    CHECK(callCount == 15);
    CHECK(strcmp(callLog[0], "render:suspend:home") == 0);
    CHECK(strcmp(callLog[8], "updater:suspend") == 0);
    CHECK(strcmp(callLog[9], "settings:suspend") == 0);
    CHECK(strcmp(callLog[13], "diag:suspend") == 0);
    CHECK(strcmp(callLog[14], "process:end") == 0);
    CHECK(exitingAtEnd);

    // The system's own end of the process calls the hook once more.
    TriggerHook(APTHOOK_ONEXIT);
    CHECK(callCount == 15);

    closeAsked = false;
    PortSuspendEndLoad();
    PortSuspendShutdown();
    CHECK(callCount == 15);
}

void TestCloseOutsideLoad()
{
    ResetLog();
    PortSuspendInit();
    PortSuspendBeginLoad(EndProcess);
    PortSuspendEndLoad();
    closeAsked = true;
    CHECK(!PortSuspendPumpApt());
    CHECK(callCount == 0);
    closeAsked = false;
    PortSuspendShutdown();
}

// One time away stops the clock before the workers rest and starts it after they are back.
void CheckClockBack()
{
    CHECK(clockStops == 1 && clockStarts == 0);
    CHECK(clockStopAt == 0);
    const int suspendCalls = callCount;
    CHECK(PortSuspendOnResumeFrame());
    CHECK(clockStops == 1 && clockStarts == 1);
    CHECK(clockStartAt == suspendCalls + 11 && callCount == clockStartAt);
    CHECK(!PortSuspendOnResumeFrame());
    CHECK(clockStops == 1 && clockStarts == 1);
}

void TestClockLeavesOutTimeAway()
{
    PortSuspendInit();

    // The HOME button is found by the pump, whose own hook comes second.
    ResetLog();
    homePressed = true;
    CHECK(PortSuspendPumpApt());
    CheckClockBack();

    // The lid closes and opens again without the HOME Menu.
    ResetLog();
    TriggerHook(APTHOOK_ONSLEEP);
    TriggerHook(APTHOOK_ONWAKEUP);
    CheckClockBack();

    // The lid opens, and HOME is pressed before a frame is played.
    ResetLog();
    TriggerHook(APTHOOK_ONSLEEP);
    TriggerHook(APTHOOK_ONWAKEUP);
    homePressed = true;
    CHECK(PortSuspendPumpApt());
    CheckClockBack();

    // The lid closes in the HOME Menu.
    ResetLog();
    PortSuspendPrepareHome();
    TriggerHook(APTHOOK_ONSUSPEND);
    TriggerHook(APTHOOK_ONSLEEP);
    TriggerHook(APTHOOK_ONWAKEUP);
    TriggerHook(APTHOOK_ONRESTORE);
    CheckClockBack();

    // A load resumes by itself, so the frame after it finds nothing left to do.
    ResetLog();
    PortSuspendBeginLoad(EndProcess);
    homePressed = true;
    PortSuspendPumpLoad();
    CHECK(clockStops == 1 && clockStarts == 1);
    PortSuspendPumpLoad();
    PortSuspendEndLoad();
    CHECK(PortSuspendPumpApt() && !PortSuspendOnResumeFrame());
    CHECK(clockStops == 1 && clockStarts == 1);

    // A wait for sounds reads the requests inside a frame, and the next frame reads them again.
    ResetLog();
    CHECK(PortSuspendPumpApt() && !PortSuspendOnResumeFrame());
    CHECK(clockStops == 0 && clockStarts == 0);
    homePressed = true;
    CHECK(PortSuspendPumpApt());
    CheckClockBack();
    CHECK(PortSuspendPumpApt() && !PortSuspendOnResumeFrame());
    CHECK(clockStops == 1 && clockStarts == 1);

    // The game is closed from the HOME Menu, and no frame follows.
    ResetLog();
    homePressed = closeAsked = true;
    CHECK(!PortSuspendPumpApt());
    PortSuspendOnExit();
    CHECK(!PortSuspendOnResumeFrame());
    CHECK(clockStops == 1 && clockStarts == 0);
    closeAsked = false;
    PortSuspendShutdown();
}

}  // namespace

int main()
{
    TestSuspendAndResumeOrder();
    TestSleepAndWakeCycle();
    TestExitWhileSuspended();
    TestMainLoopExitWithoutHook();
    TestDirectExitWithoutSuspend();
    TestPrepareHomeBeforeAptHook();
    TestSleepUpgradeToHome();
    TestLoadAnswersHome();
    CheckCloseDuringLoad(true, false);
    CheckCloseDuringLoad(true, true);
    CheckCloseDuringLoad(false, false);
    CheckCloseDuringLoad(false, true);
    TestCloseOutsideLoad();
    TestClockLeavesOutTimeAway();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("suspend_3ds: all checks passed\n");
    return 0;
}
