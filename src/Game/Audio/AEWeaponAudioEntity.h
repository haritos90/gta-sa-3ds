// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Weapons/WeaponInfo.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CPhysical;

class CAEWeaponAudioEntity : public CAEAudioEntity {
  Bool8 m_bMiniGunSpinActive;                // 0x7c
  Bool8 m_bMiniGunFireActive;                // 0x7d
  Int8 m_nLastWeaponPlaneFrequencyIndex;     // 0x7e
  Int8 m_nMiniGunState;                      // 0x7f
  Int8 m_nChainsawState;                     // 0x80
  UInt32 m_nLastFlameThrowerFireTimeMs;      // 0x84
  UInt32 m_nLastSprayCanFireTimeMs;          // 0x88
  UInt32 m_nLastFireExtFireTimeMs;           // 0x8c
  UInt32 m_nLastMiniGunFireTimeMs;           // 0x90
  UInt32 m_nLastChainsawEventTimeMs;         // 0x94
  UInt32 m_nLastGunFireTimeMs;               // 0x98
  CAESound *m_pFlameThrowerIdleGasLoopSound; // 0x9c
public:
  // PC's stores come in this order in all three copies (CAEWeaponAudioEntity's,
  // CAEPedWeaponAudioEntity's and CPed's constructors), which an initialiser
  // list in Android's order can't give
  CAEWeaponAudioEntity() {
    m_nLastFlameThrowerFireTimeMs = 0;
    m_nLastSprayCanFireTimeMs = 0;
    m_nLastFireExtFireTimeMs = 0;
    m_pFlameThrowerIdleGasLoopSound = nullptr;
    m_nLastWeaponPlaneFrequencyIndex = 0;
    m_nLastMiniGunFireTimeMs = 0;
    m_bMiniGunSpinActive = false;
    m_bMiniGunFireActive = false;
    m_nLastChainsawEventTimeMs = 0;
    m_nLastGunFireTimeMs = 0;
  }
  // Declared as libGTASA's DWARF (AEWeaponAudioEntity.h:52) and Android have
  // it. With the implicit one, its first user is CAEGlobalWeaponAudioEntity's
  // in-class destructor, which then waits for it (cl 13 makes a
  // compiler-generated member right after its first user, and that user waits:
  // imp), and so do the ??_G and AudioEngine.cpp's Shutdown, which came out
  // last; the original has the ??_G at 506dc0, right after Restart
  ~CAEWeaponAudioEntity() {}
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override; // vtable 0
  void Initialise();
  void Terminate();
  void Reset();

protected:
  void WeaponFire(eWeaponType WeaponType, CPhysical *pParentPhysical,
                  tAudioEvent AudioEvent);
  void WeaponReload(eWeaponType WeaponType, CPhysical *pParentPhysical,
                    tAudioEvent AudioEvent);
  void PlayFlameThrowerIdleGasLoop(CPhysical *pParentPhysical);
  void StopFlameThrowerIdleGasLoop();
  void ReportChainsawEvent(CPhysical *pParentPhysical, tAudioEvent AudioEvent);
  void ReportStealthKill(eWeaponType WeaponType, CPhysical *pParentPhysical,
                         tAudioEvent AudioEvent);

private:
  void PlayGunSounds(CPhysical *pParentPhysical, Int16 DryFireID, Int16 SubID,
                     Int16 MainLeftID, Int16 MainRightID, Int16 TailID,
                     tAudioEvent AudioEvent, float fVolumeOffsetdB,
                     float fPrimaryFrequencyScalingFactor,
                     float fTailFrequencyScalingFactor);
  void PlayFlameThrowerSounds(CPhysical *pParentPhysical, Int16 DryFireID,
                              Int16 FlameID, tAudioEvent AudioEvent,
                              float fVolumeOffsetdB,
                              float fFrequencyScalingFactor);
  void PlayWeaponLoopSound(CPhysical *pParentPhysical, Int16 LoopSoundID,
                           tAudioEvent AudioEvent, float fVolumeOffsetdB,
                           float fFrequencyScalingFactor, int SoundCategory);
  void PlayCameraSound(CPhysical *pParentPhysical, tAudioEvent AudioEvent,
                       float fVolumeOffsetdB);
  void PlayMiniGunFireSounds(CPhysical *pParentPhysical,
                             tAudioEvent AudioEvent);
  void PlayMiniGunStopSound(CPhysical *pParentPhysical);
  void PlayChainsawStopSound(CPhysical *pParentPhysical);
  void PlayGoggleSound(short SoundID, tAudioEvent AudioEvent);
};
