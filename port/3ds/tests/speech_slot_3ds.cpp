// Host test that a spoken line which cannot be loaded frees its speech slot
#include "Peds/PedGroup.h"
#include "Peds/Ped.h"

#include "Audio/AEAudioHardware.h"
#include "Audio/AEAudioUtility.h"
#include "Audio/AEPedSpeechAudioEntity.h"
#include "Audio/AESoundManager.h"
#include "Audio/AEVehicleAudioEntity.h"
#include "Control/gamelogic.h"
#include "Control/script.h"
#include "Core/Camera.h"
#include "Core/KeyGen.h"
#include "Core/Stats.h"
#include "Core/Timer.h"
#include "ModelInfo/ModelInfo.h"
#include "ModelInfo/PedModelInfo.h"
#include "Renderer/Streaming.h"
#include "Renderer/weather.h"
#include "Task/TaskManager.h"
#include "Task/TaskSecondary.h"

#include <new>
#include <stdio.h>

namespace {

int failures;
// The loader's side of the line under test
bool lineRequested;
bool lineLoaded;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

typedef CAEPedSpeechAudioEntity Speech;

// The test reads no more of the speaker than his missing task list
alignas(CPed) char speaker[sizeof(CPed)];

class PedSpeech : public CAEPedSpeechAudioEntity {
public:
    explicit PedSpeech(Int16 pedType)
    {
        m_pGameEntity = reinterpret_cast<CEntity *>(speaker);
        m_PedType = pedType;
        b_Initialised = true;
    }
};

// Ask for a line the way AddSayEvent does once a slot was found
void Say(CAEPedSpeechAudioEntity &entity, Int16 slot)
{
    lineLoaded = false;
    entity.m_PedSpeechSlotID = slot;
    entity.m_BankID = 3;
    entity.m_SoundID = 7;
    entity.m_bPlayingSpeech = true;
    if (entity.m_PedType == PED_TYPE_PLAYER)
        Speech::s_bAPlayerSpeaking = true;
    entity.LoadAndPlaySpeech(5000);
    CHECK(lineRequested);
    CHECK(Speech::s_PedSpeechSlots[slot].GetInUse() == SPEECH_SLOT_LOADING);
}

void CheckLostLine(CAEPedSpeechAudioEntity &entity, Int16 slot, int slotStateAfter)
{
    Say(entity, slot);
    for (int frame = 0; frame < 5; frame++)
        Speech::Service();
    CHECK(entity.GetPedTalking());
    CHECK(Speech::s_PedSpeechSlots[slot].GetInUse() == SPEECH_SLOT_LOADING);

    lineRequested = false;
    Speech::Service();
    CHECK(!entity.GetPedTalking());
    CHECK(Speech::s_PedSpeechSlots[slot].GetInUse() == slotStateAfter);
    CHECK(entity.m_PedSpeechSlotID == -1);
    CHECK(!Speech::s_bAPlayerSpeaking);
}

void CheckLoadedLine(CAEPedSpeechAudioEntity &entity, Int16 slot)
{
    Say(entity, slot);
    // The loader drops the request in the step that loads the sound
    lineRequested = false;
    lineLoaded = true;
    Speech::Service();
    CHECK(entity.GetPedTalking());
    CHECK(Speech::s_PedSpeechSlots[slot].GetInUse() == SPEECH_SLOT_WAITING);
    entity.StopCurrentSpeech();
    CHECK(Speech::s_PedSpeechSlots[slot].GetInUse() == SPEECH_SLOT_FREE);
}

}  // namespace

// Stand-ins for the engine
CAEAudioHardware AEAudioHardware;
CAESoundManager AESoundManager;
CCamera TheCamera;
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
CPedGroup CPedGroups::ms_groups[MAX_NUM_GROUPS];
CVehicle *CAEVehicleAudioEntity::s_pPlayerAttachedForRadio;
UInt8 CGameLogic::GameState;
UInt32 CTheScripts::LastMissionPassedTime;
float CWeather::UnderWaterness;
int32 CStreaming::ms_numModelsRequested;
signed char *CAEAudioEntity::m_pAudioEventVolumes;
uint32 CTimer::m_FrameCounter;
uint32 CTimer::m_snTimeInMilliseconds = 1000;
CPedGroupMembership::CPedGroupMembership() {}
CPedGroupMembership::~CPedGroupMembership() {}
CPedGroupIntelligence::CPedGroupIntelligence() {}
CPedGroupIntelligence::~CPedGroupIntelligence() {}
CPedGroup::CPedGroup() {}
CPedGroup::~CPedGroup() {}
CPlaceable::CPlaceable() {}
CPlaceable::~CPlaceable() {}
CMatrix::~CMatrix() {}
void CCam::Init() {}
CCamera::CCamera() {}
CCamera::~CCamera() {}
CPlayerPed *FindPlayerPed(Int32) { return NULL; }
Int32 CGameLogic::FindCityClosestToPoint(CVector) { return 0; }
bool CStreaming::IsVeryBusy() { return false; }
float CStats::GetStatValue(UInt16) { return 0.0f; }
uint32 CKeyGen::GetUppercaseKey(const char *) { return 0; }
void CEntity::RegisterReference(CEntity **) {}
void CEntity::CleanUpOldReference(CEntity **) {}
Bool8 CPed::GetPedTalking() { return false; }
Bool8 CPed::CanPedHoldConversation() { return false; }
bool CPed::IsAlive() const { return true; }
void CPedModelInfo::IncrementVoice() {}
CTask *CTaskManager::GetTaskSecondary(const int) const { return NULL; }
int CPedGroupMembership::CountMembersExcludingLeader() const { return 0; }
CPed *CPedGroupMembership::GetMember(const int) const { return NULL; }
void CTaskComplexFacial::SetRequest(int32, int32, int32, int32) {}
void CTaskComplexFacial::StopAll() {}
void CAEAudioEntity::UpdateParameters(CAESound *, Int16) {}
Bool8 CAEAudioUtility::ResolveProbability(float) { return true; }
CVehicle *CAEAudioUtility::FindVehicleOfPlayer() { return NULL; }
Int32 CAEAudioUtility::GetRandomNumberInRange(Int32 from, Int32) { return from; }
Bool8 CAEAudioUtility::GetBankAndSoundFromScriptSlotAudioEvent(Int32 *, Int32 *, Int32 *, Int32) { return false; }
CAESound *CAESoundManager::RequestNewSound(CAESound *) { return NULL; }
CAESound::~CAESound() {}
void CAESound::Initialise(Int16, Int16, CAEAudioEntity *, CVector, float, float, float, float, UInt8, UInt16, float,
                          Int16)
{
}
void CAESound::SetPosition(CVector) {}
void CAESound::StopSoundAndForget() {}
void CAESound::StopSound() {}
void CAESound::RegisterWithPhysicalEntity(CEntity *) {}
CAEAudioHardware::CAEAudioHardware() {}
CAEStreamThread::CAEStreamThread() {}
CAEStreamThread::~CAEStreamThread() {}
void CAEAudioHardware::LoadSound(UInt16, UInt16, Int16) { lineRequested = true; }
Bool8 CAEAudioHardware::IsSoundLoaded(UInt16, UInt16, Int16) { return lineLoaded; }
Bool8 CAEAudioHardware::IsSoundRequested(UInt16 bank, UInt16 sound, Int16)
{
    return lineRequested && bank == 3 && sound == 7;
}

int main()
{
    for (int i = 0; i < PED_SPEECH_NUM_SLOTS; i++)
        Speech::s_PedSpeechSlots[i].Initialise();

    PedSpeech pedestrian(PED_TYPE_GEN);
    PedSpeech player(PED_TYPE_PLAYER);
    CAEPedlessSpeechAudioEntity announcer;
    announcer.Initialise();
    // More lines are lost than there are slots
    for (int i = 0; i < 2 * PED_SPEECH_NUM_PED_SLOTS; i++)
        CheckLostLine(pedestrian, (Int16)(i % PED_SPEECH_NUM_PED_SLOTS), SPEECH_SLOT_FREE);
    CheckLostLine(player, PED_SPEECH_PLAYER_SLOT, SPEECH_SLOT_FREE);
    CheckLostLine(announcer, 2, SPEECH_SLOT_FREE);
    // The slot of a conversation with the player stays reserved for the next line
    CPed *partner = reinterpret_cast<CPed *>(speaker);
    PedSpeech *partnerSpeech = new (&partner->m_PedSpeechAudioEntity) PedSpeech(PED_TYPE_GEN);
    Speech::s_bPlayerConversationHappening = true;
    Speech::s_pPlayerConversationPed = partner;
    Speech::s_pConversationPedSlot1 = 1;
    CheckLostLine(*partnerSpeech, 1, SPEECH_SLOT_RESERVED);
    Speech::s_bPlayerConversationHappening = false;
    CheckLoadedLine(pedestrian, 0);
    CheckLoadedLine(player, PED_SPEECH_PLAYER_SLOT);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
