// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../Core/dma.h"
#include "AEBasicDefinitions.h"

class CVehicle;

// AEAudioUtility.cpp's timer state (names invented there: Android asks its OS
// layer for the time); LARGE_INTEGER by its tag, so the header needs no
// <windows.h>
extern union _LARGE_INTEGER Frequency;
extern uint64 StartTimeInMilliseconds;

// m_sfLogLookup's rows: ratios from 0 up to 10 and their logarithms. Real name
// unknown: Android has the literal
#define AE_LOG_LOOKUP_SIZE 50 // real name unknown
// GetBankAndSoundFromScriptSlotAudioEvent: the script audio events from 2000 on
// are single sounds, 200 to a script bank from SND_BANK_SCRIPT_SCANNER_AREAS
// on. Real names unknown: Android has the literals
#define AE_SCRIPT_SOUND_EVENTS_START 2000   // real name unknown
#define AE_SCRIPT_SOUND_EVENTS_PER_BANK 200 // real name unknown

class CAEAudioUtility {
  static float m_sfLogLookup[AE_LOG_LOOKUP_SIZE][2];

public:
  CAEAudioUtility();
  ~CAEAudioUtility();
  static void StaticInitialise();
  static Int32 GetRandomNumberInRange(Int32 Min, Int32 Max);
  static float GetRandomNumberInRange(float Min, float Max);
  static Bool8 ResolveProbability(float Probability);
  static Bool8
  GetBankAndSoundFromScriptSlotAudioEvent(tAudioEvent *pScriptSlotAudioEvent,
                                          int *pBankID, int *pSoundID,
                                          int Slot);
  static float GetPiecewiseLinear(float fRatio, Int16 Nodes, float (*Graph)[2]);
  static CVehicle *FindVehicleOfPlayer();
  static float AudioLog10(float fRatio);
  static uint64 GetCurrentTimeInMilliseconds();
  static Int32 ConvertFromBytesToMS(UInt32 NumBytes, UInt32 SamplesPerSecond,
                                    UInt16 NumChannels);
  static Int32 ConvertFromMSToBytes(UInt32 NumMilliseconds,
                                    UInt32 SamplesPerSecond,
                                    UInt16 NumChannels);
};
