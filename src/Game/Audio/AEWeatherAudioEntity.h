// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CAETwinLoopSoundEntity;

class CAEWeatherAudioEntity : public CAEAudioEntity {
public:
  static float m_sfRainVolume;

private:
  Int8 m_nLastThunderFrequencyIndex;
  static Int16 m_snLastRainDropSoundID;
  static CAETwinLoopSoundEntity m_sRainSoundL;
  static CAETwinLoopSoundEntity m_sRainSoundR;

public:
  CAEWeatherAudioEntity() { m_nLastThunderFrequencyIndex = 0; }
  // user-declared, as libGTASA's DWARF has it (AEWeatherAudioEntity.h:45, not
  // artificial; Android's header leaves it out): in class, cl writes it at this
  // header's parse place, which is weather.obj's first copy (72a400)
  ~CAEWeatherAudioEntity() {}
  static void StaticInitialise();
  static void StaticReset();
  void Service();
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;
  void AddAudioEvent(tAudioEvent AudioEvent);
};
