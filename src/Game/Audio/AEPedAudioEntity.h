#pragma once

#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"
#include "AETwinLoopSoundManager.h"
#include "../Core/dma.h"

class CAESound;
class CEntity;
class CPed;
class CPhysical;

// 0x15c bytes, laid out as Android has it (m_bInitialised at 0x7c, m_ShirtFlapTwinLoopSound at 0xa8, m_pWindRushSound at
// 0x150): CPed has it at 0x138 and m_PedSpeechAudioEntity at 0x294
class CAEPedAudioEntity : public CAEAudioEntity
{
    Bool8 m_bInitialised;
    short m_nLastSwimSplashSoundID;
    UInt32 m_nLastSwimWakeTriggerTimeMs;
    float m_fCurrentJetPackThrustVolume;
    float m_fCurrentJetPackGasVolume;
    float m_fCurrentJetPackRoarVolume;
    float m_fCurrentJetPackRoarFrequency;
    CPed *m_pParentPed;
    Bool8 m_bJetPackOn;
    CAESound *m_pJetPackThrustSound;
    CAESound *m_pJetPackGasSound;
    CAESound *m_pJetPackRoarSound;
    CAETwinLoopSoundEntity m_ShirtFlapTwinLoopSound;
    CAESound *m_pWindRushSound;
    float m_fCurrentWindRushVolume;
    float m_fCurrentShirtFlapVolume;
public:
    // One line in the original (line 48), assignments in this order: the stores' columns 37, 60 and 91 are the `=`s of
    // m_pParentPed, m_bInitialised and m_pJetPackThrustSound (arm64 keeps the order in CPed's constructor)
    CAEPedAudioEntity()
    {
        m_pParentPed = NULL;
        m_bInitialised = false;
        m_pJetPackThrustSound = NULL;
        m_pJetPackGasSound = NULL;
        m_pJetPackRoarSound = NULL;
    }
    ~CAEPedAudioEntity() {}
    void AddAudioEvent(tAudioEvent AudioEvent, float fVolumeOffsetdB, float fRelativeFrequency,
                       CPhysical *pTargetPhysical, UInt8 TargetSurfaceType, tAudioEvent SecondaryAudioEvent,
                       UInt32 PlayDelayMs);
    virtual void UpdateParameters(CAESound *pSound, Int16 PlayTime);  // vtable 0
    void Service();
    void TurnOnJetPack();
    void TurnOffJetPack();
    void UpdateJetPack(float fThrust, float fAngle);
    void StopJetPackSound();
    static void StaticInitialise();
    void Initialise(CEntity *pPed);
    void Terminate();
    Bool8 IsInitialised() { return m_bInitialised; }
private:
    void HandleFootstepEvent(tAudioEvent AudioEvent, float fVolumeOffsetdB, float fRelativeFrequency,
                             UInt8 ForcedSurfaceType);
    void HandleSkateEvent(tAudioEvent AudioEvent, float fVolumeOffsetdB, float fRelativeFrequency);
    void HandleLandingEvent(tAudioEvent AudioEvent);
    void HandlePedSwing(tAudioEvent AudioEvent, tAudioEvent SecondaryAudioEvent, UInt32 PlayDelayMs);
    void HandlePedHit(tAudioEvent AudioEvent, CPhysical *pTargetPhysical, UInt8 TargetSurfaceType,
                      float fVolumeOffsetdB, UInt32 PlayDelayMs);
    void HandlePedJacked(tAudioEvent AudioEvent);
    void HandleSwimSplash(tAudioEvent AudioEvent);
    void HandleSwimWake(tAudioEvent AudioEvent);
    void PlayShirtFlap(float fVolume, float fFrequency);
};
