#include "data_root_3ds.h"
#include "loc_3ds.h"
#include "loc_table_3ds.h"

#if defined(__3DS__) && !defined(GTASA_3DS_HOST_TEST)
#include <3ds.h>
#else
#include <pthread.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <string>
#include <vector>

namespace {

const size_t MAX_OVERRIDE_FILE_BYTES = 128u * 1024u;
const int LOC_KEY_COUNT = (int)(sizeof(kLocTable) / sizeof(kLocTable[0]));

const char *const kLanguageCodes[PORT_LOC_LANGUAGE_COUNT] = {
    "en", "fr", "de", "it", "es", "ru", "uk", "pt-br", "pl", "tr",
};

const char *const kPreferenceCodes[PORT_LOC_PREF_COUNT] = {
    "auto", "en", "fr", "de", "it", "es", "ru", "uk", "pt-br", "pl", "tr",
};

const char *const kPreferenceLabelKeys[PORT_LOC_PREF_COUNT] = {
    "val.auto", "lang.en", "lang.fr", "lang.de", "lang.it", "lang.es",
    "lang.ru",  "lang.uk", "lang.pt_br", "lang.pl", "lang.tr",
};

struct OverrideEntry {
    std::string key;
    std::string value;
};

struct LanguageOverrides {
    bool loaded;
    std::vector<OverrideEntry> entries;
};

#if defined(__3DS__) && !defined(GTASA_3DS_HOST_TEST)
// Zero-initialized BSS is an unlocked LightLock in libctru.
LightLock g_locLock;
struct LocLockGuard {
    LocLockGuard() { LightLock_Lock(&g_locLock); }
    ~LocLockGuard() { LightLock_Unlock(&g_locLock); }
};
#else
pthread_mutex_t g_locLock = PTHREAD_MUTEX_INITIALIZER;
struct LocLockGuard {
    LocLockGuard() { pthread_mutex_lock(&g_locLock); }
    ~LocLockGuard() { pthread_mutex_unlock(&g_locLock); }
};
#endif

int g_sortedIndex[LOC_KEY_COUNT > 0 ? LOC_KEY_COUNT : 1];
bool g_indexBuilt = false;

PortLocPreference g_preference = PORT_LOC_PREF_AUTO;
PortLocLanguage g_gameLanguage = PORT_LOC_EN;
PortLocLanguage g_activeLanguage = PORT_LOC_EN;
uint32_t g_revision = 1;

bool g_overrideDirCustom = false;
std::string g_overrideDir;
// Retain loaded overrides per language so active pointers stay valid across switches.
LanguageOverrides g_overridesByLang[PORT_LOC_LANGUAGE_COUNT];

// Stable per-(key, language) buffers for strings rewritten to the active runtime data root.
const int MAX_ROOT_REWRITE_SLOTS = 128;
struct RootRewriteSlot {
    int entryIndex;
    int langIdx;
    char text[512];
};
RootRewriteSlot g_rootRewrites[MAX_ROOT_REWRITE_SLOTS];
int g_rootRewriteCount = 0;
char g_rootRewriteFor[48];

void SyncDefaultOverrideDirLocked()
{
#if defined(PLATFORM_3DS) && !defined(GTASA_3DS_HOST_TEST)
    if (!g_overrideDirCustom)
        g_overrideDir = std::string(PortDataRootPath()) + "/lang";
#endif
}

bool IsRootNameContinuation(char c)
{
    return c == '-' || c == '_' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool IsRootPathBoundary(const char *raw, const char *match, size_t needleLen)
{
    const bool leftOk = (match == raw) ||
                        (!IsRootNameContinuation(match[-1]) && match[-1] != '/' && match[-1] != '\\' &&
                         match[-1] != '.');
    const bool rightOk = !IsRootNameContinuation(match[needleLen]);
    return leftOk && rightOk;
}

const char *RewriteRootPathLocked(int entryIndex, int langIdx, const char *raw)
{
    if (!raw || !raw[0])
        return raw;
    const char *activeRoot = PortDataRoot();
    if (!activeRoot || strcmp(activeRoot, GTASA_3DS_ROOT) == 0)
        return raw;
    const size_t needleLen = strlen(GTASA_3DS_ROOT);
    bool hasMatch = false;
    for (const char *scan = raw; (scan = strstr(scan, GTASA_3DS_ROOT)) != NULL; scan += needleLen) {
        if (IsRootPathBoundary(raw, scan, needleLen)) {
            hasMatch = true;
            break;
        }
    }
    if (!hasMatch)
        return raw;

    if (strcmp(g_rootRewriteFor, activeRoot) != 0) {
        g_rootRewriteCount = 0;
        snprintf(g_rootRewriteFor, sizeof(g_rootRewriteFor), "%s", activeRoot);
    }
    for (int i = 0; i < g_rootRewriteCount; i++) {
        if (g_rootRewrites[i].entryIndex == entryIndex && g_rootRewrites[i].langIdx == langIdx)
            return g_rootRewrites[i].text;
    }
    if (g_rootRewriteCount >= MAX_ROOT_REWRITE_SLOTS)
        return raw;

    const size_t replLen = strlen(activeRoot);
    char candidate[sizeof(g_rootRewrites[0].text)];
    size_t outPos = 0;
    bool truncated = false;
    const char *src = raw;
    while (*src) {
        const char *next = strstr(src, GTASA_3DS_ROOT);
        if (!next) {
            const size_t tail = strlen(src);
            if (tail > sizeof(candidate) - 1 - outPos) {
                truncated = true;
                break;
            }
            memcpy(candidate + outPos, src, tail);
            outPos += tail;
            break;
        }
        const size_t chunk = (size_t)(next - src);
        if (chunk > sizeof(candidate) - 1 - outPos) {
            truncated = true;
            break;
        }
        if (chunk > 0) {
            memcpy(candidate + outPos, src, chunk);
            outPos += chunk;
        }
        const bool boundaryOk = IsRootPathBoundary(raw, next, needleLen);
        const char *insert = boundaryOk ? activeRoot : next;
        const size_t copyLen = boundaryOk ? replLen : needleLen;
        if (copyLen > sizeof(candidate) - 1 - outPos) {
            truncated = true;
            break;
        }
        if (copyLen > 0) {
            memcpy(candidate + outPos, insert, copyLen);
            outPos += copyLen;
        }
        src = next + needleLen;
    }
    if (truncated)
        return raw;
    candidate[outPos] = '\0';

    RootRewriteSlot &slot = g_rootRewrites[g_rootRewriteCount++];
    slot.entryIndex = entryIndex;
    slot.langIdx = langIdx;
    memcpy(slot.text, candidate, outPos + 1);
    return slot.text;
}

#ifdef GTASA_3DS_HOST_TEST
int g_testMaskedLang = -1;
std::string g_testMaskedKey;
#endif

void EnsureIndexBuiltLocked()
{
    if (g_indexBuilt)
        return;
    for (int i = 0; i < LOC_KEY_COUNT; i++)
        g_sortedIndex[i] = i;
    // Insertion sort builds the static key index once with no extra allocations.
    for (int i = 1; i < LOC_KEY_COUNT; i++) {
        const int idx = g_sortedIndex[i];
        const char *key = kLocTable[idx].key;
        int j = i;
        while (j > 0 && strcmp(kLocTable[g_sortedIndex[j - 1]].key, key) > 0) {
            g_sortedIndex[j] = g_sortedIndex[j - 1];
            j--;
        }
        g_sortedIndex[j] = idx;
    }
    g_indexBuilt = true;
}

int FindBuiltInIndexLocked(const char *key)
{
    if (!key || !key[0])
        return -1;
    EnsureIndexBuiltLocked();
    int lo = 0;
    int hi = LOC_KEY_COUNT - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        const int entryIndex = g_sortedIndex[mid];
        const int cmp = strcmp(kLocTable[entryIndex].key, key);
        if (cmp == 0)
            return entryIndex;
        if (cmp < 0)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return -1;
}

const char *FindOverrideValueLocked(int langIdx, const char *key)
{
    if (!key || !key[0] || langIdx < 0 || langIdx >= PORT_LOC_LANGUAGE_COUNT)
        return NULL;
    const std::vector<OverrideEntry> &entries = g_overridesByLang[langIdx].entries;
    if (entries.empty())
        return NULL;
    size_t lo = 0;
    size_t hi = entries.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int cmp = strcmp(entries[mid].key.c_str(), key);
        if (cmp == 0)
            return entries[mid].value.c_str();
        if (cmp < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

void SortAndDeduplicateOverrides(std::vector<OverrideEntry> *entries)
{
    // Stable insertion sort keeps later definitions on duplicate keys so the last line wins.
    for (size_t i = 1; i < entries->size(); i++) {
        OverrideEntry cur = (*entries)[i];
        size_t j = i;
        while (j > 0 && strcmp((*entries)[j - 1].key.c_str(), cur.key.c_str()) > 0) {
            (*entries)[j] = (*entries)[j - 1];
            j--;
        }
        (*entries)[j] = cur;
    }
    size_t out = 0;
    for (size_t i = 0; i < entries->size(); i++) {
        if (out > 0 && (*entries)[out - 1].key == (*entries)[i].key)
            (*entries)[out - 1].value = (*entries)[i].value;
        else
            (*entries)[out++] = (*entries)[i];
    }
    entries->resize(out);
    // Drop keys whose final definition was empty so they fall back to built-in text.
    size_t kept = 0;
    for (size_t i = 0; i < entries->size(); i++) {
        if (!(*entries)[i].value.empty())
            (*entries)[kept++] = (*entries)[i];
    }
    entries->resize(kept);
}

bool IsAsciiSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

std::string UnescapeIniValue(const char *start, size_t len)
{
    std::string result;
    result.reserve(len);
    for (size_t i = 0; i < len; i++) {
        if (start[i] == '\\' && i + 1 < len) {
            const char next = start[i + 1];
            if (next == 'n') {
                result.push_back('\n');
                i++;
                continue;
            }
            if (next == '\\') {
                result.push_back('\\');
                i++;
                continue;
            }
        }
        result.push_back(start[i]);
    }
    return result;
}

void ParseOverridesInto(const char *data, size_t len, std::vector<OverrideEntry> *out)
{
    out->clear();
    if (!data || len == 0)
        return;

    size_t pos = 0;
    // Strip optional UTF-8 byte order mark at the beginning of the buffer.
    if (len >= 3 && (unsigned char)data[0] == 0xEFu && (unsigned char)data[1] == 0xBBu &&
        (unsigned char)data[2] == 0xBFu) {
        pos = 3;
    }

    while (pos < len) {
        size_t lineStart = pos;
        while (pos < len && data[pos] != '\n')
            pos++;
        size_t lineEnd = pos;
        if (pos < len && data[pos] == '\n')
            pos++;

        while (lineStart < lineEnd && IsAsciiSpace(data[lineStart]))
            lineStart++;
        while (lineEnd > lineStart && IsAsciiSpace(data[lineEnd - 1]))
            lineEnd--;
        if (lineStart >= lineEnd)
            continue;

        const char first = data[lineStart];
        if (first == '#' || first == ';' || first == '[')
            continue;

        size_t eq = lineStart;
        while (eq < lineEnd && data[eq] != '=')
            eq++;
        if (eq >= lineEnd)
            continue;

        size_t keyEnd = eq;
        while (keyEnd > lineStart && IsAsciiSpace(data[keyEnd - 1]))
            keyEnd--;
        if (keyEnd <= lineStart)
            continue;

        size_t valStart = eq + 1;
        while (valStart < lineEnd && IsAsciiSpace(data[valStart]))
            valStart++;
        size_t valEnd = lineEnd;
        while (valEnd > valStart && IsAsciiSpace(data[valEnd - 1]))
            valEnd--;

        OverrideEntry entry;
        entry.key.assign(data + lineStart, keyEnd - lineStart);
        if (valEnd > valStart)
            entry.value = UnescapeIniValue(data + valStart, valEnd - valStart);
        out->push_back(entry);
    }

    SortAndDeduplicateOverrides(out);
}

bool LoadOverrideFileLocked(int langIdx, const char *path)
{
    LanguageOverrides &slot = g_overridesByLang[langIdx];
    slot.entries.clear();
    slot.loaded = true;
    g_revision++;
    if (!path || !path[0])
        return false;

    FILE *file = fopen(path, "rb");
    if (!file)
        return false;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    long size = ftell(file);
    if (size < 0 || (size_t)size > MAX_OVERRIDE_FILE_BYTES || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    if (size == 0) {
        fclose(file);
        return true;
    }
    std::vector<char> buf((size_t)size);
    const size_t got = fread(&buf[0], 1, (size_t)size, file);
    fclose(file);
    if (got != (size_t)size)
        return false;
    ParseOverridesInto(&buf[0], got, &slot.entries);
    return true;
}

void EnsureOverridesLoadedLocked(int langIdx)
{
    if (langIdx < 0 || langIdx >= PORT_LOC_LANGUAGE_COUNT)
        return;
    LanguageOverrides &slot = g_overridesByLang[langIdx];
    if (slot.loaded)
        return;
    slot.loaded = true;
    SyncDefaultOverrideDirLocked();
    if (g_overrideDir.empty())
        return;
    std::string path = g_overrideDir;
    if (path[path.size() - 1] != '/')
        path.push_back('/');
    path += PortLocLanguageCode((PortLocLanguage)langIdx);
    path += ".ini";
    LoadOverrideFileLocked(langIdx, path.c_str());
}

PortLocLanguage ComputeActiveLanguageLocked()
{
    if (g_preference == PORT_LOC_PREF_AUTO)
        return g_gameLanguage;
    const int idx = (int)g_preference - 1;
    if (idx >= 0 && idx < PORT_LOC_LANGUAGE_COUNT)
        return (PortLocLanguage)idx;
    return PORT_LOC_EN;
}

void RefreshActiveLanguageLocked(bool forceReload)
{
    EnsureIndexBuiltLocked();
    const PortLocLanguage resolved = ComputeActiveLanguageLocked();
    const bool changed = resolved != g_activeLanguage;
    g_activeLanguage = resolved;
    if (forceReload) {
        for (int i = 0; i < PORT_LOC_LANGUAGE_COUNT; i++) {
            g_overridesByLang[i].entries.clear();
            g_overridesByLang[i].loaded = false;
        }
        EnsureOverridesLoadedLocked((int)resolved);
        g_revision++;
        return;
    }
    EnsureOverridesLoadedLocked((int)resolved);
    if (changed)
        g_revision++;
}

const char *GetForLanguageLocked(PortLocLanguage lang, const char *key)
{
    if (!key)
        return "";
    if (!key[0])
        return key;

    const int langIdx = (lang >= 0 && lang < PORT_LOC_LANGUAGE_COUNT) ? (int)lang : (int)PORT_LOC_EN;
    if (langIdx == (int)g_activeLanguage) {
        EnsureOverridesLoadedLocked(langIdx);
        const char *overrideVal = FindOverrideValueLocked(langIdx, key);
        if (overrideVal && overrideVal[0])
            return overrideVal;
    }

    const int entryIndex = FindBuiltInIndexLocked(key);
    if (entryIndex >= 0) {
        const char *activeVal = kLocTable[entryIndex].text[langIdx];
#ifdef GTASA_3DS_HOST_TEST
        if (langIdx == g_testMaskedLang && !g_testMaskedKey.empty() && strcmp(g_testMaskedKey.c_str(), key) == 0)
            activeVal = NULL;
#endif
        if (activeVal && activeVal[0])
            return RewriteRootPathLocked(entryIndex, langIdx, activeVal);
        const char *enVal = kLocTable[entryIndex].text[PORT_LOC_EN];
#ifdef GTASA_3DS_HOST_TEST
        if (PORT_LOC_EN == g_testMaskedLang && !g_testMaskedKey.empty() && strcmp(g_testMaskedKey.c_str(), key) == 0)
            enVal = NULL;
#endif
        if (enVal && enVal[0])
            return RewriteRootPathLocked(entryIndex, (int)PORT_LOC_EN, enVal);
    }
    return key;
}

}  // namespace

const char *PortLocGetForLanguage(PortLocLanguage lang, const char *key)
{
    LocLockGuard guard;
    return GetForLanguageLocked(lang, key);
}

const char *PortLocGet(const char *key)
{
    LocLockGuard guard;
    return GetForLanguageLocked(g_activeLanguage, key);
}

void PortLocSetPreference(PortLocPreference pref)
{
    LocLockGuard guard;
    if (pref < 0 || pref >= PORT_LOC_PREF_COUNT)
        pref = PORT_LOC_PREF_AUTO;
    const bool prefChanged = pref != g_preference;
    g_preference = pref;
    const PortLocLanguage before = g_activeLanguage;
    RefreshActiveLanguageLocked(false);
    if (prefChanged && g_activeLanguage == before)
        g_revision++;
}

PortLocPreference PortLocGetPreference()
{
    LocLockGuard guard;
    return g_preference;
}

void PortLocCyclePreference(int delta)
{
    PortLocPreference next;
    {
        LocLockGuard guard;
        int step = delta < 0 ? -1 : 1;
        next = (PortLocPreference)(((int)g_preference + step + PORT_LOC_PREF_COUNT) % PORT_LOC_PREF_COUNT);
    }
    PortLocSetPreference(next);
}

bool PortLocParsePreference(const char *code, PortLocPreference *out)
{
    if (!code || !code[0])
        return false;
    while (*code == ' ' || *code == '\t')
        code++;
    size_t len = strlen(code);
    while (len > 0 && (code[len - 1] == ' ' || code[len - 1] == '\t' || code[len - 1] == '\r' || code[len - 1] == '\n'))
        len--;
    if (len == 0)
        return false;
    std::string trimmed(code, len);
    for (size_t i = 0; i < trimmed.size(); i++) {
        if (trimmed[i] == '_')
            trimmed[i] = '-';
    }
    for (int i = 0; i < PORT_LOC_PREF_COUNT; i++) {
        if (strcasecmp(trimmed.c_str(), kPreferenceCodes[i]) == 0) {
            if (out)
                *out = (PortLocPreference)i;
            return true;
        }
    }
    return false;
}

const char *PortLocPreferenceCode(PortLocPreference pref)
{
    if (pref < 0 || pref >= PORT_LOC_PREF_COUNT)
        return kPreferenceCodes[PORT_LOC_PREF_AUTO];
    return kPreferenceCodes[pref];
}

const char *PortLocPreferenceLabel(PortLocPreference pref)
{
    if (pref < 0 || pref >= PORT_LOC_PREF_COUNT)
        pref = PORT_LOC_PREF_AUTO;
    return PortLocGet(kPreferenceLabelKeys[pref]);
}

void PortLocSyncGameLanguage(int gameLanguage)
{
    LocLockGuard guard;
    PortLocLanguage mapped = PORT_LOC_EN;
    if (gameLanguage >= 0 && gameLanguage <= 4)
        mapped = (PortLocLanguage)gameLanguage;
    g_gameLanguage = mapped;
    EnsureIndexBuiltLocked();
    RefreshActiveLanguageLocked(false);
    EnsureOverridesLoadedLocked((int)g_activeLanguage);
}

PortLocLanguage PortLocGetActiveLanguage()
{
    LocLockGuard guard;
    return g_activeLanguage;
}

const char *PortLocLanguageCode(PortLocLanguage lang)
{
    if (lang < 0 || lang >= PORT_LOC_LANGUAGE_COUNT)
        return kLanguageCodes[PORT_LOC_EN];
    return kLanguageCodes[lang];
}

uint32_t PortLocRevision()
{
    LocLockGuard guard;
    return g_revision;
}

void PortLocSetOverrideDir(const char *dir)
{
    LocLockGuard guard;
    g_overrideDirCustom = true;
    g_overrideDir = (dir && dir[0]) ? std::string(dir) : std::string();
    RefreshActiveLanguageLocked(true);
}

const char *PortLocGetOverrideDir()
{
    LocLockGuard guard;
    SyncDefaultOverrideDirLocked();
    return g_overrideDir.c_str();
}

void PortLocRefreshDataRoot()
{
    LocLockGuard guard;
    g_rootRewriteCount = 0;
    g_rootRewriteFor[0] = '\0';
    if (!g_overrideDirCustom) {
        SyncDefaultOverrideDirLocked();
        RefreshActiveLanguageLocked(true);
    } else {
        g_revision++;
    }
}

void PortLocClearOverrides()
{
    LocLockGuard guard;
    LanguageOverrides &slot = g_overridesByLang[(int)g_activeLanguage];
    slot.entries.clear();
    slot.loaded = true;
    g_revision++;
}

bool PortLocLoadOverridesFromMemory(const char *data, size_t len)
{
    LocLockGuard guard;
    LanguageOverrides &slot = g_overridesByLang[(int)g_activeLanguage];
    std::vector<OverrideEntry> parsed;
    ParseOverridesInto(data, len, &parsed);
    slot.entries.swap(parsed);
    slot.loaded = true;
    g_revision++;
    return true;
}

bool PortLocLoadOverrideFile(const char *path)
{
    LocLockGuard guard;
    return LoadOverrideFileLocked((int)g_activeLanguage, path);
}

void PortLocReloadOverrides()
{
    LocLockGuard guard;
    LanguageOverrides &slot = g_overridesByLang[(int)g_activeLanguage];
    slot.entries.clear();
    slot.loaded = false;
    EnsureOverridesLoadedLocked((int)g_activeLanguage);
}

int PortLocOverrideCount()
{
    LocLockGuard guard;
    return (int)g_overridesByLang[(int)g_activeLanguage].entries.size();
}

int PortLocKeyCount()
{
    return LOC_KEY_COUNT;
}

const char *PortLocKeyName(int index)
{
    if (index < 0 || index >= LOC_KEY_COUNT)
        return "";
    return kLocTable[index].key;
}

const char *PortLocBuiltIn(PortLocLanguage lang, int index)
{
    if (index < 0 || index >= LOC_KEY_COUNT || lang < 0 || lang >= PORT_LOC_LANGUAGE_COUNT)
        return "";
    LocLockGuard guard;
    const char *val = kLocTable[index].text[lang];
    return val ? RewriteRootPathLocked(index, (int)lang, val) : "";
}

const char *PortLocBuiltInByKey(PortLocLanguage lang, const char *key)
{
    if (lang < 0 || lang >= PORT_LOC_LANGUAGE_COUNT)
        return "";
    LocLockGuard guard;
    const int idx = FindBuiltInIndexLocked(key);
    if (idx < 0)
        return "";
    const char *val = kLocTable[idx].text[lang];
    return val ? RewriteRootPathLocked(idx, (int)lang, val) : "";
}

#ifdef GTASA_3DS_HOST_TEST
void PortLocSetTestMaskedBuiltIn(int lang, const char *key)
{
    LocLockGuard guard;
    g_testMaskedLang = lang;
    g_testMaskedKey = (key && key[0]) ? std::string(key) : std::string();
}
#endif
