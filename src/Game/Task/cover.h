#pragma once

#include "../Core/PtrList.h"
#include "../Core/dma.h"
#include "../Maths/Vector.h"

class CBuilding;
class CColTriangle;
class CCoverPoint;
class CEntity;
class CPed;
class CVector;

// CCoverPoint::m_Type: what provides the cover. The DWARF's enumerators (an
// anonymous enum of cover.h)
enum {
  COVTYPE_NONE,       // a free slot
  COVTYPE_OBJECT,     // an upright object (CObject::CanBeUsedToTakeCoverBehind)
  COVTYPE_VEHICLE,    // a parked car that provides cover
  COVTYPE_POINTONMAP, // a building's 2d effect: m_Coors, covering towards
                      // m_CoverDirection
};

class CCoverPoint {
public:
  // m_Usage's values (the DWARF's anonymous enum, cover.h:36)
  enum {
    COVUSE_LOWCOVER,
    COVUSE_WALLTOLEFT,
    COVUSE_WALLTORIGHT,
  };
  Int8 m_Type;
  Int8 m_Usage;
  UInt8 m_CoverDirection;
  CVector m_Coors;
  CEntity *m_pEntity;
  CPed *m_pPedsUsingThisCover[2];
  bool CanAccomodateAnotherPed();
  void ReserveCoverPointForPed(CPed *pPed);
  void ReleaseCoverPointForPed(CPed *pPed);
};

// CCover::Update's scans: the cars on frame 26 of every 32, the objects on
// frame 28, the buildings on frame 5 of every
// 8. Real names unknown: Android has the literals
#define COVER_SCAN_FRAME_MASK 31     // real name unknown
#define COVER_SCAN_VEHICLES_FRAME 26 // real name unknown
#define COVER_SCAN_OBJECTS_FRAME 28  // real name unknown
#define COVER_SCAN_BUILDINGS_MASK 7  // real name unknown
#define COVER_SCAN_BUILDINGS_FRAME 5 // real name unknown
// what gives cover and what stops giving it. Real names unknown: Android has
// the literals
#define COVER_VEHICLE_STILL_SPEED                                              \
  0.005f // real name unknown: a car slower than this gives cover
#define COVER_VEHICLE_MOVING_SPEED                                             \
  0.01f // real name unknown: a car faster than this stops giving it
#define COVER_OBJECT_MIN_UP_Z                                                  \
  0.95f // real name unknown: an object this upright gives cover
#define COVER_OBJECT_TIPPED_UP_Z                                               \
  0.9f // real name unknown: one tipped further stops giving it
#define COVER_ADD_RANGE                                                        \
  25.0f // real name unknown: cars and objects this near the player (2d)
#define COVER_BUILDING_RANGE                                                   \
  30.0f // real name unknown: buildings this near the player, past their
        // bounding radius
// AddCoverPoint: a car's or object's point has no direction (Usage is
// COVUSE_LOWCOVER), and a point is the same as one nearer than
// COVER_SAME_POINT_DIST, or one nearer than COVER_NEAR_POINT_DIST that covers
// within COVER_SAME_DIR_RANGE of its direction. Directions are 256ths of a
// turn. Real names unknown: Android has the literals
#define COVER_DIR_NONE 255         // real name unknown
#define COVER_DIRS_PER_TURN 256.0f // real name unknown
#define COVER_SAME_POINT_DIST 0.8f // real name unknown
#define COVER_NEAR_POINT_DIST 2.0f // real name unknown
#define COVER_SAME_DIR_RANGE 32    // real name unknown: 45 degrees
// FindAndReserveCoverPoint's search and FindCoordinatesCoverPoint's spot beside
// an object. Real names unknown: Android has the literals
#define COVER_MAX_HEIGHT_DIFF 4.0f // real name unknown
#define COVER_SEARCH_RANGE 15.0f   // real name unknown: from the ped (2d)
#define COVER_ATTACK_SLACK                                                     \
  4.0f // real name unknown: how much further from the target an attacker's
       // point may be
#define COVER_OBJECT_MARGIN                                                    \
  0.4f // real name unknown: past the object's bounding box
#define COVER_NO_CUTOFF_DIST                                                   \
  1000000.0f // real name unknown: a car's points at any distance

class CCover {
public:
  // the DWARF's anonymous enum in CCover (cover.h:60)
  enum {
    NUM_COVERPOINTS = 100,
  };
  static CCoverPoint m_aPoints[NUM_COVERPOINTS];
  static Int32 m_NumPoints;
  static CPtrListDoubleLink m_ListOfProcessedBuildings;
  static bool bRenderCoverPoints;
  static Int32 LastTimeRecorded;
  static Int32 SlowestTimeRecorded;
  static void Init();
  static void Update();
  static void CleanUpForShutdown() { m_ListOfProcessedBuildings.Flush(); }
  static void AddCoverPoint(Int32 Type, CEntity *pEntity, CVector *pCoors,
                            Int8 Usage, UInt8 CoverDir);
  static void RemoveCoverPointsForThisEntity(CEntity *pEntity);
  static void FindCoverPointsForThisBuilding(CBuilding *pBuilding);
  static Int32 CountVerticesShared(CColTriangle *, Int32, Int32, Int32 *);
  static CVector FindVectorFromFirstToMissingVertex(CColTriangle *pTriangle,
                                                    Int32 *pSharedVert,
                                                    CVector *pVertices);
  static float CalculateHorizontalSize(CColTriangle *pTriangle,
                                       CVector *pVertices);
  static void Find2HighestPoints(CColTriangle *pTriangle, CVector *pVertices,
                                 Int32 &Vertex1, Int32 &Vertex2);
  static bool DoLineCheckWithinObject(CColTriangle *pTriangles,
                                      Int32 NumTriangles, CVector *pVertices,
                                      CVector *pNormals, CVector Point1,
                                      CVector Point2);
  static bool ShouldThisBuildingHaveItsCoverPointsCreated(CBuilding *pBuilding);
  static CCoverPoint *FindAndReserveCoverPoint(CPed *pPed, CVector &TargetCoors,
                                               bool bForAttack);
  static bool FindCoordinatesCoverPoint(CCoverPoint *pCoverPoint, CPed *pPed,
                                        CVector &TargetCoors,
                                        CVector &ResultCoors);
  static UInt8 FindDirFromVector(CVector Dir);
  static CVector FindVectorFromDir(UInt8 Dir);
  static void RemoveCoverPointIfEntityLost(CCoverPoint *pPoint);
  static bool DoesCoverPointStillProvideCover(CCoverPoint *pPoint,
                                              CVector TargetCoors);
};
