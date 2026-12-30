#include "banner_builder_3ds.h"
#include "banner_cgfx_3ds.h"
#include "updater_core_3ds.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Minimal stubs required by persistence_3ds.cpp in standalone host tests.
static std::string gTestUserDir;
const char *PortGameUserDirectory() { return gTestUserDir.c_str(); }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}

namespace {

int gFailures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                       \
            ++gFailures;                                                                                               \
        }                                                                                                              \
    } while (0)

uint32_t ReadU32LE(const uint8_t *p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t ReadU16BE(const uint8_t *p)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | static_cast<uint16_t>(p[1]));
}

uint64_t ReadU64LE(const uint8_t *p)
{
    return static_cast<uint64_t>(ReadU32LE(p)) | (static_cast<uint64_t>(ReadU32LE(p + 4u)) << 32);
}

uint64_t ReadU64BE(const uint8_t *p)
{
    uint64_t v = 0u;
    for (int i = 0; i < 8; ++i)
        v = (v << 8) | p[i];
    return v;
}

void WriteU16LE(std::vector<uint8_t> &buf, size_t off, uint16_t v)
{
    buf[off + 0u] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1u] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void WriteU32LE(std::vector<uint8_t> &buf, size_t off, uint32_t v)
{
    buf[off + 0u] = static_cast<uint8_t>(v & 0xFFu);
    buf[off + 1u] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 2u] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    buf[off + 3u] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

void WriteU64LE(std::vector<uint8_t> &buf, size_t off, uint64_t v)
{
    WriteU32LE(buf, off, static_cast<uint32_t>(v & 0xFFFFFFFFu));
    WriteU32LE(buf, off + 4u, static_cast<uint32_t>(v >> 32));
}

void WriteU16BE(std::vector<uint8_t> &buf, size_t off, uint16_t v)
{
    buf[off + 0u] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 1u] = static_cast<uint8_t>(v & 0xFFu);
}

void WriteU32BE(std::vector<uint8_t> &buf, size_t off, uint32_t v)
{
    buf[off + 0u] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    buf[off + 1u] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    buf[off + 2u] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    buf[off + 3u] = static_cast<uint8_t>(v & 0xFFu);
}

void WriteU64BE(std::vector<uint8_t> &buf, size_t off, uint64_t v)
{
    for (int i = 0; i < 8; ++i)
        buf[off + static_cast<size_t>(i)] = static_cast<uint8_t>((v >> (56 - i * 8)) & 0xFFu);
}

void AppendU16LE(std::vector<uint8_t> &out, uint16_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void AppendU32LE(std::vector<uint8_t> &out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void AppendF32LE(std::vector<uint8_t> &out, float f)
{
    uint32_t bits = 0u;
    std::memcpy(&bits, &f, sizeof(bits));
    AppendU32LE(out, bits);
}

void Sha256Bytes(const uint8_t *data, size_t len, uint8_t out[32])
{
    PortUpdateSha256 ctx;
    PortUpdateSha256Init(&ctx);
    PortUpdateSha256Update(&ctx, data, len);
    PortUpdateSha256Final(&ctx, out);
}

bool WriteFileAll(const std::string &path, const void *data, size_t len)
{
    FILE *fp = std::fopen(path.c_str(), "wb");
    if (!fp)
        return false;
    bool ok = (len == 0u) || (std::fwrite(data, 1u, len, fp) == len);
    if (std::fclose(fp) != 0)
        ok = false;
    return ok;
}

bool ReadFileAll(const std::string &path, std::vector<uint8_t> *out)
{
    out->clear();
    FILE *fp = std::fopen(path.c_str(), "rb");
    if (!fp)
        return false;
    std::fseek(fp, 0L, SEEK_END);
    long sz = std::ftell(fp);
    std::fseek(fp, 0L, SEEK_SET);
    if (sz < 0) {
        std::fclose(fp);
        return false;
    }
    out->resize(static_cast<size_t>(sz));
    bool ok = (sz == 0) || (std::fread(out->data(), 1u, static_cast<size_t>(sz), fp) == static_cast<size_t>(sz));
    std::fclose(fp);
    return ok;
}

// Wrap a RenderWare chunk payload with its 12-byte header.
std::vector<uint8_t> RwChunk(uint32_t id, const std::vector<uint8_t> &body)
{
    std::vector<uint8_t> out;
    out.reserve(12u + body.size());
    AppendU32LE(out, id);
    AppendU32LE(out, static_cast<uint32_t>(body.size()));
    AppendU32LE(out, 0x1803FFFFu);
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

// Build a synthetic PC D3D9 32-bit BGRA RenderWare TXD containing named solid-color textures.
std::vector<uint8_t> BuildSyntheticTxd(const std::vector<std::string> &names, uint16_t width, uint16_t height)
{
    std::vector<uint8_t> txdBody;
    {
        std::vector<uint8_t> hdr;
        AppendU16LE(hdr, static_cast<uint16_t>(names.size()));
        AppendU16LE(hdr, 2u);
        auto chunk = RwChunk(0x0001u, hdr);
        txdBody.insert(txdBody.end(), chunk.begin(), chunk.end());
    }

    for (size_t i = 0; i < names.size(); ++i) {
        std::vector<uint8_t> natStruct;
        AppendU32LE(natStruct, 9u);          // D3D9 platform
        AppendU32LE(natStruct, 0x00001106u); // filter/wrap
        char nameBuf[32];
        std::memset(nameBuf, 0, sizeof(nameBuf));
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", names[i].c_str());
        natStruct.insert(natStruct.end(), nameBuf, nameBuf + 32);
        char maskBuf[32];
        std::memset(maskBuf, 0, sizeof(maskBuf));
        natStruct.insert(natStruct.end(), maskBuf, maskBuf + 32);
        AppendU32LE(natStruct, 0x0500u);     // C8888
        AppendU32LE(natStruct, 21u);         // D3DFMT_A8R8G8B8
        AppendU16LE(natStruct, width);
        AppendU16LE(natStruct, height);
        natStruct.push_back(32u);            // depth
        natStruct.push_back(1u);             // mipCount
        natStruct.push_back(4u);             // rasterType
        natStruct.push_back(0u);             // compression (none)

        const uint32_t dataSize = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 4u;
        AppendU32LE(natStruct, dataSize);
        for (uint32_t p = 0; p < static_cast<uint32_t>(width) * static_cast<uint32_t>(height); ++p) {
            natStruct.push_back(static_cast<uint8_t>(40u + (i * 37u) % 180u));
            natStruct.push_back(static_cast<uint8_t>(90u + (p * 3u) % 140u));
            natStruct.push_back(static_cast<uint8_t>(50u + (i * 53u) % 180u));
            natStruct.push_back(255u);
        }

        std::vector<uint8_t> texNative;
        auto sc = RwChunk(0x0001u, natStruct);
        auto ex = RwChunk(0x0003u, std::vector<uint8_t>());
        texNative.insert(texNative.end(), sc.begin(), sc.end());
        texNative.insert(texNative.end(), ex.begin(), ex.end());
        auto tn = RwChunk(0x0015u, texNative);
        txdBody.insert(txdBody.end(), tn.begin(), tn.end());
    }

    auto tailExt = RwChunk(0x0003u, std::vector<uint8_t>());
    txdBody.insert(txdBody.end(), tailExt.begin(), tailExt.end());
    return RwChunk(0x0016u, txdBody);
}

// Build a minimal valid PC RenderWare Clump DFF with one textured triangle mesh.
std::vector<uint8_t> BuildSyntheticDff(const std::string &texName)
{
    std::vector<uint8_t> clumpBody;
    {
        std::vector<uint8_t> hdr;
        AppendU32LE(hdr, 1u); // numAtomics
        AppendU32LE(hdr, 0u); // numLights
        AppendU32LE(hdr, 0u); // numCameras
        auto c = RwChunk(0x0001u, hdr);
        clumpBody.insert(clumpBody.end(), c.begin(), c.end());
    }

    // Frame List (1 identity root frame).
    {
        std::vector<uint8_t> flStruct;
        AppendU32LE(flStruct, 1u);
        const float mat[12] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 12; ++i)
            AppendF32LE(flStruct, mat[i]);
        AppendU32LE(flStruct, 0xFFFFFFFFu); // parent = -1
        AppendU32LE(flStruct, 0u);          // flags
        std::vector<uint8_t> flBody;
        auto sc = RwChunk(0x0001u, flStruct);
        auto ex = RwChunk(0x0003u, std::vector<uint8_t>());
        flBody.insert(flBody.end(), sc.begin(), sc.end());
        flBody.insert(flBody.end(), ex.begin(), ex.end());
        auto fl = RwChunk(0x000Eu, flBody);
        clumpBody.insert(clumpBody.end(), fl.begin(), fl.end());
    }

    // Geometry List (1 geometry: 3 vertices, 1 triangle, UV + prelit).
    {
        std::vector<uint8_t> gStruct;
        const uint32_t flags = 0x00000001u | 0x00000002u | 0x00000004u | 0x00000008u | (1u << 16);
        AppendU32LE(gStruct, flags);
        AppendU32LE(gStruct, 1u); // numTriangles
        AppendU32LE(gStruct, 3u); // numVertices
        AppendU32LE(gStruct, 1u); // numMorphTargets
        // Prelit RGBA for 3 vertices
        for (int i = 0; i < 3; ++i) {
            gStruct.push_back(220u);
            gStruct.push_back(220u);
            gStruct.push_back(220u);
            gStruct.push_back(255u);
        }
        // UVs for 3 vertices
        AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 0.0f);
        AppendF32LE(gStruct, 1.0f); AppendF32LE(gStruct, 0.0f);
        AppendF32LE(gStruct, 0.5f); AppendF32LE(gStruct, 1.0f);
        // Triangle (v2, v1, matId, v3)
        AppendU16LE(gStruct, 1u);
        AppendU16LE(gStruct, 0u);
        AppendU16LE(gStruct, 0u);
        AppendU16LE(gStruct, 2u);
        // Bounding sphere (x, y, z, r) + hasVertices=1 + hasNormals=0
        AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 2.0f);
        AppendU32LE(gStruct, 1u);
        AppendU32LE(gStruct, 0u);
        // 3 positions
        AppendF32LE(gStruct, -1.0f); AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 0.0f);
        AppendF32LE(gStruct, 1.0f);  AppendF32LE(gStruct, 0.0f); AppendF32LE(gStruct, 0.0f);
        AppendF32LE(gStruct, 0.0f);  AppendF32LE(gStruct, 1.5f); AppendF32LE(gStruct, 0.5f);

        // Material list (1 textured material)
        std::vector<uint8_t> mlStruct;
        AppendU32LE(mlStruct, 1u);
        AppendU32LE(mlStruct, 0xFFFFFFFFu);

        std::vector<uint8_t> matStruct;
        AppendU32LE(matStruct, 0u);          // flags
        matStruct.push_back(255u); matStruct.push_back(255u); matStruct.push_back(255u); matStruct.push_back(255u);
        AppendU32LE(matStruct, 0u);          // unused
        AppendU32LE(matStruct, 1u);          // isTextured
        AppendF32LE(matStruct, 1.0f); AppendF32LE(matStruct, 1.0f); AppendF32LE(matStruct, 1.0f);

        std::vector<uint8_t> texStruct;
        AppendU16LE(texStruct, 0x1106u);
        AppendU16LE(texStruct, 1u);
        std::vector<uint8_t> texStr(texName.begin(), texName.end());
        texStr.push_back(0u);
        while (texStr.size() % 4u != 0u) texStr.push_back(0u);
        std::vector<uint8_t> emptyStr(4u, 0u);
        std::vector<uint8_t> texBody;
        auto ts = RwChunk(0x0001u, texStruct);
        auto tn = RwChunk(0x0002u, texStr);
        auto tm = RwChunk(0x0002u, emptyStr);
        auto te = RwChunk(0x0003u, std::vector<uint8_t>());
        texBody.insert(texBody.end(), ts.begin(), ts.end());
        texBody.insert(texBody.end(), tn.begin(), tn.end());
        texBody.insert(texBody.end(), tm.begin(), tm.end());
        texBody.insert(texBody.end(), te.begin(), te.end());

        std::vector<uint8_t> matBody;
        auto ms = RwChunk(0x0001u, matStruct);
        auto tc = RwChunk(0x0006u, texBody);
        auto me = RwChunk(0x0003u, std::vector<uint8_t>());
        matBody.insert(matBody.end(), ms.begin(), ms.end());
        matBody.insert(matBody.end(), tc.begin(), tc.end());
        matBody.insert(matBody.end(), me.begin(), me.end());

        std::vector<uint8_t> mlBody;
        auto mls = RwChunk(0x0001u, mlStruct);
        auto mc = RwChunk(0x0007u, matBody);
        mlBody.insert(mlBody.end(), mls.begin(), mls.end());
        mlBody.insert(mlBody.end(), mc.begin(), mc.end());

        std::vector<uint8_t> geomBody;
        auto gs = RwChunk(0x0001u, gStruct);
        auto ml = RwChunk(0x0008u, mlBody);
        auto ge = RwChunk(0x0003u, std::vector<uint8_t>());
        geomBody.insert(geomBody.end(), gs.begin(), gs.end());
        geomBody.insert(geomBody.end(), ml.begin(), ml.end());
        geomBody.insert(geomBody.end(), ge.begin(), ge.end());

        std::vector<uint8_t> glStruct;
        AppendU32LE(glStruct, 1u);
        std::vector<uint8_t> glBody;
        auto gls = RwChunk(0x0001u, glStruct);
        auto gc = RwChunk(0x000Fu, geomBody);
        glBody.insert(glBody.end(), gls.begin(), gls.end());
        glBody.insert(glBody.end(), gc.begin(), gc.end());
        auto gl = RwChunk(0x001Au, glBody);
        clumpBody.insert(clumpBody.end(), gl.begin(), gl.end());
    }

    // Atomic referencing frame 0, geometry 0.
    {
        std::vector<uint8_t> aStruct;
        AppendU32LE(aStruct, 0u);
        AppendU32LE(aStruct, 0u);
        AppendU32LE(aStruct, 5u);
        AppendU32LE(aStruct, 0u);
        std::vector<uint8_t> aBody;
        auto as = RwChunk(0x0001u, aStruct);
        auto ae = RwChunk(0x0003u, std::vector<uint8_t>());
        aBody.insert(aBody.end(), as.begin(), as.end());
        aBody.insert(aBody.end(), ae.begin(), ae.end());
        auto ac = RwChunk(0x0014u, aBody);
        clumpBody.insert(clumpBody.end(), ac.begin(), ac.end());
    }

    auto ce = RwChunk(0x0003u, std::vector<uint8_t>());
    clumpBody.insert(clumpBody.end(), ce.begin(), ce.end());
    return RwChunk(0x0010u, clumpBody);
}

// Build a synthetic VER2 IMG archive containing named entries padded to 2048-byte sectors.
std::vector<uint8_t> BuildSyntheticImg(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &entries)
{
    const uint32_t count = static_cast<uint32_t>(entries.size());
    const uint32_t headerBytes = 8u + count * 32u;
    const uint32_t dataStartSector = (headerBytes + 2047u) / 2048u;

    std::vector<uint8_t> img(static_cast<size_t>(dataStartSector) * 2048u, 0u);
    std::memcpy(img.data(), "VER2", 4u);
    WriteU32LE(img, 4u, count);

    uint32_t curSector = dataStartSector;
    for (uint32_t i = 0; i < count; ++i) {
        const auto &blob = entries[i].second;
        const uint32_t sectors = static_cast<uint32_t>((blob.size() + 2047u) / 2048u);
        const size_t dirOff = 8u + static_cast<size_t>(i) * 32u;
        WriteU32LE(img, dirOff + 0u, curSector);
        WriteU16LE(img, dirOff + 4u, static_cast<uint16_t>(sectors));
        WriteU16LE(img, dirOff + 6u, 0u);
        std::snprintf(reinterpret_cast<char *>(img.data() + dirOff + 8u), 24u, "%s", entries[i].first.c_str());

        const size_t byteOff = static_cast<size_t>(curSector) * 2048u;
        img.resize(byteOff + static_cast<size_t>(sectors) * 2048u, 0u);
        if (!blob.empty())
            std::memcpy(img.data() + byteOff, blob.data(), blob.size());
        curSector += sectors;
    }
    return img;
}

bool CreateSyntheticGameRoot(const std::string &root)
{
    mkdir((root + "/models").c_str(), 0755);
    mkdir((root + "/models/txd").c_str(), 0755);
    mkdir((root + "/data").c_str(), 0755);
    mkdir((root + "/audio").c_str(), 0755);
    mkdir((root + "/audio/CONFIG").c_str(), 0755);
    mkdir((root + "/audio/SFX").c_str(), 0755);

    std::vector<std::pair<std::string, std::vector<uint8_t>>> imgEntries;
    imgEntries.push_back(std::make_pair("greenwoo.dff", BuildSyntheticDff("carbody")));
    imgEntries.push_back(std::make_pair("greenwoo.txd", BuildSyntheticTxd({"carbody"}, 32u, 32u)));
    imgEntries.push_back(std::make_pair("fam1.dff", BuildSyntheticDff("pedtex")));
    imgEntries.push_back(std::make_pair("fam1.txd", BuildSyntheticTxd({"pedtex"}, 32u, 32u)));
    auto img = BuildSyntheticImg(imgEntries);
    if (!WriteFileAll(root + "/models/gta3.img", img.data(), img.size()))
        return false;

    auto loadscs = BuildSyntheticTxd({"loadsc0", "loadsc8"}, 64u, 64u);
    if (!WriteFileAll(root + "/models/txd/LOADSCS.txd", loadscs.data(), loadscs.size()))
        return false;

    const char *carcols = "col\n0,0,0\n245,245,245\n46,91,32\nend\n";
    if (!WriteFileAll(root + "/data/carcols.dat", carcols, std::strlen(carcols)))
        return false;

    // Synthetic Bank 82 PC PCM16 stereo jingle (4410 frames @ 22050 Hz = 0.2 s).
    std::vector<uint8_t> pakFiles(52u, 0u);
    std::snprintf(reinterpret_cast<char *>(pakFiles.data()), 52u, "FEET");
    if (!WriteFileAll(root + "/audio/CONFIG/PakFiles.dat", pakFiles.data(), pakFiles.size()))
        return false;

    const uint32_t samplesPerCh = 4410u;
    const uint32_t bytesPerCh = samplesPerCh * 2u;
    const uint32_t bankDataBytes = bytesPerCh * 2u;
    std::vector<uint8_t> bankLkup(83u * 12u, 0u);
    bankLkup[82u * 12u + 0u] = 0u;
    WriteU32LE(bankLkup, 82u * 12u + 4u, 0u);
    WriteU32LE(bankLkup, 82u * 12u + 8u, bankDataBytes);
    if (!WriteFileAll(root + "/audio/CONFIG/BankLkup.dat", bankLkup.data(), bankLkup.size()))
        return false;

    std::vector<uint8_t> sfx(4804u + bankDataBytes, 0u);
    WriteU16LE(sfx, 0u, 2u); // 2 mono channels -> 1 stereo tune
    WriteU32LE(sfx, 4u + 0u, 0u);
    WriteU16LE(sfx, 4u + 8u, 22050u);
    WriteU32LE(sfx, 4u + 12u + 0u, bytesPerCh);
    WriteU16LE(sfx, 4u + 12u + 8u, 22050u);
    for (uint32_t i = 0; i < samplesPerCh; ++i) {
        int16_t s = static_cast<int16_t>((i & 16u) ? 5000 : -5000);
        WriteU16LE(sfx, 4804u + i * 2u, static_cast<uint16_t>(s));
        WriteU16LE(sfx, 4804u + bytesPerCh + i * 2u, static_cast<uint16_t>(s));
    }
    return WriteFileAll(root + "/audio/SFX/FEET", sfx.data(), sfx.size());
}

// Build a valid decrypted single-content CIA with ExHeader, ExeFS (code/banner/icon), RomFS, and Meta.
std::vector<uint8_t> BuildSyntheticCia(uint64_t titleId, uint16_t version)
{
    const uint32_t media = 0x200u;
    const std::vector<uint8_t> code(0x600u, 0xA5u);
    const std::vector<uint8_t> oldBanner(0x300u, 0x11u);
    std::vector<uint8_t> oldIcon(PORT_BANNER_SMDH_SIZE, 0x22u);
    std::memcpy(oldIcon.data(), "SMDH", 4u);

    const uint32_t codePad = 0x600u;
    const uint32_t bannerPad = 0x400u;
    const uint32_t iconPad = ((PORT_BANNER_SMDH_SIZE + media - 1u) / media) * media;
    const uint32_t exefsBytes = media + codePad + bannerPad + iconPad;
    std::vector<uint8_t> exefs(exefsBytes, 0u);

    auto setExefsSlot = [&](size_t slot, const char *name, uint32_t off, uint32_t sz, const std::vector<uint8_t> &blob) {
        std::memcpy(exefs.data() + slot * 16u, name, std::strlen(name));
        WriteU32LE(exefs, slot * 16u + 8u, off);
        WriteU32LE(exefs, slot * 16u + 12u, sz);
        std::memcpy(exefs.data() + media + off, blob.data(), blob.size());
        uint8_t hash[32];
        Sha256Bytes(blob.data(), blob.size(), hash);
        std::memcpy(exefs.data() + 0x200u - (slot + 1u) * 32u, hash, 32u);
    };
    setExefsSlot(0u, ".code", 0u, static_cast<uint32_t>(code.size()), code);
    setExefsSlot(1u, "banner", codePad, static_cast<uint32_t>(oldBanner.size()), oldBanner);
    setExefsSlot(2u, "icon", codePad + bannerPad, static_cast<uint32_t>(oldIcon.size()), oldIcon);

    std::vector<uint8_t> exheader(0x800u, 0u);
    WriteU64LE(exheader, 0x1C0u, 0x1000u); // saveDataSize
    std::vector<uint8_t> romfs(0x1000u, 0x5Au);
    std::memcpy(romfs.data(), "IVFC", 4u);

    const uint32_t exefsOffUnits = (media + static_cast<uint32_t>(exheader.size())) / media;
    const uint32_t exefsSizeUnits = exefsBytes / media;
    const uint32_t romfsOffUnits = exefsOffUnits + exefsSizeUnits;
    const uint32_t romfsSizeUnits = static_cast<uint32_t>(romfs.size()) / media;
    const uint32_t ncchSizeUnits = romfsOffUnits + romfsSizeUnits;
    std::vector<uint8_t> ncch(static_cast<size_t>(ncchSizeUnits) * media, 0u);

    std::memcpy(ncch.data() + 0x100u, "NCCH", 4u);
    WriteU32LE(ncch, 0x104u, ncchSizeUnits);
    WriteU64LE(ncch, 0x108u, titleId);
    WriteU64LE(ncch, 0x118u, titleId);
    WriteU32LE(ncch, 0x180u, 0x400u); // exheaderSize
    ncch[0x18Fu] = 0x04u;             // NoCrypto
    WriteU32LE(ncch, 0x1A0u, exefsOffUnits);
    WriteU32LE(ncch, 0x1A4u, exefsSizeUnits);
    WriteU32LE(ncch, 0x1A8u, 1u);     // exefsHashUnits
    WriteU32LE(ncch, 0x1B0u, romfsOffUnits);
    WriteU32LE(ncch, 0x1B4u, romfsSizeUnits);
    WriteU32LE(ncch, 0x1B8u, 1u);     // romfsHashUnits

    std::memcpy(ncch.data() + media, exheader.data(), exheader.size());
    std::memcpy(ncch.data() + static_cast<size_t>(exefsOffUnits) * media, exefs.data(), exefs.size());
    std::memcpy(ncch.data() + static_cast<size_t>(romfsOffUnits) * media, romfs.data(), romfs.size());

    uint8_t h[32];
    Sha256Bytes(exheader.data(), 0x400u, h);
    std::memcpy(ncch.data() + 0x160u, h, 32u);
    Sha256Bytes(exefs.data(), media, h);
    std::memcpy(ncch.data() + 0x1C0u, h, 32u);
    Sha256Bytes(romfs.data(), media, h);
    std::memcpy(ncch.data() + 0x1E0u, h, 32u);

    std::vector<uint8_t> header(PORT_BANNER_CIA_HEADER_SIZE, 0u);
    WriteU32LE(header, 0x00u, PORT_BANNER_CIA_HEADER_SIZE);
    WriteU32LE(header, 0x08u, PORT_BANNER_CERT_CHAIN_SIZE);
    WriteU32LE(header, 0x0Cu, PORT_BANNER_TICKET_SIZE);
    WriteU32LE(header, 0x10u, PORT_BANNER_TMD_SINGLE_SIZE);
    WriteU32LE(header, 0x14u, PORT_BANNER_META_SIZE);
    WriteU64LE(header, 0x18u, ncch.size());
    header[0x20u] = 0x80u;

    std::vector<uint8_t> certs(PORT_BANNER_CERT_CHAIN_SIZE, 0x33u);
    std::vector<uint8_t> ticket(PORT_BANNER_TICKET_SIZE, 0u);
    WriteU32BE(ticket, 0x00u, 0x00010004u);
    WriteU64BE(ticket, 0x140u + 0x9Cu, titleId);
    WriteU16BE(ticket, 0x140u + 0xA6u, version);

    std::vector<uint8_t> tmd(PORT_BANNER_TMD_SINGLE_SIZE, 0u);
    WriteU32BE(tmd, 0x00u, 0x00010004u);
    WriteU64BE(tmd, 0x140u + 0x4Cu, titleId);
    WriteU16BE(tmd, 0x140u + 0x9Cu, version);
    WriteU16BE(tmd, 0x140u + 0x9Eu, 1u); // contentCount
    const size_t infosOff = 0x140u + 0xC4u;
    const size_t chunksOff = infosOff + 64u * 36u;
    WriteU16BE(tmd, chunksOff + 4u, 0u);
    WriteU16BE(tmd, chunksOff + 6u, 0u);
    WriteU64BE(tmd, chunksOff + 8u, ncch.size());
    Sha256Bytes(ncch.data(), ncch.size(), h);
    std::memcpy(tmd.data() + chunksOff + 16u, h, 32u);
    WriteU16BE(tmd, infosOff + 0u, 0u);
    WriteU16BE(tmd, infosOff + 2u, 1u);
    Sha256Bytes(tmd.data() + chunksOff, 48u, h);
    std::memcpy(tmd.data() + infosOff + 4u, h, 32u);
    Sha256Bytes(tmd.data() + infosOff, 64u * 36u, h);
    std::memcpy(tmd.data() + 0x140u + 0xA4u, h, 32u);

    std::vector<uint8_t> meta(PORT_BANNER_META_SIZE, 0u);
    std::memcpy(meta.data() + 0x400u, oldIcon.data(), oldIcon.size());

    std::vector<uint8_t> cia;
    auto appendAligned64 = [&](const std::vector<uint8_t> &sec) {
        cia.insert(cia.end(), sec.begin(), sec.end());
        while (cia.size() % 64u != 0u)
            cia.push_back(0u);
    };
    appendAligned64(header);
    appendAligned64(certs);
    appendAligned64(ticket);
    appendAligned64(tmd);
    appendAligned64(ncch);
    cia.insert(cia.end(), meta.begin(), meta.end());
    return cia;
}

struct VecReadCtx {
    const std::vector<uint8_t> *data;
};

bool VecReadAt(void *raw, uint64_t off, void *dst, size_t len)
{
    VecReadCtx *ctx = reinterpret_cast<VecReadCtx *>(raw);
    if (off + len > ctx->data->size())
        return false;
    std::memcpy(dst, ctx->data->data() + off, len);
    return true;
}

bool VecWrite(void *raw, const void *src, size_t len)
{
    std::vector<uint8_t> *dst = reinterpret_cast<std::vector<uint8_t> *>(raw);
    const uint8_t *bytes = reinterpret_cast<const uint8_t *>(src);
    dst->insert(dst->end(), bytes, bytes + len);
    return true;
}

void TestBannerStatePersistenceAndPromptGating(const std::string &workDir)
{
    const std::string userDir = workDir + "/user";
    mkdir(userDir.c_str(), 0755);
    gTestUserDir = userDir;

    CHECK(!PortBannerShouldPromptFirstLaunch(false, false, userDir.c_str(), 0));
    CHECK(!PortBannerShouldPromptFirstLaunch(true, true, userDir.c_str(), 0));
    CHECK(!PortBannerShouldPromptFirstLaunch(true, false, userDir.c_str(), 1));
    CHECK(!PortBannerShouldPromptFirstLaunch(true, false, userDir.c_str(), 0));

    PortBannerState saved;
    std::memset(&saved, 0, sizeof(saved));
    saved.prompted = true;
    saved.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    saved.appliedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    std::snprintf(saved.appliedVersion, sizeof(saved.appliedVersion), "0.3.2");
    saved.appliedHash = 0x1234ABCDu;
    CHECK(PortBannerSaveState(userDir.c_str(), saved));

    PortBannerState loaded;
    CHECK(PortBannerLoadState(userDir.c_str(), &loaded));
    CHECK(loaded.prompted);
    CHECK(!loaded.declined);
    CHECK(loaded.wantedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(loaded.appliedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(std::strcmp(loaded.appliedVersion, "0.3.2") == 0);
    CHECK(loaded.appliedHash == 0x1234ABCDu);
    CHECK(!PortBannerShouldPromptFirstLaunch(true, false, userDir.c_str(), 0));

    // Simulate interrupted replacement leaving .bak + stale .tmp; recovery must restore intact state.
    const std::string statePath = userDir + "/banner-state.ini";
    const std::string bakPath = statePath + ".bak";
    const std::string tmpPath = statePath + ".tmp";
    CHECK(std::rename(statePath.c_str(), bakPath.c_str()) == 0);
    CHECK(WriteFileAll(tmpPath, "corrupt", 7u));

    PortBannerState recovered;
    CHECK(PortBannerLoadState(userDir.c_str(), &recovered));
    CHECK(recovered.prompted && !recovered.declined);
    CHECK(recovered.wantedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(recovered.appliedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(recovered.appliedHash == 0x1234ABCDu);
    CHECK(access(tmpPath.c_str(), F_OK) != 0);
}

void WriteMinimalRequiredAssets(const std::string &gameDir, uint32_t imgEntries = 1u)
{
    mkdir(gameDir.c_str(), 0755);
    mkdir((gameDir + "/models").c_str(), 0755);
    mkdir((gameDir + "/models/txd").c_str(), 0755);
    uint8_t imgHdr[8] = {'V', 'E', 'R', '2',
                         static_cast<uint8_t>(imgEntries & 0xFFu),
                         static_cast<uint8_t>((imgEntries >> 8) & 0xFFu),
                         static_cast<uint8_t>((imgEntries >> 16) & 0xFFu),
                         static_cast<uint8_t>((imgEntries >> 24) & 0xFFu)};
    uint8_t txdHdr[12] = {0x16u, 0x00u, 0x00u, 0x00u,
                          0x04u, 0x00u, 0x00u, 0x00u,
                          0xFFu, 0xFFu, 0x03u, 0x18u};
    CHECK(WriteFileAll(gameDir + "/models/gta3.img", imgHdr, sizeof(imgHdr)));
    CHECK(WriteFileAll(gameDir + "/models/txd/LOADSCS.txd", txdHdr, sizeof(txdHdr)));
    CHECK(WriteFileAll(gameDir + "/models/player.img", imgHdr, sizeof(imgHdr)));
}

void TestEvaluateLaunchMatrix(const std::string &workDir)
{
    const std::string emptyGame = workDir + "/empty_game";
    const std::string readyGame = workDir + "/ready_game";
    mkdir(emptyGame.c_str(), 0755);
    WriteMinimalRequiredAssets(readyGame);
    const uint32_t readySig = PortBannerComputeAssetsSignature(readyGame.c_str());
    CHECK(readySig != 0u);

    // Fresh install with missing assets defers silently without declining.
    const std::string freshUser = workDir + "/user_fresh";
    mkdir(freshUser.c_str(), 0755);
    const std::string freshState = freshUser + "/banner-state.ini";
    CHECK(PortBannerEvaluateLaunch(false, false, readyGame.c_str(), freshUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, true, readyGame.c_str(), freshUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, emptyGame.c_str(), freshUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(access(freshState.c_str(), F_OK) != 0);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), freshUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Saved custom preference without state file resumes once assets exist.
    CHECK(PortBannerEvaluateLaunch(true, false, emptyGame.c_str(), freshUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), freshUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Older declined state still auto-applies when assets exist and current version is unapplied.
    const std::string declinedUser = workDir + "/user_declined";
    mkdir(declinedUser.c_str(), 0755);
    PortBannerState declined;
    std::memset(&declined, 0, sizeof(declined));
    declined.prompted = true;
    declined.declined = true;
    declined.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    declined.appliedPreset = PORT_BANNER_PRESET_DEFAULT;
    CHECK(PortBannerSaveState(declinedUser.c_str(), declined));
    CHECK(!PortBannerShouldPromptFirstLaunch(true, false, declinedUser.c_str(), 0));
    CHECK(PortBannerEvaluateLaunch(true, false, emptyGame.c_str(), declinedUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), declinedUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), declinedUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), declinedUser.c_str(), 0, "0.4.0") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Interrupted build (no failedAssetSig) defers while assets are missing, then auto-resumes.
    const std::string pendingUser = workDir + "/user_pending";
    mkdir(pendingUser.c_str(), 0755);
    PortBannerState pending;
    std::memset(&pending, 0, sizeof(pending));
    pending.prompted = false;
    pending.declined = false;
    pending.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    pending.appliedPreset = PORT_BANNER_PRESET_DEFAULT;
    pending.failedAssetSig = 0u;
    CHECK(PortBannerSaveState(pendingUser.c_str(), pending));
    CHECK(PortBannerEvaluateLaunch(true, false, emptyGame.c_str(), pendingUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), pendingUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Failed build skips retrying the exact same version and asset signature, then resumes on change.
    const std::string failedUser = workDir + "/user_failed";
    mkdir(failedUser.c_str(), 0755);
    PortBannerState failed;
    std::memset(&failed, 0, sizeof(failed));
    failed.prompted = false;
    failed.declined = false;
    failed.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    failed.appliedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    std::snprintf(failed.appliedVersion, sizeof(failed.appliedVersion), "0.3.1");
    failed.appliedHash = 0x11223344u;
    std::snprintf(failed.failedVersion, sizeof(failed.failedVersion), "0.3.2");
    failed.failedAssetSig = readySig;
    CHECK(PortBannerSaveState(failedUser.c_str(), failed));
    PortBannerState failedLoaded;
    CHECK(PortBannerLoadState(failedUser.c_str(), &failedLoaded));
    CHECK(failedLoaded.appliedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(std::strcmp(failedLoaded.appliedVersion, "0.3.1") == 0);
    CHECK(failedLoaded.appliedHash == 0x11223344u);
    CHECK(std::strcmp(failedLoaded.failedVersion, "0.3.2") == 0);
    CHECK(failedLoaded.failedAssetSig == readySig);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), failedUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), failedUser.c_str(), 1, "0.3.3") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Replacing a required file changes the signature and triggers automatic retry on the same version.
    const std::string fixedGame = workDir + "/fixed_game";
    WriteMinimalRequiredAssets(fixedGame, 2u);
    uint8_t padImg[24];
    std::memset(padImg, 0, sizeof(padImg));
    padImg[0] = 'V';
    padImg[1] = 'E';
    padImg[2] = 'R';
    padImg[3] = '2';
    padImg[4] = 2u;
    CHECK(WriteFileAll(fixedGame + "/models/gta3.img", padImg, sizeof(padImg)));
    const uint32_t fixedSig = PortBannerComputeAssetsSignature(fixedGame.c_str());
    CHECK(fixedSig != 0u && fixedSig != readySig);
    CHECK(PortBannerEvaluateLaunch(true, false, fixedGame.c_str(), failedUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Completed build skips matching version and resumes on version change or zero hash.
    const std::string doneUser = workDir + "/user_done";
    mkdir(doneUser.c_str(), 0755);
    PortBannerState done;
    std::memset(&done, 0, sizeof(done));
    done.prompted = true;
    done.declined = false;
    done.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    done.appliedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    std::snprintf(done.appliedVersion, sizeof(done.appliedVersion), "0.3.2");
    done.appliedHash = 0xCAFEBABEu;
    CHECK(PortBannerSaveState(doneUser.c_str(), done));
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), doneUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, emptyGame.c_str(), doneUser.c_str(), 1, "0.3.3") ==
          PORT_BANNER_LAUNCH_NONE);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), doneUser.c_str(), 1, "0.3.3") ==
          PORT_BANNER_LAUNCH_RESUME);
    done.appliedHash = 0u;
    CHECK(PortBannerSaveState(doneUser.c_str(), done));
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), doneUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Legacy state file without declined or wanted_preset parses declined yet still auto-applies.
    const std::string legacyUser = workDir + "/user_legacy";
    mkdir(legacyUser.c_str(), 0755);
    const char *legacyIni =
        "prompted=1\n"
        "applied_preset=0\n"
        "applied_version=\n"
        "applied_hash=00000000\n";
    CHECK(WriteFileAll(legacyUser + "/banner-state.ini", legacyIni, std::strlen(legacyIni)));
    PortBannerState legacyLoaded;
    CHECK(PortBannerLoadState(legacyUser.c_str(), &legacyLoaded));
    CHECK(legacyLoaded.prompted && legacyLoaded.declined);
    CHECK(legacyLoaded.wantedPreset == PORT_BANNER_PRESET_DEFAULT);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), legacyUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), legacyUser.c_str(), 1, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Legacy state file with wanted_preset=1 and no declined key stays un-declined and resumes.
    const std::string legacyWantedUser = workDir + "/user_legacy_wanted";
    mkdir(legacyWantedUser.c_str(), 0755);
    const char *legacyWantedIni =
        "prompted=1\n"
        "wanted_preset=1\n"
        "applied_preset=0\n"
        "applied_version=\n"
        "applied_hash=00000000\n";
    CHECK(WriteFileAll(legacyWantedUser + "/banner-state.ini", legacyWantedIni, std::strlen(legacyWantedIni)));
    PortBannerState legacyWantedLoaded;
    CHECK(PortBannerLoadState(legacyWantedUser.c_str(), &legacyWantedLoaded));
    CHECK(legacyWantedLoaded.prompted && !legacyWantedLoaded.declined);
    CHECK(legacyWantedLoaded.wantedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), legacyWantedUser.c_str(), 0, "0.3.2") ==
          PORT_BANNER_LAUNCH_RESUME);

    // Cross-root sync reuses a banner already built by the other edition for the same CIA version.
    const std::string pcUser = workDir + "/user_pc_sync";
    const std::string ps2User = workDir + "/user_ps2_sync";
    mkdir(pcUser.c_str(), 0755);
    mkdir(ps2User.c_str(), 0755);
    PortBannerState pcApplied;
    std::memset(&pcApplied, 0, sizeof(pcApplied));
    pcApplied.prompted = true;
    pcApplied.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    pcApplied.appliedPreset = PORT_BANNER_PRESET_GROVE_STREET;
    std::snprintf(pcApplied.appliedVersion, sizeof(pcApplied.appliedVersion), "2.1.0-unstable");
    pcApplied.appliedHash = 0xCAFEBABEu;
    CHECK(PortBannerSaveState(pcUser.c_str(), pcApplied));

    int syncedPreset = PORT_BANNER_PRESET_DEFAULT;
    // Different CIA version does not sync and still requests a rebuild.
    CHECK(!PortBannerSyncFromOtherRoot(ps2User.c_str(), pcUser.c_str(), "2.2.0-unstable", &syncedPreset));
    CHECK(syncedPreset == PORT_BANNER_PRESET_DEFAULT);
    // Matching CIA version copies state and suppresses banner rebuild on the second edition.
    CHECK(PortBannerSyncFromOtherRoot(ps2User.c_str(), pcUser.c_str(), "2.1.0-unstable", &syncedPreset));
    CHECK(syncedPreset == PORT_BANNER_PRESET_GROVE_STREET);
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), ps2User.c_str(), 0, "2.1.0-unstable") ==
          PORT_BANNER_LAUNCH_NONE);

    // Mirror creates a missing peer user directory and persists identical applied state.
    const std::string freshPeerUser = workDir + "/user_peer_mirror";
    CHECK(PortBannerMirrorState(freshPeerUser.c_str(), pcApplied));
    CHECK(PortBannerEvaluateLaunch(true, false, readyGame.c_str(), freshPeerUser.c_str(), 0, "2.1.0-unstable") ==
          PORT_BANNER_LAUNCH_NONE);
}

void TestUpdaterDecisionLogic()
{
    CHECK(!PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_DEFAULT, true, 0x0040u, true, 0x0050u));
    CHECK(PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_DEFAULT, true, 0x0050u, true, 0x0050u));
    CHECK(PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_DEFAULT, true, 0x0060u, true, 0x0050u));
    CHECK(!PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_DEFAULT, false, 0u, true, 0x0050u));
    CHECK(PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_GROVE_STREET, true, 0x0040u, true, 0x0050u));
    CHECK(PortBannerShouldPatchUpdaterCia(PORT_BANNER_PRESET_ICONIC_RIDE, false, 0u, false, 0u));
}

void TestNeutralPlaquePayload()
{
    std::vector<uint8_t> cbmd1, smdh1, cbmd2, smdh2;
    uint32_t hash1 = 0u, hash2 = 0u;
    CHECK(PortBannerBuildPayload(NULL, PORT_BANNER_PRESET_DEFAULT,
                                 "GTA San Andreas", "GTA San Andreas for New Nintendo 3DS", "Community port",
                                 &cbmd1, &smdh1, &hash1));
    CHECK(PortBannerBuildPayload(NULL, PORT_BANNER_PRESET_DEFAULT,
                                 "GTA San Andreas", "GTA San Andreas for New Nintendo 3DS", "Community port",
                                 &cbmd2, &smdh2, &hash2));
    CHECK(cbmd1.size() > 0x88u && std::memcmp(cbmd1.data(), "CBMD", 4u) == 0);
    CHECK(smdh1.size() == PORT_BANNER_SMDH_SIZE && std::memcmp(smdh1.data(), "SMDH", 4u) == 0);
    CHECK(hash1 != 0u && hash1 == hash2 && cbmd1 == cbmd2 && smdh1 == smdh2);

    std::vector<uint8_t> cgfx;
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    CHECK(PortBannerLz11Decompress(cbmd1.data() + 0x88u, cbmd1.size() - 0x88u, cgfx, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && cgfx.size() <= PORT_BANNER_MAX_CGFX_BYTES);
    CHECK(cgfx.size() >= 4u && std::memcmp(cgfx.data(), "CGFX", 4u) == 0);
}

void TestEndToEndBuildAndSixLevelSha256Patch(const std::string &workDir)
{
    const std::string gameDir = workDir + "/game";
    mkdir(gameDir.c_str(), 0755);
    CHECK(CreateSyntheticGameRoot(gameDir));

    std::vector<uint8_t> cbmd;
    std::vector<uint8_t> smdh;
    uint32_t hash = 0u;
    CHECK(PortBannerBuildPayload(gameDir.c_str(), PORT_BANNER_PRESET_GROVE_STREET,
                                 "GTA San Andreas", "GTA San Andreas for New Nintendo 3DS", "Community port",
                                 &cbmd, &smdh, &hash));
    CHECK(cbmd.size() > 0x88u && std::memcmp(cbmd.data(), "CBMD", 4u) == 0);
    CHECK(smdh.size() == PORT_BANNER_SMDH_SIZE && std::memcmp(smdh.data(), "SMDH", 4u) == 0);
    CHECK(hash != 0u);

    // Verify CBMD holds both a valid compressed CGFX (<= 512 KiB) and CWAV audio chunk.
    const uint32_t cgfxOff = ReadU32LE(cbmd.data() + 0x08u);
    const uint32_t cwavOff = ReadU32LE(cbmd.data() + 0x84u);
    CHECK(cgfxOff == 0x88u && cwavOff > cgfxOff && cwavOff + 4u <= cbmd.size());
    CHECK(std::memcmp(cbmd.data() + cwavOff, "CWAV", 4u) == 0);
    std::vector<uint8_t> cgfx;
    PortBannerResult cgfxErr = PORT_BANNER_CGFX_OK;
    CHECK(PortBannerLz11Decompress(cbmd.data() + cgfxOff, cwavOff - cgfxOff, cgfx, &cgfxErr));
    CHECK(cgfxErr == PORT_BANNER_CGFX_OK && cgfx.size() <= PORT_BANNER_MAX_CGFX_BYTES);
    CHECK(cgfx.size() >= 4u && std::memcmp(cgfx.data(), "CGFX", 4u) == 0);

    // Build synthetic release CIA on disk and verify TMD version read without modifying it.
    const uint64_t titleId = 0x000400000F8A5A00ULL;
    const uint16_t releaseVer = 0x0020u;
    const uint16_t installedVer = 0x0025u;
    std::vector<uint8_t> origCia = BuildSyntheticCia(titleId, releaseVer);
    const std::string ciaPath = workDir + "/release.cia";
    CHECK(WriteFileAll(ciaPath, origCia.data(), origCia.size()));

    uint16_t parsedVer = 0u;
    CHECK(PortBannerReadCiaTmdVersion(ciaPath.c_str(), &parsedVer) && parsedVer == releaseVer);

    VecReadCtx readCtx = {&origCia};
    PortBannerReadStream inStream = {VecReadAt, &readCtx, origCia.size()};
    std::vector<uint8_t> patchedCia;
    PortBannerWriteStream outStream = {VecWrite, &patchedCia};

    PortBannerStatus st = PortBannerPatchCiaStream(
        &inStream, titleId, true, installedVer,
        cbmd.data(), static_cast<uint32_t>(cbmd.size()),
        smdh.data(), static_cast<uint32_t>(smdh.size()),
        &outStream, NULL, NULL);
    CHECK(st == PORT_BANNER_OK);
    CHECK(patchedCia.size() > PORT_BANNER_CIA_HEADER_SIZE);
    if (st != PORT_BANNER_OK || patchedCia.size() <= PORT_BANNER_CIA_HEADER_SIZE)
        return;

    // Original file on disk must remain byte-for-byte unmodified.
    std::vector<uint8_t> diskAfter;
    CHECK(ReadFileAll(ciaPath, &diskAfter) && diskAfter == origCia);

    // Verify all 6 levels of SHA-256 hashes + monotonic TMD/Ticket version + Meta SMDH.
    const uint32_t hdrSz = ReadU32LE(patchedCia.data() + 0x00u);
    const uint32_t certSz = ReadU32LE(patchedCia.data() + 0x08u);
    const uint32_t ticketSz = ReadU32LE(patchedCia.data() + 0x0Cu);
    const uint32_t tmdSz = ReadU32LE(patchedCia.data() + 0x10u);
    const uint32_t metaSz = ReadU32LE(patchedCia.data() + 0x14u);
    const uint64_t contentSz = ReadU64LE(patchedCia.data() + 0x18u);
    auto align64 = [](uint64_t v) { return (v + 63u) & ~static_cast<uint64_t>(63u); };
    const uint64_t ticketOff = align64(hdrSz) + align64(certSz);
    const uint64_t tmdOff = ticketOff + align64(ticketSz);
    const uint64_t contentOff = tmdOff + align64(tmdSz);
    const uint64_t metaOff = contentOff + align64(contentSz);
    CHECK(metaSz == PORT_BANNER_META_SIZE && metaOff + metaSz == patchedCia.size());

    const uint8_t *ticketBody = patchedCia.data() + ticketOff + 0x140u;
    const uint8_t *tmdBody = patchedCia.data() + tmdOff + 0x140u;
    const uint8_t *tmdInfos = tmdBody + 0xC4u;
    const uint8_t *tmdChunks = tmdInfos + 64u * 36u;
    const uint8_t *ncch = patchedCia.data() + contentOff;

    CHECK(ReadU16BE(ticketBody + 0xA6u) == installedVer + 1u);
    CHECK(ReadU16BE(tmdBody + 0x9Cu) == installedVer + 1u);
    CHECK(ReadU64BE(tmdChunks + 8u) == contentSz);

    // Level 1: ExeFS file hashes match patched banner, patched icon, and preserved .code.
    const uint32_t exefsOff = ReadU32LE(ncch + 0x1A0u) * 0x200u;
    const uint32_t romfsOff = ReadU32LE(ncch + 0x1B0u) * 0x200u;
    const uint8_t *exefs = ncch + exefsOff;
    uint8_t digest[32];
    bool sawBanner = false, sawIcon = false, sawCode = false;
    for (size_t s = 0; s < 10u; ++s) {
        const char *nm = reinterpret_cast<const char *>(exefs + s * 16u);
        uint32_t fOff = ReadU32LE(exefs + s * 16u + 8u);
        uint32_t fSz = ReadU32LE(exefs + s * 16u + 12u);
        if (fSz == 0u)
            continue;
        Sha256Bytes(exefs + 0x200u + fOff, fSz, digest);
        CHECK(std::memcmp(digest, exefs + 0x200u - (s + 1u) * 32u, 32u) == 0);
        if (std::strncmp(nm, "banner", 8) == 0) {
            sawBanner = (fSz == cbmd.size() && std::memcmp(exefs + 0x200u + fOff, cbmd.data(), cbmd.size()) == 0);
        } else if (std::strncmp(nm, "icon", 8) == 0) {
            sawIcon = (fSz == smdh.size() && std::memcmp(exefs + 0x200u + fOff, smdh.data(), smdh.size()) == 0);
        } else if (std::strncmp(nm, ".code", 8) == 0) {
            sawCode = (fSz == 0x600u);
        }
    }
    CHECK(sawBanner && sawIcon && sawCode);

    // Level 2: NCCH ExeFS Superblock SHA-256.
    Sha256Bytes(exefs, 0x200u, digest);
    CHECK(std::memcmp(digest, ncch + 0x1C0u, 32u) == 0);

    // Level 3: NCCH RomFS Superblock SHA-256 (shifted after expanded ExeFS).
    CHECK(romfsOff % 0x200u == 0u);
    CHECK(std::memcmp(ncch + romfsOff, "IVFC", 4u) == 0);
    Sha256Bytes(ncch + romfsOff, 0x200u, digest);
    CHECK(std::memcmp(digest, ncch + 0x1E0u, 32u) == 0);

    // Level 4: TMD Content Chunk 0 SHA-256.
    Sha256Bytes(ncch, static_cast<size_t>(contentSz), digest);
    CHECK(std::memcmp(digest, tmdChunks + 16u, 32u) == 0);

    // Level 5: TMD Info Record 0 SHA-256.
    Sha256Bytes(tmdChunks, 48u, digest);
    CHECK(std::memcmp(digest, tmdInfos + 4u, 32u) == 0);

    // Level 6: TMD Header Info Table SHA-256.
    Sha256Bytes(tmdInfos, 64u * 36u, digest);
    CHECK(std::memcmp(digest, tmdBody + 0xA4u, 32u) == 0);

    // Meta SMDH matches patched icon verbatim.
    CHECK(std::memcmp(patchedCia.data() + metaOff + 0x400u, smdh.data(), smdh.size()) == 0);
}

void RemoveTree(const std::string &path)
{
    std::string cmd = "rm -rf \"" + path + "\"";
    (void)std::system(cmd.c_str());
}

}  // namespace

int main()
{
    char tmpl[] = "/tmp/gtasa_banner_builder_XXXXXX";
    char *dir = mkdtemp(tmpl);
    if (!dir) {
        std::fprintf(stderr, "FAIL: mkdtemp\n");
        return 1;
    }
    const std::string workDir(dir);

    TestBannerStatePersistenceAndPromptGating(workDir);
    TestEvaluateLaunchMatrix(workDir);
    TestUpdaterDecisionLogic();
    TestNeutralPlaquePayload();
    TestEndToEndBuildAndSixLevelSha256Patch(workDir);

    RemoveTree(workDir);

    if (gFailures != 0) {
        std::fprintf(stderr, "banner_builder_3ds: %d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("PASS banner_builder_3ds\n");
    return 0;
}
