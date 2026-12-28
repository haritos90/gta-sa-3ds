#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"

// The attribute zones' flags (cull.ipl's flags column), as Android's zonecull.h
// names them after the accessors and code that test them (0x20 has no user we
// know of). Real names unknown: Android's names are its own
#define ATTRZONE_CAMCLOSEIN 0x1
#define ATTRZONE_STAIRS 0x2
#define ATTRZONE_1STPERSON 0x4
#define ATTRZONE_NORAIN 0x8
#define ATTRZONE_NOPOLICE 0x10
#define ATTRZONE_LOADCOLLISION 0x40
#define ATTRZONE_TUNNELTRANSITION 0x80 // the outside is drawn too
#define ATTRZONE_POLICEABANDONCARS 0x100
#define ATTRZONE_INROOMFORAUDIO 0x200
#define ATTRZONE_FEWERPEDS 0x400
#define ATTRZONE_TUNNEL 0x800
#define ATTRZONE_MILITARYZONE 0x1000 // the player gets five stars
#define ATTRZONE_INTUNNELNESS                                                  \
  0x2000 // CWeather::UpdateInTunnelness darkens the camera's view
#define ATTRZONE_EXTRAAIRRESISTANCE 0x4000
#define ATTRZONE_FEWERCARS 0x8000

// CCullZones' zone arrays. Real names unknown: Android has the literals
#define NUM_ATTRIBUTE_ZONES 1300      // real name unknown
#define NUM_TUNNEL_ATTRIBUTE_ZONES 40 // real name unknown
#define NUM_MIRROR_ATTRIBUTE_ZONES 72 // real name unknown
// CMirrorAttributeZone::MirrorNormalX/Y/Z: the normal's components in
// hundredths, in an Int8 each. Real name unknown
#define MIRROR_NORMAL_SCALE 100.0f // real name unknown
// CCullZones::Update looks the zones up every eighth frame, the camera's on one
// frame and the player's on another. Real names unknown: Android has the
// literals
#define CULLZONES_UPDATE_FRAME_MASK 7   // real name unknown
#define CULLZONES_UPDATE_CAMERA_FRAME 2 // real name unknown
#define CULLZONES_UPDATE_PLAYER_FRAME 6 // real name unknown

class CZoneDef {
public:
  Int16 CornerX; // 0x0
  Int16 CornerY; // 0x2
  Int16 Vec1X;   // 0x4
  Int16 Vec1Y;   // 0x6
  Int16 Vec2X;   // 0x8
  Int16 Vec2Y;   // 0xa
  Int16 MinZ;    // 0xc
  Int16 MaxZ;    // 0xe

  bool IsPointWithin(CVector TestCoors);
  CVector FindCenter();
  void FindBoundingBox(CVector *pMin, CVector *pMax);
};

class CAttributeZone {
public:
  CZoneDef ZoneDef; // 0x0
  Int16 Flags;      // 0x10
};

// The DWARF's anonymous enum (zonecull.h:77), as Android's zonecull.h has it:
// CMirrorAttributeZone::Flags' and CMirrors::MirrorFlags' bits
enum {
  MIRROR_FLAGS_NONE,
  MIRROR_FLAGS_MIRROR,
  MIRROR_FLAGS_SCREENS_1,
  MIRROR_FLAGS_SCREENS_2 = 4,
  MIRROR_FLAGS_SCREENS_3 = 8,
  MIRROR_FLAGS_SCREENS_4 = 16,
  MIRROR_FLAGS_SCREENS_5 = 32,
  MIRROR_FLAGS_SCREENS_6 = 64,
};

class CMirrorAttributeZone {
public:
  CZoneDef ZoneDef;   // 0x0
  float MirrorV;      // 0x10
  Int8 MirrorNormalX; // 0x14
  Int8 MirrorNormalY; // 0x15
  Int8 MirrorNormalZ; // 0x16
  Int8 Flags;         // 0x17
};

class CCullZones {
public:
  static Int32 NumAttributeZones;
  static Int32 NumMirrorAttributeZones;
  static Int32 NumTunnelAttributeZones;
  static Int32 CurrentFlags_Camera;
  static Int32 CurrentFlags_Player;
  static bool bMilitaryZonesDisabled;
  static CAttributeZone aAttributeZones[NUM_ATTRIBUTE_ZONES];
  static CAttributeZone aTunnelAttributeZones[NUM_TUNNEL_ATTRIBUTE_ZONES];
  static CMirrorAttributeZone aMirrorAttributeZones[NUM_MIRROR_ATTRIBUTE_ZONES];
  static bool bRenderCullzones;

  static void Init();
  static void Update();
  static Int32 FindAttributesForCoors(CVector TestCoors);
  static Int32 FindTunnelAttributesForCoors(CVector TestCoors);
  static CMirrorAttributeZone *FindMirrorAttributesForCoors(CVector TestCoors);
  static CAttributeZone *FindZoneWithStairsAttributeForPlayer();
  static void AddCullZone(const CVector &posn, float ArgVec1X, float ArgVec1Y,
                          float ArgMinZ, float ArgVec2X, float ArgVec2Y,
                          float ArgMaxZ, UInt16 ArgFlags,
                          Int16 ArgWantedLevelDrop);
  static void AddMirrorAttributeZone(const CVector &posn, float ArgVec1X,
                                     float ArgVec1Y, float ArgMinZ,
                                     float ArgVec2X, float ArgVec2Y,
                                     float ArgMaxZ, UInt16 ArgFlags,
                                     float ArgMirrorV, float ArgMirrorNormalX,
                                     float ArgMirrorNormalY,
                                     float ArgMirrorNormalZ);
  static void AddTunnelAttributeZone(const CVector &posn, float ArgVec1X,
                                     float ArgVec1Y, float ArgMinZ,
                                     float ArgVec2X, float ArgVec2Y,
                                     float ArgMaxZ, UInt16 ArgFlags);
  static bool8 CamCloseInForPlayer();
  static bool CamStairsForPlayer();
  static bool Cam1stPersonForPlayer();
  static bool NoPolice();
  static bool PoliceAbandonCars();
  static bool InRoomForAudio();
  static bool FewerCars();
  static bool FewerPeds();
  static bool CamNoRain();
  static bool PlayerNoRain();
  static bool DoINeedToLoadCollision();
  static bool DoExtraAirResistanceForPlayer();
};
