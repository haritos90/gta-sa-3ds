#pragma once

#include "../../Core/dma.h"
#include "../../Maths/Vector.h"

class CMatrix;
class CPed;
class CPedGroupMembership;
class CPedList;
class CPointList;
class CVector;
class CVehicle;

class CPedList {
public:
  enum {
    MAX_NUM_PEDS = 30,
  };
  Int32 m_nMembers;
  CPed *m_aMembers[MAX_NUM_PEDS];
  // inline: the static initialiser of CFormation's lists inlines Empty
  CPedList() { Empty(); }
  ~CPedList() {}
  void Empty();
  void BuildListFromGroup_NoLeader(CPedGroupMembership *pGroupMemberShip);
  void
  BuildListFromGroup_NotInCar_NoLeader(CPedGroupMembership *pGroupMemberShip);
  void BuildListOfPedsOfPedType(Int32 PedType);
  void RemovePedsThatDontListenToPlayer();
  void RemovePedsAttackingPedType(Int32 PedType);
  void ExtractPedsWithGuns(CPedList &SourcePedList);
  void AddMember(CPed *pPed);
  void FillUpHoles();
};

class CPointList {
public:
  enum {
    MAX_NUM_POINTS = 24,
  };
  Int32 m_nPoints;
  CVector m_aPoints[MAX_NUM_POINTS];
  bool m_aPointHasBeenClaimed[MAX_NUM_POINTS];
  // inline at formation.h:58 (CCover::FindCoordinatesCoverPoint calls Empty in
  // its place)
  CPointList() { Empty(); }
  ~CPointList() {}
  void Empty();
  void AddPoint(CVector NewPoint);
  void MergeListsRemovingDoubles(CPointList *pMainList,
                                 CPointList *pToBeMergedList);
};

// the peds a formation places, one per slot of a ped group
// (CPedGroupMembership::MAX_NUM_MEMBERS, which this header doesn't read). Real
// name unknown: Android has the literal
#define FORMATION_MAX_PEDS 8 // real name unknown
// GenerateGatherDestinations' circle round the leader, by the number of peds
// gathering, and how near two points are the same one. Real names unknown:
// Android has the literals
#define FORMATION_GATHER_RADIUS_1 1.25f  // real name unknown
#define FORMATION_GATHER_RADIUS_2 1.5f   // real name unknown
#define FORMATION_GATHER_RADIUS_3 1.75f  // real name unknown
#define FORMATION_GATHER_RADIUS_4 2.125f // real name unknown
#define FORMATION_GATHER_RADIUS_MANY                                           \
  2.5f                                  // real name unknown: five peds or more
#define FORMATION_MERGE_POINT_DIST 1.5f // real name unknown
#define FORMATION_CAR_SIDE_GAP                                                 \
  1.5f // real name unknown: beside the leader's car, past its bounding box
// the cover FindCoverPoints takes: cars standing still and low enough to hide
// behind, upright objects, a box no more than 7 units above or below the
// target, and the step out past its corner. Real names unknown: Android has the
// literals
#define FORMATION_COVER_CAR_MAX_SPEED 0.005f  // real name unknown
#define FORMATION_COVER_CAR_MAX_HEIGHT 1.5f   // real name unknown
#define FORMATION_COVER_OBJECT_MIN_UP_Z 0.95f // real name unknown
#define FORMATION_COVER_MAX_HEIGHT_DIFF 7.0f  // real name unknown
#define FORMATION_COVER_STEP_OUT 0.75f        // real name unknown
#define FORMATION_MIN_COVER_SUITABILITY                                        \
  0.4f // real name unknown: DistributeDestinations_CoverPoints' least
       // suitability
// FindCoverPointsBehindBox's box corners, in order round the box. Real name
// unknown: Android has the literal
#define FORMATION_BOX_NUM_CORNERS 4 // real name unknown

class CFormation {
public:
  static CPointList m_Destinations;
  static CPedList m_DestinationPeds;
  static CPedList m_Peds;
  static Int32 m_aPedLinkToDestinations[FORMATION_MAX_PEDS];
  static Int32 m_aFinalPedLinkToDestinations[FORMATION_MAX_PEDS];
  CFormation();
  ~CFormation();
  static void GenerateGatherDestinations(CPedList *pPedList, CPed *pLeader);
  static void GenerateGatherDestinations_AroundCar(CPedList *pPedList,
                                                   CVehicle *pLeaderVehicle);
  static Int32 FindNearestAvailableDestination(CVector Coors,
                                               float &TotalDistance);
  static void DistributeDestinations(CPedList *pPedList);
  static void DistributeDestinations_CoverPoints(CPedList *pPedList,
                                                 CVector TargetCoors);
  static void DistributeDestinations_PedsToAttack(CPedList *pPedList);
  static bool ReturnDestinationForPed(CPed *pPed, CVector &Dest);
  static void ReturnTargetPedForPed(CPed *pPed, CPed **ppTargetPed);
  static void FindCoverPoints(CVector Target, float CutoffDist);
  static void FindCoverPointsBehindBox(CPointList *pPointList, CVector Target,
                                       CMatrix *pMat, const CVector *pBoxOffset,
                                       const CVector *pBoxMin,
                                       const CVector *pBoxMax,
                                       float CutoffDist);
};
