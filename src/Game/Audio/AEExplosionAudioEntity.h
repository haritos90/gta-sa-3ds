// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CVector;

// gfExplosionFrequencyVariations' pitches, which each new explosion takes in
// turn. Real name unknown: Android has the literal
#define AE_EXPLOSION_NUM_FREQUENCY_VARIATIONS 3 // real name unknown

class CAEExplosionAudioEntity : public CAEAudioEntity {
  Int8 m_nLastExplosionFrequencyIndex;

public:
  CAEExplosionAudioEntity() { m_nLastExplosionFrequencyIndex = 0; }
  ~CAEExplosionAudioEntity() {}
  static void StaticInitialise();
  void AddAudioEvent(tAudioEvent AudioEvent, CVector &vPosition,
                     float fVolumeOffsetdB);
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;
};
