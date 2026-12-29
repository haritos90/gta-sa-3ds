// Stream pre-converted native ETC1 textures from the texture cache:
// - IMG dictionaries stream from the cache image
// - loose dictionaries open the cache file
// - textures load into ETC rasters unchanged

#include "texcache.h"

#include <3ds.h>

#include <rwcore.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform/platform.h"
#include "counters_3ds.h"
#include "data_root_3ds.h"
#include "decoded_tex_3ds.h"
#include "diagnostics_3ds.h"
#include "memory_3ds.h"
#include "paths_3ds.h"
#ifdef GTASA_3DS_TEST_HARNESS
#include "radar_upscale_3ds.h"
#endif
#include "startup_3ds.h"
#include "stream_counters_3ds.h"
#include "texcache_3ds.h"
#include "texcache_generate_3ds.h"
#include "texcache_reader_3ds.h"
#include "texrefill_3ds.h"
#include "world_texture_3ds.h"
#include "IOP/cdstream/CdStream.h"
#include "Core/ModelIds.h"
#include "ModelInfo/AtomicModelInfo.h"
#include "ModelInfo/ModelInfo.h"
#include "Renderer/Streaming.h"
#include "RwStuff/TxdStore.h"

namespace {

const char CACHE_PATH_LONGEST[] = GTASA_3DS_ROOT_PATH "/texcache/textures.cache";
const char CACHE_PATH_PS2_LONGEST[] = GTASA_3DS_PS2_ROOT_PATH "/texcache/textures.cache";
const unsigned MAX_REPORTS = 64;
const u64 PROGRESS_INTERVAL_MS = 10000;
const uint32_t MAX_SECTIONS = 4096;
const int REFILL_CHANNEL = 2;
const unsigned TXD_STACK_MAX = 4;
const int TXD_PARENTS_MAX = 8;

// Verify both compiled root and PS2 texture cache paths fit inside CStreamingFile::m_name.
typedef char CachePathFits[sizeof(CACHE_PATH_LONGEST) <= sizeof(((CStreamingFile *)0)->m_name) ? 1 : -1]
    __attribute__((unused));
typedef char CachePathPs2Fits[sizeof(CACHE_PATH_PS2_LONGEST) <= sizeof(((CStreamingFile *)0)->m_name) ? 1 : -1]
    __attribute__((unused));

void BuildDataPrefix(char *out, size_t outSize)
{
    snprintf(out, outSize, "%s/", PortDataRootPath());
}

bool tablesSuspended;
bool tablesTried;
bool imageTried;
int32_t cacheImage = -1;
TexCache::PackHeader header;
TexCache::PackSection *sections;
TexCache::PackSlot *firstSlots;
uint32_t sectionCount;
// Entries beyond the data are read from their sources:
// - the file's size at opening, or the part a stopped copy left
uint64_t cacheDataBytes;

// Place of a remapped dictionary in its archive, by dictionary slot:
// - allocated with the cache image, 8 bytes a slot, 40 KB
// - zero sectors: not read from the cache
struct ArchivePlace {
    uint32_t sector;
    uint16_t sectors;
    uint8_t image;
};
ArchivePlace *archivePlaces;

FILE *tableFile;
int currentSection = -1;
bool sectionLoaded;
TexCache::PackSlot *slots;
uint32_t slotCount;
uint32_t largestNative;

unsigned imgHits, imgFallbacks, looseHits, looseFallbacks;
unsigned cacheTextures, cacheDegraded, decodedTextures, failedTextures;
unsigned long long cacheBytes;
unsigned reports;
u64 lastProgress;
// Fixed-size hash set prevents heap growth from loose fallback reporting.
uint64_t reportedLooseHashes[MAX_REPORTS];
unsigned reportedLooseCount;
// Loose dictionary stream handle and whether it retains mipmaps.
RwStream *looseStream;
FILE *looseFile;
bool looseMipmaps;
// Stream of a game file whose dictionary the cache should hold but does not
RwStream *missedStream;
FILE *missedFile;

struct TxdBufferFrame {
    const void *buffer;
    uint32_t cdPosn;
    bool world;
};
TxdBufferFrame txdStack[TXD_STACK_MAX];
unsigned txdStackDepth;
const void *activeTxdBuffer;
uint32_t activeTxdCdPosn;
bool activeTxdWorld;
PortWorldDictionaries<TXDSTORE_SIZE> worldDictionaries;

PortTexRefillQueue refillQueue;
PortTexRefillBatch refillBatch;
PortTexRefillState batchState;
uint8_t *reusableStagingBuf;
size_t reusableStagingCap;
uint8_t *stagingBuf;
bool havePressure;
uint64_t lastPressureUs;
bool haveEvictStall;
uint64_t lastEvictStallUs;
bool episodeActive;
unsigned episodeRefilled;
unsigned long long episodeBytes;
unsigned totalRefilled;
unsigned long long totalRefilledBytes;

uint64_t NowUs()
{
    u64 ticks = svcGetSystemTick();
    return (ticks / SYSCLOCK_ARM11) * 1000000ULL + ((ticks % SYSCLOCK_ARM11) * 1000000ULL) / SYSCLOCK_ARM11;
}

PortTexRefillQueue &EnsureRefillQueue()
{
    if (!refillQueue.nextSeq)
        refillQueue.Init();
    return refillQueue;
}

void OnRefillSlotMoved(void *raster, int32_t slot, void *)
{
    PortRenderSetRasterRefillSlot((RwRaster *)raster, slot);
}

void OnRefillGiveUp(void *raster, void *)
{
    PortRenderSetRasterRefillSlot((RwRaster *)raster, -1);
}

void CloseEpisode()
{
    if (!episodeActive)
        return;
    char detail[176];
    snprintf(detail, sizeof(detail), "done refilled=%u bytes=%lu substitutedNow=%u dropped=%u unrefillable=%u gaveUp=%u",
             episodeRefilled, (unsigned long)episodeBytes, (unsigned)PortRenderSubstitutedNow(),
             (unsigned)refillQueue.droppedFull, (unsigned)refillQueue.unrefillable, (unsigned)refillQueue.gaveUp);
    PortDiagEvent("texture refill", detail);
    episodeActive = false;
}

void ReleaseActiveStaging()
{
    if (stagingBuf && stagingBuf != reusableStagingBuf)
        free(stagingBuf);
    stagingBuf = NULL;
}

void AbortBatch(bool notePressure)
{
    ReleaseActiveStaging();
    batchState = PORT_TEXREFILL_IDLE;
    refillBatch.count = 0;
    refillBatch.cursor = 0;
    if (notePressure)
        PortTexCacheNotePressure();
}

void Report(const char *event, const char *source, const char *entry, const char *reason)
{
    if (reports > MAX_REPORTS)
        return;
    char detail[192];
    if (reports++ == MAX_REPORTS)
        snprintf(detail, sizeof(detail), "further reports are counted only");
    else
        snprintf(detail, sizeof(detail), "%s %s: %s", source, entry, reason);
    PortDiagEvent(event, detail);
}

#ifdef GTASA_3DS_RUN_REPORTS
void LogTotals(const char *stage, bool periodic)
{
    char detail[240];
    snprintf(detail, sizeof(detail),
             "%simg hit=%u fallback=%u; loose hit=%u fallback=%u; textures cache=%u (%lu KiB, %u degraded) "
             "decoded=%u failed=%u",
             stage, imgHits, imgFallbacks, looseHits, looseFallbacks, cacheTextures,
             (unsigned long)(cacheBytes / 1024), cacheDegraded, decodedTextures, failedTextures);
    // Batch periodic totals instead of flushing individual diagnostic events.
    if (periodic)
        PortDiagReport("texcache", detail);
    else
        PortDiagEvent("texcache", detail);
}
#else
void LogTotals(const char *, bool) {}
#endif

void Progress(bool force)
{
#ifdef GTASA_3DS_RUN_REPORTS
    u64 now = osGetTime();
    if (!force && lastProgress && now - lastProgress < PROGRESS_INTERVAL_MS)
        return;
    lastProgress = now;
    LogTotals("", true);
    PortMemoryReport("texcache");
#else
    (void)force;
#endif
}

bool ReadAt(FILE *file, uint64_t offset, void *data, size_t bytes)
{
    if (offset > 0x7fffffffu - bytes || fseek(file, (long)offset, SEEK_SET) != 0)
        return false;
    return fread(data, 1, bytes, file) == bytes;
}

void FreeSlots()
{
    free(slots);
    slots = NULL;
    slotCount = 0;
}

void FreeTables()
{
    FreeSlots();
    free(sections);
    free(firstSlots);
    sections = NULL;
    firstSlots = NULL;
    sectionCount = 0;
}

// Reads count slot records from index
int ReadSlots(FILE *file, uint32_t first, uint32_t count, TexCache::PackSlot *output)
{
    if (first > header.slotCount || count > header.slotCount - first)
        return TexCache::ERR_RANGE;
    uint8_t *raw = (uint8_t *)malloc((size_t)count * TexCache::SLOT_BYTES + 1);
    if (!raw)
        return TexCache::ERR_MEMORY;
    uint64_t offset = (uint64_t)header.slotTableSector * TexCache::SECTOR_BYTES + (uint64_t)first * TexCache::SLOT_BYTES;
    int status = ReadAt(file, offset, raw, (size_t)count * TexCache::SLOT_BYTES) ? TexCache::OK : TexCache::ERR_TRUNCATED;
    for (uint32_t i = 0; i < count && status == TexCache::OK; i++)
        status = TexCache::ReadSlot(raw + i * TexCache::SLOT_BYTES, &output[i]);
    free(raw);
    return status;
}

int LoadSections(FILE *file)
{
    if (!header.sectionCount || header.sectionCount > MAX_SECTIONS)
        return TexCache::ERR_RANGE;
    size_t bytes = (size_t)header.sectionCount * TexCache::SECTION_BYTES;
    uint8_t *raw = (uint8_t *)malloc(bytes);
    sections = (TexCache::PackSection *)calloc(header.sectionCount, sizeof(TexCache::PackSection));
    firstSlots = (TexCache::PackSlot *)calloc(header.sectionCount, sizeof(TexCache::PackSlot));
    if (!raw || !sections || !firstSlots) {
        free(raw);
        return TexCache::ERR_MEMORY;
    }
    sectionCount = header.sectionCount;
    int status = ReadAt(file, (uint64_t)header.sectionTableSector * TexCache::SECTOR_BYTES, raw, bytes)
                     ? TexCache::OK
                     : TexCache::ERR_TRUNCATED;
    for (uint32_t i = 0; i < sectionCount && status == TexCache::OK; i++)
        status = TexCache::ReadSection(raw + i * TexCache::SECTION_BYTES, &sections[i]);
    free(raw);
    // A loose section holds one slot
    for (uint32_t i = 0; i < sectionCount && status == TexCache::OK; i++)
        if (sections[i].kind == TexCache::SECTION_LOOSE && sections[i].slotCount == 1)
            status = ReadSlots(file, sections[i].firstSlot, 1, &firstSlots[i]);
    return status;
}

// Data-file lines end in spaces (CR)
void NormalizeSource(const char *path, char *output, size_t bytes)
{
    TexCache::NormalizePath(path, output, bytes);
    size_t length = strlen(output);
    while (length && (output[length - 1] == ' ' || output[length - 1] == '\t'))
        output[--length] = '\0';
}

int FindSection(const char *path, uint32_t kind)
{
    for (uint32_t i = 0; i < sectionCount; i++)
        if (sections[i].kind == kind && !strcmp(sections[i].path, path))
            return (int)i;
    return -1;
}

// Loads one archive's slots for its directory
bool SelectSection(const char *path)
{
    int index = FindSection(path, TexCache::SECTION_IMG);
    if (sectionLoaded && index == currentSection)
        return slots != NULL;
    FreeSlots();
    currentSection = index;
    sectionLoaded = true;
    if (index < 0) {
        Report("texcache fallback", path, "*", "archive not in the cache");
        return false;
    }
    uint32_t count = sections[index].slotCount;
    TexCache::PackSlot *loaded = (TexCache::PackSlot *)calloc(count ? count : 1, sizeof(TexCache::PackSlot));
    int status = loaded ? ReadSlots(tableFile, sections[index].firstSlot, count, loaded) : TexCache::ERR_MEMORY;
    if (status != TexCache::OK) {
        free(loaded);
        Report("texcache fallback", path, "*", TexCache::StatusText(status));
        return false;
    }
    slots = loaded;
    slotCount = count;
    return true;
}

void JoinCurrentDirectory(const char *path, char *output, size_t outputBytes)
{
    if (!outputBytes)
        return;
    if (strchr(path, ':')) {
        snprintf(output, outputBytes, "%s", path);
        return;
    }
    char cwd[256];
    if (!getcwd(cwd, sizeof(cwd))) {
        snprintf(output, outputBytes, "%s", path);
        return;
    }
    size_t len = strlen(cwd);
    if (len && cwd[len - 1] != '/' && cwd[len - 1] != '\\')
        snprintf(output, outputBytes, "%s/%s", cwd, path);
    else
        snprintf(output, outputBytes, "%s%s", cwd, path);
}

bool MarkLooseReported(const char *relative)
{
    uint64_t hash = TexCache::Fnv1a64(TexCache::FNV_OFFSET, relative, strlen(relative));
    for (unsigned i = 0; i < reportedLooseCount; i++) {
        if (reportedLooseHashes[i] == hash)
            return false;
    }
    if (reportedLooseCount < MAX_REPORTS) {
        reportedLooseHashes[reportedLooseCount++] = hash;
        return true;
    }
    return false;
}

bool LooseFallback(const char *relative, const char *reason)
{
    looseFallbacks++;
    if (MarkLooseReported(relative))
        Report("texcache fallback", relative, "", reason);
    return false;
}

RwBool BufferedTxdClose(void *data)
{
    FILE *file = (FILE *)data;
    if (!file)
        return TRUE;
    if (file == looseFile) {
        looseStream = NULL;
        looseFile = NULL;
        looseMipmaps = false;
    }
    if (file == missedFile) {
        missedStream = NULL;
        missedFile = NULL;
    }
    int result = fclose(file);
    PortReadBufferedEnd(file);
    return result == 0 ? TRUE : FALSE;
}

RwUInt32 BufferedTxdRead(void *data, void *buffer, RwUInt32 length)
{
    FILE *file = (FILE *)data;
    if (!file)
        return 0;
    return (RwUInt32)fread(buffer, 1, length, file);
}

RwBool BufferedTxdSkip(void *data, RwUInt32 offset)
{
    if (offset == 0)
        return TRUE;
    if (offset > 0x7fffffffu)
        return FALSE;
    FILE *file = (FILE *)data;
    if (!file)
        return FALSE;
    // Convert relative skip to SEEK_SET so newlib preserves the 64 KiB read buffer.
    long pos = ftell(file);
    if (pos >= 0) {
        if (pos > 0x7fffffffL || offset > (RwUInt32)(0x7fffffffL - pos))
            return FALSE;
        return fseek(file, pos + (long)offset, SEEK_SET) == 0 ? TRUE : FALSE;
    }
    return fseek(file, (long)offset, SEEK_CUR) == 0 ? TRUE : FALSE;
}

RwStream *OpenBufferedTxdStream(const char *path, uint64_t offset, FILE **outFile = NULL)
{
    if (outFile)
        *outFile = NULL;
    if (offset > 0x7fffffffu)
        return NULL;
    FILE *file = fopen(path, "rb");
    if (!file)
        return NULL;
    PortReadBuffered(file);
    if (offset && fseek(file, (long)offset, SEEK_SET) != 0) {
        fclose(file);
        PortReadBufferedEnd(file);
        return NULL;
    }
    RwStreamCustom custom;
    custom.sfnclose = BufferedTxdClose;
    custom.sfnread = BufferedTxdRead;
    custom.sfnwrite = NULL;
    custom.sfnskip = BufferedTxdSkip;
    custom.data = file;
    RwStream *stream = RwStreamOpen(rwSTREAMCUSTOM, rwSTREAMREAD, &custom);
    if (!stream) {
        fclose(file);
        PortReadBufferedEnd(file);
        return NULL;
    }
    if (outFile)
        *outFile = file;
    return stream;
}

// Tables load on first use
// - the frontend opens loose dictionaries early
// - a missing cache is reported once
bool LoadTables()
{
    // Leave cache tables unloaded without latching while conversion is running.
    if (tablesSuspended)
        return false;
    if (tablesTried)
        return sections != NULL;
    tablesTried = true;
    // Fall back to runtime decoding when texcache-off switch is present.
    if (PortTestTexCacheOffRequested()) {
        PortDiagEvent("texcache unavailable", "texcache-off switch; textures decode");
        return false;
    }
    FILE *file = fopen(PortTexCachePath(), "rb");
    if (!file) {
        char detail[96];
        snprintf(detail, sizeof(detail), "%s errno=%d", PortTexCachePath(), errno);
        PortDiagEvent("texcache unavailable", detail);
        return false;
    }
    PortReadBuffered(file);
    uint8_t raw[TexCache::HEADER_BYTES];
    int status = ReadAt(file, 0, raw, sizeof(raw)) ? TexCache::ReadHeader(raw, sizeof(raw), &header)
                                                   : TexCache::ERR_TRUNCATED;
    struct stat info;
    cacheDataBytes = PortTexCacheCopiedBytes();
    if (!cacheDataBytes)
        cacheDataBytes = fstat(fileno(file), &info) == 0 ? (uint64_t)info.st_size : ~(uint64_t)0;
    if (status == TexCache::OK)
        status = LoadSections(file);
    if (status != TexCache::OK) {
        fclose(file);
        PortReadBufferedEnd(file);
        FreeTables();
        char detail[96];
        snprintf(detail, sizeof(detail), "%s: %s", PortTexCachePath(), TexCache::StatusText(status));
        PortDiagEvent("texcache unavailable", detail);
        return false;
    }
    tableFile = file;
    char detail[160];
    snprintf(detail, sizeof(detail), "sections=%u slots=%u format=%u.%u.%u conversion=%u.%u.%u",
             (unsigned)header.sectionCount, (unsigned)header.slotCount, header.formatMajor, header.formatMinor,
             header.formatPatch, header.conversionMajor, header.conversionMinor, header.conversionPatch);
    PortDiagEvent("texcache open", detail);
    return true;
}

// Entry of a loose dictionary by its file and its path in the cache, or NULL and why not
const TexCache::PackSlot *FindLooseEntry(const char *full, const char *relative, const char **problem)
{
    int index = FindSection(relative, TexCache::SECTION_LOOSE);
    struct stat info;
    if (index < 0)
        *problem = "dictionary not in the cache";
    else if (!PortStatPath(full, &info) || (uint64_t)info.st_size != sections[index].sourceBytes)
        *problem = "stale entry";
    else
        *problem = TexCache::SlotProblem(&firstSlots[index], cacheDataBytes);
    return *problem ? NULL : &firstSlots[index];
}

// Cache stream of a loose dictionary, or NULL
// - missed: the cache should hold the dictionary, and its game file is read instead
RwStream *OpenCachedTxd(const char *path, bool *missed)
{
    *missed = false;
    looseStream = NULL;
    looseFile = NULL;
    looseMipmaps = false;
    if (!LoadTables())
        return NULL;
    char full[384];
    JoinCurrentDirectory(path, full, sizeof(full));
    char normalized[256];
    NormalizeSource(full, normalized, sizeof(normalized));
    char dataPrefix[96];
    BuildDataPrefix(dataPrefix, sizeof(dataPrefix));
    size_t prefix = strlen(dataPrefix);
    if (strncmp(normalized, dataPrefix, prefix) != 0) {
        LooseFallback(normalized, "outside the data directory");
        return NULL;
    }
    const char *relative = normalized + prefix;
    // Decode fonts.txd directly so font atlases keep lossless GPU_A8 and mipmaps.
    if (TexCache::IsExcludedSource(relative) || strcmp(relative, "models/fonts.txd") == 0)
        return NULL;
    *missed = true;
    const char *problem = NULL;
    const TexCache::PackSlot *slot = FindLooseEntry(full, relative, &problem);
    if (!slot) {
        LooseFallback(relative, problem);
        return NULL;
    }
    uint64_t offset = (uint64_t)slot->nativeSector * TexCache::SECTOR_BYTES;
    FILE *file = NULL;
    RwStream *stream = OpenBufferedTxdStream(PortTexCachePath(), offset, &file);
    if (!stream) {
        LooseFallback(relative, "cache open failed");
        return NULL;
    }
    *missed = false;
    looseHits++;
    looseStream = stream;
    looseFile = file;
    looseMipmaps = TexCache::LooseUsesMipmaps(relative);
    return stream;
}

// The cache is open and in use; entries it lacks still decode
// - false for a copy that stopped early
bool CacheActive()
{
    return LoadTables() && (!imageTried || cacheImage > 0) && !PortTexCacheCopiedBytes();
}

// Whether a model stands in the world, by the kind that its item definition gives it:
// - people, vehicles and weapons have kinds of their own
// - the player and objects of cutscenes, and the parts of tuned vehicles, share a kind with map objects
bool IsWorldModel(int index, CBaseModelInfo *info)
{
    if (index == MODEL_CSPLAY || (index >= MODEL_CUTOBJ01 && index <= MODEL_CUTOBJ20))
        return false;
    switch (info->GetModelType()) {
    case MI_TYPE_ATOMIC:
    case MI_TYPE_TIME:
    case MI_TYPE_LOD:
    case MI_TYPE_CLUMP: {
        const CAtomicModelInfo *atomic = info->AsAtomicModelInfoPtr();
        return !atomic || !atomic->GetIsUpgrade();
    }
    default:
        return false;
    }
}

// Whether a stream reads a dictionary of world textures, from the cache or from its archive
bool ReadsWorldDictionary(const RwStream *stream)
{
    // An archive is opened again in place of a damaged entry of the cache.
    return activeTxdWorld && (stream->type == rwSTREAMMEMORY
                                  ? stream->Type.memory.memBlock == (const RwUInt8 *)activeTxdBuffer
                                  : stream == missedStream);
}

int FailTexture(const char *name, const char *reason)
{
    failedTextures++;
    Report("texcache texture failed", name, "", reason);
    return 0;
}

}  // namespace

void PortTexCacheSetSuspended(bool suspended)
{
    tablesSuspended = suspended;
}

void PortTexCacheOpen()
{
    if (imageTried || !LoadTables())
        return;
    imageTried = true;
    int32_t image = CStreaming::AddImageToList(PortTexCachePath(), false);
    // Slot 0 is gta3.img, so 0 means full
    if (image <= 0) {
        PortDiagEvent("texcache image unavailable", "no free streaming image; IMG dictionaries decode");
        return;
    }
    cacheImage = image;
    // Allocate one reusable staging buffer early to avoid runtime heap churn.
    if (!reusableStagingBuf) {
        reusableStagingBuf = (uint8_t *)malloc(GTASA_3DS_TEXREFILL_STAGING_BYTES);
        reusableStagingCap = reusableStagingBuf ? GTASA_3DS_TEXREFILL_STAGING_BYTES : 0;
    }
    archivePlaces = (ArchivePlace *)calloc(TXDSTORE_SIZE, sizeof(ArchivePlace));
    char detail[32];
    snprintf(detail, sizeof(detail), "image=%d", (int)image);
    PortDiagEvent("texcache image", detail);
}

bool PortTexCacheRemap(const char *imagePath, const char *stem, unsigned int posn, unsigned int size, int *image,
                       unsigned int *nativePosn, unsigned int *nativeSize)
{
    if (cacheImage < 0 || !tableFile)
        return false;
#ifdef GTASA_3DS_TEST_HARNESS
    // Upscaled radar map tiles decode from their source archive for sharper street edges.
    if (PORT_RADAR_UPSCALE_DEFAULT && PortIsRadarTileName(stem))
        return false;
#endif
    char path[64];
    NormalizeSource(imagePath, path, sizeof(path));
    if (TexCache::IsExcludedSource(path))
        return false;
    if (!SelectSection(path)) {
        imgFallbacks++;
        return false;
    }
    char name[32];
    snprintf(name, sizeof(name), "%s.txd", stem);
    const TexCache::PackSlot *slot = TexCache::MatchSlot(slots, slotCount, name, posn, size);
    const char *problem = TexCache::SlotProblem(slot, cacheDataBytes);
    if (problem) {
        imgFallbacks++;
        Report("texcache fallback", path, name, problem);
        return false;
    }
    *image = cacheImage;
    *nativePosn = slot->nativeSector;
    *nativeSize = slot->nativeSectors;
    if (slot->nativeSectors > largestNative)
        largestNative = slot->nativeSectors;
    imgHits++;
    return true;
}

void PortTexCacheNoteArchive(int txd, int image, unsigned int posn, unsigned int size)
{
    if (!archivePlaces || txd < 0 || txd >= TXDSTORE_SIZE || size > 0xffff)
        return;
    archivePlaces[txd].sector = posn;
    archivePlaces[txd].sectors = (uint16_t)size;
    archivePlaces[txd].image = (uint8_t)image;
}

bool PortTexCacheIsImage(int image)
{
    return cacheImage >= 0 && image == cacheImage;
}

bool PortTexCacheDictionaryWhole(int txd, const void *data, unsigned int bytes)
{
    return !archivePlaces || txd < 0 || txd >= TXDSTORE_SIZE || !archivePlaces[txd].sectors ||
           TexCache::CheckDictionary((const uint8_t *)data, bytes) == TexCache::OK;
}

bool PortTexCacheLeaveEntry(int txd, int *image, unsigned int *posn, unsigned int *size)
{
    if (!archivePlaces || txd < 0 || txd >= TXDSTORE_SIZE || !archivePlaces[txd].sectors)
        return false;
    ArchivePlace &place = archivePlaces[txd];
    *image = place.image;
    *posn = place.sector;
    *size = place.sectors;
    place.sectors = 0;
    imgHits--;
    imgFallbacks++;
    char slot[16];
    snprintf(slot, sizeof(slot), "txd %d", txd);
    Report("texcache fallback", "read", slot, "blank, damaged or unreadable entry");
    return true;
}

RwStream *PortTexCacheOpenArchive(const char *archive, unsigned int posn)
{
    FILE *file = NULL;
    missedStream = OpenBufferedTxdStream(archive, (uint64_t)posn * TexCache::SECTOR_BYTES, &file);
    missedFile = missedStream ? file : NULL;
    return missedStream;
}

void PortTexCacheDirectoriesLoaded()
{
    if (tableFile) {
        fclose(tableFile);
        PortReadBufferedEnd(tableFile);
        tableFile = NULL;
    }
    FreeSlots();
    if (cacheImage < 0)
        return;
    char detail[96];
    snprintf(detail, sizeof(detail), "img hit=%u fallback=%u largest=%u sectors", imgHits, imgFallbacks,
             (unsigned)largestNative);
    PortDiagEvent("texcache directories", detail);
}

void PortTexCacheFindWorldDictionaries()
{
    for (int i = 0; i < NUM_MODEL_INFOS; i++) {
        CBaseModelInfo *info = CModelInfo::GetModelInfo(i);
        if (!info)
            continue;
        const bool world = IsWorldModel(i, info);
        int txd = info->GetTexDictionary();
        for (int depth = 0; depth < TXD_PARENTS_MAX && txd >= 0 && txd < TXDSTORE_SIZE; depth++) {
            worldDictionaries.Add(txd, world);
            txd = CTxdStore::IsValidSlot(txd) ? CTxdStore::GetParentTxdSlot(txd) : -1;
        }
    }
    char detail[80];
    snprintf(detail, sizeof(detail), "dictionaries=%d side=%u large=%u", worldDictionaries.Count(),
             PORT_WORLD_TEXTURE_SIDE, PORT_WORLD_TEXTURE_LARGE_SIDE);
    PortDiagEvent("world textures", detail);
}

size_t PortTexCachePoolDemand(int txd, int image, const void *data, unsigned int bytes)
{
    const bool cached = PortTexCacheIsImage(image);
    if (cached && worldDictionaries.Holds(txd))
        return PortWorldDictionaryBytes(data, bytes);
    return PortDecodedTexPoolDemand(bytes, cached);
}

// Totals survive the 64-line report cap
void PortTexCacheReport(const char *stage, bool periodic)
{
    char prefix[32];
    snprintf(prefix, sizeof(prefix), "%s ", stage);
    LogTotals(prefix, periodic);
    if (!periodic && strcmp(stage, "shutdown") == 0 &&
        (totalRefilled || refillQueue.count || refillQueue.droppedFull || refillQueue.unrefillable ||
         refillQueue.gaveUp)) {
        char detail[176];
        snprintf(detail, sizeof(detail),
                 "totals refilled=%u bytes=%lu queued=%u substitutedNow=%u dropped=%u unrefillable=%u gaveUp=%u",
                 totalRefilled, (unsigned long)totalRefilledBytes, (unsigned)refillQueue.count,
                 (unsigned)PortRenderSubstitutedNow(), (unsigned)refillQueue.droppedFull,
                 (unsigned)refillQueue.unrefillable, (unsigned)refillQueue.gaveUp);
        PortDiagEvent("texture refill", detail);
    }
}

void PortTexCacheBeginTxdBuffer(const void *buffer, uint32_t cdPosn, int txd)
{
    if (txdStackDepth < TXD_STACK_MAX) {
        txdStack[txdStackDepth].buffer = activeTxdBuffer;
        txdStack[txdStackDepth].cdPosn = activeTxdCdPosn;
        txdStack[txdStackDepth].world = activeTxdWorld;
        txdStackDepth++;
    }
    activeTxdBuffer = buffer;
    activeTxdCdPosn = cdPosn;
    activeTxdWorld = worldDictionaries.Holds(txd);
}

void PortTexCacheEndTxdBuffer()
{
    if (txdStackDepth > 0) {
        txdStackDepth--;
        activeTxdBuffer = txdStack[txdStackDepth].buffer;
        activeTxdCdPosn = txdStack[txdStackDepth].cdPosn;
        activeTxdWorld = txdStack[txdStackDepth].world;
    } else {
        activeTxdBuffer = NULL;
        activeTxdCdPosn = 0;
        activeTxdWorld = false;
    }
}

void PortTexCacheNotePressure()
{
    havePressure = true;
    lastPressureUs = NowUs();
}

void PortTexCacheNoteEvictStall()
{
    haveEvictStall = true;
    lastEvictStallUs = NowUs();
}

void PortTexCacheNoteUnrefillable()
{
    EnsureRefillQueue().unrefillable++;
}

void PortTexCacheForgetSubstituted(RwRaster *raster, int32_t slot)
{
    if (!raster || slot < 0)
        return;
    PortTexRefillQueue &queue = EnsureRefillQueue();
    uint32_t target = (uint32_t)slot;
    if (target >= queue.count || queue.entries[target].raster != raster) {
        int32_t found = queue.FindByRaster(raster);
        if (found < 0)
            return;
        target = (uint32_t)found;
    }
    queue.RemoveSlot(target, OnRefillSlotMoved, NULL);
}

size_t PortTexCacheRefillPoolTarget()
{
    if (refillQueue.count == 0 || batchState != PORT_TEXREFILL_IDLE)
        return 0;
#ifdef GTASA_3DS_TEST_HARNESS
    if (PortMemoryTestPoolHeld())
        return 0;
#endif
    if (PortRenderRefusingEtc())
        return 0;
    uint64_t nowUs = NowUs();
    if (PortTexRefillPressureCooldownActive(havePressure, lastPressureUs, nowUs) ||
        PortTexRefillPressureCooldownActive(haveEvictStall, lastEvictStallUs, nowUs))
        return 0;
    if (CdStreamGetStatus(REFILL_CHANNEL) != 0)
        return 0;
    PortMemoryUsage memUsage;
    PortMemoryGetUsage(&memUsage);
    size_t heapAvail = PortTexRefillHeapAvailable(memUsage.freeHeap);
    size_t poolAvail = PortTexRefillPoolAvailable(PortMemoryTexturePoolFree(), GTASA_3DS_TEXTURE_POOL_RESERVE);
    return PortTexRefillPoolTargetBytes(refillQueue, poolAvail, heapAvail);
}

void PortTexCacheRefillStep(uint32_t deadlineUs)
{
    // Return immediately in one branch when nothing is queued, reading, or active.
    if (!episodeActive && refillQueue.count == 0 && batchState == PORT_TEXREFILL_IDLE)
        return;

    if (batchState == PORT_TEXREFILL_READING) {
        int status = CdStreamGetStatus(REFILL_CHANNEL);
        if (status == CDSTREAM_STATUS_READING || status == CDSTREAM_STATUS_QUEUED)
            return;
        if (status != 0) {
            PortTexRefillNoteBatchFailed(refillQueue, refillBatch, 0, 0, OnRefillSlotMoved, OnRefillGiveUp, NULL);
            AbortBatch(true);
            if (refillQueue.count == 0 && episodeActive)
                CloseEpisode();
            return;
        }
        batchState = PORT_TEXREFILL_APPLYING;
        refillBatch.cursor = 0;
    }

    if (batchState == PORT_TEXREFILL_APPLYING) {
        while (refillBatch.cursor < refillBatch.count && PortTexRefillTimeLeft(deadlineUs, PortStreamUs())) {
            const PortTexRefillEntry &item = refillBatch.items[refillBatch.cursor];
            uint32_t hintSlot = refillBatch.itemSlots[refillBatch.cursor];
            int32_t queueSlot = refillQueue.FindSlot(item.raster, item.seq, hintSlot);
            if (queueSlot < 0) {
                refillBatch.cursor++;
                continue;
            }
            uint64_t nowUs = NowUs();
            if (!PortTexRefillCanApply(PortMemoryTexturePoolFree(), GTASA_3DS_TEXTURE_POOL_RESERVE, item.bytes,
                                       PortRenderRefusingEtc(), havePressure, lastPressureUs, nowUs)) {
                AbortBatch(true);
                return;
            }
            size_t offset = 0;
            if (!stagingBuf || !PortTexRefillItemOffset(refillBatch, item, &offset)) {
                refillQueue.NoteAttemptFailed((uint32_t)queueSlot, OnRefillSlotMoved, OnRefillGiveUp, NULL);
                AbortBatch(true);
                if (refillQueue.count == 0 && episodeActive)
                    CloseEpisode();
                return;
            }
            bool alpha = (item.flags & PORT_TEXREFILL_FLAG_ALPHA) != 0;
            bool etc1a4 = (item.flags & PORT_TEXREFILL_FLAG_ETC1A4) != 0;
            if (!Port3dsRefillEtcRaster((RwRaster *)item.raster, item.width, item.height, item.levels, alpha, etc1a4,
                                        stagingBuf + offset, item.bytes)) {
                refillQueue.NoteAttemptFailed((uint32_t)queueSlot, OnRefillSlotMoved, OnRefillGiveUp, NULL);
                AbortBatch(true);
                if (refillQueue.count == 0 && episodeActive)
                    CloseEpisode();
                return;
            }
            refillQueue.RemoveSlot((uint32_t)queueSlot, OnRefillSlotMoved, NULL);
            refillBatch.cursor++;
            episodeRefilled++;
            episodeBytes += item.bytes;
            totalRefilled++;
            totalRefilledBytes += item.bytes;
        }
        if (refillBatch.cursor < refillBatch.count)
            return;
        ReleaseActiveStaging();
        batchState = PORT_TEXREFILL_IDLE;
        if (refillQueue.count == 0 && episodeActive)
            CloseEpisode();
        return;
    }

    if (refillQueue.count == 0) {
        if (episodeActive)
            CloseEpisode();
        return;
    }
    if (!PortTexRefillTimeLeft(deadlineUs, PortStreamUs()))
        return;
    uint64_t nowUs = NowUs();
    if (PortRenderRefusingEtc() || PortTexRefillPressureCooldownActive(havePressure, lastPressureUs, nowUs))
        return;
    if (CdStreamGetStatus(REFILL_CHANNEL) != 0)
        return;
    size_t poolAvail = PortTexRefillPoolAvailable(PortMemoryTexturePoolFree(), GTASA_3DS_TEXTURE_POOL_RESERVE);
    if (poolAvail == 0)
        return;
    PortMemoryUsage memUsage;
    PortMemoryGetUsage(&memUsage);
    size_t heapAvail = PortTexRefillHeapAvailable(memUsage.freeHeap);
    if (!PortTexRefillBuildBatch(refillQueue, poolAvail, heapAvail, &refillBatch))
        return;
    if (!PortTexRefillCanStartRead(0, memUsage.freeHeap, refillBatch.readBytes, false, havePressure, lastPressureUs,
                                   nowUs))
        return;
    size_t shortfallBytes = 0;
    if (!PortTexRefillLinearReady(refillBatch, PortMemoryLinearCanAlloc, PortRenderReleaseDeferred, &shortfallBytes)) {
        if (shortfallBytes)
            PortMemoryLinearShortfall(shortfallBytes);
        PortTexRefillNoteBatchFailed(refillQueue, refillBatch, 0, shortfallBytes, OnRefillSlotMoved, OnRefillGiveUp,
                                     NULL);
        PortTexCacheNotePressure();
        if (refillQueue.count == 0 && episodeActive)
            CloseEpisode();
        return;
    }
    if (reusableStagingBuf && PortTexRefillFitsReusableStaging(refillBatch, reusableStagingCap)) {
        stagingBuf = reusableStagingBuf;
    } else {
        stagingBuf = (uint8_t *)malloc(refillBatch.readBytes);
        if (!stagingBuf) {
            PortTexRefillNoteBatchFailed(refillQueue, refillBatch, 0, 0, OnRefillSlotMoved, OnRefillGiveUp, NULL);
            PortTexCacheNotePressure();
            if (refillQueue.count == 0 && episodeActive)
                CloseEpisode();
            return;
        }
    }
    if (!episodeActive) {
        episodeActive = true;
        episodeRefilled = 0;
        episodeBytes = 0;
        char detail[96];
        snprintf(detail, sizeof(detail), "start queued=%u substitutedNow=%u", (unsigned)refillQueue.count,
                 (unsigned)PortRenderSubstitutedNow());
        PortDiagEvent("texture refill", detail);
    }
    if (!CdStreamRead(REFILL_CHANNEL, stagingBuf, refillBatch.startCdPosn, refillBatch.sectorCount)) {
        ReleaseActiveStaging();
        PortTexRefillNoteBatchFailed(refillQueue, refillBatch, 0, 0, OnRefillSlotMoved, OnRefillGiveUp, NULL);
        PortTexCacheNotePressure();
        if (refillQueue.count == 0 && episodeActive)
            CloseEpisode();
        return;
    }
    batchState = PORT_TEXREFILL_READING;
}

void PortTexCacheShutdown()
{
    if (batchState == PORT_TEXREFILL_READING)
        CdStreamSync(REFILL_CHANNEL);
    ReleaseActiveStaging();
    free(reusableStagingBuf);
    reusableStagingBuf = NULL;
    reusableStagingCap = 0;
    if (tableFile) {
        fclose(tableFile);
        PortReadBufferedEnd(tableFile);
        tableFile = NULL;
    }
    FreeTables();
    free(archivePlaces);
    archivePlaces = NULL;
    reportedLooseCount = 0;
    looseStream = NULL;
    looseFile = NULL;
    looseMipmaps = false;
    missedStream = NULL;
    missedFile = NULL;
    currentSection = -1;
    sectionLoaded = false;
    cacheImage = -1;
    batchState = PORT_TEXREFILL_IDLE;
    refillBatch.count = 0;
    refillBatch.cursor = 0;
    for (uint32_t i = 0; i < refillQueue.count; i++)
        PortRenderSetRasterRefillSlot((RwRaster *)refillQueue.entries[i].raster, -1);
    refillQueue.count = 0;
    episodeActive = false;
    havePressure = false;
    haveEvictStall = false;
}

bool PortTexCacheMissed(RwStream *stream, const char *texture)
{
    if (!CacheActive())
        return true;
#ifdef GTASA_3DS_TEST_HARNESS
    // Radar tiles and excluded sources decode on purpose, at full size
    if (PORT_RADAR_UPSCALE_DEFAULT && PortIsRadarTileName(texture))
        return false;
#endif
    if (stream->type != rwSTREAMMEMORY)
        return stream == missedStream;
    if (!activeTxdBuffer || stream->Type.memory.memBlock != (const RwUInt8 *)activeTxdBuffer)
        return false;
    uint32_t image = activeTxdCdPosn >> CDSTREAM_IMAGE_SHIFT;
    char path[64] = "";
    if (image < MAX_CDIMAGES)
        NormalizeSource(gCdImageNames[image], path, sizeof(path));
    return !TexCache::IsExcludedSource(path);
}

unsigned PortTexCacheWorldSkip(RwStream *stream, unsigned width, unsigned height, unsigned levels)
{
    return ReadsWorldDictionary(stream) ? PortWorldTextureSkip(width, height, levels) : 0u;
}

bool PortTexCacheHoldsFile(const char *path)
{
    if (!path || !CacheActive())
        return false;
    char normalized[256];
    NormalizeSource(path, normalized, sizeof(normalized));
    char dataPrefix[96];
    BuildDataPrefix(dataPrefix, sizeof(dataPrefix));
    size_t prefix = strlen(dataPrefix);
    const char *relative = normalized;
    char full[384];
    if (strncmp(normalized, dataPrefix, prefix) == 0) {
        relative = normalized + prefix;
        snprintf(full, sizeof(full), "%s", normalized);
    } else {
        snprintf(full, sizeof(full), "%s%s", dataPrefix, relative);
    }
    if (TexCache::IsExcludedSource(relative) || strcmp(relative, "models/fonts.txd") == 0)
        return false;
    const char *problem = NULL;
    return FindLooseEntry(full, relative, &problem) != NULL;
}

RwStream *PortTexCacheOpenTxd(const char *path)
{
    bool missed = false;
    RwStream *stream = OpenCachedTxd(path, &missed);
    if (stream) {
        missedStream = NULL;
        missedFile = NULL;
        return stream;
    }
    FILE *file = NULL;
    stream = OpenBufferedTxdStream(path, 0, &file);
    missedStream = missed ? stream : NULL;
    missedFile = (missed && stream) ? file : NULL;
    return stream;
}

int PortTexCacheReadTexture(RwStream *stream, unsigned int length, const void *head, unsigned int headBytes,
                            RwTexture **texture)
{
    uint8_t raw[TexCache::NATIVE_HEADER_BYTES];
    if (headBytes < 4 || headBytes > sizeof(raw) || TexCache::Read32((const uint8_t *)head) != TexCache::NATIVE_PLATFORM) {
        decodedTextures++;
        Progress(false);
        return -1;
    }
    memcpy(raw, head, headBytes);
    if (RwStreamRead(stream, raw + headBytes, sizeof(raw) - headBytes) != sizeof(raw) - headBytes)
        return FailTexture("?", TexCache::StatusText(TexCache::ERR_TRUNCATED));
    TexCache::NativeHeader native;
    int status = TexCache::ReadNativeHeader(raw, length, &native);
    if (status != TexCache::OK)
        return FailTexture(native.name, TexCache::StatusText(status));

    bool fromImg = stream->type == rwSTREAMMEMORY;
    bool fromActiveImg = fromImg && activeTxdBuffer != NULL && activeTxdCdPosn != 0 &&
                         stream->Type.memory.memBlock == (const RwUInt8 *)activeTxdBuffer;
    uint32_t payloadOffset = fromActiveImg ? (uint32_t)stream->Type.memory.position : 0;
    uint32_t streamSize = fromActiveImg ? (uint32_t)stream->Type.memory.nSize : 0;
    bool fromMipLoose = !fromImg && stream == looseStream && looseMipmaps;
    const bool storedAlpha = native.gpuFormat == TexCache::GPU_FORMAT_ETC1A4;
    unsigned levels =
        TexCache::CachedMipLevels(native.levels, native.sourceLevels, native.name, fromImg, fromMipLoose, storedAlpha);
    const unsigned leftOut = PortTexCacheWorldSkip(stream, native.width, native.height, native.levels);
    if (leftOut) {
        // The largest levels come first, so the rest of the chain is a smaller texture.
        const uint32_t leftOutBytes =
            TexCache::LevelOffset(TexCache::Level0Bytes(native.gpuFormat, native.width, native.height), leftOut);
        if (leftOutBytes > length - TexCache::NATIVE_HEADER_BYTES)
            return FailTexture(native.name, "payload range failed");
        if (!RwStreamSkip(stream, leftOutBytes))
            return FailTexture(native.name, "payload skip failed");
        length -= leftOutBytes;
        payloadOffset += leftOutBytes;
        native.width = (uint16_t)(native.width >> leftOut);
        native.height = (uint16_t)(native.height >> leftOut);
        if (levels > 1)
            levels -= leftOut;
    }
    unsigned storedLevels = native.levels - leftOut;
    uint32_t used = TexCache::ChainBytes(TexCache::Level0Bytes(native.gpuFormat, native.width, native.height), levels);
    uint32_t totalPayload = length - TexCache::NATIVE_HEADER_BYTES;
    uint32_t rest = totalPayload;
    void *storage = NULL;
    size_t storageBytes = 0;
    uint32_t skipBytes = 0;
    uint8_t drop = 0;
    RwRaster *raster = Port3dsCreateEtcRaster(native.name, native.width, native.height, (int)storedLevels, (int)levels,
                                              (native.flags & TexCache::NATIVE_DECLARED_ALPHA) != 0, storedAlpha,
                                              &storage, &storageBytes, &skipBytes, &drop);
    if (!raster)
        return FailTexture(native.name, "raster creation failed");
    bool degraded = !storage || drop > 0u;
    if (storage) {
        if (skipBytes > totalPayload || storageBytes > totalPayload - skipBytes) {
            RwRasterDestroy(raster);
            return FailTexture(native.name, "payload range failed");
        }
        if (skipBytes && !RwStreamSkip(stream, skipBytes)) {
            RwRasterDestroy(raster);
            return FailTexture(native.name, "payload skip failed");
        }
        unsigned long long start = PortCountersNow();
        if (RwStreamRead(stream, storage, (RwUInt32)storageBytes) != storageBytes) {
            RwRasterDestroy(raster);
            return FailTexture(native.name, "payload read failed");
        }
        PortCountersAdd(PORT_COST_TEXTURE, start);
        Port3dsEtcRasterLoaded(raster);
        cacheTextures++;
        cacheBytes += storageBytes;
        if (drop > 0u)
            cacheDegraded++;
        rest = totalPayload - skipBytes - (uint32_t)storageBytes;
    } else {
        // Degraded to white: the renderer counted it.
        cacheDegraded++;
    }
    if (rest && !RwStreamSkip(stream, rest)) {
        RwRasterDestroy(raster);
        return FailTexture(native.name, "payload skip failed");
    }

    RwTexture *result = RwTextureCreate(raster);
    if (!result) {
        RwRasterDestroy(raster);
        return FailTexture(native.name, "texture creation failed");
    }
    if (degraded) {
        uint32_t entryCdPosn = 0;
        uint16_t entrySkip = 0;
        if (fromActiveImg && payloadOffset <= streamSize && used <= streamSize - payloadOffset &&
            PortTexRefillComputeLocation(activeTxdCdPosn, payloadOffset, used, &entryCdPosn, &entrySkip)) {
            PortTexRefillEntry entry;
            memset(&entry, 0, sizeof(entry));
            entry.raster = raster;
            entry.cdPosn = entryCdPosn;
            entry.bytes = used;
            entry.width = native.width;
            entry.height = native.height;
            entry.skip = entrySkip;
            entry.levels = (uint8_t)levels;
            entry.flags =
                (uint8_t)(((native.flags & TexCache::NATIVE_DECLARED_ALPHA) ? PORT_TEXREFILL_FLAG_ALPHA : 0) |
                          (storedAlpha ? PORT_TEXREFILL_FLAG_ETC1A4 : 0));
            int32_t slot = EnsureRefillQueue().Enqueue(entry);
            if (slot >= 0)
                PortRenderSetRasterRefillSlot(raster, slot);
        } else {
            EnsureRefillQueue().unrefillable++;
        }
    }
    RwTextureSetName(result, native.name);
    RwTextureSetMaskName(result, native.mask);
    RwTextureFilterMode filter = (RwTextureFilterMode)(native.filterAddressing & 0xff);
    if (levels > 1) {
        if (filter == rwFILTERNEAREST || filter == rwFILTERLINEAR)
            filter = rwFILTERLINEARMIPLINEAR;
    } else if (filter == rwFILTERMIPNEAREST || filter == rwFILTERLINEARMIPNEAREST) {
        filter = rwFILTERNEAREST;
    } else if (filter == rwFILTERMIPLINEAR || filter == rwFILTERLINEARMIPLINEAR) {
        filter = rwFILTERLINEAR;
    }
    RwTextureSetFilterMode(result, filter);
    RwTextureSetAddressingU(result, (RwTextureAddressMode)((native.filterAddressing >> 8) & 0xf));
    RwTextureSetAddressingV(result, (RwTextureAddressMode)((native.filterAddressing >> 12) & 0xf));
    *texture = result;
    Progress(false);
    return 1;
}
