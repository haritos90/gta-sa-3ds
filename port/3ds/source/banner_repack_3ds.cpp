#include "banner_repack_3ds.h"
#include "updater_core_3ds.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

namespace {

static const uint32_t MEDIA_UNIT_BYTES = 0x200u;
static const uint64_t CIA_SECTION_ALIGN = 0x40u;
static const size_t STREAM_BUFFER_BYTES = 65536u;
static const size_t STREAM_BUFFER_FALLBACK_BYTES = 16384u;

static const uint32_t CIA_MAX_CERT_BYTES = 0x4000u;
static const uint32_t CIA_MAX_TICKET_BYTES = 0x4000u;
static const uint32_t CIA_MAX_TMD_BYTES = 0x8000u;

static const uint32_t SIG_TYPE_FIRST = 0x00010000u;
static const uint32_t SIG_TYPE_RSA2048_SHA256 = 0x00010004u;
static const size_t SIG_RSA2048_BLOCK_BYTES = 0x140u;
static const size_t SIG_RSA2048_BYTES = 0x100u;

static const size_t TMD_HEADER_BYTES = 0xC4u;
static const size_t TMD_INFO_RECORD_COUNT = 64u;
static const size_t TMD_INFO_RECORD_BYTES = 0x24u;
static const size_t TMD_INFO_TABLE_BYTES = TMD_INFO_RECORD_COUNT * TMD_INFO_RECORD_BYTES;
static const size_t TMD_CHUNK_BYTES = 0x30u;

static const size_t TMD_TITLE_ID_AT = 0x4Cu;
static const size_t TMD_TITLE_TYPE_AT = 0x54u;
static const size_t TMD_SAVE_SIZE_AT = 0x5Au;
static const size_t TMD_VERSION_AT = 0x9Cu;
static const size_t TMD_CONTENT_COUNT_AT = 0x9Eu;
static const size_t TMD_INFO_HASH_AT = 0xA4u;

static const size_t TICKET_KEY_EXCHANGE_AT = 0x40u;
static const size_t TICKET_KEY_EXCHANGE_BYTES = 0x3Cu;
static const size_t TICKET_FORMAT_AT = 0x7Cu;
static const size_t TICKET_KEY_AT = 0x7Fu;
static const size_t TICKET_KEY_BYTES = 0x10u;
static const size_t TICKET_TITLE_ID_AT = 0x9Cu;
static const size_t TICKET_VERSION_AT = 0xA6u;
static const size_t TICKET_AUDIT_AT = 0xE1u;
static const size_t TICKET_INDEX_AT = 0x164u;
static const size_t TICKET_RIGHTS_AT = 0x190u;
static const size_t TICKET_RIGHTS_BYTES = 0x80u;

static const size_t META_DEPS_BYTES = 0x180u;
static const size_t META_CORE_VERSION_AT = 0x300u;
static const size_t META_ICON_AT = 0x400u;
static const uint32_t META_CORE_VERSION = 2u;

static const size_t EXEFS_MAX_ENTRIES = 10u;
static const size_t EXEFS_NAME_BYTES = 8u;
static const size_t EXEFS_HASH_LAST_AT = 0x1E0u;

static const uint64_t DIFF_HEADER_AT = 0x100u;
static const size_t DIFF_HEADER_BYTES = 0x34u;
static const size_t DIFI_BYTES = 0x44u;
static const size_t DPFS_BYTES = 0x50u;
static const size_t IVFC_BYTES = 0x68u;
static const uint64_t DIFF_BITMAP_BYTES_MAX = 0x10000u;
static const uint64_t DIFF_BITMAP_CACHE_MAX = 0x8000u;
static const uint32_t DIFF_BLOCK_SHIFT_MAX = 20u;

static const char *const CERT_CHAIN_NAMES[3] = {
    "Root-CA00000003",
    "Root-CA00000003-XS0000000c",
    "Root-CA00000003-CP0000000b",
};

uint32_t ReadU32LE(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint64_t ReadU64LE(const uint8_t *p)
{
    return (uint64_t)ReadU32LE(p) | ((uint64_t)ReadU32LE(p + 4) << 32);
}

uint16_t ReadU16BE(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

uint32_t ReadU32BE(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

uint64_t ReadU64BE(const uint8_t *p)
{
    return ((uint64_t)ReadU32BE(p) << 32) | (uint64_t)ReadU32BE(p + 4);
}

void WriteU16BE(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

void WriteU32LE(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

void WriteU64LE(uint8_t *p, uint64_t v)
{
    WriteU32LE(p, (uint32_t)(v & 0xFFFFFFFFu));
    WriteU32LE(p + 4, (uint32_t)(v >> 32));
}

void WriteU32BE(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

void WriteU64BE(uint8_t *p, uint64_t v)
{
    WriteU32BE(p, (uint32_t)(v >> 32));
    WriteU32BE(p + 4, (uint32_t)(v & 0xFFFFFFFFu));
}

bool AddU32(uint32_t a, uint32_t b, uint32_t *out)
{
    if (b > UINT32_MAX - a)
        return false;
    *out = a + b;
    return true;
}

bool AddU64(uint64_t a, uint64_t b, uint64_t *out)
{
    if (b > UINT64_MAX - a)
        return false;
    *out = a + b;
    return true;
}

bool AlignUpU32(uint32_t value, uint32_t align, uint32_t *out)
{
    uint32_t mask = align - 1u;
    if (value > UINT32_MAX - mask)
        return false;
    *out = (value + mask) & ~mask;
    return true;
}

bool AlignUpU64(uint64_t value, uint64_t align, uint64_t *out)
{
    uint64_t mask = align - 1u;
    if (value > UINT64_MAX - mask)
        return false;
    *out = (value + mask) & ~mask;
    return true;
}

size_t SignatureBlockSize(uint32_t sigType)
{
    static const size_t SIZES[6] = {0x240u, 0x140u, 0x80u, 0x240u, 0x140u, 0x80u};
    if (sigType < SIG_TYPE_FIRST || sigType >= SIG_TYPE_FIRST + 6u)
        return 0;
    return SIZES[sigType - SIG_TYPE_FIRST];
}

void ComputeSha256(const void *data, size_t size, uint8_t digest[32])
{
    PortUpdateSha256 ctx;
    PortUpdateSha256Init(&ctx);
    if (size > 0)
        PortUpdateSha256Update(&ctx, (const uint8_t *)data, size);
    PortUpdateSha256Final(&ctx, digest);
}

bool StreamReadExact(const PortBannerReadStream *stream, uint64_t offset, void *dst, size_t len)
{
    if (len == 0)
        return true;
    if (!stream || !stream->readAt || !dst)
        return false;
    if (offset > stream->size || (uint64_t)len > stream->size - offset)
        return false;
    return stream->readAt(stream->ctx, offset, dst, len);
}

bool StreamWriteAll(const PortBannerWriteStream *stream, const void *src, size_t len)
{
    if (len == 0)
        return true;
    if (!stream || !stream->write || !src)
        return false;
    return stream->write(stream->ctx, src, len);
}

bool StreamWriteZeros(const PortBannerWriteStream *stream, size_t count)
{
    static const uint8_t ZEROS[512] = {0};
    while (count > 0) {
        size_t chunk = count > sizeof(ZEROS) ? sizeof(ZEROS) : count;
        if (!StreamWriteAll(stream, ZEROS, chunk))
            return false;
        count -= chunk;
    }
    return true;
}

uint8_t *AllocStreamBuffer(size_t *outSize)
{
    uint8_t *buf = (uint8_t *)malloc(STREAM_BUFFER_BYTES);
    if (buf) {
        *outSize = STREAM_BUFFER_BYTES;
        return buf;
    }
    buf = (uint8_t *)malloc(STREAM_BUFFER_FALLBACK_BYTES);
    if (buf) {
        *outSize = STREAM_BUFFER_FALLBACK_BYTES;
        return buf;
    }
    *outSize = 0;
    return NULL;
}

struct ProgressTracker {
    PortBannerProgressFn cb;
    void *ctx;
    uint64_t done;
    uint64_t total;
};

void ProgressAdvance(ProgressTracker *tracker, uint64_t bytes)
{
    if (!tracker || !tracker->cb)
        return;
    tracker->done += bytes;
    if (tracker->done > tracker->total)
        tracker->done = tracker->total;
    tracker->cb(tracker->done, tracker->total, tracker->ctx);
}

typedef bool (*ByteSinkFn)(void *ctx, const uint8_t *data, size_t len);

struct Sha256SinkCtx {
    PortUpdateSha256 *sha;
    ProgressTracker *progress;
};

bool Sha256SinkWrite(void *rawCtx, const uint8_t *data, size_t len)
{
    Sha256SinkCtx *ctx = (Sha256SinkCtx *)rawCtx;
    if (len > 0) {
        PortUpdateSha256Update(ctx->sha, data, len);
        ProgressAdvance(ctx->progress, (uint64_t)len);
    }
    return true;
}

struct StreamSinkCtx {
    const PortBannerWriteStream *out;
    ProgressTracker *progress;
};

bool StreamSinkWrite(void *rawCtx, const uint8_t *data, size_t len)
{
    StreamSinkCtx *ctx = (StreamSinkCtx *)rawCtx;
    if (len == 0)
        return true;
    if (!StreamWriteAll(ctx->out, data, len))
        return false;
    ProgressAdvance(ctx->progress, (uint64_t)len);
    return true;
}

struct LimitedSha256SinkCtx {
    PortUpdateSha256 *sha;
    uint64_t remaining;
};

bool LimitedSha256SinkWrite(void *rawCtx, const uint8_t *data, size_t len)
{
    LimitedSha256SinkCtx *ctx = (LimitedSha256SinkCtx *)rawCtx;
    if (ctx->remaining == 0 || len == 0)
        return true;
    size_t take = (uint64_t)len > ctx->remaining ? (size_t)ctx->remaining : len;
    PortUpdateSha256Update(ctx->sha, data, take);
    ctx->remaining -= (uint64_t)take;
    return true;
}

PortBannerStatus PumpStreamRange(const PortBannerReadStream *src, uint64_t srcOffset, uint64_t length,
                                 ByteSinkFn sink, void *sinkCtx, uint8_t *buf, size_t bufSize)
{
    uint64_t done = 0;
    while (done < length) {
        uint64_t rem = length - done;
        size_t take = rem > (uint64_t)bufSize ? bufSize : (size_t)rem;
        if (!StreamReadExact(src, srcOffset + done, buf, take))
            return PORT_BANNER_ERR_IO_READ;
        if (!sink(sinkCtx, buf, take))
            return PORT_BANNER_ERR_IO_WRITE;
        done += (uint64_t)take;
    }
    return PORT_BANNER_OK;
}

PortBannerStatus PumpMemory(const uint8_t *data, uint64_t length, ByteSinkFn sink, void *sinkCtx,
                            size_t chunkLimit)
{
    uint64_t done = 0;
    while (done < length) {
        uint64_t rem = length - done;
        size_t take = rem > (uint64_t)chunkLimit ? chunkLimit : (size_t)rem;
        if (!sink(sinkCtx, data + done, take))
            return PORT_BANNER_ERR_IO_WRITE;
        done += (uint64_t)take;
    }
    return PORT_BANNER_OK;
}

PortBannerStatus PumpZeros(uint64_t length, ByteSinkFn sink, void *sinkCtx)
{
    static const uint8_t ZEROS[512] = {0};
    while (length > 0) {
        size_t take = length > sizeof(ZEROS) ? sizeof(ZEROS) : (size_t)length;
        if (!sink(sinkCtx, ZEROS, take))
            return PORT_BANNER_ERR_IO_WRITE;
        length -= (uint64_t)take;
    }
    return PORT_BANNER_OK;
}

// DIFF, DPFS, and IVFC reader for extracting the CIA certificate chain from certs.db.

struct DiffLevel {
    uint64_t at;
    uint64_t bytes;
    uint32_t blockShift;
};

struct DiffReader {
    const PortBannerReadStream *file;
    DiffLevel level1;
    DiffLevel level2;
    DiffLevel level3;
    uint64_t level1Copy;
    uint64_t dataAt;
    uint64_t dataBytes;
    uint8_t *bitmapCache;
    bool cached;
};

bool ParseDiffLevel(const uint8_t dpfs[DPFS_BYTES], size_t index, uint64_t partition, uint64_t fileSize,
                    DiffLevel *out)
{
    size_t field = 0x08u + index * 0x18u;
    uint64_t rel = ReadU64LE(dpfs + field);
    uint64_t bytes = ReadU64LE(dpfs + field + 0x08u);
    uint32_t shift = ReadU32LE(dpfs + field + 0x10u);
    if (shift > DIFF_BLOCK_SHIFT_MAX || bytes > UINT64_MAX / 2u)
        return false;
    uint64_t at = 0;
    uint64_t end = 0;
    if (!AddU64(partition, rel, &at) || !AddU64(at, bytes * 2u, &end) || end > fileSize)
        return false;
    out->at = at;
    out->bytes = bytes;
    out->blockShift = shift;
    return true;
}

bool DiffReadBit(const DiffReader *diff, const DiffLevel *level, uint64_t copy, uint64_t bitIndex,
                 const uint8_t *cachedSlice, uint64_t *outBit)
{
    uint64_t wordIndex = bitIndex / 32u;
    if (wordIndex > UINT64_MAX / 4u)
        return false;
    uint64_t byteOff = wordIndex * 4u;
    if (byteOff + 4u > level->bytes)
        return false;

    uint32_t word = 0;
    if (cachedSlice) {
        word = ReadU32LE(cachedSlice + (size_t)byteOff);
    } else {
        uint8_t raw[4];
        uint64_t physAt = level->at + copy * level->bytes + byteOff;
        if (!StreamReadExact(diff->file, physAt, raw, sizeof(raw)))
            return false;
        word = ReadU32LE(raw);
    }
    // DPFS bitmap words store block flags MSB-first within each little-endian 32-bit word.
    *outBit = (uint64_t)((word >> (31u - (uint32_t)(bitIndex % 32u))) & 1u);
    return true;
}

bool DiffCopyOfBlock(const DiffReader *diff, uint64_t block, uint64_t *outCopy)
{
    uint64_t l1Index = (block >> 3) >> diff->level2.blockShift;
    const uint8_t *l1Slice = diff->cached ? diff->bitmapCache : NULL;
    uint64_t l2Copy = 0;
    if (!DiffReadBit(diff, &diff->level1, diff->level1Copy, l1Index, l1Slice, &l2Copy))
        return false;

    const uint8_t *l2Slice = NULL;
    if (diff->cached)
        l2Slice = diff->bitmapCache + (size_t)diff->level1.bytes + (size_t)(l2Copy * diff->level2.bytes);
    return DiffReadBit(diff, &diff->level2, l2Copy, block, l2Slice, outCopy);
}

bool DiffReadData(const DiffReader *diff, uint64_t offset, void *dst, size_t len)
{
    if (len == 0)
        return true;
    if (offset > diff->dataBytes || (uint64_t)len > diff->dataBytes - offset)
        return false;

    uint64_t blockBytes = 1ULL << diff->level3.blockShift;
    uint8_t *out = (uint8_t *)dst;
    size_t done = 0;
    while (done < len) {
        uint64_t at = diff->dataAt + offset + (uint64_t)done;
        uint64_t inBlock = at & (blockBytes - 1u);
        uint64_t avail = blockBytes - inBlock;
        size_t take = (uint64_t)(len - done) < avail ? (len - done) : (size_t)avail;
        uint64_t copy = 0;
        if (!DiffCopyOfBlock(diff, at >> diff->level3.blockShift, &copy))
            return false;
        uint64_t physAt = diff->level3.at + copy * diff->level3.bytes + at;
        if (!StreamReadExact(diff->file, physAt, out + done, take))
            return false;
        done += take;
    }
    return true;
}

size_t BoundedCStrLen(const uint8_t *field, size_t maxLen)
{
    size_t n = 0;
    while (n < maxLen && field[n] != 0)
        n++;
    return n;
}

// Streaming NCCH and ExeFS header planner and two-pass content emitter.

struct ExefsEntryPlan {
    bool present;
    uint8_t name[EXEFS_NAME_BYTES];
    uint32_t origOffset;
    uint32_t origSize;
    uint32_t newOffset;
    uint32_t newSize;
    const uint8_t *replacement;
    uint8_t sha256[32];
};

struct NcchPatchPlan {
    uint64_t srcNcchOffset;
    uint64_t oldNcchBytes;
    uint64_t newNcchBytes;
    uint64_t programId;
    uint32_t exheaderSize;
    uint32_t saveDataSize;
    bool hasExheaderDeps;
    uint8_t exheaderDeps[META_DEPS_BYTES];
    uint32_t exefsOffUnits;
    uint32_t oldExefsUnits;
    uint32_t newExefsUnits;
    uint32_t exefsHashUnits;
    uint32_t oldRomfsOffUnits;
    uint32_t newRomfsOffUnits;
    uint32_t romfsUnits;
    int existingIconSlot;
    uint8_t newNcchHeader[MEDIA_UNIT_BYTES];
    uint8_t newExefsHeader[MEDIA_UNIT_BYTES];
    ExefsEntryPlan entries[EXEFS_MAX_ENTRIES];
};

PortBannerStatus StreamExefsPayloads(const NcchPatchPlan *plan, const PortBannerReadStream *src,
                                     ByteSinkFn sink, void *sinkCtx, uint8_t *buf, size_t bufSize,
                                     uint64_t maxBytes)
{
    uint64_t emitted = 0;
    uint64_t oldDataBase = plan->srcNcchOffset + ((uint64_t)plan->exefsOffUnits + 1u) * MEDIA_UNIT_BYTES;
    for (size_t i = 0; i < EXEFS_MAX_ENTRIES && emitted < maxBytes; i++) {
        const ExefsEntryPlan *e = &plan->entries[i];
        if (!e->present)
            continue;
        uint32_t paddedSize = 0;
        if (!AlignUpU32(e->newSize, MEDIA_UNIT_BYTES, &paddedSize))
            return PORT_BANNER_ERR_BAD_EXEFS;
        uint64_t dataTake = e->newSize;
        if (dataTake > maxBytes - emitted)
            dataTake = maxBytes - emitted;
        if (dataTake > 0) {
            PortBannerStatus st = PORT_BANNER_OK;
            if (e->replacement) {
                st = PumpMemory(e->replacement, dataTake, sink, sinkCtx, bufSize);
            } else {
                st = PumpStreamRange(src, oldDataBase + (uint64_t)e->origOffset, dataTake,
                                     sink, sinkCtx, buf, bufSize);
            }
            if (st != PORT_BANNER_OK)
                return st;
            emitted += dataTake;
        }
        uint64_t padLen = (uint64_t)(paddedSize - e->newSize);
        if (padLen > maxBytes - emitted)
            padLen = maxBytes - emitted;
        if (padLen > 0) {
            PortBannerStatus st = PumpZeros(padLen, sink, sinkCtx);
            if (st != PORT_BANNER_OK)
                return st;
            emitted += padLen;
        }
    }
    return PORT_BANNER_OK;
}

PortBannerStatus PlanNcchPatch(const PortBannerReadStream *src, uint64_t ncchOffset, uint64_t ncchSize,
                               const uint8_t *banner, uint32_t bannerSize,
                               const uint8_t *icon, uint32_t iconSize,
                               uint8_t *buf, size_t bufSize, NcchPatchPlan *plan)
{
    if (!src || !plan || ncchSize < MEDIA_UNIT_BYTES)
        return PORT_BANNER_ERR_BAD_NCCH;
    if ((banner != NULL && bannerSize == 0) || (banner == NULL && bannerSize != 0))
        return PORT_BANNER_ERR_INVALID_ARG;
    if ((icon != NULL && iconSize != PORT_BANNER_SMDH_SIZE) || (icon == NULL && iconSize != 0))
        return PORT_BANNER_ERR_INVALID_ARG;

    memset(plan, 0, sizeof(*plan));
    plan->srcNcchOffset = ncchOffset;
    plan->oldNcchBytes = ncchSize;
    plan->existingIconSlot = -1;

    uint8_t origHdr[MEDIA_UNIT_BYTES];
    if (!StreamReadExact(src, ncchOffset, origHdr, sizeof(origHdr)))
        return PORT_BANNER_ERR_IO_READ;
    if (memcmp(origHdr + 0x100u, "NCCH", 4u) != 0)
        return PORT_BANNER_ERR_BAD_NCCH;
    if (origHdr[0x18Eu] != 0u)
        return PORT_BANNER_ERR_BAD_NCCH;
    if ((origHdr[0x18Fu] & 0x04u) == 0u)
        return PORT_BANNER_ERR_ENCRYPTED;

    uint32_t oldNcchUnits = ReadU32LE(origHdr + 0x104u);
    if (oldNcchUnits == 0 || (uint64_t)oldNcchUnits * MEDIA_UNIT_BYTES != ncchSize)
        return PORT_BANNER_ERR_BAD_NCCH;

    plan->programId = ReadU64LE(origHdr + 0x118u);
    plan->exheaderSize = ReadU32LE(origHdr + 0x180u);

    uint32_t plainOff = ReadU32LE(origHdr + 0x190u);
    uint32_t plainSize = ReadU32LE(origHdr + 0x194u);
    uint32_t logoOff = ReadU32LE(origHdr + 0x198u);
    uint32_t logoSize = ReadU32LE(origHdr + 0x19Cu);
    uint32_t exefsOff = ReadU32LE(origHdr + 0x1A0u);
    uint32_t exefsSize = ReadU32LE(origHdr + 0x1A4u);
    uint32_t exefsHashUnits = ReadU32LE(origHdr + 0x1A8u);
    uint32_t romfsOff = ReadU32LE(origHdr + 0x1B0u);
    uint32_t romfsSize = ReadU32LE(origHdr + 0x1B4u);

    uint32_t oldExefsEnd = 0;
    if (exefsOff < 1u || exefsSize < 1u || exefsHashUnits < 1u || exefsHashUnits > exefsSize)
        return PORT_BANNER_ERR_BAD_EXEFS;
    if (!AddU32(exefsOff, exefsSize, &oldExefsEnd) || oldExefsEnd > oldNcchUnits)
        return PORT_BANNER_ERR_BAD_EXEFS;

    if (plainSize != 0) {
        uint32_t plainEnd = 0;
        if (plainOff < 1u || !AddU32(plainOff, plainSize, &plainEnd) || plainEnd > exefsOff)
            return PORT_BANNER_ERR_BAD_NCCH;
    }
    if (logoSize != 0) {
        uint32_t logoEnd = 0;
        if (logoOff < 1u || !AddU32(logoOff, logoSize, &logoEnd) || logoEnd > exefsOff)
            return PORT_BANNER_ERR_BAD_NCCH;
    }
    if (plan->exheaderSize != 0) {
        uint64_t exhdrEnd = 0;
        if (!AddU64(MEDIA_UNIT_BYTES, plan->exheaderSize, &exhdrEnd) ||
            exhdrEnd > (uint64_t)exefsOff * MEDIA_UNIT_BYTES)
            return PORT_BANNER_ERR_BAD_NCCH;
    }

    // Require RomFS to start immediately after ExeFS so shifting offsets never orphans gaps.
    if (romfsSize != 0) {
        uint32_t romfsEnd = 0;
        if (romfsOff != oldExefsEnd || !AddU32(romfsOff, romfsSize, &romfsEnd) || romfsEnd != oldNcchUnits)
            return PORT_BANNER_ERR_BAD_ROMFS;
    } else if (oldExefsEnd != oldNcchUnits) {
        return PORT_BANNER_ERR_BAD_NCCH;
    }

    if (plan->exheaderSize >= 0x400u) {
        uint8_t exhdrSlice[META_DEPS_BYTES + 4u];
        if (!StreamReadExact(src, ncchOffset + 0x240u, exhdrSlice, sizeof(exhdrSlice)))
            return PORT_BANNER_ERR_IO_READ;
        memcpy(plan->exheaderDeps, exhdrSlice, META_DEPS_BYTES);
        plan->saveDataSize = ReadU32LE(exhdrSlice + META_DEPS_BYTES);
        plan->hasExheaderDeps = true;
    }

    uint8_t origSb[MEDIA_UNIT_BYTES];
    uint64_t exefsBase = ncchOffset + (uint64_t)exefsOff * MEDIA_UNIT_BYTES;
    if (!StreamReadExact(src, exefsBase, origSb, sizeof(origSb)))
        return PORT_BANNER_ERR_IO_READ;

    uint64_t oldPayloadLimit = (uint64_t)(exefsSize - 1u) * MEDIA_UNIT_BYTES;
    int bannerSlot = -1;
    int iconSlot = -1;

    for (size_t i = 0; i < EXEFS_MAX_ENTRIES; i++) {
        const uint8_t *hdr = origSb + i * 16u;
        uint32_t off = ReadU32LE(hdr + 8u);
        uint32_t sz = ReadU32LE(hdr + 12u);
        if (hdr[0] == 0u) {
            if (sz != 0u)
                return PORT_BANNER_ERR_BAD_EXEFS;
            continue;
        }
        uint64_t entryEnd = 0;
        if (!AddU64(off, sz, &entryEnd) || entryEnd > oldPayloadLimit)
            return PORT_BANNER_ERR_BAD_EXEFS;

        ExefsEntryPlan *e = &plan->entries[i];
        e->present = true;
        memcpy(e->name, hdr, EXEFS_NAME_BYTES);
        e->origOffset = off;
        e->origSize = sz;
        e->newSize = sz;
        // ExeFS stores entry SHA-256 digests in reverse order starting at 0x1E0.
        memcpy(e->sha256, origSb + (EXEFS_HASH_LAST_AT - i * 32u), 32u);

        if (memcmp(e->name, "banner\0\0", EXEFS_NAME_BYTES) == 0)
            bannerSlot = (int)i;
        else if (memcmp(e->name, "icon\0\0\0\0", EXEFS_NAME_BYTES) == 0)
            iconSlot = (int)i;
    }

    plan->existingIconSlot = iconSlot;

    if (banner != NULL) {
        if (bannerSlot < 0) {
            for (size_t i = 0; i < EXEFS_MAX_ENTRIES; i++) {
                if (!plan->entries[i].present) {
                    bannerSlot = (int)i;
                    break;
                }
            }
            if (bannerSlot < 0)
                return PORT_BANNER_ERR_BAD_EXEFS;
            plan->entries[bannerSlot].present = true;
            memset(plan->entries[bannerSlot].name, 0, EXEFS_NAME_BYTES);
            memcpy(plan->entries[bannerSlot].name, "banner", 6u);
        }
        ExefsEntryPlan *e = &plan->entries[bannerSlot];
        e->replacement = banner;
        e->newSize = bannerSize;
    }

    if (icon != NULL) {
        if (iconSlot < 0) {
            for (size_t i = 0; i < EXEFS_MAX_ENTRIES; i++) {
                if (!plan->entries[i].present) {
                    iconSlot = (int)i;
                    break;
                }
            }
            if (iconSlot < 0)
                return PORT_BANNER_ERR_BAD_EXEFS;
            plan->entries[iconSlot].present = true;
            memset(plan->entries[iconSlot].name, 0, EXEFS_NAME_BYTES);
            memcpy(plan->entries[iconSlot].name, "icon", 4u);
        }
        ExefsEntryPlan *e = &plan->entries[iconSlot];
        e->replacement = icon;
        e->newSize = iconSize;
    }

    // Validate repacked offsets and u32 media-unit totals before hashing replacement payloads.
    uint32_t cursor = 0;
    for (size_t i = 0; i < EXEFS_MAX_ENTRIES; i++) {
        ExefsEntryPlan *e = &plan->entries[i];
        if (!e->present)
            continue;
        e->newOffset = cursor;
        uint32_t padded = 0;
        if (!AlignUpU32(e->newSize, MEDIA_UNIT_BYTES, &padded) || !AddU32(cursor, padded, &cursor))
            return PORT_BANNER_ERR_BAD_EXEFS;
    }

    uint32_t newExefsUnits = 0;
    if (!AddU32(1u, cursor / MEDIA_UNIT_BYTES, &newExefsUnits))
        return PORT_BANNER_ERR_BAD_NCCH;

    uint32_t newExefsEnd = 0;
    if (!AddU32(exefsOff, newExefsUnits, &newExefsEnd))
        return PORT_BANNER_ERR_BAD_NCCH;

    uint32_t newNcchUnits = newExefsEnd;
    uint32_t newRomfsOff = 0;
    if (romfsSize != 0) {
        newRomfsOff = newExefsEnd;
        if (!AddU32(newRomfsOff, romfsSize, &newNcchUnits))
            return PORT_BANNER_ERR_BAD_NCCH;
    }

    memset(plan->newExefsHeader, 0, sizeof(plan->newExefsHeader));
    for (size_t i = 0; i < EXEFS_MAX_ENTRIES; i++) {
        ExefsEntryPlan *e = &plan->entries[i];
        if (!e->present)
            continue;
        if (e->replacement != NULL)
            ComputeSha256(e->replacement, e->newSize, e->sha256);

        uint8_t *hdr = plan->newExefsHeader + i * 16u;
        memcpy(hdr, e->name, EXEFS_NAME_BYTES);
        WriteU32LE(hdr + 8u, e->newOffset);
        WriteU32LE(hdr + 12u, e->newSize);
        memcpy(plan->newExefsHeader + (EXEFS_HASH_LAST_AT - i * 32u), e->sha256, 32u);
    }

    uint32_t newExefsHashUnits = exefsHashUnits <= newExefsUnits ? exefsHashUnits : newExefsUnits;

    plan->exefsOffUnits = exefsOff;
    plan->oldExefsUnits = exefsSize;
    plan->newExefsUnits = newExefsUnits;
    plan->exefsHashUnits = newExefsHashUnits;
    plan->oldRomfsOffUnits = romfsOff;
    plan->newRomfsOffUnits = newRomfsOff;
    plan->romfsUnits = romfsSize;
    plan->newNcchBytes = (uint64_t)newNcchUnits * MEDIA_UNIT_BYTES;

    memcpy(plan->newNcchHeader, origHdr, MEDIA_UNIT_BYTES);
    WriteU32LE(plan->newNcchHeader + 0x104u, newNcchUnits);
    WriteU32LE(plan->newNcchHeader + 0x1A4u, newExefsUnits);
    WriteU32LE(plan->newNcchHeader + 0x1A8u, newExefsHashUnits);
    if (romfsSize != 0)
        WriteU32LE(plan->newNcchHeader + 0x1B0u, newRomfsOff);

    // Compute NCCH ExeFS superblock hash covering exefsHashUnits media units.
    PortUpdateSha256 sbSha;
    PortUpdateSha256Init(&sbSha);
    PortUpdateSha256Update(&sbSha, plan->newExefsHeader, MEDIA_UNIT_BYTES);
    if (newExefsHashUnits > 1u) {
        uint64_t extraHashBytes = (uint64_t)(newExefsHashUnits - 1u) * MEDIA_UNIT_BYTES;
        LimitedSha256SinkCtx limCtx = {&sbSha, extraHashBytes};
        PortBannerStatus st =
            StreamExefsPayloads(plan, src, LimitedSha256SinkWrite, &limCtx, buf, bufSize, extraHashBytes);
        if (st != PORT_BANNER_OK)
            return st;
        if (limCtx.remaining != 0)
            return PORT_BANNER_ERR_BAD_EXEFS;
    }
    PortUpdateSha256Final(&sbSha, plan->newNcchHeader + 0x1C0u);
    return PORT_BANNER_OK;
}

PortBannerStatus StreamPatchedNcch(const NcchPatchPlan *plan, const PortBannerReadStream *src,
                                   ByteSinkFn sink, void *sinkCtx, uint8_t *buf, size_t bufSize)
{
    if (!sink(sinkCtx, plan->newNcchHeader, MEDIA_UNIT_BYTES))
        return PORT_BANNER_ERR_IO_WRITE;

    uint64_t preExefsBytes = (uint64_t)(plan->exefsOffUnits - 1u) * MEDIA_UNIT_BYTES;
    if (preExefsBytes > 0) {
        PortBannerStatus st =
            PumpStreamRange(src, plan->srcNcchOffset + MEDIA_UNIT_BYTES, preExefsBytes, sink, sinkCtx, buf, bufSize);
        if (st != PORT_BANNER_OK)
            return st;
    }

    if (!sink(sinkCtx, plan->newExefsHeader, MEDIA_UNIT_BYTES))
        return PORT_BANNER_ERR_IO_WRITE;

    uint64_t exefsPayloadBytes = (uint64_t)(plan->newExefsUnits - 1u) * MEDIA_UNIT_BYTES;
    PortBannerStatus st =
        StreamExefsPayloads(plan, src, sink, sinkCtx, buf, bufSize, exefsPayloadBytes);
    if (st != PORT_BANNER_OK)
        return st;

    if (plan->romfsUnits > 0) {
        uint64_t romfsBytes = (uint64_t)plan->romfsUnits * MEDIA_UNIT_BYTES;
        uint64_t oldRomfsOffset = plan->srcNcchOffset + (uint64_t)plan->oldRomfsOffUnits * MEDIA_UNIT_BYTES;
        st = PumpStreamRange(src, oldRomfsOffset, romfsBytes, sink, sinkCtx, buf, bufSize);
        if (st != PORT_BANNER_OK)
            return st;
    }
    return PORT_BANNER_OK;
}

void FillUnsignedRsa2048Block(uint8_t *block)
{
    memset(block, 0, SIG_RSA2048_BLOCK_BYTES);
    WriteU32BE(block, SIG_TYPE_RSA2048_SHA256);
    memset(block + 4u, 0xFF, SIG_RSA2048_BYTES);
}

void BuildUnsignedTicket(uint8_t out[PORT_BANNER_TICKET_SIZE], uint64_t titleId, uint16_t titleVersion)
{
    static const char ISSUER[] = "Root-CA00000003-XS0000000c";
    static const uint32_t TICKET_INDEX_WORDS[10] = {
        0x00010014u, 0x000000ACu, 0x00000014u, 0x00010014u, 0x00000000u,
        0x00000028u, 0x00000001u, 0x00000084u, 0x00000084u, 0x00030000u,
    };

    memset(out, 0, PORT_BANNER_TICKET_SIZE);
    FillUnsignedRsa2048Block(out);
    uint8_t *body = out + SIG_RSA2048_BLOCK_BYTES;
    memcpy(body, ISSUER, sizeof(ISSUER) - 1u);
    memset(body + TICKET_KEY_EXCHANGE_AT, 0xFF, TICKET_KEY_EXCHANGE_BYTES);
    body[TICKET_FORMAT_AT] = 1u;
    memset(body + TICKET_KEY_AT, 0xFF, TICKET_KEY_BYTES);
    WriteU64BE(body + TICKET_TITLE_ID_AT, titleId);
    WriteU16BE(body + TICKET_VERSION_AT, titleVersion);
    body[TICKET_AUDIT_AT] = 1u;
    for (size_t i = 0; i < 10u; i++)
        WriteU32BE(body + TICKET_INDEX_AT + i * 4u, TICKET_INDEX_WORDS[i]);
    memset(body + TICKET_RIGHTS_AT, 0xFF, TICKET_RIGHTS_BYTES);
}

void BuildUnsignedSingleTmd(uint8_t out[PORT_BANNER_TMD_SINGLE_SIZE], uint64_t titleId, uint16_t titleVersion,
                            uint32_t saveDataSize, uint64_t content0Size, const uint8_t content0Hash[32])
{
    static const char ISSUER[] = "Root-CA00000003-CP0000000b";

    memset(out, 0, PORT_BANNER_TMD_SINGLE_SIZE);
    FillUnsignedRsa2048Block(out);
    uint8_t *body = out + SIG_RSA2048_BLOCK_BYTES;
    memcpy(body, ISSUER, sizeof(ISSUER) - 1u);
    body[0x40u] = 1u;
    WriteU64BE(body + TMD_TITLE_ID_AT, titleId);
    WriteU32BE(body + TMD_TITLE_TYPE_AT, 0x40u);
    WriteU32LE(body + TMD_SAVE_SIZE_AT, saveDataSize);
    WriteU16BE(body + TMD_VERSION_AT, titleVersion);
    WriteU16BE(body + TMD_CONTENT_COUNT_AT, 1u);

    uint8_t *infos = body + TMD_HEADER_BYTES;
    uint8_t *chunk0 = infos + TMD_INFO_TABLE_BYTES;
    WriteU32BE(chunk0 + 0x00u, 0u);
    WriteU16BE(chunk0 + 0x04u, 0u);
    WriteU16BE(chunk0 + 0x06u, 0u);
    WriteU64BE(chunk0 + 0x08u, content0Size);
    memcpy(chunk0 + 0x10u, content0Hash, 32u);

    WriteU16BE(infos + 0x00u, 0u);
    WriteU16BE(infos + 0x02u, 1u);
    ComputeSha256(chunk0, TMD_CHUNK_BYTES, infos + 0x04u);
    ComputeSha256(infos, TMD_INFO_TABLE_BYTES, body + TMD_INFO_HASH_AT);
}

void BuildMetaHeader(uint8_t out[META_ICON_AT], const uint8_t deps[META_DEPS_BYTES], bool hasDeps)
{
    memset(out, 0, META_ICON_AT);
    if (hasDeps)
        memcpy(out, deps, META_DEPS_BYTES);
    WriteU32LE(out + META_CORE_VERSION_AT, META_CORE_VERSION);
}

PortBannerStatus WriteSectionWithPad64(const PortBannerWriteStream *out, const void *data, size_t size,
                                       ProgressTracker *progress)
{
    if (!StreamWriteAll(out, data, size))
        return PORT_BANNER_ERR_IO_WRITE;
    uint64_t aligned = 0;
    if (!AlignUpU64((uint64_t)size, CIA_SECTION_ALIGN, &aligned))
        return PORT_BANNER_ERR_BAD_CIA;
    size_t pad = (size_t)(aligned - (uint64_t)size);
    if (pad > 0 && !StreamWriteZeros(out, pad))
        return PORT_BANNER_ERR_IO_WRITE;
    ProgressAdvance(progress, aligned);
    return PORT_BANNER_OK;
}

}  // namespace

bool PortBannerNextTmdVersion(uint16_t installedVersion, uint16_t *outNextVersion)
{
    if (!outNextVersion || installedVersion == 0xFFFFu)
        return false;
    *outNextVersion = (uint16_t)(installedVersion + 1u);
    return true;
}

bool PortBannerSelectUpdaterTmdVersion(uint16_t releaseVersion, bool haveInstalledVersion,
                                       uint16_t installedVersion, uint16_t *outVersion)
{
    if (!outVersion)
        return false;
    if (haveInstalledVersion && releaseVersion <= installedVersion)
        return PortBannerNextTmdVersion(installedVersion, outVersion);
    *outVersion = releaseVersion;
    return true;
}

PortBannerStatus PortBannerExtractCertChainFromDiff(const PortBannerReadStream *diffStream,
                                                    uint8_t outCerts[PORT_BANNER_CERT_CHAIN_SIZE])
{
    if (!diffStream || !diffStream->readAt || !outCerts)
        return PORT_BANNER_ERR_INVALID_ARG;

    uint8_t header[DIFF_HEADER_BYTES];
    if (!StreamReadExact(diffStream, DIFF_HEADER_AT, header, sizeof(header)))
        return PORT_BANNER_ERR_BAD_DIFF;
    if (memcmp(header, "DIFF", 4u) != 0)
        return PORT_BANNER_ERR_BAD_DIFF;

    uint32_t active = ReadU32LE(header + 0x30u);
    uint64_t tableOffset = ReadU64LE(header + (active == 0u ? 0x10u : 0x08u));
    uint64_t partitionOffset = ReadU64LE(header + 0x20u);

    uint8_t difi[DIFI_BYTES];
    if (!StreamReadExact(diffStream, tableOffset, difi, sizeof(difi)) || memcmp(difi, "DIFI", 4u) != 0)
        return PORT_BANNER_ERR_BAD_DIFF;
    if (difi[0x38u] != 0u)
        return PORT_BANNER_ERR_BAD_DIFF;

    uint64_t ivfcOffset = 0;
    uint64_t dpfsOffset = 0;
    if (!AddU64(tableOffset, ReadU64LE(difi + 0x08u), &ivfcOffset) ||
        !AddU64(tableOffset, ReadU64LE(difi + 0x18u), &dpfsOffset))
        return PORT_BANNER_ERR_BAD_DIFF;

    uint8_t dpfs[DPFS_BYTES];
    uint8_t ivfc[IVFC_BYTES];
    if (!StreamReadExact(diffStream, dpfsOffset, dpfs, sizeof(dpfs)) || memcmp(dpfs, "DPFS", 4u) != 0)
        return PORT_BANNER_ERR_BAD_DIFF;
    if (!StreamReadExact(diffStream, ivfcOffset, ivfc, sizeof(ivfc)) || memcmp(ivfc, "IVFC", 4u) != 0)
        return PORT_BANNER_ERR_BAD_DIFF;

    DiffReader diff;
    memset(&diff, 0, sizeof(diff));
    diff.file = diffStream;
    diff.level1Copy = difi[0x39u] != 0u ? 1u : 0u;
    if (!ParseDiffLevel(dpfs, 0u, partitionOffset, diffStream->size, &diff.level1) ||
        !ParseDiffLevel(dpfs, 1u, partitionOffset, diffStream->size, &diff.level2) ||
        !ParseDiffLevel(dpfs, 2u, partitionOffset, diffStream->size, &diff.level3))
        return PORT_BANNER_ERR_BAD_DIFF;

    if (diff.level1.bytes > DIFF_BITMAP_BYTES_MAX || diff.level2.bytes > DIFF_BITMAP_BYTES_MAX)
        return PORT_BANNER_ERR_BAD_DIFF;

    diff.dataAt = ReadU64LE(ivfc + 0x58u);
    diff.dataBytes = ReadU64LE(ivfc + 0x60u);
    uint64_t dataEnd = 0;
    if (!AddU64(diff.dataAt, diff.dataBytes, &dataEnd) || dataEnd > diff.level3.bytes)
        return PORT_BANNER_ERR_BAD_DIFF;

    // Cache compact DPFS bitmaps within 32 KiB scratch RAM; fall back to word reads if larger.
    uint64_t cacheBytes = diff.level1.bytes + diff.level2.bytes * 2u;
    if (cacheBytes > 0 && cacheBytes <= DIFF_BITMAP_CACHE_MAX) {
        diff.bitmapCache = (uint8_t *)malloc((size_t)cacheBytes);
        if (diff.bitmapCache) {
            bool ok1 = StreamReadExact(diffStream, diff.level1.at + diff.level1Copy * diff.level1.bytes,
                                       diff.bitmapCache, (size_t)diff.level1.bytes);
            bool ok2 = ok1 && StreamReadExact(diffStream, diff.level2.at,
                                              diff.bitmapCache + (size_t)diff.level1.bytes,
                                              (size_t)(diff.level2.bytes * 2u));
            if (ok2) {
                diff.cached = true;
            } else {
                free(diff.bitmapCache);
                diff.bitmapCache = NULL;
                return PORT_BANNER_ERR_BAD_DIFF;
            }
        }
    }

    PortBannerStatus status = PORT_BANNER_ERR_MISSING_CERTS;
    uint8_t certHeader[0x10u];
    if (!DiffReadData(&diff, 0u, certHeader, sizeof(certHeader)) || memcmp(certHeader, "CERT", 4u) != 0)
        goto cleanup;

    {
        uint64_t used = ReadU32LE(certHeader + 8u);
        uint64_t end = 0x10u + used;
        if (end > diff.dataBytes)
            end = diff.dataBytes;

        bool found[3] = {false, false, false};
        uint64_t foundOffset[3] = {0, 0, 0};
        uint32_t foundSize[3] = {0, 0, 0};
        size_t foundCount = 0;

        uint64_t at = 0x10u;
        while (at < end && foundCount < 3u) {
            uint8_t sigRaw[4];
            if (!DiffReadData(&diff, at, sigRaw, sizeof(sigRaw)))
                goto cleanup;
            size_t sigSize = SignatureBlockSize(ReadU32BE(sigRaw));
            if (sigSize == 0)
                goto cleanup;

            uint64_t bodyAt = 0;
            if (!AddU64(at, (uint64_t)sigSize, &bodyAt))
                goto cleanup;

            uint8_t bodyHead[0x84u];
            if (!DiffReadData(&diff, bodyAt, bodyHead, sizeof(bodyHead)))
                goto cleanup;

            static const uint32_t BODY_SIZES[3] = {0x2C0u, 0x1C0u, 0x100u};
            uint32_t keyType = ReadU32BE(bodyHead + 0x40u);
            if (keyType >= 3u)
                goto cleanup;

            uint32_t certSize = (uint32_t)sigSize + BODY_SIZES[keyType];
            uint64_t certEnd = 0;
            if (!AddU64(at, (uint64_t)certSize, &certEnd) || certEnd > end)
                goto cleanup;

            size_t issuerLen = BoundedCStrLen(bodyHead, 0x40u);
            size_t nameLen = BoundedCStrLen(bodyHead + 0x44u, 0x40u);
            char fullName[0x40u + 1u + 0x40u + 1u];
            memcpy(fullName, bodyHead, issuerLen);
            fullName[issuerLen] = '-';
            memcpy(fullName + issuerLen + 1u, bodyHead + 0x44u, nameLen);
            fullName[issuerLen + 1u + nameLen] = '\0';

            for (size_t s = 0; s < 3u; s++) {
                if (!found[s] && strcmp(fullName, CERT_CHAIN_NAMES[s]) == 0) {
                    found[s] = true;
                    foundOffset[s] = at;
                    foundSize[s] = certSize;
                    foundCount++;
                    break;
                }
            }
            at = certEnd;
        }

        if (foundCount != 3u)
            goto cleanup;
        uint32_t totalBytes = 0;
        if (!AddU32(foundSize[0], foundSize[1], &totalBytes) ||
            !AddU32(totalBytes, foundSize[2], &totalBytes) ||
            totalBytes != PORT_BANNER_CERT_CHAIN_SIZE)
            goto cleanup;

        size_t dstPos = 0;
        for (size_t s = 0; s < 3u; s++) {
            if (!DiffReadData(&diff, foundOffset[s], outCerts + dstPos, foundSize[s]))
                goto cleanup;
            dstPos += foundSize[s];
        }
        status = PORT_BANNER_OK;
    }

cleanup:
    free(diff.bitmapCache);
    return status;
}

PortBannerStatus PortBannerBuildPatchedCiaFromNcch(const PortBannerReadStream *ncchStream,
                                                   const uint8_t certChain[PORT_BANNER_CERT_CHAIN_SIZE],
                                                   uint64_t titleId, uint16_t tmdVersion,
                                                   const uint8_t *banner, uint32_t bannerSize,
                                                   const uint8_t *icon, uint32_t iconSize,
                                                   const PortBannerWriteStream *outStream,
                                                   PortBannerProgressFn progressCb, void *progressCtx)
{
    if (!ncchStream || !ncchStream->readAt || !certChain || !outStream || !outStream->write || titleId == 0)
        return PORT_BANNER_ERR_INVALID_ARG;

    size_t bufSize = 0;
    uint8_t *ioBuf = AllocStreamBuffer(&bufSize);
    if (!ioBuf)
        return PORT_BANNER_ERR_OUT_OF_MEMORY;

    NcchPatchPlan *plan = (NcchPatchPlan *)malloc(sizeof(*plan));
    uint8_t *ciaHeader = (uint8_t *)malloc(PORT_BANNER_CIA_HEADER_SIZE);
    uint8_t *ticket = (uint8_t *)malloc(PORT_BANNER_TICKET_SIZE);
    uint8_t *tmd = (uint8_t *)malloc(PORT_BANNER_TMD_SINGLE_SIZE);
    if (!plan || !ciaHeader || !ticket || !tmd) {
        free(ioBuf);
        free(plan);
        free(ciaHeader);
        free(ticket);
        free(tmd);
        return PORT_BANNER_ERR_OUT_OF_MEMORY;
    }

    PortBannerStatus status = PlanNcchPatch(ncchStream, 0u, ncchStream->size, banner, bannerSize,
                                            icon, iconSize, ioBuf, bufSize, plan);
    if (status == PORT_BANNER_OK && plan->programId != 0 && plan->programId != titleId)
        status = PORT_BANNER_ERR_TITLE_MISMATCH;

    bool emitMeta = false;
    bool metaIconFromNcch = false;
    uint64_t existingIconOffset = 0;
    if (status == PORT_BANNER_OK) {
        if (icon != NULL) {
            emitMeta = true;
        } else if (plan->existingIconSlot >= 0 &&
                   plan->entries[plan->existingIconSlot].origSize == PORT_BANNER_SMDH_SIZE) {
            emitMeta = true;
            metaIconFromNcch = true;
            existingIconOffset = ((uint64_t)plan->exefsOffUnits + 1u) * MEDIA_UNIT_BYTES +
                                 (uint64_t)plan->entries[plan->existingIconSlot].origOffset;
        }
    }

    uint64_t headerAligned = 0;
    uint64_t certAligned = 0;
    uint64_t ticketAligned = 0;
    uint64_t tmdAligned = 0;
    uint64_t contentAligned = 0;
    if (status == PORT_BANNER_OK) {
        if (!AlignUpU64(PORT_BANNER_CIA_HEADER_SIZE, CIA_SECTION_ALIGN, &headerAligned) ||
            !AlignUpU64(PORT_BANNER_CERT_CHAIN_SIZE, CIA_SECTION_ALIGN, &certAligned) ||
            !AlignUpU64(PORT_BANNER_TICKET_SIZE, CIA_SECTION_ALIGN, &ticketAligned) ||
            !AlignUpU64(PORT_BANNER_TMD_SINGLE_SIZE, CIA_SECTION_ALIGN, &tmdAligned) ||
            !AlignUpU64(plan->newNcchBytes, CIA_SECTION_ALIGN, &contentAligned))
            status = PORT_BANNER_ERR_BAD_CIA;
    }

    uint64_t totalOutBytes = 0;
    if (status == PORT_BANNER_OK) {
        totalOutBytes = headerAligned + certAligned + ticketAligned + tmdAligned +
                        (emitMeta ? contentAligned + PORT_BANNER_META_SIZE : plan->newNcchBytes);
    }

    ProgressTracker progress = {progressCb, progressCtx, 0u, plan->newNcchBytes + totalOutBytes};

    // Pass 1: stream the virtual patched NCCH through SHA-256 for TMD content chunk 0.
    uint8_t content0Hash[32];
    if (status == PORT_BANNER_OK) {
        PortUpdateSha256 sha;
        PortUpdateSha256Init(&sha);
        Sha256SinkCtx shaCtx = {&sha, &progress};
        status = StreamPatchedNcch(plan, ncchStream, Sha256SinkWrite, &shaCtx, ioBuf, bufSize);
        if (status == PORT_BANNER_OK)
            PortUpdateSha256Final(&sha, content0Hash);
    }

    // Finalize CIA Header, Ticket, and TMD from the computed content 0 size and hash.
    if (status == PORT_BANNER_OK) {
        memset(ciaHeader, 0, PORT_BANNER_CIA_HEADER_SIZE);
        WriteU32LE(ciaHeader + 0x00u, PORT_BANNER_CIA_HEADER_SIZE);
        WriteU32LE(ciaHeader + 0x08u, PORT_BANNER_CERT_CHAIN_SIZE);
        WriteU32LE(ciaHeader + 0x0Cu, PORT_BANNER_TICKET_SIZE);
        WriteU32LE(ciaHeader + 0x10u, PORT_BANNER_TMD_SINGLE_SIZE);
        WriteU32LE(ciaHeader + 0x14u, emitMeta ? PORT_BANNER_META_SIZE : 0u);
        WriteU64LE(ciaHeader + 0x18u, plan->newNcchBytes);
        ciaHeader[0x20u] = 0x80u;

        BuildUnsignedTicket(ticket, titleId, tmdVersion);
        BuildUnsignedSingleTmd(tmd, titleId, tmdVersion, plan->saveDataSize, plan->newNcchBytes, content0Hash);
    }

    // Pass 2: stream finalized CIA sections directly to the output sink in order.
    if (status == PORT_BANNER_OK)
        status = WriteSectionWithPad64(outStream, ciaHeader, PORT_BANNER_CIA_HEADER_SIZE, &progress);
    if (status == PORT_BANNER_OK)
        status = WriteSectionWithPad64(outStream, certChain, PORT_BANNER_CERT_CHAIN_SIZE, &progress);
    if (status == PORT_BANNER_OK)
        status = WriteSectionWithPad64(outStream, ticket, PORT_BANNER_TICKET_SIZE, &progress);
    if (status == PORT_BANNER_OK)
        status = WriteSectionWithPad64(outStream, tmd, PORT_BANNER_TMD_SINGLE_SIZE, &progress);
    if (status == PORT_BANNER_OK) {
        StreamSinkCtx streamCtx = {outStream, &progress};
        status = StreamPatchedNcch(plan, ncchStream, StreamSinkWrite, &streamCtx, ioBuf, bufSize);
    }
    if (status == PORT_BANNER_OK && emitMeta) {
        size_t contentPad = (size_t)(contentAligned - plan->newNcchBytes);
        if (contentPad > 0) {
            if (!StreamWriteZeros(outStream, contentPad))
                status = PORT_BANNER_ERR_IO_WRITE;
            else
                ProgressAdvance(&progress, contentPad);
        }
        if (status == PORT_BANNER_OK) {
            uint8_t metaHead[META_ICON_AT];
            BuildMetaHeader(metaHead, plan->exheaderDeps, plan->hasExheaderDeps);
            if (!StreamWriteAll(outStream, metaHead, sizeof(metaHead))) {
                status = PORT_BANNER_ERR_IO_WRITE;
            } else {
                ProgressAdvance(&progress, sizeof(metaHead));
                StreamSinkCtx streamCtx = {outStream, &progress};
                if (metaIconFromNcch) {
                    status = PumpStreamRange(ncchStream, existingIconOffset, PORT_BANNER_SMDH_SIZE,
                                             StreamSinkWrite, &streamCtx, ioBuf, bufSize);
                } else {
                    status = PumpMemory(icon, PORT_BANNER_SMDH_SIZE, StreamSinkWrite, &streamCtx, bufSize);
                }
            }
        }
    }

    free(tmd);
    free(ticket);
    free(ciaHeader);
    free(plan);
    free(ioBuf);
    return status;
}

PortBannerStatus PortBannerPatchCiaStream(const PortBannerReadStream *ciaStream,
                                          uint64_t expectedTitleId, bool haveInstalledVersion,
                                          uint16_t installedVersion,
                                          const uint8_t *banner, uint32_t bannerSize,
                                          const uint8_t *icon, uint32_t iconSize,
                                          const PortBannerWriteStream *outStream,
                                          PortBannerProgressFn progressCb, void *progressCtx)
{
    if (!ciaStream || !ciaStream->readAt || !outStream || !outStream->write)
        return PORT_BANNER_ERR_INVALID_ARG;
    if ((banner != NULL && bannerSize == 0) || (banner == NULL && bannerSize != 0))
        return PORT_BANNER_ERR_INVALID_ARG;
    if ((icon != NULL && iconSize != PORT_BANNER_SMDH_SIZE) || (icon == NULL && iconSize != 0))
        return PORT_BANNER_ERR_INVALID_ARG;

    size_t bufSize = 0;
    uint8_t *ioBuf = AllocStreamBuffer(&bufSize);
    if (!ioBuf)
        return PORT_BANNER_ERR_OUT_OF_MEMORY;

    uint8_t *ciaHeader = (uint8_t *)malloc(PORT_BANNER_CIA_HEADER_SIZE);
    NcchPatchPlan *plan = (NcchPatchPlan *)malloc(sizeof(*plan));
    uint8_t *certBuf = NULL;
    uint8_t *ticketBuf = NULL;
    uint8_t *tmdBuf = NULL;
    PortBannerStatus status = PORT_BANNER_OK;

    if (!ciaHeader || !plan) {
        status = PORT_BANNER_ERR_OUT_OF_MEMORY;
        goto cleanup;
    }

    if (!StreamReadExact(ciaStream, 0u, ciaHeader, PORT_BANNER_CIA_HEADER_SIZE)) {
        status = PORT_BANNER_ERR_BAD_CIA;
        goto cleanup;
    }

    {
        uint32_t hdrSize = ReadU32LE(ciaHeader + 0x00u);
        uint32_t certSize = ReadU32LE(ciaHeader + 0x08u);
        uint32_t ticketSize = ReadU32LE(ciaHeader + 0x0Cu);
        uint32_t tmdSize = ReadU32LE(ciaHeader + 0x10u);
        uint32_t oldMetaSize = ReadU32LE(ciaHeader + 0x14u);
        uint64_t oldTotalContentSize = ReadU64LE(ciaHeader + 0x18u);

        if (hdrSize != PORT_BANNER_CIA_HEADER_SIZE || certSize == 0 || certSize > CIA_MAX_CERT_BYTES ||
            ticketSize == 0 || ticketSize > CIA_MAX_TICKET_BYTES || tmdSize == 0 ||
            tmdSize > CIA_MAX_TMD_BYTES || oldTotalContentSize < MEDIA_UNIT_BYTES) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        if ((ciaHeader[0x20u] & 0x80u) == 0u) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        uint64_t hdrAligned = 0;
        uint64_t certAligned = 0;
        uint64_t ticketAligned = 0;
        uint64_t tmdAligned = 0;
        uint64_t oldContentAligned = 0;
        uint64_t certOff = 0;
        uint64_t ticketOff = 0;
        uint64_t tmdOff = 0;
        uint64_t contentOff = 0;
        uint64_t oldMetaOff = 0;
        uint64_t oldCiaEnd = 0;

        if (!AlignUpU64(hdrSize, CIA_SECTION_ALIGN, &hdrAligned) ||
            !AlignUpU64(certSize, CIA_SECTION_ALIGN, &certAligned) ||
            !AlignUpU64(ticketSize, CIA_SECTION_ALIGN, &ticketAligned) ||
            !AlignUpU64(tmdSize, CIA_SECTION_ALIGN, &tmdAligned) ||
            !AlignUpU64(oldTotalContentSize, CIA_SECTION_ALIGN, &oldContentAligned)) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        certOff = hdrAligned;
        if (!AddU64(certOff, certAligned, &ticketOff) || !AddU64(ticketOff, ticketAligned, &tmdOff) ||
            !AddU64(tmdOff, tmdAligned, &contentOff)) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        if (oldMetaSize > 0) {
            if (!AddU64(contentOff, oldContentAligned, &oldMetaOff) ||
                !AddU64(oldMetaOff, oldMetaSize, &oldCiaEnd) || oldCiaEnd > ciaStream->size) {
                status = PORT_BANNER_ERR_BAD_CIA;
                goto cleanup;
            }
        } else {
            if (!AddU64(contentOff, oldTotalContentSize, &oldCiaEnd) || oldCiaEnd > ciaStream->size) {
                status = PORT_BANNER_ERR_BAD_CIA;
                goto cleanup;
            }
        }

        certBuf = (uint8_t *)malloc(certSize);
        ticketBuf = (uint8_t *)malloc(ticketSize);
        tmdBuf = (uint8_t *)malloc(tmdSize);
        if (!certBuf || !ticketBuf || !tmdBuf) {
            status = PORT_BANNER_ERR_OUT_OF_MEMORY;
            goto cleanup;
        }

        if (!StreamReadExact(ciaStream, certOff, certBuf, certSize) ||
            !StreamReadExact(ciaStream, ticketOff, ticketBuf, ticketSize) ||
            !StreamReadExact(ciaStream, tmdOff, tmdBuf, tmdSize)) {
            status = PORT_BANNER_ERR_IO_READ;
            goto cleanup;
        }

        if (ticketSize < 4u || tmdSize < 4u) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        size_t ticketSigSize = SignatureBlockSize(ReadU32BE(ticketBuf));
        size_t tmdSigSize = SignatureBlockSize(ReadU32BE(tmdBuf));
        if (ticketSigSize == 0 || tmdSigSize == 0 ||
            ticketSigSize + TICKET_VERSION_AT + 2u > ticketSize ||
            tmdSigSize + TMD_HEADER_BYTES + TMD_INFO_TABLE_BYTES > tmdSize) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        uint8_t *ticketBody = ticketBuf + ticketSigSize;
        uint8_t *tmdBody = tmdBuf + tmdSigSize;
        uint64_t ticketTitleId = ReadU64BE(ticketBody + TICKET_TITLE_ID_AT);
        uint64_t tmdTitleId = ReadU64BE(tmdBody + TMD_TITLE_ID_AT);
        if (tmdTitleId == 0 || ticketTitleId != tmdTitleId) {
            status = PORT_BANNER_ERR_TITLE_MISMATCH;
            goto cleanup;
        }
        if (expectedTitleId != 0 && tmdTitleId != expectedTitleId) {
            status = PORT_BANNER_ERR_TITLE_MISMATCH;
            goto cleanup;
        }

        uint16_t releaseVersion = ReadU16BE(tmdBody + TMD_VERSION_AT);
        uint16_t targetVersion = 0;
        if (!PortBannerSelectUpdaterTmdVersion(releaseVersion, haveInstalledVersion, installedVersion,
                                               &targetVersion)) {
            status = PORT_BANNER_ERR_VERSION_OVERFLOW;
            goto cleanup;
        }

        uint16_t contentCount = ReadU16BE(tmdBody + TMD_CONTENT_COUNT_AT);
        size_t chunksOffset = tmdSigSize + TMD_HEADER_BYTES + TMD_INFO_TABLE_BYTES;
        if (contentCount == 0 || (size_t)contentCount * TMD_CHUNK_BYTES > tmdSize - chunksOffset) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        uint8_t *infos = tmdBody + TMD_HEADER_BYTES;
        uint8_t *chunks = tmdBuf + chunksOffset;
        uint16_t chunk0Index = ReadU16BE(chunks + 0x04u);
        uint16_t chunk0Type = ReadU16BE(chunks + 0x06u);
        uint64_t oldContent0Size = ReadU64BE(chunks + 0x08u);
        if (chunk0Index != 0u) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        if ((chunk0Type & 0x0001u) != 0u) {
            status = PORT_BANNER_ERR_ENCRYPTED;
            goto cleanup;
        }

        // Verify the sum of present TMD content chunks matches CIA Header contentSize.
        uint64_t presentSum = 0;
        for (uint16_t i = 0; i < contentCount; i++) {
            const uint8_t *ch = chunks + (size_t)i * TMD_CHUNK_BYTES;
            uint16_t idx = ReadU16BE(ch + 0x04u);
            if ((ciaHeader[0x20u + idx / 8u] & (uint8_t)(0x80u >> (idx % 8u))) != 0u) {
                uint64_t sz = ReadU64BE(ch + 0x08u);
                if (!AddU64(presentSum, sz, &presentSum)) {
                    status = PORT_BANNER_ERR_BAD_CIA;
                    goto cleanup;
                }
            }
        }
        if (presentSum != oldTotalContentSize || oldContent0Size > oldTotalContentSize) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        uint64_t trailingContentBytes = oldTotalContentSize - oldContent0Size;

        // Validate Info Record covering chunk 0 before modifying TMD hashes.
        bool foundInfoRecord0 = false;
        for (size_t r = 0; r < TMD_INFO_RECORD_COUNT; r++) {
            const uint8_t *rec = infos + r * TMD_INFO_RECORD_BYTES;
            uint16_t recOff = ReadU16BE(rec + 0u);
            uint16_t recCnt = ReadU16BE(rec + 2u);
            if (recCnt == 0)
                continue;
            if ((uint32_t)recOff + (uint32_t)recCnt > (uint32_t)contentCount) {
                status = PORT_BANNER_ERR_BAD_CIA;
                goto cleanup;
            }
            if (recOff == 0u)
                foundInfoRecord0 = true;
        }
        if (!foundInfoRecord0) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        status = PlanNcchPatch(ciaStream, contentOff, oldContent0Size, banner, bannerSize,
                               icon, iconSize, ioBuf, bufSize, plan);
        if (status != PORT_BANNER_OK)
            goto cleanup;
        if (plan->programId != 0 && plan->programId != tmdTitleId) {
            status = PORT_BANNER_ERR_TITLE_MISMATCH;
            goto cleanup;
        }

        if (oldMetaSize > 0 && oldMetaSize < PORT_BANNER_META_SIZE && icon != NULL) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }
        bool synthesizeMeta = (oldMetaSize == 0 && icon != NULL && plan->hasExheaderDeps);
        uint32_t newMetaSize = synthesizeMeta ? PORT_BANNER_META_SIZE : oldMetaSize;

        uint64_t newTotalContentSize = 0;
        uint64_t newContentAligned = 0;
        if (!AddU64(plan->newNcchBytes, trailingContentBytes, &newTotalContentSize) ||
            !AlignUpU64(newTotalContentSize, CIA_SECTION_ALIGN, &newContentAligned)) {
            status = PORT_BANNER_ERR_BAD_CIA;
            goto cleanup;
        }

        uint64_t totalOutBytes = hdrAligned + certAligned + ticketAligned + tmdAligned +
                                 (newMetaSize > 0 ? newContentAligned + newMetaSize : newTotalContentSize);
        ProgressTracker progress = {progressCb, progressCtx, 0u, plan->newNcchBytes + totalOutBytes};

        // Pass 1 streams the virtual patched NCCH Content 0 through SHA-256.
        uint8_t content0Hash[32];
        PortUpdateSha256 sha;
        PortUpdateSha256Init(&sha);
        Sha256SinkCtx shaCtx = {&sha, &progress};
        status = StreamPatchedNcch(plan, ciaStream, Sha256SinkWrite, &shaCtx, ioBuf, bufSize);
        if (status != PORT_BANNER_OK)
            goto cleanup;
        PortUpdateSha256Final(&sha, content0Hash);

        // Finalize CIA Header sizes, Ticket version, and all TMD SHA-256 hashes.
        WriteU32LE(ciaHeader + 0x14u, newMetaSize);
        WriteU64LE(ciaHeader + 0x18u, newTotalContentSize);
        WriteU16BE(ticketBody + TICKET_VERSION_AT, targetVersion);
        WriteU16BE(tmdBody + TMD_VERSION_AT, targetVersion);
        WriteU64BE(chunks + 0x08u, plan->newNcchBytes);
        memcpy(chunks + 0x10u, content0Hash, 32u);

        for (size_t r = 0; r < TMD_INFO_RECORD_COUNT; r++) {
            uint8_t *rec = infos + r * TMD_INFO_RECORD_BYTES;
            uint16_t recOff = ReadU16BE(rec + 0u);
            uint16_t recCnt = ReadU16BE(rec + 2u);
            if (recCnt > 0 && recOff == 0u) {
                ComputeSha256(chunks + (size_t)recOff * TMD_CHUNK_BYTES,
                              (size_t)recCnt * TMD_CHUNK_BYTES, rec + 4u);
            }
        }
        ComputeSha256(infos, TMD_INFO_TABLE_BYTES, tmdBody + TMD_INFO_HASH_AT);

        // Pass 2 streams finalized CIA sections directly to the output sink.
        status = WriteSectionWithPad64(outStream, ciaHeader, PORT_BANNER_CIA_HEADER_SIZE, &progress);
        if (status != PORT_BANNER_OK)
            goto cleanup;
        status = WriteSectionWithPad64(outStream, certBuf, certSize, &progress);
        if (status != PORT_BANNER_OK)
            goto cleanup;
        status = WriteSectionWithPad64(outStream, ticketBuf, ticketSize, &progress);
        if (status != PORT_BANNER_OK)
            goto cleanup;
        status = WriteSectionWithPad64(outStream, tmdBuf, tmdSize, &progress);
        if (status != PORT_BANNER_OK)
            goto cleanup;

        StreamSinkCtx streamCtx = {outStream, &progress};
        status = StreamPatchedNcch(plan, ciaStream, StreamSinkWrite, &streamCtx, ioBuf, bufSize);
        if (status != PORT_BANNER_OK)
            goto cleanup;

        if (trailingContentBytes > 0) {
            status = PumpStreamRange(ciaStream, contentOff + oldContent0Size, trailingContentBytes,
                                     StreamSinkWrite, &streamCtx, ioBuf, bufSize);
            if (status != PORT_BANNER_OK)
                goto cleanup;
        }

        if (newMetaSize > 0) {
            size_t contentPad = (size_t)(newContentAligned - newTotalContentSize);
            if (contentPad > 0) {
                if (!StreamWriteZeros(outStream, contentPad)) {
                    status = PORT_BANNER_ERR_IO_WRITE;
                    goto cleanup;
                }
                ProgressAdvance(&progress, contentPad);
            }
            if (synthesizeMeta) {
                uint8_t metaHead[META_ICON_AT];
                BuildMetaHeader(metaHead, plan->exheaderDeps, plan->hasExheaderDeps);
                if (!StreamWriteAll(outStream, metaHead, sizeof(metaHead))) {
                    status = PORT_BANNER_ERR_IO_WRITE;
                    goto cleanup;
                }
                ProgressAdvance(&progress, sizeof(metaHead));
                status = PumpMemory(icon, PORT_BANNER_SMDH_SIZE, StreamSinkWrite, &streamCtx, bufSize);
                if (status != PORT_BANNER_OK)
                    goto cleanup;
            } else if (icon != NULL) {
                status = PumpStreamRange(ciaStream, oldMetaOff, META_ICON_AT,
                                         StreamSinkWrite, &streamCtx, ioBuf, bufSize);
                if (status != PORT_BANNER_OK)
                    goto cleanup;
                status = PumpMemory(icon, PORT_BANNER_SMDH_SIZE, StreamSinkWrite, &streamCtx, bufSize);
                if (status != PORT_BANNER_OK)
                    goto cleanup;
                uint32_t tailMeta = oldMetaSize - PORT_BANNER_META_SIZE;
                if (tailMeta > 0) {
                    status = PumpStreamRange(ciaStream, oldMetaOff + PORT_BANNER_META_SIZE, tailMeta,
                                             StreamSinkWrite, &streamCtx, ioBuf, bufSize);
                    if (status != PORT_BANNER_OK)
                        goto cleanup;
                }
            } else {
                status = PumpStreamRange(ciaStream, oldMetaOff, oldMetaSize,
                                         StreamSinkWrite, &streamCtx, ioBuf, bufSize);
                if (status != PORT_BANNER_OK)
                    goto cleanup;
            }
        }
    }

cleanup:
    free(tmdBuf);
    free(ticketBuf);
    free(certBuf);
    free(plan);
    free(ciaHeader);
    free(ioBuf);
    return status;
}
