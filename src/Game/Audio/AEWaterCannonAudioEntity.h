// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CVector;
class CWaterCannon;

typedef struct {
  CAESound *SoundPtr;
} tWaterCannonSound;

// The water cannon sound indices, from libGTASA's
// AEWaterCannonAudioEntity.h:26.
enum {
  AE_WATER_CANNON_SQUIRT_1,
  AE_WATER_CANNON_SQUIRT_2,
  AE_WATER_CANNON_SPLASH_1,
  AE_WATER_CANNON_SPLASH_2,
  AE_WATER_CANNON_MAX,
};

class CAEWaterCannonAudioEntity : public CAEAudioEntity {
  Bool8 m_bInitialised;
  Bool8 m_bCurrentlySplashing;
  CVector m_vSplashPosition;
  float m_fSplashStrength;
  tWaterCannonSound m_WaterCannonSounds[AE_WATER_CANNON_MAX];

public:
  CAEWaterCannonAudioEntity() { m_bInitialised = false; }
  ~CAEWaterCannonAudioEntity() { Terminate(); }
  static void StaticInitialise();
  void Initialise(CWaterCannon *pWaterCannon);
  void Terminate();
  void AddAudioEvent(tAudioEvent AudioEvent, CVector &vPosition);
  virtual void UpdateParameters(CAESound *pSound, Int16 PlayTime);
  void Service();
  void SetSplashInfo(CVector vPosition, float fStrength);
  void ClearSplashInfo();

private:
  void UpdateGenericWaterCannonSound(Bool8 bPlaying, Int16 SoundType,
                                     Int16 SlotID, Int16 SoundID,
                                     float fFrequency, float fVolume,
                                     CVector vPosition, float fRollOff);
};
