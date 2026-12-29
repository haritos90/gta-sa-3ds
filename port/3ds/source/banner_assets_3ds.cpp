#include "banner_assets_3ds.h"

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <vector>

#ifdef fopen
#undef fopen
#endif

namespace {

static const float kPi = 3.14159265358979323846f;
static const float kDegToRad = kPi / 180.0f;

static const uint32_t kRwIdStruct = 0x0001u;
static const uint32_t kRwIdString = 0x0002u;
static const uint32_t kRwIdExtension = 0x0003u;
static const uint32_t kRwIdTexture = 0x0006u;
static const uint32_t kRwIdMaterial = 0x0007u;
static const uint32_t kRwIdMatList = 0x0008u;
static const uint32_t kRwIdFrameList = 0x000Eu;
static const uint32_t kRwIdGeometry = 0x000Fu;
static const uint32_t kRwIdClump = 0x0010u;
static const uint32_t kRwIdAtomic = 0x0014u;
static const uint32_t kRwIdTextureNative = 0x0015u;
static const uint32_t kRwIdTexDictionary = 0x0016u;
static const uint32_t kRwIdGeometryList = 0x001Au;
static const uint32_t kRwIdRightToRender = 0x001Fu;
static const uint32_t kRwIdSkinPlugin = 0x0116u;
static const uint32_t kRwIdHAnimPlugin = 0x011Eu;
static const uint32_t kRwIdPdsPlugin = 0x0131u;
static const uint32_t kRwIdBinMeshPlugin = 0x050Eu;
static const uint32_t kRwIdNativeDataPlugin = 0x0510u;
static const uint32_t kRwIdNodeNamePlugin = 0x0253F2FEu;

static const uint32_t kRwGeomPrelit = 0x00000008u;
static const uint32_t kRwGeomTextured = 0x00000004u;
static const uint32_t kRwGeomTextured2 = 0x00000080u;
static const uint32_t kRwGeomNative = 0x01000000u;

static const uint32_t kPlatformD3d8 = 8u;
static const uint32_t kPlatformD3d9 = 9u;
static const uint32_t kPlatformSky2Geom = 4u;
static const uint32_t kPlatformPs2Tex = 0x00325350u;

static const uint32_t kD3dFmtA8R8G8B8 = 21u;
static const uint32_t kD3dFmtX8R8G8B8 = 22u;
static const uint32_t kD3dFmtR5G6B5 = 23u;
static const uint32_t kD3dFmtX1R5G5B5 = 24u;
static const uint32_t kD3dFmtA1R5G5B5 = 25u;
static const uint32_t kD3dFmtA4R4G4B4 = 26u;
static const uint32_t kD3dFmtP8 = 41u;
static const uint32_t kD3dFmtL8 = 50u;
static const uint32_t kD3dFmtDxt1 = 0x31545844u;
static const uint32_t kD3dFmtDxt2 = 0x32545844u;
static const uint32_t kD3dFmtDxt3 = 0x33545844u;
static const uint32_t kD3dFmtDxt4 = 0x34545844u;
static const uint32_t kD3dFmtDxt5 = 0x35545844u;

static const uint32_t kRasterPixelMask = 0x0F00u;
static const uint32_t kRaster1555 = 0x0100u;
static const uint32_t kRaster565 = 0x0200u;
static const uint32_t kRaster4444 = 0x0300u;
static const uint32_t kRasterLum8 = 0x0400u;
static const uint32_t kRaster8888 = 0x0500u;
static const uint32_t kRaster888 = 0x0600u;
static const uint32_t kRaster555 = 0x0A00u;
static const uint32_t kRasterPal8 = 0x2000u;
static const uint32_t kRasterPal4 = 0x4000u;

static const uint32_t kSkyPipeBuilding = 0x53F20081u;
static const uint32_t kSkyPipeBuildingDn = 0x53F20083u;
static const uint32_t kSkyPipeBuildingEnv = 0x53F2008Du;
static const uint32_t kSkyPipeBuildingDnEnv = 0x53F2008Fu;
static const uint32_t kSkyPipeBuildingUva = 0x53F20091u;
static const uint32_t kSkyPipeBuildingDnUva = 0x53F20093u;
static const uint32_t kSkyPipeVehicle = 0x53F20085u;
static const uint32_t kSkyPipeVehicleEnv = 0x53F20087u;
static const uint32_t kSkyPipeVehicleSpec = 0x53F2008Bu;
static const uint32_t kSkyPipeCarFxSkinned = 0x53F20089u;

static const uint32_t kMaxImgEntryBytes = 2u * 1024u * 1024u;
static const uint32_t kMaxTexChunkBytes = 2u * 1024u * 1024u;
static const uint32_t kMaxTxdTextureDim = 4096u;
static const uint32_t kLoadingBankId = 82u;
static const uint32_t kBankLookupRecordBytes = 12u;
static const uint32_t kPakFileRecordBytes = 52u;
static const uint32_t kBankHeaderBytes = 4804u;
static const uint32_t kBankSoundRecordBytes = 12u;
static const uint32_t kBankMaxSounds = 400u;

enum PedBoneTag {
  kBoneRoot = 0,
  kBonePelvis = 1,
  kBoneSpine = 2,
  kBoneSpine1 = 3,
  kBoneNeck = 4,
  kBoneHead = 5,
  kBoneRClavicle = 21,
  kBoneRUpperArm = 22,
  kBoneRForeArm = 23,
  kBoneRHand = 24,
  kBoneLClavicle = 31,
  kBoneLUpperArm = 32,
  kBoneLForeArm = 33,
  kBoneLHand = 34,
  kBoneLThigh = 41,
  kBoneLCalf = 42,
  kBoneLFoot = 43,
  kBoneRThigh = 51,
  kBoneRCalf = 52,
  kBoneRFoot = 53
};

static inline uint16_t ReadU16LE(const uint8_t *p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

static inline int16_t ReadI16LE(const uint8_t *p) {
  return static_cast<int16_t>(ReadU16LE(p));
}

static inline uint32_t ReadU32LE(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

static inline int32_t ReadI32LE(const uint8_t *p) {
  return static_cast<int32_t>(ReadU32LE(p));
}

static inline uint64_t ReadU64LE(const uint8_t *p) {
  return static_cast<uint64_t>(ReadU32LE(p)) |
         (static_cast<uint64_t>(ReadU32LE(p + 4)) << 32);
}

static inline float ReadF32LE(const uint8_t *p) {
  uint32_t bits = ReadU32LE(p);
  float val = 0.0f;
  memcpy(&val, &bits, sizeof(val));
  return val;
}

static inline uint8_t Expand5To8(uint32_t v) {
  v &= 31u;
  return static_cast<uint8_t>((v << 3) | (v >> 2));
}

static inline uint8_t Expand6To8(uint32_t v) {
  v &= 63u;
  return static_cast<uint8_t>((v << 2) | (v >> 4));
}

static inline float ClampF(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static inline uint8_t FloatToU8(float v) {
  if (!std::isfinite(v)) return 0u;
  int iv = static_cast<int>(v + 0.5f);
  if (iv < 0) return 0u;
  if (iv > 255) return 255u;
  return static_cast<uint8_t>(iv);
}

static std::string ToLowerAscii(const std::string &s) {
  std::string out;
  out.resize(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    out[i] = static_cast<char>(tolower(c));
  }
  return out;
}

static bool EqualsNoCase(const std::string &a, const char *b) {
  size_t i = 0;
  for (; i < a.size() && b[i] != '\0'; ++i) {
    if (tolower(static_cast<unsigned char>(a[i])) !=
        tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return i == a.size() && b[i] == '\0';
}

static bool StartsWithNoCase(const std::string &s, const char *prefix) {
  size_t i = 0;
  for (; prefix[i] != '\0'; ++i) {
    if (i >= s.size()) return false;
    if (tolower(static_cast<unsigned char>(s[i])) !=
        tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

static bool EndsWithNoCase(const std::string &s, const char *suffix) {
  size_t slen = strlen(suffix);
  if (s.size() < slen) return false;
  size_t off = s.size() - slen;
  for (size_t i = 0; i < slen; ++i) {
    if (tolower(static_cast<unsigned char>(s[off + i])) !=
        tolower(static_cast<unsigned char>(suffix[i]))) {
      return false;
    }
  }
  return true;
}

static bool ContainsNoCase(const std::string &s, const char *needle) {
  std::string ls = ToLowerAscii(s);
  std::string ln = ToLowerAscii(needle);
  return ls.find(ln) != std::string::npos;
}

static std::string ReadFixedString(const uint8_t *p, size_t maxLen) {
  size_t len = 0;
  while (len < maxLen && p[len] != 0) ++len;
  return std::string(reinterpret_cast<const char *>(p), len);
}

static bool PathExists(const std::string &path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

static uint32_t Fnv1aBytes(uint32_t hash, const void *data, size_t len) {
  const uint8_t *p = reinterpret_cast<const uint8_t *>(data);
  for (size_t i = 0; i < len; ++i) {
    hash ^= static_cast<uint32_t>(p[i]);
    hash *= 16777619u;
  }
  return hash;
}

static bool IsValidImgVer2File(const std::string &path, struct stat *outSt) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 8) {
    return false;
  }
  FILE *fp = fopen(path.c_str(), "rb");
  if (!fp) return false;
  uint8_t hdr[8];
  size_t n = fread(hdr, 1, sizeof(hdr), fp);
  fclose(fp);
  if (n != sizeof(hdr)) return false;
  uint32_t count = ReadU32LE(hdr + 4);
  if (memcmp(hdr, "VER2", 4) != 0 || count == 0u || count > 65536u) return false;
  if (outSt) *outSt = st;
  return true;
}

static bool IsValidLoadsTxdFile(const std::string &path, struct stat *outSt) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 12) {
    return false;
  }
  FILE *fp = fopen(path.c_str(), "rb");
  if (!fp) return false;
  uint8_t hdr[12];
  size_t n = fread(hdr, 1, sizeof(hdr), fp);
  fclose(fp);
  if (n != sizeof(hdr)) return false;
  if (ReadU32LE(hdr) != kRwIdTexDictionary || ReadU32LE(hdr + 4) == 0u) {
    return false;
  }
  if (outSt) *outSt = st;
  return true;
}

static bool ResolvePathInsensitive(const char *root,
                                   const char *const *parts,
                                   size_t partCount,
                                   std::string *outPath) {
  if (!root || root[0] == '\0' || !outPath) return false;
  std::string cur(root);
  while (cur.size() > 1 && (cur.back() == '/' || cur.back() == '\\')) {
    cur.pop_back();
  }
  for (size_t i = 0; i < partCount; ++i) {
    if (!parts[i] || parts[i][0] == '\0') continue;
    std::string direct = cur + "/" + parts[i];
    if (PathExists(direct)) {
      cur = direct;
      continue;
    }
    DIR *dir = opendir(cur.c_str());
    if (!dir) return false;
    std::string matched;
    struct dirent *ent = NULL;
    while ((ent = readdir(dir)) != NULL) {
      if (EqualsNoCase(ent->d_name, parts[i])) {
        matched = ent->d_name;
        if (strcmp(ent->d_name, parts[i]) == 0) break;
      }
    }
    closedir(dir);
    if (matched.empty()) return false;
    cur += "/" + matched;
  }
  *outPath = cur;
  return true;
}

static bool ResolveLoadsTxdPath(const char *root, std::string *outPath) {
  const char *loadA[3] = {"models", "txd", "LOADSCS.txd"};
  const char *loadB[3] = {"models", "txd", "LOADSUK.txd"};
  std::string candidate;
  if (ResolvePathInsensitive(root, loadA, 3, &candidate) &&
      IsValidLoadsTxdFile(candidate, NULL)) {
    *outPath = candidate;
    return true;
  }
  if (ResolvePathInsensitive(root, loadB, 3, &candidate) &&
      IsValidLoadsTxdFile(candidate, NULL)) {
    *outPath = candidate;
    return true;
  }
  const char *txdDirParts[2] = {"models", "txd"};
  std::string txdDir;
  if (!ResolvePathInsensitive(root, txdDirParts, 2, &txdDir)) return false;
  DIR *dir = opendir(txdDir.c_str());
  if (!dir) return false;
  std::string best;
  std::string bestPath;
  struct dirent *ent = NULL;
  while ((ent = readdir(dir)) != NULL) {
    std::string name(ent->d_name);
    if (StartsWithNoCase(name, "loads") && EndsWithNoCase(name, ".txd")) {
      std::string full = txdDir + "/" + name;
      if (!IsValidLoadsTxdFile(full, NULL)) continue;
      if (best.empty() || ToLowerAscii(name) < ToLowerAscii(best)) {
        best = name;
        bestPath = full;
      }
    }
  }
  closedir(dir);
  if (best.empty()) return false;
  *outPath = bestPath;
  return true;
}

static bool SeekAbs(FILE *fp, uint64_t offset) {
  if (offset > static_cast<uint64_t>(std::numeric_limits<off_t>::max())) {
    return false;
  }
  return fseeko(fp, static_cast<off_t>(offset), SEEK_SET) == 0;
}

static bool ReadFileBounded(const std::string &path,
                            std::vector<uint8_t> *out,
                            size_t maxBytes) {
  out->clear();
  struct stat st;
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 ||
      static_cast<uint64_t>(st.st_size) > maxBytes) {
    return false;
  }
  FILE *fp = fopen(path.c_str(), "rb");
  if (!fp) return false;
  if (fseeko(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return false;
  }
  off_t endPos = ftello(fp);
  if (endPos < 0 || static_cast<uint64_t>(endPos) > maxBytes) {
    fclose(fp);
    return false;
  }
  if (fseeko(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return false;
  }
  size_t sz = static_cast<size_t>(endPos);
  out->resize(sz);
  if (sz > 0 && fread(out->data(), 1, sz, fp) != sz) {
    out->clear();
    fclose(fp);
    return false;
  }
  fclose(fp);
  return true;
}

// ---------------------------------------------------------------------------
// Compact 3D vector and affine RenderWare row-major matrix math.
// ---------------------------------------------------------------------------

struct Vec3 {
  float x, y, z;
};

struct Mat4 {
  float r[3];
  float u[3];
  float a[3];
  float p[3];
};

static inline Vec3 Vec3Make(float x, float y, float z) {
  Vec3 v;
  v.x = x;
  v.y = y;
  v.z = z;
  return v;
}

static inline Vec3 Vec3Sub(const Vec3 &a, const Vec3 &b) {
  return Vec3Make(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline Vec3 Vec3Cross(const Vec3 &a, const Vec3 &b) {
  return Vec3Make(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                  a.x * b.y - a.y * b.x);
}

static inline float Vec3Dot(const Vec3 &a, const Vec3 &b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline Vec3 Vec3Normalize(const Vec3 &v) {
  float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
  if (lenSq <= 1e-12f) return Vec3Make(0.0f, 1.0f, 0.0f);
  float inv = 1.0f / sqrtf(lenSq);
  return Vec3Make(v.x * inv, v.y * inv, v.z * inv);
}

static Mat4 Mat4Identity() {
  Mat4 m;
  memset(&m, 0, sizeof(m));
  m.r[0] = 1.0f;
  m.u[1] = 1.0f;
  m.a[2] = 1.0f;
  return m;
}

static Mat4 Mat4Mul(const Mat4 &a, const Mat4 &b) {
  Mat4 out;
  for (int j = 0; j < 3; ++j) {
    out.r[j] = a.r[0] * b.r[j] + a.r[1] * b.u[j] + a.r[2] * b.a[j];
    out.u[j] = a.u[0] * b.r[j] + a.u[1] * b.u[j] + a.u[2] * b.a[j];
    out.a[j] = a.a[0] * b.r[j] + a.a[1] * b.u[j] + a.a[2] * b.a[j];
    out.p[j] = a.p[0] * b.r[j] + a.p[1] * b.u[j] + a.p[2] * b.a[j] + b.p[j];
  }
  return out;
}

static Vec3 Mat4TransformPoint(const Mat4 &m, const Vec3 &v) {
  return Vec3Make(v.x * m.r[0] + v.y * m.u[0] + v.z * m.a[0] + m.p[0],
                  v.x * m.r[1] + v.y * m.u[1] + v.z * m.a[1] + m.p[1],
                  v.x * m.r[2] + v.y * m.u[2] + v.z * m.a[2] + m.p[2]);
}

static Vec3 Mat4TransformDir(const Mat4 &m, const Vec3 &v) {
  return Vec3Make(v.x * m.r[0] + v.y * m.u[0] + v.z * m.a[0],
                  v.x * m.r[1] + v.y * m.u[1] + v.z * m.a[1],
                  v.x * m.r[2] + v.y * m.u[2] + v.z * m.a[2]);
}

static Mat4 Mat4InvertAffine(const Mat4 &m) {
  float a00 = m.r[0], a01 = m.r[1], a02 = m.r[2];
  float a10 = m.u[0], a11 = m.u[1], a12 = m.u[2];
  float a20 = m.a[0], a21 = m.a[1], a22 = m.a[2];
  float c00 = a11 * a22 - a12 * a21;
  float c01 = a12 * a20 - a10 * a22;
  float c02 = a10 * a21 - a11 * a20;
  float det = a00 * c00 + a01 * c01 + a02 * c02;
  if (fabsf(det) < 1e-8f) return Mat4Identity();
  float invDet = 1.0f / det;
  Mat4 inv;
  inv.r[0] = c00 * invDet;
  inv.r[1] = (a02 * a21 - a01 * a22) * invDet;
  inv.r[2] = (a01 * a12 - a02 * a11) * invDet;
  inv.u[0] = c01 * invDet;
  inv.u[1] = (a00 * a22 - a02 * a20) * invDet;
  inv.u[2] = (a02 * a10 - a00 * a12) * invDet;
  inv.a[0] = c02 * invDet;
  inv.a[1] = (a01 * a20 - a00 * a21) * invDet;
  inv.a[2] = (a00 * a11 - a01 * a10) * invDet;
  for (int j = 0; j < 3; ++j) {
    inv.p[j] = -(m.p[0] * inv.r[j] + m.p[1] * inv.u[j] + m.p[2] * inv.a[j]);
  }
  return inv;
}

static Mat4 Mat4RotX(float deg) {
  float rad = deg * kDegToRad;
  float c = cosf(rad), s = sinf(rad);
  Mat4 m = Mat4Identity();
  m.u[1] = c;
  m.u[2] = s;
  m.a[1] = -s;
  m.a[2] = c;
  return m;
}

static Mat4 Mat4RotY(float deg) {
  float rad = deg * kDegToRad;
  float c = cosf(rad), s = sinf(rad);
  Mat4 m = Mat4Identity();
  m.r[0] = c;
  m.r[2] = -s;
  m.a[0] = s;
  m.a[2] = c;
  return m;
}

static Mat4 Mat4RotZ(float deg) {
  float rad = deg * kDegToRad;
  float c = cosf(rad), s = sinf(rad);
  Mat4 m = Mat4Identity();
  m.r[0] = c;
  m.r[1] = s;
  m.u[0] = -s;
  m.u[1] = c;
  return m;
}

static Mat4 Mat4EulerXYZ(float rxDeg, float ryDeg, float rzDeg) {
  return Mat4Mul(Mat4Mul(Mat4RotX(rxDeg), Mat4RotY(ryDeg)), Mat4RotZ(rzDeg));
}

// Convert a unit quaternion directly into a RenderWare row-major rotation matrix.
static Mat4 Mat4FromQuat(float x, float y, float z, float w) {
  float lenSq = x * x + y * y + z * z + w * w;
  if (lenSq < 1e-8f) return Mat4Identity();
  float inv = 1.0f / sqrtf(lenSq);
  x *= inv;
  y *= inv;
  z *= inv;
  w *= inv;
  float xx = x * x, yy = y * y, zz = z * z;
  float xy = x * y, xz = x * z, yz = y * z;
  float wx = w * x, wy = w * y, wz = w * z;
  Mat4 m = Mat4Identity();
  m.r[0] = 1.0f - 2.0f * (yy + zz);
  m.r[1] = 2.0f * (xy + wz);
  m.r[2] = 2.0f * (xz - wy);
  m.u[0] = 2.0f * (xy - wz);
  m.u[1] = 1.0f - 2.0f * (xx + zz);
  m.u[2] = 2.0f * (yz + wx);
  m.a[0] = 2.0f * (xz + wy);
  m.a[1] = 2.0f * (yz - wx);
  m.a[2] = 1.0f - 2.0f * (xx + yy);
  return m;
}

// ---------------------------------------------------------------------------
// Streaming IMG VER2 archive reader using a 4 KiB directory scan buffer.
// ---------------------------------------------------------------------------

struct ImgEntryLoc {
  uint32_t offsetSectors;
  uint32_t sizeSectors;
};

class ImgArchive {
 public:
  ImgArchive() : fp_(NULL), entryCount_(0) {}
  ~ImgArchive() { Close(); }

  bool Open(const std::string &path) {
    Close();
    fp_ = fopen(path.c_str(), "rb");
    if (!fp_) return false;
    uint8_t hdr[8];
    if (fread(hdr, 1, 8, fp_) != 8) {
      Close();
      return false;
    }
    if (memcmp(hdr, "VER2", 4) != 0) {
      Close();
      return false;
    }
    uint32_t count = ReadU32LE(hdr + 4);
    if (count == 0 || count > 65536u) {
      Close();
      return false;
    }
    entryCount_ = count;
    return true;
  }

  void Close() {
    if (fp_) {
      fclose(fp_);
      fp_ = NULL;
    }
    entryCount_ = 0;
    entries_.clear();
  }

  bool IsOpen() const { return fp_ != NULL; }

  // Scan the IMG directory once in 4 KiB chunks to record requested entries.
  void IndexRequested(const std::vector<std::string> &wantLower) {
    entries_.clear();
    if (!fp_ || wantLower.empty()) return;
    std::map<std::string, bool> wanted;
    for (size_t i = 0; i < wantLower.size(); ++i) {
      wanted[wantLower[i]] = true;
    }
    if (!SeekAbs(fp_, 8u)) return;
    uint8_t buf[4096];
    uint32_t remaining = entryCount_;
    while (remaining > 0) {
      uint32_t batch = remaining < 128u ? remaining : 128u;
      size_t wantBytes = static_cast<size_t>(batch) * 32u;
      if (fread(buf, 1, wantBytes, fp_) != wantBytes) break;
      for (uint32_t i = 0; i < batch; ++i) {
        const uint8_t *rec = buf + i * 32u;
        std::string name = ToLowerAscii(ReadFixedString(rec + 8, 24));
        if (wanted.find(name) != wanted.end()) {
          ImgEntryLoc loc;
          loc.offsetSectors = ReadU32LE(rec);
          uint16_t streamSz = ReadU16LE(rec + 4);
          uint16_t archSz = ReadU16LE(rec + 6);
          loc.sizeSectors = streamSz ? streamSz : archSz;
          entries_[name] = loc;
        }
      }
      remaining -= batch;
      if (entries_.size() == wanted.size()) break;
    }
  }

  bool HasEntry(const std::string &lowerName) const {
    return entries_.find(lowerName) != entries_.end();
  }

  bool ReadEntry(const std::string &lowerName,
                 std::vector<uint8_t> *out,
                 uint32_t maxBytes,
                 bool *outOversized) {
    out->clear();
    if (outOversized) *outOversized = false;
    if (!fp_) return false;
    std::map<std::string, ImgEntryLoc>::const_iterator it =
        entries_.find(lowerName);
    if (it == entries_.end()) return false;
    uint64_t byteSize = static_cast<uint64_t>(it->second.sizeSectors) * 2048ull;
    if (byteSize == 0) return false;
    if (byteSize > maxBytes) {
      if (outOversized) *outOversized = true;
      return false;
    }
    uint64_t byteOff =
        static_cast<uint64_t>(it->second.offsetSectors) * 2048ull;
    if (!SeekAbs(fp_, byteOff)) return false;
    out->resize(static_cast<size_t>(byteSize));
    if (fread(out->data(), 1, static_cast<size_t>(byteSize), fp_) !=
        static_cast<size_t>(byteSize)) {
      out->clear();
      return false;
    }
    return true;
  }

 private:
  FILE *fp_;
  uint32_t entryCount_;
  std::map<std::string, ImgEntryLoc> entries_;
};

// ---------------------------------------------------------------------------
// Image scaling and RenderWare TXD (PC D3D8/D3D9 + PS2 native) decoding.
// ---------------------------------------------------------------------------

struct AreaSpan {
  uint32_t srcIndex;
  uint32_t weight;
};

static void BuildCoverageSpans(uint32_t start,
                               uint32_t srcSize,
                               uint32_t dstSize,
                               std::vector<std::vector<AreaSpan> > *out) {
  out->clear();
  out->resize(dstSize);
  for (uint32_t o = 0; o < dstSize; ++o) {
    uint64_t begin = static_cast<uint64_t>(o) * srcSize;
    uint64_t end = static_cast<uint64_t>(o + 1u) * srcSize;
    uint32_t first = static_cast<uint32_t>(begin / dstSize);
    uint32_t last = static_cast<uint32_t>((end - 1u) / dstSize);
    for (uint32_t s = first; s <= last; ++s) {
      uint64_t s0 = static_cast<uint64_t>(s) * dstSize;
      uint64_t s1 = static_cast<uint64_t>(s + 1u) * dstSize;
      uint64_t lo = begin > s0 ? begin : s0;
      uint64_t hi = end < s1 ? end : s1;
      if (hi > lo) {
        AreaSpan sp;
        sp.srcIndex = start + s;
        sp.weight = static_cast<uint32_t>(hi - lo);
        (*out)[o].push_back(sp);
      }
    }
  }
}

static uint8_t RoundDivU64(uint64_t num, uint64_t den) {
  if (den == 0) return 0;
  uint64_t val = (2ull * num + den) / (2ull * den);
  return val > 255ull ? 255u : static_cast<uint8_t>(val);
}

static void AreaScaleRgba(const uint8_t *src,
                          uint32_t srcW,
                          uint32_t srcH,
                          uint32_t cropX,
                          uint32_t cropY,
                          uint32_t cropW,
                          uint32_t cropH,
                          uint32_t dstW,
                          uint32_t dstH,
                          std::vector<uint8_t> *out) {
  out->assign(static_cast<size_t>(dstW) * dstH * 4u, 0u);
  if (cropW == 0 || cropH == 0 || dstW == 0 || dstH == 0) return;
  if (cropX == 0 && cropY == 0 && cropW == srcW && cropH == srcH &&
      dstW == srcW && dstH == srcH) {
    memcpy(out->data(), src, out->size());
    return;
  }
  std::vector<std::vector<AreaSpan> > cols;
  std::vector<std::vector<AreaSpan> > rows;
  BuildCoverageSpans(cropX, cropW, dstW, &cols);
  BuildCoverageSpans(cropY, cropH, dstH, &rows);
  uint64_t totalWeight = static_cast<uint64_t>(cropW) * cropH;
  for (uint32_t oy = 0; oy < dstH; ++oy) {
    const std::vector<AreaSpan> &ySpans = rows[oy];
    for (uint32_t ox = 0; ox < dstW; ++ox) {
      const std::vector<AreaSpan> &xSpans = cols[ox];
      uint64_t aSum = 0;
      uint64_t rSum = 0;
      uint64_t gSum = 0;
      uint64_t bSum = 0;
      for (size_t yi = 0; yi < ySpans.size(); ++yi) {
        uint32_t sy = ySpans[yi].srcIndex;
        uint64_t yw = ySpans[yi].weight;
        const uint8_t *rowPtr = src + static_cast<size_t>(sy) * srcW * 4u;
        for (size_t xi = 0; xi < xSpans.size(); ++xi) {
          uint32_t sx = xSpans[xi].srcIndex;
          uint64_t w = yw * xSpans[xi].weight;
          const uint8_t *px = rowPtr + static_cast<size_t>(sx) * 4u;
          uint64_t a = static_cast<uint64_t>(px[3]) * w;
          aSum += a;
          rSum += static_cast<uint64_t>(px[0]) * a;
          gSum += static_cast<uint64_t>(px[1]) * a;
          bSum += static_cast<uint64_t>(px[2]) * a;
        }
      }
      uint8_t *dst = out->data() + (static_cast<size_t>(oy) * dstW + ox) * 4u;
      if (aSum > 0) {
        dst[0] = RoundDivU64(rSum, aSum);
        dst[1] = RoundDivU64(gSum, aSum);
        dst[2] = RoundDivU64(bSum, aSum);
        dst[3] = RoundDivU64(aSum, totalWeight);
      }
    }
  }
}

static uint16_t FitPow2(uint32_t src, uint16_t maxDim) {
  uint16_t d = 8u;
  while (d < maxDim && static_cast<uint32_t>(d) * 2u <= src) {
    d = static_cast<uint16_t>(d * 2u);
  }
  return d;
}

static bool HasNonOpaqueAlpha(const std::vector<uint8_t> &rgba) {
  for (size_t i = 3; i < rgba.size(); i += 4) {
    if (rgba[i] < 250u) return true;
  }
  return false;
}

struct RwChunk {
  uint32_t type;
  uint32_t size;
  uint32_t version;
  size_t payloadStart;
  size_t payloadEnd;
};

static bool ReadRwChunk(const uint8_t *data,
                        size_t limit,
                        size_t offset,
                        RwChunk *out) {
  if (offset > limit || limit - offset < 12u) return false;
  out->type = ReadU32LE(data + offset);
  out->size = ReadU32LE(data + offset + 4u);
  out->version = ReadU32LE(data + offset + 8u);
  out->payloadStart = offset + 12u;
  if (out->size > limit - out->payloadStart) return false;
  out->payloadEnd = out->payloadStart + out->size;
  return true;
}

enum D3dPixelKind {
  kPxUnknown = 0,
  kPx8888,
  kPx888,
  kPx565,
  kPx1555,
  kPx555,
  kPx4444,
  kPxLum8,
  kPxPal8,
  kPxPal4,
  kPxDxt1,
  kPxDxt3,
  kPxDxt5
};

static D3dPixelKind ClassifyRasterFormat(uint32_t rasterFmt) {
  if (rasterFmt & kRasterPal8) return kPxPal8;
  if (rasterFmt & kRasterPal4) return kPxPal4;
  switch (rasterFmt & kRasterPixelMask) {
    case kRaster1555:
      return kPx1555;
    case kRaster565:
      return kPx565;
    case kRaster4444:
      return kPx4444;
    case kRasterLum8:
      return kPxLum8;
    case kRaster8888:
      return kPx8888;
    case kRaster888:
      return kPx888;
    case kRaster555:
      return kPx555;
    default:
      return kPxUnknown;
  }
}

static D3dPixelKind ClassifyDxtFourcc(uint32_t fourcc) {
  switch (fourcc) {
    case kD3dFmtDxt1:
      return kPxDxt1;
    case kD3dFmtDxt2:
    case kD3dFmtDxt3:
      return kPxDxt3;
    case kD3dFmtDxt4:
    case kD3dFmtDxt5:
      return kPxDxt5;
    default:
      return kPxUnknown;
  }
}

static D3dPixelKind ClassifyD3d9Format(uint32_t d3dFmt, uint32_t rasterFmt) {
  if (rasterFmt & (kRasterPal8 | kRasterPal4)) {
    return ClassifyRasterFormat(rasterFmt);
  }
  switch (d3dFmt) {
    case kD3dFmtA8R8G8B8:
      return kPx8888;
    case kD3dFmtX8R8G8B8:
      return kPx888;
    case kD3dFmtR5G6B5:
      return kPx565;
    case kD3dFmtX1R5G5B5:
      return kPx555;
    case kD3dFmtA1R5G5B5:
      return kPx1555;
    case kD3dFmtA4R4G4B4:
      return kPx4444;
    case kD3dFmtL8:
      return kPxLum8;
    case kD3dFmtP8:
      return kPxPal8;
    default:
      return ClassifyDxtFourcc(d3dFmt);
  }
}

static bool IsDxtKind(D3dPixelKind kind) {
  return kind == kPxDxt1 || kind == kPxDxt3 || kind == kPxDxt5;
}

static uint32_t BytesPerPixel(D3dPixelKind kind) {
  if (kind == kPx8888 || kind == kPx888) return 4u;
  if (kind == kPx565 || kind == kPx1555 || kind == kPx555 || kind == kPx4444) {
    return 2u;
  }
  return 1u;
}

static void DecodeDxtBlock(const uint8_t *blk,
                           D3dPixelKind kind,
                           bool declaredAlpha,
                           uint8_t outRgba[64]) {
  uint8_t rgb[4][4];
  uint64_t alphaWord = 0;
  const uint8_t *colorPtr = blk;
  if (kind != kPxDxt1) {
    alphaWord = ReadU64LE(blk);
    colorPtr = blk + 8;
  }
  uint16_t c0 = ReadU16LE(colorPtr);
  uint16_t c1 = ReadU16LE(colorPtr + 2);
  uint32_t idxBits = ReadU32LE(colorPtr + 4);

  rgb[0][0] = Expand5To8(c0 >> 11);
  rgb[0][1] = Expand6To8(c0 >> 5);
  rgb[0][2] = Expand5To8(c0);
  rgb[0][3] = 255u;

  rgb[1][0] = Expand5To8(c1 >> 11);
  rgb[1][1] = Expand6To8(c1 >> 5);
  rgb[1][2] = Expand5To8(c1);
  rgb[1][3] = 255u;

  if (kind != kPxDxt1 || c0 > c1) {
    for (int c = 0; c < 3; ++c) {
      rgb[2][c] = static_cast<uint8_t>((2u * rgb[0][c] + rgb[1][c]) / 3u);
      rgb[3][c] = static_cast<uint8_t>((rgb[0][c] + 2u * rgb[1][c]) / 3u);
    }
    rgb[2][3] = 255u;
    rgb[3][3] = 255u;
  } else {
    for (int c = 0; c < 3; ++c) {
      rgb[2][c] = static_cast<uint8_t>((rgb[0][c] + rgb[1][c]) / 2u);
      rgb[3][c] = 0u;
    }
    rgb[2][3] = 255u;
    rgb[3][3] = declaredAlpha ? 0u : 255u;
  }

  uint8_t dxt5Alpha[8];
  if (kind == kPxDxt5) {
    uint32_t a0 = static_cast<uint32_t>(alphaWord & 255u);
    uint32_t a1 = static_cast<uint32_t>((alphaWord >> 8) & 255u);
    dxt5Alpha[0] = static_cast<uint8_t>(a0);
    dxt5Alpha[1] = static_cast<uint8_t>(a1);
    if (a0 > a1) {
      for (int i = 0; i < 6; ++i) {
        dxt5Alpha[2 + i] = static_cast<uint8_t>(
            ((6 - i) * a0 + (1 + i) * a1) / 7u);
      }
    } else {
      for (int i = 0; i < 4; ++i) {
        dxt5Alpha[2 + i] = static_cast<uint8_t>(
            ((4 - i) * a0 + (1 + i) * a1) / 5u);
      }
      dxt5Alpha[6] = 0u;
      dxt5Alpha[7] = 255u;
    }
  }

  uint64_t aIdxBits = alphaWord >> 16;
  for (int p = 0; p < 16; ++p) {
    uint32_t ci = (idxBits >> (p * 2)) & 3u;
    uint8_t *dst = outRgba + p * 4;
    dst[0] = rgb[ci][0];
    dst[1] = rgb[ci][1];
    dst[2] = rgb[ci][2];
    if (!declaredAlpha) {
      dst[3] = 255u;
    } else if (kind == kPxDxt1) {
      dst[3] = rgb[ci][3];
    } else if (kind == kPxDxt3) {
      dst[3] = static_cast<uint8_t>(((alphaWord >> (p * 4)) & 15u) * 17u);
    } else {
      dst[3] = dxt5Alpha[(aIdxBits >> (p * 3)) & 7u];
    }
  }
}

// Decode a D3D8/D3D9 native texture struct into RGBA, scaling large images in strips.
static bool DecodeD3dTextureStruct(const uint8_t *sdata,
                                   size_t slen,
                                   uint32_t maxOutW,
                                   uint32_t maxOutH,
                                   bool cropRef512,
                                   const uint32_t *refCrop4,
                                   uint16_t *outW,
                                   uint16_t *outH,
                                   std::vector<uint8_t> *outRgba) {
  if (slen < 88u) return false;
  uint32_t platform = ReadU32LE(sdata);
  if (platform != kPlatformD3d8 && platform != kPlatformD3d9) return false;
  uint32_t rasterFmt = ReadU32LE(sdata + 72u);
  uint32_t field = ReadU32LE(sdata + 76u);
  uint16_t width = ReadU16LE(sdata + 80u);
  uint16_t height = ReadU16LE(sdata + 82u);
  uint8_t levels = sdata[85u];
  uint8_t flags = sdata[87u];
  if (width == 0 || height == 0 || levels == 0 || width > kMaxTxdTextureDim ||
      height > kMaxTxdTextureDim) {
    return false;
  }

  D3dPixelKind kind = kPxUnknown;
  bool declaredAlpha = false;
  if (platform == kPlatformD3d9) {
    kind = ClassifyD3d9Format(field, rasterFmt);
    declaredAlpha = ((flags & 1u) != 0) || field == kD3dFmtA8R8G8B8 ||
                    field == kD3dFmtA1R5G5B5 || field == kD3dFmtA4R4G4B4 ||
                    (IsDxtKind(kind) && kind != kPxDxt1);
  } else {
    static const uint32_t kD3d8Fourcc[6] = {
        0u, kD3dFmtDxt1, kD3dFmtDxt2, kD3dFmtDxt3, kD3dFmtDxt4, kD3dFmtDxt5};
    if (flags > 5u) return false;
    kind = flags ? ClassifyDxtFourcc(kD3d8Fourcc[flags])
                 : ClassifyRasterFormat(rasterFmt);
    declaredAlpha = (field != 0) || (IsDxtKind(kind) && kind != kPxDxt1);
  }
  if (kind == kPxUnknown) return false;
  if (kind == kPx888 || kind == kPx565 || kind == kPx555 || kind == kPxLum8) {
    declaredAlpha = false;
  }

  size_t off = 88u;
  const uint8_t *palette = NULL;
  uint32_t palEntries = 0;
  if (kind == kPxPal8 || kind == kPxPal4) {
    palEntries = (kind == kPxPal8) ? 256u : 32u;
    size_t palBytes = static_cast<size_t>(palEntries) * 4u;
    if (slen - off < palBytes) return false;
    palette = sdata + off;
    off += palBytes;
  }
  if (slen - off < 4u) return false;
  uint32_t level0Size = ReadU32LE(sdata + off);
  off += 4u;
  if (level0Size > slen - off) return false;
  const uint8_t *l0 = sdata + off;

  uint32_t expectedBytes = 0;
  if (IsDxtKind(kind)) {
    uint32_t blkBytes = (kind == kPxDxt1) ? 8u : 16u;
    expectedBytes =
        ((static_cast<uint32_t>(width) + 3u) / 4u) *
        ((static_cast<uint32_t>(height) + 3u) / 4u) * blkBytes;
  } else if (kind == kPxPal4) {
    expectedBytes = (static_cast<uint32_t>(width) * height + 1u) / 2u;
  } else {
    expectedBytes =
        static_cast<uint32_t>(width) * height * BytesPerPixel(kind);
  }
  if (level0Size < expectedBytes) return false;

  uint32_t cropX = 0, cropY = 0, cropW = width, cropH = height;
  if (cropRef512 && refCrop4) {
    cropX = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[0]) * width / 512.0f), 0.0f,
               static_cast<float>(width - 1u)));
    cropY = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[1]) * height / 512.0f), 0.0f,
               static_cast<float>(height - 1u)));
    cropW = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[2]) * width / 512.0f), 1.0f,
               static_cast<float>(width - cropX)));
    cropH = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[3]) * height / 512.0f), 1.0f,
               static_cast<float>(height - cropY)));
  }

  uint16_t dstW = (maxOutW > 0) ? static_cast<uint16_t>(maxOutW) : width;
  uint16_t dstH = (maxOutH > 0) ? static_cast<uint16_t>(maxOutH) : height;
  if (!cropRef512 && maxOutW > 0 && maxOutH > 0) {
    dstW = FitPow2(cropW, static_cast<uint16_t>(maxOutW));
    dstH = FitPow2(cropH, static_cast<uint16_t>(maxOutH));
  }

  // Decode in 4-row strips into area-average accumulators to keep heap low.
  std::vector<std::vector<AreaSpan> > cols;
  std::vector<std::vector<AreaSpan> > rows;
  BuildCoverageSpans(cropX, cropW, dstW, &cols);
  BuildCoverageSpans(cropY, cropH, dstH, &rows);

  std::vector<uint64_t> accR(static_cast<size_t>(dstW) * dstH, 0ull);
  std::vector<uint64_t> accG(static_cast<size_t>(dstW) * dstH, 0ull);
  std::vector<uint64_t> accB(static_cast<size_t>(dstW) * dstH, 0ull);
  std::vector<uint64_t> accA(static_cast<size_t>(dstW) * dstH, 0ull);

  std::vector<std::vector<std::pair<uint32_t, uint32_t> > > srcRowToDst(height);
  for (uint32_t oy = 0; oy < dstH; ++oy) {
    for (size_t i = 0; i < rows[oy].size(); ++i) {
      srcRowToDst[rows[oy][i].srcIndex].push_back(
          std::make_pair(oy, rows[oy][i].weight));
    }
  }

  bool packedPal4 = (kind == kPxPal4) &&
                    (level0Size < static_cast<uint32_t>(width) * height);
  uint32_t pitch = width * BytesPerPixel(kind);
  if (!IsDxtKind(kind) && !packedPal4 && (level0Size % height == 0) &&
      (level0Size / height > pitch)) {
    pitch = level0Size / height;
  }

  std::vector<uint8_t> stripRgba(static_cast<size_t>(width) * 4u * 4u, 0u);
  uint32_t stripStep = IsDxtKind(kind) ? 4u : 1u;
  uint32_t blocksWide = (static_cast<uint32_t>(width) + 3u) / 4u;
  uint32_t blkBytes = (kind == kPxDxt1) ? 8u : 16u;

  for (uint32_t syBase = cropY; syBase < cropY + cropH;) {
    uint32_t bandY = IsDxtKind(kind) ? (syBase & ~3u) : syBase;
    uint32_t bandRows = (bandY + stripStep <= height) ? stripStep
                                                      : (height - bandY);
    if (IsDxtKind(kind)) {
      uint32_t by = bandY / 4u;
      uint8_t blkPx[64];
      for (uint32_t bx = 0; bx < blocksWide; ++bx) {
        const uint8_t *blk =
            l0 + (static_cast<size_t>(by) * blocksWide + bx) * blkBytes;
        DecodeDxtBlock(blk, kind, declaredAlpha, blkPx);
        for (uint32_t py = 0; py < bandRows; ++py) {
          uint8_t *dstRow =
              stripRgba.data() + static_cast<size_t>(py) * width * 4u;
          for (uint32_t px = 0; px < 4u; ++px) {
            uint32_t x = bx * 4u + px;
            if (x >= width) break;
            memcpy(dstRow + x * 4u, blkPx + (py * 4u + px) * 4u, 4u);
          }
        }
      }
    } else {
      uint8_t *dstRow = stripRgba.data();
      if (packedPal4) {
        for (uint32_t x = 0; x < width; ++x) {
          uint32_t pidx = bandY * width + x;
          uint32_t nib = (l0[pidx >> 1] >> ((pidx & 1u) * 4u)) & 15u;
          memcpy(dstRow + x * 4u, palette + nib * 4u, 4u);
          if (!declaredAlpha) dstRow[x * 4u + 3u] = 255u;
        }
      } else {
        const uint8_t *srcRow = l0 + static_cast<size_t>(bandY) * pitch;
        for (uint32_t x = 0; x < width; ++x) {
          uint8_t *d = dstRow + x * 4u;
          switch (kind) {
            case kPx8888:
            case kPx888:
              d[0] = srcRow[x * 4u + 2u];
              d[1] = srcRow[x * 4u + 1u];
              d[2] = srcRow[x * 4u + 0u];
              d[3] = (kind == kPx888 || !declaredAlpha) ? 255u
                                                        : srcRow[x * 4u + 3u];
              break;
            case kPx565: {
              uint16_t p = ReadU16LE(srcRow + x * 2u);
              d[0] = Expand5To8(p >> 11);
              d[1] = Expand6To8(p >> 5);
              d[2] = Expand5To8(p);
              d[3] = 255u;
              break;
            }
            case kPx1555:
            case kPx555: {
              uint16_t p = ReadU16LE(srcRow + x * 2u);
              d[0] = Expand5To8(p >> 10);
              d[1] = Expand5To8(p >> 5);
              d[2] = Expand5To8(p);
              d[3] = (kind == kPx1555 && declaredAlpha && !(p & 0x8000u))
                         ? 0u
                         : 255u;
              break;
            }
            case kPx4444: {
              uint16_t p = ReadU16LE(srcRow + x * 2u);
              d[0] = static_cast<uint8_t>(((p >> 8) & 15u) * 17u);
              d[1] = static_cast<uint8_t>(((p >> 4) & 15u) * 17u);
              d[2] = static_cast<uint8_t>((p & 15u) * 17u);
              d[3] = declaredAlpha
                         ? static_cast<uint8_t>(((p >> 12) & 15u) * 17u)
                         : 255u;
              break;
            }
            case kPxLum8:
              d[0] = d[1] = d[2] = srcRow[x];
              d[3] = 255u;
              break;
            case kPxPal8:
            case kPxPal4: {
              uint32_t pi = srcRow[x] & (palEntries - 1u);
              memcpy(d, palette + pi * 4u, 4u);
              if (!declaredAlpha) d[3] = 255u;
              break;
            }
            default:
              d[0] = d[1] = d[2] = d[3] = 255u;
              break;
          }
        }
      }
    }

    for (uint32_t py = 0; py < bandRows; ++py) {
      uint32_t sy = bandY + py;
      if (sy < cropY || sy >= cropY + cropH) continue;
      const std::vector<std::pair<uint32_t, uint32_t> > &dstRows =
          srcRowToDst[sy];
      if (dstRows.empty()) continue;
      const uint8_t *rowRgba =
          stripRgba.data() + static_cast<size_t>(py) * width * 4u;
      for (size_t di = 0; di < dstRows.size(); ++di) {
        uint32_t oy = dstRows[di].first;
        uint64_t yw = dstRows[di].second;
        size_t dstRowOff = static_cast<size_t>(oy) * dstW;
        for (uint32_t ox = 0; ox < dstW; ++ox) {
          const std::vector<AreaSpan> &xSpans = cols[ox];
          uint64_t aSum = 0, rSum = 0, gSum = 0, bSum = 0;
          for (size_t xi = 0; xi < xSpans.size(); ++xi) {
            const uint8_t *px = rowRgba + xSpans[xi].srcIndex * 4u;
            uint64_t a = static_cast<uint64_t>(px[3]) * yw * xSpans[xi].weight;
            aSum += a;
            rSum += static_cast<uint64_t>(px[0]) * a;
            gSum += static_cast<uint64_t>(px[1]) * a;
            bSum += static_cast<uint64_t>(px[2]) * a;
          }
          accR[dstRowOff + ox] += rSum;
          accG[dstRowOff + ox] += gSum;
          accB[dstRowOff + ox] += bSum;
          accA[dstRowOff + ox] += aSum;
        }
      }
    }
    syBase = bandY + bandRows;
  }

  uint64_t totalWeight = static_cast<uint64_t>(cropW) * cropH;
  outRgba->assign(static_cast<size_t>(dstW) * dstH * 4u, 0u);
  for (size_t idx = 0; idx < static_cast<size_t>(dstW) * dstH; ++idx) {
    uint64_t a = accA[idx];
    if (a > 0) {
      (*outRgba)[idx * 4u + 0u] = RoundDivU64(accR[idx], a);
      (*outRgba)[idx * 4u + 1u] = RoundDivU64(accG[idx], a);
      (*outRgba)[idx * 4u + 2u] = RoundDivU64(accB[idx], a);
      (*outRgba)[idx * 4u + 3u] = RoundDivU64(a, totalWeight);
    }
  }
  *outW = dstW;
  *outH = dstH;
  return true;
}

// PS2 GS swizzle helpers ported from driver/sky2/skyrasdecode.c.
static uint8_t Ps2AlphaFromGs(uint32_t alpha) {
  uint32_t scaled = (alpha * 255u) / 128u;
  return static_cast<uint8_t>(scaled > 255u ? 255u : scaled);
}

static void Ps2Untwiddle8(uint8_t *pixels, int32_t width, int32_t height) {
  std::vector<uint8_t> rows(static_cast<size_t>(4 * width), 0u);
  uint8_t block[64];
  for (int32_t y = 0; y < height; y += 4) {
    for (int32_t x = 0; x < width; x += 16) {
      memcpy(block, pixels + y * width + x * 2, 32u);
      memcpy(block + 32, pixels + (y + 2) * width + x * 2, 32u);
      for (int32_t i = 0; i < 64; ++i) {
        int32_t base = (((i & 0x02) << 2) | ((i & 0x04) >> 2) |
                        ((i & 0x08) >> 2) | ((i & 0x10) >> 2) |
                        ((i & 0x20) >> 1));
        int32_t idx = (y & 4) ? (base ^ (((i & 1) << 5) | ((~i & 1) << 2)))
                              : (base ^ (((i & 1) << 5) | ((i & 1) << 2)));
        rows[static_cast<size_t>(idx >> 4) * width + x + (idx & 0xF)] =
            block[i];
      }
    }
    for (int32_t row = 0; row < 4; ++row) {
      memcpy(pixels + (y + row) * width, rows.data() + row * width,
             static_cast<size_t>(width));
    }
  }
}

static void Ps2Untwiddle4(uint8_t *pixels, int32_t width, int32_t height) {
  int32_t stride = width >> 1;
  std::vector<uint8_t> rows(static_cast<size_t>(4 * stride), 0u);
  uint8_t block[64];
  for (int32_t y = 0; y < height; y += 4) {
    memset(rows.data(), 0, rows.size());
    for (int32_t x = 0; x < width; x += 32) {
      memcpy(block, pixels + y * stride + x, 32u);
      memcpy(block + 32, pixels + (y + 2) * stride + x, 32u);
      for (int32_t i = 0; i < 128; ++i) {
        uint8_t byte = block[i >> 1];
        uint8_t nib = (i & 1) ? static_cast<uint8_t>(byte >> 4)
                              : static_cast<uint8_t>(byte & 0xF);
        int32_t base = (((i & 0x02) << 2) | ((i & 0x20) >> 1) |
                        ((i & 0x04) >> 2) | ((i & 0x08) >> 2) |
                        ((i & 0x10) >> 2) | ((i & 0x40) >> 1));
        int32_t idx = (y & 4) ? (base ^ (((i & 1) << 6) | ((~i & 1) << 2)))
                              : (base ^ (((i & 1) << 6) | ((i & 1) << 2)));
        uint8_t *dst = &rows[static_cast<size_t>(idx >> 5) * stride +
                             ((x + (idx & 0x1F)) >> 1)];
        if (idx & 1) {
          *dst = static_cast<uint8_t>(*dst | (nib << 4));
        } else {
          *dst = static_cast<uint8_t>(*dst | nib);
        }
      }
    }
    for (int32_t row = 0; row < 4; ++row) {
      memcpy(pixels + (y + row) * stride, rows.data() + row * stride,
             static_cast<size_t>(stride));
    }
  }
}

static void Ps2DecodeColor(uint8_t *rgba, const uint8_t *src, int32_t bytes) {
  if (bytes == 2) {
    uint16_t px = ReadU16LE(src);
    rgba[0] = static_cast<uint8_t>((px << 3) & 0xF8u);
    rgba[1] = static_cast<uint8_t>((px >> 2) & 0xF8u);
    rgba[2] = static_cast<uint8_t>((px >> 7) & 0xF8u);
    rgba[3] = (px & 0x8000u) ? 255u : 0u;
  } else {
    rgba[0] = src[0];
    rgba[1] = src[1];
    rgba[2] = src[2];
    rgba[3] = Ps2AlphaFromGs(src[3]);
  }
}

static bool DecodePs2TextureNative(const uint8_t *texData,
                                   size_t texLen,
                                   uint32_t maxOutW,
                                   uint32_t maxOutH,
                                   bool cropRef512,
                                   const uint32_t *refCrop4,
                                   uint16_t *outW,
                                   uint16_t *outH,
                                   std::vector<uint8_t> *outRgba) {
  RwChunk c;
  size_t pos = 0;
  // Platform struct, texture name string, mask string, and raster container.
  if (!ReadRwChunk(texData, texLen, pos, &c) || c.type != kRwIdStruct ||
      c.size < 8u || ReadU32LE(texData + c.payloadStart) != kPlatformPs2Tex) {
    return false;
  }
  pos = c.payloadEnd;
  if (!ReadRwChunk(texData, texLen, pos, &c) || c.type != kRwIdString) {
    return false;
  }
  pos = c.payloadEnd;
  if (!ReadRwChunk(texData, texLen, pos, &c) || c.type != kRwIdString) {
    return false;
  }
  pos = c.payloadEnd;
  if (!ReadRwChunk(texData, texLen, pos, &c) || c.type != kRwIdStruct) {
    return false;
  }
  size_t rPos = c.payloadStart;
  size_t rEnd = c.payloadEnd;

  RwChunk hdrChunk, pixChunk;
  if (!ReadRwChunk(texData, rEnd, rPos, &hdrChunk) ||
      hdrChunk.type != kRwIdStruct || hdrChunk.size < 56u) {
    return false;
  }
  if (!ReadRwChunk(texData, rEnd, hdrChunk.payloadEnd, &pixChunk) ||
      pixChunk.type != kRwIdStruct) {
    return false;
  }

  const uint8_t *h = texData + hdrChunk.payloadStart;
  int32_t width = ReadI32LE(h + 0);
  int32_t height = ReadI32LE(h + 4);
  int32_t depth = ReadI32LE(h + 8);
  uint16_t rasterFormat = ReadU16LE(h + 12);
  uint16_t version = ReadU16LE(h + 14);
  uint32_t lsb = ReadU32LE(h + 16);
  uint32_t sysMemSize = ReadU32LE(h + 48);

  if (version != 2u || width <= 0 || height <= 0 || width > 1024 ||
      height > 1024) {
    return false;
  }
  uint32_t fmt = static_cast<uint32_t>(rasterFormat) & 0xFF00u;
  uint32_t psm = (lsb >> 20) & 0x3Fu;
  int32_t numEntries = 0;
  int32_t palBytes = 0;
  if ((fmt & (kRasterPal4 | kRasterPal8)) == kRasterPal4) {
    if (depth != 4 || psm != 0x14u) return false;
    numEntries = 16;
  } else if ((fmt & (kRasterPal4 | kRasterPal8)) == kRasterPal8) {
    if (depth != 8 || psm != 0x13u) return false;
    numEntries = 256;
  } else if ((fmt & (kRasterPal4 | kRasterPal8)) == 0) {
    if (depth != 32 || psm != 0x00u || (fmt & kRasterPixelMask) != kRaster8888) {
      return false;
    }
  } else {
    return false;
  }
  if (numEntries > 0) {
    if ((fmt & kRasterPixelMask) == kRaster8888) {
      palBytes = 4;
    } else if ((fmt & kRasterPixelMask) == kRaster1555) {
      palBytes = 2;
    } else {
      return false;
    }
  }

  int32_t minW = (depth == 32) ? 2 : 8;
  int32_t minH = 1;
  bool twiddled = false;
  if (psm == 0x13u) {
    twiddled = true;
    minW = 16;
    minH = 4;
  } else if (psm == 0x14u && ((height * width * depth) >> 7) < 0x7FFF) {
    twiddled = true;
    minW = 32;
    minH = 4;
  }
  int32_t levelW = width < minW ? minW : width;
  int32_t levelH = height < minH ? minH : height;
  uint32_t levelSize =
      static_cast<uint32_t>((levelW * levelH * depth) >> 3);
  if (twiddled && ((levelW & (depth == 8 ? 15 : 31)) || (levelH & 3))) {
    return false;
  }
  const uint32_t kGifHdr = 0x50u;
  if (kGifHdr + levelSize > pixChunk.size) return false;

  const uint8_t *pData = texData + pixChunk.payloadStart;
  const uint8_t *palette = NULL;
  if (numEntries > 0) {
    uint64_t palOff = static_cast<uint64_t>(sysMemSize) + kGifHdr;
    if (palOff + static_cast<uint64_t>(numEntries) * palBytes > pixChunk.size) {
      return false;
    }
    palette = pData + palOff;
  }

  std::vector<uint8_t> pixels(pData + kGifHdr, pData + kGifHdr + levelSize);
  if (twiddled) {
    if (depth == 8) {
      Ps2Untwiddle8(pixels.data(), levelW, levelH);
    } else {
      Ps2Untwiddle4(pixels.data(), levelW, levelH);
    }
  }

  static const uint32_t kClutSwizzle[4] = {0u, 16u, 8u, 24u};
  std::vector<uint8_t> fullRgba(static_cast<size_t>(width) * height * 4u, 0u);
  for (int32_t y = 0; y < height; ++y) {
    for (int32_t x = 0; x < width; ++x) {
      uint8_t *dst = fullRgba.data() + (static_cast<size_t>(y) * width + x) * 4u;
      if (depth == 32) {
        Ps2DecodeColor(dst, pixels.data() + (y * levelW + x) * 4, 4);
      } else if (depth == 8) {
        uint32_t idx = pixels[static_cast<size_t>(y) * levelW + x];
        idx = (idx & 0xE7u) | kClutSwizzle[(idx >> 3) & 3u];
        Ps2DecodeColor(dst, palette + idx * palBytes, palBytes);
      } else {
        uint32_t idx = pixels[(static_cast<size_t>(y) * levelW + x) >> 1];
        idx = (x & 1) ? (idx >> 4) : (idx & 0xFu);
        Ps2DecodeColor(dst, palette + idx * palBytes, palBytes);
      }
    }
  }

  uint32_t cropX = 0, cropY = 0;
  uint32_t cropW = static_cast<uint32_t>(width);
  uint32_t cropH = static_cast<uint32_t>(height);
  if (cropRef512 && refCrop4) {
    cropX = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[0]) * width / 512.0f), 0.0f,
               static_cast<float>(width - 1)));
    cropY = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[1]) * height / 512.0f), 0.0f,
               static_cast<float>(height - 1)));
    cropW = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[2]) * width / 512.0f), 1.0f,
               static_cast<float>(width - static_cast<int32_t>(cropX))));
    cropH = static_cast<uint32_t>(
        ClampF(roundf(static_cast<float>(refCrop4[3]) * height / 512.0f), 1.0f,
               static_cast<float>(height - static_cast<int32_t>(cropY))));
  }
  uint16_t dstW =
      (maxOutW > 0) ? static_cast<uint16_t>(maxOutW) : static_cast<uint16_t>(width);
  uint16_t dstH =
      (maxOutH > 0) ? static_cast<uint16_t>(maxOutH) : static_cast<uint16_t>(height);
  if (!cropRef512 && maxOutW > 0 && maxOutH > 0) {
    dstW = FitPow2(cropW, static_cast<uint16_t>(maxOutW));
    dstH = FitPow2(cropH, static_cast<uint16_t>(maxOutH));
  }
  AreaScaleRgba(fullRgba.data(), static_cast<uint32_t>(width),
                static_cast<uint32_t>(height), cropX, cropY, cropW, cropH, dstW,
                dstH, outRgba);
  *outW = dstW;
  *outH = dstH;
  return true;
}

static bool ExtractTxdChunkName(const uint8_t *texData,
                                size_t availLen,
                                size_t fullChunkLen,
                                std::string *outLowerName,
                                bool *outIsPs2) {
  if (availLen < 20u || fullChunkLen < 20u) return false;
  uint32_t innerType = ReadU32LE(texData);
  uint32_t innerSize = ReadU32LE(texData + 4u);
  if (innerType != kRwIdStruct || innerSize < 8u ||
      innerSize > fullChunkLen - 12u) {
    return false;
  }
  uint32_t platform = ReadU32LE(texData + 12u);
  if (platform == kPlatformD3d8 || platform == kPlatformD3d9) {
    if (availLen < 52u || innerSize < 40u) return false;
    *outLowerName = ToLowerAscii(ReadFixedString(texData + 20u, 32u));
    *outIsPs2 = false;
    return true;
  }
  if (platform == kPlatformPs2Tex) {
    size_t strOff = 12u + static_cast<size_t>(innerSize);
    if (strOff > availLen || availLen - strOff < 12u ||
        strOff > fullChunkLen || fullChunkLen - strOff < 12u) {
      return false;
    }
    uint32_t strType = ReadU32LE(texData + strOff);
    uint32_t strSize = ReadU32LE(texData + strOff + 4u);
    if (strType != kRwIdString || strSize > fullChunkLen - (strOff + 12u)) {
      return false;
    }
    size_t readLen = strSize;
    if (readLen > availLen - (strOff + 12u)) {
      readLen = availLen - (strOff + 12u);
    }
    *outLowerName = ToLowerAscii(ReadFixedString(texData + strOff + 12u, readLen));
    *outIsPs2 = true;
    return true;
  }
  return false;
}

static bool DecodeTextureNativeChunk(const uint8_t *texData,
                                     size_t texLen,
                                     uint32_t maxOutW,
                                     uint32_t maxOutH,
                                     bool cropRef512,
                                     const uint32_t *refCrop4,
                                     uint16_t *outW,
                                     uint16_t *outH,
                                     std::vector<uint8_t> *outRgba,
                                     bool *outUsedPs2) {
  RwChunk c;
  if (!ReadRwChunk(texData, texLen, 0, &c) || c.type != kRwIdStruct ||
      c.size < 8u) {
    return false;
  }
  uint32_t platform = ReadU32LE(texData + c.payloadStart);
  if (platform == kPlatformD3d8 || platform == kPlatformD3d9) {
    if (outUsedPs2) *outUsedPs2 = false;
    return DecodeD3dTextureStruct(texData + c.payloadStart, c.size, maxOutW,
                                  maxOutH, cropRef512, refCrop4, outW, outH,
                                  outRgba);
  }
  if (platform == kPlatformPs2Tex) {
    if (outUsedPs2) *outUsedPs2 = true;
    return DecodePs2TextureNative(texData, texLen, maxOutW, maxOutH, cropRef512,
                                  refCrop4, outW, outH, outRgba);
  }
  return false;
}

struct TxdEntryRef {
  std::string lowerName;
  uint64_t payloadOffset;
  uint32_t payloadSize;
  bool isPs2;
};

// Streaming TXD archive reader that indexes texture offsets without loading full files.
class TxdReader {
 public:
  TxdReader() : fp_(NULL), memData_(NULL), memSize_(0) {}
  ~TxdReader() { Close(); }

  void Close() {
    if (fp_) {
      fclose(fp_);
      fp_ = NULL;
    }
    memData_ = NULL;
    memSize_ = 0;
    entries_.clear();
  }

  bool OpenFile(const std::string &path) {
    Close();
    fp_ = fopen(path.c_str(), "rb");
    if (!fp_) return false;
    uint8_t hdr[12];
    if (fread(hdr, 1, 12, fp_) != 12) {
      Close();
      return false;
    }
    if (ReadU32LE(hdr) != kRwIdTexDictionary) {
      Close();
      return false;
    }
    uint64_t dictEnd = 12ull + ReadU32LE(hdr + 4);
    if (fread(hdr, 1, 12, fp_) != 12 || ReadU32LE(hdr) != kRwIdStruct) {
      Close();
      return false;
    }
    uint64_t pos = 24ull + ReadU32LE(hdr + 4);
    while (pos + 12ull <= dictEnd) {
      if (!SeekAbs(fp_, pos) || fread(hdr, 1, 12, fp_) != 12) break;
      uint32_t ctype = ReadU32LE(hdr);
      uint32_t csize = ReadU32LE(hdr + 4);
      uint64_t pStart = pos + 12ull;
      uint64_t pEnd = pStart + csize;
      if (pEnd > dictEnd) break;
      if (ctype == kRwIdTextureNative && csize >= 20u) {
        uint8_t peek[128];
        size_t peekLen = csize < sizeof(peek) ? csize : sizeof(peek);
        if (fread(peek, 1, peekLen, fp_) == peekLen) {
          TxdEntryRef ref;
          ref.payloadOffset = pStart;
          ref.payloadSize = csize;
          ref.isPs2 = false;
          if (ExtractTxdChunkName(peek, peekLen, csize, &ref.lowerName,
                                  &ref.isPs2)) {
            entries_.push_back(ref);
          }
        }
      }
      pos = pEnd;
    }
    if (entries_.empty()) {
      Close();
      return false;
    }
    return true;
  }

  bool OpenMemory(const uint8_t *data, size_t size) {
    Close();
    if (!data || size == 0u) return false;
    memData_ = data;
    memSize_ = size;
    RwChunk root;
    if (!ReadRwChunk(data, size, 0, &root) || root.type != kRwIdTexDictionary) {
      Close();
      return false;
    }
    RwChunk hdr;
    if (!ReadRwChunk(data, root.payloadEnd, root.payloadStart, &hdr) ||
        hdr.type != kRwIdStruct) {
      Close();
      return false;
    }
    size_t pos = hdr.payloadEnd;
    while (pos < root.payloadEnd) {
      RwChunk child;
      if (!ReadRwChunk(data, root.payloadEnd, pos, &child)) break;
      pos = child.payloadEnd;
      if (child.type != kRwIdTextureNative) continue;
      TxdEntryRef ref;
      ref.payloadOffset = child.payloadStart;
      ref.payloadSize = child.size;
      ref.isPs2 = false;
      if (ExtractTxdChunkName(data + child.payloadStart, child.size,
                              child.size, &ref.lowerName, &ref.isPs2)) {
        entries_.push_back(ref);
      }
    }
    if (entries_.empty()) {
      Close();
      return false;
    }
    return true;
  }

  const TxdEntryRef *FindByName(const std::string &lowerName) const {
    for (size_t i = 0; i < entries_.size(); ++i) {
      if (entries_[i].lowerName == lowerName) return &entries_[i];
    }
    return NULL;
  }

  const TxdEntryRef *FirstEntry() const {
    return entries_.empty() ? NULL : &entries_[0];
  }

  bool DecodeEntry(const TxdEntryRef &ref,
                   uint32_t maxOutW,
                   uint32_t maxOutH,
                   bool cropRef512,
                   const uint32_t *refCrop4,
                   uint16_t *outW,
                   uint16_t *outH,
                   std::vector<uint8_t> *outRgba,
                   bool *outUsedPs2) const {
    if (ref.payloadSize == 0 || ref.payloadSize > kMaxTexChunkBytes) return false;
    if (memData_) {
      if (ref.payloadOffset > memSize_ ||
          ref.payloadSize > memSize_ - ref.payloadOffset) {
        return false;
      }
      return DecodeTextureNativeChunk(
          memData_ + ref.payloadOffset, ref.payloadSize, maxOutW, maxOutH,
          cropRef512, refCrop4, outW, outH, outRgba, outUsedPs2);
    }
    if (!fp_) return false;
    std::vector<uint8_t> chunk(ref.payloadSize);
    if (!SeekAbs(fp_, ref.payloadOffset)) return false;
    if (fread(chunk.data(), 1, ref.payloadSize, fp_) != ref.payloadSize) {
      return false;
    }
    return DecodeTextureNativeChunk(chunk.data(), chunk.size(), maxOutW,
                                    maxOutH, cropRef512, refCrop4, outW, outH,
                                    outRgba, outUsedPs2);
  }

 private:
  FILE *fp_;
  const uint8_t *memData_;
  size_t memSize_;
  std::vector<TxdEntryRef> entries_;
};

// ---------------------------------------------------------------------------
// RenderWare DFF Clump parser (PC standard + PS2 native skygeomread fallback).
// ---------------------------------------------------------------------------

struct DffFrame {
  Mat4 localMat;
  int32_t parentIndex;
  std::string name;
  int32_t hanimNodeId;
  DffFrame() : localMat(Mat4Identity()), parentIndex(-1), hanimNodeId(-1) {}
};

struct DffHAnimNode {
  int32_t nodeId;
  int32_t nodeIndex;
  int32_t flags;
};

struct DffMaterial {
  uint8_t r, g, b, a;
  std::string texName;
  std::string maskName;
  bool clampUv;
  uint32_t ps2PipeId;
  DffMaterial()
      : r(255), g(255), b(255), a(255), clampUv(false), ps2PipeId(0) {}
};

struct DffTri {
  uint16_t v0, v1, v2;
  uint16_t matIndex;
};

struct DffGeometry {
  std::vector<Vec3> positions;
  std::vector<Vec3> normals;
  std::vector<uint8_t> prelitRgba;
  std::vector<float> uvs;
  std::vector<DffTri> triangles;
  std::vector<DffMaterial> materials;
  bool hasSkin;
  uint32_t numBones;
  std::vector<Mat4> invBindMats;
  std::vector<uint32_t> skinBoneIndices;
  std::vector<float> skinBoneWeights;
  bool usedPs2Native;
  DffGeometry() : hasSkin(false), numBones(0), usedPs2Native(false) {}
};

struct DffAtomic {
  int32_t frameIndex;
  int32_t geomIndex;
  DffAtomic() : frameIndex(-1), geomIndex(-1) {}
};

struct DffClump {
  std::vector<DffFrame> frames;
  int32_t hanimRootFrame;
  std::vector<DffHAnimNode> hanimNodes;
  std::vector<DffGeometry> geometries;
  std::vector<DffAtomic> atomics;
  bool oversizedMod;
  bool usedPs2Native;
  DffClump() : hanimRootFrame(-1), oversizedMod(false), usedPs2Native(false) {}
};

// PS2 VIF/DMA native geometry decoder ported from driver/sky2/skygeomread.c.
struct SkyUnpack {
  uint32_t slot;
  uint32_t components;
  uint32_t bits;
  bool isUnsigned;
  uint32_t count;
  const uint8_t *data;
  size_t dataBytes;
};

struct SkyBatch {
  SkyUnpack unpacks[8];
  uint32_t numUnpacks;
  uint32_t numVertices;
};

struct SkyLayout {
  float posScale;
  int32_t colorSlot;
  int32_t normalSlot;
  int32_t weightSlot;
  bool dayNight;
};

static uint32_t SkyUnpackSizeBytes(uint32_t cmd, uint32_t count) {
  uint32_t comps = ((cmd >> 2) & 3u) + 1u;
  if ((cmd & 3u) == 3u) return ((count * 16u + 31u) / 32u) * 4u;
  uint32_t bits = 32u >> (cmd & 3u);
  return ((bits * comps * count + 31u) / 32u) * 4u;
}

static void SkyFlushBatch(std::vector<SkyBatch> *batches, SkyBatch *cur) {
  if (cur->numUnpacks == 0) return;
  batches->push_back(*cur);
  cur->numUnpacks = 0;
  cur->numVertices = 0;
}

static void SkyAddUnpack(SkyBatch *cur,
                         uint32_t code,
                         const uint8_t *data,
                         size_t availBytes) {
  if (cur->numUnpacks >= 8u) return;
  uint32_t cmd = (code >> 24) & 0x7Fu;
  SkyUnpack &u = cur->unpacks[cur->numUnpacks++];
  u.slot = code & 0x3FFu;
  u.components = ((cmd >> 2) & 3u) + 1u;
  u.bits = ((cmd & 3u) == 3u) ? 5u : (32u >> (cmd & 3u));
  u.isUnsigned = ((code >> 14) & 1u) != 0;
  u.count = (code >> 16) & 0xFFu;
  if (u.count == 0) u.count = 256u;
  u.data = data;
  u.dataBytes = availBytes;
}

static void SkyParseVif(std::vector<SkyBatch> *batches,
                        SkyBatch *cur,
                        const uint8_t *code,
                        const uint8_t *end) {
  while (code + 4 <= end) {
    uint32_t word = ReadU32LE(code);
    code += 4;
    uint32_t cmd = (word >> 24) & 0x7Fu;
    uint32_t imm = word & 0xFFFFu;
    uint32_t num = (word >> 16) & 0xFFu;
    if ((cmd & 0x60u) == 0x60u) {
      uint32_t sz = SkyUnpackSizeBytes(cmd, num ? num : 256u);
      if (static_cast<size_t>(end - code) < sz) return;
      SkyAddUnpack(cur, word, code, sz);
      code += sz;
      continue;
    }
    switch (cmd) {
      case 0x04u:
        cur->numVertices = imm & 0x3FFu;
        break;
      case 0x14u:
      case 0x15u:
      case 0x17u:
        SkyFlushBatch(batches, cur);
        break;
      case 0x20u:
        if (end - code < 4) return;
        code += 4;
        break;
      case 0x30u:
      case 0x31u:
        if (end - code < 16) return;
        code += 16;
        break;
      case 0x4Au: {
        size_t skip = static_cast<size_t>(num ? num : 256u) * 8u;
        if (static_cast<size_t>(end - code) < skip) return;
        code += skip;
        break;
      }
      case 0x50u:
      case 0x51u: {
        size_t skip = static_cast<size_t>(imm ? imm : 65536u) * 16u;
        if (static_cast<size_t>(end - code) < skip) return;
        code += skip;
        break;
      }
      default:
        break;
    }
  }
}

static float FiniteFloat(float v) {
  return std::isfinite(v) ? v : 0.0f;
}

static int32_t FloatToInt32Clamped(float v, float scale) {
  if (!std::isfinite(v)) return 0;
  double scaled = floor(static_cast<double>(v) * static_cast<double>(scale) + 0.5);
  if (!std::isfinite(scaled) || scaled <= -2147483648.0) return INT32_MIN;
  if (scaled >= 2147483647.0) return INT32_MAX;
  return static_cast<int32_t>(scaled);
}

static uint32_t FloatToUint32Clamped(float v, float scale) {
  if (!std::isfinite(v)) return 0u;
  double scaled = floor(static_cast<double>(v) * static_cast<double>(scale) + 0.5);
  if (!std::isfinite(scaled) || scaled <= 0.0) return 0u;
  if (scaled >= 4294967295.0) return UINT32_MAX;
  return static_cast<uint32_t>(scaled);
}

static bool SkyParseDma(std::vector<SkyBatch> *batches,
                        const uint8_t *data,
                        size_t size) {
  SkyBatch cur;
  memset(&cur, 0, sizeof(cur));
  size_t off = 0;
  while (off + 16u <= size) {
    uint32_t t0 = ReadU32LE(data + off);
    uint32_t t1 = ReadU32LE(data + off + 4u);
    uint32_t t3 = ReadU32LE(data + off + 12u);
    uint32_t qwc = t0 & 0xFFFFu;
    uint32_t id = (t0 >> 28) & 7u;
    switch (id) {
      case 1u: {
        size_t nextOff = off + 16u + static_cast<size_t>(qwc) * 16u;
        if (nextOff > size) return false;
        SkyParseVif(batches, &cur, data + off + 8u, data + nextOff);
        off = nextOff;
        break;
      }
      case 3u:
      case 4u: {
        uint64_t addr = static_cast<uint64_t>(t1) * 16ull;
        uint64_t span = static_cast<uint64_t>(qwc) * 16ull;
        if (addr > size || span > size - addr) return false;
        size_t addrOff = static_cast<size_t>(addr);
        size_t spanLen = static_cast<size_t>(span);
        uint32_t cmd = (t3 >> 24) & 0x7Fu;
        if ((cmd & 0x60u) == 0x60u) {
          SkyAddUnpack(&cur, t3, data + addrOff, spanLen);
        } else {
          SkyParseVif(batches, &cur, data + addrOff, data + addrOff + spanLen);
        }
        off += 16u;
        break;
      }
      case 6u:
      case 7u: {
        size_t tail = (off + 16u + static_cast<size_t>(qwc) * 16u <= size)
                          ? static_cast<size_t>(qwc) * 16u
                          : 0u;
        SkyParseVif(batches, &cur, data + off + 8u, data + off + 16u + tail);
        SkyFlushBatch(batches, &cur);
        return true;
      }
      case 0u:
        SkyParseVif(batches, &cur, data + off + 8u, data + off + 16u);
        SkyFlushBatch(batches, &cur);
        return true;
      default:
        return false;
    }
  }
  SkyFlushBatch(batches, &cur);
  return true;
}

static int32_t SkyReadComp(const SkyUnpack &u, uint32_t vert, uint32_t comp) {
  size_t idx = static_cast<size_t>(vert) * u.components + comp;
  if (u.bits == 32u) {
    if ((idx + 1u) * 4u > u.dataBytes) return 0;
    return ReadI32LE(u.data + idx * 4u);
  }
  if (u.bits == 16u) {
    if ((idx + 1u) * 2u > u.dataBytes) return 0;
    uint16_t v = ReadU16LE(u.data + idx * 2u);
    return u.isUnsigned ? static_cast<int32_t>(v)
                        : static_cast<int32_t>(static_cast<int16_t>(v));
  }
  if (u.bits == 8u) {
    if (idx >= u.dataBytes) return 0;
    return u.isUnsigned ? static_cast<int32_t>(u.data[idx])
                        : static_cast<int32_t>(static_cast<int8_t>(u.data[idx]));
  }
  return 0;
}

static float SkyReadFloat(const SkyUnpack &u, uint32_t vert, uint32_t comp) {
  int32_t bits = SkyReadComp(u, vert, comp);
  float val = 0.0f;
  memcpy(&val, &bits, sizeof(val));
  return val;
}

static const SkyUnpack *SkyFindSlot(const SkyBatch &b, uint32_t slot) {
  for (uint32_t i = 0; i < b.numUnpacks; ++i) {
    if (b.unpacks[i].slot == slot) return &b.unpacks[i];
  }
  return NULL;
}

static SkyLayout SkyLayoutForPipe(uint32_t pipe) {
  SkyLayout l;
  l.posScale = 1.0f / 128.0f;
  l.colorSlot = -1;
  l.normalSlot = -1;
  l.weightSlot = -1;
  l.dayNight = false;
  switch (pipe) {
    case kSkyPipeBuilding:
    case kSkyPipeBuildingUva:
      l.colorSlot = 2;
      break;
    case kSkyPipeBuildingDn:
    case kSkyPipeBuildingDnUva:
      l.colorSlot = 2;
      l.dayNight = true;
      break;
    case kSkyPipeBuildingEnv:
      l.colorSlot = 2;
      l.normalSlot = 3;
      break;
    case kSkyPipeBuildingDnEnv:
      l.colorSlot = 2;
      l.normalSlot = 3;
      l.dayNight = true;
      break;
    case kSkyPipeVehicle:
    case kSkyPipeVehicleEnv:
    case kSkyPipeVehicleSpec:
      l.posScale = 1.0f / 1024.0f;
      l.normalSlot = 3;
      break;
    case kSkyPipeCarFxSkinned:
      l.posScale = 1.0f / 1024.0f;
      l.normalSlot = 2;
      l.weightSlot = 3;
      break;
    default:
      l.posScale = 1.0f;
      l.colorSlot = 2;
      l.normalSlot = 3;
      l.weightSlot = 4;
      break;
  }
  return l;
}

static bool DecodePs2NativeGeometry(const uint8_t *chunkData,
                                    size_t chunkLen,
                                    const std::vector<uint16_t> &binMeshMats,
                                    bool prelitFlag,
                                    DffGeometry *geom,
                                    bool *outOversized) {
  // PS2 native data inner struct size can exceed the outer plugin chunk size.
  if (chunkLen < 16u || ReadU32LE(chunkData) != kRwIdStruct) {
    return false;
  }
  const uint8_t *p = chunkData + 12u;
  size_t rem = chunkLen - 12u;
  if (ReadU32LE(p) != kPlatformSky2Geom) return false;
  p += 4u;
  rem -= 4u;

  bool anyNormals = false;
  bool anyColors = false;
  bool anyWeights = false;

  for (size_t m = 0; m < binMeshMats.size(); ++m) {
    if (rem < 8u) return false;
    uint32_t dmaSize = ReadU32LE(p);
    p += 8u;
    rem -= 8u;
    if (dmaSize > rem) return false;
    uint16_t matIdx = binMeshMats[m];
    uint32_t pipeId =
        (matIdx < geom->materials.size()) ? geom->materials[matIdx].ps2PipeId
                                          : 0u;
    SkyLayout layout = SkyLayoutForPipe(pipeId);
    std::vector<SkyBatch> batches;
    if (SkyParseDma(&batches, p, dmaSize)) {
      for (size_t bi = 0; bi < batches.size(); ++bi) {
        const SkyBatch &batch = batches[bi];
        const SkyUnpack *posU = SkyFindSlot(batch, 0u);
        if (!posU || posU->components < 3u ||
            (posU->bits != 16u && posU->bits != 32u)) {
          continue;
        }
        const SkyUnpack *uvU = SkyFindSlot(batch, 1u);
        const SkyUnpack *colU =
            layout.colorSlot >= 0
                ? SkyFindSlot(batch, static_cast<uint32_t>(layout.colorSlot))
                : NULL;
        const SkyUnpack *nrmU =
            layout.normalSlot >= 0
                ? SkyFindSlot(batch, static_cast<uint32_t>(layout.normalSlot))
                : NULL;
        const SkyUnpack *wgtU =
            layout.weightSlot >= 0
                ? SkyFindSlot(batch, static_cast<uint32_t>(layout.weightSlot))
                : NULL;

        uint32_t cnt = posU->count;
        if (batch.numVertices > 0 && batch.numVertices < cnt) {
          cnt = batch.numVertices;
        }
        size_t first = geom->positions.size();
        if (first + cnt > PORT_BANNER_MAX_MODEL_VERTICES) {
          if (outOversized) *outOversized = true;
          return false;
        }
        geom->positions.resize(first + cnt);
        geom->normals.resize(first + cnt, Vec3Make(0.0f, 0.0f, 1.0f));
        geom->uvs.resize((first + cnt) * 2u, 0.0f);
        geom->prelitRgba.resize((first + cnt) * 4u, 255u);
        geom->skinBoneIndices.resize(first + cnt, 0u);
        geom->skinBoneWeights.resize((first + cnt) * 4u, 0.0f);

        for (uint32_t k = 0; k < cnt; ++k) {
          size_t vi = first + k;
          if (posU->bits == 32u) {
            geom->positions[vi] =
                Vec3Make(FiniteFloat(SkyReadFloat(*posU, k, 0)),
                         FiniteFloat(SkyReadFloat(*posU, k, 1)),
                         FiniteFloat(SkyReadFloat(*posU, k, 2)));
          } else {
            geom->positions[vi] = Vec3Make(
                static_cast<float>(SkyReadComp(*posU, k, 0)) * layout.posScale,
                static_cast<float>(SkyReadComp(*posU, k, 1)) * layout.posScale,
                static_cast<float>(SkyReadComp(*posU, k, 2)) * layout.posScale);
          }
          if (uvU && k < uvU->count) {
            if (uvU->bits == 32u) {
              geom->uvs[vi * 2u + 0u] = FiniteFloat(SkyReadFloat(*uvU, k, 0));
              geom->uvs[vi * 2u + 1u] = FiniteFloat(SkyReadFloat(*uvU, k, 1));
            } else if (uvU->bits == 16u) {
              geom->uvs[vi * 2u + 0u] =
                  static_cast<float>(SkyReadComp(*uvU, k, 0)) / 4096.0f;
              geom->uvs[vi * 2u + 1u] =
                  static_cast<float>(SkyReadComp(*uvU, k, 1)) / 4096.0f;
            }
          }
          if (colU && prelitFlag && colU->components == 4u && k < colU->count) {
            for (uint32_t c = 0; c < 4u; ++c) {
              geom->prelitRgba[vi * 4u + c] =
                  static_cast<uint8_t>(SkyReadComp(*colU, k, c) & 0xFF);
            }
            anyColors = true;
          }
          if (nrmU && nrmU->bits == 8u && nrmU->components >= 3u &&
              k < nrmU->count) {
            Vec3 n = Vec3Make(
                static_cast<float>(SkyReadComp(*nrmU, k, 0)) / 127.0f,
                static_cast<float>(SkyReadComp(*nrmU, k, 1)) / 127.0f,
                static_cast<float>(SkyReadComp(*nrmU, k, 2)) / 127.0f);
            geom->normals[vi] = Vec3Normalize(n);
            anyNormals = true;
          }
          if (wgtU && wgtU->bits == 32u && wgtU->components == 4u &&
              k < wgtU->count) {
            uint32_t packed = 0;
            for (uint32_t j = 0; j < 4u; ++j) {
              uint32_t bits = static_cast<uint32_t>(SkyReadComp(*wgtU, k, j));
              uint32_t idxField = bits & 0x3FFu;
              float wVal = 0.0f;
              uint32_t bone = 0;
              if (idxField != 0) {
                uint32_t cleared = bits & ~0x3FFu;
                memcpy(&wVal, &cleared, sizeof(wVal));
                wVal = FiniteFloat(wVal);
                int32_t bi32 = static_cast<int32_t>(idxField >> 2) - 1;
                bone = bi32 > 0 ? static_cast<uint32_t>(bi32) : 0u;
              }
              geom->skinBoneWeights[vi * 4u + j] = wVal;
              packed |= (bone & 0xFFu) << (j * 8u);
            }
            geom->skinBoneIndices[vi] = packed;
            anyWeights = true;
          }
        }

        for (uint32_t k = 2u; k < cnt; ++k) {
          uint32_t a = static_cast<uint32_t>(first + k - 2u);
          uint32_t b = static_cast<uint32_t>(first + k - 1u);
          uint32_t c = static_cast<uint32_t>(first + k);
          if (posU->bits == 16u && posU->components == 4u &&
              (static_cast<uint32_t>(SkyReadComp(*posU, k, 3)) & 0x8000u)) {
            continue;
          }
          const Vec3 &pa = geom->positions[a];
          const Vec3 &pb = geom->positions[b];
          const Vec3 &pc = geom->positions[c];
          if ((pa.x == pb.x && pa.y == pb.y && pa.z == pb.z) ||
              (pb.x == pc.x && pb.y == pc.y && pb.z == pc.z) ||
              (pa.x == pc.x && pa.y == pc.y && pa.z == pc.z)) {
            continue;
          }
          if (geom->triangles.size() >= PORT_BANNER_MAX_MODEL_TRIANGLES) {
            if (outOversized) *outOversized = true;
            return false;
          }
          if (k & 1u) std::swap(a, b);
          DffTri tri;
          tri.v0 = static_cast<uint16_t>(a);
          tri.v1 = static_cast<uint16_t>(b);
          tri.v2 = static_cast<uint16_t>(c);
          tri.matIndex = matIdx;
          geom->triangles.push_back(tri);
        }
      }
    }
    p += dmaSize;
    rem -= dmaSize;
  }

  if (!anyNormals) geom->normals.clear();
  if (!anyColors) geom->prelitRgba.clear();
  if (!anyWeights) {
    geom->skinBoneIndices.clear();
    geom->skinBoneWeights.clear();
  }

  // Collapse duplicate vertices created across PS2 VU1 strip batch boundaries.
  if (geom->positions.size() >= 4u && !geom->triangles.empty()) {
    struct Ps2VertKey {
      int32_t px, py, pz, pu, pv;
      uint32_t rgba;
      uint32_t boneIdx;
      uint32_t w0, w1, w2, w3;
      bool operator<(const Ps2VertKey &o) const {
        if (px != o.px) return px < o.px;
        if (py != o.py) return py < o.py;
        if (pz != o.pz) return pz < o.pz;
        if (pu != o.pu) return pu < o.pu;
        if (pv != o.pv) return pv < o.pv;
        if (rgba != o.rgba) return rgba < o.rgba;
        if (boneIdx != o.boneIdx) return boneIdx < o.boneIdx;
        if (w0 != o.w0) return w0 < o.w0;
        if (w1 != o.w1) return w1 < o.w1;
        if (w2 != o.w2) return w2 < o.w2;
        return w3 < o.w3;
      }
    };
    const size_t nVerts = geom->positions.size();
    const bool hasUv = (geom->uvs.size() == nVerts * 2u);
    const bool hasNrm = (geom->normals.size() == nVerts);
    const bool hasCol = (geom->prelitRgba.size() == nVerts * 4u);
    const bool hasSkin = (geom->skinBoneIndices.size() == nVerts &&
                          geom->skinBoneWeights.size() == nVerts * 4u);
    std::map<Ps2VertKey, uint16_t> lut;
    std::vector<uint16_t> remap(nVerts, 0u);
    std::vector<Vec3> newPos;
    std::vector<Vec3> newNrm;
    std::vector<float> newUv;
    std::vector<uint8_t> newCol;
    std::vector<uint32_t> newBoneIdx;
    std::vector<float> newBoneWgt;
    newPos.reserve(nVerts);
    if (hasNrm) newNrm.reserve(nVerts);
    if (hasUv) newUv.reserve(nVerts * 2u);
    if (hasCol) newCol.reserve(nVerts * 4u);
    if (hasSkin) {
      newBoneIdx.reserve(nVerts);
      newBoneWgt.reserve(nVerts * 4u);
    }
    for (size_t vi = 0; vi < nVerts; ++vi) {
      Ps2VertKey k;
      k.px = FloatToInt32Clamped(geom->positions[vi].x, 1024.0f);
      k.py = FloatToInt32Clamped(geom->positions[vi].y, 1024.0f);
      k.pz = FloatToInt32Clamped(geom->positions[vi].z, 1024.0f);
      k.pu = hasUv ? FloatToInt32Clamped(geom->uvs[vi * 2u + 0u], 2048.0f) : 0;
      k.pv = hasUv ? FloatToInt32Clamped(geom->uvs[vi * 2u + 1u], 2048.0f) : 0;
      k.rgba = hasCol
                   ? (static_cast<uint32_t>(geom->prelitRgba[vi * 4u + 0u]) |
                      (static_cast<uint32_t>(geom->prelitRgba[vi * 4u + 1u]) << 8) |
                      (static_cast<uint32_t>(geom->prelitRgba[vi * 4u + 2u]) << 16) |
                      (static_cast<uint32_t>(geom->prelitRgba[vi * 4u + 3u]) << 24))
                   : 0xFFFFFFFFu;
      k.boneIdx = hasSkin ? geom->skinBoneIndices[vi] : 0u;
      k.w0 = hasSkin ? FloatToUint32Clamped(geom->skinBoneWeights[vi * 4u + 0u], 256.0f) : 0u;
      k.w1 = hasSkin ? FloatToUint32Clamped(geom->skinBoneWeights[vi * 4u + 1u], 256.0f) : 0u;
      k.w2 = hasSkin ? FloatToUint32Clamped(geom->skinBoneWeights[vi * 4u + 2u], 256.0f) : 0u;
      k.w3 = hasSkin ? FloatToUint32Clamped(geom->skinBoneWeights[vi * 4u + 3u], 256.0f) : 0u;
      std::map<Ps2VertKey, uint16_t>::const_iterator it = lut.find(k);
      if (it != lut.end()) {
        remap[vi] = it->second;
      } else {
        uint16_t ni = static_cast<uint16_t>(newPos.size());
        lut[k] = ni;
        remap[vi] = ni;
        newPos.push_back(geom->positions[vi]);
        if (hasNrm) newNrm.push_back(geom->normals[vi]);
        if (hasUv) {
          newUv.push_back(geom->uvs[vi * 2u + 0u]);
          newUv.push_back(geom->uvs[vi * 2u + 1u]);
        }
        if (hasCol) {
          newCol.push_back(geom->prelitRgba[vi * 4u + 0u]);
          newCol.push_back(geom->prelitRgba[vi * 4u + 1u]);
          newCol.push_back(geom->prelitRgba[vi * 4u + 2u]);
          newCol.push_back(geom->prelitRgba[vi * 4u + 3u]);
        }
        if (hasSkin) {
          newBoneIdx.push_back(geom->skinBoneIndices[vi]);
          newBoneWgt.push_back(geom->skinBoneWeights[vi * 4u + 0u]);
          newBoneWgt.push_back(geom->skinBoneWeights[vi * 4u + 1u]);
          newBoneWgt.push_back(geom->skinBoneWeights[vi * 4u + 2u]);
          newBoneWgt.push_back(geom->skinBoneWeights[vi * 4u + 3u]);
        }
      }
    }
    if (newPos.size() < nVerts) {
      std::vector<DffTri> newTris;
      newTris.reserve(geom->triangles.size());
      for (size_t ti = 0; ti < geom->triangles.size(); ++ti) {
        DffTri t = geom->triangles[ti];
        t.v0 = remap[t.v0];
        t.v1 = remap[t.v1];
        t.v2 = remap[t.v2];
        if (t.v0 == t.v1 || t.v1 == t.v2 || t.v0 == t.v2) continue;
        newTris.push_back(t);
      }
      geom->positions.swap(newPos);
      if (hasNrm) geom->normals.swap(newNrm);
      if (hasUv) geom->uvs.swap(newUv);
      if (hasCol) geom->prelitRgba.swap(newCol);
      if (hasSkin) {
        geom->skinBoneIndices.swap(newBoneIdx);
        geom->skinBoneWeights.swap(newBoneWgt);
      }
      geom->triangles.swap(newTris);
    }
  }

  geom->usedPs2Native = true;
  return !geom->positions.empty();
}

static bool ParseMaterial(const uint8_t *data,
                          size_t start,
                          size_t end,
                          DffMaterial *mat) {
  RwChunk sc;
  if (!ReadRwChunk(data, end, start, &sc) || sc.type != kRwIdStruct ||
      sc.size < 16u) {
    return false;
  }
  const uint8_t *s = data + sc.payloadStart;
  mat->r = s[4];
  mat->g = s[5];
  mat->b = s[6];
  mat->a = s[7];
  uint32_t isTextured = ReadU32LE(s + 12u);

  size_t pos = sc.payloadEnd;
  if (isTextured) {
    RwChunk tc;
    if (ReadRwChunk(data, end, pos, &tc) && tc.type == kRwIdTexture) {
      size_t tp = tc.payloadStart;
      RwChunk tsc;
      if (ReadRwChunk(data, tc.payloadEnd, tp, &tsc) &&
          tsc.type == kRwIdStruct && tsc.size >= 4u) {
        uint32_t filtAddr = ReadU32LE(data + tsc.payloadStart);
        uint32_t addrU = (filtAddr >> 8) & 0xFu;
        uint32_t addrV = (filtAddr >> 12) & 0xFu;
        if (addrV == 0) addrV = addrU;
        mat->clampUv = (addrU == 3u || addrV == 3u);
        tp = tsc.payloadEnd;
      }
      RwChunk nameC;
      if (ReadRwChunk(data, tc.payloadEnd, tp, &nameC) &&
          nameC.type == kRwIdString) {
        mat->texName =
            ReadFixedString(data + nameC.payloadStart, nameC.size);
        tp = nameC.payloadEnd;
      }
      RwChunk maskC;
      if (ReadRwChunk(data, tc.payloadEnd, tp, &maskC) &&
          maskC.type == kRwIdString) {
        mat->maskName =
            ReadFixedString(data + maskC.payloadStart, maskC.size);
      }
      pos = tc.payloadEnd;
    }
  }

  RwChunk ext;
  if (ReadRwChunk(data, end, pos, &ext) && ext.type == kRwIdExtension) {
    size_t ep = ext.payloadStart;
    while (ep < ext.payloadEnd) {
      RwChunk sub;
      if (!ReadRwChunk(data, ext.payloadEnd, ep, &sub)) break;
      if (sub.type == kRwIdRightToRender && sub.size >= 8u) {
        uint32_t pluginId = ReadU32LE(data + sub.payloadStart);
        uint32_t extra = ReadU32LE(data + sub.payloadStart + 4u);
        if (pluginId == kRwIdPdsPlugin) mat->ps2PipeId = extra;
      }
      ep = sub.payloadEnd;
    }
  }
  return true;
}

static bool ParseGeometry(const uint8_t *data,
                          size_t start,
                          size_t end,
                          DffGeometry *geom,
                          bool *outOversized) {
  RwChunk sc;
  if (!ReadRwChunk(data, end, start, &sc) || sc.type != kRwIdStruct ||
      sc.size < 16u) {
    return false;
  }
  const uint8_t *s = data + sc.payloadStart;
  size_t sRem = sc.size;
  uint32_t format = ReadU32LE(s + 0);
  uint32_t numTris = ReadU32LE(s + 4);
  uint32_t numVerts = ReadU32LE(s + 8);
  uint32_t numMorphs = ReadU32LE(s + 12);
  s += 16u;
  sRem -= 16u;

  // RenderWare versions prior to 3.4.0.1 embed 12 bytes of surface properties.
  if (sc.version < 0x34001u && sc.version < 0x10000000u) {
    if (sRem < 12u) return false;
    s += 12u;
    sRem -= 12u;
  } else if (sc.version >= 0x10000000u) {
    uint32_t libVer = ((sc.version >> 14) & 0x3FF00u) + 0x30000u;
    libVer |= (sc.version >> 16) & 0x3Fu;
    if (libVer < 0x34001u) {
      if (sRem < 12u) return false;
      s += 12u;
      sRem -= 12u;
    }
  }

  if (numVerts > PORT_BANNER_MAX_MODEL_VERTICES ||
      numTris > PORT_BANNER_MAX_MODEL_TRIANGLES || numMorphs == 0 ||
      numMorphs > 16u) {
    if (outOversized) *outOversized = true;
    return false;
  }

  bool isNative = (format & kRwGeomNative) != 0;
  uint32_t numTexSets = (format >> 16) & 0xFFu;
  if (numTexSets == 0) {
    if (format & kRwGeomTextured2) {
      numTexSets = 2u;
    } else if (format & kRwGeomTextured) {
      numTexSets = 1u;
    }
  }

  if (!isNative && numVerts > 0) {
    if (format & kRwGeomPrelit) {
      size_t bytes = static_cast<size_t>(numVerts) * 4u;
      if (sRem < bytes) return false;
      geom->prelitRgba.assign(s, s + bytes);
      s += bytes;
      sRem -= bytes;
    }
    if (numTexSets > 0) {
      size_t setBytes = static_cast<size_t>(numVerts) * 8u;
      if (sRem < setBytes * numTexSets) return false;
      geom->uvs.resize(static_cast<size_t>(numVerts) * 2u);
      for (uint32_t v = 0; v < numVerts; ++v) {
        geom->uvs[v * 2u + 0u] = FiniteFloat(ReadF32LE(s + v * 8u + 0u));
        geom->uvs[v * 2u + 1u] = FiniteFloat(ReadF32LE(s + v * 8u + 4u));
      }
      s += setBytes * numTexSets;
      sRem -= setBytes * numTexSets;
    }
    if (numTris > 0) {
      size_t triBytes = static_cast<size_t>(numTris) * 8u;
      if (sRem < triBytes) return false;
      geom->triangles.resize(numTris);
      for (uint32_t t = 0; t < numTris; ++t) {
        uint32_t v01 = ReadU32LE(s + t * 8u + 0u);
        uint32_t v2m = ReadU32LE(s + t * 8u + 4u);
        geom->triangles[t].v0 = static_cast<uint16_t>(v01 >> 16);
        geom->triangles[t].v1 = static_cast<uint16_t>(v01 & 0xFFFFu);
        geom->triangles[t].v2 = static_cast<uint16_t>(v2m >> 16);
        geom->triangles[t].matIndex = static_cast<uint16_t>(v2m & 0xFFFFu);
      }
      s += triBytes;
      sRem -= triBytes;
    }
  }

  for (uint32_t mi = 0; mi < numMorphs; ++mi) {
    if (sRem < 24u) return false;
    uint32_t hasVerts = ReadU32LE(s + 16u);
    uint32_t hasNorms = ReadU32LE(s + 20u);
    s += 24u;
    sRem -= 24u;
    if (!isNative) {
      size_t vecBytes = static_cast<size_t>(numVerts) * 12u;
      if (hasVerts) {
        if (sRem < vecBytes) return false;
        if (mi == 0) {
          geom->positions.resize(numVerts);
          for (uint32_t v = 0; v < numVerts; ++v) {
            geom->positions[v] = Vec3Make(FiniteFloat(ReadF32LE(s + v * 12u + 0u)),
                                          FiniteFloat(ReadF32LE(s + v * 12u + 4u)),
                                          FiniteFloat(ReadF32LE(s + v * 12u + 8u)));
          }
        }
        s += vecBytes;
        sRem -= vecBytes;
      }
      if (hasNorms) {
        if (sRem < vecBytes) return false;
        if (mi == 0) {
          geom->normals.resize(numVerts);
          for (uint32_t v = 0; v < numVerts; ++v) {
            geom->normals[v] = Vec3Make(FiniteFloat(ReadF32LE(s + v * 12u + 0u)),
                                        FiniteFloat(ReadF32LE(s + v * 12u + 4u)),
                                        FiniteFloat(ReadF32LE(s + v * 12u + 8u)));
          }
        }
        s += vecBytes;
        sRem -= vecBytes;
      }
    }
  }

  // MaterialList chunk follows the geometry struct.
  size_t pos = sc.payloadEnd;
  RwChunk mlChunk;
  if (!ReadRwChunk(data, end, pos, &mlChunk) || mlChunk.type != kRwIdMatList) {
    return false;
  }
  pos = mlChunk.payloadEnd;
  RwChunk mlStruct;
  if (!ReadRwChunk(data, mlChunk.payloadEnd, mlChunk.payloadStart, &mlStruct) ||
      mlStruct.type != kRwIdStruct || mlStruct.size < 4u) {
    return false;
  }
  int32_t numMats = ReadI32LE(data + mlStruct.payloadStart);
  if (numMats < 0 || numMats > 128 ||
      mlStruct.size < static_cast<uint32_t>(4 + numMats * 4)) {
    return false;
  }
  geom->materials.resize(static_cast<size_t>(numMats));
  size_t mp = mlStruct.payloadEnd;
  for (int32_t i = 0; i < numMats; ++i) {
    int32_t refIdx = ReadI32LE(data + mlStruct.payloadStart + 4u + i * 4u);
    if (refIdx < 0) {
      RwChunk mc;
      if (!ReadRwChunk(data, mlChunk.payloadEnd, mp, &mc) ||
          mc.type != kRwIdMaterial) {
        return false;
      }
      if (!ParseMaterial(data, mc.payloadStart, mc.payloadEnd,
                         &geom->materials[i])) {
        return false;
      }
      mp = mc.payloadEnd;
    } else if (refIdx < i) {
      geom->materials[i] = geom->materials[refIdx];
    }
  }

  // Geometry extension holds BinMeshPLG, optional PS2 NativeData, and RpSkin.
  RwChunk ext;
  std::vector<uint16_t> binMeshMats;
  std::vector<DffTri> binMeshTris;
  bool hasBinMeshTris = false;

  if (ReadRwChunk(data, end, pos, &ext) && ext.type == kRwIdExtension) {
    size_t ep = ext.payloadStart;
    while (ep < ext.payloadEnd) {
      RwChunk sub;
      if (!ReadRwChunk(data, ext.payloadEnd, ep, &sub)) break;
      const uint8_t *sp = data + sub.payloadStart;
      size_t slen = sub.size;
      if (sub.type == kRwIdBinMeshPlugin && slen >= 12u) {
        uint32_t bmFlags = ReadU32LE(sp + 0);
        uint32_t numMeshes = ReadU32LE(sp + 4);
        size_t boff = 12u;
        bool isStrip = (bmFlags & 1u) != 0;
        for (uint32_t m = 0; m < numMeshes && boff + 8u <= slen; ++m) {
          uint32_t nIdx = ReadU32LE(sp + boff);
          uint32_t mIdx = ReadU32LE(sp + boff + 4u);
          boff += 8u;
          binMeshMats.push_back(static_cast<uint16_t>(mIdx));
          if (!isNative) {
            if (static_cast<uint64_t>(nIdx) * 4ull > slen - boff) break;
            if (isStrip) {
              for (uint32_t k = 2u; k < nIdx; ++k) {
                uint32_t a = ReadU32LE(sp + boff + (k - 2u) * 4u);
                uint32_t b = ReadU32LE(sp + boff + (k - 1u) * 4u);
                uint32_t c = ReadU32LE(sp + boff + k * 4u);
                if (a == b || b == c || a == c) continue;
                if (a >= numVerts || b >= numVerts || c >= numVerts) continue;
                if (binMeshTris.size() >= PORT_BANNER_MAX_MODEL_TRIANGLES) {
                  if (outOversized) *outOversized = true;
                  return false;
                }
                if (k & 1u) std::swap(a, b);
                DffTri tri;
                tri.v0 = static_cast<uint16_t>(a);
                tri.v1 = static_cast<uint16_t>(b);
                tri.v2 = static_cast<uint16_t>(c);
                tri.matIndex = static_cast<uint16_t>(mIdx);
                binMeshTris.push_back(tri);
              }
            } else {
              for (uint32_t k = 0; k + 2u < nIdx; k += 3u) {
                uint32_t a = ReadU32LE(sp + boff + (k + 0u) * 4u);
                uint32_t b = ReadU32LE(sp + boff + (k + 1u) * 4u);
                uint32_t c = ReadU32LE(sp + boff + (k + 2u) * 4u);
                if (a >= numVerts || b >= numVerts || c >= numVerts) continue;
                if (binMeshTris.size() >= PORT_BANNER_MAX_MODEL_TRIANGLES) {
                  if (outOversized) *outOversized = true;
                  return false;
                }
                DffTri tri;
                tri.v0 = static_cast<uint16_t>(a);
                tri.v1 = static_cast<uint16_t>(b);
                tri.v2 = static_cast<uint16_t>(c);
                tri.matIndex = static_cast<uint16_t>(mIdx);
                binMeshTris.push_back(tri);
              }
            }
            boff += static_cast<size_t>(nIdx) * 4u;
            hasBinMeshTris = true;
          }
        }
      } else if (sub.type == kRwIdNativeDataPlugin && isNative) {
        if (!DecodePs2NativeGeometry(sp, slen, binMeshMats,
                                     (format & kRwGeomPrelit) != 0, geom,
                                     outOversized)) {
          return false;
        }
      } else if (sub.type == kRwIdSkinPlugin) {
        if (geom->usedPs2Native) {
          RwChunk skc;
          if (ReadRwChunk(sp, slen, 0, &skc) && skc.type == kRwIdStruct &&
              skc.size >= 8u) {
            const uint8_t *kp = sp + skc.payloadStart;
            size_t krem = skc.size;
            uint32_t plat = ReadU32LE(kp);
            uint32_t sinfo = ReadU32LE(kp + 4u);
            kp += 8u;
            krem -= 8u;
            uint32_t nb = sinfo & 0xFFu;
            uint32_t nub = (sinfo >> 8) & 0xFFu;
            if (plat == kPlatformSky2Geom && nb > 0 && nb <= 128u &&
                krem >= nub + nb * 64u + 16u) {
              kp += nub;
              krem -= nub;
              geom->invBindMats.resize(nb);
              for (uint32_t b = 0; b < nb; ++b) {
                Mat4 &m = geom->invBindMats[b];
                m.r[0] = FiniteFloat(ReadF32LE(kp + 0));
                m.r[1] = FiniteFloat(ReadF32LE(kp + 4));
                m.r[2] = FiniteFloat(ReadF32LE(kp + 8));
                m.u[0] = FiniteFloat(ReadF32LE(kp + 16));
                m.u[1] = FiniteFloat(ReadF32LE(kp + 20));
                m.u[2] = FiniteFloat(ReadF32LE(kp + 24));
                m.a[0] = FiniteFloat(ReadF32LE(kp + 32));
                m.a[1] = FiniteFloat(ReadF32LE(kp + 36));
                m.a[2] = FiniteFloat(ReadF32LE(kp + 40));
                m.p[0] = FiniteFloat(ReadF32LE(kp + 48));
                m.p[1] = FiniteFloat(ReadF32LE(kp + 52));
                m.p[2] = FiniteFloat(ReadF32LE(kp + 56));
                kp += 64u;
              }
              krem -= nb * 64u;
              kp += 16u;
              krem -= 16u;
              // Undo PS2 bone split remapping when split tables are present.
              if (krem >= 12u) {
                uint32_t numMeshesSplit = ReadU32LE(kp + 4u);
                uint32_t numRle = ReadU32LE(kp + 8u);
                if (numMeshesSplit > 0 && krem >= 12u + nb) {
                  const uint8_t *remap = kp + 12u;
                  (void)numRle;
                  for (size_t vi = 0; vi < geom->skinBoneIndices.size(); ++vi) {
                    uint32_t packed = geom->skinBoneIndices[vi];
                    uint32_t outPacked = 0;
                    for (uint32_t j = 0; j < 4u; ++j) {
                      uint8_t idx = static_cast<uint8_t>((packed >> (j * 8u)) &
                                                         0xFFu);
                      for (uint32_t b = 0; b < nb; ++b) {
                        if (remap[b] == idx) {
                          idx = static_cast<uint8_t>(b);
                          break;
                        }
                      }
                      outPacked |= static_cast<uint32_t>(idx) << (j * 8u);
                    }
                    geom->skinBoneIndices[vi] = outPacked;
                  }
                }
              }
              geom->numBones = nb;
              geom->hasSkin =
                  !geom->skinBoneIndices.empty() && !geom->skinBoneWeights.empty();
            }
          }
        } else if (!isNative && slen >= 4u) {
          uint32_t sinfo = ReadU32LE(sp);
          uint32_t nb = sinfo & 0xFFu;
          uint32_t nub = (sinfo >> 8) & 0xFFu;
          uint32_t maxW = (sinfo >> 16) & 0xFFu;
          size_t koff = 4u;
          if (maxW > 0) {
            if (koff + nub > slen) {
              ep = sub.payloadEnd;
              continue;
            }
            koff += nub;
          }
          size_t idxBytes = static_cast<size_t>(numVerts) * 4u;
          size_t wgtBytes = static_cast<size_t>(numVerts) * 16u;
          size_t matBytes = static_cast<size_t>(nb) * (maxW ? 64u : 68u);
          if (nb > 0 && nb <= 128u &&
              koff + idxBytes + wgtBytes + matBytes <= slen) {
            geom->skinBoneIndices.resize(numVerts);
            for (uint32_t v = 0; v < numVerts; ++v) {
              geom->skinBoneIndices[v] = ReadU32LE(sp + koff + v * 4u);
            }
            koff += idxBytes;
            geom->skinBoneWeights.resize(static_cast<size_t>(numVerts) * 4u);
            for (uint32_t v = 0; v < numVerts * 4u; ++v) {
              geom->skinBoneWeights[v] = FiniteFloat(ReadF32LE(sp + koff + v * 4u));
            }
            koff += wgtBytes;
            geom->invBindMats.resize(nb);
            for (uint32_t b = 0; b < nb; ++b) {
              if (maxW == 0) koff += 4u;
              Mat4 &m = geom->invBindMats[b];
              m.r[0] = FiniteFloat(ReadF32LE(sp + koff + 0));
              m.r[1] = FiniteFloat(ReadF32LE(sp + koff + 4));
              m.r[2] = FiniteFloat(ReadF32LE(sp + koff + 8));
              m.u[0] = FiniteFloat(ReadF32LE(sp + koff + 16));
              m.u[1] = FiniteFloat(ReadF32LE(sp + koff + 20));
              m.u[2] = FiniteFloat(ReadF32LE(sp + koff + 24));
              m.a[0] = FiniteFloat(ReadF32LE(sp + koff + 32));
              m.a[1] = FiniteFloat(ReadF32LE(sp + koff + 36));
              m.a[2] = FiniteFloat(ReadF32LE(sp + koff + 40));
              m.p[0] = FiniteFloat(ReadF32LE(sp + koff + 48));
              m.p[1] = FiniteFloat(ReadF32LE(sp + koff + 52));
              m.p[2] = FiniteFloat(ReadF32LE(sp + koff + 56));
              koff += 64u;
            }
            geom->numBones = nb;
            geom->hasSkin = true;
          }
        }
      }
      ep = sub.payloadEnd;
    }
  }

  if (!isNative && hasBinMeshTris && !binMeshTris.empty()) {
    geom->triangles.swap(binMeshTris);
  }
  return !geom->positions.empty() && !geom->triangles.empty();
}

static bool ParseDffClumpAt(const uint8_t *data,
                            size_t size,
                            size_t startOffset,
                            DffClump *clump,
                            size_t *outNextOffset) {
  RwChunk root;
  if (!ReadRwChunk(data, size, startOffset, &root) || root.type != kRwIdClump) {
    return false;
  }
  if (outNextOffset) *outNextOffset = root.payloadEnd;
  size_t pos = root.payloadStart;
  RwChunk c;
  while (pos < root.payloadEnd) {
    if (!ReadRwChunk(data, root.payloadEnd, pos, &c)) break;
    pos = c.payloadEnd;
    if (c.type == kRwIdFrameList) {
      RwChunk fs;
      if (!ReadRwChunk(data, c.payloadEnd, c.payloadStart, &fs) ||
          fs.type != kRwIdStruct || fs.size < 4u) {
        return false;
      }
      uint32_t nf = ReadU32LE(data + fs.payloadStart);
      if (nf > 256u || fs.size < 4u + nf * 56u) {
        clump->oversizedMod = (nf > 256u);
        return false;
      }
      clump->frames.resize(nf);
      for (uint32_t i = 0; i < nf; ++i) {
        const uint8_t *fp = data + fs.payloadStart + 4u + i * 56u;
        Mat4 &m = clump->frames[i].localMat;
        m.r[0] = FiniteFloat(ReadF32LE(fp + 0));
        m.r[1] = FiniteFloat(ReadF32LE(fp + 4));
        m.r[2] = FiniteFloat(ReadF32LE(fp + 8));
        m.u[0] = FiniteFloat(ReadF32LE(fp + 12));
        m.u[1] = FiniteFloat(ReadF32LE(fp + 16));
        m.u[2] = FiniteFloat(ReadF32LE(fp + 20));
        m.a[0] = FiniteFloat(ReadF32LE(fp + 24));
        m.a[1] = FiniteFloat(ReadF32LE(fp + 28));
        m.a[2] = FiniteFloat(ReadF32LE(fp + 32));
        m.p[0] = FiniteFloat(ReadF32LE(fp + 36));
        m.p[1] = FiniteFloat(ReadF32LE(fp + 40));
        m.p[2] = FiniteFloat(ReadF32LE(fp + 44));
        clump->frames[i].parentIndex = ReadI32LE(fp + 48);
      }
      size_t ep = fs.payloadEnd;
      for (uint32_t i = 0; i < nf && ep < c.payloadEnd; ++i) {
        RwChunk ext;
        if (!ReadRwChunk(data, c.payloadEnd, ep, &ext)) break;
        ep = ext.payloadEnd;
        if (ext.type != kRwIdExtension) continue;
        size_t subPos = ext.payloadStart;
        while (subPos < ext.payloadEnd) {
          RwChunk sub;
          if (!ReadRwChunk(data, ext.payloadEnd, subPos, &sub)) break;
          if (sub.type == kRwIdNodeNamePlugin) {
            size_t len = sub.size < 63u ? sub.size : 63u;
            clump->frames[i].name =
                ReadFixedString(data + sub.payloadStart, len);
          } else if (sub.type == kRwIdHAnimPlugin && sub.size >= 12u) {
            const uint8_t *hp = data + sub.payloadStart;
            int32_t nodeId = ReadI32LE(hp + 4u);
            int32_t numNodes = ReadI32LE(hp + 8u);
            clump->frames[i].hanimNodeId = nodeId;
            if (numNodes > 0 && numNodes <= 128 &&
                sub.size >= static_cast<uint32_t>(20 + numNodes * 12)) {
              clump->hanimRootFrame = static_cast<int32_t>(i);
              clump->hanimNodes.resize(static_cast<size_t>(numNodes));
              for (int32_t k = 0; k < numNodes; ++k) {
                clump->hanimNodes[k].nodeId =
                    ReadI32LE(hp + 20u + k * 12u + 0u);
                clump->hanimNodes[k].nodeIndex =
                    ReadI32LE(hp + 20u + k * 12u + 4u);
                clump->hanimNodes[k].flags =
                    ReadI32LE(hp + 20u + k * 12u + 8u);
              }
            }
          }
          subPos = sub.payloadEnd;
        }
      }
    } else if (c.type == kRwIdGeometryList) {
      RwChunk gs;
      if (!ReadRwChunk(data, c.payloadEnd, c.payloadStart, &gs) ||
          gs.type != kRwIdStruct || gs.size < 4u) {
        return false;
      }
      uint32_t ng = ReadU32LE(data + gs.payloadStart);
      if (ng > 64u) {
        clump->oversizedMod = true;
        return false;
      }
      clump->geometries.resize(ng);
      size_t gp = gs.payloadEnd;
      for (uint32_t i = 0; i < ng; ++i) {
        RwChunk gc;
        if (!ReadRwChunk(data, c.payloadEnd, gp, &gc) ||
            gc.type != kRwIdGeometry) {
          return false;
        }
        gp = gc.payloadEnd;
        bool over = false;
        if (!ParseGeometry(data, gc.payloadStart, gc.payloadEnd,
                           &clump->geometries[i], &over)) {
          if (over) {
            clump->oversizedMod = true;
            return false;
          }
          clump->geometries[i] = DffGeometry();
        } else if (clump->geometries[i].usedPs2Native) {
          clump->usedPs2Native = true;
        }
      }
    } else if (c.type == kRwIdAtomic) {
      RwChunk as;
      if (!ReadRwChunk(data, c.payloadEnd, c.payloadStart, &as) ||
          as.type != kRwIdStruct || as.size < 16u) {
        continue;
      }
      DffAtomic atom;
      atom.frameIndex = ReadI32LE(data + as.payloadStart + 0u);
      atom.geomIndex = ReadI32LE(data + as.payloadStart + 4u);
      if (clump->geometries.empty()) {
        RwChunk ig;
        if (ReadRwChunk(data, c.payloadEnd, as.payloadEnd, &ig) &&
            ig.type == kRwIdGeometry) {
          DffGeometry inlineGeom;
          bool over = false;
          if (ParseGeometry(data, ig.payloadStart, ig.payloadEnd, &inlineGeom,
                            &over)) {
            atom.geomIndex = static_cast<int32_t>(clump->geometries.size());
            clump->geometries.push_back(inlineGeom);
            if (inlineGeom.usedPs2Native) clump->usedPs2Native = true;
          } else if (over) {
            clump->oversizedMod = true;
            return false;
          }
        }
      }
      clump->atomics.push_back(atom);
    }
  }
  return !clump->frames.empty() && !clump->geometries.empty();
}

static bool ParseDffClump(const uint8_t *data, size_t size, DffClump *clump) {
  return ParseDffClumpAt(data, size, 0, clump, NULL);
}

static bool ParseDffClumpNamed(const uint8_t *data,
                               size_t size,
                               const char *preferFrame,
                               DffClump *outClump) {
  DffClump firstClump;
  bool haveFirst = false;
  size_t pos = 0;
  while (pos + 12u <= size) {
    size_t nextPos = 0;
    DffClump cand;
    if (!ParseDffClumpAt(data, size, pos, &cand, &nextPos)) break;
    if (!haveFirst) {
      firstClump = cand;
      haveFirst = true;
    }
    if (preferFrame && preferFrame[0] != '\0') {
      for (size_t ai = 0; ai < cand.atomics.size(); ++ai) {
        int32_t fi = cand.atomics[ai].frameIndex;
        if (fi >= 0 && static_cast<size_t>(fi) < cand.frames.size() &&
            EqualsNoCase(cand.frames[fi].name, preferFrame)) {
          *outClump = cand;
          return true;
        }
      }
    }
    if (nextPos <= pos) break;
    pos = nextPos;
  }
  if (haveFirst) {
    *outClump = firstClump;
    return true;
  }
  return false;
}

static void ComputeFrameWorldMats(const std::vector<DffFrame> &frames,
                                  std::vector<Mat4> *world) {
  world->resize(frames.size());
  std::vector<uint8_t> done(frames.size(), 0u);
  for (size_t i = 0; i < frames.size(); ++i) {
    if (done[i]) continue;
    std::vector<size_t> chain;
    int32_t cur = static_cast<int32_t>(i);
    while (cur >= 0 && static_cast<size_t>(cur) < frames.size() &&
           !done[cur] && chain.size() <= frames.size()) {
      chain.push_back(static_cast<size_t>(cur));
      cur = frames[cur].parentIndex;
    }
    for (size_t ci = chain.size(); ci > 0; --ci) {
      size_t idx = chain[ci - 1u];
      int32_t par = frames[idx].parentIndex;
      if (par >= 0 && static_cast<size_t>(par) < frames.size() && done[par]) {
        (*world)[idx] = Mat4Mul(frames[idx].localMat, (*world)[par]);
      } else {
        (*world)[idx] = frames[idx].localMat;
      }
      done[idx] = 1u;
    }
  }
}

// ---------------------------------------------------------------------------
// Vehicle filtering, carcols.dat palette, and ped RpHAnim posing.
// ---------------------------------------------------------------------------

struct RgbColor {
  uint8_t r, g, b;
};

static inline RgbColor RgbMake(uint8_t r, uint8_t g, uint8_t b) {
  RgbColor c;
  c.r = r;
  c.g = g;
  c.b = b;
  return c;
}

class CarcolsPalette {
 public:
  CarcolsPalette() {
    for (int i = 0; i < 128; ++i) {
      colors_[i] = RgbMake(120, 120, 120);
      valid_[i] = false;
    }
    SetDefault(0, 0, 0, 0);
    SetDefault(1, 245, 245, 245);
    SetDefault(2, 42, 119, 161);
    SetDefault(3, 132, 4, 16);
    SetDefault(6, 214, 142, 16);
    SetDefault(53, 22, 34, 72);
    SetDefault(86, 46, 91, 32);
    SetDefault(110, 118, 46, 158);
  }

  void Load(const char *gameRoot) {
    const char *parts[2] = {"data", "carcols.dat"};
    std::string path;
    if (!ResolvePathInsensitive(gameRoot, parts, 2, &path)) return;
    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp) return;
    char line[256];
    bool inCol = false;
    int colIdx = 0;
    while (fgets(line, sizeof(line), fp) != NULL) {
      for (char *p = line; *p != '\0'; ++p) {
        if (*p == ',' || *p == '\r' || *p == '\n') *p = ' ';
      }
      char *s = line;
      while (*s == ' ' || *s == '\t') ++s;
      if (*s == '\0' || *s == '#') continue;
      if (!inCol) {
        if (s[0] == 'c' && s[1] == 'o' && s[2] == 'l' &&
            (s[3] == '\0' || s[3] == ' ' || s[3] == '\t')) {
          inCol = true;
          colIdx = 0;
        }
      } else {
        if (s[0] == 'e' && s[1] == 'n' && s[2] == 'd') {
          inCol = false;
          break;
        }
        int r = 0, g = 0, b = 0;
        if (sscanf(s, "%d %d %d", &r, &g, &b) == 3 && colIdx < 128) {
          colors_[colIdx] =
              RgbMake(static_cast<uint8_t>(r & 255),
                      static_cast<uint8_t>(g & 255),
                      static_cast<uint8_t>(b & 255));
          valid_[colIdx] = true;
          ++colIdx;
        }
      }
    }
    fclose(fp);
  }

  RgbColor Get(int index, RgbColor fallback) const {
    if (index >= 0 && index < 128 && valid_[index]) return colors_[index];
    return fallback;
  }

 private:
  void SetDefault(int idx, uint8_t r, uint8_t g, uint8_t b) {
    colors_[idx] = RgbMake(r, g, b);
    valid_[idx] = true;
  }

  RgbColor colors_[128];
  bool valid_[128];
};

static bool IsVehicleFrameSkipped(const std::string &name) {
  if (name.empty()) return false;
  if (ContainsNoCase(name, "_dam")) return true;
  if (ContainsNoCase(name, "_vlo")) return true;
  if (StartsWithNoCase(name, "ug_")) return true;
  if (EndsWithNoCase(name, "_hi")) return true;
  if (EqualsNoCase(name, "col") || StartsWithNoCase(name, "col_") ||
      ContainsNoCase(name, "collision")) {
    return true;
  }
  static const char *const kNonVisualDummies[] = {
      "ped_frontseat", "ped_backseat", "ped_arm",     "exhaust",
      "headlights",    "headlights2",  "taillights",  "taillights2",
      "petrolcap",     "engine",       "miscpos_a",   "miscpos_b",
      "miscpos_c",     "miscpos_d",    "extra1",      "extra2",
      "extra3",        "extra4",       "extra5",      "extra6"};
  for (size_t i = 0; i < sizeof(kNonVisualDummies) / sizeof(kNonVisualDummies[0]);
       ++i) {
    if (EqualsNoCase(name, kNonVisualDummies[i])) return true;
  }
  return false;
}

static bool IsVehicleAtomicDropped(const std::vector<DffFrame> &frames,
                                   int32_t frameIdx) {
  int32_t cur = frameIdx;
  size_t guard = 0;
  while (cur >= 0 && static_cast<size_t>(cur) < frames.size() &&
         guard++ < frames.size()) {
    if (IsVehicleFrameSkipped(frames[cur].name)) return true;
    cur = frames[cur].parentIndex;
  }
  return false;
}

static int32_t FindFrameByName(const std::vector<DffFrame> &frames,
                               const char *name) {
  for (size_t i = 0; i < frames.size(); ++i) {
    if (EqualsNoCase(frames[i].name, name)) return static_cast<int32_t>(i);
  }
  return -1;
}

static bool IsDescendantOf(const std::vector<DffFrame> &frames,
                           int32_t frameIdx,
                           int32_t ancestorIdx) {
  if (ancestorIdx < 0) return false;
  int32_t cur = frameIdx;
  size_t guard = 0;
  while (cur >= 0 && static_cast<size_t>(cur) < frames.size() &&
         guard++ < frames.size()) {
    if (cur == ancestorIdx) return true;
    cur = frames[cur].parentIndex;
  }
  return false;
}

enum PedPoseKind {
  kPoseDrivebyUzi = 0,
  kPoseRifleAim = 1,
  kPoseCoverCrouch = 2,
  kPoseLspdAim = 3,
  kPoseCjCrossed = 4,
  kPoseRelaxedStand = 5,
  kPoseRelaxedHip = 6,
  kPoseRelaxedHipL = 7,
  kPoseRelaxedCalm = 8,
  kPoseRelaxedTruth = 9
};

struct BoneEulerPose {
  int32_t boneTag;
  float rx, ry, rz;
};

struct Anp3BonePose {
  int32_t boneTag;
  float qx, qy, qz, qw;
};

struct IfpPoseSpec {
  const char *ifpName;
  const char *animName;
  float frameFrac;
};

static const IfpPoseSpec *GetIfpPoseSpec(PedPoseKind pose) {
  static const IfpPoseSpec kCjCrossed = {"cop_ambient.ifp", "Coplook_loop", 0.0f};
  static const IfpPoseSpec kCesarIdle = {"dealer.ifp", "DEALER_IDLE", 0.5f};
  static const IfpPoseSpec kSweetIdle = {"muscular.ifp", "MuscleIdle", 0.5f};
  static const IfpPoseSpec kKendlIdle = {"bar.ifp", "Barcustom_loop", 0.0f};
  static const IfpPoseSpec kWoozieIdle = {"wuzi.ifp", "Wuzi_stand_loop", 0.5f};
  static const IfpPoseSpec kTruthIdle = {"gangs.ifp", "DEALER_IDLE", 0.0f};
  switch (pose) {
    case kPoseCjCrossed:
      return &kCjCrossed;
    case kPoseRelaxedHip:
      return &kCesarIdle;
    case kPoseRelaxedStand:
      return &kSweetIdle;
    case kPoseRelaxedHipL:
      return &kKendlIdle;
    case kPoseRelaxedCalm:
      return &kWoozieIdle;
    case kPoseRelaxedTruth:
      return &kTruthIdle;
    default:
      return NULL;
  }
}

static bool IsStandardPedBoneTag(int32_t tag) {
  switch (tag) {
    case kBonePelvis:
    case kBoneSpine:
    case kBoneSpine1:
    case kBoneNeck:
    case kBoneHead:
    case kBoneRClavicle:
    case kBoneRUpperArm:
    case kBoneRForeArm:
    case kBoneRHand:
    case 25:
    case 26:
    case kBoneLClavicle:
    case kBoneLUpperArm:
    case kBoneLForeArm:
    case kBoneLHand:
    case 35:
    case 36:
    case kBoneLThigh:
    case kBoneLCalf:
    case kBoneLFoot:
    case 44:
    case kBoneRThigh:
    case kBoneRCalf:
    case kBoneRFoot:
    case 54:
      return true;
    default:
      return false;
  }
}

// Parse one pose frame from an ANP3 IFP archive buffer without conjugation.
static bool LoadAnp3PoseFromBuffer(const uint8_t *data,
                                   size_t size,
                                   const char *animName,
                                   float frameFrac,
                                   std::vector<Anp3BonePose> *outPose) {
  outPose->clear();
  if (!data || size < 36u || !animName || animName[0] == '\0') return false;
  if (memcmp(data, "ANP3", 4) != 0) return false;
  int32_t numAnims = ReadI32LE(data + 32u);
  if (numAnims <= 0 || numAnims > 4096) return false;

  size_t pos = 36u;
  for (int32_t ai = 0; ai < numAnims; ++ai) {
    if (size - pos < 36u) return false;
    std::string curName = ReadFixedString(data + pos, 24u);
    int32_t numNodes = ReadI32LE(data + pos + 24u);
    pos += 36u;
    if (numNodes < 0 || numNodes > 256) return false;
    bool matched = EqualsNoCase(curName, animName);
    if (matched) outPose->clear();

    for (int32_t ni = 0; ni < numNodes; ++ni) {
      if (size - pos < 36u) {
        if (matched) outPose->clear();
        return false;
      }
      int32_t keyType = ReadI32LE(data + pos + 24u);
      int32_t numKeys = ReadI32LE(data + pos + 28u);
      int32_t boneTag = ReadI32LE(data + pos + 32u);
      pos += 36u;
      size_t keyBytes = 0u;
      if (keyType == 1) {
        keyBytes = 20u;
      } else if (keyType == 2) {
        keyBytes = 32u;
      } else if (keyType == 3) {
        keyBytes = 10u;
      } else if (keyType == 4) {
        keyBytes = 16u;
      } else {
        if (matched) outPose->clear();
        return false;
      }
      if (numKeys < 0 || numKeys > 65536) {
        if (matched) outPose->clear();
        return false;
      }
      uint64_t seqBytes = static_cast<uint64_t>(numKeys) * keyBytes;
      if (seqBytes > static_cast<uint64_t>(size - pos)) {
        if (matched) outPose->clear();
        return false;
      }
      if (matched && numKeys > 0 && IsStandardPedBoneTag(boneTag)) {
        float t = ClampF(FiniteFloat(frameFrac), 0.0f, 1.0f);
        int32_t keyIdx =
            static_cast<int32_t>(floorf(t * static_cast<float>(numKeys - 1) + 0.5f));
        if (keyIdx >= numKeys) keyIdx = numKeys - 1;
        const uint8_t *kp = data + pos + static_cast<size_t>(keyIdx) * keyBytes;
        Anp3BonePose bp;
        bp.boneTag = boneTag;
        if (keyType == 1 || keyType == 2) {
          bp.qx = FiniteFloat(ReadF32LE(kp + 0u));
          bp.qy = FiniteFloat(ReadF32LE(kp + 4u));
          bp.qz = FiniteFloat(ReadF32LE(kp + 8u));
          bp.qw = FiniteFloat(ReadF32LE(kp + 12u));
        } else {
          bp.qx = static_cast<float>(ReadI16LE(kp + 0u)) / 4096.0f;
          bp.qy = static_cast<float>(ReadI16LE(kp + 2u)) / 4096.0f;
          bp.qz = static_cast<float>(ReadI16LE(kp + 4u)) / 4096.0f;
          bp.qw = static_cast<float>(ReadI16LE(kp + 6u)) / 4096.0f;
        }
        outPose->push_back(bp);
      }
      pos += static_cast<size_t>(seqBytes);
    }
    if (matched) return !outPose->empty();
  }
  return false;
}

static void GetPedPoseTable(PedPoseKind pose,
                            const BoneEulerPose **outTable,
                            size_t *outCount,
                            float *outPelvisDropZ) {
  // Left clavicle Z-axis mirrors the right side, so positive rz brings left arm forward.
  static const BoneEulerPose kDriveby[] = {
      {kBoneSpine, -10.0f, 4.0f, 8.0f},
      {kBoneSpine1, -8.0f, 4.0f, 6.0f},
      {kBoneHead, 10.0f, 0.0f, -6.0f},
      {kBoneRClavicle, 0.0f, 0.0f, -6.0f},
      {kBoneRUpperArm, 22.0f, 10.0f, -82.0f},
      {kBoneRForeArm, 0.0f, 0.0f, -14.0f},
      {kBoneLUpperArm, -60.0f, 30.0f, -20.0f},
      {kBoneLForeArm, -20.0f, 30.0f, -20.0f},
      {kBoneLThigh, 0.0f, -8.0f, 14.0f},
      {kBoneLCalf, 0.0f, 0.0f, -16.0f},
      {kBoneRThigh, 0.0f, 8.0f, -10.0f},
      {kBoneRCalf, 0.0f, 0.0f, -12.0f}};

  static const BoneEulerPose kRifle[] = {
      {kBoneSpine, 10.0f, 0.0f, 8.0f},
      {kBoneSpine1, 8.0f, 0.0f, 6.0f},
      {kBoneHead, -12.0f, 0.0f, 4.0f},
      {kBoneRUpperArm, 20.0f, -10.0f, -80.0f},
      {kBoneRForeArm, 0.0f, 0.0f, -20.0f},
      {kBoneLUpperArm, -60.0f, 30.0f, -60.0f},
      {kBoneLForeArm, -60.0f, 45.0f, -30.0f},
      {kBoneLThigh, 0.0f, -8.0f, 16.0f},
      {kBoneLCalf, 0.0f, 0.0f, -18.0f},
      {kBoneRThigh, 0.0f, 8.0f, -12.0f},
      {kBoneRCalf, 0.0f, 0.0f, -14.0f}};

  static const BoneEulerPose kCrouch[] = {
      {kBoneSpine, -8.0f, 0.0f, 16.0f},
      {kBoneSpine1, -6.0f, 0.0f, 10.0f},
      {kBoneHead, 10.0f, 0.0f, -14.0f},
      {kBoneRUpperArm, 18.0f, 6.0f, -84.0f},
      {kBoneRForeArm, 0.0f, 0.0f, -16.0f},
      {kBoneLUpperArm, -60.0f, 30.0f, -55.0f},
      {kBoneLForeArm, -55.0f, 40.0f, -28.0f},
      {kBoneLThigh, 0.0f, -10.0f, 48.0f},
      {kBoneLCalf, 0.0f, 0.0f, -62.0f},
      {kBoneRThigh, 0.0f, 10.0f, 32.0f},
      {kBoneRCalf, 0.0f, 0.0f, -48.0f}};

  static const BoneEulerPose kLspd[] = {
      {kBoneSpine, 4.0f, 0.0f, 6.0f},
      {kBoneHead, -4.0f, 0.0f, -2.0f},
      {kBoneRUpperArm, 22.0f, -8.0f, -82.0f},
      {kBoneRForeArm, 0.0f, 0.0f, -14.0f},
      {kBoneLUpperArm, -60.0f, 30.0f, -58.0f},
      {kBoneLForeArm, -55.0f, 42.0f, -26.0f},
      {kBoneLThigh, 0.0f, -8.0f, 12.0f},
      {kBoneLCalf, 0.0f, 0.0f, -14.0f},
      {kBoneRThigh, 0.0f, 8.0f, -12.0f},
      {kBoneRCalf, 0.0f, 0.0f, -12.0f}};

  // Buffed CJ confident stance with arms folded cleanly across his chest.
  static const BoneEulerPose kCjCrossed[] = {
      {kBoneSpine, 0.0f, 0.0f, -3.0f},
      {kBoneSpine1, 0.0f, 0.0f, -2.0f},
      {kBoneHead, 0.0f, 0.0f, 3.0f},
      {kBoneRUpperArm, 38.0f, -14.0f, -50.0f},
      {kBoneRForeArm, 0.0f, -92.0f, -54.0f},
      {kBoneLUpperArm, -38.0f, 14.0f, -38.0f},
      {kBoneLForeArm, 0.0f, 92.0f, -44.0f},
      {kBoneLThigh, 0.0f, -5.0f, 4.0f},
      {kBoneLCalf, 0.0f, 0.0f, -4.0f},
      {kBoneRThigh, 0.0f, 5.0f, -3.0f},
      {kBoneRCalf, 0.0f, 0.0f, -3.0f}};

  // Relaxed casual standing poses with arms naturally adducted downward at the sides.
  static const BoneEulerPose kRelaxedStand[] = {
      {kBoneSpine, 2.0f, 0.0f, -2.0f},
      {kBoneHead, -2.0f, 0.0f, 2.0f},
      {kBoneRUpperArm, 0.0f, -24.0f, -6.0f},
      {kBoneRForeArm, 0.0f, -4.0f, -18.0f},
      {kBoneLUpperArm, 0.0f, 24.0f, -6.0f},
      {kBoneLForeArm, 0.0f, 4.0f, -18.0f},
      {kBoneLThigh, 0.0f, -4.0f, 3.0f},
      {kBoneRThigh, 0.0f, 4.0f, -2.0f}};

  static const BoneEulerPose kRelaxedHip[] = {
      {kBoneSpine, -3.0f, 2.0f, -2.0f},
      {kBoneHead, 3.0f, 0.0f, 2.0f},
      {kBoneRUpperArm, 18.0f, 10.0f, -8.0f},
      {kBoneRForeArm, 0.0f, -76.0f, -12.0f},
      {kBoneLUpperArm, 0.0f, 24.0f, -6.0f},
      {kBoneLForeArm, 0.0f, 4.0f, -18.0f},
      {kBoneLThigh, 0.0f, -5.0f, 4.0f},
      {kBoneRThigh, 0.0f, 3.0f, -3.0f}};

  static const BoneEulerPose kRelaxedHipL[] = {
      {kBoneSpine, 3.0f, -2.0f, -2.0f},
      {kBoneHead, -3.0f, 0.0f, 2.0f},
      {kBoneRUpperArm, 0.0f, -24.0f, -6.0f},
      {kBoneRForeArm, 0.0f, -4.0f, -18.0f},
      {kBoneLUpperArm, -18.0f, -10.0f, -8.0f},
      {kBoneLForeArm, 0.0f, 76.0f, -12.0f},
      {kBoneLThigh, 0.0f, -3.0f, -3.0f},
      {kBoneRThigh, 0.0f, 5.0f, 4.0f}};

  static const BoneEulerPose kRelaxedCalm[] = {
      {kBoneSpine, 0.0f, 0.0f, -1.0f},
      {kBoneHead, 0.0f, 0.0f, 1.0f},
      {kBoneRUpperArm, 18.0f, -14.0f, -22.0f},
      {kBoneRForeArm, 0.0f, -48.0f, -26.0f},
      {kBoneLUpperArm, -18.0f, 14.0f, -22.0f},
      {kBoneLForeArm, 0.0f, 48.0f, -26.0f},
      {kBoneLThigh, 0.0f, -3.0f, 2.0f},
      {kBoneRThigh, 0.0f, 3.0f, -2.0f}};

  static const BoneEulerPose kRelaxedTruth[] = {
      {kBoneSpine, -3.0f, 0.0f, -2.0f},
      {kBoneHead, 3.0f, 0.0f, 3.0f},
      {kBoneRUpperArm, 18.0f, -14.0f, -34.0f},
      {kBoneRForeArm, 0.0f, -54.0f, -68.0f},
      {kBoneLUpperArm, 0.0f, 24.0f, -6.0f},
      {kBoneLForeArm, 0.0f, 4.0f, -18.0f},
      {kBoneLThigh, 0.0f, -5.0f, 4.0f},
      {kBoneRThigh, 0.0f, 4.0f, -3.0f}};

  switch (pose) {
    case kPoseDrivebyUzi:
      *outTable = kDriveby;
      *outCount = sizeof(kDriveby) / sizeof(kDriveby[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRifleAim:
      *outTable = kRifle;
      *outCount = sizeof(kRifle) / sizeof(kRifle[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseCoverCrouch:
      *outTable = kCrouch;
      *outCount = sizeof(kCrouch) / sizeof(kCrouch[0]);
      *outPelvisDropZ = -0.28f;
      break;
    case kPoseCjCrossed:
      *outTable = kCjCrossed;
      *outCount = sizeof(kCjCrossed) / sizeof(kCjCrossed[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRelaxedStand:
      *outTable = kRelaxedStand;
      *outCount = sizeof(kRelaxedStand) / sizeof(kRelaxedStand[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRelaxedHip:
      *outTable = kRelaxedHip;
      *outCount = sizeof(kRelaxedHip) / sizeof(kRelaxedHip[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRelaxedHipL:
      *outTable = kRelaxedHipL;
      *outCount = sizeof(kRelaxedHipL) / sizeof(kRelaxedHipL[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRelaxedCalm:
      *outTable = kRelaxedCalm;
      *outCount = sizeof(kRelaxedCalm) / sizeof(kRelaxedCalm[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseRelaxedTruth:
      *outTable = kRelaxedTruth;
      *outCount = sizeof(kRelaxedTruth) / sizeof(kRelaxedTruth[0]);
      *outPelvisDropZ = 0.0f;
      break;
    case kPoseLspdAim:
    default:
      *outTable = kLspd;
      *outCount = sizeof(kLspd) / sizeof(kLspd[0]);
      *outPelvisDropZ = 0.0f;
      break;
  }
}

static void ComputePosedPedFrames(
    const DffClump &clump,
    PedPoseKind pose,
    const std::vector<Anp3BonePose> *ifpPose,
    std::vector<Mat4> *posedWorld,
    Mat4 *outRHandWorld,
    bool *outFoundRHand) {
  std::vector<DffFrame> posedFrames = clump.frames;
  const BoneEulerPose *table = NULL;
  size_t tableCount = 0;
  float pelvisDropZ = 0.0f;
  GetPedPoseTable(pose, &table, &tableCount, &pelvisDropZ);

  // Replace the 3ds Max Y-up export root matrix with upright Z-up facing +Y.
  if (clump.hanimRootFrame >= 0 &&
      static_cast<size_t>(clump.hanimRootFrame) < posedFrames.size()) {
    Mat4 &rm = posedFrames[clump.hanimRootFrame].localMat;
    bool isSaExportRoot = fabsf(rm.r[2]) > 0.9f && fabsf(rm.u[0]) > 0.9f &&
                          fabsf(rm.a[1]) > 0.9f;
    if (isSaExportRoot) {
      rm = Mat4RotZ(90.0f);
    }
  }

  if (ifpPose && !ifpPose->empty()) {
    // ANP3 quaternions replace each matched bone's local rotation while keeping bind offsets.
    pelvisDropZ = 0.0f;
    for (size_t i = 0; i < posedFrames.size(); ++i) {
      int32_t tag = posedFrames[i].hanimNodeId;
      if (tag <= 0) continue;
      for (size_t pi = 0; pi < ifpPose->size(); ++pi) {
        if ((*ifpPose)[pi].boneTag == tag) {
          const Anp3BonePose &bp = (*ifpPose)[pi];
          Mat4 orig = posedFrames[i].localMat;
          Mat4 qmat = Mat4FromQuat(bp.qx, bp.qy, bp.qz, bp.qw);
          qmat.p[0] = orig.p[0];
          qmat.p[1] = orig.p[1];
          qmat.p[2] = orig.p[2];
          posedFrames[i].localMat = qmat;
          break;
        }
      }
    }
  } else {
    for (size_t i = 0; i < posedFrames.size(); ++i) {
      int32_t tag = posedFrames[i].hanimNodeId;
      if (tag < 0) continue;
      for (size_t ti = 0; ti < tableCount; ++ti) {
        if (table[ti].boneTag == tag) {
          Mat4 rot = Mat4EulerXYZ(table[ti].rx, table[ti].ry, table[ti].rz);
          Mat4 orig = posedFrames[i].localMat;
          Mat4 comb = Mat4Mul(rot, orig);
          comb.p[0] = orig.p[0];
          comb.p[1] = orig.p[1];
          comb.p[2] = orig.p[2];
          posedFrames[i].localMat = comb;
          break;
        }
      }
    }
  }

  ComputeFrameWorldMats(posedFrames, posedWorld);
  if (pelvisDropZ != 0.0f) {
    for (size_t i = 0; i < posedWorld->size(); ++i) {
      (*posedWorld)[i].p[2] += pelvisDropZ;
    }
  }

  *outFoundRHand = false;
  *outRHandWorld = Mat4Identity();
  for (size_t i = 0; i < posedFrames.size(); ++i) {
    if (posedFrames[i].hanimNodeId == kBoneRHand) {
      *outRHandWorld = (*posedWorld)[i];
      *outFoundRHand = true;
      break;
    }
  }
}

static void EnsureVertexNormals(const std::vector<Vec3> &positions,
                                const std::vector<DffTri> &tris,
                                std::vector<Vec3> *normals) {
  if (normals->size() == positions.size()) return;
  normals->assign(positions.size(), Vec3Make(0.0f, 0.0f, 0.0f));
  for (size_t i = 0; i < tris.size(); ++i) {
    uint16_t a = tris[i].v0, b = tris[i].v1, c = tris[i].v2;
    if (a >= positions.size() || b >= positions.size() ||
        c >= positions.size()) {
      continue;
    }
    Vec3 e1 = Vec3Sub(positions[b], positions[a]);
    Vec3 e2 = Vec3Sub(positions[c], positions[a]);
    Vec3 fn = Vec3Cross(e1, e2);
    (*normals)[a].x += fn.x;
    (*normals)[a].y += fn.y;
    (*normals)[a].z += fn.z;
    (*normals)[b].x += fn.x;
    (*normals)[b].y += fn.y;
    (*normals)[b].z += fn.z;
    (*normals)[c].x += fn.x;
    (*normals)[c].y += fn.y;
    (*normals)[c].z += fn.z;
  }
  for (size_t i = 0; i < normals->size(); ++i) {
    (*normals)[i] = Vec3Normalize((*normals)[i]);
  }
}

// ---------------------------------------------------------------------------
// Diorama scene builder: coordinates, lighting, merging, and CGFX budgeting.
// ---------------------------------------------------------------------------

struct MatBucketKey {
  int32_t texIdx;
  bool translucent;
  bool doubleSided;
  bool clampUv;

  bool operator<(const MatBucketKey &o) const {
    if (texIdx != o.texIdx) return texIdx < o.texIdx;
    if (translucent != o.translucent) return translucent < o.translucent;
    if (doubleSided != o.doubleSided) return doubleSided < o.doubleSided;
    return clampUv < o.clampUv;
  }
};

struct Placement3D {
  float x, y, z;
  float yawDeg;
  float scale;
};

static Vec3 SaToDioramaPos(const Vec3 &sa, const Placement3D &pl) {
  float rad = pl.yawDeg * kDegToRad;
  float c = cosf(rad);
  float s = sinf(rad);
  float rx = (sa.x * c - sa.y * s) * pl.scale;
  float ry = (sa.x * s + sa.y * c) * pl.scale;
  float rz = sa.z * pl.scale;
  return Vec3Make(pl.x + rx, pl.y + rz, pl.z - ry);
}

static Vec3 SaToDioramaDir(const Vec3 &saDir, float yawDeg) {
  float rad = yawDeg * kDegToRad;
  float c = cosf(rad);
  float s = sinf(rad);
  float rx = saDir.x * c - saDir.y * s;
  float ry = saDir.x * s + saDir.y * c;
  float rz = saDir.z;
  return Vec3Normalize(Vec3Make(rx, rz, -ry));
}

struct ScenePointLight {
  Vec3 pos;
  float r, g, b;
  float radius;
  float intensity;
};

static void BakeLitVertexColor(const Vec3 &n3ds,
                               uint8_t baseR,
                               uint8_t baseG,
                               uint8_t baseB,
                               uint8_t baseA,
                               bool glossyPaint,
                               float lightZSign,
                               uint8_t *outR,
                               uint8_t *outG,
                               uint8_t *outB,
                               uint8_t *outA) {
  // Three-point Los Santos golden-hour lighting aligned to either front (+Z) or back (-Z) view.
  float zs = (lightZSign < 0.0f) ? -1.0f : 1.0f;
  Vec3 keyDir = Vec3Normalize(Vec3Make(0.14f * zs, 0.68f, 0.72f * zs));
  Vec3 warmFillDir = Vec3Normalize(Vec3Make(-0.62f * zs, 0.28f, 0.73f * zs));
  Vec3 coolFillDir = Vec3Normalize(Vec3Make(0.62f * zs, 0.28f, 0.73f * zs));
  float hemi = 0.5f + 0.5f * ClampF(n3ds.y, -1.0f, 1.0f);
  float ndotk = ClampF(Vec3Dot(n3ds, keyDir), 0.0f, 1.0f);
  float wfill = ClampF(Vec3Dot(n3ds, warmFillDir), 0.0f, 1.0f);
  float cfill = ClampF(Vec3Dot(n3ds, coolFillDir), 0.0f, 1.0f);

  float lr, lg, lb;
  float minFloor, maxCeil;
  if (glossyPaint) {
    lr = (0.44f + 0.22f * hemi) + 0.48f * ndotk + 0.22f * wfill + 0.18f * cfill;
    lg = (0.42f + 0.21f * hemi) + 0.45f * ndotk + 0.19f * wfill + 0.18f * cfill;
    lb = (0.40f + 0.20f * hemi) + 0.40f * ndotk + 0.15f * wfill + 0.22f * cfill;
    minFloor = 0.36f;
    maxCeil = 1.16f;
  } else {
    // Bright studio portrait fill keeps character faces and dark jerseys legible on the 3DS LCD.
    lr = (0.76f + 0.16f * hemi) + 0.42f * ndotk + 0.22f * wfill + 0.22f * cfill;
    lg = (0.75f + 0.16f * hemi) + 0.40f * ndotk + 0.21f * wfill + 0.21f * cfill;
    lb = (0.74f + 0.15f * hemi) + 0.38f * ndotk + 0.20f * wfill + 0.22f * cfill;
    minFloor = 0.75f;
    maxCeil = 1.38f;
  }

  float br = static_cast<float>(baseR);
  float bg = static_cast<float>(baseG);
  float bb = static_cast<float>(baseB);
  float spec = 0.0f;
  if (glossyPaint) {
    // Lift pitch-black paint slightly and keep metallic highlights crisp without washing out hue.
    if (br < 32.0f && bg < 32.0f && bb < 36.0f) {
      br = 34.0f;
      bg = 36.0f;
      bb = 42.0f;
    }
    Vec3 halfVec = Vec3Normalize(Vec3Make(0.14f * zs, 0.52f, 0.84f * zs));
    float ndoth = ClampF(Vec3Dot(n3ds, halfVec), 0.0f, 1.0f);
    spec = powf(ndoth, 18.0f) * 44.0f;
  }

  *outR = FloatToU8(br * ClampF(lr, minFloor, maxCeil) + spec);
  *outG = FloatToU8(bg * ClampF(lg, minFloor, maxCeil) + spec * 0.96f);
  *outB = FloatToU8(bb * ClampF(lb, minFloor, maxCeil) + spec * 0.90f);
  *outA = baseA;
}

static void CompositeRgbaOver(std::vector<uint8_t> *dst,
                              uint16_t dw,
                              uint16_t dh,
                              const std::vector<uint8_t> &src,
                              uint16_t sw,
                              uint16_t sh) {
  if (!dst || dst->size() < static_cast<size_t>(dw) * dh * 4u || src.empty()) {
    return;
  }
  std::vector<uint8_t> scaled;
  const uint8_t *sp = src.data();
  if (sw != dw || sh != dh) {
    AreaScaleRgba(src.data(), sw, sh, 0, 0, sw, sh, dw, dh, &scaled);
    sp = scaled.data();
  }
  uint8_t *dp = dst->data();
  const size_t pxCount = static_cast<size_t>(dw) * dh;
  for (size_t i = 0; i < pxCount; ++i) {
    uint8_t a = sp[i * 4u + 3u];
    if (a > 16u) {
      uint32_t inv = 255u - a;
      dp[i * 4u + 0u] = static_cast<uint8_t>((sp[i * 4u + 0u] * a + dp[i * 4u + 0u] * inv) / 255u);
      dp[i * 4u + 1u] = static_cast<uint8_t>((sp[i * 4u + 1u] * a + dp[i * 4u + 1u] * inv) / 255u);
      dp[i * 4u + 2u] = static_cast<uint8_t>((sp[i * 4u + 2u] * a + dp[i * 4u + 2u] * inv) / 255u);
      dp[i * 4u + 3u] = 255u;
    }
  }
}

static void BlitRgbaRect(std::vector<uint8_t> *atlas,
                         uint16_t atlasW,
                         uint16_t dstX,
                         uint16_t dstY,
                         uint16_t dstW,
                         uint16_t dstH,
                         const uint8_t *src,
                         uint16_t srcW,
                         uint16_t srcH) {
  if (!atlas || !src || srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) return;
  std::vector<uint8_t> scaled;
  const uint8_t *sp = src;
  if (srcW != dstW || srcH != dstH) {
    AreaScaleRgba(src, srcW, srcH, 0, 0, srcW, srcH, dstW, dstH, &scaled);
    sp = scaled.data();
  }
  for (uint16_t y = 0; y < dstH; ++y) {
    const uint8_t *srow = sp + static_cast<size_t>(y) * dstW * 4u;
    uint8_t *drow = atlas->data() +
                    (static_cast<size_t>(dstY + y) * atlasW + dstX) * 4u;
    memcpy(drow, srow, static_cast<size_t>(dstW) * 4u);
  }
}

// Lift dark ped albedos for 1x-modulate HOME Menu rendering while preserving hue and highlights.
static void LiftPedTextureBrightness(std::vector<uint8_t> *rgba) {
  if (!rgba || rgba->size() < 4u) return;
  const size_t pxCount = rgba->size() / 4u;
  uint32_t hist[256];
  memset(hist, 0, sizeof(hist));
  uint32_t sampleCount = 0u;
  const float kGamma = 0.84f;
  double postGammaSum = 0.0;
  for (size_t i = 0; i < pxCount; ++i) {
    const uint8_t *px = rgba->data() + i * 4u;
    if (px[3] < 128u) continue;
    if (static_cast<uint32_t>(px[0]) + px[1] + px[2] < 12u) continue;
    float lum = 0.299f * px[0] + 0.587f * px[1] + 0.114f * px[2];
    hist[FloatToU8(lum)]++;
    sampleCount++;
    postGammaSum += static_cast<double>(powf(lum / 255.0f, kGamma) * 255.0f);
  }
  if (sampleCount == 0u) return;

  uint32_t targetIdx = (sampleCount * 9u) / 10u;
  uint32_t accum = 0u;
  float p90 = 0.0f;
  for (uint32_t b = 0; b < 256u; ++b) {
    accum += hist[b];
    if (accum > targetIdx) {
      p90 = static_cast<float>(b);
      break;
    }
  }
  const float postGammaMean =
      static_cast<float>(postGammaSum / static_cast<double>(sampleCount));
  const float postGammaP90 = powf(p90 / 255.0f, kGamma) * 255.0f;

  float gain = 1.0f;
  if (postGammaMean > 1.0f && postGammaMean < 82.0f) {
    gain = 82.0f / postGammaMean;
  }
  if (postGammaP90 > 1.0f) {
    float headroom = 186.0f / postGammaP90;
    if (headroom < 1.0f) headroom = 1.0f;
    if (gain > headroom) gain = headroom;
  }
  gain = ClampF(gain, 1.0f, 1.65f);

  for (size_t i = 0; i < pxCount; ++i) {
    uint8_t *px = rgba->data() + i * 4u;
    if (px[3] < 16u) continue;
    if (static_cast<uint32_t>(px[0]) + px[1] + px[2] < 6u) continue;
    float oldL = (0.299f * px[0] + 0.587f * px[1] + 0.114f * px[2]) / 255.0f;
    if (oldL < 1e-4f) continue;
    float newL = powf(oldL, kGamma) * gain;
    if (newL > 0.78f) {
      newL = 0.78f + 0.22f * tanhf((newL - 0.78f) / 0.36f);
    }
    float scale = newL / oldL;
    uint8_t maxChan = px[0] > px[1] ? px[0] : px[1];
    if (px[2] > maxChan) maxChan = px[2];
    if (maxChan > 0u) {
      float maxScale = 255.0f / static_cast<float>(maxChan);
      if (scale > maxScale) scale = maxScale;
    }
    px[0] = FloatToU8(static_cast<float>(px[0]) * scale);
    px[1] = FloatToU8(static_cast<float>(px[1]) * scale);
    px[2] = FloatToU8(static_cast<float>(px[2]) * scale);
  }
}

// Build a procedural 32x32 RGBA4 radial 8-spike muzzle flash starburst texture.
static void BuildMuzzleFlashTexture(PortBannerAssetTexture *outTex) {
  const uint16_t dim = 32u;
  outTex->name = "fx_muzzle32";
  outTex->width = dim;
  outTex->height = dim;
  outTex->formatHint = PORT_BANNER_ASSET_TEX_RGBA4;
  outTex->rgba.assign(static_cast<size_t>(dim) * dim * 4u, 0u);
  for (uint16_t y = 0; y < dim; ++y) {
    float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(dim) * 2.0f - 1.0f;
    for (uint16_t x = 0; x < dim; ++x) {
      float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(dim) * 2.0f - 1.0f;
      float r = sqrtf(nx * nx + ny * ny);
      float ang = atan2f(ny, nx);
      float spikes = 0.55f + 0.45f * powf(fabsf(cosf(4.0f * ang)), 3.0f);
      float glow = ClampF(1.0f - r / 0.98f, 0.0f, 1.0f);
      float core = ClampF(1.0f - r / 0.38f, 0.0f, 1.0f);
      float alpha = ClampF(glow * glow * spikes + core * 0.95f, 0.0f, 1.0f);
      float red = 255.0f;
      float grn = ClampF(145.0f + 110.0f * (core + glow * 0.45f), 0.0f, 255.0f);
      float blu = ClampF(32.0f + 223.0f * core * core, 0.0f, 255.0f);
      size_t off = (static_cast<size_t>(y) * dim + x) * 4u;
      outTex->rgba[off + 0u] = FloatToU8(red);
      outTex->rgba[off + 1u] = FloatToU8(grn);
      outTex->rgba[off + 2u] = FloatToU8(blu);
      outTex->rgba[off + 3u] = FloatToU8(alpha * 255.0f);
    }
  }
}

static bool IsMagicRgb(const DffMaterial &m, uint8_t r, uint8_t g, uint8_t b) {
  return m.r == r && m.g == g && m.b == b;
}

class DioramaBuilder {
 public:
  DioramaBuilder(const char *gameRoot,
                 PortBannerPreset preset,
                 PortBannerExtractedScene *scene)
      : gameRoot_(gameRoot),
        scene_(scene),
        shouldCancel_(NULL),
        cancelUser_(NULL),
        whiteTexIdx_(-1),
        muzzleTexIdx_(-1) {
    *scene_ = PortBannerExtractedScene();
    scene_->preset = preset;
  }

  void SetCancelCallback(bool (*shouldCancel)(void *), void *cancelUser) {
    shouldCancel_ = shouldCancel;
    cancelUser_ = cancelUser;
  }

  bool IsCancelled() const {
    return shouldCancel_ && shouldCancel_(cancelUser_);
  }

  bool InitResources(const std::vector<std::string> &imgEntries) {
    if (IsCancelled()) return false;
    carcols_.Load(gameRoot_);
    if (IsCancelled()) return false;

    const char *imgParts[2] = {"models", "gta3.img"};
    std::string imgPath;
    if (ResolvePathInsensitive(gameRoot_, imgParts, 2, &imgPath)) {
      if (img_.Open(imgPath)) {
        img_.IndexRequested(imgEntries);
        if (IsCancelled()) return false;
        LoadBackCrewIfpPoses();
      }
    }
    if (IsCancelled()) return false;

    const char *cutParts[2] = {"models", "cutscene.img"};
    std::string cutPath;
    if (ResolvePathInsensitive(gameRoot_, cutParts, 2, &cutPath)) {
      if (cutsceneImg_.Open(cutPath)) {
        std::vector<std::string> wantCut;
        wantCut.push_back("cskendl.dff");
        wantCut.push_back("cskendl.txd");
        cutsceneImg_.IndexRequested(wantCut);
      }
    }
    if (IsCancelled()) return false;

    const char *pimgParts[2] = {"models", "player.img"};
    std::string pimgPath;
    if (ResolvePathInsensitive(gameRoot_, pimgParts, 2, &pimgPath)) {
      if (playerImg_.Open(pimgPath)) {
        static const char *const kPlayerEntries[] = {
            "vest.dff",           "torso.dff",         "jeans.dff",
            "suit1tr.dff",        "worktr.dff",        "groovecut.dff",
            "flattop.dff",        "head.dff",          "hands.dff",
            "sneaker.dff",        "neck.dff",          "neck2.dff",
            "player_torso.txd",   "vestblack.txd",     "player_legs.txd",
            "denimsgang.txd",     "suit1trgang.txd",   "worktrcamogrn.txd",
            "groovecut.txd",      "highfade.txd",      "head.txd",
            "sneakerbincgang.txd","sneakerbincblk.txd","dogtag.txd"};
        std::vector<std::string> wantPlayer;
        for (size_t i = 0; i < sizeof(kPlayerEntries) / sizeof(kPlayerEntries[0]); ++i) {
          wantPlayer.push_back(kPlayerEntries[i]);
        }
        playerImg_.IndexRequested(wantPlayer);
      }
    }
    if (IsCancelled()) return false;

    const char *vehTxdParts[3] = {"models", "generic", "vehicle.txd"};
    std::string vehTxdPath;
    if (ResolvePathInsensitive(gameRoot_, vehTxdParts, 3, &vehTxdPath)) {
      vehicleTxd_.OpenFile(vehTxdPath);
    }
    if (IsCancelled()) return false;

    std::string loadPath;
    if (ResolveLoadsTxdPath(gameRoot_, &loadPath)) {
      loadscsTxd_.OpenFile(loadPath);
    }

    if (!img_.IsOpen()) {
      return false;
    }

    // Reserve slot 0 for 8x8 solid white and slot 1 for 32x32 muzzle starburst.
    PortBannerAssetTexture whiteTex;
    whiteTex.name = "white8x8";
    whiteTex.width = 8u;
    whiteTex.height = 8u;
    whiteTex.rgba.assign(8u * 8u * 4u, 255u);
    whiteTex.formatHint = PORT_BANNER_ASSET_TEX_RGB565;
    whiteTexIdx_ = static_cast<int32_t>(scene_->textures.size());
    scene_->textures.push_back(whiteTex);

    PortBannerAssetTexture muzzleTex;
    BuildMuzzleFlashTexture(&muzzleTex);
    muzzleTexIdx_ = static_cast<int32_t>(scene_->textures.size());
    scene_->textures.push_back(muzzleTex);
    return true;
  }

  const CarcolsPalette &Carcols() const { return carcols_; }

  void AddPointLight(const Vec3 &pos, float r, float g, float b, float radius,
                     float intensity) {
    ScenePointLight light;
    light.pos = pos;
    light.r = r;
    light.g = g;
    light.b = b;
    light.radius = radius;
    light.intensity = intensity;
    pointLights_.push_back(light);
  }

  void AddGlowOrb(const Vec3 &pos, float halfSize, uint8_t r, uint8_t g,
                  uint8_t b, uint8_t a) {
    if (muzzleTexIdx_ < 0) return;
    MatBucketKey fxKey = {muzzleTexIdx_, true, true, true};
    size_t fxMesh = GetOrCreateMesh(fxKey, "fx_glow", false);
    // Emit two crossed translucent glow quads visible from front and side angles.
    EmitQuad(fxMesh,
             MakeV(pos.x - halfSize, pos.y - halfSize, pos.z, r, g, b, a, 0.0f, 0.0f),
             MakeV(pos.x + halfSize, pos.y - halfSize, pos.z, r, g, b, a, 1.0f, 0.0f),
             MakeV(pos.x + halfSize, pos.y + halfSize, pos.z, r, g, b, a, 1.0f, 1.0f),
             MakeV(pos.x - halfSize, pos.y + halfSize, pos.z, r, g, b, a, 0.0f, 1.0f));
    EmitQuad(fxMesh,
             MakeV(pos.x, pos.y - halfSize, pos.z - halfSize, r, g, b, a, 0.0f, 0.0f),
             MakeV(pos.x, pos.y - halfSize, pos.z + halfSize, r, g, b, a, 1.0f, 0.0f),
             MakeV(pos.x, pos.y + halfSize, pos.z + halfSize, r, g, b, a, 1.0f, 1.0f),
             MakeV(pos.x, pos.y + halfSize, pos.z - halfSize, r, g, b, a, 0.0f, 1.0f));
  }

  void AddMuzzleFlashAndTracer(const Vec3 &muzzlePos, const Vec3 &aimDir,
                               float tracerLength) {
    Vec3 dir = Vec3Normalize(aimDir);
    if (Vec3Dot(dir, dir) < 0.01f) dir = Vec3Make(1.0f, 0.0f, 0.0f);

    // Bake bright warm gunfire point illumination onto nearby peds, cars, and asphalt.
    AddPointLight(muzzlePos, 1.00f, 0.66f, 0.20f, 6.4f, 1.55f);

    // Three intersecting starburst planes keep the flash vivid in stereoscopic 3D.
    if (muzzleTexIdx_ >= 0) {
      MatBucketKey fxKey = {muzzleTexIdx_, true, true, true};
      size_t fxMesh = GetOrCreateMesh(fxKey, "fx_muzzle", false);
      const float hs = 1.18f;
      EmitQuad(fxMesh,
               MakeV(muzzlePos.x - hs, muzzlePos.y - hs, muzzlePos.z, 255, 248, 208, 255, 0.0f, 0.0f),
               MakeV(muzzlePos.x + hs, muzzlePos.y - hs, muzzlePos.z, 255, 248, 208, 255, 1.0f, 0.0f),
               MakeV(muzzlePos.x + hs, muzzlePos.y + hs, muzzlePos.z, 255, 248, 208, 255, 1.0f, 1.0f),
               MakeV(muzzlePos.x - hs, muzzlePos.y + hs, muzzlePos.z, 255, 248, 208, 255, 0.0f, 1.0f));
      EmitQuad(fxMesh,
               MakeV(muzzlePos.x - hs, muzzlePos.y, muzzlePos.z - hs, 255, 232, 172, 235, 0.0f, 0.0f),
               MakeV(muzzlePos.x + hs, muzzlePos.y, muzzlePos.z - hs, 255, 232, 172, 235, 1.0f, 0.0f),
               MakeV(muzzlePos.x + hs, muzzlePos.y, muzzlePos.z + hs, 255, 232, 172, 235, 1.0f, 1.0f),
               MakeV(muzzlePos.x - hs, muzzlePos.y, muzzlePos.z + hs, 255, 232, 172, 235, 0.0f, 1.0f));
      EmitQuad(fxMesh,
               MakeV(muzzlePos.x, muzzlePos.y - hs, muzzlePos.z - hs, 255, 236, 180, 235, 0.0f, 0.0f),
               MakeV(muzzlePos.x, muzzlePos.y - hs, muzzlePos.z + hs, 255, 236, 180, 235, 1.0f, 0.0f),
               MakeV(muzzlePos.x, muzzlePos.y + hs, muzzlePos.z + hs, 255, 236, 180, 235, 1.0f, 1.0f),
               MakeV(muzzlePos.x, muzzlePos.y + hs, muzzlePos.z - hs, 255, 236, 180, 235, 0.0f, 1.0f));
    }

    // Tapered crossed-ribbon bullet tracer streaking toward the opposing side.
    if (tracerLength > 0.3f) {
      MatBucketKey trKey = {whiteTexIdx_, true, true, true};
      size_t trMesh = GetOrCreateMesh(trKey, "fx_tracer", false);
      Vec3 up = Vec3Make(0.0f, 1.0f, 0.0f);
      Vec3 side = Vec3Normalize(Vec3Cross(dir, up));
      if (Vec3Dot(side, side) < 0.01f) side = Vec3Make(0.0f, 0.0f, 1.0f);
      Vec3 p0 = Vec3Make(muzzlePos.x + dir.x * 0.25f, muzzlePos.y + dir.y * 0.25f,
                         muzzlePos.z + dir.z * 0.25f);
      Vec3 p1 = Vec3Make(muzzlePos.x + dir.x * tracerLength,
                         muzzlePos.y + dir.y * tracerLength,
                         muzzlePos.z + dir.z * tracerLength);
      const float r0 = 0.09f;
      const float r1 = 0.025f;
      EmitQuad(trMesh,
               MakeV(p0.x, p0.y - r0, p0.z, 255, 246, 192, 230, 0.5f, 0.5f),
               MakeV(p1.x, p1.y - r1, p1.z, 255, 178, 56, 35, 0.5f, 0.5f),
               MakeV(p1.x, p1.y + r1, p1.z, 255, 178, 56, 35, 0.5f, 0.5f),
               MakeV(p0.x, p0.y + r0, p0.z, 255, 246, 192, 230, 0.5f, 0.5f));
      EmitQuad(trMesh,
               MakeV(p0.x - side.x * r0, p0.y, p0.z - side.z * r0, 255, 246, 192, 210, 0.5f, 0.5f),
               MakeV(p1.x - side.x * r1, p1.y, p1.z - side.z * r1, 255, 178, 56, 35, 0.5f, 0.5f),
               MakeV(p1.x + side.x * r1, p1.y, p1.z + side.z * r1, 255, 178, 56, 35, 0.5f, 0.5f),
               MakeV(p0.x + side.x * r0, p0.y, p0.z + side.z * r0, 255, 246, 192, 210, 0.5f, 0.5f));
    }
  }

  int32_t DecodeBackdropTexture(const char *const *preferredNames,
                                size_t count,
                                const std::string &avoidName,
                                std::string *outPickedName) {
    const TxdEntryRef *entry = NULL;
    for (size_t i = 0; i < count; ++i) {
      std::string want = ToLowerAscii(preferredNames[i]);
      if (!avoidName.empty() && want == avoidName) continue;
      entry = loadscsTxd_.FindByName(want);
      if (entry) break;
    }
    static const char *const kFallbacks[] = {
        "loadsc2", "loadsc8", "loadsc7", "loadsc1", "loadsc5", "loadsc13", "loadsc0"};
    if (!entry) {
      for (size_t i = 0; i < sizeof(kFallbacks) / sizeof(kFallbacks[0]); ++i) {
        if (!avoidName.empty() && avoidName == kFallbacks[i]) continue;
        entry = loadscsTxd_.FindByName(kFallbacks[i]);
        if (entry) break;
      }
    }
    if (!entry) entry = loadscsTxd_.FirstEntry();
    if (!entry) return whiteTexIdx_;
    if (!avoidName.empty() && entry->lowerName == avoidName) return -1;
    if (scene_->textures.size() >= PORT_BANNER_MAX_SCENE_TEXTURES) return whiteTexIdx_;

    PortBannerAssetTexture tex;
    bool usedPs2 = false;
    static const uint32_t kLoadsc0MosaicCrop[4] = {46u, 14u, 420u, 254u};
    static const uint32_t kArtWideCrop[4] = {0u, 10u, 512u, 272u};
    const uint32_t *cropBox =
        (entry->lowerName == "loadsc0") ? kLoadsc0MosaicCrop : kArtWideCrop;
    if (!loadscsTxd_.DecodeEntry(*entry, 512u, 256u, true, cropBox, &tex.width,
                                 &tex.height, &tex.rgba, &usedPs2)) {
      return whiteTexIdx_;
    }
    if (usedPs2) scene_->usedPs2Fallback = true;
    if (tex.width == 0 || tex.height == 0 ||
        tex.rgba.size() < static_cast<size_t>(tex.width) * tex.height * 4u) {
      return whiteTexIdx_;
    }
    if (tex.width != 512u || tex.height != 256u) {
      std::vector<uint8_t> resized;
      AreaScaleRgba(tex.rgba.data(), tex.width, tex.height, 0, 0, tex.width,
                    tex.height, 512u, 256u, &resized);
      tex.rgba.swap(resized);
      tex.width = 512u;
      tex.height = 256u;
    }
    for (size_t i = 3; i < tex.rgba.size(); i += 4) tex.rgba[i] = 255u;
    tex.name = "backdrop_" + entry->lowerName;
    tex.formatHint = PORT_BANNER_ASSET_TEX_ETC1;
    if (outPickedName) *outPickedName = entry->lowerName;
    int32_t texIdx = static_cast<int32_t>(scene_->textures.size());
    scene_->textures.push_back(tex);
    return texIdx;
  }

  bool AddBackdropCard(const char *const *frontNames,
                       size_t frontCount,
                       const char *const *backNames = NULL,
                       size_t backCount = 0) {
    std::string frontPicked;
    int32_t frontTexIdx =
        DecodeBackdropTexture(frontNames, frontCount, std::string(), &frontPicked);
    int32_t backTexIdx = frontTexIdx;
    if (backNames && backCount > 0) {
      int32_t cand = DecodeBackdropTexture(backNames, backCount, frontPicked, NULL);
      if (cand >= 0 && cand != whiteTexIdx_) backTexIdx = cand;
    }

    // Center the backdrop divider card at Z=0 so front (+Z) and back (-Z) scenes balance cleanly.
    const float hw = 11.4f;
    const float hh = 5.45f;
    const float cy = 1.45f;
    const float zFront = 0.14f;
    const float zBack = -0.14f;

    MatBucketKey frontKey = {frontTexIdx, false, false, true};
    size_t frontMesh = GetOrCreateMesh(frontKey, "backdrop_front", false);
    EmitQuad(frontMesh,
             MakeV(-hw, cy - hh, zFront, 246, 244, 240, 255, 0.0f, 0.0f),
             MakeV(hw, cy - hh, zFront, 246, 244, 240, 255, 1.0f, 0.0f),
             MakeV(hw, cy + hh, zFront, 255, 254, 250, 255, 1.0f, 1.0f),
             MakeV(-hw, cy + hh, zFront, 255, 254, 250, 255, 0.0f, 1.0f));

    MatBucketKey backKey = {backTexIdx, false, false, true};
    size_t backMesh = GetOrCreateMesh(backKey, "backdrop_back", false);
    EmitQuad(backMesh,
             MakeV(hw, cy - hh, zBack, 246, 244, 240, 255, 0.0f, 0.0f),
             MakeV(-hw, cy - hh, zBack, 246, 244, 240, 255, 1.0f, 0.0f),
             MakeV(-hw, cy + hh, zBack, 255, 254, 250, 255, 1.0f, 1.0f),
             MakeV(hw, cy + hh, zBack, 255, 254, 250, 255, 0.0f, 1.0f));

    // Sleek dark-gold border frame flush with the asphalt road base.
    MatBucketKey rimKey = {whiteTexIdx_, false, false, true};
    size_t rimMesh = GetOrCreateMesh(rimKey, "backdrop_frame", false);
    const float bw = hw + 0.24f;
    const float bh = hh + 0.24f;
    EmitBox(rimMesh, -bw, bw, cy + hh, cy + bh, zBack - 0.04f, zFront + 0.05f,
            172, 144, 78);
    EmitBox(rimMesh, -bw, bw, cy - bh, cy - hh, zBack - 0.04f, zFront + 0.05f,
            34, 32, 38);
    EmitBox(rimMesh, -bw, -hw, cy - hh, cy + hh, zBack - 0.04f, zFront + 0.05f,
            62, 56, 48);
    EmitBox(rimMesh, hw, bw, cy - hh, cy + hh, zBack - 0.04f, zFront + 0.05f,
            62, 56, 48);
    return frontTexIdx != whiteTexIdx_;
  }

  void AddGroundPlinth(bool turntable) {
    MatBucketKey key = {whiteTexIdx_, false, false, true};
    size_t meshIdx = GetOrCreateMesh(key, turntable ? "plinth" : "asphalt_road", !turntable);
    if (turntable) {
      // Two-sided showcase stage: front turntable oval (+Z) and back crew sidewalk (-Z).
      const int segs = 16;
      const float rTopX = 7.4f;
      const float rTopZ = 2.25f;
      const float rBotX = 7.8f;
      const float rBotZ = 2.50f;
      const float yTop = -3.75f;
      const float yBot = -4.30f;
      const float cz = 2.65f;
      for (int i = 0; i < segs; ++i) {
        float a0 = (2.0f * kPi * i) / segs;
        float a1 = (2.0f * kPi * (i + 1)) / segs;
        float c0 = cosf(a0), s0 = sinf(a0);
        float c1 = cosf(a1), s1 = sinf(a1);
        EmitTri(meshIdx,
                MakeV(0.0f, yTop, cz, 66, 66, 74, 255, 0.5f, 0.5f),
                MakeV(rTopX * c1, yTop, cz + rTopZ * s1, 48, 48, 56, 255, 0.5f, 0.5f),
                MakeV(rTopX * c0, yTop, cz + rTopZ * s0, 48, 48, 56, 255, 0.5f, 0.5f));
        EmitTri(meshIdx,
                MakeV(0.0f, yBot, cz, 26, 26, 32, 255, 0.5f, 0.5f),
                MakeV(rBotX * c0, yBot, cz + rBotZ * s0, 26, 26, 32, 255, 0.5f, 0.5f),
                MakeV(rBotX * c1, yBot, cz + rBotZ * s1, 26, 26, 32, 255, 0.5f, 0.5f));
        EmitQuad(meshIdx,
                 MakeV(rBotX * c0, yBot, cz + rBotZ * s0, 152, 118, 56, 255, 0.5f, 0.5f),
                 MakeV(rTopX * c0, yTop, cz + rTopZ * s0, 224, 186, 104, 255, 0.5f, 0.5f),
                 MakeV(rTopX * c1, yTop, cz + rTopZ * s1, 224, 186, 104, 255, 0.5f, 0.5f),
                 MakeV(rBotX * c1, yBot, cz + rBotZ * s1, 152, 118, 56, 255, 0.5f, 0.5f));
      }
      // Back-side crew stage behind the centered divider card.
      EmitBox(meshIdx, -11.6f, 11.6f, -4.28f, -3.85f, -4.75f, -0.15f, 68, 66, 64);
      EmitBox(meshIdx, -11.6f, 11.6f, -3.85f, -3.82f, -4.75f, -4.40f, 106, 102, 94);
      return;
    }

    // Subdivided two-sided street and crew sidewalk balanced around the Z=0 divider card.
    const float xMin = -11.6f, xMax = 11.6f;
    const float zMin = -4.75f, zMax = 5.05f;
    const float yTop = -3.85f, yBot = -4.28f;
    const int nx = 18;
    const int nz = 8;
    if (runningVerts_ + static_cast<uint32_t>((nx + 1) * (nz + 1)) <=
        PORT_BANNER_MAX_SCENE_VERTICES) {
      PortBannerAssetMesh &m = scene_->meshes[meshIdx];
      std::vector<Vec3> &norms = meshNormals_[meshIdx];
      uint16_t gridBase = static_cast<uint16_t>(m.vertices.size());
      for (int iz = 0; iz <= nz; ++iz) {
        float tz = static_cast<float>(iz) / static_cast<float>(nz);
        float z = zMin + (zMax - zMin) * tz;
        bool isBackSide = (z < -0.05f);
        uint8_t baseR = isBackSide ? 68u : 52u;
        uint8_t baseG = isBackSide ? 66u : 52u;
        uint8_t baseB = isBackSide ? 64u : 58u;
        for (int ix = 0; ix <= nx; ++ix) {
          float tx = static_cast<float>(ix) / static_cast<float>(nx);
          float x = xMin + (xMax - xMin) * tx;
          m.vertices.push_back(MakeV(x, yTop, z, baseR, baseG, baseB, 255, 0.5f, 0.5f));
          norms.push_back(Vec3Make(0.0f, 1.0f, 0.0f));
          ++runningVerts_;
        }
      }
      for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
          uint16_t a = static_cast<uint16_t>(gridBase + iz * (nx + 1) + ix);
          uint16_t b = static_cast<uint16_t>(a + 1u);
          uint16_t c = static_cast<uint16_t>(a + (nx + 1));
          uint16_t d = static_cast<uint16_t>(c + 1u);
          m.indices.push_back(a);
          m.indices.push_back(c);
          m.indices.push_back(d);
          m.indices.push_back(a);
          m.indices.push_back(d);
          m.indices.push_back(b);
        }
      }
    }

    // Solid road skirt, front and back sidewalks/curbs, and Los Santos dashed center line.
    EmitBox(meshIdx, xMin, xMax, yBot, yTop - 0.01f, zMin, zMax, 38, 38, 44);
    EmitBox(meshIdx, xMin, xMax, yTop, yTop + 0.03f, 4.70f, zMax, 96, 94, 90);
    EmitBox(meshIdx, xMin, xMax, yTop, yTop + 0.03f, zMin, -4.40f, 108, 104, 96);
    for (int i = -2; i <= 2; ++i) {
      float x0 = static_cast<float>(i) * 4.2f - 1.1f;
      EmitBox(meshIdx, x0, x0 + 2.2f, yTop, yTop + 0.02f, 2.45f, 2.80f,
              212, 182, 78);
    }
  }

  bool AddVehicle(const char *const *candidates,
                  size_t candCount,
                  RgbColor primaryRgb,
                  RgbColor secondaryRgb,
                  const Placement3D &placement) {
    for (size_t ci = 0; ci < candCount; ++ci) {
      std::string base = ToLowerAscii(candidates[ci]);
      std::vector<uint8_t> dffBytes;
      bool oversized = false;
      if (!img_.ReadEntry(base + ".dff", &dffBytes, kMaxImgEntryBytes,
                          &oversized)) {
        if (oversized) scene_->skippedModModels++;
        continue;
      }
      DffClump clump;
      if (!ParseDffClump(dffBytes.data(), dffBytes.size(), &clump)) {
        if (clump.oversizedMod) scene_->skippedModModels++;
        continue;
      }
      dffBytes.clear();
      dffBytes.shrink_to_fit();
      if (clump.usedPs2Native) scene_->usedPs2Fallback = true;

      std::vector<uint8_t> txdBytes;
      TxdReader modelTxd;
      bool txdOver = false;
      if (img_.ReadEntry(base + ".txd", &txdBytes, kMaxImgEntryBytes,
                         &txdOver)) {
        modelTxd.OpenMemory(txdBytes.data(), txdBytes.size());
      }

      std::vector<Mat4> frameWorld;
      ComputeFrameWorldMats(clump.frames, &frameWorld);

      int32_t wheelRfDummy = FindFrameByName(clump.frames, "wheel_rf_dummy");
      struct DrawInst {
        int32_t geomIdx;
        Mat4 worldMat;
      };
      std::vector<DrawInst> instances;
      std::vector<DrawInst> wheelTemplates;

      for (size_t ai = 0; ai < clump.atomics.size(); ++ai) {
        const DffAtomic &at = clump.atomics[ai];
        if (at.frameIndex < 0 ||
            static_cast<size_t>(at.frameIndex) >= clump.frames.size() ||
            at.geomIndex < 0 ||
            static_cast<size_t>(at.geomIndex) >= clump.geometries.size()) {
          continue;
        }
        if (clump.geometries[at.geomIndex].positions.empty() ||
            clump.geometries[at.geomIndex].triangles.empty()) {
          continue;
        }
        if (IsVehicleAtomicDropped(clump.frames, at.frameIndex)) continue;

        DrawInst inst;
        inst.geomIdx = at.geomIndex;
        inst.worldMat = frameWorld[at.frameIndex];
        instances.push_back(inst);

        if (wheelRfDummy >= 0 &&
            IsDescendantOf(clump.frames, at.frameIndex, wheelRfDummy)) {
          DrawInst tmpl;
          tmpl.geomIdx = at.geomIndex;
          tmpl.worldMat = Mat4Mul(frameWorld[at.frameIndex],
                                  Mat4InvertAffine(frameWorld[wheelRfDummy]));
          wheelTemplates.push_back(tmpl);
        }
      }

      // Clone the wheel_rf_dummy wheel atomic onto the remaining wheel dummies.
      if (wheelRfDummy >= 0 && !wheelTemplates.empty()) {
        struct WheelTarget {
          const char *name;
          bool flipLeft;
        };
        static const WheelTarget kTargets[5] = {
            {"wheel_lf_dummy", true},
            {"wheel_lb_dummy", true},
            {"wheel_rb_dummy", false},
            {"wheel_lm_dummy", true},
            {"wheel_rm_dummy", false}};
        Mat4 rot180Z = Mat4RotZ(180.0f);
        for (int ti = 0; ti < 5; ++ti) {
          int32_t tFrame = FindFrameByName(clump.frames, kTargets[ti].name);
          if (tFrame < 0) continue;
          bool alreadyHasAtomic = false;
          for (size_t ai = 0; ai < clump.atomics.size(); ++ai) {
            if (IsDescendantOf(clump.frames, clump.atomics[ai].frameIndex,
                               tFrame)) {
              alreadyHasAtomic = true;
              break;
            }
          }
          if (alreadyHasAtomic) continue;
          for (size_t wi = 0; wi < wheelTemplates.size(); ++wi) {
            DrawInst cloneInst;
            cloneInst.geomIdx = wheelTemplates[wi].geomIdx;
            Mat4 localWheel = kTargets[ti].flipLeft
                                  ? Mat4Mul(wheelTemplates[wi].worldMat, rot180Z)
                                  : wheelTemplates[wi].worldMat;
            cloneInst.worldMat = Mat4Mul(localWheel, frameWorld[tFrame]);
            instances.push_back(cloneInst);
          }
        }
      }

      if (instances.empty()) continue;

      // Center XY and align bottom Z so tires rest flush on the ground plane.
      float minX = 1e9f, maxX = -1e9f;
      float minY = 1e9f, maxY = -1e9f;
      float minZ = 1e9f;
      for (size_t ii = 0; ii < instances.size(); ++ii) {
        const DffGeometry &g = clump.geometries[instances[ii].geomIdx];
        for (size_t vi = 0; vi < g.positions.size(); ++vi) {
          Vec3 wp = Mat4TransformPoint(instances[ii].worldMat, g.positions[vi]);
          if (wp.x < minX) minX = wp.x;
          if (wp.x > maxX) maxX = wp.x;
          if (wp.y < minY) minY = wp.y;
          if (wp.y > maxY) maxY = wp.y;
          if (wp.z < minZ) minZ = wp.z;
        }
      }
      if (minZ > 1e8f) {
        minX = maxX = minY = maxY = minZ = 0.0f;
      }
      float midX = 0.5f * (minX + maxX);
      float midY = 0.5f * (minY + maxY);

      // Compute exact rotated Z bounds and nudge forward if any bumper nears the Z=+0.14 card.
      Placement3D safePl = placement;
      float minDioramaZ = 1e9f;
      for (size_t ii = 0; ii < instances.size(); ++ii) {
        Mat4 grounded = instances[ii].worldMat;
        grounded.p[0] -= midX;
        grounded.p[1] -= midY;
        grounded.p[2] -= minZ;
        const DffGeometry &g = clump.geometries[instances[ii].geomIdx];
        for (size_t vi = 0; vi < g.positions.size(); ++vi) {
          Vec3 wp = Mat4TransformPoint(grounded, g.positions[vi]);
          Vec3 dp = SaToDioramaPos(wp, safePl);
          if (dp.z < minDioramaZ) minDioramaZ = dp.z;
        }
      }
      const float kMinCarClearZ = 0.44f;
      if (minDioramaZ < kMinCarClearZ) {
        safePl.z += (kMinCarClearZ - minDioramaZ);
      }

      for (size_t ii = 0; ii < instances.size(); ++ii) {
        Mat4 grounded = instances[ii].worldMat;
        grounded.p[0] -= midX;
        grounded.p[1] -= midY;
        grounded.p[2] -= minZ;
        EmitGeometry(clump.geometries[instances[ii].geomIdx], grounded,
                     safePl, &modelTxd, base, true, primaryRgb, secondaryRgb, 1.0f);
      }
      // Cast warm headlight glows onto the front lamps and asphalt ahead of each car.
      Vec3 fwd = SaToDioramaDir(Vec3Make(0.0f, 1.0f, 0.0f), safePl.yawDeg);
      Vec3 right = SaToDioramaDir(Vec3Make(1.0f, 0.0f, 0.0f), safePl.yawDeg);
      float frontDist = 0.5f * (maxY - minY) * safePl.scale;
      float halfW = 0.34f * (maxX - minX) * safePl.scale;
      Vec3 lampL = Vec3Make(safePl.x + fwd.x * (frontDist + 0.08f) - right.x * halfW,
                            safePl.y + 0.88f,
                            safePl.z + fwd.z * (frontDist + 0.08f) - right.z * halfW);
      Vec3 lampR = Vec3Make(safePl.x + fwd.x * (frontDist + 0.08f) + right.x * halfW,
                            safePl.y + 0.88f,
                            safePl.z + fwd.z * (frontDist + 0.08f) + right.z * halfW);
      AddGlowOrb(lampL, 0.40f, 255, 240, 188, 195);
      AddGlowOrb(lampR, 0.40f, 255, 240, 188, 195);
      Vec3 headPos = Vec3Make(safePl.x + fwd.x * (frontDist + 0.45f),
                              safePl.y + 0.90f,
                              safePl.z + fwd.z * (frontDist + 0.45f));
      AddPointLight(headPos, 1.0f, 0.90f, 0.62f, 4.5f, 0.72f);
      return true;
    }
    return false;
  }

  bool AddPosedPedWithWeapon(const char *const *pedCandidates,
                             size_t pedCount,
                             const char *const *weaponCandidates,
                             size_t weaponCount,
                             PedPoseKind pose,
                             const Placement3D &placement,
                             bool emitMuzzleFlash = false,
                             float tracerLength = 3.2f,
                             ImgArchive *preferredImg = NULL) {
    for (size_t ci = 0; ci < pedCount; ++ci) {
      std::string base = ToLowerAscii(pedCandidates[ci]);
      ImgArchive *srcImg =
          (preferredImg && preferredImg->IsOpen() &&
           preferredImg->HasEntry(base + ".dff"))
              ? preferredImg
              : &img_;
      std::vector<uint8_t> dffBytes;
      bool oversized = false;
      if (!srcImg->ReadEntry(base + ".dff", &dffBytes, kMaxImgEntryBytes,
                             &oversized)) {
        if (oversized) scene_->skippedModModels++;
        continue;
      }
      DffClump clump;
      if (!ParseDffClump(dffBytes.data(), dffBytes.size(), &clump)) {
        if (clump.oversizedMod) scene_->skippedModModels++;
        continue;
      }
      dffBytes.clear();
      dffBytes.shrink_to_fit();
      if (clump.usedPs2Native) scene_->usedPs2Fallback = true;

      std::vector<uint8_t> txdBytes;
      TxdReader pedTxd;
      bool txdOver = false;
      if (srcImg->ReadEntry(base + ".txd", &txdBytes, kMaxImgEntryBytes,
                            &txdOver)) {
        pedTxd.OpenMemory(txdBytes.data(), txdBytes.size());
      }

      std::vector<Mat4> posedWorld;
      Mat4 rHandWorld = Mat4Identity();
      bool foundRHand = false;
      ComputePosedPedFrames(clump, pose, FindIfpPose(pose), &posedWorld,
                            &rHandWorld, &foundRHand);

      // Map RpSkin bone slots to FrameList indices via RpHAnim node IDs.
      std::vector<int32_t> boneToFrame(clump.hanimNodes.size(), -1);
      for (size_t bi = 0; bi < clump.hanimNodes.size(); ++bi) {
        int32_t nid = clump.hanimNodes[bi].nodeId;
        for (size_t fi = 0; fi < clump.frames.size(); ++fi) {
          if (clump.frames[fi].hanimNodeId == nid) {
            boneToFrame[bi] = static_cast<int32_t>(fi);
            break;
          }
        }
      }

      bool emittedAny = false;
      float minPedZ = 1e9f;
      struct BakedPedGeom {
        DffGeometry geom;
      };
      std::vector<BakedPedGeom> bakedGeoms;

      for (size_t ai = 0; ai < clump.atomics.size(); ++ai) {
        const DffAtomic &at = clump.atomics[ai];
        if (at.geomIndex < 0 ||
            static_cast<size_t>(at.geomIndex) >= clump.geometries.size()) {
          continue;
        }
        const DffGeometry &src = clump.geometries[at.geomIndex];
        if (src.positions.empty() || src.triangles.empty()) continue;

        BakedPedGeom baked;
        baked.geom = src;
        EnsureVertexNormals(baked.geom.positions, baked.geom.triangles,
                            &baked.geom.normals);

        if (src.hasSkin && !src.invBindMats.empty() && !boneToFrame.empty() &&
            src.skinBoneIndices.size() >= src.positions.size() &&
            src.skinBoneWeights.size() >= src.positions.size() * 4u) {
          size_t nb = src.invBindMats.size();
          std::vector<Mat4> skinMats(nb, Mat4Identity());
          for (size_t b = 0; b < nb; ++b) {
            if (b < boneToFrame.size() && boneToFrame[b] >= 0) {
              skinMats[b] =
                  Mat4Mul(src.invBindMats[b], posedWorld[boneToFrame[b]]);
            }
          }
          for (size_t vi = 0; vi < src.positions.size(); ++vi) {
            uint32_t packed = src.skinBoneIndices[vi];
            Vec3 pSum = Vec3Make(0.0f, 0.0f, 0.0f);
            Vec3 nSum = Vec3Make(0.0f, 0.0f, 0.0f);
            float wSum = 0.0f;
            for (uint32_t j = 0; j < 4u; ++j) {
              float w = src.skinBoneWeights[vi * 4u + j];
              if (!std::isfinite(w) || w <= 0.0001f) continue;
              uint32_t b = (packed >> (j * 8u)) & 0xFFu;
              if (b >= nb) b = 0u;
              Vec3 tp = Mat4TransformPoint(skinMats[b], src.positions[vi]);
              Vec3 tn = Mat4TransformDir(skinMats[b], baked.geom.normals[vi]);
              pSum.x += tp.x * w;
              pSum.y += tp.y * w;
              pSum.z += tp.z * w;
              nSum.x += tn.x * w;
              nSum.y += tn.y * w;
              nSum.z += tn.z * w;
              wSum += w;
            }
            if (std::isfinite(wSum) && wSum > 0.001f &&
                std::isfinite(pSum.x) && std::isfinite(pSum.y) &&
                std::isfinite(pSum.z)) {
              float invW = 1.0f / wSum;
              Vec3 outP = Vec3Make(pSum.x * invW, pSum.y * invW, pSum.z * invW);
              if (std::isfinite(outP.x) && std::isfinite(outP.y) &&
                  std::isfinite(outP.z)) {
                baked.geom.positions[vi] = outP;
                baked.geom.normals[vi] =
                    (std::isfinite(nSum.x) && std::isfinite(nSum.y) &&
                     std::isfinite(nSum.z))
                        ? Vec3Normalize(nSum)
                        : Vec3Make(0.0f, 0.0f, 1.0f);
              }
            }
          }
        } else {
          Mat4 rigid = (at.frameIndex >= 0 &&
                        static_cast<size_t>(at.frameIndex) < posedWorld.size())
                           ? posedWorld[at.frameIndex]
                           : Mat4Identity();
          for (size_t vi = 0; vi < baked.geom.positions.size(); ++vi) {
            baked.geom.positions[vi] =
                Mat4TransformPoint(rigid, baked.geom.positions[vi]);
            baked.geom.normals[vi] = Vec3Normalize(
                Mat4TransformDir(rigid, baked.geom.normals[vi]));
          }
        }

        for (size_t vi = 0; vi < baked.geom.positions.size(); ++vi) {
          if (baked.geom.positions[vi].z < minPedZ) {
            minPedZ = baked.geom.positions[vi].z;
          }
        }
        bakedGeoms.push_back(baked);
        emittedAny = true;
      }

      if (!emittedAny) continue;
      if (minPedZ > 1e8f) minPedZ = 0.0f;

      float lightZSign = (placement.z < 0.0f) ? -1.0f : 1.0f;
      Mat4 groundShift = Mat4Identity();
      groundShift.p[2] = -minPedZ;
      for (size_t bi = 0; bi < bakedGeoms.size(); ++bi) {
        EmitGeometry(bakedGeoms[bi].geom, groundShift, placement, &pedTxd, base,
                     false, RgbMake(255, 255, 255), RgbMake(255, 255, 255), lightZSign,
                     true);
      }

      // Attach weapon DFF to bone 24 (R Hand) world transform, dropping gunflash.
      if (foundRHand && weaponCandidates && weaponCount > 0) {
        Mat4 groundedHand = rHandWorld;
        groundedHand.p[2] -= minPedZ;
        Vec3 muzzlePos = Vec3Make(0.0f, 0.0f, 0.0f);
        bool haveMuzzle = AttachWeapon(weaponCandidates, weaponCount,
                                       groundedHand, placement, &muzzlePos);
        if (emitMuzzleFlash && haveMuzzle) {
          Vec3 aimDir = SaToDioramaDir(Vec3Make(0.0f, 1.0f, 0.0f),
                                       placement.yawDeg);
          AddMuzzleFlashAndTracer(muzzlePos, aimDir, tracerLength);
        }
      }
      return true;
    }
    return false;
  }

  bool AddBuffedCj(const Placement3D &placement, PedPoseKind pose) {
    if (!playerImg_.IsOpen()) return false;

    auto decodePlayerTex = [&](const char *txdFile, const char *preferName,
                               uint16_t maxDim, uint16_t *outW, uint16_t *outH,
                               std::vector<uint8_t> *outRgba) -> bool {
      std::vector<uint8_t> raw;
      bool over = false;
      if (!playerImg_.ReadEntry(txdFile, &raw, kMaxImgEntryBytes, &over)) {
        return false;
      }
      TxdReader tr;
      if (!tr.OpenMemory(raw.data(), raw.size())) return false;
      const TxdEntryRef *entry =
          (preferName && preferName[0]) ? tr.FindByName(ToLowerAscii(preferName)) : NULL;
      if (!entry) entry = tr.FirstEntry();
      if (!entry) return false;
      bool usedPs2 = false;
      if (!tr.DecodeEntry(*entry, maxDim, maxDim, false, NULL, outW, outH, outRgba,
                          &usedPs2)) {
        return false;
      }
      if (usedPs2) scene_->usedPs2Fallback = true;
      return true;
    };

    // Assemble muscular ripped CJ outfit textures into one 256x128 ETC1 atlas.
    uint16_t torsoW = 0, torsoH = 0;
    std::vector<uint8_t> torsoRgba;
    if (!decodePlayerTex("player_torso.txd", "torso_ripped", 128u, &torsoW, &torsoH,
                         &torsoRgba)) {
      return false;
    }
    uint16_t vestW = 0, vestH = 0;
    std::vector<uint8_t> vestRgba;
    if (decodePlayerTex("vestblack.txd", NULL, 128u, &vestW, &vestH, &vestRgba)) {
      CompositeRgbaOver(&torsoRgba, torsoW, torsoH, vestRgba, vestW, vestH);
    }

    uint16_t legsW = 0, legsH = 0;
    std::vector<uint8_t> legsRgba;
    if (!decodePlayerTex("player_legs.txd", "legs_ripped", 128u, &legsW, &legsH,
                         &legsRgba)) {
      return false;
    }
    uint16_t pantsW = 0, pantsH = 0;
    std::vector<uint8_t> pantsRgba;
    if (decodePlayerTex("denimsgang.txd", NULL, 128u, &pantsW, &pantsH, &pantsRgba) ||
        decodePlayerTex("suit1trgang.txd", NULL, 128u, &pantsW, &pantsH, &pantsRgba) ||
        decodePlayerTex("worktrcamogrn.txd", NULL, 128u, &pantsW, &pantsH, &pantsRgba)) {
      CompositeRgbaOver(&legsRgba, legsW, legsH, pantsRgba, pantsW, pantsH);
    }

    uint16_t headW = 0, headH = 0;
    std::vector<uint8_t> headRgba;
    const char *headDffName = "groovecut.dff";
    if (!decodePlayerTex("groovecut.txd", NULL, 64u, &headW, &headH, &headRgba)) {
      headDffName = "head.dff";
      if (!decodePlayerTex("highfade.txd", NULL, 64u, &headW, &headH, &headRgba) &&
          !decodePlayerTex("head.txd", NULL, 64u, &headW, &headH, &headRgba)) {
        return false;
      }
    }

    uint16_t shoeW = 0, shoeH = 0;
    std::vector<uint8_t> shoeRgba;
    if (!decodePlayerTex("sneakerbincgang.txd", NULL, 64u, &shoeW, &shoeH, &shoeRgba) &&
        !decodePlayerTex("sneakerbincblk.txd", NULL, 64u, &shoeW, &shoeH, &shoeRgba)) {
      shoeW = 16u;
      shoeH = 16u;
      shoeRgba.assign(16u * 16u * 4u, 64u);
    }

    const uint16_t kAtlasW = 256u;
    const uint16_t kAtlasH = 128u;
    std::vector<uint8_t> atlasRgba(static_cast<size_t>(kAtlasW) * kAtlasH * 4u, 255u);
    BlitRgbaRect(&atlasRgba, kAtlasW, 0u, 0u, 128u, 128u, torsoRgba.data(), torsoW, torsoH);
    BlitRgbaRect(&atlasRgba, kAtlasW, 128u, 0u, 64u, 128u, legsRgba.data(), legsW, legsH);
    BlitRgbaRect(&atlasRgba, kAtlasW, 192u, 0u, 64u, 64u, headRgba.data(), headW, headH);
    BlitRgbaRect(&atlasRgba, kAtlasW, 192u, 64u, 64u, 64u, shoeRgba.data(), shoeW, shoeH);
    for (size_t i = 3u; i < atlasRgba.size(); i += 4u) atlasRgba[i] = 255u;
    LiftPedTextureBrightness(&atlasRgba);

    const size_t savedTexCount = scene_->textures.size();
    int32_t cjAtlasTexIdx = whiteTexIdx_;
    if (scene_->textures.size() < PORT_BANNER_MAX_SCENE_TEXTURES) {
      PortBannerAssetTexture tex;
      tex.name = "cj_atlas";
      tex.width = kAtlasW;
      tex.height = kAtlasH;
      tex.rgba.swap(atlasRgba);
      tex.formatHint = PORT_BANNER_ASSET_TEX_ETC1;
      cjAtlasTexIdx = static_cast<int32_t>(scene_->textures.size());
      scene_->textures.push_back(tex);
    }

    int32_t dogtagTexIdx = -1;
    uint16_t dogW = 0, dogH = 0;
    std::vector<uint8_t> dogRgba;
    if (scene_->textures.size() < PORT_BANNER_MAX_SCENE_TEXTURES &&
        decodePlayerTex("dogtag.txd", NULL, 32u, &dogW, &dogH, &dogRgba)) {
      PortBannerAssetTexture tex;
      tex.name = "cj_dogtag";
      tex.width = dogW;
      tex.height = dogH;
      tex.rgba.swap(dogRgba);
      tex.formatHint = PORT_BANNER_ASSET_TEX_RGBA4;
      dogtagTexIdx = static_cast<int32_t>(scene_->textures.size());
      scene_->textures.push_back(tex);
    }

    // Load torso DFF first to drive the shared 37-bone RpHAnim skeleton pose.
    std::vector<uint8_t> vestDff;
    bool over = false;
    if (!playerImg_.ReadEntry("vest.dff", &vestDff, kMaxImgEntryBytes, &over)) {
      scene_->textures.resize(savedTexCount);
      return false;
    }
    DffClump skelClump;
    if (!ParseDffClumpNamed(vestDff.data(), vestDff.size(), "Ripped", &skelClump)) {
      scene_->textures.resize(savedTexCount);
      return false;
    }
    std::vector<uint8_t>().swap(vestDff);
    std::vector<Mat4> posedWorld;
    Mat4 rHandWorld = Mat4Identity();
    bool foundRHand = false;
    ComputePosedPedFrames(skelClump, pose, FindIfpPose(pose), &posedWorld,
                          &rHandWorld, &foundRHand);

    struct CjPartSpec {
      const char *dffName;
      const char *fallbackDff;
      uint16_t rectX, rectY, rectW, rectH;
      bool isDogtag;
    };
    const CjPartSpec parts[6] = {
        {"vest.dff", "torso.dff", 0u, 0u, 128u, 128u, false},
        {"hands.dff", NULL, 0u, 0u, 128u, 128u, false},
        {"jeans.dff", "suit1tr.dff", 128u, 0u, 64u, 128u, false},
        {headDffName, "head.dff", 192u, 0u, 64u, 64u, false},
        {"sneaker.dff", NULL, 192u, 64u, 64u, 64u, false},
        {"neck.dff", "neck2.dff", 0u, 0u, 32u, 32u, true},
    };

    struct BakedCjPart {
      DffGeometry geom;
      uint16_t rectX, rectY, rectW, rectH;
      bool isDogtag;
    };
    std::vector<BakedCjPart> bakedParts;
    float minPedZ = 1e9f;

    for (int pi = 0; pi < 6; ++pi) {
      if (parts[pi].isDogtag && dogtagTexIdx < 0) continue;
      std::vector<uint8_t> raw;
      bool partOver = false;
      if (!playerImg_.ReadEntry(parts[pi].dffName, &raw, kMaxImgEntryBytes, &partOver)) {
        if (!parts[pi].fallbackDff ||
            !playerImg_.ReadEntry(parts[pi].fallbackDff, &raw, kMaxImgEntryBytes, &partOver)) {
          continue;
        }
      }
      DffClump partClump;
      if (!ParseDffClumpNamed(raw.data(), raw.size(), "Ripped", &partClump)) continue;
      if (partClump.usedPs2Native) scene_->usedPs2Fallback = true;

      // Map this part's RpSkin bone slots onto the shared posed CJ skeleton by RpHAnim node ID.
      std::vector<int32_t> boneToFrame(partClump.hanimNodes.size(), -1);
      for (size_t bi = 0; bi < partClump.hanimNodes.size(); ++bi) {
        int32_t nid = partClump.hanimNodes[bi].nodeId;
        for (size_t fi = 0; fi < skelClump.frames.size(); ++fi) {
          if (skelClump.frames[fi].hanimNodeId == nid) {
            boneToFrame[bi] = static_cast<int32_t>(fi);
            break;
          }
        }
      }

      for (size_t ai = 0; ai < partClump.atomics.size(); ++ai) {
        const DffAtomic &at = partClump.atomics[ai];
        if (at.geomIndex < 0 ||
            static_cast<size_t>(at.geomIndex) >= partClump.geometries.size()) {
          continue;
        }
        const DffGeometry &src = partClump.geometries[at.geomIndex];
        if (src.positions.empty() || src.triangles.empty()) continue;

        BakedCjPart baked;
        baked.geom = src;
        baked.rectX = parts[pi].rectX;
        baked.rectY = parts[pi].rectY;
        baked.rectW = parts[pi].rectW;
        baked.rectH = parts[pi].rectH;
        baked.isDogtag = parts[pi].isDogtag;
        EnsureVertexNormals(baked.geom.positions, baked.geom.triangles, &baked.geom.normals);

        if (src.hasSkin && !src.invBindMats.empty() && !boneToFrame.empty() &&
            src.skinBoneIndices.size() >= src.positions.size() &&
            src.skinBoneWeights.size() >= src.positions.size() * 4u) {
          size_t nb = src.invBindMats.size();
          std::vector<Mat4> skinMats(nb, Mat4Identity());
          for (size_t b = 0; b < nb; ++b) {
            if (b < boneToFrame.size() && boneToFrame[b] >= 0) {
              skinMats[b] = Mat4Mul(src.invBindMats[b], posedWorld[boneToFrame[b]]);
            }
          }
          for (size_t vi = 0; vi < src.positions.size(); ++vi) {
            uint32_t packed = src.skinBoneIndices[vi];
            Vec3 pSum = Vec3Make(0.0f, 0.0f, 0.0f);
            Vec3 nSum = Vec3Make(0.0f, 0.0f, 0.0f);
            float wSum = 0.0f;
            for (uint32_t j = 0; j < 4u; ++j) {
              float w = src.skinBoneWeights[vi * 4u + j];
              if (!std::isfinite(w) || w <= 0.0001f) continue;
              uint32_t b = (packed >> (j * 8u)) & 0xFFu;
              if (b >= nb) b = 0u;
              Vec3 tp = Mat4TransformPoint(skinMats[b], src.positions[vi]);
              Vec3 tn = Mat4TransformDir(skinMats[b], baked.geom.normals[vi]);
              pSum.x += tp.x * w;
              pSum.y += tp.y * w;
              pSum.z += tp.z * w;
              nSum.x += tn.x * w;
              nSum.y += tn.y * w;
              nSum.z += tn.z * w;
              wSum += w;
            }
            if (std::isfinite(wSum) && wSum > 0.001f &&
                std::isfinite(pSum.x) && std::isfinite(pSum.y) &&
                std::isfinite(pSum.z)) {
              float invW = 1.0f / wSum;
              Vec3 outP = Vec3Make(pSum.x * invW, pSum.y * invW, pSum.z * invW);
              if (std::isfinite(outP.x) && std::isfinite(outP.y) &&
                  std::isfinite(outP.z)) {
                baked.geom.positions[vi] = outP;
                baked.geom.normals[vi] =
                    (std::isfinite(nSum.x) && std::isfinite(nSum.y) &&
                     std::isfinite(nSum.z))
                        ? Vec3Normalize(nSum)
                        : Vec3Make(0.0f, 0.0f, 1.0f);
              }
            }
          }
        }
        for (size_t vi = 0; vi < baked.geom.positions.size(); ++vi) {
          if (baked.geom.positions[vi].z < minPedZ) minPedZ = baked.geom.positions[vi].z;
        }
        bakedParts.push_back(baked);
      }
    }

    if (bakedParts.empty()) {
      scene_->textures.resize(savedTexCount);
      return false;
    }
    if (minPedZ > 1e8f) minPedZ = 0.0f;

    const float lightZSign = (placement.z < 0.0f) ? -1.0f : 1.0f;
    Mat4 groundShift = Mat4Identity();
    groundShift.p[2] = -minPedZ;

    for (size_t bi = 0; bi < bakedParts.size(); ++bi) {
      const BakedCjPart &bp = bakedParts[bi];
      const DffGeometry &geom = bp.geom;
      const int32_t texIdx = bp.isDogtag ? dogtagTexIdx : cjAtlasTexIdx;
      const bool translucent = bp.isDogtag;
      const bool doubleSided = bp.isDogtag;
      const bool clampUv = !bp.isDogtag;
      MatBucketKey key = {texIdx, translucent, doubleSided, clampUv};
      size_t meshIdx = GetOrCreateMesh(key, bp.isDogtag ? "cj_dogtag" : "cj_body");
      PortBannerAssetMesh &dstMesh = scene_->meshes[meshIdx];

      std::vector<int32_t> remap(geom.positions.size(), -1);
      bool hasUv = (geom.uvs.size() == geom.positions.size() * 2u);
      for (size_t ti = 0; ti < geom.triangles.size(); ++ti) {
        const DffTri &tri = geom.triangles[ti];
        if (tri.v0 >= geom.positions.size() || tri.v1 >= geom.positions.size() ||
            tri.v2 >= geom.positions.size()) {
          continue;
        }
        uint16_t srcIdx[3] = {tri.v0, tri.v1, tri.v2};
        uint16_t outIdx[3] = {0, 0, 0};
        bool capHit = false;
        for (int c = 0; c < 3; ++c) {
          uint16_t sv = srcIdx[c];
          if (remap[sv] < 0) {
            if (runningVerts_ >= PORT_BANNER_MAX_SCENE_VERTICES ||
                dstMesh.vertices.size() >= 65530u) {
              capHit = true;
              break;
            }
            Vec3 saPos = Mat4TransformPoint(groundShift, geom.positions[sv]);
            Vec3 saNrm = Vec3Normalize(geom.normals[sv]);
            Vec3 p3 = SaToDioramaPos(saPos, placement);
            Vec3 n3 = SaToDioramaDir(saNrm, placement.yawDeg);
            PortBannerAssetVertex vtx;
            vtx.x = p3.x;
            vtx.y = p3.y;
            vtx.z = p3.z;
            BakeLitVertexColor(n3, 255u, 255u, 255u, 255u, false, lightZSign,
                               &vtx.r, &vtx.g, &vtx.b, &vtx.a);
            float uRw = hasUv ? geom.uvs[sv * 2u + 0u] : 0.5f;
            float vRw = hasUv ? geom.uvs[sv * 2u + 1u] : 0.5f;
            if (bp.isDogtag) {
              vtx.u = uRw;
              vtx.v = 1.0f - vRw;
            } else {
              float uc = ClampF(uRw, 0.0f, 1.0f);
              float vc = ClampF(vRw, 0.0f, 1.0f);
              float au = (static_cast<float>(bp.rectX) + 0.5f +
                          uc * static_cast<float>(bp.rectW - 1u)) /
                         static_cast<float>(kAtlasW);
              float avTop = (static_cast<float>(bp.rectY) + 0.5f +
                             vc * static_cast<float>(bp.rectH - 1u)) /
                            static_cast<float>(kAtlasH);
              vtx.u = au;
              vtx.v = 1.0f - avTop;
            }
            remap[sv] = static_cast<int32_t>(dstMesh.vertices.size());
            dstMesh.vertices.push_back(vtx);
            meshNormals_[meshIdx].push_back(n3);
            ++runningVerts_;
          }
          outIdx[c] = static_cast<uint16_t>(remap[sv]);
        }
        if (capHit) break;
        dstMesh.indices.push_back(outIdx[0]);
        dstMesh.indices.push_back(outIdx[1]);
        dstMesh.indices.push_back(outIdx[2]);
      }
    }
    return true;
  }

  void AddFrontShootoutLights(float groundY) {
    // Balanced viewer-facing fill lights illuminate outer shooters without washing out cars or flashes.
    AddPointLight(Vec3Make(-8.2f, groundY + 4.4f, 7.8f), 0.94f, 0.98f, 1.00f, 9.6f, 0.62f);
    AddPointLight(Vec3Make(8.2f, groundY + 4.4f, 7.8f), 0.98f, 0.95f, 1.00f, 9.6f, 0.62f);
    AddPointLight(Vec3Make(0.0f, groundY + 4.6f, 8.2f), 1.00f, 0.97f, 0.92f, 10.5f, 0.36f);
  }

  bool AddBackCrewPortrait(float groundY) {
    bool any = false;
    if (IsCancelled()) return false;
    // Yaw 0 deg maps ped +Y_sa forward to -Z_3ds so the crew faces the back viewer directly.
    Placement3D cjPl = {-0.45f, groundY, -3.85f, 0.0f, 3.22f};
    any |= AddBuffedCj(cjPl, kPoseCjCrossed);
    if (IsCancelled()) return false;

    static const char *const kCesar[] = {"cesar"};
    static const char *const kSweet[] = {"sweet"};
    static const char *const kKendl[] = {"kendl"};
    static const char *const kWoozie[] = {"wuzimu"};
    static const char *const kTruth[] = {"truth"};

    // Flank CJ symmetrically with Cesar and Sweet, plus cutscene Kendl, Woozie, and The Truth.
    Placement3D cesarPl = {2.35f, groundY, -2.95f, 6.0f, 3.04f};
    any |= AddPosedPedWithWeapon(kCesar, 1, NULL, 0, kPoseRelaxedHip, cesarPl, false, 0.0f);
    if (IsCancelled()) return false;
    Placement3D sweetPl = {-3.45f, groundY, -2.95f, -6.0f, 3.08f};
    any |= AddPosedPedWithWeapon(kSweet, 1, NULL, 0, kPoseRelaxedStand, sweetPl, false, 0.0f);
    if (IsCancelled()) return false;
    static const char *const kCsKendl[] = {"cskendl"};
    Placement3D kendlPl = {5.15f, groundY, -2.20f, 10.0f, 2.98f};
    bool addedKendl = false;
    if (cutsceneImg_.IsOpen() && cutsceneImg_.HasEntry("cskendl.dff")) {
      addedKendl = AddPosedPedWithWeapon(kCsKendl, 1, NULL, 0, kPoseRelaxedHipL,
                                         kendlPl, false, 0.0f, &cutsceneImg_);
    }
    if (!addedKendl && !IsCancelled()) {
      addedKendl = AddPosedPedWithWeapon(kKendl, 1, NULL, 0, kPoseRelaxedHipL,
                                         kendlPl, false, 0.0f);
    }
    any |= addedKendl;
    if (IsCancelled()) return false;
    Placement3D wooziePl = {-6.55f, groundY, -2.20f, -12.0f, 3.04f};
    any |= AddPosedPedWithWeapon(kWoozie, 1, NULL, 0, kPoseRelaxedCalm, wooziePl, false, 0.0f);
    if (IsCancelled()) return false;
    Placement3D truthPl = {7.85f, groundY, -1.65f, 14.0f, 3.02f};
    any |= AddPosedPedWithWeapon(kTruth, 1, NULL, 0, kPoseRelaxedTruth, truthPl, false, 0.0f);

    if (any) {
      // Bright dual-key portrait spotlights keep every crew member's face and outfit unmistakable.
      AddPointLight(Vec3Make(4.0f, groundY + 4.8f, -6.5f), 1.0f, 0.94f, 0.84f, 13.5f, 0.68f);
      AddPointLight(Vec3Make(-4.0f, groundY + 4.8f, -6.5f), 0.92f, 0.95f, 1.0f, 13.5f, 0.62f);
      AddPointLight(Vec3Make(0.0f, groundY + 4.2f, -7.2f), 1.0f, 0.96f, 0.88f, 12.0f, 0.45f);
    }
    return any;
  }

  void Finalize() {
    if (IsCancelled()) return;
    // Second-pass baked point lighting applies gunfire flashes and headlights across all meshes.
    if (!pointLights_.empty()) {
      for (size_t mi = 0; mi < scene_->meshes.size(); ++mi) {
        if (IsCancelled()) return;
        if (mi >= meshReceiveLights_.size() || !meshReceiveLights_[mi]) continue;
        PortBannerAssetMesh &m = scene_->meshes[mi];
        const std::vector<Vec3> &norms = meshNormals_[mi];
        for (size_t vi = 0; vi < m.vertices.size(); ++vi) {
          PortBannerAssetVertex &v = m.vertices[vi];
          Vec3 vPos = Vec3Make(v.x, v.y, v.z);
          Vec3 vNrm = (vi < norms.size()) ? norms[vi] : Vec3Make(0.0f, 1.0f, 0.0f);
          float addR = 0.0f, addG = 0.0f, addB = 0.0f;
          for (size_t li = 0; li < pointLights_.size(); ++li) {
            const ScenePointLight &pl = pointLights_[li];
            if ((pl.pos.z > 0.14f && vPos.z < -0.14f) ||
                (pl.pos.z < -0.14f && vPos.z > 0.14f)) {
              continue;
            }
            Vec3 delta = Vec3Sub(pl.pos, vPos);
            float distSq = Vec3Dot(delta, delta);
            if (distSq >= pl.radius * pl.radius) continue;
            float dist = sqrtf(distSq);
            float atten = 1.0f - (dist / pl.radius);
            atten *= atten;
            Vec3 toLight = (dist > 0.001f)
                               ? Vec3Make(delta.x / dist, delta.y / dist, delta.z / dist)
                               : Vec3Make(0.0f, 1.0f, 0.0f);
            float wrap = 0.42f + 0.58f * ClampF(Vec3Dot(vNrm, toLight), 0.0f, 1.0f);
            float contrib = atten * wrap * pl.intensity;
            addR += 225.0f * pl.r * contrib;
            addG += 225.0f * pl.g * contrib;
            addB += 225.0f * pl.b * contrib;
          }
          if (addR > 0.5f || addG > 0.5f || addB > 0.5f) {
            // Modulate gunfire and headlight bounce by surface color so dark paint keeps its hue.
            float albR = 0.24f + 0.76f * (static_cast<float>(v.r) / 255.0f);
            float albG = 0.24f + 0.76f * (static_cast<float>(v.g) / 255.0f);
            float albB = 0.24f + 0.76f * (static_cast<float>(v.b) / 255.0f);
            v.r = FloatToU8(static_cast<float>(v.r) + addR * albR);
            v.g = FloatToU8(static_cast<float>(v.g) + addG * albG);
            v.b = FloatToU8(static_cast<float>(v.b) + addB * albB);
          }
        }
      }
    }

    // Reorder meshes so opaque surfaces render ahead of translucent glass/flashes/tracers.
    std::vector<PortBannerAssetMesh> opaqueMeshes;
    std::vector<PortBannerAssetMesh> alphaMeshes;
    for (size_t i = 0; i < scene_->meshes.size(); ++i) {
      if (scene_->meshes[i].indices.empty()) continue;
      int32_t mIdx = scene_->meshes[i].materialIndex;
      bool isTrans =
          (mIdx >= 0 && static_cast<size_t>(mIdx) < scene_->materials.size())
              ? scene_->materials[mIdx].translucent
              : false;
      if (isTrans) {
        alphaMeshes.push_back(scene_->meshes[i]);
      } else {
        opaqueMeshes.push_back(scene_->meshes[i]);
      }
    }
    scene_->meshes.clear();
    scene_->meshes.insert(scene_->meshes.end(), opaqueMeshes.begin(),
                          opaqueMeshes.end());
    scene_->meshes.insert(scene_->meshes.end(), alphaMeshes.begin(),
                          alphaMeshes.end());

    // Weld quantized vertices per mesh to collapse PS2 strip duplicates and hard-edge seams.
    for (size_t i = 0; i < scene_->meshes.size(); ++i) {
      if (IsCancelled()) return;
      PortBannerAssetMesh &m = scene_->meshes[i];
      if (m.vertices.size() < 4u || m.indices.empty()) continue;
      struct WeldKey {
        int32_t px, py, pz, pu, pv;
        uint32_t rgba;
        bool operator<(const WeldKey &o) const {
          if (px != o.px) return px < o.px;
          if (py != o.py) return py < o.py;
          if (pz != o.pz) return pz < o.pz;
          if (pu != o.pu) return pu < o.pu;
          if (pv != o.pv) return pv < o.pv;
          return rgba < o.rgba;
        }
      };
      std::map<WeldKey, uint16_t> lut;
      std::vector<PortBannerAssetVertex> newVerts;
      newVerts.reserve(m.vertices.size());
      std::vector<uint16_t> remap(m.vertices.size(), 0u);
      for (size_t vi = 0; vi < m.vertices.size(); ++vi) {
        if ((vi & 255u) == 0u && IsCancelled()) return;
        const PortBannerAssetVertex &v = m.vertices[vi];
        WeldKey k;
        k.px = FloatToInt32Clamped(v.x, 128.0f);
        k.py = FloatToInt32Clamped(v.y, 128.0f);
        k.pz = FloatToInt32Clamped(v.z, 128.0f);
        k.pu = FloatToInt32Clamped(v.u, 256.0f);
        k.pv = FloatToInt32Clamped(v.v, 256.0f);
        k.rgba = static_cast<uint32_t>(v.r >> 3) | (static_cast<uint32_t>(v.g >> 3) << 8) |
                 (static_cast<uint32_t>(v.b >> 3) << 16) | (static_cast<uint32_t>(v.a >> 3) << 24);
        std::map<WeldKey, uint16_t>::const_iterator it = lut.find(k);
        if (it != lut.end()) {
          remap[vi] = it->second;
        } else {
          uint16_t ni = static_cast<uint16_t>(newVerts.size());
          lut[k] = ni;
          newVerts.push_back(v);
          remap[vi] = ni;
        }
      }
      if (newVerts.size() < m.vertices.size()) {
        std::vector<uint16_t> newIndices;
        newIndices.reserve(m.indices.size());
        for (size_t ii = 0; ii + 2u < m.indices.size(); ii += 3u) {
          if ((ii & 767u) == 0u && IsCancelled()) return;
          uint16_t a = remap[m.indices[ii + 0u]];
          uint16_t b = remap[m.indices[ii + 1u]];
          uint16_t c = remap[m.indices[ii + 2u]];
          if (a == b || b == c || a == c) continue;
          newIndices.push_back(a);
          newIndices.push_back(b);
          newIndices.push_back(c);
        }
        m.indices.swap(newIndices);
        m.vertices.swap(newVerts);
      }
    }

    scene_->totalVertices = 0;
    scene_->totalTriangles = 0;
    for (size_t i = 0; i < scene_->meshes.size(); ++i) {
      PortBannerAssetMesh &m = scene_->meshes[i];
      scene_->totalVertices += static_cast<uint32_t>(m.vertices.size());
      scene_->totalTriangles += static_cast<uint32_t>(m.indices.size() / 3u);
      ComputeMeshBbox(&m);
    }

    // Step down vehicle and weapon textures first so backdrop, CJ, and crew faces stay sharp.
    scene_->estimatedCgfxBytes = PortBannerEstimateCgfxBytes(*scene_);
    while (scene_->estimatedCgfxBytes > PORT_BANNER_CGFX_TARGET_BYTES) {
      if (IsCancelled()) return;
      int bestIdx = -1;
      uint32_t bestScore = 0;
      for (size_t i = 0; i < scene_->textures.size(); ++i) {
        const PortBannerAssetTexture &t = scene_->textures[i];
        if (t.width <= 16u && t.height <= 16u) continue;
        if (StartsWithNoCase(t.name, "fx_") || t.name == "cj_dogtag") continue;
        bool isBackdrop = StartsWithNoCase(t.name, "backdrop_");
        if (isBackdrop && t.width <= 256u && t.height <= 128u) continue;
        bool isCj = (t.name == "cj_atlas");
        if (isCj && t.width <= 128u && t.height <= 64u) continue;
        size_t colon = t.name.find(':');
        bool isPed = (colon != std::string::npos &&
                      !StartsWithNoCase(t.name, "vehicle:") &&
                      !StartsWithNoCase(t.name, "greenwoo:") &&
                      !StartsWithNoCase(t.name, "voodoo:") &&
                      !StartsWithNoCase(t.name, "copcar") &&
                      !StartsWithNoCase(t.name, "savanna:") &&
                      !StartsWithNoCase(t.name, "ak47:") &&
                      !StartsWithNoCase(t.name, "micro_uzi:") &&
                      !StartsWithNoCase(t.name, "tec9:") &&
                      !StartsWithNoCase(t.name, "colt45:") &&
                      !StartsWithNoCase(t.name, "chromegun:"));
        uint32_t bytes = (t.formatHint == PORT_BANNER_ASSET_TEX_ETC1)
                             ? (static_cast<uint32_t>(t.width) * t.height / 2u)
                             : (static_cast<uint32_t>(t.width) * t.height *
                                ((t.formatHint == PORT_BANNER_ASSET_TEX_RGB8) ? 3u : 2u));
        uint32_t score = bytes;
        if (isCj) {
          score = bytes / 64u;
        } else if (isBackdrop) {
          score = (t.width > 256u || t.height > 128u) ? (bytes / 12u) : (bytes / 128u);
        } else if (isPed) {
          // Keep crew and shooter faces at 64x64 before shrinking backdrops below 256x128.
          score = (t.width > 64u || t.height > 64u) ? (bytes / 4u) : (bytes / 48u);
        } else if (t.width <= 32u && t.height <= 32u) {
          score = bytes / 16u;
        }
        if (score > bestScore) {
          bestScore = score;
          bestIdx = static_cast<int>(i);
        }
      }
      if (bestIdx < 0) break;
      PortBannerAssetTexture &t = scene_->textures[bestIdx];
      if (t.formatHint == PORT_BANNER_ASSET_TEX_RGB8) {
        t.formatHint = PORT_BANNER_ASSET_TEX_ETC1;
      } else {
        uint16_t nw = t.width;
        uint16_t nh = t.height;
        if (StartsWithNoCase(t.name, "backdrop_") && t.width == 512u && t.height == 256u) {
          // Step widescreen backdrops 512x256 -> 256x128 together to preserve 2:1 pixels.
          nw = 256u;
          nh = 128u;
        } else if (t.width >= t.height && t.width > 16u) {
          nw = static_cast<uint16_t>(t.width / 2u);
        } else if (t.height > 16u) {
          nh = static_cast<uint16_t>(t.height / 2u);
        }
        if (nw == t.width && nh == t.height) break;
        std::vector<uint8_t> scaled;
        AreaScaleRgba(t.rgba.data(), t.width, t.height, 0, 0, t.width, t.height,
                      nw, nh, &scaled);
        t.rgba.swap(scaled);
        t.width = nw;
        t.height = nh;
      }
      scene_->estimatedCgfxBytes = PortBannerEstimateCgfxBytes(*scene_);
    }
  }

 private:
  bool AttachWeapon(const char *const *candidates,
                    size_t candCount,
                    const Mat4 &rHandWorld,
                    const Placement3D &placement,
                    Vec3 *outMuzzlePos) {
    Vec3 aimDir = SaToDioramaDir(Vec3Make(0.0f, 1.0f, 0.0f), placement.yawDeg);
    for (size_t ci = 0; ci < candCount; ++ci) {
      std::string base = ToLowerAscii(candidates[ci]);
      std::vector<uint8_t> dffBytes;
      bool oversized = false;
      if (!img_.ReadEntry(base + ".dff", &dffBytes, kMaxImgEntryBytes,
                          &oversized)) {
        if (oversized) scene_->skippedModModels++;
        continue;
      }
      DffClump clump;
      if (!ParseDffClump(dffBytes.data(), dffBytes.size(), &clump)) {
        if (clump.oversizedMod) scene_->skippedModModels++;
        continue;
      }
      dffBytes.clear();
      dffBytes.shrink_to_fit();
      if (clump.usedPs2Native) scene_->usedPs2Fallback = true;

      std::vector<uint8_t> txdBytes;
      TxdReader weapTxd;
      bool txdOver = false;
      if (img_.ReadEntry(base + ".txd", &txdBytes, kMaxImgEntryBytes,
                         &txdOver)) {
        weapTxd.OpenMemory(txdBytes.data(), txdBytes.size());
      }

      std::vector<Mat4> frameWorld;
      ComputeFrameWorldMats(clump.frames, &frameWorld);
      bool emitted = false;
      float bestProj = -1e9f;
      Vec3 bestTip = Vec3Make(0.0f, 0.0f, 0.0f);
      for (size_t ai = 0; ai < clump.atomics.size(); ++ai) {
        const DffAtomic &at = clump.atomics[ai];
        if (at.frameIndex < 0 ||
            static_cast<size_t>(at.frameIndex) >= clump.frames.size() ||
            at.geomIndex < 0 ||
            static_cast<size_t>(at.geomIndex) >= clump.geometries.size()) {
          continue;
        }
        bool isFlash = false;
        int32_t cur = at.frameIndex;
        size_t guard = 0;
        while (cur >= 0 && static_cast<size_t>(cur) < clump.frames.size() &&
               guard++ < clump.frames.size()) {
          if (ContainsNoCase(clump.frames[cur].name, "gunflash") ||
              ContainsNoCase(clump.frames[cur].name, "muzzle")) {
            isFlash = true;
            break;
          }
          cur = clump.frames[cur].parentIndex;
        }
        if (isFlash) continue;

        Mat4 wMat = Mat4Mul(frameWorld[at.frameIndex], rHandWorld);
        const DffGeometry &wg = clump.geometries[at.geomIndex];
        for (size_t vi = 0; vi < wg.positions.size(); ++vi) {
          Vec3 saP = Mat4TransformPoint(wMat, wg.positions[vi]);
          Vec3 d3 = SaToDioramaPos(saP, placement);
          float proj = Vec3Dot(d3, aimDir);
          if (proj > bestProj) {
            bestProj = proj;
            bestTip = d3;
          }
        }
        EmitGeometry(wg, wMat, placement, &weapTxd,
                     base, false, RgbMake(255, 255, 255),
                     RgbMake(255, 255, 255), (placement.z < 0.0f) ? -1.0f : 1.0f);
        emitted = true;
      }
      if (emitted) {
        if (outMuzzlePos) {
          *outMuzzlePos = Vec3Make(bestTip.x + aimDir.x * 0.22f,
                                   bestTip.y + 0.08f,
                                   bestTip.z + aimDir.z * 0.22f);
        }
        return true;
      }
    }
    return false;
  }

  static bool IsLowPriorityVehicleTex(const std::string &lower) {
    // Preserve limited texture slots for hero body, wheels, decals, peds, and weapons.
    return lower == "vehiclegrunge256" || lower == "vehiclesteering128" ||
           lower == "vehicledash32" || lower == "carpback" ||
           lower == "carplate" || lower == "vehicleshatter128" ||
           lower == "neckcross" || lower == "greenwoo92interior128" ||
           lower == "voodoo92interior128" || lower == "copcarla92interior128";
  }

  static uint32_t PreferredModelTexDim(const std::string &modelTag,
                                       const std::string &lower) {
    // Keep small weapon textures compact (32x32 ETC1) so all peds and hero cars stay HD.
    if (modelTag == "ak47" || modelTag == "micro_uzi" || modelTag == "tec9" ||
        modelTag == "colt45" || modelTag == "chromegun") {
      return 32u;
    }
    if (lower == "vehiclegeneric256" || StartsWithNoCase(lower, "remap") ||
        lower == modelTag || (modelTag == "cskendl" && lower == "kendl")) {
      return 128u;
    }
    if (lower == "vehiclelights128" || lower == "vehiclepoldecals128" ||
        lower == "savanna92interior128") {
      return 64u;
    }
    return 32u;
  }

  int32_t ResolveTexture(const TxdReader *modelTxd,
                         const std::string &modelTag,
                         const std::string &texName,
                         bool *outTexHasAlpha,
                         bool isPed = false) {
    *outTexHasAlpha = false;
    if (texName.empty()) return whiteTexIdx_;
    std::string lower = ToLowerAscii(texName);
    if (IsLowPriorityVehicleTex(lower)) return whiteTexIdx_;

    const TxdReader *sourceTxd = NULL;
    const TxdEntryRef *entry = NULL;
    std::string cacheKey;
    if (modelTxd) {
      entry = modelTxd->FindByName(lower);
      if (entry) {
        sourceTxd = modelTxd;
        cacheKey = modelTag + ":" + lower;
      }
    }
    if (!entry) {
      entry = vehicleTxd_.FindByName(lower);
      if (entry) {
        sourceTxd = &vehicleTxd_;
        cacheKey = "vehicle:" + lower;
      }
    }
    if (!entry || !sourceTxd) return whiteTexIdx_;

    std::map<std::string, int32_t>::const_iterator it =
        texCache_.find(cacheKey);
    if (it != texCache_.end()) {
      *outTexHasAlpha =
          (scene_->textures[it->second].formatHint == PORT_BANNER_ASSET_TEX_RGBA4);
      return it->second;
    }
    if (scene_->textures.size() >= PORT_BANNER_MAX_SCENE_TEXTURES) {
      return whiteTexIdx_;
    }

    PortBannerAssetTexture tex;
    bool usedPs2 = false;
    uint32_t maxDim = PreferredModelTexDim(modelTag, lower);
    if (!sourceTxd->DecodeEntry(*entry, maxDim, maxDim, false, NULL, &tex.width,
                                &tex.height, &tex.rgba, &usedPs2)) {
      return whiteTexIdx_;
    }
    if (usedPs2) scene_->usedPs2Fallback = true;
    bool alpha = HasNonOpaqueAlpha(tex.rgba);
    if (alpha && (tex.width > 64u || tex.height > 64u)) {
      uint16_t dw = tex.width > 64u ? 64u : tex.width;
      uint16_t dh = tex.height > 64u ? 64u : tex.height;
      std::vector<uint8_t> scaled;
      AreaScaleRgba(tex.rgba.data(), tex.width, tex.height, 0, 0, tex.width,
                    tex.height, dw, dh, &scaled);
      tex.rgba.swap(scaled);
      tex.width = dw;
      tex.height = dh;
    }
    if (isPed && sourceTxd == modelTxd) {
      LiftPedTextureBrightness(&tex.rgba);
    }
    tex.formatHint = alpha ? PORT_BANNER_ASSET_TEX_RGBA4 : PORT_BANNER_ASSET_TEX_ETC1;
    tex.name = cacheKey;
    int32_t idx = static_cast<int32_t>(scene_->textures.size());
    scene_->textures.push_back(tex);
    texCache_[cacheKey] = idx;
    *outTexHasAlpha = alpha;
    return idx;
  }

  size_t GetOrCreateMesh(const MatBucketKey &key, const std::string &hint,
                         bool receiveLights = true) {
    std::map<MatBucketKey, size_t>::const_iterator it = meshMap_.find(key);
    if (it != meshMap_.end()) {
      if (receiveLights) meshReceiveLights_[it->second] = true;
      return it->second;
    }

    PortBannerAssetMaterial mat;
    mat.name = "mt_" + hint + "_" + std::to_string(scene_->materials.size());
    mat.textureIndex = key.texIdx;
    mat.translucent = key.translucent;
    mat.doubleSided = key.doubleSided;
    mat.clampUv = key.clampUv;
    int32_t matIdx = static_cast<int32_t>(scene_->materials.size());
    scene_->materials.push_back(mat);

    PortBannerAssetMesh mesh;
    mesh.name = "mesh_" + hint + "_" + std::to_string(scene_->meshes.size());
    mesh.materialIndex = matIdx;
    memset(mesh.bboxCenter, 0, sizeof(mesh.bboxCenter));
    memset(mesh.bboxSize, 0, sizeof(mesh.bboxSize));
    size_t meshIdx = scene_->meshes.size();
    scene_->meshes.push_back(mesh);
    meshNormals_.push_back(std::vector<Vec3>());
    meshReceiveLights_.push_back(receiveLights);
    meshMap_[key] = meshIdx;
    return meshIdx;
  }

  static bool IsDroppedVehicleInteriorTex(const std::string &lower) {
    // Drop hidden closed-cabin interior geometry behind smoked glass to save CGFX budget.
    return lower == "greenwoo92interior128" || lower == "voodoo92interior128" ||
           lower == "copcarla92interior128" || lower == "vehiclesteering128" ||
           lower == "vehicledash32" || lower == "carpback" ||
           lower == "carplate";
  }

  void EmitGeometry(const DffGeometry &geom,
                    const Mat4 &modelWorld,
                    const Placement3D &placement,
                    const TxdReader *modelTxd,
                    const std::string &modelTag,
                    bool isVehicle,
                    RgbColor primaryRgb,
                    RgbColor secondaryRgb,
                    float lightZSign,
                    bool isPed = false) {
    if (geom.positions.empty() || geom.triangles.empty()) return;
    std::vector<Vec3> normals = geom.normals;
    EnsureVertexNormals(geom.positions, geom.triangles, &normals);

    size_t numMats = geom.materials.empty() ? 1u : geom.materials.size();
    std::vector<std::vector<size_t> > trisByMat(numMats);
    for (size_t ti = 0; ti < geom.triangles.size(); ++ti) {
      uint16_t mi = geom.triangles[ti].matIndex;
      if (mi >= numMats) mi = 0u;
      trisByMat[mi].push_back(ti);
    }

    for (size_t mi = 0; mi < numMats; ++mi) {
      if (trisByMat[mi].empty()) continue;
      DffMaterial mat;
      if (mi < geom.materials.size()) mat = geom.materials[mi];
      if (isVehicle && !mat.texName.empty() &&
          IsDroppedVehicleInteriorTex(ToLowerAscii(mat.texName))) {
        continue;
      }

      uint8_t mr = mat.r, mg = mat.g, mb = mat.b, ma = mat.a;
      bool glossy = false;
      if (isVehicle) {
        if (IsMagicRgb(mat, 60u, 255u, 0u)) {
          mr = primaryRgb.r;
          mg = primaryRgb.g;
          mb = primaryRgb.b;
          glossy = true;
        } else if (IsMagicRgb(mat, 255u, 0u, 175u)) {
          mr = secondaryRgb.r;
          mg = secondaryRgb.g;
          mb = secondaryRgb.b;
          glossy = true;
        } else if (IsMagicRgb(mat, 0u, 255u, 255u)) {
          mr = primaryRgb.r;
          mg = primaryRgb.g;
          mb = primaryRgb.b;
          glossy = true;
        } else if (IsMagicRgb(mat, 255u, 0u, 255u)) {
          mr = secondaryRgb.r;
          mg = secondaryRgb.g;
          mb = secondaryRgb.b;
          glossy = true;
        } else if (!mat.texName.empty() &&
                   (IsMagicRgb(mat, 255u, 175u, 0u) ||
                    IsMagicRgb(mat, 0u, 255u, 200u) ||
                    IsMagicRgb(mat, 185u, 255u, 0u) ||
                    IsMagicRgb(mat, 255u, 60u, 0u))) {
          // Neutralize SA vehicle light-index marker RGBs to white.
          mr = mg = mb = 255u;
        } else if (ma < 220u && mat.maskName.empty()) {
          // Give vehicle cabin windows a sleek dark smoked tint instead of milky white.
          mr = 28u;
          mg = 38u;
          mb = 48u;
          ma = 168u;
          glossy = true;
        }
      }

      bool texAlpha = false;
      int32_t texIdx =
          ResolveTexture(modelTxd, modelTag, mat.texName, &texAlpha, isPed);
      bool translucent = (ma < 250u) || texAlpha || !mat.maskName.empty();
      MatBucketKey key = {texIdx, translucent, false, mat.clampUv};
      size_t meshIdx = GetOrCreateMesh(key, modelTag);
      PortBannerAssetMesh &dstMesh = scene_->meshes[meshIdx];

      std::vector<int32_t> remap(geom.positions.size(), -1);
      bool hasUv = (geom.uvs.size() == geom.positions.size() * 2u);
      bool hasPrelit = (!isVehicle && !isPed &&
                        geom.prelitRgba.size() == geom.positions.size() * 4u);

      for (size_t k = 0; k < trisByMat[mi].size(); ++k) {
        const DffTri &tri = geom.triangles[trisByMat[mi][k]];
        if (tri.v0 >= geom.positions.size() ||
            tri.v1 >= geom.positions.size() ||
            tri.v2 >= geom.positions.size()) {
          continue;
        }
        uint16_t srcIdx[3] = {tri.v0, tri.v1, tri.v2};
        uint16_t outIdx[3] = {0, 0, 0};
        bool capHit = false;
        for (int c = 0; c < 3; ++c) {
          uint16_t sv = srcIdx[c];
          if (remap[sv] < 0) {
            if (runningVerts_ >= PORT_BANNER_MAX_SCENE_VERTICES ||
                dstMesh.vertices.size() >= 65530u) {
              capHit = true;
              break;
            }
            Vec3 saPos = Mat4TransformPoint(modelWorld, geom.positions[sv]);
            Vec3 saNrm =
                Vec3Normalize(Mat4TransformDir(modelWorld, normals[sv]));
            Vec3 p3 = SaToDioramaPos(saPos, placement);
            Vec3 n3 = SaToDioramaDir(saNrm, placement.yawDeg);

            uint8_t br = mr, bg = mg, bb = mb, ba = ma;
            if (hasPrelit) {
              uint8_t pr = geom.prelitRgba[sv * 4u + 0u];
              uint8_t pg = geom.prelitRgba[sv * 4u + 1u];
              uint8_t pb = geom.prelitRgba[sv * 4u + 2u];
              if (static_cast<uint32_t>(pr) + pg + pb > 24u) {
                br = static_cast<uint8_t>((static_cast<uint32_t>(br) * pr) /
                                          255u);
                bg = static_cast<uint8_t>((static_cast<uint32_t>(bg) * pg) /
                                          255u);
                bb = static_cast<uint8_t>((static_cast<uint32_t>(bb) * pb) /
                                          255u);
              }
            }

            PortBannerAssetVertex vtx;
            vtx.x = p3.x;
            vtx.y = p3.y;
            vtx.z = p3.z;
            BakeLitVertexColor(n3, br, bg, bb, ba, glossy, lightZSign, &vtx.r, &vtx.g,
                               &vtx.b, &vtx.a);
            vtx.u = hasUv ? geom.uvs[sv * 2u + 0u] : 0.5f;
            // Convert RenderWare top-down V to PICA200 bottom-up V.
            vtx.v = hasUv ? (1.0f - geom.uvs[sv * 2u + 1u]) : 0.5f;
            remap[sv] = static_cast<int32_t>(dstMesh.vertices.size());
            dstMesh.vertices.push_back(vtx);
            meshNormals_[meshIdx].push_back(n3);
            ++runningVerts_;
          }
          outIdx[c] = static_cast<uint16_t>(remap[sv]);
        }
        if (capHit) break;
        dstMesh.indices.push_back(outIdx[0]);
        dstMesh.indices.push_back(outIdx[1]);
        dstMesh.indices.push_back(outIdx[2]);
      }
    }
  }

  static PortBannerAssetVertex MakeV(float x,
                                float y,
                                float z,
                                uint8_t r,
                                uint8_t g,
                                uint8_t b,
                                uint8_t a,
                                float u,
                                float v) {
    PortBannerAssetVertex vtx;
    vtx.x = x;
    vtx.y = y;
    vtx.z = z;
    vtx.r = r;
    vtx.g = g;
    vtx.b = b;
    vtx.a = a;
    vtx.u = u;
    vtx.v = v;
    return vtx;
  }

  void EmitTri(size_t meshIdx,
               const PortBannerAssetVertex &a,
               const PortBannerAssetVertex &b,
               const PortBannerAssetVertex &c) {
    if (runningVerts_ + 3u > PORT_BANNER_MAX_SCENE_VERTICES) return;
    PortBannerAssetMesh &m = scene_->meshes[meshIdx];
    uint16_t base = static_cast<uint16_t>(m.vertices.size());
    m.vertices.push_back(a);
    m.vertices.push_back(b);
    m.vertices.push_back(c);
    Vec3 up = Vec3Make(0.0f, 1.0f, 0.0f);
    meshNormals_[meshIdx].push_back(up);
    meshNormals_[meshIdx].push_back(up);
    meshNormals_[meshIdx].push_back(up);
    m.indices.push_back(base);
    m.indices.push_back(static_cast<uint16_t>(base + 1u));
    m.indices.push_back(static_cast<uint16_t>(base + 2u));
    runningVerts_ += 3u;
  }

  void EmitQuad(size_t meshIdx,
                const PortBannerAssetVertex &v0,
                const PortBannerAssetVertex &v1,
                const PortBannerAssetVertex &v2,
                const PortBannerAssetVertex &v3) {
    if (runningVerts_ + 4u > PORT_BANNER_MAX_SCENE_VERTICES) return;
    PortBannerAssetMesh &m = scene_->meshes[meshIdx];
    uint16_t base = static_cast<uint16_t>(m.vertices.size());
    m.vertices.push_back(v0);
    m.vertices.push_back(v1);
    m.vertices.push_back(v2);
    m.vertices.push_back(v3);
    Vec3 up = Vec3Make(0.0f, 1.0f, 0.0f);
    meshNormals_[meshIdx].push_back(up);
    meshNormals_[meshIdx].push_back(up);
    meshNormals_[meshIdx].push_back(up);
    meshNormals_[meshIdx].push_back(up);
    m.indices.push_back(base);
    m.indices.push_back(static_cast<uint16_t>(base + 1u));
    m.indices.push_back(static_cast<uint16_t>(base + 2u));
    m.indices.push_back(base);
    m.indices.push_back(static_cast<uint16_t>(base + 2u));
    m.indices.push_back(static_cast<uint16_t>(base + 3u));
    runningVerts_ += 4u;
  }

  void EmitBox(size_t meshIdx,
               float x0,
               float x1,
               float y0,
               float y1,
               float z0,
               float z1,
               uint8_t r,
               uint8_t g,
               uint8_t b) {
    uint8_t topR = FloatToU8(r * 1.15f);
    uint8_t topG = FloatToU8(g * 1.15f);
    uint8_t topB = FloatToU8(b * 1.15f);
    uint8_t sideR = FloatToU8(r * 0.80f);
    uint8_t sideG = FloatToU8(g * 0.80f);
    uint8_t sideB = FloatToU8(b * 0.80f);
    uint8_t botR = FloatToU8(r * 0.55f);
    uint8_t botG = FloatToU8(g * 0.55f);
    uint8_t botB = FloatToU8(b * 0.55f);
    // +Y top, -Y bottom, +Z front, -Z back, -X left, +X right.
    EmitQuad(meshIdx, MakeV(x0, y1, z1, topR, topG, topB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z1, topR, topG, topB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z0, topR, topG, topB, 255, 0.5f, 0.5f),
             MakeV(x0, y1, z0, topR, topG, topB, 255, 0.5f, 0.5f));
    EmitQuad(meshIdx, MakeV(x0, y0, z0, botR, botG, botB, 255, 0.5f, 0.5f),
             MakeV(x1, y0, z0, botR, botG, botB, 255, 0.5f, 0.5f),
             MakeV(x1, y0, z1, botR, botG, botB, 255, 0.5f, 0.5f),
             MakeV(x0, y0, z1, botR, botG, botB, 255, 0.5f, 0.5f));
    EmitQuad(meshIdx, MakeV(x0, y0, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y0, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y1, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f));
    EmitQuad(meshIdx, MakeV(x1, y0, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y0, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y1, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f));
    EmitQuad(meshIdx, MakeV(x0, y0, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y0, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y1, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x0, y1, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f));
    EmitQuad(meshIdx, MakeV(x1, y0, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y0, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z0, sideR, sideG, sideB, 255, 0.5f, 0.5f),
             MakeV(x1, y1, z1, sideR, sideG, sideB, 255, 0.5f, 0.5f));
  }

  static void ComputeMeshBbox(PortBannerAssetMesh *m) {
    if (m->vertices.empty()) return;
    float minX = m->vertices[0].x, maxX = minX;
    float minY = m->vertices[0].y, maxY = minY;
    float minZ = m->vertices[0].z, maxZ = minZ;
    for (size_t i = 1; i < m->vertices.size(); ++i) {
      const PortBannerAssetVertex &v = m->vertices[i];
      if (v.x < minX) minX = v.x;
      if (v.x > maxX) maxX = v.x;
      if (v.y < minY) minY = v.y;
      if (v.y > maxY) maxY = v.y;
      if (v.z < minZ) minZ = v.z;
      if (v.z > maxZ) maxZ = v.z;
    }
    m->bboxCenter[0] = 0.5f * (minX + maxX);
    m->bboxCenter[1] = 0.5f * (minY + maxY);
    m->bboxCenter[2] = 0.5f * (minZ + maxZ);
    m->bboxSize[0] = maxX - minX;
    m->bboxSize[1] = maxY - minY;
    m->bboxSize[2] = maxZ - minZ;
  }

  void LoadBackCrewIfpPoses() {
    static const PedPoseKind kCrewPoses[] = {
        kPoseCjCrossed,  kPoseRelaxedHip,  kPoseRelaxedStand,
        kPoseRelaxedHipL, kPoseRelaxedCalm, kPoseRelaxedTruth};
    std::map<std::string, std::vector<uint8_t> > ifpCache;
    for (size_t i = 0; i < sizeof(kCrewPoses) / sizeof(kCrewPoses[0]); ++i) {
      PedPoseKind pk = kCrewPoses[i];
      const IfpPoseSpec *spec = GetIfpPoseSpec(pk);
      if (!spec) continue;
      std::string ifpKey = ToLowerAscii(spec->ifpName);
      if (ifpCache.find(ifpKey) == ifpCache.end()) {
        std::vector<uint8_t> raw;
        bool over = false;
        if (img_.ReadEntry(ifpKey, &raw, kMaxImgEntryBytes, &over)) {
          ifpCache[ifpKey].swap(raw);
        } else {
          ifpCache[ifpKey].clear();
        }
      }
      const std::vector<uint8_t> &buf = ifpCache[ifpKey];
      if (buf.empty()) continue;
      std::vector<Anp3BonePose> poseData;
      if (LoadAnp3PoseFromBuffer(buf.data(), buf.size(), spec->animName,
                                 spec->frameFrac, &poseData)) {
        ifpPoses_[pk].swap(poseData);
      }
    }
  }

  const std::vector<Anp3BonePose> *FindIfpPose(PedPoseKind pose) const {
    std::map<PedPoseKind, std::vector<Anp3BonePose> >::const_iterator it =
        ifpPoses_.find(pose);
    return (it != ifpPoses_.end() && !it->second.empty()) ? &it->second : NULL;
  }

  const char *gameRoot_;
  PortBannerExtractedScene *scene_;
  bool (*shouldCancel_)(void *);
  void *cancelUser_;
  CarcolsPalette carcols_;
  ImgArchive img_;
  ImgArchive cutsceneImg_;
  ImgArchive playerImg_;
  TxdReader vehicleTxd_;
  TxdReader loadscsTxd_;
  int32_t whiteTexIdx_;
  int32_t muzzleTexIdx_;
  uint32_t runningVerts_ = 0;
  std::map<std::string, int32_t> texCache_;
  std::map<MatBucketKey, size_t> meshMap_;
  std::map<PedPoseKind, std::vector<Anp3BonePose> > ifpPoses_;
  std::vector<std::vector<Vec3> > meshNormals_;
  std::vector<bool> meshReceiveLights_;
  std::vector<ScenePointLight> pointLights_;
};

static void AppendModelNames(std::vector<std::string> *list,
                             const char *const *names,
                             size_t count) {
  for (size_t i = 0; i < count; ++i) {
    std::string b = ToLowerAscii(names[i]);
    list->push_back(b + ".dff");
    list->push_back(b + ".txd");
  }
}

static void AppendBackCrewIfpNames(std::vector<std::string> *list) {
  static const PedPoseKind kCrewPoses[] = {
      kPoseCjCrossed,  kPoseRelaxedHip,  kPoseRelaxedStand,
      kPoseRelaxedHipL, kPoseRelaxedCalm, kPoseRelaxedTruth};
  for (size_t i = 0; i < sizeof(kCrewPoses) / sizeof(kCrewPoses[0]); ++i) {
    const IfpPoseSpec *spec = GetIfpPoseSpec(kCrewPoses[i]);
    if (!spec) continue;
    std::string name = ToLowerAscii(spec->ifpName);
    if (std::find(list->begin(), list->end(), name) == list->end()) {
      list->push_back(name);
    }
  }
}

static uint32_t AlignUp(uint32_t v, uint32_t a) {
  return (v + a - 1u) & ~(a - 1u);
}

}  // namespace

const char *PortBannerPresetName(PortBannerPreset preset) {
  switch (preset) {
    case PORT_BANNER_PRESET_DEFAULT:
      return "default";
    case PORT_BANNER_PRESET_GROVE_STREET:
      return "grove_street";
    case PORT_BANNER_PRESET_GROVE_SHOOTOUT:
      return "grove_shootout";
    case PORT_BANNER_PRESET_LSPD_CHASE:
      return "lspd_chase";
    case PORT_BANNER_PRESET_ICONIC_RIDE:
      return "iconic_ride";
    default:
      return "unknown";
  }
}

uint32_t PortBannerEstimateCgfxBytes(const PortBannerExtractedScene &scene) {
  uint32_t total = 7680u;
  for (size_t i = 0; i < scene.textures.size(); ++i) {
    const PortBannerAssetTexture &t = scene.textures[i];
    uint32_t texBytes = (t.formatHint == PORT_BANNER_ASSET_TEX_ETC1)
                            ? (static_cast<uint32_t>(t.width) * t.height / 2u)
                            : (static_cast<uint32_t>(t.width) * t.height *
                               ((t.formatHint == PORT_BANNER_ASSET_TEX_RGB8) ? 3u : 2u));
    total += AlignUp(texBytes, 128u) + 192u;
  }
  total += static_cast<uint32_t>(scene.materials.size()) * 940u;
  for (size_t i = 0; i < scene.meshes.size(); ++i) {
    const PortBannerAssetMesh &m = scene.meshes[i];
    uint32_t vBytes = static_cast<uint32_t>(m.vertices.size()) * 14u;
    uint32_t iBytes = static_cast<uint32_t>(m.indices.size()) * 2u;
    total += AlignUp(vBytes, 16u) + AlignUp(iBytes, 16u) + 580u;
  }
  return total;
}

bool PortBannerDecodePs2VagBlock(const uint8_t block[16],
                                 int16_t outSamples[28],
                                 int32_t *hist1,
                                 int32_t *hist2,
                                 bool *outEnd) {
  static const int32_t kFilter0[5] = {0, 60, 115, 98, 122};
  static const int32_t kFilter1[5] = {0, 0, -52, -55, -60};

  if (!block || !outSamples || !hist1 || !hist2) return false;
  uint32_t shift = block[0] & 0x0Fu;
  uint32_t predict = (block[0] >> 4) & 0x0Fu;
  uint8_t flags = block[1];
  if (shift > 12u) shift = 9u;
  if (predict > 4u) predict = 0u;

  if (flags == 0x07u) {
    memset(outSamples, 0, 28u * sizeof(int16_t));
    if (outEnd) *outEnd = true;
    return true;
  }

  int32_t s1 = *hist1;
  int32_t s2 = *hist2;
  int32_t f0 = kFilter0[predict];
  int32_t f1 = kFilter1[predict];

  for (int i = 0; i < 14; ++i) {
    uint8_t byte = block[2 + i];
    for (int nibIdx = 0; nibIdx < 2; ++nibIdx) {
      int32_t nib = (nibIdx == 0) ? (byte & 0x0F) : ((byte >> 4) & 0x0F);
      int32_t sample = static_cast<int16_t>(nib << 12);
      sample >>= static_cast<int32_t>(shift);
      sample += (s1 * f0 + s2 * f1 + 32) >> 6;
      if (sample > 32767) sample = 32767;
      if (sample < -32768) sample = -32768;
      s2 = s1;
      s1 = sample;
      outSamples[i * 2 + nibIdx] = static_cast<int16_t>(sample);
    }
  }
  *hist1 = s1;
  *hist2 = s2;
  if (outEnd) *outEnd = (flags & 0x01u) != 0;
  return true;
}

uint32_t PortBannerComputeAssetsSignature(const char *gameRootDir) {
  if (!gameRootDir || gameRootDir[0] == '\0') return 0u;
  const char *imgParts[2] = {"models", "gta3.img"};
  const char *playerParts[2] = {"models", "player.img"};
  std::string imgPath;
  std::string loadsPath;
  std::string playerPath;
  struct stat imgSt;
  struct stat loadsSt;
  struct stat playerSt;
  if (!ResolvePathInsensitive(gameRootDir, imgParts, 2, &imgPath) ||
      !IsValidImgVer2File(imgPath, &imgSt)) {
    return 0u;
  }
  if (!ResolveLoadsTxdPath(gameRootDir, &loadsPath) ||
      !IsValidLoadsTxdFile(loadsPath, &loadsSt)) {
    return 0u;
  }
  if (!ResolvePathInsensitive(gameRootDir, playerParts, 2, &playerPath) ||
      !IsValidImgVer2File(playerPath, &playerSt)) {
    return 0u;
  }

  uint32_t h = 2166136261u;
  const std::string *paths[3] = {&imgPath, &loadsPath, &playerPath};
  const struct stat *stats[3] = {&imgSt, &loadsSt, &playerSt};
  for (int i = 0; i < 3; ++i) {
    h = Fnv1aBytes(h, paths[i]->data(), paths[i]->size());
    uint8_t sep = 0u;
    h = Fnv1aBytes(h, &sep, 1u);
    uint64_t sz = static_cast<uint64_t>(stats[i]->st_size);
    int64_t mt = static_cast<int64_t>(stats[i]->st_mtime);
    h = Fnv1aBytes(h, &sz, sizeof(sz));
    h = Fnv1aBytes(h, &mt, sizeof(mt));
  }
  return h == 0u ? 1u : h;
}

bool PortBannerHasRequiredAssets(const char *gameRootDir) {
  return PortBannerComputeAssetsSignature(gameRootDir) != 0u;
}

PortBannerExtractStatus PortBannerExtractSceneCancelable(
    const char *gameRoot,
    PortBannerPreset preset,
    PortBannerExtractedScene *outScene,
    bool (*shouldCancel)(void *),
    void *cancelUser) {
  if (!outScene) return PORT_BANNER_EXTRACT_MISSING_DATA;
  *outScene = PortBannerExtractedScene();
  if (shouldCancel && shouldCancel(cancelUser)) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  if (preset <= PORT_BANNER_PRESET_DEFAULT ||
      preset >= PORT_BANNER_PRESET_COUNT) {
    outScene->preset = PORT_BANNER_PRESET_DEFAULT;
    return PORT_BANNER_EXTRACT_FALLBACK_NEUTRAL;
  }
  if (!gameRoot || gameRoot[0] == '\0') {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  std::vector<std::string> wantedImg;
  static const char *const kDrivebyCars[] = {"greenwoo", "savanna", "voodoo"};
  static const char *const kDrivebyPed1[] = {"fam1", "fam2", "fam3"};
  static const char *const kDrivebyPed2[] = {"sweet", "fam2", "fam3", "fam1"};
  static const char *const kDrivebyWep1[] = {"micro_uzi", "tec9", "colt45"};
  static const char *const kDrivebyWep2[] = {"tec9", "micro_uzi", "colt45"};

  static const char *const kShootoutCar[] = {"voodoo", "greenwoo"};
  static const char *const kShootoutGrove1[] = {"fam1", "fam3", "fam2"};
  static const char *const kShootoutGrove2[] = {"fam3", "fam2", "fam1"};
  static const char *const kShootoutBallas1[] = {"ballas1", "ballas2", "ballas3"};
  static const char *const kShootoutBallas2[] = {"ballas2", "ballas1", "ballas3"};
  static const char *const kShootoutRifle[] = {"ak47", "chromegun", "micro_uzi"};
  static const char *const kShootoutShotgun[] = {"chromegun", "ak47", "colt45"};
  static const char *const kShootoutUzi[] = {"micro_uzi", "colt45", "tec9"};
  static const char *const kShootoutPistol[] = {"colt45", "micro_uzi"};

  static const char *const kChaseCopCar[] = {"copcarla", "copcarsf", "copcarvg"};
  static const char *const kChaseSuspectCar[] = {"voodoo", "greenwoo"};
  static const char *const kChaseOfficer[] = {"lapd1", "sfpd1", "lvpd1"};
  static const char *const kChaseWeapon[] = {"chromegun", "colt45"};

  static const char *const kIconicCars[] = {"savanna", "infernus", "greenwoo"};
  static const char *const kBackCrewPeds[] = {"cesar", "sweet", "kendl", "wuzimu", "truth"};

  AppendModelNames(&wantedImg, kBackCrewPeds, 5);
  AppendBackCrewIfpNames(&wantedImg);

  switch (preset) {
    case PORT_BANNER_PRESET_GROVE_STREET:
      AppendModelNames(&wantedImg, kDrivebyCars, 3);
      AppendModelNames(&wantedImg, kShootoutCar, 2);
      AppendModelNames(&wantedImg, kDrivebyPed1, 3);
      AppendModelNames(&wantedImg, kDrivebyPed2, 4);
      AppendModelNames(&wantedImg, kShootoutBallas1, 3);
      AppendModelNames(&wantedImg, kShootoutBallas2, 3);
      AppendModelNames(&wantedImg, kShootoutRifle, 3);
      AppendModelNames(&wantedImg, kDrivebyWep1, 3);
      AppendModelNames(&wantedImg, kDrivebyWep2, 3);
      AppendModelNames(&wantedImg, kShootoutPistol, 2);
      break;
    case PORT_BANNER_PRESET_GROVE_SHOOTOUT:
      AppendModelNames(&wantedImg, kShootoutCar, 2);
      AppendModelNames(&wantedImg, kShootoutGrove1, 3);
      AppendModelNames(&wantedImg, kShootoutBallas1, 3);
      AppendModelNames(&wantedImg, kShootoutRifle, 3);
      AppendModelNames(&wantedImg, kShootoutShotgun, 3);
      AppendModelNames(&wantedImg, kShootoutUzi, 3);
      AppendModelNames(&wantedImg, kShootoutPistol, 2);
      break;
    case PORT_BANNER_PRESET_LSPD_CHASE:
      AppendModelNames(&wantedImg, kChaseCopCar, 3);
      AppendModelNames(&wantedImg, kChaseSuspectCar, 2);
      AppendModelNames(&wantedImg, kChaseOfficer, 3);
      AppendModelNames(&wantedImg, kChaseWeapon, 2);
      break;
    case PORT_BANNER_PRESET_ICONIC_RIDE:
      AppendModelNames(&wantedImg, kIconicCars, 3);
      break;
    default:
      return PORT_BANNER_EXTRACT_FALLBACK_NEUTRAL;
  }

  DioramaBuilder builder(gameRoot, preset, outScene);
  builder.SetCancelCallback(shouldCancel, cancelUser);
  if (!builder.InitResources(wantedImg) || builder.IsCancelled()) {
    *outScene = PortBannerExtractedScene();
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  const float groundY = -3.85f;
  bool anyActor = false;

  switch (preset) {
    case PORT_BANNER_PRESET_GROVE_STREET: {
      // Two-sided diorama: front 2-car Grove vs Ballas shootout (+Z) and back CJ + crew portrait (-Z).
      static const char *const kFrontCards[] = {"loadsc2", "loadsc7", "loadsc1", "loadsc13"};
      static const char *const kBackCards[] = {"loadsc8", "loadsc5", "loadsc7", "loadsc14"};
      builder.AddBackdropCard(kFrontCards, 4, kBackCards, 4);
      if (builder.IsCancelled()) break;
      builder.AddGroundPlinth(false);
      RgbColor groveGreen = RgbMake(24, 74, 30);
      RgbColor cream = RgbMake(224, 216, 196);
      RgbColor ballasPurple = RgbMake(88, 26, 134);
      RgbColor silver = RgbMake(196, 192, 206);
      Placement3D groveCar = {-6.35f, groundY, 2.25f, -102.0f, 1.44f};
      anyActor |= builder.AddVehicle(kDrivebyCars, 3, groveGreen, cream, groveCar);
      if (builder.IsCancelled()) break;
      Placement3D ballasCar = {6.35f, groundY, 2.25f, 102.0f, 1.44f};
      anyActor |= builder.AddVehicle(kShootoutCar, 2, ballasPurple, silver, ballasCar);
      if (builder.IsCancelled()) break;
      Placement3D g1 = {-2.75f, groundY, 3.90f, -92.0f, 2.38f};
      anyActor |= builder.AddPosedPedWithWeapon(kDrivebyPed1, 3, kShootoutRifle,
                                                3, kPoseRifleAim, g1, true, 3.8f);
      if (builder.IsCancelled()) break;
      Placement3D g2 = {-7.85f, groundY, 4.30f, -78.0f, 2.38f};
      anyActor |= builder.AddPosedPedWithWeapon(kDrivebyPed2, 4, kDrivebyWep1,
                                                3, kPoseDrivebyUzi, g2, true, 4.2f);
      if (builder.IsCancelled()) break;
      Placement3D b1 = {2.75f, groundY, 3.90f, 92.0f, 2.38f};
      anyActor |= builder.AddPosedPedWithWeapon(kShootoutBallas1, 3, kDrivebyWep2,
                                                3, kPoseCoverCrouch, b1, true, 3.8f);
      if (builder.IsCancelled()) break;
      Placement3D b2 = {7.85f, groundY, 4.30f, 78.0f, 2.38f};
      anyActor |= builder.AddPosedPedWithWeapon(kShootoutBallas2, 3, kShootoutPistol,
                                                2, kPoseLspdAim, b2, true, 4.2f);
      if (builder.IsCancelled()) break;
      builder.AddFrontShootoutLights(groundY);
      anyActor |= builder.AddBackCrewPortrait(groundY);
      break;
    }
    case PORT_BANNER_PRESET_GROVE_SHOOTOUT: {
      static const char *const kFrontCards[] = {"loadsc1", "loadsc13", "loadsc7", "loadsc2"};
      static const char *const kBackCards[] = {"loadsc7", "loadsc8", "loadsc5", "loadsc14"};
      builder.AddBackdropCard(kFrontCards, 4, kBackCards, 4);
      if (builder.IsCancelled()) break;
      builder.AddGroundPlinth(false);
      RgbColor ballasPurple = RgbMake(88, 26, 134);
      RgbColor silver = RgbMake(196, 192, 206);
      Placement3D carPl = {0.0f, groundY, 2.20f, -98.0f, 1.62f};
      anyActor |=
          builder.AddVehicle(kShootoutCar, 2, ballasPurple, silver, carPl);
      if (builder.IsCancelled()) break;
      Placement3D g1 = {-8.1f, groundY, 3.70f, -92.0f, 2.42f};
      anyActor |= builder.AddPosedPedWithWeapon(
          kShootoutGrove1, 3, kShootoutRifle, 3, kPoseRifleAim, g1, true, 3.8f);
      if (builder.IsCancelled()) break;
      Placement3D g2 = {-4.1f, groundY, 4.20f, -90.0f, 2.42f};
      anyActor |= builder.AddPosedPedWithWeapon(
          kShootoutGrove2, 3, kShootoutShotgun, 3, kPoseCoverCrouch, g2, true, 3.6f);
      if (builder.IsCancelled()) break;
      Placement3D b1 = {4.1f, groundY, 4.20f, 90.0f, 2.42f};
      anyActor |= builder.AddPosedPedWithWeapon(
          kShootoutBallas1, 3, kShootoutUzi, 3, kPoseDrivebyUzi, b1, true, 3.6f);
      if (builder.IsCancelled()) break;
      Placement3D b2 = {8.1f, groundY, 3.70f, 92.0f, 2.42f};
      anyActor |= builder.AddPosedPedWithWeapon(
          kShootoutBallas2, 3, kShootoutPistol, 2, kPoseCoverCrouch, b2, true, 3.8f);
      if (builder.IsCancelled()) break;
      builder.AddFrontShootoutLights(groundY);
      anyActor |= builder.AddBackCrewPortrait(groundY);
      break;
    }
    case PORT_BANNER_PRESET_LSPD_CHASE: {
      static const char *const kFrontCards[] = {"loadsc3", "loadsc12", "loadsc7", "loadsc2"};
      static const char *const kBackCards[] = {"loadsc5", "loadsc8", "loadsc7", "loadsc14"};
      builder.AddBackdropCard(kFrontCards, 4, kBackCards, 4);
      if (builder.IsCancelled()) break;
      builder.AddGroundPlinth(false);
      RgbColor black = RgbMake(22, 24, 30);
      RgbColor white = RgbMake(236, 236, 238);
      Placement3D copPl = {-5.4f, groundY, 2.25f, -100.0f, 1.54f};
      anyActor |= builder.AddVehicle(kChaseCopCar, 3, black, white, copPl);
      if (builder.IsCancelled()) break;
      // Red and blue LSPD cruiser lightbar beacons and roof point lights.
      builder.AddPointLight(Vec3Make(-5.7f, groundY + 2.6f, 2.05f), 1.0f, 0.14f, 0.10f, 6.0f, 1.50f);
      builder.AddPointLight(Vec3Make(-4.8f, groundY + 2.6f, 2.45f), 0.12f, 0.42f, 1.0f, 6.0f, 1.50f);
      builder.AddGlowOrb(Vec3Make(-5.7f, groundY + 2.45f, 2.05f), 0.64f, 255, 64, 52, 235);
      builder.AddGlowOrb(Vec3Make(-4.8f, groundY + 2.45f, 2.45f), 0.64f, 64, 148, 255, 235);
      RgbColor suspectCol = RgbMake(88, 26, 134);
      Placement3D suspPl = {5.4f, groundY, 2.25f, -100.0f, 1.54f};
      anyActor |=
          builder.AddVehicle(kChaseSuspectCar, 2, suspectCol, white, suspPl);
      if (builder.IsCancelled()) break;
      Placement3D copPed = {-0.8f, groundY, 4.15f, -92.0f, 2.42f};
      anyActor |= builder.AddPosedPedWithWeapon(kChaseOfficer, 3, kChaseWeapon,
                                                2, kPoseLspdAim, copPed, true, 3.8f);
      if (builder.IsCancelled()) break;
      anyActor |= builder.AddBackCrewPortrait(groundY);
      break;
    }
    case PORT_BANNER_PRESET_ICONIC_RIDE: {
      static const char *const kFrontCards[] = {"loadsc7", "loadsc13", "loadsc5", "loadsc2"};
      static const char *const kBackCards[] = {"loadsc2", "loadsc8", "loadsc5", "loadsc14"};
      builder.AddBackdropCard(kFrontCards, 4, kBackCards, 4);
      if (builder.IsCancelled()) break;
      builder.AddGroundPlinth(true);
      RgbColor teal = RgbMake(26, 158, 178);
      RgbColor warmCream = RgbMake(244, 230, 190);
      Placement3D heroPl = {0.0f, -3.75f, 2.65f, -98.0f, 1.94f};
      anyActor |= builder.AddVehicle(kIconicCars, 3, teal, warmCream, heroPl);
      if (builder.IsCancelled()) break;
      anyActor |= builder.AddBackCrewPortrait(groundY);
      break;
    }
    default:
      break;
  }

  if (builder.IsCancelled()) {
    *outScene = PortBannerExtractedScene();
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  builder.Finalize();
  if (builder.IsCancelled()) {
    *outScene = PortBannerExtractedScene();
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  if (!anyActor) {
    *outScene = PortBannerExtractedScene();
    outScene->preset = PORT_BANNER_PRESET_DEFAULT;
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  return PORT_BANNER_EXTRACT_OK;
}

PortBannerExtractStatus PortBannerExtractScene(
    const char *gameRoot,
    PortBannerPreset preset,
    PortBannerExtractedScene *outScene) {
  return PortBannerExtractSceneCancelable(gameRoot, preset, outScene, NULL, NULL);
}

PortBannerExtractStatus PortBannerExtractIcon(
    const char *gameRoot,
    PortBannerExtractedIcon *outIcon) {
  if (!outIcon) return PORT_BANNER_EXTRACT_MISSING_DATA;
  *outIcon = PortBannerExtractedIcon();
  if (!gameRoot || gameRoot[0] == '\0') {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  std::string path;
  if (!ResolveLoadsTxdPath(gameRoot, &path)) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  TxdReader txd;
  if (!txd.OpenFile(path)) return PORT_BANNER_EXTRACT_MISSING_DATA;

  static const uint32_t kIconRefCrop[4] = {238u, 4u, 186u, 248u};
  struct IconCandidate {
    const TxdEntryRef *entry;
    bool useRefCrop;
  };
  IconCandidate candidates[4];
  size_t candidateCount = 0u;
  auto addCandidate = [&](const TxdEntryRef *ref, bool useRefCrop) {
    if (!ref || candidateCount >= 4u) return;
    for (size_t i = 0; i < candidateCount; ++i) {
      if (candidates[i].entry == ref) return;
    }
    candidates[candidateCount].entry = ref;
    candidates[candidateCount].useRefCrop = useRefCrop;
    ++candidateCount;
  };
  addCandidate(txd.FindByName("loadsc8"), true);
  addCandidate(txd.FindByName("loadsc0"), false);
  addCandidate(txd.FindByName("loadscuk"), false);
  addCandidate(txd.FirstEntry(), false);
  if (candidateCount == 0u) return PORT_BANNER_EXTRACT_MISSING_DATA;

  uint16_t w = 0, h = 0;
  std::vector<uint8_t> rgba;
  bool usedPs2 = false;
  bool decoded = false;
  for (size_t i = 0; i < candidateCount; ++i) {
    const TxdEntryRef *entry = candidates[i].entry;
    rgba.clear();
    w = 0;
    h = 0;
    usedPs2 = false;
    if (candidates[i].useRefCrop) {
      if (txd.DecodeEntry(*entry, PortBannerExtractedIcon::kWidth,
                          PortBannerExtractedIcon::kHeight, true, kIconRefCrop,
                          &w, &h, &rgba, &usedPs2) &&
          w > 0 && h > 0 &&
          rgba.size() >= static_cast<size_t>(w) * h * 4u) {
        decoded = true;
        break;
      }
    } else {
      // Decode fallback artwork and crop the largest centered square to 48x48.
      uint16_t fullW = 0, fullH = 0;
      std::vector<uint8_t> fullRgba;
      if (txd.DecodeEntry(*entry, 128u, 128u, false, NULL, &fullW, &fullH,
                          &fullRgba, &usedPs2) &&
          fullW > 0 && fullH > 0 &&
          fullRgba.size() >= static_cast<size_t>(fullW) * fullH * 4u) {
        uint32_t side = fullW < fullH ? fullW : fullH;
        uint32_t left = (fullW - side) / 2u;
        uint32_t top = (fullH - side) / 2u;
        AreaScaleRgba(fullRgba.data(), fullW, fullH, left, top, side, side,
                      PortBannerExtractedIcon::kWidth,
                      PortBannerExtractedIcon::kHeight, &rgba);
        w = PortBannerExtractedIcon::kWidth;
        h = PortBannerExtractedIcon::kHeight;
        decoded = true;
        break;
      }
    }
  }
  if (!decoded) return PORT_BANNER_EXTRACT_MISSING_DATA;

  if (w != PortBannerExtractedIcon::kWidth ||
      h != PortBannerExtractedIcon::kHeight) {
    std::vector<uint8_t> fixed;
    AreaScaleRgba(rgba.data(), w, h, 0, 0, w, h,
                  PortBannerExtractedIcon::kWidth,
                  PortBannerExtractedIcon::kHeight, &fixed);
    rgba.swap(fixed);
  }
  outIcon->width = PortBannerExtractedIcon::kWidth;
  outIcon->height = PortBannerExtractedIcon::kHeight;
  outIcon->rgba.swap(rgba);
  outIcon->usedPs2Fallback = usedPs2;
  return PORT_BANNER_EXTRACT_OK;
}

PortBannerExtractStatus PortBannerExtractJingle(
    const char *gameRoot,
    PortBannerExtractedAudio *outAudio,
    int tuneIndex) {
  if (!outAudio) return PORT_BANNER_EXTRACT_MISSING_DATA;
  *outAudio = PortBannerExtractedAudio();
  if (!gameRoot || gameRoot[0] == '\0') {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  const char *lkupParts[3] = {"audio", "CONFIG", "BankLkup.dat"};
  const char *pakParts[3] = {"audio", "CONFIG", "PakFiles.dat"};
  std::string lkupPath, pakPath;
  if (!ResolvePathInsensitive(gameRoot, lkupParts, 3, &lkupPath) ||
      !ResolvePathInsensitive(gameRoot, pakParts, 3, &pakPath)) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  std::vector<uint8_t> lkup, paks;
  if (!ReadFileBounded(lkupPath, &lkup, 256u * 1024u) ||
      !ReadFileBounded(pakPath, &paks, 64u * 1024u)) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  if ((kLoadingBankId + 1u) * kBankLookupRecordBytes > lkup.size()) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  const uint8_t *entry = lkup.data() + kLoadingBankId * kBankLookupRecordBytes;
  uint8_t packIdx = entry[0];
  uint32_t bankOffset = ReadU32LE(entry + 4u);
  uint32_t bankDataBytes = ReadU32LE(entry + 8u);

  if (static_cast<size_t>(packIdx + 1u) * kPakFileRecordBytes > paks.size()) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  std::string packName =
      ReadFixedString(paks.data() + static_cast<size_t>(packIdx) *
                                        kPakFileRecordBytes,
                      9u);
  if (packName.empty() ||
      packName == "." ||
      packName.find('/') != std::string::npos ||
      packName.find('\\') != std::string::npos ||
      packName.find("..") != std::string::npos) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  // Prefer PC raw PCM16 pack file, then fall back to PS2 VAG .PAK files.
  std::string sfxPath;
  bool isPs2Vag = false;
  const char *pcParts[3] = {"audio", "SFX", packName.c_str()};
  if (!ResolvePathInsensitive(gameRoot, pcParts, 3, &sfxPath)) {
    std::string ps2Name1 = packName + "01.PAK";
    std::string ps2Name2 = packName + "02.PAK";
    std::string ps2Name3 = packName + ".PAK";
    const char *ps2Parts1[3] = {"audio", "SFX", ps2Name1.c_str()};
    const char *ps2Parts2[3] = {"audio", "SFX", ps2Name2.c_str()};
    const char *ps2Parts3[3] = {"audio", "SFX", ps2Name3.c_str()};
    if (ResolvePathInsensitive(gameRoot, ps2Parts1, 3, &sfxPath) ||
        ResolvePathInsensitive(gameRoot, ps2Parts2, 3, &sfxPath) ||
        ResolvePathInsensitive(gameRoot, ps2Parts3, 3, &sfxPath)) {
      isPs2Vag = true;
    } else {
      return PORT_BANNER_EXTRACT_MISSING_DATA;
    }
  }

  FILE *fp = fopen(sfxPath.c_str(), "rb");
  if (!fp) return PORT_BANNER_EXTRACT_MISSING_DATA;

  std::vector<uint8_t> bankHdr(kBankHeaderBytes);
  if (!SeekAbs(fp, bankOffset) ||
      fread(bankHdr.data(), 1, kBankHeaderBytes, fp) != kBankHeaderBytes) {
    fclose(fp);
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  uint16_t numSounds = ReadU16LE(bankHdr.data());
  if (numSounds < 2u || numSounds > kBankMaxSounds) {
    fclose(fp);
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }
  if (tuneIndex < 0 ||
      static_cast<uint64_t>(tuneIndex) * 2ull + 1ull >= numSounds) {
    tuneIndex = 0;
  }

  std::vector<int16_t> channels[2];
  uint16_t srcRate = 0;
  for (int ch = 0; ch < 2; ++ch) {
    uint32_t snd = static_cast<uint32_t>(2 * tuneIndex + ch);
    const uint8_t *rec = bankHdr.data() + 4u + snd * kBankSoundRecordBytes;
    int32_t startOff = ReadI32LE(rec + 0u);
    uint16_t freq = ReadU16LE(rec + 8u);
    uint32_t endOff = bankDataBytes;
    if (snd + 1u < numSounds) {
      endOff = static_cast<uint32_t>(
          ReadI32LE(bankHdr.data() + 4u + (snd + 1u) * kBankSoundRecordBytes));
    }
    if (startOff < 0 || static_cast<uint32_t>(startOff) >= endOff ||
        endOff > bankDataBytes || freq == 0) {
      fclose(fp);
      return PORT_BANNER_EXTRACT_MISSING_DATA;
    }
    if (ch == 0) {
      srcRate = freq;
    } else if (freq != srcRate) {
      fclose(fp);
      return PORT_BANNER_EXTRACT_MISSING_DATA;
    }

    uint32_t availBytes = endOff - static_cast<uint32_t>(startOff);
    uint64_t filePos = static_cast<uint64_t>(bankOffset) + kBankHeaderBytes +
                       static_cast<uint64_t>(startOff);
    if (!SeekAbs(fp, filePos)) {
      fclose(fp);
      return PORT_BANNER_EXTRACT_MISSING_DATA;
    }

    // Read only enough source audio to cover the 2.75 s banner clip cleanly.
    uint32_t neededSamples =
        static_cast<uint32_t>(ceil(2.85 * static_cast<double>(srcRate))) + 32u;
    if (!isPs2Vag) {
      uint32_t readBytes = neededSamples * 2u;
      if (readBytes > availBytes) readBytes = availBytes;
      readBytes &= ~1u;
      if (readBytes < 4u) {
        fclose(fp);
        return PORT_BANNER_EXTRACT_MISSING_DATA;
      }
      std::vector<uint8_t> raw(readBytes);
      if (fread(raw.data(), 1, readBytes, fp) != readBytes) {
        fclose(fp);
        return PORT_BANNER_EXTRACT_MISSING_DATA;
      }
      size_t nSamp = readBytes / 2u;
      channels[ch].resize(nSamp);
      for (size_t i = 0; i < nSamp; ++i) {
        channels[ch][i] = ReadI16LE(raw.data() + i * 2u);
      }
    } else {
      uint32_t maxBlocks = (neededSamples + 27u) / 28u + 2u;
      uint32_t availBlocks = availBytes / 16u;
      uint32_t blocksToRead = maxBlocks < availBlocks ? maxBlocks : availBlocks;
      if (blocksToRead == 0) {
        fclose(fp);
        return PORT_BANNER_EXTRACT_MISSING_DATA;
      }
      std::vector<uint8_t> raw(static_cast<size_t>(blocksToRead) * 16u);
      if (fread(raw.data(), 1, raw.size(), fp) != raw.size()) {
        fclose(fp);
        return PORT_BANNER_EXTRACT_MISSING_DATA;
      }
      channels[ch].reserve(static_cast<size_t>(blocksToRead) * 28u);
      int32_t h1 = 0, h2 = 0;
      for (uint32_t b = 0; b < blocksToRead; ++b) {
        int16_t decoded[28];
        bool isEnd = false;
        PortBannerDecodePs2VagBlock(raw.data() + static_cast<size_t>(b) * 16u,
                                    decoded, &h1, &h2, &isEnd);
        for (int s = 0; s < 28; ++s) channels[ch].push_back(decoded[s]);
        if (isEnd) break;
      }
    }
  }
  fclose(fp);

  size_t srcFrames = channels[0].size() < channels[1].size()
                         ? channels[0].size()
                         : channels[1].size();
  if (srcFrames < 2u || srcRate == 0) {
    return PORT_BANNER_EXTRACT_MISSING_DATA;
  }

  const uint32_t dstRate = PortBannerExtractedAudio::kTargetSampleRate;
  double ratio = static_cast<double>(srcRate) / static_cast<double>(dstRate);
  uint32_t maxFromSrc = static_cast<uint32_t>(
      floor(static_cast<double>(srcFrames - 1u) / ratio)) + 1u;
  uint32_t outFrames = maxFromSrc < PortBannerExtractedAudio::kMaxFrames
                           ? maxFromSrc
                           : PortBannerExtractedAudio::kMaxFrames;
  if (outFrames < 2u) return PORT_BANNER_EXTRACT_MISSING_DATA;

  std::vector<float> mixL(outFrames, 0.0f);
  std::vector<float> mixR(outFrames, 0.0f);
  uint32_t fadeFrames = static_cast<uint32_t>(0.25 * dstRate + 0.5);
  if (fadeFrames > outFrames) fadeFrames = outFrames;

  float peak = 0.0f;
  for (uint32_t i = 0; i < outFrames; ++i) {
    double pos = static_cast<double>(i) * ratio;
    size_t i0 = static_cast<size_t>(pos);
    if (i0 >= srcFrames) i0 = srcFrames - 1u;
    size_t i1 = (i0 + 1u < srcFrames) ? (i0 + 1u) : i0;
    float frac = static_cast<float>(pos - static_cast<double>(i0));

    float sl = static_cast<float>(channels[0][i0]) +
               (static_cast<float>(channels[0][i1]) -
                static_cast<float>(channels[0][i0])) *
                   frac;
    float sr = static_cast<float>(channels[1][i0]) +
               (static_cast<float>(channels[1][i1]) -
                static_cast<float>(channels[1][i0])) *
                   frac;

    uint32_t rem = outFrames - 1u - i;
    if (rem < fadeFrames && fadeFrames > 1u) {
      float t = static_cast<float>(rem) / static_cast<float>(fadeFrames - 1u);
      float gain = 0.5f * (1.0f - cosf(kPi * t));
      sl *= gain;
      sr *= gain;
    }

    mixL[i] = sl;
    mixR[i] = sr;
    float al = fabsf(sl);
    float ar = fabsf(sr);
    if (al > peak) peak = al;
    if (ar > peak) peak = ar;
  }

  // Normalize peak to -1.5 dBFS (27500) so the clip stays crisp without clipping.
  float normScale = (peak > 1.0f) ? (27500.0f / peak) : 1.0f;
  outAudio->sampleRate = dstRate;
  outAudio->channels = 2u;
  outAudio->numFrames = outFrames;
  outAudio->usedPs2Fallback = isPs2Vag;
  outAudio->samples.resize(static_cast<size_t>(outFrames) * 2u);
  for (uint32_t i = 0; i < outFrames; ++i) {
    int32_t il = static_cast<int32_t>(roundf(mixL[i] * normScale));
    int32_t ir = static_cast<int32_t>(roundf(mixR[i] * normScale));
    if (il > 32767) il = 32767;
    if (il < -32768) il = -32768;
    if (ir > 32767) ir = 32767;
    if (ir < -32768) ir = -32768;
    outAudio->samples[static_cast<size_t>(i) * 2u + 0u] =
        static_cast<int16_t>(il);
    outAudio->samples[static_cast<size_t>(i) * 2u + 1u] =
        static_cast<int16_t>(ir);
  }
  outAudio->samples[0] = 0;
  outAudio->samples[1] = 0;
  outAudio->samples[static_cast<size_t>(outFrames - 1u) * 2u + 0u] = 0;
  outAudio->samples[static_cast<size_t>(outFrames - 1u) * 2u + 1u] = 0;
  return PORT_BANNER_EXTRACT_OK;
}
