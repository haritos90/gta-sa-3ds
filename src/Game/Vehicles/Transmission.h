#pragma once

#include "../Core/dma.h"

typedef struct {
  float fMaxVelocity;
  float fChangeUpVelocity;
  float fChangeDownVelocity;
} tGearRatio;

// cTransmission::m_GearRatio's size: reverse (gear 0) and up to five forward
// gears. Real name unknown: Android has the literal
#define NUM_GEAR_RATIOS 6 // real name unknown

// CalculateDriveAcceleration's nFasterCheat: the AI's extra grip or the strong
// grip cheat (TRANSMISSION_AI_CHEAT_MULT), or the nitro firing
// (TRANSMISSION_NITROS_MULT); 0 is neither. Real names unknown: Android has the
// literals
#define TRANSMISSION_CHEAT_AI 1     // real name unknown
#define TRANSMISSION_CHEAT_NITROS 2 // real name unknown

class cTransmission {
private:
  tGearRatio m_GearRatio[NUM_GEAR_RATIOS];

public:
  char m_nDriveType;
  char m_nEngineType;
  uint8 m_nNumberOfGears;
  uint32 m_nFlags;
  float m_fEngineAcceleration;
  float m_fEngineInertia;
  float m_fMaxVelocity;
  float m_fMaxFlatVelocity;
  float m_fMaxReverseVelocity;
  float m_fVelocity;
  cTransmission();
  void InitGearRatios();
  float CalculateDriveAcceleration(const float &fThrottleSetting,
                                   uint8 &nCurrentGear, float &fGearChangeCount,
                                   const float &v, float *pEngineRevs,
                                   float *pEngineForce,
                                   uint8 nDriveWheelsOnGround,
                                   uint8 nFasterCheat);
  void CalculateGearForSimpleCar(float CurrentVel, uint8 &nCurrentGear);
  float GetGearMaxVel(uint8 Gear) { return m_GearRatio[Gear].fMaxVelocity; }
  float GetGearChangeUpVel(uint8 Gear) {
    return m_GearRatio[Gear].fChangeUpVelocity;
  }
  float GetGearChangeDownVel(uint8 Gear) {
    return m_GearRatio[Gear].fChangeDownVelocity;
  }
  void DisplayGearRatios();
};
