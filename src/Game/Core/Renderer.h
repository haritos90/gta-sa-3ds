// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Maths/Vector.h"
#include "dma.h"
#include <rwplcore.h>
#ifdef PLATFORM_3DS
#include "command_parts_3ds.h"
#include "draw_distance_3ds.h"
#endif

class CBaseModelInfo;
class CEntity;
class CPhysical;
class CPtrList;
struct RpAtomic;
struct RpClump;
struct EntityInfo;

// the render lists' sizes (ms_aVisibleEntityPtrs, ms_aVisibleLodPtrs,
// ms_aVisibleSuperLodPtrs and ms_aInVisibleEntityPtrs, the off-screen entities
// whose pre-render effects still run) #5729: 8000 each, PC's 1000 times eight,
// for a Draw Distance up to 4.0 and DrawDistanceToFog; PC wrote past a full
// list. Full, AddEntityToRenderList leaves out what doesn't fit
#ifdef PLATFORM_3DS
// Keep compact render list capacities within New 3DS static memory limits.
#define MAX_VISIBLE_ENTITY_PTRS 1000
#define MAX_VISIBLE_LOD_PTRS 1000
#define MAX_LOD_RENDER_LIST 1021
#else
#define MAX_VISIBLE_ENTITY_PTRS 8000 // real name unknown
#define MAX_VISIBLE_LOD_PTRS 8000    // real name unknown
// #5729: the LOD render list's size (PC's was what PC_Scratch had room for:
// 1021 entries); full, AddToLodRenderList leaves out what doesn't fit
#define MAX_LOD_RENDER_LIST 8192     // ours
#endif
#define MAX_VISIBLE_SUPERLOD_PTRS 50  // real name unknown
#define MAX_INVISIBLE_ENTITY_PTRS 150 // real name unknown
#ifndef PLATFORM_3DS
// new (#5777): ms_aLightOnlyEntityPtrs' size, the traffic lights past their
// poles' draw range whose lights still show
#define MAX_LIGHT_ONLY_ENTITY_PTRS 512
#endif

class CRenderer {
public:
  static CVector ms_vecCameraPosition;
  static float ms_fCameraHeading;
  static float ms_fFarClipPlane;
  static bool ms_bRenderOutsideTunnels;
  static bool ms_bRenderTunnels;

protected:
  static float ms_lodDistScale;

public:
  static void SetLodDistanceScale(float scale) { ms_lodDistScale = scale; }
#ifdef PLATFORM_3DS
  // Multiply base LOD distance by draw-distance, model-detail, and stereo
  // scales.
  static float GetLodDistanceScale() {
    return ms_lodDistScale * PortDrawDistanceScale() * PortModelDetailScale() *
           (PortRenderStereoActive() ? 0.72f : 1.0f);
  }
  static float GetBigLodDistMultiplier();
#else
  static float GetLodDistanceScale() { return ms_lodDistScale; }
#endif
  // new (#5729): Renderer.cpp's SetupDrawDistances has their comment
  static float ms_fSectorScanDist;
  static float ms_fFogDrawDist;
  static float ms_fFogPixelScale;
  static float GetFogDrawDistance() { return ms_fFogDrawDist; }
  static float GetFogDrawDistance(CEntity *pEntity, float boundRadius);
  static float GetMapEntityDrawDistance(CEntity *pEntity,
                                        CBaseModelInfo *pModelInfo,
                                        float lodDist);
  // new (#5782): Renderer.cpp's SetupDrawDistances has their comment
  static float ms_fFogDrawPixels;
  static float ms_fFarthestDrawn; // #5781: Renderer.cpp's NoteFarthestDrawn
  static void NoteFarthestDrawn(CEntity *pEntity, CBaseModelInfo *pModelInfo);
  static float GetMapEntityFadeLength(float lodDist, float fadeDist);
  static void MarkEntityOutOfRange(CEntity *pEntity);
  static void TakeEntityFadeIn(CEntity *pFrom, CEntity *pTo);
  static int32 UpdateEntityFadeIn(CEntity *pEntity);
  static int32 GetEntityFadeInAlpha(CEntity *pEntity);
  static bool IsMapEntityOpaque(CEntity *pEntity, CBaseModelInfo *pModelInfo);
  // #5729: how much further out than PC the map's streamed IPLs are loaded
  // (CIplStore::SetIplsRequired)
  static float ms_fIplLoadMargin;
  static float GetIplLoadMargin() { return ms_fIplLoadMargin; }
  static void SetupDrawDistances();
  // #5783: sa.ini's [Display] DrawDistanceToFog, Display > Graphics' Draw Into
  // Fog row
  static bool GetDrawToFog();
  static void SetDrawToFog(bool on);
  // new (#5777): the map's lights' ranges with the Draw Distance setting;
  // Renderer.cpp has their comment
  static float GetLightRangeScale();
  static float GetFogVisibility(float dist);

protected:
  static int32 ms_nNoOfVisibleEntities;
  static int32 ms_nNoOfVisibleLods;
  static int32 ms_nNoOfVisibleSuperLods;
  static int32 ms_nNoOfInVisibleEntities;
  static CEntity *ms_aVisibleEntityPtrs[MAX_VISIBLE_ENTITY_PTRS];
  static CEntity *ms_aVisibleLodPtrs[MAX_VISIBLE_LOD_PTRS];
  static CEntity *ms_aVisibleSuperLodPtrs[MAX_VISIBLE_SUPERLOD_PTRS];
  static CEntity *ms_aInVisibleEntityPtrs[MAX_INVISIBLE_ENTITY_PTRS];
#ifndef PLATFORM_3DS
  // new (#5777): SetupMapEntityVisibility's AddLightOnlyEntity has their
  // comment
  static int32 ms_nNoOfLightOnlyEntities;
  static CEntity *ms_aLightOnlyEntityPtrs[MAX_LIGHT_ONLY_ENTITY_PTRS];
  static void AddLightOnlyEntity(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                                 float dist);
#endif
  static bool m_loadingPriority;

protected:
  static bool ms_bInTheSky;
  static CEntity *m_pFirstPersonVehicle;
  static float ms_lowLodDistScale;
  static EntityInfo *ms_pLodRenderList;
  static EntityInfo *ms_pLodDontRenderList;

public:
  // IsLoadingPriority ahead of SetIsLoadingPriority, as libGTASA declares them
  // (renderer.h:112, :113) and as the original's copies in streaming.cpp's run
  // come out (407360, then 407370) (#3750, phi)
  static bool IsLoadingPriority() { return m_loadingPriority; }
  static void SetIsLoadingPriority(bool pri) { m_loadingPriority = pri; }
  static float GetLowLodDistanceScale() { return ms_lowLodDistScale; }
  static void Init();
  static void Shutdown();
  static void ConstructRenderList();
  static void PreRender();
#ifdef PLATFORM_3DS
  static bool PortIsFirstPersonVehicle(const CEntity *pEntity) {
    return pEntity == m_pFirstPersonVehicle;
  }
  static void PortQueueSkinJobs();
  static void PortSumRenderList();
  static void PortInvalidateNearSector(int32 x, int32 y);
  static void PortInvalidateDummySector(int32 x, int32 y);
  static void PortInvalidateLodSector(int32 x, int32 y);
  static void PortBumpVisWorldGen();
  static void PortInvalidateVisCaches();
  static bool PortTestSphereInFrameFrustum(const CVector &c, float r);
  static void PortNotifyLodChildDestroyed(const CEntity *pEntity,
                                          int32 oldRendered);
  static void PortSetVisCacheEnabled(bool enabled);
  static bool PortGetVisCacheEnabled();
  static bool PortAddEntityToRenderList(CEntity *pEntity,
                                        CBaseModelInfo *pModelInfo, float dist);
  static bool PortIsShortRangeNonLodFoliage(const CEntity *pEntity,
                                            CBaseModelInfo *pModelInfo,
                                            const CEntity *pLod,
                                            float baseLodDist);
  static float PortGetFlightFoliageAltScale();
  static float PortGetFlightFoliageFadeBlend();
#endif
  static void RenderRoads();
  static void RenderEverythingBarRoads();
  static void RenderFadingInEntities();
  static void RenderAlphaEdges(); // #5749: real names unknown, new
  static bool RenderOpaqueTexelsFirst(CEntity *pEntity, uint32 alphaRef,
                                      float dist);
  // #5988: PS2 Visuals' alpha test, the PS2's (real names unknown, new)
  static bool RenderWithPS2AlphaTest(CEntity *pEntity, uint32 alphaRef);
  static bool IsDrawingPS2AlphaTest();
  static void RenderAtomicPS2Alpha(RpAtomic *pAtomic);
  static void RenderClumpOpaqueFirst(RpClump *pClump); // #5988, new
  static void RenderFadingInUnderwaterEntities();
  static void RenderFirstPersonVehicle();
  static void RenderOneRoad(CEntity *pEntity);
  static void RenderOneNonRoad(CEntity *pEntity);
  static bool SetupVehiclePedLights(CPhysical *pEntity);
  static void RemoveVehiclePedLights(CPhysical *pEntity, bool ResetColours);
  static void RequestObjectsInDirection(const CVector &posn, float heading,
                                        int32 flags);
  static void RequestObjectsInFrustum(RwMatrix *pMatrix, int32 flags);
  static int32 GetObjectsInFrustum(CEntity **pEntityList, float farPlane,
                                   RwMatrix *pMatrix);
  enum VisibilityState {
    ENTITY_INVISIBLE,
    ENTITY_VISIBLE,
    ENTITY_OFFSCREEN,
    ENTITY_STREAM_MODEL,
  };
  static CRenderer::VisibilityState SetupEntityVisibility(CEntity *pEntity,
                                                          float &dist);
  static CRenderer::VisibilityState SetupBigBuildingVisibility(CEntity *pEntity,
                                                               float &dist);
  static CRenderer::VisibilityState
  SetupMapEntityVisibility(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                           float dist, bool doStream);
#ifdef PLATFORM_3DS
  static CRenderer::VisibilityState PortSetupMapEntityVisibility(
      CEntity *pEntity, CBaseModelInfo *pModelInfo, CEntity *pLod,
      float baseLodDist, float lodDist, float boundRadius, float distSq,
      float &inOutDist, bool &inOutHasDist, bool doStream, int screenHint);
#endif
  static bool ShouldModelBeStreamed(CEntity *pEntity, const CVector &posn,
                                    float farPlane);
  static void RequestModelsAhead(); // new (#5721): Renderer.cpp has its comment
protected:
  static void AddEntityToRenderList(CEntity *pEntity, float dist);
  static void ScanWorld();
  static void ConstructPtrList(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList_RequestModels(Int32 BlockX, Int32 BlockY);
  static void ScanPtrList_RequestModels(CPtrList &ptrList);
  static void ScanSectorList_ListModels(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList_ListModelsVisible(Int32 BlockX, Int32 BlockY);
  static void ScanBigBuildingList(Int32 BlockX, Int32 BlockY);
  static EntityInfo *GetLodRenderListBase();
  static EntityInfo *GetLodDontRenderListBase();
  static void ResetLodRenderLists();
  static bool AddToLodRenderList(CEntity *pEntity, float dist);
  static void AddToLodDontRenderList(CEntity *pEntity, float dist);
  static void ProcessLodRenderLists();
};
