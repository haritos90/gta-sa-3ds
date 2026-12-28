// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

class CZone;
class CZoneInfo;

// the gangs a gang war is about (CZoneInfo::aGangStrengths' index,
// PEDTYPE_GANG1 + gang): the Ballas and the Vagos fight the player's Families.
// Real names unknown: Android has the literals
#define GANGWAR_BALLAS 0   // real name unknown
#define GANGWAR_FAMILIES 1 // real name unknown: the player's gang
#define GANGWAR_VAGOS 2    // real name unknown
#define GANGWAR_GANG_4TH 3 // real name unknown: PEDTYPE_GANG4
#define GANGWAR_GANG_5TH 4 // real name unknown: PEDTYPE_GANG5

// the array sizes: the zones a script can limit the wars to, and the three
// gangs the territory ratings rank. Real names unknown: Android has the
// literals
#define GANGWAR_MAX_SPECIFIC_ZONES 6 // real name unknown
#define GANGWAR_NUM_GANG_RATINGS 3   // real name unknown

// TellGangMembersTo's orders. Real names unknown: Android has the literals
#define GANGWAR_TELL_ATTACK_PLAYER 0 // real name unknown
#define GANGWAR_TELL_WANDER 1        // real name unknown

// the offensive war: the provocation (one per gang member killed) that starts
// it, the ferocity the enemies' strength gives its waves, the delays between
// the waves and the influence each won wave takes from the enemy. Real names
// unknown: Android has the literals
#define GANGWAR_PROVOCATION_DECAY 0.0005f // real name unknown: per time step
#define GANGWAR_PROVOCATION_TRIGGER 2.1f  // real name unknown
#define GANGWAR_STRENGTH_PER_FEROCITY 15  // real name unknown
#define GANGWAR_MAX_STRENGTH_FEROCITY 2   // real name unknown
#define GANGWAR_LOW_TERRITORY_FRAC                                             \
  0.4f // real name unknown: at or below it the waves are the weakest
#define GANGWAR_HIGH_TERRITORY_FRAC                                            \
  0.5f // real name unknown: at or above it the waves are the fiercest
#define GANGWAR_MAX_FEROCITY 5               // real name unknown
#define GANGWAR_SOLE_GANG_STRENGTH_DIVISOR 3 // real name unknown
#define GANGWAR_WAVE_DELAY 10000             // real name unknown
#define GANGWAR_WAVE_INFLUENCE_GAIN 0.3f     // real name unknown
#define GANGWAR_WIN_RESPECT 45.0f            // real name unknown
#define GANGWAR_LOSE_RESPECT 30.0f           // real name unknown
#define GANGWAR_MESSAGE_TIME 4500            // real name unknown
#define GANGWAR_ZONE_MARGIN                                                    \
  50.0f // real name unknown: how far out of the zone the player may go
#define GANGWAR_FLEE_TIME                                                      \
  30000 // real name unknown: out of the zone this long, the war is lost
#define GANGWAR_FLEE_WARN_TIME 10000            // real name unknown
#define GANGWAR_TERRITORY_UPDATE_FRAME_MASK 255 // real name unknown
#define GANGWAR_TERRITORY_UPDATE_FRAME 56       // real name unknown

// the defensive war: the time till the next attack (shorter after a won
// offensive war, counting slower outside Los Santos), the time the player has
// to get there and the influence won or lost. Real names unknown: Android has
// the literals
#define GANGWAR_ATTACK_TIME 1080000            // real name unknown: 18 minutes
#define GANGWAR_ATTACK_TIME_MIN_SCALE 0.6f     // real name unknown
#define GANGWAR_ATTACK_TIME_MAX_SCALE 1.5f     // real name unknown
#define GANGWAR_MIN_TIME_TILL_ATTACK 30000.0f  // real name unknown
#define GANGWAR_WIN_ATTACK_DELAY_CUT 240000.0f // real name unknown
#define GANGWAR_NON_LA_ATTACK_TIMER_RATE 0.06f // real name unknown
#define GANGWAR_FIGHT_TIME_BASE 240000.0f      // real name unknown
#define GANGWAR_FIGHT_TIME_PER_UNIT                                            \
  200.0f // real name unknown: per unit of distance to the point of attack
#define GANGWAR_DEFEND_TRIGGER_RANGE 70.0f    // real name unknown
#define GANGWAR_DEFEND_EXTRA_FIGHT_TIME 30000 // real name unknown
#define GANGWAR_NO_SHOW_ENEMY_INFLUENCE 30    // real name unknown
#define GANGWAR_DEFEND_WIN_INFLUENCE 10       // real name unknown
#define GANGWAR_INFLUENCE_PER_SURVIVOR                                         \
  3 // real name unknown: the enemy's gain per attacker left
#define GANGWAR_STREAM_GANGS_RANGE 150.0f // real name unknown
// the point of attack's blip flashes faster as the fight timer runs out: the
// time shifted down this many bits
#define GANGWAR_BLIP_FLASH_TIME_LONG 120000  // real name unknown
#define GANGWAR_BLIP_FLASH_TIME_MEDIUM 60000 // real name unknown
#define GANGWAR_BLIP_FLASH_TIME_SHORT 30000  // real name unknown
#define GANGWAR_BLIP_FLASH_SHIFT_LONG 10     // real name unknown
#define GANGWAR_BLIP_FLASH_SHIFT_MEDIUM 9    // real name unknown
#define GANGWAR_BLIP_FLASH_SHIFT_SHORT 8     // real name unknown
#define GANGWAR_BLIP_FLASH_SHIFT_URGENT 7    // real name unknown

// PickZoneToAttack's choice: an enemy zone this strong near a player's zone
// this strong, never the one around Grove Street's point. Real names unknown:
// Android has the literals
#define GANGWAR_ATTACK_MIN_ENEMY_STRENGTH 20  // real name unknown
#define GANGWAR_ATTACK_MIN_PLAYER_STRENGTH 15 // real name unknown
#define GANGWAR_HOME_X 2500.0f                // real name unknown
#define GANGWAR_HOME_Y (-1666.0f)             // real name unknown
#define GANGWAR_ATTACK_ZONE_RANGE 10.0f       // real name unknown
#define GANGWAR_ATTACK_POINT_Z 10.0f          // real name unknown
#define GANGWAR_ATTACK_MIN_PLAYER_DIST 60.0f  // real name unknown
// the zones' strengths: a gang weaker than this is wiped out, and defending
// can't take the player above the cap
#define GANGWAR_MIN_GANG_STRENGTH 4    // real name unknown
#define GANGWAR_MAX_PLAYER_STRENGTH 55 // real name unknown

// the gang members told to wander. Real names unknown: Android has the literals
#define GANGWAR_WANDER_CAR_SPEED 10.0f // real name unknown
#define GANGWAR_WANDER_MIN_TIME 5000   // real name unknown

// CreateAttackWave: two groups somewhere off screen around the player, their
// size grows with the ferocity and the difficulty, then a drive-by car. Real
// names unknown: Android has the literals
#define GANGWAR_NODES_LOADED_RANGE 20.0f // real name unknown
#define GANGWAR_NO_GROUP_COORS 999999.9f // real name unknown
#define GANGWAR_GROUP_COORS_TRIES 20     // real name unknown
#define GANGWAR_WAVE_CREATION_DIST 50.0f // real name unknown: on and off screen
#define GANGWAR_WAVE_VISIBLE_RADIUS 7.0f // real name unknown
#define GANGWAR_GROUP_SEPARATION 15.0f   // real name unknown
#define GANGWAR_GROUP_SPACING 1.2f       // real name unknown
#define GANGWAR_GROUP_DIFFICULTY_SCALE 0.3f // real name unknown
#define GANGWAR_GROUP_BASE_SCALE 0.7f       // real name unknown
#define GANGWAR_GROUP_BASE_SIZE 3           // real name unknown
#define GANGWAR_TRAINING_GROUP_SIZE 2       // real name unknown
#define GANGWAR_MAX_FEROCITY_GROUP_SIZE 10  // real name unknown
#define GANGWAR_GROUP_SCATTER 1.5f          // real name unknown
#define GANGWAR_PED_GROUND_OFFSET 1.3f      // real name unknown
#define GANGWAR_FIRST_WEAPON_ROLL_MIN                                          \
  0.3f // real name unknown: negated; above the difficulty, the first weapon
#define GANGWAR_FIRST_WEAPON_ROLL_MAX 1.3f     // real name unknown
#define GANGWAR_WEAPON_AMMO 5000               // real name unknown
#define GANGWAR_WAVE_ACCURACY_DIFFICULTY 25.0f // real name unknown
#define GANGWAR_WAVE_ACCURACY_BASE 70.0f       // real name unknown
#define GANGWAR_WAVE_PED_HEALTH 120.0f         // real name unknown
#define GANGWAR_PED_BLIP_SCALE 2               // real name unknown
#define GANGWAR_DRIVER_BLIP_SCALE 3            // real name unknown
#define GANGWAR_PICKUP_SCATTER 2.0f            // real name unknown
#define GANGWAR_PICKUP_GROUND_OFFSET 0.75f     // real name unknown
#define GANGWAR_DRIVEBY_CRUISE_SPEED 10        // real name unknown
#define GANGWAR_DRIVEBY_STRAIGHT_LINE_DIST 30  // real name unknown
#define GANGWAR_DRIVEBY_AMMO 1500              // real name unknown
#define GANGWAR_DRIVEBY_ABORT_RANGE 100.0f     // real name unknown
#define GANGWAR_DRIVEBY_FREQUENCY 50           // real name unknown
#define GANGWAR_WAVE_NEARBY_RANGE                                              \
  45.0f // real name unknown: AttackWaveOvercome's

// CreateDefendingGroup: a ring of peds and three cars at the path node nearest
// the point of attack. Real names unknown: Android has the literals
#define GANGWAR_DEFEND_NODE_RANGE 400.0f         // real name unknown
#define GANGWAR_DEFEND_MIN_PLAYER_DIST 40.0f     // real name unknown
#define GANGWAR_DEFEND_SIZE_DIFFICULTY 0.4f      // real name unknown
#define GANGWAR_DEFEND_SIZE_BASE 0.6f            // real name unknown
#define GANGWAR_DEFEND_MAX_PEDS 10.0f            // real name unknown
#define GANGWAR_DEFEND_RING_MIN 2.0f             // real name unknown
#define GANGWAR_DEFEND_RING_MAX 5.0f             // real name unknown
#define GANGWAR_DEFEND_ACCURACY_BASE 90.0f       // real name unknown
#define GANGWAR_DEFEND_ACCURACY_DIFFICULTY 60.0f // real name unknown
#define GANGWAR_DEFEND_NUM_WEAPONS                                             \
  4 // real name unknown: pistol, micro uzi, shotgun and MP5 in turn
#define GANGWAR_DEFEND_NUM_CARS 3                // real name unknown
#define GANGWAR_DEFEND_CAR_NODE_RANGE 100.0f     // real name unknown
#define GANGWAR_DEFEND_CAR_MIN_PLAYER_DIST 25.0f // real name unknown

class CGangWars {
public:
  // From the DWARF: two anonymous enums in the original's CGangWars (gangwars.h
  // lines 59 and 61), State's and State2's values
  enum {
    GW_INACTIVE,
    GW_CLEARINGSTREETS,
    GW_WAVE1,
    GW_WAIT_FOR_WAVE2,
    GW_WAVE2,
    GW_WAIT_FOR_WAVE3,
    GW_WAVE3,
  };
  enum {
    GW2_INACTIVE,
    GW2_WAITINGFORPLAYER,
    GW2_FIGHT,
  };

  static bool bGangWarsActive;
  static bool bTrainingMission;
  static Int32 ZoneInfoForTraining;
  static Int32 State;
  static UInt32 TimeStarted;
  static float Provocation;
  static CZoneInfo *pZoneInfoToFightOver;
  static CZone *pZoneToFightOver;
  static CVector CoorsOfPlayerAtStartOfWar;
  static Int32 Gang1;
  static Int32 Gang2;
  static Int32 WarFerocity;
  static UInt32 LastTimeInArea;
  static Int32 State2;
  static float TimeTillNextAttack;
  static CVector PointOfAttack;
  static Int32 FightTimer;
  static Int32 RadarBlip;
  static bool bPlayerIsCloseby;
  static bool bCanTriggerGangWarWhenOnAMission;
  static float TerritoryUnderControlPercentage;
  static float Difficulty;
  static Int32 NumSpecificZones;
  static Int32 aSpecificZones[GANGWAR_MAX_SPECIFIC_ZONES];
  static Int32 GangRatings[GANGWAR_NUM_GANG_RATINGS];
  static Int32 GangRatingStrength[GANGWAR_NUM_GANG_RATINGS];
  static bool bIsPlayerOnAMission;
  static void CheerVictory();
  static void InitAtStartOfGame();
  static void StartOffensiveGangWar();
  static void StartDefensiveGangWar();
  static void DoStuffWhenPlayerVictorious();
  static void Update();
  static void AddKillToProvocation(Int32 PedType);
  static bool DontCreateCivilians();
  static void EndGangWar(const bool bMakePedsWanderAway);
  static void ClearTheStreets();
  static void TellGangMembersTo(Int32 ToDoWhat);
  static bool PedStreamedInForThisGang(Int32 Gang);
  static bool PickStreamedInPedForThisGang(Int32 Gang, Int32 *pMI);
  static bool CreateAttackWave(Int32 Ferocity, Int32 Number);
  static bool CreateDefendingGroup(Int32 Ferocity);
  static bool AttackWaveOvercome();
  static Int32 ReleasePedsInAttackWave(bool bKillAllBlips,
                                       const bool bMakePedsWanderAway);
  static void ReleaseCarsInAttackWave();
  static void SetGangWarsActive(bool bActive);
  static void SwitchGangWarsActive();
  static bool GangWarGoingOn();
  static bool GangWarFightingGoingOn();
  static bool MakePlayerGainInfluenceInZone(float Perc);
  static void MakeEnemyGainInfluenceInZone(Int32 Gang, Int32 Points);
  static void StrengthenPlayerInfluenceInZone(Int32 Amount);
  static bool DoesPlayerControlThisZone(CZoneInfo *pZoneInfo);
  static bool PickZoneToAttack();
  static void TellStreamingWhichGangsAreNeeded(Int32 *pRequiredGangs);
  static UInt32 CalculateTimeTillNextAttack();
  static float GetTerritoryUnderControlPercentage() {
    return TerritoryUnderControlPercentage;
  }
  static void UpdateTerritoryUnderControlPercentage();
  static Bool8 CanPlayerStartAGangWarHere(CZoneInfo *pZoneToTest);
  static void ClearSpecificZonesToTriggerGangWar();
  static void SetSpecificZoneToTriggerGangWar(Int32 Zone);
  static bool Save();
  static bool Load();
};

// libGTASA's DWARF declares it here (gangwars.h:79), not in a save-structures
// header 0x58 bytes: PC's ends after the territory percentage and the
// difficulty, where Android's goes on to the training mission
class CGangWarsSaveStructure {
public:
  bool m_bGangWarsActive;
  Int32 m_State;
  UInt32 m_TimeStarted;
  Int32 m_ZoneInfoToFightOver;
  Int32 m_ZoneToFightOver;
  CVector m_CoorsOfPlayerAtStartOfWar;
  Int32 m_Gang1;
  Int32 m_Gang2;
  Int32 m_WarFerocity;
  UInt32 m_LastTimeInArea;
  Int32 m_State2;
  float m_TimeTillNextAttack;
  CVector m_PointOfAttack;
  Int32 m_FightTimer;
  Int32 m_RadarBlip;
  bool m_bPlayerIsCloseby;
  float m_TerritoryUnderControlPercentage;
  // libGTASA's DWARF name (0x54 there too, after
  // m_TerritoryUnderControlPercentage); Android's Construct/Extract copy
  // CGangWars::Difficulty through it as ours do (was m_f54)
  float m_Difficulty; // 0x54
public:
  void Construct();
  void Extract();
};
