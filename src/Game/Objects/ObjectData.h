// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include <rwcore.h>

class FxSystemBP_c;

// CObjectData::ms_aObjectInfo's size: the five built-in entries, then
// object.dat's
#define NUM_OBJECT_INFOS 160 // real name unknown
// the built-in entries CObjectData::Initialise sets up ahead of object.dat's
// (Android has the literals)
#define OBJECT_INFO_DEFAULT                                                    \
  0 // real name unknown: the default object, the camera collides with it
#define OBJECT_INFO_NO_CAMERA_COLLISION                                        \
  1 // real name unknown: the default, CAMERA_DISALLOW_COLLISION
#define OBJECT_INFO_FENCE 2 // real name unknown: the default, OB_COL_FENCE
#define OBJECT_INFO_FENCE_NO_CAMERA_COLLISION                                  \
  3 // real name unknown: OB_COL_FENCE and CAMERA_DISALLOW_COLLISION
#define OBJECT_INFO_GRENADE 4 // real name unknown: the default, OB_COL_GRENADE
#define NUM_BUILTIN_OBJECT_INFOS                                               \
  5 // real name unknown: object.dat's entries start here
// CObjectInfo::m_fxMode, object.dat's effect column: when the object's effect
// plays
#define OBJECT_FX_NONE 0               // real name unknown
#define OBJECT_FX_ON_HIT 1             // real name unknown
#define OBJECT_FX_ON_DESTROY 2         // real name unknown
#define OBJECT_FX_ON_HIT_AND_DESTROY 3 // real name unknown
// the mass of an object that doesn't move (CObjectData::SetObjectData's
// default); a mass from OBJECT_INFINITE_MASS_MIN up counts as infinite
#define OBJECT_INFINITE_MASS 99999.0f     // real name unknown
#define OBJECT_INFINITE_MASS_MIN 99998.0f // real name unknown

class CObjectInfo {
public:
  float m_fMass;
  float m_fTurnMass;
  float m_fAirResistance;
  float m_fElasticity;
  float m_fBuoyancyConstant;
  float m_fUprootLimit;
  float m_fCollisionDamageMultiplier;
  uint8 m_nCollisionDamageEffect;
  uint8 m_nCollisionSpecial;
  uint8 m_CamAvoidThis;
  uint8 m_causesExplosion;
  uint8 m_fxMode;
  RwV3d m_fxOffset;
  FxSystemBP_c *m_pFxSysBP;
  float m_smashMult;
  float m_breakVelX;
  float m_breakVelY;
  float m_breakVelZ;
  float m_breakVelRand;
  int32 m_gunBreakMode;
  uint8 m_produceSparks;
};

class CObject;

class CObjectData {
public:
  static CObjectInfo ms_aObjectInfo[NUM_OBJECT_INFOS];
  static void Initialise(const char *pFilename, bool bReload);
  static void SetObjectData(int32 nModelIndex, CObject &obj);
};
