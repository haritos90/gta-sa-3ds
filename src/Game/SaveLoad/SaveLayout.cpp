// Written by tools/save-layout.py (#5854): don't edit. The save format's layout, PC 1.0's 32-bit one, which
// every build must keep so that saves move between PC's exe, every sa_modern release and every platform
// (CONTRIBUTING, "Saves stay PC's"). A check failing here is a save broken: put the structure back. Only a change
// of PC's format on purpose runs the tool again (docs/saves.md).
#include "GenericGameStorage.h"
#include "SaveStructures.h"
#include "../Audio/AERadioTrackManager.h"
#include "../Audio/RadioStations.h"
#include "../Control/gangwars.h"
#include "../Control/garages.h"
#include "../Control/pathfind.h"
#include "../Vehicles/Automobile.h"
#include "../Control/stuntjump.h"
#include "../Core/Pools.h"
#include "../Clothes/ClothesBuilder.h"  // AreClothesKeysInImage, for the player's clothes' load bounds
#include "../Core/Stats.h"
#include "../Core/zones.h"
#include "../FrontEnd/Radar.h"
#include "../Buildings/IplStore.h"
#include "../Control/entryexits.h"
#include "../Control/pickups.h"
#include "../Control/restart.h"
#include "../Vehicles/cargen.h"
#include "../Objects/Object.h"
#include "../Objects/CutsceneObject.h"
#include "../Peds/population.h"
#include "../Peds/PopCycle.h"  // POPCYCLE_ZONETYPES, for the zones' load bounds
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Renderer/Streaming.h"
#include "../Control/gamelogic.h"
#include "../Control/setpieces.h"
#include "../Control/shopping.h"
#include "../Control/tag.h"
#include "../Peds/Gangs.h"
#include "../Peds/Ped.h"
#include "../Peds/PedType.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Peds/PlayerPed.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Bike.h"
#include "../Vehicles/Bmx.h"
#include "../Vehicles/Boat.h"
#include "../Vehicles/MonsterTruck.h"
#include "../Vehicles/Planes.h"
#include "../Vehicles/QuadBike.h"
#include "../Vehicles/Trailer.h"
#include "../Vehicles/train.h"
#include "../Control/carctrl.h"
#include "../Peds/copped.h"
#include "../Renderer/specialfx.h"
#include "../Control/script.h"
#include "../Buildings/Building.h"
#include "../Core/Dummy.h"
#include "../Core/Clock.h"
#include "../Core/Game.h"
#include "../Core/Camera.h"
#include "../Core/Pad.h"
#include "../Core/TimeCycle.h"
#include "../Core/Timer.h"
#include "../Core/Wanted.h"
#include "../Core/localisation.h"
#include "../Renderer/weather.h"
#include "../Renderer/font.h"
#include "../Vehicles/WaterLevel.h"
#include "../Control/cheat.h"
#include "../FrontEnd/Frontend.h"
#include "../Text/text.h"
#include "../Peds/PlayerPed.h"
#include "../Task/TaskAttack.h"  // MCOMBO_UNARMED_1 and MCOMBO_NUM, for the peds' load bounds
#include <string.h>
#include <stddef.h>
#include <stdio.h>

// offsetof on a class with constructors (most here) is conditionally supported; every compiler the builds use
// supports it for these, which have no virtual functions or virtual bases (the tool checks)
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif
#define SAVE_LAYOUT(x, n) static_assert((x) == (n), "save layout: " #x " is " #n " in PC's saves")
#define SAVE_LAYOUT_LARGEST 0x18c  // the largest structure's size

// never called: the static_asserts are in a member function, which the structures with private members befriend
void CSaveLayoutCheck::CheckSizesAndOffsets()
{
    // CSimpleVariablesSaveStructure: BLOCK_SIMPLE_VARIABLES (GenericSave)
    SAVE_LAYOUT(sizeof(CSimpleVariablesSaveStructure), 0x138);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_VersionNumber), 0x0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_VersionNumber), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_MissionName), 0x4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_MissionName), 0x64);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_MissionPackGame), 0x68);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_MissionPackGame), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_CurrLevel), 0x6c);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_CurrLevel), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_CameraPosition), 0x70);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_CameraPosition), 0xc);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_MillisecondsPerGameMinute), 0x7c);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_MillisecondsPerGameMinute), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_LastClockTick), 0x80);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_LastClockTick), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_GameClockMonths), 0x84);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_GameClockMonths), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_GameClockDays), 0x85);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_GameClockDays), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_GameClockHours), 0x86);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_GameClockHours), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_GameClockMinutes), 0x87);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_GameClockMinutes), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_CurrentDay), 0x88);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_CurrentDay), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_StoredGameClockMonths), 0x89);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_StoredGameClockMonths), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_StoredGameClockDays), 0x8a);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_StoredGameClockDays), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_StoredGameClockHours), 0x8b);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_StoredGameClockHours), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_StoredGameClockMinutes), 0x8c);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_StoredGameClockMinutes), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ClockStored), 0x8d);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ClockStored), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_PadMode), 0x8e);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_PadMode), 0x2);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bHasPlayerCheated), 0x90);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bHasPlayerCheated), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_TimeInMilliseconds), 0x94);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_TimeInMilliseconds), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_TimeScale), 0x98);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_TimeScale), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_TimeStep), 0x9c);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_TimeStep), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_TimeStepNonClipped), 0xa0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_TimeStepNonClipped), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_FrameCounter), 0xa4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_FrameCounter), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_OldWeatherType), 0xa8);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_OldWeatherType), 0x2);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_NewWeatherType), 0xaa);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_NewWeatherType), 0x2);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ForcedWeatherType), 0xac);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ForcedWeatherType), 0x2);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_InterpolationValue), 0xb0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_InterpolationValue), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_WeatherTypeInList), 0xb4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_WeatherTypeInList), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_Rain), 0xb8);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_Rain), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_CarZoom), 0xbc);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_CarZoom), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_PedZoom), 0xc0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_PedZoom), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_CurrArea), 0xc4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_CurrArea), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_InvertLook4Pad), 0xc8);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_InvertLook4Pad), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ExtraColour), 0xcc);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ExtraColour), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ExtraColourOn), 0xd0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ExtraColourOn), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ExtraColourInter), 0xd4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ExtraColourInter), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_ExtraColourWeatherType), 0xd8);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_ExtraColourWeatherType), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_WaterConfiguration), 0xdc);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_WaterConfiguration), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bLARiots), 0xe0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bLARiots), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bLARiots_NoPoliceCars), 0xe1);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bLARiots_NoPoliceCars), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_MaximumWantedLevel), 0xe4);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_MaximumWantedLevel), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_nMaximumWantedLevel), 0xe8);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_nMaximumWantedLevel), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_frenchGame), 0xec);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_frenchGame), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_germanGame), 0xed);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_germanGame), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_nastyGame), 0xee);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_nastyGame), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_SavedRadioPosition), 0xf0);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_SavedRadioPosition), 0x2c);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bCineyCamMessageDisplayed), 0x11c);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bCineyCamMessageDisplayed), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_SaveTime), 0x11e);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_SaveTime), 0x10);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_waypoint_blip), 0x130);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_waypoint_blip), 0x4);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bHasDisplayedPlayerQuitEnterCarHelpText), 0x134);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bHasDisplayedPlayerQuitEnterCarHelpText), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bTaxiNitroCheat), 0x135);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bTaxiNitroCheat), 0x1);
    SAVE_LAYOUT(offsetof(CSimpleVariablesSaveStructure, m_bPimpCheat), 0x136);
    SAVE_LAYOUT(sizeof(((CSimpleVariablesSaveStructure *)0)->m_bPimpCheat), 0x1);

    // _SYSTEMTIME: CSimpleVariablesSaveStructure::m_SaveTime
    SAVE_LAYOUT(sizeof(_SYSTEMTIME), 0x10);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wYear), 0x0);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wYear), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wMonth), 0x2);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wMonth), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wDayOfWeek), 0x4);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wDayOfWeek), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wDay), 0x6);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wDay), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wHour), 0x8);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wHour), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wMinute), 0xa);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wMinute), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wSecond), 0xc);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wSecond), 0x2);
    SAVE_LAYOUT(offsetof(_SYSTEMTIME, wMilliseconds), 0xe);
    SAVE_LAYOUT(sizeof(((_SYSTEMTIME *)0)->wMilliseconds), 0x2);

    // CRunningScriptSerialize: CTheScripts::Save, each running script
    SAVE_LAYOUT(sizeof(CRunningScriptSerialize), 0xe0);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, pNext), 0x0);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->pNext), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, pPrevious), 0x4);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->pPrevious), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, ScriptName), 0x8);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->ScriptName), 0x8);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, BaseAddressOfThisScript), 0x10);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->BaseAddressOfThisScript), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, PCPointer), 0x14);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->PCPointer), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, PCStack), 0x18);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->PCStack), 0x20);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, StackDepth), 0x38);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->StackDepth), 0x2);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, Locals), 0x3c);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->Locals), 0x88);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, bActive), 0xc4);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->bActive), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, CmpFlag), 0xc5);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->CmpFlag), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, IsThisAMissionScript), 0xc6);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->IsThisAMissionScript), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, bIsThisAStreamedScript), 0xc7);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->bIsThisAStreamedScript), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, bIsThisAMiniGameScript), 0xc8);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->bIsThisAMiniGameScript), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, ScriptBrainType), 0xc9);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->ScriptBrainType), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, ActivateTime), 0xcc);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->ActivateTime), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, AndOrState), 0xd0);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->AndOrState), 0x2);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, NotForLatestExpression), 0xd2);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->NotForLatestExpression), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, DeatharrestCheckEnabled), 0xd3);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->DeatharrestCheckEnabled), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, DoneDeatharrest), 0xd4);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->DoneDeatharrest), 0x1);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, EndOfScriptedCutscenePC), 0xd8);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->EndOfScriptedCutscenePC), 0x4);
    SAVE_LAYOUT(offsetof(CRunningScriptSerialize, ThisMustBeTheOnlyMissionRunning), 0xdc);
    SAVE_LAYOUT(sizeof(((CRunningScriptSerialize *)0)->ThisMustBeTheOnlyMissionRunning), 0x1);

    // script_brain_struct: CTheScripts::Save
    SAVE_LAYOUT(sizeof(script_brain_struct), 0x14);
    SAVE_LAYOUT(offsetof(script_brain_struct, StreamedScriptIndex), 0x0);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->StreamedScriptIndex), 0x2);
    SAVE_LAYOUT(offsetof(script_brain_struct, TypeOfBrain), 0x2);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->TypeOfBrain), 0x1);
    SAVE_LAYOUT(offsetof(script_brain_struct, ObjectGroupingID), 0x3);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->ObjectGroupingID), 0x1);
    SAVE_LAYOUT(offsetof(script_brain_struct, bBrainActive), 0x4);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->bBrainActive), 0x1);
    SAVE_LAYOUT(offsetof(script_brain_struct, ObjectBrainActivationRange), 0x8);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->ObjectBrainActivationRange), 0x4);
    SAVE_LAYOUT(offsetof(script_brain_struct, RandomPedData), 0xc);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->RandomPedData), 0x8);
    SAVE_LAYOUT(offsetof(script_brain_struct, RandomPedData.PedModelOrPedGeneratorIndex), 0xc);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->RandomPedData.PedModelOrPedGeneratorIndex), 0x2);
    SAVE_LAYOUT(offsetof(script_brain_struct, RandomPedData.PercentageChance), 0xe);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->RandomPedData.PercentageChance), 0x2);
    SAVE_LAYOUT(offsetof(script_brain_struct, RandomPedData.Pad), 0x10);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->RandomPedData.Pad), 0x4);
    SAVE_LAYOUT(offsetof(script_brain_struct, ScriptName), 0xc);
    SAVE_LAYOUT(sizeof(((script_brain_struct *)0)->ScriptName), 0x8);

    // connect_lods_objects: CTheScripts::Save
    SAVE_LAYOUT(sizeof(connect_lods_objects), 0x8);
    SAVE_LAYOUT(offsetof(connect_lods_objects, Object1ID), 0x0);
    SAVE_LAYOUT(sizeof(((connect_lods_objects *)0)->Object1ID), 0x4);
    SAVE_LAYOUT(offsetof(connect_lods_objects, Object2ID), 0x4);
    SAVE_LAYOUT(sizeof(((connect_lods_objects *)0)->Object2ID), 0x4);

    // anim_group_attached_to_char: CTheScripts::Save
    SAVE_LAYOUT(sizeof(anim_group_attached_to_char), 0x14);
    SAVE_LAYOUT(offsetof(anim_group_attached_to_char, CharModelIndex), 0x0);
    SAVE_LAYOUT(sizeof(((anim_group_attached_to_char *)0)->CharModelIndex), 0x4);
    SAVE_LAYOUT(offsetof(anim_group_attached_to_char, AnimGroupName), 0x4);
    SAVE_LAYOUT(sizeof(((anim_group_attached_to_char *)0)->AnimGroupName), 0x10);

    // CPedSaveStructure: CPed::Save (BLOCK_POOLS)
    SAVE_LAYOUT(sizeof(CPedSaveStructure), 0x18c);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_Position), 0x0);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_Position), 0xc);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nHealth), 0xc);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nHealth), 0x4);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nArmour), 0x10);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nArmour), 0x4);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_WeaponSlots), 0x14);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_WeaponSlots), 0x16c);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_CharCreatedBy), 0x180);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_CharCreatedBy), 0x1);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nCurrentWeapon), 0x181);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nCurrentWeapon), 0x1);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nAreaCode), 0x182);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nAreaCode), 0x1);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_lastEntryExit), 0x184);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_lastEntryExit), 0x4);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nExtraMeleeCombo), 0x188);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nExtraMeleeCombo), 0x1);
    SAVE_LAYOUT(offsetof(CPedSaveStructure, m_nExtraMeleeComboFlags), 0x189);
    SAVE_LAYOUT(sizeof(((CPedSaveStructure *)0)->m_nExtraMeleeComboFlags), 0x1);

    // CPlayerPedDataSaveStructure: CPlayerPed::Save (BLOCK_POOLS)
    SAVE_LAYOUT(sizeof(CPlayerPedDataSaveStructure), 0x84);
    SAVE_LAYOUT(offsetof(CPlayerPedDataSaveStructure, m_nWantedLevel), 0x0);
    SAVE_LAYOUT(sizeof(((CPlayerPedDataSaveStructure *)0)->m_nWantedLevel), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerPedDataSaveStructure, m_WantedLevel), 0x4);
    SAVE_LAYOUT(sizeof(((CPlayerPedDataSaveStructure *)0)->m_WantedLevel), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerPedDataSaveStructure, m_Clothes), 0x8);
    SAVE_LAYOUT(sizeof(((CPlayerPedDataSaveStructure *)0)->m_Clothes), 0x78);
    SAVE_LAYOUT(offsetof(CPlayerPedDataSaveStructure, m_nChosenWeapon), 0x80);
    SAVE_LAYOUT(sizeof(((CPlayerPedDataSaveStructure *)0)->m_nChosenWeapon), 0x1);

    // CVehicleSaveStructure: CVehicle::Save (BLOCK_POOLS)
    SAVE_LAYOUT(sizeof(CVehicleSaveStructure), 0x68);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_Matrix), 0x0);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_Matrix), 0x48);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_VehicleCreatedBy), 0x48);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_VehicleCreatedBy), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_Colour1), 0x49);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_Colour1), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_Colour2), 0x4a);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_Colour2), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_Colour3), 0x4b);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_Colour3), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_Colour4), 0x4c);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_Colour4), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_CarAlarmState), 0x4e);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_CarAlarmState), 0x2);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_nMaxPassengers), 0x50);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_nMaxPassengers), 0x1);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_fSteerAngle), 0x54);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_fSteerAngle), 0x4);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_fGasPedal), 0x58);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_fGasPedal), 0x4);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_fBrakePedal), 0x5c);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_fBrakePedal), 0x4);
    SAVE_LAYOUT(offsetof(CVehicleSaveStructure, m_nVehicleFlags), 0x60);
    SAVE_LAYOUT(sizeof(((CVehicleSaveStructure *)0)->m_nVehicleFlags), 0x8);

    // CDamageManager: CAutomobile::Save (BLOCK_POOLS)
    SAVE_LAYOUT(sizeof(CDamageManager), 0x18);
    SAVE_LAYOUT(offsetof(CDamageManager, fWheelDamageEffect), 0x0);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->fWheelDamageEffect), 0x4);
    SAVE_LAYOUT(offsetof(CDamageManager, m_Engine), 0x4);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->m_Engine), 0x1);
    SAVE_LAYOUT(offsetof(CDamageManager, m_Wheel), 0x5);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->m_Wheel), 0x4);
    SAVE_LAYOUT(offsetof(CDamageManager, m_Door), 0x9);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->m_Door), 0x6);
    SAVE_LAYOUT(offsetof(CDamageManager, m_Lights), 0x10);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->m_Lights), 0x4);
    SAVE_LAYOUT(offsetof(CDamageManager, m_Panels), 0x14);
    SAVE_LAYOUT(sizeof(((CDamageManager *)0)->m_Panels), 0x4);

    // CObjectSaveStructure: CObject::Save (BLOCK_POOLS)
    SAVE_LAYOUT(sizeof(CObjectSaveStructure), 0x30);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_CompressedMatrix), 0x0);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_CompressedMatrix), 0x14);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, _pad14), 0x14);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->_pad14), 0x4);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_ObjMessage), 0x18);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_ObjMessage), 0x1);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_ObjMessageAmount), 0x1a);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_ObjMessageAmount), 0x2);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_nEndOfLifeTime), 0x1c);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_nEndOfLifeTime), 0x4);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_nEntityFlags), 0x20);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_nEntityFlags), 0x4);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_pad), 0x24);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_pad), 0x1);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_nObjectFlags), 0x28);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_nObjectFlags), 0x4);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_ObjectCreatedBy), 0x2c);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_ObjectCreatedBy), 0x1);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_CollisionDamageEffect), 0x2d);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_CollisionDamageEffect), 0x1);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_StoredCollisionDamageEffect), 0x2e);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_StoredCollisionDamageEffect), 0x1);
    SAVE_LAYOUT(offsetof(CObjectSaveStructure, m_FlagsNeededByScripts), 0x2f);
    SAVE_LAYOUT(sizeof(((CObjectSaveStructure *)0)->m_FlagsNeededByScripts), 0x1);

    // CStoredCar: CGarages::Save
    SAVE_LAYOUT(sizeof(CStoredCar), 0x40);
    SAVE_LAYOUT(offsetof(CStoredCar, CoorX), 0x0);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->CoorX), 0x4);
    SAVE_LAYOUT(offsetof(CStoredCar, CoorY), 0x4);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->CoorY), 0x4);
    SAVE_LAYOUT(offsetof(CStoredCar, CoorZ), 0x8);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->CoorZ), 0x4);
    SAVE_LAYOUT(offsetof(CStoredCar, FlagsLocal), 0xc);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->FlagsLocal), 0x4);
    SAVE_LAYOUT(offsetof(CStoredCar, Bits), 0x10);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Bits), 0x2);
    SAVE_LAYOUT(offsetof(CStoredCar, ModelIndex), 0x12);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->ModelIndex), 0x2);
    SAVE_LAYOUT(offsetof(CStoredCar, CarMods), 0x14);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->CarMods), 0x1e);
    SAVE_LAYOUT(offsetof(CStoredCar, Colour1), 0x32);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Colour1), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, Colour2), 0x33);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Colour2), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, Colour3), 0x34);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Colour3), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, Colour4), 0x35);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Colour4), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, RadioStation), 0x36);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->RadioStation), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, Comp1), 0x37);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Comp1), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, Comp2), 0x38);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->Comp2), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, BombOnBoard), 0x39);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->BombOnBoard), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, PaintJob), 0x3a);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->PaintJob), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, m_nNitroBoosts), 0x3b);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->m_nNitroBoosts), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, iFrontX), 0x3c);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->iFrontX), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, iFrontY), 0x3d);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->iFrontY), 0x1);
    SAVE_LAYOUT(offsetof(CStoredCar, iFrontZ), 0x3e);
    SAVE_LAYOUT(sizeof(((CStoredCar *)0)->iFrontZ), 0x1);

    // CSaveGarage: CGarages::Save
    SAVE_LAYOUT(sizeof(CSaveGarage), 0x50);
    SAVE_LAYOUT(offsetof(CSaveGarage, Type), 0x0);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Type), 0x1);
    SAVE_LAYOUT(offsetof(CSaveGarage, State), 0x1);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->State), 0x1);
    SAVE_LAYOUT(offsetof(CSaveGarage, Flags), 0x2);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Flags), 0x1);
    SAVE_LAYOUT(offsetof(CSaveGarage, BaseX), 0x4);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->BaseX), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, BaseY), 0x8);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->BaseY), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, BaseZ), 0xc);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->BaseZ), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta1X), 0x10);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta1X), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta1Y), 0x14);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta1Y), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta2X), 0x18);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta2X), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta2Y), 0x1c);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta2Y), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, CeilingZ), 0x20);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->CeilingZ), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta1Length), 0x24);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta1Length), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Delta2Length), 0x28);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Delta2Length), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, MinX), 0x2c);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->MinX), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, MaxX), 0x30);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->MaxX), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, MinY), 0x34);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->MinY), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, MaxY), 0x38);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->MaxY), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Openness), 0x3c);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Openness), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, TimeOfNextEvent), 0x40);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->TimeOfNextEvent), 0x4);
    SAVE_LAYOUT(offsetof(CSaveGarage, Name), 0x44);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->Name), 0x8);
    SAVE_LAYOUT(offsetof(CSaveGarage, OriginalType), 0x4c);
    SAVE_LAYOUT(sizeof(((CSaveGarage *)0)->OriginalType), 0x1);

    // CNodesSwitchedOnOrOff: CPathFind::Save
    SAVE_LAYOUT(sizeof(CNodesSwitchedOnOrOff), 0x1c);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MinX), 0x0);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MinX), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MaxX), 0x4);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MaxX), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MinY), 0x8);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MinY), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MaxY), 0xc);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MaxY), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MinZ), 0x10);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MinZ), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, MaxZ), 0x14);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->MaxZ), 0x4);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, bOff), 0x18);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->bOff), 0x1);
    SAVE_LAYOUT(offsetof(CNodesSwitchedOnOrOff, bCars), 0x19);
    SAVE_LAYOUT(sizeof(((CNodesSwitchedOnOrOff *)0)->bCars), 0x1);

    // CPickupSerialize: CPickups::Save
    SAVE_LAYOUT(sizeof(CPickupSerialize), 0x20);
    SAVE_LAYOUT(offsetof(CPickupSerialize, CurrentValue), 0x0);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->CurrentValue), 0x4);
    SAVE_LAYOUT(offsetof(CPickupSerialize, pObject), 0x4);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->pObject), 0x4);
    SAVE_LAYOUT(offsetof(CPickupSerialize, MonetaryValue), 0x8);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->MonetaryValue), 0x4);
    SAVE_LAYOUT(offsetof(CPickupSerialize, RegenerationTime), 0xc);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->RegenerationTime), 0x4);
    SAVE_LAYOUT(offsetof(CPickupSerialize, CoorsX), 0x10);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->CoorsX), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, CoorsY), 0x12);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->CoorsY), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, CoorsZ), 0x14);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->CoorsZ), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, MoneyPerDay), 0x16);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->MoneyPerDay), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, MI), 0x18);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->MI), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, ReferenceIndex), 0x1a);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->ReferenceIndex), 0x2);
    SAVE_LAYOUT(offsetof(CPickupSerialize, Type), 0x1c);
    SAVE_LAYOUT(sizeof(((CPickupSerialize *)0)->Type), 0x1);

    // sRadarTraceSerialize: CRadar::Save
    SAVE_LAYOUT(sizeof(sRadarTraceSerialize), 0x28);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, nColour), 0x0);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->nColour), 0x4);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, PoolIndex), 0x4);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->PoolIndex), 0x4);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, position), 0x8);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->position), 0xc);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, ReferenceIndex), 0x14);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->ReferenceIndex), 0x2);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, fBlipMarkerScale), 0x18);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->fBlipMarkerScale), 0x4);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, nBlipScale), 0x1c);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->nBlipScale), 0x2);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, pEntryExit), 0x20);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->pEntryExit), 0x4);
    SAVE_LAYOUT(offsetof(sRadarTraceSerialize, nBlipSprite), 0x24);
    SAVE_LAYOUT(sizeof(((sRadarTraceSerialize *)0)->nBlipSprite), 0x1);

    // CZone: CTheZones::Save
    SAVE_LAYOUT(sizeof(CZone), 0x20);
    SAVE_LAYOUT(offsetof(CZone, InfoLabel), 0x0);
    SAVE_LAYOUT(sizeof(((CZone *)0)->InfoLabel), 0x8);
    SAVE_LAYOUT(offsetof(CZone, TextLabel), 0x8);
    SAVE_LAYOUT(sizeof(((CZone *)0)->TextLabel), 0x8);
    SAVE_LAYOUT(offsetof(CZone, x1), 0x10);
    SAVE_LAYOUT(sizeof(((CZone *)0)->x1), 0x2);
    SAVE_LAYOUT(offsetof(CZone, y1), 0x12);
    SAVE_LAYOUT(sizeof(((CZone *)0)->y1), 0x2);
    SAVE_LAYOUT(offsetof(CZone, z1), 0x14);
    SAVE_LAYOUT(sizeof(((CZone *)0)->z1), 0x2);
    SAVE_LAYOUT(offsetof(CZone, x2), 0x16);
    SAVE_LAYOUT(sizeof(((CZone *)0)->x2), 0x2);
    SAVE_LAYOUT(offsetof(CZone, y2), 0x18);
    SAVE_LAYOUT(sizeof(((CZone *)0)->y2), 0x2);
    SAVE_LAYOUT(offsetof(CZone, z2), 0x1a);
    SAVE_LAYOUT(sizeof(((CZone *)0)->z2), 0x2);
    SAVE_LAYOUT(offsetof(CZone, ZoneInfoIndex), 0x1c);
    SAVE_LAYOUT(sizeof(((CZone *)0)->ZoneInfoIndex), 0x2);
    SAVE_LAYOUT(offsetof(CZone, ZoneType), 0x1e);
    SAVE_LAYOUT(sizeof(((CZone *)0)->ZoneType), 0x1);
    SAVE_LAYOUT(offsetof(CZone, Level), 0x1f);
    SAVE_LAYOUT(sizeof(((CZone *)0)->Level), 0x1);

    // CZoneInfo: CTheZones::Save
    SAVE_LAYOUT(sizeof(CZoneInfo), 0x11);
    SAVE_LAYOUT(offsetof(CZoneInfo, aGangStrengths), 0x0);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->aGangStrengths), 0xa);
    SAVE_LAYOUT(offsetof(CZoneInfo, DealerStrength), 0xa);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->DealerStrength), 0x1);
    SAVE_LAYOUT(offsetof(CZoneInfo, RadarRed), 0xb);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->RadarRed), 0x1);
    SAVE_LAYOUT(offsetof(CZoneInfo, RadarGreen), 0xc);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->RadarGreen), 0x1);
    SAVE_LAYOUT(offsetof(CZoneInfo, RadarBlue), 0xd);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->RadarBlue), 0x1);
    SAVE_LAYOUT(offsetof(CZoneInfo, RadarAlpha), 0xe);
    SAVE_LAYOUT(sizeof(((CZoneInfo *)0)->RadarAlpha), 0x1);

    // CGangInfo: CGangs::Save
    SAVE_LAYOUT(sizeof(CGangInfo), 0x10);
    SAVE_LAYOUT(offsetof(CGangInfo, PedModelOverride), 0x0);
    SAVE_LAYOUT(sizeof(((CGangInfo *)0)->PedModelOverride), 0x1);
    SAVE_LAYOUT(offsetof(CGangInfo, FirstWeapon), 0x4);
    SAVE_LAYOUT(sizeof(((CGangInfo *)0)->FirstWeapon), 0x4);
    SAVE_LAYOUT(offsetof(CGangInfo, SecondWeapon), 0x8);
    SAVE_LAYOUT(sizeof(((CGangInfo *)0)->SecondWeapon), 0x4);
    SAVE_LAYOUT(offsetof(CGangInfo, ThirdWeapon), 0xc);
    SAVE_LAYOUT(sizeof(((CGangInfo *)0)->ThirdWeapon), 0x4);

    // CCarGenerator: CTheCarGenerators::Save
    SAVE_LAYOUT(sizeof(CCarGenerator), 0x20);
    SAVE_LAYOUT(offsetof(CCarGenerator, VisibleModel), 0x0);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->VisibleModel), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, car_remap1), 0x2);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->car_remap1), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, car_remap2), 0x3);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->car_remap2), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, nX), 0x4);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->nX), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, nY), 0x6);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->nY), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, nZ), 0x8);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->nZ), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, rot), 0xa);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->rot), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, ChanceOfCarAlarm), 0xb);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->ChanceOfCarAlarm), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, ChanceOfCarLocked), 0xc);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->ChanceOfCarLocked), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, MinDelay), 0xe);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->MinDelay), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, MaxDelay), 0x10);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->MaxDelay), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, NextGen), 0x14);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->NextGen), 0x4);
    SAVE_LAYOUT(offsetof(CCarGenerator, LatestCarID), 0x18);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->LatestCarID), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, GenerateCount), 0x1a);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->GenerateCount), 0x2);
    SAVE_LAYOUT(offsetof(CCarGenerator, m_level), 0x1c);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->m_level), 0x1);
    SAVE_LAYOUT(offsetof(CCarGenerator, m_used), 0x1d);
    SAVE_LAYOUT(sizeof(((CCarGenerator *)0)->m_used), 0x1);

    // TSpecialPlate: CTheCarGenerators::Save
    SAVE_LAYOUT(sizeof(TSpecialPlate), 0x10);
    SAVE_LAYOUT(offsetof(TSpecialPlate, nCarIndex), 0x0);
    SAVE_LAYOUT(sizeof(((TSpecialPlate *)0)->nCarIndex), 0x4);
    SAVE_LAYOUT(offsetof(TSpecialPlate, szNumPlate), 0x4);
    SAVE_LAYOUT(sizeof(((TSpecialPlate *)0)->szNumPlate), 0x9);

    // CPlayerInfoSaveStructure: CPlayerInfo::Save
    SAVE_LAYOUT(sizeof(CPlayerInfoSaveStructure), 0x28);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_Score), 0x0);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_Score), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_CarDensityForCurrentZone), 0x4);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_CarDensityForCurrentZone), 0x2);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_PlayerState), 0x6);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_PlayerState), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_RoadDensityAroundPlayer), 0x8);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_RoadDensityAroundPlayer), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_DisplayScore), 0xc);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_DisplayScore), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_TimeLastEaten), 0x10);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_TimeLastEaten), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_CollectablesPickedUp), 0x14);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_CollectablesPickedUp), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_TotalNumCollectables), 0x18);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_TotalNumCollectables), 0x4);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_DoesNotGetTired), 0x1c);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_DoesNotGetTired), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_FastReload), 0x1d);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_FastReload), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_FireProof), 0x1e);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_FireProof), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_MaxHealth), 0x1f);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_MaxHealth), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_MaxArmour), 0x20);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_MaxArmour), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_bGetOutOfJailFree), 0x21);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_bGetOutOfJailFree), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_bFreeHealthCare), 0x22);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_bFreeHealthCare), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_bCanDoDriveBy), 0x23);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_bCanDoDriveBy), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_nBustedAudioStatus), 0x24);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_nBustedAudioStatus), 0x1);
    SAVE_LAYOUT(offsetof(CPlayerInfoSaveStructure, m_nLastBustMessageNumber), 0x26);
    SAVE_LAYOUT(sizeof(((CPlayerInfoSaveStructure *)0)->m_nLastBustMessageNumber), 0x2);

    // CSetPiece: CSetPieces::Save
    SAVE_LAYOUT(sizeof(CSetPiece), 0x20);
    SAVE_LAYOUT(offsetof(CSetPiece, LastActivationTime), 0x0);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->LastActivationTime), 0x4);
    SAVE_LAYOUT(offsetof(CSetPiece, iActivationAreaMinX), 0x4);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iActivationAreaMinX), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iActivationAreaMinY), 0x6);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iActivationAreaMinY), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iActivationAreaMaxX), 0x8);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iActivationAreaMaxX), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iActivationAreaMaxY), 0xa);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iActivationAreaMaxY), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iGenerationCoors1X), 0xc);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iGenerationCoors1X), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iGenerationCoors1Y), 0xe);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iGenerationCoors1Y), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iGenerationCoors2X), 0x10);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iGenerationCoors2X), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iGenerationCoors2Y), 0x12);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iGenerationCoors2Y), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iHelperPoint1X), 0x14);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iHelperPoint1X), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iHelperPoint1Y), 0x16);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iHelperPoint1Y), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iHelperPoint2X), 0x18);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iHelperPoint2X), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, iHelperPoint2Y), 0x1a);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->iHelperPoint2Y), 0x2);
    SAVE_LAYOUT(offsetof(CSetPiece, Type), 0x1c);
    SAVE_LAYOUT(sizeof(((CSetPiece *)0)->Type), 0x1);

    // CGangWarsSaveStructure: CGangWars::Save
    SAVE_LAYOUT(sizeof(CGangWarsSaveStructure), 0x58);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_bGangWarsActive), 0x0);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_bGangWarsActive), 0x1);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_State), 0x4);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_State), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_TimeStarted), 0x8);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_TimeStarted), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_ZoneInfoToFightOver), 0xc);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_ZoneInfoToFightOver), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_ZoneToFightOver), 0x10);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_ZoneToFightOver), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_CoorsOfPlayerAtStartOfWar), 0x14);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_CoorsOfPlayerAtStartOfWar), 0xc);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_Gang1), 0x20);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_Gang1), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_Gang2), 0x24);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_Gang2), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_WarFerocity), 0x28);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_WarFerocity), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_LastTimeInArea), 0x2c);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_LastTimeInArea), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_State2), 0x30);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_State2), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_TimeTillNextAttack), 0x34);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_TimeTillNextAttack), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_PointOfAttack), 0x38);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_PointOfAttack), 0xc);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_FightTimer), 0x44);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_FightTimer), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_RadarBlip), 0x48);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_RadarBlip), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_bPlayerIsCloseby), 0x4c);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_bPlayerIsCloseby), 0x1);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_TerritoryUnderControlPercentage), 0x50);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_TerritoryUnderControlPercentage), 0x4);
    SAVE_LAYOUT(offsetof(CGangWarsSaveStructure, m_Difficulty), 0x54);
    SAVE_LAYOUT(sizeof(((CGangWarsSaveStructure *)0)->m_Difficulty), 0x4);

    // CStuntJump: CStuntJumpManager::Save
    SAVE_LAYOUT(sizeof(CStuntJump), 0x44);
    SAVE_LAYOUT(offsetof(CStuntJump, m_bbStart), 0x0);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_bbStart), 0x18);
    SAVE_LAYOUT(offsetof(CStuntJump, m_bbEnd), 0x18);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_bbEnd), 0x18);
    SAVE_LAYOUT(offsetof(CStuntJump, m_vecCamera), 0x30);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_vecCamera), 0xc);
    SAVE_LAYOUT(offsetof(CStuntJump, m_iScore), 0x3c);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_iScore), 0x4);
    SAVE_LAYOUT(offsetof(CStuntJump, m_bPassed), 0x40);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_bPassed), 0x1);
    SAVE_LAYOUT(offsetof(CStuntJump, m_bFound), 0x41);
    SAVE_LAYOUT(sizeof(((CStuntJump *)0)->m_bFound), 0x1);

    // C3dMarkers::user3dMarkers: C3dMarkers::SaveUser3dMarkers
    SAVE_LAYOUT(sizeof(C3dMarkers::user3dMarkers), 0x1c);
    SAVE_LAYOUT(offsetof(C3dMarkers::user3dMarkers, bActive), 0x0);
    SAVE_LAYOUT(sizeof(((C3dMarkers::user3dMarkers *)0)->bActive), 0x1);
    SAVE_LAYOUT(offsetof(C3dMarkers::user3dMarkers, pos), 0x4);
    SAVE_LAYOUT(sizeof(((C3dMarkers::user3dMarkers *)0)->pos), 0xc);
    SAVE_LAYOUT(offsetof(C3dMarkers::user3dMarkers, r), 0x10);
    SAVE_LAYOUT(sizeof(((C3dMarkers::user3dMarkers *)0)->r), 0x4);
    SAVE_LAYOUT(offsetof(C3dMarkers::user3dMarkers, g), 0x14);
    SAVE_LAYOUT(sizeof(((C3dMarkers::user3dMarkers *)0)->g), 0x4);
    SAVE_LAYOUT(offsetof(C3dMarkers::user3dMarkers, b), 0x18);
    SAVE_LAYOUT(sizeof(((C3dMarkers::user3dMarkers *)0)->b), 0x4);

    // CVector: held by a saved structure
    SAVE_LAYOUT(sizeof(CVector), 0xc);

    // CWeaponSaveStructure: held by a saved structure
    SAVE_LAYOUT(sizeof(CWeaponSaveStructure), 0x1c);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_eWeaponType), 0x0);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_eWeaponType), 0x4);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_eState), 0x4);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_eState), 0x4);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_nAmmoInClip), 0x8);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_nAmmoInClip), 0x4);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_nAmmoTotal), 0xc);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_nAmmoTotal), 0x4);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_nTimer), 0x10);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_nTimer), 0x4);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_bFirstPersonWeaponModeSelected), 0x14);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_bFirstPersonWeaponModeSelected), 0x1);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_bDontPlaceInHand), 0x15);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_bDontPlaceInHand), 0x1);
    SAVE_LAYOUT(offsetof(CWeaponSaveStructure, m_pWeaponFxSys), 0x18);
    SAVE_LAYOUT(sizeof(((CWeaponSaveStructure *)0)->m_pWeaponFxSys), 0x4);

    // CPedClothesDesc: held by a saved structure
    SAVE_LAYOUT(sizeof(CPedClothesDesc), 0x78);
    SAVE_LAYOUT(offsetof(CPedClothesDesc, modelsKeyArray), 0x0);
    SAVE_LAYOUT(sizeof(((CPedClothesDesc *)0)->modelsKeyArray), 0x28);
    SAVE_LAYOUT(offsetof(CPedClothesDesc, texturesKeyArray), 0x28);
    SAVE_LAYOUT(sizeof(((CPedClothesDesc *)0)->texturesKeyArray), 0x48);
    SAVE_LAYOUT(offsetof(CPedClothesDesc, m_fatStat), 0x70);
    SAVE_LAYOUT(sizeof(((CPedClothesDesc *)0)->m_fatStat), 0x4);
    SAVE_LAYOUT(offsetof(CPedClothesDesc, m_strengthStat), 0x74);
    SAVE_LAYOUT(sizeof(((CPedClothesDesc *)0)->m_strengthStat), 0x4);

    // CMatrixSerialize: held by a saved structure
    SAVE_LAYOUT(sizeof(CMatrixSerialize), 0x48);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, xx), 0x0);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->xx), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, yx), 0x4);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->yx), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, zx), 0x8);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->zx), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, pad1), 0xc);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->pad1), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, xy), 0x10);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->xy), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, yy), 0x14);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->yy), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, zy), 0x18);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->zy), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, pad2), 0x1c);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->pad2), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, xz), 0x20);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->xz), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, yz), 0x24);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->yz), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, zz), 0x28);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->zz), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, pad3), 0x2c);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->pad3), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, tx), 0x30);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->tx), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, ty), 0x34);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->ty), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, tz), 0x38);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->tz), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, pad4), 0x3c);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->pad4), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, m_pRwMat), 0x40);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->m_pRwMat), 0x4);
    SAVE_LAYOUT(offsetof(CMatrixSerialize, m_owner), 0x44);
    SAVE_LAYOUT(sizeof(((CMatrixSerialize *)0)->m_owner), 0x4);

    // CVehicle::CVehicleFlags: held by a saved structure
    SAVE_LAYOUT(sizeof(CVehicle::CVehicleFlags), 0x8);

    // CCompressedMatrixNotAligned: held by a saved structure
    SAVE_LAYOUT(sizeof(CCompressedMatrixNotAligned), 0x14);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, CoorX), 0x0);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->CoorX), 0x4);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, CoorY), 0x4);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->CoorY), 0x4);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, CoorZ), 0x8);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->CoorZ), 0x4);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_xx), 0xc);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_xx), 0x1);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_yx), 0xd);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_yx), 0x1);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_zx), 0xe);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_zx), 0x1);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_xy), 0xf);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_xy), 0x1);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_yy), 0x10);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_yy), 0x1);
    SAVE_LAYOUT(offsetof(CCompressedMatrixNotAligned, Matrix_zy), 0x11);
    SAVE_LAYOUT(sizeof(((CCompressedMatrixNotAligned *)0)->Matrix_zy), 0x1);

    // CEntity::CFlags: held by a saved structure
    SAVE_LAYOUT(sizeof(CEntity::CFlags), 0x4);

    // CObject::CObjectFlags: held by a saved structure
    SAVE_LAYOUT(sizeof(CObject::CObjectFlags), 0x4);

    // CGarageFlags: held by a saved structure
    SAVE_LAYOUT(sizeof(CGarageFlags), 0x1);

    // CBoundBox: held by a saved structure
    SAVE_LAYOUT(sizeof(CBoundBox), 0x18);
    SAVE_LAYOUT(offsetof(CBoundBox, m_vecMin), 0x0);
    SAVE_LAYOUT(sizeof(((CBoundBox *)0)->m_vecMin), 0xc);
    SAVE_LAYOUT(offsetof(CBoundBox, m_vecMax), 0xc);
    SAVE_LAYOUT(sizeof(((CBoundBox *)0)->m_vecMax), 0xc);

    // RwV3d: held by a saved structure
    SAVE_LAYOUT(sizeof(RwV3d), 0xc);
    SAVE_LAYOUT(offsetof(RwV3d, x), 0x0);
    SAVE_LAYOUT(sizeof(((RwV3d *)0)->x), 0x4);
    SAVE_LAYOUT(offsetof(RwV3d, y), 0x4);
    SAVE_LAYOUT(sizeof(((RwV3d *)0)->y), 0x4);
    SAVE_LAYOUT(offsetof(RwV3d, z), 0x8);
    SAVE_LAYOUT(sizeof(((RwV3d *)0)->z), 0x4);
}

// the bit-fields: the byte (from the structure's start) and the bits of it each takes, lowest first, as PC's
// layout has them
namespace
{
struct SaveBitField
{
    const char *Name;
    int Size;  // the structure's
    int Byte, FirstBit, LastBit;
};

const SaveBitField SaveBitFields[] = {
    {"CPickupSerialize::State", sizeof(CPickupSerialize), 29, 0, 0},
    {"CPickupSerialize::bNoAmmo", sizeof(CPickupSerialize), 29, 1, 1},
    {"CPickupSerialize::bHelpMessageDisplayed", sizeof(CPickupSerialize), 29, 2, 2},
    {"CPickupSerialize::bIsPickupNearby", sizeof(CPickupSerialize), 29, 3, 3},
    {"CPickupSerialize::TextIndex", sizeof(CPickupSerialize), 29, 4, 6},
    {"sRadarTraceSerialize::bBright", sizeof(sRadarTraceSerialize), 37, 0, 0},
    {"sRadarTraceSerialize::bTrackingBlip", sizeof(sRadarTraceSerialize), 37, 1, 1},
    {"sRadarTraceSerialize::bShortRange", sizeof(sRadarTraceSerialize), 37, 2, 2},
    {"sRadarTraceSerialize::bFriendly", sizeof(sRadarTraceSerialize), 37, 3, 3},
    {"sRadarTraceSerialize::bBlipRemain", sizeof(sRadarTraceSerialize), 37, 4, 4},
    {"sRadarTraceSerialize::bBlipFade", sizeof(sRadarTraceSerialize), 37, 5, 5},
    {"sRadarTraceSerialize::nCoordBlipAppearance", sizeof(sRadarTraceSerialize), 37, 6, 7},
    {"sRadarTraceSerialize::nBlipDisplayFlag", sizeof(sRadarTraceSerialize), 38, 0, 1},
    {"sRadarTraceSerialize::BlipType", sizeof(sRadarTraceSerialize), 38, 2, 5},
    {"CZoneInfo::ZonePopulationType", sizeof(CZoneInfo), 15, 0, 4},
    {"CZoneInfo::RadarMode", sizeof(CZoneInfo), 15, 5, 6},
    {"CZoneInfo::bNoCops", sizeof(CZoneInfo), 15, 7, 7},
    {"CZoneInfo::ZonePopulationRace", sizeof(CZoneInfo), 16, 0, 3},
    {"CCarGenerator::bWaitUntilFarFromPlayer", sizeof(CCarGenerator), 13, 0, 0},
    {"CCarGenerator::bHighPriority", sizeof(CCarGenerator), 13, 1, 1},
    {"CCarGenerator::bActive", sizeof(CCarGenerator), 13, 2, 2},
    {"CCarGenerator::bPlayerHasAlreadyOwnedCar", sizeof(CCarGenerator), 13, 3, 3},
    {"CCarGenerator::bIgnorePopulationLimit", sizeof(CCarGenerator), 13, 4, 4},
    {"CVehicle::CVehicleFlags::bIsLawEnforcer", sizeof(CVehicle::CVehicleFlags), 0, 0, 0},
    {"CVehicle::CVehicleFlags::bIsAmbulanceOnDuty", sizeof(CVehicle::CVehicleFlags), 0, 1, 1},
    {"CVehicle::CVehicleFlags::bIsFireTruckOnDuty", sizeof(CVehicle::CVehicleFlags), 0, 2, 2},
    {"CVehicle::CVehicleFlags::bIsLocked", sizeof(CVehicle::CVehicleFlags), 0, 3, 3},
    {"CVehicle::CVehicleFlags::bEngineOn", sizeof(CVehicle::CVehicleFlags), 0, 4, 4},
    {"CVehicle::CVehicleFlags::bIsHandbrakeOn", sizeof(CVehicle::CVehicleFlags), 0, 5, 5},
    {"CVehicle::CVehicleFlags::bLightsOn", sizeof(CVehicle::CVehicleFlags), 0, 6, 6},
    {"CVehicle::CVehicleFlags::bFreebies", sizeof(CVehicle::CVehicleFlags), 0, 7, 7},
    {"CVehicle::CVehicleFlags::bIsVan", sizeof(CVehicle::CVehicleFlags), 1, 0, 0},
    {"CVehicle::CVehicleFlags::bIsBus", sizeof(CVehicle::CVehicleFlags), 1, 1, 1},
    {"CVehicle::CVehicleFlags::bIsBig", sizeof(CVehicle::CVehicleFlags), 1, 2, 2},
    {"CVehicle::CVehicleFlags::bLowVehicle", sizeof(CVehicle::CVehicleFlags), 1, 3, 3},
    {"CVehicle::CVehicleFlags::bComedyControls", sizeof(CVehicle::CVehicleFlags), 1, 4, 4},
    {"CVehicle::CVehicleFlags::bWarnedPeds", sizeof(CVehicle::CVehicleFlags), 1, 5, 5},
    {"CVehicle::CVehicleFlags::bCraneMessageDone", sizeof(CVehicle::CVehicleFlags), 1, 6, 6},
    {"CVehicle::CVehicleFlags::bTakeLessDamage", sizeof(CVehicle::CVehicleFlags), 1, 7, 7},
    {"CVehicle::CVehicleFlags::bIsDamaged", sizeof(CVehicle::CVehicleFlags), 2, 0, 0},
    {"CVehicle::CVehicleFlags::bHasBeenOwnedByPlayer", sizeof(CVehicle::CVehicleFlags), 2, 1, 1},
    {"CVehicle::CVehicleFlags::bFadeOut", sizeof(CVehicle::CVehicleFlags), 2, 2, 2},
    {"CVehicle::CVehicleFlags::bIsBeingCarJacked", sizeof(CVehicle::CVehicleFlags), 2, 3, 3},
    {"CVehicle::CVehicleFlags::bCreateRoadBlockPeds", sizeof(CVehicle::CVehicleFlags), 2, 4, 4},
    {"CVehicle::CVehicleFlags::bCanBeDamaged", sizeof(CVehicle::CVehicleFlags), 2, 5, 5},
    {"CVehicle::CVehicleFlags::bOccupantsHaveBeenGenerated", sizeof(CVehicle::CVehicleFlags), 2, 6, 6},
    {"CVehicle::CVehicleFlags::bGunSwitchedOff", sizeof(CVehicle::CVehicleFlags), 2, 7, 7},
    {"CVehicle::CVehicleFlags::bVehicleColProcessed", sizeof(CVehicle::CVehicleFlags), 3, 0, 0},
    {"CVehicle::CVehicleFlags::bIsCarParkVehicle", sizeof(CVehicle::CVehicleFlags), 3, 1, 1},
    {"CVehicle::CVehicleFlags::bHasAlreadyBeenRecorded", sizeof(CVehicle::CVehicleFlags), 3, 2, 2},
    {"CVehicle::CVehicleFlags::bPartOfConvoy", sizeof(CVehicle::CVehicleFlags), 3, 3, 3},
    {"CVehicle::CVehicleFlags::bHeliMinimumTilt", sizeof(CVehicle::CVehicleFlags), 3, 4, 4},
    {"CVehicle::CVehicleFlags::bAudioChangingGear", sizeof(CVehicle::CVehicleFlags), 3, 5, 5},
    {"CVehicle::CVehicleFlags::bIsDrowning", sizeof(CVehicle::CVehicleFlags), 3, 6, 6},
    {"CVehicle::CVehicleFlags::bTyresDontBurst", sizeof(CVehicle::CVehicleFlags), 3, 7, 7},
    {"CVehicle::CVehicleFlags::bCreatedAsPoliceVehicle", sizeof(CVehicle::CVehicleFlags), 4, 0, 0},
    {"CVehicle::CVehicleFlags::bRestingOnPhysical", sizeof(CVehicle::CVehicleFlags), 4, 1, 1},
    {"CVehicle::CVehicleFlags::bParking", sizeof(CVehicle::CVehicleFlags), 4, 2, 2},
    {"CVehicle::CVehicleFlags::bCanPark", sizeof(CVehicle::CVehicleFlags), 4, 3, 3},
    {"CVehicle::CVehicleFlags::bFireGun", sizeof(CVehicle::CVehicleFlags), 4, 4, 4},
    {"CVehicle::CVehicleFlags::bDriverLastFrame", sizeof(CVehicle::CVehicleFlags), 4, 5, 5},
    {"CVehicle::CVehicleFlags::bNeverUseSmallerRemovalRange", sizeof(CVehicle::CVehicleFlags), 4, 6, 6},
    {"CVehicle::CVehicleFlags::bIsRCVehicle", sizeof(CVehicle::CVehicleFlags), 4, 7, 7},
    {"CVehicle::CVehicleFlags::bAlwaysSkidMarks", sizeof(CVehicle::CVehicleFlags), 5, 0, 0},
    {"CVehicle::CVehicleFlags::bEngineBroken", sizeof(CVehicle::CVehicleFlags), 5, 1, 1},
    {"CVehicle::CVehicleFlags::bVehicleCanBeTargetted", sizeof(CVehicle::CVehicleFlags), 5, 2, 2},
    {"CVehicle::CVehicleFlags::bPartOfAttackWave", sizeof(CVehicle::CVehicleFlags), 5, 3, 3},
    {"CVehicle::CVehicleFlags::bWinchCanPickMeUp", sizeof(CVehicle::CVehicleFlags), 5, 4, 4},
    {"CVehicle::CVehicleFlags::bImpounded", sizeof(CVehicle::CVehicleFlags), 5, 5, 5},
    {"CVehicle::CVehicleFlags::bVehicleCanBeTargettedByHS", sizeof(CVehicle::CVehicleFlags), 5, 6, 6},
    {"CVehicle::CVehicleFlags::bSirenOrAlarm", sizeof(CVehicle::CVehicleFlags), 5, 7, 7},
    {"CVehicle::CVehicleFlags::bHasGangLeaningOn", sizeof(CVehicle::CVehicleFlags), 6, 0, 0},
    {"CVehicle::CVehicleFlags::bGangMembersForRoadBlock", sizeof(CVehicle::CVehicleFlags), 6, 1, 1},
    {"CVehicle::CVehicleFlags::bDoesProvideCover", sizeof(CVehicle::CVehicleFlags), 6, 2, 2},
    {"CVehicle::CVehicleFlags::bMadDriver", sizeof(CVehicle::CVehicleFlags), 6, 3, 3},
    {"CVehicle::CVehicleFlags::bUpgradedStereo", sizeof(CVehicle::CVehicleFlags), 6, 4, 4},
    {"CVehicle::CVehicleFlags::bConsideredByPlayer", sizeof(CVehicle::CVehicleFlags), 6, 5, 5},
    {"CVehicle::CVehicleFlags::bPetrolTankIsWeakPoint", sizeof(CVehicle::CVehicleFlags), 6, 6, 6},
    {"CVehicle::CVehicleFlags::bDisableParticles", sizeof(CVehicle::CVehicleFlags), 6, 7, 7},
    {"CVehicle::CVehicleFlags::bHasBeenResprayed", sizeof(CVehicle::CVehicleFlags), 7, 0, 0},
    {"CVehicle::CVehicleFlags::bUseCarCheats", sizeof(CVehicle::CVehicleFlags), 7, 1, 1},
    {"CVehicle::CVehicleFlags::bDontSetColourWhenRemapping", sizeof(CVehicle::CVehicleFlags), 7, 2, 2},
    {"CVehicle::CVehicleFlags::bCreatedForReplay", sizeof(CVehicle::CVehicleFlags), 7, 3, 3},
    {"CEntity::CFlags::bUsesCollision", sizeof(CEntity::CFlags), 0, 0, 0},
    {"CEntity::CFlags::bCollisionProcessed", sizeof(CEntity::CFlags), 0, 1, 1},
    {"CEntity::CFlags::bIsStatic", sizeof(CEntity::CFlags), 0, 2, 2},
    {"CEntity::CFlags::bHasContacted", sizeof(CEntity::CFlags), 0, 3, 3},
    {"CEntity::CFlags::bIsStuck", sizeof(CEntity::CFlags), 0, 4, 4},
    {"CEntity::CFlags::bIsInSafePosition", sizeof(CEntity::CFlags), 0, 5, 5},
    {"CEntity::CFlags::bWasPostponed", sizeof(CEntity::CFlags), 0, 6, 6},
    {"CEntity::CFlags::bIsVisible", sizeof(CEntity::CFlags), 0, 7, 7},
    {"CEntity::CFlags::bIsBIGBuilding", sizeof(CEntity::CFlags), 1, 0, 0},
    {"CEntity::CFlags::bRenderDamaged", sizeof(CEntity::CFlags), 1, 1, 1},
    {"CEntity::CFlags::bStreamingDontDelete", sizeof(CEntity::CFlags), 1, 2, 2},
    {"CEntity::CFlags::bRemoveFromWorld", sizeof(CEntity::CFlags), 1, 3, 3},
    {"CEntity::CFlags::bHasHitWall", sizeof(CEntity::CFlags), 1, 4, 4},
    {"CEntity::CFlags::bImBeingRendered", sizeof(CEntity::CFlags), 1, 5, 5},
    {"CEntity::CFlags::bDrawLast", sizeof(CEntity::CFlags), 1, 6, 6},
    {"CEntity::CFlags::bDistanceFade", sizeof(CEntity::CFlags), 1, 7, 7},
    {"CEntity::CFlags::bDontCastShadowsOn", sizeof(CEntity::CFlags), 2, 0, 0},
    {"CEntity::CFlags::bOffscreen", sizeof(CEntity::CFlags), 2, 1, 1},
    {"CEntity::CFlags::bIsStaticWaitingForCollision", sizeof(CEntity::CFlags), 2, 2, 2},
    {"CEntity::CFlags::bDontStream", sizeof(CEntity::CFlags), 2, 3, 3},
    {"CEntity::CFlags::bUnderwater", sizeof(CEntity::CFlags), 2, 4, 4},
    {"CEntity::CFlags::bHasPreRenderEffects", sizeof(CEntity::CFlags), 2, 5, 5},
    {"CEntity::CFlags::bIsTempBuilding", sizeof(CEntity::CFlags), 2, 6, 6},
    {"CEntity::CFlags::bDontUpdateHierarchy", sizeof(CEntity::CFlags), 2, 7, 7},
    {"CEntity::CFlags::bHasRoadsignText", sizeof(CEntity::CFlags), 3, 0, 0},
    {"CEntity::CFlags::bDisplayedSuperLowLOD", sizeof(CEntity::CFlags), 3, 1, 1},
    {"CEntity::CFlags::bIsProcObject", sizeof(CEntity::CFlags), 3, 2, 2},
    {"CEntity::CFlags::bBackfaceCulled", sizeof(CEntity::CFlags), 3, 3, 3},
    {"CEntity::CFlags::bLightObject", sizeof(CEntity::CFlags), 3, 4, 4},
    {"CEntity::CFlags::bUnimportantStream", sizeof(CEntity::CFlags), 3, 5, 5},
    {"CEntity::CFlags::bTunnel", sizeof(CEntity::CFlags), 3, 6, 6},
    {"CEntity::CFlags::bTunnelTransition", sizeof(CEntity::CFlags), 3, 7, 7},
    {"CObject::CObjectFlags::bIsPickUp", sizeof(CObject::CObjectFlags), 0, 0, 0},
    {"CObject::CObjectFlags::bNoPickUpEffects", sizeof(CObject::CObjectFlags), 0, 1, 1},
    {"CObject::CObjectFlags::bPickUpCostsMoney", sizeof(CObject::CObjectFlags), 0, 2, 2},
    {"CObject::CObjectFlags::bPickUpOutOfStock", sizeof(CObject::CObjectFlags), 0, 3, 3},
    {"CObject::CObjectFlags::bGlassShattered", sizeof(CObject::CObjectFlags), 0, 4, 4},
    {"CObject::CObjectFlags::bGlassBrokenAltogether", sizeof(CObject::CObjectFlags), 0, 5, 5},
    {"CObject::CObjectFlags::bHasExploded", sizeof(CObject::CObjectFlags), 0, 6, 6},
    {"CObject::CObjectFlags::bParentIsACar", sizeof(CObject::CObjectFlags), 0, 7, 7},
    {"CObject::CObjectFlags::bLampPostCollision", sizeof(CObject::CObjectFlags), 1, 0, 0},
    {"CObject::CObjectFlags::bCanBeTargettedByPlayer", sizeof(CObject::CObjectFlags), 1, 1, 1},
    {"CObject::CObjectFlags::bHasBeenShattered", sizeof(CObject::CObjectFlags), 1, 2, 2},
    {"CObject::CObjectFlags::bTrainNearby", sizeof(CObject::CObjectFlags), 1, 3, 3},
    {"CObject::CObjectFlags::bHasBeenPhotographed", sizeof(CObject::CObjectFlags), 1, 4, 4},
    {"CObject::CObjectFlags::bIsStealable", sizeof(CObject::CObjectFlags), 1, 5, 5},
    {"CObject::CObjectFlags::bWasDoorLocked", sizeof(CObject::CObjectFlags), 1, 6, 6},
    {"CObject::CObjectFlags::bDoorOpenedEnough", sizeof(CObject::CObjectFlags), 1, 7, 7},
    {"CObject::CObjectFlags::bReferencedCollision", sizeof(CObject::CObjectFlags), 2, 0, 0},
    {"CObject::CObjectFlags::bScaled", sizeof(CObject::CObjectFlags), 2, 1, 1},
    {"CObject::CObjectFlags::bWinchCanPickMeUp", sizeof(CObject::CObjectFlags), 2, 2, 2},
    {"CObject::CObjectFlags::bLandedOnMovingCol", sizeof(CObject::CObjectFlags), 2, 3, 3},
    {"CObject::CObjectFlags::ScriptBrainStatus", sizeof(CObject::CObjectFlags), 2, 4, 5},
    {"CObject::CObjectFlags::bFadeOut", sizeof(CObject::CObjectFlags), 2, 6, 6},
    {"CObject::CObjectFlags::bCalculateLighting", sizeof(CObject::CObjectFlags), 2, 7, 7},
    {"CObject::CObjectFlags::bEnableDisabledAttractors", sizeof(CObject::CObjectFlags), 3, 0, 0},
    {"CObject::CObjectFlags::bDoPreRenderButDontRender", sizeof(CObject::CObjectFlags), 3, 1, 1},
    {"CGarageFlags::bClosingEmpty", sizeof(CGarageFlags), 0, 0, 0},
    {"CGarageFlags::bDeActivated", sizeof(CGarageFlags), 0, 1, 1},
    {"CGarageFlags::bResprayHappened", sizeof(CGarageFlags), 0, 2, 2},
    {"CGarageFlags::bRotatyDoor", sizeof(CGarageFlags), 0, 3, 3},
    {"CGarageFlags::bInvertRotation", sizeof(CGarageFlags), 0, 4, 4},
    {"CGarageFlags::bLeaveCameraAlone", sizeof(CGarageFlags), 0, 5, 5},
    {"CGarageFlags::bShouldDoorsHaveCollision", sizeof(CGarageFlags), 0, 6, 6},
    {"CGarageFlags::bFreeResprays", sizeof(CGarageFlags), 0, 7, 7},
};
}  // namespace

// field i of SaveBitFields set to 0 in the structure at pStructure
void CSaveLayoutCheck::ClearBitField(int Field, void *pStructure)
{
    switch (Field)
    {
    case 0:
        ((CPickupSerialize *)pStructure)->State = 0;
        break;
    case 1:
        ((CPickupSerialize *)pStructure)->bNoAmmo = 0;
        break;
    case 2:
        ((CPickupSerialize *)pStructure)->bHelpMessageDisplayed = 0;
        break;
    case 3:
        ((CPickupSerialize *)pStructure)->bIsPickupNearby = 0;
        break;
    case 4:
        ((CPickupSerialize *)pStructure)->TextIndex = 0;
        break;
    case 5:
        ((sRadarTraceSerialize *)pStructure)->bBright = 0;
        break;
    case 6:
        ((sRadarTraceSerialize *)pStructure)->bTrackingBlip = 0;
        break;
    case 7:
        ((sRadarTraceSerialize *)pStructure)->bShortRange = 0;
        break;
    case 8:
        ((sRadarTraceSerialize *)pStructure)->bFriendly = 0;
        break;
    case 9:
        ((sRadarTraceSerialize *)pStructure)->bBlipRemain = 0;
        break;
    case 10:
        ((sRadarTraceSerialize *)pStructure)->bBlipFade = 0;
        break;
    case 11:
        ((sRadarTraceSerialize *)pStructure)->nCoordBlipAppearance = 0;
        break;
    case 12:
        ((sRadarTraceSerialize *)pStructure)->nBlipDisplayFlag = 0;
        break;
    case 13:
        ((sRadarTraceSerialize *)pStructure)->BlipType = 0;
        break;
    case 14:
        ((CZoneInfo *)pStructure)->ZonePopulationType = 0;
        break;
    case 15:
        ((CZoneInfo *)pStructure)->RadarMode = 0;
        break;
    case 16:
        ((CZoneInfo *)pStructure)->bNoCops = 0;
        break;
    case 17:
        ((CZoneInfo *)pStructure)->ZonePopulationRace = 0;
        break;
    case 18:
        ((CCarGenerator *)pStructure)->bWaitUntilFarFromPlayer = 0;
        break;
    case 19:
        ((CCarGenerator *)pStructure)->bHighPriority = 0;
        break;
    case 20:
        ((CCarGenerator *)pStructure)->bActive = 0;
        break;
    case 21:
        ((CCarGenerator *)pStructure)->bPlayerHasAlreadyOwnedCar = 0;
        break;
    case 22:
        ((CCarGenerator *)pStructure)->bIgnorePopulationLimit = 0;
        break;
    case 23:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsLawEnforcer = 0;
        break;
    case 24:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsAmbulanceOnDuty = 0;
        break;
    case 25:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsFireTruckOnDuty = 0;
        break;
    case 26:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsLocked = 0;
        break;
    case 27:
        ((CVehicle::CVehicleFlags *)pStructure)->bEngineOn = 0;
        break;
    case 28:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsHandbrakeOn = 0;
        break;
    case 29:
        ((CVehicle::CVehicleFlags *)pStructure)->bLightsOn = 0;
        break;
    case 30:
        ((CVehicle::CVehicleFlags *)pStructure)->bFreebies = 0;
        break;
    case 31:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsVan = 0;
        break;
    case 32:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsBus = 0;
        break;
    case 33:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsBig = 0;
        break;
    case 34:
        ((CVehicle::CVehicleFlags *)pStructure)->bLowVehicle = 0;
        break;
    case 35:
        ((CVehicle::CVehicleFlags *)pStructure)->bComedyControls = 0;
        break;
    case 36:
        ((CVehicle::CVehicleFlags *)pStructure)->bWarnedPeds = 0;
        break;
    case 37:
        ((CVehicle::CVehicleFlags *)pStructure)->bCraneMessageDone = 0;
        break;
    case 38:
        ((CVehicle::CVehicleFlags *)pStructure)->bTakeLessDamage = 0;
        break;
    case 39:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsDamaged = 0;
        break;
    case 40:
        ((CVehicle::CVehicleFlags *)pStructure)->bHasBeenOwnedByPlayer = 0;
        break;
    case 41:
        ((CVehicle::CVehicleFlags *)pStructure)->bFadeOut = 0;
        break;
    case 42:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsBeingCarJacked = 0;
        break;
    case 43:
        ((CVehicle::CVehicleFlags *)pStructure)->bCreateRoadBlockPeds = 0;
        break;
    case 44:
        ((CVehicle::CVehicleFlags *)pStructure)->bCanBeDamaged = 0;
        break;
    case 45:
        ((CVehicle::CVehicleFlags *)pStructure)->bOccupantsHaveBeenGenerated = 0;
        break;
    case 46:
        ((CVehicle::CVehicleFlags *)pStructure)->bGunSwitchedOff = 0;
        break;
    case 47:
        ((CVehicle::CVehicleFlags *)pStructure)->bVehicleColProcessed = 0;
        break;
    case 48:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsCarParkVehicle = 0;
        break;
    case 49:
        ((CVehicle::CVehicleFlags *)pStructure)->bHasAlreadyBeenRecorded = 0;
        break;
    case 50:
        ((CVehicle::CVehicleFlags *)pStructure)->bPartOfConvoy = 0;
        break;
    case 51:
        ((CVehicle::CVehicleFlags *)pStructure)->bHeliMinimumTilt = 0;
        break;
    case 52:
        ((CVehicle::CVehicleFlags *)pStructure)->bAudioChangingGear = 0;
        break;
    case 53:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsDrowning = 0;
        break;
    case 54:
        ((CVehicle::CVehicleFlags *)pStructure)->bTyresDontBurst = 0;
        break;
    case 55:
        ((CVehicle::CVehicleFlags *)pStructure)->bCreatedAsPoliceVehicle = 0;
        break;
    case 56:
        ((CVehicle::CVehicleFlags *)pStructure)->bRestingOnPhysical = 0;
        break;
    case 57:
        ((CVehicle::CVehicleFlags *)pStructure)->bParking = 0;
        break;
    case 58:
        ((CVehicle::CVehicleFlags *)pStructure)->bCanPark = 0;
        break;
    case 59:
        ((CVehicle::CVehicleFlags *)pStructure)->bFireGun = 0;
        break;
    case 60:
        ((CVehicle::CVehicleFlags *)pStructure)->bDriverLastFrame = 0;
        break;
    case 61:
        ((CVehicle::CVehicleFlags *)pStructure)->bNeverUseSmallerRemovalRange = 0;
        break;
    case 62:
        ((CVehicle::CVehicleFlags *)pStructure)->bIsRCVehicle = 0;
        break;
    case 63:
        ((CVehicle::CVehicleFlags *)pStructure)->bAlwaysSkidMarks = 0;
        break;
    case 64:
        ((CVehicle::CVehicleFlags *)pStructure)->bEngineBroken = 0;
        break;
    case 65:
        ((CVehicle::CVehicleFlags *)pStructure)->bVehicleCanBeTargetted = 0;
        break;
    case 66:
        ((CVehicle::CVehicleFlags *)pStructure)->bPartOfAttackWave = 0;
        break;
    case 67:
        ((CVehicle::CVehicleFlags *)pStructure)->bWinchCanPickMeUp = 0;
        break;
    case 68:
        ((CVehicle::CVehicleFlags *)pStructure)->bImpounded = 0;
        break;
    case 69:
        ((CVehicle::CVehicleFlags *)pStructure)->bVehicleCanBeTargettedByHS = 0;
        break;
    case 70:
        ((CVehicle::CVehicleFlags *)pStructure)->bSirenOrAlarm = 0;
        break;
    case 71:
        ((CVehicle::CVehicleFlags *)pStructure)->bHasGangLeaningOn = 0;
        break;
    case 72:
        ((CVehicle::CVehicleFlags *)pStructure)->bGangMembersForRoadBlock = 0;
        break;
    case 73:
        ((CVehicle::CVehicleFlags *)pStructure)->bDoesProvideCover = 0;
        break;
    case 74:
        ((CVehicle::CVehicleFlags *)pStructure)->bMadDriver = 0;
        break;
    case 75:
        ((CVehicle::CVehicleFlags *)pStructure)->bUpgradedStereo = 0;
        break;
    case 76:
        ((CVehicle::CVehicleFlags *)pStructure)->bConsideredByPlayer = 0;
        break;
    case 77:
        ((CVehicle::CVehicleFlags *)pStructure)->bPetrolTankIsWeakPoint = 0;
        break;
    case 78:
        ((CVehicle::CVehicleFlags *)pStructure)->bDisableParticles = 0;
        break;
    case 79:
        ((CVehicle::CVehicleFlags *)pStructure)->bHasBeenResprayed = 0;
        break;
    case 80:
        ((CVehicle::CVehicleFlags *)pStructure)->bUseCarCheats = 0;
        break;
    case 81:
        ((CVehicle::CVehicleFlags *)pStructure)->bDontSetColourWhenRemapping = 0;
        break;
    case 82:
        ((CVehicle::CVehicleFlags *)pStructure)->bCreatedForReplay = 0;
        break;
    case 83:
        ((CEntity::CFlags *)pStructure)->bUsesCollision = 0;
        break;
    case 84:
        ((CEntity::CFlags *)pStructure)->bCollisionProcessed = 0;
        break;
    case 85:
        ((CEntity::CFlags *)pStructure)->bIsStatic = 0;
        break;
    case 86:
        ((CEntity::CFlags *)pStructure)->bHasContacted = 0;
        break;
    case 87:
        ((CEntity::CFlags *)pStructure)->bIsStuck = 0;
        break;
    case 88:
        ((CEntity::CFlags *)pStructure)->bIsInSafePosition = 0;
        break;
    case 89:
        ((CEntity::CFlags *)pStructure)->bWasPostponed = 0;
        break;
    case 90:
        ((CEntity::CFlags *)pStructure)->bIsVisible = 0;
        break;
    case 91:
        ((CEntity::CFlags *)pStructure)->bIsBIGBuilding = 0;
        break;
    case 92:
        ((CEntity::CFlags *)pStructure)->bRenderDamaged = 0;
        break;
    case 93:
        ((CEntity::CFlags *)pStructure)->bStreamingDontDelete = 0;
        break;
    case 94:
        ((CEntity::CFlags *)pStructure)->bRemoveFromWorld = 0;
        break;
    case 95:
        ((CEntity::CFlags *)pStructure)->bHasHitWall = 0;
        break;
    case 96:
        ((CEntity::CFlags *)pStructure)->bImBeingRendered = 0;
        break;
    case 97:
        ((CEntity::CFlags *)pStructure)->bDrawLast = 0;
        break;
    case 98:
        ((CEntity::CFlags *)pStructure)->bDistanceFade = 0;
        break;
    case 99:
        ((CEntity::CFlags *)pStructure)->bDontCastShadowsOn = 0;
        break;
    case 100:
        ((CEntity::CFlags *)pStructure)->bOffscreen = 0;
        break;
    case 101:
        ((CEntity::CFlags *)pStructure)->bIsStaticWaitingForCollision = 0;
        break;
    case 102:
        ((CEntity::CFlags *)pStructure)->bDontStream = 0;
        break;
    case 103:
        ((CEntity::CFlags *)pStructure)->bUnderwater = 0;
        break;
    case 104:
        ((CEntity::CFlags *)pStructure)->bHasPreRenderEffects = 0;
        break;
    case 105:
        ((CEntity::CFlags *)pStructure)->bIsTempBuilding = 0;
        break;
    case 106:
        ((CEntity::CFlags *)pStructure)->bDontUpdateHierarchy = 0;
        break;
    case 107:
        ((CEntity::CFlags *)pStructure)->bHasRoadsignText = 0;
        break;
    case 108:
        ((CEntity::CFlags *)pStructure)->bDisplayedSuperLowLOD = 0;
        break;
    case 109:
        ((CEntity::CFlags *)pStructure)->bIsProcObject = 0;
        break;
    case 110:
        ((CEntity::CFlags *)pStructure)->bBackfaceCulled = 0;
        break;
    case 111:
        ((CEntity::CFlags *)pStructure)->bLightObject = 0;
        break;
    case 112:
        ((CEntity::CFlags *)pStructure)->bUnimportantStream = 0;
        break;
    case 113:
        ((CEntity::CFlags *)pStructure)->bTunnel = 0;
        break;
    case 114:
        ((CEntity::CFlags *)pStructure)->bTunnelTransition = 0;
        break;
    case 115:
        ((CObject::CObjectFlags *)pStructure)->bIsPickUp = 0;
        break;
    case 116:
        ((CObject::CObjectFlags *)pStructure)->bNoPickUpEffects = 0;
        break;
    case 117:
        ((CObject::CObjectFlags *)pStructure)->bPickUpCostsMoney = 0;
        break;
    case 118:
        ((CObject::CObjectFlags *)pStructure)->bPickUpOutOfStock = 0;
        break;
    case 119:
        ((CObject::CObjectFlags *)pStructure)->bGlassShattered = 0;
        break;
    case 120:
        ((CObject::CObjectFlags *)pStructure)->bGlassBrokenAltogether = 0;
        break;
    case 121:
        ((CObject::CObjectFlags *)pStructure)->bHasExploded = 0;
        break;
    case 122:
        ((CObject::CObjectFlags *)pStructure)->bParentIsACar = 0;
        break;
    case 123:
        ((CObject::CObjectFlags *)pStructure)->bLampPostCollision = 0;
        break;
    case 124:
        ((CObject::CObjectFlags *)pStructure)->bCanBeTargettedByPlayer = 0;
        break;
    case 125:
        ((CObject::CObjectFlags *)pStructure)->bHasBeenShattered = 0;
        break;
    case 126:
        ((CObject::CObjectFlags *)pStructure)->bTrainNearby = 0;
        break;
    case 127:
        ((CObject::CObjectFlags *)pStructure)->bHasBeenPhotographed = 0;
        break;
    case 128:
        ((CObject::CObjectFlags *)pStructure)->bIsStealable = 0;
        break;
    case 129:
        ((CObject::CObjectFlags *)pStructure)->bWasDoorLocked = 0;
        break;
    case 130:
        ((CObject::CObjectFlags *)pStructure)->bDoorOpenedEnough = 0;
        break;
    case 131:
        ((CObject::CObjectFlags *)pStructure)->bReferencedCollision = 0;
        break;
    case 132:
        ((CObject::CObjectFlags *)pStructure)->bScaled = 0;
        break;
    case 133:
        ((CObject::CObjectFlags *)pStructure)->bWinchCanPickMeUp = 0;
        break;
    case 134:
        ((CObject::CObjectFlags *)pStructure)->bLandedOnMovingCol = 0;
        break;
    case 135:
        ((CObject::CObjectFlags *)pStructure)->ScriptBrainStatus = 0;
        break;
    case 136:
        ((CObject::CObjectFlags *)pStructure)->bFadeOut = 0;
        break;
    case 137:
        ((CObject::CObjectFlags *)pStructure)->bCalculateLighting = 0;
        break;
    case 138:
        ((CObject::CObjectFlags *)pStructure)->bEnableDisabledAttractors = 0;
        break;
    case 139:
        ((CObject::CObjectFlags *)pStructure)->bDoPreRenderButDontRender = 0;
        break;
    case 140:
        ((CGarageFlags *)pStructure)->bClosingEmpty = 0;
        break;
    case 141:
        ((CGarageFlags *)pStructure)->bDeActivated = 0;
        break;
    case 142:
        ((CGarageFlags *)pStructure)->bResprayHappened = 0;
        break;
    case 143:
        ((CGarageFlags *)pStructure)->bRotatyDoor = 0;
        break;
    case 144:
        ((CGarageFlags *)pStructure)->bInvertRotation = 0;
        break;
    case 145:
        ((CGarageFlags *)pStructure)->bLeaveCameraAlone = 0;
        break;
    case 146:
        ((CGarageFlags *)pStructure)->bShouldDoorsHaveCollision = 0;
        break;
    case 147:
        ((CGarageFlags *)pStructure)->bFreeResprays = 0;
        break;
    }
}

// each bit-field set to 0 in a structure of ones must clear its bits and only them: the number that don't
int CSaveLayoutCheck::CheckBits()
{
    int failed = 0;
    for (int i = 0; i < (int)(sizeof(SaveBitFields) / sizeof(SaveBitFields[0])); i++)
    {
        const SaveBitField &f = SaveBitFields[i];
        unsigned char bytes[SAVE_LAYOUT_LARGEST];
        memset(bytes, 0xff, sizeof(bytes));
        ClearBitField(i, bytes);
        for (int b = 0; b < f.Size; b++)
        {
            unsigned char want = 0xff;
            for (int bit = 0; bit < 8; bit++)
            {
                int at = b * 8 + bit;
                if (at >= f.Byte * 8 + f.FirstBit && at <= f.Byte * 8 + f.LastBit)
                    want &= (unsigned char)~(1 << bit);
            }
            if (bytes[b] != want)
            {
                fprintf(stderr, "save layout: %s isn't at byte %d, bits %d-%d (byte %d is %02x, not %02x)\n", f.Name,
                        f.Byte, f.FirstBit, f.LastBit, b, bytes[b], want);
                failed++;
                break;
            }
        }
    }
    return failed;
}
