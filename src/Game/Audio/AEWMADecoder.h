// PC's Windows Media decoder (the original's AEWMADecoder.cpp), for the user
// track player, and its DLL, loaded for it. Android doesn't have it; every
// sa_modern build decodes the tracks with FFmpeg instead
#pragma once

#include "AEStreamingDecoder.h"

class CAEWMADecoder : public CAEStreamingDecoder {
  // FFmpeg reading the track's data stream, as wmvcore's sync reader reads it
  // on PC (port/linux/audio/ usertracks_ffmpeg.cpp, which defines the class in
  // every sa_modern build)
  bool m_bInitialised;
  struct tPortAudioFile *m_pFile;

public:
  CAEWMADecoder(CAEDataStream *dataStream);
  bool Initialise() override;
  long FillBuffer(void *, unsigned long) override;
  long GetStreamLengthMs() override;
  long GetStreamPlayTimeMs() override;
  void SetCursor(unsigned long) override;
  long GetSampleRate() override;
  ~CAEWMADecoder() override;
  int GetStreamID() override;
};

bool loadWmvcore();
void unloadWmvcore();
