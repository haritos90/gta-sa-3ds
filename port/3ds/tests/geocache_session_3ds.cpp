// Host test of the geometry cache over several starts of the game:
// - damaged slots and entries, power cuts and a full card heal in a later session
// - each session registers, loads and captures models as the streaming does
#include "geocache.h"
#include "geocache_3ds.h"
#include "texcache.h"
#include "texcache_faults.h"

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

typedef std::vector<uint8_t> Bytes;

const int MODELS = 4;
const int FIRST_MODEL = 700;
const uint32_t ENTRY_BYTES = 3000;
const uint32_t SECTOR = TexCache::SECTOR_BYTES;

Bytes directory;
// Checks made at each flush of the cache file to the card
void (*onSync)();
int syncs;

uint32_t SourceSector(int m) { return 100u + (uint32_t)m * 10u; }
uint32_t SourceSectors(int m) { return 3u + (uint32_t)m; }

Bytes ReadAll()
{
    Bytes bytes;
    FILE *file = fopen(PortGeoCachePath(), "rb");
    CHECK(file != NULL);
    if (!file)
        return bytes;
    fseek(file, 0, SEEK_END);
    bytes.resize((size_t)ftell(file));
    fseek(file, 0, SEEK_SET);
    CHECK(fread(&bytes[0], 1, bytes.size(), file) == bytes.size());
    fclose(file);
    return bytes;
}

void WriteAll(const Bytes &bytes, size_t size)
{
    FILE *file = fopen(PortGeoCachePath(), "wb");
    CHECK(file && fwrite(&bytes[0], 1, size, file) == size);
    if (file)
        fclose(file);
}

void MakeDirectory()
{
    directory.assign(8 + MODELS * 32, 0);
    memcpy(&directory[0], "VER2", 4);
    TexCache::Write32(&directory[4], MODELS);
    for (int m = 0; m < MODELS; m++) {
        uint8_t *entry = &directory[8 + m * 32];
        TexCache::Write32(entry, SourceSector(m));
        TexCache::Write16(entry + 4, (uint16_t)SourceSectors(m));
        snprintf((char *)entry + 8, 24, "house_%d.dff", m);
    }
}

void Start()
{
    PortGeoCacheRegisterArchive("MODELS\\GTA3.IMG", 0, &directory[0], (uint32_t)directory.size());
    for (int m = 0; m < MODELS; m++)
        PortGeoCacheRegisterModel(FIRST_MODEL + m, 0, (uint32_t)m, (const char *)&directory[8 + m * 32 + 8],
                                  SourceSector(m), SourceSectors(m));
    PortGeoCacheDirectoriesLoaded();
}

void Quit()
{
    PortGeoCacheShutdown();
}

uint8_t EntryByte(int m, uint32_t i)
{
    return (uint8_t)(m * 41 + i * 7 + i / 251);
}

// Where a model came from in this session
enum Source {
    FROM_CACHE,
    // Its entry was damaged, so the streaming went back to the archive.
    AFTER_DAMAGE,
    FROM_ARCHIVE,
    // The read failed, which the streaming answers with its own retries.
    READ_FAILED,
};

Source Load(int m)
{
    const int model = FIRST_MODEL + m;
    uint32_t sector = 0;
    uint32_t sectors = 0;
    if (!PortGeoCacheGetRemap(model, &sector, &sectors))
        return FROM_ARCHIVE;
    PortGeoCacheMarkRemapped(model);
    Bytes read(sectors * SECTOR);
    if (!PortGeoCacheReadSectors(sector, &read[0], sectors * SECTOR))
        return READ_FAILED;
    uint32_t bytes = 0;
    uint32_t crc = 0;
    CHECK(PortGeoCacheGetEntryMeta(model, &bytes, &crc));
    if (TexCache::Crc32(0, &read[0], bytes) == crc) {
        CHECK(bytes == ENTRY_BYTES);
        for (uint32_t i = 0; i < bytes; i++) {
            if (read[i] != EntryByte(m, i)) {
                CHECK(!"the entry of another model");
                break;
            }
        }
        // A sound entry stays as it is, also when memory for the model is short.
        CHECK(!PortGeoCacheShouldCapture(model));
        PortGeoCacheRecordCachedAtomicLoad(model, 1u, 1u, 1u);
        return FROM_CACHE;
    }
    int image = -1;
    uint32_t sourceSector = 0;
    uint32_t sourceSectors = 0;
    CHECK(PortGeoCacheFallback(model, &image, &sourceSector, &sourceSectors));
    CHECK(image == 0 && sourceSector == SourceSector(m) && sourceSectors == SourceSectors(m));
    CHECK(!PortGeoCacheGetRemap(model, NULL, NULL));
    return AFTER_DAMAGE;
}

// The first draw of a model loaded from its archive; false when the cache doesn't want it.
bool Capture(int m)
{
    if (!PortGeoCacheShouldCapture(FIRST_MODEL + m))
        return false;
    TexCache::Buffer *buffer = PortGeoCacheAllocBuffer();
    uint8_t *data = buffer->Grow(ENTRY_BYTES);
    for (uint32_t i = 0; i < ENTRY_BYTES; i++)
        data[i] = EntryByte(m, i);
    PortGeoCacheEnqueue(FIRST_MODEL + m, buffer);
    return true;
}

GeoCache::Cache Open(FILE **file)
{
    GeoCache::Cache cache;
    GeoCache::Init(&cache);
    *file = fopen(PortGeoCachePath(), "rb");
    CHECK(GeoCache::Open(*file, &cache) == GeoCache::REASON_OK);
    return cache;
}

size_t SlotAt(int m)
{
    FILE *file;
    GeoCache::Cache cache = Open(&file);
    size_t offset = (size_t)cache.header.slotTableSector * SECTOR + (size_t)m * TexCache::SLOT_BYTES;
    GeoCache::Release(&cache);
    fclose(file);
    return offset;
}

TexCache::PackSlot SlotOf(int m)
{
    FILE *file;
    GeoCache::Cache cache = Open(&file);
    TexCache::PackSlot slot;
    CHECK(GeoCache::ReadSlot(file, cache, 0, (uint32_t)m, &slot) == GeoCache::REASON_OK);
    GeoCache::Release(&cache);
    fclose(file);
    return slot;
}

void Flip(size_t offset)
{
    Bytes bytes = ReadAll();
    bytes[offset] ^= 0x10;
    WriteAll(bytes, bytes.size());
}

void DamageEntry(int m)
{
    Bytes bytes = ReadAll();
    bytes[(size_t)SlotOf(m).nativeSector * SECTOR + ENTRY_BYTES / 2] = (uint8_t)~EntryByte(m, ENTRY_BYTES / 2);
    WriteAll(bytes, bytes.size());
}

// A cache with every model, as earlier versions of the game leave it
void Fresh()
{
    remove(PortGeoCachePath());
    Start();
    for (int m = 0; m < MODELS; m++) {
        CHECK(Load(m) == FROM_ARCHIVE);
        CHECK(Capture(m));
    }
    Quit();
    for (int m = 0; m < MODELS; m++)
        CHECK(SlotOf(m).status == 0);
}

void CheckAllCached()
{
    Start();
    for (int m = 0; m < MODELS; m++)
        CHECK(Load(m) == FROM_CACHE);
    Quit();
}

// A sound cache file with the converter version that 1.0.x wrote, 5.0.0
void WriteAsFirstReleases()
{
    Fresh();
    Bytes bytes = ReadAll();
    TexCache::Write16(&bytes[16], 5);
    TexCache::Write16(&bytes[18], 0);
    TexCache::Write16(&bytes[20], 0);
    TexCache::Write32(&bytes[124], TexCache::Crc32(0, &bytes[0], 124));
    WriteAll(bytes, bytes.size());
}

// Entries of the first releases may lack night colours unnoticed, so none of them is used.
void CacheOfFirstReleases()
{
    WriteAsFirstReleases();
    size_t old = ReadAll().size();
    Start();
    CHECK(PortGeoCacheCachedCount() == 0);
    // Only the empty tables are left of the old file.
    size_t empty = ReadAll().size();
    CHECK(empty < old && empty == (size_t)SlotAt(0) + SECTOR);
    for (int m = 0; m < MODELS; m++) {
        CHECK(Load(m) == FROM_ARCHIVE);
        CHECK(Capture(m));
    }
    Quit();

    // The second start changes no byte of the new file.
    Bytes built = ReadAll();
    Start();
    CHECK(PortGeoCacheCachedCount() == (uint32_t)MODELS);
    for (int m = 0; m < MODELS; m++)
        CHECK(Load(m) == FROM_CACHE);
    Quit();
    CHECK(ReadAll() == built);
}

void DamagedSlot()
{
    Fresh();
    Flip(SlotAt(1) + 5);
    Flip(SlotAt(2) + 45);
    Start();
    CHECK(Load(1) == FROM_ARCHIVE && Load(2) == FROM_ARCHIVE);
    CHECK(Load(0) == FROM_CACHE);
    // The first capture must not end the writing for the second one.
    CHECK(Capture(1));
    CHECK(Capture(2));
    Quit();
    CheckAllCached();

    // A slot damaged while the game runs costs that model alone.
    Fresh();
    Flip(SlotAt(0) + 5);
    Flip(SlotAt(3) + 5);
    Start();
    size_t slot = SlotAt(0);
    FILE *file = fopen(PortGeoCachePath(), "r+b");
    fseek(file, (long)slot, SEEK_SET);
    fputc(0x7f, file);
    fclose(file);
    CHECK(Capture(0));
    CHECK(Capture(3));
    Quit();
    Start();
    CHECK(Load(0) == FROM_ARCHIVE && Load(3) == FROM_CACHE);
    CHECK(Capture(0));
    Quit();
    CheckAllCached();
}

void DamagedEntry()
{
    Fresh();
    DamageEntry(2);
    Start();
    CHECK(Load(2) == AFTER_DAMAGE);
    CHECK(Load(0) == FROM_CACHE);
    CHECK(Capture(2));
    // One replacement in a session
    CHECK(!Capture(2));
    Quit();
    CHECK(SlotOf(2).status == 1);
    CheckAllCached();
    CHECK(SlotOf(2).status == 0);
}

void EntryThatNeverHolds()
{
    Fresh();
    int captured = 0;
    size_t size = 0;
    for (int session = 0; session < 4; session++) {
        DamageEntry(1);
        Start();
        CHECK(Load(1) == AFTER_DAMAGE);
        if (Capture(1)) {
            captured++;
        } else {
            size = ReadAll().size();
        }
        Quit();
    }
    CHECK(captured == 3);
    CHECK(size && ReadAll().size() == size);
    TexCache::PackSlot givenUp = SlotOf(1);
    CHECK(givenUp.state == TexCache::SLOT_EMPTY && givenUp.status > 3);
    Bytes settled = ReadAll();

    // Fifth, sixth, and later sessions remember the give-up persistently and load straight from the archive.
    for (int session = 4; session < 8; session++) {
        Start();
        CHECK(Load(1) == FROM_ARCHIVE);
        CHECK(!Capture(1));
        for (int m = 0; m < MODELS; m++)
            CHECK(m == 1 || Load(m) == FROM_CACHE);
        Quit();
        CHECK(ReadAll() == settled);
    }
}

void RewriteCountResetsAfterGoodLoad()
{
    Fresh();
    // Passing errors separated by healthy sessions reset the rewrite count and never trigger give-up.
    for (int round = 0; round < 5; round++) {
        DamageEntry(2);
        Start();
        CHECK(Load(2) == AFTER_DAMAGE);
        CHECK(Capture(2));
        Quit();
        CHECK(SlotOf(2).status == 1);

        Start();
        CHECK(Load(2) == FROM_CACHE);
        Quit();
        CHECK(SlotOf(2).status == 0);
    }
    CheckAllCached();
}

unsigned sessionFaultCountdown;
bool sessionFaultAlways;
unsigned sessionFaultStartAfter;
unsigned sessionFaultSeen;

bool SessionFaultHook(size_t)
{
    sessionFaultSeen++;
    if (sessionFaultAlways)
        return true;
    if (sessionFaultStartAfter && sessionFaultSeen >= sessionFaultStartAfter)
        return true;
    return sessionFaultCountdown && --sessionFaultCountdown == 0;
}

void ClearSessionFaults()
{
    texCacheReadFault = NULL;
    texCacheMemoryFault = NULL;
    sessionFaultCountdown = 0;
    sessionFaultAlways = false;
    sessionFaultStartAfter = 0;
    sessionFaultSeen = 0;
}

void StartReadAndAllocFaultsPreserveCache()
{
    Fresh();
    Bytes original = ReadAll();

    // Persistent read error at open disables the cache for the session without altering the file on disk.
    ClearSessionFaults();
    sessionFaultAlways = true;
    texCacheReadFault = SessionFaultHook;
    Start();
    ClearSessionFaults();
    CHECK(PortGeoCacheCachedCount() == 0);
    for (int m = 0; m < MODELS; m++) {
        CHECK(Load(m) == FROM_ARCHIVE);
        CHECK(!Capture(m));
    }
    Quit();
    CHECK(ReadAll() == original);
    CheckAllCached();

    // Single transient read fault during ScanCachedSlots retries once and recovers every cached slot.
    ClearSessionFaults();
    sessionFaultCountdown = 3;  // header (1), section (2), first slot chunk read (3)
    texCacheReadFault = SessionFaultHook;
    Start();
    ClearSessionFaults();
    CHECK(PortGeoCacheCachedCount() == (uint32_t)MODELS);
    for (int m = 0; m < MODELS; m++)
        CHECK(Load(m) == FROM_CACHE);
    Quit();
    CHECK(ReadAll() == original);

    // Persistent read fault during ScanCachedSlots excludes unread models so they are never duplicated.
    ClearSessionFaults();
    sessionFaultStartAfter = 3;
    texCacheReadFault = SessionFaultHook;
    Start();
    ClearSessionFaults();
    CHECK(PortGeoCacheCachedCount() == 0);
    for (int m = 0; m < MODELS; m++) {
        CHECK(Load(m) == FROM_ARCHIVE);
        CHECK(!Capture(m));
    }
    Quit();
    CHECK(ReadAll() == original);
    CheckAllCached();

    // Archive registration OOM must skip opening the cache so the file is not rebuilt as mismatched.
    ClearSessionFaults();
    sessionFaultCountdown = 1;
    texCacheMemoryFault = SessionFaultHook;
    Start();
    ClearSessionFaults();
    CHECK(PortGeoCacheCachedCount() == 0);
    for (int m = 0; m < MODELS; m++) {
        CHECK(Load(m) == FROM_ARCHIVE);
        CHECK(!Capture(m));
    }
    Quit();
    CHECK(ReadAll() == original);
    CheckAllCached();
}

void BatchedSlotClearingAtStart()
{
    Fresh();
    Flip(SlotAt(0) + 5);
    Flip(SlotAt(1) + 5);
    Flip(SlotAt(2) + 5);
    Start();
    CHECK(Load(0) == FROM_ARCHIVE && Load(1) == FROM_ARCHIVE && Load(2) == FROM_ARCHIVE);
    CHECK(Load(3) == FROM_CACHE);
    CHECK(Capture(0) && Capture(1) && Capture(2));
    Quit();
    CheckAllCached();
}

// The file ends inside the last entry, in the middle of a sector.
void FileCutShort()
{
    Fresh();
    Bytes whole = ReadAll();
    size_t last = (size_t)SlotOf(MODELS - 1).nativeSector * SECTOR;
    for (size_t size = last; size < last + ENTRY_BYTES; size += 97) {
        WriteAll(whole, size);
        Start();
        CHECK(Load(MODELS - 1) == FROM_ARCHIVE);
        CHECK(Load(0) == FROM_CACHE);
        CHECK(Capture(MODELS - 1));
        Quit();
        CheckAllCached();
    }

    // Two entries are lost and one is stored in their place; the other keeps no slot into it.
    WriteAll(whole, (size_t)SlotOf(MODELS - 2).nativeSector * SECTOR);
    Start();
    CHECK(Load(MODELS - 1) == FROM_ARCHIVE && Load(MODELS - 2) == FROM_ARCHIVE);
    CHECK(Capture(MODELS - 1));
    Quit();
    Start();
    CHECK(Load(MODELS - 1) == FROM_CACHE && Load(MODELS - 2) == FROM_ARCHIVE);
    CHECK(Capture(MODELS - 2));
    Quit();
    CheckAllCached();
}

size_t oldSlotAt;
Bytes oldSlot;

// A replaced entry is on the card while the slot still holds the old one.
void EntryBeforeSlot()
{
    Bytes now = ReadAll();
    CHECK(memcmp(&now[oldSlotAt], &oldSlot[0], oldSlot.size()) == 0);
    bool entry = now.size() >= ENTRY_BYTES;
    const uint8_t *data = entry ? &now[now.size() - TexCache::SECTOR_BYTES * 2] : NULL;
    for (uint32_t i = 0; entry && i < ENTRY_BYTES; i++)
        entry = data[i] == EntryByte(1, i);
    CHECK(entry);
}

void PowerCutInRewrite()
{
    Fresh();
    DamageEntry(1);
    Bytes before = ReadAll();
    oldSlotAt = SlotAt(1);
    oldSlot.assign(before.begin() + oldSlotAt, before.begin() + oldSlotAt + TexCache::SLOT_BYTES);
    Start();
    CHECK(Load(1) == AFTER_DAMAGE);
    onSync = EntryBeforeSlot;
    syncs = 0;
    CHECK(Capture(1));
    CHECK(syncs == 1);
    onSync = NULL;
    Quit();
    Bytes after = ReadAll();
    CHECK(after.size() == before.size() + 2 * SECTOR);

    // First the entry grows at the end, then the slot changes in place.
    std::vector<Bytes> cuts;
    for (size_t size = before.size(); size <= after.size(); size += size + 97 < after.size() ? 97 : 1) {
        if (size > before.size() + ENTRY_BYTES + 200 && size + 200 < after.size())
            continue;
        Bytes cut(before);
        cut.insert(cut.end(), after.begin() + before.size(), after.begin() + size);
        cuts.push_back(cut);
    }
    for (size_t written = 1; written < TexCache::SLOT_BYTES; written++) {
        Bytes cut(before);
        cut.insert(cut.end(), after.begin() + before.size(), after.end());
        memcpy(&cut[oldSlotAt], &after[oldSlotAt], written);
        cuts.push_back(cut);
        // A card that lost the entry but kept the slot
        Bytes lost(before);
        memcpy(&lost[oldSlotAt], &after[oldSlotAt], TexCache::SLOT_BYTES);
        lost.insert(lost.end(), after.begin() + before.size(), after.begin() + before.size() + written * 48);
        cuts.push_back(lost);
    }
    for (size_t i = 0; i < cuts.size(); i++) {
        WriteAll(cuts[i], cuts[i].size());
        Start();
        Source source = Load(1);
        CHECK(source == AFTER_DAMAGE || source == FROM_ARCHIVE);
        CHECK(Load(0) == FROM_CACHE && Load(2) == FROM_CACHE && Load(3) == FROM_CACHE);
        CHECK(Capture(1));
        Quit();
        CheckAllCached();
    }
    WriteAll(after, after.size());
    CheckAllCached();
}

void FullCardInRewrite()
{
    signal(SIGXFSZ, SIG_IGN);
    struct rlimit unlimited;
    getrlimit(RLIMIT_FSIZE, &unlimited);
    Fresh();
    DamageEntry(1);
    Flip(SlotAt(2) + 5);
    size_t size = ReadAll().size();
    for (size_t room = 0; room < 2 * SECTOR; room += 499) {
        struct rlimit full = unlimited;
        full.rlim_cur = size + room;
        CHECK(setrlimit(RLIMIT_FSIZE, &full) == 0);
        Start();
        CHECK(Load(1) == AFTER_DAMAGE);
        CHECK(Load(0) == FROM_CACHE);
        CHECK(Capture(1));
        // The writing ends for this session.
        CHECK(!Capture(2));
        Quit();
        CHECK(setrlimit(RLIMIT_FSIZE, &unlimited) == 0);
        CHECK(SlotOf(1).status == 0);
        size = ReadAll().size();
    }
    // With room again both are replaced.
    Start();
    CHECK(Load(1) == AFTER_DAMAGE);
    CHECK(Capture(1) && Capture(2));
    Quit();
    CheckAllCached();
}

void UnreadableSectorFallsBackAndRebuilds()
{
    Fresh();
    uint32_t oldSector = SlotOf(2).nativeSector;

    // Repeated sector read failures leave the read handle usable for other cached entries.
    Start();
    ClearSessionFaults();
    sessionFaultAlways = true;
    texCacheReadFault = SessionFaultHook;
    for (int attempt = 0; attempt < 8; attempt++)
        CHECK(Load(2) == READ_FAILED);
    ClearSessionFaults();
    CHECK(Load(0) == FROM_CACHE);

    // Falling back restores the archive slot and captures a fresh replacement entry.
    int image = -1;
    uint32_t sourceSector = 0;
    uint32_t sourceSectors = 0;
    CHECK(PortGeoCacheFallback(FIRST_MODEL + 2, &image, &sourceSector, &sourceSectors));
    CHECK(image == 0 && sourceSector == SourceSector(2) && sourceSectors == SourceSectors(2));
    CHECK(!PortGeoCacheIsRemapped(FIRST_MODEL + 2));
    CHECK(!PortGeoCacheGetRemap(FIRST_MODEL + 2, NULL, NULL));
    CHECK(Load(2) == FROM_ARCHIVE);
    CHECK(Capture(2));
    CHECK(!Capture(2));
    Quit();

    TexCache::PackSlot rebuilt = SlotOf(2);
    CHECK(rebuilt.state == TexCache::SLOT_CONVERTED && rebuilt.status == 1 && rebuilt.nativeSector != oldSector);
    CheckAllCached();
    CHECK(SlotOf(2).status == 0);

    // Persistent unreadable sectors give up after three rewrites and stay on the archive.
    Fresh();
    int captured = 0;
    size_t settledSize = 0;
    for (int session = 0; session < 4; session++) {
        Start();
        ClearSessionFaults();
        sessionFaultAlways = true;
        texCacheReadFault = SessionFaultHook;
        CHECK(Load(1) == READ_FAILED);
        ClearSessionFaults();
        CHECK(PortGeoCacheFallback(FIRST_MODEL + 1, &image, &sourceSector, &sourceSectors));
        CHECK(image == 0 && sourceSector == SourceSector(1) && sourceSectors == SourceSectors(1));
        if (Capture(1))
            captured++;
        else
            settledSize = ReadAll().size();
        Quit();
    }
    CHECK(captured == 3);
    CHECK(settledSize != 0 && ReadAll().size() == settledSize);
    TexCache::PackSlot givenUp = SlotOf(1);
    CHECK(givenUp.state == TexCache::SLOT_EMPTY && givenUp.status > 3);

    Start();
    CHECK(Load(1) == FROM_ARCHIVE);
    CHECK(!Capture(1));
    CHECK(Load(0) == FROM_CACHE);
    Quit();
}

void AlphaOverrideStack()
{
    int geomA = 1, geomB = 2;
    const uint8_t saved[] = {255, 180};
    CHECK(!PortGeoCacheHasAlphaOverride(&geomA));
    CHECK(PortGeoCacheAlphaOverride(&geomA) == -1);

    // Unmutated fade override reports fade alpha while preserving original geometry flags and alphas.
    PortGeoCachePushFadeAlpha(&geomA, 0x123u, 96);
    CHECK(PortGeoCacheHasAlphaOverride(&geomA));
    CHECK(!PortGeoCacheHasAlphaOverride(&geomB));
    CHECK(PortGeoCacheAlphaOverride(&geomA) == 96);
    CHECK(PortGeoCacheEffectiveGeometryFlags(&geomA, 0x999u) == 0x123u);
    CHECK(PortGeoCacheEffectiveMaterialAlpha(&geomA, 0, 210) == 210);

    // Nested material-mutating override returns -1 for fade alpha and restores saved material alphas.
    PortGeoCachePushAlphaOverride(&geomB, 0x456u, saved, 2);
    CHECK(PortGeoCacheHasAlphaOverride(&geomB));
    CHECK(PortGeoCacheAlphaOverride(&geomB) == -1);
    CHECK(PortGeoCacheEffectiveGeometryFlags(&geomB, 0x999u) == 0x456u);
    CHECK(PortGeoCacheEffectiveMaterialAlpha(&geomB, 1, 40) == 180);
    PortGeoCachePopAlphaOverride();

    // Outer unmutated fade override remains active after popping the inner entry.
    CHECK(PortGeoCacheAlphaOverride(&geomA) == 96);
    PortGeoCachePopAlphaOverride();
    CHECK(!PortGeoCacheHasAlphaOverride(&geomA));
    CHECK(PortGeoCacheAlphaOverride(&geomA) == -1);
}

}  // namespace

void PortCdStreamRegisterDelegate(const char *, PortCdStreamDelegateReadFn) {}

// Takes the place of the C library's call for the cache's own flushes
extern "C" int fsync(int)
{
    syncs++;
    if (onSync)
        onSync();
    return 0;
}

int main(int argc, char **argv)
{
    std::string dir = argc > 1 ? argv[1] : "geocache-session-work";
    mkdir(dir.c_str(), 0755);
    if (chdir(dir.c_str()) != 0) {
        printf("no work directory %s\n", dir.c_str());
        return 1;
    }
    // The console's absolute paths are relative ones here.
    mkdir("sdmc:", 0755);
    mkdir("sdmc:/3ds", 0755);
    MakeDirectory();
    Fresh();
    CheckAllCached();
    CacheOfFirstReleases();
    DamagedSlot();
    DamagedEntry();
    EntryThatNeverHolds();
    RewriteCountResetsAfterGoodLoad();
    StartReadAndAllocFaultsPreserveCache();
    BatchedSlotClearingAtStart();
    FileCutShort();
    PowerCutInRewrite();
    FullCardInRewrite();
    UnreadableSectorFallsBackAndRebuilds();
    AlphaOverrideStack();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all geometry cache session checks passed\n");
    return 0;
}
