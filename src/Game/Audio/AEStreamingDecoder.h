#pragma once

#include "AEDataStream.h"

// the shortest track a decoder takes (ms): the wave, WMA and QuickTime
// decoders' Initialise refuse anything shorter. Real name unknown: named as
// Android's AEWaveDecoder.h, which marks it its own (was 7000)
#define MIN_STREAM_LENGTH_MS 7000

class CAEStreamingDecoder {
protected:
  CAEDataStream *m_pStream;

  CAEStreamingDecoder(CAEDataStream *dataStream);

public:
  virtual bool Initialise() = 0;
  virtual long FillBuffer(void *, unsigned long) = 0;
  virtual long GetStreamLengthMs() = 0;
  virtual long GetStreamPlayTimeMs() = 0;
  virtual void SetCursor(unsigned long) = 0;
  virtual long GetSampleRate() = 0;
  virtual ~CAEStreamingDecoder();
  virtual int GetStreamID() = 0;
  // libGTASA's DWARF declares this (AEStreamingDecoder.h:47); no libGTASA unit
  // defines it
  unsigned int GetDataSize();
};
