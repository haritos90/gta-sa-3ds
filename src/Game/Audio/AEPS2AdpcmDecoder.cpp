#include "AEPS2AdpcmDecoder.h"
#include "AEDataStream.h"
#include "AEPS2Adpcm.h"

#include <limits.h>
#include <string.h>

namespace {

// Cap stream spans to both signed long and int limits returned by Seek.
static const uint64_t kMaxSeekOffset =
    (uint64_t)LONG_MAX < (uint64_t)INT_MAX ? (uint64_t)LONG_MAX
                                           : (uint64_t)INT_MAX;

inline uint16_t ReadU16LE(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline uint32_t ReadU32LE(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

} // namespace

CAEPS2AdpcmDecoder::CAEPS2AdpcmDecoder(CAEDataStream *dataStream,
                                       bool bCheckLength)
    : CAEStreamingDecoder(dataStream), m_bInitialised(false),
      m_bCheckLength(bCheckLength), m_sampleRate(0u), m_channels(0u),
      m_totalFrames(0u), m_chunkAdpcmBytes(0u), m_currentFrame(0u),
      m_nextDecodeFrame(0u), m_unitBlockIdx(0u), m_blockFramesValid(0u),
      m_blockCursorFrame(0u), m_readBufPos(0u), m_readBufLen(0u) {
  m_s1[0] = 0;
  m_s1[1] = 0;
  m_s2[0] = 0;
  m_s2[1] = 0;
}

CAEPS2AdpcmDecoder::~CAEPS2AdpcmDecoder() {}

bool CAEPS2AdpcmDecoder::Initialise() {
  m_bInitialised = false;
  if (!m_pStream)
    return false;

  if (m_pStream->Seek(0, FILE_BEGIN) < 0)
    return false;
  uint8_t header[kHeaderBytes];
  if (m_pStream->FillBuffer(header, sizeof(header)) != sizeof(header))
    return false;

  if (header[0] != 'P' || header[1] != '2' || header[2] != 'A' ||
      header[3] != 'D')
    return false;

  const uint16_t sampleRate = ReadU16LE(header + 4);
  const uint16_t channels = ReadU16LE(header + 6);
  const uint32_t totalFrames = ReadU32LE(header + 8);
  const uint32_t chunkAdpcmBytes = ReadU32LE(header + 12);

  if (sampleRate < 8000u || sampleRate > 48000u)
    return false;
  if (channels != 1u && channels != 2u)
    return false;
  if (totalFrames == 0u)
    return false;
  if (chunkAdpcmBytes < 16u || chunkAdpcmBytes > kMaxChunkAdpcmBytes ||
      (chunkAdpcmBytes & 15u) != 0u)
    return false;

  const uint64_t totalBlocks = ((uint64_t)totalFrames + 27ULL) / 28ULL;
  const uint64_t blocksPerUnit = (uint64_t)(chunkAdpcmBytes / 16u);
  const uint64_t totalUnits =
      (totalBlocks + blocksPerUnit - 1ULL) / blocksPerUnit;
  const uint64_t unitBytes = (uint64_t)chunkAdpcmBytes * (uint64_t)channels;
  const uint64_t streamStart = (uint64_t)m_pStream->GetStart();
  if (streamStart > kMaxSeekOffset ||
      (uint64_t)kHeaderBytes > kMaxSeekOffset - streamStart)
    return false;
  const uint64_t maxPayloadBytes =
      kMaxSeekOffset - streamStart - (uint64_t)kHeaderBytes;
  if (totalUnits > maxPayloadBytes / unitBytes)
    return false;
  const uint64_t requiredBytes =
      (uint64_t)kHeaderBytes + totalUnits * unitBytes;
  if (requiredBytes > (uint64_t)m_pStream->GetSize())
    return false;

  m_sampleRate = sampleRate;
  m_channels = channels;
  m_totalFrames = totalFrames;
  m_chunkAdpcmBytes = chunkAdpcmBytes;
  m_currentFrame = 0u;
  m_nextDecodeFrame = 0u;
  m_unitBlockIdx = 0u;
  m_blockFramesValid = 0u;
  m_blockCursorFrame = 0u;
  m_readBufPos = 0u;
  m_readBufLen = 0u;
  m_s1[0] = 0;
  m_s1[1] = 0;
  m_s2[0] = 0;
  m_s2[1] = 0;
  m_bInitialised = true;

  if (m_bCheckLength && GetStreamLengthMs() < MIN_STREAM_LENGTH_MS) {
    m_bInitialised = false;
    return false;
  }

  return true;
}

bool CAEPS2AdpcmDecoder::EnsureInterleaveUnit() {
  const uint32_t unitBytes = m_chunkAdpcmBytes * (uint32_t)m_channels;
  if (m_readBufLen - m_readBufPos >= unitBytes)
    return true;

  const uint32_t rem = m_readBufLen - m_readBufPos;
  if (rem > 0u && m_readBufPos > 0u)
    memmove(m_readBuf, m_readBuf + m_readBufPos, rem);
  m_readBufPos = 0u;
  m_readBufLen = rem;

  while (m_readBufLen < unitBytes) {
    const size_t space = kReadBufBytes - m_readBufLen;
    const size_t got = m_pStream->FillBuffer(m_readBuf + m_readBufLen, space);
    if (got == 0u)
      return false;
    m_readBufLen += (uint32_t)got;
  }
  return true;
}

bool CAEPS2AdpcmDecoder::DecodeNextBlockDirect(int16_t *outInterleaved) {
  if (!EnsureInterleaveUnit())
    return false;

  const uint8_t *unit = m_readBuf + m_readBufPos;
  const uint32_t blockOff = m_unitBlockIdx * 16u;

  if (m_channels == 2u) {
    int16_t left[28];
    int16_t right[28];
    AEPS2DecodeAdpcmBlock(unit + blockOff, left, m_s1[0], m_s2[0]);
    AEPS2DecodeAdpcmBlock(unit + m_chunkAdpcmBytes + blockOff, right, m_s1[1],
                          m_s2[1]);
    for (int i = 0; i < 28; i++) {
      outInterleaved[i * 2] = left[i];
      outInterleaved[i * 2 + 1] = right[i];
    }
  } else {
    int16_t mono[28];
    AEPS2DecodeAdpcmBlock(unit + blockOff, mono, m_s1[0], m_s2[0]);
    // Duplicate mono samples into stereo pairs for the streaming channel.
    for (int i = 0; i < 28; i++) {
      outInterleaved[i * 2] = mono[i];
      outInterleaved[i * 2 + 1] = mono[i];
    }
  }

  m_unitBlockIdx++;
  if (m_unitBlockIdx >= m_chunkAdpcmBytes / 16u) {
    m_unitBlockIdx = 0u;
    m_readBufPos += m_chunkAdpcmBytes * (uint32_t)m_channels;
  }
  return true;
}

bool CAEPS2AdpcmDecoder::DecodeNextBlockToPcm() {
  if (m_nextDecodeFrame >= m_totalFrames)
    return false;
  if (!DecodeNextBlockDirect(m_pcmBlock))
    return false;

  const uint32_t left = m_totalFrames - m_nextDecodeFrame;
  m_blockFramesValid = left < 28u ? left : 28u;
  m_blockCursorFrame = 0u;
  m_nextDecodeFrame += m_blockFramesValid;
  return true;
}

long CAEPS2AdpcmDecoder::FillBuffer(void *buf, unsigned long bytes) {
  if (!m_bInitialised || !buf || bytes < 4ul)
    return 0;

  const uint64_t maxReturnFrames =
      (uint64_t)(LONG_MAX / 4l) < (uint64_t)(UINT32_MAX / 4u)
          ? (uint64_t)(LONG_MAX / 4l)
          : (uint64_t)(UINT32_MAX / 4u);
  uint64_t wantFrames64 = (uint64_t)(bytes >> 2);
  if (wantFrames64 > maxReturnFrames)
    wantFrames64 = maxReturnFrames;
  uint32_t wantFrames = (uint32_t)wantFrames64;
  int16_t *out = (int16_t *)buf;
  uint32_t writtenFrames = 0u;

  while (writtenFrames < wantFrames && m_currentFrame < m_totalFrames) {
    if (m_blockCursorFrame < m_blockFramesValid) {
      const uint32_t avail = m_blockFramesValid - m_blockCursorFrame;
      const uint32_t need = wantFrames - writtenFrames;
      const uint32_t take = avail < need ? avail : need;
      memcpy(out + (size_t)writtenFrames * 2u,
             m_pcmBlock + (size_t)m_blockCursorFrame * 2u,
             (size_t)take * 4u);
      m_blockCursorFrame += take;
      m_currentFrame += take;
      writtenFrames += take;
      continue;
    }

    if (wantFrames - writtenFrames >= 28u &&
        m_totalFrames - m_nextDecodeFrame >= 28u) {
      if (!DecodeNextBlockDirect(out + (size_t)writtenFrames * 2u))
        break;
      m_nextDecodeFrame += 28u;
      m_currentFrame += 28u;
      writtenFrames += 28u;
      continue;
    }

    if (!DecodeNextBlockToPcm())
      break;
  }

  return (long)(writtenFrames * 4u);
}

long CAEPS2AdpcmDecoder::GetStreamLengthMs() {
  if (!m_bInitialised || m_sampleRate == 0u)
    return -1;
  return (long)(((uint64_t)m_totalFrames * 1000ULL) / (uint64_t)m_sampleRate);
}

long CAEPS2AdpcmDecoder::GetStreamPlayTimeMs() {
  if (!m_bInitialised || m_sampleRate == 0u)
    return -1;
  return (long)(((uint64_t)m_currentFrame * 1000ULL) / (uint64_t)m_sampleRate);
}

void CAEPS2AdpcmDecoder::SetCursor(unsigned long timeMs) {
  if (!m_bInitialised || !m_pStream)
    return;

  uint32_t targetFrame = 0u;
  if (timeMs > 1ul) {
    if (m_sampleRate == 0u ||
        (uint64_t)timeMs > UINT64_MAX / (uint64_t)m_sampleRate) {
      targetFrame = m_totalFrames;
    } else {
      const uint64_t targetFrame64 =
          ((uint64_t)timeMs * (uint64_t)m_sampleRate) / 1000ULL;
      targetFrame = targetFrame64 > (uint64_t)m_totalFrames
                        ? m_totalFrames
                        : (uint32_t)targetFrame64;
    }
  }

  m_readBufPos = 0u;
  m_readBufLen = 0u;
  m_unitBlockIdx = 0u;
  m_blockFramesValid = 0u;
  m_blockCursorFrame = 0u;
  m_s1[0] = 0;
  m_s1[1] = 0;
  m_s2[0] = 0;
  m_s2[1] = 0;

  if (targetFrame >= m_totalFrames) {
    m_currentFrame = m_totalFrames;
    m_nextDecodeFrame = m_totalFrames;
    return;
  }

  const uint32_t targetBlock = targetFrame / 28u;
  const uint32_t preRollBlock =
      targetBlock > kPreRollBlocks ? targetBlock - kPreRollBlocks : 0u;
  const uint32_t blocksPerUnit = m_chunkAdpcmBytes / 16u;
  const uint32_t unitIndex = preRollBlock / blocksPerUnit;
  const uint32_t unitFirstBlock = unitIndex * blocksPerUnit;
  const uint32_t unitBytes = m_chunkAdpcmBytes * (uint32_t)m_channels;
  const uint64_t byteOffset =
      (uint64_t)kHeaderBytes + (uint64_t)unitIndex * (uint64_t)unitBytes;

  const uint64_t streamStart = (uint64_t)m_pStream->GetStart();
  if (streamStart > kMaxSeekOffset ||
      byteOffset > kMaxSeekOffset - streamStart ||
      m_pStream->Seek((long)byteOffset, FILE_BEGIN) < 0) {
    m_currentFrame = m_totalFrames;
    m_nextDecodeFrame = m_totalFrames;
    return;
  }
  m_currentFrame = unitFirstBlock * 28u;
  m_nextDecodeFrame = m_currentFrame;

  // Decode pre-roll blocks to warm filter history before the exact target.
  while (m_currentFrame < targetFrame) {
    if (m_blockCursorFrame >= m_blockFramesValid) {
      if (!DecodeNextBlockToPcm())
        break;
    }
    const uint32_t avail = m_blockFramesValid - m_blockCursorFrame;
    const uint32_t need = targetFrame - m_currentFrame;
    const uint32_t skip = avail < need ? avail : need;
    m_blockCursorFrame += skip;
    m_currentFrame += skip;
  }
}

long CAEPS2AdpcmDecoder::GetSampleRate() {
  if (!m_bInitialised)
    return -1;
  return (long)m_sampleRate;
}

int CAEPS2AdpcmDecoder::GetStreamID() {
  return m_pStream ? m_pStream->m_ID : -1;
}
