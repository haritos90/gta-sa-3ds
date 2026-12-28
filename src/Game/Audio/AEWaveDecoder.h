#pragma once

#include "AEDataStream.h"
#include "AEStreamingDecoder.h"
#include <windows.h>

class CAEDataStream;

// #4452: the chunk tags' 4 characters ("RIFF", "WAVE", "fmt ", "data")

struct WaveHeader {
  BYTE RIFF[4];
  DWORD dwRiffSize;
  BYTE WAVE[4];
  BYTE fmt_[4];
  DWORD dwFmtSize;
  WORD wCompression;
  WORD wChnls;
  DWORD dwSRate;
  DWORD BytesPerSec;
  WORD wBlkAlign;
  WORD BitsPerSample;
  BYTE DATA[4];
  DWORD dwDataSize;
};

class CAEWaveDecoder : public CAEStreamingDecoder {
  bool m_bInitialised;
  CAEDataStream *m_pStream;
  WaveHeader m_header;
#ifdef PLATFORM_3DS
  long m_dataOffset;
  long m_dataSize;
#endif

public:
  CAEWaveDecoder(CAEDataStream *);
  ~CAEWaveDecoder() override;
  long int FillBuffer(void *dest, long unsigned int destSize) override;
  long int GetStreamLengthMs() override;
  long int GetStreamPlayTimeMs() override;
  void SetCursor(long unsigned int ms) override;
  long int GetSampleRate() override;
  bool Initialise() override;
  static bool IsAvailable();
  int GetStreamID() override { return m_pStream->m_ID; }
};
