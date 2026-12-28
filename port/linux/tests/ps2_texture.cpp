// #5949: the PS2's native rasters decoded (skyrasdecode.c). Each case builds a
// raster as the PS2 stores it, with the PS2's own twiddles (basky.c's
// _rwSkyRasterTwiddle8 and _rwSkyRasterTwiddle4, ported here) and the 8-bit
// palette's CLUT order, and checks the decode gives the image back.
//
// With GTASA_PS2_DISC naming a folder of the disc (with its MODELS), the
// textures of the TXDs named after it in its gta3.img ("*" for all of them) are
// written as PNG-less raw RGBA
// (<name>.rgba with a 8-byte width/height header) to GTASA_PS2_OUT, for
// looking at; CI has no disc, and that part is skipped.
#include "RenderWare/driver/sky2/skytexread.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

// the compat header's rename: the test reads the disc's file itself
#undef fopen

namespace {

int failures = 0;

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                  \
      failures++;                                                              \
    }                                                                          \
  } while (0)

#define TWIDDLE8ROWS(i)                                                        \
  ((((i) & 0x02) << 2) | (((i) & 0x04) >> 2) | (((i) & 0x08) >> 2) |           \
   (((i) & 0x10) >> 2) | (((i) & 0x20) >> 1))
#define TWIDDLE4ROWS(i)                                                        \
  ((((i) & 0x02) << 2) | (((i) & 0x20) >> 1) | (((i) & 0x04) >> 2) |           \
   (((i) & 0x08) >> 2) | (((i) & 0x10) >> 2) | (((i) & 0x40) >> 1))

// basky.c's _rwSkyRasterTwiddle8
void Twiddle8(uint8_t *pixels, int width, int height) {
  std::vector<uint8_t> rows(4 * 1024);
  uint8_t block[64];
  for (int y = 0; y < height; y += 4) {
    for (int row = 0; row < 4; row++)
      memcpy(&rows[row * 1024], pixels + (y + row) * width, width);
    for (int x = 0; x < width; x += 16) {
      for (int i = 0; i < 64; i++) {
        int index = (y & 4)
                        ? TWIDDLE8ROWS(i) ^ (((i & 1) << 5) | ((~i & 1) << 2))
                        : TWIDDLE8ROWS(i) ^ (((i & 1) << 5) | ((i & 1) << 2));
        block[i] = rows[(index >> 4) * 1024 + x + (index & 0xF)];
      }
      memcpy(pixels + y * width + x * 2, block, 32);
      memcpy(pixels + (y + 2) * width + x * 2, block + 32, 32);
    }
  }
}

// basky.c's _rwSkyRasterTwiddle4
void Twiddle4(uint8_t *pixels, int width, int height) {
  int stride = width / 2;
  std::vector<uint8_t> rows(4 * 512);
  uint8_t block[64];
  for (int y = 0; y < height; y += 4) {
    for (int row = 0; row < 4; row++)
      memcpy(&rows[row * 512], pixels + (y + row) * stride, stride);
    for (int x = 0; x < width; x += 32) {
      for (int i = 0; i < 128; i++) {
        int index = (y & 4)
                        ? TWIDDLE4ROWS(i) ^ (((i & 1) << 6) | ((~i & 1) << 2))
                        : TWIDDLE4ROWS(i) ^ (((i & 1) << 6) | ((i & 1) << 2));
        uint8_t byte = rows[(index >> 5) * 512 + ((x + (index & 0x1F)) >> 1)];
        uint8_t nibble = (index & 1) ? byte >> 4 : byte & 0xF;
        if (i & 1)
          block[i >> 1] |= nibble << 4;
        else
          block[i >> 1] = nibble;
      }
      memcpy(pixels + y * stride + x, block, 32);
      memcpy(pixels + (y + 2) * stride + x, block + 32, 32);
    }
  }
}

const uint32_t kClutSwizzle[4] = {0, 16, 8, 24};

// a palettised raster, its indices from the pattern, as the PS2 stores it
void Palettised(int depth, int width, int height) {
  int entries = depth == 8 ? 256 : 16;
  std::vector<uint8_t> indices(width * height);
  for (int i = 0; i < width * height; i++)
    indices[i] = (uint8_t)((i * 7 + i / width * 13) % entries);
  // the palette: entry e is (e, 255 - e, e * 3, alpha), alpha in the GS's
  // 0-128
  std::vector<uint8_t> palette(entries * 4);
  for (int e = 0; e < entries; e++) {
    palette[e * 4] = (uint8_t)e;
    palette[e * 4 + 1] = (uint8_t)(255 - e);
    palette[e * 4 + 2] = (uint8_t)(e * 3);
    palette[e * 4 + 3] = (uint8_t)(e % 2 ? 0x80 : 0x40);
  }

  size_t levelSize = (size_t)width * height * depth / 8;
  std::vector<uint8_t> level(levelSize);
  if (depth == 8) {
    memcpy(level.data(), indices.data(), levelSize);
    Twiddle8(level.data(), width, height);
  } else {
    for (int i = 0; i < width * height; i++)
      level[i / 2] |= (uint8_t)(indices[i] << ((i & 1) * 4));
    Twiddle4(level.data(), width, height);
  }

  // the stored palette: an 8-bit one's entries in CLUT order
  std::vector<uint8_t> stored(entries * 4);
  for (int e = 0; e < entries; e++) {
    int at = depth == 8 ? (int)((e & 0xE7) | kClutSwizzle[(e >> 3) & 3]) : e;
    memcpy(&stored[at * 4], &palette[e * 4], 4);
  }

  SkyNativeRasterHeader header;
  memset(&header, 0, sizeof(header));
  header.width = width;
  header.height = height;
  header.depth = depth;
  header.rasterFormat =
      (uint16_t)(rwRASTERTYPETEXTURE |
                 (depth == 8 ? rwRASTERFORMATPAL8 : rwRASTERFORMATPAL4) |
                 rwRASTERFORMAT8888);
  header.version = 2;
  header.lsb = (uint32_t)(depth == 8 ? 0x13 : 0x14) << 20;
  header.sysMemSize = (uint32_t)(0x50 + ((levelSize + 15) & ~(size_t)15));
  std::vector<uint8_t> data(header.sysMemSize + 0x50 + stored.size());
  memcpy(&data[0x50], level.data(), levelSize);
  memcpy(&data[header.sysMemSize + 0x50], stored.data(), stored.size());

  std::vector<uint8_t> rgba(width * height * 4);
  CHECK(_rwSkyRasterDecodeRGBA(&header, data.data(), (RwUInt32)data.size(),
                               rgba.data()));
  int wrong = 0;
  for (int i = 0; i < width * height; i++) {
    const uint8_t *want = &palette[indices[i] * 4];
    uint8_t alpha = want[3] == 0x80 ? 255 : 127;
    if (rgba[i * 4] != want[0] || rgba[i * 4 + 1] != want[1] ||
        rgba[i * 4 + 2] != want[2] || rgba[i * 4 + 3] != alpha)
      wrong++;
  }
  if (wrong)
    fprintf(stderr, "depth %d, %dx%d: %d texels wrong\n", depth, width, height,
            wrong);
  CHECK(wrong == 0);
}

void TrueColour() {
  const int width = 8, height = 4;
  SkyNativeRasterHeader header;
  memset(&header, 0, sizeof(header));
  header.width = width;
  header.height = height;
  header.depth = 32;
  header.rasterFormat = (uint16_t)(rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
  header.version = 2;
  header.sysMemSize = 0x50 + width * height * 4;
  std::vector<uint8_t> data(header.sysMemSize);
  for (int i = 0; i < width * height; i++) {
    data[0x50 + i * 4] = (uint8_t)i;
    data[0x50 + i * 4 + 1] = 1;
    data[0x50 + i * 4 + 2] = 2;
    data[0x50 + i * 4 + 3] = 0x80;
  }
  std::vector<uint8_t> rgba(width * height * 4);
  CHECK(_rwSkyRasterDecodeRGBA(&header, data.data(), (RwUInt32)data.size(),
                               rgba.data()));
  CHECK(rgba[5 * 4] == 5 && rgba[5 * 4 + 1] == 1 && rgba[5 * 4 + 2] == 2 &&
        rgba[5 * 4 + 3] == 255);
}

void Damaged() {
  // a raster that says more than it has is refused, not read past
  SkyNativeRasterHeader header;
  memset(&header, 0, sizeof(header));
  header.width = 128;
  header.height = 128;
  header.depth = 8;
  header.rasterFormat =
      (uint16_t)(rwRASTERTYPETEXTURE | rwRASTERFORMATPAL8 | rwRASTERFORMAT8888);
  header.version = 2;
  header.lsb = 0x13u << 20;
  header.sysMemSize = 0x50 + 128 * 128;
  std::vector<uint8_t> data(0x50 + 64);
  std::vector<uint8_t> rgba(128 * 128 * 4);
  CHECK(!_rwSkyRasterDecodeRGBA(&header, data.data(), (RwUInt32)data.size(),
                                rgba.data()));
  header.width = 4096;
  CHECK(!_rwSkyRasterDecodeRGBA(&header, data.data(), (RwUInt32)data.size(),
                                rgba.data()));
}

// the disc part: a TXD's textures from the disc's gta3.img
struct Chunk {
  uint32_t type, size, version;
};

void DumpTxd(const std::vector<uint8_t> &txd, const char *outFolder) {
  size_t p = 12 + 12 + 4; // TexDict, its struct
  Chunk dict;
  memcpy(&dict, txd.data(), sizeof(dict));
  size_t end = 12 + dict.size;
  while (p + 12 <= end && p + 12 <= txd.size()) {
    Chunk chunk;
    memcpy(&chunk, &txd[p], sizeof(chunk));
    if (chunk.type == 0x15) {
      size_t q = p + 12;
      Chunk c;
      memcpy(&c, &txd[q], 12); // platform struct
      q += 12 + c.size;
      memcpy(&c, &txd[q], 12); // name
      std::string name((const char *)&txd[q + 12]);
      q += 12 + c.size;
      memcpy(&c, &txd[q], 12); // mask
      q += 12 + c.size;
      q += 12; // the raster's struct
      memcpy(&c, &txd[q], 12);
      SkyNativeRasterHeader header;
      memset(&header, 0, sizeof(header));
      memcpy(&header, &txd[q + 12],
             c.size < sizeof(header) ? c.size : sizeof(header));
      q += 12 + c.size;
      memcpy(&c, &txd[q], 12);
      std::vector<uint8_t> rgba((size_t)header.width * header.height * 4);
      bool ok =
          header.width > 0 && header.height > 0 &&
          header.width <= SKYMAXRASTERSIZE &&
          header.height <= SKYMAXRASTERSIZE &&
          _rwSkyRasterDecodeRGBA(&header, &txd[q + 12], c.size, rgba.data());
      printf("%s: %dx%d depth %d: %s\n", name.c_str(), header.width,
             header.height, header.depth, ok ? "decoded" : "NOT DECODED");
      CHECK(ok);
      if (ok && outFolder) {
        std::string path = std::string(outFolder) + "/" + name + ".rgba";
        FILE *file = fopen(path.c_str(), "wb");
        if (file) {
          uint32_t size[2] = {(uint32_t)header.width, (uint32_t)header.height};
          fwrite(size, sizeof(size), 1, file);
          fwrite(rgba.data(), rgba.size(), 1, file);
          fclose(file);
        }
      }
    }
    p += 12 + chunk.size;
  }
}

void Disc(int argc, char **argv) {
  const char *disc = getenv("GTASA_PS2_DISC");
  if (disc == nullptr || argc < 2) {
    printf("ps2_texture: no GTASA_PS2_DISC and TXD names, the disc's TXDs "
           "skipped\n");
    return;
  }
  std::string path = std::string(disc) + "/MODELS/GTA3.IMG";
  FILE *image = fopen(path.c_str(), "rb");
  CHECK(image != nullptr);
  if (image == nullptr)
    return;
  char tag[4];
  uint32_t count = 0;
  if (fread(tag, 4, 1, image) != 1 || fread(&count, 4, 1, image) != 1)
    count = 0;
  std::vector<uint8_t> directory(count * 32);
  if (count && fread(directory.data(), directory.size(), 1, image) != 1)
    count = 0;
  for (int a = 1; a < argc; a++) {
    for (uint32_t e = 0; e < count; e++) {
      const uint8_t *entry = &directory[e * 32];
      // "*" takes every TXD of the image
      const char *name = (const char *)entry + 8;
      bool every = strcmp(argv[a], "*") == 0 && strstr(name, ".txd") != nullptr;
      if (!every && strncasecmp(name, argv[a], 24) != 0)
        continue;
      uint32_t offset;
      uint16_t sectors;
      memcpy(&offset, entry, 4);
      memcpy(&sectors, entry + 4, 2);
      std::vector<uint8_t> txd((size_t)sectors * 2048);
      fseek(image, (long)offset * 2048, SEEK_SET);
      if (fread(txd.data(), txd.size(), 1, image) == 1)
        DumpTxd(txd, getenv("GTASA_PS2_OUT"));
    }
  }
  fclose(image);
}

} // namespace

int main(int argc, char **argv) {
  Palettised(8, 128, 64);
  Palettised(8, 16, 4);
  Palettised(4, 64, 32);
  Palettised(4, 32, 4);
  TrueColour();
  Damaged();
  Disc(argc, argv);
  if (failures)
    return 1;
  printf("ps2_texture: ok\n");
  return 0;
}
