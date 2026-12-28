#pragma once

class CColSphere;
class CEntity;
class CPed;
class CPhysical;
class CPointRoute;
class CVector;

// the sides ComputeEntityDirs gives a direction for (its dirs' and the bounding
// box planes' subscripts), which ComputeEntityHitSide and ComputePedHitSide
// return: the entity's front, left, back and right. Real names unknown: Android
// has the literals
#define ENTITY_SIDE_FRONT 0 // real name unknown
#define ENTITY_SIDE_LEFT 1  // real name unknown
#define ENTITY_SIDE_BACK 2  // real name unknown
#define ENTITY_SIDE_RIGHT 3 // real name unknown

class CPedGeometryAnalyser {
public:
  static const float ms_fTargetRange;
  static const float ms_fInAirOffset;
  static const float ms_fClearTargetSearchDistance;
  static float ms_fPedNominalRadius;
  static const bool ms_bUseEntityBoundsCaching;
  static const bool ms_bUseLineOfSightCaching;
  static const bool ms_bDisplayProfilingInfo;
  CPedGeometryAnalyser();
  ~CPedGeometryAnalyser();
  static int ComputePedHitSide(const CPed &ped, const CPhysical &physical);
  static int ComputePedHitSide(const CPed &ped, const CVector &vHitVel);
  static int ComputeEntityHitSide(const CPed &ped, CEntity &entity);
  static int ComputeEntityHitSide(const CVector &vPos, CEntity &entity);
  static int ComputeEntityHitSide(const CVector &vPos,
                                  const CVector *segmentplane_normals,
                                  const float *segmentplane_ds);
  static void ComputeMoveDirToAvoidEntity(const CPed &ped, CEntity &entity,
                                          CVector &vMoveDir);
  static void ComputeEntityDirs(const CEntity &entity, CVector *dirs);
  static void ComputeEntityBoundingBoxCentre(const float fHeight,
                                             CEntity &entity, CVector &vCentre);
  static void ComputeEntityBoundingBoxCorners(const float fHeight,
                                              CEntity &entity,
                                              CVector *corners);
  static void ComputeEntityBoundingBoxPlanes(const float fHeight,
                                             CEntity &entity,
                                             CVector *out_normals,
                                             float *out_ds);
  static void ComputeEntityBoundingBoxSegmentPlanes(const float fHeight,
                                                    CEntity &entity,
                                                    CVector *normals,
                                                    float *ds);
  static void ComputeEntityBoundingSphere(const CPed &ped, CEntity &entity,
                                          CColSphere &sphere);
  static int ComputeRouteRoundEntityBoundingBox(const CPed &ped,
                                                CEntity &entity,
                                                const CVector &vTargetPos,
                                                CPointRoute &route,
                                                int iForceDirection);
  static int
  ComputeRouteRoundEntityBoundingBox(const CPed &ped, const CVector &vStartPos,
                                     CEntity &entity, const CVector &vTargetPos,
                                     CPointRoute &route, int iForceDirection);
  static bool ComputeRouteRoundSphere(const CPed &ped, const CColSphere &sphere,
                                      const CVector &vStartPoint,
                                      const CVector &vTarget,
                                      CVector &vNewTarget,
                                      CVector &vDetourTarget);
  static bool ComputeClosestSurfacePoint(const CPed &ped, CEntity &entity,
                                         CVector &vClosestPoint);
  static bool ComputeClosestSurfacePoint(const CVector &pos, CEntity &entity,
                                         CVector &vClosestPoint);
  static bool ComputeClosestSurfacePoint(const CVector &pos,
                                         const CVector *corners,
                                         CVector &vClosestPoint);
  static bool GetIsLineOfSightClear(const CPed &ped, const CVector &vTarget,
                                    CEntity &entity,
                                    float &fIntersectionLength);
  static bool GetIsLineOfSightClear(const CVector &vStart,
                                    const CVector &vTarget, CEntity &entity);
  static int IsWanderPathClear(const CVector &vStart, const CVector &vEnd,
                               const float fMaxHeightChange,
                               const int iMaxNoOfSamples);
  static bool CanPedJumpObstacle(const CPed &ped, const CEntity &entity,
                                 const CVector &vContactNormal,
                                 const CVector &vContactPos);
  static bool CanPedJumpObstacle(const CPed &ped, const CEntity &entity);
  static int ComputePedShotSide(const CPed &ped, const CVector &ShotOrigin);
  static bool CanPedTargetPoint(const CPed &ped, const CVector &vTarget,
                                const bool bUseDirectionTest);
  static bool CanPedTargetPed(CPed &targetter, CPed &targettee,
                              const bool bUseDirectionTest);
  static bool IsInAir(const CPed &ped);
  static const CPed *GetNearestPed(const CVector &vPos);
  static void ComputeClearTarget(const CPed &ped, const CVector &vTarget,
                                 CVector &vClearTarget);
  static int ComputeBuildingHitPoints(const CVector &vStart,
                                      const CVector &vTarget);
  static bool LiesInsideBoundingBox(const CPed &ped, const CVector &vPos,
                                    CEntity &entity);
  static bool IsEntityBlockingTarget(CEntity *pEntity, const CVector &pos,
                                     float radius);
  // ComputeEntityBoundingBoxCorners' corners, in order (the DWARF's anonymous
  // enum, PedGeometryAnalyser.h line 301)
  enum {
    FRONT_LEFT,
    REAR_LEFT,
    REAR_RIGHT,
    FRONT_RIGHT,
  };
  // IsWanderPathClear's results (the DWARF's anonymous enum,
  // PedGeometryAnalyser.h line 319)
  enum {
    WANDER_PATH_BLOCKED_HEIGHT,
    WANDER_PATH_BLOCKED_LOS,
    WANDER_PATH_BLOCKED_WATER,
    WANDER_PATH_BLOCKED_SHARP_DROP,
    WANDER_PATH_CLEAR
  };

private:
  static void ComputeEntityBoundingBoxCentreUncachedAll(float fHeight,
                                                        CEntity &entity,
                                                        CVector &vCentre);
  static void ComputeEntityBoundingBoxCentreUncached(const float fHeight,
                                                     const CVector *corners,
                                                     CVector &vCentre);
  static bool ComputeEntityBoundingBoxCornersUncached(const float fHeight,
                                                      CEntity &entity,
                                                      CVector *corners);
  static void ComputeEntityBoundingBoxPlanesUncachedAll(const float fHeight,
                                                        CEntity &entity,
                                                        CVector *out_normals,
                                                        float *out_ds);
  static void ComputeEntityBoundingBoxPlanesUncached(const float fHeight,
                                                     const CVector *in_corners,
                                                     CVector *out_normals,
                                                     float *out_ds);
  static void ComputeEntityBoundingBoxSegmentPlanesUncachedAll(
      const float fHeight, CEntity &entity, CVector *normals, float *ds);
  static void
  ComputeEntityBoundingBoxSegmentPlanesUncached(const CVector *in_corners,
                                                CVector &in_center,
                                                CVector *normals, float *ds);
};
