#pragma once

#include <string.h>

#include "../Core/dma.h"

class CAcquaintance;
class CPedStats;
class CPedType;

enum eAcquaintanceType {
  ACQUAINTANCE_TYPE_PED_RESPECT,
  ACQUAINTANCE_TYPE_PED_LIKE,
  ACQUAINTANCE_TYPE_PED_IGNORE,
  ACQUAINTANCE_TYPE_PED_DISLIKE,
  ACQUAINTANCE_TYPE_PED_HATE,
  MAX_NUM_ACQUAINTANCE_TYPES,
};

enum ePedType {
  PEDTYPE_PLAYER1,
  PEDTYPE_PLAYER2,
  PEDTYPE_PLAYER_NETWORK,
  PEDTYPE_PLAYER_UNUSED,
  PEDTYPE_CIVMALE,
  PEDTYPE_CIVFEMALE,
  PEDTYPE_COP,
  PEDTYPE_GANG1,
  PEDTYPE_GANG2,
  PEDTYPE_GANG3,
  PEDTYPE_GANG4,
  PEDTYPE_GANG5,
  PEDTYPE_GANG6,
  PEDTYPE_GANG7,
  PEDTYPE_GANG8,
  PEDTYPE_GANG9,
  PEDTYPE_GANG10,
  PEDTYPE_DEALER,
  PEDTYPE_MEDIC,
  PEDTYPE_FIRE,
  PEDTYPE_CRIMINAL,
  PEDTYPE_BUM,
  PEDTYPE_PROSTITUTE,
  PEDTYPE_SPECIAL,
  PEDTYPE_MISSION1,
  PEDTYPE_MISSION2,
  PEDTYPE_MISSION3,
  PEDTYPE_MISSION4,
  PEDTYPE_MISSION5,
  PEDTYPE_MISSION6,
  PEDTYPE_MISSION7,
  PEDTYPE_MISSION8,
  PEDTYPE_LAST_PEDTYPE,
};

// the gangs, PEDTYPE_GANG1 to PEDTYPE_GANG10 (CGangs::Gang,
// CPopulation::ms_nNumGang). Real name unknown: Android has the literal
#define NUM_GANGS 10 // real name unknown

class CAcquaintance {
  uint32 m_nAcquaintances[MAX_NUM_ACQUAINTANCE_TYPES];

public:
  CAcquaintance() { Initialise(); }
  CAcquaintance(const CAcquaintance &);
  ~CAcquaintance() {}
  CAcquaintance &operator=(const CAcquaintance &src) {
    if (this != &src)
      From(src);
    return *this;
  }
  void Initialise() {
    int i;
    for (i = 0; i < MAX_NUM_ACQUAINTANCE_TYPES; i++)
      m_nAcquaintances[i] = 0;
  }
  void SetAcquaintances(int32 AcquaintanceType, uint32 acquaintances);
  uint32 GetAcquaintances(int32 AcquaintanceType) const;
  void SetAsAcquaintance(int32 AcquaintanceType,
                         uint32 AcquaintancePedTypeFlag);
  void ClearAsAcquaintance(int32 AcquaintanceType,
                           uint32 AcquaintancePedTypeFlag);
  void ClearAcquaintances(int32 AcquaintanceType);

private:
  // Last, as in libGTASA's DWARF (PedType.h:146, after operator= at 121).
  // operator= calls it, so under cl 13 operator= waits for it, as does the
  // function that first uses it: the original has operator='s copy in
  // gamelogic.cpp's late batch (441dd0, next to ??0CWeapon at 441e00), not
  // among the inlines at the unit's head
  void From(const CAcquaintance &src) {
    int i;
    for (i = 0; i < MAX_NUM_ACQUAINTANCE_TYPES; i++)
      m_nAcquaintances[i] = src.m_nAcquaintances[i];
  }
};

extern const char *aPedTypeNames[PEDTYPE_LAST_PEDTYPE];

class CPedType {
  CAcquaintance m_acquaintances;
  static CPedType *ms_apPedTypes;

public:
  static void Initialise();
  static void Shutdown();
  static void LoadPedData();
  static ePedType FindPedType(char *pString);
  static uint32 FindPedFlag(char *pString) {
    return GetPedFlag(FindPedType(pString));
  }
  static uint32 GetPedFlag(int32 nPedType);
  static const CAcquaintance &GetPedTypeAcquaintances(int32 PedType);
  static uint32 GetPedTypeAcquaintances(int32 AcquaintanceType, int32 PedType);
  static void SetPedTypeAsAcquaintance(int32 AcquaintanceType, int32 PedType,
                                       uint32 AcquaintancePedTypeFlag);
  static void ClearPedTypeAsAcquaintance(int32 AcquaintanceType, int32 PedType,
                                         uint32 AcquaintancePedTypeFlag);
  static void ClearPedTypeAcquaintances(int32 AcquaintanceType, int32 PedType);
  static bool IsFemaleType(const int32 PedTypeIndex) {
    return PedTypeIndex == PEDTYPE_PROSTITUTE ||
           PedTypeIndex == PEDTYPE_CIVFEMALE;
  }
  static bool IsGangType(const int32 PedTypeIndex) {
    return PedTypeIndex >= PEDTYPE_GANG1 && PedTypeIndex <= PEDTYPE_GANG10;
  }
  static bool Save();
  static bool Load();
  static bool PoliceDontCareAboutCrimesAgainstPedType(Int32 PedType);
};

enum ePedStats {
  PEDSTAT_PLAYER,
  PEDSTAT_COP,
  PEDSTAT_MEDIC,
  PEDSTAT_FIRE,
  PEDSTAT_GANG1,
  PEDSTAT_GANG2,
  PEDSTAT_GANG3,
  PEDSTAT_GANG4,
  PEDSTAT_GANG5,
  PEDSTAT_GANG6,
  PEDSTAT_GANG7,
  PEDSTAT_GANG8,
  PEDSTAT_GANG9,
  PEDSTAT_GANG10,
  PEDSTAT_STREET_GUY,
  PEDSTAT_SUIT_GUY,
  PEDSTAT_SENSIBLE_GUY,
  PEDSTAT_GEEK_GUY,
  PEDSTAT_OLD_GUY,
  PEDSTAT_TOUGH_GUY,
  PEDSTAT_STREET_GIRL,
  PEDSTAT_SUIT_GIRL,
  PEDSTAT_SENSIBLE_GIRL,
  PEDSTAT_GEEK_GIRL,
  PEDSTAT_OLD_GIRL,
  PEDSTAT_TOUGH_GIRL,
  PEDSTAT_TRAMP_MALE,
  PEDSTAT_TRAMP_FEMALE,
  PEDSTAT_TOURIST,
  PEDSTAT_PROSTITUTE,
  PEDSTAT_CRIMINAL,
  PEDSTAT_BUSKER,
  PEDSTAT_TAXIDRIVER,
  PEDSTAT_PSYCHO,
  PEDSTAT_STEWARD,
  PEDSTAT_SPORTSFAN,
  PEDSTAT_SHOPPER,
  PEDSTAT_OLDSHOPPER,
  PEDSTAT_BEACH_GUY,
  PEDSTAT_BEACH_GIRL,
  PEDSTAT_SKATER,
  PEDSTAT_STD_MISSION,
  PEDSTAT_COWARD,
  PEDSTAT_NUM,
};

// a CPedStats::m_nStatFlags bit: a ped with it cowers when a gun is pointed at
// him (CTaskComplexThreatResponse), where the others put their hands up. Real
// name unknown: Android has the literal
#define PEDSTAT_FLAG_COWERS 0x80 // real name unknown
#define PED_STAT_NAME_SIZE                                                     \
  24 // real name unknown: a ped stat's name in pedstats.dat, its terminator
     // included

class CPedStats {
public:
  ePedStats m_ePedStatType;
  char m_sPedStatName[PED_STAT_NAME_SIZE];
  float m_fFleeDistance;
  float m_fMaxHeadingChange;
  int8 m_nFear;
  int8 m_nTemper;
  int8 m_nLawfulness;
  int8 m_nSexiness;
  float m_fAttackMult;
  float m_fDefendMult;
  uint16 m_nStatFlags;
  int8 m_iDefaultDecisionMaker;
  static CPedStats *ms_apPedStats;
  static void Initialise();
  static void Shutdown();
  static void LoadPedStats();
  static CPedStats *GetPedStatInfo(char *pString);
  static CPedStats *GetPedStatInfo(int32 nStatType) {
    return &ms_apPedStats[nStatType];
  }
  static ePedStats GetPedStatType(char *pString);
  static Int32 FindIndexWithPedStat(CPedStats *pTestPointer);
};
