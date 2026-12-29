// Host test of the stream thread's requests: a track that cannot be opened, and an open that is interrupted
#include <3ds.h>
#include <windows.h>

#include "Audio/AEAudioUtility.h"
#include "Audio/AEStreamThread.h"
#include "Audio/AEStreamingChannel.h"
#include "Audio/AETrackLoader.h"
#include "Audio/AEUserRadioTrackManager.h"
#include "Audio/AEPS2AdpcmDecoder.h"
#include "Audio/AEVorbisDecoder.h"
#include "Core/Timer.h"
#include "audio_stats_3ds.h"
#include "win32_threads_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

const int MISSING_TRACK = 10;
const int LONG_TRACK = 20;
const int NEXT_TRACK = 21;

int failures;
CAEStreamThread *streamThread;
LPTHREAD_START_ROUTINE threadMain;
int turns;
int openedTrack = -1;
int publishedTrack = -1;
int readsAfterRequest = -1;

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
        streamThread->Stop();
        break;
    }
}

}  // namespace

CAEUserRadioTrackManager AEUserRadioTrackManager;
uint32 CTimer::m_snTimeInMilliseconds;
CAEUserRadioTrackManager::CAEUserRadioTrackManager() {}
CAEUserRadioTrackManager::~CAEUserRadioTrackManager() {}
CAEStreamingDecoder *CAEUserRadioTrackManager::CreateDecoder(int trackId) { return new LongDecoder(trackId); }
bool IsForeground() { return true; }
uint64 CAEAudioUtility::GetCurrentTimeInMilliseconds() { return 0; }

CAEStreamingDecoder::CAEStreamingDecoder(CAEDataStream *stream) : m_pStream(stream) {}
CAEStreamingDecoder::~CAEStreamingDecoder() {}
CAETrackLoader::CAETrackLoader() {}
CAETrackLoader::~CAETrackLoader() {}
bool CAETrackLoader::Initialise() { return true; }
// The pack is missing
CAEDataStream *CAETrackLoader::GetDataStream(unsigned int) { return NULL; }
CAEVorbisDecoder::CAEVorbisDecoder(CAEDataStream *stream, bool) : CAEStreamingDecoder(stream) {}
CAEVorbisDecoder::~CAEVorbisDecoder() {}
bool CAEVorbisDecoder::Initialise() { return m_pStream != NULL; }
long CAEVorbisDecoder::FillBuffer(void *, unsigned long) { return 0; }
long CAEVorbisDecoder::GetStreamLengthMs() { return 0; }
long CAEVorbisDecoder::GetStreamPlayTimeMs() { return 0; }
void CAEVorbisDecoder::SetCursor(unsigned long) {}
long CAEVorbisDecoder::GetSampleRate() { return 0; }
int CAEVorbisDecoder::GetStreamID() { return 0; }
CAEPS2AdpcmDecoder::CAEPS2AdpcmDecoder(CAEDataStream *stream, bool) : CAEStreamingDecoder(stream) {}
CAEPS2AdpcmDecoder::~CAEPS2AdpcmDecoder() {}
bool CAEPS2AdpcmDecoder::Initialise() { return m_pStream != NULL; }
long CAEPS2AdpcmDecoder::FillBuffer(void *, unsigned long) { return 0; }
long CAEPS2AdpcmDecoder::GetStreamLengthMs() { return 0; }
long CAEPS2AdpcmDecoder::GetStreamPlayTimeMs() { return 0; }
void CAEPS2AdpcmDecoder::SetCursor(unsigned long) {}
long CAEPS2AdpcmDecoder::GetSampleRate() { return 0; }
int CAEPS2AdpcmDecoder::GetStreamID() { return 0; }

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
void LightEvent_Wait(LightEvent *) {}
int LightEvent_WaitTimeout(LightEvent *, s64) { return 0; }
u64 osGetTime() { return 0; }
}

int main()
{
    CAEStreamThread thread;
    CAEStreamingChannel channel(NULL, 0);
    streamThread = &thread;
    CHECK(thread.Initialise(&channel));
    thread.Start();
    threadMain(&thread);
    CHECK(turns == 5);
    printf("stopped %d reads after the next request\n", readsAfterRequest);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
