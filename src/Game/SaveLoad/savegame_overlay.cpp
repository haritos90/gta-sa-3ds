#include "GenericGameStorage.h"
// Camera.h (via Weapon.h) before handlingMgr.h (via Vehicle.h): the original
// works out MIN_HORIZONTAL_ACCEL first (8506e0)
#include "SaveStructures.h"

#include "../Audio/AERadioTrackManager.h"
#include "../Audio/RadioStations.h"
#include "../Buildings/Building.h"
#include "../Buildings/IplStore.h"
#include "../Clothes/ClothesBuilder.h" // AreClothesKeysInImage, for the player's clothes' load bounds
#include "../Control/carctrl.h"
#include "../Control/cheat.h"
#include "../Control/entryexits.h"
#include "../Control/gamelogic.h"
#include "../Control/gangwars.h"
#include "../Control/garages.h"
#include "../Control/pathfind.h"
#include "../Control/pickups.h"
#include "../Control/restart.h"
#include "../Control/script.h"
#include "../Control/setpieces.h"
#include "../Control/shopping.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../Core/Camera.h"
#include "../Core/Clock.h"
#include "../Core/Dummy.h"
#include "../Core/Game.h"
#include "../Core/Pad.h"
#include "../Core/Pools.h"
#include "../Core/Stats.h"
#include "../Core/TimeCycle.h"
#include "../Core/Timer.h"
#include "../Core/Wanted.h"
#include "../Core/World.h"
#include "../Core/localisation.h"
#include "../Core/player.h"
#include "../Core/zones.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/Radar.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Objects/CutsceneObject.h"
#include "../Objects/Object.h"
#include "../Peds/Gangs.h"
#include "../Peds/Ped.h"
#include "../Peds/PedType.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/PopCycle.h" // POPCYCLE_ZONETYPES, for the zones' load bounds
#include "../Peds/copped.h"
#include "../Peds/population.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/font.h"
#include "../Renderer/specialfx.h"
#include "../Renderer/weather.h"
#include "../Task/TaskAttack.h" // MCOMBO_UNARMED_1 and MCOMBO_NUM, for the peds' load bounds
#include "../Text/text.h"
#include "../Vehicles/Automobile.h"
#include "../Vehicles/Bike.h"
#include "../Vehicles/Bmx.h"
#include "../Vehicles/Boat.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/MonsterTruck.h"
#include "../Vehicles/Planes.h"
#include "../Vehicles/QuadBike.h"
#include "../Vehicles/Trailer.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/WaterLevel.h"
#include "../Vehicles/cargen.h"
#include "../Vehicles/train.h"
#ifndef PLATFORM_3DS
#include "SaveTranslation.h"
#else
#include "pcsave.h"
extern "C" int PortPrecheckActiveBlockScriptsHeader(uint8 targetMissionPack);
static const int PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET = 3;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR = 4;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT = 5;
#endif
#include <string.h>

// The numbers left bare in this file (#4452) are Android's literals too, each
// with a line where it's used: the dots that end a long mission name and where
// they go, the clock's restart short of the 32-bit wrap, main.scm's jump over
// the globals, CIplStore's pool of 256 (ColAccel.h's MAX_IPLDEFS, not included
// here), a new ped's full accuracy and the GTA_PORT checks of the save
// structures' sizes; CTheScripts::Load's TempBuffer is Android's unused local

// CStreaming::Save's flags byte for a resource that isn't loaded
#define SAVED_STREAMING_NOT_LOADED 0xff // real name unknown

// the codes CTheScripts::Save writes for a swapped building or an invisible
// entity (the script's own, not ENTITY_TYPE_*); Load reads SAVED_ENTITY_UNUSED
// as well, which nothing writes
#define SAVED_ENTITY_NONE 0     // real name unknown
#define SAVED_ENTITY_UNUSED 1   // real name unknown
#define SAVED_ENTITY_BUILDING 2 // real name unknown
#define SAVED_ENTITY_OBJECT 3   // real name unknown
#define SAVED_ENTITY_DUMMY 4    // real name unknown

// declared in the file, as Android's savegame_overlay.cpp:195 declares it (no
// Android header declares it). An extern in Camera.h would number it ahead of
// Camera.cpp's gHandShaker, and Process_DW_BirdyCam (51b850) differs (cmk)
extern int8 gbCineyCamMessageDisplayed;

void CSimpleVariablesSaveStructure::Construct() {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  // the name: unlike Android's, a mission pack game has its own. Not PC's
  // (#5865, docs/saves.md): its GXT key, where PC wrote the key's text (cut to
  // 22 characters), so that the save list shows it in the language in use and
  // in any script: CGenericGameStorage::MakeSaveMissionName
  const char *pKey;
  if (CStats::LastMissionPassedName[0])
    pKey = CStats::LastMissionPassedName;
  else if (CGame::bMissionPackGame)
    pKey = "MPACKID";
  else
    pKey = "ITBEG";
  CGenericGameStorage::MakeSaveMissionName(m_MissionName, pKey);

  m_VersionNumber = CGenericGameStorage::GetCurrentVersionNumber();
  m_MissionPackGame = CGame::bMissionPackGame;
  m_CurrLevel = CGame::currLevel;
  m_CameraPosition = TheCamera.GetMatrix().GetTranslate();
  m_MillisecondsPerGameMinute = CClock::ms_nMillisecondsPerGameMinute;
  m_LastClockTick = CClock::ms_nLastClockTick;
  m_GameClockMonths = CClock::ms_nGameClockMonths;
  m_GameClockDays = CClock::ms_nGameClockDays;
  m_GameClockHours = CClock::ms_nGameClockHours;
  m_GameClockMinutes = CClock::ms_nGameClockMinutes;
  m_CurrentDay = CClock::CurrentDay;
  m_StoredGameClockMonths = CClock::ms_Stored_nGameClockMonths;
  m_StoredGameClockDays = CClock::ms_Stored_nGameClockDays;
  m_StoredGameClockHours = CClock::ms_Stored_nGameClockHours;
  m_StoredGameClockMinutes = CClock::ms_Stored_nGameClockMinutes;
  m_ClockStored = CClock::bClockHasBeenStored;
  m_PadMode = CPad::GetPad(0)->Mode;
  m_bHasPlayerCheated = CCheat::m_bHasPlayerCheated;
  m_TimeInMilliseconds = CTimer::m_snTimeInMilliseconds;
  m_TimeScale = CTimer::ms_fTimeScale;
  m_TimeStep = CTimer::ms_fTimeStep;
  m_TimeStepNonClipped = CTimer::ms_fTimeStepNonClipped;
  m_FrameCounter = CTimer::m_FrameCounter;
  m_OldWeatherType = CWeather::OldWeatherType;
  m_NewWeatherType = CWeather::NewWeatherType;
  m_ForcedWeatherType = CWeather::ForcedWeatherType;
  m_InterpolationValue = CWeather::InterpolationValue;
  m_WeatherTypeInList = CWeather::WeatherTypeInList;
  m_Rain = CWeather::Rain;
  m_CarZoom = TheCamera.m_nCarZoom;
  m_PedZoom = TheCamera.m_nPedZoom;
  m_bCineyCamMessageDisplayed = gbCineyCamMessageDisplayed;
  m_CurrArea = CGame::currArea;
  m_InvertLook4Pad = CPad::bInvertLook4Pad;
  m_ExtraColour = CTimeCycle::m_ExtraColour;
  m_ExtraColourOn = CTimeCycle::m_bExtraColourOn;
  m_ExtraColourInter = CTimeCycle::m_ExtraColourInter;
  m_ExtraColourWeatherType = CTimeCycle::m_ExtraColourWeatherType;
  m_WaterConfiguration = CWaterLevel::m_nWaterConfiguration;
  m_bLARiots = gbLARiots;
  m_bLARiots_NoPoliceCars = gbLARiots_NoPoliceCars;

  m_MaximumWantedLevel = CWanted::MaximumWantedLevel;
  m_nMaximumWantedLevel = CWanted::nMaximumWantedLevel;

  m_germanGame = CLocalisation::germanGame;
  m_frenchGame = CLocalisation::frenchGame;
  m_nastyGame = CLocalisation::nastyGame;

  GetLocalTime(&m_SaveTime);

  m_waypoint_blip = FrontEndMenuManager.waypoint_blip;
  m_bHasDisplayedPlayerQuitEnterCarHelpText =
      CPlayerPed::bHasDisplayedPlayerQuitEnterCarHelpText;
  m_bTaxiNitroCheat = CCheat::IsCheatActive(CCheat::TAXINITRO_CHEAT);
  m_bPimpCheat = CCheat::IsCheatActive(CCheat::PIMP_CHEAT);
}

void CSimpleVariablesSaveStructure::Extract(uint32 &versionNum) {
  // A memory-safety fix of PC's own code (#4427, saveA): the clock's hour, the
  // weathers, the extra colour and the ped camera's zoom go into the game with
  // no test, and each is later an index (the population cycle's time of day,
  // the time cycle's colour tables, the camera's collision settings), so a
  // broken or edited save (the checksum is a plain sum) read past those tables
  // or crashed. A value out of its range fails the load, as a read error does,
  // before any is applied; PC's own saves never have one
  if (m_GameClockHours >= CLOCK_HOURS_PER_DAY ||
      m_GameClockMinutes >= CLOCK_MINUTES_PER_HOUR ||
      m_StoredGameClockHours >= CLOCK_HOURS_PER_DAY ||
      m_StoredGameClockMinutes >= CLOCK_MINUTES_PER_HOUR ||
      m_OldWeatherType >= WEATHER_LAST || m_NewWeatherType >= WEATHER_LAST ||
      ((Int16)m_ForcedWeatherType >= WEATHER_LAST ||
       (Int16)m_ForcedWeatherType < -1) ||
      (UInt32)m_ExtraColour >= NUM_TIMECYCLE_HOURS ||
      (UInt32)m_ExtraColourWeatherType >= WEATHER_LAST ||
      m_PedZoom < ZOOM_ONE || m_PedZoom > ZOOM_THREE) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  versionNum = m_VersionNumber;
  CGame::bMissionPackGame = m_MissionPackGame;
  CGame::currLevel = (eLevelName)m_CurrLevel;
  TheCamera.GetMatrix().SetTranslate(m_CameraPosition);
  CClock::ms_nMillisecondsPerGameMinute = m_MillisecondsPerGameMinute;
  CClock::ms_nLastClockTick = m_LastClockTick;
  CClock::ms_nGameClockMonths = m_GameClockMonths;
  CClock::ms_nGameClockDays = m_GameClockDays;
  CClock::ms_nGameClockHours = m_GameClockHours;
  CClock::ms_nGameClockMinutes = m_GameClockMinutes;
  CClock::CurrentDay = m_CurrentDay;
  CClock::ms_Stored_nGameClockMonths = m_StoredGameClockMonths;
  CClock::ms_Stored_nGameClockDays = m_StoredGameClockDays;
  CClock::ms_Stored_nGameClockHours = m_StoredGameClockHours;
  CClock::ms_Stored_nGameClockMinutes = m_StoredGameClockMinutes;
  CClock::bClockHasBeenStored = m_ClockStored;
  CPad::GetPad(0)->Mode = m_PadMode;
  CCheat::m_bHasPlayerCheated = m_bHasPlayerCheated;
  CTimer::m_snTimeInMilliseconds = m_TimeInMilliseconds;

  // within about 43 hours of the 32-bit millisecond counter wrapping (after
  // about 49.7 days): start again at 1
  if (m_TimeInMilliseconds > 4140000000u) {
    CClock::ms_nLastClockTick = 1;
    CTimer::m_snTimeInMilliseconds = 1;
  }

  CTimer::ms_fTimeScale = m_TimeScale;
  CTimer::ms_fTimeStep = m_TimeStep;
  CTimer::ms_fTimeStepNonClipped = m_TimeStepNonClipped;
  CTimer::m_FrameCounter = m_FrameCounter;
  CWeather::OldWeatherType = m_OldWeatherType;
  CWeather::NewWeatherType = m_NewWeatherType;
  CWeather::ForcedWeatherType = m_ForcedWeatherType;
  CWeather::InterpolationValue = m_InterpolationValue;
  CWeather::WeatherTypeInList = m_WeatherTypeInList;
  CWeather::Rain = m_Rain;
  TheCamera.m_nCarZoom = m_CarZoom;
  TheCamera.m_nPedZoom = m_PedZoom;
  gbCineyCamMessageDisplayed = m_bCineyCamMessageDisplayed;
  CGame::currArea = m_CurrArea;
  CPad::bInvertLook4Pad = m_InvertLook4Pad;
  CTimeCycle::m_ExtraColour = m_ExtraColour;
  CTimeCycle::m_bExtraColourOn = m_ExtraColourOn;
  CTimeCycle::m_ExtraColourInter = m_ExtraColourInter;
  CTimeCycle::m_ExtraColourWeatherType = m_ExtraColourWeatherType;
  CWaterLevel::m_nWaterConfiguration = m_WaterConfiguration;
  gbLARiots = m_bLARiots;
  gbLARiots_NoPoliceCars = m_bLARiots_NoPoliceCars;

  CWanted::MaximumWantedLevel = (eWantedLevel)m_MaximumWantedLevel;
  CWanted::nMaximumWantedLevel = m_nMaximumWantedLevel;

  CLocalisation::germanGame = m_germanGame;
  CLocalisation::frenchGame = m_frenchGame;
  CLocalisation::nastyGame = m_nastyGame;

  FrontEndMenuManager.waypoint_blip = m_waypoint_blip;

  CPlayerPed::bHasDisplayedPlayerQuitEnterCarHelpText =
      m_bHasDisplayedPlayerQuitEnterCarHelpText;

  if (m_bTaxiNitroCheat)
    CCheat::ActivateCheat(CCheat::TAXINITRO_CHEAT);

// CObjectSaveStructure::m_FlagsNeededByScripts: the physical flags scripts set
// on an object, one bit each (names ours, not the original's (unconfirmed);
// defines, as the unit's DWARF has no enum for them)
#define OBJSAVE_INFINITE_MASS 1
#define OBJSAVE_COORS_FROZEN_BY_SCRIPT 2
#define OBJSAVE_NOT_DAMAGED_BY_BULLETS 4
#define OBJSAVE_NOT_DAMAGED_BY_FLAMES 8
#define OBJSAVE_NOT_DAMAGED_BY_COLLISIONS 16
#define OBJSAVE_NOT_DAMAGED_BY_MELEE 32
#define OBJSAVE_IGNORES_EXPLOSIONS 64

  if (m_bPimpCheat)
    CCheat::ActivateCheat(CCheat::PIMP_CHEAT);
}

void CObjectSaveStructure::Construct(CObject *pObject) {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  // PC reads the matrix without allocating one
  m_CompressedMatrix.CompressFromFullMatrix(pObject->GetMatrix());

  m_ObjMessage = pObject->ObjectMessage;
  m_ObjMessageAmount = pObject->ObjectMessageAmount;
  m_nEndOfLifeTime = pObject->m_nEndOfLifeTime;
  m_nEntityFlags = pObject->m_nFlags;

  m_pad = 0;

  m_nObjectFlags = pObject->m_nObjectFlags;
  m_ObjectCreatedBy = pObject->ObjectCreatedBy;
  m_CollisionDamageEffect = pObject->m_nCollisionDamageEffect;
  m_StoredCollisionDamageEffect = pObject->m_nStoredCollisionDamageEffect;

  m_FlagsNeededByScripts = 0;

  if (pObject->m_nPhysicalFlags.bInfiniteMass) {
    m_FlagsNeededByScripts |= OBJSAVE_INFINITE_MASS;
  }

  if (pObject->m_nPhysicalFlags.bCoorsFrozenByScript) {
    m_FlagsNeededByScripts |= OBJSAVE_COORS_FROZEN_BY_SCRIPT;
  }

  if (pObject->m_nPhysicalFlags.bNotDamagedByBullets) {
    m_FlagsNeededByScripts |= OBJSAVE_NOT_DAMAGED_BY_BULLETS;
  }

  if (pObject->m_nPhysicalFlags.bNotDamagedByFlames) {
    m_FlagsNeededByScripts |= OBJSAVE_NOT_DAMAGED_BY_FLAMES;
  }

  if (pObject->m_nPhysicalFlags.bNotDamagedByCollisions) {
    m_FlagsNeededByScripts |= OBJSAVE_NOT_DAMAGED_BY_COLLISIONS;
  }

  if (pObject->m_nPhysicalFlags.bNotDamagedByMelee) {
    m_FlagsNeededByScripts |= OBJSAVE_NOT_DAMAGED_BY_MELEE;
  }

  if (pObject->m_nPhysicalFlags.bIgnoresExplosions) {
    m_FlagsNeededByScripts |= OBJSAVE_IGNORES_EXPLOSIONS;
  }
}

void CObjectSaveStructure::Extract(CObject *pObject) {
  m_CompressedMatrix.DecompressIntoFullMatrix(pObject->GetMatrix());

  pObject->ObjectMessage = m_ObjMessage;
  pObject->ObjectMessageAmount = m_ObjMessageAmount;
  pObject->m_nEndOfLifeTime = m_nEndOfLifeTime;
  pObject->m_nFlags = m_nEntityFlags;

  pObject->m_nObjectFlags = m_nObjectFlags;
  pObject->ObjectCreatedBy = m_ObjectCreatedBy;

  pObject->m_nCollisionDamageEffect = m_CollisionDamageEffect;
  pObject->m_nStoredCollisionDamageEffect = m_StoredCollisionDamageEffect;

  if (m_FlagsNeededByScripts & OBJSAVE_INFINITE_MASS) {
    pObject->m_nPhysicalFlags.bInfiniteMass = true;
  } else {
    pObject->m_nPhysicalFlags.bInfiniteMass = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_COORS_FROZEN_BY_SCRIPT) {
    pObject->m_nPhysicalFlags.bCoorsFrozenByScript = true;
  } else {
    pObject->m_nPhysicalFlags.bCoorsFrozenByScript = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_NOT_DAMAGED_BY_BULLETS) {
    pObject->m_nPhysicalFlags.bNotDamagedByBullets = true;
  } else {
    pObject->m_nPhysicalFlags.bNotDamagedByBullets = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_NOT_DAMAGED_BY_FLAMES) {
    pObject->m_nPhysicalFlags.bNotDamagedByFlames = true;
  } else {
    pObject->m_nPhysicalFlags.bNotDamagedByFlames = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_NOT_DAMAGED_BY_COLLISIONS) {
    pObject->m_nPhysicalFlags.bNotDamagedByCollisions = true;
  } else {
    pObject->m_nPhysicalFlags.bNotDamagedByCollisions = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_NOT_DAMAGED_BY_MELEE) {
    pObject->m_nPhysicalFlags.bNotDamagedByMelee = true;
  } else {
    pObject->m_nPhysicalFlags.bNotDamagedByMelee = false;
  }

  if (m_FlagsNeededByScripts & OBJSAVE_IGNORES_EXPLOSIONS) {
    pObject->m_nPhysicalFlags.bIgnoresExplosions = true;
  } else {
    pObject->m_nPhysicalFlags.bIgnoresExplosions = false;
  }
}

void CPedSaveStructure::Construct(CPed *pPed) {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  m_Position = pPed->GetPosition();
  m_nHealth = pPed->m_nHealth;
  m_nArmour = pPed->m_nArmour;
  m_CharCreatedBy = pPed->GetCharCreatedBy();
  m_nCurrentWeapon = pPed->m_nCurrentWeapon;
  m_nAreaCode = pPed->GetAreaCode();
  m_nExtraMeleeCombo = pPed->m_nExtraMeleeCombo;
  m_nExtraMeleeComboFlags = pPed->m_nExtraMeleeComboFlags;

  m_lastEntryExit = -1;

  if (pPed->m_pLastEntryExit) {
    // the pool index is taken from the field again, not from a copy as
    // Android's
    CEntryExit *pEE = pPed->m_pLastEntryExit;
    if (pEE->pLink)
      pEE = pEE->pLink;

    if (pEE->areacode)
      m_lastEntryExit = CEntryExitManager::GetEntryExitPool().GetJustIndex(
          pPed->m_pLastEntryExit);
  }

  // PC's 32-bit CWeapon, without the effect system (nothing reads it back)
  for (int32 i = 0; i < NUM_WEAPON_SLOTS; i++) {
    memcpy((void *)&m_WeaponSlots[i], (const void *)&pPed->m_WeaponSlots[i],
           offsetof(CWeaponSaveStructure, m_pWeaponFxSys));
    m_WeaponSlots[i].m_pWeaponFxSys = 0;
  }
}

void CPedSaveStructure::Extract(CPed *pPed) {
  pPed->SetPosition(m_Position);

  pPed->m_nHealth = m_nHealth;
  pPed->m_nArmour = m_nArmour;
  // A memory-safety fix of PC's own code (#4427, saveA): the save's weapon
  // slot, weapon types and entry exit index were used as they are. A slot past
  // m_WeaponSlots is the first (unarmed), a weapon type past the weapon infos
  // is no weapon, an extra melee combo outside CTaskSimpleFight::m_aComboData
  // is the ped's first (unarmed), and an entry exit past the pool is none
  if ((UInt8)m_nCurrentWeapon >= NUM_WEAPON_SLOTS)
    m_nCurrentWeapon = 0;
  if (m_nExtraMeleeCombo < MCOMBO_UNARMED_1 || m_nExtraMeleeCombo >= MCOMBO_NUM)
    m_nExtraMeleeCombo = MCOMBO_UNARMED_1;
  pPed->m_nCurrentWeapon = m_nCurrentWeapon;
  pPed->SetCharCreatedBy(m_CharCreatedBy);
  pPed->m_nExtraMeleeCombo = m_nExtraMeleeCombo;
  pPed->m_nExtraMeleeComboFlags = m_nExtraMeleeComboFlags;

  for (int32 i = 0; i < NUM_WEAPON_SLOTS; i++) {
    CWeaponSaveStructure *pWeapon = &m_WeaponSlots[i];
    if (pWeapon->m_eWeaponType != WEAPONTYPE_UNARMED &&
        (UInt32)pWeapon->m_eWeaponType < WEAPONTYPE_LAST_WEAPONTYPE) {
      int32 modelId =
          CWeaponInfo::GetWeaponInfo(pWeapon->m_eWeaponType, WEAPONSKILL_STD)
              ->GetModelId();
      if (modelId != -1) {
        CStreaming::RequestModel(modelId, STRFLAG_FORCE_LOAD);
        CStreaming::LoadAllRequestedModels(false);
      }
      modelId =
          CWeaponInfo::GetWeaponInfo(pWeapon->m_eWeaponType, WEAPONSKILL_STD)
              ->GetModelId2();
      if (modelId != -1) {
        CStreaming::RequestModel(modelId, STRFLAG_FORCE_LOAD);
        CStreaming::LoadAllRequestedModels(false);
      }
      pPed->GiveWeapon(pWeapon->m_eWeaponType, pWeapon->m_nAmmoTotal, false);
      pPed->m_WeaponSlots[i].m_nAmmoInClip = pWeapon->m_nAmmoInClip;
    }
  }

  pPed->SetCurrentWeapon(m_nCurrentWeapon);

  pPed->SetAreaCode(m_nAreaCode);
  if (m_lastEntryExit >= 0 &&
      m_lastEntryExit < CEntryExitManager::GetEntryExitPool().GetSize())
    pPed->m_pLastEntryExit =
        CEntryExitManager::GetEntryExitPool().GetSlot(m_lastEntryExit);
  else
    pPed->m_pLastEntryExit = nullptr;
}

void CVehicleSaveStructure::Construct(CVehicle *pVehicle) {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  // PC reads the matrix without allocating one
  CopyToMatrixSerialize(&m_Matrix, pVehicle->GetMatrix());
  m_Colour1 = pVehicle->m_colour1;
  m_Colour2 = pVehicle->m_colour2;
  m_Colour3 = pVehicle->m_colour3;
  m_Colour4 = pVehicle->m_colour4;
  m_CarAlarmState = pVehicle->CarAlarmState;
  m_nMaxPassengers = pVehicle->m_nMaxPassengers;
  m_fSteerAngle = pVehicle->m_fSteerAngle;
  m_fGasPedal = pVehicle->m_fGasPedal;
  m_fBrakePedal = pVehicle->m_fBrakePedal;
  m_nVehicleFlags = pVehicle->m_nVehicleFlags;
}

void CVehicleSaveStructure::Extract(CVehicle *pVehicle) {
  CMatrix Matrix;
  CopyFromMatrixSerialize(&Matrix, m_Matrix);
  pVehicle->SetMatrix(Matrix);
  pVehicle->m_colour1 = m_Colour1;
  pVehicle->m_colour2 = m_Colour2;
  pVehicle->m_colour3 = m_Colour3;
  pVehicle->m_colour4 = m_Colour4;
  pVehicle->CarAlarmState = m_CarAlarmState;
  pVehicle->m_nMaxPassengers = m_nMaxPassengers;
  pVehicle->m_fSteerAngle = m_fSteerAngle;
  pVehicle->m_fGasPedal = m_fGasPedal;
  pVehicle->m_fBrakePedal = m_fBrakePedal;
  pVehicle->m_nVehicleFlags = m_nVehicleFlags;
}

void CPlayerPedDataSaveStructure::Construct(CPlayerPedData *pPlayerPedData) {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  m_nWantedLevel = pPlayerPedData->m_Wanted->m_nWantedLevel;
  m_WantedLevel = pPlayerPedData->m_Wanted->m_WantedLevel;
  m_Clothes = *pPlayerPedData->m_pClothes;
  m_nChosenWeapon = pPlayerPedData->m_nChosenWeapon;
}

void CPlayerPedDataSaveStructure::Extract(CPlayerPedData *pPlayerPedData) {
  // A memory-safety fix of PC's own code (#4427, saveA): the clothes' keys are
  // looked up in player.img when the player is dressed, and one that isn't
  // there streamed garbage and crashed; the wanted level is an enum. A broken
  // or edited save (the checksum is a plain sum) with either fails the load, as
  // a read error does, and the player keeps what he has; PC's own saves never
  // have one
  if ((UInt32)m_WantedLevel > WANTED_LEVEL6 ||
      !CClothesBuilder::AreClothesKeysInImage(m_Clothes)) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  pPlayerPedData->m_Wanted->m_nWantedLevel = m_nWantedLevel;
  pPlayerPedData->m_Wanted->m_WantedLevel = (eWantedLevel)m_WantedLevel;
  *pPlayerPedData->m_pClothes = m_Clothes;
  pPlayerPedData->m_nChosenWeapon = m_nChosenWeapon;
}

void CPlayerInfoSaveStructure::Construct(CPlayerInfo *pPlayerInfo) {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  m_Score = pPlayerInfo->Score;

  m_CarDensityForCurrentZone = pPlayerInfo->CarDensityForCurrentZone;
  m_PlayerState = pPlayerInfo->PlayerState;
  m_RoadDensityAroundPlayer = pPlayerInfo->RoadDensityAroundPlayer;
  m_DisplayScore = pPlayerInfo->DisplayScore;
  m_TimeLastEaten = pPlayerInfo->TimeLastEaten;
  m_CollectablesPickedUp = pPlayerInfo->CollectablesPickedUp;
  m_TotalNumCollectables = pPlayerInfo->TotalNumCollectables;
  m_DoesNotGetTired = pPlayerInfo->DoesNotGetTired;
  m_FastReload = pPlayerInfo->FastReload;
  m_FireProof = pPlayerInfo->FireProof;
  m_MaxHealth = pPlayerInfo->MaxHealth;
  m_MaxArmour = pPlayerInfo->MaxArmour;
  m_bGetOutOfJailFree = pPlayerInfo->bGetOutOfJailFree;
  m_bFreeHealthCare = pPlayerInfo->bFreeHealthCare;
  m_bCanDoDriveBy = pPlayerInfo->bCanDoDriveBy;

  m_nBustedAudioStatus = pPlayerInfo->m_nBustedAudioStatus;
  m_nLastBustMessageNumber = pPlayerInfo->m_nLastBustMessageNumber;
}

void CPlayerInfoSaveStructure::Extract(CPlayerInfo *pPlayerInfo) {
  pPlayerInfo->Score = m_Score;

  pPlayerInfo->CarDensityForCurrentZone = m_CarDensityForCurrentZone;
  pPlayerInfo->PlayerState = m_PlayerState;
  pPlayerInfo->CarDensityForCurrentZone = m_CarDensityForCurrentZone;
  pPlayerInfo->RoadDensityAroundPlayer = m_RoadDensityAroundPlayer;
  pPlayerInfo->DisplayScore = m_DisplayScore;
  pPlayerInfo->TimeLastEaten = m_TimeLastEaten;

  pPlayerInfo->CollectablesPickedUp = m_CollectablesPickedUp;
  pPlayerInfo->TotalNumCollectables = m_TotalNumCollectables;
  pPlayerInfo->DoesNotGetTired = m_DoesNotGetTired;
  pPlayerInfo->FastReload = m_FastReload;
  pPlayerInfo->FireProof = m_FireProof;
  pPlayerInfo->MaxHealth = m_MaxHealth;
  pPlayerInfo->MaxArmour = m_MaxArmour;
  pPlayerInfo->bGetOutOfJailFree = m_bGetOutOfJailFree;
  pPlayerInfo->bFreeHealthCare = m_bFreeHealthCare;
  pPlayerInfo->bCanDoDriveBy = m_bCanDoDriveBy;

  pPlayerInfo->m_nBustedAudioStatus = m_nBustedAudioStatus;
  pPlayerInfo->m_nLastBustMessageNumber = m_nLastBustMessageNumber;
}

// not in Android: the asm's label for the float PC saves after the territory
// percentage

void CGangWarsSaveStructure::Construct() {
  // not PC's: the record starts zeroed, so the bytes Construct doesn't write
  // (m_SavedRadioPosition, alignment, a weapon's m_pWeaponFxSys...) are 0 in
  // the file instead of stack contents (#5752); loading ignores them
  memset((void *)this, 0, sizeof(*this));
  int32 i;

  m_bGangWarsActive = CGangWars::bGangWarsActive;
  m_State = CGangWars::State;
  m_TimeStarted = CGangWars::TimeStarted;

  m_ZoneInfoToFightOver = -1;

  if (CGangWars::pZoneInfoToFightOver) {
    for (i = 0; i < CTheZones::TotalNumberOfZoneInfos; i++) {
      if (CGangWars::pZoneInfoToFightOver == &CTheZones::ZoneInfoArray[i]) {
        m_ZoneInfoToFightOver = i;
        break;
      }
    }
  }

  m_ZoneToFightOver = -1;

  if (CGangWars::pZoneToFightOver) {
    for (i = 0; i < CTheZones::TotalNumberOfNavigationZones; i++) {
      if (CGangWars::pZoneToFightOver == &CTheZones::NavigationZoneArray[i]) {
        m_ZoneToFightOver = i;
        break;
      }
    }
  }

  m_CoorsOfPlayerAtStartOfWar = CGangWars::CoorsOfPlayerAtStartOfWar;
  m_Gang1 = CGangWars::Gang1;
  m_Gang2 = CGangWars::Gang2;
  m_WarFerocity = CGangWars::WarFerocity;
  m_LastTimeInArea = CGangWars::LastTimeInArea;
  m_State2 = CGangWars::State2;
  m_TimeTillNextAttack = CGangWars::TimeTillNextAttack;
  m_PointOfAttack = CGangWars::PointOfAttack;
  m_FightTimer = CGangWars::FightTimer;
  m_RadarBlip = CGangWars::RadarBlip;
  m_bPlayerIsCloseby = CGangWars::bPlayerIsCloseby;
  m_TerritoryUnderControlPercentage =
      CGangWars::TerritoryUnderControlPercentage;
  m_Difficulty = CGangWars::Difficulty;
}

void CGangWarsSaveStructure::Extract() {
  // A memory-safety fix of PC's own code (#4427, saveA): the zone and zone info
  // fought over are indexes in the save, the gangs index the zones' strengths
  // and the blip's handle indexes the radar's traces, all with no test, so a
  // broken or edited save (the checksum is a plain sum) pointed past those
  // arrays. One out of range fails the load, as a read error does, before any
  // is applied; PC's own saves never have one
  if (m_ZoneInfoToFightOver < -1 || m_ZoneInfoToFightOver >= MAX_ZONE_INFOS ||
      m_ZoneToFightOver < -1 || m_ZoneToFightOver >= MAX_NAVIGATION_ZONES ||
      (UInt32)m_Gang1 >= NUM_GANGS || (UInt32)m_Gang2 >= NUM_GANGS ||
      (m_RadarBlip != -1 &&
       (m_RadarBlip & BLIP_INDEX_MASK) >= NUM_RADAR_TRACES)) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  CGangWars::bGangWarsActive = m_bGangWarsActive;
  CGangWars::State = m_State;
  CGangWars::TimeStarted = m_TimeStarted;

  if (m_ZoneInfoToFightOver == -1)
    CGangWars::pZoneInfoToFightOver = nullptr;
  else
    CGangWars::pZoneInfoToFightOver =
        &CTheZones::ZoneInfoArray[m_ZoneInfoToFightOver];

  if (m_ZoneToFightOver == -1)
    CGangWars::pZoneToFightOver = nullptr;
  else
    CGangWars::pZoneToFightOver =
        &CTheZones::NavigationZoneArray[m_ZoneToFightOver];

  CGangWars::CoorsOfPlayerAtStartOfWar = m_CoorsOfPlayerAtStartOfWar;
  CGangWars::Gang1 = m_Gang1;
  CGangWars::Gang2 = m_Gang2;
  CGangWars::WarFerocity = m_WarFerocity;
  CGangWars::LastTimeInArea = m_LastTimeInArea;
  CGangWars::State2 = m_State2;
  CGangWars::TimeTillNextAttack = m_TimeTillNextAttack;
  CGangWars::PointOfAttack = m_PointOfAttack;
  CGangWars::FightTimer = m_FightTimer;
  CGangWars::RadarBlip = m_RadarBlip;
  CGangWars::bPlayerIsCloseby = m_bPlayerIsCloseby;
  CGangWars::TerritoryUnderControlPercentage =
      m_TerritoryUnderControlPercentage;
  CGangWars::Difficulty = m_Difficulty;
}

bool CObject::Save() {
  int32 SizeOfSaveStructure = sizeof(CObjectSaveStructure);
  CObjectSaveStructure ObjectSaveStructure;

  ObjectSaveStructure.Construct(this);
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(&ObjectSaveStructure,
                                            sizeof(CObjectSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CObject::Load() {
  int32 SizeOfSaveStructure;
  CObjectSaveStructure ObjectSaveStructure;

  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(&ObjectSaveStructure,
                                              sizeof(CObjectSaveStructure));
  ObjectSaveStructure.Extract(this);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CPed::Save() {
  // PC sets the size before the structure's made, as CVehicle::Save does
  int32 SizeOfSaveStructure = sizeof(CPedSaveStructure);
  CPedSaveStructure PedSaveStructure;
  PedSaveStructure.Construct(this);
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(&PedSaveStructure,
                                            sizeof(CPedSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CPed::Load() {
  int32 SizeOfSaveStructure;
  CPedSaveStructure PedSaveStructure;
  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(&PedSaveStructure,
                                              sizeof(CPedSaveStructure));
  PedSaveStructure.Extract(this);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CPlayerPed::Save() {
  int32 SizeOfSaveStructure = sizeof(CPlayerPedDataSaveStructure);
  CPlayerPedDataSaveStructure PlayerPedDataSaveStructure;
  PlayerPedDataSaveStructure.Construct(GetPlayerData());
  CPed::Save();
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &PlayerPedDataSaveStructure, sizeof(CPlayerPedDataSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CPlayerPed::Load() {
  int32 SizeOfSaveStructure;
  CPlayerPedDataSaveStructure PlayerPedDataSaveStructure;
  CPed::Load();
  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &PlayerPedDataSaveStructure, sizeof(CPlayerPedDataSaveStructure));
  PlayerPedDataSaveStructure.Extract(GetPlayerData());

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}
bool CVehicle::Save() {
  // PC sets the size before the structure's made
  int32 SizeOfSaveStructure = sizeof(CVehicleSaveStructure);
  CVehicleSaveStructure VehicleSaveStructure;
  VehicleSaveStructure.Construct(this);
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(&VehicleSaveStructure,
                                            sizeof(CVehicleSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CVehicle::Load() {
  int32 SizeOfSaveStructure;
  CVehicleSaveStructure VehicleSaveStructure;
  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(&VehicleSaveStructure,
                                              sizeof(CVehicleSaveStructure));
  VehicleSaveStructure.Extract(this);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CAutomobile::Save() {
  CVehicle::Save();

  CGenericGameStorage::SaveDataToWorkBuffer(&Damage, sizeof(Damage));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(Damage, 24);

  return true;
}

bool CAutomobile::Load() {
  CVehicle::Load();

  CGenericGameStorage::LoadDataFromWorkBuffer(&Damage, sizeof(Damage));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(Damage, 24);

  return true;
}

bool CStreaming::Save() {
  uint8 flags;

  // each resource's streaming flags if it's loaded, else
  // SAVED_STREAMING_NOT_LOADED
  for (int32 i = 0; i < NUM_RESOURCE_IDS; i++) {
    flags = SAVED_STREAMING_NOT_LOADED;

    // #5949: with the PS2 asset set, PC's resource i is the running game's
    // ResourceFromPc(i); what PC's numbering hasn't is kept in the record
#ifdef PLATFORM_3DS
    int32 resource = i;
#else
    int32 resource = SaveTranslation::ResourceFromPc(i);
#endif
    if (resource >= 0 &&
        ms_aInfoForModel[resource].GetStatus() == STRINFO_LOADED)
      flags = ms_aInfoForModel[resource].GetFlags();
    CGenericGameStorage::SaveDataToWorkBuffer(&flags, sizeof(flags));
  }
#ifndef PLATFORM_3DS
  if (SaveTranslation::Active()) {
    for (int32 i = 0; i < NUM_RESOURCE_IDS; i++) {
      if (ms_aInfoForModel[i].GetStatus() != STRINFO_LOADED ||
          SaveTranslation::ResourceToPc(i) >= 0)
        continue;
      uint8 kept = ms_aInfoForModel[i].GetFlags();
      SaveTranslation::Keep(CGenericGameStorage::BLOCK_STREAMING,
                            SaveExtension::STREAMING, i, &kept, sizeof(kept));
    }
  }
#endif

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(flags, 1);

  return true;
}

bool CStreaming::Load() {
  uint8 flags;

  for (int32 i = 0; i < NUM_RESOURCE_IDS; i++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&flags, sizeof(flags));

    // #5949: PC's resource i as the running game's (SaveTranslation.h)
#ifdef PLATFORM_3DS
    int32 resource = i;
#else
    int32 resource = SaveTranslation::ResourceFromPc(i);
#endif
    if (resource >= 0 &&
        ms_aInfoForModel[resource].GetStatus() == STRINFO_LOADED &&
        flags != SAVED_STREAMING_NOT_LOADED)
      ms_aInfoForModel[resource].SetFlag(flags);
  }
#ifndef PLATFORM_3DS
  for (const SaveExtensionEntry &entry : SaveTranslation::AllKept()) {
    if (entry.block == CGenericGameStorage::BLOCK_STREAMING &&
        entry.kind == SaveExtension::STREAMING && entry.data.size() == 1 &&
        entry.slot >= 0 && entry.slot < NUM_RESOURCE_IDS &&
        ms_aInfoForModel[entry.slot].GetStatus() == STRINFO_LOADED)
      ms_aInfoForModel[entry.slot].SetFlag(entry.data[0]);
  }
#endif

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(flags, 1);

  return true;
}

bool CPools::SaveVehiclePool() {
  int NumVehiclesToSave = 0;
  int SlotNo;
  int32 PoolIndex;
  int32 ModelIndex;
  UInt32 NoOfSlots = ms_pVehiclePool->GetSize();
  CVehicle *pVehicle;
  bool PassengerFound;
  int PassengerNumber;

  // unlike Android's, only empty mission vehicles are saved: not the player's,
  // and not everything in a mission save
  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pVehicle = GetVehiclePool().GetSlot(SlotNo);
    if (pVehicle && pVehicle->GetVehicleCreatedBy() == MISSION_VEHICLE) {
      PassengerFound = false;
      PassengerNumber = 0;
      while (PassengerNumber < MAX_PASSENGERS && !PassengerFound) {
        if (pVehicle->pPassengers[PassengerNumber])
          PassengerFound = true;
        PassengerNumber++;
      }
      if (pVehicle->pDriver == nullptr && !PassengerFound)
        NumVehiclesToSave++;
    }
  }

  CGenericGameStorage::SaveDataToWorkBuffer(&NumVehiclesToSave,
                                            sizeof(NumVehiclesToSave));

  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pVehicle = ms_pVehiclePool->GetSlot(SlotNo);
    if (pVehicle && pVehicle->GetVehicleCreatedBy() == MISSION_VEHICLE) {
      PassengerFound = false;
      PassengerNumber = 0;
      while (PassengerNumber < MAX_PASSENGERS && !PassengerFound) {
        if (pVehicle->pPassengers[PassengerNumber])
          PassengerFound = true;
        PassengerNumber++;
      }
      if (pVehicle->pDriver == nullptr && !PassengerFound) {
        PoolIndex = GetVehicleRef(pVehicle);
        ModelIndex = pVehicle->GetModelIndex();
        CGenericGameStorage::SaveDataToWorkBuffer(&PoolIndex,
                                                  sizeof(PoolIndex));
        CGenericGameStorage::SaveDataToWorkBuffer(&ModelIndex,
                                                  sizeof(ModelIndex));

        // unlike Android's, no train flags and no driver or passengers follow
        pVehicle->Save();
      }
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumVehiclesToSave, 4);
  SAVED_SIZE(PoolIndex, 4);
  SAVED_SIZE(ModelIndex, 4);

  return true;
}

bool CPools::LoadVehiclePool() {
  int NumOfVehiclesToLoad;
  int NumOfVehiclesLoaded = 0;
  int32 PoolIndex;
  int32 ModelIndex;
  CVehicle *pNewVehicle;

  CGenericGameStorage::LoadDataFromWorkBuffer(&NumOfVehiclesToLoad,
                                              sizeof(NumOfVehiclesToLoad));

  // unlike Android's, no player flag kept, no train flags, no driver or
  // passengers and no mission cleanup
  while (NumOfVehiclesLoaded < NumOfVehiclesToLoad) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&PoolIndex, sizeof(PoolIndex));
    CGenericGameStorage::LoadDataFromWorkBuffer(&ModelIndex,
                                                sizeof(ModelIndex));

    CStreaming::RequestModel(ModelIndex, STRFLAG_FORCE_LOAD);
    CStreaming::LoadAllRequestedModels(false);

    switch (((CVehicleModelInfo *)CModelInfo::GetModelInfo(ModelIndex))
                ->GetVehicleClass()) {
    case VEHICLE_TYPE_BOAT:
      pNewVehicle = new (PoolIndex) CBoat(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_TRAIN:
      pNewVehicle = new (PoolIndex) CTrain(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_BIKE:
      pNewVehicle = new (PoolIndex) CBike(ModelIndex, RANDOM_VEHICLE);
      ((CBike *)pNewVehicle)->m_nBikeFlags.bOnSideStand = true;
      break;
    case VEHICLE_TYPE_BMX:
      pNewVehicle = new (PoolIndex) CBmx(ModelIndex, RANDOM_VEHICLE);
      ((CBike *)pNewVehicle)->m_nBikeFlags.bOnSideStand = true;
      break;
    case VEHICLE_TYPE_MONSTERTRUCK:
      pNewVehicle = new (PoolIndex) CMonsterTruck(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_QUADBIKE:
      pNewVehicle = new (PoolIndex) CQuadBike(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_HELI:
      pNewVehicle = new (PoolIndex) CHeli(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_PLANE:
      pNewVehicle = new (PoolIndex) CPlane(ModelIndex, RANDOM_VEHICLE);
      break;
    case VEHICLE_TYPE_TRAILER:
      pNewVehicle = new (PoolIndex) CTrailer(ModelIndex, RANDOM_VEHICLE);
      break;
    default:
      pNewVehicle =
          new (PoolIndex) CAutomobile(ModelIndex, RANDOM_VEHICLE, true);
      break;
    }

    pNewVehicle->Load();

    CCarCtrl::NumRandomCars--;
    CCarCtrl::UpdateCarCount(pNewVehicle, false);

    CWorld::Add(pNewVehicle);

    NumOfVehiclesLoaded++;
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumOfVehiclesToLoad, 4);
  SAVED_SIZE(PoolIndex, 4);
  SAVED_SIZE(ModelIndex, 4);

  return true;
}

bool CPools::SaveObjectPool() {
  int SlotNo;
  int NumObjects = 0;
  int32 PoolIndex;
  int32 ModelIndex;
  CObject *pObject;

  UInt32 NoOfSlots = ms_pObjectPool->GetSize();

  // #5949: with the PS2 asset set, an object of a model PC's map hasn't is
  // left out of PC's form and kept in the save's record (SaveTranslation.h)
  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pObject = GetObjectPool().GetSlot(SlotNo);
    if (pObject && pObject->ObjectCreatedBy == MISSION_OBJECT
#ifndef PLATFORM_3DS
        && SaveTranslation::ModelToPc(pObject->GetModelIndex()) >= 0
#endif
    )
      NumObjects++;
  }

  // unlike Android's, there's no data fence and no failing on no objects
  CGenericGameStorage::SaveDataToWorkBuffer(&NumObjects, sizeof(NumObjects));

  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pObject = ms_pObjectPool->GetSlot(SlotNo);
    if (pObject && pObject->ObjectCreatedBy == MISSION_OBJECT) {
      PoolIndex = GetObjectRef(pObject);
#ifdef PLATFORM_3DS
      ModelIndex = pObject->GetModelIndex();
#else
      ModelIndex = SaveTranslation::ModelToPc(pObject->GetModelIndex());
      if (ModelIndex < 0) {
        uint8 kept[8 + sizeof(CObjectSaveStructure)];
        CObjectSaveStructure structure;
        int32 model = pObject->GetModelIndex();
        structure.Construct(pObject);
        memcpy(kept, &PoolIndex, 4);
        memcpy(kept + 4, &model, 4);
        memcpy(kept + 8, &structure, sizeof(structure));
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_POOLS,
                              SaveExtension::OBJECT, SlotNo, kept,
                              sizeof(kept));
        SaveTranslation::Skipped("object model", model);
        continue;
      }
#endif
      CGenericGameStorage::SaveDataToWorkBuffer(&PoolIndex, sizeof(PoolIndex));
      CGenericGameStorage::SaveDataToWorkBuffer(&ModelIndex,
                                                sizeof(ModelIndex));
      pObject->Save();
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumObjects, 4);
  SAVED_SIZE(PoolIndex, 4);
  SAVED_SIZE(ModelIndex, 4);

  return true;
}

bool CPools::LoadObjectPool() {
  int32 PoolIndex;
  int32 ModelIndex;
  int NumOfObjectsToLoad = 0;
  int NumOfObjectsLoaded = 0;
  CObject *pNewObject;

  // unlike Android's, there's no failing on no objects and no checking for
  // objects loaded on top of each other
  CGenericGameStorage::LoadDataFromWorkBuffer(&NumOfObjectsToLoad,
                                              sizeof(NumOfObjectsToLoad));
  // A memory-safety fix of PC's own code (#4427, saveA): the count, the pool
  // slots and the models come from the save as they are. More objects than the
  // pool holds, a slot past it, or a model the game doesn't have fails the
  // load, as a read error does (a broken or edited save; the checksum is a
  // plain sum)
  if ((UInt32)NumOfObjectsToLoad > (UInt32)ms_pObjectPool->GetSize()) {
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }

  for (; NumOfObjectsLoaded < NumOfObjectsToLoad; NumOfObjectsLoaded++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&PoolIndex, sizeof(PoolIndex));
    CGenericGameStorage::LoadDataFromWorkBuffer(&ModelIndex,
                                                sizeof(ModelIndex));
#ifndef PLATFORM_3DS
    // #5949: with the PS2 asset set, PC's model as the PS2's; an object of a
    // model the PS2's map hasn't is skipped (its structure read past)
    if (SaveTranslation::Active() && ModelIndex >= 0) {
      int32 model = SaveTranslation::ModelFromPc(ModelIndex);
      if (model < 0) {
        int32 size;
        CObjectSaveStructure structure;
        CGenericGameStorage::LoadDataFromWorkBuffer(&size, sizeof(size));
        CGenericGameStorage::LoadDataFromWorkBuffer(&structure,
                                                    sizeof(structure));
        SaveTranslation::Skipped("object model", ModelIndex);
        continue;
      }
      ModelIndex = model;
    }
#endif
    if (PoolIndex < 0 ||
        (PoolIndex >> POOL_INDEX_SHIFT) >= ms_pObjectPool->GetSize() ||
        (UInt32)ModelIndex >= NUM_MODEL_INFOS ||
        CModelInfo::GetModelInfo(ModelIndex) == nullptr) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }

    if ((pNewObject = ms_pObjectPool->GetSlot(PoolIndex >> POOL_INDEX_SHIFT)) !=
        nullptr)
      CPopulation::ConvertToDummyObject(
          ms_pObjectPool->GetSlot(PoolIndex >> POOL_INDEX_SHIFT));

    pNewObject = new (PoolIndex) CObject(ModelIndex, false);
    pNewObject->Load();
    CWorld::Add(pNewObject);
  }

#ifndef PLATFORM_3DS
  // #5949: the objects the save's record kept (PS2 models PC's map hasn't)
  for (const SaveExtensionEntry &entry : SaveTranslation::AllKept()) {
    if (entry.block != CGenericGameStorage::BLOCK_POOLS ||
        entry.kind != SaveExtension::OBJECT ||
        entry.data.size() != 8 + sizeof(CObjectSaveStructure))
      continue;
    CObjectSaveStructure structure;
    memcpy(&PoolIndex, entry.data.data(), 4);
    memcpy(&ModelIndex, entry.data.data() + 4, 4);
    memcpy(&structure, entry.data.data() + 8, sizeof(structure));
    if (PoolIndex < 0 ||
        (PoolIndex >> POOL_INDEX_SHIFT) >= ms_pObjectPool->GetSize() ||
        (UInt32)ModelIndex >= NUM_MODEL_INFOS ||
        CModelInfo::GetModelInfo(ModelIndex) == nullptr)
      continue;
    if (ms_pObjectPool->GetSlot(PoolIndex >> POOL_INDEX_SHIFT) != nullptr)
      CPopulation::ConvertToDummyObject(
          ms_pObjectPool->GetSlot(PoolIndex >> POOL_INDEX_SHIFT));
    pNewObject = new (PoolIndex) CObject(ModelIndex, false);
    structure.Extract(pNewObject);
    CWorld::Add(pNewObject);
  }
#endif

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumOfObjectsToLoad, 4);
  SAVED_SIZE(PoolIndex, 4);
  SAVED_SIZE(ModelIndex, 4);

  return true;
}

bool CPools::SavePedPool() {
  int NumOfPeds = 0;
  CPed *pPed;
  int SlotNo;
  int32 IndexNo;
  int32 ModelIndex;
  int32 PedType;
  UInt32 NoOfSlots = ms_pPedPool->GetSize();

  // unlike Android's, only the player on foot is saved, and with no special
  // character names
  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pPed = ms_pPedPool->GetSlot(SlotNo);
    if (pPed && !pPed->m_nPedFlags.bInVehicle &&
        pPed->m_nPedType == PEDTYPE_PLAYER1)
      NumOfPeds++;
  }

  CGenericGameStorage::SaveDataToWorkBuffer(&NumOfPeds, sizeof(NumOfPeds));

  for (SlotNo = 0; (UInt32)SlotNo < NoOfSlots; SlotNo++) {
    pPed = ms_pPedPool->GetSlot(SlotNo);
    if (pPed && !pPed->m_nPedFlags.bInVehicle &&
        pPed->m_nPedType == PEDTYPE_PLAYER1) {
      IndexNo = GetPedRef(pPed);
      ModelIndex = pPed->GetModelIndex();
      PedType = pPed->GetPedType();
      CGenericGameStorage::SaveDataToWorkBuffer(&IndexNo, sizeof(IndexNo));
      CGenericGameStorage::SaveDataToWorkBuffer(&ModelIndex,
                                                sizeof(ModelIndex));
      CGenericGameStorage::SaveDataToWorkBuffer(&PedType, sizeof(PedType));
      pPed->Save();
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumOfPeds, 4);
  SAVED_SIZE(IndexNo, 4);
  SAVED_SIZE(ModelIndex, 4);
  SAVED_SIZE(PedType, 4);

  return true;
}

bool CPools::LoadPedPool() {
  int32 IndexNo;
  int32 ModelIndex;
  int32 PedType;
  int NumOfPedToLoad;
  int NumOfPedsLoaded = 0;
  CPed *pNewPed = nullptr;

  CGenericGameStorage::LoadDataFromWorkBuffer(&NumOfPedToLoad,
                                              sizeof(NumOfPedToLoad));
  // A memory-safety fix of PC's own code (#4427, saveA): the count, the pool
  // slots and the types come from the save as they are. PC saves only the
  // player on foot (PEDTYPE_PLAYER1), so any other type, more peds than the
  // pool holds, or a slot past it or already taken fails the load, as a read
  // error does (a broken or edited save; the checksum is a plain sum). PC made
  // no ped for another type and loaded its record into the last one (or NULL)
  if ((UInt32)NumOfPedToLoad > (UInt32)ms_pPedPool->GetSize()) {
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }

  // unlike Android's, only the player is made again: no special characters, no
  // models streamed, and no other peds
  for (; NumOfPedsLoaded < NumOfPedToLoad; NumOfPedsLoaded++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&IndexNo, sizeof(IndexNo));
    CGenericGameStorage::LoadDataFromWorkBuffer(&ModelIndex,
                                                sizeof(ModelIndex));
    CGenericGameStorage::LoadDataFromWorkBuffer(&PedType, sizeof(PedType));
    if (PedType != PEDTYPE_PLAYER1 || IndexNo < 0 ||
        (IndexNo >> POOL_INDEX_SHIFT) >= ms_pPedPool->GetSize() ||
        !ms_pPedPool->GetIsFree(IndexNo >> POOL_INDEX_SHIFT)) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }

    if (PedType == PEDTYPE_PLAYER1) {
      pNewPed = new (IndexNo) CPlayerPed(0, false);
      pNewPed->SetShootingAccuracy(100); // a percentage: the player's is full
      CWorld::Players[0].pPed = (CPlayerPed *)pNewPed;
    }

    pNewPed->Load();

    CWorld::Add(pNewPed);
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumOfPedToLoad, 4);
  SAVED_SIZE(IndexNo, 4);
  SAVED_SIZE(ModelIndex, 4);
  SAVED_SIZE(PedType, 4);

  return true;
}

bool CTheZones::Save() {
  UInt16 loop;
  CGenericGameStorage::SaveDataToWorkBuffer(&m_CurrLevel, sizeof(m_CurrLevel));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &TotalNumberOfNavigationZones, sizeof(TotalNumberOfNavigationZones));
  CGenericGameStorage::SaveDataToWorkBuffer(&TotalNumberOfZoneInfos,
                                            sizeof(TotalNumberOfZoneInfos));
  CGenericGameStorage::SaveDataToWorkBuffer(&TotalNumberOfMapZones,
                                            sizeof(TotalNumberOfMapZones));

  for (loop = 0; loop < TotalNumberOfNavigationZones; loop++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&NavigationZoneArray[loop],
                                              sizeof(CZone));
  }

  for (loop = 0; loop < TotalNumberOfZoneInfos; loop++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&ZoneInfoArray[loop],
                                              sizeof(CZoneInfo));
  }

  for (loop = 0; loop < TotalNumberOfMapZones; loop++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&MapZoneArray[loop],
                                              sizeof(CZone));
  }

  CGenericGameStorage::SaveDataToWorkBuffer(&ZonesVisited[0][0],
                                            sizeof(ZonesVisited));
  CGenericGameStorage::SaveDataToWorkBuffer(&ZonesRevealed,
                                            sizeof(ZonesRevealed));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(m_CurrLevel, 4);
  SAVED_SIZE(TotalNumberOfNavigationZones, 2);
  SAVED_SIZE(TotalNumberOfZoneInfos, 2);
  SAVED_SIZE(TotalNumberOfMapZones, 2);
  SAVED_SIZE(ZonesVisited, 100);
  SAVED_SIZE(ZonesRevealed, 4);

  return true;
}

bool CTheZones::Load() {
  UInt16 loop;
  Init();
  // A memory-safety fix of PC's own code (#4427, saveA): the three counts from
  // the save sized the loops with no test, so a broken or edited save (the
  // checksum is a plain sum) wrote past the zone arrays; the level, a zone's
  // info index and level and an info's population type are read later as
  // indexes too. A count past its array, an info past the infos, a level past
  // MAX_LEVELS or a type past POPCYCLE_ZONETYPES fails the load, as a read
  // error does; PC's own saves never have one
  {
    Int32 SavedLevel;
    UInt16 SavedNavigationZones, SavedZoneInfos, SavedMapZones;
    SAVED_SIZE(SavedLevel, 4);           // the size PC's saves have (#5854)
    SAVED_SIZE(SavedNavigationZones, 2); // the size PC's saves have (#5854)
    SAVED_SIZE(SavedZoneInfos, 2);       // the size PC's saves have (#5854)
    SAVED_SIZE(SavedMapZones, 2);        // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedLevel,
                                                sizeof(SavedLevel));
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNavigationZones,
                                                sizeof(SavedNavigationZones));
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedZoneInfos,
                                                sizeof(SavedZoneInfos));
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedMapZones,
                                                sizeof(SavedMapZones));
    if ((UInt32)SavedLevel >= MAX_LEVELS ||
        SavedNavigationZones > MAX_NAVIGATION_ZONES ||
        SavedZoneInfos > MAX_ZONE_INFOS || SavedMapZones > MAX_MAP_ZONES) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    m_CurrLevel = (eLevelName)SavedLevel;
    TotalNumberOfNavigationZones = SavedNavigationZones;
    TotalNumberOfZoneInfos = SavedZoneInfos;
    TotalNumberOfMapZones = SavedMapZones;
  }

  for (loop = 0; loop < TotalNumberOfNavigationZones; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&NavigationZoneArray[loop],
                                                sizeof(CZone));
    if (NavigationZoneArray[loop].ZoneInfoIndex >= MAX_ZONE_INFOS ||
        NavigationZoneArray[loop].Level >= MAX_LEVELS) {
      NavigationZoneArray[loop].ZoneInfoIndex = 0;
      NavigationZoneArray[loop].Level = LEVEL_GENERIC;
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
  }

  for (loop = 0; loop < TotalNumberOfZoneInfos; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&ZoneInfoArray[loop],
                                                sizeof(CZoneInfo));
    if (ZoneInfoArray[loop].ZonePopulationType >= POPCYCLE_ZONETYPES) {
      ZoneInfoArray[loop].ZonePopulationType =
          POPCYCLE_ZONE_RESIDENTIAL_AVERAGE;
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
  }

  for (loop = 0; loop < TotalNumberOfMapZones; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&MapZoneArray[loop],
                                                sizeof(CZone));
    if (MapZoneArray[loop].ZoneInfoIndex >= MAX_ZONE_INFOS ||
        MapZoneArray[loop].Level >= MAX_LEVELS) {
      MapZoneArray[loop].ZoneInfoIndex = 0;
      MapZoneArray[loop].Level = LEVEL_GENERIC;
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
  }

  CGenericGameStorage::LoadDataFromWorkBuffer(&ZonesVisited[0][0],
                                              sizeof(ZonesVisited));
  CGenericGameStorage::LoadDataFromWorkBuffer(&ZonesRevealed,
                                              sizeof(ZonesRevealed));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ZonesVisited, 100);
  SAVED_SIZE(ZonesRevealed, 4);

  return true;
}

void CSaveGarage::CopyGarageIntoSaveGarage(CGarage *pGarage) {
  Type = pGarage->Type;
  State = pGarage->State;

  Flags = pGarage->Flags;
  BaseX = pGarage->BaseX;
  BaseY = pGarage->BaseY;
  BaseZ = pGarage->BaseZ;
  Delta1X = pGarage->Delta1X;
  Delta1Y = pGarage->Delta1Y;
  Delta2X = pGarage->Delta2X;
  Delta2Y = pGarage->Delta2Y;
  CeilingZ = pGarage->CeilingZ;
  Delta1Length = pGarage->Delta1Length;
  Delta2Length = pGarage->Delta2Length;
  MinX = pGarage->MinX;
  MaxX = pGarage->MaxX;
  MinY = pGarage->MinY;
  MaxY = pGarage->MaxY;
  Openness = pGarage->Openness;
  TimeOfNextEvent = pGarage->TimeOfNextEvent;
  strcpy(Name, pGarage->Name);
  OriginalType = pGarage->OriginalType;
}

void CSaveGarage::CopyGarageOutOfSaveGarage(CGarage *pGarage) {
  pGarage->Type = Type;
  pGarage->State = State;

  pGarage->Flags = Flags;
  pGarage->BaseX = BaseX;
  pGarage->BaseY = BaseY;
  pGarage->BaseZ = BaseZ;
  pGarage->Delta1X = Delta1X;
  pGarage->Delta1Y = Delta1Y;
  pGarage->Delta2X = Delta2X;
  pGarage->Delta2Y = Delta2Y;
  pGarage->CeilingZ = CeilingZ;
  pGarage->Delta1Length = Delta1Length;
  pGarage->Delta2Length = Delta2Length;
  pGarage->MinX = MinX;
  pGarage->MaxX = MaxX;
  pGarage->MinY = MinY;
  pGarage->MaxY = MaxY;
  pGarage->Openness = Openness;
  pGarage->TimeOfNextEvent = TimeOfNextEvent;
  pGarage->pCarToCollect = nullptr;
  strcpy(pGarage->Name, Name);
  pGarage->OriginalType = OriginalType;
}

#ifdef PLATFORM_3DS
static bool IsHideOutGarageClosedOnSave(UInt8 type) {
  switch (type) {
  case CGarage::GARAGE_HIDEOUT_ONE:
  case CGarage::GARAGE_HIDEOUT_TWO:
  case CGarage::GARAGE_HIDEOUT_THREE:
  case CGarage::GARAGE_HIDEOUT_FOUR:
  case CGarage::GARAGE_HIDEOUT_FIVE:
  case CGarage::GARAGE_HIDEOUT_SIX:
  case CGarage::GARAGE_HIDEOUT_SEVEN:
  case CGarage::GARAGE_HIDEOUT_EIGHT:
  case CGarage::GARAGE_HIDEOUT_NINE:
  case CGarage::GARAGE_HIDEOUT_TEN:
  case CGarage::GARAGE_HIDEOUT_ELEVEN:
  case CGarage::GARAGE_HIDEOUT_TWELVE:
  case CGarage::GARAGE_HIDEOUT_THIRTEEN:
  case CGarage::GARAGE_HIDEOUT_FOURTEEN:
  case CGarage::GARAGE_HIDEOUT_FIFTEEN:
  case CGarage::GARAGE_HIDEOUT_SIXTEEN:
  case CGarage::GARAGE_HIDEOUT_EIGHTEEN:
    return true;
  default:
    return false;
  }
}

// Mirror StoreAndRemoveCarsForThisHideOut without modifying live garages or vehicles.
static void SnapshotStoredCarForOpenHideOut(CGarage &garage, Int32 targetSlot,
                                            CStoredCar *pOut) {
  memset(pOut, 0, sizeof(*pOut));
  Int32 found = 0;
  CVehiclePool &pool = CPools::GetVehiclePool();
  int32 i = pool.GetSize();
  while (i--) {
    CVehicle *pVehicle = pool.GetSlot(i);
    if (!pVehicle || !garage.IsPointInsideGarage(pVehicle->GetPosition()))
      continue;
    if (pVehicle->GetVehicleCreatedBy() == MISSION_VEHICLE)
      continue;
    if (garage.EntityHasASphereWayOutsideGarage(
            pVehicle, GARAGE_STORE_CAR_SPHERE_MARGIN))
      continue;
    if (found == targetSlot) {
      pOut->StoreCar(pVehicle);
      return;
    }
    found++;
  }
}
#endif

bool CGarages::Save() {
  Int32 C, G, Garage;
  CSaveGarage SaveGarage;

#ifdef PLATFORM_3DS
  const bool savingMissionRetry = CGenericGameStorage::IsSavingMissionRetry();
  Int8 openHideoutForSafehouse[NUM_SAFEHOUSES];
  if (savingMissionRetry) {
    memset(openHideoutForSafehouse, -1, sizeof(openHideoutForSafehouse));
    const UInt32 garageCount =
        NumGarages < (UInt32)MAX_NUM_GARAGES ? NumGarages
                                             : (UInt32)MAX_NUM_GARAGES;
    for (UInt32 index = 0; index < garageCount; index++) {
      if (IsHideOutGarageClosedOnSave(aGarages[index].Type) &&
          aGarages[index].GetState() != CGarage::GSTATE_CLOSED) {
        const Int32 shIndex =
            FindSafeHouseIndexForGarageType(aGarages[index].Type);
        if (shIndex >= 0 && shIndex < NUM_SAFEHOUSES)
          openHideoutForSafehouse[shIndex] = (Int8)index;
      }
    }
  } else {
    CloseHideOutGaragesBeforeSave();
  }
#else
  CloseHideOutGaragesBeforeSave();
#endif

  CGenericGameStorage::SaveDataToWorkBuffer(&NumGarages, sizeof(NumGarages));
  CGenericGameStorage::SaveDataToWorkBuffer(&BombsAreFree,
                                            sizeof(BombsAreFree));
  CGenericGameStorage::SaveDataToWorkBuffer(&RespraysAreFree,
                                            sizeof(RespraysAreFree));
  CGenericGameStorage::SaveDataToWorkBuffer(&NoResprays, sizeof(NoResprays));
  CGenericGameStorage::SaveDataToWorkBuffer(&CarsCollected,
                                            sizeof(CarsCollected));
  CGenericGameStorage::SaveDataToWorkBuffer(&BankVansCollected,
                                            sizeof(BankVansCollected));
  CGenericGameStorage::SaveDataToWorkBuffer(&PoliceCarsCollected,
                                            sizeof(PoliceCarsCollected));
  for (C = 0; C < NUM_CAR_TYPES_COLLECTED; C++)
    CGenericGameStorage::SaveDataToWorkBuffer(&CarTypesCollected[C],
                                              sizeof(CarTypesCollected[C]));
  CGenericGameStorage::SaveDataToWorkBuffer(&LastTimeHelpMessage,
                                            sizeof(LastTimeHelpMessage));

  for (C = 0; C < MAX_STORED_CARS_IN_SAFEHOUSE; C++) {
    for (G = 0; G < NUM_SAFEHOUSES; G++) {
#ifdef PLATFORM_3DS
      if (savingMissionRetry && openHideoutForSafehouse[G] >= 0) {
        CStoredCar scratchCar;
        SnapshotStoredCarForOpenHideOut(
            aGarages[openHideoutForSafehouse[G]], C, &scratchCar);
        CGenericGameStorage::SaveDataToWorkBuffer(&scratchCar,
                                                  sizeof(CStoredCar));
      } else {
        CGenericGameStorage::SaveDataToWorkBuffer(&aCarsInSafeHouse[G][C],
                                                  sizeof(CStoredCar));
      }
#else
      CGenericGameStorage::SaveDataToWorkBuffer(&aCarsInSafeHouse[G][C],
                                                sizeof(CStoredCar));
#endif
    }
  }

  for (Garage = 0; (UInt32)Garage < NumGarages; Garage++) {
    memset(
        (void *)&SaveGarage, 0,
        sizeof(SaveGarage)); // not PC's: no stack contents in the file (#5752)
    SaveGarage.CopyGarageIntoSaveGarage(&aGarages[Garage]);
#ifdef PLATFORM_3DS
    if (savingMissionRetry &&
        IsHideOutGarageClosedOnSave(aGarages[Garage].Type) &&
        aGarages[Garage].GetState() != CGarage::GSTATE_CLOSED) {
      SaveGarage.State = CGarage::GSTATE_CLOSED;
      SaveGarage.Openness = 0.0f;
      if (SaveGarage.Flags.bRotatyDoor)
        SaveGarage.Flags.bShouldDoorsHaveCollision = true;
    }
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&SaveGarage, sizeof(SaveGarage));
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumGarages, 4);
  SAVED_SIZE(BombsAreFree, 1);
  SAVED_SIZE(RespraysAreFree, 1);
  SAVED_SIZE(NoResprays, 1);
  SAVED_SIZE(CarsCollected, 4);
  SAVED_SIZE(BankVansCollected, 4);
  SAVED_SIZE(PoliceCarsCollected, 4);
  SAVED_SIZE(CarTypesCollected[0], 4);
  SAVED_SIZE(LastTimeHelpMessage, 4);
  SAVED_SIZE(SaveGarage, 80);

  return true;
}

bool CGarages::Load() {
  Int32 C, G, Garage;
  CSaveGarage SaveGarage;

  CloseHideOutGaragesBeforeSave();

  // A memory-safety fix of PC's own code (#4427, saveA): NumGarages from the
  // save sized the loop with no test, so a broken or edited save (the checksum
  // is a plain sum) wrote past aGarages. A count past the array fails the load,
  // as a read error does; PC's own saves never have one
  {
    UInt32 SavedNumGarages;
    SAVED_SIZE(SavedNumGarages, 4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumGarages,
                                                sizeof(SavedNumGarages));
    if (SavedNumGarages > MAX_NUM_GARAGES) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    NumGarages = SavedNumGarages;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&BombsAreFree,
                                              sizeof(BombsAreFree));
  CGenericGameStorage::LoadDataFromWorkBuffer(&RespraysAreFree,
                                              sizeof(RespraysAreFree));
  CGenericGameStorage::LoadDataFromWorkBuffer(&NoResprays, sizeof(NoResprays));
  CGenericGameStorage::LoadDataFromWorkBuffer(&CarsCollected,
                                              sizeof(CarsCollected));
  CGenericGameStorage::LoadDataFromWorkBuffer(&BankVansCollected,
                                              sizeof(BankVansCollected));
  CGenericGameStorage::LoadDataFromWorkBuffer(&PoliceCarsCollected,
                                              sizeof(PoliceCarsCollected));
  for (C = 0; C < NUM_CAR_TYPES_COLLECTED; C++)
    CGenericGameStorage::LoadDataFromWorkBuffer(&CarTypesCollected[C],
                                                sizeof(CarTypesCollected[C]));
  CGenericGameStorage::LoadDataFromWorkBuffer(&LastTimeHelpMessage,
                                              sizeof(LastTimeHelpMessage));

  for (C = 0; C < MAX_STORED_CARS_IN_SAFEHOUSE; C++) {
    for (G = 0; G < NUM_SAFEHOUSES; G++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(&aCarsInSafeHouse[G][C],
                                                  sizeof(CStoredCar));
    }
  }

  for (Garage = 0; (UInt32)Garage < NumGarages; Garage++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&SaveGarage,
                                                sizeof(SaveGarage));
    SaveGarage.CopyGarageOutOfSaveGarage(&aGarages[Garage]);
  }

  MessageStartTime = MessageEndTime = 0;
  bCamShouldBeOutside = false;

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(BombsAreFree, 1);
  SAVED_SIZE(RespraysAreFree, 1);
  SAVED_SIZE(NoResprays, 1);
  SAVED_SIZE(CarsCollected, 4);
  SAVED_SIZE(BankVansCollected, 4);
  SAVED_SIZE(PoliceCarsCollected, 4);
  SAVED_SIZE(CarTypesCollected[0], 4);
  SAVED_SIZE(LastTimeHelpMessage, 4);
  SAVED_SIZE(SaveGarage, 80);

  return true;
}

// unlike Android's, no data fences, no mission script or its area, no streamed
// scripts, no script resources and no odd job state, and the global variables
// go in 51200-byte pieces
void CTheScripts::Save() {
  Int32 NumberOfBytesForGlobalVariables, NumberOfActiveScripts;
  UInt32 loop, EntType, BuildingIndex, EntityIndex;
  UInt8 *pTempProgramCounter;
  CRunningScript *pCurrActiveScript;
  UInt32 StackPointer;
  UInt16 ScriptIndex;

  Int32 ScriptSpaceIndex, BytesToSave;

  // main.scm opens with a jump over the global variables: its target, after the
  // 2-byte command and the 1-byte argument type, is their size
  pTempProgramCounter = &ScriptSpace[3];
  NumberOfBytesForGlobalVariables = ReadInt32FromScript(pTempProgramCounter);
  CGenericGameStorage::SaveDataToWorkBuffer(
      &NumberOfBytesForGlobalVariables,
      sizeof(NumberOfBytesForGlobalVariables));

  ScriptSpaceIndex = 0;
  BytesToSave = NumberOfBytesForGlobalVariables;
  while (BytesToSave > SAVE_WORK_BUFFER_SIZE) {
    CGenericGameStorage::SaveDataToWorkBuffer(&ScriptSpace[ScriptSpaceIndex],
                                              SAVE_WORK_BUFFER_SIZE);
    ScriptSpaceIndex += SAVE_WORK_BUFFER_SIZE;
    BytesToSave -= SAVE_WORK_BUFFER_SIZE;
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&ScriptSpace[ScriptSpaceIndex],
                                            BytesToSave);

  for (loop = 0; loop < NUM_SCRIPT_BRAINS; loop++) {
    // #5949: with the PS2 asset set, an object brain's model as PC's; one PC's
    // map hasn't keeps the PS2's in the save's record
    script_brain_struct brain = ScriptsForBrains.ScriptBrainArray[loop];
#ifndef PLATFORM_3DS
    if (SaveTranslation::Active() &&
        brain.TypeOfBrain == CScriptsForBrains::OBJECT_STREAMED &&
        brain.StreamedScriptIndex >= 0) {
      int16 model = brain.RandomPedData.PedModelOrPedGeneratorIndex;
      int32 pcModel = SaveTranslation::ModelToPc(model);
      if (pcModel < 0) {
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_SCRIPTS,
                              SaveExtension::BRAIN, (int32)loop, &model,
                              sizeof(model));
        SaveTranslation::Skipped("object brain model", model);
      } else {
        brain.RandomPedData.PedModelOrPedGeneratorIndex = (int16)pcModel;
      }
    }
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&brain,
                                              sizeof(script_brain_struct));
  }

  CGenericGameStorage::SaveDataToWorkBuffer(&OnAMissionFlag,
                                            sizeof(OnAMissionFlag));
  CGenericGameStorage::SaveDataToWorkBuffer(&LastMissionPassedTime,
                                            sizeof(LastMissionPassedTime));

  // the swapped buildings and the invisible entities as a code (SAVED_ENTITY_*:
  // the script's own, not ENTITY_TYPE_*) and their pool index + 1 (0 for none)
  for (loop = 0; loop < NUM_BUILDING_SWAPS; loop++) {
    if (BuildingSwapArray[loop].pBuilding) {
      EntType = SAVED_ENTITY_BUILDING;
      BuildingIndex = CPools::GetBuildingPool().GetJustIndex_NoFreeAssert(
                          BuildingSwapArray[loop].pBuilding) +
                      1;
    } else {
      EntType = SAVED_ENTITY_NONE;
      BuildingIndex = 0;
    }
    Int32 NewModelIndex = BuildingSwapArray[loop].NewModelIndex;
    Int32 OldModelIndex = BuildingSwapArray[loop].OldModelIndex;
#ifndef PLATFORM_3DS
    // #5949: with the PS2 asset set, the building as PC's (by its model and
    // place) and the models as PC's; a swap PC's map has no equal for is none
    // in PC's form and kept in the save's record
    if (SaveTranslation::Active() && EntType == SAVED_ENTITY_BUILDING) {
      Int32 building = SaveTranslation::BuildingToPc((Int32)BuildingIndex - 1);
      Int32 newModel = SaveTranslation::ModelToPc(NewModelIndex);
      Int32 oldModel = SaveTranslation::ModelToPc(OldModelIndex);
      if (building < 0 || newModel < 0 || oldModel < 0) {
        Int32 kept[4] = {(Int32)EntType, (Int32)BuildingIndex, NewModelIndex,
                         OldModelIndex};
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_SCRIPTS,
                              SaveExtension::SWAP, (int32)loop, kept,
                              sizeof(kept));
        SaveTranslation::Skipped("building swap", (int32)BuildingIndex - 1);
        EntType = SAVED_ENTITY_NONE;
        BuildingIndex = 0;
      } else {
        BuildingIndex = (UInt32)building + 1;
        NewModelIndex = newModel;
        OldModelIndex = oldModel;
      }
    }
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::SaveDataToWorkBuffer(&BuildingIndex,
                                              sizeof(BuildingIndex));
    CGenericGameStorage::SaveDataToWorkBuffer(&NewModelIndex, sizeof(Int32));
    CGenericGameStorage::SaveDataToWorkBuffer(&OldModelIndex, sizeof(Int32));
  }

  for (loop = 0; loop < NUM_INVISIBILITY_SETTINGS; loop++) {
    if (InvisibilitySettingArray[loop].pEntity) {
      if (InvisibilitySettingArray[loop].pEntity->GetIsTypeBuilding()) {
        EntType = SAVED_ENTITY_BUILDING;
        EntityIndex = CPools::GetBuildingPool().GetJustIndex_NoFreeAssert(
                          (CBuilding *)InvisibilitySettingArray[loop].pEntity) +
                      1;
      } else if (InvisibilitySettingArray[loop].pEntity->GetIsTypeObject()) {
        EntType = SAVED_ENTITY_OBJECT;
        EntityIndex = CPools::GetObjectPool().GetJustIndex_NoFreeAssert(
                          (CObject *)InvisibilitySettingArray[loop].pEntity) +
                      1;
      } else if (InvisibilitySettingArray[loop].pEntity->GetIsTypeDummy()) {
        EntType = SAVED_ENTITY_DUMMY;
        EntityIndex = CPools::GetDummyPool().GetJustIndex_NoFreeAssert(
                          (CDummy *)InvisibilitySettingArray[loop].pEntity) +
                      1;
      }
    } else {
      EntType = SAVED_ENTITY_NONE;
      EntityIndex = 0;
    }
#ifndef PLATFORM_3DS
    // #5949: with the PS2 asset set, a building or a dummy as PC's (by its
    // model and place); one PC's map has no equal for is none in PC's form and
    // kept in the save's record
    if (SaveTranslation::Active() &&
        (EntType == SAVED_ENTITY_BUILDING || EntType == SAVED_ENTITY_DUMMY)) {
      Int32 index = EntType == SAVED_ENTITY_BUILDING
                        ? SaveTranslation::BuildingToPc((Int32)EntityIndex - 1)
                        : SaveTranslation::DummyToPc((Int32)EntityIndex - 1);
      if (index < 0) {
        Int32 kept[2] = {(Int32)EntType, (Int32)EntityIndex};
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_SCRIPTS,
                              SaveExtension::INVISIBLE, (int32)loop, kept,
                              sizeof(kept));
        SaveTranslation::Skipped("invisible entity", (int32)EntityIndex - 1);
        EntType = SAVED_ENTITY_NONE;
        EntityIndex = 0;
      } else {
        EntityIndex = (UInt32)index + 1;
      }
    }
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::SaveDataToWorkBuffer(&EntityIndex,
                                              sizeof(EntityIndex));
  }

  for (loop = 0; loop < NUM_VEHICLE_MODELS_BLOCKED_BY_SCRIPT; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(
        &VehicleModelsBlockedByScript[loop], sizeof(Int32));

  for (loop = 0; loop < NUM_CONNECT_LODS_OBJECTS; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(&ScriptConnectLodsObjects[loop],
                                              sizeof(connect_lods_objects));

  for (loop = 0; loop < NUM_ATTACHED_ANIM_GROUPS; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(
        &ScriptAttachedAnimGroups[loop], sizeof(anim_group_attached_to_char));

  CGenericGameStorage::SaveDataToWorkBuffer(&bUsingAMultiScriptFile,
                                            sizeof(bUsingAMultiScriptFile));
  CGenericGameStorage::SaveDataToWorkBuffer(&bPlayerHasMetDebbieHarry,
                                            sizeof(bPlayerHasMetDebbieHarry));
  CGenericGameStorage::SaveDataToWorkBuffer(&MainScriptSize,
                                            sizeof(MainScriptSize));
  CGenericGameStorage::SaveDataToWorkBuffer(&LargestMissionScriptSize,
                                            sizeof(LargestMissionScriptSize));
  CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfMissionScripts,
                                            sizeof(NumberOfMissionScripts));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &NumberOfExclusiveMissionScripts,
      sizeof(NumberOfExclusiveMissionScripts));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &LargestNumberOfMissionScriptLocalVariables,
      sizeof(LargestNumberOfMissionScriptLocalVariables));

  NumberOfActiveScripts = 0;
  pCurrActiveScript = pActiveScripts;
  while (pCurrActiveScript) {
    if (!pCurrActiveScript->bIsThisAStreamedScript &&
        pCurrActiveScript->ScriptBrainType == -1)
      NumberOfActiveScripts++;
    pCurrActiveScript = pCurrActiveScript->pNext;
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfActiveScripts,
                                            sizeof(NumberOfActiveScripts));

  // the scripts are saved from the last one back, so that loading them in order
  // rebuilds the list
  pCurrActiveScript = pActiveScripts;
  while (pCurrActiveScript->pNext)
    pCurrActiveScript = pCurrActiveScript->pNext;

  while (pCurrActiveScript) {
    if (!pCurrActiveScript->bIsThisAStreamedScript &&
        pCurrActiveScript->ScriptBrainType == -1) {
      ScriptIndex = GetScriptIndexFromPointer(pCurrActiveScript);
      CGenericGameStorage::SaveDataToWorkBuffer(&ScriptIndex,
                                                sizeof(ScriptIndex));
      {
        // PC's 32-bit CRunningScript (Arch64Serialize.h, #4421): its script
        // pointers as PC's addresses
        CRunningScriptSerialize Serialized;
        memset(&Serialized, 0, sizeof(Serialized));
        memcpy(Serialized.ScriptName, pCurrActiveScript->ScriptName,
               SCRIPT_TEXT_LABEL_LENGTH);
        Serialized.BaseAddressOfThisScript =
            ScriptPointerToPC(pCurrActiveScript->BaseAddressOfThisScript,
                              ScriptSpace, sizeof(ScriptSpace));
        // the main section's addresses as 1.0's main.scm has them (#5954,
        // script.h's MainScriptCodeDelta): the PC, the GOSUB returns, and the
        // cutscene skip below; the base address is the script space's start
        // (or the mission area's), which doesn't move
        Serialized.PCPointer = ScriptPointerToPC(
            LoadedScriptPointerToSaved(pCurrActiveScript->PCPointer),
            ScriptSpace, sizeof(ScriptSpace));
        for (loop = 0; loop < MAX_STACK_DEPTH; loop++)
          Serialized.PCStack[loop] = ScriptPointerToPC(
              LoadedScriptPointerToSaved(pCurrActiveScript->PCStack[loop]),
              ScriptSpace, sizeof(ScriptSpace));
        memcpy(&Serialized.StackDepth, &pCurrActiveScript->StackDepth,
               sizeof(CRunningScriptSerialize) -
                   offsetof(CRunningScriptSerialize, StackDepth));
        // UpdatePC's offset: from the script space's start when positive
        if (Serialized.EndOfScriptedCutscenePC > 0)
          Serialized.EndOfScriptedCutscenePC = (Int32)LoadedScriptOffsetToSaved(
              (UInt32)Serialized.EndOfScriptedCutscenePC);
        CGenericGameStorage::SaveDataToWorkBuffer(&Serialized,
                                                  sizeof(Serialized));
      }

      // offsets into ScriptSpace, which PC saves as 32 bits: the casts are to
      // the difference's own type on PC (ptrdiff_t is int there), so a 64-bit
      // port narrows it on purpose (#4468)
      StackPointer = (Int32)LoadedScriptOffsetToSaved(
          (UInt32)(pCurrActiveScript->PCPointer - ScriptSpace));
      CGenericGameStorage::SaveDataToWorkBuffer(&StackPointer,
                                                sizeof(StackPointer));
      for (loop = 0; loop < MAX_STACK_DEPTH; loop++) {
        if (pCurrActiveScript->PCStack[loop] == nullptr)
          StackPointer = 0;
        else
          StackPointer = (Int32)LoadedScriptOffsetToSaved(
              (UInt32)(pCurrActiveScript->PCStack[loop] - ScriptSpace));
        CGenericGameStorage::SaveDataToWorkBuffer(&StackPointer,
                                                  sizeof(StackPointer));
      }
    }
    pCurrActiveScript = pCurrActiveScript->pPrevious;
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumberOfBytesForGlobalVariables, 4);
  SAVED_SIZE(OnAMissionFlag, 4);
  SAVED_SIZE(LastMissionPassedTime, 4);
  SAVED_SIZE(EntType, 4);
  SAVED_SIZE(BuildingIndex, 4);
  SAVED_SIZE(EntityIndex, 4);
  SAVED_SIZE(bUsingAMultiScriptFile, 1);
  SAVED_SIZE(bPlayerHasMetDebbieHarry, 1);
  SAVED_SIZE(MainScriptSize, 4);
  SAVED_SIZE(LargestMissionScriptSize, 4);
  SAVED_SIZE(NumberOfMissionScripts, 2);
  SAVED_SIZE(NumberOfExclusiveMissionScripts, 2);
  SAVED_SIZE(LargestNumberOfMissionScriptLocalVariables, 4);
  SAVED_SIZE(NumberOfActiveScripts, 4);
  SAVED_SIZE(ScriptIndex, 2);
  SAVED_SIZE(StackPointer, 4);
}

// unlike Android's, no script globals cleared, no data fences, no mission
// script, area or streamed scripts, no script resources and no odd job state,
// and the global variables come in 51200-byte pieces. The invisible entities
// are found again and hidden
void CTheScripts::Load() {
  Int32 NumberOfBytesForGlobalVariables, NumberOfActiveScripts;
  UInt32 loop, EntType, BuildingIndex, EntityIndex, loop2;
#ifndef PLATFORM_3DS
  Int16 TempInt16;
  Int32 TempInt32;
#else
  building_swap_struct PendingBuildingSwaps[NUM_BUILDING_SWAPS];
  invisibility_setting_struct
      PendingInvisibilitySettings[NUM_INVISIBILITY_SETTINGS];
  anim_group_attached_to_char
      PendingAttachedAnimGroups[NUM_ATTACHED_ANIM_GROUPS];
  memset(PendingBuildingSwaps, 0, sizeof(PendingBuildingSwaps));
  memset(PendingInvisibilitySettings, 0, sizeof(PendingInvisibilitySettings));
  memset(PendingAttachedAnimGroups, 0, sizeof(PendingAttachedAnimGroups));
#endif
  CRunningScript *pNewScript;
  CRunningScript *pTempNext, *pTempPrevious;
  UInt32 StackPointer;
  UInt16 ScriptIndex;
  Int32 ScriptSpaceIndex, BytesToLoad;

#ifdef PLATFORM_3DS
  const uint8 TargetMissionPack = CGame::bMissionPackGame;
  const int PrecheckResult =
      PortPrecheckActiveBlockScriptsHeader(TargetMissionPack);
  if (PrecheckResult == PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  if (PrecheckResult == PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  if (PrecheckResult == PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  // Abort before Init so a missing pack never falls through to base main.scm.
  if (TargetMissionPack != 0 &&
      !FrontEndMenuManager.CheckMissionPackValidMenu()) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
#endif

  Init();

#ifdef PLATFORM_3DS
  if (TargetMissionPack != 0 && CGame::bMissionPackGame != TargetMissionPack) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
  if (MainScriptSize == 0) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
#endif

  CGenericGameStorage::LoadDataFromWorkBuffer(
      &NumberOfBytesForGlobalVariables,
      sizeof(NumberOfBytesForGlobalVariables));
#ifdef PLATFORM_3DS
  if (CGenericGameStorage::GetStorageFailed())
    return;
  if (MainScriptSize > 0 &&
      NumberOfBytesForGlobalVariables != GetExpectedGlobalVariablesSize()) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }
#endif
  // A memory-safety fix of PC's own code (#4427, saveA): PC takes every count,
  // index and offset of this block from the save as it is. A broken or edited
  // save (the checksum is a plain sum anyone can make again) wrote past the
  // script space, picked script slots and pool slots past their arrays, and
  // left scripts' PCs outside the script space. A value no game could have
  // saved fails the load, as a read error does: the globals' size past
  // main.scm's
  if (NumberOfBytesForGlobalVariables < 0 ||
      (UInt32)NumberOfBytesForGlobalVariables > MainScriptSize) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }

  ScriptSpaceIndex = 0;
  BytesToLoad = NumberOfBytesForGlobalVariables;
  while (BytesToLoad > SAVE_WORK_BUFFER_SIZE) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&ScriptSpace[ScriptSpaceIndex],
                                                SAVE_WORK_BUFFER_SIZE);
    ScriptSpaceIndex += SAVE_WORK_BUFFER_SIZE;
    BytesToLoad -= SAVE_WORK_BUFFER_SIZE;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&ScriptSpace[ScriptSpaceIndex],
                                              BytesToLoad);

  for (loop = 0; loop < NUM_SCRIPT_BRAINS; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &ScriptsForBrains.ScriptBrainArray[loop], sizeof(script_brain_struct));
#ifndef PLATFORM_3DS
    // #5949: with the PS2 asset set, an object brain's model as the running
    // game's, or the one the save's record kept
    script_brain_struct &brain = ScriptsForBrains.ScriptBrainArray[loop];
    if (SaveTranslation::Active() &&
        brain.TypeOfBrain == CScriptsForBrains::OBJECT_STREAMED &&
        brain.StreamedScriptIndex >= 0) {
      const SaveExtensionEntry *pKept =
          SaveTranslation::Kept(CGenericGameStorage::BLOCK_SCRIPTS,
                                SaveExtension::BRAIN, (int32)loop);
      int32 model = pKept && pKept->data.size() == sizeof(int16)
                        ? (int32) * (const int16 *)pKept->data.data()
                        : SaveTranslation::ModelFromPc(
                              brain.RandomPedData.PedModelOrPedGeneratorIndex);
      if (model < 0)
        SaveTranslation::Skipped(
            "object brain model",
            brain.RandomPedData.PedModelOrPedGeneratorIndex);
      brain.RandomPedData.PedModelOrPedGeneratorIndex = (int16)model;
    }
#endif
  }

  CGenericGameStorage::LoadDataFromWorkBuffer(&OnAMissionFlag,
                                              sizeof(OnAMissionFlag));
  CGenericGameStorage::LoadDataFromWorkBuffer(&LastMissionPassedTime,
                                              sizeof(LastMissionPassedTime));
  // $ONMISSION's offset: a global, so inside the globals just loaded
  if ((UInt32)NumberOfBytesForGlobalVariables < sizeof(Int32) ||
      OnAMissionFlag >
          (UInt32)NumberOfBytesForGlobalVariables - sizeof(Int32)) {
    OnAMissionFlag = 0;
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }

  for (loop = 0; loop < NUM_BUILDING_SWAPS; loop++) {
#ifdef PLATFORM_3DS
    EntType = SAVED_ENTITY_NONE;
    BuildingIndex = 0;
    PendingBuildingSwaps[loop].pBuilding = nullptr;
    PendingBuildingSwaps[loop].NewModelIndex = -1;
    PendingBuildingSwaps[loop].OldModelIndex = -1;
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::LoadDataFromWorkBuffer(&BuildingIndex,
                                                sizeof(BuildingIndex));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &PendingBuildingSwaps[loop].NewModelIndex, sizeof(Int32));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &PendingBuildingSwaps[loop].OldModelIndex, sizeof(Int32));

    switch (EntType) {
    case SAVED_ENTITY_NONE:
      PendingBuildingSwaps[loop].pBuilding = nullptr;
      break;
    case SAVED_ENTITY_UNUSED:
      BuildingIndex--;
      break;
    case SAVED_ENTITY_BUILDING:
      BuildingIndex--;
      if (BuildingIndex >= (UInt32)CPools::GetBuildingPool().GetSize() ||
          (UInt32)PendingBuildingSwaps[loop].NewModelIndex >= NUM_MODEL_INFOS ||
          (UInt32)PendingBuildingSwaps[loop].OldModelIndex >= NUM_MODEL_INFOS ||
          CModelInfo::GetModelInfo(PendingBuildingSwaps[loop].NewModelIndex) ==
              nullptr ||
          CModelInfo::GetModelInfo(PendingBuildingSwaps[loop].OldModelIndex) ==
              nullptr) {
        PendingBuildingSwaps[loop].pBuilding = nullptr;
        break;
      }
      PendingBuildingSwaps[loop].pBuilding =
          CPools::GetBuildingPool().GetSlot(BuildingIndex);
      break;
    }
#else
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::LoadDataFromWorkBuffer(&BuildingIndex,
                                                sizeof(BuildingIndex));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &BuildingSwapArray[loop].NewModelIndex, sizeof(Int32));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &BuildingSwapArray[loop].OldModelIndex, sizeof(Int32));

    // #5949: with the PS2 asset set, PC's building and models as the running
    // game's, or the swap the save's record kept
    if (SaveTranslation::Active()) {
      const SaveExtensionEntry *pKept = SaveTranslation::Kept(
          CGenericGameStorage::BLOCK_SCRIPTS, SaveExtension::SWAP, (int32)loop);
      if (pKept && pKept->data.size() == 4 * sizeof(Int32)) {
        const Int32 *pValues = (const Int32 *)pKept->data.data();
        EntType = (UInt32)pValues[0];
        BuildingIndex = (UInt32)pValues[1];
        BuildingSwapArray[loop].NewModelIndex = pValues[2];
        BuildingSwapArray[loop].OldModelIndex = pValues[3];
      } else if (EntType == SAVED_ENTITY_BUILDING) {
        Int32 building =
            SaveTranslation::BuildingFromPc((Int32)BuildingIndex - 1);
        Int32 newModel =
            SaveTranslation::ModelFromPc(BuildingSwapArray[loop].NewModelIndex);
        Int32 oldModel =
            SaveTranslation::ModelFromPc(BuildingSwapArray[loop].OldModelIndex);
        if (building < 0 || newModel < 0 || oldModel < 0) {
          SaveTranslation::Skipped("building swap", (Int32)BuildingIndex - 1);
          EntType = SAVED_ENTITY_NONE;
        } else {
          BuildingIndex = (UInt32)building + 1;
          BuildingSwapArray[loop].NewModelIndex = newModel;
          BuildingSwapArray[loop].OldModelIndex = oldModel;
        }
      }
    }

    // the codes CTheScripts::Save writes (SAVED_ENTITY_*)
    switch (EntType) {
    case SAVED_ENTITY_NONE:
      BuildingSwapArray[loop].pBuilding = nullptr;
      break;
    case SAVED_ENTITY_UNUSED:
      BuildingIndex--;
      break;
    case SAVED_ENTITY_BUILDING:
      BuildingIndex--;
      // a building past the pool, or a model the game doesn't have, is no swap
      if (BuildingIndex >= (UInt32)CPools::GetBuildingPool().GetSize() ||
          (UInt32)BuildingSwapArray[loop].NewModelIndex >= NUM_MODEL_INFOS ||
          (UInt32)BuildingSwapArray[loop].OldModelIndex >= NUM_MODEL_INFOS ||
          CModelInfo::GetModelInfo(BuildingSwapArray[loop].NewModelIndex) ==
              nullptr ||
          CModelInfo::GetModelInfo(BuildingSwapArray[loop].OldModelIndex) ==
              nullptr) {
        BuildingSwapArray[loop].pBuilding = nullptr;
        break;
      }
      BuildingSwapArray[loop].pBuilding =
          CPools::GetBuildingPool().GetSlot(BuildingIndex);
      break;
    }

    if (BuildingSwapArray[loop].pBuilding) {
      CBuilding *pBuilding = BuildingSwapArray[loop].pBuilding;
      CWorld::Remove(pBuilding);
      pBuilding->ReplaceWithNewModel(BuildingSwapArray[loop].NewModelIndex);
      CWorld::Add(pBuilding);
    }
#endif
  }

  for (loop = 0; loop < NUM_INVISIBILITY_SETTINGS; loop++) {
#ifdef PLATFORM_3DS
    EntType = SAVED_ENTITY_NONE;
    EntityIndex = 0;
    PendingInvisibilitySettings[loop].pEntity = nullptr;
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntityIndex,
                                                sizeof(EntityIndex));

    switch (EntType) {
    case SAVED_ENTITY_NONE:
      PendingInvisibilitySettings[loop].pEntity = nullptr;
      break;
    case SAVED_ENTITY_UNUSED:
      EntityIndex--;
      break;
    case SAVED_ENTITY_BUILDING:
      EntityIndex--;
      if (EntityIndex < (UInt32)CPools::GetBuildingPool().GetSize())
        PendingInvisibilitySettings[loop].pEntity =
            CPools::GetBuildingPool().GetSlot(EntityIndex);
      break;
    case SAVED_ENTITY_OBJECT:
      EntityIndex--;
      if (EntityIndex < (UInt32)CPools::GetObjectPool().GetSize())
        PendingInvisibilitySettings[loop].pEntity =
            CPools::GetObjectPool().GetSlot(EntityIndex);
      break;
    case SAVED_ENTITY_DUMMY:
      EntityIndex--;
      if (EntityIndex < (UInt32)CPools::GetDummyPool().GetSize())
        PendingInvisibilitySettings[loop].pEntity =
            CPools::GetDummyPool().GetSlot(EntityIndex);
      break;
    }
#else
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntType, sizeof(EntType));
    CGenericGameStorage::LoadDataFromWorkBuffer(&EntityIndex,
                                                sizeof(EntityIndex));

    // #5949: with the PS2 asset set, PC's building or dummy as the running
    // game's, or the one the save's record kept
    if (SaveTranslation::Active()) {
      const SaveExtensionEntry *pKept =
          SaveTranslation::Kept(CGenericGameStorage::BLOCK_SCRIPTS,
                                SaveExtension::INVISIBLE, (int32)loop);
      if (pKept && pKept->data.size() == 2 * sizeof(Int32)) {
        EntType = (UInt32)((const Int32 *)pKept->data.data())[0];
        EntityIndex = (UInt32)((const Int32 *)pKept->data.data())[1];
      } else if (EntType == SAVED_ENTITY_BUILDING ||
                 EntType == SAVED_ENTITY_DUMMY) {
        Int32 index =
            EntType == SAVED_ENTITY_BUILDING
                ? SaveTranslation::BuildingFromPc((Int32)EntityIndex - 1)
                : SaveTranslation::DummyFromPc((Int32)EntityIndex - 1);
        if (index < 0) {
          SaveTranslation::Skipped("invisible entity", (Int32)EntityIndex - 1);
          EntType = SAVED_ENTITY_NONE;
        } else {
          EntityIndex = (UInt32)index + 1;
        }
      }
    }

    // the codes CTheScripts::Save writes (SAVED_ENTITY_*)
    switch (EntType) {
    case SAVED_ENTITY_NONE:
      InvisibilitySettingArray[loop].pEntity = nullptr;
      break;
    case SAVED_ENTITY_UNUSED:
      EntityIndex--;
      break;
    case SAVED_ENTITY_BUILDING:
      EntityIndex--;
      // an entity past its pool is none
      if (EntityIndex >= (UInt32)CPools::GetBuildingPool().GetSize()) {
        InvisibilitySettingArray[loop].pEntity = nullptr;
        break;
      }
      InvisibilitySettingArray[loop].pEntity =
          CPools::GetBuildingPool().GetSlot(EntityIndex);
      break;
    case SAVED_ENTITY_OBJECT:
      EntityIndex--;
      if (EntityIndex >= (UInt32)CPools::GetObjectPool().GetSize()) {
        InvisibilitySettingArray[loop].pEntity = nullptr;
        break;
      }
      InvisibilitySettingArray[loop].pEntity =
          CPools::GetObjectPool().GetSlot(EntityIndex);
      break;
    case SAVED_ENTITY_DUMMY:
      EntityIndex--;
      if (EntityIndex >= (UInt32)CPools::GetDummyPool().GetSize()) {
        InvisibilitySettingArray[loop].pEntity = nullptr;
        break;
      }
      InvisibilitySettingArray[loop].pEntity =
          CPools::GetDummyPool().GetSlot(EntityIndex);
      break;
    }

    if (InvisibilitySettingArray[loop].pEntity) {
      InvisibilitySettingArray[loop].pEntity->m_nFlags.bIsVisible = false;
      InvisibilitySettingArray[loop].pEntity->m_nFlags.bUsesCollision = false;
    }
#endif
  }

  for (loop = 0; loop < NUM_VEHICLE_MODELS_BLOCKED_BY_SCRIPT; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &VehicleModelsBlockedByScript[loop], sizeof(Int32));

  for (loop = 0; loop < NUM_CONNECT_LODS_OBJECTS; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(&ScriptConnectLodsObjects[loop],
                                                sizeof(connect_lods_objects));

  for (loop = 0; loop < NUM_ATTACHED_ANIM_GROUPS; loop++) {
#ifdef PLATFORM_3DS
    PendingAttachedAnimGroups[loop].CharModelIndex = -1;
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &PendingAttachedAnimGroups[loop], sizeof(anim_group_attached_to_char));
    if (PendingAttachedAnimGroups[loop].CharModelIndex != -1 &&
        ((UInt32)PendingAttachedAnimGroups[loop].CharModelIndex >=
             NUM_MODEL_INFOS ||
         CModelInfo::GetModelInfo(
             PendingAttachedAnimGroups[loop].CharModelIndex) == nullptr ||
         memchr(PendingAttachedAnimGroups[loop].AnimGroupName, '\0',
                sizeof(PendingAttachedAnimGroups[loop].AnimGroupName)) ==
             nullptr))
      PendingAttachedAnimGroups[loop].CharModelIndex = -1;
#else
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &ScriptAttachedAnimGroups[loop], sizeof(anim_group_attached_to_char));
    // a model the game doesn't have, or a group name with no end, attaches
    // nothing
    if (ScriptAttachedAnimGroups[loop].CharModelIndex != -1 &&
        ((UInt32)ScriptAttachedAnimGroups[loop].CharModelIndex >=
             NUM_MODEL_INFOS ||
         CModelInfo::GetModelInfo(
             ScriptAttachedAnimGroups[loop].CharModelIndex) == nullptr ||
         memchr(ScriptAttachedAnimGroups[loop].AnimGroupName, '\0',
                sizeof(ScriptAttachedAnimGroups[loop].AnimGroupName)) ==
             nullptr))
      ScriptAttachedAnimGroups[loop].CharModelIndex = -1;
    if (ScriptAttachedAnimGroups[loop].CharModelIndex != -1)
      ScriptAttachAnimGroupToCharModel(
          ScriptAttachedAnimGroups[loop].CharModelIndex,
          ScriptAttachedAnimGroups[loop].AnimGroupName);
#endif
  }

  CGenericGameStorage::LoadDataFromWorkBuffer(&bUsingAMultiScriptFile,
                                              sizeof(bUsingAMultiScriptFile));
  CGenericGameStorage::LoadDataFromWorkBuffer(&bPlayerHasMetDebbieHarry,
                                              sizeof(bPlayerHasMetDebbieHarry));
#ifdef PLATFORM_3DS
  UInt32 SavedMainScriptSize = 0;
  UInt32 SavedLargestMissionScriptSize = 0;
  Int16 SavedNumberOfMissionScripts = 0;
  Int16 SavedNumberOfExclusiveMissionScripts = 0;
  UInt32 SavedLargestNumberOfMissionScriptLocalVariables = 0;
  CGenericGameStorage::LoadDataFromWorkBuffer(&SavedMainScriptSize,
                                              sizeof(SavedMainScriptSize));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &SavedLargestMissionScriptSize, sizeof(SavedLargestMissionScriptSize));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &SavedNumberOfMissionScripts, sizeof(SavedNumberOfMissionScripts));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &SavedNumberOfExclusiveMissionScripts,
      sizeof(SavedNumberOfExclusiveMissionScripts));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &SavedLargestNumberOfMissionScriptLocalVariables,
      sizeof(SavedLargestNumberOfMissionScriptLocalVariables));
  if (CGenericGameStorage::GetStorageFailed())
    return;
  if (MainScriptSize > 0 &&
      !MatchesLoadedScriptHeader(
          NumberOfBytesForGlobalVariables, SavedMainScriptSize,
          SavedLargestMissionScriptSize, SavedNumberOfMissionScripts,
          SavedNumberOfExclusiveMissionScripts,
          SavedLargestNumberOfMissionScriptLocalVariables)) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }

  // Apply deferred world and model mutations only after script header validation passes.
  for (loop = 0; loop < NUM_BUILDING_SWAPS; loop++) {
    BuildingSwapArray[loop] = PendingBuildingSwaps[loop];
    if (BuildingSwapArray[loop].pBuilding) {
      CBuilding *pBuilding = BuildingSwapArray[loop].pBuilding;
      CWorld::Remove(pBuilding);
      pBuilding->ReplaceWithNewModel(BuildingSwapArray[loop].NewModelIndex);
      CWorld::Add(pBuilding);
    }
  }
  for (loop = 0; loop < NUM_INVISIBILITY_SETTINGS; loop++) {
    InvisibilitySettingArray[loop] = PendingInvisibilitySettings[loop];
    if (InvisibilitySettingArray[loop].pEntity) {
      InvisibilitySettingArray[loop].pEntity->m_nFlags.bIsVisible = false;
      InvisibilitySettingArray[loop].pEntity->m_nFlags.bUsesCollision = false;
      if (InvisibilitySettingArray[loop].pEntity->GetIsTypeBuilding())
        CPhysical::PortInvalidateBuildingCollCache();
    }
  }
  for (loop = 0; loop < NUM_ATTACHED_ANIM_GROUPS; loop++) {
    ScriptAttachedAnimGroups[loop] = PendingAttachedAnimGroups[loop];
    if (ScriptAttachedAnimGroups[loop].CharModelIndex != -1)
      ScriptAttachAnimGroupToCharModel(
          ScriptAttachedAnimGroups[loop].CharModelIndex,
          ScriptAttachedAnimGroups[loop].AnimGroupName);
  }
#else
  // the script sizes stay those of the loaded script file
  CGenericGameStorage::LoadDataFromWorkBuffer(&TempInt32, sizeof(TempInt32));
  CGenericGameStorage::LoadDataFromWorkBuffer(&TempInt32, sizeof(TempInt32));
  CGenericGameStorage::LoadDataFromWorkBuffer(&TempInt16, sizeof(TempInt16));
  CGenericGameStorage::LoadDataFromWorkBuffer(&TempInt16, sizeof(TempInt16));
  CGenericGameStorage::LoadDataFromWorkBuffer(&TempInt32, sizeof(TempInt32));
#endif

  NumberOfActiveScripts = 0;
  CRunningScript *pCurrActiveScript = pActiveScripts;
  while (pCurrActiveScript) {
    pCurrActiveScript = pCurrActiveScript->pNext;
    NumberOfActiveScripts++;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&NumberOfActiveScripts,
                                              sizeof(NumberOfActiveScripts));
  // more scripts than there are
  if ((UInt32)NumberOfActiveScripts > NUM_SCRIPTS) {
    CGenericGameStorage::SetStorageFailed(true);
    return;
  }

  for (loop = 0; loop < (UInt32)NumberOfActiveScripts; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&ScriptIndex,
                                                sizeof(ScriptIndex));
    // a script past ScriptsArray, or one already started (StartNewScript then
    // finds no idle one: NULL)
    pNewScript = ScriptIndex < NUM_SCRIPTS
                     ? StartNewScript(nullptr, ScriptIndex)
                     : nullptr;
    if (pNewScript == nullptr) {
      CGenericGameStorage::SetStorageFailed(true);
      return;
    }

    pTempNext = pNewScript->pNext;
    pTempPrevious = pNewScript->pPrevious;
    {
      // PC's 32-bit CRunningScript (Arch64Serialize.h, #4421); PC and stack
      // come from the offsets below
      CRunningScriptSerialize Serialized;
      CGenericGameStorage::LoadDataFromWorkBuffer(&Serialized,
                                                  sizeof(Serialized));
      memcpy(pNewScript->ScriptName, Serialized.ScriptName,
             SCRIPT_TEXT_LABEL_LENGTH);
      pNewScript->BaseAddressOfThisScript = ScriptPointerFromPC(
          Serialized.BaseAddressOfThisScript, ScriptSpace, sizeof(ScriptSpace));
      memcpy(&pNewScript->StackDepth, &Serialized.StackDepth,
             sizeof(CRunningScriptSerialize) -
                 offsetof(CRunningScriptSerialize, StackDepth));
    }
    pNewScript->pNext = pTempNext;
    pNewScript->pPrevious = pTempPrevious;

    CGenericGameStorage::LoadDataFromWorkBuffer(&StackPointer,
                                                sizeof(StackPointer));
    // the PC and the GOSUB returns outside the script space, more returns than
    // the stack has, a base address (a mission's, for its jumps back) outside
    // it, or a cutscene's skip outside it (UpdatePC's offset, from the script
    // space or back from the base)
    if (StackPointer >= SIZE_SCRIPT_SPACE ||
        pNewScript->StackDepth > MAX_STACK_DEPTH ||
        pNewScript->EndOfScriptedCutscenePC <= -(Int32)SIZE_SCRIPT_SPACE ||
        pNewScript->EndOfScriptedCutscenePC >= (Int32)SIZE_SCRIPT_SPACE ||
        (pNewScript->BaseAddressOfThisScript != nullptr &&
         (pNewScript->BaseAddressOfThisScript < ScriptSpace ||
          pNewScript->BaseAddressOfThisScript >=
              ScriptSpace + SIZE_SCRIPT_SPACE))) {
      pNewScript->PCPointer = ScriptSpace;
      pNewScript->StackDepth = 0;
      pNewScript->BaseAddressOfThisScript = nullptr;
      pNewScript->EndOfScriptedCutscenePC = 0;
      CGenericGameStorage::SetStorageFailed(true);
      return;
    }
    // the main section's addresses, saved as 1.0's main.scm has them, as the
    // loaded one has them (#5954, script.h's MainScriptCodeDelta); positive
    // cutscene skips are from the script space's start
    StackPointer = SavedScriptOffsetToLoaded(StackPointer);
    if (pNewScript->EndOfScriptedCutscenePC > 0)
      pNewScript->EndOfScriptedCutscenePC = (Int32)SavedScriptOffsetToLoaded(
          (UInt32)pNewScript->EndOfScriptedCutscenePC);
    if (StackPointer >= SIZE_SCRIPT_SPACE ||
        pNewScript->EndOfScriptedCutscenePC >= (Int32)SIZE_SCRIPT_SPACE) {
      pNewScript->PCPointer = ScriptSpace;
      pNewScript->StackDepth = 0;
      pNewScript->EndOfScriptedCutscenePC = 0;
      CGenericGameStorage::SetStorageFailed(true);
      return;
    }
    pNewScript->PCPointer = ScriptSpace + StackPointer;
    for (loop2 = 0; loop2 < MAX_STACK_DEPTH; loop2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(&StackPointer,
                                                  sizeof(StackPointer));
      if (StackPointer >= SIZE_SCRIPT_SPACE) {
        pNewScript->StackDepth = 0;
        CGenericGameStorage::SetStorageFailed(true);
        return;
      }
      if (StackPointer == 0)
        pNewScript->PCStack[loop2] = nullptr;
      else {
        StackPointer = SavedScriptOffsetToLoaded(StackPointer);
        if (StackPointer >= SIZE_SCRIPT_SPACE) {
          pNewScript->StackDepth = 0;
          CGenericGameStorage::SetStorageFailed(true);
          return;
        }
        pNewScript->PCStack[loop2] = ScriptSpace + StackPointer;
      }
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumberOfBytesForGlobalVariables, 4);
  SAVED_SIZE(OnAMissionFlag, 4);
  SAVED_SIZE(LastMissionPassedTime, 4);
  SAVED_SIZE(EntType, 4);
  SAVED_SIZE(BuildingIndex, 4);
  SAVED_SIZE(EntityIndex, 4);
  SAVED_SIZE(bUsingAMultiScriptFile, 1);
  SAVED_SIZE(bPlayerHasMetDebbieHarry, 1);
#ifdef PLATFORM_3DS
  SAVED_SIZE(SavedMainScriptSize, 4);
  SAVED_SIZE(SavedLargestMissionScriptSize, 4);
  SAVED_SIZE(SavedNumberOfMissionScripts, 2);
  SAVED_SIZE(SavedNumberOfExclusiveMissionScripts, 2);
  SAVED_SIZE(SavedLargestNumberOfMissionScriptLocalVariables, 4);
#else
  SAVED_SIZE(TempInt32, 4);
  SAVED_SIZE(TempInt16, 2);
#endif
  SAVED_SIZE(NumberOfActiveScripts, 4);
  SAVED_SIZE(ScriptIndex, 2);
  SAVED_SIZE(StackPointer, 4);
}

// PC's ScriptConnectLodsFunction returns nothing, so there's no clearing of a
// pair it couldn't connect
void CTheScripts::DoScriptSetupAfterPoolsHaveLoaded() {
  UInt32 loop;

  for (loop = 0; loop < NUM_CONNECT_LODS_OBJECTS; loop++) {
    // A memory-safety fix of PC's own code (#4427, saveA): the pair's objects
    // are the save's handles, and ScriptConnectLodsFunction uses what GetAt
    // gives with no test. A handle past the pool, or of an object the pools'
    // block didn't make, connects nothing
    if (ScriptConnectLodsObjects[loop].Object1ID != -1 &&
        ScriptConnectLodsObjects[loop].Object2ID != -1 &&
        ScriptConnectLodsObjects[loop].Object1ID >= 0 &&
        ScriptConnectLodsObjects[loop].Object2ID >= 0 &&
        (ScriptConnectLodsObjects[loop].Object1ID >> POOL_INDEX_SHIFT) <
            CPools::GetObjectPool().GetSize() &&
        (ScriptConnectLodsObjects[loop].Object2ID >> POOL_INDEX_SHIFT) <
            CPools::GetObjectPool().GetSize() &&
        CPools::GetObjectPool().GetAt(
            ScriptConnectLodsObjects[loop].Object1ID) &&
        CPools::GetObjectPool().GetAt(ScriptConnectLodsObjects[loop].Object2ID))
      ScriptConnectLodsFunction(ScriptConnectLodsObjects[loop].Object1ID,
                                ScriptConnectLodsObjects[loop].Object2ID);
  }
}

bool CGameLogic::Save() {
  Int32 C;

  CGenericGameStorage::SaveDataToWorkBuffer(&NumAfterDeathStartPoints,
                                            sizeof(NumAfterDeathStartPoints));
  CGenericGameStorage::SaveDataToWorkBuffer(&bPenaltyForDeathApplies,
                                            sizeof(bPenaltyForDeathApplies));
  CGenericGameStorage::SaveDataToWorkBuffer(&bPenaltyForArrestApplies,
                                            sizeof(bPenaltyForArrestApplies));
  CGenericGameStorage::SaveDataToWorkBuffer(&GameState, sizeof(GameState));
  CGenericGameStorage::SaveDataToWorkBuffer(&TimeOfLastEvent,
                                            sizeof(TimeOfLastEvent));
  for (C = 0; C < NumAfterDeathStartPoints; C++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&AfterDeathStartPoints[C],
                                              sizeof(CVector));
    CGenericGameStorage::SaveDataToWorkBuffer(
        &AfterDeathStartPointOrientations[C],
        sizeof(AfterDeathStartPointOrientations[C]));
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumAfterDeathStartPoints, 4);
  SAVED_SIZE(bPenaltyForDeathApplies, 1);
  SAVED_SIZE(bPenaltyForArrestApplies, 1);
  SAVED_SIZE(GameState, 1);
  SAVED_SIZE(TimeOfLastEvent, 4);
  SAVED_SIZE(AfterDeathStartPointOrientations[0], 4);

  return true;
}

bool CGameLogic::Load() {
  Int32 C;

  // A memory-safety fix of PC's own code (#4427, saveA):
  // NumAfterDeathStartPoints from the save sized the loop with no test, so a
  // broken or edited save (the checksum is a plain sum) wrote past
  // AfterDeathStartPoints. A count past the array fails the load, as a read
  // error does; PC's own saves never have one
  {
    Int32 SavedNumAfterDeathStartPoints;
    SAVED_SIZE(SavedNumAfterDeathStartPoints,
               4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &SavedNumAfterDeathStartPoints, sizeof(SavedNumAfterDeathStartPoints));
    if ((UInt32)SavedNumAfterDeathStartPoints > MAX_AFTER_DEATH_START_POINTS) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    NumAfterDeathStartPoints = SavedNumAfterDeathStartPoints;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&bPenaltyForDeathApplies,
                                              sizeof(bPenaltyForDeathApplies));
  CGenericGameStorage::LoadDataFromWorkBuffer(&bPenaltyForArrestApplies,
                                              sizeof(bPenaltyForArrestApplies));
  CGenericGameStorage::LoadDataFromWorkBuffer(&GameState, sizeof(GameState));
  CGenericGameStorage::LoadDataFromWorkBuffer(&TimeOfLastEvent,
                                              sizeof(TimeOfLastEvent));
  for (C = 0; C < NumAfterDeathStartPoints; C++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&AfterDeathStartPoints[C],
                                                sizeof(CVector));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &AfterDeathStartPointOrientations[C],
        sizeof(AfterDeathStartPointOrientations[C]));
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(bPenaltyForDeathApplies, 1);
  SAVED_SIZE(bPenaltyForArrestApplies, 1);
  SAVED_SIZE(GameState, 1);
  SAVED_SIZE(TimeOfLastEvent, 4);
  SAVED_SIZE(AfterDeathStartPointOrientations[0], 4);

  return true;
}

bool CPathFind::Save() {
  CGenericGameStorage::SaveDataToWorkBuffer(&NumNodeSwitches,
                                            sizeof(NumNodeSwitches));
  for (Int32 C = 0; C < NumNodeSwitches; C++)
    CGenericGameStorage::SaveDataToWorkBuffer(&NodeSwitches[C],
                                              sizeof(CNodesSwitchedOnOrOff));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumNodeSwitches, 4);

  return true;
}

bool CPathFind::Load() {
  // A memory-safety fix of PC's own code (#4427, saveA): NumNodeSwitches from
  // the save sized the loop with no test, so a broken or edited save (the
  // checksum is a plain sum) wrote past NodeSwitches. A count past the array
  // fails the load, as a read error does; PC's own saves never have one
  {
    Int32 SavedNumNodeSwitches;
    SAVED_SIZE(SavedNumNodeSwitches, 4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumNodeSwitches,
                                                sizeof(SavedNumNodeSwitches));
    if ((UInt32)SavedNumNodeSwitches > MAX_NUM_NODE_SWITCHES) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    NumNodeSwitches = SavedNumNodeSwitches;
  }
  for (Int32 C = 0; C < NumNodeSwitches; C++)
    CGenericGameStorage::LoadDataFromWorkBuffer(&NodeSwitches[C],
                                                sizeof(CNodesSwitchedOnOrOff));
  return true;
}

bool CPickups::Save() {
  Int32 Pickup;
  UInt16 loop;

  for (Pickup = 0; Pickup < NUMPICKUPS; Pickup++) {
    // PC's 32-bit CPickup (Arch64Serialize.h, #4421): the object pointer as
    // whether there is one
    CPickupSerialize Serialized;
    memset(
        &Serialized, 0,
        sizeof(Serialized)); // not PC's: no stack contents in the file (#5752)
    Serialized.CurrentValue = aPickUps[Pickup].CurrentValue;
    Serialized.pObject = aPickUps[Pickup].pObject != nullptr;
    memcpy(&Serialized.MonetaryValue, &aPickUps[Pickup].MonetaryValue,
           sizeof(CPickupSerialize) -
               offsetof(CPickupSerialize, MonetaryValue));
#ifndef PLATFORM_3DS
    // #5949: with the PS2 asset set, the model as PC's; a pickup of a model
    // PC's map hasn't is none in PC's form and kept in the save's record
    if (SaveTranslation::Active() && Serialized.Type != PICKUP_NONE) {
      int32 model = SaveTranslation::ModelToPc(Serialized.MI);
      if (model < 0) {
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_PICKUPS,
                              SaveExtension::PICKUP, Pickup, &Serialized,
                              sizeof(Serialized));
        SaveTranslation::Skipped("pickup model", Serialized.MI);
        memset(&Serialized, 0, sizeof(Serialized));
        Serialized.Type = PICKUP_NONE;
      } else {
        Serialized.MI = (UInt16)model;
      }
    }
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&Serialized, sizeof(Serialized));
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&CollectedPickUpIndex,
                                            sizeof(CollectedPickUpIndex));
  CGenericGameStorage::SaveDataToWorkBuffer(&DisplayHelpMessage,
                                            sizeof(DisplayHelpMessage));
  for (loop = 0; loop < NUMCOLLECTEDPICKUPS; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(&aPickUpsCollected[loop],
                                              sizeof(aPickUpsCollected[loop]));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(CollectedPickUpIndex, 2);
  SAVED_SIZE(DisplayHelpMessage, 1);
  SAVED_SIZE(aPickUpsCollected[0], 4);

  return true;
}

bool CPickups::Load() {
  Int32 Pickup;
  UInt16 loop;

  for (Pickup = 0; Pickup < NUMPICKUPS; Pickup++) {
    {
      CPickupSerialize Serialized;
      CGenericGameStorage::LoadDataFromWorkBuffer(&Serialized,
                                                  sizeof(Serialized));
#ifndef PLATFORM_3DS
      // #5949: PC's model as the running game's; the record's pickup in its
      // place, if the save kept one there
      if (SaveTranslation::Active()) {
        const SaveExtensionEntry *pKept = SaveTranslation::Kept(
            CGenericGameStorage::BLOCK_PICKUPS, SaveExtension::PICKUP, Pickup);
        if (pKept && pKept->data.size() == sizeof(Serialized)) {
          memcpy(&Serialized, pKept->data.data(), sizeof(Serialized));
        } else if (Serialized.Type != PICKUP_NONE) {
          int32 model = SaveTranslation::ModelFromPc(Serialized.MI);
          if (model < 0) {
            SaveTranslation::Skipped("pickup model", Serialized.MI);
            memset(&Serialized, 0, sizeof(Serialized));
            Serialized.Type = PICKUP_NONE;
          } else {
            Serialized.MI = (UInt16)model;
          }
        }
      }
#endif
      aPickUps[Pickup].CurrentValue = Serialized.CurrentValue;
      aPickUps[Pickup].pObject =
          (CObject *)(u_native)Serialized.pObject; // only tested below
      memcpy(&aPickUps[Pickup].MonetaryValue, &Serialized.MonetaryValue,
             sizeof(CPickupSerialize) -
                 offsetof(CPickupSerialize, MonetaryValue));
    }
    // the saved object pointer is stale: the pickup makes its object again
    if (aPickUps[Pickup].Type != PICKUP_NONE) {
      if (aPickUps[Pickup].pObject) {
        aPickUps[Pickup].pObject = nullptr;
        aPickUps[Pickup].bIsPickupNearby = false;
      }
    }
  }
  NumMessages = 0;
  CGenericGameStorage::LoadDataFromWorkBuffer(&CollectedPickUpIndex,
                                              sizeof(CollectedPickUpIndex));
  CGenericGameStorage::LoadDataFromWorkBuffer(&DisplayHelpMessage,
                                              sizeof(DisplayHelpMessage));
  for (loop = 0; loop < NUMCOLLECTEDPICKUPS; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &aPickUpsCollected[loop], sizeof(aPickUpsCollected[loop]));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(CollectedPickUpIndex, 2);
  SAVED_SIZE(DisplayHelpMessage, 1);
  SAVED_SIZE(aPickUpsCollected[0], 4);

  return true;
}

bool CRestart::Save() {
  UInt16 loop;

  CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfHospitalRestarts,
                                            sizeof(NumberOfHospitalRestarts));
  for (loop = 0; loop < NumberOfHospitalRestarts; loop++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&HospitalRestartPoints[loop],
                                              sizeof(CVector));
    CGenericGameStorage::SaveDataToWorkBuffer(
        &HospitalRestartHeadings[loop], sizeof(HospitalRestartHeadings[loop]));
    CGenericGameStorage::SaveDataToWorkBuffer(
        &HospitalRestartWhenToUse[loop],
        sizeof(HospitalRestartWhenToUse[loop]));
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&NumberOfPoliceRestarts,
                                            sizeof(NumberOfPoliceRestarts));
  for (loop = 0; loop < NumberOfPoliceRestarts; loop++) {
    CGenericGameStorage::SaveDataToWorkBuffer(&PoliceRestartPoints[loop],
                                              sizeof(CVector));
    CGenericGameStorage::SaveDataToWorkBuffer(
        &PoliceRestartHeadings[loop], sizeof(PoliceRestartHeadings[loop]));
    CGenericGameStorage::SaveDataToWorkBuffer(
        &PoliceRestartWhenToUse[loop], sizeof(PoliceRestartWhenToUse[loop]));
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&bOverrideRestart,
                                            sizeof(bOverrideRestart));
  CGenericGameStorage::SaveDataToWorkBuffer(&OverridePosition, sizeof(CVector));
  CGenericGameStorage::SaveDataToWorkBuffer(&bFadeInAfterNextDeath,
                                            sizeof(bFadeInAfterNextDeath));
  CGenericGameStorage::SaveDataToWorkBuffer(&bFadeInAfterNextArrest,
                                            sizeof(bFadeInAfterNextArrest));
  CGenericGameStorage::SaveDataToWorkBuffer(&ExtraHospitalRestartCoors,
                                            sizeof(CVector));
  CGenericGameStorage::SaveDataToWorkBuffer(&ExtraHospitalRestartRadius,
                                            sizeof(ExtraHospitalRestartRadius));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &ExtraHospitalRestartHeading, sizeof(ExtraHospitalRestartHeading));
  CGenericGameStorage::SaveDataToWorkBuffer(&ExtraPoliceStationRestartCoors,
                                            sizeof(CVector));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &ExtraPoliceStationRestartRadius,
      sizeof(ExtraPoliceStationRestartRadius));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &ExtraPoliceStationRestartHeading,
      sizeof(ExtraPoliceStationRestartHeading));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumberOfHospitalRestarts, 2);
  SAVED_SIZE(HospitalRestartHeadings[0], 4);
  SAVED_SIZE(HospitalRestartWhenToUse[0], 4);
  SAVED_SIZE(NumberOfPoliceRestarts, 2);
  SAVED_SIZE(PoliceRestartHeadings[0], 4);
  SAVED_SIZE(PoliceRestartWhenToUse[0], 4);
  SAVED_SIZE(bOverrideRestart, 1);
  SAVED_SIZE(bFadeInAfterNextDeath, 1);
  SAVED_SIZE(bFadeInAfterNextArrest, 1);
  SAVED_SIZE(ExtraHospitalRestartRadius, 4);
  SAVED_SIZE(ExtraHospitalRestartHeading, 4);
  SAVED_SIZE(ExtraPoliceStationRestartRadius, 4);
  SAVED_SIZE(ExtraPoliceStationRestartHeading, 4);

  return true;
}

bool CRestart::Load() {
  UInt16 loop;

  Initialise();
  CGenericGameStorage::LoadDataFromWorkBuffer(&NumberOfHospitalRestarts,
                                              sizeof(NumberOfHospitalRestarts));
  // A memory-safety fix of PC's own code (#4427, saveA): The two counts from
  // the save sized the loop with no test, so a broken or edited save (the
  // checksum is a plain sum) wrote past the restart points. A count past the
  // array fails the load, as a read error does; PC's own saves never have one
  if (NumberOfHospitalRestarts > MAX_RESTART_POINTS) {
    NumberOfHospitalRestarts = 0;
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }
  for (loop = 0; loop < NumberOfHospitalRestarts; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&HospitalRestartPoints[loop],
                                                sizeof(CVector));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &HospitalRestartHeadings[loop], sizeof(HospitalRestartHeadings[loop]));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &HospitalRestartWhenToUse[loop],
        sizeof(HospitalRestartWhenToUse[loop]));
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&NumberOfPoliceRestarts,
                                              sizeof(NumberOfPoliceRestarts));
  if (NumberOfPoliceRestarts > MAX_RESTART_POINTS) {
    NumberOfPoliceRestarts = 0;
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }
  for (loop = 0; loop < NumberOfPoliceRestarts; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&PoliceRestartPoints[loop],
                                                sizeof(CVector));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &PoliceRestartHeadings[loop], sizeof(PoliceRestartHeadings[loop]));
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &PoliceRestartWhenToUse[loop], sizeof(PoliceRestartWhenToUse[loop]));
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&bOverrideRestart,
                                              sizeof(bOverrideRestart));
  CGenericGameStorage::LoadDataFromWorkBuffer(&OverridePosition,
                                              sizeof(CVector));
  CGenericGameStorage::LoadDataFromWorkBuffer(&bFadeInAfterNextDeath,
                                              sizeof(bFadeInAfterNextDeath));
  CGenericGameStorage::LoadDataFromWorkBuffer(&bFadeInAfterNextArrest,
                                              sizeof(bFadeInAfterNextArrest));
  CGenericGameStorage::LoadDataFromWorkBuffer(&ExtraHospitalRestartCoors,
                                              sizeof(CVector));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &ExtraHospitalRestartRadius, sizeof(ExtraHospitalRestartRadius));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &ExtraHospitalRestartHeading, sizeof(ExtraHospitalRestartHeading));
  CGenericGameStorage::LoadDataFromWorkBuffer(&ExtraPoliceStationRestartCoors,
                                              sizeof(CVector));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &ExtraPoliceStationRestartRadius,
      sizeof(ExtraPoliceStationRestartRadius));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &ExtraPoliceStationRestartHeading,
      sizeof(ExtraPoliceStationRestartHeading));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumberOfHospitalRestarts, 2);
  SAVED_SIZE(HospitalRestartHeadings[0], 4);
  SAVED_SIZE(HospitalRestartWhenToUse[0], 4);
  SAVED_SIZE(NumberOfPoliceRestarts, 2);
  SAVED_SIZE(PoliceRestartHeadings[0], 4);
  SAVED_SIZE(PoliceRestartWhenToUse[0], 4);
  SAVED_SIZE(bOverrideRestart, 1);
  SAVED_SIZE(bFadeInAfterNextDeath, 1);
  SAVED_SIZE(bFadeInAfterNextArrest, 1);
  SAVED_SIZE(ExtraHospitalRestartRadius, 4);
  SAVED_SIZE(ExtraHospitalRestartHeading, 4);
  SAVED_SIZE(ExtraPoliceStationRestartRadius, 4);
  SAVED_SIZE(ExtraPoliceStationRestartHeading, 4);

  return true;
}

bool CRadar::Save() {
  UInt16 loop;
  CEntryExit *pEntryExit;
  bool bRestoreTheTrackingFlag;

  for (loop = 0; loop < NUM_RADAR_TRACES; loop++) {
    // an entry-exit pointer is saved as its pool index + 1
    pEntryExit = nullptr;
    if (ms_RadarTrace[loop].pEntryExit) {
      if (CEntryExitManager::GetEntryExitPool().IsValidPtr(
              ms_RadarTrace[loop].pEntryExit)) {
        pEntryExit = ms_RadarTrace[loop].pEntryExit;
        ms_RadarTrace[loop].pEntryExit =
            (CEntryExit *)(s_native)(CEntryExitManager::GetEntryExitPool()
                                         .GetJustIndex_NoFreeAssert(
                                             ms_RadarTrace[loop].pEntryExit) +
                                     1);
      }
    }
    // PC drops tracking from every blip but coordinates and contacts, where
    // Android does it only outside missions
    bRestoreTheTrackingFlag = false;
    if (ms_RadarTrace[loop].BlipType != BLIPTYPE_COORDS &&
        ms_RadarTrace[loop].BlipType != BLIPTYPE_CONTACT) {
      if (ms_RadarTrace[loop].bTrackingBlip) {
        ms_RadarTrace[loop].bTrackingBlip = false;
        bRestoreTheTrackingFlag = true;
      }
    }
    {
      // PC's 32-bit sRadarTrace (Arch64Serialize.h, #4421): pEntryExit is the
      // pool index + 1 here
      sRadarTraceSerialize Serialized;
      memset(
          &Serialized, 0,
          sizeof(
              Serialized)); // not PC's: no stack contents in the file (#5752)
      memcpy(&Serialized, &ms_RadarTrace[loop],
             offsetof(sRadarTraceSerialize, pEntryExit));
      Serialized.pEntryExit = (fakePtr)(u_native)ms_RadarTrace[loop].pEntryExit;
      memcpy(&Serialized.nBlipSprite, &ms_RadarTrace[loop].nBlipSprite,
             sizeof(sRadarTraceSerialize) -
                 offsetof(sRadarTraceSerialize, nBlipSprite));
      CGenericGameStorage::SaveDataToWorkBuffer(&Serialized,
                                                sizeof(Serialized));
    }
    if (pEntryExit)
      ms_RadarTrace[loop].pEntryExit = pEntryExit;
    if (bRestoreTheTrackingFlag)
      ms_RadarTrace[loop].bTrackingBlip = true;
  }
  return true;
}

bool CRadar::Load() {
  UInt16 loop;

  // PC always has 175 traces, where Android has more and loads 175 from old
  // saves
  Initialise();
  for (loop = 0; loop < NUM_RADAR_TRACES; loop++) {
    {
      sRadarTraceSerialize Serialized;
      CGenericGameStorage::LoadDataFromWorkBuffer(&Serialized,
                                                  sizeof(Serialized));
      memcpy(&ms_RadarTrace[loop], &Serialized,
             offsetof(sRadarTraceSerialize, pEntryExit));
      memcpy(&ms_RadarTrace[loop].nBlipSprite, &Serialized.nBlipSprite,
             sizeof(sRadarTraceSerialize) -
                 offsetof(sRadarTraceSerialize, nBlipSprite));
      // the same fix (#4427, saveA) for the ports' 32-bit structure
      if (Serialized.pEntryExit &&
          (UInt32)(Serialized.pEntryExit - 1) >=
              (UInt32)CEntryExitManager::GetEntryExitPool().GetSize()) {
        ms_RadarTrace[loop].pEntryExit = nullptr;
        CGenericGameStorage::SetStorageFailed(true);
        return false;
      }
      ms_RadarTrace[loop].pEntryExit =
          Serialized.pEntryExit ? CEntryExitManager::GetEntryExitPool().GetSlot(
                                      Serialized.pEntryExit - 1)
                                : nullptr;
    }
  }
  return true;
}

bool CTheCarGenerators::Save() {
  UInt16 loop;
  int32 count = 0;

  for (loop = 0; loop < NUM_CAR_GENERATORS; loop++) {
    if (CarGeneratorArray[loop].m_level == 0 && CarGeneratorArray[loop].m_used)
      count++;
  }
  CGenericGameStorage::SaveDataToWorkBuffer(&count, sizeof(count));
  CGenericGameStorage::SaveDataToWorkBuffer(&ProcessCounter,
                                            sizeof(ProcessCounter));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &GenerateEvenIfPlayerIsCloseCounter,
      sizeof(GenerateEvenIfPlayerIsCloseCounter));
  for (loop = 0; loop < NUM_CAR_GENERATORS; loop++) {
    if (CarGeneratorArray[loop].m_level == 0 &&
        CarGeneratorArray[loop].m_used) {
      CGenericGameStorage::SaveDataToWorkBuffer(&loop, sizeof(loop));
      CGenericGameStorage::SaveDataToWorkBuffer(&CarGeneratorArray[loop],
                                                sizeof(CCarGenerator));
    }
  }
  CGenericGameStorage::SaveDataToWorkBuffer(
      &m_SpecialPlateHandler.m_nSpecialPlates,
      sizeof(m_SpecialPlateHandler.m_nSpecialPlates));
  for (loop = 0; loop < CSpecialPlateHandler::MAX_SPECIAL_PLATES; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(
        &m_SpecialPlateHandler.m_aSpecialPlates[loop], sizeof(TSpecialPlate));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(count, 4);
  SAVED_SIZE(ProcessCounter, 1);
  SAVED_SIZE(GenerateEvenIfPlayerIsCloseCounter, 1);
  SAVED_SIZE(loop, 2);
  SAVED_SIZE(m_SpecialPlateHandler.m_nSpecialPlates, 4);

  return true;
}

bool CTheCarGenerators::Load() {
  Int32 loop;
  UInt16 slot_to_write_to;

  Init();
  CGenericGameStorage::LoadDataFromWorkBuffer(&NumOfCarGenerators,
                                              sizeof(NumOfCarGenerators));
  // A fix of PC's own code (#4427, saveA): the count from the save sizes a loop
  // of a 16-bit counter, so a broken or edited save (the checksum is a plain
  // sum) with more than 65,535 looped forever. PC tests each slot but not the
  // count: one past NUM_CAR_GENERATORS fails the load, as a read error does;
  // PC's own saves never have one
  if ((UInt32)NumOfCarGenerators > NUM_CAR_GENERATORS) {
    NumOfCarGenerators = 0;
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(&ProcessCounter,
                                              sizeof(ProcessCounter));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &GenerateEvenIfPlayerIsCloseCounter,
      sizeof(GenerateEvenIfPlayerIsCloseCounter));
  for (loop = 0; loop < NumOfCarGenerators; loop++) {
    CGenericGameStorage::LoadDataFromWorkBuffer(&slot_to_write_to,
                                                sizeof(slot_to_write_to));
    if (slot_to_write_to < NUM_CAR_GENERATORS) {
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &CarGeneratorArray[slot_to_write_to], sizeof(CCarGenerator));
      // and the generator's last car is a vehicle handle that Process gives to
      // GetAt, which tests no slot: one past the vehicle pool is none (PC saves
      // no vehicles, so the handle only ever names a slot of this game)
      if (CarGeneratorArray[slot_to_write_to].LatestCarID < -1 ||
          (CarGeneratorArray[slot_to_write_to].LatestCarID >>
           POOL_INDEX_SHIFT) >= CPools::GetVehiclePool().GetSize())
        CarGeneratorArray[slot_to_write_to].LatestCarID = -1;
    }
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &m_SpecialPlateHandler.m_nSpecialPlates,
      sizeof(m_SpecialPlateHandler.m_nSpecialPlates));
  for (loop = 0; loop < CSpecialPlateHandler::MAX_SPECIAL_PLATES; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &m_SpecialPlateHandler.m_aSpecialPlates[loop], sizeof(TSpecialPlate));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumOfCarGenerators, 4);
  SAVED_SIZE(ProcessCounter, 1);
  SAVED_SIZE(GenerateEvenIfPlayerIsCloseCounter, 1);
  SAVED_SIZE(slot_to_write_to, 2);
  SAVED_SIZE(m_SpecialPlateHandler.m_nSpecialPlates, 4);

  return true;
}

bool CGangs::Save() {
  UInt16 loop;

  for (loop = 0; loop < NUM_GANGS; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(&Gang[loop], sizeof(CGangInfo));
  return true;
}

bool CGangs::Load() {
  UInt16 loop;

  for (loop = 0; loop < NUM_GANGS; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(&Gang[loop], sizeof(CGangInfo));
  return true;
}

bool CPlayerInfo::Save() {
  int32 SizeOfSaveStructure = sizeof(CPlayerInfoSaveStructure);
  CPlayerInfoSaveStructure PlayerInfoSaveStructure;

  PlayerInfoSaveStructure.Construct(this);
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(&PlayerInfoSaveStructure,
                                            sizeof(CPlayerInfoSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CPlayerInfo::Load() {
  int32 SizeOfSaveStructure;
  CPlayerInfoSaveStructure PlayerInfoSaveStructure;

  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(&PlayerInfoSaveStructure,
                                              sizeof(CPlayerInfoSaveStructure));
  PlayerInfoSaveStructure.Extract(this);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CStats::Save() {
#ifdef PLATFORM_3DS
  if (CGenericGameStorage::IsSavingMissionRetry()) {
    // Bank checkpoint kills in a scratch copy so live stats and messages stay
    // untouched.
    Int32 savedInts[MAX_INT_STATS];
    memcpy(savedInts, StatTypesInt, sizeof(savedInts));
    const Int32 killsIdx = KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT;
    const Int32 totalIdx = TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT;
    if (savedInts[killsIdx] > 0)
      savedInts[totalIdx] += (Int16)(float)savedInts[killsIdx];
    savedInts[killsIdx] = 0;
    CGenericGameStorage::SaveDataToWorkBuffer(StatTypesFloat,
                                              sizeof(StatTypesFloat));
    CGenericGameStorage::SaveDataToWorkBuffer(savedInts, sizeof(savedInts));
  } else
#endif
  {
    // bank the kills since the last checkpoint
    IncrementStat(TOTAL_LEGITIMATE_KILLS,
                  GetStatValue(KILLS_SINCE_LAST_CHECKPOINT));
    SetStatValue(KILLS_SINCE_LAST_CHECKPOINT, 0.0f);
    CGenericGameStorage::SaveDataToWorkBuffer(StatTypesFloat,
                                              sizeof(StatTypesFloat));
    CGenericGameStorage::SaveDataToWorkBuffer(StatTypesInt,
                                              sizeof(StatTypesInt));
  }
  CGenericGameStorage::SaveDataToWorkBuffer(PedsKilledOfThisType,
                                            sizeof(PedsKilledOfThisType));
  CGenericGameStorage::SaveDataToWorkBuffer(LastMissionPassedName,
                                            sizeof(LastMissionPassedName));
  PopulateFavoriteRadioStationList();
  CGenericGameStorage::SaveDataToWorkBuffer(FavoriteRadioStationList,
                                            sizeof(FavoriteRadioStationList));
  CGenericGameStorage::SaveDataToWorkBuffer(TimesMissionAttempted,
                                            sizeof(TimesMissionAttempted));
  for (uint32 c = 0; c < MAX_STAT_MESSAGES; c++)
    CGenericGameStorage::SaveDataToWorkBuffer(&StatMessage[c].processed,
                                              sizeof(StatMessage[c].processed));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(StatTypesFloat, 328);
  SAVED_SIZE(StatTypesInt, 892);
  SAVED_SIZE(PedsKilledOfThisType, 128);
  SAVED_SIZE(LastMissionPassedName, 8);
  SAVED_SIZE(FavoriteRadioStationList, 56);
  SAVED_SIZE(TimesMissionAttempted, 400);

  return true;
}

bool CStats::Load() {
  CGenericGameStorage::LoadDataFromWorkBuffer(StatTypesFloat,
                                              sizeof(StatTypesFloat));
  CGenericGameStorage::LoadDataFromWorkBuffer(StatTypesInt,
                                              sizeof(StatTypesInt));
  CGenericGameStorage::LoadDataFromWorkBuffer(PedsKilledOfThisType,
                                              sizeof(PedsKilledOfThisType));
  CGenericGameStorage::LoadDataFromWorkBuffer(LastMissionPassedName,
                                              sizeof(LastMissionPassedName));
  CGenericGameStorage::LoadDataFromWorkBuffer(FavoriteRadioStationList,
                                              sizeof(FavoriteRadioStationList));
  CGenericGameStorage::LoadDataFromWorkBuffer(TimesMissionAttempted,
                                              sizeof(TimesMissionAttempted));
  for (uint32 c = 0; c < MAX_STAT_MESSAGES; c++)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &StatMessage[c].processed, sizeof(StatMessage[c].processed));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(StatTypesFloat, 328);
  SAVED_SIZE(StatTypesInt, 892);
  SAVED_SIZE(PedsKilledOfThisType, 128);
  SAVED_SIZE(LastMissionPassedName, 8);
  SAVED_SIZE(FavoriteRadioStationList, 56);
  SAVED_SIZE(TimesMissionAttempted, 400);

  return true;
}

bool CSetPieces::Save() {
  CGenericGameStorage::SaveDataToWorkBuffer(&NumSetPieces,
                                            sizeof(NumSetPieces));
  CGenericGameStorage::SaveDataToWorkBuffer(aSetPieces, sizeof(aSetPieces));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(NumSetPieces, 4);
  SAVED_SIZE(aSetPieces, 6720);

  return true;
}

bool CSetPieces::Load() {
  // A memory-safety fix of PC's own code (#4427, saveA): NumSetPieces from the
  // save sizes CSetPieces::Update's loop with no test, so a broken or edited
  // save (the checksum is a plain sum) read past aSetPieces every frame. A
  // count past the array fails the load, as a read error does; PC's own saves
  // never have one
  {
    Int32 SavedNumSetPieces;
    SAVED_SIZE(SavedNumSetPieces, 4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumSetPieces,
                                                sizeof(SavedNumSetPieces));
    if ((UInt32)SavedNumSetPieces > NUM_SETPIECES) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    NumSetPieces = SavedNumSetPieces;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(aSetPieces, sizeof(aSetPieces));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(aSetPieces, 6720);

  return true;
}

bool CPedType::Save() {
  UInt32 loop, loop2;
  uint32 acquaintances;

  for (loop = 0; loop < PEDTYPE_LAST_PEDTYPE; loop++) {
    for (loop2 = 0; loop2 < MAX_NUM_ACQUAINTANCE_TYPES; loop2++) {
      acquaintances =
          ms_apPedTypes[loop].m_acquaintances.GetAcquaintances(loop2);
      CGenericGameStorage::SaveDataToWorkBuffer(&acquaintances,
                                                sizeof(acquaintances));
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(acquaintances, 4);

  return true;
}

bool CPedType::Load() {
  UInt32 loop, loop2;
  uint32 acquaintances;

  for (loop = 0; loop < PEDTYPE_LAST_PEDTYPE; loop++) {
    for (loop2 = 0; loop2 < MAX_NUM_ACQUAINTANCE_TYPES; loop2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(&acquaintances,
                                                  sizeof(acquaintances));
      ms_apPedTypes[loop].m_acquaintances.SetAcquaintances(loop2,
                                                           acquaintances);
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(acquaintances, 4);

  return true;
}

bool CTagManager::Save() {
  UInt32 loop;

  CGenericGameStorage::SaveDataToWorkBuffer(&ms_numTags, sizeof(ms_numTags));
  for (loop = 0; loop < ms_numTags; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(&ms_tagDesc[loop].m_alpha,
                                              sizeof(ms_tagDesc[loop].m_alpha));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ms_numTags, 4);
  SAVED_SIZE(ms_tagDesc[0].m_alpha, 1);

  return true;
}

bool CTagManager::Load() {
  UInt32 loop;

  // Fix from SilentPatch (MIT, by Silent): the tags' count is loaded from the
  // save. PC saves it here instead, writing the count the game has now (the
  // tags its IPLs added) over the save's in the work buffer, and then loads
  // that many alphas. With the original data both counts are the same, but a
  // save made with another number of tags (tags added by a mod) loaded the
  // wrong number of alphas and missed the next block's header, so the load
  // failed And a memory-safety fix (#4427, saveA): the count is then the
  // save's, so a broken or edited save (the checksum is a plain sum) loaded
  // alphas past ms_tagDesc. A count past the array fails the load, as a read
  // error does, and leaves the game's own count
  {
    uint32 SavedNumTags;
    SAVED_SIZE(SavedNumTags, 4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumTags,
                                                sizeof(SavedNumTags));
    if (SavedNumTags > MAX_NUM_TAGS) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    ms_numTags = SavedNumTags;
  }
  for (loop = 0; loop < ms_numTags; loop++)
    CGenericGameStorage::LoadDataFromWorkBuffer(
        &ms_tagDesc[loop].m_alpha, sizeof(ms_tagDesc[loop].m_alpha));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ms_tagDesc[0].m_alpha, 1);

  return true;
}

bool CIplStore::Save() {
  UInt32 poolSize, loop;
  IplDef *pIplDef;
  bool8 bSave;

  // the pool's size is a constant here: the original stores 256 (ColAccel.h's
  // MAX_IPLDEFS, which this file doesn't include) and loops up to it
  poolSize = 256;
  CGenericGameStorage::SaveDataToWorkBuffer(&poolSize, sizeof(poolSize));
  // #5949: with the PS2 asset set, PC's slot loop is the running game's
  // IplFromPc(loop); a slot PC's hasn't is kept in the save's record
  for (loop = 1; loop < 256; loop++) {
#ifdef PLATFORM_3DS
    pIplDef = ms_pPool->GetSlot(loop);
    // A script's section that still waits for room is part of the game too.
    bSave = pIplDef && (pIplDef->loaded || IsWaitingForRoom(loop)) &&
            pIplDef->ignore;
#else
    int32 slot = SaveTranslation::IplFromPc((int32)loop);
    pIplDef = slot >= 0 && slot < ms_pPool->GetSize() ? ms_pPool->GetSlot(slot)
                                                      : nullptr;
    bSave = pIplDef && pIplDef->loaded && pIplDef->ignore;
#endif
    CGenericGameStorage::SaveDataToWorkBuffer(&bSave, sizeof(bSave));
  }
#ifndef PLATFORM_3DS
  if (SaveTranslation::Active()) {
    for (int32 slot = 1; slot < ms_pPool->GetSize(); slot++) {
      pIplDef = ms_pPool->GetSlot(slot);
      if (pIplDef && pIplDef->loaded && pIplDef->ignore &&
          SaveTranslation::IplToPc(slot) < 0) {
        uint8 kept = 1;
        SaveTranslation::Keep(CGenericGameStorage::BLOCK_IPLS,
                              SaveExtension::IPL, slot, &kept, sizeof(kept));
        SaveTranslation::Skipped("IPL slot", slot);
      }
    }
  }
#endif

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(poolSize, 4);
  SAVED_SIZE(bSave, 1);

  return true;
}

bool CIplStore::Load() {
  UInt32 poolSize, loop;
  IplDef *pIplDef;
  bool8 bLoad;

  CGenericGameStorage::LoadDataFromWorkBuffer(&poolSize, sizeof(poolSize));
  for (loop = 1; loop < 256; loop++) {
#ifdef PLATFORM_3DS
    int32 slot = (int32)loop;
    pIplDef = ms_pPool->GetSlot(loop);
#else
    // #5949: PC's slot as the running game's (SaveTranslation.h)
    int32 slot = SaveTranslation::IplFromPc((int32)loop);
    pIplDef = slot >= 0 && slot < ms_pPool->GetSize() ? ms_pPool->GetSlot(slot)
                                                      : nullptr;
#endif
    CGenericGameStorage::LoadDataFromWorkBuffer(&bLoad, sizeof(bLoad));
    if (pIplDef) {
      if (bLoad)
        RequestIplAndIgnore(slot);
      else if (pIplDef->loaded && pIplDef->ignore)
        RemoveIplAndIgnore(slot);
    }
#ifndef PLATFORM_3DS
    else if (bLoad && SaveTranslation::Active()) {
      SaveTranslation::Skipped("IPL slot", (int32)loop);
    }
#endif
  }
#ifndef PLATFORM_3DS
  for (const SaveExtensionEntry &entry : SaveTranslation::AllKept())
    if (entry.block == CGenericGameStorage::BLOCK_IPLS &&
        entry.kind == SaveExtension::IPL && entry.slot > 0 &&
        entry.slot < ms_pPool->GetSize() && ms_pPool->GetSlot(entry.slot))
      RequestIplAndIgnore(entry.slot);
#endif

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(poolSize, 4);
  SAVED_SIZE(bLoad, 1);

  return true;
}

bool CShopping::Save() {
  UInt32 loop;

  CGenericGameStorage::SaveDataToWorkBuffer(&ms_numPriceModifiers,
                                            sizeof(ms_numPriceModifiers));
  for (loop = 0; loop < (UInt32)ms_numPriceModifiers; loop++)
    CGenericGameStorage::SaveDataToWorkBuffer(&ms_priceModifiers[loop],
                                              sizeof(ms_priceModifiers[loop]));
  CGenericGameStorage::SaveDataToWorkBuffer(&ms_numBuyableItems,
                                            sizeof(ms_numBuyableItems));
  CGenericGameStorage::SaveDataToWorkBuffer(ms_bHasBought, ms_numBuyableItems);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ms_numPriceModifiers, 4);
  SAVED_SIZE(ms_priceModifiers[0], 8);
  SAVED_SIZE(ms_numBuyableItems, 4);

  return true;
}

bool CShopping::Load() {
  UInt32 loop;

  // A memory-safety fix of PC's own code (#4427, saveA): the two counts from
  // the save sized the loop and the read with no test, so a broken or edited
  // save (the checksum is a plain sum) wrote past ms_priceModifiers and
  // ms_bHasBought. A count past its array fails the load, as a read error does;
  // PC's own saves never have one
  {
    int32 SavedNumPriceModifiers;
    uint32 SavedNumBuyableItems;
    SAVED_SIZE(SavedNumPriceModifiers, 4); // the size PC's saves have (#5854)
    SAVED_SIZE(SavedNumBuyableItems, 4);   // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumPriceModifiers,
                                                sizeof(SavedNumPriceModifiers));
    if ((UInt32)SavedNumPriceModifiers > SHOPPING_MAX_PRICE_MODIFIERS) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    ms_numPriceModifiers = SavedNumPriceModifiers;
    for (loop = 0; loop < (UInt32)ms_numPriceModifiers; loop++)
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &ms_priceModifiers[loop], sizeof(ms_priceModifiers[loop]));
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedNumBuyableItems,
                                                sizeof(SavedNumBuyableItems));
    if (SavedNumBuyableItems > SHOPPING_MAX_BUYABLE_ITEMS) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    ms_numBuyableItems = SavedNumBuyableItems;
  }
  CGenericGameStorage::LoadDataFromWorkBuffer(ms_bHasBought,
                                              ms_numBuyableItems);

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ms_priceModifiers[0], 8);

  return true;
}

bool CGangWars::Save() {
  int32 SizeOfSaveStructure = sizeof(CGangWarsSaveStructure);
  CGangWarsSaveStructure GangWarsSaveStructure;

  GangWarsSaveStructure.Construct();
  CGenericGameStorage::SaveDataToWorkBuffer(&SizeOfSaveStructure,
                                            sizeof(SizeOfSaveStructure));
  CGenericGameStorage::SaveDataToWorkBuffer(&GangWarsSaveStructure,
                                            sizeof(CGangWarsSaveStructure));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CGangWars::Load() {
  int32 SizeOfSaveStructure;
  CGangWarsSaveStructure GangWarsSaveStructure;

  CGenericGameStorage::LoadDataFromWorkBuffer(&SizeOfSaveStructure,
                                              sizeof(SizeOfSaveStructure));
  CGenericGameStorage::LoadDataFromWorkBuffer(&GangWarsSaveStructure,
                                              sizeof(CGangWarsSaveStructure));
  GangWarsSaveStructure.Extract();

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(SizeOfSaveStructure, 4);

  return true;
}

bool CStuntJumpManager::Save() {
  CGenericGameStorage::SaveDataToWorkBuffer(&m_iNumJumps, sizeof(m_iNumJumps));

  for (int32 i = 0; i < NUM_STUNT_JUMPS; i++) {
    if (!mp_poolStuntJumps->GetIsFree(i)) {
      CStuntJump *pStuntJump = mp_poolStuntJumps->GetSlot(i);
      CGenericGameStorage::SaveDataToWorkBuffer(pStuntJump, sizeof(CStuntJump));
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(m_iNumJumps, 4);

  return true;
}

bool CStuntJumpManager::Load() {
  int32 numJumps;

  CGenericGameStorage::LoadDataFromWorkBuffer(&numJumps, sizeof(numJumps));
  // A memory-safety fix of PC's own code (#4427, saveA): numJumps from the save
  // sized the loop with no test, and the pool's New gives NULL once it's full,
  // so a broken or edited save (the checksum is a plain sum) loaded a jump into
  // NULL. A count past the pool fails the load, as a read error does; PC's own
  // saves never have one
  if ((UInt32)numJumps > NUM_STUNT_JUMPS) {
    CGenericGameStorage::SetStorageFailed(true);
    return false;
  }
  for (int32 i = 0; i < numJumps; i++) {
    CStuntJump *pStuntJump = mp_poolStuntJumps->New();
    if (pStuntJump == nullptr) {
      m_iNumJumps = i;
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    CGenericGameStorage::LoadDataFromWorkBuffer(pStuntJump, sizeof(CStuntJump));
  }
  m_iNumJumps = numJumps;

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(numJumps, 4);

  return true;
}

bool CEntryExitManager::Save() {
  int16 index;
  int32 i;

  CGenericGameStorage::SaveDataToWorkBuffer(&ms_entryExitStackPosn,
                                            sizeof(ms_entryExitStackPosn));
  for (i = 0; i < ms_entryExitStackPosn; i++) {
    index = mp_poolEntryExits->GetJustIndex(ms_entryExitStack[i]);
    CGenericGameStorage::SaveDataToWorkBuffer(&index, sizeof(index));
  }

  // the pool's size is a constant here: PC's has NUM_ENTRY_EXITS (400) entries,
  // where Android's has 455
  for (i = 0; i < NUM_ENTRY_EXITS; i++) {
    CEntryExit *pEE = GetEntryExit(i);
    if (pEE) {
      int16 linkIndex;
      SAVED_SIZE(linkIndex, 2);  // the size PC's saves have (#5854)
      SAVED_SIZE(pEE->flags, 2); // the size PC's saves have (#5854)
      index = i;
      if (pEE->pLink && mp_poolEntryExits->IsValidPtr(pEE->pLink))
        linkIndex = mp_poolEntryExits->GetJustIndex(pEE->pLink);
      else
        linkIndex = -1;
      CGenericGameStorage::SaveDataToWorkBuffer(&index, sizeof(index));
      CGenericGameStorage::SaveDataToWorkBuffer(&pEE->flags,
                                                sizeof(pEE->flags));
      CGenericGameStorage::SaveDataToWorkBuffer(&linkIndex, sizeof(linkIndex));
    }
  }

  index = -1;
  CGenericGameStorage::SaveDataToWorkBuffer(&index, sizeof(index));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(ms_entryExitStackPosn, 4);
  SAVED_SIZE(index, 2);

  return true;
}

bool CEntryExitManager::Load() {
  int16 index;
  int16 linkIndex;

  // A memory-safety fix of PC's own code (#4427, saveA): the stack's depth and
  // every entry exit index come from the save with no test, so a broken or
  // edited save (the checksum is a plain sum) wrote past ms_entryExitStack and
  // read the pool's flags past their end (GetSlot); and a list with no -1 at
  // its end read on past the file. A depth past ENTRYEXIT_STACK_SIZE (the game
  // pushes no more, #5391) or a stack entry that isn't in the pool fails the
  // load, as a read error does; a listed entry exit past the pool is skipped
  // and a link past it is none; the list ends at the end of the file
  {
    int32 SavedStackPosn;
    SAVED_SIZE(SavedStackPosn, 4); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&SavedStackPosn,
                                                sizeof(SavedStackPosn));
    if ((UInt32)SavedStackPosn > ENTRYEXIT_STACK_SIZE) {
      CGenericGameStorage::SetStorageFailed(true);
      return false;
    }
    ms_entryExitStackPosn = SavedStackPosn;
    for (int32 i = 0; i < ms_entryExitStackPosn; i++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(&index, sizeof(index));
      ms_entryExitStack[i] = index >= 0 && index < mp_poolEntryExits->GetSize()
                                 ? mp_poolEntryExits->GetSlot(index)
                                 : nullptr;
      if (ms_entryExitStack[i] == nullptr) {
        ms_entryExitStackPosn = 0;
        CGenericGameStorage::SetStorageFailed(true);
        return false;
      }
    }
  }

  while (CGenericGameStorage::LoadDataFromWorkBuffer(&index, sizeof(index)) &&
         index != -1) {
    CEntryExit *pEE = index >= 0 && index < mp_poolEntryExits->GetSize()
                          ? mp_poolEntryExits->GetSlot(index)
                          : nullptr;
    uint16 flags;
    SAVED_SIZE(flags, 2); // the size PC's saves have (#5854)
    CGenericGameStorage::LoadDataFromWorkBuffer(&flags, sizeof(flags));
    CGenericGameStorage::LoadDataFromWorkBuffer(&linkIndex, sizeof(linkIndex));
    if (pEE) {
      // the burglary-house bit is the data's (the .ipl just loaded), not the
      // save's, and so is the switch-off that comes with it: a save holds the
      // flags of the data it was made with, and VGHSM2's inside lost its 4096
      // in sa_data_files (#5900). An entry the save had as a burglary house
      // and the data no longer has was off only for that, so it's on, as
      // AddOne makes it; one the data now has as a burglary house is off, as
      // AddOne makes it with no burglary on
      const uint16 dataBurglary = pEE->flags & EEFLAG_BURGLARY_HOUSE;
      if ((flags & EEFLAG_BURGLARY_HOUSE) && !dataBurglary)
        flags |= EEFLAG_ENABLED;
      else if (!(flags & EEFLAG_BURGLARY_HOUSE) && dataBurglary &&
               !ms_bBurglaryHousesEnabled)
        flags &= ~EEFLAG_ENABLED;
      pEE->flags = (flags & ~EEFLAG_BURGLARY_HOUSE) | dataBurglary;
      if (linkIndex >= 0 && linkIndex < mp_poolEntryExits->GetSize())
        pEE->pLink = mp_poolEntryExits->GetSlot(linkIndex);
      else
        pEE->pLink = nullptr;
    }
  }

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(index, 2);
  SAVED_SIZE(linkIndex, 2);

  return true;
}

bool CAERadioTrackManager::Save() {
  int i, i2;

  for (i = 0; i < NUM_RADIO_STATIONS; i++) {
    for (i2 = 0; i2 < RADIO_MUSIC_TRACK_HISTORY_SIZE; i2++) {
      CGenericGameStorage::SaveDataToWorkBuffer(
          &m_nMusicTrackIndexHistory[i][i2],
          sizeof(m_nMusicTrackIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_IDENT_HISTORY_SIZE; i2++) {
      CGenericGameStorage::SaveDataToWorkBuffer(
          &m_nIdentIndexHistory[i][i2], sizeof(m_nIdentIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_ADVERT_HISTORY_SIZE; i2++) {
      CGenericGameStorage::SaveDataToWorkBuffer(
          &m_nAdvertIndexHistory[i][i2], sizeof(m_nAdvertIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_DJ_BANTER_HISTORY_SIZE; i2++) {
      CGenericGameStorage::SaveDataToWorkBuffer(
          &m_nDJBanterIndexHistory[i][i2],
          sizeof(m_nDJBanterIndexHistory[i][i2]));
    }
  }

  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsCitiesPassed,
                                            sizeof(m_nStatsCitiesPassed));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedCasino3,
                                            sizeof(m_nStatsPassedCasino3));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedCasino6,
                                            sizeof(m_nStatsPassedCasino6));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedCasino10,
                                            sizeof(m_nStatsPassedCasino10));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedCat1,
                                            sizeof(m_nStatsPassedCat1));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedDesert1,
                                            sizeof(m_nStatsPassedDesert1));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedDesert3,
                                            sizeof(m_nStatsPassedDesert3));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedDesert5,
                                            sizeof(m_nStatsPassedDesert5));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedDesert8,
                                            sizeof(m_nStatsPassedDesert8));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedDesert10,
                                            sizeof(m_nStatsPassedDesert10));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedFarlie3,
                                            sizeof(m_nStatsPassedFarlie3));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedLAFin2,
                                            sizeof(m_nStatsPassedLAFin2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedMansion2,
                                            sizeof(m_nStatsPassedMansion2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedRyder2,
                                            sizeof(m_nStatsPassedRyder2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedRiot1,
                                            sizeof(m_nStatsPassedRiot1));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedSCrash1,
                                            sizeof(m_nStatsPassedSCrash1));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedStrap4,
                                            sizeof(m_nStatsPassedStrap4));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedSweet2,
                                            sizeof(m_nStatsPassedSweet2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedTruth2,
                                            sizeof(m_nStatsPassedTruth2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsPassedVCrash2,
                                            sizeof(m_nStatsPassedVCrash2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsStartedBadlands,
                                            sizeof(m_nStatsStartedBadlands));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsStartedCat2,
                                            sizeof(m_nStatsStartedCat2));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nStatsStartedCrash1,
                                            sizeof(m_nStatsStartedCrash1));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &m_nStatsLastHitGameClockDays, sizeof(m_nStatsLastHitGameClockDays));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &m_nStatsLastHitGameClockHours, sizeof(m_nStatsLastHitGameClockHours));
  CGenericGameStorage::SaveDataToWorkBuffer(
      &m_nStatsLastHitTimeOutHours, sizeof(m_nStatsLastHitTimeOutHours));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nSpecialDJBanterPending,
                                            sizeof(m_nSpecialDJBanterPending));
  CGenericGameStorage::SaveDataToWorkBuffer(&m_nSpecialDJBanterIndex,
                                            sizeof(m_nSpecialDJBanterIndex));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(m_nMusicTrackIndexHistory[0][0], 1);
  SAVED_SIZE(m_nIdentIndexHistory[0][0], 4);
  SAVED_SIZE(m_nAdvertIndexHistory[0][0], 4);
  SAVED_SIZE(m_nDJBanterIndexHistory[0][0], 4);
  SAVED_SIZE(m_nStatsCitiesPassed, 1);
  SAVED_SIZE(m_nStatsPassedCasino3, 1);
  SAVED_SIZE(m_nStatsPassedCasino6, 1);
  SAVED_SIZE(m_nStatsPassedCasino10, 1);
  SAVED_SIZE(m_nStatsPassedCat1, 1);
  SAVED_SIZE(m_nStatsPassedDesert1, 1);
  SAVED_SIZE(m_nStatsPassedDesert3, 1);
  SAVED_SIZE(m_nStatsPassedDesert5, 1);
  SAVED_SIZE(m_nStatsPassedDesert8, 1);
  SAVED_SIZE(m_nStatsPassedDesert10, 1);
  SAVED_SIZE(m_nStatsPassedFarlie3, 1);
  SAVED_SIZE(m_nStatsPassedLAFin2, 1);
  SAVED_SIZE(m_nStatsPassedMansion2, 1);
  SAVED_SIZE(m_nStatsPassedRyder2, 1);
  SAVED_SIZE(m_nStatsPassedRiot1, 1);
  SAVED_SIZE(m_nStatsPassedSCrash1, 1);
  SAVED_SIZE(m_nStatsPassedStrap4, 1);
  SAVED_SIZE(m_nStatsPassedSweet2, 1);
  SAVED_SIZE(m_nStatsPassedTruth2, 1);
  SAVED_SIZE(m_nStatsPassedVCrash2, 1);
  SAVED_SIZE(m_nStatsStartedBadlands, 1);
  SAVED_SIZE(m_nStatsStartedCat2, 1);
  SAVED_SIZE(m_nStatsStartedCrash1, 1);
  SAVED_SIZE(m_nStatsLastHitGameClockDays, 1);
  SAVED_SIZE(m_nStatsLastHitGameClockHours, 1);
  SAVED_SIZE(m_nStatsLastHitTimeOutHours, 1);
  SAVED_SIZE(m_nSpecialDJBanterPending, 1);
  SAVED_SIZE(m_nSpecialDJBanterIndex, 1);

  return true;
}

bool CAERadioTrackManager::Load() {
  int i, i2;

  for (i = 0; i < NUM_RADIO_STATIONS; i++) {
    for (i2 = 0; i2 < RADIO_MUSIC_TRACK_HISTORY_SIZE; i2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &m_nMusicTrackIndexHistory[i][i2],
          sizeof(m_nMusicTrackIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_IDENT_HISTORY_SIZE; i2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &m_nIdentIndexHistory[i][i2], sizeof(m_nIdentIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_ADVERT_HISTORY_SIZE; i2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &m_nAdvertIndexHistory[i][i2], sizeof(m_nAdvertIndexHistory[i][i2]));
    }

    for (i2 = 0; i2 < RADIO_DJ_BANTER_HISTORY_SIZE; i2++) {
      CGenericGameStorage::LoadDataFromWorkBuffer(
          &m_nDJBanterIndexHistory[i][i2],
          sizeof(m_nDJBanterIndexHistory[i][i2]));
    }
  }

  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsCitiesPassed,
                                              sizeof(m_nStatsCitiesPassed));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedCasino3,
                                              sizeof(m_nStatsPassedCasino3));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedCasino6,
                                              sizeof(m_nStatsPassedCasino6));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedCasino10,
                                              sizeof(m_nStatsPassedCasino10));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedCat1,
                                              sizeof(m_nStatsPassedCat1));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedDesert1,
                                              sizeof(m_nStatsPassedDesert1));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedDesert3,
                                              sizeof(m_nStatsPassedDesert3));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedDesert5,
                                              sizeof(m_nStatsPassedDesert5));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedDesert8,
                                              sizeof(m_nStatsPassedDesert8));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedDesert10,
                                              sizeof(m_nStatsPassedDesert10));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedFarlie3,
                                              sizeof(m_nStatsPassedFarlie3));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedLAFin2,
                                              sizeof(m_nStatsPassedLAFin2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedMansion2,
                                              sizeof(m_nStatsPassedMansion2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedRyder2,
                                              sizeof(m_nStatsPassedRyder2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedRiot1,
                                              sizeof(m_nStatsPassedRiot1));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedSCrash1,
                                              sizeof(m_nStatsPassedSCrash1));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedStrap4,
                                              sizeof(m_nStatsPassedStrap4));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedSweet2,
                                              sizeof(m_nStatsPassedSweet2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedTruth2,
                                              sizeof(m_nStatsPassedTruth2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsPassedVCrash2,
                                              sizeof(m_nStatsPassedVCrash2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsStartedBadlands,
                                              sizeof(m_nStatsStartedBadlands));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsStartedCat2,
                                              sizeof(m_nStatsStartedCat2));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nStatsStartedCrash1,
                                              sizeof(m_nStatsStartedCrash1));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &m_nStatsLastHitGameClockDays, sizeof(m_nStatsLastHitGameClockDays));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &m_nStatsLastHitGameClockHours, sizeof(m_nStatsLastHitGameClockHours));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &m_nStatsLastHitTimeOutHours, sizeof(m_nStatsLastHitTimeOutHours));
  CGenericGameStorage::LoadDataFromWorkBuffer(
      &m_nSpecialDJBanterPending, sizeof(m_nSpecialDJBanterPending));
  CGenericGameStorage::LoadDataFromWorkBuffer(&m_nSpecialDJBanterIndex,
                                              sizeof(m_nSpecialDJBanterIndex));

  // the sizes PC's saves have (#5854)
  SAVED_SIZE(m_nMusicTrackIndexHistory[0][0], 1);
  SAVED_SIZE(m_nIdentIndexHistory[0][0], 4);
  SAVED_SIZE(m_nAdvertIndexHistory[0][0], 4);
  SAVED_SIZE(m_nDJBanterIndexHistory[0][0], 4);
  SAVED_SIZE(m_nStatsCitiesPassed, 1);
  SAVED_SIZE(m_nStatsPassedCasino3, 1);
  SAVED_SIZE(m_nStatsPassedCasino6, 1);
  SAVED_SIZE(m_nStatsPassedCasino10, 1);
  SAVED_SIZE(m_nStatsPassedCat1, 1);
  SAVED_SIZE(m_nStatsPassedDesert1, 1);
  SAVED_SIZE(m_nStatsPassedDesert3, 1);
  SAVED_SIZE(m_nStatsPassedDesert5, 1);
  SAVED_SIZE(m_nStatsPassedDesert8, 1);
  SAVED_SIZE(m_nStatsPassedDesert10, 1);
  SAVED_SIZE(m_nStatsPassedFarlie3, 1);
  SAVED_SIZE(m_nStatsPassedLAFin2, 1);
  SAVED_SIZE(m_nStatsPassedMansion2, 1);
  SAVED_SIZE(m_nStatsPassedRyder2, 1);
  SAVED_SIZE(m_nStatsPassedRiot1, 1);
  SAVED_SIZE(m_nStatsPassedSCrash1, 1);
  SAVED_SIZE(m_nStatsPassedStrap4, 1);
  SAVED_SIZE(m_nStatsPassedSweet2, 1);
  SAVED_SIZE(m_nStatsPassedTruth2, 1);
  SAVED_SIZE(m_nStatsPassedVCrash2, 1);
  SAVED_SIZE(m_nStatsStartedBadlands, 1);
  SAVED_SIZE(m_nStatsStartedCat2, 1);
  SAVED_SIZE(m_nStatsStartedCrash1, 1);
  SAVED_SIZE(m_nStatsLastHitGameClockDays, 1);
  SAVED_SIZE(m_nStatsLastHitGameClockHours, 1);
  SAVED_SIZE(m_nStatsLastHitTimeOutHours, 1);
  SAVED_SIZE(m_nSpecialDJBanterPending, 1);
  SAVED_SIZE(m_nSpecialDJBanterIndex, 1);

  return true;
}

bool C3dMarkers::LoadUser3dMarkers() {
  for (int32 i = 0; i < MAX_NUM_USER_3DMARKERS; i++)
    CGenericGameStorage::LoadDataFromWorkBuffer(&ms_user3dMarkers[i],
                                                sizeof(user3dMarkers));
  return true;
}

bool C3dMarkers::SaveUser3dMarkers() {
  for (int32 i = 0; i < MAX_NUM_USER_3DMARKERS; i++)
    CGenericGameStorage::SaveDataToWorkBuffer(&ms_user3dMarkers[i],
                                              sizeof(user3dMarkers));
  return true;
}

// the ports write these whole in PC's 32-bit layout (#4421): CPed::Save's
// 0x18c, CVehicle::Save's sizeof on cl 13
static_assert(sizeof(CPedSaveStructure) == 0x18c,
              "CPedSaveStructure is 0x18c bytes in PC's saves");
static_assert(sizeof(CVehicleSaveStructure) == 0x68,
              "CVehicleSaveStructure is 0x68 bytes in PC's saves");
// and the rest of what this file writes whole, at the sizes cl 13 gives them on
// PC (#4468). None holds a pointer, a size_t or a long, so their layouts are
// the same on 64-bit Windows, 32-bit Linux and 64-bit Linux; these make a later
// change that would break that fail to compile in a port instead of writing
// saves PC can't read
static_assert(sizeof(CDamageManager) == 0x18,
              "CAutomobile's damage is 0x18 bytes in PC's saves");
static_assert(sizeof(CObjectSaveStructure) == 0x30,
              "CObjectSaveStructure is 0x30 bytes in PC's saves");
static_assert(sizeof(CPlayerPedDataSaveStructure) == 0x84,
              "CPlayerPedDataSaveStructure is 0x84 bytes in PC's saves");
static_assert(sizeof(CPlayerInfoSaveStructure) == 0x28,
              "CPlayerInfoSaveStructure is 0x28 bytes in PC's saves");
static_assert(sizeof(CZone) == 0x20, "CZone is 0x20 bytes in PC's saves");
static_assert(sizeof(CZoneInfo) == 0x11,
              "CZoneInfo is 0x11 bytes in PC's saves");
static_assert(sizeof(CStoredCar) == 0x40,
              "CStoredCar is 0x40 bytes in PC's saves");
static_assert(sizeof(CSaveGarage) == 0x50,
              "CSaveGarage is 0x50 bytes in PC's saves");
static_assert(sizeof(script_brain_struct) == 0x14,
              "script_brain_struct is 0x14 bytes in PC's saves");
static_assert(sizeof(connect_lods_objects) == 8,
              "connect_lods_objects is 8 bytes in PC's saves");
static_assert(sizeof(anim_group_attached_to_char) == 0x14,
              "anim_group_attached_to_char is 0x14 bytes in PC's saves");
static_assert(sizeof(CNodesSwitchedOnOrOff) == 0x1c,
              "CNodesSwitchedOnOrOff is 0x1c bytes in PC's saves");
static_assert(sizeof(CGangWarsSaveStructure) == 0x58,
              "CGangWarsSaveStructure is 0x58 bytes in PC's saves");
static_assert(sizeof(CGangInfo) == 0x10,
              "CGangInfo is 0x10 bytes in PC's saves");
static_assert(sizeof(CCarGenerator) == 0x20,
              "CCarGenerator is 0x20 bytes in PC's saves");
static_assert(sizeof(TSpecialPlate) == 0x10,
              "TSpecialPlate is 0x10 bytes in PC's saves");
static_assert(sizeof(CSetPiece) == 0x20,
              "CSetPiece is 0x20 bytes in PC's saves");
static_assert(sizeof(CStuntJump) == 0x44,
              "CStuntJump is 0x44 bytes in PC's saves");
static_assert(sizeof(C3dMarkers::user3dMarkers) == 0x1c,
              "user3dMarkers is 0x1c bytes in PC's saves");
