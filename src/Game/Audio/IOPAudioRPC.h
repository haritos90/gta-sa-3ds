// Partial: declarations are added as decompiled units need them.
#pragma once

// the audio hardware's virtual channels, one for each of CAESoundManager's
// virtual sounds (MAX_VIRTUAL_SOUNDS, AESoundManager.h, which this header
// doesn't include). Real name unknown: Android has the literal
#define AE_NUM_VIRTUAL_CHANNELS 300 // real name unknown

typedef struct {
  short BankSlotIDs[AE_NUM_VIRTUAL_CHANNELS];
  short SoundIDs[AE_NUM_VIRTUAL_CHANNELS];
} tVirtualChannelSettings;

typedef struct {
  int Time;
  int Type;
} tBeatInfoBeat;

// the beats around the current one that GetBeatInfo gives: BEAT_WINDOW_HALF
// before it (the last at BEAT_WINDOW_HALF - 1) and BEAT_WINDOW_HALF from it on.
// Real names unknown: Android has the literals
#define BEAT_WINDOW_HALF 10                     // real name unknown
#define BEAT_WINDOW_SIZE (BEAT_WINDOW_HALF * 2) // real name unknown
#ifdef PLATFORM_3DS
#define BEAT_TYPE_END                                                          \
  33 // the mark after a track's last beat, which the scripts look for
#endif

typedef struct {
  tBeatInfoBeat BeatWindow[BEAT_WINDOW_SIZE];
  int bBeatInfoPresent;
  int BeatTypeThisFrame;
  int BeatNumber;
} tBeatInfo;
