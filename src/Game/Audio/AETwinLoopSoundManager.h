#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"

class CAEAudioEntity;
class CAESound;
class CVector;

class CAETwinLoopSoundEntity : private CAEAudioEntity {
  Int16 m_BankSlotID;
  Int16 m_FirstSoundID;
  Int16 m_SecondSoundID;
  CAEAudioEntity *m_pAudioEntity;
  Bool16 m_bCurrentlyInUse;
  Int16 m_nFirstLength;
  Int16 m_nSecondLength;
  UInt16 m_MinSwapTime;
  UInt16 m_MaxSwapTime;
  UInt32 m_SwapTime;
  Bool8 m_bPlayingFirst;
  Int16 m_StartPercentFirst;
  Int16 m_StartPercentSecond;
  CAESound *m_pFirstSoundPtr;
  CAESound *m_pSecondSoundPtr;

public:
  CAETwinLoopSoundEntity() {
    m_bCurrentlyInUse = false;
    m_pFirstSoundPtr = NULL;
    m_pSecondSoundPtr = NULL;
  }
  CAETwinLoopSoundEntity(Int16, Int16, Int16, CAEAudioEntity *, UInt16, UInt16,
                         Int16, Int16);
  ~CAETwinLoopSoundEntity();
  void Initialise(Int16 BankSlotID, Int16 FirstSoundID, Int16 SecondSoundID,
                  CAEAudioEntity *pAudioEntity, UInt16 MinSwapTime,
                  UInt16 MaxSwapTime, Int16 StartPercentFirst,
                  Int16 StartPercentSecond);
  void StopSound();
  void StopSoundAndForget();
  Int16 GetFirstSoundID();
  Int16 GetSecondSoundID();
  Int16 GetBankSlotID();
  Bool16 GetCurrentlyInUse() { return m_bCurrentlyInUse; }
  void SetCurrentlyInUse(Bool16);
  Bool8 IsTwinLoopPlaying();
  void SetEmittedVolume(float ev);
  float GetEmittedVolume();
  void SetRollOffFactor(float);
  void SetPosition(CVector);
  void SetDoppler(float);
  void SetRelativeFrequency(float);
  void SetEnvironment(UInt16);
  void SetIndividualEnvironment(UInt16, Bool16);
  virtual void UpdateParameters(CAESound *pSound,
                                Int16 PlayPosition); // vtable 0
  void PlayTwinLoopSound(CVector Position, float Volume,
                         float RelativeFrequency, float RollOffFactor,
                         float Doppler, UInt16 Environment);
  void UpdateTwinLoopSound(CVector Position, float Volume,
                           float RelativeFrequency);
  void SwapSounds();
  Bool8 DoSoundsSwitchThisFrame();
};
