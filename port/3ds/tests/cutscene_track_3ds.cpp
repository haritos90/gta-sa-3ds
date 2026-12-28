// Host test of the cutscene track manager:
// - a beat track or mission tune ends when its stream pack cannot be opened
// - the wait for a cutscene's track ends when the game is closed meanwhile
#include "Audio/AEAudioHardware.h"
#include "Audio/AECutsceneTrackManager.h"
#include "Audio/AEStreamingChannel.h"
#include "Audio/AudioTracks.h"
#include "Core/Camera.h"
#include "Core/Timer.h"
#include "audio_stats_3ds.h"

#include <stdio.h>
#include <stdlib.h>

namespace {

int failures;
// The stream thread's side: the track asked for, the one reported, and its state
bool packPresent;
int requestedTrack = -1;
int reportedTrack = -1;
long reportedTime = STREAM_STATUS_STOPPED;
int framesToOpen;
int starts;
// Turns of a wait after which the game is closed, or -1 for never
int turnsToClose = -1;
int turnsWaited;
int sleeps;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// One frame of the game: the manager acts on the last report, then the stream thread runs
void Frame()
{
    CTimer::m_snTimeInMilliseconds += 33;
    AECutsceneTrackManager.Service((int)AEAudioHardware.GetTrackPlayTime());
    AEAudioHardware.Service();
}

bool WaitForStatus(int status, int frames)
{
    for (int i = 0; i < frames; i++) {
        if (AECutsceneTrackManager.GetCutsceneTrackStatus() == status)
            return true;
        Frame();
    }
    return false;
}

// The scripts wait for a track that plays, then for its end, also when nothing can be heard
void CheckPlaysAndEnds(bool present)
{
    CHECK(WaitForStatus(CUTSCENE_TRACK_PLAYING, 20));
    CHECK(AECutsceneTrackManager.IsBeatTrackMissing() == !present);
    if (present)
        reportedTime = STREAM_STATUS_STOPPED;
    CHECK(WaitForStatus(CUTSCENE_TRACK_STOPPED, 40));
    CHECK(!AECutsceneTrackManager.IsCutsceneTrackActive());
    CHECK(starts == (present ? 1 : 0));
}

// Wait for the track, start it and wait for its end, as the scripts of the challenges do
void PlayFromScript(bool present)
{
    packPresent = present;
    starts = 0;
    AECutsceneTrackManager.PreloadBeatTrack(1, false);
    CHECK(AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_LOADING);
    CHECK(!AECutsceneTrackManager.IsBeatTrackMissing());
    CHECK(WaitForStatus(CUTSCENE_TRACK_LOADED, 20));
    // A script may take its time before it starts the track
    for (int i = 0; i < 60; i++)
        Frame();
    CHECK(AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_LOADED);
    AECutsceneTrackManager.PlayPreloadedCutsceneTrack();
    CheckPlaysAndEnds(present);
}

// A passed mission starts its tune in the same frame that asks for it
void PlayMissionTune(bool present)
{
    packPresent = present;
    starts = 0;
    AECutsceneTrackManager.PreloadBeatTrack(11, false);
    AECutsceneTrackManager.PlayPreloadedCutsceneTrack();
    CheckPlaysAndEnds(present);
}

// The challenges stop their track themselves once it has reached its end mark
void StopFromScript()
{
    packPresent = false;
    AECutsceneTrackManager.PreloadBeatTrack(1, false);
    CHECK(WaitForStatus(CUTSCENE_TRACK_LOADED, 20));
    AECutsceneTrackManager.PlayPreloadedCutsceneTrack();
    CHECK(WaitForStatus(CUTSCENE_TRACK_PLAYING, 20));
    AECutsceneTrackManager.StopCutsceneTrack();
    CHECK(WaitForStatus(CUTSCENE_TRACK_STOPPED, 5));
    // The end mark stays for a script that looks for it later
    CHECK(AECutsceneTrackManager.IsBeatTrackMissing());
}

// A cutscene keeps its silent track until its own end, so nothing else starts to play meanwhile
void PlayCutscene()
{
    packPresent = false;
    AECutsceneTrackManager.PreloadCutsceneTrack(AUDIO_TRACK_CUTSCENE_BCESAR_2, true);
    AECutsceneTrackManager.PlayPreloadedCutsceneTrack();
    for (int i = 0; i < 20; i++)
        Frame();
    CHECK(AECutsceneTrackManager.IsCutsceneTrackActive());
    CHECK(AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_LOADING);
    CHECK(!AECutsceneTrackManager.IsBeatTrackMissing());
    AECutsceneTrackManager.StopCutsceneTrack();
    CHECK(WaitForStatus(CUTSCENE_TRACK_STOPPED, 20));
}

// The stream thread ends with the game, so the track that a cutscene waits for never comes
void CloseWhileWaiting(int turns)
{
    turnsToClose = turns;
    turnsWaited = 0;
    AECutsceneTrackManager.PreloadCutsceneTrack(AUDIO_TRACK_CUTSCENE_BCESAR_2, true);
    CHECK(turnsWaited == turns);
    CHECK(AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_LOADING);
    turnsToClose = -1;
    requestedTrack = -1;
    reportedTime = STREAM_STATUS_STOPPED;
    AECutsceneTrackManager.StopCutsceneTrack();
    CHECK(WaitForStatus(CUTSCENE_TRACK_STOPPED, 20));
}

// A missing beat track must wait its full timeout even across the 32-bit clock wrap.
void PlayMissingBeatTrackAcrossClockWrap()
{
    CTimer::m_snTimeInMilliseconds = 0xFFFFFE00u;
    packPresent = false;
    starts = 0;
    AECutsceneTrackManager.PreloadBeatTrack(1, false);
    AECutsceneTrackManager.PlayPreloadedCutsceneTrack();
    CHECK(WaitForStatus(CUTSCENE_TRACK_PLAYING, 20));
    uint32 startMs = CTimer::m_snTimeInMilliseconds;
    int elapsedFrames = 0;
    while (AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_PLAYING && elapsedFrames < 60) {
        Frame();
        elapsedFrames++;
    }
    uint32 elapsedMs = CTimer::m_snTimeInMilliseconds - startMs;
    CHECK(AECutsceneTrackManager.GetCutsceneTrackStatus() == CUTSCENE_TRACK_STOPPED);
    CHECK(elapsedMs >= 1000u && elapsedMs < 1100u);
    CHECK(starts == 0);
}

}  // namespace

CAEAudioHardware AEAudioHardware;
bool CTimer::m_UserPause;
bool CTimer::m_CodePause;
uint32 CTimer::m_snTimeInMilliseconds;

CAEAudioHardware::CAEAudioHardware() {}
CAEStreamThread::CAEStreamThread() {}
CAEStreamThread::~CAEStreamThread() {}
void CAEAudioHardware::PlayTrack(unsigned int TrackID, int, unsigned int, char, bool, bool)
{
    requestedTrack = (int)TrackID;
    framesToOpen = 3;
    // The stream thread drops the report of a failure once it is asked again
    if (reportedTime == STREAM_STATUS_NO_TRACK)
        reportedTrack = -1;
}
void CAEAudioHardware::StartTrackPlayback()
{
    starts++;
    reportedTime = 0;
}
void CAEAudioHardware::StopTrack()
{
    if (reportedTime != STREAM_STATUS_NO_TRACK)
        reportedTime = STREAM_STATUS_STOPPED;
}
void CAEAudioHardware::Service()
{
    if (requestedTrack < 0 || turnsToClose >= 0 || --framesToOpen > 0)
        return;
    reportedTrack = requestedTrack;
    reportedTime = packPresent ? STREAM_STATUS_READY : STREAM_STATUS_NO_TRACK;
    requestedTrack = -1;
}
long int CAEAudioHardware::GetTrackPlayTime() { return reportedTime; }
long int CAEAudioHardware::GetTrackLengthMs() { return 60000; }
int CAEAudioHardware::GetPlayingTrackID() { return reportedTrack; }
void CAEAudioHardware::DisableBassEq() {}
void CAEAudioHardware::SetChannelFlags(Int16, UInt16, Int16) {}
void CAEAudioHardware::SetChannelVolume(Int16, UInt16, float, UInt8) {}
void CAEAudioHardware::SetChannelFrequencyScalingFactor(Int16, UInt16, float) {}
void CAEAudioHardware::StopSound(Int16, UInt16) {}

bool AudioWaitShouldAbort()
{
    turnsWaited++;
    return turnsToClose >= 0 && turnsWaited >= turnsToClose;
}

extern "C" {
void WINAPI Sleep(DWORD)
{
    // A wait that goes on for good fails the test instead of holding it.
    if (turnsWaited > 1000 || ++sleeps > 100000) {
        printf("FAIL: a wait did not end\n");
        exit(1);
    }
}
unsigned long long PortAudioWaitBegin(void) { return 0; }
void PortAudioWaitEnd(PortAudioWaitPlace, unsigned long long, uint32_t) {}
}

int main()
{
    PlayFromScript(true);
    PlayFromScript(false);
    // The track that failed just before is asked for again
    PlayFromScript(false);
    PlayFromScript(true);
    PlayMissionTune(true);
    PlayMissionTune(false);
    StopFromScript();
    PlayCutscene();
    CloseWhileWaiting(1);
    CloseWhileWaiting(7);
    PlayCutscene();
    PlayMissingBeatTrackAcrossClockWrap();
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
