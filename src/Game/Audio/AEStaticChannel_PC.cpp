#include "../Core/Timer.h"
#include "AESmoothFadeThread.h"
#include "AEStaticChannel.h"
#include <string.h>
#ifdef PLATFORM_3DS
#include "AEPS2Adpcm.h"
#include "audio_hooks_3ds.h"
#include "memory_3ds.h"

extern UInt32 AEBankLoaderGetSlotGeneration(Int16 BankSlotID);

static const unsigned int MAX_STATIC_CACHE_CHANNELS = 64;
// Cap retained PCM size per channel to stay safely within the 3DS audio budget.
static const DWORD MAX_REUSABLE_STATIC_PCM_BYTES = 64 * 1024;

struct StaticBufferTag {
  bool valid;
  UInt16 soundID;
  Int16 bankSlotID;
  void *pAudioData;
  UInt32 bufSize;
  int loopStartOffset;
  UInt16 sampleRate;
  UInt32 bankSlotGen;
};

struct ParkedStaticBuffer {
  IDirectSoundBuffer *buffer;
  IDirectSound3DBuffer *buffer3D;
  StaticBufferTag tag;
};

static ParkedStaticBuffer sParkedStaticBuffers[MAX_STATIC_CACHE_CHANNELS];
static StaticBufferTag sActiveStaticTags[MAX_STATIC_CACHE_CHANNELS];

static void ClearStaticTag(StaticBufferTag &tag) {
  tag.valid = false;
  tag.soundID = 0;
  tag.bankSlotID = -1;
  tag.pAudioData = NULL;
  tag.bufSize = 0;
  tag.loopStartOffset = -1;
  tag.sampleRate = 0;
  tag.bankSlotGen = 0;
}

static bool StaticTagsMatch(const StaticBufferTag &tag, UInt16 soundID,
                            Int16 bankSlotID, void *pAudioData, UInt32 bufSize,
                            int loopStartOffset, UInt16 sampleRate,
                            UInt32 bankSlotGen) {
  return tag.valid && bankSlotID >= 0 && tag.soundID == soundID &&
         tag.bankSlotID == bankSlotID && tag.pAudioData == pAudioData &&
         tag.bufSize == bufSize && tag.loopStartOffset == loopStartOffset &&
         tag.sampleRate == sampleRate && tag.bankSlotGen == bankSlotGen;
}

static void ReleaseParkedBuffer(UInt16 channelID) {
  if (channelID >= MAX_STATIC_CACHE_CHANNELS)
    return;
  ClearStaticTag(sParkedStaticBuffers[channelID].tag);
  if (sParkedStaticBuffers[channelID].buffer) {
    sParkedStaticBuffers[channelID].buffer->Release();
    sParkedStaticBuffers[channelID].buffer = NULL;
  }
  if (sParkedStaticBuffers[channelID].buffer3D) {
    sParkedStaticBuffers[channelID].buffer3D->Release();
    sParkedStaticBuffers[channelID].buffer3D = NULL;
  }
}

static void EvictAllParkedBuffers() {
  for (unsigned int i = 0; i < MAX_STATIC_CACHE_CHANNELS; i++)
    ReleaseParkedBuffer((UInt16)i);
}

static void ParkOrReleaseBuffer(UInt16 channelID, IDirectSoundBuffer *&buffer,
                                IDirectSound3DBuffer *&buffer3D, bool canPark,
                                bool keepTag) {
  if (canPark && buffer && channelID < MAX_STATIC_CACHE_CHANNELS &&
      PortAudioGetBufferCapacity(buffer) <= MAX_REUSABLE_STATIC_PCM_BYTES) {
    ReleaseParkedBuffer(channelID);
    sParkedStaticBuffers[channelID].buffer = buffer;
    sParkedStaticBuffers[channelID].buffer3D = buffer3D;
    if (keepTag && sActiveStaticTags[channelID].valid)
      sParkedStaticBuffers[channelID].tag = sActiveStaticTags[channelID];
    else
      ClearStaticTag(sParkedStaticBuffers[channelID].tag);
    ClearStaticTag(sActiveStaticTags[channelID]);
    buffer = NULL;
    buffer3D = NULL;
    return;
  }
  if (channelID < MAX_STATIC_CACHE_CHANNELS)
    ClearStaticTag(sActiveStaticTags[channelID]);
  if (buffer) {
    buffer->Release();
    buffer = NULL;
  }
  if (buffer3D) {
    buffer3D->Release();
    buffer3D = NULL;
  }
}
static inline void IncrementSoundChannelsUsed() {
  __atomic_fetch_add(&g_numSoundChannelsUsed, 1, __ATOMIC_RELAXED);
}

static inline void DecrementSoundChannelsUsed() {
  __atomic_fetch_sub(&g_numSoundChannelsUsed, 1, __ATOMIC_RELAXED);
}
#else
static inline void IncrementSoundChannelsUsed() { g_numSoundChannelsUsed++; }
static inline void DecrementSoundChannelsUsed() { g_numSoundChannelsUsed--; }
#endif

// The numbers left bare in this file (#4452): the 16-bit samples (a loop
// start's samples * 16 >> 3 in bytes), a looped buffer's 24000-byte least size,
// the silent -100 dB and DirectSound's hundredths of a dB (* 100)

// from this binary, where Android's is written for OpenAL: the buffer's filled
// through Lock and Unlock

CAEStaticChannel::CAEStaticChannel(IDirectSound *pDirectSound, UInt16 channelID,
                                   Bool8 bHardwareMixing, UInt32 frequency,
                                   UInt16 bitsPerSample)
    : CAEAudioChannel(pDirectSound, channelID, frequency, bitsPerSample) {
  m_bHardwareMixing = bHardwareMixing;
  m_bNeedData = false;
  m_bShouldPlay = false;
}

CAEStaticChannel::~CAEStaticChannel() {
  if (m_pDirectSoundBuffer)
    DecrementSoundChannelsUsed();

  if (m_pDirectSoundBuffer)
    m_pDirectSoundBuffer->Release();
  m_pDirectSoundBuffer = nullptr;

  if (m_pDirectSound3DBuffer)
    m_pDirectSound3DBuffer->Release();
  m_pDirectSound3DBuffer = nullptr;
#ifdef PLATFORM_3DS
  if (m_channelID < MAX_STATIC_CACHE_CHANNELS)
    ClearStaticTag(sActiveStaticTags[m_channelID]);
  ReleaseParkedBuffer(m_channelID);
#endif
}

// Android's statement order, with the bool written as an if/else
void CAEStaticChannel::Play(Int16 StartOffsetMs, Int8 SoundFlags,
                            float freqFac) {
  if ((!m_bLooping || !m_dwLoopStart) && StartOffsetMs) {
    m_pDirectSoundBuffer->SetCurrentPosition(
        ConvertFromMsToBytes(StartOffsetMs));
    m_bNeedFade = true;
  } else
    m_bNeedFade = false;

  if (freqFac == 0.0f)
    m_bPaused = true;
  else
    m_bPaused = false;
  m_bShouldPlay = true;
}

Bool8 CAEStaticChannel::SetAudioData(void *buffer, UInt32 numBytes,
                                     UInt16 SoundID, Int16 BankSlotID,
                                     int loopStartOffset, UInt16 SampleRate) {
  DSBUFFERDESC desc;
  void *pAudioPtr;
  DWORD dwAudioBytes;
  UInt32 offset = 0, minSize;

#ifdef PLATFORM_3DS
  const bool useAdpcm = AEPS2AudioUsesAdpcmSfx();
  const uint8_t *adpcmSrc = (const uint8_t *)buffer;
  size_t adpcmSrcBytes = numBytes;
  UInt32 adpcmLoopOffset = 0u;
  int effectiveLoop = loopStartOffset;
  if (useAdpcm) {
    if (!buffer || !SampleRate)
      return false;
    // Skip Sony SPU silent lead-in blocks so full loops avoid pre-loop copies.
    AEPS2StripSilentAdpcmLeadIn(&adpcmSrc, &adpcmSrcBytes, &effectiveLoop);
    const size_t pcmBytes = AEPS2AdpcmToPcmBytes(adpcmSrcBytes);
    if (pcmBytes == 0u || pcmBytes > 0xFFFFFFFFu)
      return false;
    numBytes = (UInt32)pcmBytes;
  } else
#endif
  {
    numBytes &= ~1u;
    if (!numBytes || !SampleRate)
      return false;
  }

  if (m_pDirectSoundBuffer)
    DecrementSoundChannelsUsed();

#ifdef PLATFORM_3DS
  bool wasPlaying = false;
  if (m_pDirectSoundBuffer) {
    UpdateStatus();
    wasPlaying = (m_dwBufferStatus & DSBSTATUS_PLAYING) != 0;
    m_pDirectSoundBuffer->Stop();
    m_dwBufferStatus = 0;
  }
  ParkOrReleaseBuffer(m_channelID, m_pDirectSoundBuffer, m_pDirectSound3DBuffer,
                      !wasPlaying, !m_dwLoopStart);
#else
  if (m_pDirectSoundBuffer)
    m_pDirectSoundBuffer->Release();
  m_pDirectSoundBuffer = nullptr;

  if (m_pDirectSound3DBuffer)
    m_pDirectSound3DBuffer->Release();
  m_pDirectSound3DBuffer = nullptr;
#endif

  m_dwLoopStart = 0;
  m_dwLoopEnd = 0;
  m_bLooping = false;
  m_bNeedData = false;
  m_bPaused = false;
  m_dwLoopSlots = 0;

  m_pAudioData = buffer;
  m_dwBufSize = numBytes;

  m_soundID = SoundID;
  m_bankSlotID = BankSlotID;

#ifdef PLATFORM_3DS
  if (useAdpcm) {
    if (effectiveLoop >= 0) {
      adpcmLoopOffset = (UInt32)effectiveLoop & ~15u;
      if (adpcmLoopOffset < adpcmSrcBytes) {
        const size_t loopStartBytes = AEPS2AdpcmToPcmBytes(adpcmLoopOffset);
        if (!(loopStartBytes == 0u && adpcmLoopOffset >= 16u) &&
            loopStartBytes < (size_t)numBytes) {
          m_bLooping = true;
          m_dwLoopStart = (UInt32)loopStartBytes;
          m_dwLoopEnd = numBytes;
        }
      }
    }
  } else
#endif
  if (loopStartOffset >= 0) {
    const UInt64 loopStartBytes = (UInt64)(UInt32)loopStartOffset * 2u;
    if (loopStartBytes < numBytes) {
      m_bLooping = true;
      m_dwLoopStart = (UInt32)loopStartBytes;
      m_dwLoopEnd = numBytes;
    }
  }

  if (m_bLooping && m_dwLoopStart) {
    m_dwLoopLength = m_dwLoopEnd - m_dwLoopStart;
    minSize = m_dwLoopEnd < 24000 ? 24000 : m_dwLoopEnd;
    const UInt64 loopSlots64 = (UInt64)(minSize / m_dwLoopLength) + 1ULL;
    const UInt64 totalBytes64 = loopSlots64 * (UInt64)m_dwLoopLength;
    if (loopSlots64 > 0xFFFFFFFFULL || totalBytes64 > 0xFFFFFFFFULL) {
      m_bLooping = false;
      m_dwLoopStart = 0;
      m_dwLoopEnd = 0;
      m_dwLoopLength = 0;
      m_dwLoopSlots = 0;
      return false;
    }
    m_dwLoopSlots = (UInt32)loopSlots64;
    m_dwTotalBufferBytes = desc.dwBufferBytes = (UInt32)totalBytes64;
  } else
    m_dwTotalBufferBytes = desc.dwBufferBytes = numBytes;

  desc.dwFlags =
      m_bHardwareMixing
          ? DSBCAPS_LOCHARDWARE | DSBCAPS_CTRL3D | DSBCAPS_CTRLFREQUENCY |
                DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS
          : DSBCAPS_LOCSOFTWARE | DSBCAPS_CTRL3D | DSBCAPS_CTRLFREQUENCY |
                DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS;
  desc.guid3DAlgorithm = DS3DALG_DEFAULT;
  desc.dwReserved = 0;
  desc.dwSize = sizeof(DSBUFFERDESC);
  desc.lpwfxFormat = &m_WaveFormat;
  m_WaveFormat.nAvgBytesPerSec = SampleRate * 2;
  m_WaveFormat.nSamplesPerSec = SampleRate;
  m_originalFrequency = SampleRate;
  m_frequency = SampleRate;
  m_WaveFormat.cbSize = 0;
  m_WaveFormat.nChannels = 1;
  m_WaveFormat.wBitsPerSample = 16;
  m_WaveFormat.nBlockAlign = 2;
  m_WaveFormat.wFormatTag = WAVE_FORMAT_PCM;
#ifdef PLATFORM_3DS
  // Skip zero-initializing whole-frame buffers because every byte is
  // overwritten below:
  // - Non-looped buffers fill the entire allocation; looped buffers fill head,
  // loops, and gap.
  if (!(desc.dwBufferBytes % m_WaveFormat.nBlockAlign))
    desc.dwFlags |= GTASA_3DS_DSBCAPS_UNCLEARED;

  bool reused = false;
  bool tagHit = false;
  const UInt32 bankSlotGen =
      (BankSlotID >= 0) ? AEBankLoaderGetSlotGeneration(BankSlotID) : 0u;
  if (m_channelID < MAX_STATIC_CACHE_CHANNELS &&
      sParkedStaticBuffers[m_channelID].buffer) {
    IDirectSoundBuffer *cachedBuf = sParkedStaticBuffers[m_channelID].buffer;
    IDirectSound3DBuffer *cached3D = sParkedStaticBuffers[m_channelID].buffer3D;
    const bool sameData =
        !m_dwLoopStart && (desc.dwFlags & GTASA_3DS_DSBCAPS_UNCLEARED) != 0 &&
        StaticTagsMatch(sParkedStaticBuffers[m_channelID].tag, SoundID,
                        BankSlotID, buffer, numBytes, loopStartOffset,
                        SampleRate, bankSlotGen);
    if (PortAudioReuseStaticBuffer(cachedBuf, &desc, cached3D != nullptr)) {
      sParkedStaticBuffers[m_channelID].buffer = nullptr;
      sParkedStaticBuffers[m_channelID].buffer3D = nullptr;
      ClearStaticTag(sParkedStaticBuffers[m_channelID].tag);
      m_pDirectSoundBuffer = cachedBuf;
      m_pDirectSound3DBuffer = cached3D;
      reused = true;
      tagHit = sameData;
    } else {
      ReleaseParkedBuffer(m_channelID);
    }
  }
  if (!reused) {
    if (m_pDirectSound->CreateSoundBuffer(&desc, &m_pDirectSoundBuffer,
                                          nullptr) < 0) {
      // Evict idle parked buffers across channels if slot or PCM limits were
      // reached.
      EvictAllParkedBuffers();
      if (m_pDirectSound->CreateSoundBuffer(&desc, &m_pDirectSoundBuffer,
                                            nullptr) < 0)
        return false;
    }
  }
#else
  if (m_pDirectSound->CreateSoundBuffer(&desc, &m_pDirectSoundBuffer, nullptr) <
      0)
    return false;
#endif

  IncrementSoundChannelsUsed();

#ifdef PLATFORM_3DS
  if (tagHit) {
    m_bNeedData = false;
    m_pDirectSoundBuffer->SetCurrentPosition(0);
  } else
#endif
  {
    if (m_pDirectSoundBuffer->Lock(0, m_dwBufSize, &pAudioPtr, &dwAudioBytes,
                                   NULL, NULL, DSBLOCK_ENTIREBUFFER) < 0) {
      if (m_pDirectSoundBuffer)
        m_pDirectSoundBuffer->Release();
      m_pDirectSoundBuffer = NULL;
      if (m_pDirectSound3DBuffer)
        m_pDirectSound3DBuffer->Release();
      m_pDirectSound3DBuffer = NULL;
#ifdef PLATFORM_3DS
      if (m_channelID < MAX_STATIC_CACHE_CHANNELS)
        ClearStaticTag(sActiveStaticTags[m_channelID]);
#endif
      DecrementSoundChannelsUsed();
      return false;
    }

    if (!m_dwLoopStart) {
      const DWORD copyBytes = numBytes < dwAudioBytes ? numBytes : dwAudioBytes;
#ifdef PLATFORM_3DS
      if (useAdpcm) {
        AEPS2DecodeAdpcmMono(adpcmSrc, adpcmSrcBytes, (int16_t *)pAudioPtr,
                             (size_t)(copyBytes / 2u));
      } else
#endif
      {
        memcpy(pAudioPtr, m_pAudioData, copyBytes);
      }
      if (copyBytes < dwAudioBytes)
        memset((void *)((u_native)pAudioPtr + copyBytes), 0,
               dwAudioBytes - copyBytes);
      m_bNeedData = false;
    } else {
      offset = m_dwTotalBufferBytes - m_dwLoopStart;

      m_preLoopSlots = m_dwLoopStart / m_dwLoopLength + 1;
      m_plOffset = m_dwTotalBufferBytes - m_preLoopSlots * m_dwLoopLength;
#ifdef PLATFORM_3DS
      // Zero the pre-loop gap before the head that Service populates later.
      memset((void *)((u_native)pAudioPtr + m_plOffset), 0,
             offset - m_plOffset);

      if (useAdpcm) {
        int32_t s1 = 0;
        int32_t s2 = 0;
        AEPS2DecodeAdpcmMono(adpcmSrc, adpcmLoopOffset,
                             (int16_t *)((u_native)pAudioPtr + offset),
                             (size_t)(m_dwLoopStart / 2u), &s1, &s2);
        const size_t loopAdpcmBytes = adpcmSrcBytes > adpcmLoopOffset
                                          ? adpcmSrcBytes - adpcmLoopOffset
                                          : 0u;
        const UInt32 loopSlotsReady = m_dwLoopSlots - m_preLoopSlots;
        if (loopSlotsReady > 0u) {
          AEPS2DecodeAdpcmMono(adpcmSrc + adpcmLoopOffset, loopAdpcmBytes,
                               (int16_t *)pAudioPtr,
                               (size_t)(m_dwLoopLength / 2u), &s1, &s2);
          for (UInt32 c = 1; c < loopSlotsReady; c++)
            memcpy((void *)((u_native)pAudioPtr + c * m_dwLoopLength),
                   pAudioPtr, m_dwLoopLength);
        }
      } else
#endif
      {
        memcpy((void *)((u_native)pAudioPtr + offset), m_pAudioData,
               m_dwLoopStart);

        for (UInt32 c = 0; c < m_dwLoopSlots - m_preLoopSlots; c++)
          memcpy((void *)((u_native)pAudioPtr + c * m_dwLoopLength),
                 (void *)((u_native)m_pAudioData + m_dwLoopStart),
                 m_dwLoopLength);
      }

      m_dwPreLoopTime = ConvertFromBytesToMS(m_dwLoopStart);
      m_bNeedData = true;
    }

    m_pDirectSoundBuffer->Unlock(pAudioPtr, dwAudioBytes, NULL, 0);
    m_pDirectSoundBuffer->SetCurrentPosition(offset);
  }
  if (!m_pDirectSound3DBuffer)
    m_pDirectSoundBuffer->QueryInterface(IID_IDirectSound3DBuffer,
                                         (void **)&m_pDirectSound3DBuffer);

  m_fVol = -100.0f;
  m_pDirectSoundBuffer->SetVolume(DSBVOLUME_MIN);
#ifdef PLATFORM_3DS
  if (m_channelID < MAX_STATIC_CACHE_CHANNELS) {
    StaticBufferTag &active = sActiveStaticTags[m_channelID];
    if (!m_dwLoopStart && BankSlotID >= 0 &&
        (desc.dwFlags & GTASA_3DS_DSBCAPS_UNCLEARED) != 0) {
      active.valid = true;
      active.soundID = SoundID;
      active.bankSlotID = BankSlotID;
      active.pAudioData = buffer;
      active.bufSize = numBytes;
      active.loopStartOffset = loopStartOffset;
      active.sampleRate = SampleRate;
      active.bankSlotGen = bankSlotGen;
    } else {
      ClearStaticTag(active);
    }
  }
#endif

  return true;
}

Bool8 CAEStaticChannel::IsSoundPlaying() {
  if (!m_pDirectSoundBuffer)
    return false;

  if (m_bPaused || m_bShouldPlay)
    return true;

  return m_dwBufferStatus & DSBSTATUS_PLAYING;
}

long int CAEStaticChannel::GetPlayTime() {
  if (!IsSoundPlaying())
    return -1;

  return ConvertFromBytesToMS(GetCurrentPlaybackPosition());
}

long int CAEStaticChannel::GetLength() {
  return ConvertFromBytesToMS(m_dwBufSize);
}

void CAEStaticChannel::Stop() {
#ifdef PLATFORM_3DS
  bool handedToFade = false;
  if (m_pDirectSoundBuffer) {
    UpdateStatus();
    if (m_dwBufferStatus & DSBSTATUS_PLAYING) {
      if (AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer, -100.0f, -1,
                                         true))
        handedToFade = true;
      else
        m_pDirectSoundBuffer->Stop();
    }
  }

  if (m_pDirectSoundBuffer)
    DecrementSoundChannelsUsed();

  ParkOrReleaseBuffer(m_channelID, m_pDirectSoundBuffer, m_pDirectSound3DBuffer,
                      !handedToFade, false);
#else
  if (m_pDirectSoundBuffer && (m_dwBufferStatus & DSBSTATUS_PLAYING)) {
    if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer, -100.0f, -1,
                                        true))
      m_pDirectSoundBuffer->Stop();
  }

  if (m_pDirectSoundBuffer)
    DecrementSoundChannelsUsed();

  if (m_pDirectSoundBuffer)
    m_pDirectSoundBuffer->Release();
  m_pDirectSoundBuffer = nullptr;

  if (m_pDirectSound3DBuffer)
    m_pDirectSound3DBuffer->Release();
  m_pDirectSound3DBuffer = nullptr;
#endif

  m_bPaused = false;
}

void CAEStaticChannel::SynchPlayback() {
  if (m_pDirectSoundBuffer && m_bShouldPlay && !m_bPaused) {
    if (m_bNeedFade) {
      m_pDirectSoundBuffer->SetVolume(DSBVOLUME_MIN);
      if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer, m_fVol, -2,
                                          false))
        m_pDirectSoundBuffer->SetVolume((LONG)(m_fVol * 100.0f));
    }

    m_pDirectSoundBuffer->Play(0, 0, m_bLooping != 0);
    m_dwPlayStartTime = CTimer::GetTimeInMilliseconds();
    m_bShouldPlay = false;
  }
}

void CAEStaticChannel::Service() {
  void *pAudioPtr;
  DWORD dwAudioBytes;

  if (m_pDirectSoundBuffer) {
    if (m_bNeedData) {
      if (CTimer::GetTimeInMilliseconds() - m_dwPlayStartTime >
          m_dwPreLoopTime) {
#ifdef PLATFORM_3DS
        if (AEPS2AudioUsesAdpcmSfx()) {
          // Replicate the decoded loop body from slot zero into the tail.
          if (m_pDirectSoundBuffer->Lock(0, 0, &pAudioPtr, &dwAudioBytes,
                                         nullptr, nullptr,
                                         DSBLOCK_ENTIREBUFFER) >= 0) {
            if (m_dwLoopLength > 0u && m_plOffset >= m_dwLoopLength &&
                m_plOffset <= dwAudioBytes &&
                m_preLoopSlots <= (dwAudioBytes - m_plOffset) / m_dwLoopLength) {
              for (UInt32 c = 0; c < m_preLoopSlots; c++)
                memcpy((void *)((u_native)pAudioPtr + m_plOffset +
                                c * m_dwLoopLength),
                       pAudioPtr, m_dwLoopLength);
            }
            m_pDirectSoundBuffer->Unlock(pAudioPtr, dwAudioBytes, nullptr, 0);
          }
        } else
#endif
        if (m_pDirectSoundBuffer->Lock(m_plOffset,
                                       m_preLoopSlots * m_dwLoopLength,
                                       &pAudioPtr, &dwAudioBytes, nullptr,
                                       nullptr, 0) >= 0) {
          for (UInt32 c = 0; c < m_preLoopSlots; c++)
            memcpy((void *)((u_native)pAudioPtr + c * m_dwLoopLength),
                   (void *)((u_native)m_pAudioData + m_dwLoopStart),
                   m_dwLoopLength);

          m_pDirectSoundBuffer->Unlock(pAudioPtr, dwAudioBytes, nullptr, 0);
        }
        m_bNeedData = false;
      }
    }

    UpdateStatus();

    if (!m_bPaused && !(m_dwBufferStatus & DSBSTATUS_PLAYING)) {
      if (m_pDirectSoundBuffer)
        DecrementSoundChannelsUsed();

#ifdef PLATFORM_3DS
      ParkOrReleaseBuffer(m_channelID, m_pDirectSoundBuffer,
                          m_pDirectSound3DBuffer, true, !m_dwLoopStart);
#else
      if (m_pDirectSoundBuffer)
        m_pDirectSoundBuffer->Release();
      m_pDirectSoundBuffer = nullptr;
#endif
    }
  } else
    m_dwBufferStatus = 0;
}
