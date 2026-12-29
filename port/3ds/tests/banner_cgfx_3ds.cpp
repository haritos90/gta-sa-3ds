#include "banner_cgfx_3ds.h"

#include "rg_etc1.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int gFailures = 0;
int gChecks = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        ++gChecks;                                                                                                     \
        if (!(condition)) {                                                                                            \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                       \
            ++gFailures;                                                                                               \
        }                                                                                                              \
    } while (0)

uint16_t ReadU16(const uint8_t *buf, size_t off)
{
    return static_cast<uint16_t>(buf[off]) | static_cast<uint16_t>(static_cast<uint16_t>(buf[off + 1]) << 8);
}

int16_t ReadI16(const uint8_t *buf, size_t off)
{
    return static_cast<int16_t>(ReadU16(buf, off));
}

uint32_t ReadU32(const uint8_t *buf, size_t off)
{
    return static_cast<uint32_t>(buf[off]) | (static_cast<uint32_t>(buf[off + 1]) << 8) |
           (static_cast<uint32_t>(buf[off + 2]) << 16) | (static_cast<uint32_t>(buf[off + 3]) << 24);
}

int32_t ReadI32(const uint8_t *buf, size_t off)
{
    uint32_t u = ReadU32(buf, off);
    int32_t s = 0;
    std::memcpy(&s, &u, sizeof(s));
    return s;
}

float ReadF32(const uint8_t *buf, size_t off)
{
    uint32_t u = ReadU32(buf, off);
    float f = 0.0f;
    std::memcpy(&f, &u, sizeof(f));
    return f;
}

bool Near(float a, float b, float eps = 1e-4f)
{
    return std::fabs(a - b) <= eps;
}

bool TagEquals(const std::vector<uint8_t> &buf, size_t off, const char tag[4])
{
    return off + 4u <= buf.size() && std::memcmp(buf.data() + off, tag, 4u) == 0;
}

size_t FollowRel(const std::vector<uint8_t> &buf, size_t fieldOff)
{
    CHECK(fieldOff + 4u <= buf.size());
    if (fieldOff + 4u > buf.size()) {
        return 0u;
    }
    const int32_t rel = ReadI32(buf.data(), fieldOff);
    if (rel == 0) {
        return 0u;
    }
    const int64_t target = static_cast<int64_t>(fieldOff) + static_cast<int64_t>(rel);
    CHECK(target > 0 && static_cast<size_t>(target) < buf.size());
    return (target > 0 && static_cast<size_t>(target) < buf.size()) ? static_cast<size_t>(target) : 0u;
}

std::string ReadCStr(const std::vector<uint8_t> &buf, size_t off)
{
    if (off == 0u || off >= buf.size()) {
        return "";
    }
    size_t end = off;
    while (end < buf.size() && buf[end] != 0u) {
        ++end;
    }
    CHECK(end < buf.size());
    return std::string(reinterpret_cast<const char *>(buf.data() + off), end - off);
}

struct ParsedDictEntry {
    int32_t refBit;
    uint16_t left;
    uint16_t right;
    std::string name;
    size_t dataOff;
};

int BitOfString(const std::string &s, int32_t bitIndex)
{
    if (bitIndex < 0) {
        return 0;
    }
    size_t byteIdx = static_cast<size_t>(bitIndex >> 3);
    if (byteIdx >= s.size()) {
        return 0;
    }
    return (static_cast<uint8_t>(s[byteIdx]) >> (bitIndex & 7)) & 1;
}

uint32_t TraverseRawDict(const std::vector<ParsedDictEntry> &nodes, const std::string &key)
{
    if (nodes.size() <= 1u) {
        return 0u;
    }
    uint32_t cur = nodes[0].left;
    int32_t prevBit = 0x7FFFFFFF;
    while (cur != 0u && cur < nodes.size() && nodes[cur].refBit < prevBit) {
        prevBit = nodes[cur].refBit;
        cur = BitOfString(key, prevBit) ? nodes[cur].right : nodes[cur].left;
    }
    if (cur != 0u && cur < nodes.size() && nodes[cur].name == key) {
        return cur;
    }
    return 0u;
}

std::vector<ParsedDictEntry> ParseDict(const std::vector<uint8_t> &buf, size_t off, uint32_t expectedCount)
{
    std::vector<ParsedDictEntry> nodes;
    CHECK(TagEquals(buf, off, "DICT"));
    if (off + 12u > buf.size()) {
        return nodes;
    }
    const uint32_t size = ReadU32(buf.data(), off + 4u);
    const uint32_t count = ReadU32(buf.data(), off + 8u);
    CHECK(count == expectedCount);
    CHECK(size == 12u + (count + 1u) * 16u);
    CHECK(off + size <= buf.size());
    if (off + size > buf.size()) {
        return nodes;
    }

    nodes.resize(count + 1u);
    for (uint32_t i = 0; i <= count; ++i) {
        const size_t eoff = off + 12u + i * 16u;
        nodes[i].refBit = ReadI32(buf.data(), eoff);
        nodes[i].left = ReadU16(buf.data(), eoff + 4u);
        nodes[i].right = ReadU16(buf.data(), eoff + 6u);
        if (i == 0u) {
            CHECK(nodes[i].refBit == -1);
            CHECK(ReadU32(buf.data(), eoff + 8u) == 0u);
            CHECK(ReadU32(buf.data(), eoff + 12u) == 0u);
            nodes[i].dataOff = 0u;
        } else {
            const size_t nameOff = FollowRel(buf, eoff + 8u);
            nodes[i].name = ReadCStr(buf, nameOff);
            nodes[i].dataOff = FollowRel(buf, eoff + 12u);
            CHECK(!nodes[i].name.empty());
            CHECK(nodes[i].dataOff > 0u);
        }
    }

    for (uint32_t i = 1u; i <= count; ++i) {
        CHECK(TraverseRawDict(nodes, nodes[i].name) == i);
    }
    CHECK(TraverseRawDict(nodes, "__missing_dict_key__") == 0u);
    return nodes;
}

uint8_t MortonIndex(uint32_t x, uint32_t y)
{
    return static_cast<uint8_t>((x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) | ((x & 4u) << 2) |
                                ((y & 4u) << 3));
}

uint16_t ReadMortonU16(const uint8_t *buf, uint16_t width, uint16_t x, uint16_t y)
{
    const uint32_t tx = x / 8u;
    const uint32_t ty = y / 8u;
    const uint32_t tilesX = width / 8u;
    const size_t off = (static_cast<size_t>(ty * tilesX + tx) * 64u + MortonIndex(x % 8u, y % 8u)) * 2u;
    return ReadU16(buf, off);
}

void CopyName(char dst[PORT_BANNER_NAME_CAPACITY], const char *src)
{
    std::memset(dst, 0, PORT_BANNER_NAME_CAPACITY);
    const size_t len = std::strlen(src);
    std::memcpy(dst, src, len < PORT_BANNER_NAME_CAPACITY ? len : PORT_BANNER_NAME_CAPACITY - 1u);
}

void TestLz11RoundTrip()
{
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    std::vector<uint8_t> comp;
    std::vector<uint8_t> raw;

    // Empty input uses the extended 8-byte LZ11 header and round-trips to empty.
    CHECK(PortBannerLz11Compress(nullptr, 0u, comp, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(comp.size() == 8u && comp[0] == 0x11u);
    CHECK(PortBannerLz11Decompress(comp.data(), comp.size(), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && raw.empty());

    // Long run of >4096 zeros exercises 4-byte LZ11 extended match tokens.
    std::vector<uint8_t> zeros(16384u, 0u);
    CHECK(PortBannerLz11Compress(zeros.data(), zeros.size(), comp, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(comp.size() < 64u);
    CHECK(PortBannerLz11Decompress(comp.data(), comp.size(), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && raw == zeros);

    // Repeating patterned data across >4096 bytes.
    std::vector<uint8_t> patterned;
    const char *phrase = "GTASA_3DS_DIORAMA_BANNER_BLOCK_";
    const size_t phraseLen = std::strlen(phrase);
    for (int i = 0; i < 320; ++i) {
        patterned.insert(patterned.end(), phrase, phrase + phraseLen);
    }
    CHECK(PortBannerLz11Compress(patterned.data(), patterned.size(), comp, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(comp.size() < patterned.size() / 10u);
    CHECK(PortBannerLz11Decompress(comp.data(), comp.size(), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && raw == patterned);

    // Pseudo-random incompressible bytes.
    std::vector<uint8_t> randomBytes(4096u);
    uint32_t rng = 0x12345678u;
    for (size_t i = 0; i < randomBytes.size(); ++i) {
        rng = rng * 1664525u + 1013904223u;
        randomBytes[i] = static_cast<uint8_t>(rng >> 24);
    }
    CHECK(PortBannerLz11Compress(randomBytes.data(), randomBytes.size(), comp, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(PortBannerLz11Decompress(comp.data(), comp.size(), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && raw == randomBytes);

    // Mixed payload combining short runs, random bytes, and a >5000-byte run.
    std::vector<uint8_t> mixed;
    mixed.insert(mixed.end(), patterned.begin(), patterned.begin() + 1024);
    mixed.insert(mixed.end(), randomBytes.begin(), randomBytes.end());
    mixed.insert(mixed.end(), 5200u, 0xA5u);
    mixed.push_back(0x7Fu);
    CHECK(PortBannerLz11Compress(mixed.data(), mixed.size(), comp, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(comp.size() < mixed.size());
    CHECK(PortBannerLz11Decompress(comp.data(), comp.size(), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && raw == mixed);

    // Corrupt and truncated streams must be rejected cleanly.
    const uint8_t badMagic[8] = {0x10, 0x04, 0x00, 0x00, 0, 0, 0, 0};
    CHECK(!PortBannerLz11Decompress(badMagic, sizeof(badMagic), raw, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);

    CHECK(!PortBannerLz11Decompress(comp.data(), 6u, raw, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
}

void TestPatriciaTrieSizes()
{
    const char *keys1[] = {"COMMON"};
    const char *keys2[] = {"COMMON1", "COMMON2"};
    const char *keys8[] = {
        "car", "car_body", "car_glass", "car_wheel", "palm", "palm_leaf", "road", "road_edge",
    };
    const char *keys24[] = {
        "mt_00_asphalt", "mt_01_curb",     "mt_02_grass",     "mt_03_trunk",     "mt_04_fronds",    "mt_05_house_wall",
        "mt_06_roof",    "mt_07_porch",    "mt_08_window",    "mt_09_car_body",  "mt_10_car_trim",  "mt_11_car_glass",
        "mt_12_tire",    "mt_13_rim",      "mt_14_plate",     "mt_15_headlight", "mt_16_taillight", "mt_17_cj_skin",
        "mt_18_cj_tank", "mt_19_cj_jeans", "mt_20_cj_shoes",  "mt_21_sign",      "mt_22_fence",     "mt_23_sky_card",
    };

    auto verifySet = [](const char *const *keys, uint32_t count) {
        std::vector<PortBannerPatriciaNode> nodes;
        PortBannerResult err = PORT_BANNER_CGFX_OK;
        CHECK(PortBannerBuildPatriciaTrie(keys, count, nodes, &err));
        CHECK(err == PORT_BANNER_CGFX_OK);
        CHECK(nodes.size() == count + 1u);
        for (uint32_t i = 0; i < count; ++i) {
            CHECK(PortBannerLookupPatriciaTrie(nodes.data(), static_cast<uint32_t>(nodes.size()), keys, count,
                                               keys[i]) == i + 1u);
        }
        CHECK(PortBannerLookupPatriciaTrie(nodes.data(), static_cast<uint32_t>(nodes.size()), keys, count,
                                           "nonexistent") == 0u);
        CHECK(PortBannerLookupPatriciaTrie(nodes.data(), static_cast<uint32_t>(nodes.size()), keys, count, "") == 0u);
    };

    verifySet(keys1, 1u);
    verifySet(keys2, 2u);
    verifySet(keys8, 8u);
    verifySet(keys24, 24u);

    // Reverse insertion order on 24 keys verifies descending-bit re-insertion paths.
    const char *keys24Rev[24];
    for (uint32_t i = 0; i < 24u; ++i) {
        keys24Rev[i] = keys24[23u - i];
    }
    verifySet(keys24Rev, 24u);

    // Duplicate and empty keys must be rejected.
    const char *dupKeys[] = {"alpha", "beta", "alpha"};
    std::vector<PortBannerPatriciaNode> nodes;
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    CHECK(!PortBannerBuildPatriciaTrie(dupKeys, 3u, nodes, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_DUPLICATE_NAME);

    const char *emptyKey[] = {""};
    CHECK(!PortBannerBuildPatriciaTrie(emptyKey, 1u, nodes, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_INVALID_ARG);
}

void BuildGridMesh(uint32_t gridX, uint32_t gridY, float xOff, float yOff, float zVal, uint8_t cr, uint8_t cg,
                   uint8_t cb, uint8_t ca, std::vector<PortBannerVertex> &verts, std::vector<uint16_t> &indices)
{
    verts.clear();
    indices.clear();
    for (uint32_t iy = 0; iy <= gridY; ++iy) {
        for (uint32_t ix = 0; ix <= gridX; ++ix) {
            PortBannerVertex v = {};
            v.x = xOff + static_cast<float>(ix) * 0.25f;
            v.y = yOff + static_cast<float>(iy) * 0.25f;
            v.z = zVal + ((ix + iy) & 1u ? 0.1f : 0.0f);
            v.r = cr;
            v.g = cg;
            v.b = cb;
            v.a = ca;
            v.u = static_cast<float>(ix) / static_cast<float>(gridX);
            v.v = static_cast<float>(iy) / static_cast<float>(gridY);
            verts.push_back(v);
        }
    }
    const uint32_t stride = gridX + 1u;
    for (uint32_t iy = 0; iy < gridY; ++iy) {
        for (uint32_t ix = 0; ix < gridX; ++ix) {
            const uint16_t i0 = static_cast<uint16_t>(iy * stride + ix);
            const uint16_t i1 = static_cast<uint16_t>(i0 + 1u);
            const uint16_t i2 = static_cast<uint16_t>(i0 + stride);
            const uint16_t i3 = static_cast<uint16_t>(i2 + 1u);
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i3);
            indices.push_back(i0);
            indices.push_back(i3);
            indices.push_back(i2);
        }
    }
}

void TestMultiMeshCgfxAndLimits()
{
    // Create 3 textures in RGB565 (64x64), RGBA4 (32x32), and RGBA5551 (32x32).
    std::vector<uint8_t> texRgb565(64u * 64u * 4u);
    for (uint32_t y = 0; y < 64u; ++y) {
        for (uint32_t x = 0; x < 64u; ++x) {
            const size_t off = (y * 64u + x) * 4u;
            texRgb565[off + 0] = static_cast<uint8_t>((x * 4u) & 255u);
            texRgb565[off + 1] = static_cast<uint8_t>((y * 4u) & 255u);
            texRgb565[off + 2] = 0xC8u;
            texRgb565[off + 3] = 255u;
        }
    }
    std::vector<uint8_t> texRgba4(32u * 32u * 4u);
    for (uint32_t y = 0; y < 32u; ++y) {
        for (uint32_t x = 0; x < 32u; ++x) {
            const size_t off = (y * 32u + x) * 4u;
            texRgba4[off + 0] = 0xF0u;
            texRgba4[off + 1] = 0x80u;
            texRgba4[off + 2] = 0x40u;
            texRgba4[off + 3] = static_cast<uint8_t>(((x + y) & 1u) ? 0xA0u : 0x50u);
        }
    }
    std::vector<uint8_t> texRgba5551(32u * 32u * 4u);
    for (uint32_t y = 0; y < 32u; ++y) {
        for (uint32_t x = 0; x < 32u; ++x) {
            const size_t off = (y * 32u + x) * 4u;
            texRgba5551[off + 0] = 0x20u;
            texRgba5551[off + 1] = 0xD8u;
            texRgba5551[off + 2] = 0x60u;
            texRgba5551[off + 3] = (x < 16u) ? 255u : 0u;
        }
    }

    PortBannerTexture textures[3] = {};
    CopyName(textures[0].name, "tex_car");
    textures[0].width = 64u;
    textures[0].height = 64u;
    textures[0].format = PORT_BANNER_TEX_RGB565;
    textures[0].rgba = texRgb565.data();

    CopyName(textures[1].name, "tex_glass");
    textures[1].width = 32u;
    textures[1].height = 32u;
    textures[1].format = PORT_BANNER_TEX_RGBA4;
    textures[1].rgba = texRgba4.data();

    CopyName(textures[2].name, "tex_palm");
    textures[2].width = 32u;
    textures[2].height = 32u;
    textures[2].format = PORT_BANNER_TEX_RGBA5551;
    textures[2].rgba = texRgba5551.data();

    PortBannerMaterial materials[4] = {};
    CopyName(materials[0].name, "mat_car_paint");
    materials[0].textureIndex = 0u;
    materials[0].translucent = false;
    materials[0].doubleSided = false;
    materials[0].clampUv = true;

    CopyName(materials[1].name, "mat_road_tile");
    materials[1].textureIndex = 0u;
    materials[1].translucent = false;
    materials[1].doubleSided = false;
    materials[1].clampUv = false;

    CopyName(materials[2].name, "mat_glass_alpha");
    materials[2].textureIndex = 1u;
    materials[2].translucent = true;
    materials[2].doubleSided = true;
    materials[2].clampUv = true;

    CopyName(materials[3].name, "mat_palm_leaf");
    materials[3].textureIndex = 2u;
    materials[3].translucent = false;
    materials[3].doubleSided = true;
    materials[3].clampUv = false;

    // Five meshes totaling >1,100 vertices; mesh 0 alone has 33*33 = 1,089 vertices (>255, u16 indices).
    std::vector<PortBannerVertex> meshVerts[5];
    std::vector<uint16_t> meshIndices[5];
    BuildGridMesh(32u, 32u, -4.0f, -4.0f, 0.0f, 220u, 60u, 50u, 255u, meshVerts[0], meshIndices[0]);
    BuildGridMesh(4u, 4u, -6.0f, -6.0f, -1.0f, 180u, 180u, 180u, 255u, meshVerts[1], meshIndices[1]);
    BuildGridMesh(3u, 3u, -1.0f, 0.5f, 1.5f, 200u, 230u, 255u, 140u, meshVerts[2], meshIndices[2]);
    BuildGridMesh(3u, 2u, 4.0f, -2.0f, 2.0f, 90u, 190u, 80u, 255u, meshVerts[3], meshIndices[3]);
    BuildGridMesh(2u, 2u, 2.0f, 3.0f, -0.5f, 255u, 240u, 200u, 255u, meshVerts[4], meshIndices[4]);
    CHECK(meshVerts[0].size() == 1089u);

    const char *meshNames[5] = {"car_chassis", "grove_road", "windshield", "palm_crown", "chrome_trim"};
    const uint16_t meshMats[5] = {0u, 1u, 2u, 3u, 0u};
    PortBannerMesh meshes[5] = {};
    for (uint32_t i = 0; i < 5u; ++i) {
        CopyName(meshes[i].name, meshNames[i]);
        meshes[i].materialIndex = meshMats[i];
        meshes[i].vertices = meshVerts[i].data();
        meshes[i].vertexCount = static_cast<uint32_t>(meshVerts[i].size());
        meshes[i].indices = meshIndices[i].data();
        meshes[i].indexCount = static_cast<uint32_t>(meshIndices[i].size());
    }

    PortBannerScene scene = {};
    scene.textures = textures;
    scene.textureCount = 3u;
    scene.materials = materials;
    scene.materialCount = 4u;
    scene.meshes = meshes;
    scene.meshCount = 5u;

    float sceneCenter[3] = {};
    float sceneSize[3] = {};
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    CHECK(PortBannerComputeSceneBounds(scene, sceneCenter, sceneSize, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(Near(sceneCenter[0], -0.625f));
    CHECK(Near(sceneSize[0], 10.75f));

    std::vector<uint8_t> cgfx;
    CHECK(PortBannerBuildCgfx(scene, cgfx, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(cgfx.size() <= PORT_BANNER_MAX_CGFX_BYTES);

    // Verify CGFX, DATA, and IMAG headers plus strict 128-byte IMAG payload alignment.
    CHECK(TagEquals(cgfx, 0x00u, "CGFX"));
    CHECK(ReadU16(cgfx.data(), 0x04u) == 0xFEFFu);
    CHECK(ReadU16(cgfx.data(), 0x06u) == 0x0014u);
    CHECK(ReadU32(cgfx.data(), 0x08u) == 0x05000000u);
    CHECK(ReadU32(cgfx.data(), 0x0Cu) == cgfx.size());
    CHECK(ReadU32(cgfx.data(), 0x10u) == 2u);

    CHECK(TagEquals(cgfx, 0x14u, "DATA"));
    const uint32_t dataSize = ReadU32(cgfx.data(), 0x18u);
    const size_t imagOff = 0x14u + dataSize;
    CHECK(TagEquals(cgfx, imagOff, "IMAG"));
    const uint32_t imagSize = ReadU32(cgfx.data(), imagOff + 4u);
    CHECK(imagOff + imagSize == cgfx.size());
    CHECK(((imagOff + 8u) % 128u) == 0u);

    // Verify Models DICT and CMDL.
    CHECK(ReadU32(cgfx.data(), 0x1Cu) == 1u);
    const std::vector<ParsedDictEntry> modelDict = ParseDict(cgfx, FollowRel(cgfx, 0x20u), 1u);
    CHECK(modelDict.size() == 2u && modelDict[1].name == "COMMON");
    const size_t cmdlOff = modelDict[1].dataOff;
    CHECK(TagEquals(cgfx, cmdlOff + 4u, "CMDL"));
    CHECK(ReadU32(cgfx.data(), cmdlOff) == 0x40000092u);
    CHECK(ReadU32(cgfx.data(), cmdlOff + 0xB4u) == 5u);
    CHECK(ReadU32(cgfx.data(), cmdlOff + 0xBCu) == 4u);
    CHECK(ReadU32(cgfx.data(), cmdlOff + 0xC4u) == 5u);

    // Verify Textures DICT, TXOB fields, 128-byte IMAG alignment, and swizzled pixel encoding.
    CHECK(ReadU32(cgfx.data(), 0x24u) == 3u);
    const std::vector<ParsedDictEntry> texDict = ParseDict(cgfx, FollowRel(cgfx, 0x28u), 3u);
    const uint32_t expectedHwFmt[3] = {3u, 4u, 2u};
    const uint32_t expectedGlFmt[3] = {0x6754u, 0x6752u, 0x6752u};
    const uint32_t expectedGlType[3] = {0x8363u, 0x8033u, 0x8034u};
    for (uint32_t i = 0; i < 3u; ++i) {
        CHECK(texDict[i + 1u].name == textures[i].name);
        const size_t toff = texDict[i + 1u].dataOff;
        CHECK(ReadU32(cgfx.data(), toff) == 0x20000011u);
        CHECK(TagEquals(cgfx, toff + 4u, "TXOB"));
        CHECK(ReadU32(cgfx.data(), toff + 0x18u) == textures[i].height);
        CHECK(ReadU32(cgfx.data(), toff + 0x1Cu) == textures[i].width);
        CHECK(ReadU32(cgfx.data(), toff + 0x20u) == expectedGlFmt[i]);
        CHECK(ReadU32(cgfx.data(), toff + 0x24u) == expectedGlType[i]);
        CHECK(ReadU32(cgfx.data(), toff + 0x34u) == expectedHwFmt[i]);
        CHECK(ReadU32(cgfx.data(), toff + 0x3Cu) == textures[i].height);
        CHECK(ReadU32(cgfx.data(), toff + 0x40u) == textures[i].width);
        CHECK(ReadU32(cgfx.data(), toff + 0x50u) == 16u);
        const size_t imgDataOff = FollowRel(cgfx, toff + 0x48u);
        CHECK(imgDataOff >= imagOff + 8u);
        CHECK((imgDataOff % 128u) == 0u);

        // Check a non-zero coordinate texel after 8x8 Morton swizzle.
        const uint16_t sampleX = 9u;
        const uint16_t sampleY = 5u;
        const uint16_t gotTexel = ReadMortonU16(cgfx.data() + imgDataOff, textures[i].width, sampleX, sampleY);
        const size_t srcOff = (static_cast<size_t>(sampleY) * textures[i].width + sampleX) * 4u;
        const uint8_t r = textures[i].rgba[srcOff + 0];
        const uint8_t g = textures[i].rgba[srcOff + 1];
        const uint8_t b = textures[i].rgba[srcOff + 2];
        const uint8_t a = textures[i].rgba[srcOff + 3];
        uint16_t expTexel = 0u;
        if (i == 0u) {
            expTexel = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        } else if (i == 1u) {
            expTexel = static_cast<uint16_t>(((r & 0xF0u) << 8) | ((g & 0xF0u) << 4) | (b & 0xF0u) | (a >> 4));
        } else {
            expTexel = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (a >= 128u));
        }
        CHECK(gotTexel == expTexel);
    }

    // Verify Materials DICT, MTOB register state, unique CRC32 hashes, and zeroed +0x340 slot.
    const std::vector<ParsedDictEntry> matDict = ParseDict(cgfx, FollowRel(cgfx, cmdlOff + 0xC0u), 4u);
    uint32_t shadingHashes[4] = {};
    for (uint32_t i = 0; i < 4u; ++i) {
        CHECK(matDict[i + 1u].name == materials[i].name);
        const size_t moff = matDict[i + 1u].dataOff;
        CHECK(ReadU32(cgfx.data(), moff) == 0x08000000u);
        CHECK(TagEquals(cgfx, moff + 4u, "MTOB"));
        CHECK(ReadU32(cgfx.data(), moff + 0x20u) == (materials[i].translucent ? 1u : 0u));
        // Rasterization cull mode + PICA reg 0x0040.
        CHECK(ReadU32(cgfx.data(), moff + 0x108u) == (materials[i].doubleSided ? 3u : 1u));
        CHECK(ReadU32(cgfx.data(), moff + 0x110u) == (materials[i].doubleSided ? 0u : 2u));
        CHECK(ReadU32(cgfx.data(), moff + 0x114u) == 0x00010040u);
        // Depth write ON for opaque, OFF for translucent.
        CHECK(ReadU32(cgfx.data(), moff + 0x118u) == (materials[i].translucent ? 1u : 3u));
        // Blend mode + factors.
        CHECK(ReadU32(cgfx.data(), moff + 0x12Cu) == (materials[i].translucent ? 1u : 0u));
        CHECK(ReadU32(cgfx.data(), moff + 0x148u) == (materials[i].translucent ? 0x76760000u : 0x01010000u));
        // Unique state hashes and zeroed runtime slots.
        shadingHashes[i] = ReadU32(cgfx.data(), moff + 0x2A0u);
        CHECK(shadingHashes[i] != 0u);
        CHECK(ReadU32(cgfx.data(), moff + 0x2B0u) == 0u);
        CHECK(ReadU32(cgfx.data(), moff + 0x2C0u) == 0u);
        CHECK(ReadU32(cgfx.data(), moff + 0x2D4u) == 0u);
        // Verify every internal MTOB self-relative pointer resolves to exact CTR SDK offsets.
        CHECK(FollowRel(cgfx, moff + 0x274u) == moff + 0x2D8u);
        CHECK(FollowRel(cgfx, moff + 0x284u) == moff + 0x364u);
        CHECK(FollowRel(cgfx, moff + 0x288u) == moff + 0x384u);
        CHECK(FollowRel(cgfx, moff + 0x2E0u) == moff + 0x324u);
        CHECK(FollowRel(cgfx, moff + 0x2E4u) == moff + 0x344u);
        CHECK(FollowRel(cgfx, moff + 0x348u) == moff + 0x2D8u);
        // ClampToEdge (0x0006) vs Repeat (0x2206) in TexInfo GPUREG_TEXUNIT0_PARAM.
        CHECK(ReadU32(cgfx.data(), moff + 0x2FCu) == (materials[i].clampUv ? 0x00000006u : 0x00002206u));
        // ReferenceTexture TXOB magic, bound texture name, and zeroed runtime linker slot at +0x340.
        CHECK(TagEquals(cgfx, moff + 0x328u, "TXOB"));
        CHECK(ReadCStr(cgfx, FollowRel(cgfx, moff + 0x330u)) == textures[materials[i].textureIndex].name);
        CHECK(ReadCStr(cgfx, FollowRel(cgfx, moff + 0x33Cu)) == textures[materials[i].textureIndex].name);
        CHECK(ReadU32(cgfx.data(), moff + 0x340u) == 0u);
        // LinkedShader SHDR + TexEnv0 PrimaryColor * Texture0.
        CHECK(TagEquals(cgfx, moff + 0x368u, "SHDR"));
        CHECK(ReadCStr(cgfx, FollowRel(cgfx, moff + 0x370u)) == "DefaultShader");
        CHECK(ReadU32(cgfx.data(), moff + 0x3B4u) == 0x0E300E30u);
        CHECK(ReadU32(cgfx.data(), moff + 0x3C0u) == 0x00010001u);
    }
    for (uint32_t i = 0; i < 4u; ++i) {
        for (uint32_t j = i + 1u; j < 4u; ++j) {
            CHECK(shadingHashes[i] != shadingHashes[j]);
        }
    }

    // Verify all 5 SOBJMeshes and SOBJShapes including u16 indices > 255 and 24-byte vertex streams.
    const size_t meshListOff = FollowRel(cgfx, cmdlOff + 0xB8u);
    const size_t shapeListOff = FollowRel(cgfx, cmdlOff + 0xC8u);
    for (uint32_t i = 0; i < 5u; ++i) {
        const size_t meshOff = FollowRel(cgfx, meshListOff + i * 4u);
        CHECK(ReadU32(cgfx.data(), meshOff) == 0x01000000u);
        CHECK(TagEquals(cgfx, meshOff + 4u, "SOBJ"));
        CHECK(ReadCStr(cgfx, FollowRel(cgfx, meshOff + 0x0Cu)) == meshNames[i]);
        CHECK(ReadU32(cgfx.data(), meshOff + 0x18u) == i);
        CHECK(ReadU32(cgfx.data(), meshOff + 0x1Cu) == meshMats[i]);
        CHECK(FollowRel(cgfx, meshOff + 0x20u) == cmdlOff);
        CHECK(cgfx[meshOff + 0x24u] == 1u);
        CHECK(cgfx[meshOff + 0x25u] == (materials[meshMats[i]].translucent ? 1u : 0u));

        const size_t shapeOff = FollowRel(cgfx, shapeListOff + i * 4u);
        CHECK(ReadU32(cgfx.data(), shapeOff) == 0x10000001u);
        CHECK(TagEquals(cgfx, shapeOff + 4u, "SOBJ"));
        CHECK(ReadCStr(cgfx, FollowRel(cgfx, shapeOff + 0x0Cu)) == meshNames[i]);

        // Verify per-shape OrientedBoundingBox matches mesh vertex extents.
        const size_t obbOff = FollowRel(cgfx, shapeOff + 0x1Cu);
        CHECK(obbOff == shapeOff + 0x4Cu);
        float minX = meshVerts[i][0].x, maxX = meshVerts[i][0].x;
        float minY = meshVerts[i][0].y, maxY = meshVerts[i][0].y;
        float minZ = meshVerts[i][0].z, maxZ = meshVerts[i][0].z;
        for (size_t v = 1u; v < meshVerts[i].size(); ++v) {
            minX = (meshVerts[i][v].x < minX) ? meshVerts[i][v].x : minX;
            maxX = (meshVerts[i][v].x > maxX) ? meshVerts[i][v].x : maxX;
            minY = (meshVerts[i][v].y < minY) ? meshVerts[i][v].y : minY;
            maxY = (meshVerts[i][v].y > maxY) ? meshVerts[i][v].y : maxY;
            minZ = (meshVerts[i][v].z < minZ) ? meshVerts[i][v].z : minZ;
            maxZ = (meshVerts[i][v].z > maxZ) ? meshVerts[i][v].z : maxZ;
        }
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 4u), 0.5f * (minX + maxX)));
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 8u), 0.5f * (minY + maxY)));
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 12u), 0.5f * (minZ + maxZ)));
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 52u), maxX - minX));
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 56u), maxY - minY));
        CHECK(Near(ReadF32(cgfx.data(), obbOff + 60u), maxZ - minZ));

        // Verify IndexStream uses GL_UNSIGNED_SHORT (0x1403) and matches mesh indices in IMAG.
        const size_t istOff = shapeOff + 0xC0u;
        CHECK(ReadU32(cgfx.data(), istOff) == 0x1403u);
        CHECK(ReadU32(cgfx.data(), istOff + 8u) == meshIndices[i].size() * 2u);
        const size_t idxBlobOff = FollowRel(cgfx, istOff + 12u);
        CHECK(idxBlobOff >= imagOff + 8u && (idxBlobOff % 16u) == 0u);
        const uint16_t lastIdx = ReadU16(cgfx.data(), idxBlobOff + (meshIndices[i].size() - 1u) * 2u);
        CHECK(lastIdx == meshIndices[i].back());
        if (i == 0u) {
            CHECK(lastIdx > 1000u);
        }

        // Verify InterleavedVertexStream compact 14-byte GL_SHORT stride and 3 attribute streams.
        const size_t interOff = shapeOff + 0xECu;
        CHECK(ReadU32(cgfx.data(), interOff + 0x14u) == meshVerts[i].size() * 14u);
        const size_t vtxBlobOff = FollowRel(cgfx, interOff + 0x18u);
        CHECK(vtxBlobOff >= imagOff + 8u && (vtxBlobOff % 16u) == 0u);
        CHECK(ReadU32(cgfx.data(), interOff + 0x24u) == 14u);
        CHECK(ReadU32(cgfx.data(), interOff + 0x28u) == 3u);
        const size_t slistOff = FollowRel(cgfx, interOff + 0x2Cu);
        const size_t sposOff = FollowRel(cgfx, slistOff + 0u);
        const size_t suvOff = FollowRel(cgfx, slistOff + 4u);
        const size_t scolOff = FollowRel(cgfx, slistOff + 8u);

        CHECK(ReadU32(cgfx.data(), sposOff + 4u) == 0u);
        CHECK(ReadU32(cgfx.data(), sposOff + 0x24u) == 0x1402u);
        CHECK(ReadU32(cgfx.data(), sposOff + 0x28u) == 3u);
        const float posScale = ReadF32(cgfx.data(), sposOff + 0x2Cu);
        CHECK(Near(posScale, 1.0f / 1024.0f, 1e-6f));
        CHECK(ReadU32(cgfx.data(), sposOff + 0x30u) == 0u);

        CHECK(ReadU32(cgfx.data(), suvOff + 4u) == 4u);
        CHECK(ReadU32(cgfx.data(), suvOff + 0x24u) == 0x1402u);
        CHECK(ReadU32(cgfx.data(), suvOff + 0x28u) == 2u);
        const float uvScale = ReadF32(cgfx.data(), suvOff + 0x2Cu);
        CHECK(Near(uvScale, 1.0f / 2048.0f, 1e-6f));
        CHECK(ReadU32(cgfx.data(), suvOff + 0x30u) == 6u);

        CHECK(ReadU32(cgfx.data(), scolOff + 4u) == 3u);
        CHECK(ReadU32(cgfx.data(), scolOff + 0x24u) == 0x1401u);
        CHECK(ReadU32(cgfx.data(), scolOff + 0x28u) == 4u);
        CHECK(Near(ReadF32(cgfx.data(), scolOff + 0x2Cu), 1.0f / 255.0f, 1e-6f));
        CHECK(ReadU32(cgfx.data(), scolOff + 0x30u) == 10u);

        const size_t lastVertOff = vtxBlobOff + (meshVerts[i].size() - 1u) * 14u;
        const PortBannerVertex &lastVert = meshVerts[i].back();
        CHECK(Near(static_cast<float>(ReadI16(cgfx.data(), lastVertOff + 0u)) * posScale, lastVert.x, 0.002f));
        CHECK(Near(static_cast<float>(ReadI16(cgfx.data(), lastVertOff + 2u)) * posScale, lastVert.y, 0.002f));
        CHECK(Near(static_cast<float>(ReadI16(cgfx.data(), lastVertOff + 4u)) * posScale, lastVert.z, 0.002f));
        CHECK(Near(static_cast<float>(ReadI16(cgfx.data(), lastVertOff + 6u)) * uvScale, lastVert.u, 0.002f));
        CHECK(Near(static_cast<float>(ReadI16(cgfx.data(), lastVertOff + 8u)) * uvScale, lastVert.v, 0.002f));
        CHECK(cgfx[lastVertOff + 10u] == lastVert.r && cgfx[lastVertOff + 11u] == lastVert.g &&
              cgfx[lastVertOff + 12u] == lastVert.b && cgfx[lastVertOff + 13u] == lastVert.a);
    }

    // Verify SOBJSkeleton root bone disables billboarding.
    const size_t skelOff = FollowRel(cgfx, cmdlOff + 0xE0u);
    CHECK(ReadU32(cgfx.data(), skelOff) == 0x02000000u);
    CHECK(TagEquals(cgfx, skelOff + 4u, "SOBJ"));
    const std::vector<ParsedDictEntry> boneDict = ParseDict(cgfx, FollowRel(cgfx, skelOff + 0x1Cu), 1u);
    CHECK(boneDict.size() == 2u && boneDict[1].name == "banner");
    const size_t boneOff = boneDict[1].dataOff;
    CHECK(ReadU32(cgfx.data(), boneOff + 4u) == 0x0000019Fu);
    CHECK(ReadU32(cgfx.data(), boneOff + 0xD4u) == 0u);

    // Verify RGB8 texture swizzle (B, G, R byte order) and TXOB bpp=24.
    std::vector<uint8_t> texRgb8(16u * 16u * 4u, 255u);
    texRgb8[(3u * 16u + 5u) * 4u + 0] = 0x12u;
    texRgb8[(3u * 16u + 5u) * 4u + 1] = 0x34u;
    texRgb8[(3u * 16u + 5u) * 4u + 2] = 0x56u;
    PortBannerTexture rgb8Tex = {};
    CopyName(rgb8Tex.name, "tex_rgb8");
    rgb8Tex.width = 16u;
    rgb8Tex.height = 16u;
    rgb8Tex.format = PORT_BANNER_TEX_RGB8;
    rgb8Tex.rgba = texRgb8.data();
    PortBannerMaterial rgb8Mat = {};
    CopyName(rgb8Mat.name, "mat_rgb8");
    rgb8Mat.textureIndex = 0u;
    PortBannerMesh rgb8Mesh = meshes[4];
    rgb8Mesh.materialIndex = 0u;
    PortBannerScene rgb8Scene = {};
    rgb8Scene.textures = &rgb8Tex;
    rgb8Scene.textureCount = 1u;
    rgb8Scene.materials = &rgb8Mat;
    rgb8Scene.materialCount = 1u;
    rgb8Scene.meshes = &rgb8Mesh;
    rgb8Scene.meshCount = 1u;
    std::vector<uint8_t> rgb8Cgfx;
    CHECK(PortBannerBuildCgfx(rgb8Scene, rgb8Cgfx, &err));
    const std::vector<ParsedDictEntry> rgb8TexDict = ParseDict(rgb8Cgfx, FollowRel(rgb8Cgfx, 0x28u), 1u);
    const size_t rgb8Toff = rgb8TexDict[1].dataOff;
    CHECK(ReadU32(rgb8Cgfx.data(), rgb8Toff + 0x34u) == 1u);
    CHECK(ReadU32(rgb8Cgfx.data(), rgb8Toff + 0x50u) == 24u);
    const size_t rgb8Data = FollowRel(rgb8Cgfx, rgb8Toff + 0x48u);
    CHECK((rgb8Data % 128u) == 0u);
    const size_t rgb8Off = rgb8Data + static_cast<size_t>(MortonIndex(5u, 3u)) * 3u;
    CHECK(rgb8Cgfx[rgb8Off + 0] == 0x56u && rgb8Cgfx[rgb8Off + 1] == 0x34u && rgb8Cgfx[rgb8Off + 2] == 0x12u);

    // Reject oversized >512 KiB scene cleanly (two 256x256 RGB8 textures = 384 KiB -> three = 576 KiB).
    std::vector<uint8_t> bigRgba(256u * 256u * 4u, 255u);
    PortBannerTexture bigTextures[3] = {};
    for (uint32_t i = 0; i < 3u; ++i) {
        char nameBuf[24];
        std::snprintf(nameBuf, sizeof(nameBuf), "big_tex_%u", static_cast<unsigned int>(i));
        CopyName(bigTextures[i].name, nameBuf);
        bigTextures[i].width = 256u;
        bigTextures[i].height = 256u;
        bigTextures[i].format = PORT_BANNER_TEX_RGB8;
        bigTextures[i].rgba = bigRgba.data();
    }
    PortBannerScene bigScene = rgb8Scene;
    bigScene.textures = bigTextures;
    bigScene.textureCount = 3u;
    std::vector<uint8_t> rejected;
    CHECK(!PortBannerBuildCgfx(bigScene, rejected, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_TOO_LARGE);
    CHECK(rejected.empty());

    // Also test borderline >512 KiB rejection triggered by DATA+IMAG overhead during Finalize().
    std::vector<uint8_t> borderRgba(256u * 256u * 4u, 255u);
    PortBannerTexture borderTex[4] = {};
    for (uint32_t i = 0; i < 4u; ++i) {
        char nameBuf[24];
        std::snprintf(nameBuf, sizeof(nameBuf), "border_%u", static_cast<unsigned int>(i));
        CopyName(borderTex[i].name, nameBuf);
        borderTex[i].width = 256u;
        borderTex[i].height = 256u;
        borderTex[i].format = PORT_BANNER_TEX_RGB565;  // 4 * 128 KiB = exactly 512 KiB before DATA header!
        borderTex[i].rgba = borderRgba.data();
    }
    PortBannerScene borderScene = rgb8Scene;
    borderScene.textures = borderTex;
    borderScene.textureCount = 4u;
    CHECK(!PortBannerBuildCgfx(borderScene, rejected, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_TOO_LARGE);
    CHECK(rejected.empty());

    // Reject non-power-of-two texture dimensions cleanly.
    PortBannerTexture badDim = rgb8Tex;
    badDim.width = 48u;
    PortBannerScene badDimScene = rgb8Scene;
    badDimScene.textures = &badDim;
    CHECK(!PortBannerBuildCgfx(badDimScene, rejected, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_BAD_TEXTURE_DIM);
}

void TestCwavAndCbmd()
{
    // Odd sample count (101 samples) tests 4-byte channel padding and endpoint zeroing.
    const uint32_t sampleCount = 101u;
    std::vector<int16_t> pcm(sampleCount * 2u);
    for (uint32_t i = 0; i < sampleCount; ++i) {
        pcm[i * 2u + 0u] = static_cast<int16_t>(1000 + static_cast<int>(i) * 17);
        pcm[i * 2u + 1u] = static_cast<int16_t>(-2000 - static_cast<int>(i) * 13);
    }
    // Non-zero endpoints must be automatically zeroed by PortBannerBuildCwav.
    CHECK(pcm[0] != 0 && pcm[1] != 0);
    CHECK(pcm[(sampleCount - 1u) * 2u] != 0 && pcm[(sampleCount - 1u) * 2u + 1u] != 0);

    std::vector<uint8_t> cwav;
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    CHECK(PortBannerBuildCwav(pcm.data(), sampleCount, 2u, PORT_BANNER_AUDIO_SAMPLE_RATE, cwav, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);

    CHECK(TagEquals(cwav, 0x00u, "CWAV"));
    CHECK(ReadU16(cwav.data(), 0x04u) == 0xFEFFu);
    CHECK(ReadU16(cwav.data(), 0x06u) == 0x0040u);
    CHECK(ReadU32(cwav.data(), 0x08u) == 0x02010000u);
    CHECK(ReadU32(cwav.data(), 0x0Cu) == cwav.size());
    CHECK(ReadU16(cwav.data(), 0x10u) == 2u);

    const uint32_t infoOff = ReadU32(cwav.data(), 0x18u);
    const uint32_t infoSize = ReadU32(cwav.data(), 0x1Cu);
    const uint32_t dataOff = ReadU32(cwav.data(), 0x24u);
    const uint32_t dataSize = ReadU32(cwav.data(), 0x28u);
    CHECK(infoOff == 0x40u && infoSize == 0x60u);
    CHECK(dataOff == infoOff + infoSize);
    CHECK(dataOff + dataSize == cwav.size());
    CHECK(TagEquals(cwav, infoOff, "INFO"));
    CHECK(TagEquals(cwav, dataOff, "DATA"));

    // Verify INFO metadata and stereo channel data offsets.
    CHECK(cwav[infoOff + 8u] == 1u);
    CHECK(cwav[infoOff + 9u] == 0u);
    CHECK(ReadU32(cwav.data(), infoOff + 12u) == PORT_BANNER_AUDIO_SAMPLE_RATE);
    CHECK(ReadU32(cwav.data(), infoOff + 20u) == sampleCount);
    CHECK(ReadU32(cwav.data(), infoOff + 28u) == 2u);

    const uint32_t chRefBase = infoOff + 28u;
    const uint32_t ch0InfoOff = chRefBase + ReadU32(cwav.data(), chRefBase + 4u + 4u);
    const uint32_t ch1InfoOff = chRefBase + ReadU32(cwav.data(), chRefBase + 4u + 8u + 4u);
    const uint32_t ch0SampleOff = ReadU32(cwav.data(), ch0InfoOff + 4u);
    const uint32_t ch1SampleOff = ReadU32(cwav.data(), ch1InfoOff + 4u);
    const uint32_t chPaddedBytes = ((sampleCount * 2u) + 3u) & ~3u;
    CHECK(ch0SampleOff == 0x18u);
    CHECK(ch1SampleOff == 0x18u + chPaddedBytes);

    const size_t ch0Base = dataOff + 8u + ch0SampleOff;
    const size_t ch1Base = dataOff + 8u + ch1SampleOff;
    // Endpoints are strictly zeroed on both channels.
    CHECK(ReadI16(cwav.data(), ch0Base) == 0);
    CHECK(ReadI16(cwav.data(), ch1Base) == 0);
    CHECK(ReadI16(cwav.data(), ch0Base + (sampleCount - 1u) * 2u) == 0);
    CHECK(ReadI16(cwav.data(), ch1Base + (sampleCount - 1u) * 2u) == 0);
    // Interior samples match input PCM16LE bit-for-bit.
    CHECK(ReadI16(cwav.data(), ch0Base + 50u * 2u) == pcm[50u * 2u + 0u]);
    CHECK(ReadI16(cwav.data(), ch1Base + 50u * 2u) == pcm[50u * 2u + 1u]);

    // Exactly 3.0 s (66150 samples @ 22050 Hz) succeeds, while 3.0 s + 1 sample fails.
    std::vector<int16_t> maxPcm(PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH * 2u, 1234);
    std::vector<uint8_t> maxCwav;
    CHECK(PortBannerBuildCwav(maxPcm.data(), PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH, 2u, PORT_BANNER_AUDIO_SAMPLE_RATE,
                              maxCwav, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);

    std::vector<int16_t> overPcm((PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH + 1u) * 2u, 1234);
    std::vector<uint8_t> overCwav;
    CHECK(!PortBannerBuildCwav(overPcm.data(), PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH + 1u, 2u,
                               PORT_BANNER_AUDIO_SAMPLE_RATE, overCwav, &err));
    CHECK(err == PORT_BANNER_CGFX_ERR_AUDIO_TOO_LONG);
    CHECK(overCwav.empty());

    // Build a full CBMD from a minimal scene + stereo audio and verify framing and LZ11 round-trip.
    std::vector<uint8_t> texRgba(16u * 16u * 4u, 255u);
    PortBannerTexture tex = {};
    CopyName(tex.name, "tex0");
    tex.width = 16u;
    tex.height = 16u;
    tex.format = PORT_BANNER_TEX_RGB565;
    tex.rgba = texRgba.data();
    PortBannerMaterial mat = {};
    CopyName(mat.name, "mat0");
    mat.textureIndex = 0u;
    std::vector<PortBannerVertex> verts;
    std::vector<uint16_t> indices;
    BuildGridMesh(2u, 2u, -1.0f, -1.0f, 0.0f, 255u, 255u, 255u, 255u, verts, indices);
    PortBannerMesh mesh = {};
    CopyName(mesh.name, "quad");
    mesh.materialIndex = 0u;
    mesh.vertices = verts.data();
    mesh.vertexCount = static_cast<uint32_t>(verts.size());
    mesh.indices = indices.data();
    mesh.indexCount = static_cast<uint32_t>(indices.size());

    PortBannerScene scene = {};
    scene.textures = &tex;
    scene.textureCount = 1u;
    scene.materials = &mat;
    scene.materialCount = 1u;
    scene.meshes = &mesh;
    scene.meshCount = 1u;
    scene.audioPcmStereo = pcm.data();
    scene.audioSampleCountPerChannel = sampleCount;
    scene.audioSampleRate = PORT_BANNER_AUDIO_SAMPLE_RATE;

    std::vector<uint8_t> expectedCgfx;
    CHECK(PortBannerBuildCgfx(scene, expectedCgfx, &err));
    std::vector<uint8_t> cbmd;
    CHECK(PortBannerBuildSceneCbmd(scene, cbmd, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);

    CHECK(TagEquals(cbmd, 0x00u, "CBMD"));
    const uint32_t cgfxOff = ReadU32(cbmd.data(), 0x08u);
    const uint32_t cwavOff = ReadU32(cbmd.data(), 0x84u);
    CHECK(cgfxOff == 0x88u);
    CHECK((cwavOff % 16u) == 0u);
    CHECK(cwavOff > cgfxOff && cwavOff < cbmd.size());

    std::vector<uint8_t> unpackedCgfx;
    CHECK(PortBannerLz11Decompress(cbmd.data() + cgfxOff, cwavOff - cgfxOff, unpackedCgfx, &err));
    CHECK(err == PORT_BANNER_CGFX_OK && unpackedCgfx == expectedCgfx);
    CHECK(cbmd.size() - cwavOff == cwav.size());
    CHECK(std::memcmp(cbmd.data() + cwavOff, cwav.data(), cwav.size()) == 0);

    // Silent CBMD without audio sets cwav_off=0 cleanly.
    std::vector<uint8_t> silentCbmd;
    CHECK(PortBannerBuildCbmd(expectedCgfx.data(), expectedCgfx.size(), nullptr, 0u, silentCbmd, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(ReadU32(silentCbmd.data(), 0x08u) == 0x88u);
    CHECK(ReadU32(silentCbmd.data(), 0x84u) == 0u);
}

void CheckUtf16LeField(const uint8_t *field, size_t maxCodeUnits, const char *expectedAscii)
{
    const size_t len = std::strlen(expectedAscii);
    CHECK(len < maxCodeUnits);
    for (size_t i = 0; i < len; ++i) {
        CHECK(ReadU16(field, i * 2u) == static_cast<uint16_t>(static_cast<uint8_t>(expectedAscii[i])));
    }
    CHECK(ReadU16(field, len * 2u) == 0u);
}

void TestSmdh()
{
    // Build a 96x96 4-quadrant RGBA icon so both 48x48 and 24x24 area-average scaling are verified.
    const uint16_t srcDim = 96u;
    std::vector<uint8_t> icon(static_cast<size_t>(srcDim) * srcDim * 4u);
    for (uint16_t y = 0; y < srcDim; ++y) {
        for (uint16_t x = 0; x < srcDim; ++x) {
            const size_t off = (static_cast<size_t>(y) * srcDim + x) * 4u;
            if (x < 48u && y < 48u) {
                // Top-left: pure red, opaque.
                icon[off + 0] = 248u;
                icon[off + 1] = 0u;
                icon[off + 2] = 0u;
                icon[off + 3] = 255u;
            } else if (x >= 48u && y < 48u) {
                // Top-right: pure green, opaque.
                icon[off + 0] = 0u;
                icon[off + 1] = 252u;
                icon[off + 2] = 0u;
                icon[off + 3] = 255u;
            } else if (x < 48u && y >= 48u) {
                // Bottom-left: pure blue, opaque.
                icon[off + 0] = 0u;
                icon[off + 1] = 0u;
                icon[off + 2] = 248u;
                icon[off + 3] = 255u;
            } else {
                // Bottom-right: white at ~50% alpha -> premultiplied gray RGB565.
                icon[off + 0] = 255u;
                icon[off + 1] = 255u;
                icon[off + 2] = 255u;
                icon[off + 3] = 128u;
            }
        }
    }

    std::vector<uint8_t> smdh;
    PortBannerResult err = PORT_BANNER_CGFX_OK;
    CHECK(PortBannerBuildSmdh(PORT_BANNER_DEFAULT_SHORT_TITLE, PORT_BANNER_DEFAULT_LONG_TITLE,
                              PORT_BANNER_DEFAULT_PUBLISHER, icon.data(), srcDim, srcDim, smdh, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(smdh.size() == PORT_BANNER_SMDH_BYTES);

    CHECK(TagEquals(smdh, 0x0000u, "SMDH"));
    CHECK(ReadU16(smdh.data(), 0x0004u) == 0u);
    CHECK(ReadU16(smdh.data(), 0x0006u) == 0u);

    for (uint32_t lang = 0; lang < 16u; ++lang) {
        const uint8_t *entry = smdh.data() + 0x0008u + lang * 0x0200u;
        CheckUtf16LeField(entry + 0x000u, 64u, PORT_BANNER_DEFAULT_SHORT_TITLE);
        CheckUtf16LeField(entry + 0x080u, 128u, PORT_BANNER_DEFAULT_LONG_TITLE);
        CheckUtf16LeField(entry + 0x180u, 64u, PORT_BANNER_DEFAULT_PUBLISHER);
    }

    // Settings block: region-free (0x7FFFFFFF) and flags (0x0001 | 0x0004 | 0x0020 | 0x0080).
    CHECK(ReadU32(smdh.data(), 0x2018u) == 0x7FFFFFFFu);
    CHECK(ReadU32(smdh.data(), 0x2028u) == (0x0001u | 0x0004u | 0x0020u | 0x0080u));

    const uint8_t *smallIcon = smdh.data() + 0x2040u;
    const uint8_t *largeIcon = smdh.data() + 0x24C0u;
    const uint16_t expRed = 0xF800u;
    const uint16_t expGreen = 0x07E0u;
    const uint16_t expBlue = 0x001Fu;
    const uint16_t expHalfWhite = static_cast<uint16_t>(((128u >> 3) << 11) | ((128u >> 2) << 5) | (128u >> 3));

    // Verify all four quadrants in both 24x24 and 48x48 8x8 Morton RGB565 icons.
    CHECK(ReadMortonU16(smallIcon, 24u, 5u, 5u) == expRed);
    CHECK(ReadMortonU16(smallIcon, 24u, 18u, 5u) == expGreen);
    CHECK(ReadMortonU16(smallIcon, 24u, 5u, 18u) == expBlue);
    CHECK(ReadMortonU16(smallIcon, 24u, 18u, 18u) == expHalfWhite);

    CHECK(ReadMortonU16(largeIcon, 48u, 11u, 11u) == expRed);
    CHECK(ReadMortonU16(largeIcon, 48u, 37u, 11u) == expGreen);
    CHECK(ReadMortonU16(largeIcon, 48u, 11u, 37u) == expBlue);
    CHECK(ReadMortonU16(largeIcon, 48u, 37u, 37u) == expHalfWhite);

    // Direct 48x48 input with null title pointers falls back to default title strings cleanly.
    std::vector<uint8_t> directIcon(48u * 48u * 4u);
    for (size_t i = 0; i < 48u * 48u; ++i) {
        directIcon[i * 4u + 0u] = 0x18u;
        directIcon[i * 4u + 1u] = 0x84u;
        directIcon[i * 4u + 2u] = 0xE0u;
        directIcon[i * 4u + 3u] = 0xFFu;
    }
    uint8_t fixedSmdh[PORT_BANNER_SMDH_BYTES];
    CHECK(PortBannerBuildSmdh(nullptr, nullptr, nullptr, directIcon.data(), 48u, 48u, fixedSmdh, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CheckUtf16LeField(fixedSmdh + 0x0008u, 64u, PORT_BANNER_DEFAULT_SHORT_TITLE);
    const uint16_t expDirect = static_cast<uint16_t>(((0x18u >> 3) << 11) | ((0x84u >> 2) << 5) | (0xE0u >> 3));
    CHECK(ReadMortonU16(fixedSmdh + 0x2040u, 24u, 7u, 13u) == expDirect);
    CHECK(ReadMortonU16(fixedSmdh + 0x24C0u, 48u, 29u, 41u) == expDirect);
}

void TestEtc1TextureCgfx()
{
    std::vector<uint8_t> rgba(16u * 16u * 4u, 255u);
    for (uint32_t y = 0; y < 16u; ++y) {
        for (uint32_t x = 0; x < 16u; ++x) {
            const size_t off = (static_cast<size_t>(y) * 16u + x) * 4u;
            rgba[off + 0u] = (x < 8u) ? 220u : 40u;
            rgba[off + 1u] = (y < 8u) ? 180u : 60u;
            rgba[off + 2u] = 96u;
            rgba[off + 3u] = 255u;
        }
    }

    PortBannerTexture tex = {};
    std::snprintf(tex.name, sizeof(tex.name), "etc_card");
    tex.width = 16u;
    tex.height = 16u;
    tex.format = PORT_BANNER_TEX_ETC1;
    tex.rgba = rgba.data();

    PortBannerMaterial mat = {};
    std::snprintf(mat.name, sizeof(mat.name), "etc_mat");
    mat.textureIndex = 0u;
    mat.translucent = false;
    mat.doubleSided = false;
    mat.clampUv = true;

    const PortBannerVertex verts[3] = {
        {-1.0f, -1.0f, 0.0f, 255u, 255u, 255u, 255u, 0.0f, 0.0f},
        {1.0f, -1.0f, 0.0f, 255u, 255u, 255u, 255u, 1.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, 255u, 255u, 255u, 255u, 0.5f, 1.0f},
    };
    const uint16_t indices[3] = {0u, 1u, 2u};
    PortBannerMesh mesh = {};
    std::snprintf(mesh.name, sizeof(mesh.name), "etc_mesh");
    mesh.materialIndex = 0u;
    mesh.vertices = verts;
    mesh.vertexCount = 3u;
    mesh.indices = indices;
    mesh.indexCount = 3u;

    PortBannerScene scene = {};
    scene.textures = &tex;
    scene.textureCount = 1u;
    scene.materials = &mat;
    scene.materialCount = 1u;
    scene.meshes = &mesh;
    scene.meshCount = 1u;

    std::vector<uint8_t> cgfx;
    PortBannerResult err = PORT_BANNER_CGFX_ERR_INVALID_ARG;
    CHECK(PortBannerBuildCgfx(scene, cgfx, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(cgfx.size() > 0u && cgfx.size() <= PORT_BANNER_MAX_CGFX_BYTES);

    // Verify TXOB declares ETC1 (glFormat=0x675A, glType=0, hwFormat=12, bpp=4, bytes=w*h/2).
    const size_t texDictOff = FollowRel(cgfx, 0x14u + 0x14u);
    const std::vector<ParsedDictEntry> texDict = ParseDict(cgfx, texDictOff, 1u);
    CHECK(texDict.size() == 2u);
    if (texDict.size() == 2u) {
        const size_t txob = texDict[1].dataOff;
        CHECK(TagEquals(cgfx, txob + 4u, "TXOB"));
        CHECK(ReadU32(cgfx.data(), txob + 0x18u) == 16u);
        CHECK(ReadU32(cgfx.data(), txob + 0x1Cu) == 16u);
        CHECK(ReadU32(cgfx.data(), txob + 0x20u) == 0x675Au);
        CHECK(ReadU32(cgfx.data(), txob + 0x24u) == 0u);
        CHECK(ReadU32(cgfx.data(), txob + 0x34u) == 12u);
        CHECK(ReadU32(cgfx.data(), txob + 0x44u) == 128u);
        CHECK(ReadU32(cgfx.data(), txob + 0x50u) == 4u);
        const size_t imgOff = FollowRel(cgfx, txob + 0x48u);
        CHECK(imgOff != 0u && imgOff + 128u <= cgfx.size());
        if (imgOff != 0u && imgOff + 128u <= cgfx.size()) {
            // Decode top-left 4x4 ETC1 block after reversing PICA200 little-endian byte order.
            uint8_t beBlock[8];
            for (int i = 0; i < 8; ++i) {
                beBlock[i] = cgfx[imgOff + static_cast<size_t>(7 - i)];
            }
            unsigned int decoded[16];
            CHECK(rg_etc1::unpack_etc1_block(beBlock, decoded, false));
            const uint8_t *px = reinterpret_cast<const uint8_t *>(&decoded[0]);
            CHECK(std::abs(static_cast<int>(px[0]) - 220) <= 12);
            CHECK(std::abs(static_cast<int>(px[1]) - 180) <= 12);
            CHECK(std::abs(static_cast<int>(px[2]) - 96) <= 12);
        }
    }

    // Verify MTOB sets GPU_TEXTURE_ETC1_PARAM (bit 5 = 0x20) in GPUREG_TEXUNIT0_PARAM.
    const size_t mdlDictOff = FollowRel(cgfx, 0x14u + 0x0Cu);
    const std::vector<ParsedDictEntry> mdlDict = ParseDict(cgfx, mdlDictOff, 1u);
    CHECK(mdlDict.size() == 2u);
    if (mdlDict.size() == 2u) {
        const size_t cmdl = mdlDict[1].dataOff;
        const size_t matDictOff = FollowRel(cgfx, cmdl + 0xC0u);
        const std::vector<ParsedDictEntry> matDict = ParseDict(cgfx, matDictOff, 1u);
        CHECK(matDict.size() == 2u);
        if (matDict.size() == 2u) {
            const size_t mtob = matDict[1].dataOff;
            CHECK(ReadU32(cgfx.data(), mtob + 0x2FCu) == 0x00000026u);
        }
    }

    // Rebuilding after pack_etc1_block_shutdown() must reinitialize the lookup table cleanly.
    rg_etc1::pack_etc1_block_shutdown();
    std::vector<uint8_t> cgfxAfterShutdown;
    err = PORT_BANNER_CGFX_ERR_INVALID_ARG;
    CHECK(PortBannerBuildCgfx(scene, cgfxAfterShutdown, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(cgfxAfterShutdown == cgfx);

    // Scoped acquire/release holds must keep the table alive across shutdown calls.
    rg_etc1::pack_etc1_block_shutdown();
    CHECK(rg_etc1::pack_etc1_block_acquire());
    CHECK(rg_etc1::pack_etc1_block_acquire());
    rg_etc1::pack_etc1_block_shutdown();
    std::vector<uint8_t> cgfxWhileScoped;
    err = PORT_BANNER_CGFX_ERR_INVALID_ARG;
    CHECK(PortBannerBuildCgfx(scene, cgfxWhileScoped, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(cgfxWhileScoped == cgfx);
    rg_etc1::pack_etc1_block_release();
    rg_etc1::pack_etc1_block_release();

    std::vector<uint8_t> cgfxAfterRelease;
    err = PORT_BANNER_CGFX_ERR_INVALID_ARG;
    CHECK(PortBannerBuildCgfx(scene, cgfxAfterRelease, &err));
    CHECK(err == PORT_BANNER_CGFX_OK);
    CHECK(cgfxAfterRelease == cgfx);
    rg_etc1::pack_etc1_block_shutdown();
}

}  // namespace

int main()
{
    TestLz11RoundTrip();
    TestPatriciaTrieSizes();
    TestMultiMeshCgfxAndLimits();
    TestEtc1TextureCgfx();
    TestCwavAndCbmd();
    TestSmdh();

    if (gFailures != 0) {
        std::fprintf(stderr, "banner_cgfx_3ds_test: %d/%d checks failed\n", gFailures, gChecks);
        return 1;
    }
    std::printf("banner_cgfx_3ds_test: ok (%d checks passed)\n", gChecks);
    return 0;
}
