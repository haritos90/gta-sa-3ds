// PC's QuickTime decoder (the original's AudioFileQT.cpp), for the user's
// tracks that Windows Media and the others can't read (.aac, .m4a, .mov, .mp3).
// Android doesn't have it. Every sa_modern build decodes them with FFmpeg
// instead (port/linux/audio/usertracks_ffmpeg.cpp, which defines the class),
// keeping PC's interface.
#pragma once

#include "AEStreamingDecoder.h"

class CAudioFileQT : public CAEStreamingDecoder {
  char *m_pPath;
  bool m_bInitialised;
  struct tPortAudioFile *m_pFile; // FFmpeg's, in place of QuickTime's movie,
                                  // media and sound converter
  int m_nTrackID;
  long m_nLengthMs;
  long m_nSampleRate;
  float m_fSamplesPerMs;

public:
  CAudioFileQT(char *pPath, int TrackID);
  bool Initialise() override;
  long FillBuffer(void *, unsigned long) override;
  long GetStreamLengthMs() override;
  long GetStreamPlayTimeMs() override;
  void SetCursor(unsigned long) override;
  long GetSampleRate() override;
  ~CAudioFileQT() override;
  int GetStreamID() override;
};

// whether the decoder is there (PC loads QuickTime's DLLs for the user track
// player): FFmpeg is linked in
bool loadQuickTime();
void unloadQuickTime();
