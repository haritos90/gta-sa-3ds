#include "updater_3ds.h"

#include <3ds.h>

#include "build_id_3ds.h"
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "loc_3ds.h"
#include "memory_3ds.h"
#include "paths_3ds.h"
#include "persistence_3ds.h"
#include "platform/platform.h"
#include "suspend_3ds.h"
#include "threads_3ds.h"
#include "updater_core_3ds.h"
#include "updater_net_3ds.h"
#ifdef __3DS__
#include "banner_builder_3ds.h"
#include "frontend_3ds.h"
#endif

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#undef fopen
#undef mkdir

#ifndef GTASA_3DS_CUSTOM_BRANDING
#define GTASA_3DS_CUSTOM_BRANDING 0
#endif

extern "C" void PortUpdateNetDiag(const char *event, const char *detail)
{
    PortDiagEvent(event, detail);
}

namespace {

const char RELEASES_LATEST_URL[] = "https://api.github.com/repos/haritos90/gta-sa-3ds/releases/latest";
const char RELEASES_LIST_URL[] = "https://api.github.com/repos/haritos90/gta-sa-3ds/releases?per_page=10";
const char STAGED_CIA_DIR[] = "sdmc:/cias";
const size_t UPDATER_STACK_SIZE = 96 * 1024;
const size_t DOWNLOAD_FILE_BUFFER_BYTES = 64 * 1024;
const uint64_t DOWNLOAD_SPACE_MARGIN = 1024 * 1024;
const u64 WORKER_WAIT_MAX_MS = 250;
const uint64_t AUTO_RESTART_DELAY_MS = 1000;
const size_t MAX_JSON_BYTES = 384 * 1024;
const size_t MAX_CHECKSUM_BYTES = 32 * 1024;
const int MAX_REDIRECTS = 5;
// The system's answer to a package whose number is below the installed one
const uint32_t INSTALL_RESULT_LOWER_VERSION = 0xD8E08027u;

enum WorkerAction {
    ACTION_NONE,
    ACTION_CHECK_BG,
    ACTION_CHECK_MANUAL,
    ACTION_INSTALL
};

LightLock stateLock;
bool stateInitialized;
PortUpdateStatus currentStatus;
PortUpdateReleaseInfo currentRelease;
bool currentReleaseIsDowngrade;
bool backgroundCheckStarted;
uint32_t checkGeneration;
PortUpdateChannel workerChannel;
uint32_t workerCheckGen;
bool pendingManualCheck;
#ifdef GTASA_3DS_TEST_HARNESS
bool mockActive;
bool autoOpenPending;
#endif
bool restartPending;
bool restartWroteOneShot;
bool restartWroteSkipMarker;
char restartSkipUserDir[96];
bool skipInitialBanner;
uint64_t readyRestartAtMs;
PortUpdateBannerInstallFn bannerInstallHook;
int recordedBannerPreset = -1;
int pendingBannerPreset = -1;
bool recordedBannerDeferred = false;

LightLock workerGate;
Thread workerThread;
Handle workerHandle;
bool workerStackReserved;
bool installAptLocked;
PortWorkerStackWatermark workerWatermark;
WorkerAction activeAction;
volatile int workerRunning;
volatile int workerDone;
volatile int cancelFlag;
volatile int userCancelFlag;
volatile int cancelFromSuspend;
volatile int bannerBuildActive;

void LockState()
{
    LightLock_Lock(&stateLock);
}

void UnlockState()
{
    LightLock_Unlock(&stateLock);
}

PortUpdateChannel ClampChannel(PortUpdateChannel channel)
{
    return channel == PORT_UPDATE_CHANNEL_UNSTABLE ? PORT_UPDATE_CHANNEL_UNSTABLE : PORT_UPDATE_CHANNEL_STABLE;
}

const char *ReleaseFeedUrl(PortUpdateChannel channel)
{
    return channel == PORT_UPDATE_CHANNEL_UNSTABLE ? RELEASES_LIST_URL : RELEASES_LATEST_URL;
}

void ClearReleaseMetadataLocked()
{
    currentStatus.latestVersion[0] = '\0';
    currentStatus.releaseTag[0] = '\0';
    currentStatus.assetName[0] = '\0';
    currentStatus.releaseNotes[0] = '\0';
    currentStatus.isDowngrade = false;
    currentStatus.bytesDone = 0;
    currentStatus.bytesTotal = 0;
    currentStatus.nextStep[0] = '\0';
    currentStatus.installResult = 0;
    memset(&currentRelease, 0, sizeof(currentRelease));
    currentReleaseIsDowngrade = false;
}

bool SetStateIfGen(uint32_t checkGen, PortUpdateState state, const char *detail)
{
    LockState();
    if (checkGeneration != checkGen) {
        UnlockState();
        return false;
    }
    currentStatus.state = state;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", detail ? detail : "");
    UnlockState();
    return true;
}

void SetState(PortUpdateState state, const char *detail)
{
    LockState();
    currentStatus.state = state;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", detail ? detail : "");
    UnlockState();
}

void SetProgress(uint32_t done, uint32_t total)
{
    LockState();
    currentStatus.bytesDone = done;
    if (total > 0)
        currentStatus.bytesTotal = total;
    UnlockState();
}

void ReleaseInstallAptLock()
{
    if (!installAptLocked)
        return;
    aptSetSleepAllowed(true);
    aptSetHomeAllowed(true);
    installAptLocked = false;
}

bool StartWorker(WorkerAction action);

void ReapWorkerIfDone(bool allowPendingStart = true)
{
    if (!workerThread || !__atomic_load_n(&workerDone, __ATOMIC_ACQUIRE))
        return;
    ReleaseInstallAptLock();
    if (!PortThreadFreeEnded(workerThread, workerHandle))
        return;
    workerThread = NULL;
    workerHandle = 0;
    if (workerStackReserved) {
        PortMemoryWorkerStackFree(UPDATER_STACK_SIZE);
        workerStackReserved = false;
    }
    __atomic_store_n(&workerDone, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&workerRunning, 0, __ATOMIC_RELEASE);
    if (!allowPendingStart)
        return;
    bool launchPendingCheck = false;
    LockState();
    if (pendingManualCheck) {
        pendingManualCheck = false;
        launchPendingCheck = true;
    }
    UnlockState();
    if (launchPendingCheck)
        StartWorker(ACTION_CHECK_MANUAL);
}

bool WritingPackage()
{
    LockState();
    const bool writing = currentStatus.state == PORT_UPDATE_INSTALLING;
    UnlockState();
    return writing;
}

// Cancel the worker and wait a bounded time for it to end:
// - a name lookup cannot be cancelled, so PortUpdatePoll reaps a late worker
// - finishWrite defers cancel during package writes and waits for active installs or banner builds
void CancelWorker(bool finishWrite)
{
    bool waitedCritical = false;
    LockState();
    const bool deferCancel = finishWrite && currentStatus.state == PORT_UPDATE_INSTALLING;
    if (!deferCancel)
        __atomic_store_n(&cancelFlag, 1, __ATOMIC_RELEASE);
    if (deferCancel || (finishWrite && __atomic_load_n(&bannerBuildActive, __ATOMIC_ACQUIRE) != 0))
        waitedCritical = true;
    UnlockState();
    const u64 start = osGetTime();
    while (__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE) && !__atomic_load_n(&workerDone, __ATOMIC_ACQUIRE)) {
        if (finishWrite && (WritingPackage() || __atomic_load_n(&bannerBuildActive, __ATOMIC_ACQUIRE) != 0))
            waitedCritical = true;
        if (osGetTime() - start >= WORKER_WAIT_MAX_MS && !waitedCritical)
            break;
        svcSleepThread(5000000ULL);
    }
    ReapWorkerIfDone(false);
}

// Return how many bytes the SD card lacks for a write of this size, or 0.
uint64_t MissingSdSpace(uint64_t bytes)
{
    FS_ArchiveResource resource;
    if (R_FAILED(FSUSER_GetSdmcArchiveResource(&resource)))
        return 0;
    const uint64_t available = (uint64_t)resource.freeClusters * resource.clusterSize;
    const uint64_t needed = bytes > UINT64_MAX - DOWNLOAD_SPACE_MARGIN ? UINT64_MAX : bytes + DOWNLOAD_SPACE_MARGIN;
    return needed > available ? needed - available : 0;
}

// The downloaded file stays on the card while the system writes its own copy.
uint64_t MissingUpdateSpace(uint64_t packageBytes)
{
    if (packageBytes > (UINT64_MAX - DOWNLOAD_SPACE_MARGIN) / 2)
        return MissingSdSpace(UINT64_MAX - DOWNLOAD_SPACE_MARGIN);
    return MissingSdSpace(packageBytes * 2);
}

void SetNoSpace(const char *assetName, uint64_t missing)
{
    char text[96];
    const uint64_t megabyte = 1024u * 1024u;
    const uint64_t missingMb = missing / megabyte + ((missing % megabyte) != 0u ? 1u : 0u);
    const unsigned displayMb = missingMb > UINT_MAX ? UINT_MAX : (unsigned)missingMb;
    snprintf(text, sizeof(text), PortLocGet("upd.status.sd_full_fmt"), displayMb);
    PortDiagEvent("updater no space", assetName);
    SetState(PORT_UPDATE_ERROR, text);
}

// Report a failed install whose package stays on the card; the caller holds the state lock.
void SetInstallFailed(const char *reason, uint32_t result, const char *version)
{
    currentStatus.state = PORT_UPDATE_STAGED_CIA;
    currentStatus.installResult = result;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail), PortLocGet("upd.status.install_failed_fmt"), reason);
    snprintf(currentStatus.nextStep, sizeof(currentStatus.nextStep), PortLocGet("upd.status.fbi_step_fmt"), version);
}

int CheckCancelled(void *)
{
    return __atomic_load_n(&cancelFlag, __ATOMIC_RELAXED) != 0 ? 1 : 0;
}

int CheckInstallCancelled(void *)
{
    return __atomic_load_n(&userCancelFlag, __ATOMIC_RELAXED) != 0 ? 1 : 0;
}

struct MemorySink {
    char *buffer;
    size_t size;
    size_t limit;
    bool overflow;
};

bool WriteMemoryChunk(const uint8_t *data, size_t size, void *user)
{
    MemorySink *sink = (MemorySink *)user;
    if (sink->size + size + 1 > sink->limit) {
        sink->overflow = true;
        return false;
    }
    memcpy(sink->buffer + sink->size, data, size);
    sink->size += size;
    sink->buffer[sink->size] = '\0';
    return true;
}

struct FileSink {
    FILE *file;
    PortUpdateSha256 sha;
    uint32_t written;
    uint32_t expectedTotal;
    bool ioError;
    uint64_t missingSpace;
};

bool WriteFileChunk(const uint8_t *data, size_t size, void *user)
{
    FileSink *sink = (FileSink *)user;
    if (CheckCancelled(NULL))
        return false;
    if (fwrite(data, 1, size, sink->file) != size) {
        sink->ioError = true;
        return false;
    }
    PortUpdateSha256Update(&sink->sha, data, size);
    sink->written += (uint32_t)size;
    SetProgress(sink->written, sink->expectedTotal);
    return true;
}

struct RequestContext {
    PortUpdateHttpHeader header;
    bool headerParsed;
    bool redirect;
    uint64_t bodyReceived;
    PortUpdateChunkDecoder chunkDecoder;
    PortUpdateChunkSink sink;
    void *sinkUser;
    FileSink *fileSink;
};

int OnHttpHeader(const char *raw, size_t len, void *user)
{
    RequestContext *ctx = (RequestContext *)user;
    if (!PortUpdateParseHttpHeader(raw, len, &ctx->header))
        return -1;
    ctx->headerParsed = true;
    int code = ctx->header.statusCode;
    if ((code == 301 || code == 302 || code == 303 || code == 307 || code == 308) && ctx->header.location[0]) {
        ctx->redirect = true;
        return 0;
    }
    if (code != 200)
        return 0;
    if (ctx->header.chunked)
        PortUpdateChunkInit(&ctx->chunkDecoder);
    if (ctx->fileSink && ctx->header.hasContentLength) {
        ctx->fileSink->missingSpace = MissingUpdateSpace(ctx->header.contentLength);
        if (ctx->fileSink->missingSpace > 0)
            return 0;
        if (ctx->header.contentLength <= 0xffffffffULL) {
            ctx->fileSink->expectedTotal = (uint32_t)ctx->header.contentLength;
            SetProgress(0, ctx->fileSink->expectedTotal);
        }
    }
    if (!ctx->header.chunked && ctx->header.hasContentLength && ctx->header.contentLength == 0)
        return 0;
    return 1;
}

int OnHttpBody(const uint8_t *data, size_t size, void *user)
{
    RequestContext *ctx = (RequestContext *)user;
    if (ctx->header.chunked) {
        if (!PortUpdateChunkFeed(&ctx->chunkDecoder, data, size, ctx->sink, ctx->sinkUser))
            return 0;
        return ctx->chunkDecoder.done ? 2 : 1;
    }
    size_t take = size;
    if (ctx->header.hasContentLength) {
        if (ctx->bodyReceived >= ctx->header.contentLength)
            return 2;
        uint64_t remaining = ctx->header.contentLength - ctx->bodyReceived;
        if ((uint64_t)take > remaining)
            take = (size_t)remaining;
    }
    if (take > 0 && !ctx->sink(data, take, ctx->sinkUser))
        return 0;
    ctx->bodyReceived += (uint64_t)take;
    if (ctx->header.hasContentLength && ctx->bodyReceived >= ctx->header.contentLength)
        return 2;
    return 1;
}

bool FetchHttps(const char *startUrl, const char *accept, PortUpdateChunkSink sink, void *sinkUser,
                FileSink *fileSink, int *statusOut, char *errorOut, size_t errorSize)
{
    char url[2048];
    snprintf(url, sizeof(url), "%s", startUrl);
    char userAgent[64];
    snprintf(userAgent, sizeof(userAgent), "gta-sa-3ds/%s", GTASA_3DS_VERSION);

    for (int hop = 0; hop <= MAX_REDIRECTS; hop++) {
        PortUpdateUrl parsed;
        if (!PortUpdateParseUrl(url, &parsed)) {
            snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.invalid_url"));
            return false;
        }
        RequestContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.sink = sink;
        ctx.sinkUser = sinkUser;
        ctx.fileSink = fileSink;

        char extraCaPath[128];
        snprintf(extraCaPath, sizeof(extraCaPath), "%s/cacert.pem", PortGameUserDirectory());
        int rc = PortUpdateNetHttpsRequest(parsed.host, parsed.port, parsed.path, userAgent, accept,
                                           extraCaPath, OnHttpHeader, OnHttpBody, CheckCancelled, &ctx,
                                           errorOut, errorSize);
        if (rc != 0)
            return false;
        if (!ctx.headerParsed) {
            snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.invalid_http"));
            return false;
        }
        if (ctx.redirect) {
            if (hop == MAX_REDIRECTS) {
                snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.too_many_redirects"));
                return false;
            }
            snprintf(url, sizeof(url), "%s", ctx.header.location);
            continue;
        }
        if (statusOut)
            *statusOut = ctx.header.statusCode;
        if (ctx.header.statusCode != 200) {
            snprintf(errorOut, errorSize, PortLocGet("upd.err.http_fmt"), ctx.header.statusCode);
            return false;
        }
        if (ctx.header.chunked && !ctx.chunkDecoder.done) {
            snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.trunc_chunked"));
            return false;
        }
        if (!ctx.header.chunked && ctx.header.hasContentLength && ctx.bodyReceived < ctx.header.contentLength) {
            snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.trunc_resp"));
            return false;
        }
        return true;
    }
    snprintf(errorOut, errorSize, "%s", PortLocGet("upd.err.redirect_loop"));
    return false;
}

void FlushPendingBannerPreset()
{
#ifdef __3DS__
    if (!stateInitialized)
        return;
    int syncPreset = -1;
    LockState();
    if (pendingBannerPreset >= 0) {
        syncPreset = pendingBannerPreset;
        pendingBannerPreset = -1;
    }
    UnlockState();
    if (syncPreset >= 0)
        SetBannerPreset(syncPreset);
#endif
}

bool FinishCheckIfCancelledLocked(bool silentOffline)
{
    if (!CheckCancelled(NULL))
        return false;
    if (silentOffline &&
        __atomic_load_n(&cancelFromSuspend, __ATOMIC_ACQUIRE) != 0 &&
        __atomic_load_n(&userCancelFlag, __ATOMIC_ACQUIRE) == 0)
        backgroundCheckStarted = false;
    currentStatus.state = PORT_UPDATE_IDLE;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.cancelled"));
    return true;
}

void RunCheck(bool silentOffline, PortUpdateChannel channel, uint32_t checkGen)
{
    LockState();
    if (checkGeneration != checkGen || CheckCancelled(NULL)) {
        if (checkGeneration == checkGen)
            FinishCheckIfCancelledLocked(silentOffline);
        UnlockState();
        return;
    }
    UnlockState();

    if (!PortUpdateNetWifiReady()) {
        LockState();
        if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
            UnlockState();
            return;
        }
        currentStatus.state = silentOffline ? PORT_UPDATE_IDLE : PORT_UPDATE_ERROR;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                 PortLocGet(silentOffline ? "upd.status.offline" : "upd.status.no_wifi"));
        UnlockState();
        return;
    }

    LockState();
    if (checkGeneration != checkGen || CheckCancelled(NULL)) {
        if (checkGeneration == checkGen)
            FinishCheckIfCancelledLocked(silentOffline);
        UnlockState();
        return;
    }
    currentStatus.state = PORT_UPDATE_CHECKING;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.contacting"));
    UnlockState();

    MemorySink sink;
    sink.buffer = (char *)malloc(MAX_JSON_BYTES);
    sink.size = 0;
    sink.limit = MAX_JSON_BYTES;
    sink.overflow = false;
    if (!sink.buffer) {
        SetStateIfGen(checkGen, silentOffline ? PORT_UPDATE_IDLE : PORT_UPDATE_ERROR,
                      silentOffline ? "" : PortLocGet("upd.status.oom"));
        return;
    }
    sink.buffer[0] = '\0';

    LockState();
    if (checkGeneration != checkGen || CheckCancelled(NULL)) {
        if (checkGeneration == checkGen)
            FinishCheckIfCancelledLocked(silentOffline);
        UnlockState();
        free(sink.buffer);
        return;
    }
    UnlockState();

    char error[128];
    error[0] = '\0';
    int statusCode = 0;
    bool ok = FetchHttps(ReleaseFeedUrl(channel), "application/vnd.github+json",
                         WriteMemoryChunk, &sink, NULL, &statusCode, error, sizeof(error));
    if (!ok) {
        const bool overflowed = sink.overflow;
        free(sink.buffer);
        LockState();
        if (checkGeneration != checkGen) {
            UnlockState();
            return;
        }
        if (CheckCancelled(NULL)) {
            FinishCheckIfCancelledLocked(silentOffline);
            UnlockState();
            return;
        }
        if (silentOffline) {
            currentStatus.state = PORT_UPDATE_IDLE;
            currentStatus.detail[0] = '\0';
            UnlockState();
            PortDiagEvent("updater bg check", overflowed ? "response too large" : error);
            return;
        }
        if (overflowed) {
            currentStatus.state = PORT_UPDATE_ERROR;
            snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.invalid_meta"));
            UnlockState();
            PortDiagEvent("updater check failed", "response too large");
            return;
        }
        if (statusCode == 404) {
            ClearReleaseMetadataLocked();
            currentStatus.state = PORT_UPDATE_UP_TO_DATE;
            snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.no_releases"));
            UnlockState();
            PortDiagEvent("updater check", "no releases published");
            return;
        }
        currentStatus.state = PORT_UPDATE_ERROR;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", error);
        UnlockState();
        PortDiagEvent("updater check failed", error);
        return;
    }

    PortUpdateReleaseInfo rel;
    bool parsed = PortUpdateParseReleaseListJson(sink.buffer, sink.size, channel, &rel);
    free(sink.buffer);
    if (!parsed) {
        LockState();
        if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
            UnlockState();
            return;
        }
        currentStatus.state = silentOffline ? PORT_UPDATE_IDLE : PORT_UPDATE_ERROR;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                 silentOffline ? "" : PortLocGet("upd.status.invalid_meta"));
        UnlockState();
        PortDiagEvent("updater check failed", "invalid release json");
        return;
    }
    if (!rel.tag[0]) {
        LockState();
        if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
            UnlockState();
            return;
        }
        ClearReleaseMetadataLocked();
        currentStatus.state = silentOffline ? PORT_UPDATE_IDLE : PORT_UPDATE_UP_TO_DATE;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                 silentOffline ? "" : PortLocGet("upd.status.no_releases"));
        UnlockState();
        PortDiagEvent("updater check", "no matching releases");
        return;
    }
    const bool isNewer = PortUpdateIsNewer(GTASA_3DS_VERSION, rel.version);
    // Offer switching down to Stable only on an explicit manual check, never on startup checks.
    const bool isTrackDowngrade = !silentOffline &&
                                  !isNewer &&
                                  channel == PORT_UPDATE_CHANNEL_STABLE &&
                                  PortUpdateVersionIsPrerelease(GTASA_3DS_VERSION) &&
                                  PortUpdateIsNewer(rel.version, GTASA_3DS_VERSION);
    if (!PortUpdateReleaseMatchesChannel(&rel, channel) || (!isNewer && !isTrackDowngrade)) {
        LockState();
        if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
            UnlockState();
            return;
        }
        ClearReleaseMetadataLocked();
        snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", rel.version);
        snprintf(currentStatus.releaseTag, sizeof(currentStatus.releaseTag), "%s", rel.tag);
        currentStatus.isDowngrade = false;
        currentStatus.state = PORT_UPDATE_UP_TO_DATE;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.up_to_date"));
        snprintf(currentStatus.releaseNotes, sizeof(currentStatus.releaseNotes), "%s", rel.releaseNotes);
        UnlockState();
        PortDiagEvent("updater up to date", rel.tag);
        return;
    }
    if (!rel.assetUrl[0]) {
        LockState();
        if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
            UnlockState();
            return;
        }
        ClearReleaseMetadataLocked();
        currentStatus.state = silentOffline ? PORT_UPDATE_IDLE : PORT_UPDATE_ERROR;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                 silentOffline ? "" : PortLocGet("upd.status.no_cia"));
        UnlockState();
        PortDiagEvent("updater check failed", "no cia asset");
        return;
    }

    LockState();
    if (checkGeneration != checkGen || FinishCheckIfCancelledLocked(silentOffline)) {
        UnlockState();
        return;
    }
    currentRelease = rel;
    currentReleaseIsDowngrade = isTrackDowngrade;
    snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", rel.version);
    snprintf(currentStatus.releaseTag, sizeof(currentStatus.releaseTag), "%s", rel.tag);
    snprintf(currentStatus.assetName, sizeof(currentStatus.assetName), "%s", rel.assetName);
    currentStatus.bytesDone = 0;
    currentStatus.bytesTotal = rel.assetSize;
    currentStatus.isDowngrade = isTrackDowngrade;
    currentStatus.state = PORT_UPDATE_AVAILABLE;
    snprintf(currentStatus.detail, sizeof(currentStatus.detail),
             PortLocGet(isTrackDowngrade ? "upd.status.switch_ready_fmt" : "upd.status.ready_fmt"), rel.version);
    snprintf(currentStatus.releaseNotes, sizeof(currentStatus.releaseNotes), "%s", rel.releaseNotes);
    UnlockState();
    PortDiagEvent(isTrackDowngrade ? "updater switch available" : "updater available", rel.tag);
}

void OnCiaInstallProgress(uint32_t done, uint32_t total, void *)
{
    SetProgress(done, total);
}

void OnBannerInstallStage(enum PortUpdateState state, const char *detail, void *)
{
    SetState(state, detail);
}

// Hash a package saved by an earlier attempt and compare it with the published checksum.
bool StagedPackageMatches(const char *path, const char *expectedHex, uint32_t *bytes)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return false;
    uint8_t *buffer = (uint8_t *)malloc(DOWNLOAD_FILE_BUFFER_BYTES);
    if (!buffer) {
        fclose(file);
        return false;
    }
    SetState(PORT_UPDATE_VERIFYING, PortLocGet("upd.status.checking_saved"));
    PortUpdateSha256 sha;
    PortUpdateSha256Init(&sha);
    *bytes = 0;
    size_t got;
    while (!CheckCancelled(NULL) && (got = fread(buffer, 1, DOWNLOAD_FILE_BUFFER_BYTES, file)) > 0) {
        PortUpdateSha256Update(&sha, buffer, got);
        *bytes += (uint32_t)got;
    }
    const bool whole = !ferror(file) && !CheckCancelled(NULL);
    free(buffer);
    fclose(file);
    uint8_t digest[32];
    char actualHex[65];
    PortUpdateSha256Final(&sha, digest);
    PortUpdateSha256Hex(digest, actualHex);
    return whole && strcasecmp(actualHex, expectedHex) == 0;
}

// Download the package to its temporary name and verify it; a failure sets the state.
bool DownloadPackage(const PortUpdateReleaseInfo &rel, const char *expectedHex, const char *tmpPath, uint32_t *bytes)
{
    const uint64_t missing = rel.assetSize > 0 ? MissingUpdateSpace(rel.assetSize) : 0;
    if (missing > 0) {
        SetNoSpace(rel.assetName, missing);
        return false;
    }

    FILE *file = fopen(tmpPath, "wb");
    if (!file) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.no_temp"));
        return false;
    }
    char *fileBuf = (char *)malloc(DOWNLOAD_FILE_BUFFER_BYTES);
    if (fileBuf && setvbuf(file, fileBuf, _IOFBF, DOWNLOAD_FILE_BUFFER_BYTES) != 0) {
        free(fileBuf);
        fileBuf = NULL;
    }

    char dlMsg[160];
    snprintf(dlMsg, sizeof(dlMsg), PortLocGet("upd.status.downloading_fmt"), rel.assetName);
    SetProgress(0, rel.assetSize);
    SetState(PORT_UPDATE_DOWNLOADING, dlMsg);

    FileSink fileSink;
    fileSink.file = file;
    PortUpdateSha256Init(&fileSink.sha);
    fileSink.written = 0;
    fileSink.expectedTotal = rel.assetSize;
    fileSink.ioError = false;
    fileSink.missingSpace = 0;

    char error[128];
    error[0] = '\0';
    int statusCode = 0;
    bool dlOk = FetchHttps(rel.assetUrl, "application/octet-stream",
                           WriteFileChunk, &fileSink, &fileSink, &statusCode, error, sizeof(error));
    int closeErr = fclose(file);
    free(fileBuf);
    if (!dlOk || closeErr != 0 || fileSink.ioError || fileSink.missingSpace > 0) {
        unlink(tmpPath);
        if (fileSink.missingSpace > 0) {
            SetNoSpace(rel.assetName, fileSink.missingSpace);
        } else if (CheckCancelled(NULL)) {
            SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.dl_cancelled"));
        } else {
            const char *msg = error[0] ? error : PortLocGet("upd.status.dl_write_failed");
            PortDiagEvent("updater download failed", msg);
            SetState(PORT_UPDATE_ERROR, msg);
        }
        return false;
    }

    SetState(PORT_UPDATE_VERIFYING, PortLocGet("upd.status.verifying"));
    uint8_t digest[32];
    char actualHex[65];
    PortUpdateSha256Final(&fileSink.sha, digest);
    PortUpdateSha256Hex(digest, actualHex);
    if (strcasecmp(actualHex, expectedHex) != 0) {
        unlink(tmpPath);
        PortDiagEvent("updater sha256 mismatch", actualHex);
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.sha_failed"));
        return false;
    }
    if (CheckCancelled(NULL)) {
        unlink(tmpPath);
        SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.dl_cancelled"));
        return false;
    }
    *bytes = fileSink.written;
    return true;
}

void RunInstall()
{
    LockState();
    PortUpdateReleaseInfo rel = currentRelease;
    const bool downgradeSwitch = currentReleaseIsDowngrade;
    UnlockState();

    if (!rel.assetUrl[0]) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.no_selected"));
        return;
    }
    if (!rel.checksumUrl[0]) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.no_sha_asset"));
        return;
    }
    if (!PortUpdateNetWifiReady()) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.no_wifi"));
        return;
    }

    // Fetch expected SHA-256 checksum before downloading payload
    SetState(PORT_UPDATE_DOWNLOADING, PortLocGet("upd.status.fetching_sha"));
    MemorySink sumSink;
    sumSink.buffer = (char *)malloc(MAX_CHECKSUM_BYTES);
    sumSink.size = 0;
    sumSink.limit = MAX_CHECKSUM_BYTES;
    sumSink.overflow = false;
    if (!sumSink.buffer) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.oom"));
        return;
    }
    sumSink.buffer[0] = '\0';

    char error[128];
    error[0] = '\0';
    int statusCode = 0;
    bool sumOk = FetchHttps(rel.checksumUrl, "application/octet-stream",
                            WriteMemoryChunk, &sumSink, NULL, &statusCode, error, sizeof(error));
    char expectedHex[65];
    const bool sumOverflow = sumSink.overflow;
    bool foundHash = sumOk && PortUpdateFindSha256(sumSink.buffer, rel.assetName, expectedHex);
    free(sumSink.buffer);
    if (!sumOk) {
        const bool cancelled = CheckCancelled(NULL) != 0;
        if (!cancelled)
            PortDiagEvent("updater checksum failed", sumOverflow ? "checksum too large" : error);
        SetState(cancelled ? PORT_UPDATE_AVAILABLE : PORT_UPDATE_ERROR,
                 cancelled ? PortLocGet("upd.status.dl_cancelled")
                           : (sumOverflow ? PortLocGet("upd.status.invalid_meta") : error));
        return;
    }
    if (!foundHash) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.hash_missing"));
        return;
    }

    char finalPath[288];
    char tmpPath[304];
    mkdir(STAGED_CIA_DIR, 0755);
    snprintf(finalPath, sizeof(finalPath), "%s/gtasa-3ds-%s.cia", STAGED_CIA_DIR, rel.version);
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", finalPath);

    uint32_t packageBytes = 0;
    const bool staged = StagedPackageMatches(finalPath, expectedHex, &packageBytes);
    if (CheckCancelled(NULL)) {
        SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.dl_cancelled"));
        return;
    }
    if (staged)
        PortDiagEvent("updater uses saved cia", finalPath);
    else if (!DownloadPackage(rel, expectedHex, tmpPath, &packageBytes))
        return;

    if (!staged && !PortPersistReplace(tmpPath, finalPath, true)) {
        unlink(tmpPath);
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.stage_failed"));
        return;
    }
    // Lower-version track switches stay staged on SD for manual installation via FBI.
    if (downgradeSwitch) {
        PortDiagEvent("updater staged downgrade cia", finalPath);
        LockState();
        currentStatus.state = PORT_UPDATE_STAGED_CIA;
        currentStatus.installResult = 0;
        currentStatus.isDowngrade = true;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail),
                 PortLocGet("upd.status.switch_staged_fmt"), rel.version);
        snprintf(currentStatus.nextStep, sizeof(currentStatus.nextStep),
                 PortLocGet("upd.status.fbi_downgrade_fmt"), rel.version);
        UnlockState();
        return;
    }
    SetProgress(0, packageBytes);
    error[0] = '\0';
    uint32_t result = 0;

    PortUpdateBannerInstallFn hook = __atomic_load_n(&bannerInstallHook, __ATOMIC_ACQUIRE);
#ifdef __3DS__
    if (!hook)
        hook = PortBannerDefaultUpdaterHook;
#endif
    bool deferredBanner = false;
    if (hook) {
        LockState();
        recordedBannerPreset = -1;
        recordedBannerDeferred = false;
        const bool cancelledBeforeHook = __atomic_load_n(&cancelFlag, __ATOMIC_RELAXED) != 0;
        if (!cancelledBeforeHook)
            __atomic_store_n(&bannerBuildActive, 1, __ATOMIC_RELEASE);
        UnlockState();
        if (cancelledBeforeHook) {
            SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.install_cancelled"));
            return;
        }
        PortUpdateBannerResult bannerRes =
            hook(finalPath, rel.version, OnBannerInstallStage, OnCiaInstallProgress, CheckCancelled, NULL,
                 &result, error, sizeof(error));
        __atomic_store_n(&bannerBuildActive, 0, __ATOMIC_RELEASE);
        if (bannerRes == PORT_UPDATE_BANNER_INSTALLED) {
            unlink(finalPath);
            PortDiagEvent("updater installed patched cia", rel.tag);
            LockState();
            if (recordedBannerPreset >= 0) {
                pendingBannerPreset = recordedBannerPreset;
                recordedBannerPreset = -1;
            }
            recordedBannerDeferred = false;
            const bool cancelledLate = CheckInstallCancelled(NULL) != 0;
            readyRestartAtMs = cancelledLate ? 0 : osGetTime();
            currentStatus.state = PORT_UPDATE_READY_RESTART;
            currentStatus.nextStep[0] = '\0';
            currentStatus.installResult = 0;
            currentStatus.isDowngrade = false;
            snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                     cancelledLate ? PortLocGet("upd.status.installed_restart")
                                   : PortLocGet("upd.status.installed_restarting"));
            UnlockState();
            return;
        }
        LockState();
        recordedBannerPreset = -1;
        deferredBanner = (bannerRes == PORT_UPDATE_BANNER_PASSTHROUGH && recordedBannerDeferred);
        recordedBannerDeferred = false;
        UnlockState();
        if (bannerRes == PORT_UPDATE_BANNER_CANCELLED) {
            SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.install_cancelled"));
            return;
        }
        if (bannerRes == PORT_UPDATE_BANNER_FAILED) {
            const char *reason = error[0] ? error : PortLocGet("upd.status.banner_failed");
            const bool lowerVersion = result == INSTALL_RESULT_LOWER_VERSION;
            if (lowerVersion)
                reason = PortLocGet("upd.err.higher_ver");
            else if (result != 0 && MissingSdSpace(packageBytes) > 0)
                reason = PortLocGet("upd.err.sd_full");
            PortDiagEvent("updater patched cia install failed", reason);
            if (lowerVersion)
                unlink(finalPath);
            else
                PortDiagEvent("updater cia staged", finalPath);
            LockState();
            SetInstallFailed(reason, result, rel.version);
            if (lowerVersion) {
                currentStatus.state = PORT_UPDATE_ERROR;
                snprintf(currentStatus.nextStep, sizeof(currentStatus.nextStep),
                         PortLocGet("upd.next.lower_version"), rel.version);
            }
            UnlockState();
            return;
        }
    }

    LockState();
    const bool cancelledBeforeInstall = __atomic_load_n(&cancelFlag, __ATOMIC_RELAXED) != 0;
    if (!cancelledBeforeInstall) {
        currentStatus.state = PORT_UPDATE_INSTALLING;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.installing"));
    }
    UnlockState();
    if (cancelledBeforeInstall) {
        SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.install_cancelled"));
        return;
    }
    if (PortUpdateNetInstallCia(finalPath, OnCiaInstallProgress, CheckInstallCancelled, NULL, &result, error,
                                sizeof(error)) == 0) {
        unlink(finalPath);
#ifdef __3DS__
        if (deferredBanner) {
            PortBannerState pending;
            memset(&pending, 0, sizeof(pending));
            pending.prompted = false;
            pending.declined = false;
            pending.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
            pending.appliedPreset = PORT_BANNER_PRESET_DEFAULT;
            PortBannerSaveState(PortGameUserDirectory(), pending);
        }
#else
        (void)deferredBanner;
#endif
        PortDiagEvent("updater installed cia", rel.tag);
        LockState();
        const bool cancelledLate = CheckInstallCancelled(NULL) != 0;
        readyRestartAtMs = cancelledLate ? 0 : osGetTime();
        currentStatus.state = PORT_UPDATE_READY_RESTART;
        currentStatus.nextStep[0] = '\0';
        currentStatus.installResult = 0;
        currentStatus.isDowngrade = false;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s",
                 cancelledLate ? PortLocGet("upd.status.installed_restart")
                               : PortLocGet("upd.status.installed_restarting"));
        UnlockState();
        return;
    }
    if (result == 0 && strcmp(error, "CANCELLED") == 0) {
        SetState(PORT_UPDATE_AVAILABLE, PortLocGet("upd.status.install_cancelled"));
        return;
    }
    const char *reason = error[0] ? error : PortLocGet("upd.err.unknown");
    const bool lowerVersion = result == INSTALL_RESULT_LOWER_VERSION;
    if (lowerVersion)
        reason = PortLocGet("upd.err.higher_ver");
    else if (result != 0 && MissingSdSpace(packageBytes) > 0)
        reason = PortLocGet("upd.err.sd_full");
    PortDiagEvent("updater cia install failed", reason);
    if (lowerVersion)
        unlink(finalPath);
    else
        PortDiagEvent("updater cia staged", finalPath);
    LockState();
    SetInstallFailed(reason, result, rel.version);
    if (lowerVersion) {
        currentStatus.state = PORT_UPDATE_ERROR;
        snprintf(currentStatus.nextStep, sizeof(currentStatus.nextStep),
                 PortLocGet("upd.next.lower_version"), rel.version);
    }
    UnlockState();
}

void WorkerEntry(void *)
{
    // Wait until the creator captures workerHandle and applies install APT locks.
    LightLock_Lock(&workerGate);
    LightLock_Unlock(&workerGate);
    LockState();
    const WorkerAction action = activeAction;
    const PortUpdateChannel channel = workerChannel;
    const uint32_t checkGen = workerCheckGen;
    UnlockState();
    if (action == ACTION_CHECK_BG)
        RunCheck(true, channel, checkGen);
    else if (action == ACTION_CHECK_MANUAL)
        RunCheck(false, channel, checkGen);
    else if (action == ACTION_INSTALL)
        RunInstall();
    PortMemoryWorkerStackLeave(&workerWatermark);
    __atomic_store_n(&workerDone, 1, __ATOMIC_RELEASE);
}

bool StartWorker(WorkerAction action)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    // Releases carry the standard title, so installing one would replace that title.
    if (action != ACTION_NONE) {
        SetState(PORT_UPDATE_IDLE, "Updates are off in this build");
        return false;
    }
#endif
    ReapWorkerIfDone(false);
    if (__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE))
        return false;
    if (!PortMemoryWorkerStackAlloc(UPDATER_STACK_SIZE)) {
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.worker_stack"));
        return false;
    }
    workerStackReserved = true;
    LockState();
    activeAction = action;
    workerChannel = currentStatus.channel;
    workerCheckGen = checkGeneration;
    pendingManualCheck = false;
    readyRestartAtMs = 0;
    UnlockState();
    __atomic_store_n(&cancelFlag, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&userCancelFlag, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&cancelFromSuspend, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&bannerBuildActive, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&workerDone, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&workerRunning, 1, __ATOMIC_RELEASE);

    LightLock_Lock(&workerGate);
    PortMemoryWorkerStackPrepare(&workerWatermark, UPDATER_STACK_SIZE);
    workerThread = threadCreate(WorkerEntry, NULL, UPDATER_STACK_SIZE, 0x32, 0, false);
    if (workerThread) {
        workerHandle = threadGetHandle(workerThread);
        if (action == ACTION_INSTALL && !installAptLocked) {
            aptSetHomeAllowed(false);
            aptSetSleepAllowed(false);
            installAptLocked = true;
        }
    }
    LightLock_Unlock(&workerGate);
    if (!workerThread) {
        PortMemoryWorkerStackCancel(&workerWatermark);
        PortMemoryWorkerStackFree(UPDATER_STACK_SIZE);
        workerStackReserved = false;
        __atomic_store_n(&workerRunning, 0, __ATOMIC_RELEASE);
        SetState(PORT_UPDATE_ERROR, PortLocGet("upd.status.worker_start"));
        return false;
    }
    return true;
}

#ifdef GTASA_3DS_TEST_HARNESS
void LoadTestMock()
{
    char text[160];
    if (PortReadTestUpdateMock(text, sizeof(text)) <= 0)
        return;

    char mode[32];
    char ver[32];
    char arg3[32];
    char arg4[32];
    mode[0] = ver[0] = arg3[0] = arg4[0] = '\0';
    int count = sscanf(text, "%31s %31s %31s %31s", mode, ver, arg3, arg4);
    if (count < 1)
        return;

    mockActive = true;
    bool mockBranded = false;
    const char *args[3] = { ver, arg3, arg4 };
    for (int i = 0; i < count - 1 && i < 3; i++) {
        if (strcasecmp(args[i], "open") == 0)
            autoOpenPending = true;
        else if (strcasecmp(args[i], "branded") == 0)
            mockBranded = true;
    }

    LockState();
    currentStatus.customBranding = (GTASA_3DS_CUSTOM_BRANDING != 0) || mockBranded;
    const char *pkg = "gtasa-3ds-link.cia";
    const bool mockStaged = strcasecmp(mode, "staged") == 0;
    if (mockStaged || strcasecmp(mode, "available") == 0) {
        const char *v = (count >= 2 && strcasecmp(ver, "open") != 0 && strcasecmp(ver, "branded") != 0) ? ver : "0.2.0";
        currentStatus.state = PORT_UPDATE_AVAILABLE;
        snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", v);
        snprintf(currentStatus.releaseTag, sizeof(currentStatus.releaseTag), "v%s", v);
        snprintf(currentStatus.assetName, sizeof(currentStatus.assetName), "%s", pkg);
        currentStatus.bytesDone = 0;
        currentStatus.bytesTotal = 6186598;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), PortLocGet("upd.status.ready_fmt"), v);
        snprintf(currentStatus.releaseNotes, sizeof(currentStatus.releaseNotes),
                 "- Master Shadows toggle in Advanced Effects.\n"
                 "- Skip initial title banner after update restart.\n"
                 "- Granular Circle Pad and C-Stick tuning.");
        if (mockStaged)
            SetInstallFailed("installer does not answer", 0xD8A08004u, v);
    } else if (strcasecmp(mode, "downloading") == 0) {
        const char *v = (count >= 2 && strcasecmp(ver, "open") != 0 && strcasecmp(ver, "branded") != 0) ? ver : "0.2.0";
        unsigned pct = (count >= 3 && strcasecmp(arg3, "open") != 0 && strcasecmp(arg3, "branded") != 0)
                           ? (unsigned)strtoul(arg3, NULL, 10)
                           : 64u;
        if (pct > 100)
            pct = 100;
        currentStatus.state = PORT_UPDATE_DOWNLOADING;
        snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", v);
        snprintf(currentStatus.releaseTag, sizeof(currentStatus.releaseTag), "v%s", v);
        snprintf(currentStatus.assetName, sizeof(currentStatus.assetName), "%s", pkg);
        currentStatus.bytesTotal = 6186598;
        currentStatus.bytesDone = (uint32_t)((uint64_t)currentStatus.bytesTotal * pct / 100u);
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), PortLocGet("upd.status.downloading_fmt"), pkg);
    } else if (strcasecmp(mode, "ready") == 0) {
        const char *v = (count >= 2 && strcasecmp(ver, "open") != 0 && strcasecmp(ver, "branded") != 0) ? ver : "0.2.0";
        currentStatus.state = PORT_UPDATE_READY_RESTART;
        snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", v);
        snprintf(currentStatus.releaseTag, sizeof(currentStatus.releaseTag), "v%s", v);
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.installed_now"));
    } else if (strcasecmp(mode, "uptodate") == 0) {
        currentStatus.state = PORT_UPDATE_UP_TO_DATE;
        snprintf(currentStatus.latestVersion, sizeof(currentStatus.latestVersion), "%s", GTASA_3DS_VERSION);
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.up_to_date"));
    } else if (strcasecmp(mode, "error") == 0) {
        currentStatus.state = PORT_UPDATE_ERROR;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.no_wifi"));
    }
    UnlockState();
    PortDiagEvent("test switch", "update mock");
}
#endif

}  // namespace

extern "C" void PortUpdateSetBannerInstallHook(PortUpdateBannerInstallFn hook)
{
    __atomic_store_n(&bannerInstallHook, hook, __ATOMIC_RELEASE);
}

extern "C" void PortUpdateRecordAppliedBannerPreset(int preset)
{
    if (!stateInitialized)
        return;
    LockState();
    recordedBannerPreset = preset;
    UnlockState();
}

extern "C" void PortUpdateRecordDeferredBanner()
{
    if (!stateInitialized)
        return;
    LockState();
    recordedBannerDeferred = true;
    UnlockState();
}

extern "C" void PortUpdateInit(int argc, char **argv, bool installedCia)
{
    (void)argc;
    (void)argv;
    if (!stateInitialized) {
        LightLock_Init(&stateLock);
        LightLock_Init(&workerGate);
        stateInitialized = true;
    }
    LockState();
    memset(&currentStatus, 0, sizeof(currentStatus));
    memset(&currentRelease, 0, sizeof(currentRelease));
    currentReleaseIsDowngrade = false;
    currentStatus.state = PORT_UPDATE_IDLE;
    currentStatus.channel = PortUpdateDefaultChannel();
    currentStatus.isCia = installedCia;
    currentStatus.customBranding = (GTASA_3DS_CUSTOM_BRANDING != 0);
    snprintf(currentStatus.currentVersion, sizeof(currentStatus.currentVersion), "%s", GTASA_3DS_VERSION);
    UnlockState();

    LockState();
    backgroundCheckStarted = false;
    checkGeneration = 0;
    workerChannel = currentStatus.channel;
    workerCheckGen = 0;
    pendingManualCheck = false;
    recordedBannerPreset = -1;
    pendingBannerPreset = -1;
    recordedBannerDeferred = false;
    readyRestartAtMs = 0;
    UnlockState();
    restartPending = false;
    restartWroteOneShot = false;
    restartWroteSkipMarker = false;
    restartSkipUserDir[0] = '\0';
    skipInitialBanner = PortUpdateConsumeRestartSkipMarker(PortGameUserDirectory());
    if (skipInitialBanner)
        PortDiagEvent("updater", "skip initial banner");
#ifdef GTASA_3DS_TEST_HARNESS
    mockActive = false;
    autoOpenPending = false;
    LoadTestMock();
#endif
}

extern "C" PortUpdateChannel PortUpdateDefaultChannel()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return PORT_UPDATE_CHANNEL_STABLE;
#else
    return PortUpdateVersionIsPrerelease(GTASA_3DS_VERSION) ? PORT_UPDATE_CHANNEL_UNSTABLE : PORT_UPDATE_CHANNEL_STABLE;
#endif
}

extern "C" PortUpdateChannel PortUpdateGetChannel()
{
    if (!stateInitialized)
        return PortUpdateDefaultChannel();
    LockState();
    const PortUpdateChannel channel = currentStatus.channel;
    UnlockState();
    return channel;
}

extern "C" void PortUpdateSetChannel(PortUpdateChannel channel)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)channel;
    return;
#endif
    if (!stateInitialized)
        return;
#ifdef GTASA_3DS_TEST_HARNESS
    if (mockActive)
        return;
#endif
    ReapWorkerIfDone(false);
    const PortUpdateChannel clean = ClampChannel(channel);
    bool cancelCheck = false;
    LockState();
    const PortUpdateState state = currentStatus.state;
    const bool running = __atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE) != 0;
    const bool locked = state == PORT_UPDATE_DOWNLOADING || state == PORT_UPDATE_VERIFYING ||
                        state == PORT_UPDATE_INSTALLING || state == PORT_UPDATE_READY_RESTART ||
                        __atomic_load_n(&bannerBuildActive, __ATOMIC_ACQUIRE) != 0 ||
                        (running && activeAction == ACTION_INSTALL);
    if (locked || currentStatus.channel == clean) {
        UnlockState();
        return;
    }
    cancelCheck = state == PORT_UPDATE_CHECKING || running;
    checkGeneration++;
    pendingManualCheck = false;
    currentStatus.channel = clean;
    currentStatus.state = PORT_UPDATE_IDLE;
    currentStatus.detail[0] = '\0';
    ClearReleaseMetadataLocked();
    if (cancelCheck) {
        __atomic_store_n(&userCancelFlag, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&cancelFlag, 1, __ATOMIC_RELEASE);
    }
    UnlockState();
    if (cancelCheck)
        CancelWorker(false);
}

extern "C" void PortUpdateStartBackgroundCheck()
{
    if (!stateInitialized)
        return;
#ifdef GTASA_3DS_TEST_HARNESS
    if (mockActive)
        return;
#endif
    ReapWorkerIfDone();
    if (__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE))
        return;
    LockState();
    const bool alreadyStarted = backgroundCheckStarted;
    if (!alreadyStarted)
        backgroundCheckStarted = true;
    UnlockState();
    if (alreadyStarted)
        return;
    StartWorker(ACTION_CHECK_BG);
}

extern "C" void PortUpdateCheckNow()
{
    if (!stateInitialized)
        return;
#ifdef GTASA_3DS_TEST_HARNESS
    if (mockActive)
        return;
#endif
    ReapWorkerIfDone(false);
    bool deferBehindCheck = false;
    LockState();
    backgroundCheckStarted = true;
    const bool running = __atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE) != 0;
    if (running && activeAction != ACTION_INSTALL) {
        pendingManualCheck = true;
        checkGeneration++;
        currentStatus.state = PORT_UPDATE_CHECKING;
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.contacting"));
        __atomic_store_n(&userCancelFlag, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&cancelFlag, 1, __ATOMIC_RELEASE);
        deferBehindCheck = true;
    }
    UnlockState();
    if (deferBehindCheck) {
        CancelWorker(false);
        bool startNow = false;
        LockState();
        if (!__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE) && pendingManualCheck) {
            pendingManualCheck = false;
            startNow = true;
        }
        UnlockState();
        if (startNow)
            StartWorker(ACTION_CHECK_MANUAL);
        return;
    }
    StartWorker(ACTION_CHECK_MANUAL);
}

extern "C" void PortUpdateStartInstall()
{
    if (!stateInitialized)
        return;
#ifdef GTASA_3DS_TEST_HARNESS
    if (mockActive)
        return;
#endif
    StartWorker(ACTION_INSTALL);
}

extern "C" void PortUpdateCancel()
{
    if (!stateInitialized)
        return;
    LockState();
    pendingManualCheck = false;
    __atomic_store_n(&userCancelFlag, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&cancelFlag, 1, __ATOMIC_RELEASE);
    readyRestartAtMs = 0;
    if (currentStatus.state == PORT_UPDATE_READY_RESTART)
        snprintf(currentStatus.detail, sizeof(currentStatus.detail), "%s", PortLocGet("upd.status.installed_restart"));
    UnlockState();
    ReapWorkerIfDone(false);
}

// Reap finished updater workers so APT locks and worker threads release outside the screen.
extern "C" void PortUpdatePoll()
{
    if (!stateInitialized)
        return;
    ReapWorkerIfDone();
    FlushPendingBannerPreset();
}

extern "C" void PortUpdateShutdown()
{
    if (!stateInitialized)
        return;
    LockState();
    pendingManualCheck = false;
    UnlockState();
    CancelWorker(true);
    if (!__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE))
        ReleaseInstallAptLock();
    FlushPendingBannerPreset();
}

// Cancel active updater work; wait for an in-flight package install to finish.
void PortUpdateSuspend()
{
    if (!stateInitialized)
        return;
    LockState();
    pendingManualCheck = false;
    UnlockState();
    if (!workerThread && !__atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE)) {
#ifdef __3DS__
        FlushPendingBannerPreset();
#endif
        return;
    }
    LockState();
    if (__atomic_load_n(&userCancelFlag, __ATOMIC_ACQUIRE) == 0)
        __atomic_store_n(&cancelFromSuspend, 1, __ATOMIC_RELEASE);
    UnlockState();
    CancelWorker(true);
#ifdef __3DS__
    FlushPendingBannerPreset();
#endif
}

extern "C" void PortUpdateGetStatus(PortUpdateStatus *out)
{
    if (!out)
        return;
    if (!stateInitialized) {
        memset(out, 0, sizeof(*out));
        out->isCia = false;
        out->customBranding = (GTASA_3DS_CUSTOM_BRANDING != 0);
        return;
    }
    ReapWorkerIfDone();
    LockState();
    *out = currentStatus;
    UnlockState();
}

extern "C" const char *PortUpdateCurrentVersion()
{
    return GTASA_3DS_VERSION;
}

extern "C" bool PortUpdateHasAvailable()
{
    if (!stateInitialized)
        return false;
    ReapWorkerIfDone();
    LockState();
    bool avail = PortUpdateShowsMainMenuEntry(currentStatus.state);
    UnlockState();
    return avail;
}

extern "C" bool PortUpdateConsumeAutoOpen()
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (!autoOpenPending)
        return false;
    autoOpenPending = false;
    return true;
#else
    return false;
#endif
}

extern "C" bool PortUpdateAutoRestartReady()
{
    if (!stateInitialized || restartPending)
        return false;
#ifdef GTASA_3DS_TEST_HARNESS
    if (mockActive)
        return false;
#endif
    ReapWorkerIfDone();
    FlushPendingBannerPreset();
    LockState();
    const bool ready = currentStatus.state == PORT_UPDATE_READY_RESTART &&
                       PortUpdateAutoRestartElapsed(readyRestartAtMs, osGetTime(), AUTO_RESTART_DELAY_MS);
    UnlockState();
    return ready;
}

static bool CanRelaunchSelf(uint64_t expectedTitleId)
{
#ifdef __3DS__
    if (envIsHomebrew())
        return false;
    u64 ownTitleId = 0;
    Result res = APT_GetProgramID(&ownTitleId);
    if (R_FAILED(res) || ownTitleId == 0)
        return false;
    if (expectedTitleId != 0 && ownTitleId != expectedTitleId)
        return false;
    APT_AppletPos outPos = APTPOS_NONE;
    NS_APPID reqAppId = APPID_NONE;
    NS_APPID menuAppId = APPID_NONE;
    NS_APPID activeAppId = APPID_NONE;
    res = APT_GetAppletManInfo(APTPOS_NONE, &outPos, &reqAppId, &menuAppId, &activeAppId);
    if (R_FAILED(res) || menuAppId == APPID_NONE)
        return false;
    bool registered = false;
    res = APT_IsRegistered(menuAppId, &registered);
    return R_SUCCEEDED(res) && registered;
#else
    (void)expectedTitleId;
    return false;
#endif
}

extern "C" void PortUpdateRequestRestart()
{
    FlushPendingBannerPreset();
    restartPending = true;
    restartWroteOneShot = false;
    restartWroteSkipMarker = false;
    restartSkipUserDir[0] = '\0';
    if (!CanRelaunchSelf(0)) {
        PortDiagEvent("relaunch", "preflight unavailable");
        return;
    }
    // Pin the current edition explicitly instead of trusting any stale OneShot entry.
    if (PortDataBothAvailable() &&
        PortDataWriteOneShotChoice(PortDataIsPs2() ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC)) {
        restartWroteOneShot = true;
    }
    const char *userDir = PortGameUserDirectory();
    if (userDir && userDir[0] && PortUpdateWriteRestartSkipMarker(userDir)) {
        restartWroteSkipMarker = true;
        snprintf(restartSkipUserDir, sizeof(restartSkipUserDir), "%s", userDir);
    }
}

bool PortUpdateRequestEditionSwitch(bool targetPs2)
{
    if (!PortDataBothAvailable())
        return false;
    if (stateInitialized)
        ReapWorkerIfDone(false);
    bool isCia = false;
    bool busy = false;
    if (stateInitialized) {
        LockState();
        isCia = currentStatus.isCia;
        const PortUpdateState state = currentStatus.state;
        const bool running = __atomic_load_n(&workerRunning, __ATOMIC_ACQUIRE) != 0;
        busy = running || state == PORT_UPDATE_DOWNLOADING || state == PORT_UPDATE_VERIFYING ||
               state == PORT_UPDATE_INSTALLING || state == PORT_UPDATE_READY_RESTART;
        UnlockState();
    }
    if (!isCia || busy || !CanRelaunchSelf(0))
        return false;
    const PortDataRootChoice targetChoice = targetPs2 ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC;
    if (!PortDataWriteOneShotChoice(targetChoice))
        return false;
    FlushPendingBannerPreset();
    restartPending = true;
    restartWroteOneShot = true;
    restartWroteSkipMarker = false;
    restartSkipUserDir[0] = '\0';
    const char *markerUserDir = targetPs2 ? GTASA_3DS_PS2_USER_PATH : GTASA_3DS_USER_PATH;
    if (PortUpdateWriteRestartSkipMarker(markerUserDir)) {
        restartWroteSkipMarker = true;
        snprintf(restartSkipUserDir, sizeof(restartSkipUserDir), "%s", markerUserDir);
    }
    return true;
}

extern "C" void PortUpdateMarkRestartSkip()
{
    PortUpdateWriteRestartSkipMarker(PortGameUserDirectory());
}

extern "C" bool PortUpdateRestartPending()
{
    return restartPending;
}

extern "C" bool PortUpdateSkipInitialBanner()
{
    return skipInitialBanner;
}

extern "C" void PortUpdateFinishRestart(uint64_t titleId)
{
    if (!restartPending)
        return;
    if (PortUpdateNetRelaunchCia(titleId) != 0) {
        if (restartWroteSkipMarker && restartSkipUserDir[0])
            PortUpdateConsumeRestartSkipMarker(restartSkipUserDir);
        if (restartWroteOneShot)
            PortDataWriteOneShotChoice(PORT_DATA_CHOICE_NONE);
        restartWroteSkipMarker = false;
        restartSkipUserDir[0] = '\0';
        restartWroteOneShot = false;
        PortDiagEvent("relaunch", "unavailable");
    }
}
