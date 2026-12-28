// Host test: the tuned station that the bottom screen reads is the one the top screen names
#include "Audio/AERadioTrackManager.h"
#include "Audio/AEStreamingChannel.h"
#include "Audio/AEUserRadioTrackManager.h"
#include "Audio/PC/GameAudioEvents.h"
#include "Audio/RadioStations.h"
#include "audio_stats_3ds.h"

#include <stdio.h>
#include <string.h>

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

const int FRAME_MS = 33;

tVehicleAudioSettings carRadio;
int padStep;
int streamStatus = STREAM_STATUS_STOPPED;
int randomCount;
char topName[8];

}  // namespace

// Stand-ins for the game around the radio; the objects are zeroed memory of ample size.
alignas(16) char AEAudioHardware[65536];
alignas(16) char AudioEngine[65536];
alignas(16) char FrontEndMenuManager[65536];
alignas(16) char HudColour[65536];
alignas(16) char RsGlobal[1024];
alignas(16) char TheCamera[65536];
alignas(16) char TheText[65536];
CAEUserRadioTrackManager AEUserRadioTrackManager;

class CAudioEngine
{
public:
    void StopAmbienceTrack(Bool8);
    Int32 GetMissionAudioEvent(UInt8);
    Bool8 IsAmbienceRadioActive();
    Bool8 IsAmbienceTrackActive();
    Int32 GetCutsceneTrackStatus();
    CVector *GetMissionAudioPosition(UInt8);
    void ReportFrontendAudioEvent(int, float, float);
    Bool8 IsMissionAudioSampleFinished(UInt8);
    Bool8 DoesAmbienceTrackOverrideRadio();
    void StopRadio(tVehicleAudioSettings *, Bool8);
};
void CAudioEngine::StopAmbienceTrack(Bool8) {}
Int32 CAudioEngine::GetMissionAudioEvent(UInt8) { return -1; }
Bool8 CAudioEngine::IsAmbienceRadioActive() { return false; }
Bool8 CAudioEngine::IsAmbienceTrackActive() { return false; }
Int32 CAudioEngine::GetCutsceneTrackStatus() { return 0; }
CVector *CAudioEngine::GetMissionAudioPosition(UInt8) { return NULL; }
void CAudioEngine::ReportFrontendAudioEvent(int, float, float) {}
Bool8 CAudioEngine::IsMissionAudioSampleFinished(UInt8) { return true; }
Bool8 CAudioEngine::DoesAmbienceTrackOverrideRadio() { return false; }
void CAudioEngine::StopRadio(tVehicleAudioSettings *, Bool8) {}

class CAEAudioHardware
{
public:
    void SetBassSetting(Int8, float);
    void SetChannelFlags(Int16, UInt16, Int16);
    int GetActiveTrackID();
    long int GetTrackLengthMs();
    long int GetTrackPlayTime();
    void SetChannelVolume(Int16, UInt16, float, Bool8);
    int GetPlayingTrackID();
    void StartTrackPlayback();
    float GetMusicMasterScalingFactor();
    float GetEffectsMasterScalingFactor();
    void SetChannelFrequencyScalingFactor(Int16, UInt16, float);
    void Service();
    void PlayTrack(unsigned int, int, unsigned int, char, bool, bool);
    void StopTrack();
};
void CAEAudioHardware::SetBassSetting(Int8, float) {}
void CAEAudioHardware::SetChannelFlags(Int16, UInt16, Int16) {}
int CAEAudioHardware::GetActiveTrackID() { return -1; }
long int CAEAudioHardware::GetTrackLengthMs() { return 1000000; }
long int CAEAudioHardware::GetTrackPlayTime() { return streamStatus; }
void CAEAudioHardware::SetChannelVolume(Int16, UInt16, float, Bool8) {}
int CAEAudioHardware::GetPlayingTrackID() { return -1; }
void CAEAudioHardware::StartTrackPlayback() { streamStatus = 1; }
float CAEAudioHardware::GetMusicMasterScalingFactor() { return 1.0f; }
float CAEAudioHardware::GetEffectsMasterScalingFactor() { return 1.0f; }
void CAEAudioHardware::SetChannelFrequencyScalingFactor(Int16, UInt16, float) {}
void CAEAudioHardware::Service() {}
void CAEAudioHardware::PlayTrack(unsigned int, int, unsigned int, char, bool, bool) { streamStatus = STREAM_STATUS_READY; }
void CAEAudioHardware::StopTrack() { streamStatus = STREAM_STATUS_STOPPED; }

class CAEAudioUtility
{
public:
    static Int32 GetRandomNumberInRange(Int32, Int32);
    static Bool8 ResolveProbability(float);
};
// Every value of a range comes in turn, so a search for an unused track ends.
Int32 CAEAudioUtility::GetRandomNumberInRange(Int32 Min, Int32 Max) { return Min + randomCount++ % (Max - Min + 1); }
Bool8 CAEAudioUtility::ResolveProbability(float) { return false; }

class CPad
{
public:
    static CPad *GetPad(Int32);
    bool NextStationJustUp();
    bool LastStationJustUp();
};
alignas(16) char pad[4096];
CPad *CPad::GetPad(Int32) { return (CPad *)pad; }
bool CPad::NextStationJustUp() { return padStep > 0; }
bool CPad::LastStationJustUp() { return padStep < 0; }

class CFont
{
public:
    static void SetJustify(uint8);
    static void PrintString(float, float, char *);
    static void SetDropColor(CRGBA);
    static void SetFontStyle(uint8);
    static void SetBackground(uint8, uint8);
    static void SetCentreSize(float);
    static void SetOrientation(uint8);
    static void SetProportional(uint8);
    static void SetRightJustifyWrap(float);
    static void SetEdge(int8);
    static void SetColor(CRGBA);
    static void SetScale(float, float);
};
void CFont::SetJustify(uint8) {}
void CFont::PrintString(float, float, char *name) { strncpy(topName, name, sizeof(topName) - 1); }
void CFont::SetDropColor(CRGBA) {}
void CFont::SetFontStyle(uint8) {}
void CFont::SetBackground(uint8, uint8) {}
void CFont::SetCentreSize(float) {}
void CFont::SetOrientation(uint8) {}
void CFont::SetProportional(uint8) {}
void CFont::SetRightJustifyWrap(float) {}
void CFont::SetEdge(int8) {}
void CFont::SetColor(CRGBA) {}
void CFont::SetScale(float, float) {}
void RenderFontBuffer() {}

// The name of a station is its text key here.
class CText
{
public:
    char *Get(const char *);
};
char *CText::Get(const char *key)
{
    static char name[8];
    strncpy(name, key, sizeof(name) - 1);
    return name;
}

class CStats
{
public:
    static float GetStatValue(UInt16);
    static Int32 *GetFullFavoriteRadioStationList();
};
float CStats::GetStatValue(UInt16) { return 0.0f; }
Int32 *CStats::GetFullFavoriteRadioStationList()
{
    static Int32 times[NUM_RADIO_STATIONS];
    return times;
}

class CHudColours
{
public:
    CRGBA GetRGBA(uint8);
};
CRGBA CHudColours::GetRGBA(uint8) { return CRGBA(0, 0, 0, 0); }
CRGBA::CRGBA(UInt8 r, UInt8 g, UInt8 b, UInt8 a)
{
    red = r;
    green = g;
    blue = b;
    alpha = a;
}

class CGameLogic { public: static bool LaRiotsActiveHere(); };
bool CGameLogic::LaRiotsActiveHere() { return false; }
class CGame { public: static int32 currArea; };
int32 CGame::currArea;
class CReplay { public: static uint8 Mode; };
uint8 CReplay::Mode;
class CAEPedSpeechAudioEntity { public: static Bool8 s_bForceAudible; };
Bool8 CAEPedSpeechAudioEntity::s_bForceAudible;
class CAEAudioEnvironment { public: static void GetPositionRelativeToCamera(CVector *, CVector *); };
void CAEAudioEnvironment::GetPositionRelativeToCamera(CVector *, CVector *) {}

CAEUserRadioTrackManager::CAEUserRadioTrackManager() { memset(this, 0, sizeof(*this)); }
CAEUserRadioTrackManager::~CAEUserRadioTrackManager() {}
Int8 CAEUserRadioTrackManager::GetPlayMode() { return 0; }
int CAEUserRadioTrackManager::GetNextTrackID() { return -1; }
void CAEUserRadioTrackManager::SetLastTrackID(int) {}

tVehicleAudioSettings *CAEVehicleAudioEntity::StaticGetPlayerVehicleAudioSettingsForRadio() { return &carRadio; }
CVehicle *FindPlayerVehicle(int, bool) { return (CVehicle *)pad; }
bool CWeather::ForecastWeather(Int32, Int32) { return false; }
float PortHudMultX(float, float, bool) { return 1.0f; }
bool PortHudFrontendActive() { return false; }
unsigned long long PortAudioWaitBegin(void) { return 0; }
void PortAudioWaitEnd(PortAudioWaitPlace, unsigned long long, uint32_t) {}
void Sleep(DWORD) {}
bool AudioWaitShouldAbort() { return false; }

uint8 CClock::daysInMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
UInt8 CClock::ms_nGameClockDays;
UInt8 CClock::ms_nGameClockHours;
UInt8 CClock::ms_nGameClockMonths;
bool CTimer::m_CodePause;
bool CTimer::m_UserPause;
float CTimer::ms_fTimeStep;
uint32 CTimer::m_snTimeInMilliseconds;
uint32 CTimer::m_snTimeInMillisecondsPauseMode;
bool CTimer::GetIsSlowMotionActive() { return false; }

namespace {

// Run one frame as the game does: buttons, sound, then both screens.
void Frame(int step)
{
    CTimer::m_snTimeInMilliseconds += FRAME_MS;
    CTimer::m_snTimeInMillisecondsPauseMode += FRAME_MS;
    padStep = step;
    AERadioTrackManager.Service(streamStatus);
    padStep = 0;

    topName[0] = '\0';
    AERadioTrackManager.DisplayRadioStationName();
    if (topName[0])
    {
        char key[8] = "";
        AERadioTrackManager.GetRadioStationNameKey(AERadioTrackManager.PortGetTunedRadioStationID(), key);
        if (strcmp(key, topName) != 0)
        {
            printf("FAIL the top screen names %s, the bottom screen %s\n", topName, key);
            failures++;
        }
    }
}

void Frames(int count)
{
    while (count-- > 0)
        Frame(0);
}

void Step(int direction, int expected)
{
    Frame(direction);
    CHECK(topName[0]);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == expected);
    Frames(6);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == expected);
}

// Wait until the tuned station plays, which must not change what the screens name.
void WaitForStation(int station)
{
    Frames(200);
    CHECK(AERadioTrackManager.GetCurrentRadioStationID() == station);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == station);
}

void Start(int station, int trackCount)
{
    AEUserRadioTrackManager.m_nNumTracks = (UInt16)trackCount;
    streamStatus = STREAM_STATUS_STOPPED;
    carRadio.RadioType = AE_RADIO;
    AERadioTrackManager.StopRadio(NULL, true);
    Frames(4);
    AERadioTrackManager.Reset();
    AERadioTrackManager.StartRadio((Int8)station, BASS_NORMAL, 0.0f, false);
    WaitForStation(station);
}

void TestSteps()
{
    // Several steps in a row are counted while the old station still counts as the playing one.
    Start(RS_COUNTRY, 0);
    Step(1, RS_CLASSIC_ROCK);
    CHECK(AERadioTrackManager.GetCurrentRadioStationID() == RS_COUNTRY);
    Step(1, RS_DISCO_FUNK_SOUL);
    Step(1, RS_HOUSE_CLASSICS);
    Step(-1, RS_DISCO_FUNK_SOUL);
    CHECK(AERadioTrackManager.GetCurrentRadioStationID() == RS_COUNTRY);
    WaitForStation(RS_DISCO_FUNK_SOUL);

    // Steps that end where they began leave the station as it was.
    Step(1, RS_HOUSE_CLASSICS);
    Step(-1, RS_DISCO_FUNK_SOUL);
    WaitForStation(RS_DISCO_FUNK_SOUL);
}

void TestWrap()
{
    // Down past the first station turns the radio off; the next steps go on from there.
    Start(RS_CLASSIC_HIP_HOP, 1);
    Step(-1, RS_OFF);
    WaitForStation(RS_OFF);
    Step(1, RS_CLASSIC_HIP_HOP);
    CHECK(AERadioTrackManager.GetCurrentRadioStationID() == RS_OFF);
    WaitForStation(RS_CLASSIC_HIP_HOP);

    // Up past the last one goes through the user tracks and off, and round to the first.
    Start(RS_TALK, 1);
    Step(1, RS_MP3);
    Step(1, RS_OFF);
    Step(1, RS_CLASSIC_HIP_HOP);
    Step(1, RS_COUNTRY);
    WaitForStation(RS_COUNTRY);
}

void TestPickerChoice()
{
    // The choice shows at once and through the frames until the station plays.
    Start(RS_COUNTRY, 0);
    AERadioTrackManager.RetuneRadio(RS_REGGAE);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == RS_REGGAE);
    CHECK(AERadioTrackManager.GetCurrentRadioStationID() == RS_COUNTRY);
    for (int i = 0; i < 200; i++)
    {
        Frame(0);
        CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == RS_REGGAE);
    }
    WaitForStation(RS_REGGAE);

    // A button pressed while the choice is still tuning counts from the choice.
    AERadioTrackManager.RetuneRadio(RS_COUNTRY);
    Frames(3);
    Step(1, RS_CLASSIC_ROCK);
    WaitForStation(RS_CLASSIC_ROCK);

    AERadioTrackManager.RetuneRadio(RS_OFF);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == RS_OFF);
    WaitForStation(RS_OFF);
}

void TestPoliceBand()
{
    Start(RS_COUNTRY, 0);
    carRadio.RadioType = AE_RADIO_ES;
    AERadioTrackManager.StartRadio(RS_POLICE_BAND, BASS_NORMAL, 0.0f, false);
    Frames(200);
    CHECK(AERadioTrackManager.PortGetTunedRadioStationID() == RS_POLICE_BAND);
}

}  // namespace

int main()
{
    TestSteps();
    TestWrap();
    TestPickerChoice();
    TestPoliceBand();
    printf(failures ? "FAIL %d\n" : "PASS radio_tuned_3ds\n", failures);
    return failures ? 1 : 0;
}
