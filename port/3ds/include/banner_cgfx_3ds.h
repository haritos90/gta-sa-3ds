#ifndef GTASA_3DS_BANNER_CGFX_H
#define GTASA_3DS_BANNER_CGFX_H

#include <cstddef>
#include <cstdint>
#include <vector>

enum PortBannerLimits : uint32_t {
    PORT_BANNER_MAX_CGFX_BYTES = 512u * 1024u,
    PORT_BANNER_AUDIO_SAMPLE_RATE = 22050u,
    PORT_BANNER_MAX_AUDIO_SAMPLES_PER_CH = 66150u,
    PORT_BANNER_SMDH_BYTES = 0x36C0u,
    PORT_BANNER_MAX_VERTICES = 65535u,
    PORT_BANNER_NAME_CAPACITY = 24u,
};

enum PortBannerResult : int32_t {
    PORT_BANNER_CGFX_OK = 0,
    PORT_BANNER_CGFX_ERR_INVALID_ARG = -1,
    PORT_BANNER_CGFX_ERR_DUPLICATE_NAME = -2,
    PORT_BANNER_CGFX_ERR_BAD_TEXTURE_DIM = -3,
    PORT_BANNER_CGFX_ERR_BAD_INDEX = -4,
    PORT_BANNER_CGFX_ERR_TOO_LARGE = -5,
    PORT_BANNER_CGFX_ERR_AUDIO_TOO_LONG = -6,
    PORT_BANNER_CGFX_ERR_CORRUPT_STREAM = -7,
};

enum PortBannerTextureFormat : uint32_t {
    PORT_BANNER_TEX_RGBA4 = 0,
    PORT_BANNER_TEX_RGB565 = 1,
    PORT_BANNER_TEX_RGBA5551 = 2,
    PORT_BANNER_TEX_RGB8 = 3,
    PORT_BANNER_TEX_ETC1 = 4,
};

// Packed 24-byte interleaved vertex matching the three CGFX attribute streams.
struct PortBannerVertex {
    float x;
    float y;
    float z;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
    float u;
    float v;
};

static_assert(sizeof(PortBannerVertex) == 24u, "PortBannerVertex must be 24 bytes");
static_assert(offsetof(PortBannerVertex, x) == 0u, "Position starts at byte offset 0");
static_assert(offsetof(PortBannerVertex, r) == 12u, "Color starts at byte offset 12");
static_assert(offsetof(PortBannerVertex, u) == 16u, "TexCoord0 starts at byte offset 16");

struct PortBannerTexture {
    char name[PORT_BANNER_NAME_CAPACITY];
    uint16_t width;
    uint16_t height;
    PortBannerTextureFormat format;
    const uint8_t *rgba;
};

struct PortBannerMaterial {
    char name[PORT_BANNER_NAME_CAPACITY];
    uint16_t textureIndex;
    bool translucent;
    bool doubleSided;
    bool clampUv;
};

struct PortBannerMesh {
    char name[PORT_BANNER_NAME_CAPACITY];
    uint16_t materialIndex;
    const PortBannerVertex *vertices;
    uint32_t vertexCount;
    const uint16_t *indices;
    uint32_t indexCount;
};

struct PortBannerScene {
    const PortBannerTexture *textures;
    uint32_t textureCount;
    const PortBannerMaterial *materials;
    uint32_t materialCount;
    const PortBannerMesh *meshes;
    uint32_t meshCount;
    const int16_t *audioPcmStereo;
    uint32_t audioSampleCountPerChannel;
    uint32_t audioSampleRate;
};

struct PortBannerPatriciaNode {
    int32_t refBit;
    uint16_t left;
    uint16_t right;
    uint32_t nameIndex;
};

inline constexpr const char *PORT_BANNER_DEFAULT_SHORT_TITLE = "GTA San Andreas";
inline constexpr const char *PORT_BANNER_DEFAULT_LONG_TITLE = "GTA San Andreas for New Nintendo 3DS";
inline constexpr const char *PORT_BANNER_DEFAULT_PUBLISHER = "Community port";

bool PortBannerBuildPatriciaTrie(const char *const *names, uint32_t count,
                                 std::vector<PortBannerPatriciaNode> &outNodes,
                                 PortBannerResult *outError = nullptr);

uint32_t PortBannerLookupPatriciaTrie(const PortBannerPatriciaNode *nodes, uint32_t nodeCount,
                                      const char *const *names, uint32_t nameCount, const char *key);

bool PortBannerComputeSceneBounds(const PortBannerScene &scene, float outCenter[3], float outSize[3],
                                  PortBannerResult *outError = nullptr);

bool PortBannerBuildCgfx(const PortBannerScene &scene, std::vector<uint8_t> &outCgfx,
                         PortBannerResult *outError = nullptr);

bool PortBannerLz11Compress(const uint8_t *input, size_t inputSize, std::vector<uint8_t> &outCompressed,
                            PortBannerResult *outError = nullptr);

bool PortBannerLz11Decompress(const uint8_t *input, size_t inputSize, std::vector<uint8_t> &outRaw,
                              PortBannerResult *outError = nullptr);

bool PortBannerBuildCwav(const int16_t *pcmInterleaved, uint32_t samplesPerChannel, uint32_t channels,
                         uint32_t sampleRate, std::vector<uint8_t> &outCwav,
                         PortBannerResult *outError = nullptr);

bool PortBannerBuildCbmd(const uint8_t *cgfxData, size_t cgfxSize, const uint8_t *cwavData, size_t cwavSize,
                         std::vector<uint8_t> &outCbmd, PortBannerResult *outError = nullptr);

bool PortBannerBuildSceneCbmd(const PortBannerScene &scene, std::vector<uint8_t> &outCbmd,
                              PortBannerResult *outError = nullptr);

bool PortBannerBuildSmdh(const char *shortTitle, const char *longTitle, const char *publisher,
                         const uint8_t *iconRgba, uint16_t iconWidth, uint16_t iconHeight,
                         uint8_t outSmdh[PORT_BANNER_SMDH_BYTES], PortBannerResult *outError = nullptr);

bool PortBannerBuildSmdh(const char *shortTitle, const char *longTitle, const char *publisher,
                         const uint8_t *iconRgba, uint16_t iconWidth, uint16_t iconHeight,
                         std::vector<uint8_t> &outSmdh, PortBannerResult *outError = nullptr);

#endif
