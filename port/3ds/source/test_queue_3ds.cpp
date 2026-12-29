#ifdef GTASA_3DS_TEST_HARNESS

#include "test_queue_3ds.h"

#include "data_root_3ds.h"
#ifndef GTASA_3DS_HOST_TEST
#include <3ds.h>
#include "diagnostics_3ds.h"
#ifdef GTASA_3DS_OLD_MODEL_TEST
#include "old_model_3ds.h"
#endif
#include "paths_3ds.h"
#include "updater_core_3ds.h"
#ifdef GTASA_3DS_WATCHDOG
#include "watchdog_3ds.h"
#endif
#endif

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#undef fopen
#undef mkdir

namespace {

const char QUEUE_FOLDER_NAME[] = "test-queue";

const size_t MAX_PLAN_BYTES = 16384;
const size_t MAX_STATE_BYTES = 4096;
const int MAX_ENTRIES = 32;
const int MAX_TOTAL_FILES = 384;
const int MAX_MANAGED = 48;
const int MAX_BACKUPS = 8;
const size_t NAME_BUF = 48;
const size_t PATH_BUF = 320;
const size_t COPY_CHUNK = 4096;

const char *const LOG_FILES[] = {
    "headless.log",
    "headless.prev.log",
    "measure.log",
    "watchdog.log",
    "colour.log",
};
const size_t LOG_FILE_COUNT = sizeof(LOG_FILES) / sizeof(LOG_FILES[0]);

enum ReturnMode {
    RETURN_NONE = 0,
    RETURN_AUTO = 1,
    RETURN_EXPLICIT = 2
};

enum QueuePhase {
    PHASE_STAGED = 0,
    PHASE_RUNNING = 1,
    PHASE_FINISHED = 2,
    PHASE_ABORTED = 3
};

struct FileSpec {
    char dest[NAME_BUF];
    char blob[NAME_BUF];
};

struct BackupSpec {
    char dest[NAME_BUF];
    char blob[NAME_BUF];
    bool hasBlob;
};

struct EntrySpec {
    char name[NAME_BUF];
    uint16_t firstFile;
    uint16_t fileCount;
};

struct QueuePlan {
    ReturnMode returnMode;
    uint64_t returnTid;
    uint8_t returnMedia;
    char managed[MAX_MANAGED][NAME_BUF];
    int managedCount;
    BackupSpec backups[MAX_BACKUPS];
    int backupCount;
    EntrySpec entries[MAX_ENTRIES];
    int entryCount;
    FileSpec files[MAX_TOTAL_FILES];
    int fileCount;
};

struct QueueState {
    int index;
    QueuePhase phase;
    uint64_t returnTid;
    uint8_t returnMedia;
};

PortTestQueueHooks customHooks;
bool hasCustomHooks;

QueuePlan plan;
QueueState state;
bool queueActive;
int activeIndex = -1;

const char *UserRoot()
{
    if (hasCustomHooks && customHooks.userRoot && customHooks.userRoot[0])
        return customHooks.userRoot;
    return PortDataUserPath();
}

void QueueRoot(char *out, size_t size)
{
    snprintf(out, size, "%s/%s", UserRoot(), QUEUE_FOLDER_NAME);
}

uint64_t NowMs()
{
    if (hasCustomHooks && customHooks.nowMs)
        return customHooks.nowMs();
#ifndef GTASA_3DS_HOST_TEST
    return osGetTime();
#else
    return 0;
#endif
}

bool CallOldModelWasPutBack()
{
    if (hasCustomHooks)
        return customHooks.oldModelWasPutBack ? customHooks.oldModelWasPutBack() : false;
#if !defined(GTASA_3DS_HOST_TEST) && defined(GTASA_3DS_OLD_MODEL_TEST)
    return PortOldModelWasPutBack();
#else
    return false;
#endif
}

void CallResetUserFileCache()
{
    if (hasCustomHooks) {
        if (customHooks.resetUserFileCache)
            customHooks.resetUserFileCache();
        return;
    }
#ifndef GTASA_3DS_HOST_TEST
    PortResetUserFileCache();
#endif
}

void CallDiagCloseLogs()
{
    if (hasCustomHooks) {
        if (customHooks.diagCloseLogs)
            customHooks.diagCloseLogs();
        return;
    }
#ifndef GTASA_3DS_HOST_TEST
    PortDiagCloseLogs();
#endif
}

void CallWatchdogStop()
{
    if (hasCustomHooks) {
        if (customHooks.watchdogStop)
            customHooks.watchdogStop();
        return;
    }
#if !defined(GTASA_3DS_HOST_TEST) && defined(GTASA_3DS_WATCHDOG)
    PortWatchdogStop();
#endif
}

void CallDiagEvent(const char *event, const char *detail)
{
    if (hasCustomHooks) {
        if (customHooks.diagEvent)
            customHooks.diagEvent(event, detail);
        return;
    }
#ifndef GTASA_3DS_HOST_TEST
    PortDiagEvent(event, detail);
#else
    (void)event;
    (void)detail;
#endif
}

int CallArmSelfRestart(char *reason, size_t reasonSize)
{
    if (hasCustomHooks) {
        if (customHooks.armSelfRestart)
            return customHooks.armSelfRestart(reason, reasonSize);
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "no self-restart hook");
        return 0;
    }
#ifndef GTASA_3DS_HOST_TEST
    return PortTestQueueArmSelfRestart(reason, reasonSize);
#else
    if (reason && reasonSize)
        snprintf(reason, reasonSize, "unavailable on host");
    return 0;
#endif
}

int CallArmReturn(uint64_t tid, uint8_t media, char *reason, size_t reasonSize)
{
    if (hasCustomHooks) {
        if (customHooks.armReturn)
            return customHooks.armReturn(tid, media, reason, reasonSize);
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "no return hook");
        return 0;
    }
#ifndef GTASA_3DS_HOST_TEST
    return PortTestQueueArmReturn(tid, media, reason, reasonSize);
#else
    (void)tid;
    (void)media;
    if (reason && reasonSize)
        snprintf(reason, reasonSize, "unavailable on host");
    return 0;
#endif
}

int CallReceiveCallerTid(uint64_t *outTid)
{
    if (outTid)
        *outTid = 0;
    if (hasCustomHooks)
        return customHooks.receiveCallerTid ? customHooks.receiveCallerTid(outTid) : 0;
#ifndef GTASA_3DS_HOST_TEST
    return PortTestQueueReceiveCallerTid(outTid);
#else
    return 0;
#endif
}

bool WriteAll(int fd, const char *data, size_t len)
{
    size_t done = 0;
    while (done < len) {
        ssize_t n = write(fd, data + done, len - done);
        if (n <= 0)
            return false;
        done += (size_t)n;
    }
    return true;
}

void QueueLog(const char *fmt, ...)
{
    char qroot[PATH_BUF];
    char logPath[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    snprintf(logPath, sizeof(logPath), "%s/queue.log", qroot);
    int fd = open(logPath, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0)
        return;

    char msg[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    char line[320];
    int len = snprintf(line, sizeof(line), "[%llu] %s\n", (unsigned long long)NowMs(), msg);
    if (len > 0) {
        size_t clamped = (size_t)len < sizeof(line) ? (size_t)len : sizeof(line) - 1;
        WriteAll(fd, line, clamped);
        fsync(fd);
    }
    close(fd);
}

bool IsSafeName(const char *name)
{
    if (!name || !name[0])
        return false;
    if (name[0] == '.')
        return false;
    size_t len = 0;
    for (const char *p = name; *p; p++) {
        unsigned char c = (unsigned char)*p;
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                  c == '.' || c == '_' || c == '-';
        if (!ok)
            return false;
        if (c == '.' && p[1] == '.')
            return false;
        len++;
        if (len >= NAME_BUF)
            return false;
    }
    return true;
}

bool ParseHex64(const char *text, uint64_t *out)
{
    if (!text || strlen(text) != 16)
        return false;
    uint64_t val = 0;
    for (int i = 0; i < 16; i++) {
        char c = text[i];
        uint64_t digit = 0;
        if (c >= '0' && c <= '9')
            digit = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            digit = (uint64_t)(c - 'A' + 10);
        else
            return false;
        val = (val << 4) | digit;
    }
    *out = val;
    return true;
}

bool ParseNonNegInt(const char *text, int *out)
{
    if (!text || !text[0])
        return false;
    int val = 0;
    for (const char *p = text; *p; p++) {
        if (*p < '0' || *p > '9')
            return false;
        if (val > 100000)
            return false;
        val = val * 10 + (*p - '0');
    }
    *out = val;
    return true;
}

bool ValidAsciiBytes(const char *buf, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)buf[i];
        if (c == '\0')
            return false;
        if (c != '\n' && c != '\r' && c != '\t' && (c < 0x20 || c > 0x7E))
            return false;
    }
    return true;
}

// Read file into buf with NUL terminator; returns bytes read, -1 if absent, -2 on error/oversize.
int ReadBoundedText(const char *path, char *buf, size_t maxBytes)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return errno == ENOENT ? -1 : -2;
    size_t total = 0;
    for (;;) {
        ssize_t got = read(fd, buf + total, maxBytes + 1 - total);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            return -2;
        }
        if (got == 0)
            break;
        total += (size_t)got;
        if (total > maxBytes) {
            close(fd);
            return -2;
        }
    }
    close(fd);
    if (!ValidAsciiBytes(buf, total))
        return -2;
    buf[total] = '\0';
    return (int)total;
}

bool WriteTextAtomic(const char *path, const char *data, size_t len)
{
    char tmpPath[PATH_BUF];
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", path);
    int fd = open(tmpPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return false;
    bool ok = WriteAll(fd, data, len) && fsync(fd) == 0;
    if (close(fd) != 0)
        ok = false;
    if (!ok) {
        remove(tmpPath);
        return false;
    }
    remove(path);
    if (rename(tmpPath, path) != 0) {
        remove(tmpPath);
        return false;
    }
    return true;
}

bool CopyFileAtomic(const char *srcPath, const char *dstPath)
{
    int inFd = open(srcPath, O_RDONLY);
    if (inFd < 0)
        return false;

    char tmpPath[PATH_BUF];
    snprintf(tmpPath, sizeof(tmpPath), "%s.qtmp", dstPath);
    int outFd = open(tmpPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (outFd < 0) {
        close(inFd);
        return false;
    }

    char chunk[COPY_CHUNK];
    bool ok = true;
    for (;;) {
        ssize_t got = read(inFd, chunk, sizeof(chunk));
        if (got < 0) {
            if (errno == EINTR)
                continue;
            ok = false;
            break;
        }
        if (got == 0)
            break;
        if (!WriteAll(outFd, chunk, (size_t)got)) {
            ok = false;
            break;
        }
    }
    close(inFd);
    if (ok && fsync(outFd) != 0)
        ok = false;
    if (close(outFd) != 0)
        ok = false;
    if (!ok) {
        remove(tmpPath);
        return false;
    }
    remove(dstPath);
    if (rename(tmpPath, dstPath) != 0) {
        remove(tmpPath);
        return false;
    }
    return true;
}

// Move a file across folders on FAT32, removing any destination first.
bool MoveFile(const char *srcPath, const char *dstPath)
{
    struct stat st;
    if (stat(srcPath, &st) != 0)
        return false;
    remove(dstPath);
    if (rename(srcPath, dstPath) == 0)
        return true;
    if (!CopyFileAtomic(srcPath, dstPath))
        return false;
    remove(srcPath);
    return true;
}

bool AddManaged(QueuePlan *out, const char *name)
{
    if (!IsSafeName(name))
        return false;
    for (int i = 0; i < out->managedCount; i++) {
        if (strcmp(out->managed[i], name) == 0)
            return true;
    }
    if (out->managedCount >= MAX_MANAGED)
        return false;
    snprintf(out->managed[out->managedCount], NAME_BUF, "%s", name);
    out->managedCount++;
    return true;
}

bool ParsePlanBuffer(char *buf, QueuePlan *out, char *err, size_t errSize)
{
    memset(out, 0, sizeof(*out));
    out->returnMode = RETURN_NONE;
    bool sawVersion = false;
    int currentEntry = -1;

    char *cursor = buf;
    int lineNo = 0;
    while (*cursor) {
        lineNo++;
        char *line = cursor;
        char *nl = strchr(cursor, '\n');
        if (nl) {
            *nl = '\0';
            cursor = nl + 1;
        } else {
            cursor += strlen(cursor);
        }
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\r')
            line[len - 1] = '\0';

        // Tokenize on spaces and tabs.
        char *tokens[64];
        int tokenCount = 0;
        char *p = line;
        while (*p) {
            while (*p == ' ' || *p == '\t')
                p++;
            if (!*p || (*p == '#' && tokenCount == 0))
                break;
            if (tokenCount >= 64) {
                snprintf(err, errSize, "line %d too many tokens", lineNo);
                return false;
            }
            tokens[tokenCount++] = p;
            while (*p && *p != ' ' && *p != '\t')
                p++;
            if (*p)
                *p++ = '\0';
        }
        if (tokenCount == 0)
            continue;

        if (strcmp(tokens[0], "version") == 0) {
            if (tokenCount != 2 || strcmp(tokens[1], "1") != 0 || sawVersion) {
                snprintf(err, errSize, "line %d invalid version", lineNo);
                return false;
            }
            sawVersion = true;
        } else if (strcmp(tokens[0], "return") == 0) {
            if (tokenCount != 2) {
                snprintf(err, errSize, "line %d invalid return", lineNo);
                return false;
            }
            if (strcmp(tokens[1], "none") == 0) {
                out->returnMode = RETURN_NONE;
                out->returnTid = 0;
                out->returnMedia = 0;
            } else if (strcmp(tokens[1], "auto") == 0) {
                out->returnMode = RETURN_AUTO;
                out->returnTid = 0;
                out->returnMedia = 0;
            } else if (strncmp(tokens[1], "sd:", 3) == 0 || strncmp(tokens[1], "nand:", 5) == 0) {
                bool isNand = tokens[1][0] == 'n';
                const char *hex = isNand ? tokens[1] + 5 : tokens[1] + 3;
                uint64_t tid = 0;
                if (!ParseHex64(hex, &tid) || (tid >> 32) != 0x00040000ULL) {
                    snprintf(err, errSize, "line %d invalid return title id", lineNo);
                    return false;
                }
                out->returnMode = RETURN_EXPLICIT;
                out->returnTid = tid;
                out->returnMedia = isNand ? PORT_TEST_QUEUE_MEDIA_NAND : PORT_TEST_QUEUE_MEDIA_SD;
            } else {
                snprintf(err, errSize, "line %d unknown return mode", lineNo);
                return false;
            }
        } else if (strcmp(tokens[0], "managed") == 0) {
            if (tokenCount < 2) {
                snprintf(err, errSize, "line %d empty managed list", lineNo);
                return false;
            }
            for (int i = 1; i < tokenCount; i++) {
                if (!AddManaged(out, tokens[i])) {
                    snprintf(err, errSize, "line %d invalid managed name", lineNo);
                    return false;
                }
            }
        } else if (strcmp(tokens[0], "backup") == 0) {
            if (tokenCount != 3 || !IsSafeName(tokens[1]) || out->backupCount >= MAX_BACKUPS) {
                snprintf(err, errSize, "line %d invalid backup", lineNo);
                return false;
            }
            BackupSpec &b = out->backups[out->backupCount];
            snprintf(b.dest, NAME_BUF, "%s", tokens[1]);
            if (strcmp(tokens[2], "absent") == 0) {
                b.hasBlob = false;
                b.blob[0] = '\0';
            } else if (IsSafeName(tokens[2])) {
                b.hasBlob = true;
                snprintf(b.blob, NAME_BUF, "%s", tokens[2]);
            } else {
                snprintf(err, errSize, "line %d invalid backup blob", lineNo);
                return false;
            }
            out->backupCount++;
        } else if (strcmp(tokens[0], "entry") == 0) {
            if (tokenCount != 2 || !IsSafeName(tokens[1]) || out->entryCount >= MAX_ENTRIES) {
                snprintf(err, errSize, "line %d invalid entry", lineNo);
                return false;
            }
            currentEntry = out->entryCount++;
            EntrySpec &e = out->entries[currentEntry];
            snprintf(e.name, NAME_BUF, "%s", tokens[1]);
            e.firstFile = (uint16_t)out->fileCount;
            e.fileCount = 0;
        } else if (strcmp(tokens[0], "file") == 0) {
            if (currentEntry < 0 || tokenCount != 3 || !IsSafeName(tokens[1]) || !IsSafeName(tokens[2]) ||
                out->fileCount >= MAX_TOTAL_FILES) {
                snprintf(err, errSize, "line %d invalid file", lineNo);
                return false;
            }
            FileSpec &f = out->files[out->fileCount++];
            snprintf(f.dest, NAME_BUF, "%s", tokens[1]);
            snprintf(f.blob, NAME_BUF, "%s", tokens[2]);
            out->entries[currentEntry].fileCount++;
        } else {
            snprintf(err, errSize, "line %d unknown directive", lineNo);
            return false;
        }
    }

    if (!sawVersion) {
        snprintf(err, errSize, "missing version");
        return false;
    }
    if (out->entryCount <= 0) {
        snprintf(err, errSize, "no entries");
        return false;
    }
    return true;
}

const char *PhaseName(QueuePhase phase)
{
    switch (phase) {
    case PHASE_STAGED:
        return "staged";
    case PHASE_RUNNING:
        return "running";
    case PHASE_FINISHED:
        return "finished";
    case PHASE_ABORTED:
        return "aborted";
    }
    return "aborted";
}

bool ParsePhase(const char *text, QueuePhase *out)
{
    if (strcmp(text, "staged") == 0) {
        *out = PHASE_STAGED;
        return true;
    }
    if (strcmp(text, "running") == 0) {
        *out = PHASE_RUNNING;
        return true;
    }
    if (strcmp(text, "finished") == 0) {
        *out = PHASE_FINISHED;
        return true;
    }
    if (strcmp(text, "aborted") == 0) {
        *out = PHASE_ABORTED;
        return true;
    }
    return false;
}

bool LoadState(QueueState *out)
{
    char qroot[PATH_BUF];
    char statePath[PATH_BUF];
    char tmpPath[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    snprintf(statePath, sizeof(statePath), "%s/state.txt", qroot);
    snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", statePath);

    struct stat st;
    if (stat(statePath, &st) != 0 && stat(tmpPath, &st) == 0)
        rename(tmpPath, statePath);

    char buf[MAX_STATE_BYTES + 1];
    int got = ReadBoundedText(statePath, buf, MAX_STATE_BYTES);
    if (got <= 0)
        return false;

    memset(out, 0, sizeof(*out));
    bool sawVersion = false;
    bool sawIndex = false;
    bool sawPhase = false;
    bool sawMedia = false;

    char *cursor = buf;
    while (*cursor) {
        char *line = cursor;
        char *nl = strchr(cursor, '\n');
        if (nl) {
            *nl = '\0';
            cursor = nl + 1;
        } else {
            cursor += strlen(cursor);
        }
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\r')
            line[len - 1] = '\0';
        if (!line[0] || line[0] == '#')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            return false;
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;
        if (strcmp(key, "version") == 0) {
            if (strcmp(val, "1") != 0)
                return false;
            sawVersion = true;
        } else if (strcmp(key, "index") == 0) {
            if (!ParseNonNegInt(val, &out->index))
                return false;
            sawIndex = true;
        } else if (strcmp(key, "phase") == 0) {
            if (!ParsePhase(val, &out->phase))
                return false;
            sawPhase = true;
        } else if (strcmp(key, "return_tid") == 0) {
            uint64_t tid = 0;
            if (!ParseHex64(val, &tid))
                return false;
            out->returnTid = tid;
        } else if (strcmp(key, "return_media") == 0) {
            int media = 0;
            if (!ParseNonNegInt(val, &media) || (media != 0 && media != 1))
                return false;
            out->returnMedia = (uint8_t)media;
            sawMedia = true;
        } else {
            return false;
        }
    }
    if (!sawMedia && out->returnTid != 0)
        out->returnMedia = ((out->returnTid & 0xFFu) == 2u) ? PORT_TEST_QUEUE_MEDIA_NAND : PORT_TEST_QUEUE_MEDIA_SD;
    return sawVersion && sawIndex && sawPhase;
}

bool SaveState(const QueueState &st)
{
    char qroot[PATH_BUF];
    char statePath[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    snprintf(statePath, sizeof(statePath), "%s/state.txt", qroot);
    char text[256];
    int len = snprintf(text, sizeof(text),
                       "version=1\nindex=%d\nphase=%s\nreturn_tid=%016llX\nreturn_media=%u\n",
                       st.index, PhaseName(st.phase), (unsigned long long)st.returnTid, (unsigned)st.returnMedia);
    if (len <= 0 || (size_t)len >= sizeof(text))
        return false;
    return WriteTextAtomic(statePath, text, (size_t)len);
}

void PreservePreQueueLogs()
{
    char qroot[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    for (size_t i = 0; i < LOG_FILE_COUNT; i++) {
        char src[PATH_BUF];
        char dst[PATH_BUF];
        snprintf(src, sizeof(src), "%s/%s", UserRoot(), LOG_FILES[i]);
        snprintf(dst, sizeof(dst), "%s/before-%s", qroot, LOG_FILES[i]);
        MoveFile(src, dst);
    }
}

void RemoveLiveLogs()
{
    for (size_t i = 0; i < LOG_FILE_COUNT; i++) {
        char path[PATH_BUF];
        snprintf(path, sizeof(path), "%s/%s", UserRoot(), LOG_FILES[i]);
        remove(path);
    }
}

void ArchiveEntryLogs(int entryIndex, const char *status, const char *reason)
{
    if (entryIndex < 0 || entryIndex >= plan.entryCount)
        return;
    char qroot[PATH_BUF];
    char logsDir[PATH_BUF];
    char entryDir[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    snprintf(logsDir, sizeof(logsDir), "%s/logs", qroot);
    mkdir(logsDir, 0755);
    snprintf(entryDir, sizeof(entryDir), "%s/%02d-%s", logsDir, entryIndex, plan.entries[entryIndex].name);
    mkdir(entryDir, 0755);

    for (size_t i = 0; i < LOG_FILE_COUNT; i++) {
        char src[PATH_BUF];
        char dst[PATH_BUF];
        snprintf(src, sizeof(src), "%s/%s", UserRoot(), LOG_FILES[i]);
        snprintf(dst, sizeof(dst), "%s/%s", entryDir, LOG_FILES[i]);
        MoveFile(src, dst);
    }

    char resultPath[PATH_BUF];
    snprintf(resultPath, sizeof(resultPath), "%s/result.txt", entryDir);
    char text[256];
    int len = snprintf(text, sizeof(text), "entry=%s\nindex=%d\nstatus=%s\nreason=%s\n",
                       plan.entries[entryIndex].name, entryIndex, status ? status : "ok",
                       (reason && reason[0]) ? reason : "unknown");
    if (len > 0 && (size_t)len < sizeof(text))
        WriteTextAtomic(resultPath, text, (size_t)len);
}

void CleanManagedFiles()
{
    for (int i = 0; i < plan.managedCount; i++) {
        char dst[PATH_BUF];
        snprintf(dst, sizeof(dst), "%s/%s", UserRoot(), plan.managed[i]);
        remove(dst);
    }
}

bool StageEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= plan.entryCount)
        return false;
    CleanManagedFiles();
    char qroot[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    const EntrySpec &entry = plan.entries[entryIndex];
    for (int i = 0; i < (int)entry.fileCount; i++) {
        const FileSpec &spec = plan.files[entry.firstFile + i];
        char src[PATH_BUF];
        char dst[PATH_BUF];
        snprintf(src, sizeof(src), "%s/files/%s", qroot, spec.blob);
        snprintf(dst, sizeof(dst), "%s/%s", UserRoot(), spec.dest);
        if (!CopyFileAtomic(src, dst)) {
            QueueLog("stage %02d-%s failed copying %s -> %s", entryIndex, entry.name, spec.blob, spec.dest);
            return false;
        }
    }
    CallResetUserFileCache();
    return true;
}

void RestoreBackups()
{
    CleanManagedFiles();
    char qroot[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    for (int i = 0; i < plan.backupCount; i++) {
        const BackupSpec &b = plan.backups[i];
        char dst[PATH_BUF];
        snprintf(dst, sizeof(dst), "%s/%s", UserRoot(), b.dest);
        if (b.hasBlob) {
            char src[PATH_BUF];
            snprintf(src, sizeof(src), "%s/files/%s", qroot, b.blob);
            if (!CopyFileAtomic(src, dst))
                QueueLog("restore backup failed for %s", b.dest);
        } else {
            remove(dst);
        }
    }
    CallResetUserFileCache();
}

void ArmReturnIfConfigured()
{
    uint64_t targetTid = 0;
    uint8_t targetMedia = PORT_TEST_QUEUE_MEDIA_SD;
    if (plan.returnMode == RETURN_EXPLICIT) {
        targetTid = plan.returnTid;
        targetMedia = plan.returnMedia;
    } else if (plan.returnMode == RETURN_AUTO) {
        targetTid = state.returnTid;
        targetMedia = state.returnMedia;
    }
    if (targetTid == 0) {
        QueueLog("return skipped (mode=%d)", (int)plan.returnMode);
        return;
    }
    char reason[128];
    reason[0] = '\0';
    int ok = CallArmReturn(targetTid, targetMedia, reason, sizeof(reason));
    QueueLog("return %016llX media=%u %s (%s)", (unsigned long long)targetTid, (unsigned)targetMedia,
             ok ? "armed" : "refused", reason);
}

void CompleteQueueAndArmReturn(const char *tag)
{
    RestoreBackups();
    state.index = plan.entryCount;
    state.phase = PHASE_FINISHED;
    SaveState(state);
    QueueLog("queue finished (%s, %d entries)", tag, plan.entryCount);
    ArmReturnIfConfigured();
}

}  // namespace

void PortTestQueueSetHooks(const PortTestQueueHooks *hooks)
{
    if (hooks) {
        customHooks = *hooks;
        hasCustomHooks = true;
    } else {
        memset(&customHooks, 0, sizeof(customHooks));
        hasCustomHooks = false;
    }
}

bool PortTestQueueValidReturnTarget(uint64_t targetTid, uint64_t ownTid, uint8_t media)
{
    if ((targetTid >> 32) != 0x00040000ULL)
        return false;
    if (targetTid == ownTid)
        return false;
    if (media != PORT_TEST_QUEUE_MEDIA_NAND && media != PORT_TEST_QUEUE_MEDIA_SD)
        return false;
    return true;
}

PortTestQueueAction PortTestQueueInit()
{
    queueActive = false;
    activeIndex = -1;

    char qroot[PATH_BUF];
    char planPath[PATH_BUF];
    QueueRoot(qroot, sizeof(qroot));
    snprintf(planPath, sizeof(planPath), "%s/plan.txt", qroot);

    char planBuf[MAX_PLAN_BYTES + 1];
    int got = ReadBoundedText(planPath, planBuf, MAX_PLAN_BYTES);
    if (got == -1)
        return PORT_TEST_QUEUE_NONE;
    if (got == 0) {
        QueueLog("plan rejected: empty file");
        return PORT_TEST_QUEUE_NONE;
    }
    if (got < 0) {
        QueueLog("plan rejected: unreadable or exceeds %u bytes", (unsigned)MAX_PLAN_BYTES);
        return PORT_TEST_QUEUE_NONE;
    }

    char err[128];
    err[0] = '\0';
    if (!ParsePlanBuffer(planBuf, &plan, err, sizeof(err))) {
        QueueLog("plan invalid: %s", err);
        return PORT_TEST_QUEUE_NONE;
    }

    if (!LoadState(&state)) {
        QueueLog("state missing or invalid");
        return PORT_TEST_QUEUE_NONE;
    }

    if (state.phase == PHASE_FINISHED || state.phase == PHASE_ABORTED)
        return PORT_TEST_QUEUE_NONE;

    if (state.index < 0 || state.index >= plan.entryCount) {
        CompleteQueueAndArmReturn("index past end");
        return PORT_TEST_QUEUE_EXIT_NOW;
    }

    const bool wasPutBack = CallOldModelWasPutBack();
    if (state.phase == PHASE_RUNNING || wasPutBack) {
        const int frozenIdx = state.index;
        const char *reason = (state.phase == PHASE_STAGED && wasPutBack) ? "put_back" : "freeze";
        QueueLog("freeze recovery: entry %02d-%s (phase=%s putBack=%d)", frozenIdx, plan.entries[frozenIdx].name,
                 PhaseName(state.phase), wasPutBack ? 1 : 0);
        ArchiveEntryLogs(frozenIdx, "frozen", reason);
        if (frozenIdx + 1 < plan.entryCount) {
            if (!StageEntry(frozenIdx + 1)) {
                RestoreBackups();
                state.phase = PHASE_ABORTED;
                SaveState(state);
                QueueLog("freeze recovery stage failed; queue aborted");
                return PORT_TEST_QUEUE_EXIT_NOW;
            }
            state.index = frozenIdx + 1;
            state.phase = PHASE_STAGED;
            if (!SaveState(state)) {
                RestoreBackups();
                QueueLog("freeze recovery failed to persist staged state; self-restart skipped");
                return PORT_TEST_QUEUE_EXIT_NOW;
            }
            char armReason[128];
            armReason[0] = '\0';
            int armed = CallArmSelfRestart(armReason, sizeof(armReason));
#ifndef GTASA_3DS_HOST_TEST
            if (armed && !hasCustomHooks) {
                PortUpdateWriteRestartSkipMarker(UserRoot());
                if (PortDataBothAvailable() &&
                    !PortDataWriteOneShotChoice(PortDataIsPs2() ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC)) {
                    QueueLog("freeze recovery failed to persist OneShot edition");
                }
            }
#endif
            QueueLog("freeze recovery staged %02d-%s self-restart %s (%s)", state.index, plan.entries[state.index].name,
                     armed ? "armed" : "refused", armReason);
        } else {
            CompleteQueueAndArmReturn("last entry froze");
        }
        return PORT_TEST_QUEUE_EXIT_NOW;
    }

    // Normal staged entry start.
    if (state.index == 0) {
        PreservePreQueueLogs();
        if (plan.returnMode == RETURN_AUTO && state.returnTid == 0) {
            uint64_t callerTid = 0;
            if (CallReceiveCallerTid(&callerTid) && (callerTid >> 32) == 0x00040000ULL) {
                state.returnTid = callerTid;
                state.returnMedia =
                    ((callerTid & 0xFFu) == 2u) ? PORT_TEST_QUEUE_MEDIA_NAND : PORT_TEST_QUEUE_MEDIA_SD;
                QueueLog("return auto captured caller %016llX media=%u", (unsigned long long)state.returnTid,
                         (unsigned)state.returnMedia);
            } else {
                QueueLog("return auto: no caller title received");
            }
        }
    } else {
        RemoveLiveLogs();
    }

    state.phase = PHASE_RUNNING;
    if (!SaveState(state)) {
        QueueLog("failed to persist running state");
        return PORT_TEST_QUEUE_NONE;
    }
    CallResetUserFileCache();
    queueActive = true;
    activeIndex = state.index;
    QueueLog("start entry %02d-%s (%d/%d)", activeIndex, plan.entries[activeIndex].name, activeIndex + 1,
             plan.entryCount);
    return PORT_TEST_QUEUE_RUN;
}

void PortTestQueueReport()
{
    if (!queueActive || activeIndex < 0 || activeIndex >= plan.entryCount)
        return;
    char detail[96];
    snprintf(detail, sizeof(detail), "entry %d/%d %s", activeIndex + 1, plan.entryCount, plan.entries[activeIndex].name);
    CallDiagEvent("test queue", detail);
}

void PortTestQueueFinish(const char *exitReason)
{
    if (!queueActive || activeIndex < 0 || activeIndex >= plan.entryCount)
        return;
    const int finishedIdx = activeIndex;
    queueActive = false;
    activeIndex = -1;

    const char *reason = (exitReason && exitReason[0]) ? exitReason : "game";

    // Stop watchdog and close open log descriptors before moving files on FAT32.
    CallWatchdogStop();
    CallDiagCloseLogs();

    const bool homeAbort = strcmp(reason, "Home") == 0;
    const bool startupFailed = strcmp(reason, "memory grant halt") == 0 || strcmp(reason, "rsINITIALIZE") == 0 ||
                               strcmp(reason, "rsRWINITIALIZE") == 0 || strcmp(reason, "data directory") == 0 ||
                               strcmp(reason, "script error") == 0;
    const char *status = homeAbort ? "aborted" : (startupFailed ? "failed" : "ok");
    ArchiveEntryLogs(finishedIdx, status, reason);
    QueueLog("finish entry %02d-%s status=%s reason=%s", finishedIdx, plan.entries[finishedIdx].name, status, reason);

    if (homeAbort) {
        RestoreBackups();
        state.index = finishedIdx;
        state.phase = PHASE_ABORTED;
        SaveState(state);
        QueueLog("queue aborted by Home; no chainload");
        return;
    }

    if (finishedIdx + 1 < plan.entryCount) {
        if (!StageEntry(finishedIdx + 1)) {
            RestoreBackups();
            state.index = finishedIdx;
            state.phase = PHASE_ABORTED;
            SaveState(state);
            QueueLog("stage next failed; queue aborted");
            return;
        }
        state.index = finishedIdx + 1;
        state.phase = PHASE_STAGED;
        if (!SaveState(state)) {
            RestoreBackups();
            QueueLog("failed to persist staged state; self-restart skipped");
            return;
        }
        char armReason[128];
        armReason[0] = '\0';
        int armed = CallArmSelfRestart(armReason, sizeof(armReason));
#ifndef GTASA_3DS_HOST_TEST
        if (armed && !hasCustomHooks) {
            PortUpdateWriteRestartSkipMarker(UserRoot());
            if (PortDataBothAvailable() &&
                !PortDataWriteOneShotChoice(PortDataIsPs2() ? PORT_DATA_CHOICE_PS2 : PORT_DATA_CHOICE_PC)) {
                QueueLog("failed to persist OneShot edition");
            }
        }
#endif
        QueueLog("staged %02d-%s self-restart %s (%s)", state.index, plan.entries[state.index].name,
                 armed ? "armed" : "refused", armReason);
        return;
    }

    CompleteQueueAndArmReturn("all entries done");
}

#endif
