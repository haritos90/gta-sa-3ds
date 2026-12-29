#ifndef GTASA_PORT_BANNER_ASSETS_3DS_H
#define GTASA_PORT_BANNER_ASSETS_3DS_H

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

enum PortBannerPreset {
  PORT_BANNER_PRESET_DEFAULT = 0,
  PORT_BANNER_PRESET_GROVE_STREET = 1,
  PORT_BANNER_PRESET_GROVE_SHOOTOUT = 2,
  PORT_BANNER_PRESET_LSPD_CHASE = 3,
  PORT_BANNER_PRESET_ICONIC_RIDE = 4,
  PORT_BANNER_PRESET_COUNT = 5
};

enum PortBannerExtractStatus {
  PORT_BANNER_EXTRACT_OK = 0,
  PORT_BANNER_EXTRACT_MISSING_DATA = 1,
  PORT_BANNER_EXTRACT_FALLBACK_NEUTRAL = 2
};

enum PortBannerAssetTexFormat {
  PORT_BANNER_ASSET_TEX_RGB565 = 0,
  PORT_BANNER_ASSET_TEX_RGBA4 = 1,
  PORT_BANNER_ASSET_TEX_RGB8 = 2,
  PORT_BANNER_ASSET_TEX_ETC1 = 3
};

enum {
  PORT_BANNER_CGFX_BUDGET_BYTES = 512 * 1024,
  PORT_BANNER_CGFX_TARGET_BYTES = 506 * 1024,
  PORT_BANNER_MAX_MODEL_VERTICES = 6000,
  PORT_BANNER_MAX_MODEL_TRIANGLES = 4000,
  PORT_BANNER_MAX_SCENE_VERTICES = 36000,
  PORT_BANNER_MAX_SCENE_TEXTURES = 28
};

struct PortBannerAssetVertex {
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

struct PortBannerAssetTexture {
  std::string name;
  uint16_t width;
  uint16_t height;
  std::vector<uint8_t> rgba;
  PortBannerAssetTexFormat formatHint;
};

struct PortBannerAssetMaterial {
  std::string name;
  int32_t textureIndex;
  bool translucent;
  bool doubleSided;
  bool clampUv;
};

struct PortBannerAssetMesh {
  std::string name;
  int32_t materialIndex;
  std::vector<PortBannerAssetVertex> vertices;
  std::vector<uint16_t> indices;
  float bboxCenter[3];
  float bboxSize[3];
};

struct PortBannerExtractedScene {
  PortBannerPreset preset;
  std::vector<PortBannerAssetTexture> textures;
  std::vector<PortBannerAssetMaterial> materials;
  std::vector<PortBannerAssetMesh> meshes;
  uint32_t estimatedCgfxBytes;
  uint32_t totalVertices;
  uint32_t totalTriangles;
  uint32_t skippedModModels;
  bool usedPs2Fallback;

  PortBannerExtractedScene()
      : preset(PORT_BANNER_PRESET_DEFAULT),
        estimatedCgfxBytes(0),
        totalVertices(0),
        totalTriangles(0),
        skippedModModels(0),
        usedPs2Fallback(false) {}
};

struct PortBannerExtractedIcon {
  static const uint16_t kWidth = 48;
  static const uint16_t kHeight = 48;

  uint16_t width;
  uint16_t height;
  std::vector<uint8_t> rgba;
  bool usedPs2Fallback;

  PortBannerExtractedIcon() : width(0), height(0), usedPs2Fallback(false) {}
};

struct PortBannerExtractedAudio {
  static const uint32_t kTargetSampleRate = 22050;
  static const uint32_t kMaxFrames = 60638;

  uint32_t sampleRate;
  uint16_t channels;
  uint32_t numFrames;
  std::vector<int16_t> samples;
  bool usedPs2Fallback;

  PortBannerExtractedAudio()
      : sampleRate(0), channels(0), numFrames(0), usedPs2Fallback(false) {}
};

const char *PortBannerPresetName(PortBannerPreset preset);

uint32_t PortBannerEstimateCgfxBytes(const PortBannerExtractedScene &scene);

bool PortBannerDecodePs2VagBlock(const uint8_t block[16],
                                 int16_t outSamples[28], int32_t *hist1,
                                 int32_t *hist2, bool *outEnd);

bool PortBannerHasRequiredAssets(const char *gameRootDir);
uint32_t PortBannerComputeAssetsSignature(const char *gameRootDir);

PortBannerExtractStatus PortBannerExtractScene(
    const char *gameRoot, PortBannerPreset preset,
    PortBannerExtractedScene *outScene);

PortBannerExtractStatus PortBannerExtractIcon(
    const char *gameRoot, PortBannerExtractedIcon *outIcon);

PortBannerExtractStatus PortBannerExtractJingle(
    const char *gameRoot, PortBannerExtractedAudio *outAudio,
    int tuneIndex = 0);

#endif
