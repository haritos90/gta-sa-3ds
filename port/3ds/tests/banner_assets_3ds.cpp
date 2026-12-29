#include "banner_assets_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

static int gFailures = 0;

#define EXPECT_TRUE(cond, msg)                                                \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));       \
      ++gFailures;                                                            \
    }                                                                         \
  } while (0)

static void PutU16(std::vector<uint8_t> *b, uint16_t v) {
  b->push_back(static_cast<uint8_t>(v & 0xFFu));
  b->push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

static void PutI16(std::vector<uint8_t> *b, int16_t v) {
  PutU16(b, static_cast<uint16_t>(v));
}

static void PutU32(std::vector<uint8_t> *b, uint32_t v) {
  b->push_back(static_cast<uint8_t>(v & 0xFFu));
  b->push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  b->push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  b->push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

static void PutI32(std::vector<uint8_t> *b, int32_t v) {
  PutU32(b, static_cast<uint32_t>(v));
}

static void PutF32(std::vector<uint8_t> *b, float f) {
  uint32_t bits = 0;
  memcpy(&bits, &f, sizeof(bits));
  PutU32(b, bits);
}

static void PutFixedStr(std::vector<uint8_t> *b, const char *s, size_t n) {
  size_t len = strlen(s);
  for (size_t i = 0; i < n; ++i) {
    b->push_back(i < len ? static_cast<uint8_t>(s[i]) : 0u);
  }
}

static std::vector<uint8_t> WrapChunk(uint32_t type,
                                      const std::vector<uint8_t> &payload,
                                      uint32_t ver = 0x1803FFFFu) {
  std::vector<uint8_t> out;
  out.reserve(12u + payload.size());
  PutU32(&out, type);
  PutU32(&out, static_cast<uint32_t>(payload.size()));
  PutU32(&out, ver);
  out.insert(out.end(), payload.begin(), payload.end());
  return out;
}

static void AppendVec(std::vector<uint8_t> *dst,
                      const std::vector<uint8_t> &src) {
  dst->insert(dst->end(), src.begin(), src.end());
}

static std::vector<uint8_t> WrapStringChunk(const char *s) {
  size_t len = strlen(s) + 1u;
  size_t padded = (len + 3u) & ~3u;
  std::vector<uint8_t> p(padded, 0u);
  memcpy(p.data(), s, len);
  return WrapChunk(0x0002u, p);
}

static bool WriteFile(const std::string &path, const std::vector<uint8_t> &data) {
  FILE *fp = fopen(path.c_str(), "wb");
  if (!fp) return false;
  bool ok = data.empty() || fwrite(data.data(), 1, data.size(), fp) == data.size();
  fclose(fp);
  return ok;
}

static bool WriteTextFile(const std::string &path, const char *text) {
  std::vector<uint8_t> bytes(text, text + strlen(text));
  return WriteFile(path, bytes);
}

static void MakeDir(const std::string &path) {
  mkdir(path.c_str(), 0755);
}

static void RemoveTree(const std::string &root) {
  // Remove known test subdirectories without invoking a shell.
  static const char *const kFiles[] = {
      "models/gta3.img",          "MODELS/GTA3.IMG",
      "models/generic/vehicle.txd", "models/generic/VEHICLE.TXD",
      "models/txd/LOADSCS.txd",   "models/txd/LOADSUK.txd",
      "models/txd/LOADSCS.TXD",   "models/txd/LOADSJP.TXD",
      "data/carcols.dat",
      "DATA/CARCOLS.DAT",         "audio/CONFIG/BankLkup.dat",
      "audio/CONFIG/PakFiles.dat", "audio/SFX/GENRL",
      "audio/SFX/GENRL01.PAK",    "audio/SFX/GENRL.PAK",
      "audio/CONFIG/BANKLKUP.DAT",
      "audio/CONFIG/PAKFILES.DAT"};
  for (size_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); ++i) {
    unlink((root + "/" + kFiles[i]).c_str());
  }
  static const char *const kDirs[] = {
      "models/generic", "models/txd", "models", "MODELS",
      "data",           "DATA",       "audio/CONFIG",
      "audio/SFX",      "audio"};
  for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); ++i) {
    rmdir((root + "/" + kDirs[i]).c_str());
  }
  rmdir(root.c_str());
}

// ---------------------------------------------------------------------------
// Synthetic TXD builders (D3D9 RGBA8 / RGB565 / DXT1 / DXT5 / PAL8 + PS2 PAL8).
// ---------------------------------------------------------------------------

static std::vector<uint8_t> BuildD3d9RgbaTexture(const char *name,
                                                 uint16_t w,
                                                 uint16_t h,
                                                 const uint8_t *rgba,
                                                 bool hasAlpha) {
  std::vector<uint8_t> s;
  PutU32(&s, 9u);  // D3D9
  PutU32(&s, 0x00001106u);
  PutFixedStr(&s, name, 32u);
  PutFixedStr(&s, "", 32u);
  PutU32(&s, hasAlpha ? 0x0500u : 0x0600u);
  PutU32(&s, hasAlpha ? 21u : 22u);  // A8R8G8B8 or X8R8G8B8
  PutU16(&s, w);
  PutU16(&s, h);
  s.push_back(32u);
  s.push_back(1u);
  s.push_back(4u);
  s.push_back(hasAlpha ? 1u : 0u);
  uint32_t dataSize = static_cast<uint32_t>(w) * h * 4u;
  PutU32(&s, dataSize);
  for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
    // D3D9 A8R8G8B8 is stored in BGRA byte order.
    s.push_back(rgba[i * 4u + 2u]);
    s.push_back(rgba[i * 4u + 1u]);
    s.push_back(rgba[i * 4u + 0u]);
    s.push_back(hasAlpha ? rgba[i * 4u + 3u] : 255u);
  }
  std::vector<uint8_t> tn = WrapChunk(0x0001u, s);
  AppendVec(&tn, WrapChunk(0x0003u, std::vector<uint8_t>()));
  return WrapChunk(0x0015u, tn);
}

static std::vector<uint8_t> BuildD3d9Dxt1SolidTexture(const char *name,
                                                      uint16_t w,
                                                      uint16_t h,
                                                      uint16_t rgb565) {
  std::vector<uint8_t> s;
  PutU32(&s, 9u);
  PutU32(&s, 0x00001106u);
  PutFixedStr(&s, name, 32u);
  PutFixedStr(&s, "", 32u);
  PutU32(&s, 0x0200u);
  PutU32(&s, 0x31545844u);  // DXT1
  PutU16(&s, w);
  PutU16(&s, h);
  s.push_back(16u);
  s.push_back(1u);
  s.push_back(4u);
  s.push_back(0u);
  uint32_t blocks = ((w + 3u) / 4u) * ((h + 3u) / 4u);
  PutU32(&s, blocks * 8u);
  for (uint32_t b = 0; b < blocks; ++b) {
    PutU16(&s, rgb565);
    PutU16(&s, 0u);
    PutU32(&s, 0u);  // All pixels select color 0.
  }
  std::vector<uint8_t> tn = WrapChunk(0x0001u, s);
  AppendVec(&tn, WrapChunk(0x0003u, std::vector<uint8_t>()));
  return WrapChunk(0x0015u, tn);
}

static std::vector<uint8_t> BuildPs2Pal8Texture(const char *name,
                                                uint16_t w,
                                                uint16_t h,
                                                uint8_t r,
                                                uint8_t g,
                                                uint8_t b,
                                                uint8_t gsAlpha) {
  std::vector<uint8_t> plat;
  PutU32(&plat, 0x00325350u);  // "PS2\0"
  PutU32(&plat, 0x00001106u);

  // Fill every palette slot with the same color so twiddle layout is invariant.
  uint32_t levelSize = static_cast<uint32_t>(w) * h;
  uint32_t sysMemSize = 0x50u + levelSize;
  std::vector<uint8_t> hdr;
  PutI32(&hdr, w);
  PutI32(&hdr, h);
  PutI32(&hdr, 8);
  PutU16(&hdr, 0x2504u);  // PAL8 | 8888 | texture
  PutU16(&hdr, 2u);       // version 2
  PutU32(&hdr, 0x13u << 20);  // PSMT8
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, sysMemSize);
  PutU32(&hdr, 0x50u + 256u * 4u);
  PutU32(&hdr, 0u);
  PutU32(&hdr, 0u);

  std::vector<uint8_t> pix(sysMemSize + 0x50u + 256u * 4u, 0u);
  uint8_t *pal = pix.data() + sysMemSize + 0x50u;
  for (int i = 0; i < 256; ++i) {
    pal[i * 4 + 0] = r;
    pal[i * 4 + 1] = g;
    pal[i * 4 + 2] = b;
    pal[i * 4 + 3] = gsAlpha;
  }

  std::vector<uint8_t> rasInner = WrapChunk(0x0001u, hdr);
  AppendVec(&rasInner, WrapChunk(0x0001u, pix));
  std::vector<uint8_t> tn = WrapChunk(0x0001u, plat);
  AppendVec(&tn, WrapStringChunk(name));
  AppendVec(&tn, WrapStringChunk(""));
  AppendVec(&tn, WrapChunk(0x0001u, rasInner));
  AppendVec(&tn, WrapChunk(0x0003u, std::vector<uint8_t>()));
  return WrapChunk(0x0015u, tn);
}

static std::vector<uint8_t> WrapTxd(
    const std::vector<std::vector<uint8_t> > &texChunks) {
  std::vector<uint8_t> hdr;
  PutU16(&hdr, static_cast<uint16_t>(texChunks.size()));
  PutU16(&hdr, 0u);
  std::vector<uint8_t> body = WrapChunk(0x0001u, hdr);
  for (size_t i = 0; i < texChunks.size(); ++i) {
    AppendVec(&body, texChunks[i]);
  }
  AppendVec(&body, WrapChunk(0x0003u, std::vector<uint8_t>()));
  return WrapChunk(0x0016u, body);
}

// ---------------------------------------------------------------------------
// Synthetic DFF builders (vehicles, RpHAnim+RpSkin peds, weapons, PS2 native).
// ---------------------------------------------------------------------------

struct TestMatSpec {
  uint8_t r, g, b, a;
  const char *texName;
  uint32_t ps2Pipe;
};

static std::vector<uint8_t> BuildMaterialChunk(const TestMatSpec &ms) {
  std::vector<uint8_t> s;
  PutU32(&s, 0u);
  s.push_back(ms.r);
  s.push_back(ms.g);
  s.push_back(ms.b);
  s.push_back(ms.a);
  PutU32(&s, 0u);
  bool hasTex = (ms.texName && ms.texName[0] != '\0');
  PutU32(&s, hasTex ? 1u : 0u);
  PutF32(&s, 1.0f);
  PutF32(&s, 0.0f);
  PutF32(&s, 1.0f);
  std::vector<uint8_t> body = WrapChunk(0x0001u, s);
  if (hasTex) {
    std::vector<uint8_t> ts;
    PutU32(&ts, 0x00001106u);
    std::vector<uint8_t> tc = WrapChunk(0x0001u, ts);
    AppendVec(&tc, WrapStringChunk(ms.texName));
    AppendVec(&tc, WrapStringChunk(""));
    AppendVec(&tc, WrapChunk(0x0003u, std::vector<uint8_t>()));
    AppendVec(&body, WrapChunk(0x0006u, tc));
  }
  std::vector<uint8_t> extBody;
  if (ms.ps2Pipe != 0u) {
    std::vector<uint8_t> rtr;
    PutU32(&rtr, 0x0131u);
    PutU32(&rtr, ms.ps2Pipe);
    AppendVec(&extBody, WrapChunk(0x001Fu, rtr));
  }
  AppendVec(&body, WrapChunk(0x0003u, extBody));
  return WrapChunk(0x0007u, body);
}

static std::vector<uint8_t> BuildBoxGeom(float hx,
                                         float hy,
                                         float hz,
                                         const TestMatSpec &mat,
                                         bool withSkin = false,
                                         uint8_t skinBone = 0) {
  static const float kV[8][3] = {
      {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
      {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1}};
  static const uint16_t kT[12][3] = {
      {4, 5, 6}, {4, 6, 7}, {0, 2, 1}, {0, 3, 2}, {0, 1, 5}, {0, 5, 4},
      {3, 7, 6}, {3, 6, 2}, {1, 2, 6}, {1, 6, 5}, {0, 4, 7}, {0, 7, 3}};

  std::vector<uint8_t> gs;
  PutU32(&gs, 0x00010016u);  // POS | TEX1 | NORMALS | 1 tex set
  PutU32(&gs, 12u);
  PutU32(&gs, 8u);
  PutU32(&gs, 1u);
  for (int i = 0; i < 8; ++i) {
    PutF32(&gs, (kV[i][0] > 0) ? 1.0f : 0.0f);
    PutF32(&gs, (kV[i][1] > 0) ? 1.0f : 0.0f);
  }
  for (int t = 0; t < 12; ++t) {
    PutU32(&gs, (static_cast<uint32_t>(kT[t][0]) << 16) | kT[t][1]);
    PutU32(&gs, (static_cast<uint32_t>(kT[t][2]) << 16) | 0u);
  }
  // Morph target 0 bounding sphere + points + normals.
  PutF32(&gs, 0.0f);
  PutF32(&gs, 0.0f);
  PutF32(&gs, 0.0f);
  PutF32(&gs, 2.0f);
  PutU32(&gs, 1u);
  PutU32(&gs, 1u);
  for (int i = 0; i < 8; ++i) {
    PutF32(&gs, kV[i][0] * hx);
    PutF32(&gs, kV[i][1] * hy);
    PutF32(&gs, kV[i][2] * hz);
  }
  for (int i = 0; i < 8; ++i) {
    float inv = 1.0f / sqrtf(3.0f);
    PutF32(&gs, kV[i][0] * inv);
    PutF32(&gs, kV[i][1] * inv);
    PutF32(&gs, kV[i][2] * inv);
  }

  std::vector<uint8_t> mlS;
  PutI32(&mlS, 1);
  PutI32(&mlS, -1);
  std::vector<uint8_t> ml = WrapChunk(0x0001u, mlS);
  AppendVec(&ml, BuildMaterialChunk(mat));

  std::vector<uint8_t> ext;
  std::vector<uint8_t> bm;
  PutU32(&bm, 0u);   // trilist
  PutU32(&bm, 1u);   // 1 mesh
  PutU32(&bm, 36u);  // total indices
  PutU32(&bm, 36u);
  PutU32(&bm, 0u);
  for (int t = 0; t < 12; ++t) {
    PutU32(&bm, kT[t][0]);
    PutU32(&bm, kT[t][1]);
    PutU32(&bm, kT[t][2]);
  }
  AppendVec(&ext, WrapChunk(0x050Eu, bm));

  if (withSkin) {
    std::vector<uint8_t> sk;
    const uint32_t nb = 4u;
    PutU32(&sk, nb | (1u << 8) | (1u << 16));
    sk.push_back(skinBone);
    for (int v = 0; v < 8; ++v) PutU32(&sk, skinBone);
    for (int v = 0; v < 8; ++v) {
      PutF32(&sk, 1.0f);
      PutF32(&sk, 0.0f);
      PutF32(&sk, 0.0f);
      PutF32(&sk, 0.0f);
    }
    for (uint32_t b = 0; b < nb; ++b) {
      // Identity inverse bind matrix (16 floats = 64 bytes).
      float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
      for (int k = 0; k < 16; ++k) PutF32(&sk, id[k]);
    }
    AppendVec(&ext, WrapChunk(0x0116u, sk));
  }

  std::vector<uint8_t> body = WrapChunk(0x0001u, gs);
  AppendVec(&body, WrapChunk(0x0008u, ml));
  AppendVec(&body, WrapChunk(0x0003u, ext));
  return WrapChunk(0x000Fu, body);
}

struct FrameSpec {
  const char *name;
  int32_t parent;
  float px, py, pz;
  int32_t hanimId;
  std::vector<int32_t> hanimHierarchyIds;
};

static std::vector<uint8_t> BuildClump(
    const std::vector<FrameSpec> &frames,
    const std::vector<std::vector<uint8_t> > &geoms,
    const std::vector<std::pair<int32_t, int32_t> > &atomics) {
  std::vector<uint8_t> cs;
  PutI32(&cs, static_cast<int32_t>(atomics.size()));
  PutI32(&cs, 0);
  PutI32(&cs, 0);

  std::vector<uint8_t> fls;
  PutI32(&fls, static_cast<int32_t>(frames.size()));
  for (size_t i = 0; i < frames.size(); ++i) {
    PutF32(&fls, 1.0f); PutF32(&fls, 0.0f); PutF32(&fls, 0.0f);
    PutF32(&fls, 0.0f); PutF32(&fls, 1.0f); PutF32(&fls, 0.0f);
    PutF32(&fls, 0.0f); PutF32(&fls, 0.0f); PutF32(&fls, 1.0f);
    PutF32(&fls, frames[i].px);
    PutF32(&fls, frames[i].py);
    PutF32(&fls, frames[i].pz);
    PutI32(&fls, frames[i].parent);
    PutU32(&fls, 0u);
  }
  std::vector<uint8_t> fl = WrapChunk(0x0001u, fls);
  for (size_t i = 0; i < frames.size(); ++i) {
    std::vector<uint8_t> fext;
    if (frames[i].name && frames[i].name[0] != '\0') {
      std::vector<uint8_t> nm(frames[i].name,
                              frames[i].name + strlen(frames[i].name));
      AppendVec(&fext, WrapChunk(0x0253F2FEu, nm));
    }
    if (frames[i].hanimId >= 0) {
      std::vector<uint8_t> ha;
      PutI32(&ha, 0x100);
      PutI32(&ha, frames[i].hanimId);
      PutI32(&ha, static_cast<int32_t>(frames[i].hanimHierarchyIds.size()));
      if (!frames[i].hanimHierarchyIds.empty()) {
        PutI32(&ha, 0);
        PutI32(&ha, 36);
        for (size_t k = 0; k < frames[i].hanimHierarchyIds.size(); ++k) {
          PutI32(&ha, frames[i].hanimHierarchyIds[k]);
          PutI32(&ha, static_cast<int32_t>(k));
          PutI32(&ha, 0);
        }
      }
      AppendVec(&fext, WrapChunk(0x011Eu, ha));
    }
    AppendVec(&fl, WrapChunk(0x0003u, fext));
  }

  std::vector<uint8_t> gls;
  PutI32(&gls, static_cast<int32_t>(geoms.size()));
  std::vector<uint8_t> gl = WrapChunk(0x0001u, gls);
  for (size_t i = 0; i < geoms.size(); ++i) AppendVec(&gl, geoms[i]);

  std::vector<uint8_t> body = WrapChunk(0x0001u, cs);
  AppendVec(&body, WrapChunk(0x000Eu, fl));
  AppendVec(&body, WrapChunk(0x001Au, gl));
  for (size_t i = 0; i < atomics.size(); ++i) {
    std::vector<uint8_t> as;
    PutI32(&as, atomics[i].first);
    PutI32(&as, atomics[i].second);
    PutI32(&as, 5);
    PutI32(&as, 0);
    std::vector<uint8_t> ab = WrapChunk(0x0001u, as);
    AppendVec(&ab, WrapChunk(0x0003u, std::vector<uint8_t>()));
    AppendVec(&body, WrapChunk(0x0014u, ab));
  }
  AppendVec(&body, WrapChunk(0x0003u, std::vector<uint8_t>()));
  return WrapChunk(0x0010u, body);
}

static std::vector<uint8_t> BuildVehicleDff(const char *wheelTex,
                                            const char *decalTex) {
  std::vector<FrameSpec> f;
  f.push_back({"root", -1, 0, 0, 0, -1, {}});              // 0
  f.push_back({"chassis", 0, 0, 0, 0.5f, -1, {}});         // 1
  f.push_back({"bonnet_ok", 1, 0, 1.4f, 0.2f, -1, {}});    // 2
  f.push_back({"bonnet_dam", 1, 0, 1.4f, 0.2f, -1, {}});   // 3 (drop)
  f.push_back({"chassis_vlo", 0, 0, 0, 0.5f, -1, {}});     // 4 (drop)
  f.push_back({"ug_spoiler", 1, 0, -1.8f, 0.8f, -1, {}});  // 5 (drop)
  f.push_back({"door_lf_hi", 1, -0.9f, 0, 0.3f, -1, {}});  // 6 (drop)
  f.push_back({"col", 0, 0, 0, 0, -1, {}});                // 7 (drop)
  f.push_back({"wheel_rf_dummy", 0, 0.9f, 1.5f, -0.35f, -1, {}});  // 8
  f.push_back({"wheel", 8, 0, 0, 0, -1, {}});              // 9
  f.push_back({"wheel_lf_dummy", 0, -0.9f, 1.5f, -0.35f, -1, {}}); // 10
  f.push_back({"wheel_lb_dummy", 0, -0.9f, -1.5f, -0.35f, -1, {}});// 11
  f.push_back({"wheel_rb_dummy", 0, 0.9f, -1.5f, -0.35f, -1, {}}); // 12

  std::vector<std::vector<uint8_t> > g;
  g.push_back(BuildBoxGeom(0.95f, 2.2f, 0.55f, {60, 255, 0, 255, "", 0}));
  g.push_back(BuildBoxGeom(0.85f, 0.7f, 0.15f, {255, 0, 175, 255, decalTex, 0}));
  g.push_back(BuildBoxGeom(0.85f, 0.7f, 0.15f, {255, 0, 0, 255, "", 0}));
  g.push_back(BuildBoxGeom(0.18f, 0.34f, 0.34f, {255, 255, 255, 255, wheelTex, 0}));

  std::vector<std::pair<int32_t, int32_t> > a;
  a.push_back(std::make_pair(1, 0));  // chassis (primary paint)
  a.push_back(std::make_pair(2, 1));  // bonnet_ok (secondary paint / decal)
  a.push_back(std::make_pair(3, 2));  // bonnet_dam (must be dropped)
  a.push_back(std::make_pair(4, 2));  // chassis_vlo (must be dropped)
  a.push_back(std::make_pair(5, 2));  // ug_spoiler (must be dropped)
  a.push_back(std::make_pair(6, 2));  // door_lf_hi (must be dropped)
  a.push_back(std::make_pair(7, 2));  // col (must be dropped)
  a.push_back(std::make_pair(9, 3));  // wheel_rf_dummy/wheel (cloned x4)
  return BuildClump(f, g, a);
}

static std::vector<uint8_t> BuildPedDff(const char *pedTex) {
  std::vector<FrameSpec> f;
  std::vector<int32_t> hids;
  hids.push_back(0);
  hids.push_back(1);
  hids.push_back(22);
  hids.push_back(24);
  f.push_back({"root", -1, 0.0f, 0.0f, 0.0f, 0, hids});        // 0
  f.push_back({"pelvis", 0, 0.0f, 0.0f, 0.9f, 1, {}});         // 1
  f.push_back({"r_upperarm", 1, 0.25f, 0.0f, 0.45f, 22, {}});  // 2
  f.push_back({"r_hand", 2, 0.30f, 0.0f, -0.20f, 24, {}});     // 3

  std::vector<std::vector<uint8_t> > g;
  g.push_back(BuildBoxGeom(0.25f, 0.18f, 0.85f,
                           {255, 255, 255, 255, pedTex, 0}, true, 2));
  std::vector<std::pair<int32_t, int32_t> > a;
  a.push_back(std::make_pair(1, 0));
  return BuildClump(f, g, a);
}

static std::vector<uint8_t> BuildWeaponDff(const char *weapTex) {
  std::vector<FrameSpec> f;
  f.push_back({"weapon_root", -1, 0.0f, 0.0f, 0.0f, -1, {}});
  f.push_back({"gunflash", 0, 0.4f, 0.0f, 0.1f, -1, {}});

  std::vector<std::vector<uint8_t> > g;
  g.push_back(BuildBoxGeom(0.22f, 0.05f, 0.08f,
                           {220, 220, 220, 255, weapTex, 0}));
  g.push_back(BuildBoxGeom(0.15f, 0.15f, 0.15f, {255, 200, 50, 255, "", 0}));

  std::vector<std::pair<int32_t, int32_t> > a;
  a.push_back(std::make_pair(0, 0));
  a.push_back(std::make_pair(1, 1));  // gunflash must be dropped
  return BuildClump(f, g, a);
}

static std::vector<uint8_t> BuildOversizedModDff() {
  std::vector<uint8_t> gs;
  PutU32(&gs, 0x00010016u);
  PutU32(&gs, 7000u);  // Exceeds PORT_BANNER_MAX_MODEL_TRIANGLES (4000)
  PutU32(&gs, 8000u);  // Exceeds PORT_BANNER_MAX_MODEL_VERTICES (6000)
  PutU32(&gs, 1u);
  std::vector<FrameSpec> f;
  f.push_back({"mod_root", -1, 0, 0, 0, -1, {}});
  std::vector<std::vector<uint8_t> > g;
  g.push_back(WrapChunk(0x000Fu, WrapChunk(0x0001u, gs)));
  std::vector<std::pair<int32_t, int32_t> > a;
  a.push_back(std::make_pair(0, 0));
  return BuildClump(f, g, a);
}

// Build a minimal PS2 rpGEOMETRYNATIVE vehicle DFF with VIF/DMA strip data.
static std::vector<uint8_t> BuildPs2NativeVehicleDff() {
  std::vector<FrameSpec> f;
  f.push_back({"ps2_car", -1, 0, 0, 0, -1, {}});
  f.push_back({"chassis", 0, 0, 0, 0.4f, -1, {}});

  std::vector<uint8_t> gs;
  PutU32(&gs, 0x01010037u);  // rpGEOMETRYNATIVE | POS | TEX1 | NORMALS
  PutU32(&gs, 2u);
  PutU32(&gs, 4u);
  PutU32(&gs, 1u);
  PutF32(&gs, 0.0f); PutF32(&gs, 0.0f); PutF32(&gs, 0.0f); PutF32(&gs, 2.0f);
  PutU32(&gs, 0u); PutU32(&gs, 0u);

  std::vector<uint8_t> mlS;
  PutI32(&mlS, 1);
  PutI32(&mlS, -1);
  std::vector<uint8_t> ml = WrapChunk(0x0001u, mlS);
  AppendVec(&ml, BuildMaterialChunk({60, 255, 0, 255, "", 0x53F20085u}));

  // Build one DMA CNT packet containing V4_16 positions + V2_16 UVs + MSCAL.
  std::vector<uint8_t> vif;
  // ITOP = 4 vertices.
  PutU32(&vif, (0x04u << 24) | 4u);
  // UNPACK V4_16 at slot 0, count 4 (cmd = 0x6D: V4_16).
  PutU32(&vif, (0x6Du << 24) | (4u << 16) | 0u);
  const int16_t pts[4][4] = {
      {-512, -512, 0, 0}, {512, -512, 0, 0},
      {-512, 512, 0, 0},  {512, 512, 0, 0}};
  for (int i = 0; i < 4; ++i) {
    for (int c = 0; c < 4; ++c) PutI16(&vif, pts[i][c]);
  }
  // UNPACK V2_16 at slot 1, count 4 (cmd = 0x65: V2_16).
  PutU32(&vif, (0x65u << 24) | (4u << 16) | 1u);
  for (int i = 0; i < 4; ++i) {
    PutI16(&vif, (i & 1) ? 4096 : 0);
    PutI16(&vif, (i & 2) ? 4096 : 0);
  }
  // MSCAL ends the batch.
  PutU32(&vif, 0x14u << 24);
  while (vif.size() % 16u != 0) vif.push_back(0u);
  uint32_t qwc = static_cast<uint32_t>(vif.size() / 16u);

  std::vector<uint8_t> dma;
  PutU32(&dma, (7u << 28) | qwc);  // DMA END tag with inline quadwords
  PutU32(&dma, 0u);
  PutU32(&dma, 0u);
  PutU32(&dma, 0u);
  AppendVec(&dma, vif);

  std::vector<uint8_t> natS;
  PutU32(&natS, 4u);  // rwPLATFORM_SKY2
  PutU32(&natS, static_cast<uint32_t>(dma.size()));
  PutU32(&natS, 0u);
  AppendVec(&natS, dma);

  std::vector<uint8_t> bm;
  PutU32(&bm, 1u);
  PutU32(&bm, 1u);
  PutU32(&bm, 4u);
  PutU32(&bm, 4u);
  PutU32(&bm, 0u);

  std::vector<uint8_t> ext = WrapChunk(0x050Eu, bm);
  AppendVec(&ext, WrapChunk(0x0510u, WrapChunk(0x0001u, natS)));

  std::vector<uint8_t> body = WrapChunk(0x0001u, gs);
  AppendVec(&body, WrapChunk(0x0008u, ml));
  AppendVec(&body, WrapChunk(0x0003u, ext));
  std::vector<std::vector<uint8_t> > geoms;
  geoms.push_back(WrapChunk(0x000Fu, body));
  std::vector<std::pair<int32_t, int32_t> > atoms;
  atoms.push_back(std::make_pair(1, 0));
  return BuildClump(f, geoms, atoms);
}

static std::vector<uint8_t> BuildImgVer2(
    const std::vector<std::pair<std::string, std::vector<uint8_t> > > &files) {
  uint32_t hdrSectors =
      static_cast<uint32_t>((8u + files.size() * 32u + 2047u) / 2048u);
  std::vector<uint8_t> dir;
  dir.insert(dir.end(), {'V', 'E', 'R', '2'});
  PutU32(&dir, static_cast<uint32_t>(files.size()));
  std::vector<uint8_t> body;
  uint32_t curSec = hdrSectors;
  for (size_t i = 0; i < files.size(); ++i) {
    uint32_t secs = static_cast<uint32_t>((files[i].second.size() + 2047u) / 2048u);
    if (secs == 0) secs = 1u;
    PutU32(&dir, curSec);
    PutU16(&dir, static_cast<uint16_t>(secs));
    PutU16(&dir, 0u);
    PutFixedStr(&dir, files[i].first.c_str(), 24u);
    AppendVec(&body, files[i].second);
    size_t pad = static_cast<size_t>(secs) * 2048u - files[i].second.size();
    body.insert(body.end(), pad, 0u);
    curSec += secs;
  }
  dir.resize(static_cast<size_t>(hdrSectors) * 2048u, 0u);
  AppendVec(&dir, body);
  return dir;
}

static void WriteSyntheticAudioFixture(const std::string &root, bool ps2Vag) {
  MakeDir(root + "/audio");
  MakeDir(root + "/audio/CONFIG");
  MakeDir(root + "/audio/SFX");

  std::vector<uint8_t> paks(2u * 52u, 0u);
  memcpy(paks.data() + 0u, "FEET", 4u);
  memcpy(paks.data() + 52u, "GENRL", 5u);

  const uint16_t rate = ps2Vag ? 28000u : 44100u;
  std::vector<uint8_t> chData[2];
  if (!ps2Vag) {
    uint32_t frames = static_cast<uint32_t>(rate * 3.2);
    for (int ch = 0; ch < 2; ++ch) {
      chData[ch].reserve(frames * 2u);
      for (uint32_t i = 0; i < frames; ++i) {
        double phase = 2.0 * 3.14159265358979323846 * (ch ? 330.0 : 220.0) * i / rate;
        int16_t s = static_cast<int16_t>(12000.0 * sin(phase));
        PutI16(&chData[ch], s);
      }
    }
  } else {
    // Emit 3000 Sony SPU2 VAG blocks (~3.0 s at 28 kHz) with nonzero waveform.
    uint32_t blocks = 3000u;
    for (int ch = 0; ch < 2; ++ch) {
      chData[ch].resize(blocks * 16u, 0u);
      for (uint32_t b = 1u; b < blocks; ++b) {
        uint8_t *blk = chData[ch].data() + b * 16u;
        blk[0] = (1u << 4) | 3u;  // predict=1, shift=3
        blk[1] = (b + 1u == blocks) ? 0x01u : 0x02u;
        for (int k = 0; k < 14; ++k) {
          blk[2 + k] = ((b + k + ch) & 1) ? 0x3Au : 0xD4u;
        }
      }
    }
  }

  uint32_t bankDataBytes =
      static_cast<uint32_t>(chData[0].size() + chData[1].size());
  std::vector<uint8_t> bankHdr(4804u, 0u);
  bankHdr[0] = 2u;  // 2 sounds (1 stereo tune)
  // Sound 0: offset 0, loop -1, freq=rate
  uint32_t off1 = static_cast<uint32_t>(chData[0].size());
  memcpy(bankHdr.data() + 4u + 8u, &rate, 2u);
  // Sound 1: offset off1, loop -1, freq=rate
  memcpy(bankHdr.data() + 16u + 0u, &off1, 4u);
  memcpy(bankHdr.data() + 16u + 8u, &rate, 2u);

  std::vector<uint8_t> pakFile;
  pakFile.resize(2048u, 0u);  // Place bank 82 at offset 2048
  AppendVec(&pakFile, bankHdr);
  AppendVec(&pakFile, chData[0]);
  AppendVec(&pakFile, chData[1]);

  std::vector<uint8_t> lkup(83u * 12u, 0u);
  uint8_t *b82 = lkup.data() + 82u * 12u;
  b82[0] = 1u;  // GENRL
  uint32_t bankOff = 2048u;
  memcpy(b82 + 4u, &bankOff, 4u);
  memcpy(b82 + 8u, &bankDataBytes, 4u);

  WriteFile(root + "/audio/CONFIG/BankLkup.dat", lkup);
  WriteFile(root + "/audio/CONFIG/PakFiles.dat", paks);
  WriteFile(root + (ps2Vag ? "/audio/SFX/GENRL01.PAK" : "/audio/SFX/GENRL"),
            pakFile);
}

static std::string CreateTempRoot(const char *tag) {
  char tmpl[128];
  snprintf(tmpl, sizeof(tmpl), "/tmp/gtasa_banner_test_%s_XXXXXX", tag);
  char *made = mkdtemp(tmpl);
  return made ? std::string(made) : std::string();
}

static void TestDefaultAndMissing() {
  PortBannerExtractedScene sc;
  EXPECT_TRUE(PortBannerExtractScene("/nonexistent", PORT_BANNER_PRESET_DEFAULT,
                                     &sc) ==
                  PORT_BANNER_EXTRACT_FALLBACK_NEUTRAL,
              "default preset returns FALLBACK_NEUTRAL");
  EXPECT_TRUE(sc.meshes.empty() && sc.textures.empty(),
              "default preset performs no extraction");

  std::string emptyDir = CreateTempRoot("empty");
  EXPECT_TRUE(!emptyDir.empty(), "created empty temp dir");
  EXPECT_TRUE(PortBannerExtractScene(emptyDir.c_str(),
                                     PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "missing data returns MISSING_DATA for scene");
  PortBannerExtractedIcon icon;
  EXPECT_TRUE(PortBannerExtractIcon(emptyDir.c_str(), &icon) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "missing data returns MISSING_DATA for icon");
  PortBannerExtractedAudio aud;
  EXPECT_TRUE(PortBannerExtractJingle(emptyDir.c_str(), &aud) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "missing data returns MISSING_DATA for jingle");
  RemoveTree(emptyDir);
}

static void TestPcFullPipelineAndPresets() {
  std::string root = CreateTempRoot("pc");
  EXPECT_TRUE(!root.empty(), "created PC temp dir");
  MakeDir(root + "/MODELS");
  MakeDir(root + "/models");
  MakeDir(root + "/models/generic");
  MakeDir(root + "/models/txd");
  MakeDir(root + "/DATA");

  WriteTextFile(root + "/DATA/CARCOLS.DAT",
                "# synthetic carcols\n"
                "col\n"
                "0, 0, 0 # black\n"
                "245, 245, 245 # white\n"
                "end\n");

  // Build synthetic vehicle.txd with alpha police decal and wheel texture.
  std::vector<uint8_t> decalPx(16u * 16u * 4u, 255u);
  decalPx[3] = 0u;  // Mark alpha present for RGBA4 + translucent detection.
  std::vector<std::vector<uint8_t> > vehTex;
  vehTex.push_back(BuildD3d9RgbaTexture("vehiclepoldecals128", 16, 16,
                                        decalPx.data(), true));
  vehTex.push_back(BuildD3d9Dxt1SolidTexture("vehicletyres128", 16, 16, 0x2104u));
  WriteFile(root + "/models/generic/VEHICLE.TXD", WrapTxd(vehTex));

  // Build LOADSCS.txd with 256x256 loadsc8 having a distinct crop region color.
  std::vector<uint8_t> load8(256u * 256u * 4u, 0u);
  for (uint32_t y = 0; y < 256u; ++y) {
    for (uint32_t x = 0; x < 256u; ++x) {
      size_t off = (y * 256u + x) * 4u;
      bool inScaledCrop = (x >= 119u && x < 212u && y >= 2u && y < 126u);
      load8[off + 0] = inScaledCrop ? 40u : 220u;
      load8[off + 1] = inScaledCrop ? 180u : 30u;
      load8[off + 2] = inScaledCrop ? 90u : 30u;
      load8[off + 3] = 255u;
    }
  }
  std::vector<std::vector<uint8_t> > loadTex;
  loadTex.push_back(BuildD3d9RgbaTexture("loadsc8", 256, 256, load8.data(), false));
  loadTex.push_back(BuildD3d9Dxt1SolidTexture("loadsc0", 64, 64, 0x07E0u));
  loadTex.push_back(BuildD3d9Dxt1SolidTexture("loadsc1", 64, 64, 0x001Fu));
  loadTex.push_back(BuildD3d9Dxt1SolidTexture("loadsc2", 64, 64, 0x07FFu));
  loadTex.push_back(BuildD3d9Dxt1SolidTexture("loadsc3", 64, 64, 0xF81Fu));
  loadTex.push_back(BuildD3d9Dxt1SolidTexture("loadsc7", 64, 64, 0xFFE0u));
  WriteFile(root + "/models/txd/LOADSCS.txd", WrapTxd(loadTex));

  // Build synthetic gta3.img with vehicles, peds, weapons, and companion TXDs.
  std::vector<std::pair<std::string, std::vector<uint8_t> > > imgFiles;
  std::vector<uint8_t> pedTxd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildD3d9Dxt1SolidTexture("pedskin", 32, 32, 0x2544u)));
  std::vector<uint8_t> sweetTxd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildD3d9Dxt1SolidTexture("sweet", 32, 32, 0x1142u)));
  std::vector<uint8_t> ballas2Txd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildD3d9Dxt1SolidTexture("ballas2", 32, 32, 0x10C4u)));
  std::vector<uint8_t> wepTxd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildD3d9Dxt1SolidTexture("weptex", 16, 16, 0x8410u)));

  imgFiles.push_back(std::make_pair(
      "greenwoo.dff", BuildVehicleDff("vehicletyres128", "")));
  imgFiles.push_back(std::make_pair(
      "voodoo.dff", BuildVehicleDff("vehicletyres128", "")));
  imgFiles.push_back(std::make_pair(
      "copcarla.dff", BuildVehicleDff("vehicletyres128", "vehiclepoldecals128")));
  imgFiles.push_back(std::make_pair(
      "savanna.dff", BuildVehicleDff("vehicletyres128", "")));

  const char *peds[6] = {"fam1", "sweet", "fam3", "ballas1", "ballas2", "lapd1"};
  for (int i = 0; i < 6; ++i) {
    if (strcmp(peds[i], "sweet") == 0) {
      imgFiles.push_back(std::make_pair("sweet.dff", BuildPedDff("sweet")));
      imgFiles.push_back(std::make_pair("sweet.txd", sweetTxd));
    } else if (strcmp(peds[i], "ballas2") == 0) {
      imgFiles.push_back(std::make_pair("ballas2.dff", BuildPedDff("ballas2")));
      imgFiles.push_back(std::make_pair("ballas2.txd", ballas2Txd));
    } else {
      imgFiles.push_back(std::make_pair(std::string(peds[i]) + ".dff",
                                        BuildPedDff("pedskin")));
      imgFiles.push_back(std::make_pair(std::string(peds[i]) + ".txd", pedTxd));
    }
  }
  const char *weps[5] = {"micro_uzi", "tec9", "ak47", "chromegun", "colt45"};
  for (int i = 0; i < 5; ++i) {
    imgFiles.push_back(std::make_pair(std::string(weps[i]) + ".dff",
                                      BuildWeaponDff("weptex")));
    imgFiles.push_back(std::make_pair(std::string(weps[i]) + ".txd", wepTxd));
  }
  WriteFile(root + "/models/gta3.img", BuildImgVer2(imgFiles));
  WriteSyntheticAudioFixture(root, false);

  // Verify all 4 custom presets stay well under the 512 KiB CGFX limit.
  for (int p = 1; p < PORT_BANNER_PRESET_COUNT; ++p) {
    PortBannerExtractedScene sc;
    PortBannerExtractStatus st =
        PortBannerExtractScene(root.c_str(), static_cast<PortBannerPreset>(p), &sc);
    EXPECT_TRUE(st == PORT_BANNER_EXTRACT_OK, "preset extraction succeeds");
    EXPECT_TRUE(!sc.usedPs2Fallback, "PC fixture does not mark PS2 fallback");
    EXPECT_TRUE(sc.totalVertices > 200u &&
                    sc.totalVertices <= PORT_BANNER_MAX_SCENE_VERTICES,
                "preset vertex count within cap");
    EXPECT_TRUE(sc.textures.size() >= 2u &&
                    sc.textures.size() <= PORT_BANNER_MAX_SCENE_TEXTURES,
                "preset texture count within cap");
    EXPECT_TRUE(sc.estimatedCgfxBytes > 0u &&
                    sc.estimatedCgfxBytes <= PORT_BANNER_CGFX_BUDGET_BYTES,
                "preset stays within 512 KiB CGFX budget");
    EXPECT_TRUE(sc.estimatedCgfxBytes <= PORT_BANNER_CGFX_TARGET_BYTES,
                "preset stays within 460 KiB CGFX target");

    // Verify wheel cloning produced 4 wheel boxes (4 * 12 = 48 triangles) on vehicle.
    if (p == PORT_BANNER_PRESET_ICONIC_RIDE) {
      uint32_t wheelTris = 0;
      for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
        int32_t matIdx = sc.meshes[mi].materialIndex;
        int32_t texIdx = sc.materials[matIdx].textureIndex;
        if (texIdx >= 0 &&
            sc.textures[texIdx].name.find("vehicletyres128") != std::string::npos) {
          wheelTris += static_cast<uint32_t>(sc.meshes[mi].indices.size() / 3u);
        }
      }
      EXPECT_TRUE(wheelTris == 48u,
                  "single wheel_rf_dummy atomic cloned onto all 4 wheel dummies");
    }

    // Verify carcols Grove green tinting replaced raw magic #3CFF00 on greenwoo.
    if (p == PORT_BANNER_PRESET_GROVE_STREET) {
      bool sawGreenishNotNeon = false;
      bool sawRawNeon = false;
      for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
        for (size_t vi = 0; vi < sc.meshes[mi].vertices.size(); ++vi) {
          const PortBannerAssetVertex &v = sc.meshes[mi].vertices[vi];
          if (v.g > v.r + 15u && v.g > v.b + 15u && v.g < 180u) {
            sawGreenishNotNeon = true;
          }
          if (v.r == 60u && v.g == 255u && v.b == 0u) sawRawNeon = true;
        }
      }
      EXPECT_TRUE(sawGreenishNotNeon && !sawRawNeon,
                  "carcols replaced magic primary green with Grove Street green");

      // Verify weapon attached to all 4 shooters and dropped raw gunflash (4 weapons = 48 tris).
      uint32_t wepTris = 0;
      bool sawSharpBackdrop = false;
      bool sawMuzzleFlashTex = false;
      for (size_t ti = 0; ti < sc.textures.size(); ++ti) {
        if (sc.textures[ti].name == "backdrop_loadsc2" &&
            sc.textures[ti].width == 512u && sc.textures[ti].height == 256u &&
            sc.textures[ti].formatHint == PORT_BANNER_ASSET_TEX_ETC1) {
          sawSharpBackdrop = true;
        }
        if (sc.textures[ti].name == "fx_muzzle32" &&
            sc.textures[ti].formatHint == PORT_BANNER_ASSET_TEX_RGBA4) {
          sawMuzzleFlashTex = true;
        }
      }
      for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
        int32_t matIdx = sc.meshes[mi].materialIndex;
        int32_t texIdx = sc.materials[matIdx].textureIndex;
        if (texIdx >= 0 &&
            sc.textures[texIdx].name.find("weptex") != std::string::npos) {
          wepTris += static_cast<uint32_t>(sc.meshes[mi].indices.size() / 3u);
        }
      }
      EXPECT_TRUE(wepTris == 48u,
                  "four attached weapons keep body and drop raw gunflash atomics");
      EXPECT_TRUE(sawSharpBackdrop,
                  "default preset uses HD 512x256 ETC1 full-bleed loadsc2 backdrop");
      EXPECT_TRUE(sawMuzzleFlashTex,
                  "scene includes procedural RGBA4 muzzle flash starburst texture");

      // Verify all 4 front shootout shooters (especially outer g2/b2) have healthy lit luminance.
      struct ShooterLumStats {
        uint32_t count;
        double sumLum;
        float minLum;
      };
      ShooterLumStats shooterStats[4] = {
          {0u, 0.0, 255.0f}, {0u, 0.0, 255.0f},
          {0u, 0.0, 255.0f}, {0u, 0.0, 255.0f}};
      for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
        int32_t matIdx = sc.meshes[mi].materialIndex;
        int32_t texIdx = sc.materials[matIdx].textureIndex;
        if (texIdx < 0) continue;
        const std::string &tname = sc.textures[texIdx].name;
        int slot = -1;
        if (tname == "sweet:sweet") {
          slot = 0;  // Outer-left Grove shooter (g2)
        } else if (tname == "fam1:pedskin") {
          slot = 1;  // Inner-left Grove shooter (g1)
        } else if (tname == "ballas1:pedskin") {
          slot = 2;  // Inner-right Ballas shooter (b1)
        } else if (tname == "ballas2:ballas2") {
          slot = 3;  // Outer-right Ballas shooter (b2)
        }
        if (slot < 0) continue;
        for (size_t vi = 0; vi < sc.meshes[mi].vertices.size(); ++vi) {
          const PortBannerAssetVertex &v = sc.meshes[mi].vertices[vi];
          if (v.z <= 0.0f) continue;
          float lum = 0.299f * v.r + 0.587f * v.g + 0.114f * v.b;
          shooterStats[slot].count++;
          shooterStats[slot].sumLum += static_cast<double>(lum);
          if (lum < shooterStats[slot].minLum) shooterStats[slot].minLum = lum;
        }
      }
      for (int s = 0; s < 4; ++s) {
        double avgLum = shooterStats[s].count > 0u
                            ? (shooterStats[s].sumLum / shooterStats[s].count)
                            : 0.0;
        EXPECT_TRUE(shooterStats[s].count >= 8u &&
                        shooterStats[s].minLum >= 195.0f && avgLum >= 230.0,
                    "front shootout shooter has healthy non-black lit vertex luminance");
      }

      // Verify dark ped clothing textures are lifted while preserving hue.
      bool sawLiftedSweetTex = false;
      bool sawLiftedBallas2Tex = false;
      for (size_t ti = 0; ti < sc.textures.size(); ++ti) {
        const PortBannerAssetTexture &t = sc.textures[ti];
        if (t.name != "sweet:sweet" && t.name != "ballas2:ballas2") continue;
        size_t pxN = static_cast<size_t>(t.width) * t.height;
        double rSum = 0.0, gSum = 0.0, bSum = 0.0;
        for (size_t pi = 0; pi < pxN; ++pi) {
          rSum += t.rgba[pi * 4u + 0u];
          gSum += t.rgba[pi * 4u + 1u];
          bSum += t.rgba[pi * 4u + 2u];
        }
        double avgR = rSum / pxN;
        double avgG = gSum / pxN;
        double avgB = bSum / pxN;
        double avgL = 0.299 * avgR + 0.587 * avgG + 0.114 * avgB;
        if (t.name == "sweet:sweet" && avgL >= 58.0 && avgG > avgR && avgG > avgB) {
          sawLiftedSweetTex = true;
        }
        if (t.name == "ballas2:ballas2" && avgL >= 42.0 && avgB > avgR) {
          sawLiftedBallas2Tex = true;
        }
      }
      EXPECT_TRUE(sawLiftedSweetTex,
                  "dark outer-left Grove ped texture lifts cleanly with green hue intact");
      EXPECT_TRUE(sawLiftedBallas2Tex,
                  "dark outer-right Ballas ped texture lifts cleanly with navy hue intact");
    }

    // Verify LSPD chase resolved vehiclepoldecals128 with RGBA4 + translucency.
    if (p == PORT_BANNER_PRESET_LSPD_CHASE) {
      bool sawDecalAlpha = false;
      for (size_t ti = 0; ti < sc.textures.size(); ++ti) {
        if (sc.textures[ti].name.find("vehiclepoldecals128") != std::string::npos &&
            sc.textures[ti].formatHint == PORT_BANNER_ASSET_TEX_RGBA4) {
          sawDecalAlpha = true;
        }
      }
      EXPECT_TRUE(sawDecalAlpha,
                  "LSPD chase preserves alpha on vehiclepoldecals128");
    }
  }

  // Verify icon proportional crop on scaled 256x256 loadsc8.
  PortBannerExtractedIcon icon;
  EXPECT_TRUE(PortBannerExtractIcon(root.c_str(), &icon) ==
                  PORT_BANNER_EXTRACT_OK,
              "PC icon extraction succeeds");
  EXPECT_TRUE(icon.width == 48u && icon.height == 48u &&
                  icon.rgba.size() == 48u * 48u * 4u,
              "icon output is 48x48 RGBA8");
  // Center pixel must come from the green crop box (40, 180, 90), not outer red.
  size_t mid = (24u * 48u + 24u) * 4u;
  EXPECT_TRUE(icon.rgba[mid + 1] > 150u && icon.rgba[mid + 0] < 80u,
              "proportional crop targets exact loadsc8 crop region");

  // Verify PC Bank 82 jingle resampling, trim, fade-out, peak, and zero endpoints.
  PortBannerExtractedAudio aud;
  EXPECT_TRUE(PortBannerExtractJingle(root.c_str(), &aud, 0) ==
                  PORT_BANNER_EXTRACT_OK,
              "PC jingle extraction succeeds");
  EXPECT_TRUE(!aud.usedPs2Fallback, "PC jingle does not flag PS2 fallback");
  EXPECT_TRUE(aud.sampleRate == 22050u && aud.channels == 2u,
              "jingle resampled to 22050 Hz stereo");
  EXPECT_TRUE(aud.numFrames == PortBannerExtractedAudio::kMaxFrames,
              "3.2 s source trimmed to exact 2.75 s cap (60638 frames)");
  EXPECT_TRUE(aud.samples.front() == 0 && aud.samples[1] == 0 &&
                  aud.samples[aud.samples.size() - 2] == 0 &&
                  aud.samples.back() == 0,
              "jingle zeroes first and last stereo frames");
  int32_t peak = 0;
  for (size_t i = 0; i < aud.samples.size(); ++i) {
    int32_t a = abs(static_cast<int>(aud.samples[i]));
    if (a > peak) peak = a;
  }
  EXPECT_TRUE(peak >= 26000 && peak <= 28000,
              "jingle peak normalized cleanly near -1.5 dBFS");

  // Verify LOADSUK.txd fallback when LOADSCS.txd is removed.
  unlink((root + "/models/txd/LOADSCS.txd").c_str());
  std::vector<std::vector<uint8_t> > ukTex;
  ukTex.push_back(BuildD3d9Dxt1SolidTexture("loadscuk", 64, 64, 0x001Fu));
  WriteFile(root + "/models/txd/LOADSUK.txd", WrapTxd(ukTex));
  PortBannerExtractedIcon ukIcon;
  EXPECT_TRUE(PortBannerExtractIcon(root.c_str(), &ukIcon) ==
                  PORT_BANNER_EXTRACT_OK &&
                  ukIcon.rgba[2] > 200u && ukIcon.rgba[0] < 32u,
              "icon falls back cleanly to LOADSUK.txd:loadscuk");

  RemoveTree(root);
}

static void TestModOversizeFallback() {
  std::string root = CreateTempRoot("mod");
  EXPECT_TRUE(!root.empty(), "created mod temp dir");
  MakeDir(root + "/models");

  // Oversized greenwoo.dff must be skipped cleanly and fall back to savanna.dff.
  std::vector<std::pair<std::string, std::vector<uint8_t> > > imgFiles;
  imgFiles.push_back(std::make_pair("greenwoo.dff", BuildOversizedModDff()));
  imgFiles.push_back(std::make_pair("savanna.dff", BuildVehicleDff("", "")));
  WriteFile(root + "/models/gta3.img", BuildImgVer2(imgFiles));

  PortBannerExtractedScene sc;
  PortBannerExtractStatus st = PortBannerExtractScene(
      root.c_str(), PORT_BANNER_PRESET_GROVE_STREET, &sc);
  EXPECT_TRUE(st == PORT_BANNER_EXTRACT_OK,
              "oversized mod falls back cleanly to secondary car");
  EXPECT_TRUE(sc.skippedModModels >= 1u,
              "skippedModModels records rejected oversized mod");
  EXPECT_TRUE(sc.totalVertices <= PORT_BANNER_MAX_SCENE_VERTICES,
              "scene vertices stay within hard cap");
  RemoveTree(root);
}

static void TestPs2FallbackAndVagDecoder() {
  // Unit-test Sony SPU2 VAG ADPCM decoder directly.
  uint8_t silentEnd[16];
  memset(silentEnd, 0, sizeof(silentEnd));
  silentEnd[1] = 0x07u;
  int16_t out28[28];
  int32_t h1 = 100, h2 = -50;
  bool isEnd = false;
  EXPECT_TRUE(PortBannerDecodePs2VagBlock(silentEnd, out28, &h1, &h2, &isEnd),
              "VAG silent end block decodes");
  EXPECT_TRUE(isEnd && out28[0] == 0 && out28[27] == 0,
              "VAG 0x07 flag outputs silence and signals end");

  uint8_t toneBlk[16];
  memset(toneBlk, 0, sizeof(toneBlk));
  toneBlk[0] = (2u << 4) | 2u;  // predict=2, shift=2
  toneBlk[1] = 0x02u;
  for (int i = 0; i < 14; ++i) toneBlk[2 + i] = 0x4Cu;
  h1 = 0;
  h2 = 0;
  isEnd = true;
  EXPECT_TRUE(PortBannerDecodePs2VagBlock(toneBlk, out28, &h1, &h2, &isEnd),
              "VAG signal block decodes");
  EXPECT_TRUE(!isEnd && (out28[0] != 0 || out28[1] != 0),
              "VAG signal block produces nonzero PCM samples");

  // Full PS2 fixture: PS2 native geometry DFF + PS2 twiddled PAL8 TXD + VAG PAK.
  std::string root = CreateTempRoot("ps2");
  EXPECT_TRUE(!root.empty(), "created PS2 temp dir");
  MakeDir(root + "/models");
  MakeDir(root + "/models/txd");

  std::vector<std::vector<uint8_t> > ps2Load;
  ps2Load.push_back(BuildPs2Pal8Texture("loadsc8", 32, 32, 60, 140, 210, 128));
  ps2Load.push_back(BuildPs2Pal8Texture("loadsc0", 32, 32, 30, 160, 80, 128));
  WriteFile(root + "/models/txd/LOADSCS.TXD", WrapTxd(ps2Load));

  std::vector<std::pair<std::string, std::vector<uint8_t> > > imgFiles;
  imgFiles.push_back(std::make_pair("greenwoo.dff", BuildPs2NativeVehicleDff()));
  std::vector<uint8_t> ps2SweetTxd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildPs2Pal8Texture("sweet", 32, 32, 26, 36, 22, 128)));
  imgFiles.push_back(std::make_pair("sweet.dff", BuildPedDff("sweet")));
  imgFiles.push_back(std::make_pair("sweet.txd", ps2SweetTxd));
  WriteFile(root + "/models/gta3.img", BuildImgVer2(imgFiles));
  WriteSyntheticAudioFixture(root, true);

  PortBannerExtractedScene sc;
  EXPECT_TRUE(PortBannerExtractScene(root.c_str(),
                                     PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_OK,
              "PS2 native scene extraction succeeds");
  EXPECT_TRUE(sc.usedPs2Fallback, "PS2 scene sets usedPs2Fallback");
  EXPECT_TRUE(sc.totalTriangles > 100u, "PS2 native DFF emitted geometry");
  EXPECT_TRUE(sc.estimatedCgfxBytes <= PORT_BANNER_CGFX_BUDGET_BYTES,
              "PS2 scene stays within 512 KiB CGFX budget");

  bool sawPs2LiftedSweet = false;
  uint32_t ps2SweetFrontVerts = 0u;
  double ps2SweetLumSum = 0.0;
  float ps2SweetMinLum = 255.0f;
  for (size_t ti = 0; ti < sc.textures.size(); ++ti) {
    const PortBannerAssetTexture &t = sc.textures[ti];
    if (t.name != "sweet:sweet") continue;
    size_t pxN = static_cast<size_t>(t.width) * t.height;
    double rSum = 0.0, gSum = 0.0, bSum = 0.0;
    for (size_t pi = 0; pi < pxN; ++pi) {
      rSum += t.rgba[pi * 4u + 0u];
      gSum += t.rgba[pi * 4u + 1u];
      bSum += t.rgba[pi * 4u + 2u];
    }
    double avgR = rSum / pxN;
    double avgG = gSum / pxN;
    double avgB = bSum / pxN;
    double avgL = 0.299 * avgR + 0.587 * avgG + 0.114 * avgB;
    if (avgL >= 58.0 && avgG > avgR && avgG > avgB) sawPs2LiftedSweet = true;
  }
  for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
    int32_t matIdx = sc.meshes[mi].materialIndex;
    int32_t texIdx = sc.materials[matIdx].textureIndex;
    if (texIdx < 0 || sc.textures[texIdx].name != "sweet:sweet") continue;
    for (size_t vi = 0; vi < sc.meshes[mi].vertices.size(); ++vi) {
      const PortBannerAssetVertex &v = sc.meshes[mi].vertices[vi];
      if (v.z <= 0.0f) continue;
      float lum = 0.299f * v.r + 0.587f * v.g + 0.114f * v.b;
      ps2SweetFrontVerts++;
      ps2SweetLumSum += static_cast<double>(lum);
      if (lum < ps2SweetMinLum) ps2SweetMinLum = lum;
    }
  }
  EXPECT_TRUE(sawPs2LiftedSweet,
              "PS2 dark outer-left Grove ped texture lifts cleanly");
  EXPECT_TRUE(ps2SweetFrontVerts >= 8u && ps2SweetMinLum >= 195.0f &&
                  (ps2SweetLumSum / ps2SweetFrontVerts) >= 230.0,
              "PS2 outer-left Grove shooter has healthy non-black lit vertex luminance");

  PortBannerExtractedIcon icon;
  EXPECT_TRUE(PortBannerExtractIcon(root.c_str(), &icon) ==
                  PORT_BANNER_EXTRACT_OK,
              "PS2 native icon extraction succeeds");
  EXPECT_TRUE(icon.usedPs2Fallback, "PS2 icon sets usedPs2Fallback");
  EXPECT_TRUE(icon.rgba[0] == 60u && icon.rgba[1] == 140u &&
                  icon.rgba[2] == 210u && icon.rgba[3] == 255u,
              "PS2 GS alpha 128 scales cleanly to 255 and RGB matches CLUT");

  PortBannerExtractedAudio aud;
  EXPECT_TRUE(PortBannerExtractJingle(root.c_str(), &aud, 0) ==
                  PORT_BANNER_EXTRACT_OK,
              "PS2 VAG jingle extraction succeeds");
  EXPECT_TRUE(aud.usedPs2Fallback, "PS2 jingle sets usedPs2Fallback");
  EXPECT_TRUE(aud.numFrames == PortBannerExtractedAudio::kMaxFrames,
              "PS2 VAG jingle resampled and trimmed to 2.75 s");

  // Verify regional LOADS*.TXD fallback and single-file GENRL.PAK fallback.
  unlink((root + "/models/txd/LOADSCS.TXD").c_str());
  WriteFile(root + "/models/txd/LOADSJP.TXD", WrapTxd(ps2Load));
  rename((root + "/audio/SFX/GENRL01.PAK").c_str(),
         (root + "/audio/SFX/GENRL.PAK").c_str());

  PortBannerExtractedIcon regIcon;
  EXPECT_TRUE(PortBannerExtractIcon(root.c_str(), &regIcon) ==
                  PORT_BANNER_EXTRACT_OK,
              "Regional LOADSJP.TXD fallback extracts icon");
  PortBannerExtractedAudio regAud;
  EXPECT_TRUE(PortBannerExtractJingle(root.c_str(), &regAud, 0) ==
                  PORT_BANNER_EXTRACT_OK &&
                  regAud.usedPs2Fallback,
              "Single-file GENRL.PAK fallback extracts PS2 jingle");

  RemoveTree(root);
}

static std::vector<uint8_t> BuildPs2SkinnedPedDff() {
  std::vector<FrameSpec> f;
  std::vector<int32_t> hids;
  hids.push_back(0);
  hids.push_back(1);
  hids.push_back(22);
  hids.push_back(24);
  f.push_back({"root", -1, 0.0f, 0.0f, 0.0f, 0, hids});
  f.push_back({"pelvis", 0, 0.0f, 0.0f, 0.9f, 1, {}});
  f.push_back({"r_upperarm", 1, 0.25f, 0.0f, 0.45f, 22, {}});
  f.push_back({"r_hand", 2, 0.30f, 0.0f, -0.20f, 24, {}});

  std::vector<uint8_t> gs;
  PutU32(&gs, 0x01010037u);  // rpGEOMETRYNATIVE | POS | TEX1 | NORMALS
  PutU32(&gs, 2u);
  PutU32(&gs, 4u);
  PutU32(&gs, 1u);
  PutF32(&gs, 0.0f); PutF32(&gs, 0.0f); PutF32(&gs, 0.0f); PutF32(&gs, 2.0f);
  PutU32(&gs, 0u); PutU32(&gs, 0u);

  std::vector<uint8_t> mlS;
  PutI32(&mlS, 1);
  PutI32(&mlS, -1);
  std::vector<uint8_t> ml = WrapChunk(0x0001u, mlS);
  AppendVec(&ml, BuildMaterialChunk({255, 255, 255, 255, "sweet", 0u}));

  // Build VIF payload with positions, UVs, and per-vertex skin weights.
  std::vector<uint8_t> vif;
  PutU32(&vif, (0x04u << 24) | 4u);
  PutU32(&vif, (0x6Du << 24) | (4u << 16) | 0u);  // V4_16 positions at slot 0
  const int16_t pts[4][4] = {
      {0, 0, 0, 0}, {1, 0, 0, 0}, {0, 0, 1, 0}, {1, 0, 1, 0}};
  for (int i = 0; i < 4; ++i) {
    for (int c = 0; c < 4; ++c) PutI16(&vif, pts[i][c]);
  }
  PutU32(&vif, (0x65u << 24) | (4u << 16) | 1u);  // V2_16 UVs at slot 1
  for (int i = 0; i < 4; ++i) {
    PutI16(&vif, (i & 1) ? 4096 : 0);
    PutI16(&vif, (i & 2) ? 4096 : 0);
  }
  PutU32(&vif, (0x6Cu << 24) | (4u << 16) | 4u);  // V4_32 weights at slot 4
  const uint32_t weightBits = 0x3F800000u;  // 1.0f with low 10 bits clear
  for (int i = 0; i < 4; ++i) {
    uint32_t remappedBone = (i == 3) ? 2u : 0u;
    PutU32(&vif, weightBits | ((remappedBone + 1u) << 2));
    PutU32(&vif, 0u);
    PutU32(&vif, 0u);
    PutU32(&vif, 0u);
  }
  PutU32(&vif, 0x14u << 24);  // MSCAL
  while (vif.size() % 16u != 0) vif.push_back(0u);
  uint32_t qwc = static_cast<uint32_t>(vif.size() / 16u);

  std::vector<uint8_t> dma;
  PutU32(&dma, (7u << 28) | qwc);
  PutU32(&dma, 0u);
  PutU32(&dma, 0u);
  PutU32(&dma, 0u);
  AppendVec(&dma, vif);

  std::vector<uint8_t> natS;
  PutU32(&natS, 4u);  // rwPLATFORM_SKY2
  PutU32(&natS, static_cast<uint32_t>(dma.size()));
  PutU32(&natS, 0u);
  AppendVec(&natS, dma);

  std::vector<uint8_t> bm;
  PutU32(&bm, 1u);  // tristrip
  PutU32(&bm, 1u);
  PutU32(&bm, 4u);
  PutU32(&bm, 4u);
  PutU32(&bm, 0u);

  // Split table maps bone 3 to remapped index 2 with numRLE set to 0.
  std::vector<uint8_t> skin;
  PutU32(&skin, 4u);  // rwPLATFORM_SKY2
  PutU32(&skin, 4u);  // nb=4, nub=0
  for (uint32_t b = 0; b < 4u; ++b) {
    float mat[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (b == 3u) mat[14] = 12.0f;
    for (int k = 0; k < 16; ++k) PutF32(&skin, mat[k]);
  }
  for (int i = 0; i < 16; ++i) skin.push_back(0u);
  PutU32(&skin, 4u);  // boneLimit
  PutU32(&skin, 1u);  // numMeshes
  PutU32(&skin, 0u);  // numRLE
  skin.push_back(0u);
  skin.push_back(1u);
  skin.push_back(3u);
  skin.push_back(2u);

  std::vector<uint8_t> ext = WrapChunk(0x050Eu, bm);
  AppendVec(&ext, WrapChunk(0x0510u, WrapChunk(0x0001u, natS)));
  AppendVec(&ext, WrapChunk(0x0116u, WrapChunk(0x0001u, skin)));

  std::vector<uint8_t> body = WrapChunk(0x0001u, gs);
  AppendVec(&body, WrapChunk(0x0008u, ml));
  AppendVec(&body, WrapChunk(0x0003u, ext));
  std::vector<std::vector<uint8_t> > g(1, WrapChunk(0x000Fu, body));
  std::vector<std::pair<int32_t, int32_t> > a(1, std::make_pair(1, 0));
  return BuildClump(f, g, a);
}

static void TestPs2SkinSplitRemap() {
  std::string root = CreateTempRoot("ps2skin");
  EXPECT_TRUE(!root.empty(), "created PS2 skin temp dir");
  MakeDir(root + "/models");

  std::vector<std::pair<std::string, std::vector<uint8_t> > > imgFiles;
  std::vector<uint8_t> sweetTxd = WrapTxd(std::vector<std::vector<uint8_t> >(
      1, BuildPs2Pal8Texture("sweet", 32, 32, 60, 120, 60, 128)));
  imgFiles.push_back(std::make_pair("sweet.dff", BuildPs2SkinnedPedDff()));
  imgFiles.push_back(std::make_pair("sweet.txd", sweetTxd));
  WriteFile(root + "/models/gta3.img", BuildImgVer2(imgFiles));

  PortBannerExtractedScene sc;
  EXPECT_TRUE(PortBannerExtractScene(root.c_str(),
                                     PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_OK,
              "PS2 skinned ped extraction succeeds");

  bool sawSweetMesh = false;
  float maxExtent = 0.0f;
  for (size_t mi = 0; mi < sc.meshes.size(); ++mi) {
    int32_t matIdx = sc.meshes[mi].materialIndex;
    int32_t texIdx = sc.materials[matIdx].textureIndex;
    if (texIdx < 0 || sc.textures[texIdx].name != "sweet:sweet") continue;
    sawSweetMesh = true;
    for (int k = 0; k < 3; ++k) {
      if (sc.meshes[mi].bboxSize[k] > maxExtent) {
        maxExtent = sc.meshes[mi].bboxSize[k];
      }
    }
  }
  EXPECT_TRUE(sawSweetMesh, "PS2 skinned ped emits sweet mesh");
  EXPECT_TRUE(maxExtent > 12.0f,
              "PS2 RpSkin split remap un-remaps vertex 3 to bone 3");
  RemoveTree(root);
}

}  // namespace

static std::vector<uint8_t> MakeMinimalImgVer2(uint32_t entryCount) {
  std::vector<uint8_t> v;
  v.push_back('V');
  v.push_back('E');
  v.push_back('R');
  v.push_back('2');
  PutU32(&v, entryCount);
  return v;
}

static std::vector<uint8_t> MakeMinimalTxdHeader(uint32_t chunkType,
                                                 uint32_t chunkSize) {
  std::vector<uint8_t> v;
  PutU32(&v, chunkType);
  PutU32(&v, chunkSize);
  PutU32(&v, 0x1803FFFFu);
  return v;
}

static void TestHasRequiredAssetsAndTruncated() {
  EXPECT_TRUE(!PortBannerHasRequiredAssets(NULL),
              "NULL gameRoot returns false cleanly");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(""),
              "empty gameRoot returns false cleanly");
  EXPECT_TRUE(!PortBannerHasRequiredAssets("/nonexistent_gtasa_banner_root"),
              "missing gameRoot returns false cleanly");
  EXPECT_TRUE(PortBannerComputeAssetsSignature(NULL) == 0u,
              "NULL gameRoot signature is 0");

  PortBannerExtractedScene sc;
  PortBannerExtractedIcon icon;
  PortBannerExtractedAudio aud;
  EXPECT_TRUE(PortBannerExtractScene(NULL, PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "NULL gameRoot scene extract returns MISSING_DATA");
  EXPECT_TRUE(PortBannerExtractScene("", PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "empty gameRoot scene extract returns MISSING_DATA");
  EXPECT_TRUE(PortBannerExtractIcon(NULL, &icon) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "NULL gameRoot icon extract returns MISSING_DATA");
  EXPECT_TRUE(PortBannerExtractJingle(NULL, &aud) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "NULL gameRoot jingle extract returns MISSING_DATA");

  std::string fileRoot = CreateTempRoot("notdir");
  std::string filePath = fileRoot + "/plainfile";
  WriteTextFile(filePath, "data");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(filePath.c_str()),
              "regular file as gameRoot returns false");
  unlink(filePath.c_str());
  rmdir(fileRoot.c_str());

  const std::vector<uint8_t> validImg = MakeMinimalImgVer2(1u);
  const std::vector<uint8_t> zeroImg = MakeMinimalImgVer2(0u);
  const std::vector<uint8_t> validTxd = MakeMinimalTxdHeader(0x0016u, 4u);
  const std::vector<uint8_t> zeroSizeTxd = MakeMinimalTxdHeader(0x0016u, 0u);
  const std::vector<uint8_t> badMagicTxd = MakeMinimalTxdHeader(0x0015u, 4u);

  // Check empty, partial, 0-byte, garbage, and truncated PC layouts.
  std::string pc = CreateTempRoot("reqpc");
  EXPECT_TRUE(!pc.empty(), "created reqpc temp dir");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "empty dir fails asset pre-flight");

  MakeDir(pc + "/models");
  MakeDir(pc + "/models/txd");
  MakeDir(pc + "/audio");
  MakeDir(pc + "/audio/CONFIG");
  WriteFile(pc + "/models/gta3.img", validImg);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "missing loadscs.txd and player.img fails pre-flight");

  WriteFile(pc + "/models/txd/LOADSCS.txd", validTxd);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "missing player.img fails pre-flight");

  WriteFile(pc + "/models/player.img", validImg);
  const uint32_t sig1 = PortBannerComputeAssetsSignature(pc.c_str());
  EXPECT_TRUE(sig1 != 0u && PortBannerHasRequiredAssets(pc.c_str()),
              "complete PC layout with valid headers passes pre-flight");

  // Replacing a file with different size updates the asset signature.
  std::vector<uint8_t> biggerImg = validImg;
  biggerImg.resize(32u, 0u);
  WriteFile(pc + "/models/gta3.img", biggerImg);
  const uint32_t sig2 = PortBannerComputeAssetsSignature(pc.c_str());
  EXPECT_TRUE(sig2 != 0u && sig2 != sig1,
              "replacing gta3.img changes assets signature");
  WriteFile(pc + "/models/gta3.img", validImg);

  // Truncated and garbage headers must be rejected.
  WriteTextFile(pc + "/models/gta3.img", "VER2");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "4-byte truncated gta3.img fails pre-flight");
  WriteFile(pc + "/models/gta3.img", zeroImg);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "VER2 gta3.img with entryCount=0 fails pre-flight");
  WriteTextFile(pc + "/models/gta3.img", "GARBAGE_DATA_HERE");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "non-VER2 garbage gta3.img fails pre-flight");
  WriteFile(pc + "/models/gta3.img", validImg);

  WriteFile(pc + "/models/player.img", zeroImg);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "VER2 player.img with entryCount=0 fails pre-flight");
  WriteTextFile(pc + "/models/player.img", "NOT_AN_IMG_FILE");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "garbage player.img fails pre-flight");
  WriteFile(pc + "/models/player.img", validImg);

  WriteTextFile(pc + "/models/txd/LOADSCS.txd", "txd");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "truncated 3-byte LOADSCS.txd fails pre-flight");
  WriteFile(pc + "/models/txd/LOADSCS.txd", zeroSizeTxd);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "TXD with chunkSize=0 fails pre-flight");
  WriteFile(pc + "/models/txd/LOADSCS.txd", badMagicTxd);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "non-TexDictionary TXD fails pre-flight");

  // Truncated files must fail extraction cleanly with zero crash.
  WriteTextFile(pc + "/audio/CONFIG/BankLkup.dat", "bad");
  WriteTextFile(pc + "/audio/CONFIG/PakFiles.dat", "bad");
  EXPECT_TRUE(PortBannerExtractScene(pc.c_str(), PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "truncated archives return MISSING_DATA for scene");
  EXPECT_TRUE(PortBannerExtractIcon(pc.c_str(), &icon) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "truncated loadscs.txd returns MISSING_DATA for icon");
  EXPECT_TRUE(PortBannerExtractJingle(pc.c_str(), &aud) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "truncated audio tables return MISSING_DATA for jingle");

  // Corrupt gta3.img with valid readable LOADSCS.txd must fail scene extraction.
  std::vector<uint8_t> texRgba(16u * 16u * 4u, 255u);
  std::vector<std::vector<uint8_t> > oneTex;
  oneTex.push_back(BuildD3d9RgbaTexture("loadsc2", 16, 16, texRgba.data(), true));
  WriteFile(pc + "/models/txd/LOADSCS.txd", WrapTxd(oneTex));
  WriteTextFile(pc + "/models/gta3.img", "CORRUPT_IMG_BYTES");
  EXPECT_TRUE(PortBannerExtractScene(pc.c_str(), PORT_BANNER_PRESET_GROVE_STREET, &sc) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "corrupt gta3.img with valid LOADSCS.txd fails scene extraction");
  WriteFile(pc + "/models/gta3.img", validImg);

  // Path traversal in PakFiles.dat pack name must be rejected cleanly.
  std::vector<uint8_t> lkup((82u + 1u) * 12u, 0u);
  WriteFile(pc + "/audio/CONFIG/BankLkup.dat", lkup);
  std::vector<uint8_t> paks(52u, 0u);
  memcpy(paks.data(), "../evil", 7u);
  WriteFile(pc + "/audio/CONFIG/PakFiles.dat", paks);
  EXPECT_TRUE(PortBannerExtractJingle(pc.c_str(), &aud) ==
                  PORT_BANNER_EXTRACT_MISSING_DATA,
              "path traversal pack name rejected in jingle extractor");

  // 0-byte files must fail pre-flight and extraction.
  std::vector<uint8_t> emptyBytes;
  WriteFile(pc + "/models/gta3.img", emptyBytes);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "0-byte gta3.img fails pre-flight");
  WriteFile(pc + "/models/gta3.img", validImg);
  WriteFile(pc + "/models/txd/LOADSCS.txd", emptyBytes);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "0-byte LOADSCS.txd fails pre-flight");
  WriteFile(pc + "/models/txd/LOADSCS.txd", validTxd);
  WriteFile(pc + "/models/player.img", emptyBytes);
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "0-byte player.img fails pre-flight");

  // Missing gta3.img with valid loadscs.txd and player.img must fail pre-flight.
  WriteFile(pc + "/models/player.img", validImg);
  unlink((pc + "/models/gta3.img").c_str());
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "missing gta3.img fails pre-flight");
  // Directory standing in for gta3.img must fail pre-flight.
  MakeDir(pc + "/models/gta3.img");
  EXPECT_TRUE(!PortBannerHasRequiredAssets(pc.c_str()),
              "directory named gta3.img fails pre-flight");
  rmdir((pc + "/models/gta3.img").c_str());
  WriteFile(pc + "/models/gta3.img", validImg);

  // 0-byte, corrupt non-empty, and directory LOADSCS.txd must not shadow LOADSUK.txd.
  WriteFile(pc + "/models/txd/LOADSUK.txd", WrapTxd(oneTex));
  WriteFile(pc + "/models/txd/LOADSCS.txd", emptyBytes);
  EXPECT_TRUE(PortBannerHasRequiredAssets(pc.c_str()),
              "0-byte LOADSCS.txd falls back to valid LOADSUK.txd");
  EXPECT_TRUE(PortBannerExtractIcon(pc.c_str(), &icon) == PORT_BANNER_EXTRACT_OK,
              "0-byte LOADSCS.txd does not shadow LOADSUK.txd for icon");
  WriteTextFile(pc + "/models/txd/LOADSCS.txd", "CORRUPT_NONEMPTY_TXD_BYTES");
  EXPECT_TRUE(PortBannerHasRequiredAssets(pc.c_str()),
              "corrupt non-empty LOADSCS.txd falls back to valid LOADSUK.txd");
  EXPECT_TRUE(PortBannerExtractIcon(pc.c_str(), &icon) == PORT_BANNER_EXTRACT_OK,
              "corrupt non-empty LOADSCS.txd does not shadow LOADSUK.txd for icon");
  unlink((pc + "/models/txd/LOADSCS.txd").c_str());
  MakeDir(pc + "/models/txd/LOADSCS.txd");
  EXPECT_TRUE(PortBannerHasRequiredAssets(pc.c_str()),
              "directory LOADSCS.txd falls back to valid LOADSUK.txd");
  EXPECT_TRUE(PortBannerExtractIcon(pc.c_str(), &icon) == PORT_BANNER_EXTRACT_OK,
              "directory LOADSCS.txd does not shadow LOADSUK.txd for icon");
  rmdir((pc + "/models/txd/LOADSCS.txd").c_str());

  // 0-byte LOADSAA.TXD scan candidate must not shadow LOADSJP.TXD.
  unlink((pc + "/models/txd/LOADSUK.txd").c_str());
  WriteFile(pc + "/models/txd/LOADSAA.TXD", emptyBytes);
  WriteFile(pc + "/models/txd/LOADSJP.TXD", validTxd);
  EXPECT_TRUE(PortBannerHasRequiredAssets(pc.c_str()),
              "0-byte LOADSAA.TXD scan candidate skips to LOADSJP.TXD");
  unlink((pc + "/models/player.img").c_str());
  RemoveTree(pc);

  // Uppercase PS2 layout with regional LOADSJP.TXD passes pre-flight.
  std::string ps2 = CreateTempRoot("reqps2");
  EXPECT_TRUE(!ps2.empty(), "created reqps2 temp dir");
  MakeDir(ps2 + "/MODELS");
  MakeDir(ps2 + "/MODELS/TXD");
  WriteFile(ps2 + "/MODELS/GTA3.IMG", validImg);
  WriteFile(ps2 + "/MODELS/PLAYER.IMG", validImg);
  WriteFile(ps2 + "/MODELS/TXD/LOADSJP.TXD", validTxd);
  EXPECT_TRUE(PortBannerHasRequiredAssets(ps2.c_str()),
              "uppercase PS2 layout with LOADSJP.TXD passes pre-flight");
  unlink((ps2 + "/MODELS/PLAYER.IMG").c_str());
  unlink((ps2 + "/MODELS/TXD/LOADSJP.TXD").c_str());
  rmdir((ps2 + "/MODELS/TXD").c_str());
  RemoveTree(ps2);
}

int main() {
  TestDefaultAndMissing();
  TestHasRequiredAssetsAndTruncated();
  TestPcFullPipelineAndPresets();
  TestModOversizeFallback();
  TestPs2FallbackAndVagDecoder();
  TestPs2SkinSplitRemap();
  if (gFailures > 0) {
    fprintf(stderr, "banner_assets_3ds_test: %d failure(s)\n", gFailures);
    return 1;
  }
  printf("banner_assets_3ds_test: PASS\n");
  return 0;
}
