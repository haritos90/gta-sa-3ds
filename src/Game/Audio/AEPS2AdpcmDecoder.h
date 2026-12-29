#pragma once

#include <stdint.h>

#include "AEStreamingDecoder.h"

class CAEDataStream;

class CAEPS2AdpcmDecoder : public CAEStreamingDecoder {
  static const uint32_t kHeaderBytes = 16u;
  static const uint32_t kMaxChunkAdpcmBytes = 2048u;
  static const uint32_t kReadBufBytes = 4096u;
  static const uint32_t kPreRollBlocks = 4u;

  bool m_bInitialised;
  bool m_bCheckLength;
  uint16_t m_sampleRate;
  uint16_t m_channels;
  uint32_t m_totalFrames;
  uint32_t m_chunkAdpcmBytes;
  uint32_t m_currentFrame;
  uint32_t m_nextDecodeFrame;
  uint32_t m_unitBlockIdx;
  uint32_t m_blockFramesValid;
  uint32_t m_blockCursorFrame;
  int32_t m_s1[2];
  int32_t m_s2[2];
  uint32_t m_readBufPos;
  uint32_t m_readBufLen;
  uint8_t m_readBuf[kReadBufBytes];
  int16_t m_pcmBlock[28 * 2];

  bool EnsureInterleaveUnit();
  bool DecodeNextBlockDirect(int16_t *outInterleaved);
  bool DecodeNextBlockToPcm();

public:
  CAEPS2AdpcmDecoder(CAEDataStream *dataStream, bool bCheckLength);
  bool Initialise() override;
  long FillBuffer(void *buf, unsigned long bytes) override;
  long GetStreamLengthMs() override;
  long GetStreamPlayTimeMs() override;
  void SetCursor(unsigned long timeMs) override;
  long GetSampleRate() override;
  ~CAEPS2AdpcmDecoder() override;
  int GetStreamID() override;
};
