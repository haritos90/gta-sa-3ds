#pragma once

#include "dma.h"

class CLocalisation {
public:
  static bool8 frenchGame;
  static bool8 germanGame;
  static bool8 nastyGame;
  static void Initialise();
  static void SetNormalGame();
  static void SetGermanGame();
  static void SetFrenchGame();
  static bool8 GermanGame();
  static bool8 FrenchGame();
  static bool8 Metric();
  static bool8 Blood();
  static bool8 Porn();
  static bool8 ScreamsFromKills();
  static bool8 Prostitutes();
  static bool8 KickingWhenDown();
  static bool8 ShootLimbs();
  static bool8 KnockDownPeds();
  static bool8 KillFrenzy();
  static bool8 StealFromDeadPed();
  static bool8 PedsOnFire();
  static bool8 KillPeds();
};
