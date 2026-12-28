#include "GenericGameStorage.h"
#include "../Clothes/clothes.h"
#include "../Collision/Collision.h"
#include "../Control/gamelogic.h"
#include "../Control/gangwars.h"
#include "../Control/pickups.h"
#include "../Control/script.h"
#include "../Control/tag.h"
#include "../Core/Camera.h"
#include "../Core/Game.h"
#include "../Core/Stats.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Core/ropes.h"
#include "../Core/zones.h"
#include "../Maths/Maths.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/PopCycle.h"
#include "../Renderer/Streaming.h"
#include "../Text/text.h"
#include "pcsave.h"
#ifdef PLATFORM_3DS
#undef rand
#endif
#include <algorithm>
#ifdef PLATFORM_3DS
#define rand gtasa_rand
#endif
#include <string.h>
#include <vector>
// the original's file works out Camera.h and handlingMgr.h's constants at startup (851b70-851c10, #383)
#include "../Vehicles/handlingMgr.h"

// the file's .data (8d2bd4-8d2be4), Android's, in its order
UInt32 TimeToStayFadedBeforeFadeOut = 1750;  // #4452: in ms, Android's literal
char CGenericGameStorage::ms_BlockTagName[SAVE_BLOCK_TAG_LENGTH + 1] = "BLOCK";
uint32 CGenericGameStorage::ms_WorkBufferSize = SAVE_WORK_BUFFER_SIZE;

// the file's .bss (c15f60-c16f18). Under the precompiled header its plain globals come out in the reverse of the order
// they're first touched, and GenericGameStorage.h's inline bodies touch ms_Slots, ms_SlotFileName and ms_SlotSaveDate
// first; the zero-initialised ones come after the plain ones, in the order they're defined here. Both together give
// the original's order (the zero initialisers are class K, #3296)
UInt32 CGenericGameStorage::ms_CheckSum;
char CGenericGameStorage::ms_SaveFileNameJustSaved[MAX_PATH];
char CGenericGameStorage::ms_LoadFileName[SAVE_FILE_NAME_LENGTH];
char CGenericGameStorage::ms_LoadFileNameWithPath[SAVE_FILE_NAME_LENGTH];
// Android's (9 slots there), which nothing reads here either
char SlotSaveDate[NUM_SAVE_SLOTS][SAVE_SLOT_DATE_LENGTH] = {0};
char CGenericGameStorage::ms_ValidSaveName[MAX_PATH] = {0};
bool JustLoadedDontFadeInYet = false;
bool StillToFadeOut = false;
uint32 TimeStartedCountingForFade = 0;
uint8 *CGenericGameStorage::ms_WorkBuffer = NULL;
uint32 CGenericGameStorage::ms_WorkBufferPos = 0;
s_native CGenericGameStorage::ms_FileHandle = 0;
UInt32 CGenericGameStorage::ms_FilePos = 0;
UInt32 CGenericGameStorage::ms_FileSize = 0;
bool CGenericGameStorage::ms_bFailed = false;
bool CGenericGameStorage::ms_bLoading = false;

// #5738: the save list, in place of PC's ms_Slots, ms_SlotFileName and ms_SlotSaveDate (eight rows each): the saves
// in the list's order, and the number of every GTASAsf<n>.b found, in order, listed or not
static std::vector<CSaveSlotInfo> SaveList;
static std::vector<int32> SaveFilesFound;

// The list's order: newest first, by the time each save was made (its own m_SaveTime, which PC's saves have too, so a
// save copied from another machine keeps its place), then by file number. With dozens of saves the one wanted is
// nearly always the latest, and the Save page's "New save" row and the saves just made are together at the top. PC's
// order, by slot, is the file number alone: CompareSaveSlots returning `a.Slot < b.Slot`
static bool CompareSaveSlots(const CSaveSlotInfo &a, const CSaveSlotInfo &b)
{
    const SYSTEMTIME &ta = a.SaveTime, &tb = b.SaveTime;
    const WORD fa[] = {ta.wYear, ta.wMonth, ta.wDay, ta.wHour, ta.wMinute, ta.wSecond, ta.wMilliseconds};
    const WORD fb[] = {tb.wYear, tb.wMonth, tb.wDay, tb.wHour, tb.wMinute, tb.wSecond, tb.wMilliseconds};
    for (uint32 i = 0; i < sizeof(fa) / sizeof(fa[0]); i++)
    {
        if (fa[i] != fb[i])
            return fa[i] > fb[i];
    }
    return a.Slot < b.Slot;
}

int32 CGenericGameStorage::GetNumberOfSaves()
{
    return (int32)SaveList.size();
}

CSaveSlotInfo *CGenericGameStorage::GetSaveInList(int32 Entry)
{
    if (Entry < 0 || Entry >= (int32)SaveList.size())
        return NULL;
    return &SaveList[Entry];
}

CSaveSlotInfo *CGenericGameStorage::FindSaveSlot(int32 Slot)
{
    for (uint32 i = 0; i < SaveList.size(); i++)
    {
        if (SaveList[i].Slot == Slot)
            return &SaveList[i];
    }
    return NULL;
}

int CGenericGameStorage::GetSlot(int32 i)
{
    CSaveSlotInfo *pSave = FindSaveSlot(i);
    return pSave ? pSave->State : SLOT_FREE;
}

// the lowest number no file has: someone with fewer than eight saves still writes only GTASAsf1.b-GTASAsf8.b, which
// PC 1.0's exe reads, and a deleted save's number is taken again
int32 CGenericGameStorage::GetFreeSaveSlot()
{
    int32 Slot = 0;
    for (uint32 i = 0; i < SaveFilesFound.size() && SaveFilesFound[i] <= Slot; i++)
    {
        if (SaveFilesFound[i] == Slot)
            Slot++;
    }
    return Slot;
}

void CGenericGameStorage::ClearSaveList()
{
    SaveList.clear();
    SaveFilesFound.clear();
}

void CGenericGameStorage::NoteSaveFile(int32 Slot)
{
    SaveFilesFound.insert(std::lower_bound(SaveFilesFound.begin(), SaveFilesFound.end(), Slot), Slot);
}

CSaveSlotInfo *CGenericGameStorage::AddSaveToList(int32 Slot)
{
    CSaveSlotInfo Save;
    memset(&Save, 0, sizeof(Save));
    Save.Slot = Slot;
    Save.State = SLOT_FILLED;
    SaveList.push_back(Save);
    return &SaveList.back();
}

void CGenericGameStorage::SortSaveList()
{
    std::sort(SaveList.begin(), SaveList.end(), CompareSaveSlots);
}

// libGTASA's DWARF has the call to GetSlotSaveDatePC here (line 109), where Android's text reads the array. #5738: the
// slot's row in the list, checked first if it hasn't been (C_PcSave::CheckSlot: PC checked every slot as the menu
// opened), so a row is checked when it's first drawn
char *GetSavedGameDateAndTime(int SlotNumber)
{
    static char NoDate[1];
    CSaveSlotInfo *pSave = CGenericGameStorage::FindSaveSlot(SlotNumber);
    if (!pSave)
        return NoDate;
    PcSaveHelper.CheckSlot(pSave);
    return pSave->Date;
}

CDate::CDate()
{
    Sec = 0;
    Min = 0;
    Hour = 0;
    Day = 0;
    Month = 0;
    Year = 0;
}

bool CDate::operator>(const CDate &RhsDate) const
{
    if (Year > RhsDate.Year)
    {
        return true;
    }
    else if (Year == RhsDate.Year)
    {
        if (Month > RhsDate.Month)
        {
            return true;
        }
        else if (Month == RhsDate.Month)
        {
            if (Day > RhsDate.Day)
            {
                return true;
            }
            else if (Day == RhsDate.Day)
            {
                if (Hour > RhsDate.Hour)
                {
                    return true;
                }
                else if (Hour == RhsDate.Hour)
                {
                    if (Min > RhsDate.Min)
                    {
                        return true;
                    }
                    else if (Min == RhsDate.Min)
                    {
                        if (Sec > RhsDate.Sec)
                        {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

bool CDate::operator<(const CDate &RhsDate) const
{
    if (Year < RhsDate.Year)
    {
        return true;
    }
    else if (Year == RhsDate.Year)
    {
        if (Month < RhsDate.Month)
        {
            return true;
        }
        else if (Month == RhsDate.Month)
        {
            if (Day < RhsDate.Day)
            {
                return true;
            }
            else if (Day == RhsDate.Day)
            {
                if (Hour < RhsDate.Hour)
                {
                    return true;
                }
                else if (Hour == RhsDate.Hour)
                {
                    if (Min < RhsDate.Min)
                    {
                        return true;
                    }
                    else if (Min == RhsDate.Min)
                    {
                        if (Sec < RhsDate.Sec)
                        {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

bool CDate::operator==(const CDate &RhsDate) const
{
    if (Year == RhsDate.Year && Month == RhsDate.Month && Day == RhsDate.Day && Hour == RhsDate.Hour &&
        Min == RhsDate.Min && Sec == RhsDate.Sec)
        return true;
    return false;
}

void CDate::PopulateDateFields(const char &SecPara, const char &MinPara, const char &HourPara, const char &DayPara,
                               const char &MonthPara, const short YearPara)
{
    Sec = SecPara;
    Min = MinPara;
    Hour = HourPara;
    Day = DayPara;
    Month = MonthPara;
    Year = YearPara;
}

void CGenericGameStorage::InitRadioStationPositionList()
{
}

UInt32 CGenericGameStorage::GetSavedRadioStationPosition(Int32 i)
{
    return 0;
}

void CGenericGameStorage::DoGameSpecificStuffAfterSucessLoad()
{
    TheText.Load(false);
    CCollision::SortOutCollisionAfterLoad();
    CStreaming::LoadSceneCollision(TheCamera.GetPosition());
    CStreaming::LoadScene(TheCamera.GetPosition());
    CStreaming::LoadAllRequestedModels(false);
    CGame::TidyUpMemory(true, false);
    JustLoadedDontFadeInYet = true;
    StillToFadeOut = true;
    TheCamera.Fade(0.0f, CCamera::FADE_OUT);
    CTheScripts::Process();
    CTagManager::UpdateNumTagged();
    CClothes::RebuildPlayer(CWorld::Players[0].pPed, false);
    CPopCycle::Update();
    CStreaming::RemoveInappropriatePedModels();
    CGangWars::ClearSpecificZonesToTriggerGangWar();
    CGangWars::bTrainingMission = false;

    // libGTASA's DWARF has bSwitchOff here (no location: folded into the call), and its row 356:20 is the initialiser
    // after `\tbool bSwitchOff = `, with the call on the next line. Android's is bGangWarsActive != true; PC passes
    // bGangWarsActive itself
    bool bSwitchOff = CGangWars::bGangWarsActive;
    CTheZones::FillZonesWithGangColours(bSwitchOff);
}

void CGenericGameStorage::DoGameSpecificStuffBeforeSave()
{
    CRopes::Shutdown();
    CPickups::RemovePickupObjects();
    CWorld::Players[0].pPed->m_nHealth = MIN(CWorld::Players[0].MaxHealth, SAVE_PLAYER_HEALTH_CAP);
    CGangWars::EndGangWar(false);
    CStats::IncrementStat(TIMES_SAVED, 1.0f);
    CGameLogic::PassTime(SAVE_TIME_PASSED);
    CWorld::Players[CWorld::PlayerInFocus].TimeLastEaten = 0;
    FindPlayerPed()->ResetSprintEnergy();
    FindPlayerPed()->SetWantedLevel(0);
    CGame::TidyUpMemory(true, false);
}

bool CGenericGameStorage::RestoreForStartLoad()
{
    return false;
}
