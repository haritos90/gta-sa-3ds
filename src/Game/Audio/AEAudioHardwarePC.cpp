#include <string.h>
#include "AEAudioChannel.h"
#include "AEAudioEnvironment.h"
#include "AEAudioUtility.h"
#include "AEMP3BankLoader.h"
#include "AETrackLoader.h"
#include "AEAudioHardware.h"
#include "AEStreamingChannel.h"
#include "AEStaticChannel.h"
#include "../FrontEnd/Frontend.h"
#include "../Core/Timer.h"
// GetBeatInfo's input delay (#4956): half a frame, in milliseconds a time step (PC's took a fixed 50 ms)
#define BEAT_INPUT_DELAY_MS_PER_STEP (1000.0f / TIMER_STEPS_PER_SECOND / 2.0f)
#include "../Core/Timer.h"
#include "../Maths/Maths.h"
#include "../skeleton/skeleton.h"
#include "../win/win.h"
#include "../win/osw.h"
// IsForeground (Android's has IsForegroundApp in its place)
#include "AEUserRadioTrackManager.h"

// EAX 4.0 (eax.h): EAXDirectSoundCreate8 and the property sets InitialiseEAX sets, which AEAudioChannel.cpp defines
#include "eax.h"

#include "AESmoothFadeThread.h"
#ifdef PLATFORM_3DS
#include "update_stage_3ds.h"
#else
#define PORT_UPDATE_PART(stage, statement) statement
#define PORT_UPDATE_PART_BEGIN(name, stage)
#define PORT_UPDATE_PART_END(name)
#endif
#ifdef PLATFORM_3DS
// Lookup table for 10^(dB/20) over [-64, 0] dB in 0.25 dB steps.
static float sDbToLinearLut[257];
static bool sDbToLinearLutReady;
static Int16 *sLastLengthsDst;
static Int16 *sLastLoopsDst;
static bool sLengthsCopyDirty = true;
static bool sLoopsCopyDirty = true;
static long int sCachedChannelPlayTime[AE_NUM_PHYSICAL_CHANNELS];
static uint64_t sChannelPlayTimeValidMask = 0;
static uint64_t sChannelPlayTimeDirtyMask = ~0ULL;

struct GainDbCache
{
    bool valid;
    float gain;
    bool silent;
    float db;
};
static GainDbCache sMusicDbCache = {false, 0.0f, true, AE_VOLUME_SILENT};
static GainDbCache sFxDbCache = {false, 0.0f, true, AE_VOLUME_SILENT};
static GainDbCache sStreamDbCache = {false, 0.0f, true, AE_VOLUME_SILENT};
static GainDbCache sNonStreamDbCache = {false, 0.0f, true, AE_VOLUME_SILENT};

static inline float CachedGainToDb(GainDbCache &cache, float gain, bool &outSilent)
{
    if (!cache.valid || cache.gain != gain)
    {
        cache.valid = true;
        cache.gain = gain;
        if (gain <= 0.0f)
        {
            cache.silent = true;
            cache.db = AE_VOLUME_SILENT;
        }
        else
        {
            cache.silent = false;
            cache.db = (gain == 1.0f) ? 0.0f : (CAEAudioUtility::AudioLog10(gain) * 20.0f);
        }
    }
    outSilent = cache.silent;
    return cache.db;
}

static void ResetAudioHardwareCaches()
{
    sChannelPlayTimeValidMask = 0;
    sChannelPlayTimeDirtyMask = ~0ULL;
    sMusicDbCache.valid = false;
    sFxDbCache.valid = false;
    sStreamDbCache.valid = false;
    sNonStreamDbCache.valid = false;
}

extern void AEBankLoaderMarkVirtualChannelDirty(UInt16 VirtualChannel);
extern void AEBankLoaderMarkAllVirtualChannelsDirty();
extern bool AEBankLoaderTakeVirtualChannelChanges();

static void EnsureDbToLinearLut()
{
    if (sDbToLinearLutReady)
        return;
    for (int i = 0; i <= 256; i++)
        sDbToLinearLut[i] = CMaths::Pow(10.0f, (-0.25f * (float)i) * (1.0f / 20.0f));
    sDbToLinearLutReady = true;
}

static inline float LookupDbToLinear(float fDb)
{
    if (fDb >= 0.0f)
        return 1.0f;
    if (fDb <= -64.0f)
        return 0.0f;
    int idx = (int)(-fDb * 4.0f + 0.5f);
    if (idx > 256)
        idx = 256;
    return sDbToLinearLut[idx];
}
#endif

// Cache active track header across beat queries; clear on track changes or shutdown.
struct BeatHeaderCache
{
    CAETrackLoader *loader;
    int trackId;
    tTrackHeader *header;
};
static BeatHeaderCache sBeatHeaderCache = {NULL, -1, NULL};

static void ClearBeatHeaderCache()
{
    delete sBeatHeaderCache.header;
    sBeatHeaderCache.header = NULL;
    sBeatHeaderCache.loader = NULL;
    sBeatHeaderCache.trackId = -1;
}

// The numbers left bare in this file (#4452), with no name in Android's or the SDKs' headers: the wave formats'
// (16-bit samples, 44100 and 48000 Hz, a 1024-byte probe buffer), the decibel conversions (10 to the dB / 20),
// the volume compression's scale (16383.0f full scale, 6.4f and 0.8f its headroom, 1.2f dB a frame for the loudest
// sound's decay), the 50 ms taken off the track's play time for the beats, the hardware channel counts (24 free 3D
// buffers to mix in hardware, 7 of them kept back, 48 channels mixed in software) and the media scan's 100 ms waits

CAEAudioHardware AEAudioHardware;
CAESmoothFadeThread AESmoothFadeThread;

CAEAudioHardware::CAEAudioHardware()
{
    for (int i = 0; i < AE_NUM_PHYSICAL_CHANNELS; i++)
    {
        m_ClientChannelAllocationList[i] = 0;
        m_fRequestedChannelVolumeList[i] = -1000.0f;
        m_nRequestedChannelSoundFlagsList[i] = 0;
    }

    for (int i = 0; i < AE_NUM_VIRTUAL_CHANNELS; i++)
    {
        m_VirtualChannelSettings.BankSlotIDs[i] = -1;
        m_VirtualChannelSettings.SoundIDs[i] = -1;
    }

    m_fMusicMasterScalingFactor = 1.0f;
    m_fEffectsMasterScalingFactor = 1.0f;
    m_fMusicFaderScalingFactor = 1.0f;
    m_fEffectsFaderScalingFactor = 1.0f;
    m_fStreamFaderScalingFactor = 1.0f;
    m_fNonStreamFaderScalingFactor = 1.0f;

    m_nAvailableChannels = 0;
    m_nEAXState = 0;

    m_bEffectsLoadingDisabled = false;
    m_bInitialised = false;

    m_nReverbEnvironment = -1;
    m_nReverbDepth = EAXREVERB_MINROOM;

#if defined(PLATFORM_3DS)
    memset(m_pPhysicalAudioChannels, 0, sizeof(m_pPhysicalAudioChannels));
    for (int i = 0; i < AE_NUM_PHYSICAL_CHANNELS; i++)
        m_fRequestedChannelFrequencyScalingFactors[i] = 1.0f;
    m_fLoudestFrontendSoundVolumeLastFrame = 0.0f;
    m_fLoudestOverallSoundVolumeLastFrame = 0.0f;
    m_bLoudestFrontendSoundWasSmoothDucking = false;
    m_bLoudestOverallSoundWasSmoothDucking = false;
    m_pBankLoader = NULL;
    m_pTrackLoader = NULL;
    m_pStreamingChannel = NULL;
    m_pDirectSound = NULL;
    m_pDirectSound3DListener = NULL;
    m_cTrackFlags = 0;
#endif
}

// The scheduler (logging compiler) issues the immediate stores to BufferDesc and WaveFormat at one priority, so they
// come out in source order, and the GUID's third dword, the one store of the copy whose register isn't reused, ties
// with them: the original stores it after dwSize, so the GUID is copied right after dwSize. Any order with that and
// nChannels before wFormatTag matches (56 of 264 tried).
// PC only, not in Android: makes a 3D buffer and sets EAX's properties through it, which leaves m_nEAXState 1 if they
// were set and 2 if not
void CAEAudioHardware::InitialiseEAX()
{
    IDirectSoundBuffer *pDirectSoundBuffer;
    IDirectSound3DBuffer *pDirectSound3DBuffer;
    IKsPropertySet *pPropertySet;
    Int32 Environment;
    Int32 Room;
    GUID PropertySet;
    WAVEFORMATEX WaveFormat;
    DSBUFFERDESC BufferDesc;

    BufferDesc.dwFlags = DSBCAPS_CTRL3D;
    BufferDesc.dwReserved = 0;
    BufferDesc.dwSize = sizeof(DSBUFFERDESC);
    BufferDesc.guid3DAlgorithm = GUID_NULL;
    BufferDesc.lpwfxFormat = &WaveFormat;
    BufferDesc.dwBufferBytes = 1024;
    WaveFormat.nChannels = 1;
    WaveFormat.wFormatTag = WAVE_FORMAT_PCM;
    WaveFormat.cbSize = 0;
    WaveFormat.wBitsPerSample = 16;
    WaveFormat.nSamplesPerSec = 44100;
    WaveFormat.nAvgBytesPerSec = 88200;
    WaveFormat.nBlockAlign = 2;

    if (m_pDirectSound->CreateSoundBuffer(&BufferDesc, &pDirectSoundBuffer, NULL) < 0)
        return;

    if (pDirectSoundBuffer->QueryInterface(IID_IDirectSound3DBuffer, (void **)&pDirectSound3DBuffer) < 0)
        return;

    if (pDirectSoundBuffer && pDirectSound3DBuffer)
    {
        if (pDirectSound3DBuffer->QueryInterface(IID_IKsPropertySet, (void **)&pPropertySet) == 0)
        {
            Environment = EAX_ENVIRONMENT_ROOM;
            Room = EAXREVERB_DEFAULTROOM;
            PropertySet = EAXPROPERTYID_EAX40_FXSlot0;

            if (pPropertySet->Set(EAXPROPERTYID_EAX40_Context, EAXCONTEXT_PRIMARYFXSLOTID, NULL, 0, &PropertySet,
                                  sizeof(GUID)) >= 0 &&
                pPropertySet->Set(EAXPROPERTYID_EAX40_FXSlot0, EAXREVERB_ENVIRONMENT, NULL, 0, &Environment,
                                  sizeof(Environment)) >= 0 &&
                pPropertySet->Set(EAXPROPERTYID_EAX40_FXSlot0, EAXREVERB_ROOM, NULL, 0, &Room, sizeof(Room)) >= 0)
                m_nEAXState = 1;

            if (pPropertySet)
                pPropertySet->Release();
        }

        if (!m_nEAXState)
            m_nEAXState = 2;
    }

    if (pDirectSound3DBuffer)
        pDirectSound3DBuffer->Release();
    pDirectSound3DBuffer = NULL;

    if (pDirectSoundBuffer)
    {
        pDirectSoundBuffer->Release();
        pDirectSoundBuffer = NULL;
    }
}

void CAEAudioHardware::Terminate()
{
    m_bInitialised = false;

    m_streamThread.Stop();
    AESmoothFadeThread.Stop();

    m_streamThread.WaitForExit();
    AESmoothFadeThread.WaitForExit();

    for (UInt32 i = 0; i < AE_NUM_PHYSICAL_CHANNELS; i++)
    {
        if (m_pPhysicalAudioChannels[i])
        {
            delete m_pPhysicalAudioChannels[i];
            m_pPhysicalAudioChannels[i] = NULL;
        }
    }
    m_pStreamingChannel = NULL;

    if (m_pBankLoader)
    {
        delete m_pBankLoader;
        m_pBankLoader = NULL;
    }
#ifdef PLATFORM_3DS
    sLastLengthsDst = NULL;
    sLastLoopsDst = NULL;
    sLengthsCopyDirty = true;
    sLoopsCopyDirty = true;
    ResetAudioHardwareCaches();
    AEBankLoaderMarkAllVirtualChannelsDirty();
#endif
    ClearBeatHeaderCache();
    if (m_pTrackLoader)
    {
        delete m_pTrackLoader;
        m_pTrackLoader = NULL;
    }

    if (m_pDirectSound3DListener)
        m_pDirectSound3DListener->Release();
    m_pDirectSound3DListener = NULL;

    if (m_pDirectSound)
        m_pDirectSound->Release();
    m_pDirectSound = NULL;
}

void CAEAudioHardware::Service()
{
    if (!m_bInitialised || !m_pBankLoader || !m_pDirectSound3DListener)
        return;

    IsForeground();

    PORT_UPDATE_PART(PORT_UPDATE_SOUND_HW_COMMIT, m_pDirectSound3DListener->CommitDeferredSettings());

    PORT_UPDATE_PART(PORT_UPDATE_SOUND_HW_RESCALE, RescaleChannelVolumes());

    if (m_nEAXState)
        UpdateReverbEnvironment();

    PORT_UPDATE_PART_BEGIN(sync, PORT_UPDATE_SOUND_HW_SYNC);
    for (int i = 1; i < m_nNumAudioChannels; i++)
    {
        if (m_pPhysicalAudioChannels[i])
            m_pPhysicalAudioChannels[i]->SynchPlayback();
    }
    PORT_UPDATE_PART_END(sync);

    PORT_UPDATE_PART_BEGIN(channels, PORT_UPDATE_SOUND_HW_CHANNELS);
    for (int i = 1; i < m_nNumAudioChannels; i++)
    {
        if (m_pPhysicalAudioChannels[i])
            m_pPhysicalAudioChannels[i]->Service();
    }
    PORT_UPDATE_PART_END(channels);

    PORT_UPDATE_PART_BEGIN(bank, PORT_UPDATE_SOUND_HW_BANK);
    m_pBankLoader->UpdateVirtualChannels(&m_VirtualChannelSettings, m_VirtualChannelSoundLengths,
                                         m_VirtualChannelLoopTimes);
#ifdef PLATFORM_3DS
    if (AEBankLoaderTakeVirtualChannelChanges())
    {
        sLengthsCopyDirty = true;
        sLoopsCopyDirty = true;
    }
#endif
    m_pBankLoader->readAudioStreams();
    PORT_UPDATE_PART_END(bank);
}

void CAEAudioHardware::PlaySound(Int16 ClientHandle, UInt16 Channel, UInt16 SoundID, UInt16 BankSlotID,
                                 Int16 StartOffsetMs, Int16 SoundFlags, float FrequencyFac)
{
    UInt32 numBytes;
    UInt16 freq, channel;
    void *buf;
    int loopStartOffset;
    long int SoundLengthMs;

    if (!m_pBankLoader)
        return;

    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
    {
        buf = m_pBankLoader->GetSoundBuffer(SoundID, BankSlotID, &numBytes, &freq);
        if (buf)
        {
            loopStartOffset = m_pBankLoader->GetLoopOffset(SoundID, BankSlotID);

            channel = ClientHandle + Channel;

            if (channel < AE_NUM_PHYSICAL_CHANNELS && m_pPhysicalAudioChannels[channel])
            {
                if (((CAEStaticChannel *)m_pPhysicalAudioChannels[channel])
                        ->SetAudioData(buf, numBytes, SoundID, BankSlotID, loopStartOffset, freq))
                {
                    if (StartOffsetMs < 0)
                        StartOffsetMs = 0;

                    SoundLengthMs = m_pPhysicalAudioChannels[channel]->GetLength();

                    if ((SoundFlags & AE_CHANNEL_START_PERCENTAGE) && StartOffsetMs > 0)
                        StartOffsetMs = (Int16)CMaths::Floor(SoundLengthMs * (StartOffsetMs / 100.0f));

                    if (StartOffsetMs > SoundLengthMs)
                        StartOffsetMs = SoundLengthMs;

                    if (m_nEAXState)
                    {
                        Bool8 bApplyEnvironment = true;
                        if (SoundFlags & AE_CHANNEL_FRONT_END_UNPAUSABLE)
                            bApplyEnvironment = false;
                        m_pPhysicalAudioChannels[channel]->UpdateEnvironmentWithSoundType(bApplyEnvironment);
                    }

                    m_pPhysicalAudioChannels[channel]->Play(StartOffsetMs, SoundFlags, FrequencyFac);

                    m_nRequestedChannelSoundFlagsList[ClientHandle + Channel] = SoundFlags;
                    m_pPhysicalAudioChannels[channel]->SetFlags(SoundFlags);
#ifdef PLATFORM_3DS
                    sChannelPlayTimeDirtyMask |= (1ULL << channel);
                    sChannelPlayTimeValidMask &= ~(1ULL << channel);
#endif
                }
            }
        }
    }
}

UInt16 CAEAudioHardware::GetNumAvailableChannels()
{
    return m_nAvailableChannels;
}

void CAEAudioHardware::GetChannelPlayTimes(Int16 ClientHandle, Int16 *pPlayTimes)
{
    UInt32 firstChannel = ClientHandle;
    UInt32 numChannels = m_ClientChannelAllocationList[ClientHandle];
    UInt32 idx = 0;

    // A fix of PC's own bug (#4427, the wiki's Fixes page). PC's loop stopped at `firstChannel + numChannels - 1`
    // (Android's too), so the client's last channel was never written: the sound manager's m_ChannelPosition (a new
    // Int16[] nothing clears) kept whatever the heap held for it. That channel is used only when all the others are
    // busy, and a sound on it then got that value as its play time every frame: -1 dropped it from the sound manager
    // after one frame while it went on playing, and anything else held it (and the channel) as playing until the
    // priority pass pushed it out, a minute or more. Every channel of the client is written now
    if (pPlayTimes)
    {
        for (UInt32 i = firstChannel; i < firstChannel + numChannels; i++)
        {
            long int playTime = m_pPhysicalAudioChannels[i] ? m_pPhysicalAudioChannels[i]->GetPlayTime() : -1;
            pPlayTimes[idx++] = (UInt16)playTime;
#ifdef PLATFORM_3DS
            if (i < AE_NUM_PHYSICAL_CHANNELS)
            {
                sCachedChannelPlayTime[i] = playTime;
                sChannelPlayTimeValidMask |= (1ULL << i);
                sChannelPlayTimeDirtyMask &= ~(1ULL << i);
            }
#endif
        }
    }
}

void CAEAudioHardware::SetChannelVolume(Int16 ClientHandle, UInt16 Channel, float fVolume, Bool8 bInvertPhase)
{
    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
        m_fRequestedChannelVolumeList[ClientHandle + Channel] = fVolume;
}

void CAEAudioHardware::LoadSoundBank(UInt16 BankID, Int16 BankSlotID)
{
    if (!m_bEffectsLoadingDisabled && m_pBankLoader)
        m_pBankLoader->LoadSoundBank(BankID, BankSlotID);
}

Bool8 CAEAudioHardware::IsSoundBankLoaded(UInt16 BankID, Int16 BankSlotID)
{
    return m_pBankLoader ? m_pBankLoader->IsSoundBankLoaded(BankID, BankSlotID) : false;
}

UInt8 CAEAudioHardware::GetSoundBankLoadingStatus(UInt16 BankID, Int16 BankSlotID)
{
    return m_pBankLoader ? m_pBankLoader->GetSoundBankLoadingStatus(BankID, BankSlotID) : 0;
}

void CAEAudioHardware::StopSound(Int16 ClientHandle, UInt16 Channel)
{
    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
    {
        UInt16 ch = ClientHandle + Channel;
        if (m_pPhysicalAudioChannels[ch])
            m_pPhysicalAudioChannels[ch]->Stop();
#ifdef PLATFORM_3DS
        if (ch < AE_NUM_PHYSICAL_CHANNELS)
        {
            sChannelPlayTimeDirtyMask |= (1ULL << ch);
            sChannelPlayTimeValidMask &= ~(1ULL << ch);
        }
#endif
    }
}

void CAEAudioHardware::SetChannelPosition(Int16 ClientHandle, UInt16 Channel, CVector *pPosition, Bool8 bForceFront)
{
    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
    {
        if (m_pPhysicalAudioChannels[ClientHandle + Channel])
            m_pPhysicalAudioChannels[ClientHandle + Channel]->SetPosition(pPosition);
    }
}

void CAEAudioHardware::SetChannelFrequencyScalingFactor(Int16 ClientHandle, UInt16 Channel, float fScalingFactor)
{
    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
        m_fRequestedChannelFrequencyScalingFactors[ClientHandle + Channel] = fScalingFactor;
}

// A fix of PC's own frame-rate dependence (#4956, GTA_FIXES: the wiki's Fixes page). RescaleChannelVolumes, once a
// frame from Service, ducks every other sound under the loudest one above 0 dB (an explosion, a gunshot's crack,
// mission dialogue) and lets them back up by 1.2 dB a frame once it's gone (0.5 dB for a sound with
// AE_CHANNEL_SMOOTH_DUCKING), so 6 dB came back in 0.2 s at 25 fps, 0.04 s at 140 and 0.02 s at 300. Here the steps are
// a time step's, half PC's a frame, so at 25 fps (2.0 of time step) nothing changes
#define AE_DUCKING_RELEASE(step) ((step)*0.5f * CTimer::GetTimeStep())

void CAEAudioHardware::RescaleChannelVolumes()
{
    Bool8 bLoudestIsSmoothDucking = false, bLoudestFrontendIsSmoothDucking = false;
    Int16 SoundLengthMs;
    int Channel;
    float fLoudest = 0.0f, fLoudestFrontend = 0.0f, fTotalCompressableVolume = 0.0f;
    float fTotalUncompressableVolume = 0.0f, fCompressedHardwareScalingFactor;
    float fCompressionContribution;
    long int channelPlayTime[AE_NUM_PHYSICAL_CHANNELS];

#ifdef PLATFORM_3DS
    EnsureDbToLinearLut();
#endif

    for (Channel = 0; Channel < m_nNumAudioChannels; Channel++)
    {
        CAEAudioChannel *pChan = m_pPhysicalAudioChannels[Channel];
#ifdef PLATFORM_3DS
        if (!pChan)
        {
            channelPlayTime[Channel] = -1;
            m_fRequestedChannelVolumeList[Channel] = AE_VOLUME_SILENT;
            continue;
        }
#endif
#ifdef PLATFORM_3DS
        long int playTime;
        const uint64_t chBit = (Channel < AE_NUM_PHYSICAL_CHANNELS) ? (1ULL << Channel) : 0ULL;
        if (chBit && (sChannelPlayTimeValidMask & chBit) && !(sChannelPlayTimeDirtyMask & chBit))
            playTime = sCachedChannelPlayTime[Channel];
        else
            playTime = pChan->GetPlayTime();
#else
        long int playTime = pChan ? pChan->GetPlayTime() : -1;
#endif
        channelPlayTime[Channel] = playTime;
        if (playTime != -1)
        {
            if (m_fRequestedChannelVolumeList[Channel] > fLoudest)
            {
                fLoudest = m_fRequestedChannelVolumeList[Channel];
                bLoudestIsSmoothDucking = (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_SMOOTH_DUCKING) != 0;
            }

            if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_FRONT_END)
            {
                if (m_fRequestedChannelVolumeList[Channel] > fLoudestFrontend)
                {
                    fLoudestFrontend = m_fRequestedChannelVolumeList[Channel];
                    bLoudestFrontendIsSmoothDucking =
                        (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_SMOOTH_DUCKING) != 0;
                }
            }
        }
        else
            m_fRequestedChannelVolumeList[Channel] = AE_VOLUME_SILENT;
    }

    if (fLoudest < m_fLoudestOverallSoundVolumeLastFrame)
    {
        if (m_bLoudestOverallSoundWasSmoothDucking)
        {
            if (m_fLoudestOverallSoundVolumeLastFrame - AE_DUCKING_RELEASE(0.5f) > fLoudest)
            {
                fLoudest = m_fLoudestOverallSoundVolumeLastFrame - AE_DUCKING_RELEASE(0.5f);
                bLoudestIsSmoothDucking = true;
            }
        }
        else
            fLoudest = CMaths::Max(m_fLoudestOverallSoundVolumeLastFrame - AE_DUCKING_RELEASE(1.2f), fLoudest);
    }

    if (fLoudestFrontend < m_fLoudestFrontendSoundVolumeLastFrame)
    {
        if (m_bLoudestFrontendSoundWasSmoothDucking)
        {
            if (m_fLoudestFrontendSoundVolumeLastFrame - AE_DUCKING_RELEASE(0.5f) > fLoudestFrontend)
            {
                fLoudestFrontend = m_fLoudestFrontendSoundVolumeLastFrame - AE_DUCKING_RELEASE(0.5f);
                bLoudestFrontendIsSmoothDucking = true;
            }
        }
        else
            fLoudestFrontend = MAX(m_fLoudestFrontendSoundVolumeLastFrame - AE_DUCKING_RELEASE(1.2f), fLoudestFrontend);
    }

    for (Channel = 0; Channel < m_nNumAudioChannels; Channel++)
    {
#ifdef PLATFORM_3DS
        if (channelPlayTime[Channel] == -1)
        {
            m_fRequestedChannelVolumeList[Channel] = AE_VOLUME_SILENT;
            m_fLinearChannelVolumeList[Channel] = 0.0f;
            continue;
        }
#endif
        if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_UNDUCKABLE)
        {
            m_fRequestedChannelVolumeList[Channel] = MIN(m_fRequestedChannelVolumeList[Channel], 0.0f);
        }
        else
        {
            if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_FRONT_END)
                m_fRequestedChannelVolumeList[Channel] -= fLoudestFrontend;
            else
                m_fRequestedChannelVolumeList[Channel] -= fLoudest;
        }

#ifdef PLATFORM_3DS
        m_fLinearChannelVolumeList[Channel] = LookupDbToLinear(m_fRequestedChannelVolumeList[Channel]);
#else
        m_fLinearChannelVolumeList[Channel] = CMaths::Pow(10.0f, m_fRequestedChannelVolumeList[Channel] / 20.0f);
#endif

        if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_UNCOMPRESSABLE)
            fTotalUncompressableVolume += m_fLinearChannelVolumeList[Channel];
        else if ((m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_ROLLED_OFF) &&
                 channelPlayTime[Channel] >= 0)
        {
            SoundLengthMs = (Int16)(m_pPhysicalAudioChannels[Channel]->GetLength());
            fCompressionContribution = m_fLinearChannelVolumeList[Channel] *
                                       (float)(SoundLengthMs - channelPlayTime[Channel]) /
                                       (float)SoundLengthMs;
            if (fCompressionContribution < 0.0f)
                fCompressionContribution = 0.0f;
            else if (fCompressionContribution > m_fLinearChannelVolumeList[Channel])
                fCompressionContribution = m_fLinearChannelVolumeList[Channel];
            fTotalCompressableVolume += fCompressionContribution;
        }
        else
            fTotalCompressableVolume += m_fLinearChannelVolumeList[Channel];
    }

    m_fLoudestFrontendSoundVolumeLastFrame = fLoudestFrontend;
    m_fLoudestOverallSoundVolumeLastFrame = fLoudest;
    m_bLoudestFrontendSoundWasSmoothDucking = bLoudestFrontendIsSmoothDucking;
    m_bLoudestOverallSoundWasSmoothDucking = bLoudestIsSmoothDucking;

    if (fTotalCompressableVolume == 0.0f)
        fCompressedHardwareScalingFactor = 0.0f;
    else
    {
        fCompressedHardwareScalingFactor =
            ((6.4f - (fTotalUncompressableVolume * 0.8f)) * 16383.0f) / fTotalCompressableVolume;
    }

    if (fCompressedHardwareScalingFactor > 16383.0f)
        fCompressedHardwareScalingFactor = 16383.0f;

#ifdef PLATFORM_3DS
    // Combine frame-wide linear gain multipliers in decibels once instead of per-channel log10.
    const float compScale = fCompressedHardwareScalingFactor * (1.0f / 16383.0f);
    const bool compSilent = compScale <= 0.0f;
    const float compOffsetDb =
        compSilent ? AE_VOLUME_SILENT : (compScale >= 1.0f ? 0.0f : CAEAudioUtility::AudioLog10(compScale) * 20.0f);
    const float musicGain = m_fMusicMasterScalingFactor * m_fMusicFaderScalingFactor;
    bool musicSilent = false;
    const float musicOffsetDb = CachedGainToDb(sMusicDbCache, musicGain, musicSilent);
    const float fxGain = m_fEffectsMasterScalingFactor * m_fEffectsFaderScalingFactor;
    bool fxSilent = false;
    const float fxOffsetDb = CachedGainToDb(sFxDbCache, fxGain, fxSilent);
    bool streamSilent = false;
    const float streamOffsetDb = CachedGainToDb(sStreamDbCache, m_fStreamFaderScalingFactor, streamSilent);
    bool nonStreamSilent = false;
    const float nonStreamOffsetDb = CachedGainToDb(sNonStreamDbCache, m_fNonStreamFaderScalingFactor, nonStreamSilent);

    sChannelPlayTimeValidMask = 0;

    for (Channel = 0; Channel < m_nNumAudioChannels; Channel++)
    {
        CAEAudioChannel *pChan = m_pPhysicalAudioChannels[Channel];
        if (!pChan)
            continue;

        if (channelPlayTime[Channel] == -1 || m_fRequestedChannelVolumeList[Channel] <= AE_VOLUME_SILENT)
        {
            pChan->SetVolume(AE_VOLUME_SILENT);
        }
        else
        {
            const Int16 flags = m_nRequestedChannelSoundFlagsList[Channel];
            const bool isUncomp = (flags & AE_CHANNEL_UNCOMPRESSABLE) != 0;
            const bool isMusic = (flags & AE_CHANNEL_MUSIC_MASTERED) != 0;
            const bool isStream = (flags & AE_CHANNEL_STREAM) != 0;
            if ((!isUncomp && compSilent) || (isMusic ? musicSilent : fxSilent) ||
                (isStream ? streamSilent : nonStreamSilent))
            {
                pChan->SetVolume(AE_VOLUME_SILENT);
            }
            else
            {
                float finalDb = m_fRequestedChannelVolumeList[Channel] + (isUncomp ? 0.0f : compOffsetDb) +
                                (isMusic ? musicOffsetDb : fxOffsetDb) +
                                (isStream ? streamOffsetDb : nonStreamOffsetDb);
                if (finalDb < AE_VOLUME_SILENT)
                    finalDb = AE_VOLUME_SILENT;
                pChan->SetVolume(finalDb);
            }
        }

        pChan->SetFrequencyScalingFactor(m_fRequestedChannelFrequencyScalingFactors[Channel]);
    }
#else
    for (Channel = 0; Channel < m_nNumAudioChannels; Channel++)
    {
        if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_UNCOMPRESSABLE)
            m_fLinearChannelVolumeList[Channel] *= 16383.0f;
        else
            m_fLinearChannelVolumeList[Channel] *= fCompressedHardwareScalingFactor;

        if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_MUSIC_MASTERED)
            m_fLinearChannelVolumeList[Channel] *= m_fMusicMasterScalingFactor * m_fMusicFaderScalingFactor;
        else
            m_fLinearChannelVolumeList[Channel] *= m_fEffectsMasterScalingFactor * m_fEffectsFaderScalingFactor;

        if (m_nRequestedChannelSoundFlagsList[Channel] & AE_CHANNEL_STREAM)
            m_fLinearChannelVolumeList[Channel] *= m_fStreamFaderScalingFactor;
        else
            m_fLinearChannelVolumeList[Channel] *= m_fNonStreamFaderScalingFactor;

        if (m_fLinearChannelVolumeList[Channel] == 0.0f)
        {
            if (m_pPhysicalAudioChannels[Channel])
                m_pPhysicalAudioChannels[Channel]->SetVolume(AE_VOLUME_SILENT);
        }
        else
        {
            if (m_pPhysicalAudioChannels[Channel])
                m_pPhysicalAudioChannels[Channel]->SetVolume(
                    CAEAudioUtility::AudioLog10(m_fLinearChannelVolumeList[Channel] / 16383.0f) * 20.0f);
        }

        if (m_pPhysicalAudioChannels[Channel])
            m_pPhysicalAudioChannels[Channel]->SetFrequencyScalingFactor(
                m_fRequestedChannelFrequencyScalingFactors[Channel]);
    }
#endif
}

void CAEAudioHardware::UpdateReverbEnvironment()
{
    Int8 Environment;
    Int32 Depth;

    CAEAudioEnvironment::GetReverbEnvironmentAndDepth(&Environment, &Depth);

    if (Environment == m_nReverbEnvironment && Depth == m_nReverbDepth)
        return;

    for (int i = 0; i < m_nNumAudioChannels; i++)
    {
        if (m_pPhysicalAudioChannels[i] && m_pPhysicalAudioChannels[i]->SetReverbAndDepth(Environment, Depth))
        {
            m_nReverbEnvironment = Environment;
            m_nReverbDepth = Depth;
            return;
        }
    }
}

float CAEAudioHardware::GetSoundHeadroom(UInt16 SoundID, Int16 BankSlotID)
{
    return m_pBankLoader ? m_pBankLoader->GetSoundHeadroom(SoundID, BankSlotID) : 0.0f;
}

void CAEAudioHardware::EnableEffectsLoading()
{
    m_bEffectsLoadingDisabled = false;
}

void CAEAudioHardware::DisableEffectsLoading()
{
    m_bEffectsLoadingDisabled = true;
}

void CAEAudioHardware::RequestVirtualChannelSoundInfo(UInt16 VirtualChannel, UInt16 SoundID, UInt16 BankSlotID)
{
    if (VirtualChannel < AE_NUM_VIRTUAL_CHANNELS)
    {
#ifdef PLATFORM_3DS
        const short newSlot = (short)BankSlotID;
        const short newSound = (short)SoundID;
        if (m_VirtualChannelSettings.BankSlotIDs[VirtualChannel] != newSlot ||
            m_VirtualChannelSettings.SoundIDs[VirtualChannel] != newSound)
        {
            m_VirtualChannelSettings.BankSlotIDs[VirtualChannel] = newSlot;
            m_VirtualChannelSettings.SoundIDs[VirtualChannel] = newSound;
            AEBankLoaderMarkVirtualChannelDirty(VirtualChannel);
        }
#else
        m_VirtualChannelSettings.BankSlotIDs[VirtualChannel] = (short)BankSlotID;
        m_VirtualChannelSettings.SoundIDs[VirtualChannel] = (short)SoundID;
#endif
    }
}

void CAEAudioHardware::GetVirtualChannelSoundLengths(Int16 *pSoundLengths)
{
#ifdef PLATFORM_3DS
    if (!sLengthsCopyDirty && pSoundLengths == sLastLengthsDst)
        return;
    sLastLengthsDst = pSoundLengths;
    sLengthsCopyDirty = false;
#endif
    memcpy(pSoundLengths, m_VirtualChannelSoundLengths, sizeof(m_VirtualChannelSoundLengths));
}

void CAEAudioHardware::GetVirtualChannelSoundLoopStartTimes(Int16 *pSoundLoopStartTimes)
{
#ifdef PLATFORM_3DS
    if (!sLoopsCopyDirty && pSoundLoopStartTimes == sLastLoopsDst)
        return;
    sLastLoopsDst = pSoundLoopStartTimes;
    sLoopsCopyDirty = false;
#endif
    memcpy(pSoundLoopStartTimes, m_VirtualChannelLoopTimes, sizeof(m_VirtualChannelLoopTimes));
}

void CAEAudioHardware::LoadSound(UInt16 BankID, UInt16 SoundID, Int16 BankSlotID)
{
    if (!m_bEffectsLoadingDisabled && m_pBankLoader)
        m_pBankLoader->LoadSound(BankID, SoundID, BankSlotID);
}

Bool8 CAEAudioHardware::IsSoundLoaded(UInt16 BankID, UInt16 SoundID, Int16 BankSlotID)
{
    return m_pBankLoader ? m_pBankLoader->IsSoundLoaded(BankID, SoundID, BankSlotID) : false;
}

UInt8 CAEAudioHardware::GetSoundLoadingStatus(UInt16 BankID, UInt16 SoundID, Int16 BankSlotID)
{
    return m_pBankLoader ? m_pBankLoader->GetSoundLoadingStatus(BankID, SoundID, BankSlotID) : 0;
}

#ifdef PLATFORM_3DS
Bool8 CAEAudioHardware::IsSoundRequested(UInt16 BankID, UInt16 SoundID, Int16 BankSlotID)
{
    return m_pBankLoader && m_pBankLoader->IsSoundRequested(BankID, SoundID, BankSlotID);
}
#endif

void CAEAudioHardware::PlayTrack(unsigned int TrackID, int NextTrackID, unsigned int StartOffsetMs, char TrackFlags,
                                 bool bUserTrack, bool bUserNextTrack)
{
    m_cTrackFlags = TrackFlags;

    if (m_pStreamingChannel)
        m_streamThread.PlayTrack(TrackID, NextTrackID, StartOffsetMs, TrackFlags, bUserTrack, bUserNextTrack);
}

void CAEAudioHardware::StartTrackPlayback()
{
    if (m_pStreamingChannel)
        m_pStreamingChannel->Play(0, m_cTrackFlags, 1.0f);
}

void CAEAudioHardware::StopTrack()
{
    if (m_pStreamingChannel)
        m_streamThread.StopTrack();
}

long int CAEAudioHardware::GetTrackPlayTime()
{
    return m_streamThread.GetTrackPlayTime();
}

#ifdef PLATFORM_3DS
long int CAEAudioHardware::GetTrackHeardTime()
{
    return m_streamThread.GetTrackHeardTime();
}
#endif

long int CAEAudioHardware::GetTrackLengthMs()
{
    return m_streamThread.GetTrackLengthMs();
}

int CAEAudioHardware::GetActiveTrackID()
{
    return m_streamThread.GetActiveTrackID();
}

int CAEAudioHardware::GetPlayingTrackID()
{
    return m_streamThread.GetPlayingTrackID();
}

void CAEAudioHardware::GetBeatInfo(tBeatInfo *pComplexBeatInfo)
{
    int activeTrackId = GetActiveTrackID();
    if (activeTrackId == -1)
    {
        ClearBeatHeaderCache();
        gBeatInfo.bBeatInfoPresent = false;
        memset(gBeatInfo.BeatWindow, 0, sizeof(gBeatInfo.BeatWindow));
        return;
    }

    if (activeTrackId != sBeatHeaderCache.trackId || sBeatHeaderCache.loader != m_pTrackLoader ||
        !sBeatHeaderCache.header)
    {
        ClearBeatHeaderCache();
        if (!m_pTrackLoader)
        {
            gBeatInfo.bBeatInfoPresent = false;
            memset(gBeatInfo.BeatWindow, 0, sizeof(gBeatInfo.BeatWindow));
            if (pComplexBeatInfo)
                *pComplexBeatInfo = gBeatInfo;
            return;
        }
        sBeatHeaderCache.header = m_pTrackLoader->ReadTrackHeader(activeTrackId);
        if (!sBeatHeaderCache.header)
        {
            gBeatInfo.bBeatInfoPresent = false;
            memset(gBeatInfo.BeatWindow, 0, sizeof(gBeatInfo.BeatWindow));
            if (pComplexBeatInfo)
                *pComplexBeatInfo = gBeatInfo;
            return;
        }
        sBeatHeaderCache.loader = m_pTrackLoader;
        sBeatHeaderCache.trackId = activeTrackId;
    }

    tTrackHeader *header = sBeatHeaderCache.header;

    tBeatInfoBeat *pTrackBeatInfo = header->BeatInfoList;

#ifdef PLATFORM_3DS
    int PlayTimeMs = GetTrackHeardTime();
#else
    int PlayTimeMs = GetTrackPlayTime();
#endif

    int BeatIndex = 0, BeatIndex2;
    int LastBeatIndex;

    if (PlayTimeMs < 0 || pTrackBeatInfo[0].Time < 0)
    {
        // a paused track keeps the last frame's beat window
        if (PlayTimeMs != STREAM_STATUS_PAUSED)
        {
            gBeatInfo.bBeatInfoPresent = false;
            memset(gBeatInfo.BeatWindow, 0, sizeof(gBeatInfo.BeatWindow));
        }
    }
    else
    {
        LastBeatIndex = gBeatInfo.BeatNumber;
        if (LastBeatIndex >= 0)
            // A behaviour change at the user's request (#4956, "re-centre and widen slightly"; the scripts' wider
            // windows are sa_scm_sources'): PC judged the beat minigames' presses against the play time less a fixed
            // 50 ms, so a press on the beat counted as 50 ms early less the frame's input delay: up to 46 ms early at
            // the 25-30 fps the minigames are held to, against the Perfect window's 35 ms. A press is seen at the pad
            // update after it, on average half a frame late, so that half frame is taken off instead: a press on
            // the beat is judged on it, at any frame rate. The arrows, drawn from the same times, now reach the ring
            // half a frame after the beat where they reached it 50 ms after
            PlayTimeMs = MAX(0, PlayTimeMs - (int)(CTimer::ms_fTimeStepNonClipped * BEAT_INPUT_DELAY_MS_PER_STEP));

        gBeatInfo.bBeatInfoPresent = true;
        gBeatInfo.BeatTypeThisFrame = 0;
        gBeatInfo.BeatNumber = -1;

        memset(gBeatInfo.BeatWindow, 0, sizeof(gBeatInfo.BeatWindow));

        while (pTrackBeatInfo[BeatIndex].Time < PlayTimeMs && pTrackBeatInfo[BeatIndex].Type > 0)
            BeatIndex++;

        if (pTrackBeatInfo[BeatIndex].Type > 0)
        {
            if (BeatIndex != LastBeatIndex && BeatIndex > 0)
                gBeatInfo.BeatTypeThisFrame = pTrackBeatInfo[BeatIndex - 1].Type;

            for (BeatIndex2 = 1; BeatIndex2 <= BEAT_WINDOW_HALF; BeatIndex2++)
            {
                if ((BeatIndex - BeatIndex2) >= 0)
                {
                    gBeatInfo.BeatWindow[BEAT_WINDOW_HALF - BeatIndex2].Time =
                        pTrackBeatInfo[BeatIndex - BeatIndex2].Time - PlayTimeMs;
                    gBeatInfo.BeatWindow[BEAT_WINDOW_HALF - BeatIndex2].Type =
                        pTrackBeatInfo[BeatIndex - BeatIndex2].Type;
                }
            }

            for (BeatIndex2 = 0; BeatIndex2 < BEAT_WINDOW_HALF; BeatIndex2++)
            {
                if (BeatIndex + BeatIndex2 < MAX_TRACK_BEATS && pTrackBeatInfo[BeatIndex + BeatIndex2].Type > 0)
                {
                    gBeatInfo.BeatWindow[BEAT_WINDOW_HALF + BeatIndex2].Time =
                        pTrackBeatInfo[BeatIndex + BeatIndex2].Time - PlayTimeMs;
                    gBeatInfo.BeatWindow[BEAT_WINDOW_HALF + BeatIndex2].Type =
                        pTrackBeatInfo[BeatIndex + BeatIndex2].Type;
                }
            }

            gBeatInfo.BeatNumber = BeatIndex;
        }
        else
        {
            if (BeatIndex > 0)
            {
                for (BeatIndex2 = 1; BeatIndex2 <= BEAT_WINDOW_HALF; BeatIndex2++)
                {
                    if ((BeatIndex - BeatIndex2) >= 0)
                    {
                        gBeatInfo.BeatWindow[BEAT_WINDOW_HALF - BeatIndex2].Time =
                            pTrackBeatInfo[BeatIndex - BeatIndex2].Time - PlayTimeMs;
                        gBeatInfo.BeatWindow[BEAT_WINDOW_HALF - BeatIndex2].Type =
                            pTrackBeatInfo[BeatIndex - BeatIndex2].Type;
                    }
                }
            }
        }
    }

    *pComplexBeatInfo = gBeatInfo;
}

void CAEAudioHardware::SetBassSetting(Int8 bassSetting, float fScalingFactor)
{
    m_nBassSetting = bassSetting;
    m_fBassFactor = fScalingFactor;

    if (m_pStreamingChannel)
        m_pStreamingChannel->SetBassEQ(bassSetting, fScalingFactor);
}

void CAEAudioHardware::DisableBassEq()
{
    if (m_pStreamingChannel)
        m_pStreamingChannel->SetBassEQ(BASS_EQ_NORMAL, 0.0f);
}

void CAEAudioHardware::EnableBassEq()
{
    if (m_pStreamingChannel)
        m_pStreamingChannel->SetBassEQ(m_nBassSetting, m_fBassFactor);
}

void CAEAudioHardware::SetChannelFlags(Int16 ClientHandle, UInt16 Channel, Int16 flags)
{
    if (ClientHandle >= 0 && Channel < m_ClientChannelAllocationList[ClientHandle])
        m_nRequestedChannelSoundFlagsList[ClientHandle + Channel] = flags;
}

void CAEAudioHardware::SetMusicMasterScalingFactor(float fScalingFactor)
{
    m_fMusicMasterScalingFactor = fScalingFactor;
}

void CAEAudioHardware::SetEffectsMasterScalingFactor(float fScalingFactor)
{
    m_fEffectsMasterScalingFactor = fScalingFactor;
}

void CAEAudioHardware::SetMusicFaderScalingFactor(float fScalingFactor)
{
    m_fMusicFaderScalingFactor = fScalingFactor;
}

void CAEAudioHardware::SetEffectsFaderScalingFactor(float fScalingFactor)
{
    m_fEffectsFaderScalingFactor = fScalingFactor;
}

float CAEAudioHardware::GetEffectsMasterScalingFactor()
{
    return m_fEffectsMasterScalingFactor;
}

float CAEAudioHardware::GetMusicMasterScalingFactor()
{
    return m_fMusicMasterScalingFactor;
}

float CAEAudioHardware::GetEffectsFaderScalingFactor()
{
    return m_fEffectsFaderScalingFactor;
}

void CAEAudioHardware::SetStreamFaderScalingFactor(float fScalingFactor)
{
    m_fStreamFaderScalingFactor = fScalingFactor;
}

void CAEAudioHardware::SetNonStreamFaderScalingFactor(float fScalingFactor)
{
    m_fNonStreamFaderScalingFactor = fScalingFactor;
}

Bool8 CAEAudioHardware::IsStreamingFromDVD()
{
    return m_pTrackLoader ? m_pTrackLoader->IsStreamingFromDVD() : false;
}

char CAEAudioHardware::GetDVDDriveLetter()
{
    return m_pTrackLoader ? m_pTrackLoader->GetDVDDriveLetter() : 0;
}

Bool8 CAEAudioHardware::CheckDVD()
{
    return m_pTrackLoader ? m_pTrackLoader->isCurrentAudioStreamAvailable() : false;
}

void CAEAudioHardware::PauseAllSounds()
{
    if (m_bInitialised)
    {
        for (int i = 0; i < m_nNumAudioChannels; i++)
        {
            if (m_pPhysicalAudioChannels[i])
                m_pPhysicalAudioChannels[i]->SetFrequencyScalingFactor(0.0f);
        }
    }
}

void CAEAudioHardware::ResumeAllSounds()
{
    if (m_bInitialised)
        RescaleChannelVolumes();
}

// DirectSound's in place of Android's OpenAL: as many channels as the card has free 3D buffers, if it has 24, up to 64,
// with 7 kept for smooth fades, or else 48 in software. The user tracks are scanned first if the menu asks for it
Bool8 CAEAudioHardware::Initialise()
{
    int ScanResult;

    ClearBeatHeaderCache();
#ifdef PLATFORM_3DS
    sLastLengthsDst = NULL;
    sLastLoopsDst = NULL;
    sLengthsCopyDirty = true;
    sLoopsCopyDirty = true;
    ResetAudioHardwareCaches();
    AEBankLoaderMarkAllVirtualChannelsDirty();
#endif
    m_pBankLoader = new CAEMP3BankLoader;
    m_pTrackLoader = new CAETrackLoader;

    if (!m_pBankLoader->Initialise())
        return false;

    if (!m_pTrackLoader->Initialise())
        return false;

    CoInitialize(NULL);

#if defined(GTASA_PORT_NO_EAX)
    // a build without Creative's EAX.DLL (the IDE projects' Normal|x64: it has no 64-bit build, #4835): DirectSound
    // itself, as on a card without EAX. InitialiseEAX's property sets then fail and leave m_nEAXState 2, as they do there
    HRESULT hr = DirectSoundCreate8(NULL, &m_pDirectSound, NULL);
#else
    HRESULT hr = EAXDirectSoundCreate8(NULL, &m_pDirectSound, NULL);
#endif
    if (FAILED(hr))
        return false;

    m_dsCaps.dwSize = sizeof(DSCAPS);
    m_pDirectSound->GetCaps(&m_dsCaps);

    hr = m_pDirectSound->SetCooperativeLevel((HWND)PSGLOBAL(hWnd), DSSCL_PRIORITY);
    if (FAILED(hr))
        return false;

    if (!InitialisePrimaryBuffer(2, 48000, 16))
        return false;

    m_pDirectSound->GetSpeakerConfig(&m_dwSpeakerConfig);

    m_pStreamingChannel = new CAEStreamingChannel(m_pDirectSound, 0);
    m_pStreamingChannel->Initialise();

    if (m_dsCaps.dwFreeHw3DAllBuffers >= 24)
    {
        // Accepted as the original's: RV, PC's own code excludes mobile's form
        // (maintainer, 2026-11-20, #3296; was FAKEMATCH #3324).
        // libGTASA's DWARF declares actualNumHardwareChannels an int (line 310; weak, as mobile's is
        // OpenAL's constant 32); an int is 1 byte off (the 64 clamp's jump)
        UInt32 actualNumHardwareChannels = m_dsCaps.dwFreeHw3DAllBuffers;
        if (actualNumHardwareChannels >= AE_NUM_PHYSICAL_CHANNELS)
            actualNumHardwareChannels = AE_NUM_PHYSICAL_CHANNELS;

        m_nNumAudioChannels = actualNumHardwareChannels - 7;
        m_bHardwareMixing = true;
        AESmoothFadeThread.SetSmoothFadeLimit(7);
    }
    else
    {
#if defined(PLATFORM_3DS)
        m_nNumAudioChannels = 24;
        AESmoothFadeThread.SetSmoothFadeLimit(24);
#else
        m_nNumAudioChannels = 48;
        AESmoothFadeThread.SetSmoothFadeLimit(48);
#endif
        m_bHardwareMixing = false;
    }

    for (int i = 1; i < m_nNumAudioChannels; i++)
        m_pPhysicalAudioChannels[i] = new CAEStaticChannel(m_pDirectSound, i, m_bHardwareMixing, 44100, 16);

    m_pPhysicalAudioChannels[0] = m_pStreamingChannel;
    m_pPhysicalAudioChannels[0]->SetVolume(AE_VOLUME_SILENT);

    m_nRequestedChannelSoundFlagsList[0] = AE_CHANNEL_FRONT_END | AE_CHANNEL_UNCOMPRESSABLE | AE_CHANNEL_UNDUCKABLE |
                                           AE_CHANNEL_MUSIC_MASTERED | AE_CHANNEL_STREAM;

    if (FrontEndMenuManager.m_PrefsAutoMediaScan)
    {
#ifdef PLATFORM_3DS
        AEUserRadioTrackManager.SyncAutoScanIfChanged();
#else
        AEUserRadioTrackManager.startUtraxThread();

        for (;;)
        {
            ScanResult = AEUserRadioTrackManager.GetScanResult();
            if (ScanResult != 1)
                break;
            Sleep(100);
        }
#endif
    }

    AEUserRadioTrackManager.InitializeUtrax();

    AESmoothFadeThread.Initialise();
    AESmoothFadeThread.Start();

    m_streamThread.Initialise(m_pStreamingChannel);
    m_streamThread.Start();

    m_nAvailableChannels = m_nNumAudioChannels;

    m_bInitialised = true;

    return true;
}

// Not in Android: the primary buffer, with its format, and the 3D listener from it, at the origin facing +y with -z up
Bool8 CAEAudioHardware::InitialisePrimaryBuffer(UInt16 nChannels, UInt32 nSamplesPerSec, UInt32 wBitsPerSample)
{
    IDirectSoundBuffer *pPrimaryBuffer = NULL;
    DSBUFFERDESC desc;
    WAVEFORMATEX format;

    if (!m_pDirectSound)
        return false;

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRL3D;
    desc.dwBufferBytes = 0;
    desc.lpwfxFormat = NULL;

    if (FAILED(m_pDirectSound->CreateSoundBuffer(&desc, &pPrimaryBuffer, NULL)))
        return false;

    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = nChannels;
    format.nSamplesPerSec = nSamplesPerSec;
    format.wBitsPerSample = wBitsPerSample;
    format.nBlockAlign = (format.wBitsPerSample / 8) * nChannels;
    format.nAvgBytesPerSec = format.nBlockAlign * nSamplesPerSec;

    if (FAILED(pPrimaryBuffer->SetFormat(&format)))
        return false;

    if (FAILED(pPrimaryBuffer->QueryInterface(IID_IDirectSound3DListener, (void **)&m_pDirectSound3DListener)))
    {
        if (pPrimaryBuffer)
            pPrimaryBuffer->Release();
        return false;
    }

    m_pDirectSound3DListener->SetPosition(0.0f, 0.0f, 0.0f, DS3D_DEFERRED);
    m_pDirectSound3DListener->SetOrientation(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, -1.0f, DS3D_DEFERRED);
    m_pDirectSound3DListener->SetRolloffFactor(0.0f, DS3D_DEFERRED);
    m_pDirectSound3DListener->SetDopplerFactor(0.0f, DS3D_DEFERRED);
    m_pDirectSound3DListener->CommitDeferredSettings();

    if (pPrimaryBuffer)
        pPrimaryBuffer->Release();
    pPrimaryBuffer = NULL;

    InitialiseEAX();

    return true;
}
