#pragma once

#include "../Core/dma.h"
#include "../Weapons/WeaponInfo.h"

class CPed;
class CVehicle;

// RegisteredKills' size: a count per model for each of the two players. The ped
// models (and the weapons') come before the vehicles', which start at 400. Real
// names unknown: Android has the literals
#define DARKEL_NUM_MODELS 800          // real name unknown
#define DARKEL_NUM_PLAYERS 2           // real name unknown
#define DARKEL_FIRST_VEHICLE_MODEL 400 // real name unknown

// ModelToKill's special values: any ped, any vehicle, any bike. Real names
// unknown: Android has the literals
#define DARKEL_ANY_PED (-1)     // real name unknown
#define DARKEL_ANY_VEHICLE (-2) // real name unknown
#define DARKEL_ANY_BIKE (-3)    // real name unknown

// the frenzy's messages (times in ms since it started), the countdown and its
// beeps in the last seconds, and the ammo given for it. Real names unknown:
// Android has the literals
#define DARKEL_START_MESSAGE_DELAY 3000 // real name unknown
#define DARKEL_START_MESSAGE_END 11000  // real name unknown
#define DARKEL_SCRIPT_START_MESSAGE_END                                        \
  8000 // real name unknown: without the standard sound and messages
#define DARKEL_PASSED_MESSAGE_END 5000 // real name unknown
#define DARKEL_BIG_MESSAGE_TIME 3000   // real name unknown
#define DARKEL_TIMER_FLASH_TIME                                                \
  4000 // real name unknown: the countdown flashes below it
#define DARKEL_TIMER_BEEP_SECONDS 12 // real name unknown
#define DARKEL_FADE_TIME 500         // real name unknown: CalcFade's
#define DARKEL_FRENZY_AMMO 30000     // real name unknown

// the countdown's and the kill count's place on screen, below the HUD's health.
// Real names unknown: Android has the literals
#define DARKEL_TEXT_SCALE_X 0.5f      // real name unknown
#define DARKEL_TIMER_Y 148.0f         // real name unknown
#define DARKEL_KILLS_Y_OFFSET 20.0f   // real name unknown
#define DARKEL_PLAYER2_Y_OFFSET 72.0f // real name unknown
#define DARKEL_HEALTH_Y_ADJUST                                                 \
  12 // real name unknown: GetYPosBasedOnHealth's adjuster

// the respect a kill gives or takes. Real names unknown: Android has the
// literals
#define DARKEL_COP_KILL_RESPECT 1.5f // real name unknown: a cop or a dealer
#define DARKEL_ENEMY_GANG_KILL_RESPECT 0.75f   // real name unknown
#define DARKEL_FRIENDLY_GANG_KILL_RESPECT 5.0f // real name unknown
#define DARKEL_RECRUIT_KILLED_RESPECT 2.0f // real name unknown: by someone else

class CDarkel {
public:
  // the DWARF's anonymous enum in CDarkel (darkel.h:31), Status's values
  enum {
    DARKSTAT_INITIALLY,
    DARKSTAT_FRENZYONGOING,
    DARKSTAT_FRENZYPASSED,
    DARKSTAT_FRENZYFAILED,
    DARKSTAT_2PFRENZYONGOING,
  };

  static UInt16 Status;
  static eWeaponType WeaponType;
  static int32 ModelToKill;
  static int32 ModelToKill2;
  static int32 ModelToKill3;
  static int32 ModelToKill4;
  static int32 KillsNeeded;
  static int32 TimeLimit;
  static int32 PreviousTime;
  static uint32 TimeOfFrenzyStart;
  static eWeaponType InterruptedWeaponTypeSelected;
  static eWeaponType InterruptedWeaponType;
  static int32 AmmoInterruptedWeapon;
  static GxtChar *pStartMessage;
  static int16 RegisteredKills[DARKEL_NUM_MODELS][DARKEL_NUM_PLAYERS];
  static bool bStandardSoundAndMessages;
  static bool bNeedHeadShot;
  static bool bProperKillFrenzy;
  static void Init();
  static void Update();
  static void DrawMessages();
  static uint16 ReadStatus();
  static void StartFrenzy(eWeaponType ArgWeaponType, Int32 ArgTimeLimit,
                          UInt16 NumKillsRequired, Int32 ArgModelToKill,
                          GxtChar *pArgStartMessage, Int32 Arg2ndModelToKill,
                          Int32 Arg3rdModelToKill, Int32 Arg4thModelToKill,
                          bool ArgStandardSoundAndMessages,
                          bool bArgNeedHeadShot);
  static void RegisterKillByPlayer(const CPed *pKilledPed,
                                   eWeaponType WeaponUsed, bool bHeadShot,
                                   Int32 PlayerNo);
  static void RegisterKillNotByPlayer(const CPed *pKilledPed,
                                      eWeaponType WeaponUsed);
  static void RegisterCarBlownUpByPlayer(CVehicle *pDestroyedAuto,
                                         Int32 Player);
  static bool ThisPedShouldBeKilledForFrenzy(const CPed *pPed);
  static bool ThisVehicleShouldBeKilledForFrenzy(const CVehicle *pVeh);
  static bool FrenzyOnGoing();
  static void ResetOnPlayerDeath();
  static void FailKillFrenzy();
  static void ResetModelsKilledByPlayer(Int32 PlayerIndex);
  static int16 QueryModelsKilledByPlayer(Int32 ModelIndex, Int32 PlayerIndex);
  static int32 FindTotalPedsKilledByPlayer(Int32 PlayerIndex);
  static uint8 CalcFade(UInt32 Time, UInt32 Start, UInt32 End);
  static void DealWithWeaponChangeAtEndOfFrenzy();
  static bool CheckDamagedWeaponType(Int32 DamagedBy, Int32 GeneralWeaponType);
};
