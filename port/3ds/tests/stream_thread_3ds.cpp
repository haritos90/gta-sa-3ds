// Host test of the stream thread's requests: a track that cannot be opened, and an open that is interrupted
#include <3ds.h>
#include <windows.h>

#include "Audio/AEAudioUtility.h"
#include "Audio/AEDataStream.h"
#include "Audio/AEPS2AdpcmDecoder.h"
#include "Audio/AEStreamThread.h"
#include "Audio/AEStreamingChannel.h"
#include "Audio/AETrackLoader.h"
#include "Audio/AEUserRadioTrackManager.h"
#include "Audio/AEVorbisDecoder.h"
#include "Core/Timer.h"
#include "audio_stats_3ds.h"
#include "suspend_3ds.h"
#include "win32_threads_3ds.h"

#include <new>
#include <stdio.h>
#include <string.h>

namespace {

const int MISSING_TRACK = 10;
const int LONG_TRACK = 20;
const int NEXT_TRACK = 21;
const int P2AD_TRACK = 30;
const int VORBIS_TRACK = 31;
const int SHORT_TRACK = 32;
const int SEEK_FAIL_TRACK = 33;
const int OOM_TRACK = 34;
const int SUSPEND_RESUME_TRACK = 35;
const int SUSPEND_STOP_TRACK = 36;
const int ENCRYPTED_P2AD_TRACK = 37;

enum DecoderKind {
    DECODER_NONE = 0,
    DECODER_P2AD = 1,
    DECODER_VORBIS = 2,
};

struct MockStreamPayload {
    const unsigned char *bytes;
    size_t len;
    bool failSeek;
};

const unsigned char kP2adMagic[4] = {'P', '2', 'A', 'D'};
const unsigned char kVorbisMagic[4] = {'O', 'g', 'g', 'S'};
const unsigned char kShortBytes[2] = {'P', '2'};

const MockStreamPayload kP2adPayload = {kP2adMagic, sizeof(kP2adMagic), false};
const MockStreamPayload kVorbisPayload = {kVorbisMagic, sizeof(kVorbisMagic), false};
const MockStreamPayload kShortPayload = {kShortBytes, sizeof(kShortBytes), false};
const MockStreamPayload kSeekFailPayload = {kP2adMagic, sizeof(kP2adMagic), true};

int failures;
CAEStreamThread *streamThread;
LPTHREAD_START_ROUTINE threadMain;
int turns;
int openedTrack = -1;
int publishedTrack = -1;
int readsAfterRequest = -1;
DecoderKind lastDecoderKind = DECODER_NONE;
long lastDecoderInitPos = -1;
int mockStreamsAlive = 0;
int mockStreamReleases = 0;
int mockFillBufferCalls = 0;
int mockSeekCalls = 0;
bool failNothrowAlloc = false;
u64 mockTimeMs = 0;
bool advanceClockOnWaitTimeout = false;
int pauseWaitsEntered = 0;
int publishedAtPauseWait = -999;
bool stopOnPauseWait = false;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// Opens for a long time: another track is asked for after the third read
class LongDecoder : public CAEStreamingDecoder {
    int id;

public:
    explicit LongDecoder(int trackId) : CAEStreamingDecoder(NULL), id(trackId) {}
    bool Initialise()
    {
        openedTrack = id;
        if (id == SUSPEND_RESUME_TRACK || id == SUSPEND_STOP_TRACK) {
            // Simulate a suspend timeout while Phase 2 is active before Phase 3 runs.
            stopOnPauseWait = (id == SUSPEND_STOP_TRACK);
            advanceClockOnWaitTimeout = true;
            PortStreamThreadSuspend();
            advanceClockOnWaitTimeout = false;
            return true;
        }
        if (id != LONG_TRACK)
            return true;
        int reads = 0;
        while (reads < 100 && !PortStreamOpenCancelled()) {
            reads++;
            if (reads == 3) {
                streamThread->PlayTrack(NEXT_TRACK, -1, 0, 0, true, false);
                readsAfterRequest = 0;
            } else if (readsAfterRequest >= 0) {
                readsAfterRequest++;
            }
        }
        return reads == 100;
    }
    long FillBuffer(void *out, unsigned long size)
    {
        memset(out, 0, size);
        return (long)size;
    }
    long GetStreamLengthMs() { return 60000; }
    long GetStreamPlayTimeMs() { return 0; }
    void SetCursor(unsigned long) {}
    long GetSampleRate() { return 44100; }
    int GetStreamID() { return id; }
};

// What the game's thread does between two turns of the stream thread
void GameTurn()
{
    switch (turns++) {
    case 0:
        streamThread->PlayTrack(MISSING_TRACK, -1, 0, 0, false, false);
        CHECK(streamThread->GetTrackPlayTime() != STREAM_STATUS_NO_TRACK);
        break;
    case 1:
        CHECK(streamThread->GetTrackPlayTime() == STREAM_STATUS_NO_TRACK);
        CHECK(streamThread->GetPlayingTrackID() == MISSING_TRACK);
        // The same track again: until it was tried, the last failure does not stand for it
        streamThread->PlayTrack(MISSING_TRACK, -1, 0, 0, false, false);
        CHECK(streamThread->GetPlayingTrackID() != MISSING_TRACK);
        break;
    case 2:
        CHECK(streamThread->GetTrackPlayTime() == STREAM_STATUS_NO_TRACK);
        CHECK(streamThread->GetPlayingTrackID() == MISSING_TRACK);
        CHECK(!PortStreamOpenCancelled());
        streamThread->PlayTrack(LONG_TRACK, -1, 0, 0, true, false);
        break;
    case 3:
        CHECK(openedTrack == LONG_TRACK);
        CHECK(readsAfterRequest == 0);
        CHECK(publishedTrack == -1);
        break;
    case 4:
        CHECK(openedTrack == NEXT_TRACK);
        CHECK(publishedTrack == NEXT_TRACK);
        CHECK(streamThread->GetPlayingTrackID() == NEXT_TRACK);
        CHECK(!PortStreamOpenCancelled());
        // Game stream magic sniffing: P2AD selects CAEPS2AdpcmDecoder and restores cursor to 0.
        lastDecoderKind = DECODER_NONE;
        lastDecoderInitPos = -1;
        mockFillBufferCalls = 0;
        mockSeekCalls = 0;
        streamThread->PlayTrack(P2AD_TRACK, -1, 0, 0, false, false);
        break;
    case 5:
        CHECK(lastDecoderKind == DECODER_P2AD);
        CHECK(lastDecoderInitPos == 0);
        CHECK(mockFillBufferCalls == 1);
        CHECK(mockSeekCalls == 1);
        CHECK(publishedTrack == P2AD_TRACK);
        CHECK(mockStreamsAlive == 0);
        // Encrypted stream skips P2AD magic sniffing and selects CAEVorbisDecoder.
        lastDecoderKind = DECODER_NONE;
        lastDecoderInitPos = -1;
        mockFillBufferCalls = 0;
        mockSeekCalls = 0;
        streamThread->PlayTrack(VORBIS_TRACK, -1, 0, 0, false, false);
        break;
    case 6:
        CHECK(lastDecoderKind == DECODER_VORBIS);
        CHECK(lastDecoderInitPos == 0);
        CHECK(mockFillBufferCalls == 0);
        CHECK(mockSeekCalls == 0);
        CHECK(publishedTrack == VORBIS_TRACK);
        CHECK(mockStreamsAlive == 0);
        // Encrypted stream with P2AD-like bytes still skips sniffing and selects CAEVorbisDecoder.
        lastDecoderKind = DECODER_NONE;
        lastDecoderInitPos = -1;
        mockFillBufferCalls = 0;
        mockSeekCalls = 0;
        streamThread->PlayTrack(ENCRYPTED_P2AD_TRACK, -1, 0, 0, false, false);
        break;
    case 7:
        CHECK(lastDecoderKind == DECODER_VORBIS);
        CHECK(lastDecoderInitPos == 0);
        CHECK(mockFillBufferCalls == 0);
        CHECK(mockSeekCalls == 0);
        CHECK(publishedTrack == ENCRYPTED_P2AD_TRACK);
        CHECK(mockStreamsAlive == 0);
        // Short (< 4 byte) unencrypted stream falls back to CAEVorbisDecoder with cursor restored to 0.
        lastDecoderKind = DECODER_NONE;
        lastDecoderInitPos = -1;
        mockFillBufferCalls = 0;
        mockSeekCalls = 0;
        streamThread->PlayTrack(SHORT_TRACK, -1, 0, 0, false, false);
        break;
    case 8:
        CHECK(lastDecoderKind == DECODER_VORBIS);
        CHECK(lastDecoderInitPos == 0);
        CHECK(mockFillBufferCalls == 1);
        CHECK(mockSeekCalls == 1);
        CHECK(publishedTrack == SHORT_TRACK);
        CHECK(mockStreamsAlive == 0);
        // Seek(0, FILE_BEGIN) failure in CreateGameStreamDecoder releases the stream cleanly.
        lastDecoderKind = DECODER_NONE;
        mockStreamReleases = 0;
        streamThread->PlayTrack(SEEK_FAIL_TRACK, -1, 0, 0, false, false);
        break;
    case 9:
        CHECK(lastDecoderKind == DECODER_NONE);
        CHECK(mockStreamReleases == 1);
        CHECK(mockStreamsAlive == 0);
        CHECK(streamThread->GetTrackPlayTime() == STREAM_STATUS_NO_TRACK);
        // OOM during decoder allocation releases the stream consistently via Release().
        lastDecoderKind = DECODER_NONE;
        mockStreamReleases = 0;
        streamThread->PlayTrack(OOM_TRACK, -1, 0, 0, false, false);
        break;
    case 10:
        CHECK(!failNothrowAlloc);
        CHECK(lastDecoderKind == DECODER_NONE);
        CHECK(mockStreamReleases == 1);
        CHECK(mockStreamsAlive == 0);
        CHECK(streamThread->GetTrackPlayTime() == STREAM_STATUS_NO_TRACK);
        // Suspend timeout during Phase 2 parks before Phase 3 and publishes only after resume.
        pauseWaitsEntered = 0;
        publishedAtPauseWait = -999;
        streamThread->PlayTrack(SUSPEND_RESUME_TRACK, -1, 0, 0, true, false);
        break;
    case 11:
        CHECK(pauseWaitsEntered == 1);
        CHECK(publishedAtPauseWait == SHORT_TRACK);
        CHECK(publishedTrack == SUSPEND_RESUME_TRACK);
        // Suspend timeout followed by Stop() aborts Phase 3 without publishing.
        pauseWaitsEntered = 0;
        publishedAtPauseWait = -999;
        streamThread->PlayTrack(SUSPEND_STOP_TRACK, -1, 0, 0, true, false);
        break;
    }
}

}  // namespace

void *operator new(size_t size, const std::nothrow_t &) noexcept
{
    if (failNothrowAlloc) {
        failNothrowAlloc = false;
        return nullptr;
    }
    try {
        return ::operator new(size);
    } catch (...) {
        return nullptr;
    }
}

CAEDataStream::CAEDataStream(int ID, char *file, int start, int size, bool encrypted)
    : m_File(nullptr), m_pFileName(file), m_bInitialised(true), m_cur((unsigned int)start), m_start((unsigned int)start),
      m_size((unsigned int)size), m_ID(ID), m_bEncrypted(encrypted), m_cRefs(1)
{
    mockStreamsAlive++;
}
CAEDataStream::~CAEDataStream() { mockStreamsAlive--; }
size_t CAEDataStream::FillBuffer(void *dest, size_t destSize)
{
    mockFillBufferCalls++;
    const MockStreamPayload *payload = reinterpret_cast<const MockStreamPayload *>(m_pFileName);
    if (!payload)
        return 0;
    const size_t rel = (size_t)(m_cur - m_start);
    if (rel >= payload->len)
        return 0;
    const size_t avail = payload->len - rel;
    const size_t take = destSize < avail ? destSize : avail;
    memcpy(dest, payload->bytes + rel, take);
    m_cur += (unsigned int)take;
    return take;
}
long CAEDataStream::GetCurrentPosition() { return (long)(m_cur - m_start); }
int CAEDataStream::Seek(long pos, int whence)
{
    mockSeekCalls++;
    const MockStreamPayload *payload = reinterpret_cast<const MockStreamPayload *>(m_pFileName);
    if (!payload || payload->failSeek || whence != FILE_BEGIN || pos < 0)
        return -1;
    m_cur = m_start + (unsigned int)pos;
    return (int)pos;
}
void CAEDataStream::Close() {}
bool CAEDataStream::Initialise() { return true; }
HRESULT CAEDataStream::Read(void *, ULONG, ULONG *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Seek(LARGE_INTEGER, DWORD, ULARGE_INTEGER *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Stat(STATSTG *, DWORD) { return E_NOTIMPL; }
HRESULT CAEDataStream::QueryInterface(REFIID, void **) { return E_NOINTERFACE; }
ULONG CAEDataStream::AddRef() { return (ULONG)++m_cRefs; }
ULONG CAEDataStream::Release()
{
    mockStreamReleases++;
    if (--m_cRefs == 0) {
        delete this;
        return 0;
    }
    return 0xbad;
}

CAEUserRadioTrackManager AEUserRadioTrackManager;
uint32 CTimer::m_snTimeInMilliseconds;
CAEUserRadioTrackManager::CAEUserRadioTrackManager() {}
CAEUserRadioTrackManager::~CAEUserRadioTrackManager() {}
CAEStreamingDecoder *CAEUserRadioTrackManager::CreateDecoder(int trackId) { return new LongDecoder(trackId); }
bool IsForeground() { return true; }
uint64 CAEAudioUtility::GetCurrentTimeInMilliseconds() { return 0; }

CAEStreamingDecoder::CAEStreamingDecoder(CAEDataStream *stream) : m_pStream(stream) {}
CAEStreamingDecoder::~CAEStreamingDecoder() { delete m_pStream; }
CAETrackLoader::CAETrackLoader() {}
CAETrackLoader::~CAETrackLoader() {}
bool CAETrackLoader::Initialise() { return true; }
CAEDataStream *CAETrackLoader::GetDataStream(unsigned int trackId)
{
    if (trackId == P2AD_TRACK)
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kP2adPayload)), 0, 4,
                                 false);
    if (trackId == VORBIS_TRACK)
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kVorbisPayload)), 0,
                                 4, true);
    if (trackId == SHORT_TRACK)
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kShortPayload)), 0, 2,
                                 false);
    if (trackId == ENCRYPTED_P2AD_TRACK)
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kP2adPayload)), 0, 4,
                                 true);
    if (trackId == SEEK_FAIL_TRACK)
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kSeekFailPayload)), 0,
                                 4, false);
    if (trackId == OOM_TRACK) {
        failNothrowAlloc = true;
        return new CAEDataStream((int)trackId, const_cast<char *>(reinterpret_cast<const char *>(&kP2adPayload)), 0, 4,
                                 false);
    }
    return NULL;
}
CAEVorbisDecoder::CAEVorbisDecoder(CAEDataStream *stream, bool) : CAEStreamingDecoder(stream) {}
CAEVorbisDecoder::~CAEVorbisDecoder() {}
bool CAEVorbisDecoder::Initialise()
{
    lastDecoderKind = DECODER_VORBIS;
    lastDecoderInitPos = m_pStream ? m_pStream->GetCurrentPosition() : -1;
    return m_pStream != NULL;
}
long CAEVorbisDecoder::FillBuffer(void *out, unsigned long size)
{
    if (out && size)
        memset(out, 0, size);
    return (long)size;
}
long CAEVorbisDecoder::GetStreamLengthMs() { return 60000; }
long CAEVorbisDecoder::GetStreamPlayTimeMs() { return 0; }
void CAEVorbisDecoder::SetCursor(unsigned long) {}
long CAEVorbisDecoder::GetSampleRate() { return 44100; }
int CAEVorbisDecoder::GetStreamID() { return m_pStream ? m_pStream->m_ID : -1; }
CAEPS2AdpcmDecoder::CAEPS2AdpcmDecoder(CAEDataStream *stream, bool) : CAEStreamingDecoder(stream) {}
CAEPS2AdpcmDecoder::~CAEPS2AdpcmDecoder() {}
bool CAEPS2AdpcmDecoder::Initialise()
{
    lastDecoderKind = DECODER_P2AD;
    lastDecoderInitPos = m_pStream ? m_pStream->GetCurrentPosition() : -1;
    return m_pStream != NULL;
}
long CAEPS2AdpcmDecoder::FillBuffer(void *out, unsigned long size)
{
    if (out && size)
        memset(out, 0, size);
    return (long)size;
}
long CAEPS2AdpcmDecoder::GetStreamLengthMs() { return 60000; }
long CAEPS2AdpcmDecoder::GetStreamPlayTimeMs() { return 0; }
void CAEPS2AdpcmDecoder::SetCursor(unsigned long) {}
long CAEPS2AdpcmDecoder::GetSampleRate() { return 24000; }
int CAEPS2AdpcmDecoder::GetStreamID() { return m_pStream ? m_pStream->m_ID : -1; }

CAEAudioChannel::CAEAudioChannel(IDirectSound *, UInt16, UInt32, UInt16) {}
CAEAudioChannel::~CAEAudioChannel() {}
void CAEAudioChannel::SetVolume(float) {}
void CAEAudioChannel::SetPosition(CVector *) {}
void CAEAudioChannel::SetFrequencyScalingFactor(float) {}
Bool8 CAEAudioChannel::IsBufferPlaying() { return false; }
CAEStreamingChannel::CAEStreamingChannel(IDirectSound *device, UInt16 channel)
    : CAEAudioChannel(device, channel, 48000, 16)
{
}
CAEStreamingChannel::~CAEStreamingChannel() {}
void CAEStreamingChannel::Service() {}
Bool8 CAEStreamingChannel::IsSoundPlaying() { return false; }
long CAEStreamingChannel::GetPlayTime() { return STREAM_STATUS_STOPPED; }
long CAEStreamingChannel::GetHeardTime() { return STREAM_STATUS_STOPPED; }
long CAEStreamingChannel::UpdatePlayTime() { return STREAM_STATUS_STOPPED; }
long CAEStreamingChannel::GetLength() { return 0; }
int CAEStreamingChannel::GetPlayingTrackID() { return publishedTrack; }
int CAEStreamingChannel::GetActiveTrackID() { return publishedTrack; }
void CAEStreamingChannel::SetFrequencyScalingFactor(float) {}
void CAEStreamingChannel::Play(Int16, Int8, float) {}
void CAEStreamingChannel::Pause() {}
void CAEStreamingChannel::Stop(bool) {}
void CAEStreamingChannel::SetReady() {}
int CAEStreamingChannel::SetNextStream(CAEStreamingDecoder *stream)
{
    delete stream;
    return 0;
}
int CAEStreamingChannel::PrepareStream(CAEStreamingDecoder *stream, Int8, bool)
{
    delete stream;
    return 0;
}
int CAEStreamingChannel::PublishPreparedStream(CAEStreamingDecoder *stream, CAEStreamingDecoder *nextStream,
                                               const void *, unsigned long, long, bool, Int8, bool)
{
    publishedTrack = stream->GetStreamID();
    delete stream;
    delete nextStream;
    return 0;
}

HANDLE PortCreateThreadCore2(SIZE_T, LPTHREAD_START_ROUTINE start, LPVOID, DWORD, LPDWORD, int, int)
{
    threadMain = start;
    return NULL;
}

HANDLE PortCreateThreadCore3OrCore1(SIZE_T, LPTHREAD_START_ROUTINE start, LPVOID, DWORD, LPDWORD, int, int, int)
{
    threadMain = start;
    return NULL;
}

extern "C" {
void WINAPI Sleep(DWORD) {}
void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION) {}
void WINAPI EnterCriticalSection(LPCRITICAL_SECTION) {}
void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION) {}
void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION) {}
HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES, LONG, LONG, LPCSTR) { return (HANDLE)1; }
BOOL WINAPI ReleaseSemaphore(HANDLE, LONG, LPLONG) { return TRUE; }
BOOL WINAPI CloseHandle(HANDLE) { return TRUE; }
DWORD WINAPI ResumeThread(HANDLE) { return 0; }
DWORD WINAPI SuspendThread(HANDLE) { return 0; }
DWORD WINAPI WaitForSingleObject(HANDLE, DWORD timeout)
{
    // A wait without a timeout only empties the semaphore
    if (timeout > 0)
        GameTurn();
    return WAIT_TIMEOUT;
}
unsigned long long PortAudioWaitBegin(void) { return 0; }
void PortAudioWaitEnd(PortAudioWaitPlace, unsigned long long, uint32_t) {}
void LightLock_Init(LightLock *lock) { *lock = 0; }
void LightLock_Lock(LightLock *) {}
void LightLock_Unlock(LightLock *) {}
void LightEvent_Init(LightEvent *, ResetType) {}
void LightEvent_Signal(LightEvent *) {}
void LightEvent_Wait(LightEvent *)
{
    pauseWaitsEntered++;
    publishedAtPauseWait = publishedTrack;
    if (stopOnPauseWait)
        streamThread->Stop();
    else
        PortStreamThreadResume();
}
int LightEvent_WaitTimeout(LightEvent *, s64)
{
    if (advanceClockOnWaitTimeout)
        mockTimeMs += 100u;
    return 0;
}
u64 osGetTime() { return mockTimeMs; }
}

int main()
{
    CAEStreamThread thread;
    CAEStreamingChannel channel(NULL, 0);
    streamThread = &thread;
    CHECK(thread.Initialise(&channel));
    thread.Start();
    threadMain(&thread);
    CHECK(turns == 12);
    CHECK(pauseWaitsEntered == 1);
    CHECK(publishedAtPauseWait == SUSPEND_RESUME_TRACK);
    CHECK(publishedTrack == SUSPEND_RESUME_TRACK);
    CHECK(mockStreamsAlive == 0);
    printf("stopped %d reads after the next request\n", readsAfterRequest);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
