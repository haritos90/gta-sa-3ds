// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Collision/ColPoint.h"
#include "../Maths/matrix.h"
#include "../Renderer/skidmarks.h"
#include "Vehicle.h"

#include "handlingMgr.h"

class CColModel;
class CEntity;
class CPed;
class CPhysical;

// a bike's two wheels (the front's 0, the rear's 1) and its four suspension
// lines, two to a wheel (the front wheel's 0 and 1, the rear's 2 and 3). Real
// names unknown: Android has the literals
#define NUM_BIKE_WHEELS 2      // real name unknown
#define NUM_BIKE_WHEEL_LINES 4 // real name unknown
// ProcessControl's nBikePCFlags, which ProcessAI and DoSoftGroundResistance add
// to (their nProcContFlags): the bike is ridden or driven (the player, a
// recording, the AI or someone aboard), so it's held upright, and its wheels
// are bogged down in sand (they don't spin or skid). Real names unknown:
// Android has the literals
#define BIKE_PROCCONT_HELD_UPRIGHT 2 // real name unknown
#define BIKE_PROCCONT_BOGGED_DOWN 4  // real name unknown
// the start z CBike's constructor marks lines 0 and 1 with, so
// SetupSuspensionLines can tell a first set-up and a reset. Real name unknown:
// Android has the literal
#define BIKE_LINE_NOT_SET_UP 99999.99f // real name unknown
// how long (ms) a bike's engine burns (m_BlowUpTimer) before it blows up. Real
// name unknown: Android has the literal
#define BIKE_BURN_TIME_TO_BLOW_UP 5000.0f // real name unknown
// DamageKnockOffRider's direction for the knock-off events before it has the
// driver's. Real name unknown: Android has the literal
#define BIKE_NO_KNOCKOFF_DIRECTION (-10) // real name unknown

// 0x814 bytes: CBmx's members start there
// Each run of member functions is in libGTASA's DWARF declaration order, the
// order of the original's copies of the inline bodies (cl 13 writes them out in
// definition order)
class CBike : public CVehicle {
public:
  struct CBikeFlags {
    UInt8 bShouldNotChangeColour : 1;
    UInt8 bPanelsAreThougher : 1;
    UInt8 bWaterTight : 1;
    UInt8 bGettingPickedUp : 1;
    UInt8 bOnSideStand : 1;
    UInt8 bPlayerBoost : 1;
    UInt8 bEngineOnFire : 1;
    UInt8 bWheelieForCamera : 1;
  };
  RwFrame *m_aBikeNodes[10];    // 0x5a0: HierarchyIds.h's MAX_BIKE_NODES, not
                                // included here (#4452)
  bool m_bLeanMatrix;           // 0x5c8
  CMatrix m_LeanMatrix;         // 0x5cc
  CBikeFlags m_nBikeFlags;      // 0x614
  CVector m_vecAveGroundNormal; // 0x618
  CVector m_vecGroundRight;     // 0x624
  CVector m_vecOldSpeedForPlayback;                       // 0x630
  tBikeHandlingData *pBikeHandling;                       // 0x63c
  CRideAnimData RideAnimData;                             // 0x640
  uint8 m_nWheelStatus[NUM_BIKE_WHEELS];                  // 0x65c
  CColPoint m_aWheelColPoints[NUM_BIKE_WHEEL_LINES];      // 0x660
  float m_aWheelRatios[NUM_BIKE_WHEEL_LINES];             // 0x710
  float m_aRatioHistory[NUM_BIKE_WHEEL_LINES];            // 0x720
  float m_aWheelCounts[NUM_BIKE_WHEEL_LINES];             // 0x730
  float fBrakeCount;                                      // 0x740
  eSkidmarkType aWheelSkidmarkType[NUM_BIKE_WHEELS];      // 0x744
  bool bWheelBloody[NUM_BIKE_WHEELS];                     // 0x74c
  bool bMoreSkidMarks[NUM_BIKE_WHEELS];                   // 0x74e
  float m_aWheelPitchAngles[NUM_BIKE_WHEELS];             // 0x750
  float m_aWheelAngularVelocity[NUM_BIKE_WHEELS];         // 0x758
  float m_aWheelSuspensionHeights[NUM_BIKE_WHEELS];       // 0x760
  float m_aWheelOrigHeights[NUM_BIKE_WHEELS];             // 0x768
  float m_fSuspensionLength[NUM_BIKE_WHEEL_LINES];        // 0x770
  float m_fLineLength[NUM_BIKE_WHEEL_LINES];              // 0x780
  float m_fHeightAboveRoad;                               // 0x790
  float m_fExtraTractionMult;                             // 0x794
  float m_fSwingArmLength;                                // 0x798
  float m_fForkYOffset;                                   // 0x79c
  float m_fForkZOffset;                                   // 0x7a0
  float m_fSteerAngleTan;                                 // 0x7a4
  UInt16 nBrakesOn;                                       // 0x7a8
  float m_fTyreTemp;                                      // 0x7ac
  float m_fBrakingSlide;                                  // 0x7b0
  uint8 m_nFixLeftHand;                                   // 0x7b4
  uint8 m_nFixRightHand;                                  // 0x7b5
  uint8 m_nTestPedCollision;                              // 0x7b6
  float fPrevSpeed;                                       // 0x7b8
  float m_BlowUpTimer;                                    // 0x7bc
  CPhysical *m_aGroundPhysicalPtrs[NUM_BIKE_WHEEL_LINES]; // 0x7c0
  CVector m_aGroundOffsets[NUM_BIKE_WHEEL_LINES];         // 0x7d0
  CEntity *pEntityThatSetUsOnFire;                        // 0x800
  UInt8 nNoOfContactWheels;                               // 0x804
  UInt8 m_nDriveWheelsOnGround;                           // 0x805
  UInt8 m_nDriveWheelsOnGroundLastFrame;                  // 0x806
  float m_fGasPedalAudioRevs;                             // 0x808
  tWheelState m_aWheelState[NUM_BIKE_WHEELS];             // 0x80c

  CBike(int, UInt8);
  // the virtuals are in libGTASA's DWARF declaration order (Bike.h:120-198),
  // the order of the original's copies of the in-class bodies in Bike.obj
  // (6b58a0-6b5950). All but ProcessAI override CVehicle's, so their slots
  // don't move
  void PlayCarHorn() override;                                      // vtable 54
  int GetNumContactWheels() override { return nNoOfContactWheels; } // vtable 55
  ~CBike() override;                                                // vtable 0
  void SetupSuspensionLines() override;                             // vtable 48
  float GetHeightAboveRoad() const override {
    return m_fHeightAboveRoad;
  } // vtable 53
  void ProcessControl() override;                               // vtable 10
  virtual bool ProcessAI(uint32 &nProcContFlags);               // vtable 66
  void ProcessControlCollisionCheck(bool bDoMovement) override; // vtable 23
  void ProcessControlInputs(uint8 CtrlNum) override;            // vtable 24
  void Teleport(CVector NewCoors,
                Bool8 bClearOrientation) override; // vtable 14
  void PreRender() override;                       // vtable 17
  void Render() override;                          // vtable 18
  void GetComponentWorldPosition(int32 component,
                                 CVector &posn) override;           // vtable 25
  bool IsComponentPresent(int32 component) const override;          // vtable 26
  void RemoveRefsToVehicle(CEntity *pEntity) override;              // vtable 40
  void BlowUpCar(CEntity *pCulprit, Bool8 bInACutscene) override;   // vtable 41
  bool SetUpWheelColModel(CColModel *pColModel) override;           // vtable 43
  bool BurstTyre(uint8 nWheelPieceType, bool bApplyForce) override; // vtable 44
  void DoBurstAndSoftGroundRatios() override;                       // vtable 52
  bool IsRoomForPedToLeaveCar(uint32 nDoor,
                              CVector *pvecCarJackOffset) override; // vtable 45
  void ProcessDrivingAnims(CPed *pPed,
                           bool8 playRadioAnim) override; // vtable 46
  CRideAnimData *GetRideAnimData() override {
    return &RideAnimData;
  } // vtable 47
  void ProcessOpenDoor(CPed *pPed, uint32 nDoor, uint32 nimGroupId,
                       uint32 nAnimId, float fCurrTime) override {} // vtable 28
  bool IsDoorReady(eDoors DoorID) const override { return true; }   // vtable 32
  bool IsDoorFullyOpen(eDoors DoorID) const override {
    return false;
  } // vtable 34
  bool IsDoorClosed(eDoors DoorID) const override { return false; } // vtable 36
  bool IsDoorMissing(eDoors DoorID) const override { return true; } // vtable 38
  bool IsDoorReady(uint32 iDoorID) const override { return true; }  // vtable 31
  bool IsDoorFullyOpen(uint32 iDoorID) const override {
    return false;
  } // vtable 33
  bool IsDoorClosed(uint32 DoorID) const override { return false; } // vtable 35
  bool IsDoorMissing(uint32 iDoorID) const override {
    return true;
  } // vtable 37
  void Fix() override;                       // vtable 50
  void SetupDamageAfterLoad() override;      // vtable 51
  float FindWheelWidth(bool bRear) override; // vtable 63
  void VehicleDamage(float fImpulse, uint16 nPieceType, CEntity *pDamageEntity,
                     CVector *pVecDamagePos, CVector *pVecDamageNormal,
                     eWeaponType weaponType) override; // vtable 56
  int32 ProcessEntityCollision(CEntity *pEntity,
                               CColPoint *aColPoints) override; // vtable 22
  void SetModelIndex(uint32 index) override;                    // vtable 5
  Bool8 GetAllWheelsOffGround();
  void ReduceHornCounter();
  void PlayHornIfNecessary();
  void ProcessBuoyancy();
  void ResetSuspension();
  void DoSoftGroundResistance(uint32 &nProcContFlags);
  static void ProcessRiderAnims(CPed *pPed, CVehicle *pVehicle,
                                CRideAnimData *pRideData,
                                tBikeHandlingData *pBikeHandData, int16 nFlags);
  void FixHandsToBars(CPed *pPed);
  void CalculateLeanMatrix();
  CPed *KnockOffRider(eWeaponType nHitType, uint8 nLocalDirn, CPed *pPed,
                      bool bBeingJacked);
  void SetRemoveAnimFlags(CPed *pPed);
  void RemoveOnBikeAnims(CPed *); // Android's and the DWARF's declaration
                                  // (Bike.h:131), with no body there either
  void PlaceOnRoadProperly();
  void GetCorrectedWorldDoorPosition(CVector &vecPosToRunTo,
                                     CVector vecAnimOffset, CVector vecSeatPos);
  static bool DamageKnockOffRider(CVehicle *pVehicle, float fImpulse,
                                  uint16 nPieceType, CEntity *pDamageEntity,
                                  CVector &vecDamagePos,
                                  CVector &vecDamageNormal);

  void SetupModelNodes();
  void DebugCode();
  void dmgDrawCarCollidingParticles(const CVector &DamagePosition,
                                    float fImpulse, eWeaponType weaponType);
};
