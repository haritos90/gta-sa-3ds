// Runtime data-root resolution and shared launcher INI persistence for PC and PS2 folders.
#include "data_root_3ds.h"

#include "colcache_3ds.h"
#include "playercache_3ds.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#undef fopen
#undef mkdir

namespace {

const size_t LAUNCHER_PATH_BUF_BYTES = 96;
const size_t STREAMING_NAME_BYTES = 64;

// Verify compile-time cache paths fit streaming name buffers and launcher temp paths.
typedef char CheckRootTexCacheFits[sizeof(GTASA_3DS_ROOT_PATH "/texcache/textures.cache") <= STREAMING_NAME_BYTES ? 1 : -1] __attribute__((unused));
typedef char CheckPs2TexCacheFits[sizeof(GTASA_3DS_PS2_ROOT_PATH "/texcache/textures.cache") <= STREAMING_NAME_BYTES ? 1 : -1] __attribute__((unused));
typedef char CheckRootGeoCacheFits[sizeof(GTASA_3DS_ROOT_PATH "/cache/geometry.cache") <= STREAMING_NAME_BYTES ? 1 : -1] __attribute__((unused));
typedef char CheckPs2GeoCacheFits[sizeof(GTASA_3DS_PS2_ROOT_PATH "/cache/geometry.cache") <= STREAMING_NAME_BYTES ? 1 : -1] __attribute__((unused));
typedef char CheckLauncherTmpFits[sizeof(GTASA_3DS_LAUNCHER_INI_PATH ".tmp") <= LAUNCHER_PATH_BUF_BYTES ? 1 : -1] __attribute__((unused));
typedef char CheckLauncherBakFits[sizeof(GTASA_3DS_LAUNCHER_INI_PATH ".bak") <= LAUNCHER_PATH_BUF_BYTES ? 1 : -1] __attribute__((unused));

bool g_activePs2 = false;
bool g_hasPc = false;
bool g_hasPs2 = false;
bool g_bothAvailable = false;
bool g_launcherCacheValid = false;
PortDataRootChoice g_cachedRemembered = PORT_DATA_CHOICE_NONE;

bool IsSpaceChar(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool FindChildCaseInsensitive(const char *parentDir, const char *targetName, char *outPath, size_t outSize,
                              bool wantDir)
{
    if (!parentDir || !parentDir[0] || !targetName || !targetName[0] || !outPath || outSize == 0)
        return false;

    int n = snprintf(outPath, outSize, "%s/%s", parentDir, targetName);
    if (n < 0 || (size_t)n >= outSize)
        return false;
    struct stat info;
    if (stat(outPath, &info) == 0) {
        if (wantDir)
            return S_ISDIR(info.st_mode) != 0;
        return !S_ISDIR(info.st_mode) && access(outPath, R_OK) == 0;
    }

    DIR *dir = opendir(parentDir);
    if (!dir)
        return false;
    bool found = false;
    while (struct dirent *entry = readdir(dir)) {
        if (strcasecmp(entry->d_name, targetName) != 0)
            continue;
        n = snprintf(outPath, outSize, "%s/%s", parentDir, entry->d_name);
        if (n < 0 || (size_t)n >= outSize)
            continue;
        if (stat(outPath, &info) == 0) {
            if (wantDir)
                found = S_ISDIR(info.st_mode) != 0;
            else
                found = !S_ISDIR(info.st_mode) && access(outPath, R_OK) == 0;
        }
        if (found)
            break;
    }
    closedir(dir);
    return found;
}

bool HasRequiredFile(const char *rootPath, const char *subDir, const char *fileName)
{
    char subPath[256];
    char filePath[320];
    if (!FindChildCaseInsensitive(rootPath, subDir, subPath, sizeof(subPath), true))
        return false;
    return FindChildCaseInsensitive(subPath, fileName, filePath, sizeof(filePath), false);
}

PortDataRootChoice ParseChoice(const char *value)
{
    if (!value)
        return PORT_DATA_CHOICE_NONE;
    if (strcasecmp(value, "pc") == 0)
        return PORT_DATA_CHOICE_PC;
    if (strcasecmp(value, "ps2") == 0)
        return PORT_DATA_CHOICE_PS2;
    return PORT_DATA_CHOICE_NONE;
}

const char *ChoiceName(PortDataRootChoice choice)
{
    if (choice == PORT_DATA_CHOICE_PC)
        return "pc";
    if (choice == PORT_DATA_CHOICE_PS2)
        return "ps2";
    return NULL;
}

#ifndef GTASA_3DS_SEPARATE_ROOT
bool PathExists(const char *path, bool *existsOut)
{
    struct stat info;
    if (stat(path, &info) == 0) {
        *existsOut = true;
        return true;
    }
    if (errno == ENOENT) {
        *existsOut = false;
        return true;
    }
    return false;
}

bool RemoveIfExists(const char *path)
{
    return unlink(path) == 0 || errno == ENOENT;
}

bool FormatLauncherAuxPath(char *out, size_t outSize, const char *suffix)
{
    int n = snprintf(out, outSize, "%s%s", GTASA_3DS_LAUNCHER_INI_PATH, suffix);
    return n > 0 && (size_t)n < outSize;
}

// Restore a backup left behind by an interrupted replacement, or prune stale backups.
bool RecoverLauncherConfig(bool requirePrune)
{
    char bakPath[LAUNCHER_PATH_BUF_BYTES];
    if (!FormatLauncherAuxPath(bakPath, sizeof(bakPath), ".bak"))
        return false;
    bool iniExists = false;
    bool bakExists = false;
    if (!PathExists(GTASA_3DS_LAUNCHER_INI_PATH, &iniExists) || !PathExists(bakPath, &bakExists))
        return false;
    if (!bakExists)
        return true;
    if (iniExists) {
        if (!RemoveIfExists(bakPath) && requirePrune)
            return false;
        return true;
    }
    return rename(bakPath, GTASA_3DS_LAUNCHER_INI_PATH) == 0;
}

bool LoadLauncherConfigInternal(PortDataLauncherConfig *out, bool *missingOut)
{
    if (missingOut)
        *missingOut = false;
    out->remembered = PORT_DATA_CHOICE_NONE;
    out->oneShot = PORT_DATA_CHOICE_NONE;

    RecoverLauncherConfig(false);

    FILE *file = fopen(GTASA_3DS_LAUNCHER_INI_PATH, "rb");
    if (!file) {
        int openErr = errno;
        if (openErr == ENOENT) {
            // Fall back to reading .bak directly if recovery rename failed on a read-only card.
            char bakPath[LAUNCHER_PATH_BUF_BYTES];
            if (FormatLauncherAuxPath(bakPath, sizeof(bakPath), ".bak"))
                file = fopen(bakPath, "rb");
            if (!file) {
                if (errno == ENOENT) {
                    if (missingOut)
                        *missingOut = true;
                    g_cachedRemembered = PORT_DATA_CHOICE_NONE;
                    g_launcherCacheValid = true;
                }
                return false;
            }
        } else {
            return false;
        }
    }

    char line[256];
    bool inLauncherSection = false;
    while (fgets(line, (int)sizeof(line), file)) {
        size_t len = strlen(line);
        bool truncated = (len == sizeof(line) - 1 && line[len - 1] != '\n');
        if (truncated) {
            // Drain overlong lines so their tail is never parsed as a separate key.
            int ch;
            while ((ch = fgetc(file)) != EOF && ch != '\n') {
            }
            char *trim = line;
            while (*trim && IsSpaceChar(*trim))
                trim++;
            if (*trim == '[')
                inLauncherSection = false;
            continue;
        }

        char *start = line;
        while (*start && IsSpaceChar(*start))
            start++;
        if (*start == '\0' || *start == '#' || *start == ';')
            continue;
        if (*start == '[') {
            char *close = strchr(start + 1, ']');
            if (!close) {
                inLauncherSection = false;
                continue;
            }
            char *secStart = start + 1;
            while (secStart < close && IsSpaceChar(*secStart))
                secStart++;
            char *secEnd = close;
            while (secEnd > secStart && IsSpaceChar(secEnd[-1]))
                secEnd--;
            *secEnd = '\0';
            inLauncherSection = (strcasecmp(secStart, "Launcher") == 0);
            continue;
        }
        if (!inLauncherSection)
            continue;

        char *eq = strchr(start, '=');
        if (!eq)
            continue;
        char *keyEnd = eq;
        while (keyEnd > start && IsSpaceChar(keyEnd[-1]))
            keyEnd--;
        *keyEnd = '\0';

        char *val = eq + 1;
        while (*val && IsSpaceChar(*val))
            val++;
        char *valEnd = val + strlen(val);
        while (valEnd > val && IsSpaceChar(valEnd[-1]))
            valEnd--;
        *valEnd = '\0';

        if (strcasecmp(start, "Remembered") == 0)
            out->remembered = ParseChoice(val);
        else if (strcasecmp(start, "OneShot") == 0)
            out->oneShot = ParseChoice(val);
    }

    const bool readErr = ferror(file) != 0;
    fclose(file);
    if (readErr) {
        out->remembered = PORT_DATA_CHOICE_NONE;
        out->oneShot = PORT_DATA_CHOICE_NONE;
        return false;
    }

    g_cachedRemembered = out->remembered;
    g_launcherCacheValid = true;
    return true;
}
#endif

bool WriteLauncherConfig(const PortDataLauncherConfig &cfg)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)cfg;
    return false;
#else
    char tmpPath[LAUNCHER_PATH_BUF_BYTES];
    char bakPath[LAUNCHER_PATH_BUF_BYTES];
    if (!FormatLauncherAuxPath(tmpPath, sizeof(tmpPath), ".tmp") ||
        !FormatLauncherAuxPath(bakPath, sizeof(bakPath), ".bak"))
        return false;

    if (cfg.remembered == PORT_DATA_CHOICE_NONE && cfg.oneShot == PORT_DATA_CHOICE_NONE) {
        if (!RemoveIfExists(bakPath))
            return false;
        if (!RemoveIfExists(GTASA_3DS_LAUNCHER_INI_PATH))
            return false;
        RemoveIfExists(tmpPath);
        g_cachedRemembered = PORT_DATA_CHOICE_NONE;
        g_launcherCacheValid = true;
        return true;
    }

    if (!RecoverLauncherConfig(true))
        return false;

    mkdir("sdmc:/3ds", 0755);
    FILE *file = fopen(tmpPath, "wb");
    if (!file)
        return false;

    bool ok = fputs("[Launcher]\n", file) >= 0;
    if (ok && cfg.remembered != PORT_DATA_CHOICE_NONE)
        ok = fprintf(file, "Remembered=%s\n", ChoiceName(cfg.remembered)) > 0;
    if (ok && cfg.oneShot != PORT_DATA_CHOICE_NONE)
        ok = fprintf(file, "OneShot=%s\n", ChoiceName(cfg.oneShot)) > 0;
    if (ok)
        ok = fflush(file) == 0;
    if (ok)
        ok = fsync(fileno(file)) == 0;
    if (fclose(file) != 0)
        ok = false;

    if (!ok) {
        unlink(tmpPath);
        return false;
    }

    bool targetExists = false;
    if (!PathExists(GTASA_3DS_LAUNCHER_INI_PATH, &targetExists)) {
        unlink(tmpPath);
        return false;
    }
    if (targetExists) {
        if (!RemoveIfExists(bakPath) || rename(GTASA_3DS_LAUNCHER_INI_PATH, bakPath) != 0) {
            unlink(tmpPath);
            return false;
        }
    }
    if (rename(tmpPath, GTASA_3DS_LAUNCHER_INI_PATH) != 0) {
        if (targetExists)
            rename(bakPath, GTASA_3DS_LAUNCHER_INI_PATH);
        unlink(tmpPath);
        return false;
    }
    if (targetExists)
        RemoveIfExists(bakPath);

    g_cachedRemembered = cfg.remembered;
    g_launcherCacheValid = true;
    return true;
#endif
}

}  // namespace

const char *PortDataRoot()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_ROOT;
#else
    return g_activePs2 ? GTASA_3DS_PS2_ROOT : GTASA_3DS_ROOT;
#endif
}

const char *PortDataRootPath()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_ROOT_PATH;
#else
    return g_activePs2 ? GTASA_3DS_PS2_ROOT_PATH : GTASA_3DS_ROOT_PATH;
#endif
}

const char *PortDataUserPath()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_USER_PATH;
#else
    return g_activePs2 ? GTASA_3DS_PS2_USER_PATH : GTASA_3DS_USER_PATH;
#endif
}

bool PortDataIsPs2()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return false;
#else
    return g_activePs2;
#endif
}

bool PortDataBothAvailable()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return false;
#else
    return g_bothAvailable;
#endif
}

bool PortDataHasPc()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return false;
#else
    return g_hasPc;
#endif
}

bool PortDataHasPs2()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return false;
#else
    return g_hasPs2;
#endif
}

bool PortDataRootFolderValid(const char *rootPath)
{
    if (!rootPath || !rootPath[0])
        return false;
    struct stat info;
    if (stat(rootPath, &info) != 0 || !S_ISDIR(info.st_mode))
        return false;
    return HasRequiredFile(rootPath, "models", "gta3.img") && HasRequiredFile(rootPath, "data", "gta.dat");
}

void PortDataSetActive(bool isPs2)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)isPs2;
    g_activePs2 = false;
#else
    g_activePs2 = isPs2;
#endif
}

bool PortDataLoadLauncherConfig(PortDataLauncherConfig *out)
{
    if (!out)
        return false;
    out->remembered = PORT_DATA_CHOICE_NONE;
    out->oneShot = PORT_DATA_CHOICE_NONE;
#ifdef GTASA_3DS_SEPARATE_ROOT
    g_cachedRemembered = PORT_DATA_CHOICE_NONE;
    g_launcherCacheValid = true;
    return false;
#else
    return LoadLauncherConfigInternal(out, NULL);
#endif
}

bool PortDataSaveRememberedChoice(PortDataRootChoice choice)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)choice;
    return false;
#else
    PortDataLauncherConfig cfg;
    bool missing = false;
    if (!LoadLauncherConfigInternal(&cfg, &missing) && !missing)
        return false;
    cfg.remembered = choice;
    return WriteLauncherConfig(cfg);
#endif
}

bool PortDataWriteOneShotChoice(PortDataRootChoice choice)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)choice;
    return false;
#else
    PortDataLauncherConfig cfg;
    bool missing = false;
    if (!LoadLauncherConfigInternal(&cfg, &missing) && !missing)
        return false;
    cfg.oneShot = choice;
    return WriteLauncherConfig(cfg);
#endif
}

PortDataRootChoice PortDataGetRememberedChoice()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return PORT_DATA_CHOICE_NONE;
#else
    if (!g_launcherCacheValid) {
        PortDataLauncherConfig cfg;
        PortDataLoadLauncherConfig(&cfg);
    }
    return g_cachedRemembered;
#endif
}

PortDataRootResolution PortDataResolveBoot(bool holdPicker)
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    (void)holdPicker;
    g_activePs2 = false;
    g_hasPc = false;
    g_hasPs2 = false;
    g_bothAvailable = false;
    return PortDataRootFolderValid(GTASA_3DS_ROOT_PATH) ? PORT_DATA_RES_SELECTED : PORT_DATA_RES_NONE_AVAILABLE;
#else
    g_hasPc = PortDataRootFolderValid(GTASA_3DS_ROOT_PATH);
    g_hasPs2 = PortDataRootFolderValid(GTASA_3DS_PS2_ROOT_PATH);
    g_bothAvailable = g_hasPc && g_hasPs2;

    if (g_hasPc && !g_hasPs2) {
        g_activePs2 = false;
        return PORT_DATA_RES_SELECTED;
    }
    if (!g_hasPc && g_hasPs2) {
        g_activePs2 = true;
        return PORT_DATA_RES_SELECTED;
    }
    if (!g_hasPc && !g_hasPs2) {
        g_activePs2 = false;
        return PORT_DATA_RES_NONE_AVAILABLE;
    }

    // Both folders are valid: holding the picker key always overrides stale OneShot state.
    PortDataLauncherConfig cfg;
    PortDataLoadLauncherConfig(&cfg);
    if (holdPicker) {
        if (cfg.oneShot != PORT_DATA_CHOICE_NONE) {
            cfg.oneShot = PORT_DATA_CHOICE_NONE;
            WriteLauncherConfig(cfg);
        }
        g_activePs2 = (cfg.remembered == PORT_DATA_CHOICE_PS2);
        return PORT_DATA_RES_PICKER_REQUIRED;
    }
    if (cfg.oneShot != PORT_DATA_CHOICE_NONE) {
        const PortDataRootChoice target = cfg.oneShot;
        cfg.oneShot = PORT_DATA_CHOICE_NONE;
        WriteLauncherConfig(cfg);
        g_activePs2 = (target == PORT_DATA_CHOICE_PS2);
        return PORT_DATA_RES_SELECTED;
    }
    if (cfg.remembered != PORT_DATA_CHOICE_NONE) {
        g_activePs2 = (cfg.remembered == PORT_DATA_CHOICE_PS2);
        return PORT_DATA_RES_SELECTED;
    }
    g_activePs2 = false;
    return PORT_DATA_RES_PICKER_REQUIRED;
#endif
}

void PortDataResetForTest()
{
    g_activePs2 = false;
    g_hasPc = false;
    g_hasPs2 = false;
    g_bothAvailable = false;
    g_launcherCacheValid = false;
    g_cachedRemembered = PORT_DATA_CHOICE_NONE;
}

const char *PortColCacheDir()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_COLCACHE_DIR;
#else
    return g_activePs2 ? (GTASA_3DS_PS2_ROOT_PATH "/cache") : GTASA_3DS_COLCACHE_DIR;
#endif
}

const char *PortColCachePath()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_COLCACHE_PATH;
#else
    return g_activePs2 ? (GTASA_3DS_PS2_ROOT_PATH "/cache/collision.cache") : GTASA_3DS_COLCACHE_PATH;
#endif
}

const char *PortPlayerCacheParent()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_PLAYERCACHE_PARENT;
#else
    return g_activePs2 ? (GTASA_3DS_PS2_ROOT_PATH "/cache") : GTASA_3DS_PLAYERCACHE_PARENT;
#endif
}

const char *PortPlayerCacheDir()
{
#ifdef GTASA_3DS_SEPARATE_ROOT
    return GTASA_3DS_PLAYERCACHE_DIR;
#else
    return g_activePs2 ? (GTASA_3DS_PS2_ROOT_PATH "/cache/player") : GTASA_3DS_PLAYERCACHE_DIR;
#endif
}
