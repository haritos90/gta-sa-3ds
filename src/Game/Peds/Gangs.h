#pragma once

#include "../Core/dma.h"
#include "../Weapons/WeaponInfo.h"
#include "PedType.h"

// Android's (its Gangs.cpp:7-9, which zones.cpp and gangwars.cpp declare for
// themselves): each gang's colour
extern UInt8 gaGangColoursR[NUM_GANGS];
extern UInt8 gaGangColoursG[NUM_GANGS];
extern UInt8 gaGangColoursB[NUM_GANGS];

class CGangInfo {
public:
  int8 PedModelOverride;
  eWeaponType FirstWeapon;
  eWeaponType SecondWeapon;
  eWeaponType ThirdWeapon;
  CGangInfo();
  ~CGangInfo();
};

class CGangs {
public:
  static CGangInfo Gang[NUM_GANGS];
  static bool GangAttackWithCops[NUM_GANGS];
  static void Initialise();
  static void SetGangWeapons(Int16 GangIndex, Int32 FirstWeap, Int32 SecondWeap,
                             Int32 ThirdWeap);
  static void SetGangPedModelOverride(Int16 GangIndex, int8 PedModOverride);
  static uint32 ChooseGangPedModel(Int16 GangIndex);
  static bool Save();
  static bool Load();
  static void SetWillAttackPlayerWithCops(ePedType pedType, bool b);
  static bool GetWillAttackPlayerWithCops(ePedType pedType);
};
