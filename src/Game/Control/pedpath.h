// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

class CEntity;
class CPtrList;
class CVector;

// CalcPedRoute's grid: 40 x 40 cells of 0.7 units (28 a side, 14 either way of
// the middle), 39 the last cell's index; the target has to be within 85% of the
// side. The blockades keep 0.3 units round a vehicle's or object's box. The
// search's distances: a straight step costs 5 and a diagonal 7, in 416 buckets,
// and it gives up after 414
#define PEDPATH_GRID_SIZE 40                // real name unknown
#define PEDPATH_GRID_LAST 39                // real name unknown
#define PEDPATH_CELL_SIZE 0.7f              // real name unknown
#define PEDPATH_GRID_WIDTH 28.0f            // real name unknown
#define PEDPATH_GRID_HALF_WIDTH 14.0f       // real name unknown
#define PEDPATH_TARGET_RANGE_FRACTION 0.85f // real name unknown
#define PEDPATH_BLOCKADE_MARGIN 0.3f        // real name unknown
#define PEDPATH_STEP_DIST 5                 // real name unknown
#define PEDPATH_DIAG_STEP_DIST 7            // real name unknown
#define PEDPATH_NUM_DIST_BUCKETS 416        // real name unknown
#define PEDPATH_MAX_SEARCH_DIST 414         // real name unknown

class CPedPathNode {
public:
  // BlockedState's values and the distance of a node not reached yet: the
  // DWARF's anonymous enums in the class (pedpath.h:40 and :41). The blockade
  // functions store true (1) for buildings too
  enum {
    BLST_FREE,
    BLST_CAR,
    BLST_BUILDING,
  };
  enum {
    LARGESTPOSSIBLEDISTANCE = 32767,
  };

  UInt8 BlockedState;
  Int8 X;
  Int8 Y;
  Int16 DistanceToTarget;
  CPedPathNode *pNext;
  CPedPathNode *pPrevious;
};

class CPedPath {
public:
  // CalcPedRoute's Flag: the DWARF's anonymous enum in the class (pedpath.h:63)
  enum {
    PPFLG_FREEPATHONLY,
    PPFLG_CANJUMPCARS,
    PPFLG_FREETHENJUMP,
  };

  static UInt8 CalcPedRoute(UInt8 Flag, CVector StartCoors, CVector TargetCoors,
                            CVector *pCoorsList, Int16 *pNumNodesGiven,
                            Int16 NumNodesRequested);
  static void PossiblyAddThisNode(CPedPathNode *pNode, Int16 Distance,
                                  CPedPathNode *pDistList);
  static void RemoveNodeFromList(CPedPathNode *pNode);
  static void AddNodeToList(CPedPathNode *pNode, Int16 Dist,
                            CPedPathNode *pDistList);
  static void AddBlockade(CEntity *pEntity,
                          CPedPathNode (*aNodes)[PEDPATH_GRID_SIZE],
                          CVector *pTopLeftPoint);
  static void AddBlockadeSectorList(CPtrList &list,
                                    CPedPathNode (*aNodes)[PEDPATH_GRID_SIZE],
                                    CVector *pTopLeftPoint);
  static void AddBuildingBlockade(CEntity *pEntity,
                                  CPedPathNode (*aNodes)[PEDPATH_GRID_SIZE],
                                  CVector *pTopLeftPoint);
  static void
  AddBuildingBlockadeSectorList(CPtrList &list,
                                CPedPathNode (*aNodes)[PEDPATH_GRID_SIZE],
                                CVector *pTopLeftPoint);
};
