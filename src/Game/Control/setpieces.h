// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector2D.h"

class CAutomobile;
class CCopPed;

// CSetPiece keeps its coordinates in quarter units, in Int16s. Real name
// unknown: Android has the literal
#define SETPIECE_COORS_SCALE 4.0f // real name unknown

// CSetPieces::Update's batches (each frame updates one eighth of the set
// pieces) and CSetPiece's tuning: the wanted levels that set them off, the cop
// cars' speeds, and the timings (ms)
#define SETPIECE_UPDATE_BATCHES 8 // real name unknown
#define SETPIECE_REACTIVATE_TIME                                               \
  40000 // real name unknown: a set piece goes off again after this
#define SETPIECE_ON_FOOT_MIN_WANTED                                            \
  1 // real name unknown: for the ones sent at a player on foot
#define SETPIECE_IN_CAR_MIN_WANTED                                             \
  2 // real name unknown: for the ones sent at the player's car
#define SETPIECE_ALLEY_CRUISE_SPEED                                            \
  4 // real name unknown: SP_TWOCOPCARSINALLEY's
#define SETPIECE_ALLEY_FAST_CRUISE_SPEED                                       \
  24 // real name unknown: SP_TWOFASTCOPCARSINALLEY's
#define SETPIECE_SIDE_CRUISE_SPEED                                             \
  16 // real name unknown: the cars coming out from the side
#define SETPIECE_ALLEY_KEEP_TIME                                               \
  25000 // real name unknown: the alley cars' DontUseSmallerRemovalRange
#define SETPIECE_KEEP_TIME                                                     \
  10000 // real name unknown: the others' DontUseSmallerRemovalRange
#define SETPIECE_GO_FORWARD_TIME                                               \
  100 // real name unknown: the cars from the side drive forward this long first

// TryToGenerateCopCar and TryToGenerateCopPed: the ground test's vertical line
// and the clear space they need
#define SETPIECE_GROUND_PROBE_Z                                                \
  1000.0f // real name unknown: from this height down to its negative
#define SETPIECE_MAX_COLLIDING                                                 \
  16 // real name unknown: FindObjectsKindaColliding's maximum
#define SETPIECE_COP_PED_Z_OFFSET 0.9f // real name unknown: above the ground
#define SETPIECE_COP_PED_RADIUS 0.6f   // real name unknown

// 0x20 bytes
class CSetPiece {
public:
  // Type's values: the DWARF's anonymous enum inside the class
  // (setpieces.h:34). The script's ADD_SET_PIECE passes them as numbers. Were
  // Android's invented SETPIECE_* names
  enum {
    SP_NONE,
    SP_TWOCOPCARSINALLEY, // two cop cars drive slowly at a player on foot
    SP_CARBLOCKINGPLAYERFROMSIDE, // a cop car comes out to block the player's
                                  // car
    SP_CARRAMMINGPLAYERFROMSIDE,  // a cop car comes out to ram the player's car
    SP_CREATECOPPERONFOOT,        // a cop runs at a player on foot
    SP_CREATETWOCOPPERSONFOOT,    // two cops run at a player on foot
    SP_TWOCARSBLOCKINGPLAYERFROMSIDE, // two cop cars come out to block the
                                      // player's car
    SP_TWOCARSRAMMINGPLAYERFROMSIDE,  // two cop cars come out to ram the
                                      // player's car
    SP_TWOFASTCOPCARSINALLEY,         // as SP_TWOCOPCARSINALLEY, faster
  };
  UInt32 LastActivationTime;
  Int16 iActivationAreaMinX;
  Int16 iActivationAreaMinY;
  Int16 iActivationAreaMaxX;
  Int16 iActivationAreaMaxY;
  Int16 iGenerationCoors1X;
  Int16 iGenerationCoors1Y;
  Int16 iGenerationCoors2X;
  Int16 iGenerationCoors2Y;
  Int16 iHelperPoint1X;
  Int16 iHelperPoint1Y;
  Int16 iHelperPoint2X;
  Int16 iHelperPoint2Y;
  UInt8 Type;
  void SetActivationAreaMin(CVector2D NewVal) {
    iActivationAreaMinX = NewVal.x * SETPIECE_COORS_SCALE;
    iActivationAreaMinY = NewVal.y * SETPIECE_COORS_SCALE;
  }
  void SetActivationAreaMax(CVector2D NewVal) {
    iActivationAreaMaxX = NewVal.x * SETPIECE_COORS_SCALE;
    iActivationAreaMaxY = NewVal.y * SETPIECE_COORS_SCALE;
  }
  void SetGenerationCoors1(CVector2D NewVal) {
    iGenerationCoors1X = NewVal.x * SETPIECE_COORS_SCALE;
    iGenerationCoors1Y = NewVal.y * SETPIECE_COORS_SCALE;
  }
  void SetGenerationCoors2(CVector2D NewVal) {
    iGenerationCoors2X = NewVal.x * SETPIECE_COORS_SCALE;
    iGenerationCoors2Y = NewVal.y * SETPIECE_COORS_SCALE;
  }
  void SetHelperPoint1(CVector2D NewVal) {
    iHelperPoint1X = NewVal.x * SETPIECE_COORS_SCALE;
    iHelperPoint1Y = NewVal.y * SETPIECE_COORS_SCALE;
  }
  void SetHelperPoint2(CVector2D NewVal) {
    iHelperPoint2X = NewVal.x * SETPIECE_COORS_SCALE;
    iHelperPoint2Y = NewVal.y * SETPIECE_COORS_SCALE;
  }
  float GetActivationAreaMinX() {
    return (iActivationAreaMinX / SETPIECE_COORS_SCALE);
  }
  float GetActivationAreaMinY() {
    return (iActivationAreaMinY / SETPIECE_COORS_SCALE);
  }
  float GetActivationAreaMaxX() {
    return (iActivationAreaMaxX / SETPIECE_COORS_SCALE);
  }
  float GetActivationAreaMaxY() {
    return (iActivationAreaMaxY / SETPIECE_COORS_SCALE);
  }
  float GetGenerationCoors1X() {
    return (iGenerationCoors1X / SETPIECE_COORS_SCALE);
  }
  float GetGenerationCoors1Y() {
    return (iGenerationCoors1Y / SETPIECE_COORS_SCALE);
  }
  float GetGenerationCoors2X() {
    return (iGenerationCoors2X / SETPIECE_COORS_SCALE);
  }
  float GetGenerationCoors2Y() {
    return (iGenerationCoors2Y / SETPIECE_COORS_SCALE);
  }
  float GetHelperPoint1X() { return (iHelperPoint1X / SETPIECE_COORS_SCALE); }
  float GetHelperPoint1Y() { return (iHelperPoint1Y / SETPIECE_COORS_SCALE); }
  float GetHelperPoint2X() { return (iHelperPoint2X / SETPIECE_COORS_SCALE); }
  float GetHelperPoint2Y() { return (iHelperPoint2Y / SETPIECE_COORS_SCALE); }
  CVector2D GetGenerationCoors1() {
    return CVector2D(GetGenerationCoors1X(), GetGenerationCoors1Y());
  }
  CVector2D GetGenerationCoors2() {
    return CVector2D(GetGenerationCoors2X(), GetGenerationCoors2Y());
  }
  CVector2D GetHelperPoint1() {
    return CVector2D(GetHelperPoint1X(), GetHelperPoint1Y());
  }
  CVector2D GetHelperPoint2() {
    return CVector2D(GetHelperPoint2X(), GetHelperPoint2Y());
  }
  // after the getters, as libGTASA's rows for the static initialiser's inlined
  // copy have it (setpieces.h:71, between the DWARF's GetHelperPoint2 :69 and
  // Update :73) and Android's setpieces.h does: setpieces.cpp's copy comes
  // after GetHelperPoint2Y's in the original (4993c0)
  CSetPiece() {
    Type = SP_NONE;
    LastActivationTime = 0;
  }
  void Update();
  CAutomobile *TryToGenerateCopCar(CVector2D Coors, CVector2D DirectionPoint);
  CCopPed *TryToGenerateCopPed(CVector2D Coors);
};

#define NUM_SETPIECES (210)

class CSetPieces {
public:
  static Int32 NumSetPieces;
  static bool bDebug;
  static CSetPiece aSetPieces[NUM_SETPIECES];
  static void Init();
  static void AddOne(UInt8 Type, CVector2D ActivationAreaMin,
                     CVector2D ActivationAreaMax, CVector2D GenerationCoors1,
                     CVector2D HelperPoint1, CVector2D GenerationCoors2,
                     CVector2D HelperPoint2);
  static void Update();
  static bool Save();
  static bool Load();
};
