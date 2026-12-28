// Host unit tests for streaming CIA repacking, NCCH/ExeFS patching, and DIFF certs extraction.
#include "banner_repack_3ds.h"
#include "updater_core_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

uint16_t ReadU16BE(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

uint32_t ReadU32LE(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint64_t ReadU64LE(const uint8_t *p)
{
    return (uint64_t)ReadU32LE(p) | ((uint64_t)ReadU32LE(p + 4) << 32);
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

uint64_t Align64(uint64_t v)
{
    return (v + 63u) & ~63ULL;
}

uint32_t Align512(uint32_t v)
{
    return (v + 0x1FFu) & ~0x1FFu;
}

void Sha256Bytes(const uint8_t *data, size_t size, uint8_t digest[32])
{
    PortUpdateSha256 ctx;
    PortUpdateSha256Init(&ctx);
    if (size > 0)
        PortUpdateSha256Update(&ctx, data, size);
    PortUpdateSha256Final(&ctx, digest);
}

std::vector<uint8_t> MakePattern(size_t size, uint8_t seed)
{
    std::vector<uint8_t> out(size);
    for (size_t i = 0; i < size; i++)
        out[i] = (uint8_t)((seed * 31u + i * 17u + (i >> 8) * 13u) & 0xFFu);
    return out;
}

std::vector<uint8_t> MakeSmdh(uint8_t seed)
{
    std::vector<uint8_t> smdh = MakePattern(PORT_BANNER_SMDH_SIZE, seed);
    memcpy(&smdh[0], "SMDH", 4u);
    return smdh;
}

bool VecReadAt(void *ctx, uint64_t offset, void *dst, size_t len)
{
    const std::vector<uint8_t> *v = (const std::vector<uint8_t> *)ctx;
    if (offset > v->size() || len > v->size() - offset)
        return false;
    memcpy(dst, &(*v)[(size_t)offset], len);
    return true;
}

bool VecWrite(void *ctx, const void *src, size_t len)
{
    std::vector<uint8_t> *v = (std::vector<uint8_t> *)ctx;
    const uint8_t *bytes = (const uint8_t *)src;
    v->insert(v->end(), bytes, bytes + len);
    return true;
}

struct ProgressRecord {
    uint64_t lastDone;
    uint64_t lastTotal;
    uint32_t calls;
    bool monotonic;
};

void RecordProgress(uint64_t done, uint64_t total, void *rawCtx)
{
    ProgressRecord *rec = (ProgressRecord *)rawCtx;
    if (done < rec->lastDone || done > total)
        rec->monotonic = false;
    rec->lastDone = done;
    rec->lastTotal = total;
    rec->calls++;
}

// Build a valid synthetic decrypted NCCH with ExHeader, Logo, ExeFS, and optional RomFS.
std::vector<uint8_t> BuildSyntheticNcch(uint64_t titleId, uint32_t saveSize,
                                        const std::vector<uint8_t> &deps,
                                        const std::vector<uint8_t> &code,
                                        const std::vector<uint8_t> &banner,
                                        const std::vector<uint8_t> &icon,
                                        const std::vector<uint8_t> &romfs,
                                        uint32_t exefsHashUnits)
{
    uint32_t codePad = Align512((uint32_t)code.size());
    uint32_t bannerPad = Align512((uint32_t)banner.size());
    uint32_t iconPad = Align512((uint32_t)icon.size());
    uint32_t exefsPayloadBytes = codePad + bannerPad + iconPad;
    uint32_t exefsUnits = 1u + exefsPayloadBytes / 0x200u;
    uint32_t logoOff = 5u;
    uint32_t logoUnits = 2u;
    uint32_t exefsOff = logoOff + logoUnits;
    uint32_t romfsUnits = (uint32_t)(romfs.size() / 0x200u);
    uint32_t romfsOff = romfsUnits > 0 ? exefsOff + exefsUnits : 0u;
    uint32_t totalUnits = exefsOff + exefsUnits + romfsUnits;

    std::vector<uint8_t> ncch((size_t)totalUnits * 0x200u, 0u);
    memcpy(&ncch[0x100], "NCCH", 4u);
    WriteU32LE(&ncch[0x104], totalUnits);
    WriteU64LE(&ncch[0x108], titleId);
    WriteU64LE(&ncch[0x118], titleId);
    WriteU32LE(&ncch[0x180], 0x400u);
    ncch[0x18E] = 0u;
    ncch[0x18F] = 0x04u;
    WriteU32LE(&ncch[0x198], logoOff);
    WriteU32LE(&ncch[0x19C], logoUnits);
    WriteU32LE(&ncch[0x1A0], exefsOff);
    WriteU32LE(&ncch[0x1A4], exefsUnits);
    WriteU32LE(&ncch[0x1A8], exefsHashUnits);
    WriteU32LE(&ncch[0x1B0], romfsOff);
    WriteU32LE(&ncch[0x1B4], romfsUnits);

    // ExHeader at 0x200: deps at 0x240..0x3C0, save size at 0x3C0.
    memcpy(&ncch[0x240], &deps[0], deps.size());
    WriteU32LE(&ncch[0x3C0], saveSize);
    ncch[0x200 + 0x0D] = 0x03u;
    Sha256Bytes(&ncch[0x200], 0x400u, &ncch[0x160]);

    // Deterministic logo bytes.
    std::vector<uint8_t> logo = MakePattern((size_t)logoUnits * 0x200u, 0x5Au);
    memcpy(&ncch[(size_t)logoOff * 0x200u], &logo[0], logo.size());

    size_t exefsBase = (size_t)exefsOff * 0x200u;
    size_t dataBase = exefsBase + 0x200u;
    uint32_t off = 0;

    // Entry 0: .code
    memcpy(&ncch[exefsBase + 0], ".code", 5u);
    WriteU32LE(&ncch[exefsBase + 8], off);
    WriteU32LE(&ncch[exefsBase + 12], (uint32_t)code.size());
    memcpy(&ncch[dataBase + off], &code[0], code.size());
    Sha256Bytes(&code[0], code.size(), &ncch[exefsBase + 0x1E0u]);
    off += codePad;

    // Entry 1: banner
    memcpy(&ncch[exefsBase + 16], "banner", 6u);
    WriteU32LE(&ncch[exefsBase + 24], off);
    WriteU32LE(&ncch[exefsBase + 28], (uint32_t)banner.size());
    memcpy(&ncch[dataBase + off], &banner[0], banner.size());
    Sha256Bytes(&banner[0], banner.size(), &ncch[exefsBase + 0x1C0u]);
    off += bannerPad;

    // Entry 2: icon
    memcpy(&ncch[exefsBase + 32], "icon", 4u);
    WriteU32LE(&ncch[exefsBase + 40], off);
    WriteU32LE(&ncch[exefsBase + 44], (uint32_t)icon.size());
    memcpy(&ncch[dataBase + off], &icon[0], icon.size());
    Sha256Bytes(&icon[0], icon.size(), &ncch[exefsBase + 0x1A0u]);

    Sha256Bytes(&ncch[exefsBase], (size_t)exefsHashUnits * 0x200u, &ncch[0x1C0]);

    if (romfsUnits > 0)
        memcpy(&ncch[(size_t)romfsOff * 0x200u], &romfs[0], romfs.size());
    return ncch;
}

std::vector<uint8_t> BuildSyntheticCert(uint32_t sigType, uint32_t keyType,
                                        const char *issuer, const char *name, uint8_t seed)
{
    size_t sigSize = 0x140u;
    if (sigType == 0x10000u || sigType == 0x10003u)
        sigSize = 0x240u;
    else if (sigType == 0x10002u || sigType == 0x10005u)
        sigSize = 0x80u;
    size_t bodySize = keyType == 0u ? 0x2C0u : (keyType == 1u ? 0x1C0u : 0x100u);
    std::vector<uint8_t> cert = MakePattern(sigSize + bodySize, seed);
    WriteU32BE(&cert[0], sigType);
    memset(&cert[sigSize], 0, 0x84u);
    memcpy(&cert[sigSize], issuer, strlen(issuer));
    WriteU32BE(&cert[sigSize + 0x40u], keyType);
    memcpy(&cert[sigSize + 0x44u], name, strlen(name));
    return cert;
}

void BuildSyntheticCertChain(uint8_t out[PORT_BANNER_CERT_CHAIN_SIZE])
{
    std::vector<uint8_t> ca = BuildSyntheticCert(0x10003u, 1u, "Root", "CA00000003", 0x11u);
    std::vector<uint8_t> xs = BuildSyntheticCert(0x10004u, 1u, "Root-CA00000003", "XS0000000c", 0x22u);
    std::vector<uint8_t> cp = BuildSyntheticCert(0x10004u, 1u, "Root-CA00000003", "CP0000000b", 0x33u);
    CHECK(ca.size() == 0x400u && xs.size() == 0x300u && cp.size() == 0x300u);
    memcpy(out, &ca[0], 0x400u);
    memcpy(out + 0x400u, &xs[0], 0x300u);
    memcpy(out + 0x700u, &cp[0], 0x300u);
}

// Independently verify every CIA section, offset, version, and SHA-256 hash.
void VerifyCia(const std::vector<uint8_t> &cia, uint64_t expectedTitleId, uint16_t expectedVersion,
               const uint8_t expectedCerts[PORT_BANNER_CERT_CHAIN_SIZE],
               const std::vector<uint8_t> &expectedDeps,
               const std::vector<uint8_t> &expectedCode,
               const std::vector<uint8_t> &expectedBanner,
               const std::vector<uint8_t> &expectedIcon,
               const std::vector<uint8_t> &expectedRomfs,
               const std::vector<uint8_t> &expectedTrailingContent)
{
    CHECK(cia.size() >= PORT_BANNER_CIA_HEADER_SIZE);
    uint32_t hdrSize = ReadU32LE(&cia[0x00]);
    uint32_t certSize = ReadU32LE(&cia[0x08]);
    uint32_t tikSize = ReadU32LE(&cia[0x0C]);
    uint32_t tmdSize = ReadU32LE(&cia[0x10]);
    uint32_t metaSize = ReadU32LE(&cia[0x14]);
    uint64_t contentSize = ReadU64LE(&cia[0x18]);

    CHECK(hdrSize == PORT_BANNER_CIA_HEADER_SIZE);
    CHECK(certSize == PORT_BANNER_CERT_CHAIN_SIZE);
    CHECK(tikSize == PORT_BANNER_TICKET_SIZE);
    CHECK(metaSize == PORT_BANNER_META_SIZE);
    CHECK((cia[0x20] & 0x80u) != 0u);

    uint64_t certOff = Align64(hdrSize);
    uint64_t tikOff = certOff + Align64(certSize);
    uint64_t tmdOff = tikOff + Align64(tikSize);
    uint64_t cntOff = tmdOff + Align64(tmdSize);
    uint64_t metaOff = cntOff + Align64(contentSize);
    CHECK(metaOff + metaSize == cia.size());

    // Cert chain exact match.
    CHECK(memcmp(&cia[(size_t)certOff], expectedCerts, PORT_BANNER_CERT_CHAIN_SIZE) == 0);

    // Ticket title ID and version.
    const uint8_t *tik = &cia[(size_t)tikOff];
    CHECK(ReadU32BE(tik) == 0x00010004u);
    const uint8_t *tikBody = tik + 0x140u;
    CHECK(ReadU64BE(tikBody + 0x9Cu) == expectedTitleId);
    CHECK(ReadU16BE(tikBody + 0xA6u) == expectedVersion);

    // TMD title ID, version, info records hash, info record 0 hash, and chunk 0 hash.
    const uint8_t *tmd = &cia[(size_t)tmdOff];
    CHECK(ReadU32BE(tmd) == 0x00010004u);
    const uint8_t *tmdBody = tmd + 0x140u;
    CHECK(ReadU64BE(tmdBody + 0x4Cu) == expectedTitleId);
    CHECK(ReadU16BE(tmdBody + 0x9Cu) == expectedVersion);
    uint16_t cntCount = ReadU16BE(tmdBody + 0x9Eu);
    CHECK(cntCount == (expectedTrailingContent.empty() ? 1u : 2u));

    const uint8_t *infos = tmdBody + 0xC4u;
    uint8_t infoTableDigest[32];
    Sha256Bytes(infos, 64u * 0x24u, infoTableDigest);
    CHECK(memcmp(infoTableDigest, tmdBody + 0xA4u, 32u) == 0);

    const uint8_t *chunks = infos + 64u * 0x24u;
    uint16_t info0Off = ReadU16BE(infos + 0u);
    uint16_t info0Cnt = ReadU16BE(infos + 2u);
    CHECK(info0Off == 0u && info0Cnt == cntCount);
    uint8_t info0Digest[32];
    Sha256Bytes(chunks, (size_t)info0Cnt * 0x30u, info0Digest);
    CHECK(memcmp(info0Digest, infos + 4u, 32u) == 0);

    uint64_t chunk0Size = ReadU64BE(chunks + 0x08u);
    CHECK(chunk0Size + expectedTrailingContent.size() == contentSize);
    uint8_t chunk0Digest[32];
    Sha256Bytes(&cia[(size_t)cntOff], (size_t)chunk0Size, chunk0Digest);
    CHECK(memcmp(chunk0Digest, chunks + 0x10u, 32u) == 0);

    if (!expectedTrailingContent.empty()) {
        CHECK(memcmp(&cia[(size_t)(cntOff + chunk0Size)], &expectedTrailingContent[0],
                     expectedTrailingContent.size()) == 0);
    }

    // NCCH header, ExeFS superblock hash, ExeFS reversed entry hashes, and RomFS shift.
    const uint8_t *ncch = &cia[(size_t)cntOff];
    CHECK(memcmp(ncch + 0x100u, "NCCH", 4u) == 0);
    uint32_t ncchUnits = ReadU32LE(ncch + 0x104u);
    CHECK((uint64_t)ncchUnits * 0x200u == chunk0Size);
    uint32_t exefsOff = ReadU32LE(ncch + 0x1A0u);
    uint32_t exefsUnits = ReadU32LE(ncch + 0x1A4u);
    uint32_t exefsHashUnits = ReadU32LE(ncch + 0x1A8u);
    uint32_t romfsOff = ReadU32LE(ncch + 0x1B0u);
    uint32_t romfsUnits = ReadU32LE(ncch + 0x1B4u);

    const uint8_t *exefs = ncch + (size_t)exefsOff * 0x200u;
    uint8_t sbDigest[32];
    Sha256Bytes(exefs, (size_t)exefsHashUnits * 0x200u, sbDigest);
    CHECK(memcmp(sbDigest, ncch + 0x1C0u, 32u) == 0);

    // Check entries 0 (.code), 1 (banner), 2 (icon).
    const std::vector<uint8_t> *expectedPayloads[3] = {&expectedCode, &expectedBanner, &expectedIcon};
    const char *expectedNames[3] = {".code", "banner", "icon"};
    uint32_t expectedCursor = 0;
    for (size_t i = 0; i < 3u; i++) {
        const uint8_t *eh = exefs + i * 16u;
        CHECK(strncmp((const char *)eh, expectedNames[i], 8u) == 0);
        uint32_t off = ReadU32LE(eh + 8u);
        uint32_t sz = ReadU32LE(eh + 12u);
        CHECK(off == expectedCursor);
        CHECK(sz == expectedPayloads[i]->size());
        const uint8_t *payload = exefs + 0x200u + off;
        CHECK(memcmp(payload, &(*expectedPayloads[i])[0], sz) == 0);
        uint8_t entryDigest[32];
        Sha256Bytes(payload, sz, entryDigest);
        CHECK(memcmp(entryDigest, exefs + (0x1E0u - i * 32u), 32u) == 0);
        uint32_t padded = Align512(sz);
        for (uint32_t p = sz; p < padded; p++)
            CHECK(payload[p] == 0u);
        expectedCursor += padded;
    }
    CHECK(exefsUnits == 1u + expectedCursor / 0x200u);

    if (!expectedRomfs.empty()) {
        CHECK(romfsOff == exefsOff + exefsUnits);
        CHECK((size_t)romfsUnits * 0x200u == expectedRomfs.size());
        CHECK(romfsOff + romfsUnits == ncchUnits);
        CHECK(memcmp(ncch + (size_t)romfsOff * 0x200u, &expectedRomfs[0], expectedRomfs.size()) == 0);
    } else {
        CHECK(romfsUnits == 0u);
        CHECK(exefsOff + exefsUnits == ncchUnits);
    }

    // Meta deps, CoreVersion=2, and SMDH icon.
    const uint8_t *meta = &cia[(size_t)metaOff];
    CHECK(memcmp(meta, &expectedDeps[0], expectedDeps.size()) == 0);
    CHECK(ReadU32LE(meta + 0x300u) == 2u);
    CHECK(memcmp(meta + 0x400u, &expectedIcon[0], PORT_BANNER_SMDH_SIZE) == 0);
}

void TestTmdVersionBump()
{
    uint16_t next = 0;
    CHECK(PortBannerNextTmdVersion(0x0410u, &next) && next == 0x0411u);
    CHECK(PortBannerNextTmdVersion(0x0411u, &next) && next == 0x0412u);
    CHECK(PortBannerNextTmdVersion(0xFFFEu, &next) && next == 0xFFFFu);
    CHECK(!PortBannerNextTmdVersion(0xFFFFu, &next));
    CHECK(!PortBannerNextTmdVersion(0x0001u, NULL));

    uint16_t selected = 0;
    // Without an installed version, updater preserves the release CIA's version as-is.
    CHECK(PortBannerSelectUpdaterTmdVersion(0x0410u, false, 0x9999u, &selected) && selected == 0x0410u);
    CHECK(PortBannerSelectUpdaterTmdVersion(0xFFFFu, false, 0xFFFFu, &selected) && selected == 0xFFFFu);
    // Higher release version keeps its own version.
    CHECK(PortBannerSelectUpdaterTmdVersion(0x0420u, true, 0x0412u, &selected) && selected == 0x0420u);
    // Equal or lower release version bumps monotonically above installedVersion.
    CHECK(PortBannerSelectUpdaterTmdVersion(0x0412u, true, 0x0412u, &selected) && selected == 0x0413u);
    CHECK(PortBannerSelectUpdaterTmdVersion(0x0410u, true, 0x0415u, &selected) && selected == 0x0416u);
    // Overflow guard at 0xFFFF rejects wraparound.
    CHECK(!PortBannerSelectUpdaterTmdVersion(0x0410u, true, 0xFFFFu, &selected));
    CHECK(!PortBannerSelectUpdaterTmdVersion(0xFFFFu, true, 0xFFFFu, &selected));
}

void TestNcchBuildAndCiaPatch()
{
    const uint64_t titleId = 0x000400000F8A5A00ULL;
    uint8_t certs[PORT_BANNER_CERT_CHAIN_SIZE];
    BuildSyntheticCertChain(certs);

    std::vector<uint8_t> deps = MakePattern(0x180u, 0x42u);
    std::vector<uint8_t> code = MakePattern(0x1234u, 0x71u);
    std::vector<uint8_t> origBanner = MakePattern(0x555u, 0x81u);
    std::vector<uint8_t> origIcon = MakeSmdh(0x91u);
    std::vector<uint8_t> emptyRomfs;
    std::vector<uint8_t> emptyTail;

    // 1. Build complete unsigned CIA from raw NCCH (with 2-unit ExeFS hash region too).
    std::vector<uint8_t> rawNcch =
        BuildSyntheticNcch(titleId, 0x1000u, deps, code, origBanner, origIcon, emptyRomfs, 2u);
    std::vector<uint8_t> builtCia;
    PortBannerReadStream ncchStream = {VecReadAt, &rawNcch, rawNcch.size()};
    PortBannerWriteStream ciaOut = {VecWrite, &builtCia};
    ProgressRecord prog = {0u, 0u, 0u, true};

    std::vector<uint8_t> newBanner1 = MakePattern(0x1A23u, 0xA2u);
    std::vector<uint8_t> newIcon1 = MakeSmdh(0xB3u);
    PortBannerStatus st = PortBannerBuildPatchedCiaFromNcch(
        &ncchStream, certs, titleId, 0x0411u,
        &newBanner1[0], (uint32_t)newBanner1.size(),
        &newIcon1[0], (uint32_t)newIcon1.size(),
        &ciaOut, RecordProgress, &prog);
    CHECK(st == PORT_BANNER_OK);
    CHECK(prog.monotonic && prog.calls > 0 && prog.lastDone == prog.lastTotal && prog.lastTotal > 0);
    VerifyCia(builtCia, titleId, 0x0411u, certs, deps, code, newBanner1, newIcon1, emptyRomfs, emptyTail);

    // 2. Build unsigned CIA replacing only banner (icon == NULL preserves source NCCH SMDH in Meta).
    std::vector<uint8_t> bannerOnlyCia;
    PortBannerWriteStream bannerOnlyOut = {VecWrite, &bannerOnlyCia};
    std::vector<uint8_t> tinyBanner = MakePattern(0x99u, 0xC4u);
    st = PortBannerBuildPatchedCiaFromNcch(
        &ncchStream, certs, titleId, 0x0412u,
        &tinyBanner[0], (uint32_t)tinyBanner.size(),
        NULL, 0u, &bannerOnlyOut, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    VerifyCia(bannerOnlyCia, titleId, 0x0412u, certs, deps, code, tinyBanner, origIcon, emptyRomfs, emptyTail);

    // 3. Patch existing CIA with LARGER banner (grows across 512-byte boundary) + new icon + version bump.
    std::vector<uint8_t> patchedBigger;
    PortBannerReadStream ciaIn = {VecReadAt, &builtCia, builtCia.size()};
    PortBannerWriteStream biggerOut = {VecWrite, &patchedBigger};
    ProgressRecord prog2 = {0u, 0u, 0u, true};
    std::vector<uint8_t> bigBanner = MakePattern(0x4567u, 0xD5u);
    std::vector<uint8_t> newIcon2 = MakeSmdh(0xE6u);
    // builtCia has version 0x0411; installed is 0x0415 -> bumped to 0x0416.
    st = PortBannerPatchCiaStream(
        &ciaIn, titleId, true, 0x0415u,
        &bigBanner[0], (uint32_t)bigBanner.size(),
        &newIcon2[0], (uint32_t)newIcon2.size(),
        &biggerOut, RecordProgress, &prog2);
    CHECK(st == PORT_BANNER_OK);
    CHECK(prog2.monotonic && prog2.lastDone == prog2.lastTotal);
    VerifyCia(patchedBigger, titleId, 0x0416u, certs, deps, code, bigBanner, newIcon2, emptyRomfs, emptyTail);

    // 4. Patch existing CIA with SMALLER banner (shrinks across 512-byte boundary) + icon == NULL.
    std::vector<uint8_t> patchedSmaller;
    PortBannerReadStream biggerIn = {VecReadAt, &patchedBigger, patchedBigger.size()};
    PortBannerWriteStream smallerOut = {VecWrite, &patchedSmaller};
    std::vector<uint8_t> smallBanner = MakePattern(0x123u, 0xF7u);
    // patchedBigger has version 0x0416 > installed 0x0410 -> preserves 0x0416.
    st = PortBannerPatchCiaStream(
        &biggerIn, titleId, true, 0x0410u,
        &smallBanner[0], (uint32_t)smallBanner.size(),
        NULL, 0u, &smallerOut, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    VerifyCia(patchedSmaller, titleId, 0x0416u, certs, deps, code, smallBanner, newIcon2, emptyRomfs, emptyTail);

    // 5. RomFS offset shift (both growing and shrinking ExeFS).
    std::vector<uint8_t> romfs = MakePattern(0x1400u, 0x3Cu);
    std::vector<uint8_t> ncchWithRomfs =
        BuildSyntheticNcch(titleId, 0u, deps, code, origBanner, origIcon, romfs, 1u);
    std::vector<uint8_t> romfsCiaGrow;
    PortBannerReadStream romfsNcchIn = {VecReadAt, &ncchWithRomfs, ncchWithRomfs.size()};
    PortBannerWriteStream romfsGrowOut = {VecWrite, &romfsCiaGrow};
    st = PortBannerBuildPatchedCiaFromNcch(
        &romfsNcchIn, certs, titleId, 0x0420u,
        &bigBanner[0], (uint32_t)bigBanner.size(),
        &newIcon1[0], (uint32_t)newIcon1.size(),
        &romfsGrowOut, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    VerifyCia(romfsCiaGrow, titleId, 0x0420u, certs, deps, code, bigBanner, newIcon1, romfs, emptyTail);

    std::vector<uint8_t> romfsCiaShrink;
    PortBannerReadStream romfsGrowIn = {VecReadAt, &romfsCiaGrow, romfsCiaGrow.size()};
    PortBannerWriteStream romfsShrinkOut = {VecWrite, &romfsCiaShrink};
    st = PortBannerPatchCiaStream(
        &romfsGrowIn, titleId, true, 0x0420u,
        &smallBanner[0], (uint32_t)smallBanner.size(),
        &newIcon2[0], (uint32_t)newIcon2.size(),
        &romfsShrinkOut, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    VerifyCia(romfsCiaShrink, titleId, 0x0421u, certs, deps, code, smallBanner, newIcon2, romfs, emptyTail);

    // 6. Multi-content CIA preserves trailing content 1 verbatim when content 0 changes size.
    std::vector<uint8_t> content1 = MakePattern(0x800u, 0x6Du);
    std::vector<uint8_t> multiCia;
    {
        uint64_t certOff = Align64(PORT_BANNER_CIA_HEADER_SIZE);
        uint64_t tikOff = certOff + Align64(PORT_BANNER_CERT_CHAIN_SIZE);
        uint64_t tmdOff = tikOff + Align64(PORT_BANNER_TICKET_SIZE);
        uint32_t multiTmdSize = PORT_BANNER_TMD_SINGLE_SIZE + 0x30u;
        uint64_t cntOff = tmdOff + Align64(multiTmdSize);
        uint64_t totalContent = rawNcch.size() + content1.size();
        uint64_t metaOff = cntOff + Align64(totalContent);
        multiCia.assign((size_t)(metaOff + PORT_BANNER_META_SIZE), 0u);

        WriteU32LE(&multiCia[0x00], PORT_BANNER_CIA_HEADER_SIZE);
        WriteU32LE(&multiCia[0x08], PORT_BANNER_CERT_CHAIN_SIZE);
        WriteU32LE(&multiCia[0x0C], PORT_BANNER_TICKET_SIZE);
        WriteU32LE(&multiCia[0x10], multiTmdSize);
        WriteU32LE(&multiCia[0x14], PORT_BANNER_META_SIZE);
        WriteU64LE(&multiCia[0x18], totalContent);
        multiCia[0x20] = 0xC0u;
        memcpy(&multiCia[(size_t)certOff], certs, PORT_BANNER_CERT_CHAIN_SIZE);

        uint8_t *tik = &multiCia[(size_t)tikOff];
        WriteU32BE(tik, 0x00010004u);
        WriteU64BE(tik + 0x140u + 0x9Cu, titleId);
        WriteU16BE(tik + 0x140u + 0xA6u, 0x0500u);

        uint8_t *tmd = &multiCia[(size_t)tmdOff];
        WriteU32BE(tmd, 0x00010004u);
        uint8_t *tb = tmd + 0x140u;
        WriteU64BE(tb + 0x4Cu, titleId);
        WriteU16BE(tb + 0x9Cu, 0x0500u);
        WriteU16BE(tb + 0x9Eu, 2u);
        uint8_t *infos = tb + 0xC4u;
        uint8_t *chunks = infos + 64u * 0x24u;
        WriteU16BE(chunks + 0x04u, 0u);
        WriteU64BE(chunks + 0x08u, rawNcch.size());
        Sha256Bytes(&rawNcch[0], rawNcch.size(), chunks + 0x10u);
        WriteU32BE(chunks + 0x30u, 1u);
        WriteU16BE(chunks + 0x34u, 1u);
        WriteU64BE(chunks + 0x38u, content1.size());
        Sha256Bytes(&content1[0], content1.size(), chunks + 0x40u);
        WriteU16BE(infos + 0x00u, 0u);
        WriteU16BE(infos + 0x02u, 2u);
        Sha256Bytes(chunks, 2u * 0x30u, infos + 0x04u);
        Sha256Bytes(infos, 64u * 0x24u, tb + 0xA4u);

        memcpy(&multiCia[(size_t)cntOff], &rawNcch[0], rawNcch.size());
        memcpy(&multiCia[(size_t)(cntOff + rawNcch.size())], &content1[0], content1.size());
        memcpy(&multiCia[(size_t)metaOff], &deps[0], deps.size());
        WriteU32LE(&multiCia[(size_t)metaOff + 0x300u], 2u);
        memcpy(&multiCia[(size_t)metaOff + 0x400u], &origIcon[0], PORT_BANNER_SMDH_SIZE);
    }
    std::vector<uint8_t> multiPatched;
    PortBannerReadStream multiIn = {VecReadAt, &multiCia, multiCia.size()};
    PortBannerWriteStream multiOut = {VecWrite, &multiPatched};
    st = PortBannerPatchCiaStream(
        &multiIn, titleId, true, 0x0500u,
        &bigBanner[0], (uint32_t)bigBanner.size(),
        &newIcon1[0], (uint32_t)newIcon1.size(),
        &multiOut, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    VerifyCia(multiPatched, titleId, 0x0501u, certs, deps, code, bigBanner, newIcon1, emptyRomfs, content1);
}

void TestRejectionGuards()
{
    const uint64_t titleId = 0x000400000F8A5A00ULL;
    uint8_t certs[PORT_BANNER_CERT_CHAIN_SIZE];
    BuildSyntheticCertChain(certs);
    std::vector<uint8_t> deps = MakePattern(0x180u, 0x12u);
    std::vector<uint8_t> code = MakePattern(0x600u, 0x23u);
    std::vector<uint8_t> banner = MakePattern(0x300u, 0x34u);
    std::vector<uint8_t> icon = MakeSmdh(0x45u);
    std::vector<uint8_t> romfs = MakePattern(0x600u, 0x56u);

    std::vector<uint8_t> out;
    PortBannerWriteStream outStream = {VecWrite, &out};

    // Encrypted NCCH rejected.
    std::vector<uint8_t> encNcch = BuildSyntheticNcch(titleId, 0u, deps, code, banner, icon, romfs, 1u);
    encNcch[0x18F] = 0x00u;
    PortBannerReadStream encIn = {VecReadAt, &encNcch, encNcch.size()};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&encIn, certs, titleId, 1u, &banner[0], (uint32_t)banner.size(),
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_ENCRYPTED);

    // Non-512-byte media unit size rejected.
    std::vector<uint8_t> badUnit = BuildSyntheticNcch(titleId, 0u, deps, code, banner, icon, romfs, 1u);
    badUnit[0x18E] = 1u;
    PortBannerReadStream unitIn = {VecReadAt, &badUnit, badUnit.size()};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&unitIn, certs, titleId, 1u, &banner[0], (uint32_t)banner.size(),
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_BAD_NCCH);

    // Detached RomFS (gap between ExeFS and RomFS) rejected.
    std::vector<uint8_t> detached = BuildSyntheticNcch(titleId, 0u, deps, code, banner, icon, romfs, 1u);
    uint32_t oldRomfsOff = ReadU32LE(&detached[0x1B0]);
    WriteU32LE(&detached[0x1B0], oldRomfsOff + 1u);
    WriteU32LE(&detached[0x104], ReadU32LE(&detached[0x104]) + 1u);
    detached.resize(detached.size() + 0x200u, 0u);
    PortBannerReadStream detIn = {VecReadAt, &detached, detached.size()};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&detIn, certs, titleId, 1u, &banner[0], (uint32_t)banner.size(),
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_BAD_ROMFS);

    // RomFS before ExeFS rejected.
    std::vector<uint8_t> before = BuildSyntheticNcch(titleId, 0u, deps, code, banner, icon, romfs, 1u);
    WriteU32LE(&before[0x1B0], 2u);
    PortBannerReadStream befIn = {VecReadAt, &before, before.size()};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&befIn, certs, titleId, 1u, &banner[0], (uint32_t)banner.size(),
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_BAD_ROMFS);

    // Title ID mismatch rejected.
    std::vector<uint8_t> good = BuildSyntheticNcch(titleId, 0u, deps, code, banner, icon, romfs, 1u);
    PortBannerReadStream goodIn = {VecReadAt, &good, good.size()};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&goodIn, certs, titleId + 1u, 1u, &banner[0], (uint32_t)banner.size(),
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_TITLE_MISMATCH);

    // Invalid icon size rejected.
    CHECK(PortBannerBuildPatchedCiaFromNcch(&goodIn, certs, titleId, 1u, NULL, 0u,
                                            &icon[0], 0x100u, &outStream, NULL, NULL) == PORT_BANNER_ERR_INVALID_ARG);

    // 0xFFFF installed version overflow on CIA patch rejected.
    std::vector<uint8_t> builtCia;
    PortBannerWriteStream builtOut = {VecWrite, &builtCia};
    CHECK(PortBannerBuildPatchedCiaFromNcch(&goodIn, certs, titleId, 0x0100u, NULL, 0u, NULL, 0u,
                                            &builtOut, NULL, NULL) == PORT_BANNER_OK);
    PortBannerReadStream ciaIn = {VecReadAt, &builtCia, builtCia.size()};
    out.clear();
    CHECK(PortBannerPatchCiaStream(&ciaIn, titleId, true, 0xFFFFu, &banner[0], (uint32_t)banner.size(),
                                   NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_VERSION_OVERFLOW);

    // Overflow guard when new banner size would overflow u32 ExeFS cursor.
    CHECK(PortBannerBuildPatchedCiaFromNcch(&goodIn, certs, titleId, 1u, &banner[0], 0xFFFFFF00u,
                                            NULL, 0u, &outStream, NULL, NULL) == PORT_BANNER_ERR_BAD_EXEFS);
}

void SetDpfsBit(uint8_t *bitmap, uint64_t index)
{
    size_t wordOff = (size_t)(index / 32u) * 4u;
    uint32_t w = ReadU32LE(bitmap + wordOff);
    w |= (1u << (31u - (uint32_t)(index % 32u)));
    WriteU32LE(bitmap + wordOff, w);
}

// Build a synthetic DIFF/DIFI/DPFS/IVFC container holding scrambled certs across mixed DPFS copies.
std::vector<uint8_t> BuildSyntheticDiffCertsDb(bool useSecondaryTable, bool useLevel1Copy1,
                                               const uint8_t expectedChain[PORT_BANNER_CERT_CHAIN_SIZE],
                                               bool omitCpCert)
{
    std::vector<uint8_t> decoy1 = BuildSyntheticCert(0x10004u, 1u, "Root-CA00000004", "XS00000009", 0x99u);
    std::vector<uint8_t> decoy2 = BuildSyntheticCert(0x10005u, 2u, "Root-CA00000003", "DP00000001", 0x88u);

    // Build CERT payload with certs deliberately scrambled relative to CIA order.
    std::vector<uint8_t> certData(0x10u, 0u);
    memcpy(&certData[0], "CERT", 4u);
    auto append = [&](const uint8_t *src, size_t n) { certData.insert(certData.end(), src, src + n); };
    append(&decoy1[0], decoy1.size());
    if (!omitCpCert)
        append(expectedChain + 0x700u, 0x300u);  // CP first
    append(&decoy2[0], decoy2.size());
    append(expectedChain + 0x000u, 0x400u);      // CA second
    append(expectedChain + 0x400u, 0x300u);      // XS third
    WriteU32LE(&certData[8], (uint32_t)(certData.size() - 0x10u));

    const uint32_t l3Shift = 9u;  // 512-byte blocks
    const uint32_t l3Block = 1u << l3Shift;
    const uint64_t dataAt = 0x200u;  // Non-zero IVFC data offset inside DPFS level 3.
    uint64_t l3Bytes = ((dataAt + certData.size() + l3Block - 1u) / l3Block) * l3Block;
    uint64_t l3Blocks = l3Bytes / l3Block;

    const uint32_t l2Shift = 2u;  // 4-byte blocks in level 2 (1 bit per 32 l3 blocks in level 1).
    uint64_t l2Bytes = ((l3Blocks + 31u) / 32u) * 4u;
    if (l2Bytes < 8u)
        l2Bytes = 8u;
    uint64_t l1Bytes = 4u;

    const uint64_t primaryTable = 0x200u;
    const uint64_t secondaryTable = 0x400u;
    const uint64_t activeTable = useSecondaryTable ? secondaryTable : primaryTable;
    const uint64_t ivfcRel = 0x50u;
    const uint64_t dpfsRel = 0xC0u;
    const uint64_t partition = 0x800u;

    const uint64_t l1Rel = 0u;
    const uint64_t l2Rel = l1Rel + l1Bytes * 2u;
    const uint64_t l3Rel = l2Rel + l2Bytes * 2u;
    uint64_t totalSize = partition + l3Rel + l3Bytes * 2u;

    std::vector<uint8_t> diff((size_t)totalSize, 0xEEu);

    // DIFF header at 0x100.
    memset(&diff[0x100], 0, 0x34u);
    memcpy(&diff[0x100], "DIFF", 4u);
    WriteU64LE(&diff[0x108], secondaryTable);
    WriteU64LE(&diff[0x110], primaryTable);
    WriteU64LE(&diff[0x120], partition);
    WriteU32LE(&diff[0x130], useSecondaryTable ? 1u : 0u);

    // DIFI at activeTable.
    uint8_t *difi = &diff[(size_t)activeTable];
    memset(difi, 0, 0x44u);
    memcpy(difi, "DIFI", 4u);
    WriteU64LE(difi + 0x08u, ivfcRel);
    WriteU64LE(difi + 0x18u, dpfsRel);
    difi[0x38u] = 0u;
    difi[0x39u] = useLevel1Copy1 ? 1u : 0u;

    // IVFC at activeTable + ivfcRel.
    uint8_t *ivfc = &diff[(size_t)(activeTable + ivfcRel)];
    memset(ivfc, 0, 0x68u);
    memcpy(ivfc, "IVFC", 4u);
    WriteU64LE(ivfc + 0x58u, dataAt);
    WriteU64LE(ivfc + 0x60u, (uint64_t)certData.size());

    // DPFS at activeTable + dpfsRel.
    uint8_t *dpfs = &diff[(size_t)(activeTable + dpfsRel)];
    memset(dpfs, 0, 0x50u);
    memcpy(dpfs, "DPFS", 4u);
    WriteU64LE(dpfs + 0x08u, l1Rel);
    WriteU64LE(dpfs + 0x10u, l1Bytes);
    WriteU32LE(dpfs + 0x18u, 0u);
    WriteU64LE(dpfs + 0x20u, l2Rel);
    WriteU64LE(dpfs + 0x28u, l2Bytes);
    WriteU32LE(dpfs + 0x30u, l2Shift);
    WriteU64LE(dpfs + 0x38u, l3Rel);
    WriteU64LE(dpfs + 0x40u, l3Bytes);
    WriteU32LE(dpfs + 0x48u, l3Shift);

    // Zero all bitmap copies, then set alternating level 3 copy bits across blocks.
    uint8_t *l1Copy = &diff[(size_t)(partition + l1Rel + (useLevel1Copy1 ? l1Bytes : 0u))];
    memset(&diff[(size_t)(partition + l1Rel)], 0, (size_t)(l1Bytes * 2u));
    memset(&diff[(size_t)(partition + l2Rel)], 0, (size_t)(l2Bytes * 2u));
    // Point level2 block 0 to copy 1 via level1 bit 0, exercising both bitmap levels.
    SetDpfsBit(l1Copy, 0u);
    uint8_t *l2Active = &diff[(size_t)(partition + l2Rel + l2Bytes)];

    for (uint64_t b = 0; b < l3Blocks; b++) {
        uint64_t chosenCopy = (b & 1u) != 0u ? 1u : 0u;
        if (chosenCopy == 1u)
            SetDpfsBit(l2Active, b);
        uint64_t blockStart = b * l3Block;
        uint8_t *dstBlock = &diff[(size_t)(partition + l3Rel + chosenCopy * l3Bytes + blockStart)];
        memset(dstBlock, 0, l3Block);
        for (uint64_t i = 0; i < l3Block; i++) {
            uint64_t pos = blockStart + i;
            if (pos >= dataAt && pos < dataAt + certData.size())
                dstBlock[i] = certData[(size_t)(pos - dataAt)];
        }
    }
    return diff;
}

void TestDiffCertExtraction()
{
    uint8_t expected[PORT_BANNER_CERT_CHAIN_SIZE];
    BuildSyntheticCertChain(expected);

    // Primary table + level1 copy 0.
    std::vector<uint8_t> diffPrimary = BuildSyntheticDiffCertsDb(false, false, expected, false);
    PortBannerReadStream s1 = {VecReadAt, &diffPrimary, diffPrimary.size()};
    uint8_t extracted[PORT_BANNER_CERT_CHAIN_SIZE];
    memset(extracted, 0, sizeof(extracted));
    CHECK(PortBannerExtractCertChainFromDiff(&s1, extracted) == PORT_BANNER_OK);
    CHECK(memcmp(extracted, expected, PORT_BANNER_CERT_CHAIN_SIZE) == 0);

    // Secondary table + level1 copy 1.
    std::vector<uint8_t> diffSecondary = BuildSyntheticDiffCertsDb(true, true, expected, false);
    PortBannerReadStream s2 = {VecReadAt, &diffSecondary, diffSecondary.size()};
    memset(extracted, 0, sizeof(extracted));
    CHECK(PortBannerExtractCertChainFromDiff(&s2, extracted) == PORT_BANNER_OK);
    CHECK(memcmp(extracted, expected, PORT_BANNER_CERT_CHAIN_SIZE) == 0);

    // Large level 2 bitmap (> 16 KiB per copy -> > 32 KiB total) exercises on-demand word reads.
    {
        std::vector<uint8_t> bigBitmap = diffPrimary;
        // Expand level2 to 0x5000 bytes per copy (0xA000 total > 32 KiB cache threshold).
        const uint64_t partition = 0x800u;
        const uint64_t l1Bytes = 4u;
        const uint64_t newL2Bytes = 0x5000u;
        const uint64_t oldL2Rel = 8u;
        const uint64_t oldL2Bytes = 8u;
        const uint64_t oldL3Rel = oldL2Rel + oldL2Bytes * 2u;
        const uint64_t oldL3Bytes = (bigBitmap.size() - (size_t)(partition + oldL3Rel)) / 2u;
        const uint64_t newL3Rel = oldL2Rel + newL2Bytes * 2u;
        std::vector<uint8_t> expanded((size_t)(partition + newL3Rel + oldL3Bytes * 2u), 0u);
        memcpy(&expanded[0], &bigBitmap[0], (size_t)(partition + oldL2Rel));
        // Copy active l2 copy 1 bits into expanded l2 copy 1.
        memcpy(&expanded[(size_t)(partition + oldL2Rel + newL2Bytes)],
               &bigBitmap[(size_t)(partition + oldL2Rel + oldL2Bytes)], (size_t)oldL2Bytes);
        // Copy both l3 copies.
        memcpy(&expanded[(size_t)(partition + newL3Rel)],
               &bigBitmap[(size_t)(partition + oldL3Rel)], (size_t)(oldL3Bytes * 2u));
        // Update DPFS header inside primary table (0x200 + 0xC0 = 0x2C0).
        WriteU64LE(&expanded[0x2C0u + 0x28u], newL2Bytes);
        WriteU64LE(&expanded[0x2C0u + 0x38u], newL3Rel);
        (void)l1Bytes;

        PortBannerReadStream sBig = {VecReadAt, &expanded, expanded.size()};
        memset(extracted, 0, sizeof(extracted));
        CHECK(PortBannerExtractCertChainFromDiff(&sBig, extracted) == PORT_BANNER_OK);
        CHECK(memcmp(extracted, expected, PORT_BANNER_CERT_CHAIN_SIZE) == 0);
    }

    // Missing required CP cert fails cleanly.
    std::vector<uint8_t> missingCp = BuildSyntheticDiffCertsDb(false, false, expected, true);
    PortBannerReadStream s3 = {VecReadAt, &missingCp, missingCp.size()};
    CHECK(PortBannerExtractCertChainFromDiff(&s3, extracted) == PORT_BANNER_ERR_MISSING_CERTS);

    // External IVFC data flag rejected.
    std::vector<uint8_t> extDiff = diffPrimary;
    extDiff[0x200u + 0x38u] = 1u;
    PortBannerReadStream s4 = {VecReadAt, &extDiff, extDiff.size()};
    CHECK(PortBannerExtractCertChainFromDiff(&s4, extracted) == PORT_BANNER_ERR_BAD_DIFF);

    // Corrupt DIFF magic rejected.
    std::vector<uint8_t> badMagic = diffPrimary;
    badMagic[0x100u] = 'X';
    PortBannerReadStream s5 = {VecReadAt, &badMagic, badMagic.size()};
    CHECK(PortBannerExtractCertChainFromDiff(&s5, extracted) == PORT_BANNER_ERR_BAD_DIFF);
}

}  // namespace

int main()
{
    TestTmdVersionBump();
    TestNcchBuildAndCiaPatch();
    TestRejectionGuards();
    TestDiffCertExtraction();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
