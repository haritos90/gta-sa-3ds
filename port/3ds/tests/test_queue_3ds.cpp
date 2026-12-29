// Host unit tests for the on-card self-restarting console test queue.
#include "test_queue_3ds.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

int failures;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                                                             \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

struct MockEnv {
    std::string userRoot;
    int selfRestartCalls;
    int selfRestartOk;
    int returnCalls;
    int returnOk;
    uint64_t lastReturnTid;
    uint8_t lastReturnMedia;
    int callerTidCalls;
    uint64_t callerTidValue;
    bool putBackFlag;
    int resetCacheCalls;
    int closeLogsCalls;
    int watchdogStopCalls;
    std::vector<std::string> callOrder;
    std::vector<std::string> diagEvents;
    uint64_t clockMs;

    void Reset(const std::string &root)
    {
        userRoot = root;
        selfRestartCalls = 0;
        selfRestartOk = 1;
        returnCalls = 0;
        returnOk = 1;
        lastReturnTid = 0;
        lastReturnMedia = 0;
        callerTidCalls = 0;
        callerTidValue = 0;
        putBackFlag = false;
        resetCacheCalls = 0;
        closeLogsCalls = 0;
        watchdogStopCalls = 0;
        callOrder.clear();
        diagEvents.clear();
        clockMs = 1000;
    }
};

MockEnv env;

int MockArmSelfRestart(char *reason, size_t reasonSize)
{
    env.selfRestartCalls++;
    env.callOrder.push_back("self-restart");
    if (reason && reasonSize)
        snprintf(reason, reasonSize, "%s", env.selfRestartOk ? "armed" : "refused");
    return env.selfRestartOk;
}

int MockArmReturn(uint64_t tid, uint8_t media, char *reason, size_t reasonSize)
{
    env.returnCalls++;
    env.lastReturnTid = tid;
    env.lastReturnMedia = media;
    env.callOrder.push_back("return");
    if (reason && reasonSize)
        snprintf(reason, reasonSize, "%s", env.returnOk ? "armed" : "refused");
    return env.returnOk;
}

int MockReceiveCallerTid(uint64_t *outTid)
{
    env.callerTidCalls++;
    if (env.callerTidValue) {
        if (outTid)
            *outTid = env.callerTidValue;
        return 1;
    }
    if (outTid)
        *outTid = 0;
    return 0;
}

bool MockOldModelWasPutBack()
{
    return env.putBackFlag;
}

void MockResetUserFileCache()
{
    env.resetCacheCalls++;
}

void MockDiagCloseLogs()
{
    env.closeLogsCalls++;
    env.callOrder.push_back("close-logs");
    // Verify live logs are still in userRoot before archiving renames them.
    struct stat st;
    if (stat((env.userRoot + "/headless.log").c_str(), &st) == 0)
        env.callOrder.push_back("headless-still-live-at-close");
}

void MockWatchdogStop()
{
    env.watchdogStopCalls++;
    env.callOrder.push_back("watchdog-stop");
}

void MockDiagEvent(const char *event, const char *detail)
{
    std::string line = event ? event : "";
    if (detail && detail[0]) {
        line += ": ";
        line += detail;
    }
    env.diagEvents.push_back(line);
}

uint64_t MockNowMs()
{
    env.clockMs += 100;
    return env.clockMs;
}

void InstallHooks(const std::string &root)
{
    env.Reset(root);
    PortTestQueueHooks hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.userRoot = env.userRoot.c_str();
    hooks.armSelfRestart = MockArmSelfRestart;
    hooks.armReturn = MockArmReturn;
    hooks.receiveCallerTid = MockReceiveCallerTid;
    hooks.oldModelWasPutBack = MockOldModelWasPutBack;
    hooks.resetUserFileCache = MockResetUserFileCache;
    hooks.diagCloseLogs = MockDiagCloseLogs;
    hooks.watchdogStop = MockWatchdogStop;
    hooks.diagEvent = MockDiagEvent;
    hooks.nowMs = MockNowMs;
    PortTestQueueSetHooks(&hooks);
}

bool WriteFile(const std::string &path, const std::string &content)
{
    FILE *f = fopen(path.c_str(), "wb");
    if (!f)
        return false;
    bool ok = content.empty() || fwrite(content.data(), 1, content.size(), f) == content.size();
    fclose(f);
    return ok;
}

bool Exists(const std::string &path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string ReadFile(const std::string &path)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return "";
    std::string out;
    char buf[1024];
    size_t got;
    while ((got = fread(buf, 1, sizeof(buf), f)) > 0)
        out.append(buf, got);
    fclose(f);
    return out;
}

void RemoveTree(const std::string &path)
{
    struct stat st;
    if (lstat(path.c_str(), &st) != 0)
        return;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path.c_str());
        if (d) {
            while (struct dirent *e = readdir(d)) {
                if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
                    continue;
                RemoveTree(path + "/" + e->d_name);
            }
            closedir(d);
        }
        rmdir(path.c_str());
    } else {
        unlink(path.c_str());
    }
}

std::string MakeTempUserRoot()
{
    char tmpl[] = "/tmp/test_queue_3ds_XXXXXX";
    char *dir = mkdtemp(tmpl);
    CHECK(dir != NULL);
    return dir ? std::string(dir) : "";
}

void SetupQueueDirs(const std::string &root)
{
    CHECK(mkdir((root + "/test-queue").c_str(), 0755) == 0);
    CHECK(mkdir((root + "/test-queue/files").c_str(), 0755) == 0);
    CHECK(mkdir((root + "/test-queue/logs").c_str(), 0755) == 0);
}

void TestNoQueueFastPath()
{
    std::string root = MakeTempUserRoot();
    InstallHooks(root);
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);
    PortTestQueueReport();
    PortTestQueueFinish("Script");
    CHECK(env.selfRestartCalls == 0 && env.returnCalls == 0);
    CHECK(!Exists(root + "/test-queue"));
    RemoveTree(root);
}

void TestParserRejections()
{
    const std::string baseState = "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n";

    // Path traversal, slash, backslash, leading dot, bad return, bad version, empty entries.
    const char *badPlans[] = {
        "version 2\nreturn none\nentry a\n",
        "return none\nentry a\n",
        "version 1\nreturn none\n",
        "version 1\nreturn bogus\nentry a\n",
        "version 1\nreturn sd:0004001000000100\nentry a\n",
        "version 1\nreturn sd:1234\nentry a\n",
        "version 1\nreturn none\nentry ../evil\n",
        "version 1\nreturn none\nentry a/b\n",
        "version 1\nreturn none\nentry .hidden\n",
        "version 1\nreturn none\nmanaged ../escape\nentry a\n",
        "version 1\nreturn none\nmanaged dir/file\nentry a\n",
        "version 1\nreturn none\nbackup ../sa.ini bak-sa.ini\nentry a\n",
        "version 1\nreturn none\nbackup sa.ini ../bak\nentry a\n",
        "version 1\nreturn none\nentry a\n  file ../x blob1\n",
        "version 1\nreturn none\nentry a\n  file x/y blob1\n",
        "version 1\nreturn none\nentry a\n  file x ../blob1\n",
        "version 1\nreturn none\nentry a\n  file x b\\c\n",
        "version 1\nreturn none\nfile orphan blob\nentry a\n",
        "version 1\nreturn none\nunknown directive\nentry a\n",
    };

    for (size_t i = 0; i < sizeof(badPlans) / sizeof(badPlans[0]); i++) {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);
        CHECK(WriteFile(root + "/test-queue/plan.txt", badPlans[i]));
        CHECK(WriteFile(root + "/test-queue/state.txt", baseState));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);
        CHECK(ReadFile(root + "/test-queue/queue.log").find("plan invalid:") != std::string::npos);
        RemoveTree(root);
    }

    // Embedded NUL byte rejected.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);
        std::string withNul = "version 1\nreturn none\nentry a";
        withNul.push_back('\0');
        withNul += "\n";
        CHECK(WriteFile(root + "/test-queue/plan.txt", withNul));
        CHECK(WriteFile(root + "/test-queue/state.txt", baseState));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);
        CHECK(ReadFile(root + "/test-queue/queue.log").find("plan rejected:") != std::string::npos);
        RemoveTree(root);
    }

    // Oversize plan (> 16 KiB) rejected.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);
        std::string huge = "version 1\nreturn none\nentry a\n";
        huge.append(16400, ' ');
        CHECK(WriteFile(root + "/test-queue/plan.txt", huge));
        CHECK(WriteFile(root + "/test-queue/state.txt", baseState));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);
        CHECK(ReadFile(root + "/test-queue/queue.log").find("plan rejected:") != std::string::npos);
        RemoveTree(root);
    }

    // Too many entries (> 32) rejected.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);
        std::string many = "version 1\nreturn none\n";
        for (int i = 0; i < 33; i++) {
            char line[32];
            snprintf(line, sizeof(line), "entry e%02d\n", i);
            many += line;
        }
        CHECK(WriteFile(root + "/test-queue/plan.txt", many));
        CHECK(WriteFile(root + "/test-queue/state.txt", baseState));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);
        CHECK(ReadFile(root + "/test-queue/queue.log").find("plan invalid:") != std::string::npos);
        RemoveTree(root);
    }
}

void TestNormalProgressionAndRestore()
{
    std::string root = MakeTempUserRoot();
    SetupQueueDirs(root);
    InstallHooks(root);

    // Pre-existing logs before queue starts should be moved to before-*.log.
    CHECK(WriteFile(root + "/headless.log", "old-headless\n"));
    CHECK(WriteFile(root + "/watchdog.log", "old-watchdog\n"));

    // Blobs and backups.
    CHECK(WriteFile(root + "/test-queue/files/b-empty", ""));
    CHECK(WriteFile(root + "/test-queue/files/b-script0", "0 -\n100 quit\n"));
    CHECK(WriteFile(root + "/test-queue/files/b-script1", "0 -\n200 quit\n"));
    CHECK(WriteFile(root + "/test-queue/files/b-limits1", "processor=old cores=old memory=096 peds=100 cars=100 textures=full preset=pc  layout=new start=clean\n"));
    CHECK(WriteFile(root + "/test-queue/files/b-settings", "[Display]\nDrawDistance=100\n"));
    CHECK(WriteFile(root + "/test-queue/files/bak-sa.ini", "[Display]\nDrawDistance=70\n"));

    const std::string planText =
        "version 1\n"
        "return sd:0004000001234500\n"
        "managed sa.ini old-3ds-test draw-cost-whole core0-only test-input test-new-game\n"
        "backup sa.ini bak-sa.ini\n"
        "backup old-3ds-test absent\n"
        "entry first\n"
        "  file sa.ini b-settings\n"
        "  file draw-cost-whole b-empty\n"
        "  file test-input b-script0\n"
        "  file test-new-game b-empty\n"
        "entry second\n"
        "  file sa.ini b-settings\n"
        "  file old-3ds-test b-limits1\n"
        "  file core0-only b-empty\n"
        "  file test-input b-script1\n"
        "  file test-new-game b-empty\n";
    CHECK(WriteFile(root + "/test-queue/plan.txt", planText));
    CHECK(WriteFile(root + "/test-queue/state.txt",
                    "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));

    // Pre-staged Entry 0 files on card.
    CHECK(WriteFile(root + "/sa.ini", "[Display]\nDrawDistance=100\n"));
    CHECK(WriteFile(root + "/draw-cost-whole", ""));
    CHECK(WriteFile(root + "/test-input", "0 -\n100 quit\n"));
    CHECK(WriteFile(root + "/test-new-game", ""));

    // Entry 0 boot.
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
    CHECK(ReadFile(root + "/test-queue/before-headless.log") == "old-headless\n");
    CHECK(ReadFile(root + "/test-queue/before-watchdog.log") == "old-watchdog\n");
    CHECK(!Exists(root + "/headless.log"));
    CHECK(ReadFile(root + "/test-queue/state.txt").find("index=0\nphase=running\n") != std::string::npos);

    PortTestQueueReport();
    CHECK(env.diagEvents.size() == 1 && env.diagEvents[0] == "test queue: entry 1/2 first");

    // Entry 0 writes logs and finishes normally.
    CHECK(WriteFile(root + "/headless.log", "[100] run0 headless\n"));
    CHECK(WriteFile(root + "/measure.log", "[100] run0 measure\n"));
    CHECK(WriteFile(root + "/watchdog.log", "[100] run0 watchdog\n"));
    CHECK(WriteFile(root + "/colour.log", "run0 colour\n"));
    PortTestQueueFinish("Script");

    // Verify watchdog stop & log close happened BEFORE moving files.
    CHECK(env.watchdogStopCalls == 1 && env.closeLogsCalls == 1);
    CHECK(env.callOrder.size() >= 4);
    CHECK(env.callOrder[0] == "watchdog-stop");
    CHECK(env.callOrder[1] == "close-logs");
    CHECK(env.callOrder[2] == "headless-still-live-at-close");
    CHECK(env.callOrder[3] == "self-restart");
    CHECK(env.selfRestartCalls == 1 && env.returnCalls == 0);

    // Entry 0 logs archived; live logs moved away.
    CHECK(!Exists(root + "/headless.log"));
    CHECK(ReadFile(root + "/test-queue/logs/00-first/headless.log") == "[100] run0 headless\n");
    CHECK(ReadFile(root + "/test-queue/logs/00-first/measure.log") == "[100] run0 measure\n");
    CHECK(ReadFile(root + "/test-queue/logs/00-first/watchdog.log") == "[100] run0 watchdog\n");
    CHECK(ReadFile(root + "/test-queue/logs/00-first/colour.log") == "run0 colour\n");
    CHECK(ReadFile(root + "/test-queue/logs/00-first/result.txt").find("status=ok\nreason=Script\n") !=
          std::string::npos);

    // Entry 1 staged cleanly: draw-cost-whole removed, core0-only + old-3ds-test placed.
    CHECK(!Exists(root + "/draw-cost-whole"));
    CHECK(Exists(root + "/core0-only"));
    CHECK(ReadFile(root + "/test-input") == "0 -\n200 quit\n");
    CHECK(ReadFile(root + "/old-3ds-test").find("memory=096") != std::string::npos);
    CHECK(ReadFile(root + "/test-queue/state.txt").find("index=1\nphase=staged\n") != std::string::npos);

    // Entry 1 boot and completion.
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
    CHECK(WriteFile(root + "/headless.log", "[200] run1 headless\n"));
    CHECK(WriteFile(root + "/measure.log", "[200] run1 measure\n"));
    PortTestQueueFinish("Script");

    CHECK(env.selfRestartCalls == 1);
    CHECK(env.returnCalls == 1);
    CHECK(env.lastReturnTid == 0x0004000001234500ULL);
    CHECK(env.lastReturnMedia == PORT_TEST_QUEUE_MEDIA_SD);
    CHECK(ReadFile(root + "/test-queue/logs/01-second/headless.log") == "[200] run1 headless\n");
    CHECK(ReadFile(root + "/test-queue/logs/01-second/result.txt").find("status=ok\n") != std::string::npos);

    // Managed files removed; backups restored (sa.ini restored, old-3ds-test removed).
    CHECK(!Exists(root + "/core0-only"));
    CHECK(!Exists(root + "/test-input"));
    CHECK(!Exists(root + "/test-new-game"));
    CHECK(!Exists(root + "/old-3ds-test"));
    CHECK(ReadFile(root + "/sa.ini") == "[Display]\nDrawDistance=70\n");
    CHECK(ReadFile(root + "/test-queue/state.txt").find("index=2\nphase=finished\n") != std::string::npos);

    // Subsequent boot after finish does nothing.
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);

    RemoveTree(root);
}

void TestAutoReturnCaptureAcrossRestarts()
{
    std::string root = MakeTempUserRoot();
    SetupQueueDirs(root);
    InstallHooks(root);
    env.callerTidValue = 0x000400000ABCDE00ULL;

    CHECK(WriteFile(root + "/test-queue/files/b-empty", ""));
    CHECK(WriteFile(root + "/test-queue/plan.txt",
                    "version 1\nreturn auto\nmanaged draw-cost-whole\n"
                    "entry e0\n  file draw-cost-whole b-empty\n"
                    "entry e1\n  file draw-cost-whole b-empty\n"));
    CHECK(WriteFile(root + "/test-queue/state.txt",
                    "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));

    // Entry 0 captures caller TID and persists it to state.txt.
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
    CHECK(env.callerTidCalls == 1);
    CHECK(ReadFile(root + "/test-queue/state.txt").find("return_tid=000400000ABCDE00\nreturn_media=1\n") !=
          std::string::npos);
    PortTestQueueFinish("Script");
    CHECK(env.selfRestartCalls == 1 && env.returnCalls == 0);

    // Entry 1 has no external caller (launched by self), must keep persisted return_tid.
    env.callerTidValue = 0;
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
    CHECK(env.callerTidCalls == 1);
    PortTestQueueFinish("Script");
    CHECK(env.returnCalls == 1);
    CHECK(env.lastReturnTid == 0x000400000ABCDE00ULL);
    CHECK(env.lastReturnMedia == PORT_TEST_QUEUE_MEDIA_SD);

    RemoveTree(root);
}

void TestFreezeRecoveryRunningAndPutBack()
{
    // Case 1: Entry 0 freezes during run (phase == running), intact watchdog.log preserved.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);

        CHECK(WriteFile(root + "/test-queue/files/b-empty", ""));
        CHECK(WriteFile(root + "/test-queue/files/bak-old", "player-old-limits\n"));
        CHECK(WriteFile(root + "/test-queue/plan.txt",
                        "version 1\nreturn sd:0004000009999900\nmanaged core0-only old-3ds-test\n"
                        "backup old-3ds-test bak-old\n"
                        "entry freeze0\n  file core0-only b-empty\n"
                        "entry next1\n"));
        CHECK(WriteFile(root + "/test-queue/state.txt",
                        "version=1\nindex=0\nphase=running\nreturn_tid=0000000000000000\nreturn_media=0\n"));
        CHECK(WriteFile(root + "/headless.log", "[500] partial before hang\n"));
        CHECK(WriteFile(root + "/watchdog.log", "[95000] watchdog: no sign for 90 s, ends the program\n"));
        CHECK(WriteFile(root + "/core0-only", ""));

        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_EXIT_NOW);
        CHECK(env.selfRestartCalls == 1 && env.returnCalls == 0);
        CHECK(ReadFile(root + "/test-queue/logs/00-freeze0/watchdog.log").find("no sign for 90 s") != std::string::npos);
        CHECK(ReadFile(root + "/test-queue/logs/00-freeze0/headless.log").find("partial before hang") !=
              std::string::npos);
        CHECK(ReadFile(root + "/test-queue/logs/00-freeze0/result.txt").find("status=frozen\nreason=freeze\n") !=
              std::string::npos);
        CHECK(!Exists(root + "/core0-only"));
        CHECK(ReadFile(root + "/test-queue/state.txt").find("index=1\nphase=staged\n") != std::string::npos);

        // Case 2: Entry 1 (last entry) crashes in heap setup (phase == staged, oldModelWasPutBack == true).
        env.putBackFlag = true;
        CHECK(WriteFile(root + "/watchdog.log", "stale-or-none\n"));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_EXIT_NOW);
        CHECK(env.returnCalls == 1);
        CHECK(env.lastReturnTid == 0x0004000009999900ULL);
        CHECK(ReadFile(root + "/test-queue/logs/01-next1/result.txt").find("status=frozen\nreason=put_back\n") !=
              std::string::npos);
        CHECK(ReadFile(root + "/old-3ds-test") == "player-old-limits\n");
        CHECK(ReadFile(root + "/test-queue/state.txt").find("index=2\nphase=finished\n") != std::string::npos);

        RemoveTree(root);
    }
}

void TestHomeAbortAndGrantHalt()
{
    // HOME close archives with aborted, restores backups, arms NO chainload.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);

        CHECK(WriteFile(root + "/test-queue/files/b-empty", ""));
        CHECK(WriteFile(root + "/test-queue/files/bak-sa.ini", "player-ini\n"));
        CHECK(WriteFile(root + "/test-queue/plan.txt",
                        "version 1\nreturn sd:0004000001234500\nmanaged core0-only sa.ini\n"
                        "backup sa.ini bak-sa.ini\n"
                        "entry e0\n  file core0-only b-empty\n"
                        "entry e1\n"));
        CHECK(WriteFile(root + "/test-queue/state.txt",
                        "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));
        CHECK(WriteFile(root + "/core0-only", ""));
        CHECK(WriteFile(root + "/sa.ini", "test-ini\n"));

        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
        CHECK(WriteFile(root + "/headless.log", "[300] exit requested: Home\n"));
        PortTestQueueFinish("Home");

        CHECK(env.selfRestartCalls == 0 && env.returnCalls == 0);
        CHECK(!Exists(root + "/core0-only"));
        CHECK(ReadFile(root + "/sa.ini") == "player-ini\n");
        CHECK(ReadFile(root + "/test-queue/logs/00-e0/result.txt").find("status=aborted\nreason=Home\n") !=
              std::string::npos);
        CHECK(ReadFile(root + "/test-queue/state.txt").find("phase=aborted\n") != std::string::npos);
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_NONE);

        RemoveTree(root);
    }

    // Memory grant halt marks entry failed and advances to the next entry.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);

        CHECK(WriteFile(root + "/test-queue/plan.txt",
                        "version 1\nreturn none\nentry lowmem\nentry normal\n"));
        CHECK(WriteFile(root + "/test-queue/state.txt",
                        "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
        CHECK(WriteFile(root + "/headless.log", "[400] memory grant halt\n"));
        PortTestQueueFinish("memory grant halt");

        CHECK(env.selfRestartCalls == 1 && env.returnCalls == 0);
        CHECK(ReadFile(root + "/test-queue/logs/00-lowmem/result.txt")
                  .find("status=failed\nreason=memory grant halt\n") != std::string::npos);
        CHECK(ReadFile(root + "/test-queue/state.txt").find("index=1\nphase=staged\n") != std::string::npos);

        RemoveTree(root);
    }

    // Script error exit marks entry failed and advances to the next entry.
    {
        std::string root = MakeTempUserRoot();
        SetupQueueDirs(root);
        InstallHooks(root);

        CHECK(WriteFile(root + "/test-queue/plan.txt",
                        "version 1\nreturn none\nentry broken\nentry normal\n"));
        CHECK(WriteFile(root + "/test-queue/state.txt",
                        "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));
        CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
        CHECK(WriteFile(root + "/headless.log", "[400] test input: script error: line 2\n"));
        PortTestQueueFinish("script error");

        CHECK(env.selfRestartCalls == 1 && env.returnCalls == 0);
        CHECK(ReadFile(root + "/test-queue/logs/00-broken/result.txt")
                  .find("status=failed\nreason=script error\n") != std::string::npos);
        CHECK(ReadFile(root + "/test-queue/state.txt").find("index=1\nphase=staged\n") != std::string::npos);

        RemoveTree(root);
    }
}

void TestStateTmpRecoveryAndReturnValidation()
{
    std::string root = MakeTempUserRoot();
    SetupQueueDirs(root);
    InstallHooks(root);

    CHECK(WriteFile(root + "/test-queue/plan.txt", "version 1\nreturn none\nentry only\n"));
    CHECK(WriteFile(root + "/test-queue/state.txt.tmp",
                    "version=1\nindex=0\nphase=staged\nreturn_tid=0000000000000000\nreturn_media=0\n"));
    CHECK(PortTestQueueInit() == PORT_TEST_QUEUE_RUN);
    CHECK(Exists(root + "/test-queue/state.txt"));
    PortTestQueueFinish("Script");
    CHECK(env.returnCalls == 0);
    RemoveTree(root);

    const uint64_t ownTid = 0x000400000F8A5A00ULL;
    const uint64_t otherSd = 0x0004000001234500ULL;
    const uint64_t otherNand = 0x0004000001234502ULL;
    CHECK(PortTestQueueValidReturnTarget(otherSd, ownTid, PORT_TEST_QUEUE_MEDIA_SD));
    CHECK(PortTestQueueValidReturnTarget(otherNand, ownTid, PORT_TEST_QUEUE_MEDIA_NAND));
    CHECK(!PortTestQueueValidReturnTarget(0, ownTid, PORT_TEST_QUEUE_MEDIA_SD));
    CHECK(!PortTestQueueValidReturnTarget(ownTid, ownTid, PORT_TEST_QUEUE_MEDIA_SD));
    CHECK(!PortTestQueueValidReturnTarget(0x0004001000021000ULL, ownTid, PORT_TEST_QUEUE_MEDIA_NAND));
    CHECK(!PortTestQueueValidReturnTarget(0x0004000E0F8A5A00ULL, ownTid, PORT_TEST_QUEUE_MEDIA_SD));
    CHECK(!PortTestQueueValidReturnTarget(otherSd, ownTid, 2));
    CHECK(!PortTestQueueValidReturnTarget(otherSd, ownTid, 255));
}

}  // namespace

int main()
{
    TestNoQueueFastPath();
    TestParserRejections();
    TestNormalProgressionAndRestore();
    TestAutoReturnCaptureAcrossRestarts();
    TestFreezeRecoveryRunningAndPutBack();
    TestHomeAbortAndGrantHalt();
    TestStateTmpRecoveryAndReturnValidation();
    PortTestQueueSetHooks(NULL);
    if (failures) {
        printf("FAIL: %d check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: test_queue_3ds\n");
    return 0;
}
