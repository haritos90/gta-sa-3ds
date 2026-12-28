// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CVector;
class FxSystem_c;

// gfFireFrequencyVariations' pitches, which each new fire takes in turn. Real
// name unknown: Android has the literal
#define AE_FIRE_NUM_FREQUENCY_VARIATIONS 5 // real name unknown
// what each of a fire's sounds is doing, as its audio event (UpdateParameters
// reads it): the ignition's thrust coming up to its volume and then fading out,
// and a fire hydrant's water and its city noise layer, both silenced once the
// effect stops. Real names unknown: Android has the literals
#define AE_FIRE_EVENT_IGNITION_RISE 1 // real name unknown
#define AE_FIRE_EVENT_IGNITION_FADE 2 // real name unknown
#define AE_FIRE_EVENT_WATER 3         // real name unknown
#define AE_FIRE_EVENT_WATER_NOISE 4   // real name unknown

class CAEFireAudioEntity : public CAEAudioEntity {
  static Int8 m_snLastFireFrequencyIndex;
  CAESound *m_pFireSound;
  CAESound *m_pFireSound2;
  FxSystem_c *m_pParentEffectSystem;

public:
  CAEFireAudioEntity() { m_pParentEffectSystem = nullptr; }
  ~CAEFireAudioEntity() {}
  static void StaticInitialise();
  void Initialise(FxSystem_c *pParent);
  void Terminate();
  void AddAudioEvent(tAudioEvent AudioEvent, CVector &vPosition);
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;

private:
  void PlayFireSounds(tAudioEvent AudioEvent, CVector &vPosition);
  void PlayWaterSounds(tAudioEvent AudioEvent, CVector &vPosition);
};
