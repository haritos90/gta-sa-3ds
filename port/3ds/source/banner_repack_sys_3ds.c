/* 3DS system bridge for PxiFS0 raw NCCH reads, certs.db DIFF reads, and AM installs. */
#include "banner_repack_3ds.h"

#ifdef __3DS__

#include <3ds.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef fopen
#undef fopen
#endif

/* Fail compilation if libctru short-enum ABI flag is missing from this translation unit. */
_Static_assert(__ARM_SIZEOF_MINIMAL_ENUM == 1, "banner_repack_sys_3ds.c requires -fshort-enums");

#define LUMA_SYSINFO_TYPE 0x10000u
#define LUMA_SVC_STEAL_CLIENT_SESSION 0u
#define PXI_ARCHIVE_TITLE_CONTENTS ((FS_ArchiveID)0x2345678Au)
#define PXI_RAW_CONTENT_TYPE 2u
#define PXI_MAIN_CONTENT_INDEX 0u

/* Luma3DS custom svcControlService (svc 0xB0); callers must verify PortBannerSysHasLumaPxi first. */
__asm__(
    ".pushsection .text.gtasa_svc_control_service, \"ax\", %progbits\n\t"
    ".align 2\n\t"
    ".arm\n\t"
    ".hidden gtasa_svc_control_service\n\t"
    ".global gtasa_svc_control_service\n\t"
    ".type gtasa_svc_control_service, %function\n\t"
    "gtasa_svc_control_service:\n\t"
    "svc 0xB0\n\t"
    "bx lr\n\t"
    ".size gtasa_svc_control_service, .-gtasa_svc_control_service\n\t"
    ".popsection\n\t"
);

extern Result gtasa_svc_control_service(u32 op, Handle *out, const char *name);

typedef struct {
    Handle fileHandle;
    Result lastResult;
} FsHandleReadCtx;

typedef struct {
    Handle pxiSession;
    FSPXI_File pxiFile;
    Result lastResult;
} PxiFileReadCtx;

typedef struct {
    FILE *file;
    uint64_t pos;
    bool posValid;
} StdioReadCtx;

#define AM_WRITE_CHUNK_BYTES 65536u
#define AM_WRITE_CHUNK_FALLBACK_BYTES 16384u

typedef struct {
    u64 pendingTitleId;
    bool havePendingTitleId;
    bool amInitialized;
    bool installStarted;
    Handle ciaHandle;
    u64 writeOffset;
    uint8_t *writeBuf;
    size_t writeCap;
    size_t writeUsed;
    Result lastResult;
    PortBannerStatus failStatus;
} AmInstallWriteCtx;

static void EnsureExternalTitleDbReady(void)
{
    bool dbReady = false;
    if (R_FAILED(AM_QueryAvailableExternalTitleDatabase(&dbReady)) || !dbReady)
        AM_InitializeExternalTitleDatabase(false);
}

static bool FsHandleReadAt(void *rawCtx, uint64_t offset, void *dst, size_t len)
{
    FsHandleReadCtx *ctx = (FsHandleReadCtx *)rawCtx;
    uint8_t *out = (uint8_t *)dst;
    size_t done = 0;
    while (done < len) {
        u32 bytesRead = 0;
        u32 chunk = (u32)(len - done);
        Result res = FSFILE_Read(ctx->fileHandle, &bytesRead, offset + (uint64_t)done, out + done, chunk);
        if (R_FAILED(res) || bytesRead == 0) {
            ctx->lastResult = R_FAILED(res) ? res : (Result)-1;
            return false;
        }
        done += (size_t)bytesRead;
    }
    return true;
}

static bool PxiFileReadAt(void *rawCtx, uint64_t offset, void *dst, size_t len)
{
    PxiFileReadCtx *ctx = (PxiFileReadCtx *)rawCtx;
    uint8_t *out = (uint8_t *)dst;
    size_t done = 0;
    while (done < len) {
        u32 bytesRead = 0;
        u32 chunk = (u32)(len - done);
        Result res = FSPXI_ReadFile(ctx->pxiSession, ctx->pxiFile, &bytesRead,
                                    offset + (uint64_t)done, out + done, chunk);
        if (R_FAILED(res) || bytesRead == 0) {
            ctx->lastResult = R_FAILED(res) ? res : (Result)-1;
            return false;
        }
        done += (size_t)bytesRead;
    }
    return true;
}

static bool StdioReadAt(void *rawCtx, uint64_t offset, void *dst, size_t len)
{
    StdioReadCtx *ctx = (StdioReadCtx *)rawCtx;
    if (offset > (uint64_t)LONG_MAX)
        return false;
    if (!ctx->posValid || ctx->pos != offset) {
        if (fseek(ctx->file, (long)offset, SEEK_SET) != 0) {
            ctx->posValid = false;
            return false;
        }
        ctx->pos = offset;
        ctx->posValid = true;
    }
    size_t got = fread(dst, 1u, len, ctx->file);
    if (got != len) {
        ctx->posValid = false;
        return false;
    }
    ctx->pos += (uint64_t)got;
    return true;
}

/* Open AM install lazily on the first write so validation or Pass 1 errors never touch AM. */
static bool AmInstallEnsureStarted(AmInstallWriteCtx *ctx)
{
    if (ctx->installStarted)
        return true;

    Result initRes = amInit();
    if (R_FAILED(initRes)) {
        ctx->lastResult = initRes;
        ctx->failStatus = PORT_BANNER_ERR_AM_START;
        return false;
    }
    ctx->amInitialized = true;
    EnsureExternalTitleDbReady();

    if (ctx->havePendingTitleId)
        AM_DeletePendingTitle(MEDIATYPE_SD, ctx->pendingTitleId);

    Handle handle = 0;
    Result startRes = AM_StartCiaInstall(MEDIATYPE_SD, &handle);
    if (R_FAILED(startRes)) {
        ctx->lastResult = startRes;
        ctx->failStatus = PORT_BANNER_ERR_AM_START;
        return false;
    }
    uint8_t *buf = (uint8_t *)malloc(AM_WRITE_CHUNK_BYTES);
    size_t cap = AM_WRITE_CHUNK_BYTES;
    if (!buf) {
        buf = (uint8_t *)malloc(AM_WRITE_CHUNK_FALLBACK_BYTES);
        cap = AM_WRITE_CHUNK_FALLBACK_BYTES;
    }
    if (!buf) {
        AM_CancelCIAInstall(handle);
        if (ctx->havePendingTitleId)
            AM_DeletePendingTitle(MEDIATYPE_SD, ctx->pendingTitleId);
        ctx->failStatus = PORT_BANNER_ERR_OUT_OF_MEMORY;
        return false;
    }
    ctx->ciaHandle = handle;
    ctx->installStarted = true;
    ctx->writeOffset = 0u;
    ctx->writeBuf = buf;
    ctx->writeCap = cap;
    ctx->writeUsed = 0u;
    return true;
}

static bool AmInstallFlush(AmInstallWriteCtx *ctx)
{
    size_t done = 0;
    while (done < ctx->writeUsed) {
        u32 written = 0;
        u32 chunk = (u32)(ctx->writeUsed - done);
        Result res = FSFILE_Write(ctx->ciaHandle, &written, ctx->writeOffset,
                                  ctx->writeBuf + done, chunk, 0u);
        if (R_FAILED(res) || written == 0) {
            ctx->lastResult = R_FAILED(res) ? res : (Result)-1;
            ctx->failStatus = PORT_BANNER_ERR_IO_WRITE;
            return false;
        }
        ctx->writeOffset += (u64)written;
        done += (size_t)written;
    }
    ctx->writeUsed = 0u;
    return true;
}

/* Buffer CIA stream writes into 64 KiB aligned chunks so AM never sees misaligned fragments. */
static bool AmInstallWrite(void *rawCtx, const void *src, size_t len)
{
    AmInstallWriteCtx *ctx = (AmInstallWriteCtx *)rawCtx;
    if (!AmInstallEnsureStarted(ctx))
        return false;
    const uint8_t *in = (const uint8_t *)src;
    size_t done = 0;
    while (done < len) {
        size_t space = ctx->writeCap - ctx->writeUsed;
        size_t take = (len - done) < space ? (len - done) : space;
        memcpy(ctx->writeBuf + ctx->writeUsed, in + done, take);
        ctx->writeUsed += take;
        done += take;
        if (ctx->writeUsed == ctx->writeCap) {
            if (!AmInstallFlush(ctx))
                return false;
        }
    }
    return true;
}

static void AmInstallAbort(AmInstallWriteCtx *ctx)
{
    if (ctx->writeBuf) {
        free(ctx->writeBuf);
        ctx->writeBuf = NULL;
        ctx->writeCap = 0u;
        ctx->writeUsed = 0u;
    }
    if (ctx->installStarted) {
        AM_CancelCIAInstall(ctx->ciaHandle);
        ctx->installStarted = false;
        ctx->ciaHandle = 0;
        if (ctx->havePendingTitleId)
            AM_DeletePendingTitle(MEDIATYPE_SD, ctx->pendingTitleId);
    }
    if (ctx->amInitialized) {
        amExit();
        ctx->amInitialized = false;
    }
}

static PortBannerStatus AmInstallFinish(AmInstallWriteCtx *ctx, uint32_t *outResult)
{
    if (!ctx->installStarted) {
        AmInstallAbort(ctx);
        return PORT_BANNER_ERR_AM_START;
    }
    if (ctx->writeUsed > 0u && !AmInstallFlush(ctx)) {
        if (outResult)
            *outResult = (uint32_t)ctx->lastResult;
        AmInstallAbort(ctx);
        return PORT_BANNER_ERR_IO_WRITE;
    }
    free(ctx->writeBuf);
    ctx->writeBuf = NULL;
    ctx->writeCap = 0u;
    ctx->writeUsed = 0u;

    Result finishRes = AM_FinishCiaInstall(ctx->ciaHandle);
    if (R_FAILED(finishRes)) {
        if (outResult)
            *outResult = (uint32_t)finishRes;
        ctx->installStarted = false;
        ctx->ciaHandle = 0;
        if (ctx->havePendingTitleId)
            AM_DeletePendingTitle(MEDIATYPE_SD, ctx->pendingTitleId);
        if (ctx->amInitialized) {
            amExit();
            ctx->amInitialized = false;
        }
        return PORT_BANNER_ERR_AM_FINISH;
    }
    ctx->installStarted = false;
    ctx->ciaHandle = 0;
    if (ctx->amInitialized) {
        amExit();
        ctx->amInitialized = false;
    }
    return PORT_BANNER_OK;
}

bool PortBannerSysIsInstalledCia(uint64_t expectedTitleId)
{
    if (envIsHomebrew())
        return false;
    u64 progId = 0;
    if (R_FAILED(APT_GetProgramID(&progId)) || progId == 0)
        return false;
    return expectedTitleId == 0 || progId == expectedTitleId;
}

bool PortBannerSysHasLumaPxi(void)
{
    s64 value = 0;
    return R_SUCCEEDED(svcGetSystemInfo(&value, LUMA_SYSINFO_TYPE, 0));
}

bool PortBannerSysQueryTmdVersion(uint64_t titleId, uint16_t *outVersion)
{
    if (titleId == 0 || !outVersion)
        return false;
    if (R_FAILED(amInit()))
        return false;
    EnsureExternalTitleDbReady();

    u64 id = titleId;
    AM_TitleEntry entry;
    memset(&entry, 0, sizeof(entry));
    Result res = AM_GetTitleInfo(MEDIATYPE_SD, 1u, &id, &entry);
    amExit();
    if (R_FAILED(res) || entry.titleID != titleId)
        return false;
    *outVersion = entry.version;
    return true;
}

bool PortBannerSysReadCertChain(uint8_t outCerts[PORT_BANNER_CERT_CHAIN_SIZE])
{
    if (!outCerts)
        return false;
    if (R_FAILED(fsInit()))
        return false;

    Handle fileHandle = 0;
    FS_Path archivePath = fsMakePath(PATH_EMPTY, "");
    FS_Path filePath = fsMakePath(PATH_ASCII, "/dbs/certs.db");
    Result openRes = FSUSER_OpenFileDirectly(&fileHandle, ARCHIVE_NAND_CTR_FS, archivePath, filePath,
                                             FS_OPEN_READ, 0u);
    if (R_FAILED(openRes)) {
        fsExit();
        return false;
    }

    u64 fileSize = 0;
    Result sizeRes = FSFILE_GetSize(fileHandle, &fileSize);
    bool ok = false;
    if (R_SUCCEEDED(sizeRes) && fileSize > 0) {
        FsHandleReadCtx readCtx;
        readCtx.fileHandle = fileHandle;
        readCtx.lastResult = 0;
        PortBannerReadStream stream;
        stream.readAt = FsHandleReadAt;
        stream.ctx = &readCtx;
        stream.size = fileSize;
        ok = PortBannerExtractCertChainFromDiff(&stream, outCerts) == PORT_BANNER_OK;
    }

    FSFILE_Close(fileHandle);
    fsExit();
    return ok;
}

PortBannerStatus PortBannerSysSelfRepack(uint64_t titleId,
                                         const uint8_t *banner, uint32_t bannerSize,
                                         const uint8_t *icon, uint32_t iconSize,
                                         PortBannerProgressFn cb, void *cbCtx,
                                         uint32_t *outResult)
{
    if (outResult)
        *outResult = 0u;
    if (titleId == 0)
        return PORT_BANNER_ERR_INVALID_ARG;
    if (!PortBannerSysIsInstalledCia(titleId))
        return PORT_BANNER_ERR_NOT_CIA;
    if (!PortBannerSysHasLumaPxi())
        return PORT_BANNER_ERR_NO_LUMA;

    uint16_t installedVersion = 0;
    if (!PortBannerSysQueryTmdVersion(titleId, &installedVersion))
        return PORT_BANNER_ERR_QUERY_VERSION;

    uint16_t nextVersion = 0;
    if (!PortBannerNextTmdVersion(installedVersion, &nextVersion))
        return PORT_BANNER_ERR_VERSION_OVERFLOW;

    uint8_t *certChain = (uint8_t *)malloc(PORT_BANNER_CERT_CHAIN_SIZE);
    if (!certChain)
        return PORT_BANNER_ERR_OUT_OF_MEMORY;
    if (!PortBannerSysReadCertChain(certChain)) {
        free(certChain);
        return PORT_BANNER_ERR_MISSING_CERTS;
    }

    Handle pxiSession = 0;
    FSPXI_Archive pxiArchive = 0;
    FSPXI_File pxiFile = 0;
    bool archiveOpen = false;
    bool fileOpen = false;
    PortBannerStatus status = PORT_BANNER_OK;

    Result pxiRes = gtasa_svc_control_service(LUMA_SVC_STEAL_CLIENT_SESSION, &pxiSession, "PxiFS0");
    if (R_FAILED(pxiRes)) {
        if (outResult)
            *outResult = (uint32_t)pxiRes;
        free(certChain);
        return PORT_BANNER_ERR_PXI;
    }

    u32 archiveWords[4] = {
        (u32)(titleId & 0xFFFFFFFFu),
        (u32)(titleId >> 32),
        (u32)MEDIATYPE_SD,
        0u,
    };
    FS_Path archivePath = {PATH_BINARY, sizeof(archiveWords), archiveWords};
    pxiRes = FSPXI_OpenArchive(pxiSession, &pxiArchive, PXI_ARCHIVE_TITLE_CONTENTS, archivePath);
    if (R_FAILED(pxiRes)) {
        if (outResult)
            *outResult = (uint32_t)pxiRes;
        status = PORT_BANNER_ERR_PXI;
        goto close_pxi;
    }
    archiveOpen = true;

    u32 fileWords[5] = {PXI_RAW_CONTENT_TYPE, PXI_MAIN_CONTENT_INDEX, 0u, 0u, 0u};
    FS_Path filePath = {PATH_BINARY, sizeof(fileWords), fileWords};
    pxiRes = FSPXI_OpenFile(pxiSession, &pxiFile, pxiArchive, filePath, FS_OPEN_READ, 0u);
    if (R_FAILED(pxiRes)) {
        if (outResult)
            *outResult = (uint32_t)pxiRes;
        status = PORT_BANNER_ERR_PXI;
        goto close_pxi;
    }
    fileOpen = true;

    u64 ncchSize = 0;
    pxiRes = FSPXI_GetFileSize(pxiSession, pxiFile, &ncchSize);
    if (R_FAILED(pxiRes) || ncchSize < 0x200u) {
        if (outResult && R_FAILED(pxiRes))
            *outResult = (uint32_t)pxiRes;
        status = R_FAILED(pxiRes) ? PORT_BANNER_ERR_PXI : PORT_BANNER_ERR_BAD_NCCH;
        goto close_pxi;
    }

    {
        bool prevHome = aptIsHomeAllowed();
        bool prevSleep = aptIsSleepAllowed();
        aptSetHomeAllowed(false);
        aptSetSleepAllowed(false);

        PxiFileReadCtx readCtx;
        readCtx.pxiSession = pxiSession;
        readCtx.pxiFile = pxiFile;
        readCtx.lastResult = 0;
        PortBannerReadStream readStream = {PxiFileReadAt, &readCtx, ncchSize};

        AmInstallWriteCtx writeCtx;
        memset(&writeCtx, 0, sizeof(writeCtx));
        writeCtx.pendingTitleId = titleId;
        writeCtx.havePendingTitleId = true;
        PortBannerWriteStream writeStream = {AmInstallWrite, &writeCtx};

        status = PortBannerBuildPatchedCiaFromNcch(&readStream, certChain, titleId, nextVersion,
                                                   banner, bannerSize, icon, iconSize,
                                                   &writeStream, cb, cbCtx);

        /* Close raw content handles before AM_FinishCiaInstall replaces the installed content file. */
        FSPXI_CloseFile(pxiSession, pxiFile);
        fileOpen = false;
        FSPXI_CloseArchive(pxiSession, pxiArchive);
        archiveOpen = false;
        svcCloseHandle(pxiSession);
        pxiSession = 0;

        if (status == PORT_BANNER_OK) {
            status = AmInstallFinish(&writeCtx, outResult);
        } else {
            if (writeCtx.failStatus != PORT_BANNER_OK)
                status = writeCtx.failStatus;
            if (outResult) {
                if (writeCtx.lastResult != 0)
                    *outResult = (uint32_t)writeCtx.lastResult;
                else if (readCtx.lastResult != 0)
                    *outResult = (uint32_t)readCtx.lastResult;
            }
            AmInstallAbort(&writeCtx);
        }

        aptSetHomeAllowed(prevHome);
        aptSetSleepAllowed(prevSleep);
    }

close_pxi:
    if (fileOpen)
        FSPXI_CloseFile(pxiSession, pxiFile);
    if (archiveOpen)
        FSPXI_CloseArchive(pxiSession, pxiArchive);
    if (pxiSession != 0)
        svcCloseHandle(pxiSession);
    free(certChain);
    return status;
}

PortBannerStatus PortBannerSysInstallPatchedCiaFile(const char *ciaPath, uint64_t expectedTitleId,
                                                    bool haveInstalledVer, uint16_t installedVer,
                                                    const uint8_t *banner, uint32_t bannerSize,
                                                    const uint8_t *icon, uint32_t iconSize,
                                                    PortBannerProgressFn cb, void *cbCtx,
                                                    uint32_t *outResult)
{
    if (outResult)
        *outResult = 0u;
    if (!ciaPath || !ciaPath[0])
        return PORT_BANNER_ERR_INVALID_ARG;

    FILE *file = fopen(ciaPath, "rb");
    if (!file)
        return PORT_BANNER_ERR_IO_READ;

    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        return PORT_BANNER_ERR_IO_READ;
    }
    long endPos = ftell(file);
    if (endPos <= 0 || fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        return PORT_BANNER_ERR_IO_READ;
    }

    u64 pendingId = expectedTitleId;
    bool havePendingId = pendingId != 0;
    if (!havePendingId) {
        u64 ownId = 0;
        if (R_SUCCEEDED(APT_GetProgramID(&ownId)) && ownId != 0) {
            pendingId = ownId;
            havePendingId = true;
        }
    }

    bool prevHome = aptIsHomeAllowed();
    bool prevSleep = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);

    StdioReadCtx readCtx = {file, 0u, true};
    PortBannerReadStream readStream = {StdioReadAt, &readCtx, (uint64_t)endPos};

    AmInstallWriteCtx writeCtx;
    memset(&writeCtx, 0, sizeof(writeCtx));
    writeCtx.pendingTitleId = pendingId;
    writeCtx.havePendingTitleId = havePendingId;
    PortBannerWriteStream writeStream = {AmInstallWrite, &writeCtx};

    PortBannerStatus status = PortBannerPatchCiaStream(&readStream, expectedTitleId, haveInstalledVer,
                                                       installedVer, banner, bannerSize, icon, iconSize,
                                                       &writeStream, cb, cbCtx);
    fclose(file);

    if (status == PORT_BANNER_OK) {
        status = AmInstallFinish(&writeCtx, outResult);
    } else {
        if (writeCtx.failStatus != PORT_BANNER_OK)
            status = writeCtx.failStatus;
        if (outResult && writeCtx.lastResult != 0)
            *outResult = (uint32_t)writeCtx.lastResult;
        AmInstallAbort(&writeCtx);
    }

    aptSetHomeAllowed(prevHome);
    aptSetSleepAllowed(prevSleep);
    return status;
}

#else

bool PortBannerSysIsInstalledCia(uint64_t expectedTitleId)
{
    (void)expectedTitleId;
    return false;
}

bool PortBannerSysHasLumaPxi(void)
{
    return false;
}

bool PortBannerSysQueryTmdVersion(uint64_t titleId, uint16_t *outVersion)
{
    (void)titleId;
    (void)outVersion;
    return false;
}

bool PortBannerSysReadCertChain(uint8_t outCerts[PORT_BANNER_CERT_CHAIN_SIZE])
{
    (void)outCerts;
    return false;
}

PortBannerStatus PortBannerSysSelfRepack(uint64_t titleId,
                                         const uint8_t *banner, uint32_t bannerSize,
                                         const uint8_t *icon, uint32_t iconSize,
                                         PortBannerProgressFn cb, void *cbCtx,
                                         uint32_t *outResult)
{
    (void)titleId;
    (void)banner;
    (void)bannerSize;
    (void)icon;
    (void)iconSize;
    (void)cb;
    (void)cbCtx;
    if (outResult)
        *outResult = 0u;
    return PORT_BANNER_ERR_NOT_CIA;
}

PortBannerStatus PortBannerSysInstallPatchedCiaFile(const char *ciaPath, uint64_t expectedTitleId,
                                                    bool haveInstalledVer, uint16_t installedVer,
                                                    const uint8_t *banner, uint32_t bannerSize,
                                                    const uint8_t *icon, uint32_t iconSize,
                                                    PortBannerProgressFn cb, void *cbCtx,
                                                    uint32_t *outResult)
{
    (void)ciaPath;
    (void)expectedTitleId;
    (void)haveInstalledVer;
    (void)installedVer;
    (void)banner;
    (void)bannerSize;
    (void)icon;
    (void)iconSize;
    (void)cb;
    (void)cbCtx;
    if (outResult)
        *outResult = 0u;
    return PORT_BANNER_ERR_NOT_CIA;
}

#endif
