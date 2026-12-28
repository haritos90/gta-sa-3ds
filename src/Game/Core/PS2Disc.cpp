#include "PS2Disc.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "FileMgr.h"

#include <map>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

// #5949: the player's own PS2 files in the game's folder (PS2Disc.h).

namespace {

// PAL v1.03's gta3.img (SLES-52541): its size, its entry count and the SHA-1 of
// its directory (the 8-byte header and the entries), which are enough to tell
// it from another release's and cost half a megabyte to read
const long kGta3ImgSize = 480456704;
const uint32_t kGta3ImgEntries = 16243;
const uint8_t kGta3ImgDirectorySha1[20] = {
    0x82, 0x01, 0x32, 0x88, 0x71, 0xcc, 0x7c, 0xe7, 0xf1, 0x64,
    0xa4, 0x5b, 0x9a, 0x0e, 0xe9, 0x2f, 0x77, 0x30, 0xce, 0xf1};
// a VER2 image's header and directory entry
const size_t kImgHeaderSize = 8;
const size_t kImgEntrySize = 32;

// where the fixed copies of the disc's files are, in the game's folder
const char kFixedFolder[] = "ps2";

bool looked = false;
bool ready = false;
// the files the set chose for its names' paths (PS2DiscChoose)
std::map<std::string, std::string> chosen;

// SHA-1 (FIPS 180-4), for the directory's check
struct Sha1 {
  uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
  uint8_t block[64];
  size_t used = 0;
  uint64_t bits = 0;

  static uint32_t Rotate(uint32_t value, int count) {
    return (value << count) | (value >> (32 - count));
  }

  void Compress() {
    uint32_t w[80];
    for (int i = 0; i < 16; i++)
      w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
             (uint32_t)block[i * 4 + 2] << 8 | (uint32_t)block[i * 4 + 3];
    for (int i = 16; i < 80; i++)
      w[i] = Rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) {
        f = (b & c) | (~b & d);
        k = 0x5a827999;
      } else if (i < 40) {
        f = b ^ c ^ d;
        k = 0x6ed9eba1;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8f1bbcdc;
      } else {
        f = b ^ c ^ d;
        k = 0xca62c1d6;
      }
      uint32_t t = Rotate(a, 5) + f + e + k + w[i];
      e = d;
      d = c;
      c = Rotate(b, 30);
      b = a;
      a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
  }

  void Add(const uint8_t *data, size_t size) {
    bits += (uint64_t)size * 8;
    while (size--) {
      block[used++] = *data++;
      if (used == sizeof(block)) {
        Compress();
        used = 0;
      }
    }
  }

  void Finish(uint8_t digest[20]) {
    uint64_t length = bits;
    uint8_t one = 0x80, zero = 0;
    Add(&one, 1);
    while (used != 56)
      Add(&zero, 1);
    for (int i = 7; i >= 0; i--) {
      block[used++] = (uint8_t)(length >> (i * 8));
    }
    Compress();
    for (int i = 0; i < 20; i++)
      digest[i] = (uint8_t)(h[i / 4] >> (24 - (i % 4) * 8));
  }
};

std::string Join(const std::string &folder, const char *name) {
  std::string path = folder;
  if (!path.empty() && path[path.size() - 1] != '/' &&
      path[path.size() - 1] != '\\')
    path += '/';
  path += name;
  return path;
}

// the files are opened through CFileMgr, whose fopen is the port's (any case,
// either separator); <cstdio>, which <string> brings, takes the port's rename
// of fopen away from this file
bool Exists(const std::string &path) {
  s_native file = CFileMgr::OpenFile(path.c_str(), "rb");
  if (file <= 0)
    return false;
  CFileMgr::CloseFile(file);
  return true;
}

// a path in the game's folder made absolute: the game changes its current
// folder (CFileMgr::SetDir) between the opens
std::string InGameFolder(const char *pPath) {
  const char *pRoot = CFileMgr::GetRootDirectory();
  if (pRoot == nullptr || pRoot[0] == '\0')
    return pPath;
  return Join(pRoot, pPath);
}

// a name in upper case with backslashes, without the spaces gta.dat's lines
// end with (LoadLine's)
std::string Upper(const char *pText) {
  std::string text = pText;
  while (!text.empty() && text[text.size() - 1] == ' ')
    text.erase(text.size() - 1);
  for (char &c : text) {
    if (c >= 'a' && c <= 'z')
      c = (char)(c - 'a' + 'A');
    if (c == '/')
      c = '\\';
  }
  return text;
}

} // namespace

bool PS2DiscIsReady() {
  if (!looked) {
    looked = true;
    ready =
        PS2DiscImageIs(InGameFolder("MODELS\\GTA3.IMG").c_str(), kGta3ImgSize,
                       kGta3ImgEntries, kGta3ImgDirectorySha1);
    if (ready)
      PortLogInfo("PS2 files: models\\gta3.img is the PS2's (PAL v1.03, "
                  "#5949)\n");
  }
  return ready;
}

bool PS2DiscImageIs(const char *pFile, long size, uint32_t entries,
                    const uint8_t sha1[20]) {
  s_native file = CFileMgr::OpenFile(pFile, "rb");
  if (file <= 0)
    return false;
  uint8_t header[kImgHeaderSize];
  uint32_t count = 0;
  bool same = CFileMgr::GetTotalSize(file) == size &&
              CFileMgr::Read(file, (char *)header, sizeof(header)) ==
                  (int32)sizeof(header);
  if (same)
    memcpy(&count, header + 4, sizeof(count));
  if (!same || memcmp(header, "VER2", 4) != 0 || count != entries) {
    CFileMgr::CloseFile(file);
    return false;
  }
  std::vector<uint8_t> directory(entries * kImgEntrySize);
  same = CFileMgr::Read(file, (char *)directory.data(),
                        (int32)directory.size()) == (int32)directory.size();
  CFileMgr::CloseFile(file);
  Sha1 hash;
  hash.Add(header, sizeof(header));
  hash.Add(directory.data(), directory.size());
  uint8_t digest[20];
  hash.Finish(digest);
  return same && memcmp(digest, sha1, sizeof(digest)) == 0;
}

bool PS2DiscFileSha1(const char *pFile, uint8_t digest[20]) {
  s_native file = CFileMgr::OpenFile(pFile, "rb");
  if (file <= 0)
    return false;
  Sha1 hash;
  static uint8_t block[16384];
  for (;;) {
    int32 got = CFileMgr::Read(file, (char *)block, sizeof(block));
    if (got <= 0)
      break;
    hash.Add(block, (size_t)got);
    if (got < (int32)sizeof(block))
      break;
  }
  CFileMgr::CloseFile(file);
  hash.Finish(digest);
  return true;
}

const char *PS2DiscGamePath(const char *pPath, char *pBuffer, size_t size) {
  std::string path = InGameFolder(pPath);
  if (path.size() + 1 > size)
    return pPath;
  memcpy(pBuffer, path.c_str(), path.size() + 1);
  return pBuffer;
}

void PS2DiscChoose(const char *pPath, const char *pFile) {
  chosen[Upper(pPath)] = pFile;
}

const char *PS2DiscPath(const char *pName, char *pBuffer, size_t size) {
  if (pName == nullptr ||
      strncmp(pName, PS2DISC_PREFIX, PS2DISC_PREFIX_LENGTH) != 0)
    return pName;

  // the path without the spaces gta.dat's lines end with
  std::string rest = pName + PS2DISC_PREFIX_LENGTH;
  while (!rest.empty() && rest[rest.size() - 1] == ' ')
    rest.erase(rest.size() - 1);
  std::string path = InGameFolder(Join(kFixedFolder, rest.c_str()).c_str());
  if (!Exists(path)) {
    auto found = chosen.find(Upper(rest.c_str()));
    path = found != chosen.end() ? found->second : InGameFolder(rest.c_str());
  }
  if (path.size() + 1 > size)
    return pName;
  memcpy(pBuffer, path.c_str(), path.size() + 1);
  return pBuffer;
}
