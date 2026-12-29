#include "AEStreamingChannel.h"
#include "AEAudioUtility.h"
#include "AESmoothFadeThread.h"
#include "AEStreamingDecoder.h"
#include <stdint.h>
#include <string.h>
#ifdef PLATFORM_3DS
#include "audio_hooks_3ds.h"
#include "audio_stats_3ds.h"
#ifdef __3DS__
#include <3ds.h>
#endif
#endif

// The numbers left bare in this file (#4452): the wave format's (48000 Hz,
// 16-bit stereo, 4 bytes a frame, 192000 bytes a second), the silence buffer's
// 0x8000 bytes, the 0x10001 that keeps both channels' samples off zero, the
// play time's update every 1000 ms, the volume's hundredths of a dB (* 100.0f)
// and the 6 frames a stop waits

// real name unknown: named as Android's AEStreamingChannel.h:25, which marks it
// its own, from its use in CAEStreamingChannel::Play and PrepareStream, the
// only bit of the track flags this code tests (was 1)
#define STREAM_FLAG_LOOP 0x1

// Android's is written for OpenAL: PC's is DirectSound's, so these are reversed
// from this binary, with Android's names.

// The two DirectSound parametric EQ bands of each BassEQMode, in order of the
// effects SetFX adds. Not in Android real name unknown: named from its use in
// CAEStreamingChannel::InitialiseEQ (was unk_8cba70)
DSFXParamEq aBassEqParams[3][2] = {
    {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}},
    {{80.0f, 30.0f, 4.0f}, {180.0f, 30.0f, 1.5f}},
    {{80.0f, 36.0f, -15.0f}, {80.0f, 36.0f, -15.0f}},
};

// A fix of PC's own race (#4427, tsanA). The play time is reckoned on two
// threads with no lock: the stream thread's pass (UpdatePlayTime, then the
// refills that move m_lStreamTime and m_lastWrittenSlot) and the game's thread,
// whose GetTrackPlayTime comes here every frame and, a second after the last
// reckoning, reckons it again itself. A reader could take the new m_lPlayTime
// with the old m_timeLastUpdate, a second ahead, or one of the reckoning's
// unfinished values: PC's stores the unreduced time first, a slot (2.2 to 3 s)
// ahead, at 4f1961, before the reduced one at 4f1981 and the clamp at 4f19b3. A
// reckoning on the game's thread during a refill took the new stream time with
// the old slot, a slot out. Each lasted one frame; the dance and lowrider
// minigames' beats and the radio's place in a station are read from it. The
// reckoning, its two results and the refill's two inputs now change under this
// lock, held for microseconds (never across a decode)
static CRITICAL_SECTION PlayTimeLock;

// A fix of the ports' (#4427, armB). The stream thread
// (CAEStreamThread::Service) hands a new track to the game's thread with no
// lock: PrepareStream stores the decoder in m_pCurrentStream and fills the
// buffer, SetReady finds one there, and both then store STREAM_STATUS_READY in
// m_trackStatus; the game's thread reads it (GetTrackPlayTime, each frame) and
// only then calls Play, which reads the decoder (its vptr, its rate) and starts
// the buffer the mixer reads. x86 makes stores visible to another core in
// program order and doesn't reorder loads with loads, so PC's game thread never
// meets a READY before the stream it announces. arm64 (Apple Silicon: the macOS
// port, the aarch64 Linux port) does both unless told not to: Play could read
// the deleted decoder's pointer or a decoder not yet set up, and the mixer the
// buffer's old bytes. These fences give the stores and loads PC's order, as
// AESmoothFadeThread.cpp's do for the fade requests. The other hand-overs
// between these threads are ordered already: PlayTrack's request crosses under
// the stream thread's critical section, the play time under PlayTimeLock, a
// refill's bytes reach the mixer after the stream thread's next
// GetCurrentPosition (the port's buffer lock), and what Play hands back (the
// loop flag, the rate) is what the stream thread already has
#if defined(__GNUC__)
#define AE_STREAM_RELEASE() __atomic_thread_fence(__ATOMIC_RELEASE)
#define AE_STREAM_ACQUIRE() __atomic_thread_fence(__ATOMIC_ACQUIRE)
#else
#define AE_STREAM_RELEASE()
#define AE_STREAM_ACQUIRE()
#endif

#ifdef PLATFORM_3DS
extern void PortAudioInvalidateChannelVolumeCache(UInt16 channelID);

#ifdef __3DS__
static LightLock s_streamStateLock;
static volatile int s_streamStateLockReady = 0;

static void EnsureStreamStateLock() {
  if (__atomic_load_n(&s_streamStateLockReady, __ATOMIC_ACQUIRE) == 2)
    return;
  int expected = 0;
  if (__atomic_compare_exchange_n(&s_streamStateLockReady, &expected, 1, false,
                                  __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    LightLock_Init(&s_streamStateLock);
    __atomic_store_n(&s_streamStateLockReady, 2, __ATOMIC_RELEASE);
    return;
  }
  while (__atomic_load_n(&s_streamStateLockReady, __ATOMIC_ACQUIRE) != 2)
    svcSleepThread(1000000LL);
}
#endif

void PortAudioLockStreamingChannelState() {
#ifdef __3DS__
  EnsureStreamStateLock();
  LightLock_Lock(&s_streamStateLock);
#endif
}

void PortAudioUnlockStreamingChannelState() {
#ifdef __3DS__
  LightLock_Unlock(&s_streamStateLock);
#endif
}

static inline DWORD LoadBufferStatus(const DWORD *status) {
  return __atomic_load_n(status, __ATOMIC_ACQUIRE);
}

static inline void StoreBufferStatus(DWORD *status, DWORD value) {
  __atomic_store_n(status, value, __ATOMIC_RELEASE);
}
#else
static inline DWORD LoadBufferStatus(const DWORD *status) { return *status; }

static inline void StoreBufferStatus(DWORD *status, DWORD value) {
  *status = value;
}
#endif

static UInt16 ClampFrequency(float frequency) {
  if (!(frequency >= 1.0f))
    return 1u;
  if (frequency >= 65535.0f)
    return 65535u;
  return (UInt16)frequency;
}

// Fold copy, zero-tail fill, and non-zero LSB marking into a single pass.
static void CopyAndMarkStreamSamples(void *dst, const void *src,
                                     unsigned long copyBytes,
                                     DWORD totalBytes) {
  if (copyBytes > totalBytes)
    copyBytes = totalBytes;
  if ((((uintptr_t)dst | (uintptr_t)src) & 3u) == 0u) {
    unsigned long copyWords = copyBytes >> 2;
    unsigned long totalWords = totalBytes >> 2;
    DWORD *out = (DWORD *)dst;
    const DWORD *in = (const DWORD *)src;
    unsigned long i = 0;
    for (; i + 4 <= copyWords; i += 4) {
      DWORD w0 = in[i] | 0x10001u;
      DWORD w1 = in[i + 1] | 0x10001u;
      DWORD w2 = in[i + 2] | 0x10001u;
      DWORD w3 = in[i + 3] | 0x10001u;
      out[i] = w0;
      out[i + 1] = w1;
      out[i + 2] = w2;
      out[i + 3] = w3;
    }
    for (; i < copyWords; i++)
      out[i] = in[i] | 0x10001u;
    unsigned long remBytes = copyBytes & 3u;
    if (remBytes && i < totalWords) {
      DWORD word = 0;
      memcpy(&word, (const unsigned char *)src + (copyWords << 2), remBytes);
      out[i++] = word | 0x10001u;
    }
    for (; i + 4 <= totalWords; i += 4) {
      out[i] = 0x10001u;
      out[i + 1] = 0x10001u;
      out[i + 2] = 0x10001u;
      out[i + 3] = 0x10001u;
    }
    for (; i < totalWords; i++)
      out[i] = 0x10001u;
    unsigned long tailOff = totalWords << 2;
    if (tailOff < totalBytes) {
      unsigned long tailCopy = copyBytes > tailOff ? copyBytes - tailOff : 0;
      if (tailCopy)
        memcpy((unsigned char *)dst + tailOff,
               (const unsigned char *)src + tailOff, tailCopy);
      if (tailOff + tailCopy < totalBytes)
        memset((unsigned char *)dst + tailOff + tailCopy, 0,
               totalBytes - tailOff - tailCopy);
    }
    return;
  }
  if (copyBytes > 0)
    memcpy(dst, src, copyBytes);
  if (copyBytes < totalBytes)
    memset((unsigned char *)dst + copyBytes, 0, totalBytes - copyBytes);
  for (unsigned int i = 0; i < totalBytes / 4; i++)
    ((DWORD *)dst)[i] |= 0x10001u;
}

static void MarkStreamSamplesInPlace(void *dst, unsigned long filledBytes,
                                     DWORD totalBytes) {
  if (filledBytes > totalBytes)
    filledBytes = totalBytes;
  unsigned long filledWords = filledBytes >> 2;
  unsigned long totalWords = totalBytes >> 2;
  DWORD *out = (DWORD *)dst;
  unsigned long i = 0;
  for (; i + 4 <= filledWords; i += 4) {
    out[i] |= 0x10001u;
    out[i + 1] |= 0x10001u;
    out[i + 2] |= 0x10001u;
    out[i + 3] |= 0x10001u;
  }
  for (; i < filledWords; i++)
    out[i] |= 0x10001u;
  unsigned long remBytes = filledBytes & 3u;
  if (remBytes && i < totalWords) {
    unsigned char *tail = (unsigned char *)(out + i);
    memset(tail + remBytes, 0, 4 - remBytes);
    out[i++] |= 0x10001u;
  }
  for (; i + 4 <= totalWords; i += 4) {
    out[i] = 0x10001u;
    out[i + 1] = 0x10001u;
    out[i + 2] = 0x10001u;
    out[i + 3] = 0x10001u;
  }
  for (; i < totalWords; i++)
    out[i] = 0x10001u;
  unsigned long tailOff = totalWords << 2;
  if (filledBytes < totalBytes && tailOff < totalBytes) {
    unsigned long zeroStart = filledBytes > tailOff ? filledBytes : tailOff;
    memset((unsigned char *)dst + zeroStart, 0, totalBytes - zeroStart);
  }
}

// Android's, with PC's DirectSound and no numBuffered
CAEStreamingChannel::CAEStreamingChannel(IDirectSound *pDirectSound,
                                         UInt16 channelID)
    : CAEAudioChannel(pDirectSound, channelID, 48000, 16),
      m_bInitialised(false), m_bLoopTrack(false), m_bNeedSwitch(false),
      m_bSilenced(false), m_bNeedToFinish(false), m_bEQEnabled(false),
      m_lastSlot(0), m_lastWrittenSlot(0), m_pReadBuffer(nullptr),
      m_pCurrentStream(nullptr), m_pNextStream(nullptr),
      m_trackStatus(STREAM_STATUS_STOPPED), m_lStreamTime(0),
      m_lStoppingFrameCount(0), m_fEQScaleFactor(1.0f) {
#ifdef PLATFORM_3DS
  m_lWaitingTime = 0;
  m_lHeardTime = 0;
  m_bSwitching = false;
  m_bSwitchWasPaused = false;
  m_bPendingUnpause = false;
  m_bHasPendingFreqScale = false;
  m_fPendingFreqScale = 0.0f;
  m_pSilenceBuffer = nullptr;
#ifdef __3DS__
  LightLock_Init(&m_stateLock);
#endif
#endif
  InitializeCriticalSection(&PlayTimeLock);
}

void CAEStreamingChannel::ClearPendingStartLocked() {
#ifdef PLATFORM_3DS
  m_bSwitching = false;
  m_bSwitchWasPaused = false;
  m_bPendingUnpause = false;
  m_bHasPendingFreqScale = false;
  m_fPendingFreqScale = 1.0f;
#endif
}

#ifdef PLATFORM_3DS
bool CAEStreamingChannel::IsPausedDuringSwitchLocked() const {
  return m_bSwitching && m_bSwitchWasPaused && !m_bPendingUnpause;
}
#endif

void CAEStreamingChannel::LockState() {
#if defined(PLATFORM_3DS) && defined(__3DS__)
  PortAudioLockStreamingChannelState();
#endif
}

void CAEStreamingChannel::UnlockState() {
#if defined(PLATFORM_3DS) && defined(__3DS__)
  PortAudioUnlockStreamingChannelState();
#endif
}

CAEStreamingChannel::~CAEStreamingChannel() {
  Stop();
  LockState();
  ClearPendingStartLocked();
  UnlockState();

  if (m_pDirectSoundBuffer)
    ((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)->SetFX(0, nullptr, nullptr);

  if (m_pSilenceBuffer)
    m_pSilenceBuffer->Release();
  m_pSilenceBuffer = nullptr;

  if (m_pDirectSoundBuffer)
    m_pDirectSoundBuffer->Release();
  m_pDirectSoundBuffer = nullptr;

  if (m_pCurrentStream) {
    delete m_pCurrentStream;
    m_pCurrentStream = nullptr;
  }
  if (m_pNextStream) {
    delete m_pNextStream;
    m_pNextStream = nullptr;
  }
}

// the other way round from GetActiveTrackID: the original returns -1 in line
long CAEStreamingChannel::GetLength() {
  LockState();
  long length = m_pCurrentStream ? m_pCurrentStream->GetStreamLengthMs() : -1;
  UnlockState();
  return length;
}

long CAEStreamingChannel::UpdatePlayTimeLocked() {
#ifdef PLATFORM_3DS
  if (IsPausedDuringSwitchLocked()) {
    m_lPlayTime = STREAM_STATUS_PAUSED;
    m_timeLastUpdate = 0;
    return m_lPlayTime;
  }
#endif
  if (m_trackStatus != STREAM_STATUS_PLAYING &&
      m_trackStatus != STREAM_STATUS_STARTING) {
    m_lPlayTime = m_trackStatus;
#ifdef PLATFORM_3DS
    // Read the cursor as soon as the track plays, not a second after the last
    // reading.
    m_timeLastUpdate = 0;
#endif
    return m_lPlayTime;
  }

  uint64 now = CAEAudioUtility::GetCurrentTimeInMilliseconds();
  if (now - m_timeLastUpdate < 1000)
    return m_lPlayTime + (long)(now - m_timeLastUpdate);

  DWORD playPos;
#ifdef PLATFORM_3DS
  unsigned int waitingMs;
  PortAudioGetPlayCursor(m_pDirectSoundBuffer, &playPos, &waitingMs);
  m_lWaitingTime = (long)waitingMs;
#else
  m_pDirectSoundBuffer->GetCurrentPosition(&playPos, nullptr);
#endif

  float streamTime = (float)m_lStreamTime;
  char lastSlot = m_lastWrittenSlot;
  // STREAM_SLOT_SIZE as a float, over the frequency's 4 bytes a sample frame a
  // millisecond
#if defined(PLATFORM_3DS)
  float readBufSizeMs = (float)STREAM_SLOT_SIZE / ((float)m_frequency * 0.004f);
#else
  float readBufSizeMs = 393216.0f / ((float)m_frequency * 0.004f);
#endif
  float bufCurTime = (float)playPos / ((float)m_frequency * 0.004f);
  char playSlot = (char)(playPos / STREAM_SLOT_SIZE);

  if (playSlot == 0) {
    if (lastSlot == 0)
      m_lPlayTime = (long)(streamTime - readBufSizeMs + bufCurTime);
    else
      m_lPlayTime = (long)(bufCurTime + streamTime);
  } else {
    if (lastSlot == 1)
      m_lPlayTime =
          (long)(streamTime - readBufSizeMs + (bufCurTime - readBufSizeMs));
    else
      m_lPlayTime = (long)(bufCurTime - readBufSizeMs + streamTime);
  }

  if (m_lPlayTime >= readBufSizeMs)
    m_lPlayTime = (long)(m_lPlayTime - readBufSizeMs);

  m_lPlayTime = m_lPlayTime > 0 ? m_lPlayTime : 0;
  m_timeLastUpdate = CAEAudioUtility::GetCurrentTimeInMilliseconds();
  return m_lPlayTime < 0 ? 0 : m_lPlayTime;
}

long CAEStreamingChannel::UpdatePlayTime() {
  LockState();
  EnterCriticalSection(&PlayTimeLock);
  long PlayTime = UpdatePlayTimeLocked();
  LeaveCriticalSection(&PlayTimeLock);
  UnlockState();
  return PlayTime;
}

// PC's: within a second of the last update, the play time moves on by the clock
// rather than being read again
long CAEStreamingChannel::GetPlayTime() {
  LockState();
#ifdef PLATFORM_3DS
  if (IsPausedDuringSwitchLocked()) {
    UnlockState();
    return STREAM_STATUS_PAUSED;
  }
#endif
  if (m_trackStatus == STREAM_STATUS_STARTING ||
      m_trackStatus == STREAM_STATUS_PLAYING) {
    EnterCriticalSection(&PlayTimeLock);
    uint64 now = CAEAudioUtility::GetCurrentTimeInMilliseconds();
    long PlayTime;
    if (now - m_timeLastUpdate < 1000)
      PlayTime = m_lPlayTime + (long)(now - m_timeLastUpdate);
    else
      PlayTime = UpdatePlayTimeLocked();
    LeaveCriticalSection(&PlayTimeLock);
    UnlockState();
    return PlayTime;
  }
  long status = m_trackStatus;
  UnlockState();
  return status;
}

#ifdef PLATFORM_3DS
// The play time of the sound that reaches the speaker, behind the mixer's by
// the sound that waits in between
long CAEStreamingChannel::GetHeardTime() {
  LockState();
  if (IsPausedDuringSwitchLocked()) {
    UnlockState();
    return STREAM_STATUS_PAUSED;
  }
  if (m_trackStatus != STREAM_STATUS_STARTING &&
      m_trackStatus != STREAM_STATUS_PLAYING) {
    long status = m_trackStatus;
    UnlockState();
    return status;
  }

  EnterCriticalSection(&PlayTimeLock);
  long HeardTime = UpdatePlayTimeLocked();
  HeardTime = HeardTime > m_lWaitingTime ? HeardTime - m_lWaitingTime : 0;
  // A new reading of the cursor may correct the clock by some milliseconds, but
  // only a loop goes back.
  if (HeardTime < m_lHeardTime && m_lHeardTime - HeardTime < 1000)
    HeardTime = m_lHeardTime;
  m_lHeardTime = HeardTime;
  LeaveCriticalSection(&PlayTimeLock);
  UnlockState();
  return HeardTime;
}
#endif

int CAEStreamingChannel::GetActiveTrackID() {
  LockState();
  int id = m_pCurrentStream ? m_pCurrentStream->GetStreamID() : -1;
  UnlockState();
  return id;
}

int CAEStreamingChannel::GetPlayingTrackID() {
  LockState();
  int id = -1;
  if (m_pCurrentStream && (m_trackStatus == STREAM_STATUS_PLAYING ||
                           m_trackStatus == STREAM_STATUS_STARVED ||
                           m_trackStatus == STREAM_STATUS_STARTING ||
                           m_trackStatus == STREAM_STATUS_STOPPING))
    id = m_pCurrentStream->GetStreamID();
  UnlockState();
  return id;
}

void CAEStreamingChannel::Stop(bool bUpdateState) {
  LockState();
  if (m_pDirectSoundBuffer) {
    if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer, AE_VOLUME_SILENT,
                                        STREAM_FADE_TIME, true))
      m_pDirectSoundBuffer->Stop();
#ifdef PLATFORM_3DS
    PortAudioInvalidateChannelVolumeCache(m_channelID);
#endif
  }

  if (bUpdateState) {
    m_trackStatus = STREAM_STATUS_STOPPING;
    m_lStoppingFrameCount = 0;
  }
  ClearPendingStartLocked();
  UnlockState();
}

bool CAEStreamingChannel::InitialiseEQLocked() {
  bool bWasPlaying = false;

  if (m_bEQEnabled)
    return true;

  if (!m_pDirectSoundBuffer)
    return false;

  DSEFFECTDESC effects[2];
  effects[0].dwFlags = 0;
  effects[0].dwReserved2 = 0;
  effects[0].dwReserved1 = 0;
  effects[0].dwSize = sizeof(DSEFFECTDESC);
  effects[0].guidDSFXClass = GUID_DSFX_STANDARD_PARAMEQ;
  effects[1].dwFlags = 0;
  effects[1].dwReserved2 = 0;
  effects[1].dwReserved1 = 0;
  effects[1].dwSize = sizeof(DSEFFECTDESC);
  effects[1].guidDSFXClass = GUID_DSFX_STANDARD_PARAMEQ;

  UpdateStatus();
  if (LoadBufferStatus(&m_dwBufferStatus) & DSBSTATUS_PLAYING) {
    m_pDirectSoundBuffer->Stop();
    bWasPlaying = true;
  }

  DWORD results[2];
  if (((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)
          ->SetFX(2, effects, results) < 0) {
    if (bWasPlaying)
      m_pDirectSoundBuffer->Play(0, 0, DSBPLAY_LOOPING);
    return false;
  }

  IDirectSoundFXParamEq *pParamEq = NULL;
  if (((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)
              ->GetObjectInPath(GUID_All_Objects, 0, IID_IDirectSoundFXParamEq,
                                (void **)&pParamEq) >= 0 &&
      pParamEq) {
    pParamEq->SetAllParameters(&aBassEqParams[BASS_EQ_NORMAL][0]);
    pParamEq->Release();
  }
  pParamEq = NULL;
  if (((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)
              ->GetObjectInPath(GUID_All_Objects, 1, IID_IDirectSoundFXParamEq,
                                (void **)&pParamEq) >= 0 &&
      pParamEq) {
    pParamEq->SetAllParameters(&aBassEqParams[BASS_EQ_NORMAL][1]);
    pParamEq->Release();
  }

  if (bWasPlaying)
    m_pDirectSoundBuffer->Play(0, 0, DSBPLAY_LOOPING);

  m_bEQEnabled = true;
  return true;
}

bool CAEStreamingChannel::InitialiseEQ() {
  LockState();
  bool ok = InitialiseEQLocked();
  UnlockState();
  return ok;
}

void CAEStreamingChannel::RemoveEQLocked() {
  bool bWasPlaying = false;

  if (!m_pDirectSoundBuffer) {
    m_bEQEnabled = false;
    return;
  }

  UpdateStatus();
  if (LoadBufferStatus(&m_dwBufferStatus) & DSBSTATUS_PLAYING) {
    m_pDirectSoundBuffer->Stop();
    bWasPlaying = true;
  }

  ((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)->SetFX(0, nullptr, nullptr);

  if (bWasPlaying)
    m_pDirectSoundBuffer->Play(0, 0, DSBPLAY_LOOPING);

  m_bEQEnabled = false;
}

void CAEStreamingChannel::RemoveEQ() {
  LockState();
  RemoveEQLocked();
  UnlockState();
}

bool CAEStreamingChannel::Initialise() {
  bool ret = false;

  CoInitialize(nullptr);

  DSBUFFERDESC desc;
  memset(&desc, 0, sizeof(desc));
  desc.dwSize = sizeof(DSBUFFERDESC);
  desc.dwBufferBytes = STREAM_SLOT_SIZE * STREAM_NUM_SLOTS;
  desc.dwReserved = 0;
  desc.lpwfxFormat = &m_WaveFormat;
  desc.guid3DAlgorithm = GUID_NULL;
  desc.dwFlags = DSBCAPS_LOCSOFTWARE | DSBCAPS_CTRLFREQUENCY |
                 DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLFX | DSBCAPS_GLOBALFOCUS |
                 DSBCAPS_GETCURRENTPOSITION2;

  m_WaveFormat.wFormatTag = WAVE_FORMAT_PCM;
  m_WaveFormat.cbSize = 0;
  m_WaveFormat.nChannels = 2;
  m_WaveFormat.wBitsPerSample = 16;
  m_WaveFormat.nSamplesPerSec = 48000;
  m_WaveFormat.nAvgBytesPerSec = 192000;
  m_WaveFormat.nBlockAlign = 4;

  if (m_pDirectSound->CreateSoundBuffer(&desc, &m_pDirectSoundBuffer,
                                        nullptr) >= 0) {
    ret = true;
    m_bInitialised = true;
    SetOriginalFrequency(m_WaveFormat.nSamplesPerSec);
    m_pReadBuffer = m_ReadBuffer;
    m_bLooping = true;
  }

  InitialiseSilence();
  return ret;
}

void CAEStreamingChannel::InitialiseSilence() {
#ifdef PLATFORM_3DS
  // Skip creating the DirectSound dummy silence buffer not needed by the 3DS
  // mixer.
  m_pSilenceBuffer = NULL;
  return;
#else
  DSBUFFERDESC desc;
  desc.guid3DAlgorithm = GUID_NULL;
  desc.lpwfxFormat = &m_WaveFormat;
  desc.dwBufferBytes = 0x8000;
  desc.dwReserved = 0;
  desc.dwSize = sizeof(DSBUFFERDESC);
  desc.dwFlags = DSBCAPS_LOCSOFTWARE | DSBCAPS_GLOBALFOCUS;

  if (m_pDirectSound->CreateSoundBuffer(&desc, &m_pSilenceBuffer, nullptr) >=
      0) {
    void *pAudio;
    DWORD dwBytes;
    m_pSilenceBuffer->Lock(0, 0, &pAudio, &dwBytes, nullptr, nullptr,
                           DSBLOCK_ENTIREBUFFER);
    memset(pAudio, 0, dwBytes);
    m_pSilenceBuffer->Unlock(pAudio, dwBytes, nullptr, 0);
    m_pSilenceBuffer->Play(0, 0, DSBPLAY_LOOPING);
  }
#endif
}

int CAEStreamingChannel::PrepareStream(CAEStreamingDecoder *stream,
                                       Int8 SoundFlags, bool bNeedStop) {
  return PrepareStreamInternal(stream, SoundFlags, bNeedStop, false);
}

int CAEStreamingChannel::PrepareStreamInternal(CAEStreamingDecoder *stream,
                                               Int8 SoundFlags, bool bNeedStop,
                                               bool bFinalizeSwitch) {
  if (stream == nullptr || m_pDirectSoundBuffer == nullptr)
    return -1;

  CAEStreamingDecoder *oldStream = NULL;
  LockState();
  if (bNeedStop) {
    AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
    m_pDirectSoundBuffer->Stop();
    StoreBufferStatus(&m_dwBufferStatus, 0);
    m_trackStatus = STREAM_STATUS_STOPPED;
    ClearPendingStartLocked();
  }

  oldStream = m_pCurrentStream;
  m_pCurrentStream = stream;
  m_bLoopTrack = SoundFlags & STREAM_FLAG_LOOP;
  UnlockState();

  delete oldStream;

  void *pAudio;
  DWORD dwBytes;
  bool lockFailed = false;
  if (m_pDirectSoundBuffer->Lock(0, 0, &pAudio, &dwBytes, nullptr, nullptr,
                                 DSBLOCK_ENTIREBUFFER) >= 0) {
    unsigned long read = FillBuffer(pAudio, dwBytes);
    LockState();
    // the stream time FillBuffer leaves and the slot it was written from (0:
    // the whole buffer from its start) change together for UpdatePlayTime
    // (PlayTimeLock)
    EnterCriticalSection(&PlayTimeLock);
    // never NULL here: stream (checked above), or the next one FillBuffer
    // moved on to
    m_lStreamTime =
        m_pCurrentStream ? m_pCurrentStream->GetStreamPlayTimeMs() : 0;
    m_lastWrittenSlot = 0;
    LeaveCriticalSection(&PlayTimeLock);
    if (read != dwBytes)
      m_bNeedToFinish = true;
    else
      m_bNeedToFinish = false;

    MarkStreamSamplesInPlace(pAudio, read, dwBytes);

    m_pDirectSoundBuffer->Unlock(pAudio, dwBytes, nullptr, 0);
  } else {
    LockState();
    lockFailed = true;
    m_bNeedToFinish = true;
  }

  m_lastSlot = 0;
  // A fix of PC's own bug (#4956): UpdatePlayTime reckons the play time from
  // the slot the cursor was in at the last refill (m_lastWrittenSlot), but a
  // new stream kept the track before's. The whole buffer was filled above with
  // the cursor at the start of slot 0, which is what 0 stands for. A 1 left by
  // the track before (the radio's or a cutscene's, about half the time) put the
  // play time a slot ahead (3072 ms on a 32 kHz track) until the cursor had
  // reached slot 1 and the next once-a-second read. The lowrider and dance
  // minigames' beats are read from that play time: their first arrows ran past
  // early, were judged missed, and came round again when the time jumped back
  EnterCriticalSection(&PlayTimeLock);
  m_lastWrittenSlot = 0;
#ifdef PLATFORM_3DS
  // The clock of the track before says nothing about this one.
  m_lPlayTime = 0;
  m_timeLastUpdate = 0;
  m_lHeardTime = 0;
#endif
  LeaveCriticalSection(&PlayTimeLock);

  if (m_pCurrentStream) {
    SetOriginalFrequency(m_pCurrentStream->GetSampleRate());
#ifdef PLATFORM_3DS
    if (m_trackStatus == STREAM_STATUS_STARTING && m_bHasPendingFreqScale)
      SetFrequency(ClampFrequency(m_originalFrequency * m_fPendingFreqScale));
#endif
  }

  m_bSilenced = false;
  m_bNeedSwitch = false;
  m_bShouldStop = false;

  m_pDirectSoundBuffer->SetCurrentPosition(0);

#ifdef PLATFORM_3DS
  if (bFinalizeSwitch) {
    const bool wasPaused = m_bSwitchWasPaused;
    const bool hasScale = m_bHasPendingFreqScale;
    const float scale = m_fPendingFreqScale;
    const bool pendingUnpause = m_bPendingUnpause;
    ClearPendingStartLocked();

    if (lockFailed) {
      if (m_trackStatus != STREAM_STATUS_STOPPING)
        m_trackStatus = STREAM_STATUS_STOPPED;
      StoreBufferStatus(&m_dwBufferStatus, 0);
      UnlockState();
      return 0;
    }

    if (m_trackStatus == STREAM_STATUS_STARTING) {
      if (!wasPaused || pendingUnpause) {
        if (m_pCurrentStream && m_pDirectSoundBuffer) {
          SetOriginalFrequency(m_pCurrentStream->GetSampleRate());
          if (hasScale)
            SetFrequency(ClampFrequency(m_originalFrequency * scale));
          m_bLoopTrack = false;
          AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
          m_pDirectSoundBuffer->SetVolume((LONG)(m_fVol * 100.0f));
          PortAudioInvalidateChannelVolumeCache(m_channelID);
          m_pDirectSoundBuffer->Play(0, 0, DSBPLAY_LOOPING);
          StoreBufferStatus(&m_dwBufferStatus,
                            DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);
        }
      } else {
        m_trackStatus = STREAM_STATUS_PAUSED;
      }
    }
    UnlockState();
    return 0;
  }
#endif

  // A fix of PC's own race (#4427, armB): PC stores READY before the rate is
  // set and the cursor goes back to the start (above), so a Play the game's
  // thread made in between started the buffer at the last track's place until
  // the SetCurrentPosition landed. READY is stored last, after the release
  // fence that publishes all of it with the decoder and the buffer (see
  // AE_STREAM_RELEASE)
  if (m_trackStatus != STREAM_STATUS_PLAYING &&
      m_trackStatus != STREAM_STATUS_STARTING &&
      m_trackStatus != STREAM_STATUS_PAUSED &&
      m_trackStatus != STREAM_STATUS_STOPPING &&
      (bNeedStop || m_trackStatus != STREAM_STATUS_STOPPED)) {
    AE_STREAM_RELEASE(); // the decoder, the buffer, the rate and the cursor
                         // before the READY
    m_trackStatus = STREAM_STATUS_READY;
  }

  UnlockState();
  return 0;
}

// Publish pre-decoded stream data and decoder ownership without decoding under
// lock.
int CAEStreamingChannel::PublishPreparedStream(
    CAEStreamingDecoder *stream, CAEStreamingDecoder *nextStream,
    const void *predecodedData, unsigned long predecodedBytes,
    long streamPlayTimeMs, bool silenced, Int8 SoundFlags, bool bNeedStop) {
  if (stream == NULL || m_pDirectSoundBuffer == NULL || predecodedData == NULL)
    return -1;

  CAEStreamingDecoder *oldCurrent = NULL;
  CAEStreamingDecoder *oldNext = NULL;

  LockState();

  // Cancel any active fade and stop playback before overwriting the entire ring
  // buffer.
  AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
  m_pDirectSoundBuffer->Stop();
  StoreBufferStatus(&m_dwBufferStatus, 0);
  if (bNeedStop) {
    m_trackStatus = STREAM_STATUS_STOPPED;
    ClearPendingStartLocked();
  }

  oldNext = m_pNextStream;
  m_pNextStream = nextStream;

  oldCurrent = m_pCurrentStream;
  m_pCurrentStream = stream;

  m_bLoopTrack = SoundFlags & STREAM_FLAG_LOOP;

  bool lockFailed = false;
  void *pAudio;
  DWORD dwBytes;
  if (m_pDirectSoundBuffer->Lock(0, 0, &pAudio, &dwBytes, NULL, NULL,
                                 DSBLOCK_ENTIREBUFFER) >= 0) {
    unsigned long copyBytes =
        predecodedBytes < dwBytes ? predecodedBytes : dwBytes;

    EnterCriticalSection(&PlayTimeLock);
    m_lStreamTime = streamPlayTimeMs;
    m_lastWrittenSlot = 0;
    LeaveCriticalSection(&PlayTimeLock);

    if (copyBytes != dwBytes)
      m_bNeedToFinish = true;
    else
      m_bNeedToFinish = false;

    CopyAndMarkStreamSamples(pAudio, predecodedData, copyBytes, dwBytes);

    m_pDirectSoundBuffer->Unlock(pAudio, dwBytes, NULL, 0);
  } else {
    lockFailed = true;
    m_bNeedToFinish = true;
    EnterCriticalSection(&PlayTimeLock);
    m_lStreamTime = 0;
    LeaveCriticalSection(&PlayTimeLock);
  }

  m_lastSlot = 0;
  EnterCriticalSection(&PlayTimeLock);
  m_lastWrittenSlot = 0;
#ifdef PLATFORM_3DS
  // The clock of the track before says nothing about this one.
  m_lPlayTime = 0;
  m_timeLastUpdate = 0;
  m_lHeardTime = 0;
#endif
  LeaveCriticalSection(&PlayTimeLock);

  SetOriginalFrequency(m_pCurrentStream->GetSampleRate());

  m_bSilenced = silenced;
  m_bNeedSwitch = false;
  m_bShouldStop = false;

  m_pDirectSoundBuffer->SetCurrentPosition(0);

  if (!lockFailed && m_trackStatus != STREAM_STATUS_PLAYING &&
      m_trackStatus != STREAM_STATUS_STARTING &&
      m_trackStatus != STREAM_STATUS_PAUSED) {
    AE_STREAM_RELEASE();
    m_trackStatus = STREAM_STATUS_READY;
  }

  UnlockState();

  delete oldCurrent;
  delete oldNext;

  return 0;
}

void CAEStreamingChannel::Play(Int16 StartOffsetMs, Int8 SoundFlags,
                               float freqFac) {
  LockState();
  ClearPendingStartLocked();
  AE_STREAM_ACQUIRE(); // the READY the game's thread read (GetTrackPlayTime),
                       // before the stream it announces

  if (m_pCurrentStream && m_pDirectSoundBuffer) {
    SetOriginalFrequency(m_pCurrentStream->GetSampleRate());

    if (m_trackStatus != STREAM_STATUS_PAUSED)
      m_bLoopTrack = SoundFlags & STREAM_FLAG_LOOP;

    if (m_trackStatus == STREAM_STATUS_STOPPING) {
      AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
      m_pDirectSoundBuffer->Stop();
      StoreBufferStatus(&m_dwBufferStatus, 0);
      m_trackStatus = STREAM_STATUS_STOPPED;
    }

    m_trackStatus = STREAM_STATUS_STARTING;

    AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
    m_pDirectSoundBuffer->SetVolume((LONG)(m_fVol * 100.0f));
#ifdef PLATFORM_3DS
    PortAudioInvalidateChannelVolumeCache(m_channelID);
#endif
    m_pDirectSoundBuffer->Play(0, 0, DSBPLAY_LOOPING);
    StoreBufferStatus(&m_dwBufferStatus, DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);
  }
  UnlockState();
}

int CAEStreamingChannel::SetNextStream(CAEStreamingDecoder *stream) {
  LockState();
  CAEStreamingDecoder *oldNext = m_pNextStream;
  m_pNextStream = stream;
  UnlockState();
  delete oldNext;
  return 0;
}

unsigned long CAEStreamingChannel::FillBuffer(void *pBuf,
                                              unsigned long dwSize) {
  LockState();
  CAEStreamingDecoder *currentStream = m_pCurrentStream;
  UnlockState();
  if (!currentStream)
    return 0;

  unsigned long read = currentStream->FillBuffer(pBuf, dwSize);

  if (read < dwSize) {
    LockState();
    bool loopTrack = m_bLoopTrack;
    CAEStreamingDecoder *nextStream = m_pNextStream;
    UnlockState();

    if (loopTrack) {
      while (read < dwSize) {
        currentStream->SetCursor(1);
        // the ports' (#4835): the address in a pointer-sized integer (Windows'
        // 64-bit unsigned long is 32 bits)
        unsigned long got = currentStream->FillBuffer(
            (void *)((uintptr_t)pBuf + read), dwSize - read);
        if (got == 0)
          break;
        read += got;
      }
    } else if (nextStream) {
      if (currentStream->GetSampleRate() == nextStream->GetSampleRate()) {
        LockState();
        CAEStreamingDecoder *oldStream = m_pCurrentStream;
        m_pCurrentStream = m_pNextStream;
        m_pNextStream = nullptr;
        currentStream = m_pCurrentStream;
        UnlockState();
        delete oldStream;
        if (currentStream) {
          // the ports' (#4835): the address in a pointer-sized integer
          // (Windows' 64-bit unsigned long is 32 bits)
          read += currentStream->FillBuffer((void *)((uintptr_t)pBuf + read),
                                            dwSize - read);
        }
      } else {
        // the ports' (#4835): the address in a pointer-sized integer (Windows'
        // 64-bit unsigned long is 32 bits)
        memset((void *)((uintptr_t)pBuf + read), 0, dwSize - read);
        read = dwSize;
        LockState();
        m_bSilenced = true;
        UnlockState();
      }
    } else {
      LockState();
      if (m_trackStatus != STREAM_STATUS_STOPPING &&
          m_trackStatus != STREAM_STATUS_STOPPED &&
          m_trackStatus != STREAM_STATUS_PAUSED &&
          m_trackStatus != STREAM_STATUS_STARTING &&
          m_trackStatus != STREAM_STATUS_READY) {
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_RUN_REPORTS)
        if (m_trackStatus != STREAM_STATUS_STARVED)
          PortAudioStatsStreamStarved();
#endif
        m_trackStatus = STREAM_STATUS_STARVED;
      }
      UnlockState();
    }
  }

  // PC stored m_lStreamTime here; its callers now store it with the slot it was
  // written from (PlayTimeLock)
  return read;
}

void CAEStreamingChannel::SetBassEQ(Int8 mode, float fScalingFactor) {
  LockState();
  if (mode == BASS_EQ_NORMAL) {
    if (m_bEQEnabled)
      RemoveEQLocked();
    UnlockState();
    return;
  }

  if (!m_bEQEnabled && !InitialiseEQLocked()) {
    UnlockState();
    return;
  }

  if (m_pDirectSoundBuffer) {
    for (int i = 0; i < 2; i++) {
      IDirectSoundFXParamEq *pParamEq;
      if (((IDirectSoundBuffer8 *)m_pDirectSoundBuffer)
              ->GetObjectInPath(GUID_All_Objects, i, IID_IDirectSoundFXParamEq,
                                (void **)&pParamEq) >= 0) {
        DSFXParamEq params = aBassEqParams[mode][i];
        params.fGain *= fScalingFactor;
        pParamEq->SetAllParameters(&params);
        pParamEq->Release();
      }
    }
  }
  UnlockState();
}

void CAEStreamingChannel::SetReady() {
  LockState();
  if (m_trackStatus == STREAM_STATUS_STOPPING) {
    AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
    m_pDirectSoundBuffer->Stop();
    StoreBufferStatus(&m_dwBufferStatus, 0);
    m_trackStatus = STREAM_STATUS_STOPPED;
  }
  if (m_trackStatus == STREAM_STATUS_STOPPED && m_pCurrentStream) {
    AE_STREAM_RELEASE(); // the decoder (a stream switch's, FillBuffer) before
                         // the READY
    m_trackStatus = STREAM_STATUS_READY;
  }
  UnlockState();
}

// PC's has no test for STREAM_STATUS_PAUSED
Bool8 CAEStreamingChannel::IsSoundPlaying() {
  LockState();
#ifdef PLATFORM_3DS
  if (IsPausedDuringSwitchLocked()) {
    UnlockState();
    return false;
  }
#endif
  Bool8 playing = (m_trackStatus == STREAM_STATUS_PLAYING ||
                   m_trackStatus == STREAM_STATUS_STARVED ||
                   m_trackStatus == STREAM_STATUS_STOPPING ||
                   m_trackStatus == STREAM_STATUS_STARTING);
  UnlockState();
  return playing;
}

void CAEStreamingChannel::SetFrequencyScalingFactor(float fScalingFactor) {
  LockState();
  if (fScalingFactor == 0.0f) {
    if (m_pDirectSoundBuffer && m_trackStatus != STREAM_STATUS_PAUSED &&
        (IsBufferPlaying() || m_trackStatus == STREAM_STATUS_STARTING)) {
      if (IsBufferPlaying()) {
        if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer,
                                            AE_VOLUME_SILENT, STREAM_FADE_TIME,
                                            true))
          m_pDirectSoundBuffer->Stop();
      } else {
        AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
        m_pDirectSoundBuffer->Stop();
      }
#ifdef PLATFORM_3DS
      PortAudioInvalidateChannelVolumeCache(m_channelID);
#endif
      StoreBufferStatus(&m_dwBufferStatus, 0);
      m_trackStatus = STREAM_STATUS_PAUSED;
#ifdef PLATFORM_3DS
      m_bPendingUnpause = false;
      m_bHasPendingFreqScale = false;
#endif
    }
  } else if (fScalingFactor > 0.0f) {
#ifdef PLATFORM_3DS
    const bool isSwitching = m_bSwitching;
    if (m_trackStatus == STREAM_STATUS_STARTING || isSwitching) {
      // Defer playback and rate commits while a cross-rate switch fills the
      // buffer.
      if (!isSwitching)
        SetFrequency(ClampFrequency(m_originalFrequency * fScalingFactor));
      m_bHasPendingFreqScale = true;
      m_fPendingFreqScale = fScalingFactor;
      if (m_trackStatus == STREAM_STATUS_STARTING ||
          m_trackStatus == STREAM_STATUS_PAUSED) {
        m_bPendingUnpause = true;
        m_trackStatus = STREAM_STATUS_STARTING;
      }
    } else
#endif
    {
      SetFrequency(ClampFrequency(m_originalFrequency * fScalingFactor));

      if (m_trackStatus == STREAM_STATUS_PAUSED) {
        if (m_pDirectSoundBuffer) {
          AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
          m_pDirectSoundBuffer->SetVolume(DSBVOLUME_MIN);
          m_pDirectSoundBuffer->Play(0, 0, m_bLooping ? DSBPLAY_LOOPING : 0);
          StoreBufferStatus(&m_dwBufferStatus,
                            DSBSTATUS_PLAYING |
                                (m_bLooping ? DSBSTATUS_LOOPING : 0));
          if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer, m_fVol,
                                              STREAM_FADE_TIME, false))
            m_pDirectSoundBuffer->SetVolume((LONG)(m_fVol * 100.0f));
#ifdef PLATFORM_3DS
          PortAudioInvalidateChannelVolumeCache(m_channelID);
#endif
        }
        m_trackStatus = STREAM_STATUS_STARTING;
      }
    }
  }
  UnlockState();
}

void CAEStreamingChannel::Pause() {
  LockState();
  if (m_pDirectSoundBuffer &&
      (IsBufferPlaying() || m_trackStatus == STREAM_STATUS_STARTING)) {
    if (IsBufferPlaying()) {
      if (!AESmoothFadeThread.RequestFade(m_pDirectSoundBuffer,
                                          AE_VOLUME_SILENT, STREAM_FADE_TIME,
                                          true))
        m_pDirectSoundBuffer->Stop();
    } else {
      AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
      m_pDirectSoundBuffer->Stop();
    }
#ifdef PLATFORM_3DS
    PortAudioInvalidateChannelVolumeCache(m_channelID);
#endif
    StoreBufferStatus(&m_dwBufferStatus, 0);
    m_trackStatus = STREAM_STATUS_PAUSED;
#ifdef PLATFORM_3DS
    m_bPendingUnpause = false;
    m_bHasPendingFreqScale = false;
#endif
  }
  UnlockState();
}

// The starved arm falls into the slot's refill and the other arms sit after the
// refill's epilogue, jumping back to it: the original tests the status once
// more, through a flag the starved arm sets, before the other arms (an else-if
// chain keeps them in source order with the refill after them, 102 instructions
// off; a second `m_trackStatus` test is kept as a compare). The slot is
// unsigned (movzx).
void CAEStreamingChannel::Service() {
  unsigned long read = 0;

  LockState();
  UpdateStatus();

  const DWORD bufferStatus = LoadBufferStatus(&m_dwBufferStatus);
  if (bufferStatus & DSBSTATUS_PLAYING) {
    if (m_trackStatus == STREAM_STATUS_STARTING) {
      m_trackStatus = STREAM_STATUS_PLAYING;
#ifdef PLATFORM_3DS
      if (!m_bSwitching)
        ClearPendingStartLocked();
#endif
    } else if (m_trackStatus != STREAM_STATUS_PLAYING &&
             m_trackStatus != STREAM_STATUS_STARVED) {
      if (m_trackStatus == STREAM_STATUS_STOPPING) {
        if (++m_lStoppingFrameCount > 6) {
          m_pDirectSoundBuffer->Stop();
          StoreBufferStatus(&m_dwBufferStatus, 0);
        }
      } else {
        m_lStoppingFrameCount = 0;
        if (m_trackStatus != STREAM_STATUS_READY &&
            m_trackStatus == STREAM_STATUS_STOPPED) {
          m_pDirectSoundBuffer->Stop();
          StoreBufferStatus(&m_dwBufferStatus, 0);
        }
      }
    }
  } else if (m_trackStatus == STREAM_STATUS_STOPPING)
    m_trackStatus = STREAM_STATUS_STOPPED;

  if (m_trackStatus == STREAM_STATUS_PLAYING && !bufferStatus)
    m_trackStatus = STREAM_STATUS_PAUSED;

  if (m_trackStatus != STREAM_STATUS_PLAYING &&
      m_trackStatus != STREAM_STATUS_STARVED &&
      m_trackStatus != STREAM_STATUS_PAUSED) {
    UnlockState();
    return;
  }

  if (!m_pCurrentStream) {
    UnlockState();
    return;
  }

  if ((UInt32)m_pCurrentStream->GetSampleRate() != m_originalFrequency)
    SetOriginalFrequency(m_pCurrentStream->GetSampleRate());

  DWORD playPos;
  m_pDirectSoundBuffer->GetCurrentPosition(&playPos, nullptr);
  UInt8 playSlot = (UInt8)(playPos / STREAM_SLOT_SIZE);

  if (playSlot == m_lastSlot) {
    UnlockState();
    return;
  }

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_RUN_REPORTS)
  bool didRefill = false;
  unsigned long long refillStart = 0;
#endif
  bool bStarved = false;
  if (m_trackStatus == STREAM_STATUS_STARVED) {
    bStarved = true;
    if (m_bShouldStop) {
      m_pDirectSoundBuffer->Stop();
      StoreBufferStatus(&m_dwBufferStatus, 0);
      m_trackStatus = STREAM_STATUS_STOPPED;
      m_bShouldStop = false;
      UnlockState();
      return;
    }
    read = 0;
    m_bShouldStop = true;
  }
  if (!bStarved) {
    if (m_bSilenced) {
      read = 0;
      m_bSilenced = false;
      m_bNeedSwitch = true;
    } else if (m_bNeedSwitch) {
      CAEStreamingDecoder *tempStream = m_pNextStream;
      m_pNextStream = nullptr;
      m_bNeedSwitch = false;
      if (!tempStream) {
        m_trackStatus = STREAM_STATUS_STOPPED;
        StoreBufferStatus(&m_dwBufferStatus, 0);
        ClearPendingStartLocked();
        AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
        m_pDirectSoundBuffer->Stop();
        UnlockState();
        return;
      }
      const bool wasPaused = (m_trackStatus == STREAM_STATUS_PAUSED);
#ifdef PLATFORM_3DS
      // The game restarts a paused stream every frame, which would play the
      // buffer while it is filled.
      m_trackStatus = STREAM_STATUS_STARTING;
      m_bSwitching = true;
      m_bSwitchWasPaused = wasPaused;
      m_bHasPendingFreqScale = false;
      m_bPendingUnpause = false;
      m_fPendingFreqScale = 1.0f;
#else
      m_trackStatus = STREAM_STATUS_PAUSED;
#endif
      // A fix of PC's own bug (#4696): PC's (4f2550) calls Stop(false) here,
      // which asks the smooth fade thread to fade the buffer out over 35 ms and
      // stop it at the end. The Play below doesn't cancel that fade (it only
      // does for STREAM_STATUS_STOPPING, and the status is PAUSED), so the fade
      // stops the buffer after it has started the next track: a track at
      // another sample rate from the one before goes silent, and the stream
      // stays on it. The buffer only holds the silence FillBuffer wrote
      // (m_bSilenced), so it is stopped at once, with any fade on it cancelled,
      // as Play and SetReady stop a stopping buffer
      AESmoothFadeThread.CancelFade(m_pDirectSoundBuffer);
      m_pDirectSoundBuffer->Stop();
      StoreBufferStatus(&m_dwBufferStatus, 0);
      UnlockState();
#ifdef PLATFORM_3DS
      if (PrepareStreamInternal(tempStream, 0, false, true) != 0) {
        delete tempStream;
        LockState();
        ClearPendingStartLocked();
        if (m_trackStatus != STREAM_STATUS_STOPPING)
          m_trackStatus = STREAM_STATUS_STOPPED;
        StoreBufferStatus(&m_dwBufferStatus, 0);
        UnlockState();
      }
#else
      if (PrepareStream(tempStream, 0, false) == 0) {
        if (!wasPaused)
          Play(0, 0, 1.0f);
      } else {
        delete tempStream;
        LockState();
        if (m_trackStatus != STREAM_STATUS_STOPPING)
          m_trackStatus = STREAM_STATUS_STOPPED;
        StoreBufferStatus(&m_dwBufferStatus, 0);
        UnlockState();
      }
#endif
      return;
    } else if (!m_bNeedToFinish) {
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_RUN_REPORTS)
      didRefill = true;
      refillStart = PortAudioStatsNow();
#endif
      // Release state lock across Vorbis decode so Core 0 queries never stall.
      UnlockState();
      read = FillBuffer(m_pReadBuffer, STREAM_SLOT_SIZE);
      LockState();
      EnterCriticalSection(&PlayTimeLock);
      if (m_pCurrentStream)
        m_lStreamTime = m_pCurrentStream->GetStreamPlayTimeMs();
      m_lastWrittenSlot = playSlot;
      LeaveCriticalSection(&PlayTimeLock);
    } else {
      if (m_trackStatus != STREAM_STATUS_PAUSED) {
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_RUN_REPORTS)
        if (m_trackStatus != STREAM_STATUS_STARVED)
          PortAudioStatsStreamStarved();
#endif
        m_trackStatus = STREAM_STATUS_STARVED;
      }
      UnlockState();
      return;
    }
  }

  void *pAudio;
  DWORD dwBytes;
  if (m_pDirectSoundBuffer->Lock(m_lastSlot * STREAM_SLOT_SIZE,
                                 STREAM_SLOT_SIZE, &pAudio, &dwBytes, nullptr,
                                 nullptr, 0) >= 0) {
    CopyAndMarkStreamSamples(pAudio, m_pReadBuffer, read, dwBytes);
    m_pDirectSoundBuffer->Unlock(pAudio, dwBytes, nullptr, 0);
  }

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_RUN_REPORTS)
  if (didRefill) {
    unsigned long long refillUs = PortAudioStatsElapsedUs(refillStart);
    PortAudioStatsStreamRefill(refillUs, read, STREAM_SLOT_SIZE);
    DWORD afterPos = 0;
    if ((LoadBufferStatus(&m_dwBufferStatus) & DSBSTATUS_PLAYING) &&
        m_pDirectSoundBuffer->GetCurrentPosition(&afterPos, NULL) >= 0) {
      UInt8 afterSlot = (UInt8)(afterPos / STREAM_SLOT_SIZE);
      unsigned long long slotUs =
          m_originalFrequency
              ? (unsigned long long)STREAM_SLOT_SIZE * 1000000ULL /
                    ((unsigned long long)m_originalFrequency * 4ULL)
              : 0;
      // Record a stream overrun if playback advanced out of playSlot during
      // buffer refill.
      if (afterSlot != playSlot || (slotUs > 0 && refillUs >= slotUs))
        PortAudioStatsStreamOverrun();
    }
  }
#endif

  m_lastSlot = playSlot;
  UnlockState();
}
