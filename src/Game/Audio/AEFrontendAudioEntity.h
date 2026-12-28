// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"
#include "AETwinLoopSoundManager.h"

class CAESound;

class CAEFrontendAudioEntity : public CAEAudioEntity {
  Bool8 m_bWakeupAmplifierEventTriggered;
  Int8 m_nLoadingTrackIndex;
  Int16 m_nLastRetuneSoundID;
  Int16 m_BulletPassCount;
  Int16 m_BulletPassBank;
  UInt32 m_LastPickupEventFrame;
  UInt32 m_LastPartMissionCompleteEventFrame;
  UInt32 m_LastBulletPassEventFrame;
  UInt32 m_nResprayStartTimeMs;
  UInt32 m_nLastFrontendTimerCountTimeMs;
  CAESound *m_pWakeupAmplifierSound;
  CAETwinLoopSoundEntity m_RadioTuneSound;
  CAETwinLoopSoundEntity m_RadioTuneSoundInPause;

public:
  CAEFrontendAudioEntity() {}
  ~CAEFrontendAudioEntity() {}
  void Initialise();
  void Terminate();
  void Reset();
  Bool8 IsLoadingTuneActive();
  void AddAudioEvent(tAudioEvent AudioEvent, float fVolumeOffsetdB,
                     float fFrequencyScaling);
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;
  Bool8 IsRadioTuneSoundActive();
};
