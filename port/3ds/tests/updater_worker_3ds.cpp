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
u64 writeEndMs;
int writesFinished;
int writesStarted;
int installSawCancel;
int homeLocks;
int homeUnlocks;
int threadsStarted;
int threadsFreed;
int requests;
int packageRequests;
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

std::string ReleaseJson()
{
    const std::string root = LOOKUP_URL_ROOT;
    return "{\"tag_name\":\"v99.0.0\",\"draft\":false,\"prerelease\":false,\"assets\":["
           "{\"name\":\"gtasa-3ds-link.cia\",\"size\":7,\"browser_download_url\":\"" + root + "gtasa-3ds-link.cia\"},"
           "{\"name\":\"SHA256SUMS\",\"size\":85,\"browser_download_url\":\"" + root + "SHA256SUMS\"}]}";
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
    WaitUntil(&lookupEndMs);
    if (shouldCancel(user)) {
        snprintf(errorOut, errorSize, "Cancelled");
        return -1;
    }
    std::string body = PAYLOAD;
    if (strstr(path, "SHA256SUMS"))
        body = PayloadSums();
    else if (strstr(path, "latest"))
        body = ReleaseJson();
    else
        packageRequests++;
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
