// Partial: from the DWARF; declarations are added as decompiled units need them.
#pragma once

#include "AEBasicDefinitions.h"
#include "AEDoorAudioEntity.h"
#include "AEFrontendAudioEntity.h"
#include "AEPedSpeechAudioEntity.h"
#include "AEScriptAudioEntity.h"
// after AEScriptAudioEntity.h: the original's AudioEngine.obj has ~CAECollisionAudioEntity (506c30) after
// ~CAEFrontendAudioEntity, ~CAEExplosionAudioEntity, ~CAEScriptAudioEntity and tMissionSlotSettings (506b20-506c20)
#include "AECollisionAudioEntity.h"
#include "AEVehicleAudioEntity.h"
#include "IOPAudioRPC.h"
#include "../Core/dma.h"
#include "../Weapons/WeaponInfo.h"

class CAEGlobalWeaponAudioEntity;
class CEntity;
class CObject;
class CPed;
class CPhysical;
class CVector;
class CVehicle;

class CAudioEngine
{
    Bool8 m_bPlayingMissionCompleteTrack;
    Bool8 m_bStoppingMissionCompleteTrack;
    Int8 m_nActiveRadioStationBeforeCutscene;
    Int32 m_nAudioStreamClientHandle;
    tBeatInfo m_BeatInfo;
    CAEFrontendAudioEntity m_FrontendAudioEntity;
    CAEScriptAudioEntity m_ScriptAudioEntity;
    CAECollisionAudioEntity m_CollisionAudioEntity;
    CAEGlobalWeaponAudioEntity *m_pGlobalWeaponAudioEntity;
    CAEPedlessSpeechAudioEntity m_PedlessSpeechAudioEntity;
    CAEDoorAudioEntity m_GlobalDoorAudioEntity;
public:
    CAudioEngine()
    {
    }
    ~CAudioEngine()
    {
    }
    Bool8 Initialise();
    void Service();
    void ServiceLoadingTune(float fVolume);
    Bool8 IsLoadingTuneActive();
    void InitialisePostLoading();
    void Reset();
    void ResetSoundEffects();
    void ResetStatistics();
    void Restart();
    void Shutdown();
    void SetMusicMasterVolume(Int8 Volume);
    void SetEffectsMasterVolume(Int8 Volume);
    void SetMusicFaderScalingFactor(float fScalingFactor);
    void SetEffectsFaderScalingFactor(float fScalingFactor);
    void SetStreamFaderScalingFactor(float fScalingFactor);
    void SetNonStreamFaderScalingFactor(float fScalingFactor);
    void DisableEffectsLoading();
    void EnableEffectsLoading();
    void ReportFrontendAudioEvent(tAudioEvent AudioEvent, float fVolumeOffsetdB, float fFrequencyScaling);
    void ReportCollision(CEntity *pEntityA, CEntity *pEntityB, UInt8 SurfaceA, UInt8 SurfaceB, CVector &vPosition,
                         CVector *pvNormal, float fImpulseMagnitude, float fRelVelSqr, Bool8 bForceOneShot,
                         Bool8 bForceLooping);
    void ReportBulletHit(CEntity *pHitEntity, UInt8 HitSurface, CVector &vPosition, float fAngleOfIncidence);
    void ReportObjectDestruction(CEntity *pEntity);
    void ReportGlassCollisionEvent(tAudioEvent AudioEvent, CVector &vPosition);
    void ReportWaterSplash(CPhysical *pPhysical, float fForcedVolumeOffsetdB, Bool8 bForceSplash);
    void ReportWaterSplash(CVector vPosition, float fForcedVolumeOffsetdB);
    void ReportWeaponEvent(tAudioEvent AudioEvent, eWeaponType WeaponType, CPhysical *pParentPhysical);
    void ReportDoorMovement(CPhysical *pDoor);
    void StartRadio(Int8 Station, Int8 BassSetting);
    void StartRadio(tVehicleAudioSettings *pSettings);
    void StopRadio(tVehicleAudioSettings *pSettings, Bool8 bForceStop);
    void RetuneRadio(Int8 Station);
    void SetRadioAutoRetuneOnOff(Bool8 On);
    void SetBassEnhanceOnOff(Bool8 On);
    void SetRadioBassSetting(Int8 Setting);
    void InitialiseRadioStationID(Int8 Station);
    Bool8 IsRadioOn();
    Bool8 HasRadioRetuneJustStarted();
    Bool8 IsRadioRetuneInProgress();
    GxtChar *GetRadioStationName(Int8 Station);
    void GetRadioStationNameKey(Int8 Station, char *KeyName);
    Int32 *GetRadioStationListenTimes();
    void DisplayRadioStationName();
    Int8 GetCurrentRadioStationID();
    Bool8 IsVehicleRadioActive();
    void PlayRadioAnnouncement(UInt32 AnnouncementID);
    void PreloadCutsceneTrack(Int16 TrackID, Bool8 bWaitForPreload);
    void PlayPreloadedCutsceneTrack();
    void StopCutsceneTrack(Bool8 bWaitForFinish);
    Bool8 IsCutsceneTrackActive();
    Int8 GetCutsceneTrackStatus();
    void PreloadBeatTrack(Int16 BeatTrack);
    Int8 GetBeatTrackStatus();
    void PlayPreloadedBeatTrack(Bool8 bIsMissionComplete);
    void StopBeatTrack();
    tBeatInfo *GetBeatInfo();
    void PauseBeatTrack(Bool8 On);
    bool IsBeatInfoPresent();
    Bool8 IsAmbienceTrackActive();
    void StopAmbienceTrack(Bool8 bWaitForFinish);
    Bool8 DoesAmbienceTrackOverrideRadio();
    Bool8 IsAmbienceRadioActive();
    void PreloadMissionAudio(UInt8 Slot, tAudioEvent ScriptSlotAudioEvent);
    UInt8 GetMissionAudioLoadingStatus(UInt8 Slot);
    void PlayLoadedMissionAudio(UInt8 Slot);
    Bool8 IsMissionAudioSampleFinished(UInt8 Slot);
    tAudioEvent GetMissionAudioEvent(UInt8 Slot);
    CVector *GetMissionAudioPosition(UInt8 Slot);
    void ClearMissionAudio(UInt8 Slot);
    void SetMissionAudioPosition(UInt8 Slot, CVector &vPosition);
    void AttachMissionAudioToPed(UInt8 Slot, CPed *pPed);
    void AttachMissionAudioToObject(UInt8 Slot, CObject *pObject);
    void AttachMissionAudioToPhysical(UInt8 Slot, CPhysical *pPhysical);
    void ReportMissionAudioEvent(UInt16 Event, CVector &vPosition);
    void ReportMissionAudioEvent(UInt16 Event, CObject *pObject);
    void ReportMissionAudioEvent(UInt16 Event, CPed *pPed);
    void ReportMissionAudioEvent(UInt16 Event, CVehicle *pVehicle);
    void ReportMissionAudioEvent(UInt16 Event, CPhysical *pPhysical, float fVolumeOffsetdB, float fFrequencyScaling);
    void SayPedless(tAudioEvent AudioEvent, Int16 GlobalSpeechContext, CEntity *pEntityAttachedTo,
                    UInt32 StartTimeDelay, float Probability, Bool8 OverideSilence, Bool8 bForceAudible,
                    Bool8 bFrontEnd);
    void DisablePoliceScanner(Bool8 bCurtail, Bool8 bInstantCurtail);
    void EnablePoliceScanner();
    void StopPoliceScanner(Bool8 bInstantStop);
    void StartLoadingTune();
    void PauseAllSounds();
    void ResumeAllSounds();
    void Save();
    void Load();
};

// defined in AudioEngine.cpp
extern "C" CAudioEngine AudioEngine;

#ifdef PLATFORM_3DS
// Reads the system's requests inside a wait for the stream thread:
// - true once the game is closing, when that thread has ended and the wait must end too
bool AudioWaitShouldAbort();
#endif
