#pragma once

#include "../Core/dma.h"

class CPlaceable;
class CVector;

enum eReverbEnvironments {
  AE_ENVIRONMENT_GENERIC,
  AE_ENVIRONMENT_PADDEDCELL,
  AE_ENVIRONMENT_ROOM,
  AE_ENVIRONMENT_BATHROOM,
  AE_ENVIRONMENT_LIVINGROOM,
  AE_ENVIRONMENT_STONEROOM,
  AE_ENVIRONMENT_AUDITORIUM,
  AE_ENVIRONMENT_CONCERTHALL,
  AE_ENVIRONMENT_CAVE,
  AE_ENVIRONMENT_ARENA,
  AE_ENVIRONMENT_HANGAR,
  AE_ENVIRONMENT_CARPETEDHALLWAY,
  AE_ENVIRONMENT_HALLWAY,
  AE_ENVIRONMENT_STONECORRIDOR,
  AE_ENVIRONMENT_ALLEY,
  AE_ENVIRONMENT_FOREST,
  AE_ENVIRONMENT_CITY,
  AE_ENVIRONMENT_MOUNTAINS,
  AE_ENVIRONMENT_QUARRY,
  AE_ENVIRONMENT_PLAIN,
  AE_ENVIRONMENT_PARKINGLOT,
  AE_ENVIRONMENT_SEWERPIPE,
  AE_ENVIRONMENT_UNDERWATER,
  AE_ENVIRONMENT_NOREVERB,
};

// CAEAudioEnvironment::GetDopplerRelativeFrequency: the speed of sound in
// metres a second, and the fastest relative speed (either way) the shift is
// worked out for. Real names unknown: Android has the literals
#define AE_SPEED_OF_SOUND 340.0f   // real name unknown
#define AE_MAX_DOPPLER_SPEED 35.0f // real name unknown
// CAEAudioEnvironment::GetDistanceAttenuation: gAudioFreeSpacePathLoss's reach
// in metres (silent beyond it), and its entries a metre (its 1280 entries are
// 128 metres' worth). Real names unknown: Android has the literals
#define AE_PATH_LOSS_MAX_DISTANCE 128.0f   // real name unknown
#define AE_PATH_LOSS_STEPS_PER_METRE 10.0f // real name unknown

class CAEAudioEnvironment {
public:
  CAEAudioEnvironment();
  ~CAEAudioEnvironment();
  static float GetDopplerRelativeFrequency(float fOldDistance,
                                           float fNewDistance,
                                           UInt32 TimeOldDistanceUpdated,
                                           UInt32 TimeNewDistanceUpdated,
                                           float fDopplerScale);
  static void GetPositionRelativeToCamera(CVector *pRelativePosition,
                                          CVector *pOriginalPosition);
  static void GetPositionRelativeToCamera(CVector *pRelativePosition,
                                          CPlaceable *pPlaceableObject);
  static float GetDistanceAttenuation(float fDistance);
  static float GetDirectionalMikeAttenuation(const CVector &RelativePosition);
#ifdef PLATFORM_3DS
  static float GetDirectionalMikeAttenuation(const CVector &RelativePosition,
                                             float fDistance);
#endif
  static void GetReverbEnvironmentAndDepth(Int8 *pEnvironment, Int32 *pDepth);
};
