// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/Physical.h"
#include "AEWeaponAudioEntity.h"

// final: deleted as itself (its destructor isn't virtual)
class CAEGlobalWeaponAudioEntity final : public CAEWeaponAudioEntity {
  CPhysical *m_pGunFirePhysical;
  int8 m_nLastMissileFrequencyIndex;

public:
  // inline as Android's: the original's copies are AudioEngine.cpp's (506c50,
  // 5075b0, among its functions)
  CAEGlobalWeaponAudioEntity() {
    m_nLastMissileFrequencyIndex = 0;
    m_pGunFirePhysical = new CPhysical();
  }
  ~CAEGlobalWeaponAudioEntity() {
    if (m_pGunFirePhysical)
      delete m_pGunFirePhysical;
  }
  void AddAudioEvent(tAudioEvent AudioEvent, eWeaponType WeaponType,
                     CPhysical *pParentPhysical);
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;
  void ServiceAmbientGunFire();

private:
  void ProjectileFire(eWeaponType WeaponType, CPhysical *pParentPhysical,
                      tAudioEvent AudioEvent);
  void PickAmbientGunFire(Int32 &GunShots, eWeaponType &Weapon, Int32 &Delay);
};
