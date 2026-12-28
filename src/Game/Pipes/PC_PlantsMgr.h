// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "../Renderer/color.h"

// the triangle skip mask that processes every triangle (else only those whose
// index & 7 equals the mask) (name ours, not the original's (unconfirmed))
#define PLANTMGR_PROCESS_ALL_TRIS 0xFAFAFAFA
// the triangles are processed an eighth a frame: a triangle's index & this,
// against the frame's skip counter. Real name unknown: Android has the literal
#define PLANTMGR_TRI_SKIP_MASK 7 // real name unknown

// CPlantMgr's arrays: the plant slots (each a list of close triangles, a
// texture set and a model set), the models and textures of a set, the location
// triangles, the collision entity entries, and the plant types a triangle has.
// Real names unknown: Android has the literals
#define NUM_PLANT_SLOTS 4            // real name unknown
#define NUM_PLANT_MODELS_PER_SET 4   // real name unknown
#define NUM_PLANT_TEXTURES_PER_SET 4 // real name unknown
// #5777: PC's 256, which a countryside drive (Red County, 45 m/s) nearly filled
// within PC's 100 m (239 at most); with the triangles' range scaled
// (CPlantMgr::GetRangeScale) the same drive kept at most 713. A triangle finds
// no room once they're taken, in the order they come into range, not the
// nearest first #5824: 4096 for Grass Distance's further ranges (up to 500 m of
// triangles: 25 times PC's area)
#ifdef PLATFORM_3DS
// Keep compact plant location triangle and collision cache pools on console.
#define MAX_NUM_PLANT_LOCTRIS 256
#define MAX_NUM_PLANT_COLENTRIES 40
#else
#define MAX_NUM_PLANT_LOCTRIS 4096   // real name unknown; PC 256
// #5824: the big ground entities within the collision cache's range: PC's 40
// within 340 m, 120 for up to 540 m
#define MAX_NUM_PLANT_COLENTRIES 120 // real name unknown; PC 40
#endif
#define NUM_PLANTS_PER_LOCTRI                                                  \
  3 // real name unknown; same as PLANTSURFPROP_NUM_PLANTS (PlantSurfPropMgr.h)
// the close list a location triangle that only creates objects goes on
// (CPlantLocTri::Add and Release): the last slot's
#define PLANT_SLOT_OBJECTS_ONLY 3 // real name unknown
// CPlantMgr::Update: the entities within this of the camera get their collision
// cached, and their triangles within the nearer distance get plants. Real names
// unknown
#define PLANTMGR_COLENTITY_RANGE 340.0f // real name unknown
#define PLANTMGR_LOCTRI_RANGE 100.0f    // real name unknown
#define PLANTMGR_COLENTITY_RANGE_SQR                                           \
  (PLANTMGR_COLENTITY_RANGE * PLANTMGR_COLENTITY_RANGE) // real name unknown
#define PLANTMGR_LOCTRI_RANGE_SQR                                              \
  (PLANTMGR_LOCTRI_RANGE * PLANTMGR_LOCTRI_RANGE) // real name unknown
// #5777: above PC's 1.8 Draw Distance the plants' triangles reach further
// (CPlantMgr::GetRangeScale); the collision cache reaches this much further
// than them (PC's 340 m at least, ms_fColEntityRange), so every triangle within
// them is in a cached entity. #5824: Grass Distance takes them to
// PLANTMGR_LOCTRI_RANGE_LIMIT at most
#define PLANTMGR_COLENTITY_MARGIN 40.0f
#define PLANTMGR_LOCTRI_RANGE_LIMIT 500.0f
// #5824: Display > Graphics > Draw Distance's Grass Distance row: its range and
// step; 0 (sa.ini, the row's Off) is PC's
#define GRASS_DISTANCE_LOWEST 1.0f
#define GRASS_DISTANCE_HIGHEST 3.0f
#define GRASS_DISTANCE_STEP 0.25f
// LoadPlantsDat's fields on a line of plants.dat. Real name unknown
#define NUM_PLANT_CONFIG_FIELDS 18 // real name unknown

class CAtomicModelInfo;
class CEntity;
class CPlantLocTri;

struct PPTriPlant {
  CVector V1;
  CVector V2;
  CVector V3;
  CVector center;
  uint16 model_id;
  uint16 num_plants;
  RwV2d scale;
  RwTexture *texture_ptr;
  RwRGBA color;
  uint8 intensity;
  uint8 intensity_var;
  float seed;
  float scale_var_xy;
  float scale_var_z;
  float wind_bend_scale;
  float wind_bend_var;
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
  // Encodes location triangle index multiplied by plant sets plus active set.
  int16 kept_slot;
#endif
};

class CPlantColEntEntry {
public:
  CEntity *m_pEntity;
  CPlantLocTri **m_LocTriArray;
  uint16 m_nNumTris;
#ifdef PLATFORM_3DS
  // Count of non-null location triangle entries stored in m_LocTriArray.
  uint16 m_nNumLocTris;
#endif
private:
  CPlantColEntEntry *m_pNextEntry;
  CPlantColEntEntry *m_pPrevEntry;

public:
  CPlantColEntEntry() {}
  ~CPlantColEntEntry() {}
  CPlantColEntEntry *AddEntry(CEntity *pEntity);
  void ReleaseEntry();

  friend class CPlantMgr;
};

class CPlantLocTri {
public:
  CVector m_V1;
  CVector m_V2;
  CVector m_V3;
  CVector m_Center;
  float m_SphereRadius;
  float m_Seed[NUM_PLANTS_PER_LOCTRI];
  uint16 m_nMaxNumPlants[NUM_PLANTS_PER_LOCTRI];
  uint8 m_nSurfaceType;
  uint8 m_nLighting;
  bool8 m_createsPlants : 1;
  bool8 m_createsObjects : 1;
  bool8 m_createdObjects : 1;
  uint8 m_pad : 5;

private:
  CPlantLocTri *m_pNextTri;
  CPlantLocTri *m_pPrevTri;

public:
  CPlantLocTri() {}
  ~CPlantLocTri() {}
  CPlantLocTri *Add(const RwV3d &v1, const RwV3d &v2, const RwV3d &v3,
                    uint8 nSurfaceType, uint8 nLighting, bool8 createsPlants,
                    bool8 createsObjects);
  void Release();

  friend class CPlantMgr;
};

class CPlantMgr {
  static CPlantColEntEntry *m_UnusedColEntListHead;
  static CPlantColEntEntry *m_CloseColEntListHead;
  static CPlantColEntEntry m_ColEntCacheTab[MAX_NUM_PLANT_COLENTRIES];
  static CPlantLocTri *m_UnusedLocTriListHead;
  static CPlantLocTri *m_CloseLocTriListHead[NUM_PLANT_SLOTS];
  static CPlantLocTri m_LocTrisTab[MAX_NUM_PLANT_LOCTRIS];
  static uint16 m_scanCode;
  static CRGBA m_AmbientColor;

public:
  static RwTexture *PC_PlantTextureTab0[NUM_PLANT_TEXTURES_PER_SET];
  static RwTexture *PC_PlantTextureTab1[NUM_PLANT_TEXTURES_PER_SET];
  static RwTexture *PC_PlantTextureTab2[NUM_PLANT_TEXTURES_PER_SET];
  static RwTexture *PC_PlantTextureTab3[NUM_PLANT_TEXTURES_PER_SET];
  static RwTexture **PC_PlantSlotTextureTab[NUM_PLANT_SLOTS];
  static RpAtomic *PC_PlantModelsTab0[NUM_PLANT_MODELS_PER_SET];
  static RpAtomic *PC_PlantModelsTab1[NUM_PLANT_MODELS_PER_SET];
  static RpAtomic *PC_PlantModelsTab2[NUM_PLANT_MODELS_PER_SET];
  static RpAtomic *PC_PlantModelsTab3[NUM_PLANT_MODELS_PER_SET];
  static RpAtomic **PC_PlantModelSlotTab[NUM_PLANT_SLOTS];
  CPlantMgr();
  ~CPlantMgr();
  static bool8 Initialise();
  static void Shutdown();
  static bool8 ReloadConfig();
  static bool8 Update(const CVector &cameraPos);
  static bool8 PreUpdateOnceForNewCameraPos(const CVector &newCameraPos);
  static void Render();
#ifdef PLATFORM_3DS
  static void PortKickGrassJob();
#endif
  static void UpdateAmbientColor();
  // new (#5777): PC_PlantsMgr.cpp's GetRangeScale has their comment
  static float GetRangeScale();
  static float ms_fLocTriRange;
  // new (#5824): the collision cache's range for this update (PC's
  // PLANTMGR_COLENTITY_RANGE at least), and the Grass Distance setting
  // (sa.ini's [Display] GrassDistance: 0 PC's, 1 to 3 times #5777's ranges)
  static float ms_fColEntityRange;
  static float GetGrassDistanceSetting();
  static void SetGrassDistanceSetting(float Scale);

private:
  static float CalculateWindBending();

public:
  static bool8 SetPlantFriendlyFlagInAtomicMI(CAtomicModelInfo *pModelInfo);

private:
  static bool8 _ColEntityCache_Update(const CVector &camPos,
                                      bool8 bQuickUpdate);
  static CPlantColEntEntry *_ColEntityCache_FindInCache(CEntity *pEntity);
  static CPlantColEntEntry *_ColEntityCache_Add(CEntity *pEntity,
                                                bool8 bCheckCacheFirst);
  static void _ColEntityCache_Remove(CEntity *pEntity);
  static bool8 _UpdateLocTris(const CVector &camPos, int32 iTriProcessSkipMask);
  static bool8 _ProcessEntryCollisionDataSections(CPlantColEntEntry *pEntry,
                                                  const CVector &camPos,
                                                  int32 iTriProcessSkipMask);
  static void _ProcessEntryCollisionDataSections_AddLocTris(
      CPlantColEntEntry *pEntry, const CVector &camPos,
      int32 iTriProcessSkipMask, int32 colStartIndex, int32 colEndIndex);
  static void _ProcessEntryCollisionDataSections_RemoveLocTris(
      CPlantColEntEntry *pEntry, const CVector &camPos,
      int32 iTriProcessSkipMask, int32 colStartIndex, int32 colEndIndex);
  static bool8 DbgRenderLocTris();
  static bool8 DbgRenderCachedEntities(uint32 *pCountAll);
  static bool8 DbgCountLocTrisAndPlants(uint32 groupID, uint32 *pCountLocTris,
                                        uint32 *pCountPlants);
  static bool8 DbgCountCachedEntities(uint32 *pCountAll);
  static CPlantColEntEntry *MoveColEntToList(CPlantColEntEntry **ppCurrentList,
                                             CPlantColEntEntry **ppNewList,
                                             CPlantColEntEntry *pEntry);
  static CPlantLocTri *MoveLocTriToList(CPlantLocTri **ppCurrentList,
                                        CPlantLocTri **ppNewList,
                                        CPlantLocTri *pTri);
  // The inline bodies aren't in the DWARF; from their uses (PC_PlantsMgr.cpp)
  static void AdvanceCurrentScanCode() { m_scanCode++; }
  static uint16 GetCurrentScanCode() { return m_scanCode; }

  friend class CPlantColEntEntry;
  friend class CPlantLocTri;
};
