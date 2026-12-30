// Host tests for stopping the updater worker and for failed installs, with real threads and a simulated clock
#include "data_root_3ds.h"
#include "memory_3ds.h"
#include "persistence_3ds.h"
#include "suspend_3ds.h"
#include "updater_3ds.h"
#include "updater_core_3ds.h"
#include "updater_net_3ds.h"

#include <3ds.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

struct Thread_tag {
    pthread_t id;
    ThreadFunc entry;
};

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const char PAYLOAD[] = "package";
const char STAGED_PATH[] = "sdmc:/cias/gtasa-3ds-99.0.0.cia";
const u32 MEGABYTE = 1024 * 1024;
const char LOOKUP_URL_ROOT[] = "https://github.com/haritos90/gta-sa-3ds/releases/download/v99.0.0/";

u64 clockMs;
u64 lookupEndMs;
u64 packageEndMs;
u64 writeEndMs;
int writesFinished;
int writesStarted;
int installSawCancel;
int packageDownloadEntered;
int ignoreCancelInLookup;
int homeLocks;
int homeUnlocks;
int threadsStarted;
int threadsFreed;
int requests;
int packageRequests;
pthread_mutex_t mockMutex = PTHREAD_MUTEX_INITIALIZER;
std::string lastRequestPath;
std::string overrideLatestJson;
std::string overrideListJson;
// The next installs end with this reason and code; no reason means success.
const char *installReason;
u32 installResult;
// Free bytes on the card, or 0 for a query that fails
u32 freeBytes;

u64 Now()
{
    return __atomic_load_n(&clockMs, __ATOMIC_ACQUIRE);
}

// Block a worker until the simulated clock reaches a time, whatever the cancel flag says.
void WaitUntil(const u64 *end)
{
    while (Now() < __atomic_load_n(end, __ATOMIC_ACQUIRE))
        usleep(50);
}

void *ThreadMain(void *arg)
{
    ((Thread)arg)->entry(NULL);
    return NULL;
}

std::string PayloadSums()
{
    PortUpdateSha256 sha;
    uint8_t digest[32];
    char hex[65];
    PortUpdateSha256Init(&sha);
    PortUpdateSha256Update(&sha, (const uint8_t *)PAYLOAD, strlen(PAYLOAD));
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, hex);
    return std::string(hex) + "  gtasa-3ds-link.cia\n";
}

std::string ReleaseJsonForVersion(const char *version, bool draft, bool prerelease)
{
    const std::string ver = version;
    const std::string root = "https://github.com/haritos90/gta-sa-3ds/releases/download/v" + ver + "/";
    return "{\"tag_name\":\"v" + ver + "\",\"draft\":" + (draft ? "true" : "false") +
           ",\"prerelease\":" + (prerelease ? "true" : "false") + ",\"assets\":["
           "{\"name\":\"gtasa-3ds-link.cia\",\"size\":7,\"browser_download_url\":\"" + root + "gtasa-3ds-link.cia\"},"
           "{\"name\":\"SHA256SUMS\",\"size\":85,\"browser_download_url\":\"" + root + "SHA256SUMS\"}]}";
}

std::string ReleaseJson()
{
    return ReleaseJsonForVersion("99.0.0", false, false);
}

void SetMockFeeds(const std::string &latest, const std::string &list)
{
    pthread_mutex_lock(&mockMutex);
    overrideLatestJson = latest;
    overrideListJson = list;
    pthread_mutex_unlock(&mockMutex);
}

std::string GetLastRequestPath()
{
    pthread_mutex_lock(&mockMutex);
    std::string path = lastRequestPath;
    pthread_mutex_unlock(&mockMutex);
    return path;
}

// Let the worker reach a state while the clock advances, up to a real-time limit.
bool ReachState(PortUpdateState wanted)
{
    for (int i = 0; i < 20000; i++) {
        PortUpdateStatus status;
        PortUpdateGetStatus(&status);
        if (status.state == wanted)
            return true;
        usleep(100);
    }
    return false;
}

bool WaitForFreedThread(int before)
{
    for (int i = 0; i < 20000 && threadsFreed == before; i++) {
        PortUpdatePoll();
        usleep(100);
    }
    return threadsFreed == before + 1;
}

// Run a check to its end, so that the next request finds no worker in its way.
void FindRelease()
{
    const int freed = threadsFreed;
    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
}

void TestShutdownLeavesABlockedLookup()
{
    const int freed = threadsFreed;
    const u64 start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(ReachState(PORT_UPDATE_CHECKING));
    PortUpdateShutdown();
    CHECK(Now() - start <= 300);
    CHECK(threadsFreed == freed);

    // The late worker ends by itself and the regular poll frees its thread.
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_IDLE);

    // A later check starts a worker again.
    FindRelease();
    CHECK(threadsFreed == freed + 2);
}

void TestShutdownFinishesAPackageWrite()
{
    FindRelease();
    const int locks = homeLocks;
    const int unlocks = homeUnlocks;
    const int finished = writesFinished;
    const u64 start = Now();
    __atomic_store_n(&writeEndMs, start + 3000, __ATOMIC_RELEASE);
    const int started = __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE);
    PortUpdateStartInstall();
    for (int i = 0; i < 20000 && __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE) == started; i++)
        usleep(100);
    PortUpdateShutdown();
    CHECK(__atomic_load_n(&writesFinished, __ATOMIC_ACQUIRE) == finished + 1);
    CHECK(Now() - start >= 3000);
    CHECK(homeLocks == locks + 1);
    CHECK(homeUnlocks == unlocks + 1);
}

void TestSuspendStaysBounded()
{
    FindRelease();
    const u64 start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    PortUpdateSuspend();
    CHECK(Now() - start <= 300);
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(ReachState(PORT_UPDATE_IDLE));
}

void TestSuspendFinishesAPackageWrite()
{
    FindRelease();
    const int locks = homeLocks;
    const int unlocks = homeUnlocks;
    const int finished = writesFinished;
    __atomic_store_n(&installSawCancel, 0, __ATOMIC_RELEASE);
    installReason = NULL;
    installResult = 0;
    const u64 start = Now();
    __atomic_store_n(&writeEndMs, start + 3000, __ATOMIC_RELEASE);
    const int started = __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE);
    PortUpdateStartInstall();
    for (int i = 0; i < 20000 && __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE) == started; i++)
        usleep(100);
    PortUpdateSuspend();
    CHECK(__atomic_load_n(&writesFinished, __ATOMIC_ACQUIRE) == finished + 1);
    CHECK(__atomic_load_n(&installSawCancel, __ATOMIC_ACQUIRE) == 0);
    CHECK(Now() - start >= 3000);
    CHECK(homeLocks == locks + 1);
    CHECK(homeUnlocks == unlocks + 1);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_READY_RESTART);
}

PortUpdateStatus RunInstallToItsEnd()
{
    const int freed = threadsFreed;
    PortUpdateStartInstall();
    CHECK(WaitForFreedThread(freed));
    CHECK(homeLocks == homeUnlocks);
    CHECK(access((std::string(STAGED_PATH) + ".tmp").c_str(), F_OK) != 0);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    return status;
}

bool StagedFileHolds(const char *text)
{
    char data[32] = "";
    FILE *file = fopen(STAGED_PATH, "rb");
    if (!file)
        return false;
    const size_t length = fread(data, 1, sizeof(data) - 1, file);
    fclose(file);
    return length == strlen(text) && memcmp(data, text, length) == 0;
}

void StageFile(const char *text)
{
    mkdir("sdmc:/cias", 0755);
    FILE *file = fopen(STAGED_PATH, "wb");
    CHECK(file != NULL);
    if (!file)
        return;
    CHECK(fwrite(text, 1, strlen(text), file) == strlen(text));
    CHECK(fclose(file) == 0);
}

void TestFailedInstallNamesTheReasonAndTheNextStep()
{
    FindRelease();
    const int requests = packageRequests;
    installReason = "package not written";
    installResult = 0xD8A08004u;
    PortUpdateStatus status = RunInstallToItsEnd();
    CHECK(status.state == PORT_UPDATE_STAGED_CIA);
    CHECK(PortUpdateHasAvailable());
    CHECK(strcmp(status.detail, "Install failed: package not written") == 0);
    CHECK(status.installResult == 0xD8A08004u);
    CHECK(strcmp(status.nextStep,
                 "Close the game, open FBI, go to SD, then cias, and install gtasa-3ds-99.0.0.cia") == 0);
    CHECK(StagedFileHolds(PAYLOAD));
    CHECK(packageRequests == requests + 1);

    // The saved package is used by a new attempt, which can fail for another reason.
    installResult = 0xD8A08004u;
    freeBytes = MEGABYTE + (u32)strlen(PAYLOAD) - 1;
    status = RunInstallToItsEnd();
    CHECK(strcmp(status.detail, "Install failed: the SD card is full") == 0);
    // A reason that is no answer of the system keeps its own words.
    installReason = "not enough memory";
    installResult = 0;
    status = RunInstallToItsEnd();
    CHECK(strcmp(status.detail, "Install failed: not enough memory") == 0);
    CHECK(status.installResult == 0);
    freeBytes = 0;
    CHECK(StagedFileHolds(PAYLOAD));
    CHECK(packageRequests == requests + 1);

    // Lower-version rejection unlinks the rejected package and moves to error state.
    installReason = "package not written";
    installResult = 0xD8E08027u;
    status = RunInstallToItsEnd();
    CHECK(status.state == PORT_UPDATE_ERROR);
    CHECK(strcmp(status.detail, "Install failed: higher version installed") == 0);
    CHECK(strcmp(status.nextStep, "Remove the newer title or wait for a release newer than v99.0.0.") == 0);
    CHECK(access(STAGED_PATH, F_OK) != 0);
    CHECK(packageRequests == requests + 1);
    installResult = 0;
}

void TestSavedPackageIsInstalledAfterARestart()
{
    StageFile(PAYLOAD);
    PortUpdateInit(0, NULL, true);
    FindRelease();
    const int requests = packageRequests;
    const int started = writesStarted;
    installReason = NULL;
    CHECK(RunInstallToItsEnd().state == PORT_UPDATE_READY_RESTART);
    CHECK(PortUpdateHasAvailable());
    CHECK(packageRequests == requests);
    CHECK(writesStarted == started + 1);
    CHECK(access(STAGED_PATH, F_OK) != 0);
}

void TestDamagedSavedPackageIsDownloadedAgain()
{
    const char *const damaged[] = {"packagE", "pack", "package and more", ""};
    for (size_t i = 0; i < sizeof(damaged) / sizeof(damaged[0]); i++) {
        StageFile(damaged[i]);
        FindRelease();
        const int requests = packageRequests;
        installReason = "package not written";
        CHECK(RunInstallToItsEnd().state == PORT_UPDATE_STAGED_CIA);
        CHECK(packageRequests == requests + 1);
        CHECK(StagedFileHolds(PAYLOAD));
    }
    installReason = NULL;
    CHECK(unlink(STAGED_PATH) == 0);
}

void TestDownloadNeedsRoomForTwoCopies()
{
    FindRelease();
    const int requests = packageRequests;
    freeBytes = MEGABYTE + 2 * (u32)strlen(PAYLOAD) - 1;
    PortUpdateStatus status = RunInstallToItsEnd();
    CHECK(status.state == PORT_UPDATE_ERROR);
    CHECK(!PortUpdateHasAvailable());
    CHECK(strcmp(status.detail, "SD card full: free 1 MB more") == 0);
    CHECK(packageRequests == requests);

    FindRelease();
    freeBytes++;
    CHECK(RunInstallToItsEnd().state == PORT_UPDATE_READY_RESTART);
    CHECK(packageRequests == requests + 1);
    freeBytes = 0;
}

#ifndef GTASA_3DS_SEPARATE_ROOT
int bannerHookCalls;
PortUpdateBannerResult bannerHookOutcome;

PortUpdateBannerResult TestBannerHook(const char *ciaPath, const char *targetVersion,
                                      PortUpdateBannerStageFn onStage, PortUpdateBannerProgressFn onProgress,
                                      PortUpdateBannerCancelFn, void *user,
                                      uint32_t *resultOut, char *errorOut, size_t errorSize)
{
    bannerHookCalls++;
    CHECK(strcmp(ciaPath, STAGED_PATH) == 0 && StagedFileHolds(PAYLOAD));
    CHECK(strcmp(targetVersion, "99.0.0") == 0);
    if (onStage)
        onStage(PORT_UPDATE_VERIFYING, "Building custom HOME banner...", user);
    if (bannerHookOutcome == PORT_UPDATE_BANNER_INSTALLED) {
        if (onStage)
            onStage(PORT_UPDATE_INSTALLING, "Installing CIA...", user);
        if (onProgress)
            onProgress(7u, 7u, user);
        return PORT_UPDATE_BANNER_INSTALLED;
    }
    if (bannerHookOutcome == PORT_UPDATE_BANNER_FAILED) {
        if (resultOut)
            *resultOut = 0xD8E08001u;
        if (errorOut && errorSize > 0)
            errorOut[0] = '\0';
        return PORT_UPDATE_BANNER_FAILED;
    }
    return PORT_UPDATE_BANNER_PASSTHROUGH;
}

void TestBannerHookAndInstalledCiaFlag()
{
    PortUpdateStatus status;
    PortUpdateInit(0, NULL, false);
    PortUpdateGetStatus(&status);
    CHECK(!status.isCia);
    PortUpdateInit(0, NULL, true);
    PortUpdateGetStatus(&status);
    CHECK(status.isCia);

    // Failed custom banner patch keeps staged CIA unmodified and reports staged state.
    FindRelease();
    bannerHookCalls = 0;
    bannerHookOutcome = PORT_UPDATE_BANNER_FAILED;
    PortUpdateSetBannerInstallHook(TestBannerHook);
    const int writesBeforeFail = writesStarted;
    status = RunInstallToItsEnd();
    CHECK(bannerHookCalls == 1);
    CHECK(writesStarted == writesBeforeFail);
    CHECK(status.state == PORT_UPDATE_STAGED_CIA);
    CHECK(status.installResult == 0xD8E08001u);
    CHECK(strcmp(status.detail, "Install failed: Custom banner patch failed") == 0);
    CHECK(StagedFileHolds(PAYLOAD));

    // Successful custom banner patch consumes the staged CIA and transitions to ready restart.
    bannerHookOutcome = PORT_UPDATE_BANNER_INSTALLED;
    status = RunInstallToItsEnd();
    CHECK(bannerHookCalls == 2);
    CHECK(writesStarted == writesBeforeFail);
    CHECK(status.state == PORT_UPDATE_READY_RESTART);
    CHECK(access(STAGED_PATH, F_OK) != 0);

    PortUpdateSetBannerInstallHook(NULL);
}

volatile int suspendBannerEntered;

PortUpdateBannerResult SuspendBannerHook(const char *ciaPath, const char *targetVersion,
                                         PortUpdateBannerStageFn onStage, PortUpdateBannerProgressFn,
                                         PortUpdateBannerCancelFn shouldCancel, void *user,
                                         uint32_t *, char *, size_t)
{
    CHECK(strcmp(ciaPath, STAGED_PATH) == 0 && StagedFileHolds(PAYLOAD));
    CHECK(strcmp(targetVersion, "99.0.0") == 0);
    if (onStage)
        onStage(PORT_UPDATE_VERIFYING, "Building custom HOME banner...", user);
    __atomic_store_n(&suspendBannerEntered, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < 20000 && (!shouldCancel || !shouldCancel(user)); i++)
        usleep(100);
    if (shouldCancel && shouldCancel(user)) {
        usleep(300000);
        return PORT_UPDATE_BANNER_CANCELLED;
    }
    return PORT_UPDATE_BANNER_FAILED;
}

void TestSuspendDuringBannerBuildPreservesStagedPackage()
{
    FindRelease();
    const int freed = threadsFreed;
    const int locks = homeLocks;
    const int unlocks = homeUnlocks;
    __atomic_store_n(&suspendBannerEntered, 0, __ATOMIC_RELEASE);
    PortUpdateSetBannerInstallHook(SuspendBannerHook);
    PortUpdateStartInstall();
    for (int i = 0; i < 20000 && !__atomic_load_n(&suspendBannerEntered, __ATOMIC_ACQUIRE); i++)
        usleep(100);
    CHECK(__atomic_load_n(&suspendBannerEntered, __ATOMIC_ACQUIRE) == 1);
    PortUpdateSuspend();
    CHECK(threadsFreed == freed + 1);
    CHECK(homeLocks == locks + 1);
    CHECK(homeUnlocks == unlocks + 1);
    CHECK(homeLocks == homeUnlocks);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(StagedFileHolds(PAYLOAD));
    CHECK(unlink(STAGED_PATH) == 0);
    PortUpdateSetBannerInstallHook(NULL);
}
#endif

#ifdef GTASA_3DS_SEPARATE_ROOT
// A build with its own card folder asks for no release and installs none.
void TestNoRequestLeavesTheConsole()
{
    PortUpdateStatus status;
    for (int step = 0; step < 3; step++) {
        if (step == 0)
            PortUpdateStartBackgroundCheck();
        else if (step == 1)
            PortUpdateCheckNow();
        else
            PortUpdateStartInstall();
        PortUpdateGetStatus(&status);
        CHECK(status.state == PORT_UPDATE_IDLE);
        CHECK(strcmp(status.detail, "Updates are off in this build") == 0);
        CHECK(!PortUpdateHasAvailable());
    }
    CHECK(requests == 0);
    CHECK(threadsStarted == 0);
}
#endif

void TestShutdownWithoutAWorker()
{
    const u64 start = Now();
    PortUpdateShutdown();
    CHECK(Now() == start);
}

void TestBackgroundCheckRetriesAfterSuspendOnly()
{
    PortUpdateInit(0, NULL, true);
    CHECK(!PortUpdateHasAvailable());

    int freed = threadsFreed;
    u64 start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateStartBackgroundCheck();
    CHECK(ReachState(PORT_UPDATE_CHECKING));
    PortUpdateSuspend();
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_IDLE);

    // A suspended background check restarts automatically on the next menu call.
    freed = threadsFreed;
    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
    PortUpdateStartBackgroundCheck();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(PortUpdateHasAvailable());

    // A manual cancel of the background check must not trigger an automatic retry.
    PortUpdateInit(0, NULL, true);
    freed = threadsFreed;
    start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateStartBackgroundCheck();
    CHECK(ReachState(PORT_UPDATE_CHECKING));
    PortUpdateCancel();
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateStartBackgroundCheck();
    PortUpdatePoll();
    CHECK(threadsFreed == freed + 1);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_IDLE);
    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
}

#ifndef GTASA_3DS_SEPARATE_ROOT
void TestChannelEndpointsAndSelection()
{
    PortUpdateInit(0, NULL, true);
    CHECK(PortUpdateDefaultChannel() == PORT_UPDATE_CHANNEL_STABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_STABLE);
    CHECK(!status.isDowngrade);

    // Invalid enum values clamp to Stable.
    PortUpdateSetChannel((PortUpdateChannel)99);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);

    SetMockFeeds("", "[" + ReleaseJsonForVersion("99.0.0", false, false) + "," +
                         ReleaseJsonForVersion("100.0.0-unstable", false, true) + "]");
    FindRelease();
    CHECK(GetLastRequestPath() == "/repos/haritos90/gta-sa-3ds/releases/latest");
    PortUpdateGetStatus(&status);
    CHECK(strcmp(status.latestVersion, "99.0.0") == 0);
    CHECK(!status.isDowngrade);

    // Switching to Unstable clears stale metadata and fetches the release array.
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_UNSTABLE);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_IDLE);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.latestVersion[0] == '\0' && status.releaseTag[0] == '\0');
    CHECK(status.assetName[0] == '\0' && status.releaseNotes[0] == '\0');
    CHECK(!status.isDowngrade);

    int freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    CHECK(GetLastRequestPath() == "/repos/haritos90/gta-sa-3ds/releases?per_page=10");
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(strcmp(status.latestVersion, "100.0.0-unstable") == 0);

    // Unstable track graduates onto a higher stable release.
    SetMockFeeds("", "[" + ReleaseJsonForVersion("100.0.0-unstable", false, true) + "," +
                         ReleaseJsonForVersion("100.0.0", false, false) + "]");
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(strcmp(status.latestVersion, "100.0.0") == 0);
    CHECK(!status.isDowngrade);

    // Valid array containing only drafts reports no releases published cleanly.
    SetMockFeeds("", "[" + ReleaseJsonForVersion("101.0.0", true, false) + "]");
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_UP_TO_DATE);
    CHECK(strcmp(status.detail, "No releases published") == 0);

    SetMockFeeds("", "");
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_STABLE);
}

void TestMidCheckChannelSwitchDiscardsStaleResult()
{
    PortUpdateInit(0, NULL, true);
    SetMockFeeds(ReleaseJsonForVersion("88.0.0", false, false),
                 "[" + ReleaseJsonForVersion("100.0.0-unstable", false, true) + "]");
    __atomic_store_n(&ignoreCancelInLookup, 1, __ATOMIC_RELEASE);

    // Late HTTP 200 response from the old channel must be discarded after switching.
    int freed = threadsFreed;
    u64 start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(ReachState(PORT_UPDATE_CHECKING));

    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(Now() - start <= 300);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_UNSTABLE);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_IDLE);

    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.state == PORT_UPDATE_IDLE);
    CHECK(status.latestVersion[0] == '\0');

    // Switching mid-check and calling CheckNow queues the new channel check until exit.
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_STABLE);
    freed = threadsFreed;
    start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(ReachState(PORT_UPDATE_CHECKING));

    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    PortUpdateCheckNow();
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.state == PORT_UPDATE_CHECKING);
    CHECK(threadsFreed == freed);

    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    for (int i = 0; i < 20000 && threadsFreed < freed + 2; i++) {
        PortUpdatePoll();
        usleep(100);
    }
    CHECK(threadsFreed == freed + 2);
    CHECK(GetLastRequestPath() == "/repos/haritos90/gta-sa-3ds/releases?per_page=10");
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(strcmp(status.latestVersion, "100.0.0-unstable") == 0);

    // Switching A -> B -> A must not let A's exiting worker overwrite state.
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_STABLE);
    freed = threadsFreed;
    start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(ReachState(PORT_UPDATE_CHECKING));
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_STABLE);
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_STABLE);
    CHECK(status.state == PORT_UPDATE_IDLE);
    CHECK(status.latestVersion[0] == '\0');

    // Switching channels after queueing CheckNow behind a blocked check clears the pending check.
    freed = threadsFreed;
    const int started = threadsStarted;
    start = Now();
    __atomic_store_n(&lookupEndMs, start + 10000, __ATOMIC_RELEASE);
    PortUpdateCheckNow();
    CHECK(ReachState(PORT_UPDATE_CHECKING));
    PortUpdateCheckNow();
    CHECK(threadsFreed == freed);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
    __atomic_store_n(&clockMs, start + 10000, __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    for (int i = 0; i < 50; i++) {
        PortUpdatePoll();
        usleep(1000);
    }
    CHECK(threadsStarted == started + 1);
    CHECK(threadsFreed == freed + 1);
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.state == PORT_UPDATE_IDLE);
    CHECK(status.latestVersion[0] == '\0');

    __atomic_store_n(&ignoreCancelInLookup, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&lookupEndMs, (u64)0, __ATOMIC_RELEASE);
    SetMockFeeds("", "");
}

volatile int lockBannerEntered;
volatile int lockBannerRelease;

PortUpdateBannerResult LockBannerHook(const char *, const char *, PortUpdateBannerStageFn onStage,
                                      PortUpdateBannerProgressFn, PortUpdateBannerCancelFn, void *user,
                                      uint32_t *, char *, size_t)
{
    if (onStage)
        onStage(PORT_UPDATE_VERIFYING, "Building custom HOME banner...", user);
    __atomic_store_n(&lockBannerEntered, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < 20000 && !__atomic_load_n(&lockBannerRelease, __ATOMIC_ACQUIRE); i++)
        usleep(100);
    return PORT_UPDATE_BANNER_PASSTHROUGH;
}

void TestChannelLockedDuringActiveInstall()
{
    PortUpdateInit(0, NULL, true);
    SetMockFeeds("", "");
    unlink(STAGED_PATH);
    FindRelease();
    installReason = NULL;
    installResult = 0;

    // Channel stays locked during download, banner build, active install, and ready-restart.
    u64 start = Now();
    __atomic_store_n(&packageDownloadEntered, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&packageEndMs, start + 1500, __ATOMIC_RELEASE);
    __atomic_store_n(&lockBannerEntered, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&lockBannerRelease, 0, __ATOMIC_RELEASE);
    PortUpdateSetBannerInstallHook(LockBannerHook);
    const int started = __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE);
    const int freed = threadsFreed;
    PortUpdateStartInstall();

    for (int i = 0; i < 20000 && !__atomic_load_n(&packageDownloadEntered, __ATOMIC_ACQUIRE); i++)
        usleep(100);
    CHECK(__atomic_load_n(&packageDownloadEntered, __ATOMIC_ACQUIRE) == 1);
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_DOWNLOADING);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_DOWNLOADING);
    __atomic_store_n(&packageEndMs, (u64)0, __ATOMIC_RELEASE);

    for (int i = 0; i < 20000 && !__atomic_load_n(&lockBannerEntered, __ATOMIC_ACQUIRE); i++)
        usleep(100);
    CHECK(__atomic_load_n(&lockBannerEntered, __ATOMIC_ACQUIRE) == 1);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);
    __atomic_store_n(&writeEndMs, Now() + 1500, __ATOMIC_RELEASE);
    __atomic_store_n(&lockBannerRelease, 1, __ATOMIC_RELEASE);

    for (int i = 0; i < 20000 && __atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE) == started; i++)
        usleep(100);
    CHECK(__atomic_load_n(&writesStarted, __ATOMIC_ACQUIRE) != started);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);

    __atomic_store_n(&clockMs, __atomic_load_n(&writeEndMs, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
    CHECK(WaitForFreedThread(freed));
    PortUpdateSetBannerInstallHook(NULL);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_READY_RESTART);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_STABLE);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_READY_RESTART);
}
#endif

#ifdef GTASA_3DS_TEST_UNSTABLE
int downgradeBannerCalls;

PortUpdateBannerResult DowngradeBannerHook(const char *, const char *, PortUpdateBannerStageFn,
                                           PortUpdateBannerProgressFn, PortUpdateBannerCancelFn, void *,
                                           uint32_t *, char *, size_t)
{
    downgradeBannerCalls++;
    return PORT_UPDATE_BANNER_INSTALLED;
}

void TestUnstableDowngradeStagesStableCia()
{
    const char *stablePath = "sdmc:/cias/gtasa-3ds-1.9.0.cia";
    unlink(stablePath);
    PortUpdateInit(0, NULL, true);
    // Prerelease binaries default to Unstable so startup never nags to downgrade to Stable.
    CHECK(PortUpdateDefaultChannel() == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(PortUpdateGetChannel() == PORT_UPDATE_CHANNEL_UNSTABLE);
    SetMockFeeds(ReleaseJsonForVersion("1.9.0", false, false),
                 "[" + ReleaseJsonForVersion("1.9.0", false, false) + "," +
                     ReleaseJsonForVersion("2.0.0-unstable", false, true) + "]");

    int freed = threadsFreed;
    PortUpdateStartBackgroundCheck();
    CHECK(WaitForFreedThread(freed));
    CHECK(GetLastRequestPath() == "/repos/haritos90/gta-sa-3ds/releases?per_page=10");
    PortUpdateStatus status;
    PortUpdateGetStatus(&status);
    CHECK(status.channel == PORT_UPDATE_CHANNEL_UNSTABLE);
    CHECK(status.state == PORT_UPDATE_UP_TO_DATE);
    CHECK(!status.isDowngrade);

    // Even a silent startup check on Stable never surfaces a downgrade nag automatically.
    PortUpdateInit(0, NULL, true);
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_STABLE);
    freed = threadsFreed;
    PortUpdateStartBackgroundCheck();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_UP_TO_DATE);
    CHECK(!status.isDowngrade);

    // Explicitly checking Stable inside Check for Updates offers staging the lower Stable CIA.
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(status.isDowngrade);
    CHECK(strcmp(status.latestVersion, "1.9.0") == 0);
    CHECK(strcmp(status.detail, "Stable v1.9.0 ready to stage") == 0);

    // Downgrade install skips banner hook and CIA install, leaving the file on SD.
    downgradeBannerCalls = 0;
    const int writesBefore = writesStarted;
    PortUpdateSetBannerInstallHook(DowngradeBannerHook);
    freed = threadsFreed;
    PortUpdateStartInstall();
    CHECK(WaitForFreedThread(freed));
    PortUpdateSetBannerInstallHook(NULL);

    CHECK(downgradeBannerCalls == 0);
    CHECK(writesStarted == writesBefore);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_STAGED_CIA);
    CHECK(status.isDowngrade);
    CHECK(status.installResult == 0);
    CHECK(strcmp(status.detail, "Stable v1.9.0 saved to SD") == 0);
    CHECK(strcmp(status.nextStep,
                 "Uninstall current title, open FBI -> SD -> cias, and install gtasa-3ds-1.9.0.cia") == 0);
    char buf[32] = "";
    FILE *file = fopen(stablePath, "rb");
    CHECK(file != NULL);
    if (file) {
        size_t len = fread(buf, 1, sizeof(buf) - 1, file);
        fclose(file);
        CHECK(len == strlen(PAYLOAD) && memcmp(buf, PAYLOAD, len) == 0);
    }

    // Re-running downgrade staging reuses the verified CIA already on SD without re-downloading.
    const int pkgBeforeReuse = packageRequests;
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateSetBannerInstallHook(DowngradeBannerHook);
    freed = threadsFreed;
    PortUpdateStartInstall();
    CHECK(WaitForFreedThread(freed));
    PortUpdateSetBannerInstallHook(NULL);
    CHECK(packageRequests == pkgBeforeReuse);
    CHECK(downgradeBannerCalls == 0);
    CHECK(writesStarted == writesBefore);
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_STAGED_CIA);
    CHECK(status.isDowngrade);
    unlink(stablePath);

    // Switching to Unstable sees 2.0.0-unstable as up to date and does not offer downgrade.
    PortUpdateSetChannel(PORT_UPDATE_CHANNEL_UNSTABLE);
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_UP_TO_DATE);
    CHECK(!status.isDowngrade);

    // Once 2.0.0 stable ships, Unstable graduates to it as a normal update.
    SetMockFeeds("", "[" + ReleaseJsonForVersion("2.0.0-unstable", false, true) + "," +
                         ReleaseJsonForVersion("2.0.0", false, false) + "]");
    freed = threadsFreed;
    PortUpdateCheckNow();
    CHECK(WaitForFreedThread(freed));
    PortUpdateGetStatus(&status);
    CHECK(status.state == PORT_UPDATE_AVAILABLE);
    CHECK(!status.isDowngrade);
    CHECK(strcmp(status.latestVersion, "2.0.0") == 0);
    SetMockFeeds("", "");
}
#endif

}  // namespace

extern "C" {

u64 osGetTime() { return Now(); }

void svcSleepThread(int64_t ns)
{
    __atomic_add_fetch(&clockMs, (u64)(ns / 1000000), __ATOMIC_ACQ_REL);
    usleep(100);
}

void LightLock_Init(LightLock *lock) { __atomic_store_n(lock, 0, __ATOMIC_RELEASE); }

void LightLock_Lock(LightLock *lock)
{
    while (__sync_lock_test_and_set(lock, 1))
        usleep(20);
}

void LightLock_Unlock(LightLock *lock) { __sync_lock_release(lock); }

Thread threadCreate(ThreadFunc entrypoint, void *, size_t, int, int, bool)
{
    threadsStarted++;
    Thread thread = new Thread_tag;
    thread->entry = entrypoint;
    if (pthread_create(&thread->id, NULL, ThreadMain, thread) != 0) {
        delete thread;
        return NULL;
    }
    return thread;
}

Handle threadGetHandle(Thread) { return 1; }

void aptSetHomeAllowed(bool allowed) { allowed ? homeUnlocks++ : homeLocks++; }
void aptSetSleepAllowed(bool) {}

Result FSUSER_GetSdmcArchiveResource(FS_ArchiveResource *resource)
{
    if (freeBytes == 0)
        return -1;
    memset(resource, 0, sizeof(*resource));
    resource->clusterSize = 1;
    resource->freeClusters = freeBytes;
    return 0;
}

int PortUpdateNetWifiReady(void) { return 1; }

int PortUpdateNetHttpsRequest(const char *, uint16_t, const char *path, const char *, const char *, const char *,
                              PortUpdateHeaderFn onHeader, PortUpdateBodyFn onBody, PortUpdateCancelFn shouldCancel,
                              void *user, char *errorOut, size_t errorSize)
{
    __atomic_add_fetch(&requests, 1, __ATOMIC_ACQ_REL);
    pthread_mutex_lock(&mockMutex);
    lastRequestPath = path ? path : "";
    const std::string latestCopy = overrideLatestJson;
    const std::string listCopy = overrideListJson;
    pthread_mutex_unlock(&mockMutex);
    WaitUntil(&lookupEndMs);
    if (!__atomic_load_n(&ignoreCancelInLookup, __ATOMIC_ACQUIRE) && shouldCancel(user)) {
        snprintf(errorOut, errorSize, "Cancelled");
        return -1;
    }
    std::string body = PAYLOAD;
    if (strstr(path, "SHA256SUMS"))
        body = PayloadSums();
    else if (strstr(path, "per_page="))
        body = listCopy.empty() ? ("[" + ReleaseJson() + "]") : listCopy;
    else if (strstr(path, "latest"))
        body = latestCopy.empty() ? ReleaseJson() : latestCopy;
    else {
        packageRequests++;
        __atomic_store_n(&packageDownloadEntered, 1, __ATOMIC_RELEASE);
        WaitUntil(&packageEndMs);
    }
    char header[96];
    int length = snprintf(header, sizeof(header), "HTTP/1.1 200 OK\r\nContent-Length: %u\r\n\r\n",
                          (unsigned)body.size());
    if (onHeader(header, (size_t)length, user) <= 0)
        return -1;
    return onBody((const uint8_t *)body.data(), body.size(), user) > 0 ? 0 : -1;
}

int PortUpdateNetInstallCia(const char *path, PortUpdateProgressFn, PortUpdateCancelFn shouldCancel, void *user,
                            uint32_t *resultOut, char *errorOut, size_t errorSize)
{
    CHECK(strcmp(path, STAGED_PATH) == 0 && StagedFileHolds(PAYLOAD));
    __atomic_add_fetch(&writesStarted, 1, __ATOMIC_ACQ_REL);
    while (Now() < __atomic_load_n(&writeEndMs, __ATOMIC_ACQUIRE)) {
        if (shouldCancel && shouldCancel(user))
            __atomic_store_n(&installSawCancel, 1, __ATOMIC_RELEASE);
        usleep(50);
    }
    if (shouldCancel && shouldCancel(user))
        __atomic_store_n(&installSawCancel, 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&writesFinished, 1, __ATOMIC_ACQ_REL);
    if (installReason) {
        *resultOut = installResult;
        snprintf(errorOut, errorSize, "%s", installReason);
        return -1;
    }
    return 0;
}

int PortUpdateNetRelaunchCia(uint64_t) { return 0; }

}  // extern "C"

void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
int PortReadTestUpdateMock(char *, unsigned) { return 0; }
const char *PortGameUserDirectory() { return "."; }
int PortMemoryWorkerStackAlloc(size_t) { return 1; }
void PortMemoryWorkerStackFree(size_t) {}
void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *, size_t) {}
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *) {}
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *) { return 0; }

bool PortThreadFreeEnded(Thread thread, uint32_t)
{
    pthread_join(thread->id, NULL);
    delete thread;
    threadsFreed++;
    return true;
}

int main()
{
    char folder[] = "/tmp/updater-worker-XXXXXX";
    if (!mkdtemp(folder) || chdir(folder) != 0 || mkdir("sdmc:", 0755) != 0) {
        printf("FAIL: no scratch folder\n");
        return 1;
    }
    PortUpdateInit(0, NULL, true);
#ifdef GTASA_3DS_SEPARATE_ROOT
    TestNoRequestLeavesTheConsole();
#elif defined(GTASA_3DS_TEST_UNSTABLE)
    TestUnstableDowngradeStagesStableCia();
#else
    TestShutdownWithoutAWorker();
    TestBackgroundCheckRetriesAfterSuspendOnly();
    TestShutdownLeavesABlockedLookup();
    TestShutdownFinishesAPackageWrite();
    TestSuspendStaysBounded();
    TestSuspendFinishesAPackageWrite();
    TestFailedInstallNamesTheReasonAndTheNextStep();
    TestSavedPackageIsInstalledAfterARestart();
    TestDamagedSavedPackageIsDownloadedAgain();
    TestDownloadNeedsRoomForTwoCopies();
    TestBannerHookAndInstalledCiaFlag();
    TestSuspendDuringBannerBuildPreservesStagedPackage();
    TestChannelEndpointsAndSelection();
    TestMidCheckChannelSwitchDiscardsStaleResult();
    TestChannelLockedDuringActiveInstall();
#endif
    if (chdir("/") == 0) {
        rmdir((std::string(folder) + "/sdmc:/cias").c_str());
        rmdir((std::string(folder) + "/sdmc:").c_str());
        rmdir(folder);
    }
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("PASS\n");
    return 0;
}
