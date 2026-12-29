#include "AEPS2Adpcm.h"
#include "PC/GlobalSpeechContexts.h"
#include "PC/SpeechContexts.h"

#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(PLATFORM_3DS) && defined(__3DS__)
#include "paths_public_3ds.h"
#include <sys/stat.h>
#endif

#if defined(PLATFORM_3DS) && !defined(__3DS__) && defined(fopen)
// Host tests build without the 3DS path wrapper, so call libc fopen directly.
#undef fopen
#endif

namespace {

static const uint32_t kPS2AudioVersion = 1u;
static const size_t kPS2AudioMaxFileBytes = 256u * 1024u;
static const int16_t kPainSpeechRows = 22;

static const int32_t kSpuFilter0[5] = {0, 60, 115, 98, 122};
static const int32_t kSpuFilter1[5] = {0, 0, -52, -55, -60};

struct PS2AudioTables {
  int32_t scriptBanksLookup[PS2A_SCRIPT_BANKS_COUNT];
  uint8_t genSpeechLookup[PS2A_GEN_ROWS][PS2A_GEN_VOICES][2];
  int16_t plySpeechLookup[PS2A_PLY_MAX_ROWS][PS2A_PLY_VOICES][2];
  int16_t gfdSpeechLookup[PS2A_GFD_MAX_ROWS][PS2A_GFD_VOICES][2];
  int16_t speechContextLookup[PS2A_CTX_MAX_ROWS][PS2A_CTX_COLS];
};

PS2AudioTables *s_tables = nullptr;
uint32_t s_flags = 0u;
int32_t s_scriptNullBank = -1;
int32_t s_scannerBankBase = -1;
uint32_t s_removedCtxCount = 0u;
int16_t s_removedCtxIds[PS2A_MAX_REMOVED_CTX];
static const uint32_t kPS2AudioValidFlags =
    PS2A_FLAG_SFX_ADPCM | PS2A_FLAG_STREAMS_ADPCM;
static const int32_t kPS2MaxBankId = 32767;
static const int32_t kPS2ScannerBankSpan = 5;
static const int16_t kPS2MaxSoundId = 400;

bool s_active = false;

inline bool LoadActive() {
#if defined(__GNUC__) || defined(__clang__)
  return __atomic_load_n(&s_active, __ATOMIC_ACQUIRE);
#else
  return s_active;
#endif
}

inline void StoreActive(bool active) {
#if defined(__GNUC__) || defined(__clang__)
  __atomic_store_n(&s_active, active, __ATOMIC_RELEASE);
#else
  s_active = active;
#endif
}

inline bool IsSpuTerminatorBlock(const uint8_t block[16]) {
  if (block[0] != 0x00u || block[1] != 0x07u)
    return false;
  const uint8_t fill = block[2];
  if (fill != 0x77u && fill != 0x00u)
    return false;
  for (int i = 3; i < 16; i++) {
    if (block[i] != fill)
      return false;
  }
  return true;
}

struct PS2AudioCleanupGuard {
  ~PS2AudioCleanupGuard() { AEPS2AudioShutdown(); }
};
PS2AudioCleanupGuard s_cleanupGuard;

inline uint16_t ReadU16LE(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline int16_t ReadI16LE(const uint8_t *p) {
  return (int16_t)ReadU16LE(p);
}

inline uint32_t ReadU32LE(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

inline int32_t ReadI32LE(const uint8_t *p) {
  return (int32_t)ReadU32LE(p);
}

inline int16_t ClampS16(int32_t v) {
#if defined(__ARM_ARCH_6K__) || defined(__ARM_ARCH_6__) ||                     \
    defined(__ARM_FEATURE_SAT)
  int32_t res;
  __asm__("ssat %0, #16, %1" : "=r"(res) : "r"(v));
  return (int16_t)res;
#else
  if (v < -32768)
    return -32768;
  if (v > 32767)
    return 32767;
  return (int16_t)v;
#endif
}

inline int16_t TranslateRawContext(int16_t ctx, const int16_t *removedIds,
                                   uint32_t removedCount) {
  if (ctx < 0)
    return ctx;
  for (uint32_t i = 0u; i < removedCount; i++) {
    if (ctx >= removedIds[i])
      ctx = (int16_t)(ctx + 1);
  }
  return ctx;
}

} // namespace

void AEPS2AudioShutdown() {
  StoreActive(false);
#if defined(__GNUC__) || defined(__clang__)
  PS2AudioTables *tables =
      __atomic_exchange_n(&s_tables, nullptr, __ATOMIC_ACQ_REL);
  __atomic_store_n(&s_flags, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&s_scriptNullBank, -1, __ATOMIC_RELEASE);
  __atomic_store_n(&s_scannerBankBase, -1, __ATOMIC_RELEASE);
  __atomic_store_n(&s_removedCtxCount, 0u, __ATOMIC_RELEASE);
#else
  PS2AudioTables *tables = s_tables;
  s_tables = nullptr;
  s_flags = 0u;
  s_scriptNullBank = -1;
  s_scannerBankBase = -1;
  s_removedCtxCount = 0u;
#endif
  for (uint32_t i = 0u; i < PS2A_MAX_REMOVED_CTX; i++)
    s_removedCtxIds[i] = -1;
  delete tables;
}

bool AEPS2AudioLoadFromMemory(const uint8_t *data, size_t size) {
  AEPS2AudioShutdown();

  if (!data || size < PS2A_HEADER_BYTES)
    return false;

  if (data[0] != 'P' || data[1] != 'S' || data[2] != '2' || data[3] != 'A')
    return false;

  const uint32_t version = ReadU32LE(data + 4);
  const uint32_t flags = ReadU32LE(data + 8);
  const int32_t scriptNullBank = ReadI32LE(data + 12);
  const int32_t scannerBankBase = ReadI32LE(data + 16);
  const uint32_t removedCtxCount = ReadU32LE(data + 20);
  const uint16_t plyRows = ReadU16LE(data + 24);
  const uint16_t gfdRows = ReadU16LE(data + 26);
  const uint16_t ctxRows = ReadU16LE(data + 28);
  const uint16_t reserved = ReadU16LE(data + 30);

  if (version != kPS2AudioVersion || reserved != 0u)
    return false;
  if ((flags & ~kPS2AudioValidFlags) != 0u)
    return false;
  if (scriptNullBank < 0 || scriptNullBank > kPS2MaxBankId)
    return false;
  if (scannerBankBase < 0 ||
      scannerBankBase > kPS2MaxBankId - kPS2ScannerBankSpan)
    return false;
  if (removedCtxCount > PS2A_MAX_REMOVED_CTX)
    return false;
  if (plyRows > PS2A_PLY_MAX_ROWS || gfdRows > PS2A_GFD_MAX_ROWS ||
      ctxRows > PS2A_CTX_MAX_ROWS)
    return false;
  if ((uint32_t)ctxRows + removedCtxCount > PS2A_CTX_MAX_ROWS)
    return false;

  const size_t removedBytes = PS2A_MAX_REMOVED_CTX * sizeof(int16_t);
  const size_t scriptBankBytes = PS2A_SCRIPT_BANKS_COUNT * sizeof(int32_t);
  const size_t genBytes = PS2A_GEN_ROWS * PS2A_GEN_VOICES * 2u;
  const size_t plyBytes = (size_t)plyRows * PS2A_PLY_VOICES * 2u * sizeof(int16_t);
  const size_t gfdBytes = (size_t)gfdRows * PS2A_GFD_VOICES * 2u * sizeof(int16_t);
  const size_t ctxBytes = (size_t)ctxRows * PS2A_CTX_COLS * sizeof(int16_t);
  const size_t expectedSize = PS2A_HEADER_BYTES + removedBytes +
                              scriptBankBytes + genBytes + plyBytes + gfdBytes +
                              ctxBytes;
  if (size != expectedSize)
    return false;

  size_t off = PS2A_HEADER_BYTES;
  int16_t removedIds[PS2A_MAX_REMOVED_CTX];
  const uint32_t expandedRows = (uint32_t)ctxRows + removedCtxCount;
  for (uint32_t i = 0u; i < PS2A_MAX_REMOVED_CTX; i++) {
    removedIds[i] = ReadI16LE(data + off);
    off += sizeof(int16_t);
  }
  for (uint32_t i = 0u; i < removedCtxCount; i++) {
    if (removedIds[i] < 0 || (uint32_t)removedIds[i] >= expandedRows)
      return false;
    if (i > 0u && removedIds[i] <= removedIds[i - 1u])
      return false;
  }
  for (uint32_t i = removedCtxCount; i < PS2A_MAX_REMOVED_CTX; i++) {
    if (removedIds[i] != -1)
      return false;
  }

  int32_t scriptBanks[PS2A_SCRIPT_BANKS_COUNT];
  for (uint32_t i = 0u; i < PS2A_SCRIPT_BANKS_COUNT; i++) {
    scriptBanks[i] = ReadI32LE(data + off);
    off += sizeof(int32_t);
    if (scriptBanks[i] < -1 || scriptBanks[i] > kPS2MaxBankId)
      return false;
  }

  PS2AudioTables *tables = new (std::nothrow) PS2AudioTables;
  if (!tables)
    return false;

  memcpy(tables->scriptBanksLookup, scriptBanks, sizeof(scriptBanks));
  memcpy(tables->genSpeechLookup, data + off, genBytes);
  off += genBytes;

  // Unused generic speech slots use FirstID == 255 and ignore LastID.
  for (uint32_t r = 0u; r < PS2A_GEN_ROWS; r++) {
    for (uint32_t v = 0u; v < PS2A_GEN_VOICES; v++) {
      const uint8_t first = tables->genSpeechLookup[r][v][0];
      const uint8_t last = tables->genSpeechLookup[r][v][1];
      if (!(first == 255u || (first < 255u && last < 255u && first <= last))) {
        delete tables;
        return false;
      }
    }
  }

  for (uint32_t r = 0u; r < PS2A_PLY_MAX_ROWS; r++) {
    for (uint32_t v = 0u; v < PS2A_PLY_VOICES; v++) {
      if (r < plyRows) {
        const int16_t first = ReadI16LE(data + off);
        const int16_t last = ReadI16LE(data + off + 2);
        off += 4u;
        if (!((first == -1 && last == -1) ||
              (first >= 0 && first <= last && last < kPS2MaxSoundId))) {
          delete tables;
          return false;
        }
        tables->plySpeechLookup[r][v][0] = first;
        tables->plySpeechLookup[r][v][1] = last;
      } else {
        tables->plySpeechLookup[r][v][0] = -1;
        tables->plySpeechLookup[r][v][1] = -1;
      }
    }
  }

  for (uint32_t r = 0u; r < PS2A_GFD_MAX_ROWS; r++) {
    for (uint32_t v = 0u; v < PS2A_GFD_VOICES; v++) {
      if (r < gfdRows) {
        const int16_t first = ReadI16LE(data + off);
        const int16_t last = ReadI16LE(data + off + 2);
        off += 4u;
        if (!((first == -1 && last == -1) ||
              (first >= 0 && first <= last && last < kPS2MaxSoundId))) {
          delete tables;
          return false;
        }
        tables->gfdSpeechLookup[r][v][0] = first;
        tables->gfdSpeechLookup[r][v][1] = last;
      } else {
        tables->gfdSpeechLookup[r][v][0] = -1;
        tables->gfdSpeechLookup[r][v][1] = -1;
      }
    }
  }

  for (uint32_t r = 0u; r < PS2A_CTX_MAX_ROWS; r++) {
    for (uint32_t c = 0u; c < PS2A_CTX_COLS; c++)
      tables->speechContextLookup[r][c] = -1;
  }

  // Expand compact PS2 rows into PC slots while keeping gap rows scannable.
  uint32_t srcRow = 0u;
  uint32_t remIdx = 0u;
  for (uint32_t dstRow = 0u; dstRow < expandedRows; dstRow++) {
    if (remIdx < removedCtxCount && dstRow == (uint32_t)removedIds[remIdx]) {
      tables->speechContextLookup[dstRow][0] = (int16_t)dstRow;
      for (uint32_t c = 1u; c < 6u; c++)
        tables->speechContextLookup[dstRow][c] = -1;
      tables->speechContextLookup[dstRow][6] = 0;
      tables->speechContextLookup[dstRow][7] = 0;
      remIdx++;
    } else if (srcRow < ctxRows) {
      const uint8_t *rowPtr = data + off + (size_t)srcRow * 16u;
      const int16_t rawId = ReadI16LE(rowPtr);
      if (rawId < 0 || rawId > (int16_t)CONTEXT_GLOBAL_END) {
        delete tables;
        return false;
      }
      const int16_t translatedId =
          TranslateRawContext(rawId, removedIds, removedCtxCount);
      if (translatedId < 0 || translatedId > (int16_t)CONTEXT_GLOBAL_END) {
        delete tables;
        return false;
      }
      tables->speechContextLookup[dstRow][0] = translatedId;
      for (uint32_t c = 1u; c < PS2A_CTX_COLS; c++)
        tables->speechContextLookup[dstRow][c] = ReadI16LE(rowPtr + c * 2u);

      const bool isPain = translatedId > CONTEXT_GLOBAL_PAIN_START &&
                          translatedId < CONTEXT_GLOBAL_PAIN_END;
      const int16_t colLimits[5] = {
          isPain ? kPainSpeechRows : (int16_t)PS2A_GEN_ROWS,
          isPain ? kPainSpeechRows : (int16_t)CONTEXT_EMG_END,
          isPain ? kPainSpeechRows : (int16_t)plyRows,
          isPain ? kPainSpeechRows : (int16_t)CONTEXT_GNG_END,
          isPain ? kPainSpeechRows : (int16_t)gfdRows,
      };
      for (uint32_t c = 1u; c <= 5u; c++) {
        const int16_t val = tables->speechContextLookup[dstRow][c];
        if (val != -1 && (val < 0 || val >= colLimits[c - 1u])) {
          delete tables;
          return false;
        }
      }
      if (tables->speechContextLookup[dstRow][6] < 0 ||
          (tables->speechContextLookup[dstRow][7] != 0 &&
           tables->speechContextLookup[dstRow][7] != 1)) {
        delete tables;
        return false;
      }
      srcRow++;
    }
  }

  for (uint32_t i = 0u; i < PS2A_MAX_REMOVED_CTX; i++)
    s_removedCtxIds[i] = i < removedCtxCount ? removedIds[i] : -1;
#if defined(__GNUC__) || defined(__clang__)
  __atomic_store_n(&s_removedCtxCount, removedCtxCount, __ATOMIC_RELEASE);
  __atomic_store_n(&s_scriptNullBank, scriptNullBank, __ATOMIC_RELEASE);
  __atomic_store_n(&s_scannerBankBase, scannerBankBase, __ATOMIC_RELEASE);
  __atomic_store_n(&s_flags, flags, __ATOMIC_RELEASE);
  __atomic_store_n(&s_tables, tables, __ATOMIC_RELEASE);
#else
  s_removedCtxCount = removedCtxCount;
  s_scriptNullBank = scriptNullBank;
  s_scannerBankBase = scannerBankBase;
  s_flags = flags;
  s_tables = tables;
#endif
  StoreActive(true);
  return true;
}

bool AEPS2AudioLoad(const char *path) {
  AEPS2AudioShutdown();

  if (!path || !path[0])
    return false;

#if defined(PLATFORM_3DS) && defined(__3DS__)
  // Check existence silently so absent optional metadata does not log open failures.
  struct stat info;
  if (!PortStatPath(path, &info) || !S_ISREG(info.st_mode))
    return false;
#endif

  FILE *fp = fopen(path, "rb");
  if (!fp)
    return false;

  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return false;
  }
  const long fileSize = ftell(fp);
  if (fileSize < (long)PS2A_HEADER_BYTES ||
      (size_t)fileSize > kPS2AudioMaxFileBytes) {
    fclose(fp);
    return false;
  }
  if (fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return false;
  }

  uint8_t *buf = (uint8_t *)malloc((size_t)fileSize);
  if (!buf) {
    fclose(fp);
    return false;
  }

  const size_t got = fread(buf, 1u, (size_t)fileSize, fp);
  fclose(fp);

  bool ok = false;
  if (got == (size_t)fileSize)
    ok = AEPS2AudioLoadFromMemory(buf, got);
  free(buf);
  return ok;
}

bool AEPS2AudioActive() { return LoadActive(); }

bool AEPS2AudioUsesAdpcmSfx() {
  return LoadActive() && ((s_flags & PS2A_FLAG_SFX_ADPCM) != 0u);
}

bool AEPS2AudioUsesAdpcmStreams() {
  return LoadActive() && ((s_flags & PS2A_FLAG_STREAMS_ADPCM) != 0u);
}

const int32_t *AEPS2ScriptBanksLookup() {
  return LoadActive() && s_tables ? s_tables->scriptBanksLookup : nullptr;
}

int32_t AEPS2ScriptNullBank() { return LoadActive() ? s_scriptNullBank : -1; }

int32_t AEPS2ScannerBankBase() { return LoadActive() ? s_scannerBankBase : -1; }

int16_t AEPS2ResolveScannerBank(int16_t pcFallback) {
  if (!LoadActive())
    return pcFallback;
#if defined(__GNUC__) || defined(__clang__)
  const int32_t base = __atomic_load_n(&s_scannerBankBase, __ATOMIC_ACQUIRE);
#else
  const int32_t base = s_scannerBankBase;
#endif
  return base >= 0 ? (int16_t)base : pcFallback;
}

int16_t AEPS2ResolveScriptNullBank(int16_t pcFallback) {
  if (!LoadActive())
    return pcFallback;
#if defined(__GNUC__) || defined(__clang__)
  const int32_t bank = __atomic_load_n(&s_scriptNullBank, __ATOMIC_ACQUIRE);
#else
  const int32_t bank = s_scriptNullBank;
#endif
  return bank >= 0 ? (int16_t)bank : pcFallback;
}

const uint8_t (*AEPS2GenSpeechLookup())[PS2A_GEN_VOICES][2] {
  return LoadActive() && s_tables ? s_tables->genSpeechLookup : nullptr;
}

const int16_t (*AEPS2PlySpeechLookup())[PS2A_PLY_VOICES][2] {
  return LoadActive() && s_tables ? s_tables->plySpeechLookup : nullptr;
}

const int16_t (*AEPS2GfdSpeechLookup())[PS2A_GFD_VOICES][2] {
  return LoadActive() && s_tables ? s_tables->gfdSpeechLookup : nullptr;
}

const int16_t (*AEPS2SpeechContextLookup())[PS2A_CTX_COLS] {
  return LoadActive() && s_tables ? s_tables->speechContextLookup : nullptr;
}

int32_t AEPS2TranslateScriptSpeechContext(int32_t ctx) {
  if (!LoadActive() || ctx <= 0 || ctx >= (int32_t)CONTEXT_GLOBAL_END)
    return ctx;
#if defined(__GNUC__) || defined(__clang__)
  const uint32_t removedCount =
      __atomic_load_n(&s_removedCtxCount, __ATOMIC_ACQUIRE);
#else
  const uint32_t removedCount = s_removedCtxCount;
#endif
  return (int32_t)TranslateRawContext((int16_t)ctx, s_removedCtxIds,
                                      removedCount);
}

void AEPS2DecodeAdpcmBlock(const uint8_t block[16], int16_t out[28],
                           int32_t &s1, int32_t &s2) {
  // Sony SPU2 terminator blocks mute the voice and reset predictor state to silence.
  if (IsSpuTerminatorBlock(block)) {
    memset(out, 0, 28u * sizeof(int16_t));
    s1 = 0;
    s2 = 0;
    return;
  }

  uint32_t shift = block[0] & 0x0Fu;
  if (shift > 12u)
    shift = 9u;
  uint32_t filter = block[0] >> 4;
  if (filter > 4u)
    filter = 4u;

  const int32_t f0 = kSpuFilter0[filter];
  const int32_t f1 = kSpuFilter1[filter];
  int32_t p1 = (int32_t)ClampS16(s1);
  int32_t p2 = (int32_t)ClampS16(s2);

  for (int k = 0; k < 14; k++) {
    const uint8_t packed = block[2 + k];
    const uint16_t n0 = (uint16_t)(packed & 0x0Fu);
    const uint16_t n1 = (uint16_t)(packed >> 4);

    int32_t v0 = ((int32_t)(int16_t)(n0 << 12) >> shift) +
                 ((p1 * f0 + p2 * f1 + 32) >> 6);
    const int16_t c0 = ClampS16(v0);
    out[k * 2] = c0;
    p2 = p1;
    p1 = (int32_t)c0;

    int32_t v1 = ((int32_t)(int16_t)(n1 << 12) >> shift) +
                 ((p1 * f0 + p2 * f1 + 32) >> 6);
    const int16_t c1 = ClampS16(v1);
    out[k * 2 + 1] = c1;
    p2 = p1;
    p1 = (int32_t)c1;
  }

  s1 = p1;
  s2 = p2;
}

size_t AEPS2DecodeAdpcmMono(const uint8_t *src, size_t srcBytes, int16_t *dst,
                            size_t dstSamples, int32_t *s1, int32_t *s2) {
  if (!dst || dstSamples == 0u)
    return 0u;

  int32_t p1 = s1 ? *s1 : 0;
  int32_t p2 = s2 ? *s2 : 0;
  size_t blocks = src ? (srcBytes / 16u) : 0u;
  size_t written = 0u;
  bool ended = false;

  while (blocks > 0u && dstSamples >= 28u && written <= dstSamples - 28u) {
    const uint8_t flags = src[1];
    AEPS2DecodeAdpcmBlock(src, dst + written, p1, p2);
    src += 16u;
    blocks--;
    written += 28u;
    if ((flags & 0x03u) == 0x01u) {
      ended = true;
      break;
    }
  }

  if (!ended && blocks > 0u && written < dstSamples) {
    int16_t tail[28];
    AEPS2DecodeAdpcmBlock(src, tail, p1, p2);
    const size_t copySamples = dstSamples - written;
    memcpy(dst + written, tail, copySamples * sizeof(int16_t));
    written = dstSamples;
  }

  if (written < dstSamples)
    memset(dst + written, 0, (dstSamples - written) * sizeof(int16_t));

  if (s1)
    *s1 = p1;
  if (s2)
    *s2 = p2;
  return written;
}

size_t AEPS2AdpcmToPcmBytes(size_t adpcmBytes) {
  const size_t blocks = adpcmBytes / 16u;
  return blocks <= SIZE_MAX / 56u ? blocks * 56u : 0u;
}

bool AEPS2StripSilentAdpcmLeadIn(const uint8_t **src, size_t *srcBytes,
                                 int *loopStartOffset) {
  if (!src || !*src || !srcBytes || !loopStartOffset)
    return false;
  if (*loopStartOffset != 16 || *srcBytes < 32u)
    return false;
  static const uint8_t kZeroBlock[16] = {};
  if (memcmp(*src, kZeroBlock, sizeof(kZeroBlock)) != 0)
    return false;
  *src += 16u;
  *srcBytes -= 16u;
  *loopStartOffset = 0;
  return true;
}
