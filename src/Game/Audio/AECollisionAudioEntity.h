// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"
#include "AudioCollisionTypes.h"

class CAESound;
class CEntity;
class CPhysical;
class CVector;

enum eCollisionSoundStatus {
  COLLISION_SOUND_INACTIVE,
  COLLISION_SOUND_ONE_SHOT,
  COLLISION_SOUND_LOOPING,
};

typedef struct {
  CEntity *pEntityA;
  CEntity *pEntityB;
  CAESound *pSound;
  UInt32 LoopStopTimeMs;
  Int8 SoundStatus;
  UInt8 SurfaceA;
  UInt8 SurfaceB;
} tCollisionSound;

// the collision sounds playing at once (m_CollisionSoundList). Real name
// unknown: Android has the literal
#define COLLISION_SOUND_LIST_SIZE 300 // real name unknown

class CAECollisionAudioEntity : public CAEAudioEntity {
  short m_CollisionSoundIDHistory[AE_SURFACE_TYPE_LAST];
  short m_nLastBulletHitSoundID;
  int m_nActiveCollisionSounds;
  tCollisionSound m_CollisionSoundList[COLLISION_SOUND_LIST_SIZE];

public:
  CAECollisionAudioEntity() {}
  ~CAECollisionAudioEntity() {}
  void Initialise();
  void InitialisePostLoading();
  void ReportCollision(CEntity *pEntityA, CEntity *pEntityB, UInt8 SurfaceA,
                       UInt8 SurfaceB, CVector &vPosition, CVector *pvNormal,
                       float fImpulseMagnitude, float fRelVelSqr,
                       Bool8 bForceOneShot, Bool8 bForceLooping);
  void ReportBulletHit(CEntity *pHitEntity, UInt8 HitSurface,
                       CVector &vPosition, float fAngleOfIncidence);
  void ReportObjectDestruction(CEntity *pEntity);
  void ReportGlassCollisionEvent(tAudioEvent AudioEvent, CVector &vPosition,
                                 UInt32 PlayDelayMs);
  void ReportWaterSplash(CPhysical *pPhysical, float fForcedVolumeOffsetdB,
                         Bool8 bForceSplash);
  void ReportWaterSplash(CVector vPosition, float fForcedVolumeOffsetdB);
  void Service();
  void Reset();
  virtual void UpdateParameters(CAESound *pSound, Int16 PlayTime);
  static float GetSurfaceHardnessVolumeOffset(UInt8 Surface);

private:
  void PlayOneShotCollisionSound(CEntity *pEntityA, CEntity *pEntityB,
                                 UInt8 SurfaceA, UInt8 SurfaceB,
                                 float fImpulseMagnitude, CVector &vPosition);
  void PlayLoopingCollisionSound(CEntity *pEntityA, CEntity *pEntityB,
                                 UInt8 SurfaceA, UInt8 SurfaceB,
                                 float fImpulseMagnitude, CVector &vPosition,
                                 Bool8 bForceLooping);
  void PlayBulletHitCollisionSound(UInt8 HitSurface, CVector &vPosition,
                                   float fAngleOfIncidence);
  void UpdateLoopingCollisionSound(CAESound *pSound, CEntity *pEntityA,
                                   CEntity *pEntityB, UInt8 SurfaceA,
                                   UInt8 SurfaceB, float fImpulseMagnitude,
                                   CVector &vPosition, Bool8 bForceLooping);
  Int8 GetCollisionSoundStatus(CEntity *pEntityA, CEntity *pEntityB,
                               UInt8 SurfaceA, UInt8 SurfaceB,
                               int *pCollisionIndex);
  short ChooseCollisionSoundID(UInt8 Surface);
  void AddCollisionSoundIDToHistory(UInt8 Surface, short SoundID);
  void AddCollisionSoundToList(CEntity *pEntityA, CEntity *pEntityB,
                               UInt8 SurfaceA, UInt8 SurfaceB, CAESound *pSound,
                               int SoundStatus);
};
