#include "banner_cgfx_3ds.h"

#include "rg_etc1.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr uint32_t kPicaTexRgb8 = 1u;
constexpr uint32_t kPicaTexRgba5551 = 2u;
constexpr uint32_t kPicaTexRgb565 = 3u;
constexpr uint32_t kPicaTexRgba4 = 4u;
constexpr uint32_t kPicaTexEtc1 = 12u;

constexpr uint32_t kGlFormatRgba = 0x6752u;
constexpr uint32_t kGlFormatRgb = 0x6754u;
constexpr uint32_t kGlFormatEtc1 = 0x675Au;
constexpr uint32_t kGlTypeNone = 0x0000u;
constexpr uint32_t kGlTypeUnsignedByte = 0x1401u;
constexpr uint32_t kGlTypeShort = 0x1402u;
constexpr uint32_t kGlTypeUnsignedShort = 0x1403u;
constexpr uint32_t kGlTypeUnsignedShort4444 = 0x8033u;
constexpr uint32_t kGlTypeUnsignedShort5551 = 0x8034u;
constexpr uint32_t kGlTypeUnsignedShort565 = 0x8363u;
constexpr uint32_t kCompactVertexStride = 14u;

constexpr uint32_t kSmdhRegionFree = 0x7FFFFFFFu;
constexpr uint32_t kSmdhDefaultFlags = 0x0001u | 0x0004u | 0x0020u | 0x0080u;

constexpr uint32_t kLz11WindowSize = 4096u;
constexpr uint32_t kLz11WindowMask = kLz11WindowSize - 1u;
constexpr uint32_t kLz11HashSize = 4096u;
constexpr uint32_t kLz11HashMask = kLz11HashSize - 1u;
constexpr uint32_t kLz11MaxMatchLen = 0x10110u;

constexpr uint8_t kMortonLut[64] = {
    0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15, 0x02, 0x03, 0x06, 0x07, 0x12, 0x13, 0x16, 0x17,
    0x08, 0x09, 0x0C, 0x0D, 0x18, 0x19, 0x1C, 0x1D, 0x0A, 0x0B, 0x0E, 0x0F, 0x1A, 0x1B, 0x1E, 0x1F,
    0x20, 0x21, 0x24, 0x25, 0x30, 0x31, 0x34, 0x35, 0x22, 0x23, 0x26, 0x27, 0x32, 0x33, 0x36, 0x37,
    0x28, 0x29, 0x2C, 0x2D, 0x38, 0x39, 0x3C, 0x3D, 0x2A, 0x2B, 0x2E, 0x2F, 0x3A, 0x3B, 0x3E, 0x3F,
};

bool SetResult(PortBannerResult *outError, PortBannerResult code)
{
    if (outError != nullptr) {
        *outError = code;
    }
    return code == PORT_BANNER_CGFX_OK;
}

void AppendU8(std::vector<uint8_t> &buf, uint8_t v)
{
    buf.push_back(v);
}

void AppendU16(std::vector<uint8_t> &buf, uint16_t v)
{
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void AppendI16(std::vector<uint8_t> &buf, int16_t v)
{
    AppendU16(buf, static_cast<uint16_t>(v));
}

int16_t QuantizeI16(float value, float invScale)
{
    float scaled = std::round(value * invScale);
    if (scaled < -32767.0f) {
        scaled = -32767.0f;
    } else if (scaled > 32767.0f) {
        scaled = 32767.0f;
    }
    return static_cast<int16_t>(scaled);
}

void AppendU32(std::vector<uint8_t> &buf, uint32_t v)
{
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void AppendI32(std::vector<uint8_t> &buf, int32_t v)
{
    uint32_t raw = 0;
    std::memcpy(&raw, &v, sizeof(raw));
    AppendU32(buf, raw);
}

void AppendF32(std::vector<uint8_t> &buf, float v)
{
    uint32_t raw = 0;
    std::memcpy(&raw, &v, sizeof(raw));
    AppendU32(buf, raw);
}

void AppendTag4(std::vector<uint8_t> &buf, const char tag[4])
{
    buf.push_back(static_cast<uint8_t>(tag[0]));
    buf.push_back(static_cast<uint8_t>(tag[1]));
    buf.push_back(static_cast<uint8_t>(tag[2]));
    buf.push_back(static_cast<uint8_t>(tag[3]));
}

void PatchU16(uint8_t *dst, uint16_t v)
{
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void PatchU32(uint8_t *dst, uint32_t v)
{
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

void PatchI32(uint8_t *dst, int32_t v)
{
    uint32_t raw = 0;
    std::memcpy(&raw, &v, sizeof(raw));
    PatchU32(dst, raw);
}

uint32_t ReadU32LE(const uint8_t *src)
{
    return static_cast<uint32_t>(src[0]) | (static_cast<uint32_t>(src[1]) << 8) |
           (static_cast<uint32_t>(src[2]) << 16) | (static_cast<uint32_t>(src[3]) << 24);
}

size_t BoundedStrLen(const char *s, size_t maxLen)
{
    if (s == nullptr) {
        return 0;
    }
    size_t len = 0;
    while (len < maxLen && s[len] != '\0') {
        ++len;
    }
    return len;
}

bool IsPowerOfTwoDim(uint16_t dim)
{
    return dim >= 8u && dim <= 1024u && (dim & static_cast<uint16_t>(dim - 1u)) == 0u;
}

uint32_t Crc32Bytes(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint32_t>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            uint32_t mask = static_cast<uint32_t>(-(static_cast<int32_t>(crc & 1u)));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

uint32_t Crc32Tagged(const char *prefix, const char *suffix)
{
    char combined[160];
    int written = std::snprintf(combined, sizeof(combined), "%s%s", prefix, suffix);
    size_t len = (written > 0) ? std::min(static_cast<size_t>(written), sizeof(combined) - 1u) : 0u;
    return Crc32Bytes(reinterpret_cast<const uint8_t *>(combined), len);
}

int NameBit(const char *name, size_t len, int32_t bitIndex)
{
    if (bitIndex < 0) {
        return 0;
    }
    size_t byteIndex = static_cast<size_t>(bitIndex >> 3);
    if (byteIndex >= len) {
        return 0;
    }
    uint8_t byteVal = static_cast<uint8_t>(name[byteIndex]);
    return (byteVal >> (bitIndex & 7)) & 1;
}

int32_t HighestDiffBit(const char *a, size_t aLen, const char *b, size_t bLen)
{
    size_t maxLen = std::max(aLen, bLen);
    for (size_t i = maxLen; i > 0; --i) {
        size_t byteIdx = i - 1u;
        uint8_t av = (byteIdx < aLen) ? static_cast<uint8_t>(a[byteIdx]) : 0u;
        uint8_t bv = (byteIdx < bLen) ? static_cast<uint8_t>(b[byteIdx]) : 0u;
        uint8_t diff = static_cast<uint8_t>(av ^ bv);
        if (diff != 0u) {
            int bit = 7;
            while (bit > 0 && ((diff >> bit) & 1u) == 0u) {
                --bit;
            }
            return static_cast<int32_t>((byteIdx << 3) | static_cast<size_t>(bit));
        }
    }
    return -1;
}

struct TextureFormatInfo {
    uint32_t hwFormat;
    uint32_t glFormat;
    uint32_t glType;
    uint32_t bppBits;
    uint32_t bppBytes;
};

bool GetTextureFormatInfo(PortBannerTextureFormat fmt, TextureFormatInfo &out)
{
    switch (fmt) {
    case PORT_BANNER_TEX_RGBA4:
        out = {kPicaTexRgba4, kGlFormatRgba, kGlTypeUnsignedShort4444, 16u, 2u};
        return true;
    case PORT_BANNER_TEX_RGB565:
        out = {kPicaTexRgb565, kGlFormatRgb, kGlTypeUnsignedShort565, 16u, 2u};
        return true;
    case PORT_BANNER_TEX_RGBA5551:
        out = {kPicaTexRgba5551, kGlFormatRgba, kGlTypeUnsignedShort5551, 16u, 2u};
        return true;
    case PORT_BANNER_TEX_RGB8:
        out = {kPicaTexRgb8, kGlFormatRgb, kGlTypeUnsignedByte, 24u, 3u};
        return true;
    case PORT_BANNER_TEX_ETC1:
        out = {kPicaTexEtc1, kGlFormatEtc1, kGlTypeNone, 4u, 0u};
        return true;
    default:
        return false;
    }
}

uint32_t ComputeTextureDataBytes(uint16_t width, uint16_t height, PortBannerTextureFormat fmt)
{
    if (fmt == PORT_BANNER_TEX_ETC1) {
        return (static_cast<uint32_t>(width) * height) / 2u;
    }
    TextureFormatInfo info = {};
    if (!GetTextureFormatInfo(fmt, info)) {
        return 0u;
    }
    return static_cast<uint32_t>(width) * height * info.bppBytes;
}

bool SwizzlePica200(uint16_t width, uint16_t height, const uint8_t *rgba, PortBannerTextureFormat fmt,
                    std::vector<uint8_t> &out, bool (*shouldCancel)(void *) = nullptr, void *cancelUser = nullptr)
{
    const uint32_t tilesX = width / 8u;
    const uint32_t tilesY = height / 8u;
    if (fmt == PORT_BANNER_TEX_ETC1) {
        struct Etc1TableGuard {
            bool held;
            Etc1TableGuard() : held(rg_etc1::pack_etc1_block_acquire()) {}
            ~Etc1TableGuard()
            {
                if (held)
                    rg_etc1::pack_etc1_block_release();
            }
        } guard;
        if (!guard.held) {
            out.clear();
            return false;
        }
        rg_etc1::etc1_pack_params params;
        params.clear();
        params.m_quality = rg_etc1::cMediumQuality;
        params.m_dithering = false;
        out.resize(static_cast<size_t>(width) * height / 2u);
        uint8_t *dst = out.data();
        for (uint32_t ty = 0; ty < tilesY; ++ty) {
            for (uint32_t tx = 0; tx < tilesX; ++tx) {
                if (shouldCancel && shouldCancel(cancelUser)) {
                    out.clear();
                    return false;
                }
                for (uint32_t block = 0; block < 4u; ++block) {
                    const uint32_t bx = tx * 8u + (block & 1u) * 4u;
                    const uint32_t by = ty * 8u + (block >> 1u) * 4u;
                    uint8_t blockRgba[4 * 4 * 4];
                    for (uint32_t y = 0; y < 4u; ++y) {
                        const uint8_t *srcRow = rgba + static_cast<size_t>(by + y) * width * 4u + bx * 4u;
                        for (uint32_t x = 0; x < 4u; ++x) {
                            uint8_t *p = blockRgba + (y * 4u + x) * 4u;
                            p[0] = srcRow[x * 4u + 0u];
                            p[1] = srcRow[x * 4u + 1u];
                            p[2] = srcRow[x * 4u + 2u];
                            p[3] = 255u;
                        }
                    }
                    unsigned int pixels[16];
                    std::memcpy(pixels, blockRgba, sizeof(pixels));
                    uint8_t packed[8];
                    rg_etc1::pack_etc1_block(packed, pixels, params);
                    for (int i = 0; i < 8; ++i) {
                        dst[i] = packed[7 - i];
                    }
                    dst += 8;
                }
            }
        }
        return true;
    }

    TextureFormatInfo info = {};
    GetTextureFormatInfo(fmt, info);
    const uint32_t bpp = info.bppBytes;
    out.resize(static_cast<size_t>(width) * height * bpp);

    for (uint32_t ty = 0; ty < tilesY; ++ty) {
        if (shouldCancel && shouldCancel(cancelUser)) {
            out.clear();
            return false;
        }
        for (uint32_t tx = 0; tx < tilesX; ++tx) {
            const size_t tileBase = static_cast<size_t>(ty * tilesX + tx) * 64u * bpp;
            for (uint32_t y = 0; y < 8u; ++y) {
                const size_t rowOff = static_cast<size_t>(ty * 8u + y) * width * 4u;
                for (uint32_t x = 0; x < 8u; ++x) {
                    const size_t src = rowOff + static_cast<size_t>(tx * 8u + x) * 4u;
                    const uint8_t r = rgba[src + 0];
                    const uint8_t g = rgba[src + 1];
                    const uint8_t b = rgba[src + 2];
                    const uint8_t a = rgba[src + 3];
                    const size_t dst = tileBase + static_cast<size_t>(kMortonLut[y * 8u + x]) * bpp;

                    switch (fmt) {
                    case PORT_BANNER_TEX_RGB8:
                        // PICA200 RGB8 stores texels in B, G, R byte order.
                        out[dst + 0] = b;
                        out[dst + 1] = g;
                        out[dst + 2] = r;
                        break;
                    case PORT_BANNER_TEX_RGBA4: {
                        // PICA200 RGBA4 little-endian u16 packs R[15:12] G[11:8] B[7:4] A[3:0].
                        const uint16_t packed = static_cast<uint16_t>(
                            ((static_cast<uint16_t>(r) & 0xF0u) << 8) | ((static_cast<uint16_t>(g) & 0xF0u) << 4) |
                            (static_cast<uint16_t>(b) & 0xF0u) | (static_cast<uint16_t>(a) >> 4));
                        PatchU16(out.data() + dst, packed);
                        break;
                    }
                    case PORT_BANNER_TEX_RGB565: {
                        const uint16_t packed = static_cast<uint16_t>(((static_cast<uint16_t>(r) >> 3) << 11) |
                                                                      ((static_cast<uint16_t>(g) >> 2) << 5) |
                                                                      (static_cast<uint16_t>(b) >> 3));
                        PatchU16(out.data() + dst, packed);
                        break;
                    }
                    case PORT_BANNER_TEX_RGBA5551: {
                        const uint16_t packed = static_cast<uint16_t>(((static_cast<uint16_t>(r) >> 3) << 11) |
                                                                      ((static_cast<uint16_t>(g) >> 3) << 6) |
                                                                      ((static_cast<uint16_t>(b) >> 3) << 1) |
                                                                      (a >= 128u ? 1u : 0u));
                        PatchU16(out.data() + dst, packed);
                        break;
                    }
                    case PORT_BANNER_TEX_ETC1:
                        break;
                    }
                }
            }
        }
    }
    return true;
}

class CgfxWriter {
public:
    static constexpr uint32_t kUnmarked = 0xFFFFFFFFu;

    struct Reloc {
        uint32_t fieldOff;
        uint32_t targetId;
    };

    struct StringEntry {
        uint32_t poolOff;
        uint32_t length;
        uint32_t fileOff;
    };

    struct ImagBlob {
        uint32_t align;
        std::vector<uint8_t> data;
        uint32_t fileOff;
    };

    uint32_t Pos() const { return static_cast<uint32_t>(buf_.size()); }

    uint32_t AllocLabel()
    {
        uint32_t id = static_cast<uint32_t>(labels_.size());
        labels_.push_back(kUnmarked);
        return id;
    }

    void Mark(uint32_t label) { labels_[label] = Pos(); }

    void Align(uint32_t boundary)
    {
        uint32_t rem = Pos() % boundary;
        if (rem != 0u) {
            buf_.insert(buf_.end(), boundary - rem, 0u);
        }
    }

    void EmitU8(uint8_t v) { AppendU8(buf_, v); }
    void EmitU16(uint16_t v) { AppendU16(buf_, v); }
    void EmitU32(uint32_t v) { AppendU32(buf_, v); }
    void EmitI32(int32_t v) { AppendI32(buf_, v); }
    void EmitF32(float v) { AppendF32(buf_, v); }
    void EmitTag4(const char tag[4]) { AppendTag4(buf_, tag); }

    void EmitZeros(uint32_t count) { buf_.insert(buf_.end(), count, 0u); }

    void EmitRel(uint32_t targetLabel)
    {
        relocs_.push_back({Pos(), targetLabel});
        EmitU32(0u);
    }

    void EmitStr(const char *text, size_t len)
    {
        uint32_t strId = InternString(text, len);
        strRelocs_.push_back({Pos(), strId});
        EmitU32(0u);
    }

    void EmitCStr(const char *text) { EmitStr(text, std::strlen(text)); }

    uint32_t AddImagBlob(uint32_t align, std::vector<uint8_t> &&data)
    {
        uint32_t id = static_cast<uint32_t>(imagBlobs_.size());
        imagBlobs_.push_back({align, std::move(data), 0u});
        return id;
    }

    void EmitImag(uint32_t blobId)
    {
        imagRelocs_.push_back({Pos(), blobId});
        EmitU32(0u);
    }

    bool EmitDict(uint32_t label, const char *const *names, const uint32_t *targetLabels, uint32_t count,
                  PortBannerResult *outError)
    {
        std::vector<PortBannerPatriciaNode> nodes;
        if (!PortBannerBuildPatriciaTrie(names, count, nodes, outError)) {
            return false;
        }
        // Self-verify every emitted dictionary key against NW4C Patricia lookup traversal.
        for (uint32_t i = 0; i < count; ++i) {
            if (PortBannerLookupPatriciaTrie(nodes.data(), static_cast<uint32_t>(nodes.size()), names, count,
                                             names[i]) != i + 1u) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
            }
        }

        Mark(label);
        const uint32_t dictSize = 12u + static_cast<uint32_t>(nodes.size()) * 16u;
        EmitTag4("DICT");
        EmitU32(dictSize);
        EmitU32(count);
        for (size_t i = 0; i < nodes.size(); ++i) {
            const PortBannerPatriciaNode &node = nodes[i];
            EmitI32(node.refBit);
            EmitU16(node.left);
            EmitU16(node.right);
            if (node.nameIndex == 0u) {
                EmitU32(0u);
                EmitU32(0u);
            } else {
                const uint32_t entryIdx = node.nameIndex - 1u;
                EmitCStr(names[entryIdx]);
                EmitRel(targetLabels[entryIdx]);
            }
        }
        return true;
    }

    bool Finalize(std::vector<uint8_t> &outCgfx, PortBannerResult *outError)
    {
        // Append deduplicated null-terminated ASCII strings at the end of DATA.
        for (size_t i = 0; i < strings_.size(); ++i) {
            strings_[i].fileOff = Pos();
            const uint32_t poolOff = strings_[i].poolOff;
            const uint32_t len = strings_[i].length;
            if (len > 0u) {
                const uint8_t *src = reinterpret_cast<const uint8_t *>(stringPool_.data() + poolOff);
                buf_.insert(buf_.end(), src, src + len);
            }
            buf_.push_back(0u);
        }

        // Pad DATA so the 8-byte IMAG header ends on a 128-byte file boundary.
        const uint32_t pad = (120u - (Pos() % 128u)) % 128u;
        EmitZeros(pad);

        const uint32_t dataSize = Pos() - 0x14u;
        const uint32_t imagStart = Pos();
        if (((imagStart + 8u) % 128u) != 0u) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
        }
        EmitTag4("IMAG");
        EmitU32(0u);

        // Emit 128-byte aligned textures before 16-byte vertex and index buffers to minimize padding.
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t i = 0; i < imagBlobs_.size(); ++i) {
                const bool isTex = imagBlobs_[i].align >= 128u;
                if ((pass == 0) != isTex) {
                    continue;
                }
                Align(imagBlobs_[i].align);
                imagBlobs_[i].fileOff = Pos();
                buf_.insert(buf_.end(), imagBlobs_[i].data.begin(), imagBlobs_[i].data.end());
            }
        }
        Align(16u);

        const uint32_t imagSize = Pos() - imagStart;
        const uint32_t fileSize = Pos();
        if (fileSize > PORT_BANNER_MAX_CGFX_BYTES) {
            outCgfx.clear();
            return SetResult(outError, PORT_BANNER_CGFX_ERR_TOO_LARGE);
        }

        PatchU32(buf_.data() + 0x0Cu, fileSize);
        PatchU32(buf_.data() + 0x18u, dataSize);
        PatchU32(buf_.data() + imagStart + 4u, imagSize);

        for (size_t i = 0; i < relocs_.size(); ++i) {
            const uint32_t targetOff = labels_[relocs_[i].targetId];
            if (targetOff == kUnmarked) {
                outCgfx.clear();
                return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
            }
            const int32_t rel = static_cast<int32_t>(targetOff) - static_cast<int32_t>(relocs_[i].fieldOff);
            PatchI32(buf_.data() + relocs_[i].fieldOff, rel);
        }
        for (size_t i = 0; i < strRelocs_.size(); ++i) {
            const uint32_t targetOff = strings_[strRelocs_[i].targetId].fileOff;
            const int32_t rel = static_cast<int32_t>(targetOff) - static_cast<int32_t>(strRelocs_[i].fieldOff);
            PatchI32(buf_.data() + strRelocs_[i].fieldOff, rel);
        }
        for (size_t i = 0; i < imagRelocs_.size(); ++i) {
            const uint32_t targetOff = imagBlobs_[imagRelocs_[i].targetId].fileOff;
            const int32_t rel = static_cast<int32_t>(targetOff) - static_cast<int32_t>(imagRelocs_[i].fieldOff);
            PatchI32(buf_.data() + imagRelocs_[i].fieldOff, rel);
        }

        outCgfx = std::move(buf_);
        return SetResult(outError, PORT_BANNER_CGFX_OK);
    }

private:
    uint32_t InternString(const char *text, size_t len)
    {
        for (size_t i = 0; i < strings_.size(); ++i) {
            if (strings_[i].length == len &&
                (len == 0u || std::memcmp(stringPool_.data() + strings_[i].poolOff, text, len) == 0)) {
                return static_cast<uint32_t>(i);
            }
        }
        const uint32_t id = static_cast<uint32_t>(strings_.size());
        const uint32_t poolOff = static_cast<uint32_t>(stringPool_.size());
        if (len > 0u) {
            stringPool_.insert(stringPool_.end(), text, text + len);
        }
        strings_.push_back({poolOff, static_cast<uint32_t>(len), 0u});
        return id;
    }

    std::vector<uint8_t> buf_;
    std::vector<uint32_t> labels_;
    std::vector<Reloc> relocs_;
    std::vector<Reloc> strRelocs_;
    std::vector<Reloc> imagRelocs_;
    std::vector<StringEntry> strings_;
    std::vector<char> stringPool_;
    std::vector<ImagBlob> imagBlobs_;
};

void EmitIdentity3x4(CgfxWriter &w)
{
    static constexpr float kIdent[12] = {
        1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
    };
    for (int i = 0; i < 12; ++i) {
        w.EmitF32(kIdent[i]);
    }
}

void EmitMtob(CgfxWriter &w, uint32_t label, uint32_t matIndex, const char *matName, const char *texName,
              const PortBannerMaterial &mat, bool texIsEtc1)
{
    w.Mark(label);
    w.EmitU32(0x08000000u);
    w.EmitTag4("MTOB");
    w.EmitU32(0x06000100u);
    w.EmitCStr(matName);
    w.EmitU32(0u);
    w.EmitU32(0u);

    // Unlit vertex-colored material with optional alpha-blended translucency pass.
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(mat.translucent ? 1u : 0u);

    static constexpr float kColorsF[11][4] = {
        {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},
        {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f},
    };
    static constexpr uint8_t kColorsB[11][4] = {
        {0, 0, 0, 0},     {255, 255, 255, 0}, {255, 255, 255, 255}, {255, 255, 255, 0},
        {0, 0, 0, 0},     {0, 0, 0, 255},     {0, 0, 0, 255},       {0, 0, 0, 255},
        {0, 0, 0, 255},   {0, 0, 0, 255},     {0, 0, 0, 255},
    };
    for (int i = 0; i < 11; ++i) {
        for (int c = 0; c < 4; ++c) {
            w.EmitF32(kColorsF[i][c]);
        }
    }
    for (int i = 0; i < 11; ++i) {
        for (int c = 0; c < 4; ++c) {
            w.EmitU8(kColorsB[i][c]);
        }
    }
    w.EmitU32(0u);

    // Rasterization: toggle back-face culling versus double-sided rendering on PICA reg 0x0040.
    const uint32_t cullMode = mat.doubleSided ? 3u : 1u;
    const uint32_t picaCull = mat.doubleSided ? 0u : 2u;
    w.EmitU32(0u);
    w.EmitU32(cullMode);
    w.EmitF32(0.0f);
    w.EmitU32(picaCull);
    w.EmitU32(0x00010040u);

    // DepthOperation: test and write for opaque, depth-test only for translucent materials.
    w.EmitU32(mat.translucent ? 1u : 3u);
    w.EmitU32(0x00000041u);
    w.EmitU32(0x00010107u);
    w.EmitU32(0x03000000u);
    w.EmitU32(0x00080126u);

    // BlendOperation: replace for opaque, standard SRC_ALPHA / ONE_MINUS_SRC_ALPHA for translucent.
    w.EmitU32(mat.translucent ? 1u : 0u);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(1.0f);
    w.EmitU32(0x00E40100u);
    w.EmitU32(0x803F0100u);
    w.EmitU32(mat.translucent ? 0x76760000u : 0x01010000u);
    w.EmitU32(0x00000000u);
    w.EmitU32(0xFF000000u);
    w.EmitU32(0x00000000u);

    // Disable stencil test and stencil write operations on all banner materials.
    w.EmitU32(mat.translucent ? 0x00000000u : 0xFF000000u);
    w.EmitU32(0x000D0105u);
    w.EmitU32(0x00000000u);
    w.EmitU32(0x000F0106u);

    // Single active UV channel followed by three TextureCoordinator blocks.
    w.EmitU32(1u);
    for (int tc = 0; tc < 3; ++tc) {
        const float scale = (tc == 0) ? 1.0f : 0.0f;
        w.EmitU32(0u);
        w.EmitU32(0u);
        w.EmitU32(0u);
        w.EmitU32(0u);
        w.EmitF32(scale);
        w.EmitF32(scale);
        w.EmitF32(0.0f);
        w.EmitF32(0.0f);
        w.EmitF32(0.0f);
        w.EmitU32(0u);
        EmitIdentity3x4(w);
    }

    const uint32_t texInfoLbl = w.AllocLabel();
    const uint32_t refTxobLbl = w.AllocLabel();
    const uint32_t samplerLbl = w.AllocLabel();
    const uint32_t shaderLbl = w.AllocLabel();
    const uint32_t fragLbl = w.AllocLabel();

    w.EmitRel(texInfoLbl);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitRel(shaderLbl);
    w.EmitRel(fragLbl);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);

    // Unique deterministic CRC32 state hashes keyed by material index, names, and state flags.
    char stateTag[96];
    std::snprintf(stateTag, sizeof(stateTag), "%u:%s:%s:%c%c%c%c", static_cast<unsigned int>(matIndex), matName,
                  texName, mat.translucent ? 't' : 'o', mat.doubleSided ? 'd' : 'b', mat.clampUv ? 'c' : 'r',
                  texIsEtc1 ? 'e' : 'n');
    w.EmitU32(Crc32Tagged(stateTag, ":shading"));
    w.EmitU32(Crc32Tagged(stateTag, ":shparam"));
    w.EmitU32(Crc32Tagged(stateTag, ":texcoord"));
    w.EmitU32(Crc32Tagged(stateTag, ":sampler"));
    w.EmitU32(0u);
    w.EmitU32(Crc32Tagged(stateTag, ":matcol"));
    w.EmitU32(Crc32Tagged(stateTag, ":rast"));
    w.EmitU32(Crc32Tagged(stateTag, ":fraglight"));
    w.EmitU32(0u);
    w.EmitU32(Crc32Tagged(stateTag, ":lutparam"));
    w.EmitU32(Crc32Tagged(stateTag, ":combiner"));
    w.EmitU32(Crc32Tagged(stateTag, ":alphatest"));
    w.EmitU32(Crc32Tagged(stateTag, ":fragop"));
    w.EmitU32(0u);

    // TexInfo (+0x2D8): PICA200 linear filter, ClampToEdge/Repeat, and ETC1 flag when compressed.
    w.Mark(texInfoLbl);
    w.EmitU32(0x80000000u);
    w.EmitU32(0u);
    w.EmitRel(refTxobLbl);
    w.EmitRel(samplerLbl);
    const uint32_t texParam = (mat.clampUv ? 0x00000006u : 0x00002206u) | (texIsEtc1 ? 0x00000020u : 0u);
    const uint32_t texCmds[15] = {
        0x00000000u, 0x0001008Eu, 0xFF000000u, 0x809F0081u, 0x00000000u,
        texParam,    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
        0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000038u,
    };
    for (int i = 0; i < 15; ++i) {
        w.EmitU32(texCmds[i]);
    }

    // ReferenceTexture TXOB (+0x324); the runtime texture pointer slot at +0x340 stays zero.
    w.Mark(refTxobLbl);
    w.EmitU32(0x20000004u);
    w.EmitTag4("TXOB");
    w.EmitU32(0x05000000u);
    w.EmitCStr(texName);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitCStr(texName);
    w.EmitU32(0u);

    // Standard TextureSampler block at +0x344 with linear minification and opaque black border.
    w.Mark(samplerLbl);
    w.EmitU32(0x80000000u);
    w.EmitRel(texInfoLbl);
    w.EmitU32(1u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitF32(1.0f);
    w.EmitU32(0u);

    // LinkedShader SHDR at +0x364 binds the HOME Menu built-in DefaultShader program.
    w.Mark(shaderLbl);
    w.EmitU32(0x80000001u);
    w.EmitTag4("SHDR");
    w.EmitU32(0x05000000u);
    w.EmitCStr("DefaultShader");
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitCStr("DefaultShader");
    w.EmitU32(0u);

    // FragmentShader (+0x384): TexEnv0 multiplies PrimaryColor by Texture0, TexEnv1..5 pass Previous.
    w.Mark(fragLbl);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(1.0f);
    for (int i = 0; i < 6; ++i) {
        w.EmitU32(0u);
    }
    w.EmitU32(0x000000CCu);
    w.EmitU32(0u);

    static constexpr uint32_t kTev0[7] = {
        0x0E300E30u, 0x804F00C0u, 0x00000000u, 0x00010001u, 0xFF000000u, 0x00000000u, 0x00000000u,
    };
    for (int i = 0; i < 7; ++i) {
        w.EmitU32(kTev0[i]);
    }
    static constexpr uint32_t kTevPassRegs[4] = {0x804F00C8u, 0x804F00D0u, 0x804F00D8u, 0x804F00F0u};
    for (int s = 0; s < 4; ++s) {
        w.EmitU32(0x0E1F0E1Fu);
        w.EmitU32(kTevPassRegs[s]);
        w.EmitU32(0u);
        w.EmitU32(0u);
        w.EmitU32(0xFF000000u);
        w.EmitU32(0u);
        w.EmitU32(0u);
    }
    w.EmitU32(0x0E1F0E1Fu);
    w.EmitU32(0x804F00F8u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0xFF000000u);
    w.EmitU32(0u);

    static constexpr uint32_t kFragTail[14] = {
        0x00000010u, 0x000F0104u, 0xFF000000u, 0x000F00FDu, 0x00000000u, 0x000200E0u, 0x00000400u,
        0x000201C3u, 0u,          0u,          0u,          0u,          0u,          0u,
    };
    for (int i = 0; i < 14; ++i) {
        w.EmitU32(kFragTail[i]);
    }
}

void EmitMesh(CgfxWriter &w, uint32_t label, const char *meshName, uint32_t shapeIndex, uint32_t matIndex,
              uint32_t ownerCmdlLabel, bool translucent)
{
    w.Mark(label);
    w.EmitU32(0x01000000u);
    w.EmitTag4("SOBJ");
    w.EmitU32(0u);
    w.EmitCStr(meshName);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(shapeIndex);
    w.EmitU32(matIndex);
    w.EmitRel(ownerCmdlLabel);
    w.EmitU8(1u);
    w.EmitU8(translucent ? 1u : 0u);
    w.EmitU16(0xFFFFu);
    for (int i = 0; i < 18; ++i) {
        w.EmitU32(0u);
    }
    w.EmitCStr("");
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
}

void EmitShape(CgfxWriter &w, uint32_t label, const char *meshName, const PortBannerMesh &mesh,
               const float bboxCenter[3], const float bboxSize[3])
{
    std::vector<uint8_t> ibuf;
    ibuf.reserve(static_cast<size_t>(mesh.indexCount) * 2u);
    for (uint32_t i = 0; i < mesh.indexCount; ++i) {
        AppendU16(ibuf, mesh.indices[i]);
    }

    float maxAbsPos = 0.0f;
    float maxAbsUv = 0.0f;
    for (uint32_t i = 0; i < mesh.vertexCount; ++i) {
        const PortBannerVertex &v = mesh.vertices[i];
        maxAbsPos = std::max(maxAbsPos, std::max(std::fabs(v.x), std::max(std::fabs(v.y), std::fabs(v.z))));
        maxAbsUv = std::max(maxAbsUv, std::max(std::fabs(v.u), std::fabs(v.v)));
    }
    const float posScale = (maxAbsPos <= 31.0f) ? (1.0f / 1024.0f) : (maxAbsPos / 32760.0f);
    const float uvScale = (maxAbsUv <= 15.0f) ? (1.0f / 2048.0f) : (maxAbsUv / 32760.0f);
    const float invPosScale = 1.0f / posScale;
    const float invUvScale = 1.0f / uvScale;

    // Pack 14-byte interleaved vertices (int16[3] pos, int16[2] uv, u8[4] rgba) with zero internal gaps.
    std::vector<uint8_t> vbuf;
    vbuf.reserve(static_cast<size_t>(mesh.vertexCount) * kCompactVertexStride);
    for (uint32_t i = 0; i < mesh.vertexCount; ++i) {
        const PortBannerVertex &v = mesh.vertices[i];
        AppendI16(vbuf, QuantizeI16(v.x, invPosScale));
        AppendI16(vbuf, QuantizeI16(v.y, invPosScale));
        AppendI16(vbuf, QuantizeI16(v.z, invPosScale));
        AppendI16(vbuf, QuantizeI16(v.u, invUvScale));
        AppendI16(vbuf, QuantizeI16(v.v, invUvScale));
        AppendU8(vbuf, v.r);
        AppendU8(vbuf, v.g);
        AppendU8(vbuf, v.b);
        AppendU8(vbuf, v.a);
    }

    const uint32_t ibufBytes = static_cast<uint32_t>(ibuf.size());
    const uint32_t vbufBytes = static_cast<uint32_t>(vbuf.size());
    const uint32_t iBlob = w.AddImagBlob(16u, std::move(ibuf));
    const uint32_t vBlob = w.AddImagBlob(16u, std::move(vbuf));

    const uint32_t obbLbl = w.AllocLabel();
    const uint32_t psetListLbl = w.AllocLabel();
    const uint32_t psetLbl = w.AllocLabel();
    const uint32_t bonesLbl = w.AllocLabel();
    const uint32_t primListLbl = w.AllocLabel();
    const uint32_t primLbl = w.AllocLabel();
    const uint32_t istListLbl = w.AllocLabel();
    const uint32_t bobjListLbl = w.AllocLabel();
    const uint32_t istLbl = w.AllocLabel();
    const uint32_t vattrListLbl = w.AllocLabel();
    const uint32_t interLbl = w.AllocLabel();
    const uint32_t slistLbl = w.AllocLabel();
    const uint32_t sposLbl = w.AllocLabel();
    const uint32_t scolLbl = w.AllocLabel();
    const uint32_t suvLbl = w.AllocLabel();

    w.Mark(label);
    w.EmitU32(0x10000001u);
    w.EmitTag4("SOBJ");
    w.EmitU32(0u);
    w.EmitCStr(meshName);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitRel(obbLbl);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitU32(1u);
    w.EmitRel(psetListLbl);
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitRel(vattrListLbl);
    w.EmitU32(0u);

    w.Mark(psetListLbl);
    w.EmitRel(psetLbl);
    w.Mark(vattrListLbl);
    w.EmitRel(interLbl);

    // OrientedBoundingBox at +0x4C stores mesh center, identity basis, and full axis extents.
    w.Mark(obbLbl);
    w.EmitU32(0x80000000u);
    w.EmitF32(bboxCenter[0]);
    w.EmitF32(bboxCenter[1]);
    w.EmitF32(bboxCenter[2]);
    w.EmitF32(1.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(1.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(0.0f);
    w.EmitF32(1.0f);
    w.EmitF32(bboxSize[0]);
    w.EmitF32(bboxSize[1]);
    w.EmitF32(bboxSize[2]);

    // PrimitiveSet with rigid skinning bound to root bone 0.
    w.Mark(psetLbl);
    w.EmitU32(1u);
    w.EmitRel(bonesLbl);
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitRel(primListLbl);
    w.Mark(bonesLbl);
    w.EmitU32(0u);
    w.Mark(primListLbl);
    w.EmitRel(primLbl);

    w.Mark(primLbl);
    w.EmitU32(1u);
    w.EmitRel(istListLbl);
    w.EmitU32(1u);
    w.EmitRel(bobjListLbl);
    w.Mark(istListLbl);
    w.EmitRel(istLbl);
    w.Mark(bobjListLbl);
    w.EmitU32(0u);

    // IndexStream using GL_UNSIGNED_SHORT (0x1403) triangles for meshes over 255 vertices.
    w.Mark(istLbl);
    w.EmitU32(kGlTypeUnsignedShort);
    w.EmitU8(0u);
    w.EmitU8(1u);
    w.EmitU16(0u);
    w.EmitU32(ibufBytes);
    w.EmitImag(iBlob);
    for (int i = 0; i < 7; ++i) {
        w.EmitU32(0u);
    }

    // InterleavedVertexStream with 14-byte stride and three streams: Position, TexCoord0, Color.
    w.Mark(interLbl);
    w.EmitU32(0x40000002u);
    w.EmitU32(0x15u);
    w.EmitU32(2u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(vbufBytes);
    w.EmitImag(vBlob);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(kCompactVertexStride);
    w.EmitU32(3u);
    w.EmitRel(slistLbl);
    w.Mark(slistLbl);
    w.EmitRel(sposLbl);
    w.EmitRel(suvLbl);
    w.EmitRel(scolLbl);

    auto emitStream = [&](uint32_t streamLbl, uint32_t usage, uint32_t glType, uint32_t elements, float scale,
                          uint32_t offset) {
        w.Mark(streamLbl);
        w.EmitU32(0x40000001u);
        w.EmitU32(usage);
        for (int i = 0; i < 7; ++i) {
            w.EmitU32(0u);
        }
        w.EmitU32(glType);
        w.EmitU32(elements);
        w.EmitF32(scale);
        w.EmitU32(offset);
    };

    emitStream(sposLbl, 0u, kGlTypeShort, 3u, posScale, 0u);
    emitStream(suvLbl, 4u, kGlTypeShort, 2u, uvScale, 6u);
    emitStream(scolLbl, 3u, kGlTypeUnsignedByte, 4u, 1.0f / 255.0f, 10u);
}

bool EmitSkeleton(CgfxWriter &w, uint32_t label, PortBannerResult *outError)
{
    const uint32_t boneDictLbl = w.AllocLabel();
    const uint32_t boneLbl = w.AllocLabel();

    w.Mark(label);
    w.EmitU32(0x02000000u);
    w.EmitTag4("SOBJ");
    w.EmitU32(0u);
    w.EmitCStr("");
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitRel(boneDictLbl);
    w.EmitRel(boneLbl);
    w.EmitU32(0u);
    w.EmitU32(2u);

    const char *boneName = "banner";
    if (!w.EmitDict(boneDictLbl, &boneName, &boneLbl, 1u, outError)) {
        return false;
    }

    // Root bone keeps identity TRS and billboard_mode=0 so HOME Menu spins the diorama.
    w.Mark(boneLbl);
    w.EmitCStr(boneName);
    w.EmitU32(0x0000019Fu);
    w.EmitI32(0);
    w.EmitI32(-1);
    for (int i = 0; i < 4; ++i) {
        w.EmitU32(0u);
    }
    w.EmitF32(1.0f);
    w.EmitF32(1.0f);
    w.EmitF32(1.0f);
    for (int i = 0; i < 6; ++i) {
        w.EmitF32(0.0f);
    }
    EmitIdentity3x4(w);
    EmitIdentity3x4(w);
    EmitIdentity3x4(w);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    return true;
}

bool EmitTxob(CgfxWriter &w, uint32_t label, const char *name, const PortBannerTexture &tex,
              bool (*shouldCancel)(void *) = nullptr, void *cancelUser = nullptr)
{
    TextureFormatInfo info = {};
    GetTextureFormatInfo(tex.format, info);
    std::vector<uint8_t> swizzled;
    if (!SwizzlePica200(tex.width, tex.height, tex.rgba, tex.format, swizzled, shouldCancel, cancelUser)) {
        return false;
    }
    const uint32_t swizzledBytes = static_cast<uint32_t>(swizzled.size());
    const uint32_t blobId = w.AddImagBlob(128u, std::move(swizzled));

    w.Mark(label);
    w.EmitU32(0x20000011u);
    w.EmitTag4("TXOB");
    w.EmitU32(0x05000000u);
    w.EmitCStr(name);
    w.EmitU32(0u);
    w.EmitU32(0u);
    // CTR CGFX stores height before width in both PixelBasedTexture and PixelBasedImage.
    w.EmitU32(tex.height);
    w.EmitU32(tex.width);
    w.EmitU32(info.glFormat);
    w.EmitU32(info.glType);
    w.EmitU32(1u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(info.hwFormat);
    w.EmitU32(4u);
    w.EmitU32(tex.height);
    w.EmitU32(tex.width);
    w.EmitU32(swizzledBytes);
    w.EmitImag(blobId);
    w.EmitU32(0u);
    w.EmitU32(info.bppBits);
    w.EmitU32(0u);
    w.EmitU32(0u);
    return true;
}

uint32_t Hash3Bytes(const uint8_t *p)
{
    const uint32_t v =
        static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16);
    return ((v * 2654435761u) >> 20) & kLz11HashMask;
}

void WriteUtf16LeField(uint8_t *dst, size_t maxCodeUnits, const char *utf8)
{
    if (utf8 == nullptr || maxCodeUnits == 0u) {
        return;
    }
    const size_t limit = maxCodeUnits - 1u;
    size_t outIdx = 0u;
    const uint8_t *p = reinterpret_cast<const uint8_t *>(utf8);
    while (*p != 0u && outIdx < limit) {
        uint32_t cp = 0u;
        if ((*p & 0x80u) == 0u) {
            cp = *p++;
        } else if ((*p & 0xE0u) == 0xC0u && p[1] != 0u) {
            cp = ((static_cast<uint32_t>(p[0]) & 0x1Fu) << 6) | (static_cast<uint32_t>(p[1]) & 0x3Fu);
            p += 2;
        } else if ((*p & 0xF0u) == 0xE0u && p[1] != 0u && p[2] != 0u) {
            cp = ((static_cast<uint32_t>(p[0]) & 0x0Fu) << 12) | ((static_cast<uint32_t>(p[1]) & 0x3Fu) << 6) |
                 (static_cast<uint32_t>(p[2]) & 0x3Fu);
            p += 3;
        } else if ((*p & 0xF8u) == 0xF0u && p[1] != 0u && p[2] != 0u && p[3] != 0u) {
            cp = ((static_cast<uint32_t>(p[0]) & 0x07u) << 18) | ((static_cast<uint32_t>(p[1]) & 0x3Fu) << 12) |
                 ((static_cast<uint32_t>(p[2]) & 0x3Fu) << 6) | (static_cast<uint32_t>(p[3]) & 0x3Fu);
            p += 4;
        } else {
            cp = '?';
            ++p;
        }
        if (cp > 0xFFFFu) {
            cp = '?';
        }
        PatchU16(dst + outIdx * 2u, static_cast<uint16_t>(cp));
        ++outIdx;
    }
}

void AreaScaleRgba(const uint8_t *src, uint16_t srcW, uint16_t srcH, uint16_t dstW, uint16_t dstH,
                   std::vector<uint8_t> &out)
{
    out.assign(static_cast<size_t>(dstW) * dstH * 4u, 0u);
    if (srcW == dstW && srcH == dstH) {
        std::memcpy(out.data(), src, out.size());
        return;
    }

    const uint64_t totalWeight = static_cast<uint64_t>(srcW) * static_cast<uint64_t>(srcH);
    for (uint32_t oy = 0; oy < dstH; ++oy) {
        const uint32_t yBegin = oy * srcH;
        const uint32_t yEnd = (oy + 1u) * srcH;
        const uint32_t syFirst = yBegin / dstH;
        const uint32_t syLast = (yEnd - 1u) / dstH;

        for (uint32_t ox = 0; ox < dstW; ++ox) {
            const uint32_t xBegin = ox * srcW;
            const uint32_t xEnd = (ox + 1u) * srcW;
            const uint32_t sxFirst = xBegin / dstW;
            const uint32_t sxLast = (xEnd - 1u) / dstW;

            uint64_t aSum = 0u;
            uint64_t rSum = 0u;
            uint64_t gSum = 0u;
            uint64_t bSum = 0u;

            for (uint32_t sy = syFirst; sy <= syLast; ++sy) {
                const uint32_t yLo = std::max(yBegin, sy * dstH);
                const uint32_t yHi = std::min(yEnd, (sy + 1u) * dstH);
                const uint64_t yw = static_cast<uint64_t>(yHi - yLo);
                const size_t rowOff = static_cast<size_t>(sy) * srcW * 4u;

                for (uint32_t sx = sxFirst; sx <= sxLast; ++sx) {
                    const uint32_t xLo = std::max(xBegin, sx * dstW);
                    const uint32_t xHi = std::min(xEnd, (sx + 1u) * dstW);
                    const uint64_t w = yw * static_cast<uint64_t>(xHi - xLo);
                    const size_t off = rowOff + static_cast<size_t>(sx) * 4u;
                    const uint64_t aw = static_cast<uint64_t>(src[off + 3]) * w;
                    aSum += aw;
                    rSum += static_cast<uint64_t>(src[off + 0]) * aw;
                    gSum += static_cast<uint64_t>(src[off + 1]) * aw;
                    bSum += static_cast<uint64_t>(src[off + 2]) * aw;
                }
            }

            const size_t dst = (static_cast<size_t>(oy) * dstW + ox) * 4u;
            if (aSum != 0u) {
                out[dst + 0] = static_cast<uint8_t>((2u * rSum + aSum) / (2u * aSum));
                out[dst + 1] = static_cast<uint8_t>((2u * gSum + aSum) / (2u * aSum));
                out[dst + 2] = static_cast<uint8_t>((2u * bSum + aSum) / (2u * aSum));
                out[dst + 3] = static_cast<uint8_t>((2u * aSum + totalWeight) / (2u * totalWeight));
            }
        }
    }
}

void EncodeSmdhIconRgb565(const uint8_t *rgba, uint16_t width, uint16_t height, uint8_t *dst)
{
    const uint32_t tilesX = width / 8u;
    const uint32_t tilesY = height / 8u;
    for (uint32_t ty = 0; ty < tilesY; ++ty) {
        for (uint32_t tx = 0; tx < tilesX; ++tx) {
            const size_t tileBase = static_cast<size_t>(ty * tilesX + tx) * 64u * 2u;
            for (uint32_t y = 0; y < 8u; ++y) {
                const size_t rowOff = static_cast<size_t>(ty * 8u + y) * width * 4u;
                for (uint32_t x = 0; x < 8u; ++x) {
                    const size_t src = rowOff + static_cast<size_t>(tx * 8u + x) * 4u;
                    const uint32_t a = rgba[src + 3];
                    const uint32_t r = (static_cast<uint32_t>(rgba[src + 0]) * a) / 255u;
                    const uint32_t g = (static_cast<uint32_t>(rgba[src + 1]) * a) / 255u;
                    const uint32_t b = (static_cast<uint32_t>(rgba[src + 2]) * a) / 255u;
                    const uint16_t rgb565 = static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
                    const size_t outOff = tileBase + static_cast<size_t>(kMortonLut[y * 8u + x]) * 2u;
                    PatchU16(dst + outOff, rgb565);
                }
            }
        }
    }
}

}  // namespace

bool PortBannerBuildPatriciaTrie(const char *const *names, uint32_t count,
                                 std::vector<PortBannerPatriciaNode> &outNodes, PortBannerResult *outError)
{
    outNodes.clear();
    if (count > 65534u || (count > 0u && names == nullptr)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    outNodes.reserve(static_cast<size_t>(count) + 1u);
    outNodes.push_back({-1, 0u, 0u, 0u});

    for (uint32_t i = 0; i < count; ++i) {
        if (names[i] == nullptr || names[i][0] == '\0') {
            outNodes.clear();
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        const char *key = names[i];
        const size_t keyLen = std::strlen(key);
        const uint16_t newIdx = static_cast<uint16_t>(outNodes.size());

        if (newIdx == 1u) {
            const int32_t refBit = HighestDiffBit(key, keyLen, "", 0u);
            outNodes[0].left = 1u;
            outNodes.push_back({refBit, 0u, 1u, 1u});
            continue;
        }

        // Descend along strictly decreasing reference bits to locate the closest existing leaf.
        uint32_t cur = outNodes[0].left;
        int32_t prevBit = 0x7FFFFFFF;
        while (cur != 0u && outNodes[cur].refBit < prevBit) {
            prevBit = outNodes[cur].refBit;
            cur = NameBit(key, keyLen, prevBit) ? outNodes[cur].right : outNodes[cur].left;
        }

        const char *targetKey = (cur == 0u) ? "" : names[outNodes[cur].nameIndex - 1u];
        const size_t targetLen = (cur == 0u) ? 0u : std::strlen(targetKey);
        const int32_t diffBit = HighestDiffBit(key, keyLen, targetKey, targetLen);
        if (diffBit < 0) {
            outNodes.clear();
            return SetResult(outError, PORT_BANNER_CGFX_ERR_DUPLICATE_NAME);
        }

        // Re-descend from the root to insert just above the first node below diffBit.
        uint32_t parent = 0u;
        uint32_t child = outNodes[0].left;
        int32_t parentBit = 0x7FFFFFFF;
        while (child != 0u && outNodes[child].refBit < parentBit && outNodes[child].refBit > diffBit) {
            parent = child;
            parentBit = outNodes[child].refBit;
            child = NameBit(key, keyLen, parentBit) ? outNodes[child].right : outNodes[child].left;
        }

        const int newBit = NameBit(key, keyLen, diffBit);
        const uint16_t left = newBit ? static_cast<uint16_t>(child) : newIdx;
        const uint16_t right = newBit ? newIdx : static_cast<uint16_t>(child);
        outNodes.push_back({diffBit, left, right, i + 1u});

        if (parent == 0u) {
            outNodes[0].left = newIdx;
        } else if (NameBit(key, keyLen, outNodes[parent].refBit)) {
            outNodes[parent].right = newIdx;
        } else {
            outNodes[parent].left = newIdx;
        }
    }

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

uint32_t PortBannerLookupPatriciaTrie(const PortBannerPatriciaNode *nodes, uint32_t nodeCount,
                                      const char *const *names, uint32_t nameCount, const char *key)
{
    if (nodes == nullptr || names == nullptr || key == nullptr || nodeCount <= 1u) {
        return 0u;
    }
    const size_t keyLen = std::strlen(key);
    uint32_t cur = nodes[0].left;
    int32_t prevBit = 0x7FFFFFFF;
    while (cur != 0u && cur < nodeCount && nodes[cur].refBit < prevBit) {
        prevBit = nodes[cur].refBit;
        cur = NameBit(key, keyLen, prevBit) ? nodes[cur].right : nodes[cur].left;
    }
    if (cur == 0u || cur >= nodeCount) {
        return 0u;
    }
    const uint32_t nameIdx = nodes[cur].nameIndex;
    if (nameIdx == 0u || nameIdx > nameCount || names[nameIdx - 1u] == nullptr) {
        return 0u;
    }
    return (std::strcmp(names[nameIdx - 1u], key) == 0) ? cur : 0u;
}

bool PortBannerComputeSceneBounds(const PortBannerScene &scene, float outCenter[3], float outSize[3],
                                  PortBannerResult *outError)
{
    if (outCenter == nullptr || outSize == nullptr || scene.meshes == nullptr || scene.meshCount == 0u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    bool initialized = false;
    float minP[3] = {0.0f, 0.0f, 0.0f};
    float maxP[3] = {0.0f, 0.0f, 0.0f};

    for (uint32_t m = 0; m < scene.meshCount; ++m) {
        const PortBannerMesh &mesh = scene.meshes[m];
        if (mesh.vertices == nullptr || mesh.vertexCount == 0u || mesh.vertexCount > PORT_BANNER_MAX_VERTICES) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        for (uint32_t v = 0; v < mesh.vertexCount; ++v) {
            const PortBannerVertex &vert = mesh.vertices[v];
            if (!std::isfinite(vert.x) || !std::isfinite(vert.y) || !std::isfinite(vert.z)) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
            }
            const float p[3] = {vert.x, vert.y, vert.z};
            if (!initialized) {
                for (int k = 0; k < 3; ++k) {
                    minP[k] = maxP[k] = p[k];
                }
                initialized = true;
            } else {
                for (int k = 0; k < 3; ++k) {
                    if (p[k] < minP[k]) {
                        minP[k] = p[k];
                    }
                    if (p[k] > maxP[k]) {
                        maxP[k] = p[k];
                    }
                }
            }
        }
    }

    for (int k = 0; k < 3; ++k) {
        outCenter[k] = 0.5f * (minP[k] + maxP[k]);
        outSize[k] = maxP[k] - minP[k];
    }
    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerBuildCgfxCancelable(const PortBannerScene &scene, std::vector<uint8_t> &outCgfx,
                                   PortBannerResult *outError, bool (*shouldCancel)(void *), void *cancelUser)
{
    outCgfx.clear();
    if (scene.textures == nullptr || scene.textureCount == 0u || scene.materials == nullptr ||
        scene.materialCount == 0u || scene.meshes == nullptr || scene.meshCount == 0u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    // Copy bounded names into null-terminated fixed buffers for safe C-string handling.
    struct FixedName {
        char text[PORT_BANNER_NAME_CAPACITY + 1u];
    };

    uint64_t estimatedImagBytes = 0u;
    std::vector<FixedName> texNames(scene.textureCount);
    std::vector<const char *> texNamePtrs(scene.textureCount);
    for (uint32_t i = 0; i < scene.textureCount; ++i) {
        const PortBannerTexture &tex = scene.textures[i];
        TextureFormatInfo info = {};
        if (!GetTextureFormatInfo(tex.format, info) || tex.rgba == nullptr) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        if (!IsPowerOfTwoDim(tex.width) || !IsPowerOfTwoDim(tex.height)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_BAD_TEXTURE_DIM);
        }
        estimatedImagBytes += ComputeTextureDataBytes(tex.width, tex.height, tex.format);
        const size_t len = BoundedStrLen(tex.name, PORT_BANNER_NAME_CAPACITY);
        if (len == 0u) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        std::memcpy(texNames[i].text, tex.name, len);
        texNames[i].text[len] = '\0';
        texNamePtrs[i] = texNames[i].text;
        for (uint32_t j = 0; j < i; ++j) {
            if (std::strcmp(texNamePtrs[i], texNamePtrs[j]) == 0) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_DUPLICATE_NAME);
            }
        }
    }

    std::vector<FixedName> matNames(scene.materialCount);
    std::vector<const char *> matNamePtrs(scene.materialCount);
    for (uint32_t i = 0; i < scene.materialCount; ++i) {
        const PortBannerMaterial &mat = scene.materials[i];
        if (mat.textureIndex >= scene.textureCount) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_BAD_INDEX);
        }
        const size_t len = BoundedStrLen(mat.name, PORT_BANNER_NAME_CAPACITY);
        if (len == 0u) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        std::memcpy(matNames[i].text, mat.name, len);
        matNames[i].text[len] = '\0';
        matNamePtrs[i] = matNames[i].text;
        for (uint32_t j = 0; j < i; ++j) {
            if (std::strcmp(matNamePtrs[i], matNamePtrs[j]) == 0) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_DUPLICATE_NAME);
            }
        }
    }

    struct MeshBounds {
        float center[3];
        float size[3];
    };
    std::vector<FixedName> meshNames(scene.meshCount);
    std::vector<MeshBounds> meshBounds(scene.meshCount);
    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        const PortBannerMesh &mesh = scene.meshes[i];
        if (mesh.materialIndex >= scene.materialCount || mesh.vertices == nullptr || mesh.vertexCount == 0u ||
            mesh.vertexCount > PORT_BANNER_MAX_VERTICES || mesh.indices == nullptr || mesh.indexCount == 0u ||
            (mesh.indexCount % 3u) != 0u) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_BAD_INDEX);
        }
        const size_t len = BoundedStrLen(mesh.name, PORT_BANNER_NAME_CAPACITY);
        if (len > 0u) {
            std::memcpy(meshNames[i].text, mesh.name, len);
        }
        meshNames[i].text[len] = '\0';

        float minP[3] = {mesh.vertices[0].x, mesh.vertices[0].y, mesh.vertices[0].z};
        float maxP[3] = {mesh.vertices[0].x, mesh.vertices[0].y, mesh.vertices[0].z};
        for (uint32_t v = 0; v < mesh.vertexCount; ++v) {
            const PortBannerVertex &vert = mesh.vertices[v];
            if (!std::isfinite(vert.x) || !std::isfinite(vert.y) || !std::isfinite(vert.z) ||
                !std::isfinite(vert.u) || !std::isfinite(vert.v)) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
            }
            const float p[3] = {vert.x, vert.y, vert.z};
            for (int k = 0; k < 3; ++k) {
                if (p[k] < minP[k]) {
                    minP[k] = p[k];
                }
                if (p[k] > maxP[k]) {
                    maxP[k] = p[k];
                }
            }
        }
        for (uint32_t idx = 0; idx < mesh.indexCount; ++idx) {
            if (mesh.indices[idx] >= mesh.vertexCount) {
                return SetResult(outError, PORT_BANNER_CGFX_ERR_BAD_INDEX);
            }
        }
        for (int k = 0; k < 3; ++k) {
            meshBounds[i].center[k] = 0.5f * (minP[k] + maxP[k]);
            meshBounds[i].size[k] = maxP[k] - minP[k];
        }
        estimatedImagBytes += static_cast<uint64_t>(mesh.vertexCount) * kCompactVertexStride +
                              static_cast<uint64_t>(mesh.indexCount) * sizeof(uint16_t);
    }
    if (estimatedImagBytes > PORT_BANNER_MAX_CGFX_BYTES) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_TOO_LARGE);
    }

    CgfxWriter w;
    const uint32_t dictModelsLbl = w.AllocLabel();
    const uint32_t dictTexturesLbl = w.AllocLabel();
    const uint32_t cmdlLbl = w.AllocLabel();
    const uint32_t meshListLbl = w.AllocLabel();
    const uint32_t shapeListLbl = w.AllocLabel();
    const uint32_t matDictLbl = w.AllocLabel();
    const uint32_t skeletonLbl = w.AllocLabel();

    std::vector<uint32_t> txobLabels(scene.textureCount);
    for (uint32_t i = 0; i < scene.textureCount; ++i) {
        txobLabels[i] = w.AllocLabel();
    }
    std::vector<uint32_t> mtobLabels(scene.materialCount);
    for (uint32_t i = 0; i < scene.materialCount; ++i) {
        mtobLabels[i] = w.AllocLabel();
    }
    std::vector<uint32_t> meshLabels(scene.meshCount);
    std::vector<uint32_t> shapeLabels(scene.meshCount);
    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        meshLabels[i] = w.AllocLabel();
        shapeLabels[i] = w.AllocLabel();
    }

    // Emit the 20-byte CGFX file header declaring two sections: DATA and IMAG.
    w.EmitTag4("CGFX");
    w.EmitU16(0xFEFFu);
    w.EmitU16(0x0014u);
    w.EmitU32(0x05000000u);
    w.EmitU32(0u);
    w.EmitU32(2u);

    // DATA header (0x80 bytes) with Models slot 0, Textures slot 1, and 13 unused slots.
    w.EmitTag4("DATA");
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitRel(dictModelsLbl);
    w.EmitU32(scene.textureCount);
    w.EmitRel(dictTexturesLbl);
    for (int slot = 0; slot < 13; ++slot) {
        w.EmitU32(0u);
        w.EmitU32(0u);
    }

    const char *modelName = "COMMON";
    if (!w.EmitDict(dictModelsLbl, &modelName, &cmdlLbl, 1u, outError)) {
        return false;
    }
    if (!w.EmitDict(dictTexturesLbl, texNamePtrs.data(), txobLabels.data(), scene.textureCount, outError)) {
        return false;
    }

    // Emit the 0xE4-byte CMDLWithSkeleton root model linking meshes, materials, shapes, and skeleton.
    w.Mark(cmdlLbl);
    w.EmitU32(0x40000092u);
    w.EmitTag4("CMDL");
    w.EmitU32(0x07000000u);
    w.EmitCStr("COMMON");
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitU32(1u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitF32(1.0f);
    w.EmitF32(1.0f);
    w.EmitF32(1.0f);
    for (int i = 0; i < 6; ++i) {
        w.EmitF32(0.0f);
    }
    EmitIdentity3x4(w);
    EmitIdentity3x4(w);
    w.EmitU32(scene.meshCount);
    w.EmitRel(meshListLbl);
    w.EmitU32(scene.materialCount);
    w.EmitRel(matDictLbl);
    w.EmitU32(scene.meshCount);
    w.EmitRel(shapeListLbl);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitU32(1u);
    w.EmitU32(0u);
    w.EmitU32(0u);
    w.EmitRel(skeletonLbl);

    w.Mark(meshListLbl);
    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        w.EmitRel(meshLabels[i]);
    }
    w.Mark(shapeListLbl);
    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        w.EmitRel(shapeLabels[i]);
    }
    if (!w.EmitDict(matDictLbl, matNamePtrs.data(), mtobLabels.data(), scene.materialCount, outError)) {
        return false;
    }

    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        if (shouldCancel && shouldCancel(cancelUser)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        const uint16_t matIdx = scene.meshes[i].materialIndex;
        EmitMesh(w, meshLabels[i], meshNames[i].text, i, matIdx, cmdlLbl, scene.materials[matIdx].translucent);
    }
    for (uint32_t i = 0; i < scene.materialCount; ++i) {
        if (shouldCancel && shouldCancel(cancelUser)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        const PortBannerMaterial &mat = scene.materials[i];
        const bool isEtc1 = scene.textures[mat.textureIndex].format == PORT_BANNER_TEX_ETC1;
        EmitMtob(w, mtobLabels[i], i, matNamePtrs[i], texNamePtrs[mat.textureIndex], mat, isEtc1);
    }
    for (uint32_t i = 0; i < scene.meshCount; ++i) {
        if (shouldCancel && shouldCancel(cancelUser)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        EmitShape(w, shapeLabels[i], meshNames[i].text, scene.meshes[i], meshBounds[i].center, meshBounds[i].size);
    }
    if (!EmitSkeleton(w, skeletonLbl, outError)) {
        return false;
    }
    for (uint32_t i = 0; i < scene.textureCount; ++i) {
        if (shouldCancel && shouldCancel(cancelUser)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
        if (!EmitTxob(w, txobLabels[i], texNamePtrs[i], scene.textures[i], shouldCancel, cancelUser)) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
        }
    }

    if (shouldCancel && shouldCancel(cancelUser)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }
    return w.Finalize(outCgfx, outError);
}

bool PortBannerBuildCgfx(const PortBannerScene &scene, std::vector<uint8_t> &outCgfx, PortBannerResult *outError)
{
    return PortBannerBuildCgfxCancelable(scene, outCgfx, outError, nullptr, nullptr);
}

bool PortBannerLz11Compress(const uint8_t *input, size_t inputSize, std::vector<uint8_t> &outCompressed,
                            PortBannerResult *outError)
{
    outCompressed.clear();
    if (inputSize > 0u && input == nullptr) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }
    if (inputSize > 0xFFFFFFFFu) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_TOO_LARGE);
    }

    outCompressed.reserve(inputSize / 2u + 16u);
    if (inputSize > 0u && inputSize < (1u << 24)) {
        AppendU32(outCompressed, 0x11u | (static_cast<uint32_t>(inputSize) << 8));
    } else {
        AppendU32(outCompressed, 0x11u);
        AppendU32(outCompressed, static_cast<uint32_t>(inputSize));
    }
    if (inputSize == 0u) {
        return SetResult(outError, PORT_BANNER_CGFX_OK);
    }

    // Bounded 32 KiB hash table and circular chain buffer for fast ARM11 matching.
    std::vector<int32_t> scratch(kLz11HashSize + kLz11WindowSize, -1);
    int32_t *const head = scratch.data();
    int32_t *const prev = scratch.data() + kLz11HashSize;

    auto insertHash = [&](size_t p) {
        const uint32_t h = Hash3Bytes(input + p);
        prev[p & kLz11WindowMask] = head[h];
        head[h] = static_cast<int32_t>(p);
    };

    size_t pos = 0u;
    while (pos < inputSize) {
        const size_t flagPos = outCompressed.size();
        outCompressed.push_back(0u);
        uint8_t flags = 0u;

        for (int bit = 7; bit >= 0 && pos < inputSize; --bit) {
            size_t bestLen = 0u;
            size_t bestDisp = 0u;

            if (pos + 3u <= inputSize) {
                const size_t maxLen = std::min(static_cast<size_t>(kLz11MaxMatchLen), inputSize - pos);
                const int32_t minPos =
                    (pos > kLz11WindowSize) ? static_cast<int32_t>(pos - kLz11WindowSize) : 0;
                const uint32_t h = Hash3Bytes(input + pos);
                int32_t cand = head[h];

                for (uint32_t steps = 0u; cand >= minPos && steps < 32u; ++steps) {
                    if (bestLen < 3u || input[static_cast<size_t>(cand) + bestLen] == input[pos + bestLen]) {
                        if (input[cand] == input[pos] && input[cand + 1] == input[pos + 1] &&
                            input[cand + 2] == input[pos + 2]) {
                            size_t mlen = 3u;
                            while (mlen < maxLen && input[static_cast<size_t>(cand) + mlen] == input[pos + mlen]) {
                                ++mlen;
                            }
                            if (mlen > bestLen) {
                                bestLen = mlen;
                                bestDisp = pos - static_cast<size_t>(cand);
                                if (bestLen == maxLen || bestLen >= 128u) {
                                    break;
                                }
                            }
                        }
                    }
                    const int32_t nextCand = prev[static_cast<size_t>(cand) & kLz11WindowMask];
                    if (nextCand >= cand) {
                        break;
                    }
                    cand = nextCand;
                }
            }

            if (bestLen >= 3u) {
                flags = static_cast<uint8_t>(flags | (1u << bit));
                const uint32_t disp = static_cast<uint32_t>(bestDisp - 1u);
                if (bestLen <= 0x10u) {
                    const uint32_t ln = static_cast<uint32_t>(bestLen - 1u);
                    outCompressed.push_back(static_cast<uint8_t>((ln << 4) | (disp >> 8)));
                    outCompressed.push_back(static_cast<uint8_t>(disp & 0xFFu));
                } else if (bestLen <= 0x110u) {
                    const uint32_t ln = static_cast<uint32_t>(bestLen - 0x11u);
                    outCompressed.push_back(static_cast<uint8_t>(ln >> 4));
                    outCompressed.push_back(static_cast<uint8_t>(((ln & 0xFu) << 4) | (disp >> 8)));
                    outCompressed.push_back(static_cast<uint8_t>(disp & 0xFFu));
                } else {
                    const uint32_t ln = static_cast<uint32_t>(bestLen - 0x111u);
                    outCompressed.push_back(static_cast<uint8_t>(0x10u | (ln >> 12)));
                    outCompressed.push_back(static_cast<uint8_t>((ln >> 4) & 0xFFu));
                    outCompressed.push_back(static_cast<uint8_t>(((ln & 0xFu) << 4) | (disp >> 8)));
                    outCompressed.push_back(static_cast<uint8_t>(disp & 0xFFu));
                }

                const size_t endPos = pos + bestLen;
                const size_t insertLimit = (inputSize >= 2u) ? std::min(endPos, inputSize - 2u) : 0u;
                size_t p = pos;
                if (bestLen > 128u && pos + 3u <= inputSize) {
                    insertHash(pos);
                    p = (endPos > 64u) ? (endPos - 64u) : (pos + 1u);
                }
                for (; p < insertLimit; ++p) {
                    insertHash(p);
                }
                pos = endPos;
            } else {
                outCompressed.push_back(input[pos]);
                if (pos + 3u <= inputSize) {
                    insertHash(pos);
                }
                ++pos;
            }
        }
        outCompressed[flagPos] = flags;
    }

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerLz11Decompress(const uint8_t *input, size_t inputSize, std::vector<uint8_t> &outRaw,
                              PortBannerResult *outError)
{
    outRaw.clear();
    if (input == nullptr || inputSize < 4u || input[0] != 0x11u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
    }

    uint32_t uncompressedLen = static_cast<uint32_t>(input[1]) | (static_cast<uint32_t>(input[2]) << 8) |
                               (static_cast<uint32_t>(input[3]) << 16);
    size_t pos = 4u;
    if (uncompressedLen == 0u) {
        if (inputSize < 8u) {
            return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
        }
        uncompressedLen = ReadU32LE(input + 4u);
        pos = 8u;
    }

    if (uncompressedLen > 16u * 1024u * 1024u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
    }
    outRaw.reserve(uncompressedLen);

    while (outRaw.size() < uncompressedLen) {
        if (pos >= inputSize) {
            outRaw.clear();
            return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
        }
        const uint8_t flags = input[pos++];
        for (int bit = 7; bit >= 0 && outRaw.size() < uncompressedLen; --bit) {
            if ((flags & (1u << bit)) == 0u) {
                if (pos >= inputSize) {
                    outRaw.clear();
                    return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                }
                outRaw.push_back(input[pos++]);
            } else {
                if (pos >= inputSize) {
                    outRaw.clear();
                    return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                }
                const uint8_t b0 = input[pos++];
                const uint32_t ind = b0 >> 4;
                uint32_t length = 0u;
                uint32_t disp = 0u;
                if (ind == 0u) {
                    if (pos + 2u > inputSize) {
                        outRaw.clear();
                        return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                    }
                    const uint8_t b1 = input[pos++];
                    const uint8_t b2 = input[pos++];
                    length = (((static_cast<uint32_t>(b0) & 0xFu) << 4) | (b1 >> 4)) + 0x11u;
                    disp = (((static_cast<uint32_t>(b1) & 0xFu) << 8) | b2) + 1u;
                } else if (ind == 1u) {
                    if (pos + 3u > inputSize) {
                        outRaw.clear();
                        return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                    }
                    const uint8_t b1 = input[pos++];
                    const uint8_t b2 = input[pos++];
                    const uint8_t b3 = input[pos++];
                    length = (((static_cast<uint32_t>(b0) & 0xFu) << 12) | (static_cast<uint32_t>(b1) << 4) |
                              (b2 >> 4)) +
                             0x111u;
                    disp = (((static_cast<uint32_t>(b2) & 0xFu) << 8) | b3) + 1u;
                } else {
                    if (pos >= inputSize) {
                        outRaw.clear();
                        return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                    }
                    const uint8_t b1 = input[pos++];
                    length = ind + 1u;
                    disp = (((static_cast<uint32_t>(b0) & 0xFu) << 8) | b1) + 1u;
                }

                if (disp == 0u || disp > outRaw.size()) {
                    outRaw.clear();
                    return SetResult(outError, PORT_BANNER_CGFX_ERR_CORRUPT_STREAM);
                }
                for (uint32_t i = 0; i < length && outRaw.size() < uncompressedLen; ++i) {
                    const uint8_t byteVal = outRaw[outRaw.size() - disp];
                    outRaw.push_back(byteVal);
                }
            }
        }
    }

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerBuildCwav(const int16_t *pcmInterleaved, uint32_t samplesPerChannel, uint32_t channels,
                         uint32_t sampleRate, std::vector<uint8_t> &outCwav, PortBannerResult *outError)
{
    outCwav.clear();
    if (pcmInterleaved == nullptr || samplesPerChannel == 0u || (channels != 1u && channels != 2u) ||
        sampleRate == 0u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }
    if (static_cast<uint64_t>(samplesPerChannel) > static_cast<uint64_t>(sampleRate) * 3u ||
        static_cast<uint64_t>(samplesPerChannel) >
            (static_cast<uint64_t>(0xFFFFFFFFu) - 0x100u) / (2u * channels)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_AUDIO_TOO_LONG);
    }

    const uint32_t chRawBytes = samplesPerChannel * 2u;
    const uint32_t chPaddedBytes = (chRawBytes + 3u) & ~3u;

    std::vector<uint8_t> info;
    info.reserve(0x60u);
    AppendTag4(info, "INFO");
    AppendU32(info, 0u);
    // PCM16 encoding=1, non-looping clip, loopEnd=samplesPerChannel.
    AppendU8(info, 1u);
    AppendU8(info, 0u);
    AppendU16(info, 0u);
    AppendU32(info, sampleRate);
    AppendU32(info, 0u);
    AppendU32(info, samplesPerChannel);
    AppendU32(info, 0u);
    AppendU32(info, channels);

    const uint32_t firstChInfoRel = 4u + channels * 8u;
    for (uint32_t ch = 0; ch < channels; ++ch) {
        AppendU16(info, 0x7100u);
        AppendU16(info, 0u);
        AppendU32(info, firstChInfoRel + ch * 20u);
    }

    uint32_t sampleCursor = 0x18u;
    for (uint32_t ch = 0; ch < channels; ++ch) {
        AppendU16(info, 0x1F00u);
        AppendU16(info, 0u);
        AppendU32(info, sampleCursor);
        AppendU16(info, 0x0000u);
        AppendU16(info, 0u);
        AppendI32(info, -1);
        AppendI32(info, 0);
        sampleCursor += chPaddedBytes;
    }

    const uint32_t infoRem = static_cast<uint32_t>(info.size()) % 32u;
    if (infoRem != 0u) {
        info.insert(info.end(), 32u - infoRem, 0u);
    }
    const uint32_t infoSize = static_cast<uint32_t>(info.size());
    PatchU32(info.data() + 4u, infoSize);

    const uint32_t dataSize = 8u + 0x18u + channels * chPaddedBytes;
    const uint32_t infoOff = 0x40u;
    const uint32_t dataOff = infoOff + infoSize;
    const uint32_t totalSize = dataOff + dataSize;

    outCwav.resize(totalSize, 0u);
    std::memcpy(outCwav.data(), "CWAV", 4u);
    PatchU16(outCwav.data() + 0x04u, 0xFEFFu);
    PatchU16(outCwav.data() + 0x06u, 0x0040u);
    PatchU32(outCwav.data() + 0x08u, 0x02010000u);
    PatchU32(outCwav.data() + 0x0Cu, totalSize);
    PatchU16(outCwav.data() + 0x10u, 2u);
    PatchU16(outCwav.data() + 0x12u, 0u);

    PatchU16(outCwav.data() + 0x14u, 0x7000u);
    PatchU16(outCwav.data() + 0x16u, 0u);
    PatchU32(outCwav.data() + 0x18u, infoOff);
    PatchU32(outCwav.data() + 0x1Cu, infoSize);

    PatchU16(outCwav.data() + 0x20u, 0x7001u);
    PatchU16(outCwav.data() + 0x22u, 0u);
    PatchU32(outCwav.data() + 0x24u, dataOff);
    PatchU32(outCwav.data() + 0x28u, dataSize);

    std::memcpy(outCwav.data() + infoOff, info.data(), infoSize);

    uint8_t *dataPtr = outCwav.data() + dataOff;
    std::memcpy(dataPtr, "DATA", 4u);
    PatchU32(dataPtr + 4u, dataSize);

    for (uint32_t ch = 0; ch < channels; ++ch) {
        uint8_t *chDst = dataPtr + 8u + 0x18u + ch * chPaddedBytes;
        for (uint32_t s = 0; s < samplesPerChannel; ++s) {
            // Force first and last endpoint samples to zero so HOME Menu never clicks.
            int16_t sample = (s == 0u || s + 1u == samplesPerChannel)
                                 ? static_cast<int16_t>(0)
                                 : pcmInterleaved[static_cast<size_t>(s) * channels + ch];
            PatchU16(chDst + s * 2u, static_cast<uint16_t>(sample));
        }
    }

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerBuildCbmd(const uint8_t *cgfxData, size_t cgfxSize, const uint8_t *cwavData, size_t cwavSize,
                         std::vector<uint8_t> &outCbmd, PortBannerResult *outError)
{
    outCbmd.clear();
    if (cgfxData == nullptr || cgfxSize < 4u || std::memcmp(cgfxData, "CGFX", 4u) != 0) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }
    if (cgfxSize > PORT_BANNER_MAX_CGFX_BYTES) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_TOO_LARGE);
    }
    if (cwavSize > 0u && (cwavData == nullptr || cwavSize < 4u || std::memcmp(cwavData, "CWAV", 4u) != 0)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    std::vector<uint8_t> compressed;
    if (!PortBannerLz11Compress(cgfxData, cgfxSize, compressed, outError)) {
        return false;
    }

    const uint32_t cgfxOff = 0x88u;
    const uint32_t pad = (cwavSize > 0u) ? ((16u - ((cgfxOff + static_cast<uint32_t>(compressed.size())) % 16u)) % 16u)
                                         : 0u;
    const uint32_t cwavOff = (cwavSize > 0u) ? (cgfxOff + static_cast<uint32_t>(compressed.size()) + pad) : 0u;
    const size_t totalSize = cgfxOff + compressed.size() + pad + cwavSize;

    outCbmd.assign(totalSize, 0u);
    std::memcpy(outCbmd.data(), "CBMD", 4u);
    PatchU32(outCbmd.data() + 0x08u, cgfxOff);
    PatchU32(outCbmd.data() + 0x84u, cwavOff);
    std::memcpy(outCbmd.data() + cgfxOff, compressed.data(), compressed.size());
    if (cwavSize > 0u) {
        std::memcpy(outCbmd.data() + cwavOff, cwavData, cwavSize);
    }

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerBuildSceneCbmdCancelable(const PortBannerScene &scene, std::vector<uint8_t> &outCbmd,
                                        PortBannerResult *outError, bool (*shouldCancel)(void *), void *cancelUser)
{
    outCbmd.clear();
    if (shouldCancel && shouldCancel(cancelUser)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }
    std::vector<uint8_t> cgfx;
    if (!PortBannerBuildCgfxCancelable(scene, cgfx, outError, shouldCancel, cancelUser)) {
        return false;
    }
    if (shouldCancel && shouldCancel(cancelUser)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    std::vector<uint8_t> cwav;
    if (scene.audioPcmStereo != nullptr && scene.audioSampleCountPerChannel > 0u) {
        const uint32_t rate =
            (scene.audioSampleRate != 0u) ? scene.audioSampleRate : PORT_BANNER_AUDIO_SAMPLE_RATE;
        if (!PortBannerBuildCwav(scene.audioPcmStereo, scene.audioSampleCountPerChannel, 2u, rate, cwav, outError)) {
            return false;
        }
    }
    if (shouldCancel && shouldCancel(cancelUser)) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    return PortBannerBuildCbmd(cgfx.data(), cgfx.size(), cwav.empty() ? nullptr : cwav.data(), cwav.size(), outCbmd,
                               outError);
}

bool PortBannerBuildSceneCbmd(const PortBannerScene &scene, std::vector<uint8_t> &outCbmd,
                              PortBannerResult *outError)
{
    return PortBannerBuildSceneCbmdCancelable(scene, outCbmd, outError, nullptr, nullptr);
}

bool PortBannerBuildSmdh(const char *shortTitle, const char *longTitle, const char *publisher,
                         const uint8_t *iconRgba, uint16_t iconWidth, uint16_t iconHeight,
                         uint8_t outSmdh[PORT_BANNER_SMDH_BYTES], PortBannerResult *outError)
{
    if (outSmdh == nullptr || iconRgba == nullptr || iconWidth == 0u || iconHeight == 0u) {
        return SetResult(outError, PORT_BANNER_CGFX_ERR_INVALID_ARG);
    }

    const char *sTitle = (shortTitle != nullptr) ? shortTitle : PORT_BANNER_DEFAULT_SHORT_TITLE;
    const char *lTitle = (longTitle != nullptr) ? longTitle : PORT_BANNER_DEFAULT_LONG_TITLE;
    const char *pub = (publisher != nullptr) ? publisher : PORT_BANNER_DEFAULT_PUBLISHER;

    std::memset(outSmdh, 0, PORT_BANNER_SMDH_BYTES);
    std::memcpy(outSmdh, "SMDH", 4u);

    for (uint32_t lang = 0; lang < 16u; ++lang) {
        uint8_t *entry = outSmdh + 0x0008u + lang * 0x0200u;
        WriteUtf16LeField(entry + 0x000u, 64u, sTitle);
        WriteUtf16LeField(entry + 0x080u, 128u, lTitle);
        WriteUtf16LeField(entry + 0x180u, 64u, pub);
    }

    // Application Settings block (0x2008..0x2037): region-free and 3D HOME Menu flags.
    PatchU32(outSmdh + 0x2018u, kSmdhRegionFree);
    PatchU32(outSmdh + 0x2028u, kSmdhDefaultFlags);

    std::vector<uint8_t> smallRgba;
    std::vector<uint8_t> largeRgba;
    AreaScaleRgba(iconRgba, iconWidth, iconHeight, 24u, 24u, smallRgba);
    AreaScaleRgba(iconRgba, iconWidth, iconHeight, 48u, 48u, largeRgba);

    EncodeSmdhIconRgb565(smallRgba.data(), 24u, 24u, outSmdh + 0x2040u);
    EncodeSmdhIconRgb565(largeRgba.data(), 48u, 48u, outSmdh + 0x24C0u);

    return SetResult(outError, PORT_BANNER_CGFX_OK);
}

bool PortBannerBuildSmdh(const char *shortTitle, const char *longTitle, const char *publisher,
                         const uint8_t *iconRgba, uint16_t iconWidth, uint16_t iconHeight,
                         std::vector<uint8_t> &outSmdh, PortBannerResult *outError)
{
    outSmdh.resize(PORT_BANNER_SMDH_BYTES);
    if (!PortBannerBuildSmdh(shortTitle, longTitle, publisher, iconRgba, iconWidth, iconHeight, outSmdh.data(),
                             outError)) {
        outSmdh.clear();
        return false;
    }
    return true;
}
