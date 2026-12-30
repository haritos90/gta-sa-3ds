#include "banner_builder_3ds.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <string>
#include <vector>

#include "banner_cgfx_3ds.h"
#include "persistence_3ds.h"
#include "rg_etc1.h"

PortBannerExtractStatus PortBannerExtractSceneCancelable(
    const char *gameRoot, PortBannerPreset preset,
    PortBannerExtractedScene *outScene,
    bool (*shouldCancel)(void *), void *cancelUser);

bool PortBannerBuildSceneCbmdCancelable(
    const PortBannerScene &scene, std::vector<uint8_t> &outCbmd,
    PortBannerResult *outError,
    bool (*shouldCancel)(void *), void *cancelUser);

#ifdef __3DS__
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "frontend_3ds.h"
#include "loc_3ds.h"
#include "platform/platform.h"
#include "updater_3ds.h"
#include "updater_net_3ds.h"

#ifndef GTASA_3DS_CUSTOM_BRANDING
#define GTASA_3DS_CUSTOM_BRANDING 0
#endif

char *getDvdGamePath();
extern "C" void PortUpdateRecordAppliedBannerPreset(int preset);
extern "C" void PortUpdateRecordDeferredBanner();
#endif

#ifdef fopen
#undef fopen
#endif
#ifdef mkdir
#undef mkdir
#endif

#ifndef GTASA_CIA_NAME
#define GTASA_CIA_NAME PORT_BANNER_DEFAULT_SHORT_TITLE
#endif
#ifndef GTASA_CIA_LONG_NAME
#define GTASA_CIA_LONG_NAME PORT_BANNER_DEFAULT_LONG_TITLE
#endif
#ifndef GTASA_CIA_AUTHOR
#define GTASA_CIA_AUTHOR PORT_BANNER_DEFAULT_PUBLISHER
#endif

namespace {

const uint32_t FNV1A_OFFSET = 2166136261u;
const uint32_t FNV1A_PRIME = 16777619u;

uint32_t Fnv1aUpdate(uint32_t hash, const void *data, size_t len)
{
    const uint8_t *p = reinterpret_cast<const uint8_t *>(data);
    for (size_t i = 0; i < len; ++i) {
        hash ^= static_cast<uint32_t>(p[i]);
        hash *= FNV1A_PRIME;
    }
    return hash;
}

uint32_t ReadU32LE(const uint8_t *p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint32_t ReadU32BE(const uint8_t *p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint16_t ReadU16BE(const uint8_t *p)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | static_cast<uint16_t>(p[1]));
}

uint64_t AlignUp64(uint64_t v)
{
    return (v + 63u) & ~static_cast<uint64_t>(63u);
}

size_t SignatureBlockBytes(uint32_t sigType)
{
    switch (sigType) {
    case 0x00010000u:
    case 0x00010003u:
        return 0x240u;
    case 0x00010001u:
    case 0x00010004u:
        return 0x140u;
    case 0x00010002u:
    case 0x00010005u:
        return 0x80u;
    default:
        return 0u;
    }
}

uint16_t ClampPow2Dim(uint16_t dim)
{
    uint16_t best = 8u;
    while (best < dim && best < 256u) {
        best = static_cast<uint16_t>(best << 1);
    }
    return best;
}

bool IsValidPow2Dim(uint16_t dim)
{
    return dim >= 8u && dim <= 512u && (dim & (dim - 1u)) == 0u;
}

void ResampleRgba(const uint8_t *src, uint16_t srcW, uint16_t srcH,
                  uint16_t dstW, uint16_t dstH, std::vector<uint8_t> *out)
{
    out->assign(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4u, 0u);
    if (!src || srcW == 0u || srcH == 0u || dstW == 0u || dstH == 0u)
        return;

    for (uint16_t y = 0; y < dstH; ++y) {
        uint32_t sy0 = (static_cast<uint32_t>(y) * srcH) / dstH;
        uint32_t sy1 = (static_cast<uint32_t>(y + 1u) * srcH) / dstH;
        if (sy1 <= sy0)
            sy1 = sy0 + 1u;
        if (sy1 > srcH)
            sy1 = srcH;
        for (uint16_t x = 0; x < dstW; ++x) {
            uint32_t sx0 = (static_cast<uint32_t>(x) * srcW) / dstW;
            uint32_t sx1 = (static_cast<uint32_t>(x + 1u) * srcW) / dstW;
            if (sx1 <= sx0)
                sx1 = sx0 + 1u;
            if (sx1 > srcW)
                sx1 = srcW;
            uint32_t sum[4] = {0u, 0u, 0u, 0u};
            uint32_t count = 0u;
            for (uint32_t sy = sy0; sy < sy1; ++sy) {
                const uint8_t *row = src + (static_cast<size_t>(sy) * srcW) * 4u;
                for (uint32_t sx = sx0; sx < sx1; ++sx) {
                    const uint8_t *px = row + sx * 4u;
                    sum[0] += px[0];
                    sum[1] += px[1];
                    sum[2] += px[2];
                    sum[3] += px[3];
                    ++count;
                }
            }
            uint8_t *dst = out->data() + (static_cast<size_t>(y) * dstW + x) * 4u;
            if (count == 0u)
                count = 1u;
            dst[0] = static_cast<uint8_t>((sum[0] + count / 2u) / count);
            dst[1] = static_cast<uint8_t>((sum[1] + count / 2u) / count);
            dst[2] = static_cast<uint8_t>((sum[2] + count / 2u) / count);
            dst[3] = static_cast<uint8_t>((sum[3] + count / 2u) / count);
        }
    }
}

void SanitizeUniqueName(const std::string &raw, const char *prefix, uint32_t index,
                        const std::vector<std::string> &used, char outName[PORT_BANNER_NAME_CAPACITY])
{
    std::string clean;
    clean.reserve(PORT_BANNER_NAME_CAPACITY);
    for (size_t i = 0; i < raw.size() && clean.size() < PORT_BANNER_NAME_CAPACITY - 1u; ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            clean.push_back(static_cast<char>(c));
        } else {
            clean.push_back('_');
        }
    }
    if (clean.empty()) {
        char buf[PORT_BANNER_NAME_CAPACITY];
        std::snprintf(buf, sizeof(buf), "%s%u", prefix, static_cast<unsigned>(index));
        clean = buf;
    }

    std::string candidate = clean;
    for (uint32_t suffix = 0u; suffix < 1000u; ++suffix) {
        bool clash = false;
        for (size_t j = 0; j < used.size(); ++j) {
            if (used[j] == candidate) {
                clash = true;
                break;
            }
        }
        if (!clash)
            break;
        char tail[12];
        std::snprintf(tail, sizeof(tail), "_%u", static_cast<unsigned>(suffix));
        size_t tailLen = std::strlen(tail);
        size_t maxHead = (PORT_BANNER_NAME_CAPACITY - 1u > tailLen)
                             ? (PORT_BANNER_NAME_CAPACITY - 1u - tailLen)
                             : 0u;
        candidate = clean.substr(0, maxHead) + tail;
    }

    std::memset(outName, 0, PORT_BANNER_NAME_CAPACITY);
    std::snprintf(outName, PORT_BANNER_NAME_CAPACITY, "%s", candidate.c_str());
}

PortBannerTextureFormat MapTextureFormat(PortBannerAssetTexFormat hint)
{
    switch (hint) {
    case PORT_BANNER_ASSET_TEX_RGBA4:
        return PORT_BANNER_TEX_RGBA4;
    case PORT_BANNER_ASSET_TEX_RGB8:
        return PORT_BANNER_TEX_RGB8;
    case PORT_BANNER_ASSET_TEX_ETC1:
        return PORT_BANNER_TEX_ETC1;
    default:
        return PORT_BANNER_TEX_RGB565;
    }
}

void DrawRectRgba(uint8_t *buf, int w, int h, int x0, int y0, int x1, int y1,
                  uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            uint8_t *px = buf + (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u;
            px[0] = r;
            px[1] = g;
            px[2] = b;
            px[3] = a;
        }
    }
}

// Render a clean dark-gold geometric "SA" emblem bitmap with zero external game assets.
void FillNeutralEmblemRgba(int w, int h, std::vector<uint8_t> *outRgba)
{
    outRgba->assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 255u);
    uint8_t *px = outRgba->data();

    for (int y = 0; y < h; ++y) {
        int grad = (y * 18) / (h > 1 ? h - 1 : 1);
        uint8_t bgR = static_cast<uint8_t>(14 + grad / 2);
        uint8_t bgG = static_cast<uint8_t>(17 + grad / 2);
        uint8_t bgB = static_cast<uint8_t>(24 + grad);
        DrawRectRgba(px, w, h, 0, y, w, y + 1, bgR, bgG, bgB, 255u);
    }

    int pad = w / 16;
    if (pad < 2) pad = 2;
    int bw = w / 24;
    if (bw < 1) bw = 1;
    // Outer gold frame and inner subtle accent border.
    DrawRectRgba(px, w, h, pad, pad, w - pad, pad + bw, 226u, 192u, 99u, 255u);
    DrawRectRgba(px, w, h, pad, h - pad - bw, w - pad, h - pad, 226u, 192u, 99u, 255u);
    DrawRectRgba(px, w, h, pad, pad, pad + bw, h - pad, 226u, 192u, 99u, 255u);
    DrawRectRgba(px, w, h, w - pad - bw, pad, w - pad, h - pad, 226u, 192u, 99u, 255u);

    // 11x7 pixel art "SA" monogram scaled cleanly into the center of the emblem.
    static const char *const kGlyph[7] = {
        ".###...###.",
        "#.....#...#",
        "#.....#...#",
        ".###..#####",
        "....#.#...#",
        "....#.#...#",
        "###...#...#",
    };
    int cellW = (w * 5) / 80;
    int cellH = (h * 5) / 64;
    if (cellW < 2) cellW = 2;
    if (cellH < 2) cellH = 2;
    int totalW = 11 * cellW;
    int totalH = 7 * cellH;
    int ox = (w - totalW) / 2;
    int oy = (h - totalH) / 2;
    for (int gy = 0; gy < 7; ++gy) {
        for (int gx = 0; gx < 11; ++gx) {
            if (kGlyph[gy][gx] == '#') {
                DrawRectRgba(px, w, h, ox + gx * cellW + 1, oy + gy * cellH + 1,
                             ox + (gx + 1) * cellW + 1, oy + (gy + 1) * cellH + 1,
                             8u, 10u, 14u, 255u);
                DrawRectRgba(px, w, h, ox + gx * cellW, oy + gy * cellH,
                             ox + (gx + 1) * cellW, oy + (gy + 1) * cellH,
                             242u, 212u, 126u, 255u);
            }
        }
    }
}

bool BuildNeutralPlaquePayload(const char *shortTitle, const char *longTitle, const char *publisher,
                               std::vector<uint8_t> *outCbmd, std::vector<uint8_t> *outSmdh)
{
    std::vector<uint8_t> faceRgba;
    FillNeutralEmblemRgba(64, 64, &faceRgba);

    std::vector<uint8_t> trimRgba(16u * 16u * 4u, 255u);
    DrawRectRgba(trimRgba.data(), 16, 16, 0, 0, 16, 16, 176u, 144u, 64u, 255u);

    PortBannerTexture textures[2];
    std::memset(textures, 0, sizeof(textures));
    std::snprintf(textures[0].name, PORT_BANNER_NAME_CAPACITY, "plaque_face");
    textures[0].width = 64u;
    textures[0].height = 64u;
    textures[0].format = PORT_BANNER_TEX_RGB565;
    textures[0].rgba = faceRgba.data();
    std::snprintf(textures[1].name, PORT_BANNER_NAME_CAPACITY, "plaque_trim");
    textures[1].width = 16u;
    textures[1].height = 16u;
    textures[1].format = PORT_BANNER_TEX_RGB565;
    textures[1].rgba = trimRgba.data();

    PortBannerMaterial materials[2];
    std::memset(materials, 0, sizeof(materials));
    std::snprintf(materials[0].name, PORT_BANNER_NAME_CAPACITY, "mat_face");
    materials[0].textureIndex = 0u;
    materials[0].doubleSided = true;
    materials[0].clampUv = true;
    std::snprintf(materials[1].name, PORT_BANNER_NAME_CAPACITY, "mat_trim");
    materials[1].textureIndex = 1u;
    materials[1].doubleSided = true;
    materials[1].clampUv = true;

    const float hx = 9.0f;
    const float hy = 5.4f;
    const float hz = 0.65f;
    const PortBannerVertex faceVerts[8] = {
        {-hx, -hy, hz, 255u, 255u, 255u, 255u, 0.0f, 1.0f},
        {hx, -hy, hz, 255u, 255u, 255u, 255u, 1.0f, 1.0f},
        {hx, hy, hz, 255u, 255u, 255u, 255u, 1.0f, 0.0f},
        {-hx, hy, hz, 255u, 255u, 255u, 255u, 0.0f, 0.0f},
        {hx, -hy, -hz, 210u, 210u, 210u, 255u, 0.0f, 1.0f},
        {-hx, -hy, -hz, 210u, 210u, 210u, 255u, 1.0f, 1.0f},
        {-hx, hy, -hz, 210u, 210u, 210u, 255u, 1.0f, 0.0f},
        {hx, hy, -hz, 210u, 210u, 210u, 255u, 0.0f, 0.0f},
    };
    const uint16_t faceIdx[12] = {0u, 1u, 2u, 0u, 2u, 3u, 4u, 5u, 6u, 4u, 6u, 7u};

    const PortBannerVertex rimVerts[16] = {
        {-hx, hy, hz, 235u, 235u, 235u, 255u, 0.0f, 0.0f},
        {hx, hy, hz, 235u, 235u, 235u, 255u, 1.0f, 0.0f},
        {hx, hy, -hz, 185u, 185u, 185u, 255u, 1.0f, 1.0f},
        {-hx, hy, -hz, 185u, 185u, 185u, 255u, 0.0f, 1.0f},
        {-hx, -hy, -hz, 155u, 155u, 155u, 255u, 0.0f, 0.0f},
        {hx, -hy, -hz, 155u, 155u, 155u, 255u, 1.0f, 0.0f},
        {hx, -hy, hz, 195u, 195u, 195u, 255u, 1.0f, 1.0f},
        {-hx, -hy, hz, 195u, 195u, 195u, 255u, 0.0f, 1.0f},
        {-hx, -hy, -hz, 180u, 180u, 180u, 255u, 0.0f, 0.0f},
        {-hx, -hy, hz, 210u, 210u, 210u, 255u, 1.0f, 0.0f},
        {-hx, hy, hz, 210u, 210u, 210u, 255u, 1.0f, 1.0f},
        {-hx, hy, -hz, 180u, 180u, 180u, 255u, 0.0f, 1.0f},
        {hx, -hy, hz, 210u, 210u, 210u, 255u, 0.0f, 0.0f},
        {hx, -hy, -hz, 180u, 180u, 180u, 255u, 1.0f, 0.0f},
        {hx, hy, -hz, 180u, 180u, 180u, 255u, 1.0f, 1.0f},
        {hx, hy, hz, 210u, 210u, 210u, 255u, 0.0f, 1.0f},
    };
    const uint16_t rimIdx[24] = {
        0u, 1u, 2u, 0u, 2u, 3u,
        4u, 5u, 6u, 4u, 6u, 7u,
        8u, 9u, 10u, 8u, 10u, 11u,
        12u, 13u, 14u, 12u, 14u, 15u,
    };

    PortBannerMesh meshes[2];
    std::memset(meshes, 0, sizeof(meshes));
    std::snprintf(meshes[0].name, PORT_BANNER_NAME_CAPACITY, "mesh_face");
    meshes[0].materialIndex = 0u;
    meshes[0].vertices = faceVerts;
    meshes[0].vertexCount = 8u;
    meshes[0].indices = faceIdx;
    meshes[0].indexCount = 12u;
    std::snprintf(meshes[1].name, PORT_BANNER_NAME_CAPACITY, "mesh_rim");
    meshes[1].materialIndex = 1u;
    meshes[1].vertices = rimVerts;
    meshes[1].vertexCount = 16u;
    meshes[1].indices = rimIdx;
    meshes[1].indexCount = 24u;

    PortBannerScene scene;
    std::memset(&scene, 0, sizeof(scene));
    scene.textures = textures;
    scene.textureCount = 2u;
    scene.materials = materials;
    scene.materialCount = 2u;
    scene.meshes = meshes;
    scene.meshCount = 2u;

    PortBannerResult err = PORT_BANNER_CGFX_OK;
    if (!PortBannerBuildSceneCbmd(scene, *outCbmd, &err))
        return false;

    std::vector<uint8_t> iconRgba;
    FillNeutralEmblemRgba(48, 48, &iconRgba);
    return PortBannerBuildSmdh(shortTitle, longTitle, publisher, iconRgba.data(), 48u, 48u, *outSmdh, &err);
}

struct WorkingTexture {
    char name[PORT_BANNER_NAME_CAPACITY];
    uint16_t width;
    uint16_t height;
    PortBannerTextureFormat format;
    std::vector<uint8_t> rgba;
};

struct WorkingMesh {
    char name[PORT_BANNER_NAME_CAPACITY];
    uint16_t materialIndex;
    std::vector<PortBannerVertex> vertices;
    std::vector<uint16_t> indices;
};

std::string StateFilePath(const char *userDir)
{
    std::string dir = userDir ? userDir : "";
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\'))
        dir.pop_back();
    if (dir.empty())
        return "banner-state.ini";
    return dir + "/banner-state.ini";
}

void TrimLine(char *text)
{
    size_t len = std::strlen(text);
    while (len > 0 && (text[len - 1] == '\r' || text[len - 1] == '\n' ||
                       text[len - 1] == ' ' || text[len - 1] == '\t')) {
        text[--len] = '\0';
    }
    size_t start = 0;
    while (text[start] == ' ' || text[start] == '\t')
        ++start;
    if (start > 0)
        std::memmove(text, text + start, len - start + 1u);
}

#ifdef __3DS__
struct ScaledProgressCtx {
    PortBannerProgressFn cb;
    void *ctx;
    uint64_t basePct;
    uint64_t spanPct;
};

void ScaledProgressForward(uint64_t done, uint64_t total, void *rawCtx)
{
    ScaledProgressCtx *sc = reinterpret_cast<ScaledProgressCtx *>(rawCtx);
    if (!sc || !sc->cb)
        return;
    uint64_t pct = sc->basePct;
    if (total > 0u) {
        uint64_t scaled = (done >= total) ? sc->spanPct : (done * sc->spanPct) / total;
        pct += scaled;
    }
    if (pct > 99u)
        pct = 99u;
    sc->cb(pct, 100u, sc->ctx);
}

struct UpdaterProgressBridge {
    PortUpdateBannerProgressFn cb;
    void *ctx;
};

void UpdaterProgressForward(uint64_t done, uint64_t total, void *rawCtx)
{
    UpdaterProgressBridge *bridge = reinterpret_cast<UpdaterProgressBridge *>(rawCtx);
    if (!bridge || !bridge->cb)
        return;
    uint32_t d = (done > 0xFFFFFFFFu) ? 0xFFFFFFFFu : static_cast<uint32_t>(done);
    uint32_t t = (total > 0xFFFFFFFFu) ? 0xFFFFFFFFu : static_cast<uint32_t>(total);
    bridge->cb(d, t, bridge->ctx);
}

struct UpdaterCancelBridge {
    PortUpdateBannerCancelFn cb;
    void *ctx;
};

bool UpdaterCancelForward(void *rawCtx)
{
    UpdaterCancelBridge *bridge = reinterpret_cast<UpdaterCancelBridge *>(rawCtx);
    return bridge && bridge->cb && bridge->cb(bridge->ctx) != 0;
}
#endif

bool CancelRequested(bool (*shouldCancel)(void *), void *cancelUser)
{
    return shouldCancel && shouldCancel(cancelUser);
}

PortBannerLaunchAction EvaluateLaunchPolicy(bool installedCia, bool customBrandingBuild,
                                            const PortBannerState &state, bool hasState,
                                            int savedPreset, const char *currentVersion)
{
    (void)savedPreset;
    if (!installedCia || customBrandingBuild)
        return PORT_BANNER_LAUNCH_NONE;
    if (hasState) {
        const bool alreadyApplied =
            (PortBannerClampPreset(state.appliedPreset) != PORT_BANNER_PRESET_DEFAULT &&
             state.appliedHash != 0u &&
             currentVersion && currentVersion[0] != '\0' &&
             std::strcmp(state.appliedVersion, currentVersion) == 0);
        if (alreadyApplied)
            return PORT_BANNER_LAUNCH_NONE;
    }
    return PORT_BANNER_LAUNCH_RESUME;
}

}  // namespace

int PortBannerClampPreset(int preset)
{
    if (preset < PORT_BANNER_PRESET_DEFAULT || preset >= PORT_BANNER_PRESET_COUNT)
        return PORT_BANNER_PRESET_DEFAULT;
    return preset;
}

const char *PortBannerPresetLocKey(int preset)
{
    switch (PortBannerClampPreset(preset)) {
    case PORT_BANNER_PRESET_GROVE_STREET:
        return "val.banner_grove_street";
    case PORT_BANNER_PRESET_GROVE_SHOOTOUT:
        return "val.banner_grove_shootout";
    case PORT_BANNER_PRESET_LSPD_CHASE:
        return "val.banner_lspd_chase";
    case PORT_BANNER_PRESET_ICONIC_RIDE:
        return "val.banner_iconic_ride";
    default:
        return "val.banner_default";
    }
}

const char *PortBannerPresetDescLocKey(int preset)
{
    switch (PortBannerClampPreset(preset)) {
    case PORT_BANNER_PRESET_GROVE_STREET:
        return "prog.banner.desc_grove_street";
    case PORT_BANNER_PRESET_GROVE_SHOOTOUT:
        return "prog.banner.desc_grove_shootout";
    case PORT_BANNER_PRESET_LSPD_CHASE:
        return "prog.banner.desc_lspd_chase";
    case PORT_BANNER_PRESET_ICONIC_RIDE:
        return "prog.banner.desc_iconic_ride";
    default:
        return "prog.banner.desc_default";
    }
}

bool BuildBannerPayloadWithProgress(const char *gameRootDir, int preset,
                                    const char *shortTitle, const char *longTitle, const char *publisher,
                                    std::vector<uint8_t> *outCbmd, std::vector<uint8_t> *outSmdh,
                                    uint32_t *outHash, PortBannerProgressFn progressCb, void *progressCtx,
                                    bool (*shouldCancel)(void *) = NULL, void *cancelUser = NULL)
{
    if (!outCbmd || !outSmdh)
        return false;
    outCbmd->clear();
    outSmdh->clear();
    if (outHash)
        *outHash = 0u;
    if (CancelRequested(shouldCancel, cancelUser))
        return false;

    if (preset < PORT_BANNER_PRESET_DEFAULT || preset >= PORT_BANNER_PRESET_COUNT)
        return false;

    const char *sTitle = (shortTitle && shortTitle[0]) ? shortTitle : GTASA_CIA_NAME;
    const char *lTitle = (longTitle && longTitle[0]) ? longTitle : GTASA_CIA_LONG_NAME;
    const char *pub = (publisher && publisher[0]) ? publisher : GTASA_CIA_AUTHOR;

    if (progressCb)
        progressCb(2u, 100u, progressCtx);

    if (preset == PORT_BANNER_PRESET_DEFAULT) {
        if (!BuildNeutralPlaquePayload(sTitle, lTitle, pub, outCbmd, outSmdh))
            return false;
        if (outHash) {
            uint32_t h = FNV1A_OFFSET;
            uint32_t p = static_cast<uint32_t>(preset);
            h = Fnv1aUpdate(h, &p, sizeof(p));
            h = Fnv1aUpdate(h, outCbmd->data(), outCbmd->size());
            h = Fnv1aUpdate(h, outSmdh->data(), outSmdh->size());
            *outHash = h;
        }
        return true;
    }

    if (!gameRootDir || !gameRootDir[0])
        return false;

    PortBannerExtractedScene extracted;
    if (PortBannerExtractSceneCancelable(gameRootDir, static_cast<PortBannerPreset>(preset), &extracted,
                                         shouldCancel, cancelUser) != PORT_BANNER_EXTRACT_OK) {
        return false;
    }
    if (CancelRequested(shouldCancel, cancelUser) || extracted.meshes.empty())
        return false;

    if (progressCb)
        progressCb(6u, 100u, progressCtx);

    PortBannerExtractedIcon icon;
    std::vector<uint8_t> iconRgba;
    uint16_t iconW = 48u;
    uint16_t iconH = 48u;
    if (PortBannerExtractIcon(gameRootDir, &icon) == PORT_BANNER_EXTRACT_OK &&
        icon.width > 0u && icon.height > 0u &&
        icon.rgba.size() >= static_cast<size_t>(icon.width) * static_cast<size_t>(icon.height) * 4u) {
        iconW = icon.width;
        iconH = icon.height;
        iconRgba.swap(icon.rgba);
    } else {
        FillNeutralEmblemRgba(48, 48, &iconRgba);
    }
    if (CancelRequested(shouldCancel, cancelUser))
        return false;

    PortBannerExtractedAudio jingle;
    bool hasJingle = (PortBannerExtractJingle(gameRootDir, &jingle, 0) == PORT_BANNER_EXTRACT_OK &&
                      jingle.channels == 2u && jingle.numFrames > 0u &&
                      jingle.samples.size() >= static_cast<size_t>(jingle.numFrames) * 2u);
    if (CancelRequested(shouldCancel, cancelUser))
        return false;
    uint32_t audioFrames = 0u;
    uint32_t audioRate = PORT_BANNER_AUDIO_SAMPLE_RATE;
    if (hasJingle) {
        audioFrames = jingle.numFrames;
        if (audioFrames > PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH)
            audioFrames = PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH;
        audioRate = jingle.sampleRate ? jingle.sampleRate : PORT_BANNER_AUDIO_SAMPLE_RATE;
    }

    if (progressCb)
        progressCb(10u, 100u, progressCtx);

    // Prepare sanitized power-of-two textures and unique names.
    std::vector<WorkingTexture> textures;
    std::vector<std::string> usedTexNames;
    textures.reserve(extracted.textures.size() + 1u);
    for (size_t i = 0; i < extracted.textures.size(); ++i) {
        if (CancelRequested(shouldCancel, cancelUser))
            return false;
        const PortBannerAssetTexture &src = extracted.textures[i];
        WorkingTexture wt;
        SanitizeUniqueName(src.name, "tex_", static_cast<uint32_t>(i), usedTexNames, wt.name);
        usedTexNames.push_back(wt.name);
        wt.format = MapTextureFormat(src.formatHint);

        const size_t expectedBytes = static_cast<size_t>(src.width) * static_cast<size_t>(src.height) * 4u;
        if (src.width == 0u || src.height == 0u || src.rgba.size() < expectedBytes) {
            wt.width = 8u;
            wt.height = 8u;
            wt.rgba.assign(8u * 8u * 4u, 255u);
        } else if (IsValidPow2Dim(src.width) && IsValidPow2Dim(src.height)) {
            wt.width = src.width;
            wt.height = src.height;
            wt.rgba.assign(src.rgba.begin(), src.rgba.begin() + static_cast<ptrdiff_t>(expectedBytes));
        } else {
            wt.width = ClampPow2Dim(src.width);
            wt.height = ClampPow2Dim(src.height);
            ResampleRgba(src.rgba.data(), src.width, src.height, wt.width, wt.height, &wt.rgba);
        }
        textures.push_back(std::move(wt));
    }

    int32_t fallbackWhiteIdx = -1;
    auto ensureWhiteTexture = [&]() -> uint16_t {
        if (fallbackWhiteIdx < 0) {
            WorkingTexture wt;
            SanitizeUniqueName("white_fallback", "tex_", static_cast<uint32_t>(textures.size()),
                               usedTexNames, wt.name);
            usedTexNames.push_back(wt.name);
            wt.width = 8u;
            wt.height = 8u;
            wt.format = PORT_BANNER_TEX_RGB565;
            wt.rgba.assign(8u * 8u * 4u, 255u);
            fallbackWhiteIdx = static_cast<int32_t>(textures.size());
            textures.push_back(std::move(wt));
        }
        return static_cast<uint16_t>(fallbackWhiteIdx);
    };

    if (textures.empty())
        ensureWhiteTexture();

    std::vector<PortBannerMaterial> materials;
    std::vector<std::string> usedMatNames;
    materials.reserve(extracted.materials.size() + 1u);
    for (size_t i = 0; i < extracted.materials.size(); ++i) {
        const PortBannerAssetMaterial &src = extracted.materials[i];
        PortBannerMaterial mat;
        std::memset(&mat, 0, sizeof(mat));
        SanitizeUniqueName(src.name, "mat_", static_cast<uint32_t>(i), usedMatNames, mat.name);
        usedMatNames.push_back(mat.name);
        if (src.textureIndex >= 0 && static_cast<size_t>(src.textureIndex) < textures.size()) {
            mat.textureIndex = static_cast<uint16_t>(src.textureIndex);
        } else {
            mat.textureIndex = ensureWhiteTexture();
        }
        mat.translucent = src.translucent;
        mat.doubleSided = src.doubleSided;
        mat.clampUv = src.clampUv;
        materials.push_back(mat);
    }
    if (materials.empty()) {
        PortBannerMaterial mat;
        std::memset(&mat, 0, sizeof(mat));
        std::snprintf(mat.name, PORT_BANNER_NAME_CAPACITY, "mat_default");
        mat.textureIndex = 0u;
        materials.push_back(mat);
    }

    std::vector<WorkingMesh> meshes;
    std::vector<std::string> usedMeshNames;
    meshes.reserve(extracted.meshes.size());
    for (size_t i = 0; i < extracted.meshes.size(); ++i) {
        if (CancelRequested(shouldCancel, cancelUser))
            return false;
        const PortBannerAssetMesh &src = extracted.meshes[i];
        if (src.vertices.empty() || src.indices.size() < 3u)
            continue;
        size_t validIndexCount = (src.indices.size() / 3u) * 3u;
        if (validIndexCount == 0u || src.vertices.size() > PORT_BANNER_MAX_VERTICES)
            continue;

        WorkingMesh wm;
        SanitizeUniqueName(src.name, "mesh_", static_cast<uint32_t>(i), usedMeshNames, wm.name);
        usedMeshNames.push_back(wm.name);
        wm.materialIndex = (src.materialIndex >= 0 && static_cast<size_t>(src.materialIndex) < materials.size())
                               ? static_cast<uint16_t>(src.materialIndex)
                               : 0u;
        wm.vertices.resize(src.vertices.size());
        for (size_t v = 0; v < src.vertices.size(); ++v) {
            const PortBannerAssetVertex &sv = src.vertices[v];
            PortBannerVertex &dv = wm.vertices[v];
            dv.x = std::isfinite(sv.x) ? sv.x : 0.0f;
            dv.y = std::isfinite(sv.y) ? sv.y : 0.0f;
            dv.z = std::isfinite(sv.z) ? sv.z : 0.0f;
            dv.r = sv.r;
            dv.g = sv.g;
            dv.b = sv.b;
            dv.a = sv.a;
            dv.u = std::isfinite(sv.u) ? sv.u : 0.0f;
            dv.v = std::isfinite(sv.v) ? sv.v : 0.0f;
        }
        wm.indices.reserve(validIndexCount);
        const uint32_t vCount = static_cast<uint32_t>(wm.vertices.size());
        for (size_t k = 0; k + 2u < validIndexCount; k += 3u) {
            uint16_t i0 = src.indices[k];
            uint16_t i1 = src.indices[k + 1u];
            uint16_t i2 = src.indices[k + 2u];
            if (i0 < vCount && i1 < vCount && i2 < vCount) {
                wm.indices.push_back(i0);
                wm.indices.push_back(i1);
                wm.indices.push_back(i2);
            }
        }
        if (!wm.indices.empty())
            meshes.push_back(std::move(wm));
    }
    extracted = PortBannerExtractedScene();
    if (meshes.empty())
        return false;

    std::vector<PortBannerMesh> cgfxMeshes(meshes.size());
    for (size_t i = 0; i < meshes.size(); ++i) {
        std::memset(&cgfxMeshes[i], 0, sizeof(cgfxMeshes[i]));
        std::memcpy(cgfxMeshes[i].name, meshes[i].name, PORT_BANNER_NAME_CAPACITY);
        cgfxMeshes[i].materialIndex = meshes[i].materialIndex;
        cgfxMeshes[i].vertices = meshes[i].vertices.data();
        cgfxMeshes[i].vertexCount = static_cast<uint32_t>(meshes[i].vertices.size());
        cgfxMeshes[i].indices = meshes[i].indices.data();
        cgfxMeshes[i].indexCount = static_cast<uint32_t>(meshes[i].indices.size());
    }

    // Release the temporary ETC1 encoder table as soon as banner packing ends.
    bool usesEtc1 = false;
    for (size_t i = 0; i < textures.size(); ++i) {
        if (textures[i].format == PORT_BANNER_TEX_ETC1) {
            usesEtc1 = true;
            break;
        }
    }
    struct Etc1TableScope {
        bool active;
        explicit Etc1TableScope(bool enable) : active(false)
        {
            if (enable)
                active = rg_etc1::pack_etc1_block_acquire();
        }
        ~Etc1TableScope()
        {
            if (active)
                rg_etc1::pack_etc1_block_release();
        }
    } etc1Scope(usesEtc1);
    if (usesEtc1 && !etc1Scope.active)
        return false;

    // Build CBMD and automatically downscale the largest texture if uncompressed CGFX exceeds 512 KiB.
    bool cbmdBuilt = false;
    const size_t maxAttempts = textures.size() * 6u + 4u;
    for (size_t attempt = 0; attempt < maxAttempts; ++attempt) {
        if (CancelRequested(shouldCancel, cancelUser))
            return false;
        std::vector<PortBannerTexture> cgfxTextures(textures.size());
        for (size_t i = 0; i < textures.size(); ++i) {
            std::memset(&cgfxTextures[i], 0, sizeof(cgfxTextures[i]));
            std::memcpy(cgfxTextures[i].name, textures[i].name, PORT_BANNER_NAME_CAPACITY);
            cgfxTextures[i].width = textures[i].width;
            cgfxTextures[i].height = textures[i].height;
            cgfxTextures[i].format = textures[i].format;
            cgfxTextures[i].rgba = textures[i].rgba.data();
        }

        PortBannerScene scene;
        std::memset(&scene, 0, sizeof(scene));
        scene.textures = cgfxTextures.data();
        scene.textureCount = static_cast<uint32_t>(cgfxTextures.size());
        scene.materials = materials.data();
        scene.materialCount = static_cast<uint32_t>(materials.size());
        scene.meshes = cgfxMeshes.data();
        scene.meshCount = static_cast<uint32_t>(cgfxMeshes.size());
        if (hasJingle) {
            scene.audioPcmStereo = jingle.samples.data();
            scene.audioSampleCountPerChannel = audioFrames;
            scene.audioSampleRate = audioRate;
        }

        PortBannerResult err = PORT_BANNER_CGFX_OK;
        if (PortBannerBuildSceneCbmdCancelable(scene, *outCbmd, &err, shouldCancel, cancelUser)) {
            cbmdBuilt = true;
            break;
        }
        if (CancelRequested(shouldCancel, cancelUser) || err != PORT_BANNER_CGFX_ERR_TOO_LARGE)
            return false;

        // First downgrade any RGB8 texture to RGB565 before halving dimensions.
        size_t bestIdx = textures.size();
        uint32_t bestPixels = 0u;
        for (size_t i = 0; i < textures.size(); ++i) {
            if (textures[i].format == PORT_BANNER_TEX_RGB8) {
                uint32_t px = static_cast<uint32_t>(textures[i].width) * static_cast<uint32_t>(textures[i].height);
                if (px > bestPixels) {
                    bestPixels = px;
                    bestIdx = i;
                }
            }
        }
        if (bestIdx < textures.size()) {
            textures[bestIdx].format = PORT_BANNER_TEX_RGB565;
            continue;
        }

        for (size_t i = 0; i < textures.size(); ++i) {
            if (textures[i].width <= 16u && textures[i].height <= 16u)
                continue;
            uint32_t px = static_cast<uint32_t>(textures[i].width) * static_cast<uint32_t>(textures[i].height);
            if (px > bestPixels) {
                bestPixels = px;
                bestIdx = i;
            }
        }
        if (bestIdx >= textures.size())
            return false;

        WorkingTexture &wt = textures[bestIdx];
        uint16_t newW = (wt.width > 16u) ? static_cast<uint16_t>(wt.width / 2u) : wt.width;
        uint16_t newH = (wt.height > 16u) ? static_cast<uint16_t>(wt.height / 2u) : wt.height;
        std::vector<uint8_t> scaled;
        ResampleRgba(wt.rgba.data(), wt.width, wt.height, newW, newH, &scaled);
        wt.width = newW;
        wt.height = newH;
        wt.rgba.swap(scaled);
    }

    if (!cbmdBuilt || CancelRequested(shouldCancel, cancelUser)) {
        outCbmd->clear();
        return false;
    }

    PortBannerResult smdhErr = PORT_BANNER_CGFX_OK;
    if (!PortBannerBuildSmdh(sTitle, lTitle, pub, iconRgba.data(), iconW, iconH, *outSmdh, &smdhErr)) {
        outCbmd->clear();
        return false;
    }

    if (outHash) {
        uint32_t h = FNV1A_OFFSET;
        uint32_t p = static_cast<uint32_t>(preset);
        h = Fnv1aUpdate(h, &p, sizeof(p));
        h = Fnv1aUpdate(h, outCbmd->data(), outCbmd->size());
        h = Fnv1aUpdate(h, outSmdh->data(), outSmdh->size());
        *outHash = h;
    }
    return true;
}

bool PortBannerBuildPayload(const char *gameRootDir, int preset,
                            const char *shortTitle, const char *longTitle, const char *publisher,
                            std::vector<uint8_t> *outCbmd, std::vector<uint8_t> *outSmdh,
                            uint32_t *outHash)
{
    return BuildBannerPayloadWithProgress(gameRootDir, preset, shortTitle, longTitle, publisher,
                                          outCbmd, outSmdh, outHash, NULL, NULL);
}

bool LoadStateEx(const char *userDir, PortBannerState *outState, bool *outSawDeclined, bool *outSawWanted)
{
    if (!outState)
        return false;
    std::memset(outState, 0, sizeof(*outState));
    if (outSawDeclined)
        *outSawDeclined = false;
    if (outSawWanted)
        *outSawWanted = false;

    const std::string path = StateFilePath(userDir);
    PortPersistRecover(path.c_str());

    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp)
        return false;

    bool sawDeclined = false;
    bool sawWanted = false;
    char line[160];
    while (fgets(line, sizeof(line), fp)) {
        TrimLine(line);
        if (!line[0] || line[0] == ';' || line[0] == '#' || line[0] == '[')
            continue;
        char *eq = std::strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;
        TrimLine(key);
        TrimLine(val);
        if (std::strcmp(key, "prompted") == 0) {
            outState->prompted = (std::atoi(val) != 0);
        } else if (std::strcmp(key, "declined") == 0) {
            outState->declined = (std::atoi(val) != 0);
            sawDeclined = true;
        } else if (std::strcmp(key, "wanted_preset") == 0) {
            outState->wantedPreset = PortBannerClampPreset(std::atoi(val));
            sawWanted = true;
        } else if (std::strcmp(key, "applied_preset") == 0) {
            outState->appliedPreset = PortBannerClampPreset(std::atoi(val));
        } else if (std::strcmp(key, "applied_version") == 0) {
            std::snprintf(outState->appliedVersion, sizeof(outState->appliedVersion), "%s", val);
        } else if (std::strcmp(key, "applied_hash") == 0) {
            outState->appliedHash = static_cast<uint32_t>(std::strtoul(val, NULL, 16));
        } else if (std::strcmp(key, "failed_version") == 0) {
            std::snprintf(outState->failedVersion, sizeof(outState->failedVersion), "%s", val);
        } else if (std::strcmp(key, "failed_asset_sig") == 0) {
            outState->failedAssetSig = static_cast<uint32_t>(std::strtoul(val, NULL, 16));
        }
    }
    fclose(fp);
    // Preserve legacy state files written before declined and wanted_preset keys existed.
    if (!sawWanted)
        outState->wantedPreset = outState->appliedPreset;
    if (!sawDeclined) {
        outState->declined = (outState->prompted &&
                              outState->appliedPreset == PORT_BANNER_PRESET_DEFAULT &&
                              outState->wantedPreset == PORT_BANNER_PRESET_DEFAULT);
    }
    if (outSawDeclined)
        *outSawDeclined = sawDeclined;
    if (outSawWanted)
        *outSawWanted = sawWanted;
    return true;
}

bool PortBannerLoadState(const char *userDir, PortBannerState *outState)
{
    return LoadStateEx(userDir, outState, NULL, NULL);
}

bool PortBannerSaveState(const char *userDir, const PortBannerState &state)
{
    const std::string path = StateFilePath(userDir);
    const std::string tmpPath = path + ".tmp";

    FILE *fp = fopen(tmpPath.c_str(), "wb");
    if (!fp)
        return false;

    int written = std::fprintf(fp,
                               "prompted=%d\n"
                               "declined=%d\n"
                               "wanted_preset=%d\n"
                               "applied_preset=%d\n"
                               "applied_version=%s\n"
                               "applied_hash=%08x\n"
                               "failed_version=%s\n"
                               "failed_asset_sig=%08x\n",
                               state.prompted ? 1 : 0,
                               state.declined ? 1 : 0,
                               PortBannerClampPreset(state.wantedPreset),
                               PortBannerClampPreset(state.appliedPreset),
                               state.appliedVersion,
                               static_cast<unsigned>(state.appliedHash),
                               state.failedVersion,
                               static_cast<unsigned>(state.failedAssetSig));
    bool ok = (written > 0) && (fflush(fp) == 0);
    if (fclose(fp) != 0)
        ok = false;
    if (!ok) {
        std::remove(tmpPath.c_str());
        return false;
    }
    if (!PortPersistReplace(tmpPath.c_str(), path.c_str(), true)) {
        std::remove(tmpPath.c_str());
        return false;
    }
    return true;
}

bool PortBannerMirrorState(const char *otherUserDir, const PortBannerState &state)
{
    if (!otherUserDir || !otherUserDir[0])
        return false;
    mkdir(otherUserDir, 0755);
    return PortBannerSaveState(otherUserDir, state);
}

bool PortBannerSyncFromOtherRoot(const char *activeUserDir, const char *otherUserDir,
                                 const char *currentVersion, int *outAppliedPreset)
{
    if (!activeUserDir || !activeUserDir[0] || !otherUserDir || !otherUserDir[0] ||
        !currentVersion || !currentVersion[0])
        return false;
    PortBannerState otherState;
    if (!PortBannerLoadState(otherUserDir, &otherState))
        return false;
    const int appliedPreset = PortBannerClampPreset(otherState.appliedPreset);
    if (appliedPreset == PORT_BANNER_PRESET_DEFAULT || otherState.appliedHash == 0u ||
        std::strcmp(otherState.appliedVersion, currentVersion) != 0)
        return false;
    otherState.appliedPreset = appliedPreset;
    PortBannerSaveState(activeUserDir, otherState);
    if (outAppliedPreset)
        *outAppliedPreset = appliedPreset;
    return true;
}

bool PortBannerShouldPromptFirstLaunch(bool installedCia, bool customBrandingBuild,
                                       const char *userDir, int savedPreset)
{
    PortBannerState state;
    const bool hasState = PortBannerLoadState(userDir, &state);
    return EvaluateLaunchPolicy(installedCia, customBrandingBuild, state, hasState,
                                savedPreset, NULL) == PORT_BANNER_LAUNCH_PROMPT;
}

PortBannerLaunchAction PortBannerEvaluateLaunch(bool installedCia, bool customBrandingBuild,
                                                const char *gameRootDir, const char *userDir,
                                                int savedPreset, const char *currentVersion)
{
    if (!installedCia || customBrandingBuild)
        return PORT_BANNER_LAUNCH_NONE;

    PortBannerState state;
    const bool hasState = PortBannerLoadState(userDir, &state);
    const PortBannerLaunchAction action =
        EvaluateLaunchPolicy(installedCia, customBrandingBuild, state, hasState,
                             savedPreset, currentVersion);
    if (action == PORT_BANNER_LAUNCH_NONE)
        return PORT_BANNER_LAUNCH_NONE;

    const uint32_t assetSig = PortBannerComputeAssetsSignature(gameRootDir);
    if (assetSig == 0u)
        return PORT_BANNER_LAUNCH_NONE;

    if (hasState &&
        state.failedAssetSig != 0u &&
        state.failedAssetSig == assetSig &&
        currentVersion && currentVersion[0] != '\0' &&
        std::strcmp(state.failedVersion, currentVersion) == 0) {
        return PORT_BANNER_LAUNCH_NONE;
    }

    return action;
}

bool PortBannerReadCiaTmdVersion(const char *ciaPath, uint16_t *outVersion)
{
    if (!ciaPath || !ciaPath[0] || !outVersion)
        return false;
    *outVersion = 0u;

    FILE *fp = fopen(ciaPath, "rb");
    if (!fp)
        return false;

    uint8_t header[0x20u];
    if (fread(header, 1u, sizeof(header), fp) != sizeof(header)) {
        fclose(fp);
        return false;
    }
    uint32_t hdrSize = ReadU32LE(header + 0x00u);
    uint32_t certSize = ReadU32LE(header + 0x08u);
    uint32_t ticketSize = ReadU32LE(header + 0x0Cu);
    uint32_t tmdSize = ReadU32LE(header + 0x10u);
    if (hdrSize != PORT_BANNER_CIA_HEADER_SIZE || tmdSize < 0x180u) {
        fclose(fp);
        return false;
    }

    uint64_t tmdOff = AlignUp64(hdrSize) + AlignUp64(certSize) + AlignUp64(ticketSize);
    if (tmdOff > static_cast<uint64_t>(LONG_MAX) ||
        fseek(fp, static_cast<long>(tmdOff), SEEK_SET) != 0) {
        fclose(fp);
        return false;
    }
    uint8_t sigTypeBuf[4];
    if (fread(sigTypeBuf, 1u, sizeof(sigTypeBuf), fp) != sizeof(sigTypeBuf)) {
        fclose(fp);
        return false;
    }
    size_t sigSize = SignatureBlockBytes(ReadU32BE(sigTypeBuf));
    if (sigSize == 0u || sigSize + 0x9Eu > tmdSize ||
        sigSize + 0x9Eu > static_cast<uint64_t>(LONG_MAX) - tmdOff) {
        fclose(fp);
        return false;
    }
    if (fseek(fp, static_cast<long>(tmdOff + sigSize + 0x9Cu), SEEK_SET) != 0) {
        fclose(fp);
        return false;
    }
    uint8_t verBuf[2];
    if (fread(verBuf, 1u, sizeof(verBuf), fp) != sizeof(verBuf)) {
        fclose(fp);
        return false;
    }
    fclose(fp);
    *outVersion = ReadU16BE(verBuf);
    return true;
}

bool PortBannerShouldPatchUpdaterCia(int preset, bool haveInstalledVer, uint16_t installedVer,
                                     bool haveReleaseVer, uint16_t releaseVer)
{
    if (PortBannerClampPreset(preset) != PORT_BANNER_PRESET_DEFAULT)
        return true;
    return haveInstalledVer && haveReleaseVer && releaseVer <= installedVer;
}

PortBannerStatus PortBannerApplySelfRepack(uint64_t titleId, const char *gameRootDir,
                                           const char *userDir, int preset,
                                           const char *appVersion,
                                           PortBannerProgressFn progressCb, void *progressCtx,
                                           uint32_t *outResult)
{
    if (outResult)
        *outResult = 0u;
#ifdef __3DS__
    if (!PortBannerSysIsInstalledCia(titleId))
        return PORT_BANNER_ERR_NOT_CIA;
    if (!PortBannerSysHasLumaPxi())
        return PORT_BANNER_ERR_NO_LUMA;

    int cleanPreset = PortBannerClampPreset(preset);
    if (cleanPreset != PORT_BANNER_PRESET_DEFAULT)
        cleanPreset = PORT_BANNER_PRESET_GROVE_STREET;
    if (progressCb)
        progressCb(0u, 100u, progressCtx);

    std::vector<uint8_t> cbmd;
    std::vector<uint8_t> smdh;
    uint32_t payloadHash = 0u;
    if (!BuildBannerPayloadWithProgress(gameRootDir, cleanPreset, GTASA_CIA_NAME, GTASA_CIA_LONG_NAME,
                                        GTASA_CIA_AUTHOR, &cbmd, &smdh, &payloadHash,
                                        progressCb, progressCtx)) {
        return PORT_BANNER_ERR_BAD_CIA;
    }

    if (progressCb)
        progressCb(15u, 100u, progressCtx);

    ScaledProgressCtx scaled = {progressCb, progressCtx, 15u, 84u};
    PortBannerStatus status = PortBannerSysSelfRepack(
        titleId, cbmd.data(), static_cast<uint32_t>(cbmd.size()),
        smdh.data(), static_cast<uint32_t>(smdh.size()),
        progressCb ? ScaledProgressForward : NULL,
        progressCb ? &scaled : NULL, outResult);

    if (status == PORT_BANNER_OK) {
        if (progressCb)
            progressCb(100u, 100u, progressCtx);
        PortBannerState state;
        std::memset(&state, 0, sizeof(state));
        state.prompted = true;
        state.declined = (cleanPreset == PORT_BANNER_PRESET_DEFAULT);
        state.wantedPreset = cleanPreset;
        state.appliedPreset = cleanPreset;
        std::snprintf(state.appliedVersion, sizeof(state.appliedVersion), "%s",
                      appVersion ? appVersion : "");
        state.appliedHash = payloadHash;
        if (!PortBannerSaveState(userDir, state))
            PortDiagEvent("banner state save failed", userDir ? userDir : "");
    }
    return status;
#else
    (void)titleId;
    (void)gameRootDir;
    (void)userDir;
    (void)preset;
    (void)appVersion;
    (void)progressCb;
    (void)progressCtx;
    return PORT_BANNER_ERR_NOT_CIA;
#endif
}

PortBannerStatus PortBannerPatchAndInstallUpdaterCia(const char *ciaPath, uint64_t titleId,
                                                     const char *gameRootDir, const char *userDir,
                                                     int preset, const char *targetVersion,
                                                     PortBannerProgressFn progressCb, void *progressCtx,
                                                     uint32_t *outResult)
{
    if (outResult)
        *outResult = 0u;
#ifdef __3DS__
    int cleanPreset = PortBannerClampPreset(preset);
    if (cleanPreset != PORT_BANNER_PRESET_DEFAULT)
        cleanPreset = PORT_BANNER_PRESET_GROVE_STREET;
    uint16_t installedVer = 0u;
    bool haveInstalledVer = PortBannerSysQueryTmdVersion(titleId, &installedVer);

    std::vector<uint8_t> cbmd;
    std::vector<uint8_t> smdh;
    uint32_t payloadHash = 0u;
    if (cleanPreset != PORT_BANNER_PRESET_DEFAULT) {
        if (!PortBannerBuildPayload(gameRootDir, cleanPreset, GTASA_CIA_NAME, GTASA_CIA_LONG_NAME,
                                    GTASA_CIA_AUTHOR, &cbmd, &smdh, &payloadHash)) {
            return PORT_BANNER_ERR_BAD_CIA;
        }
    }

    PortBannerStatus status = PortBannerSysInstallPatchedCiaFile(
        ciaPath, titleId, haveInstalledVer, installedVer,
        cbmd.empty() ? NULL : cbmd.data(), static_cast<uint32_t>(cbmd.size()),
        smdh.empty() ? NULL : smdh.data(), static_cast<uint32_t>(smdh.size()),
        progressCb, progressCtx, outResult);

    if (status == PORT_BANNER_OK && cleanPreset != PORT_BANNER_PRESET_DEFAULT) {
        PortBannerState state;
        std::memset(&state, 0, sizeof(state));
        state.prompted = true;
        state.declined = false;
        state.wantedPreset = cleanPreset;
        state.appliedPreset = cleanPreset;
        std::snprintf(state.appliedVersion, sizeof(state.appliedVersion), "%s",
                      targetVersion ? targetVersion : "");
        state.appliedHash = payloadHash;
        if (!PortBannerSaveState(userDir, state))
            PortDiagEvent("banner state save failed", userDir ? userDir : "");
    }
    return status;
#else
    (void)ciaPath;
    (void)titleId;
    (void)gameRootDir;
    (void)userDir;
    (void)preset;
    (void)targetVersion;
    (void)progressCb;
    (void)progressCtx;
    return PORT_BANNER_ERR_NOT_CIA;
#endif
}

#ifdef __3DS__
extern "C" PortUpdateBannerResult PortBannerDefaultUpdaterHook(
    const char *ciaPath, const char *targetVersion,
    PortUpdateBannerStageFn onStage, PortUpdateBannerProgressFn onProgress,
    PortUpdateBannerCancelFn shouldCancel, void *ctx,
    uint32_t *resultOut, char *errorOut, size_t errorSize)
{
    if (resultOut)
        *resultOut = 0u;
    if (errorOut && errorSize > 0u)
        errorOut[0] = '\0';

    const uint64_t titleId = 0x0004000000000000ULL | (static_cast<uint64_t>(GTASA_3DS_CIA_UNIQUE_ID) << 8);
    // Always apply the default 3D banner on updates unless the build carries custom branding.
    const int preset = (GTASA_3DS_CUSTOM_BRANDING != 0)
                           ? PORT_BANNER_PRESET_DEFAULT
                           : PORT_BANNER_PRESET_GROVE_STREET;

    uint16_t installedVer = 0u;
    const bool haveInstalledVer = PortBannerSysQueryTmdVersion(titleId, &installedVer);
    uint16_t releaseVer = 0u;
    const bool haveReleaseVer = PortBannerReadCiaTmdVersion(ciaPath, &releaseVer);

    if (!PortBannerShouldPatchUpdaterCia(preset, haveInstalledVer, installedVer, haveReleaseVer, releaseVer))
        return PORT_UPDATE_BANNER_PASSTHROUGH;

    if (shouldCancel && shouldCancel(ctx))
        return PORT_UPDATE_BANNER_CANCELLED;

    std::vector<uint8_t> cbmd;
    std::vector<uint8_t> smdh;
    uint32_t payloadHash = 0u;
    bool deferredBanner = false;
    if (preset != PORT_BANNER_PRESET_DEFAULT) {
        bool buildOk = false;
        if (PortBannerHasRequiredAssets(getDvdGamePath())) {
            if (onStage)
                onStage(PORT_UPDATE_VERIFYING, PortLocGet("upd.status.applying_banner"), ctx);
            UpdaterCancelBridge cancelBridge = {shouldCancel, ctx};
            buildOk = BuildBannerPayloadWithProgress(
                getDvdGamePath(), preset, GTASA_CIA_NAME, GTASA_CIA_LONG_NAME,
                GTASA_CIA_AUTHOR, &cbmd, &smdh, &payloadHash, NULL, NULL,
                shouldCancel ? UpdaterCancelForward : NULL,
                shouldCancel ? &cancelBridge : NULL);
            if (!buildOk && shouldCancel && shouldCancel(ctx))
                return PORT_UPDATE_BANNER_CANCELLED;
        }
        if (!buildOk) {
            // Defer banner persistence until the updated CIA install succeeds.
            PortDiagEvent("banner apply deferred", "updater fallback");
            cbmd.clear();
            smdh.clear();
            payloadHash = 0u;
            if (!haveInstalledVer || !haveReleaseVer || releaseVer > installedVer) {
                PortUpdateRecordDeferredBanner();
                return PORT_UPDATE_BANNER_PASSTHROUGH;
            }
            deferredBanner = true;
        }
    }

    if (shouldCancel && shouldCancel(ctx))
        return PORT_UPDATE_BANNER_CANCELLED;

    if (onStage)
        onStage(PORT_UPDATE_INSTALLING, PortLocGet("upd.status.installing"), ctx);

    UpdaterProgressBridge bridge = {onProgress, ctx};
    uint32_t sysResult = 0u;
    PortBannerStatus status = PortBannerSysInstallPatchedCiaFile(
        ciaPath, titleId, haveInstalledVer, installedVer,
        cbmd.empty() ? NULL : cbmd.data(), static_cast<uint32_t>(cbmd.size()),
        smdh.empty() ? NULL : smdh.data(), static_cast<uint32_t>(smdh.size()),
        onProgress ? UpdaterProgressForward : NULL,
        onProgress ? &bridge : NULL, &sysResult);

    if (status == PORT_BANNER_OK) {
        if (deferredBanner) {
            PortBannerState pending;
            std::memset(&pending, 0, sizeof(pending));
            pending.prompted = false;
            pending.declined = false;
            pending.wantedPreset = PORT_BANNER_PRESET_GROVE_STREET;
            pending.appliedPreset = PORT_BANNER_PRESET_DEFAULT;
            if (!PortBannerSaveState(PortGameUserDirectory(), pending))
                PortDiagEvent("banner state save failed", "updater deferred");
        } else if (preset != PORT_BANNER_PRESET_DEFAULT) {
            PortBannerState state;
            std::memset(&state, 0, sizeof(state));
            state.prompted = true;
            state.declined = false;
            state.wantedPreset = preset;
            state.appliedPreset = preset;
            std::snprintf(state.appliedVersion, sizeof(state.appliedVersion), "%s",
                          targetVersion ? targetVersion : "");
            state.appliedHash = payloadHash;
            if (!PortBannerSaveState(PortGameUserDirectory(), state))
                PortDiagEvent("banner state save failed", "updater applied");
#ifndef GTASA_3DS_SEPARATE_ROOT
            if (PortDataBothAvailable()) {
                const char *otherUserDir = PortDataIsPs2() ? GTASA_3DS_USER_PATH : GTASA_3DS_PS2_USER_PATH;
                PortBannerMirrorState(otherUserDir, state);
            }
#endif
            PortUpdateRecordAppliedBannerPreset(preset);
        }
        return PORT_UPDATE_BANNER_INSTALLED;
    }

    if (resultOut)
        *resultOut = sysResult;
    if (errorOut && errorSize > 0u)
        std::snprintf(errorOut, errorSize, "%s", PortLocGet("upd.status.banner_failed"));
    return PORT_UPDATE_BANNER_FAILED;
}
#endif
