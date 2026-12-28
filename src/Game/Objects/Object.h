// Partial: declarations are added as decompiled units need them. The virtuals
// are in the order of _ZTV7CObject.
#pragma once

#include "../Core/Physical.h"
#include "../Core/dma.h"
#include "../Weapons/WeaponInfo.h"
#include <stddef.h>

class CDummyObject;
class CFire;
class CMatrix;
class CObjectInfo;
class CPtrNodeDoubleLink;

// ObjectCreatedBy values: the DWARF's anonymous enum of Object.h
enum {
  UNUSED_OBJECT,
  RANDOM_OBJECT,
  MISSION_OBJECT,
  TEMP_OBJECT,
  CUTSCENE_OBJECT,
  GAME_OBJECT,
  MISSION_BRAIN_OBJECT
};

enum {
  CAMERA_DISALLOW_COLLISION,
  CAMERA_ALLOW_COLLISION_PED_ONLY,
  CAMERA_ALLOW_COLLISION,
  CAMERA_ALLOW_COLLISION_VEHICLE_ONLY,
};

// m_nCollisionDamageEffect values: an anonymous enum in the DWARF (Object.h:42)
enum {
  D_EFFECT_NONE = 0,
  D_EFFECT_CHANGE_MODEL = 1,
  D_EFFECT_SMASH_COMPLETELY = 20,
  D_EFFECT_CHANGE_THEN_SMASH = 21,
  D_EFFECT_BREAKABLE = 200,
  D_EFFECT_BREAKABLE_REMOVE = 202,
};

// CObjectInfo::m_nCollisionSpecial values: an anonymous enum in the DWARF
// (Object.h:57)
enum {
  OB_COL_DEFAULT,
  OB_COL_LPOST,
  OB_COL_SMALLBOX,
  OB_COL_BIGBOX,
  OB_COL_FENCE,
  OB_COL_GRENADE,
  OB_COL_SWINGDOOR,
  OB_COL_LOCKDOOR,
  OB_COL_HANGING,
  OB_COL_POOLBALL,
};

// CObject::nNoTempObjects' caps: no temporary object is made at
// MAX_TEMP_OBJECTS, and a beach towel only while five are spare. Real names
// unknown: Android has the literals
#define MAX_TEMP_OBJECTS 150            // real name unknown
#define MAX_TEMP_OBJECTS_FOR_TOWELS 145 // real name unknown
// the temporary objects (and water creatures) CObject::Create frees when the
// object pool is full
#define NUM_TEMP_OBJECTS_TO_FREE 5 // real name unknown

// CObject::m_fHealth's starting value
#define OBJECT_HEALTH_FULL 1000.0f // real name unknown
// CObject::m_fOriginalAngle, a door's closed heading: OBJECT_ANGLE_NOT_SET
// until SetIsStatic(false) first stores it; anything above
// OBJECT_ANGLE_SET_ABOVE is a stored heading
#define OBJECT_ANGLE_NOT_SET -1001.0f   // real name unknown
#define OBJECT_ANGLE_SET_ABOVE -1000.0f // real name unknown
// PreRender's alpha step for a clump that fades out
#define OBJECT_FADE_OUT_STEP 16 // real name unknown
// CanBeUsedToTakeCoverBehind: an upright object between these heights is cover
#define COVER_OBJECT_MIN_HEIGHT 0.75f // real name unknown
#define COVER_OBJECT_MAX_HEIGHT 1.25f // real name unknown

// ObjectDamage: the impulse (times the object's m_fCollisionDamageMultiplier)
// that damages it, and the one that plays an on-hit effect (OBJECT_FX_ON_HIT)
#define OBJECT_DAMAGE_IMPULSE 150.0f // real name unknown
#define OBJECT_FX_HIT_IMPULSE 30.0f  // real name unknown
// CObjectInfo::m_fxOffset.x below this: the effect plays at the hit point, not
// at the offset
#define OBJECT_FX_AT_HIT_POINT_BELOW -500.0f // real name unknown
// ObjectFireDamage: how long a burning grass plant smokes after each hit, in ms
#define OBJECT_BURN_TIME 3000 // real name unknown

// the SAM sites (ProcessSamSiteBehaviour): the aircraft carrier's is the one
// west of SAMSITE_CARRIER_X_BELOW, neither targets anything north of
// SAMSITE_MAX_TARGET_Y, and each fires a rocket every SAMSITE_FIRE_INTERVAL ms
// at a target in SAMSITE_RANGE that it aims at to within SAMSITE_AIM_TOLERANCE
// (radians)
#define SAMSITE_CARRIER_X_BELOW -1000.0f // real name unknown
#define SAMSITE_MAX_TARGET_Y 2100.0f     // real name unknown
#define SAMSITE_TURN_SPEED 0.05f         // real name unknown
#define SAMSITE_IDLE_TURN_SPEED 0.005f   // real name unknown
#define SAMSITE_RANGE 120.0f             // real name unknown
#define SAMSITE_AIM_TOLERANCE 0.1f       // real name unknown
#define SAMSITE_FIRE_INTERVAL 4000       // real name unknown

// the train crossings (ProcessTrainCrossingBehaviour): a train within
// TRAINCROSSING_TRAIN_RANGE closes them, and the lights' crossing switches the
// path links within TRAINCROSSING_LIGHTS_RANGE of it. The barrier turns at
// TRAINCROSSING_BARRIER_SPEED (radians a step) up to
// TRAINCROSSING_BARRIER_OPEN_ANGLE
#define TRAINCROSSING_TRAIN_RANGE 120.0f            // real name unknown
#define TRAINCROSSING_LIGHTS_RANGE 12.0f            // real name unknown
#define TRAINCROSSING_BARRIER_SPEED 0.005f          // real name unknown
#define TRAINCROSSING_BARRIER_OPEN_ANGLE 1.3508849f // real name unknown

// 0x17c bytes: CObject::Init writes m_pControlListNode at 0x138 and
// ObjectCreatedBy at 0x13c, and CCutsceneObject's own members start at 0x17c
// (CCutsceneObject::CCutsceneObject)
class CObject : public CPhysical {
public:
  enum {
    OBJECT_DOESNT_USE_SCRIPT_BRAIN,
    OBJECT_SCRIPT_BRAIN_NOT_LOADED,
    OBJECT_WAITING_FOR_SCRIPT_BRAIN_TO_LOAD,
    OBJECT_RUNNING_SCRIPT_BRAIN,
  };
  bool Save();
  bool Load();
  CPtrNodeDoubleLink *m_pControlListNode; // 0x138
  UInt8 ObjectCreatedBy;                  // 0x13c
  UInt8 ObjectMessage;                    // 0x13d
  UInt16 ObjectMessageAmount;             // 0x13e
  struct CObjectFlags {
    uint32 bIsPickUp : 1;
    uint32 bNoPickUpEffects : 1;
    uint32 bPickUpCostsMoney : 1;
    uint32 bPickUpOutOfStock : 1;
    uint32 bGlassShattered : 1;
    uint32 bGlassBrokenAltogether : 1;
    uint32 bHasExploded : 1;
    uint32 bParentIsACar : 1;
    uint32 bLampPostCollision : 1;
    uint32 bCanBeTargettedByPlayer : 1;
    uint32 bHasBeenShattered : 1;
    uint32 bTrainNearby : 1;
    uint32 bHasBeenPhotographed : 1;
    uint32 bIsStealable : 1;
    uint32 bWasDoorLocked : 1;
    uint32 bDoorOpenedEnough : 1;
    uint32 bReferencedCollision : 1;
    uint32 bScaled : 1;
    uint32 bWinchCanPickMeUp : 1;
    uint32 bLandedOnMovingCol : 1;
    uint32 ScriptBrainStatus : 2;
    uint32 bFadeOut : 1;
    uint32 bCalculateLighting : 1;
    uint32 bEnableDisabledAttractors : 1;
    uint32 bDoPreRenderButDontRender : 1;
  };
  CObject::CObjectFlags m_nObjectFlags; // 0x140
  uint8 m_nCollisionDamageEffect;       // 0x144
  UInt8 m_nStoredCollisionDamageEffect; // 0x145
  UInt8 KeepieUppyCounter;              // 0x146
  Int8 m_Garage;                        // 0x147
  int8 LastDamagedWeaponType;           // 0x148
  uint8 m_storedCollisionLighting;      // 0x149
  int16 m_nParentModelIndex;            // 0x14a
  uint8 m_colour1;                      // 0x14c
  uint8 m_colour2;                      // 0x14d
  uint8 m_colour3;                      // 0x14e
  uint8 m_colour4;                      // 0x14f
  UInt32 m_nEndOfLifeTime;              // 0x150
  float m_fHealth;                      // 0x154
  float m_fOriginalAngle;               // 0x158
  float m_fScale;                       // 0x15c
  CObjectInfo *m_pObjectInfo;           // 0x160
  CFire *m_pFire;                       // 0x164
  Int16 StreamedScriptBrainToLoad;      // 0x168
  int16 m_remapTxdIndex; // 0x16a: a name in Android's, an index here
                         // (SetRemapTexture)
private:
  RwTexture *m_pRemapTexture;    // 0x16c
  CDummyObject *m_pRelatedDummy; // 0x170
  int32 m_burnTimer;             // 0x174
  float m_burnMult;              // 0x178
public:
  CDummyObject *GetRelatedDummy() { return m_pRelatedDummy; }
  void SetRelatedDummy(CDummyObject *pDummy);

  Bool8 CanBeDeleted();

  static uint16 nNoTempObjects;
  static int16 nBodyCastHealth;
  static float fDistToNearestTree;
  static bool bArea51SamSiteDisabled;
  static bool bAircraftCarrierSamSiteDisabled;

  CObject();
  CObject(int32 nModelIndex, bool bCreate);
  CObject(CDummyObject *pDummy);
  static void *operator new(size_t nSize);
  static void *operator new(size_t nSize, int32 index);
  ~CObject() override; // vtable 0
  static CObject *Create(int32 nModelIndex, bool CreateRWObject);
  static CObject *Create(CDummyObject *pDummy);
  void ProcessGarageDoorBehaviour();
  void Init();
  void ProcessControlLogic();
  static void SetMatrixForTrainCrossing(CMatrix *pMatr, float Angle);
  void ProcessSamSiteBehaviour();
  void ProcessTrainCrossingBehaviour();
  void ObjectFireDamage(float Amount, CEntity *pEntityResponsible);
  void GetLightingFromCollisionBelow();
  bool8 TryToExplode();
  void Explode();
  void ObjectDamage(float fImpulse, CVector *colPos, CVector *colNormal,
                    CEntity *pEntityResponsible, eWeaponType WeaponUsed);
  bool8 IsObjectDamaged() {
    if (m_nFlags.bRenderDamaged || !m_nFlags.bIsVisible)
      return TRUE;
    return FALSE;
  }
  void SetObjectTargettable(Bool8 bTargettable);
  Bool8 CanBeTargetted();
  void RefModelInfo(int32 nModelIdx);
  static void TryToFreeUpTempObjects(int32 num);
  static void DeleteAllTempObjects();
  static void DeleteAllTempObjectsInArea(CVector Centre, float Radius);
  static void DeleteAllMissionObjects();
  void SetRemapTexture(RwTexture *pTexture, int32 txdIndex);
  void AddToControlCodeList();
  void RemoveFromControlCodeList();
  void SetObjectScale(float scale) { m_fScale = scale; }
  float GetRopeHeight();
  void SetRopeHeight(float Val);
  CPhysical *GetObjectCarriedWithRope();
  void ReleaseObjectCarriedWithRope();
  void GrabObjectToCarryWithRope(CPhysical *pTarget);
  bool CanBeUsedToTakeCoverBehind();
  void ResetDoorAngle();
  void LockDoor();
  void DoBurnEffect();
  void SetDamageEffect(int nEffect) { m_nCollisionDamageEffect = nEffect; }
  static void operator delete(void *pVoid);
  // operator new(size_t, int32)'s own (a constructor that throws; this one
  // never does) (#5854: MSVC's C4291)
  static void operator delete(void *pVoid, int32 index);
  bool SetupLighting() override;            // vtable 19
  void RemoveLighting(bool reset) override; // vtable 20
  void CreateRwObject() override;           // vtable 7
  void ProcessControl() override;           // vtable 10
  void PreRender() override;                // vtable 17
  void Render() override;                   // vtable 18
  void
  SpecialEntityPreCollisionStuff(CPhysical *pPhysical, bool bDoingShift,
                                 bool &bSkipTestEntirely, bool &bSkipCol,
                                 bool &bForceBuildingCol,
                                 bool &bForceSoftCol) override; // vtable 15
  uint8 SpecialEntityCalcCollisionSteps(
      bool &bDoPreCheckAtFullSpeed,
      bool &bDoPreCheckAtHalfSpeed) override; // vtable 16
  void SetIsStatic(bool bIsStatic) override;  // vtable 4
  void Teleport(CVector NewCoors,
                Bool8 bClearOrientation) override; // vtable 14
};

bool IsObjectPointerValid(CObject *pObject);
// IsObjectPointerValid_NotInWorld isn't declared here: Android declares it in
// Object.cpp, ahead of IsObjectPointerValid, and nothing outside Object.cpp
// calls it
