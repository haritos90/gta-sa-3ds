#include "Renderer.h"
#include "../Renderer/Draw.h"
#include "../skeleton/skeleton.h"
#include "Camera.h"
#include "Clock.h"
#include "Entity.h"
#include "Game.h"
#include "General.h"
#include "Physical.h"
#include "PtrList.h"
#include "Sector.h"
#include "TimeCycle.h"
#include "World.h"
#include "player.h"
#include <rwcore.h>
#include <rpworld.h>
#include "../Maths/Maths.h"
#include "../ModelInfo/AtomicModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/TimeModelInfo.h"
#include "../Objects/CutsceneObject.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Peds/PlayerPed.h"
#include "../Pipes/CarFXRenderer.h"
#include "../Renderer/PostEffects.h"
#include "../Renderer/glass.h"
#include "../Renderer/Shadows.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/occlusion.h"
#include "../Control/trafficlights.h"
#include "../Renderer/specialfx.h"
#include "../Renderer/pointlights.h"
#include "../Renderer/worldscan.h"
#include "../Renderer/zonecull.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/lights.h"
#include "../RwStuff/setup.h"
#include "../Vehicles/Bike.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"
#include "ModelIds.h"
#include "../Control/replay.h"
#ifdef PLATFORM_3DS
#include <rpmatfx.h>
#include "../Collision/ColTriangle.h"
#include "../Renderer/2DEffect.h"
#include "../Renderer/Coronas.h"
#include "../Renderer/weather.h"
#include "ModelIndices.h"
#include "command_parts_3ds.h"
#include "draw_passes_3ds.h"
#include "flight_vis_3ds.h"
#include "frame_split_3ds.h"
#include "ps2_dist_3ds.h"
#include "render_hooks_3ds.h"
#include "settings_presets_3ds.h"
#include "skin_jobs_3ds.h"
#include "vfx_settings_3ds.h"
#include "vis_sector_cache_3ds.h"
#include "visibility_3ds.h"
#include "update_stage_3ds.h"
#else
#include "../Control/tag.h"
#include "../FrontEnd/Frontend.h"
#define PORT_UPDATE(stage, statement) statement
#define PORT_UPDATE_BEGIN(name, stage)
#define PORT_UPDATE_END(name)
#define PORT_UPDATE_ADD(count, amount) do {} while (0)
#define PORT_VIS_COUNT(count)
#define PORT_VIS_DECISION(tally)
#define PORT_VIS_DECISION_END()
#define PORT_VIS_SCOPE(stage)
#define PORT_VIS_PART(stage, statement) statement
#define PORT_VIS_SCAN_COUNT(counter) do {} while (0)
#endif

// Renderer.cpp.h
struct EntityInfo
{
    CEntity *pEntity;
    float dist;
};

// PC_Scratch
#include "../win/osw.h"

#include "UserSettings.h"
#include "Pools.h"
#include "../Buildings/Building.h"
#include "Dummy.h"
#include <stdint.h>
#include <string.h>
// Direct3D 9's d3d9.h (the Windows SDK's; the ports' stand-in) for the second pass's depth test (D3DRS_ZFUNC)
#include <d3d9.h>
#include <stdlib.h>

// PC_Scratch holds ConstructPtrList's five lists, then the two LOD lists
#define LOD_RENDER_LIST_START 3
#define LOD_DONT_RENDER_LIST_START 1024
// PC's model fades over a fixed distance, where Android's has a setting. The name is ours.
#define LOD_FADE_LENGTH 20.0f
#ifdef PLATFORM_3DS
#include "stream_counters_3ds.h"
#include "stream_tuning_3ds.h"
// Extend forward streaming distance along player travel velocity, capped by horizontal speed.
#define STREAM_LEAD_SECONDS 1.5f
static float gStreamLead;
// In draw reach, model not loaded
static bool gNeededNow;
// Smoothed aircraft foliage fade state updated once per frame in ConstructRenderList.
static bool gPortFlightFoliageActive;
static float gPortFlightSmoothedAgl;
static CVector gPortFlightLastPos;
static float gPortFlightFoliageAltScale = 1.0f;
static float gPortFlightFoliageFadeBlend = 0.0f;
#endif
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
// Accumulates entities added to visible or sorted render lists during ConstructRenderList.
static unsigned gPortVisAdded;
#endif
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
static inline void PortTallyPreEntity(CEntity *entity, unsigned &peds, unsigned &vehicles, unsigned &other)
{
    unsigned type = entity->GetType();
    if (type == ENTITY_TYPE_PED)
        peds++;
    else if (type == ENTITY_TYPE_VEHICLE)
        vehicles++;
    else
        other++;
}
#endif
// A LOD sector's lower edge in world units. The original's line table has its int subtraction, conversion and multiply
// at one column, a macro's, with the `+ 100.0f` after it at a column of its own. Name ours, not the original's
// (unconfirmed).
#define LOD_SECTOR_TO_WORLD(n) (((n) - 15) * 200.0f)
// WORLD_TO_SECTOR and WORLD_TO_LOD_SECTOR, the frustum triangles' conversions, are in World.h.
// The frustum scans' points (Android has the literals): 0 is the camera, 1 to 4 the far plane's corners (top left, top
// right, bottom right, bottom left), 5, 6, 9 and 10 the same corners at SECTOR_SCAN_DIST, and 7, 8, 11 and 12 those
// at a fifth of the width and height (ScanWorld works them out, nothing reads them). frustumTri is the polygon
// CWorldScan::ScanWorld fills, given with its number of points: the camera and two or four corners.
#define NUM_FRUSTUM_POINTS 13  // real name unknown
// how far the sector scans reach: ScanWorld's near scan (its LOD sector scan covers the whole far plane), and the far
// clip RequestObjectsInFrustum and GetObjectsInFrustum set
#define SECTOR_SCAN_DIST 300.0f  // real name unknown
// ConstructPtrList's lists in PC_Scratch: the sector's buildings, the repeat sector's objects, vehicles and peds, and
// the sector's dummies
#define NUM_SCAN_LISTS 5  // real name unknown
// RequestObjectsInDirection's heading conversion is Maths.h's RADTODEG: libGTASA's row 2467:34 puts the multiply and
// the divide in one column, and the + 180.0f at a column of its own (was `heading * 180.0f / PI`)

CVector CRenderer::ms_vecCameraPosition;
static CEntity **gpEntityList;
bool CRenderer::ms_bInTheSky;
bool CRenderer::m_loadingPriority;
float CRenderer::ms_fCameraHeading;
float CRenderer::ms_fFarClipPlane;
int32 CRenderer::ms_nNoOfVisibleEntities;
int32 CRenderer::ms_nNoOfVisibleLods;
int32 CRenderer::ms_nNoOfInVisibleEntities;
int32 CRenderer::ms_nNoOfVisibleSuperLods;
CEntity *CRenderer::ms_aVisibleEntityPtrs[MAX_VISIBLE_ENTITY_PTRS];
CEntity *CRenderer::ms_aVisibleLodPtrs[MAX_VISIBLE_LOD_PTRS];
CEntity *CRenderer::ms_aVisibleSuperLodPtrs[MAX_VISIBLE_SUPERLOD_PTRS];
CEntity *CRenderer::ms_aInVisibleEntityPtrs[MAX_INVISIBLE_ENTITY_PTRS];
#ifndef PLATFORM_3DS
int32 CRenderer::ms_nNoOfLightOnlyEntities;  // #5777
CEntity *CRenderer::ms_aLightOnlyEntityPtrs[MAX_LIGHT_ONLY_ENTITY_PTRS];
#endif
CEntity *CRenderer::m_pFirstPersonVehicle;
EntityInfo *CRenderer::ms_pLodRenderList;
EntityInfo *CRenderer::ms_pLodDontRenderList;
// Set when the camera hardly moved since the last ScanWorld, and read by nothing here (the name is ours)
static bool gbCameraStill;
static int32 gStreamingFlags;
bool CRenderer::ms_bRenderOutsideTunnels;
bool CRenderer::ms_bRenderTunnels;
float CRenderer::ms_lodDistScale = 1.2f;
float CRenderer::ms_lowLodDistScale = 1.0f;
float CRenderer::ms_fSectorScanDist = SECTOR_SCAN_DIST;
float CRenderer::ms_fFogDrawDist = 0.0f;
float CRenderer::ms_fFogPixelScale = 0.0f;
float CRenderer::ms_fIplLoadMargin = 0.0f;
// the low LOD scale's range, as heights and a scale, which aren't folded so are variables
static float gfLowLodScaleMinHeight = 80.0f;
static float gfLowLodScaleMaxHeight = 250.0f;
static float gfLowLodScaleMax = 2.2f;
static float gfLodZShift = -100.0f;
static float gCameraHeadingFwdX = 0.0f;
static float gCameraHeadingFwdY = 1.0f;
static uint32 gVisibleIsRoadBits[(MAX_VISIBLE_ENTITY_PTRS + 31) / 32];
static int32 gVisibleIsRoadCount = -1;
// a const in .rdata, as 1.0f minus it isn't folded (the DWARF's name, Renderer.cpp:1018)
static const float TEST_BASE_LIGHTING_VAL = 0.05f;

// The float literals left bare in this file are tuning (forces, speeds, distances, times, scales) and arithmetic, most
// used once with no meaning beyond it. Android's Renderer.cpp has 45 of their 48 values as literals too, and no name is
// known for them, so they stay numbers (#4452).

#ifdef PLATFORM_3DS
// Generation counter bumped whenever static buildings, dummies, or LODs change world or RW state.
uint32 gPortVisWorldGen = 1;

// Per-sector split hot/cold visibility caches for buildings, dummies, and LODs.
static PortVisSectorArena<NUM_SECTORS_X * NUM_SECTORS_Y, 1024, 512, 3072> gPortNearVisCache;
static PortVisSectorArena<NUM_SECTORS_X * NUM_SECTORS_Y, 512, 256, 768> gPortDummyVisCache;
static PortVisSectorArena<NUM_LOD_SECTORS_X * NUM_LOD_SECTORS_Y, 512, 256, 1536> gPortLodVisCache;
static PortLodRenderedBloom gPortLodRenderedBloom;
static PortVisSeenSet gPortVisSeenEntity;
static PortVisFrameParams gPortVisFrameParams;

static inline void PortLoadFrustumSnapshot(PortFrustumSnapshot &dst, const CMatrix &invMat,
                                           const CVector *worldNormals, const float *worldOffsets)
{
    const RwMatrix *pRw = (const RwMatrix *)&invMat;
    const CVector &leftN = TheCamera.GetLeftFrustumNormal();
    const CVector &topN = TheCamera.GetTopFrustumNormal();
    float wnx[4], wny[4], wnz[4], woff[4];
    for (int i = 0; i < 4; i++)
    {
        wnx[i] = worldNormals[i].x;
        wny[i] = worldNormals[i].y;
        wnz[i] = worldNormals[i].z;
        woff[i] = worldOffsets[i];
    }
    dst.LoadRaw(pRw->right.x, pRw->up.x, pRw->at.x, pRw->pos.x, pRw->right.y, pRw->up.y, pRw->at.y, pRw->pos.y,
                pRw->right.z, pRw->up.z, pRw->at.z, pRw->pos.z, CDraw::GetNearClipZ(), CDraw::GetFarClipZ(), leftN.x,
                leftN.y, topN.z, topN.y, wnx, wny, wnz, woff);
}

struct PortMaskedFrustumPred
{
    const PortFrustumSnapshot *frustum;
    uint8_t mask;

    inline bool operator()(float cx, float cy, float cz, float r) const
    {
        return frustum->TestMasked(cx, cy, cz, r, mask);
    }
};

struct PortCameraFrustumPred
{
    PortFrustumSnapshot main;
    PortFrustumSnapshot mirror;
    bool hasMirror;

    inline void Snapshot()
    {
        PortLoadFrustumSnapshot(main, TheCamera.GetInverseMatrix(), TheCamera.GetFrustumWorldNormals(),
                                TheCamera.GetFrustumPlaneOffsets());
        hasMirror = (CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE || TheCamera.m_bMirrorActive);
        if (hasMirror)
        {
            PortLoadFrustumSnapshot(mirror, TheCamera.GetMirrorInverseMatrix(),
                                    TheCamera.GetFrustumWorldNormals_Mirror(),
                                    TheCamera.GetFrustumPlaneOffsets_Mirror());
        }
    }

    inline bool operator()(float cx, float cy, float cz, float r) const
    {
        if (main.Test(cx, cy, cz, r))
            return true;
        if (hasMirror)
            return mirror.Test(cx, cy, cz, r);
        return false;
    }

    inline PortVisFrustumClass ClassifyAABB(const PortVisSectorSlot &slot, uint8_t &outMask) const
    {
        if (hasMirror)
        {
            outMask = PORT_FRUSTUM_MASK_ALL;
            return PORT_VIS_FRUSTUM_STRADDLED;
        }
        return main.TestAABB(slot.minX, slot.minY, slot.minZ, slot.maxX, slot.maxY, slot.maxZ, slot.maxEntryR,
                             outMask);
    }
};

static PortCameraFrustumPred gPortFrameFrustum;
static bool gPortFrameFrustumValid;

struct PortFrameFrustumScope
{
    PortFrameFrustumScope() { gPortFrameFrustumValid = true; }
    ~PortFrameFrustumScope() { gPortFrameFrustumValid = false; }
};

static inline bool PortEntityOnScreen(const CEntity *pEntity)
{
    CVector centre;
    float radius;
    pEntity->PortGetBoundSphere(centre, radius);
    const bool onScreen = CRenderer::PortTestSphereInFrameFrustum(centre, radius);
    PortVisibilityOnScreen(onScreen);
    return onScreen;
}

// Per-view static visibility replay cache for stationary camera frames (~6.8 KB).
static const int PORT_STATIC_VIEW_MAX_SECTORS = 96;
static const int PORT_STATIC_VIEW_MAX_VISIBLE = 384;
static const int PORT_STATIC_VIEW_MAX_STREAM = 96;
static const int PORT_STATIC_VIEW_MAX_OFFSCREEN_FX = 32;

static const uint8_t PORT_STATIC_STREAM_IS_LOD = 1u << 0;
static const uint8_t PORT_STATIC_STREAM_WAS_UNLOADED = 1u << 1;
static const uint8_t PORT_STATIC_STREAM_SET_PRIORITY = 1u << 2;
static const uint8_t PORT_STATIC_STREAM_NEEDED_NOW = 1u << 3;
static const uint8_t PORT_STATIC_STREAM_PRIORITY_ENTITY = 1u << 4;

struct PortStaticVisEntry
{
    CEntity *entity;
    CBaseModelInfo *modelInfo;
    float dist;
};

struct PortStaticStreamEntry
{
    CEntity *entity;
    CBaseModelInfo *modelInfo;
    float dist;
    uint8_t flags;
    uint8_t pad[3];
};

struct PortStaticViewKey
{
    PortFrustumSnapshot frustum;
    float camX;
    float camY;
    float camZ;
    float sectorScanDist;
    float fogDrawDist;
    float fogPixelScale;
    float farClipPlane;
    float lowLodDistScale;
    float lodDistMult;
    float cameraHeading;
    float streamLead;
    float flightFoliageAltScale;
    float flightFoliageFadeBlend;
    int32 streamingRequested;
    uint32 worldGen;
    uint32 occGen;
    uint8_t currArea;
    uint8_t clockHour;
    uint8_t flags;
    uint8_t pad;
};

struct PortStaticViewCache
{
    PortStaticViewKey key;
    int16_t nearSectorX[PORT_STATIC_VIEW_MAX_SECTORS];
    int16_t nearSectorY[PORT_STATIC_VIEW_MAX_SECTORS];
    uint32_t nearPriorityBits[(PORT_STATIC_VIEW_MAX_SECTORS + 31) / 32];
    PortStaticVisEntry visibleStatic[PORT_STATIC_VIEW_MAX_VISIBLE];
    uint32_t visibleFadeBits[(PORT_STATIC_VIEW_MAX_VISIBLE + 31) / 32];
    PortStaticStreamEntry streamStatic[PORT_STATIC_VIEW_MAX_STREAM];
    CEntity *offscreenFxStatic[PORT_STATIC_VIEW_MAX_OFFSCREEN_FX];
    uint16_t nearSectorCount;
    uint16_t visibleCount;
    uint16_t streamCount;
    uint16_t offscreenFxCount;
    bool valid;
};

static PortStaticViewCache gPortStaticView;
static PortStaticCaptureGate<PortStaticViewKey> gPortStaticGate;
static bool gPortStaticCapturing;
static bool gPortStaticCaptureDirty;

static inline void PortRecordStaticStream(CEntity *pEntity, CBaseModelInfo *pModelInfo, float dist, uint8_t flags)
{
    if (!gPortStaticCapturing)
        return;
    if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
        return;
    if (gPortStaticView.streamCount >= PORT_STATIC_VIEW_MAX_STREAM)
    {
        gPortStaticCaptureDirty = true;
        return;
    }
    PortStaticStreamEntry &dst = gPortStaticView.streamStatic[gPortStaticView.streamCount++];
    dst.entity = pEntity;
    dst.modelInfo = pModelInfo;
    dst.dist = dist;
    dst.flags = flags;
    dst.pad[0] = dst.pad[1] = dst.pad[2] = 0;
}

static inline void PortRecordStaticOffscreenFx(CEntity *pEntity)
{
    if (!gPortStaticCapturing)
        return;
    if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
        return;
    if (gPortStaticView.offscreenFxCount >= PORT_STATIC_VIEW_MAX_OFFSCREEN_FX)
    {
        gPortStaticCaptureDirty = true;
        return;
    }
    gPortStaticView.offscreenFxStatic[gPortStaticView.offscreenFxCount++] = pEntity;
}

#ifdef GTASA_3DS_TEST_HARNESS
static bool gPortVisCacheEnabled = true;
#endif

void CRenderer::PortSetVisCacheEnabled(bool enabled)
{
#ifdef GTASA_3DS_TEST_HARNESS
    gPortVisCacheEnabled = enabled;
    if (!enabled)
    {
        gPortStaticView.valid = false;
        gPortStaticGate.Reset();
    }
#else
    (void)enabled;
#endif
}

bool CRenderer::PortGetVisCacheEnabled()
{
#ifdef GTASA_3DS_TEST_HARNESS
    return gPortVisCacheEnabled;
#else
    return true;
#endif
}

void CRenderer::PortInvalidateNearSector(int32 x, int32 y)
{
    if (x >= 0 && y >= 0 && x < NUM_SECTORS_X && y < NUM_SECTORS_Y)
        gPortNearVisCache.Invalidate(y * NUM_SECTORS_X + x);
    gPortVisWorldGen++;
}

void CRenderer::PortInvalidateDummySector(int32 x, int32 y)
{
    if (x >= 0 && y >= 0 && x < NUM_SECTORS_X && y < NUM_SECTORS_Y)
        gPortDummyVisCache.Invalidate(y * NUM_SECTORS_X + x);
    gPortVisWorldGen++;
}

void CRenderer::PortInvalidateLodSector(int32 x, int32 y)
{
    if (x >= 0 && y >= 0 && x < NUM_LOD_SECTORS_X && y < NUM_LOD_SECTORS_Y)
        gPortLodVisCache.Invalidate(y * NUM_LOD_SECTORS_X + x);
    gPortVisWorldGen++;
}

void CRenderer::PortBumpVisWorldGen()
{
    gPortVisWorldGen++;
}

bool CRenderer::PortTestSphereInFrameFrustum(const CVector &c, float r)
{
    if (gPortFrameFrustumValid)
        return gPortFrameFrustum(c.x, c.y, c.z, r);
    return TheCamera.IsSphereVisible(c, r);
}

void CRenderer::PortInvalidateVisCaches()
{
    gPortNearVisCache.Reset();
    gPortDummyVisCache.Reset();
    gPortLodVisCache.Reset();
    gPortStaticView.valid = false;
    gPortStaticGate.Reset();
    gPortVisWorldGen++;
}

void CRenderer::PortNotifyLodChildDestroyed(const CEntity *pEntity, int32 oldRendered)
{
    gPortLodRenderedBloom.OnReset(pEntity, oldRendered);
}

static inline void PortAddLodChildRendered(CEntity *pLod)
{
    const int oldRendered = pLod->GetNumLodChildrenRendered();
    pLod->AddLodChildRendered();
    const int newRendered = pLod->GetNumLodChildrenRendered();
    if (oldRendered <= 0 && newRendered > 0)
    {
        CRect rect = pLod->GetBoundRect();
        if (rect.left < -WORLD_HALF_SIZE)
            rect.left = -WORLD_HALF_SIZE;
        if (rect.right >= WORLD_HALF_SIZE)
            rect.right = WORLD_HALF_SIZE - 1.0f;
        if (rect.bottom < -WORLD_HALF_SIZE)
            rect.bottom = -WORLD_HALF_SIZE;
        if (rect.top > WORLD_HALF_SIZE)
            rect.top = WORLD_HALF_SIZE - 1.0f;
        CBaseModelInfo *pLodModel = CModelInfo::GetModelInfo(pLod->GetModelIndex());
        const uint8 modelType = pLodModel->GetModelType();
        const bool isNormalLod = pLod->GetAreaCode() == 0 && pLod->m_nFlags.bIsBIGBuilding &&
                                 !pLod->m_nFlags.bTunnel && !pLod->m_nFlags.bTunnelTransition &&
                                 pLod->GetLod() == NULL && modelType != MI_TYPE_TIME &&
                                 modelType != MI_TYPE_VEHICLE && pLod->GetIsTypeBuilding();
        gPortLodRenderedBloom.OnAdd(pLod, oldRendered, newRendered, (int)WORLD_TO_LOD_SECTOR(rect.left),
                                    (int)WORLD_TO_LOD_SECTOR(rect.right), (int)WORLD_TO_LOD_SECTOR(rect.bottom),
                                    (int)WORLD_TO_LOD_SECTOR(rect.top), isNormalLod);
    }
}

static inline void PortResetLodRenderedCounter(CEntity *pEntity)
{
    const int oldRendered = pEntity->GetNumLodChildrenRendered();
    pEntity->ResetLodRenderedCounter();
    gPortLodRenderedBloom.OnReset(pEntity, oldRendered);
}

static inline void PortSetLodChildCannotRender(CEntity *pLod)
{
    const int oldRendered = pLod->GetNumLodChildrenRendered();
    pLod->SetLodChildCannotRender();
    gPortLodRenderedBloom.OnReset(pLod, oldRendered);
}

static inline bool PortDistLessThan(float distSq, float distVal, bool hasDist, float limit)
{
    if (limit <= 0.0f)
        return false;
    if (hasDist)
        return distVal < limit;
    return distSq < limit * limit;
}

static inline float PortEnsureDist(float distSq, float &inOutDist, bool &inOutHasDist)
{
    if (!inOutHasDist)
    {
        inOutDist = CMaths::Sqrt(distSq);
        inOutHasDist = true;
    }
    return inOutDist;
}

static bool PortFillVisEntry(PortVisHotDist &outHotDist, PortVisHotSphere &outHotSphere, PortVisMeta &outMeta,
                             CEntity *pEntity, Int32 blockX, Int32 blockY, bool bLodList)
{
    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
    CEntity *pLod = pEntity->GetLod();
    CVector lodPos = pLod ? pLod->GetPosition() : pEntity->GetPosition();
    CVector boundCentre;
    float boundRadius;
    pEntity->PortFetchBoundSphere(boundCentre, boundRadius);

    uint16_t flags = 0;
    if (pEntity->m_nFlags.bTunnel)
        flags |= PORT_VIS_FLAG_TUNNEL;
    if (pEntity->m_nFlags.bTunnelTransition)
        flags |= PORT_VIS_FLAG_TUNNEL_TRANS;
    if (pEntity->m_nFlags.bIsBIGBuilding)
        flags |= PORT_VIS_FLAG_BIG_BUILDING;
    if (pLod != NULL)
    {
        flags |= PORT_VIS_FLAG_HAS_LOD;
        if (pLod->GetNumLodChildren() > 1)
            flags |= PORT_VIS_FLAG_MULTI_LOD_PARENT;
    }
    if (pEntity->GetNumLodChildren() > 0)
        flags |= PORT_VIS_FLAG_HAS_LOD_CHILDREN;
    if (pEntity->m_nFlags.bHasPreRenderEffects)
        flags |= PORT_VIS_FLAG_PRERENDER_FX;
    if (pEntity->m_nFlags.bIsProcObject)
        flags |= PORT_VIS_FLAG_PROC_OBJECT;

    CRect rect = pEntity->GetBoundRect();
    if (rect.left < -WORLD_HALF_SIZE)
        rect.left = -WORLD_HALF_SIZE;
    if (rect.right >= WORLD_HALF_SIZE)
        rect.right = WORLD_HALF_SIZE - 1.0f;
    if (rect.bottom < -WORLD_HALF_SIZE)
        rect.bottom = -WORLD_HALF_SIZE;
    if (rect.top > WORLD_HALF_SIZE)
        rect.top = WORLD_HALF_SIZE - 1.0f;
    int32 nLeft, nBottom, nRight, nTop;
    if (bLodList)
    {
        nLeft = (int32)WORLD_TO_LOD_SECTOR(rect.left);
        nBottom = (int32)WORLD_TO_LOD_SECTOR(rect.bottom);
        nRight = (int32)WORLD_TO_LOD_SECTOR(rect.right);
        nTop = (int32)WORLD_TO_LOD_SECTOR(rect.top);
    }
    else
    {
        nLeft = SECTOR_FROM_COORD(rect.left);
        nBottom = SECTOR_FROM_COORD(rect.bottom);
        nRight = SECTOR_FROM_COORD(rect.right);
        nTop = SECTOR_FROM_COORD(rect.top);
    }
    if (pEntity->m_nFlags.bIsBIGBuilding == bLodList && nLeft == blockX && nRight == blockX && nBottom == blockY &&
        nTop == blockY)
        flags |= PORT_VIS_FLAG_SINGLE_SECTOR;

    const uint8 modelType = pModelInfo->GetModelType();
    uint8_t timeOn = 0;
    uint8_t timeOff = 0;
    if (modelType == MI_TYPE_TIME)
    {
        flags |= PORT_VIS_FLAG_TIME_MODEL;
        CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
        if (pTimeInfo && pTimeInfo->GetOtherTimeModel() == -1)
        {
            const int32 on = pTimeInfo->GetTimeOn();
            const int32 off = pTimeInfo->GetTimeOff();
            if (on >= 0 && on < 64 && off >= 0 && off < 64)
            {
                flags |= PORT_VIS_FLAG_TIME_SIMPLE;
                timeOn = (uint8_t)on;
                timeOff = (uint8_t)off;
            }
        }
    }

    if (bLodList)
    {
        if (modelType == MI_TYPE_VEHICLE || !pEntity->GetIsTypeBuilding())
            flags |= PORT_VIS_FLAG_SPECIAL;
    }
    else
    {
        CAtomicModelInfo *pAtomic = pModelInfo->AsAtomicModelInfoPtr();
        if (pAtomic == NULL)
        {
            if (modelType != MI_TYPE_CLUMP && modelType != MI_TYPE_WEAPON)
                flags |= PORT_VIS_FLAG_SPECIAL;
        }
        else if (modelType != MI_TYPE_TIME && pEntity->m_nFlags.bDontStream)
        {
            flags |= PORT_VIS_FLAG_SPECIAL;
        }
        if (pEntity->GetIsTypeVehicle())
            flags |= PORT_VIS_FLAG_SPECIAL;
    }

    const uint8_t areaCode = pEntity->GetAreaCode();
    outHotDist.lodX = lodPos.x;
    outHotDist.lodY = lodPos.y;
    outHotDist.lodZ = lodPos.z;
    outHotDist.baseLodDist = pModelInfo->GetLodDistanceUnscaled();
    outHotSphere.cx = boundCentre.x;
    outHotSphere.cy = boundCentre.y;
    outHotSphere.cz = boundCentre.z;
    outHotSphere.r = boundRadius;

    outMeta.entity = pEntity;
    outMeta.modelInfo = pModelInfo;
    outMeta.lod = pLod;
    outMeta.packed = PortVisMeta::Pack(flags, areaCode, timeOn, timeOff);

    return bLodList ? PortVisIsNormalLod(flags, areaCode) : PortVisIsNormalNear(flags, areaCode);
}

static const uint16_t PORT_VIS_MAX_PARTITION_COUNT = 128;

template <typename Arena>
static bool PortGetOrFillVisSector(Arena &arena, int sectorIndex, Int32 blockX, Int32 blockY, CPtrList &list,
                                   bool bLodList, const PortVisSectorSlot *&outSlot,
                                   const PortVisHotDist *&outHotDist, const PortVisHotSphere *&outHotSphere,
                                   const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx)
{
    if (arena.Lookup(sectorIndex, outSlot, outHotDist, outHotSphere, outMeta, outOrigIdx))
        return true;

    uint16_t count = 0;
    for (CPtrNode *pNode = list.GetHeadPtr(); pNode; pNode = pNode->GetNextPtr())
        count++;

    uint16_t slotIndex = PORT_VIS_SLOT_INVALID;
    PortVisHotDist *pHotDistDst = NULL;
    PortVisHotSphere *pHotSphereDst = NULL;
    PortVisMeta *pMetaDst = NULL;
    uint8_t *pOrigDst = NULL;
    if (!arena.BeginFill(sectorIndex, count, slotIndex, pHotDistDst, pHotSphereDst, pMetaDst, pOrigDst))
        return false;
    if (count == 0)
    {
        outSlot = NULL;
        outHotDist = NULL;
        outHotSphere = NULL;
        outMeta = NULL;
        outOrigIdx = NULL;
        return true;
    }

    // Partition normal entries into [0..front) and slow entries into [back..count) when small enough.
    const bool allowPartition = (count <= PORT_VIS_MAX_PARTITION_COUNT);
    uint16_t front = 0;
    uint16_t back = count;
    uint16_t seq = 0;
    for (CPtrNode *pNode = list.GetHeadPtr(); pNode; pNode = pNode->GetNextPtr(), seq++)
    {
        PortVisHotDist tmpHotDist;
        PortVisHotSphere tmpHotSphere;
        PortVisMeta tmpMeta;
        const bool isNormal =
            PortFillVisEntry(tmpHotDist, tmpHotSphere, tmpMeta, (CEntity *)pNode->GetPtr(), blockX, blockY, bLodList);
        if (!allowPartition)
        {
            pHotDistDst[seq] = tmpHotDist;
            pHotSphereDst[seq] = tmpHotSphere;
            pMetaDst[seq] = tmpMeta;
            pOrigDst[seq] = 0;
        }
        else if (isNormal)
        {
            pHotDistDst[front] = tmpHotDist;
            pHotSphereDst[front] = tmpHotSphere;
            pMetaDst[front] = tmpMeta;
            pOrigDst[front] = (uint8_t)seq;
            front++;
        }
        else
        {
            back--;
            pHotDistDst[back] = tmpHotDist;
            pHotSphereDst[back] = tmpHotSphere;
            pMetaDst[back] = tmpMeta;
            pOrigDst[back] = (uint8_t)seq;
        }
    }
    if (allowPartition)
    {
        // Restore original sector list order within the slow partition.
        for (uint16_t lo = front, hi = count; lo + 1 < hi; lo++, hi--)
        {
            PortVisHotDist dTmp = pHotDistDst[lo];
            pHotDistDst[lo] = pHotDistDst[hi - 1];
            pHotDistDst[hi - 1] = dTmp;
            PortVisHotSphere sTmp = pHotSphereDst[lo];
            pHotSphereDst[lo] = pHotSphereDst[hi - 1];
            pHotSphereDst[hi - 1] = sTmp;
            PortVisMeta mTmp = pMetaDst[lo];
            pMetaDst[lo] = pMetaDst[hi - 1];
            pMetaDst[hi - 1] = mTmp;
            uint8_t oTmp = pOrigDst[lo];
            pOrigDst[lo] = pOrigDst[hi - 1];
            pOrigDst[hi - 1] = oTmp;
        }
    }

    arena.CommitFill(slotIndex, allowPartition ? front : 0);
    outSlot = &arena.slots[slotIndex];
    outHotDist = pHotDistDst;
    outHotSphere = pHotSphereDst;
    outMeta = pMetaDst;
    outOrigIdx = pOrigDst;
    return true;
}

static bool PortGetNearVisSector(Int32 blockX, Int32 blockY, CPtrList &list, const PortVisSectorSlot *&outSlot,
                                 const PortVisHotDist *&outHotDist, const PortVisHotSphere *&outHotSphere,
                                 const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx)
{
    if (blockX < 0 || blockY < 0 || blockX >= NUM_SECTORS_X || blockY >= NUM_SECTORS_Y)
        return false;
    return PortGetOrFillVisSector(gPortNearVisCache, blockY * NUM_SECTORS_X + blockX, blockX, blockY, list, false,
                                  outSlot, outHotDist, outHotSphere, outMeta, outOrigIdx);
}

static bool PortGetDummyVisSector(Int32 blockX, Int32 blockY, CPtrList &list, const PortVisSectorSlot *&outSlot,
                                  const PortVisHotDist *&outHotDist, const PortVisHotSphere *&outHotSphere,
                                  const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx)
{
    if (blockX < 0 || blockY < 0 || blockX >= NUM_SECTORS_X || blockY >= NUM_SECTORS_Y)
        return false;
    return PortGetOrFillVisSector(gPortDummyVisCache, blockY * NUM_SECTORS_X + blockX, blockX, blockY, list, false,
                                  outSlot, outHotDist, outHotSphere, outMeta, outOrigIdx);
}

static bool PortGetLodVisSector(Int32 blockX, Int32 blockY, CPtrList &list, const PortVisSectorSlot *&outSlot,
                                const PortVisHotDist *&outHotDist, const PortVisHotSphere *&outHotSphere,
                                const PortVisMeta *&outMeta, const uint8_t *&outOrigIdx)
{
    if (blockX < 0 || blockY < 0 || blockX >= NUM_LOD_SECTORS_X || blockY >= NUM_LOD_SECTORS_Y)
        return false;
    return PortGetOrFillVisSector(gPortLodVisCache, blockY * NUM_LOD_SECTORS_X + blockX, blockX, blockY, list, true,
                                  outSlot, outHotDist, outHotSphere, outMeta, outOrigIdx);
}

// Inserts entity into exact dedup table; backfills scan codes once if capacity overflows.
static inline bool PortSeenSetTryInsert(CEntity *pEntity, UInt16 nScanCode)
{
    bool needFallback = false;
    const bool wasOverflowed = gPortVisSeenEntity.overflowed;
    if (!gPortVisSeenEntity.TryInsert(pEntity, needFallback))
        return false;
    if (!needFallback)
        return true;
    if (!wasOverflowed)
    {
        for (unsigned i = 0; i < PortVisSeenSet::SIZE; i++)
        {
            if (gPortVisSeenEntity.entries[i] != NULL)
                ((CEntity *)gPortVisSeenEntity.entries[i])->SetScanCode(nScanCode);
        }
    }
    if (pEntity->GetScanCode() == nScanCode)
        return false;
    pEntity->SetScanCode(nScanCode);
    return true;
}

static inline float PortGetDayNightBalance()
{
    const float minutes = CClock::GetMinutesSinceMidnight();
    if (minutes < DAYNIGHT_NIGHT_END_MINUTES)
        return 1.0f;
    if (minutes < DAYNIGHT_DAY_START_MINUTES)
        return (DAYNIGHT_DAY_START_MINUTES - minutes) / 60.0f;
    if (minutes < DAYNIGHT_DAY_END_MINUTES)
        return 0.0f;
    if (minutes < DAYNIGHT_NIGHT_START_MINUTES)
        return 1.0f - (DAYNIGHT_NIGHT_START_MINUTES - minutes) / 60.0f;
    return 1.0f;
}

static inline bool PortModelHasActive2dLight(CEntity *pEntity, CBaseModelInfo *pBaseModel, float dayNightFade,
                                             bool wetOverride, bool sunGlareActive)
{
    if (pEntity->m_nFlags.bRenderDamaged || !pEntity->m_nFlags.bIsVisible)
        return false;
    if (pEntity->m_pMat && pEntity->m_pMat->GetUp().z < 0.96f)
        return false;
    const int32 numEffects = pBaseModel->GetNum2dEffects();
    for (int32 i = 0; i < numEffects; i++)
    {
        C2dEffect *pEffect = pBaseModel->Get2dEffect(i);
        if (pEffect->m_type == ET_LIGHT)
        {
            const uint16 lf = pEffect->attr.l.m_flags;
            if ((lf & LIGHT_FLAG_FOG_ALWAYS) != 0)
                return true;
            if ((lf & LIGHT_FLAG_AT_DAY) != 0 && (lf & LIGHT_FLAG_AT_NIGHT) != 0)
                return true;
            if ((lf & LIGHT_FLAG_AT_DAY) != 0 && dayNightFade < 1.0f)
                return true;
            if ((lf & LIGHT_FLAG_AT_NIGHT) != 0 && dayNightFade > 0.0f)
                return true;
            if (pEffect->attr.l.m_flashiness == FL_RANDOM_OVERRIDE_IF_WET && wetOverride)
                return true;
        }
        else if (pEffect->m_type == ET_SUNGLARE && sunGlareActive)
        {
            return true;
        }
    }
    return false;
}

// Fast-skip PreRender for opaque static atomic buildings, dummies, and simple static objects.
static inline bool PortTryFastSkipBuildingPreRender(CEntity *pEntity, float dayNightFade, bool wetOverride,
                                                    bool sunGlareActive)
{
    const int32 entType = pEntity->GetType();
    const bool isBuilding = (entType == ENTITY_TYPE_BUILDING);
    const bool isDummy = (entType == ENTITY_TYPE_DUMMY);
    const bool isObject = (entType == ENTITY_TYPE_OBJECT);
    if (!isBuilding && !isDummy && !isObject)
        return false;
    if (pEntity->m_nFlags.bHasRoadsignText)
        return false;
    if (isObject)
    {
        CObject *pObj = (CObject *)pEntity;
        if (!pEntity->m_nFlags.bIsStatic || pObj->ObjectCreatedBy == CUTSCENE_OBJECT ||
            pObj->m_nObjectFlags.bCalculateLighting || pObj->m_fScale != 1.0f || pObj->m_nObjectFlags.bScaled ||
            pObj->GetModelIndex() == MI_GRASSPLANT)
            return false;
    }
    RwObject *pRw = pEntity->GetRwObject();
    if (!pRw || RwObjectGetType(pRw) != rpATOMIC)
        return false;
    CBaseModelInfo *pBaseModel = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
    if (pEntity->m_nFlags.bHasPreRenderEffects)
    {
        if (!isBuilding)
            return false;
        CAtomicModelInfo *pAtomic = pBaseModel->AsAtomicModelInfoPtr();
        if (!pAtomic || pAtomic->GetIsAnyTree() || pAtomic->GetIsCrane())
            return false;
    }
    if (pBaseModel->GetNum2dEffects() != 0 &&
        PortModelHasActive2dLight(pEntity, pBaseModel, dayNightFade, wetOverride, sunGlareActive))
        return false;
    if (!pBaseModel->GetHasBeenPreRendered())
    {
        if (pBaseModel->GetAlpha() < MI_ALPHA_OPAQUE)
            return false;
        RwObject *pModelRw = pBaseModel->GetRwObject();
        if (pModelRw)
        {
            if (RwObjectGetType(pModelRw) != rpATOMIC)
                return false;
            if (RpMatFXAtomicQueryEffects((RpAtomic *)pModelRw))
                return false;
        }
        pBaseModel->SetHasBeenPreRendered(true);
    }
    if (isObject)
    {
        CObject *pObj = (CObject *)pEntity;
        if (pObj->m_pAttachToEntity == NULL)
            pObj->m_lightingFromCollision = CColTriangle::CalculateLighting(pObj->m_storedCollisionLighting, 0.5f);
    }
    return true;
}
#endif

void CRenderer::Init()
{
#ifdef PLATFORM_3DS
    ms_bInTheSky = false;
    gPortFlightFoliageActive = false;
    gPortFlightSmoothedAgl = 0.0f;
    gPortFlightFoliageAltScale = 1.0f;
    gPortFlightFoliageFadeBlend = 0.0f;
    gPortNearVisCache.Reset();
    gPortDummyVisCache.Reset();
    gPortLodVisCache.Reset();
    gPortLodRenderedBloom.Clear();
    gPortStaticView.valid = false;
    gPortStaticGate.Reset();
    gPortFrameFrustumValid = false;
    gPortVisWorldGen++;
#endif
}

void CRenderer::Shutdown()
{
#ifdef PLATFORM_3DS
    ms_bInTheSky = false;
    gPortFlightFoliageActive = false;
    gPortFlightSmoothedAgl = 0.0f;
    gPortFlightFoliageAltScale = 1.0f;
    gPortFlightFoliageFadeBlend = 0.0f;
    gPortNearVisCache.Reset();
    gPortDummyVisCache.Reset();
    gPortLodVisCache.Reset();
    gPortLodRenderedBloom.Clear();
    gPortStaticView.valid = false;
    gPortStaticGate.Reset();
    gPortFrameFrustumValid = false;
    gPortVisWorldGen++;
#endif
}

// #5729 (#5705): the Draw Distance setting (ms_lodDistScale) goes to 4.0, where PC's menu stopped at 1.8, and sa.ini's
// [Display] DrawDistanceToFog has the map drawn to the far clip, so it appears hidden in the fog. Read once, and set by
// Display > Graphics' Draw Into Fog row (#5783), which takes effect at the next frame (SetupDrawDistances reads it)
#define PC_LOD_DIST_SCALE_MAX 1.8f  // the most PC's menu set (Frontend.h's LOD_PC_MAX)
// the most SetupDrawDistances loads the map's IPLs further out than PC: the far clip is at most 1500 m (CTimeCycle),
// and an IPL loads within 200-350 m of its entities' bounds, plus 1200 m covers it
#define IPL_LOAD_MARGIN_MAX 1200.0f
// where a procedural object has faded in, with DrawDistanceToFog: PC_PlantsMgr.h's PLANTMGR_LOCTRI_RANGE (100 m, where
// they're made) less LOD_FADE_LENGTH and a margin for the triangle's size
#define PROC_OBJECT_FADE_DIST 70.0f
static int32 ChosenDrawToFog = -1;

bool CRenderer::GetDrawToFog()
{
    if (ChosenDrawToFog < 0)
    {
        // UserSettingsGetNamed checks the value (UserSettings.cpp's NamedKeys) and says on stderr when it can't take one
        char value[16];
#ifdef PLATFORM_3DS
        ChosenDrawToFog = UserSettingsGetNamed("DrawDistanceToFog", value, sizeof(value)) ? atoi(value) : 0;
#else
        ChosenDrawToFog = UserSettingsGetNamed("DrawDistanceToFog", value, sizeof(value)) ? atoi(value) : 1;
#endif
    }
    return ChosenDrawToFog != 0;
}

// new (#5783): Display > Graphics' Draw Into Fog row, and its Restore Defaults (on); kept in sa.ini
void CRenderer::SetDrawToFog(bool on)
{
    ChosenDrawToFog = on ? 1 : 0;
    UserSettingsSetNamed("DrawDistanceToFog", on ? "1" : "0");
}

// New (#5777): the map's lights had ranges of their own that the Draw Distance setting never touched (PC's too): a
// street lamp's or a neon's corona its model's (the 2d effect's far clip: 100 m for the street lamps, 30-300 m for
// most others, 800-900 m for lights on buildings, lit at night; faded in from there to half of it, CCoronas::Render), a
// traffic light's TRAFFIC_LIGHT_CORONA_RANGE (50 m), and their pools of light on the ground
// STATIC_SHADOW_DEFAULT_DRAW_DIST (40 m). (What really hid the lights near the camera was the corona pool, full at
// night: Coronas.h's MAX_NUM_CORONAS.) PC's menu stopped at 1.8, where the lamps themselves were drawn out to
// a few hundred metres, so the lights came on close by, along a street lit up to there and dark past it; at 4.0
// (#5729) the street is drawn far further, and the lights' edge looked like them popping in close to the camera.
// Above PC's 1.8 every such range is scaled by the setting over 1.8 (2.2 at 4.0), as SetupDrawDistances scales the
// near scan, so they reach as far past the lamps' own range as at 1.8; at 1.8 and below they're PC's. What's lit
// further out stays in the fog: a corona this scales dims with it (GetFogVisibility, CCoronas::Render), so it doesn't
// shine through what hides its lamp. The vehicles' lights already had the setting in their ranges on PC (150 m times
// TheCamera.LODDistMultiplier), as did the traffic lights' lit lenses (CBrightLights), so they're as they were
float CRenderer::GetLightRangeScale()
{
#ifdef PLATFORM_3DS
    return 1.0f;
#else
    return CMaths::Max(1.0f, ms_lodDistScale / PC_LOD_DIST_SCALE_MAX);
#endif
}

// New (#5777): how much of a thing at this distance from the camera the time cycle's fog leaves to be seen, from 1
// nearer than its fog start to 0 at the far clip: the fog is linear between them over the camera's depth (RenderScene:
// the camera's fogPlane to farPlane, which the renderers' table fog takes per pixel)
float CRenderer::GetFogVisibility(float dist)
{
    float fogStart = CMaths::Max(0.0f, CTimeCycle::GetFogStart());
    float farClip = CTimeCycle::GetFarClip();
    if (dist <= fogStart || farClip <= fogStart)
        return 1.0f;
    return CMaths::Max(0.0f, (farClip - dist) / (farClip - fogStart));
}

// New (#5729): the distances ConstructRenderList draws to, from the Draw Distance setting and the far clip.
// - ms_fSectorScanDist, how far ScanWorld's near scan reaches (the map's ordinary sectors: everything but the big
//   buildings and LODs, whose own scan reaches the far clip). PC's was always SECTOR_SCAN_DIST, 300 m, so whatever had
//   a longer draw range (a model's own times the setting) faded out at 300 m: at PC's 1.8 that's anything whose own
//   range is over 167 m. Above 1.8 the scan reaches 300 m times the setting / 1.8, so that cut comes at the same
//   models' ranges as at 1.8 (667 m at 4.0), and never past the far clip, beyond which nothing is drawn.
// - ms_fFogDrawDist, with DrawDistanceToFog: the far clip, as far as GetFogDrawDistance draws anything; 0 without.
//   The fog is linear from CTimeCycle's fog start to the far clip (RenderScene: the camera's fogPlane to farPlane), so
//   at the far clip it is whole. The fog and the far clip themselves stay PC's.
// At 1.8 and below and without DrawDistanceToFog, both are PC's: 300 m and nothing.
// New (#5729): how far DrawDistanceToFog draws an entity of the map, at least (0 when it's off). The time cycle's fog is
// linear from its fog start to the far clip (RenderScene: the camera's fogPlane to farPlane), whole at the far clip, so
// an entity that starts to draw there appears hidden. Drawing everything out that far cost a lot over a city (an LS
// flight at 2560x1440 on an RX 5700 XT: 938 entities drawn against PC's 190, 80 fps against 268), mostly small things
// hardly to be seen. So an entity is drawn out to where it's FOG_DRAW_MIN_PIXELS on screen less what the fog takes of
// it (its radius in pixels times the fog's 1 - fraction there), or to the far clip if nearer: past that point it would
// appear as a speck in the haze. A detailed model in place of its LOD (a swap, not an appearance) goes to
// FOG_DRAW_MIN_PIXELS_DETAIL. Over the same flight: 476 entities, 127 fps
// #5782: FOG_DRAW_MIN_PIXELS is sa.ini's [Display] FogDrawPixels (FOG_DRAW_PIXELS_DEFAULT; #5729's was 4): a lower one
// starts to draw things deeper in the fog, where it hides more of them (GetFogDrawPixels has the numbers)
#define FOG_DRAW_MIN_PIXELS_DETAIL 16.0f
float CRenderer::GetFogDrawDistance(CEntity *pEntity, float boundRadius)
{
    if (ms_fFogDrawDist <= 0.0f)
        return 0.0f;
    float pixels = pEntity->GetLod() ? FOG_DRAW_MIN_PIXELS_DETAIL : ms_fFogDrawPixels;
    float farClip = ms_fFogDrawDist;
    if (pixels <= 0.0f)  // #5782: FogDrawPixels 0, everything out to the far clip
        return farClip;
    float rk = boundRadius * ms_fFogPixelScale;
    float fogStart = CMaths::Max(0.0f, CTimeCycle::GetFogStart());
    // rk / d pixels at d; with the fog, rk / d * (farClip - d) / (farClip - fogStart) past the fog's start
    float dist = rk / pixels;
    if (dist > fogStart && farClip > fogStart)
        dist = rk * farClip / (rk + pixels * (farClip - fogStart));
    return CMaths::Min(dist, farClip);
}

// New (#5729): a map entity's draw range with DrawDistanceToFog, from PC's (lodDist: the model's own times the Draw
// Distance setting, as SetupMapEntityVisibility and CVisibilityPlugins::CalculateFadingAtomicAlpha have it). Both use
// it, so an entity fades over the LOD_FADE_LENGTH before the range it's drawn to (#5734: the fade took PC's range, so
// past it the alpha went below 0 and wrapped round in the material's 8 bits; see CalculateFadingAtomicAlpha)
float CRenderer::GetMapEntityDrawDistance(CEntity *pEntity, CBaseModelInfo *pModelInfo, float lodDist)
{
    if (ms_fFogDrawDist <= 0.0f)
        return lodDist;
    // #5729: with sa.ini's DrawDistanceToFog it starts to draw hidden in the fog instead of popping in in plain view
    // (GetFogDrawDistance, 0 when it's off: PC's draw range, the model's own times the Draw Distance setting)
    float fogDist = GetFogDrawDistance(pEntity, pModelInfo->GetColModel().GetBoundRadius());
    if (lodDist < fogDist)
        lodDist = fogDist;
    // #5729: but a procedural object (procobj.dat's bushes, grass, flowers, rubble) only exists within the plant
    // manager's 100 m of the camera (PLANTMGR_LOCTRI_RANGE, where ProcObjectMan_c makes it), so it can't be drawn out in
    // the fog: drawn from the moment it's made, it popped in at about 100 m. With DrawDistanceToFog it fades in instead,
    // over the last LOD_FADE_LENGTH before the edge (PC's range there, 59 m x 1.8, was past the edge too: a pop)
    if (pEntity->m_nFlags.bIsProcObject && ms_fFogDrawDist > 0.0f)
        lodDist = CMaths::Min(lodDist, PROC_OBJECT_FADE_DIST);
    return lodDist;
}

// New (#5782): what's drawn at the fog's edge with DrawDistanceToFog (#5729) looked like it popped in: each thing faded
// over PC's fixed LOD_FADE_LENGTH (20 m) before the range it's drawn to, crossed in a split second at speed or far
// out, so it appeared as a faint speck or silhouette. Three sa.ini settings ([Display], on by default) soften it:
// - FogFadeInMs: an entity of the map fades in over this many milliseconds of the game clock the first time it's
//   drawn after being out of its range or with its model not loaded (UpdateEntityFadeIn), whatever DrawDistanceToFog
//   is; 0 is PC's: no fade in time but the model's own (IncreaseAlpha's, a newly loaded model's, 0.64 s)
// - FogFadePercent: with DrawDistanceToFog, an entity fades out over this percentage of its draw range instead of
//   LOD_FADE_LENGTH, ending where it ends (GetMapEntityFadeLength); 0 is PC's 20 m
// - FogDrawPixels: with DrawDistanceToFog, how many pixels a thing is on screen less what the fog takes of it at the
//   point it starts to be drawn (GetFogDrawDistance)
#define FOG_FADE_IN_MS_DEFAULT 500
#define FOG_FADE_IN_MS_MAX 5000
#define FOG_FADE_PERCENT_DEFAULT 10
#define FOG_FADE_PERCENT_MAX 50
// #5729's 4 pixels drew 476 entities over the LS flight. The LS flight at 2560x1440 on an RX 5700 XT (vkft1's route,
// the user's settings), its first 4 minutes, fps by FogDrawPixels (journal 2026-12-22-fog1):
// FOG_DRAW_PIXELS_MEASURED
#define FOG_DRAW_PIXELS_DEFAULT 3
#define FOG_DRAW_PIXELS_MAX 16
#ifndef PLATFORM_3DS
static int32 ChosenFogFadeInMs = -1;
static int32 ChosenFogFadePercent = -1;
#endif
static int32 ChosenFogDrawPixels = -1;

// a NUMBER setting of UserSettings.cpp's NamedKeys, read once (it checks the range and says on stderr when it can't
// take one)
static int32 GetFogSetting(int32 &chosen, const char *name, int32 byDefault, int32 highest)
{
    if (chosen < 0)
    {
        char value[16];
        chosen = UserSettingsGetNamed(name, value, sizeof(value)) ? atoi(value) : byDefault;
        chosen = CMaths::Min(CMaths::Max(chosen, (int32)0), highest);
    }
    return chosen;
}

float CRenderer::ms_fFogDrawPixels = FOG_DRAW_PIXELS_DEFAULT;
float CRenderer::ms_fFarthestDrawn;

// New (#5781): how far from the camera the farthest map entity drawn this frame reaches: its distance plus its bound
// radius, the furthest any of it can be. Main.cpp's BeginFarClipBeyondFog takes the camera's far plane just past it,
// so what crosses the far clip is drawn whole, and no further
void CRenderer::NoteFarthestDrawn(CEntity *pEntity, CBaseModelInfo *pModelInfo)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
    (void)pModelInfo;
    return;
#else
    // not what's under the water (the seabed's tiles, the largest models there are, 331 m across): the water hides
    // where the far clip cuts it
    if (pEntity->m_nFlags.bUnderwater)
        return;
    float reach = (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude() +
                  pModelInfo->GetColModel().GetBoundRadius();
    if (reach <= ms_fFarthestDrawn || reach <= ms_fFarClipPlane)
        return;
    // #5814: nor what stays below the camera's eye level. The cut #5781 mends is a gap in something seen against the
    // sky, a tower's far part sliced off, which only what rises above the horizon can show. Seen from above, the far
    // clip cuts the ground in one line, as on PC; drawn whole, the bay's and the far shore's LOD tiles came out as flat
    // fog-coloured shapes with the map's straight block edges, over the water and the sky's bottom (another colour),
    // out to some 1300 m from a San Francisco roof at 235 m at dawn: PC's height LOD scale (ms_lowLodDistScale) draws
    // big LODs well past the far clip plus their radius, and its far plane hid them
    const CBox &box = pModelInfo->GetColModel().GetBoundBox();
    float top = 0.0f;
    for (int32 i = 0; i < 8; i++)
    {
        CVector corner((i & 1) ? box.m_vecMax.x : box.m_vecMin.x, (i & 2) ? box.m_vecMax.y : box.m_vecMin.y,
                       (i & 4) ? box.m_vecMax.z : box.m_vecMin.z);
        CVector world;
        pEntity->TransformIntoWorldSpace(world, corner);
        if (i == 0 || world.z > top)
            top = world.z;
    }
    if (top > ms_vecCameraPosition.z)
        ms_fFarthestDrawn = reach;
#endif
}

// New (#5782): the fade length an entity of the map fades out over before its draw range ends (lodDist, as
// GetMapEntityDrawDistance gives it; fadeDist, PC's: LOD_FADE_LENGTH, or longer for a model with a long range of its
// own). SetupMapEntityVisibility and CVisibilityPlugins::CalculateFadingAtomicAlpha both take it, so the alpha never
// goes below 0 (#5734). With DrawDistanceToFog, FogFadePercent of the range, if longer: the fade still ends where the
// entity stops being drawn, LOD_FADE_LENGTH past lodDist, so nothing is drawn further out, and it starts further in
float CRenderer::GetMapEntityFadeLength(float lodDist, float fadeDist)
{
#ifdef PLATFORM_3DS
    (void)lodDist;
    return fadeDist;
#else
    if (ms_fFogDrawDist <= 0.0f)
        return fadeDist;
    float percent = (float)GetFogSetting(ChosenFogFadePercent, "FogFadePercent", FOG_FADE_PERCENT_DEFAULT,
                                         FOG_FADE_PERCENT_MAX);
    return CMaths::Max(fadeDist, lodDist * percent / 100.0f);
#endif
}

// New (#5782): FogFadeInMs's state, one for each slot of the building and object pools (the map's entities: what
// SetupMapEntityVisibility draws). Peds and vehicles have none. An entity fades in when it's drawn after it was last
// seen out of its range, or with its model not loaded, within FOG_FADE_IN_RECENT_MS: so whatever comes into range or
// streams in late fades in, and what was in range all along doesn't, when the camera turns to it, when it comes out
// from behind something that hid it, or after a cut or a teleport, where everything is new and nothing was seen out of
// range just before (fading the whole view in there looked like the game catching up; a cut shows the new view at
// once, and only what streams in after it fades in). A cut is the camera moving more than FOG_FADE_IN_CUT_DIST in a
// frame: what was seen out of range before it doesn't count, as from the new place it's somewhere else in its range
// (a cutscene's cut 200 m on would fade in everything the last view had out of range). A slot taken by a new entity
// (the pool's reference count changed) starts over, and a new entity fades in as one not loaded did: what a map
// section (IPL) brings in when it loads late, already in range, and what a script makes in view; not for
// FOG_FADE_IN_RECENT_MS after a cut, where they're all new. An object made from a map dummy isn't new: it takes the
// dummy's state (TakeEntityFadeIn, #5794), as the dummy was drawn in its place. The map's dummies have state too
#ifndef PLATFORM_3DS
#define FOG_FADE_IN_RECENT_MS 1000
#define FOG_FADE_IN_CUT_DIST 25.0f
// not drawn for at most this long, a fade goes on where it was (an entity right at its range's edge, drawn one frame
// and not the next, doesn't start again)
#define FOG_FADE_IN_GAP_MS 100
struct EntityFadeIn
{
    uint32 drawnFrame;  // CTimer::m_FrameCounter when last drawn: alpha is that frame's
    uint32 drawnTime;  // the game clock then
    uint32 outTime;  // the game clock when last seen out of range or not loaded
    uint32 outFrame;  // CTimer::m_FrameCounter then
    uint32 startTime;  // the game clock when the fade began
    uint8 reference;  // the pool slot's reference count when this was set
    uint8 alpha;
    bool8 bDrawn, bOut, bFading;
};
static EntityFadeIn *gaBuildingFadeIns;
static EntityFadeIn *gaObjectFadeIns;
static EntityFadeIn *gaDummyFadeIns;  // #5794: the map's dummies are drawn too, and swap with objects
static uint32 gnFadeInCutFrame;  // the last cut's frame (CTimer::m_FrameCounter)
static uint32 gnFadeInCutTime;  // and the game clock then

// a cut this frame (SetupDrawDistances, before the scans)?
static void CheckFadeInCut()
{
    static CVector lastPosition;
    static bool bHasLast;
    if (!bHasLast ||
        (TheCamera.GetPosition() - lastPosition).MagnitudeSqr() > FOG_FADE_IN_CUT_DIST * FOG_FADE_IN_CUT_DIST)
    {
        gnFadeInCutFrame = CTimer::m_FrameCounter;
        gnFadeInCutTime = CTimer::GetTimeInMilliseconds();
    }
    lastPosition = TheCamera.GetPosition();
    bHasLast = true;
}

static EntityFadeIn *FindEntityFadeIn(CEntity *pEntity)
{
    if (GetFogSetting(ChosenFogFadeInMs, "FogFadeInMs", FOG_FADE_IN_MS_DEFAULT, FOG_FADE_IN_MS_MAX) == 0)
        return NULL;
    EntityFadeIn *pFadeIn;
    int32 index, reference;
    if (pEntity->GetIsTypeBuilding())
    {
        CBuildingPool &pool = CPools::GetBuildingPool();
        if (!pool.IsValidPtr((CBuilding *)pEntity))
            return NULL;
        if (gaBuildingFadeIns == NULL)
            gaBuildingFadeIns = new EntityFadeIn[pool.GetSize()]();
        index = pool.GetJustIndex((CBuilding *)pEntity);
        reference = pool.GetReference(index);
        pFadeIn = &gaBuildingFadeIns[index];
    }
    else if (pEntity->GetIsTypeObject())
    {
        CObjectPool &pool = CPools::GetObjectPool();
        if (!pool.IsValidPtr((CObject *)pEntity))
            return NULL;
        if (gaObjectFadeIns == NULL)
            gaObjectFadeIns = new EntityFadeIn[pool.GetSize()]();
        index = pool.GetJustIndex((CObject *)pEntity);
        reference = pool.GetReference(index);
        pFadeIn = &gaObjectFadeIns[index];
    }
    else if (pEntity->GetIsTypeDummy())
    {
        CDummyPool &pool = CPools::GetDummyPool();
        if (!pool.IsValidPtr((CDummy *)pEntity))
            return NULL;
        if (gaDummyFadeIns == NULL)
            gaDummyFadeIns = new EntityFadeIn[pool.GetSize()]();
        index = pool.GetJustIndex((CDummy *)pEntity);
        reference = pool.GetReference(index);
        pFadeIn = &gaDummyFadeIns[index];
    }
    else
        return NULL;
    if (pFadeIn->reference != reference)
    {
        memset(pFadeIn, 0, sizeof(*pFadeIn));
        pFadeIn->reference = (uint8)reference;
        // a new entity, not just after a cut: as one not loaded
        int32 sinceCut = CTimer::GetTimeSince(gnFadeInCutTime);
        if (sinceCut < 0 || sinceCut > FOG_FADE_IN_RECENT_MS)
        {
            pFadeIn->outTime = CTimer::GetTimeInMilliseconds();
            pFadeIn->outFrame = CTimer::m_FrameCounter;
            pFadeIn->bOut = true;
        }
    }
    return pFadeIn;
}
#endif

// New (#5794): one entity takes another's place, the same thing at the same spot: CPopulation's swaps of a map dummy
// for the object made from it as the player comes within reach (street lamps, traffic lights, bins, benches) and back
// again as they leave. The new one takes the old one's fade in: drawn just now, it goes on being drawn as it was (no
// fade in if the old one was whole, the rest of its fade if it was fading in), and not drawn, it has the old one's
// last sightings, so it fades in if that came into range. #5782 had the new object fade in from nothing as a new
// entity, while the dummy that was drawn there went away: a traffic light vanished, then faded back in
void CRenderer::TakeEntityFadeIn(CEntity *pFrom, CEntity *pTo)
{
#ifdef PLATFORM_3DS
    (void)pFrom;
    (void)pTo;
#else
    EntityFadeIn *pFrom_ = FindEntityFadeIn(pFrom);
    EntityFadeIn *pTo_ = FindEntityFadeIn(pTo);
    if (pFrom_ == NULL || pTo_ == NULL)
        return;
    uint8 reference = pTo_->reference;
    *pTo_ = *pFrom_;
    pTo_->reference = reference;
#endif
}

// New (#5782): SetupMapEntityVisibility found the entity out of its range, or its model not loaded
void CRenderer::MarkEntityOutOfRange(CEntity *pEntity)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
#else
    EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
    if (pFadeIn == NULL)
        return;
    pFadeIn->outTime = CTimer::GetTimeInMilliseconds();
    pFadeIn->outFrame = CTimer::m_FrameCounter;
    pFadeIn->bOut = true;
#endif
}

// New (#5782): SetupMapEntityVisibility draws the entity this frame: its fade in's alpha, MI_ALPHA_OPAQUE once done.
// It goes through PC's own fade, the one a newly loaded model has (the model's alpha, CBaseModelInfo::IncreaseAlpha):
// an entity less than opaque is drawn in the sorted list (bDistanceFade) at CalculateFadingAtomicAlpha's alpha times
// this, and isn't counted as drawn in its LOD's place, so the LOD stays drawn, opaque, behind it until it's whole
int32 CRenderer::UpdateEntityFadeIn(CEntity *pEntity)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
    return MI_ALPHA_OPAQUE;
#else
    EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
    if (pFadeIn == NULL)
        return MI_ALPHA_OPAQUE;
    if (pFadeIn->bDrawn && pFadeIn->drawnFrame == CTimer::m_FrameCounter)
        return pFadeIn->alpha;
    uint32 now = CTimer::GetTimeInMilliseconds();
    // the times are the game clock's, which a replay's start takes back: a time ahead of it is none
    int32 sinceDrawn = pFadeIn->bDrawn ? CTimer::GetTimeSince(pFadeIn->drawnTime) : -1;
    int32 sinceOut = pFadeIn->bOut ? CTimer::GetTimeSince(pFadeIn->outTime) : -1;
    bool bDrawnJustNow = sinceDrawn >= 0 && sinceDrawn <= FOG_FADE_IN_GAP_MS;
    // seen out of range since it was last drawn, in the last FOG_FADE_IN_RECENT_MS, and not before a cut
    bool bOutJustNow = sinceOut >= 0 && sinceOut <= FOG_FADE_IN_RECENT_MS &&
                       (!pFadeIn->bDrawn || CTimer::GetTimeDifference(pFadeIn->outTime, pFadeIn->drawnTime) >= 0) &&
                       (int32)(pFadeIn->outFrame - gnFadeInCutFrame) >= 0;
    if (!bDrawnJustNow)
    {
        pFadeIn->bFading = bOutJustNow;
        pFadeIn->startTime = now;
    }
    int32 alpha = MI_ALPHA_OPAQUE;
    if (pFadeIn->bFading)
    {
        int32 length = GetFogSetting(ChosenFogFadeInMs, "FogFadeInMs", FOG_FADE_IN_MS_DEFAULT, FOG_FADE_IN_MS_MAX);
        int32 since = CTimer::GetTimeSince(pFadeIn->startTime);
        if (since < 0 || since >= length)
            pFadeIn->bFading = false;
        else
            alpha = since * MI_ALPHA_OPAQUE / length;
    }
    pFadeIn->drawnFrame = CTimer::m_FrameCounter;
    pFadeIn->drawnTime = now;
    pFadeIn->bDrawn = true;
    pFadeIn->alpha = (uint8)alpha;
    return alpha;
#endif
}

// New (#5782): the fade in's alpha UpdateEntityFadeIn gave the entity this frame; MI_ALPHA_OPAQUE when it has none
int32 CRenderer::GetEntityFadeInAlpha(CEntity *pEntity)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
    return MI_ALPHA_OPAQUE;
#else
    EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
    if (pFadeIn == NULL || !pFadeIn->bDrawn || pFadeIn->drawnFrame != CTimer::m_FrameCounter)
        return MI_ALPHA_OPAQUE;
    return pFadeIn->alpha;
#endif
}

// New (#5782): where PC tests a model's alpha to see whether the entity is drawn whole (its LOD then isn't), the fade
// in's alpha too
bool CRenderer::IsMapEntityOpaque(CEntity *pEntity, CBaseModelInfo *pModelInfo)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
    return pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE;
#else
    return pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE && GetEntityFadeInAlpha(pEntity) == MI_ALPHA_OPAQUE;
#endif
}

void CRenderer::SetupDrawDistances()
{
    ms_fFogDrawDist = GetDrawToFog() ? ms_fFarClipPlane : 0.0f;
#ifndef PLATFORM_3DS
    CheckFadeInCut();
#endif
    ms_fFogDrawPixels =
        (float)GetFogSetting(ChosenFogDrawPixels, "FogDrawPixels", FOG_DRAW_PIXELS_DEFAULT, FOG_DRAW_PIXELS_MAX);
    // pixels on screen per metre of radius at a metre away: half the screen's height over tan(half the vertical FOV;
    // CDraw's is the horizontal one at 4:3)
    ms_fFogPixelScale = RsGlobal.screenHeight * 0.5f / CMaths::Tan(DEGTORAD(CDraw::GetFOV() * 0.5f) * 0.75f);

    float scan = SECTOR_SCAN_DIST;
    if (ms_lodDistScale > PC_LOD_DIST_SCALE_MAX)
        scan *= ms_lodDistScale / PC_LOD_DIST_SCALE_MAX;
    scan = CMaths::Max(scan, ms_fFogDrawDist);
    ms_fSectorScanDist = CMaths::Min(scan, CMaths::Max(SECTOR_SCAN_DIST, ms_fFarClipPlane));
#ifdef PLATFORM_3DS
    if (PortPs2SectorScanClampActive())
    {
        ms_fSectorScanDist = PortPs2ClampSectorScanDist(
            ms_fSectorScanDist, ms_fFarClipPlane,
            PortDrawDistanceScale() * PortSettingsGetLiveDrawDistanceWorldScale());
    }
#endif

    // - ms_fIplLoadMargin: how much further out than PC the map's streamed IPLs load (CIplStore::SetIplsRequired), as
    //   far as the scans now reach past PC's 300 m, at most IPL_LOAD_MARGIN_MAX; on the main map only (an interior's
    //   own IPLs load as on PC)
    float reach = CMaths::Max(ms_fSectorScanDist, ms_fFogDrawDist) - SECTOR_SCAN_DIST;
    ms_fIplLoadMargin = CGame::currArea == AREA_MAIN_MAP ? CMaths::Min(CMaths::Max(reach, 0.0f), IPL_LOAD_MARGIN_MAX)
                                                         : 0.0f;
}

void CRenderer::ConstructRenderList()
{
    PORT_UPDATE_BEGIN(prep, PORT_UPDATE_VIS_PREP);
    Int32 TunnelAttrFlags = CCullZones::FindTunnelAttributesForCoors(TheCamera.GetPosition());

    ms_bRenderTunnels = (TunnelAttrFlags & (ATTRZONE_TUNNEL | ATTRZONE_TUNNELTRANSITION)) != 0;
    ms_bRenderOutsideTunnels = (TunnelAttrFlags & ATTRZONE_TUNNELTRANSITION) || !(TunnelAttrFlags & ATTRZONE_TUNNEL);

    ms_lowLodDistScale = 1.0f;
#ifndef PLATFORM_3DS
    ms_bInTheSky = false;
#else
    // Convert 50 Hz travel velocity to metres per second and apply speed-scaled cap.
    if (PortStreamLegacy())
        gStreamLead = 0.0f;
    else
    {
        CVector vel(0.0f, 0.0f, 0.0f);
        if (CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle)
            vel = CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle->GetMoveSpeed();
        else if (FindPlayerPed())
            vel = FindPlayerSpeed();
        float speedMps = vel.Magnitude() * 50.0f;
        float horizSpeedMps = vel.Magnitude2D() * 50.0f;
        gStreamLead = CMaths::Min(speedMps * STREAM_LEAD_SECONDS, PortStreamLeadMax(horizSpeedMps));
    }
#endif

    // Fix from SilentPatch (MIT, by Silent): with a remote-controlled vehicle (Supply Lines' plane, the RC cars) the
    // camera follows it, not CJ, but the main map test for the camera height's LOD distance scale and the in-the-sky
    // test were CJ's: CJ's area and height, and FindPlayerVehicle without the remote vehicle. With CJ outside the main
    // map the scale stayed 1, so LODs were drawn from too near; the remote vehicle is taken in his place
    CEntity *pPlayer = FindPlayerPed();
    if (CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle)
        pPlayer = CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle;
    if (pPlayer && pPlayer->GetAreaCode() == AREA_MAIN_MAP)
    {
        float groundHeight = TheCamera.CalculateGroundHeight(0);
        float buildingHeight = TheCamera.CalculateGroundHeight(2);
#ifdef PLATFORM_3DS
        const CVector playerPos = pPlayer->GetPosition();
        const float groundAgl = playerPos.z - groundHeight;
        const float buildingAgl = playerPos.z - buildingHeight;
        CVehicle *pPlayerVeh = FindPlayerVehicle(-1, true);
        ms_bInTheSky = PortUpdateInTheSky(ms_bInTheSky, pPlayerVeh != NULL, groundAgl, buildingAgl);

        CVehicle *pAircraft = CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle;
        if (!pAircraft)
            pAircraft = pPlayerVeh;
        const bool bInAircraft =
            pAircraft != NULL &&
            (pAircraft->GetVehicleType() == VEHICLE_TYPE_PLANE || pAircraft->GetVehicleType() == VEHICLE_TYPE_HELI);
        if (bInAircraft)
        {
            const bool snapAgl =
                !gPortFlightFoliageActive ||
                (playerPos - gPortFlightLastPos).MagnitudeSqr() > (PORT_FLIGHT_WARP_DIST * PORT_FLIGHT_WARP_DIST);
            gPortFlightSmoothedAgl = PortSmoothFlightAgl(gPortFlightFoliageActive, gPortFlightSmoothedAgl, groundAgl,
                                                         CTimer::GetTimeStepInSeconds(), snapAgl);
            gPortFlightLastPos = playerPos;
            gPortFlightFoliageActive = true;
            const float aircraftSpeedMps = pAircraft->GetMoveSpeed().Magnitude() * 50.0f;
            gPortFlightFoliageAltScale = PortFlightFoliageAltitudeScale(true, gPortFlightSmoothedAgl);
            gPortFlightFoliageFadeBlend = PortFlightFoliageFadeBlend(true, aircraftSpeedMps, gPortFlightSmoothedAgl);
        }
        else
        {
            gPortFlightFoliageActive = false;
            gPortFlightSmoothedAgl = 0.0f;
            gPortFlightFoliageAltScale = 1.0f;
            gPortFlightFoliageFadeBlend = 0.0f;
        }
#else
        if (pPlayer->GetPosition().z - groundHeight > 50.0f && pPlayer->GetPosition().z - buildingHeight > 10.0f &&
            FindPlayerVehicle(-1, true))
            ms_bInTheSky = true;
#endif

        float height = TheCamera.GetPosition().z;

        if (height > gfLowLodScaleMinHeight)
        {
            float ratio = (height - gfLowLodScaleMinHeight) / (gfLowLodScaleMaxHeight - gfLowLodScaleMinHeight);
            if (ratio > 1.0f)
                ratio = 1.0f;

            ms_lowLodDistScale = ratio * (gfLowLodScaleMax - 1.0f) + 1.0f;
        }
    }
#ifdef PLATFORM_3DS
    else
    {
        ms_bInTheSky = false;
        gPortFlightFoliageActive = false;
        gPortFlightSmoothedAgl = 0.0f;
        gPortFlightFoliageAltScale = 1.0f;
        gPortFlightFoliageFadeBlend = 0.0f;
    }
#endif

    ms_lowLodDistScale = CTimeCycle::GetLODMultiplier() * ms_lowLodDistScale;

    CMirrors::BeforeConstructRenderList();
    PORT_UPDATE_END(prep);

    PORT_UPDATE(PORT_UPDATE_VIS_OCCLUDERS, COcclusion::ProcessBeforeRendering());
#ifdef PLATFORM_3DS
    PortVisibilityOccluders(COcclusion::NumActiveOccluders);
#endif

    ms_nNoOfVisibleEntities = 0;
    ms_nNoOfVisibleLods = 0;
    ms_nNoOfInVisibleEntities = 0;
    gVisibleIsRoadCount = -1;
#ifndef PLATFORM_3DS
    ms_nNoOfLightOnlyEntities = 0;  // #5777
#endif

    ms_vecCameraPosition = TheCamera.GetPosition();
    ms_fCameraHeading = TheCamera.GetHeading();
    ms_fFarClipPlane = RwCameraGetFarClipPlane((RwCamera *)TheCamera);

    SetupDrawDistances();
    ms_fFarthestDrawn = 0.0f;  // #5781

    ResetLodRenderLists();

#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
    gPortVisAdded = 0;
#endif
    RequestModelsAhead();

    ScanWorld();

#ifdef PLATFORM_3DS
    if (ms_pLodRenderList != GetLodRenderListBase())
        PORT_UPDATE(PORT_UPDATE_VIS_LOD, ProcessLodRenderLists());

    gPortLodRenderedBloom.EndFrame();

    if (gPortStaticCapturing)
    {
        gPortStaticCapturing = false;
        if (!gPortStaticCaptureDirty && !m_loadingPriority && gPortLodRenderedBloom.activeCount == 0 &&
            gPortVisWorldGen == gPortStaticView.key.worldGen &&
            COcclusion::PortOcclusionGeneration() == gPortStaticView.key.occGen)
        {
            gPortStaticView.valid = true;
        }
    }
#else
    PORT_UPDATE(PORT_UPDATE_VIS_LOD, ProcessLodRenderLists());
#endif

#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
    if (gPortVisAdded)
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_ADDED, gPortVisAdded);
#endif

    CStreaming::StartRenderEntities();
}

void CRenderer::PreRender()
{
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
    unsigned peds = 0;
    unsigned vehicles = 0;
    unsigned other = 0;
#endif
#ifdef PLATFORM_3DS
    const float dayNightFade = PortGetDayNightBalance();
    const bool wetOverride = (CWeather::WetRoads > 0.5f);
    const bool sunGlareActive = (CWeather::SunGlare >= 0.0f);
#endif

    for (int32 i = 0; i < ms_nNoOfVisibleLods; i++)
    {
        CEntity *pEntity = ms_aVisibleLodPtrs[i];
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
        PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
        if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
            pEntity->PreRender();
#else
        pEntity->PreRender();
#endif
    }

    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    {
        CEntity *pEntity = ms_aVisibleEntityPtrs[i];
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
        PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
        if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
            pEntity->PreRender();
#else
        pEntity->PreRender();
#endif
    }

    for (int32 i = 0; i < ms_nNoOfVisibleSuperLods; i++)
    {
        CEntity *pEntity = ms_aVisibleSuperLodPtrs[i];
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
        PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
        if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
            pEntity->PreRender();
#else
        pEntity->PreRender();
#endif
    }

    for (int32 i = 0; i < ms_nNoOfInVisibleEntities; i++)
    {
        CEntity *pEntity = ms_aInVisibleEntityPtrs[i];
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
        PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
        if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
            pEntity->PreRender();
#else
        pEntity->PreRender();
#endif
    }

#ifndef PLATFORM_3DS
    // #5777: the traffic lights past their poles' draw range show only their lights (AddLightOnlyEntity)
    for (int32 i = 0; i < ms_nNoOfLightOnlyEntities; i++)
        CTrafficLights::DisplayActualLight(ms_aLightOnlyEntityPtrs[i]);
#endif

    CLink<CVisibilityPlugins::AlphaObjectInfo> *pLink;

    for (pLink = CVisibilityPlugins::GetAlphaList().GetFirst()->GetNext();
         pLink != CVisibilityPlugins::GetAlphaList().GetLast(); pLink = pLink->GetNext())
    {
        if (pLink->item.RenderFn == CVisibilityPlugins::RenderEntity)
        {
            CEntity *pEntity = (CEntity *)pLink->item.pObj;
#ifdef PLATFORM_3DS
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;
#else
            pEntity->m_nFlags.bOffscreen = false;
#endif
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
            PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
            if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
                pEntity->PreRender();
#else
            pEntity->PreRender();
#endif
        }
    }

    for (pLink = CVisibilityPlugins::GetAlphaUnderwaterList().GetFirst()->GetNext();
         pLink != CVisibilityPlugins::GetAlphaUnderwaterList().GetLast(); pLink = pLink->GetNext())
    {
        if (pLink->item.RenderFn == CVisibilityPlugins::RenderEntity)
        {
            CEntity *pEntity = (CEntity *)pLink->item.pObj;
#ifdef PLATFORM_3DS
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;
#else
            pEntity->m_nFlags.bOffscreen = false;
#endif
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
            PortTallyPreEntity(pEntity, peds, vehicles, other);
#endif
#ifdef PLATFORM_3DS
            if (!PortTryFastSkipBuildingPreRender(pEntity, dayNightFade, wetOverride, sunGlareActive))
                pEntity->PreRender();
#else
            pEntity->PreRender();
#endif
        }
    }

    CHeli::SpecialHeliPreRender();
    CShadows::RenderExtraPlayerShadows();
#if defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)
    if (peds)
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_PRE_PEDS, peds);
    if (vehicles)
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_PRE_VEHICLES, vehicles);
    if (other)
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_PRE_OTHER, other);
#endif
}

#ifdef PLATFORM_3DS
static void PortQueueSkinnedEntity(CEntity *pEntity)
{
    RwObject *pObject = pEntity->GetRwObject();
    if (!pObject || RwObjectGetType(pObject) != rpCLUMP)
        return;
    // CPed::Render's and RenderPedCB's early exits
    if (pEntity->GetIsTypePed() && (((CPed *)pEntity)->m_nPedFlags.bDontRender || !pEntity->m_nFlags.bIsVisible ||
                                    !CVisibilityPlugins::PortPedInDrawRange((RpClump *)pObject)))
        return;
    PortSkinJobsAddClump((RpClump *)pObject);
}

static void PortQueueSkinnedOccupants(CVehicle *pVehicle)
{
    if (pVehicle->pDriver && pVehicle->pDriver->DoesRenderAndPreRenderThroughVehicle())
        PortQueueSkinnedEntity(pVehicle->pDriver);
    for (int32 i = 0; i < MAX_PASSENGERS; i++)
    {
        if (pVehicle->pPassengers[i] && pVehicle->pPassengers[i]->DoesRenderAndPreRenderThroughVehicle())
            PortQueueSkinnedEntity(pVehicle->pPassengers[i]);
    }
}

// Queue Core 2 skinning jobs after PreRender finalizes bones before RenderScene reads them:
// - Traverse visible entities, vehicle occupants, and alpha lists in render order.
void CRenderer::PortQueueSkinJobs()
{
    if (!PortSkinJobsBegin())
        return;
    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    {
        CEntity *pEntity = ms_aVisibleEntityPtrs[i];
        if (pEntity->GetIsTypeVehicle() ||
            (pEntity->GetIsTypePed() && ((CPed *)pEntity)->GetPedState() == PED_DRIVING))
            continue;
        PortQueueSkinnedEntity(pEntity);
    }
    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    {
        if (ms_aVisibleEntityPtrs[i]->GetIsTypeVehicle())
            PortQueueSkinnedOccupants((CVehicle *)ms_aVisibleEntityPtrs[i]);
    }
    CLinkList<CVisibilityPlugins::AlphaObjectInfo> *lists[2] = {&CVisibilityPlugins::GetAlphaList(),
                                                                &CVisibilityPlugins::GetAlphaUnderwaterList()};
    for (int32 k = 0; k < 2; k++)
    {
        for (CLink<CVisibilityPlugins::AlphaObjectInfo> *pLink = lists[k]->GetFirst()->GetNext();
             pLink != lists[k]->GetLast(); pLink = pLink->GetNext())
        {
            if (pLink->item.RenderFn != CVisibilityPlugins::RenderEntity)
                continue;
            CEntity *pEntity = (CEntity *)pLink->item.pObj;
            if (pEntity->GetIsTypeVehicle())
                PortQueueSkinnedOccupants((CVehicle *)pEntity);
            else
                PortQueueSkinnedEntity(pEntity);
        }
    }
    PortSkinJobsQueued();
}

static uint32 PortListMix(uint32 sum, uint32 word)
{
    sum = (sum ^ word) * 0x9E3779B1u;
    return sum ^ (sum >> 15);
}

// Checksum model index and position without pointer addresses; split static vs dynamic sums.
static void PortListEntity(uint32 *sums, uint32 *counts, CEntity *pEntity)
{
    int32 k = pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() ? 0 : 1;
    const CVector &pos = pEntity->GetPosition();
    uint32 words[4];
    words[0] = (uint32)pEntity->GetModelIndex();
    memcpy(&words[1], &pos.x, sizeof(uint32));
    memcpy(&words[2], &pos.y, sizeof(uint32));
    memcpy(&words[3], &pos.z, sizeof(uint32));
    for (int32 i = 0; i < 4; i++)
        sums[k] = PortListMix(sums[k], words[i]);
    counts[k]++;
}

static void PortListEnd(uint32 *sums, uint32 *counts, uint32 list)
{
    for (int32 k = 0; k < 2; k++)
    {
        sums[k] = PortListMix(PortListMix(sums[k], list), counts[k]);
        counts[k] = 0;
    }
}

// Checksum visible, LOD, invisible, and alpha entity lists in deterministic order.
void CRenderer::PortSumRenderList()
{
    if (!PortVisibilityCounting())
        return;
    uint32 sums[2] = {0, 0};
    uint32 counts[2] = {0, 0};
    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
        PortListEntity(sums, counts, ms_aVisibleEntityPtrs[i]);
    PortListEnd(sums, counts, 1);
    for (int32 i = 0; i < ms_nNoOfVisibleLods; i++)
        PortListEntity(sums, counts, ms_aVisibleLodPtrs[i]);
    PortListEnd(sums, counts, 2);
    for (int32 i = 0; i < ms_nNoOfInVisibleEntities; i++)
        PortListEntity(sums, counts, ms_aInVisibleEntityPtrs[i]);
    PortListEnd(sums, counts, 3);
    CLinkList<CVisibilityPlugins::AlphaObjectInfo> *lists[2] = {&CVisibilityPlugins::GetAlphaList(),
                                                                &CVisibilityPlugins::GetAlphaUnderwaterList()};
    for (int32 k = 0; k < 2; k++)
    {
        for (CLink<CVisibilityPlugins::AlphaObjectInfo> *pLink = lists[k]->GetFirst()->GetNext();
             pLink != lists[k]->GetLast(); pLink = pLink->GetNext())
        {
            if (pLink->item.RenderFn == CVisibilityPlugins::RenderEntity)
                PortListEntity(sums, counts, (CEntity *)pLink->item.pObj);
        }
        PortListEnd(sums, counts, 4 + k);
    }
    PortVisibilityRenderList(sums[0], sums[1]);
}

// Read protected CEntity::m_pLastRenderedLink via standard pointer-to-member conversion.
struct PortEntityLinkAccessor : public CEntity
{
    static CLink<CEntity *> *GetLastRenderedLink(const CEntity *pEntity)
    {
        CLink<CEntity *> *CEntity::*member = &PortEntityLinkAccessor::m_pLastRenderedLink;
        return pEntity->*member;
    }
};

// Mark models with distance-fading alpha twins so Core 2 never races RenderAtomicWithAlpha.
static void PortBuildFadingModelFilter(uint32 fadingBits[8],
                                       CLinkList<CVisibilityPlugins::AlphaObjectInfo> *pReallyDrawLastList)
{
    for (int32 i = 0; i < 8; i++)
        fadingBits[i] = 0u;
    CLinkList<CVisibilityPlugins::AlphaObjectInfo> *lists[3] = {
        &CVisibilityPlugins::GetAlphaList(),
        &CVisibilityPlugins::GetAlphaUnderwaterList(),
        pReallyDrawLastList,
    };
    for (int32 k = 0; k < 3; k++)
    {
        if (!lists[k])
            continue;
        for (CLink<CVisibilityPlugins::AlphaObjectInfo> *pLink = lists[k]->GetFirst()->GetNext();
             pLink != lists[k]->GetLast(); pLink = pLink->GetNext())
        {
            if (pLink->item.RenderFn != CVisibilityPlugins::RenderEntity)
                continue;
            CEntity *pAlphaEntity = (CEntity *)pLink->item.pObj;
            if (pAlphaEntity && pAlphaEntity->m_nFlags.bDistanceFade)
            {
                uint32 idx = pAlphaEntity->GetModelIndex() & 255u;
                fadingBits[idx >> 5] |= 1u << (idx & 31u);
            }
        }
    }
}

// Return the default atomic if a static building is safe for compact submission.
static RpAtomic *PortGetEligibleStaticBuildingAtomic(CEntity *pEntity)
{
    if (!pEntity->GetIsTypeBuilding())
        return NULL;
    if (pEntity->m_nFlags.bLightObject || pEntity->m_nFlags.bHasRoadsignText || pEntity->m_nFlags.bDrawLast ||
        pEntity->m_nFlags.bUnderwater || pEntity->m_nFlags.bRenderDamaged || pEntity->m_nFlags.bDistanceFade ||
        pEntity->m_nFlags.bIsTempBuilding || pEntity->m_nFlags.bIsProcObject)
        return NULL;
    RwObject *pRwObject = pEntity->GetRwObject();
    if (!pRwObject || RwObjectGetType(pRwObject) != rpATOMIC)
        return NULL;
    const uint32 modelIndex = pEntity->GetModelIndex();
    if (modelIndex == MI_JELLYFISH || modelIndex == MI_JELLYFISH01 || modelIndex == MI_GRASSHOUSE)
        return NULL;
    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(modelIndex);
    if (!pModelInfo || pModelInfo->GetRwModelType() != rpATOMIC)
        return NULL;
    if (pModelInfo->IsDynamic() || pModelInfo->GetDrawLast() || pModelInfo->GetDrawAdditive() ||
        pModelInfo->GetDontWriteZBuffer() || pModelInfo->AsDamageAtomicModelInfoPtr() != NULL)
        return NULL;
    CAtomicModelInfo *pAtomicModel = pModelInfo->AsAtomicModelInfoPtr();
    if (pAtomicModel && pAtomicModel->GetIsTag() && !pAtomicModel->GetIsUpgrade())
        return NULL;
    RpAtomic *pAtomic = (RpAtomic *)pRwObject;
    if (pAtomic->renderCallBack != AtomicDefaultRenderCallBack)
        return NULL;
    return pAtomic;
}

// Submit an already-validated static road, building, or far LOD atomic through the compact stream.
static bool PortTrySubmitFarAtomic(CEntity *pEntity, RpAtomic *pAtomic, const uint32 fadingBits[8], bool isRoad)
{
    if (!pAtomic || !PortRenderFarCanSubmitAtomic())
        return false;
    const uint32 modelIndex = pEntity->GetModelIndex();
    if ((fadingBits[(modelIndex & 255u) >> 5] & (1u << (modelIndex & 31u))) != 0u)
        return false;
    const bool cullBackface = isRoad ? true : (pEntity->m_nFlags.bBackfaceCulled != 0);
    int result = PortPipeTryQueueFarLodAtomic(pAtomic, cullBackface);
    if (result == 0)
        return false;
    if (result == 2)
    {
        // Verify mode replays the compact atomic record against an inline main-context draw.
        PortRenderFarPauseRecording(true);
        if (isRoad)
            CRenderer::RenderOneRoad(pEntity);
        else
            CRenderer::RenderOneNonRoad(pEntity);
        PortRenderFarPauseRecording(false);
        return true;
    }
    CStreaming::RenderEntity(PortEntityLinkAccessor::GetLastRenderedLink(pEntity));
#ifdef GTASA_3DS_COUNTERS
    if (PortVisibilityCounting())
    {
        PortEntityScope outerEntity = PortEnterEntity(pEntity);
        PortPipeAccountFarLodAtomic(pAtomic, cullBackface);
        PortVisibilityLeave(outerEntity);
    }
#endif
    return true;
}

// Try submitting a static building or far LOD through a compact atomic record.
static bool PortTrySubmitFarLodEntity(CEntity *pEntity, const uint32 fadingBits[8])
{
    if (!PortRenderFarCanSubmitAtomic())
        return false;
    RpAtomic *pAtomic = PortGetEligibleStaticBuildingAtomic(pEntity);
    return PortTrySubmitFarAtomic(pEntity, pAtomic, fadingBits, false);
}
#endif

void CRenderer::RenderRoads()
{
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);

    DeActivateDirectional();
    SetAmbientColours();

    gVisibleIsRoadCount = ms_nNoOfVisibleEntities;
    const int32 wordCount = (ms_nNoOfVisibleEntities + 31) >> 5;
    for (int32 w = 0; w < wordCount; w++)
        gVisibleIsRoadBits[w] = 0u;

#ifdef PLATFORM_3DS
    static const int32 MAX_BATCHED_ROADS = 256;
    CEntity *batchedRoads[MAX_BATCHED_ROADS];
    RpAtomic *batchedRoadAtomics[MAX_BATCHED_ROADS];
    int32 batchedRoadCount = 0;
    const bool batchStaticRoads = CGame::currArea == AREA_MAIN_MAP && !CPostEffects::IsVisionFXActive();
#endif

    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    {
        CEntity *pEntity = ms_aVisibleEntityPtrs[i];
        if (pEntity->GetIsTypeBuilding() &&
            ((CAtomicModelInfo *)CModelInfo::GetModelInfo(pEntity->GetModelIndex()))->GetWetRoadReflection())
        {
            gVisibleIsRoadBits[i >> 5] |= 1u << (i & 31);
#ifdef PLATFORM_3DS
            if (batchStaticRoads && batchedRoadCount < MAX_BATCHED_ROADS)
            {
                RpAtomic *pRoadAtomic = PortGetEligibleStaticBuildingAtomic(pEntity);
                if (pRoadAtomic != NULL && PortPipeCanQueueFarAtomic(pRoadAtomic))
                {
                    batchedRoads[batchedRoadCount] = pEntity;
                    batchedRoadAtomics[batchedRoadCount] = pRoadAtomic;
                    batchedRoadCount++;
                    continue;
                }
            }
#endif
            RenderOneRoad(pEntity);
        }
#ifdef PLATFORM_3DS
        PortRenderPartPoint();
#endif
    }

#ifdef PLATFORM_3DS
    if (batchedRoadCount > 0)
    {
        PortRenderFarBegin();
        const bool roadAtomicFastPath = PortRenderFarCanSubmitAtomic() && !CPostEffects::IsVisionFXActive();
        uint32 fadingModelBits[8];
        if (roadAtomicFastPath)
            PortBuildFadingModelFilter(fadingModelBits, &CVisibilityPlugins::m_alphaReallyDrawLastList);
        for (int32 i = 0; i < batchedRoadCount; i++)
        {
            if (roadAtomicFastPath &&
                PortTrySubmitFarAtomic(batchedRoads[i], batchedRoadAtomics[i], fadingModelBits, true))
                continue;
            RenderOneRoad(batchedRoads[i]);
            PortRenderPartPoint();
        }
        PortRenderFarEnd();
    }
#endif
}

void CRenderer::RenderFadingInEntities()
{
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);

    DeActivateDirectional();
    SetAmbientColours();

    CVisibilityPlugins::RenderFadingEntities();

    // #5749: the translucent texels of RenderEverythingBarRoads' entities, over everything they're in front of: the
    // map, the LODs, the water, the vehicles and the sorted list's entities
    RenderAlphaEdges();
}

void CRenderer::RenderFadingInUnderwaterEntities()
{
    DeActivateDirectional();
    SetAmbientColours();

    CVisibilityPlugins::RenderFadingUnderwaterEntities();
}

// #5749: the translucent edges of the map's textures drawn after the rest of the scene ([Display] FixAlphaEdges, on by
// default; 0 is PC's). PC draws a building or object whose textures have alpha but whose model isn't "draw last" (the
// .ide's flags 4 and 8, which put an entity in the sorted alpha list) in the loop below with everything else, blending
// as it goes and writing its depth: so the semi-transparent texels at a texture's edges (bilinear filtering's soft
// edge of a DXT1 mask, DXT3's and DXT5's own partial alpha, and the mip levels' averaged alpha in a bush's gaps) blend
// with whatever the frame has behind them so far, and their depth then hides what's drawn behind them later:
// - in an interior the alpha test reference stays at the 2-D default's 2, so every soft edge shows the clear colour:
//   the blue outline round the cactus of OG Loc's studio (StudioHall_Furn's cactusL, DXT3) in Cut Throat Business's
//   last cutscene;
// - on the main map it's 140, which throws the faintest away, but the rest still hide whatever comes after the loop:
//   the vehicles and the draw-last entities of the sorted list, and other foliage.
// The sorted list's draw-last entities (CVisibilityPlugins::RenderEntity, at a reference of 100 on the main map, 0 in
// an interior) do the same among themselves: it's ordered by each entity's centre, so a big one is drawn before what's
// nearer than its centre. Grove Street's plants and bushes are hubst3_alpha, one model 70 by 90 m whose centre is 55 m
// from Denise's house: its leaves' mip levels (alpha over 100 in the gaps between them) hid her car behind the
// bushes, and leaves of its own and of other models behind them.
// With it each such entity draws its opaque texels (alpha 255) where PC drew it, with the reference at 254, and the
// rest once the sorted list is drawn too (RenderAlphaEdges), over what's now really behind them. Every texel PC drew
// is drawn once, in PC's colour; only what it blends with changes. A fading entity (RenderEntity's bDistanceFade) is drawn as PC drew it. On the main map only within
// ALPHA_EDGES_NEAR_DIST of the camera: every such entity in view was 30 to 130 in a street, and drawing them all twice
// cost 10 to 20% of the frame rate. Real names unknown: new
#ifndef PLATFORM_3DS
#define ALPHA_EDGES_OPAQUE_REF 254  // GREATER than 254: alpha 255 only
#define ALPHA_EDGES_DEPTH_REF 127  // the second pass writes the depth of texels over half opaque
#define ALPHA_EDGES_NEAR_DIST 40.0f  // metres from the camera to an entity's bounding sphere, on the main map
static int32 ChosenFixAlphaEdges = -1;

static bool GetFixAlphaEdges()
{
    if (ChosenFixAlphaEdges < 0)
    {
        char value[16];
        ChosenFixAlphaEdges = UserSettingsGetNamed("FixAlphaEdges", value, sizeof(value)) ? atoi(value) : 1;
    }
    return ChosenFixAlphaEdges != 0;
}

// a material that can draw a texel with alpha under 255: its colour's alpha, or a texture whose raster has alpha (the
// D3D9 driver's raster takes the TXD's format: 1555 for DXT1 with alpha, 4444 for DXT3, 8888; the ports' an 8888 one)
static RpMaterial *HasTranslucentMaterialCB(RpMaterial *pMaterial, void *pData)
{
    RwTexture *pTexture = RpMaterialGetTexture(pMaterial);
    RwInt32 format = 0;
    if (pTexture && RwTextureGetRaster(pTexture))
        format = RwRasterGetFormat(RwTextureGetRaster(pTexture)) & rwRASTERFORMATPIXELFORMATMASK;

    if (RpMaterialGetColor(pMaterial)->alpha != 255 || format == rwRASTERFORMAT1555 || format == rwRASTERFORMAT4444 ||
        format == rwRASTERFORMAT8888)
    {
        *(bool *)pData = true;
        return NULL;
    }
    return pMaterial;
}

// an entity of the loop below that is drawn in two passes: a building, a dummy or an object drawn as one atomic by
// CEntity::Render alone (not a tag, a jellyfish, a road sign with its text, an object drawn only for its pre-render or
// a car's part, which draw more than the atomic), that writes its depth and has a translucent material; on the main
// map's reference, only near the camera
static bool DrawsAlphaEdgesLast(CEntity *pEntity, RwUInt32 alphaRef, float dist)
{
    // a mirror's frame is the reflection, drawn before the scene (CMirrors::RenderMirrorBuffer): its reflective floor
    // or wall is a translucent material that lets it show, drawn with its depth before what's below it, so it's drawn
    // as PC drew it, and so is the rest of that frame (and the reflection's own)
    if (alphaRef >= ALPHA_EDGES_OPAQUE_REF || !GetFixAlphaEdges() || CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE)
        return false;
    if (CGame::currArea == AREA_MAIN_MAP && dist - pEntity->GetBoundRadius() > ALPHA_EDGES_NEAR_DIST)
        return false;
    if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() || pEntity->GetIsTypeObject()))
        return false;
    RwObject *pRwObject = pEntity->GetRwObject();
    if (pRwObject == NULL || RwObjectGetType(pRwObject) != rpATOMIC || pEntity->m_nFlags.bHasRoadsignText ||
        CTagManager::IsTag(pEntity) || pEntity->GetModelIndex() == MODEL_JELLYFISH ||
        pEntity->GetModelIndex() == MODEL_JELLYFISH01 ||
        CModelInfo::GetModelInfo(pEntity->GetModelIndex())->GetDontWriteZBuffer())
        return false;
    if (pEntity->GetIsTypeObject())
    {
        CObject *pObject = (CObject *)pEntity;
        if (pObject->m_nObjectFlags.bDoPreRenderButDontRender || pObject->m_nParentModelIndex != -1)
            return false;
    }

    bool hasTranslucent = false;
    RpGeometryForAllMaterials(RpAtomicGetGeometry((RpAtomic *)pRwObject), HasTranslucentMaterialCB, &hasTranslucent);
    return hasTranslucent;
}

struct AlphaEdgesEntry
{
    CEntity *pEntity;
    float dist;
    RwUInt32 alphaRef;  // PC's reference when the loop drew it
};
static AlphaEdgesEntry AlphaEdgesList[MAX_VISIBLE_ENTITY_PTRS];
static int32 NumAlphaEdges;

static int AlphaEdgesFarthestFirst(const void *a, const void *b)
{
    float distA = ((const AlphaEdgesEntry *)a)->dist;
    float distB = ((const AlphaEdgesEntry *)b)->dist;
    return distA > distB ? -1 : (distA < distB ? 1 : 0);
}
#endif

// the first pass, for RenderEverythingBarRoads' loop and the sorted list's draw-last entities
// (CVisibilityPlugins::RenderEntity): an entity that draws its translucent texels last is drawn here at a reference of
// 254 and queued for RenderAlphaEdges, at its reference alphaRef; false (nothing drawn) for any other
bool CRenderer::RenderOpaqueTexelsFirst(CEntity *pEntity, uint32 alphaRef, float dist)
{
#ifdef PLATFORM_3DS
    (void)pEntity;
    (void)alphaRef;
    (void)dist;
    return false;
#else
    if (NumAlphaEdges >= MAX_VISIBLE_ENTITY_PTRS || !DrawsAlphaEdgesLast(pEntity, alphaRef, dist))
        return false;

    AlphaEdgesList[NumAlphaEdges].pEntity = pEntity;
    AlphaEdgesList[NumAlphaEdges].dist = dist;
    AlphaEdgesList[NumAlphaEdges].alphaRef = alphaRef;
    NumAlphaEdges++;
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)ALPHA_EDGES_OPAQUE_REF);
    RenderOneNonRoad(pEntity);
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)alphaRef);
    return true;
#endif
}

#ifndef PLATFORM_3DS
// the second pass, for one entity: RenderOneNonRoad's lighting and culling round CEntity::Render's atomic alone
static void RenderAlphaEdgesEntity(CEntity *pEntity)
{
    bool resetColours = pEntity->SetupLighting();
    if (!pEntity->m_nFlags.bBackfaceCulled)
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);

    pEntity->m_nFlags.bImBeingRendered = true;
    if (CPostEffects::IsVisionFXActive())
    {
        if (CPostEffects::m_bNightVision)
            CPostEffects::NightVisionSetLights();
        if (CPostEffects::m_bInfraredVision)
            CPostEffects::InfraredVisionSetLightsForDefaultObjects();
        CPostEffects::FilterFX_StoreAndSetDayNightBalance();
        RpAtomicRender((RpAtomic *)pEntity->GetRwObject());
        CPostEffects::FilterFX_RestoreDayNightBalance();
    }
    else
    {
        RpAtomicRender((RpAtomic *)pEntity->GetRwObject());
    }
    pEntity->m_nFlags.bImBeingRendered = false;

    if (!pEntity->m_nFlags.bBackfaceCulled)
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
    pEntity->RemoveLighting(resetColours);
}

#if defined(GTASA_RENDER_SETS)
extern "C" const char *PortRenderSetSelected();  // port/windows/renderer/render_sets.cpp
#endif

// whether the second pass can use alpha to coverage: with multisampling (the Antialiasing setting's 2 and up), on the
// ports' renderers (RWMBR's Vulkan, OpenGL and Metal, which take NVIDIA's D3D9 switch for it through
// render_null.cpp's RwD3D9SetRenderState). PC's D3D9 driver has no standard one
static bool AlphaEdgesCoverage()
{
#if defined(GTASA_RENDER_SETS)
    if (strcmp(PortRenderSetSelected(), "d3d9") == 0)
        return false;
#elif !defined(PLATFORM_LINUX)
    return false;
#endif
    return FrontEndMenuManager.m_PrefsAntiAliasing > 1;
}
#endif

// the second pass, after RenderFadingInEntities (and after RenderEverythingBarRoads where nothing else follows it,
// Main.cpp's other caller), every queued entity from the farthest to the nearest. With multisampling on the ports'
// renderers, once, with alpha to coverage: each texel covers as many of a pixel's samples as its alpha says, opaque,
// with its depth, so overlapping translucent texels hide each other sample by sample, in any order (a leaf card behind
// another, of the same mesh, shows through its soft edge), and the samples' average is the blend. Otherwise twice:
// - its texels over ALPHA_EDGES_DEPTH_REF (half opaque and more), writing their depth, so a mostly opaque edge hides
//   what's behind it whatever the order of the triangles: within one entity (hubst3_alpha's thousands of leaves) or
//   between entities sorted by their centres it isn't the order of their pixels;
// - then the fainter ones, down to PC's reference, without their depth: one that wrote it hid the fainter texels
//   behind it drawn after it, as if nothing were behind.
// Both with the depth test strictly less (D3D9's D3DRS_ZFUNC, which the ports' renderers take too), so a texel already
// drawn at that depth, by the first pass or the half before, isn't blended again
void CRenderer::RenderAlphaEdges()
{
#ifdef PLATFORM_3DS
    return;
#else
    if (NumAlphaEdges == 0)
        return;

    qsort(AlphaEdgesList, NumAlphaEdges, sizeof(AlphaEdgesList[0]), AlphaEdgesFarthestFirst);

    RwUInt32 savedAlphaRef = 0;  // the driver writes a RwUInt32
    RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedAlphaRef);
    RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
    if (AlphaEdgesCoverage())
    {
        static const RwUInt32 atoc = 'A' | ('T' << 8) | ('O' << 16) | ((RwUInt32)'C' << 24);  // MAKEFOURCC
        RwD3D9SetRenderState(D3DRS_ADAPTIVETESS_Y, atoc);
        RwUInt32 srcBlend = rwBLENDSRCALPHA, destBlend = rwBLENDINVSRCALPHA;  // the driver writes RwUInt32s
        RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcBlend);
        RwRenderStateGet(rwRENDERSTATEDESTBLEND, &destBlend);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
        for (int32 i = 0; i < NumAlphaEdges; i++)
        {
            RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)AlphaEdgesList[i].alphaRef);
            RenderAlphaEdgesEntity(AlphaEdgesList[i].pEntity);
        }
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)(uintptr_t)srcBlend);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)(uintptr_t)destBlend);
        RwD3D9SetRenderState(D3DRS_ADAPTIVETESS_Y, 0);
        RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)savedAlphaRef);
        NumAlphaEdges = 0;
        return;
    }
    for (int32 i = 0; i < NumAlphaEdges; i++)
    {
        RwUInt32 alphaRef = AlphaEdgesList[i].alphaRef > ALPHA_EDGES_DEPTH_REF ? AlphaEdgesList[i].alphaRef
                                                                                : ALPHA_EDGES_DEPTH_REF;
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)alphaRef);
        RenderAlphaEdgesEntity(AlphaEdgesList[i].pEntity);
    }
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    for (int32 i = 0; i < NumAlphaEdges; i++)
    {
        if (AlphaEdgesList[i].alphaRef >= ALPHA_EDGES_DEPTH_REF)
            continue;
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)AlphaEdgesList[i].alphaRef);
        RenderAlphaEdgesEntity(AlphaEdgesList[i].pEntity);
    }
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
    RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)(uintptr_t)savedAlphaRef);
    NumAlphaEdges = 0;
#endif
}

void CRenderer::RenderEverythingBarRoads()
{
    RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);

    // a stricter alpha test outdoors, and a looser one below with the micro uzi (one-off references, no names known)
    if (CGame::currArea == AREA_MAIN_MAP)
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)140);

#ifdef PLATFORM_3DS
    // Defer opaque pedestrians and static buildings to batch shader and background work.
    const int32 MAX_BATCHED_PEDS = 128;
    CEntity *batchedPeds[MAX_BATCHED_PEDS];
    int32 batchedPedCount = 0;
    bool batchOpaquePeds = PortVfxGetGpuSkinning();
    static const int32 MAX_BATCHED_BUILDINGS = 384;
    CEntity *batchedBuildings[MAX_BATCHED_BUILDINGS];
    RpAtomic *batchedBuildingAtomics[MAX_BATCHED_BUILDINGS];
    int32 batchedBuildingCount = 0;
    bool batchStaticBuildings = CGame::currArea == AREA_MAIN_MAP && !CPostEffects::IsVisionFXActive();
#endif

    const bool useRoadBits = (gVisibleIsRoadCount == ms_nNoOfVisibleEntities);
    for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    {
        CEntity *pEntity = ms_aVisibleEntityPtrs[i];
        bool isWetRoad =
            useRoadBits
                ? ((gVisibleIsRoadBits[i >> 5] & (1u << (i & 31))) != 0u)
                : (pEntity->GetIsTypeBuilding() &&
                   ((CAtomicModelInfo *)CModelInfo::GetModelInfo(pEntity->GetModelIndex()))->GetWetRoadReflection() !=
                       0);
        if (isWetRoad)
            continue;

        if (pEntity->GetIsTypeVehicle() ||
            (pEntity->GetIsTypePed() &&
             CVisibilityPlugins::GetClumpAlpha((RpClump *)pEntity->GetRwObject()) != 255))
        {
            // Android assigns bUnderwater from the flag. The optimiser threads the test below only through constant stores
            // (`retarget known` from each one), and a copy of the flag leaves that path unthreaded with bUnderwater in a
            // stack slot, which the original hasn't, so the original stores only constants
            bool bUnderwater = false;
            if (pEntity->GetIsTypeVehicle())
            {
                if (((CVehicle *)pEntity)->GetBaseVehicleType() == VEHICLE_TYPE_BOAT)
                {
                    // not from the wheel camera, from first person looking to the side, or while the boat is faded
                    if (!(TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_WHEELCAM ||
                          (TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_1STPERSON &&
                           TheCamera.GetLookDirection() != LOOKING_FORWARD &&
                           TheCamera.GetLookDirection() != LOOKING_BEHIND) ||
                          CVisibilityPlugins::GetClumpAlpha((RpClump *)pEntity->GetRwObject()) != 255))
                        bUnderwater = true;
                }
                else if (((CPhysical *)pEntity)->m_nPhysicalFlags.bForceFullWaterCheck)
                    bUnderwater = true;
            }

            if (bUnderwater)
            {
                if (CVisibilityPlugins::InsertEntityIntoUnderwaterList(
                        pEntity, (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
                    continue;
            }
            else
            {
                if (CVisibilityPlugins::InsertEntityIntoSortedList(
                        pEntity, (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
                    continue;
            }
        }

#ifdef PLATFORM_3DS
        if (batchOpaquePeds && pEntity->GetIsTypePed() && batchedPedCount < MAX_BATCHED_PEDS)
        {
            batchedPeds[batchedPedCount++] = pEntity;
            continue;
        }
        if (batchStaticBuildings && batchedBuildingCount < MAX_BATCHED_BUILDINGS)
        {
            RpAtomic *pBuildingAtomic = PortGetEligibleStaticBuildingAtomic(pEntity);
            if (pBuildingAtomic != NULL && PortPipeCanQueueFarAtomic(pBuildingAtomic))
            {
                batchedBuildings[batchedBuildingCount] = pEntity;
                batchedBuildingAtomics[batchedBuildingCount] = pBuildingAtomic;
                batchedBuildingCount++;
                continue;
            }
        }
#else
        // #5749: an entity with translucent texels draws its opaque ones here, the rest in RenderAlphaEdges
        RwUInt32 alphaRef = 0;  // the driver writes a RwUInt32
        RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
        if (RenderOpaqueTexelsFirst(pEntity, alphaRef, (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
            continue;
#endif

        RenderOneNonRoad(pEntity);
#ifdef PLATFORM_3DS
        PortRenderPartPoint();
#endif
    }

#ifdef PLATFORM_3DS
    PortRenderFarBegin();
    int32 visibleLods = PortDrawPassOn(PORT_PASS_FAR) ? ms_nNoOfVisibleLods : 0;
    bool farAtomicFastPath =
        (batchedBuildingCount > 0 || visibleLods > 0) && PortRenderFarCanSubmitAtomic() &&
        !CPostEffects::IsVisionFXActive();
    uint32 fadingModelBits[8];
    if (farAtomicFastPath)
        PortBuildFadingModelFilter(fadingModelBits, &CVisibilityPlugins::m_alphaReallyDrawLastList);
    for (int32 i = 0; i < batchedBuildingCount; i++)
    {
        if (farAtomicFastPath &&
            PortTrySubmitFarAtomic(batchedBuildings[i], batchedBuildingAtomics[i], fadingModelBits, false))
            continue;
        RenderOneNonRoad(batchedBuildings[i]);
        PortRenderPartPoint();
    }
    unsigned long long cameraSpan = PortVisibilitySpanBegin(PORT_SPAN_CAMERA);
#endif
    float oldZShift = Scene.camera->zShift;
#ifdef PLATFORM_3DS
    Scene.camera->zShift += gfLodZShift;
    PortRenderUpdateCameraZShift(Scene.camera);
    PortVisibilitySpanEnd(PORT_SPAN_CAMERA, cameraSpan);
    for (int32 i = 0; i < visibleLods; i++)
    {
        if (farAtomicFastPath && PortTrySubmitFarLodEntity(ms_aVisibleLodPtrs[i], fadingModelBits))
            continue;
        RenderOneNonRoad(ms_aVisibleLodPtrs[i]);
        PortRenderPartPoint();
    }
#else
    RwCameraEndUpdate(Scene.camera);
    Scene.camera->zShift += gfLodZShift;
    RwCameraBeginUpdate(Scene.camera);
    for (int32 i = 0; i < ms_nNoOfVisibleLods; i++)
    {
        RenderOneNonRoad(ms_aVisibleLodPtrs[i]);
    }
#endif

#ifdef PLATFORM_3DS
    PortRenderFarEnd();
    cameraSpan = PortVisibilitySpanBegin(PORT_SPAN_CAMERA);
    Scene.camera->zShift = oldZShift;
    PortRenderUpdateCameraZShift(Scene.camera);
    PortVisibilitySpanEnd(PORT_SPAN_CAMERA, cameraSpan);
#else
    RwCameraEndUpdate(Scene.camera);
    Scene.camera->zShift = oldZShift;
    RwCameraBeginUpdate(Scene.camera);
#endif
#ifdef PLATFORM_3DS
    // Render deferred GPU-skinned pedestrians while Core 2 builds the offloaded far list.
    const bool deferPedWeapons = batchedPedCount > 1 && !CPostEffects::IsVisionFXActive();
    if (deferPedWeapons)
        CVisibilityPlugins::PortBeginDeferredPedWeapons();
    for (int32 i = 0; i < batchedPedCount; i++)
    {
        RenderOneNonRoad(batchedPeds[i]);
        PortRenderPartPoint();
    }
    if (deferPedWeapons)
        CVisibilityPlugins::PortEndAndRenderDeferredPedWeapons();
    PortRenderCollectFarList();
#endif
}

void CRenderer::RenderFirstPersonVehicle()
{
    if (m_pFirstPersonVehicle)
    {
        bool bDontDrawWindows = false;
        CPlayerPed *pPlayer = CWorld::Players[0].pPed;
        if (pPlayer->GetWeapon()->GetWeaponType() == WEAPONTYPE_MICRO_UZI)
        {
            bDontDrawWindows = true;
            RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)80);
        }

        RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

        RenderOneNonRoad(m_pFirstPersonVehicle);

        RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);

        if (bDontDrawWindows == true)
            RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void *)0);
    }
}

void CRenderer::RenderOneRoad(CEntity *pEntity)
{
    if (CPostEffects::IsVisionFXActive())
    {
        CPostEffects::FilterFX_StoreAndSetDayNightBalance();
        pEntity->Render();
        CPostEffects::FilterFX_RestoreDayNightBalance();
    }
    else
    {
        pEntity->Render();
    }
}

void CRenderer::RenderOneNonRoad(CEntity *pEntity)
{
    bool ResetColours;

    if (pEntity->GetIsTypePed() && ((CPed *)pEntity)->GetPedState() == PED_DRIVING)
        return;
#ifdef PLATFORM_3DS
    PortEntityScope outerEntity = PortEnterEntity(pEntity);
    unsigned long long vehicleSetup = PortVisibilityVehicleSetupBegin(pEntity->GetIsTypeVehicle());
#endif

    ResetColours = pEntity->SetupLighting();
#ifdef PLATFORM_3DS
    PortVisibilityVehicleSetupEnd(vehicleSetup);
#endif

    if (pEntity->GetIsTypeVehicle())
    {
        CVisibilityPlugins::SetupVehicleVariables((RpClump *)pEntity->GetRwObject());
        CVisibilityPlugins::InitAlphaAtomicList();
        CVehicle *pVehicle = (CVehicle *)pEntity;
#ifdef PLATFORM_3DS
        PORT_FRAME_SPLIT_DRAWN(rwObjectGetParent(pEntity->GetRwObject()));
        {
            PortVehiclePartScope crew(PORT_VEHICLE_CREW);
            pVehicle->RenderDriverAndPassengers();
        }
        vehicleSetup = PortVisibilityVehicleSetupBegin(true);
#else
        pVehicle->RenderDriverAndPassengers();
#endif
        pVehicle->SetupRender();
#ifdef PLATFORM_3DS
        PortVisibilityVehicleSetupEnd(vehicleSetup);
#endif
    }
    else if (!pEntity->m_nFlags.bBackfaceCulled)
    {
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
    }

    if (CPostEffects::IsVisionFXActive())
    {
        if (CPostEffects::m_bNightVision)
            CPostEffects::NightVisionSetLights();
        if (CPostEffects::m_bInfraredVision)
            CPostEffects::InfraredVisionSetLightsForDefaultObjects();
        CPostEffects::FilterFX_StoreAndSetDayNightBalance();
        pEntity->Render();
        CPostEffects::FilterFX_RestoreDayNightBalance();
    }
    else
    {
        pEntity->Render();
    }

    if (pEntity->GetIsTypeVehicle())
    {
        pEntity->m_nFlags.bImBeingRendered = true;
        CVisibilityPlugins::RenderAlphaAtomics();
        pEntity->m_nFlags.bImBeingRendered = false;
#ifdef PLATFORM_3DS
        vehicleSetup = PortVisibilityVehicleSetupBegin(true);
#endif
        ((CVehicle *)pEntity)->ResetAfterRender();
    }
    else if (!pEntity->m_nFlags.bBackfaceCulled)
    {
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
    }

    pEntity->RemoveLighting(ResetColours);
#ifdef PLATFORM_3DS
    // Non-vehicles kept 0 from the first begin
    PortVisibilityVehicleSetupEnd(vehicleSetup);
    PortVisibilityLeave(outerEntity);
#endif
}

#ifdef PLATFORM_3DS
// Estimate projected bounding-sphere diameter across the 240-pixel-tall 3DS viewport.
static float PortEntityPixels(CEntity *pEntity)
{
    CVector centre;
    float radius;
    pEntity->PortGetBoundSphere(centre, radius);
    float dist = (centre - TheCamera.GetPosition()).Magnitude();
    const RwV2d *pVw = RwCameraGetViewWindow(TheCamera.m_pRwCamera);
    return dist > radius && pVw->y > 0.0f ? 240.0f * radius / (dist * pVw->y) : 240.0f;
}

PortEntityScope PortEnterEntity(CEntity *pEntity)
{
    if (!PortVisibilityCounting())
        return PortVisibilityEnter(NULL, NULL, PORT_ENTITY_REST, 0.0f);
    unsigned long long span = PortVisibilitySpanBegin(PORT_SPAN_ENTER);
    // Preserve the outer entity scope when CEntity::Render enters recursively.
    if (PortVisibilityEntered(pEntity)) {
        PortEntityScope same = PortVisibilityEnter(pEntity, NULL, PORT_ENTITY_REST, 0.0f);
        PortVisibilitySpanEnd(PORT_SPAN_ENTER, span);
        return same;
    }
    PortEntityClass entityClass = PORT_ENTITY_DETAIL;
    if (pEntity->GetIsTypePed())
        entityClass = PORT_ENTITY_CHARACTER;
    else if (pEntity->GetIsTypeVehicle())
        entityClass = PORT_ENTITY_VEHICLE;
    else if (CModelInfo::GetModelInfo(pEntity->GetModelIndex())->GetLodDistanceUnscaled() > 300.0f)
        entityClass = PORT_ENTITY_FAR;
    PortEntityScope outer = PortVisibilityEnter(pEntity, pEntity->GetLod(), entityClass,
                                                PortVisibilityCounting() ? PortEntityPixels(pEntity) : 0.0f);
    if (entityClass == PORT_ENTITY_VEHICLE && PortVisibilityCounting()) {
        CVehicleModelInfo *pVehicleInfo = (CVehicleModelInfo *)CModelInfo::GetModelInfo(pEntity->GetModelIndex());
        PortVisibilityVehicleDistance((pEntity->GetPosition() - TheCamera.GetPosition()).Magnitude(),
                                      pEntity->GetModelIndex(), pVehicleInfo->GetGameName());
    }
    PortVisibilitySpanEnd(PORT_SPAN_ENTER, span);
    return outer;
}
#endif

bool CEntity::SetupLighting()
{
    if (m_nFlags.bLightObject)
    {
        ActivateDirectional();
        // libGTASA's rows put the call alone on LightMult's line (1028:24) and the product in the argument (1029:49)
        float LightMult = CPointLights::GenerateLightsAffectingObject(&GetPosition(), NULL, this);
        SetLightColoursForPedsCarsAndObjects(LightMult * 0.5f);
        return true;
    }
    return false;
}

void CEntity::RemoveLighting(bool reset)
{
    if (reset)
    {
        SetAmbientColours();
        DeActivateDirectional();
        CPointLights::RemoveLightsAffectingObject();
    }
}

bool CObject::SetupLighting()
{
    if (m_nPhysicalFlags.bRenderScorched)
    {
        WorldReplaceNormalLightsWithScorched(Scene.world, 0.18f);
        return true;
    }
    if (m_nFlags.bLightObject)
    {
        ActivateDirectional();
        return CRenderer::SetupVehiclePedLights(this);
    }
    return false;
}

void CObject::RemoveLighting(bool reset)
{
    if (reset)
    {
        CRenderer::RemoveVehiclePedLights(this, reset);
        SetAmbientColours();
        DeActivateDirectional();
    }
}

inline bool CRenderer::SetupVehiclePedLights(CPhysical *pEntity)
{
    float LightMult;

    CCarFXRenderer::SetFxEnvMapLightMult(1.0f);
    if (pEntity->m_nPhysicalFlags.bRenderScorched)
    {
        WorldReplaceNormalLightsWithScorched(Scene.world, 0.18f);
        return false;
    }
    else
    {
        CVector Temp = pEntity->GetPosition();
        pEntity->m_lightingFromPointLights = 0.0f;
#ifdef PLATFORM_3DS
        float *pPointLightsTotal = (pEntity->GetIsTypePed() && ((CPed *)pEntity)->IsPlayer())
                                       ? &pEntity->m_lightingFromPointLights
                                       : NULL;
        LightMult = CPointLights::GenerateLightsAffectingObject(&Temp, pPointLightsTotal, pEntity);
#else
        LightMult = CPointLights::GenerateLightsAffectingObject(&Temp, &pEntity->m_lightingFromPointLights, pEntity);
#endif
        LightMult = CMaths::MultNorm(LightMult, TEST_BASE_LIGHTING_VAL +
                                                    CMaths::MultNorm(pEntity->GetLightingFromCol(true),
                                                                     1.0f - TEST_BASE_LIGHTING_VAL));
    }

    CCarFXRenderer::SetFxEnvMapLightMult(LightMult);
    SetLightColoursForPedsCarsAndObjects(LightMult);
    return true;
}

void CRenderer::RemoveVehiclePedLights(CPhysical *pEntity, bool ResetColours)
{
    if (!pEntity->m_nPhysicalFlags.bRenderScorched)
        CPointLights::RemoveLightsAffectingObject();
}

bool CPed::SetupLighting()
{
    ActivateDirectional();
    return CRenderer::SetupVehiclePedLights(this);
}

void CPed::RemoveLighting(bool reset)
{
    CRenderer::RemoveVehiclePedLights(this, reset);
    SetAmbientColours();
    DeActivateDirectional();
}

bool CVehicle::SetupLighting()
{
    ActivateDirectional();
    return CRenderer::SetupVehiclePedLights(this);
}

void CVehicle::RemoveLighting(bool reset)
{
    CRenderer::RemoveVehiclePedLights(this, reset);
    SetAmbientColours();
    DeActivateDirectional();
}

bool CCutsceneObject::SetupLighting()
{
    ActivateDirectional();
    return CRenderer::SetupVehiclePedLights(this);
}

void CCutsceneObject::RemoveLighting(bool reset)
{
    CRenderer::RemoveVehiclePedLights(this, reset);
    SetAmbientColours();
    DeActivateDirectional();
}

float CalcNewDelta(RwV2d *pStartPoint, RwV2d *pEndPoint)
{
    return (pEndPoint->x - pStartPoint->x) / (pEndPoint->y - pStartPoint->y);
}

void LimitFrustumVector(CVector &vec, const CVector &origin, float minZ)
{
    float ratio = (minZ - origin.z) / (vec.z - origin.z);

    vec = origin + (vec - origin) * ratio;
}

// (tagacc, 2026-11-15) MATCHES with the gbCameraStill dot product written out as `(x + z) + y` (cl evaluates the
// bracketed pair first, z ahead of x by rank, then y), cast to float. Was FAKEMATCH #2661 (accepted, class B on
// #3296): PC-only code, and Steam goes
// against it: VC10 gives Steam's bytes from DotProduct's x, y, z text, and from this one only with the cast (the inline's
// float store and reload) and then still in this term order. Every other order or bracket placement differs.
// (cl2661, 2026-11-18) The logging compiler on DotProduct's text: oldCameraView's .y and .z are $62 and $61, the
// globals' first pool's last free numbers, so their products tie (8fb0) and keep y, z; the forward row's y, z and x are
// $1024, $1026 and $1027, the globals' overflow pool. With one data global fewer anywhere in the function (probes:
// `m_loadingPriority = false;` or `m_pFirstPersonVehicle = NULL;` left out, before or after the test) forward.y takes
// $63, z and x $1025 and $1026, and DotProduct sums z, x, y, the original's order; two fewer would too, three wouldn't.
// So the original's text has one or two fewer globals-class symbols with the same code. Constants and called functions
// aren't in that class (15.0f merged into 16.0f, ScanBigBuildingList into ScanSectorList: no change). Same count: farPlane
// and pFrame through TheCamera.m_pRwCamera, pVw through the operator, a CCamera &, CMatrix & or forward reference, the
// position by reference, a copy constructor in the view's store, the statics in one declaration, later or in the test's
// block; value locals for the position or forward row, and statics with constructor arguments, change the code.
// (steamdr, 2026-11-15) Steam's VC10 copy is 56b1d0 (by hand: the only close Steam function). VC10 compiles this text
// to it byte for byte, so Steam backs the text as it is; the DotProduct's term order left is cl 13's symbol numbering
// only, which VC10 doesn't share.
// (fresh3, 2026-11-15) The text now follows libGTASA's rows everywhere (line-diff: no hunk of ours alone, same code):
// pVw is `RwCameraGetViewWindow(TheCamera.m_pRwCamera)`, as row 1275's one column (a macro, W3) and the missing
// Camera.h row (no RwCamera * operator) show, and each frustumTri block with its ScanWorld call is in braces (one tab
// deeper, as lscan read). The gap is still only the gbCameraStill DotProduct's term order, which is PC-only code (no
// rows, no Android text), so nothing backs a form there. Exact requirement from the commute log: each product
// (mul TheCamera.forward.c oldCameraView.c) ranks 32a + 64b + 30h (a the camera member's number, b oldCameraView's), so
// in units of 32 ours has y 1024 + 2*62 = z 1026 + 2*61 > x 1027 + 2*48 and keeps y, z, x; the original's z, x, y
// needs b.y <= 49 < b.z (or a.x 28 above a.y). oldCameraView.x is 48 because the whole static is numbered in pass 1;
// its .y and .z are split later from the globals pool's free list (62, 61). Tried, no change: a reference or CVector
// local for the forward vector, the two old-camera stores turned round, the test as one assignment, the statics
// declared the other way round; TheCamera.GetForward() and `gbCameraStill = false; if (...) = true;` are far worse.
// (sched, 2026-11-15) Every code byte is the original's now: libGTASA's columns put each frustumTri line's whole
// right-hand side at one column (1362-1371, 1389-1398; GetObjectsInFrustum's 2641-2646 too), so the original used a
// macro there, and WORLD_TO_SECTOR/WORLD_TO_LOD_SECTOR in LOD_SECTOR_TO_WORLD's bracket style give the last block the
// 24 #615 nodes the scheduler regions below needed (single brackets: 52 bytes; double for 50 only: 22). Left: the
// gbCameraStill DotProduct's terms, z x y in the original and y z x here (+13f, +152, +160; the static's .bss lines
// follow from them), unchanged by the macros; swapped arguments, GetMatrix().GetForward() and a swapped subtraction
// don't turn them.
// (t34, 2026-11-13) Not a case for comparisons turned round over loops (missed-techniques T2): this function has no
// loop, and its only comparisons are gbCameraStill's two float tests, which already compile to the original's
// `fcomp; test ah, 5; jp` and `test ah, 41h; je`. The sector walks are CWorldScan::ScanWorld's. Unchanged.
// Everything matches up to the second CWorldScan::ScanWorld, whose three pushes the original schedules among the first
// few frustumTri stores, as it does before the first one. Here they stay after all ten, for the same statements.
// Also tried: parenthesis searches, valued-locals probes (no change), each block in its own scope with its own array, two
// arrays, * 0.005f, casts. Only extra IL nodes move the pushes: the product terms of the second block's first six lines in
// parentheses give 76 bytes, nested 3-6 deep 36, so the pushes follow the node count of those lines, not a natural form
// (solo47, 2026-11-14) The four `frustumPoints[n] = CVector(...)` lines are without the `*(CVector *)&` cast now, as
// libGTASA's columns have them (13 characters fewer ahead of the code); the same 147 bytes.
// (na13, 2026-11-12) Android's `frustumPoints[5] = CVector(...)` without the cast (any of the four) is the same code, and
// 1 to 5 stores to distinct globals after m_pFirstPersonVehicle leave the pushes after the seventh store (the original:
// the second). In a scratch copy of this function the pushes' place in the last block moved with statements well before
// the first call (the `*= 0.2f` lines, the copies of points 5, 6, 9 and 10), and not with 0 to 15 declarations ahead of
// the callback, so it isn't a symbol number (docs/symptoms/2026-11-12-1637)
// (rgn, 2026-11-13) The pushes' place is a scheduler region (symptom 2026-11-13-0353): the block from oldCameraPosn to
// the end is one block of 82+82+82+23 sched nodes, and the pushes can't issue before the last region, which starts at
// the second block's frustumTri[3].y here. The original's last region starts at frustumTri[0].y, so the block needs
// exactly 24 more nodes ahead of that point: 20 bracket pairs (each first-block line as `((p.x / 50.0f) + 60.0f)`) give
// 22 bytes, 22 give 15, 24 give the original's code throughout, but the extra temporaries' numbers turn two TheCamera
// operands round in the gbCameraStill test (+13f, +152). No natural source of 24 nodes found (Android's text has none).
// (rgn2, 2026-11-13) The 24 aren't in the four 300-unit lines' form: Android's plain assignment, the source through
// *(CVector *)&, built from its components, 300.0f * v, (v * 300.0f) / farPlane, * (1.0f / farPlane), a CVector(...)
// round the whole value, and Vector.h's operator*(v, f) written out (either operand order) or taking its vector by
// value all keep the 16 #615s these lines have. Nor in the 0.2f lines: points 7, 8, 11 and 12 copied through
// CVector(...) or *(CVector *)& change nothing, and built from the scaled members change the code (1112 bytes).
// (lscan, 2026-11-14) Android's line table: both frustumTri blocks and their CWorldScan::ScanWorld calls are one indent
// deeper than m_loadingPriority (frustumTri[0].x's `=` at column 19, the calls at 3), so each block is in braces of its
// own (no condition row). Braces round each block, with the function's array or one of its own: the same 147 bytes.
#ifdef PLATFORM_3DS
static bool GetSkyStreaming();
static bool GetBigBuildingsInView();
static bool PortTryReplayStaticView(const PortStaticViewKey &nowKey);
#endif

void CRenderer::ScanWorld()
{
    static CVector oldCameraPosn;
    static CVector oldCameraView;
    const RwV2d *pVw = RwCameraGetViewWindow(TheCamera.m_pRwCamera);
    float farPlane = RwCameraGetFarClipPlane((RwCamera *)TheCamera);
    RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
        {0.0f, 0.0f, 0.0f},
        {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
        {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
    };
    RwV2d frustumTri[5];
    RwFrame *pFrame = RwCameraGetFrame((RwCamera *)TheCamera);
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);

    m_pFirstPersonVehicle = NULL;

    CVisibilityPlugins::InitAlphaEntityList();

    CWorld::AdvanceCurrentScanCode();

    if ((TheCamera.GetPosition() - oldCameraPosn).MagnitudeSqr() < 16.0f &&
        // Accepted as the original's (PC-only brackets, class B, #3296, maintainer 2026-11-20; was FAKEMATCH #2661).
        // DotProduct(TheCamera.m_cameraMatrix.GetForward(), oldCameraView) gives y, z, x; the original
        // has z, x, y
        (float)((TheCamera.m_cameraMatrix.GetForward().x * oldCameraView.x +
                 TheCamera.m_cameraMatrix.GetForward().z * oldCameraView.z) +
                TheCamera.m_cameraMatrix.GetForward().y * oldCameraView.y) > 0.98f)
        gbCameraStill = true;
    else
        gbCameraStill = false;

    oldCameraPosn = TheCamera.GetPosition();
    oldCameraView = TheCamera.m_cameraMatrix.GetForward();

    // #5729: the near scan reaches ms_fSectorScanDist, PC's SECTOR_SCAN_DIST (300 m) up to a Draw Distance of 1.8
    // (SetupDrawDistances)
    frustumPoints[5] = CVector(frustumPoints[1]) * ms_fSectorScanDist / farPlane;
    frustumPoints[6] = CVector(frustumPoints[2]) * ms_fSectorScanDist / farPlane;
    frustumPoints[7] = frustumPoints[5];
    frustumPoints[8] = frustumPoints[6];
    frustumPoints[7].x *= 0.2f;
    frustumPoints[8].x *= 0.2f;
    frustumPoints[7].y *= 0.2f;
    frustumPoints[8].y *= 0.2f;
    frustumPoints[9] = CVector(frustumPoints[3]) * ms_fSectorScanDist / farPlane;
    frustumPoints[10] = CVector(frustumPoints[4]) * ms_fSectorScanDist / farPlane;
    frustumPoints[11] = frustumPoints[9];
    frustumPoints[12] = frustumPoints[10];
    frustumPoints[11].x *= 0.2f;
    frustumPoints[12].x *= 0.2f;
    frustumPoints[11].y *= 0.2f;
    frustumPoints[12].y *= 0.2f;

    RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS, pMatrix);

    m_loadingPriority = false;
    gCameraHeadingFwdX = -CMaths::Sin(ms_fCameraHeading);
    gCameraHeadingFwdY = CMaths::Cos(ms_fCameraHeading);
#ifdef PLATFORM_3DS
    gPortVisFrameParams.camX = ms_vecCameraPosition.x;
    gPortVisFrameParams.camY = ms_vecCameraPosition.y;
    gPortVisFrameParams.camZ = ms_vecCameraPosition.z;
    gPortVisFrameParams.lodDistMult = TheCamera.LODDistMultiplier;
    gPortVisFrameParams.farClip = ms_fFarClipPlane;
    gPortVisFrameParams.lowLodDistScale = ms_lowLodDistScale;
    gPortVisFrameParams.streamMargin = (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f)) + gStreamLead;
    gPortVisFrameParams.currArea = (uint8_t)CGame::currArea;
    gPortVisFrameParams.clockHour = (uint8_t)CClock::GetGameClockHours();
    gPortVisFrameParams.renderTunnels = ms_bRenderTunnels;
    gPortVisFrameParams.renderOutsideTunnels = ms_bRenderOutsideTunnels;
    gPortVisFrameParams.streamingDisabled = CStreaming::IsStreamingDisabled();
    gPortFrameFrustum.Snapshot();
    PortFrameFrustumScope frameFrustumScope;
    gPortVisSeenEntity.Clear();

    const bool bCanUseStaticView =
        PortGetVisCacheEnabled() && CMirrors::TypeOfMirror == CMirrors::MIRTYPE_NONE && !TheCamera.m_bMirrorActive;
    if (bCanUseStaticView)
    {
        PortStaticViewKey nowKey;
        memset(&nowKey, 0, sizeof(nowKey));
        nowKey.frustum = gPortFrameFrustum.main;
        nowKey.camX = ms_vecCameraPosition.x;
        nowKey.camY = ms_vecCameraPosition.y;
        nowKey.camZ = ms_vecCameraPosition.z;
        nowKey.sectorScanDist = ms_fSectorScanDist;
        nowKey.fogDrawDist = ms_fFogDrawDist;
        nowKey.fogPixelScale = ms_fFogPixelScale;
        nowKey.farClipPlane = ms_fFarClipPlane;
        nowKey.lowLodDistScale = ms_lowLodDistScale;
        nowKey.lodDistMult = TheCamera.LODDistMultiplier;
        nowKey.cameraHeading = ms_fCameraHeading;
        nowKey.streamLead = gStreamLead;
        nowKey.flightFoliageAltScale = gPortFlightFoliageAltScale;
        nowKey.flightFoliageFadeBlend = gPortFlightFoliageFadeBlend;
        nowKey.streamingRequested = CStreaming::GetNumberModelsRequested();
        nowKey.worldGen = gPortVisWorldGen;
        nowKey.occGen = COcclusion::PortOcclusionGeneration();
        nowKey.currArea = gPortVisFrameParams.currArea;
        nowKey.clockHour = gPortVisFrameParams.clockHour;
        nowKey.flags = (uint8_t)((ms_bRenderTunnels ? 1u : 0u) | (ms_bRenderOutsideTunnels ? 2u : 0u) |
                                 (ms_bInTheSky ? 4u : 0u) | (gPortVisFrameParams.streamingDisabled ? 8u : 0u) |
                                 (GetSkyStreaming() ? 16u : 0u) | (GetBigBuildingsInView() ? 32u : 0u) |
                                 (CStreaming::ChannelLoading(0) ? 64u : 0u) |
                                 (CStreaming::ChannelLoading(1) ? 128u : 0u));
        if (PortTryReplayStaticView(nowKey))
            return;

        gPortStaticView.valid = false;
        if (gPortStaticGate.ShouldCapture(nowKey))
        {
            gPortStaticView.key = nowKey;
            gPortStaticView.nearSectorCount = 0;
            gPortStaticView.visibleCount = 0;
            gPortStaticView.streamCount = 0;
            gPortStaticView.offscreenFxCount = 0;
            memset(gPortStaticView.nearPriorityBits, 0, sizeof(gPortStaticView.nearPriorityBits));
            memset(gPortStaticView.visibleFadeBits, 0, sizeof(gPortStaticView.visibleFadeBits));
            gPortStaticCapturing = true;
            gPortStaticCaptureDirty = false;
        }
        else
        {
            gPortStaticCapturing = false;
            gPortStaticCaptureDirty = true;
        }
    }
    else
    {
        gPortStaticView.valid = false;
        gPortStaticGate.Reset();
        gPortStaticCapturing = false;
        gPortStaticCaptureDirty = true;
    }
#endif

    {
        frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
        frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
        frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[5].x);
        frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[5].y);
        frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[6].x);
        frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[6].y);
        frustumTri[3].x = WORLD_TO_SECTOR(frustumPoints[9].x);
        frustumTri[3].y = WORLD_TO_SECTOR(frustumPoints[9].y);
        frustumTri[4].x = WORLD_TO_SECTOR(frustumPoints[10].x);
        frustumTri[4].y = WORLD_TO_SECTOR(frustumPoints[10].y);

        PORT_UPDATE(PORT_UPDATE_VIS_SECTORS, CWorldScan::ScanWorld(frustumTri, 5, ScanSectorList));
    }

    {
        frustumTri[0].x = WORLD_TO_LOD_SECTOR(frustumPoints[0].x);
        frustumTri[0].y = WORLD_TO_LOD_SECTOR(frustumPoints[0].y);
        frustumTri[1].x = WORLD_TO_LOD_SECTOR(frustumPoints[1].x);
        frustumTri[1].y = WORLD_TO_LOD_SECTOR(frustumPoints[1].y);
        frustumTri[2].x = WORLD_TO_LOD_SECTOR(frustumPoints[2].x);
        frustumTri[2].y = WORLD_TO_LOD_SECTOR(frustumPoints[2].y);
        frustumTri[3].x = WORLD_TO_LOD_SECTOR(frustumPoints[3].x);
        frustumTri[3].y = WORLD_TO_LOD_SECTOR(frustumPoints[3].y);
        frustumTri[4].x = WORLD_TO_LOD_SECTOR(frustumPoints[4].x);
        frustumTri[4].y = WORLD_TO_LOD_SECTOR(frustumPoints[4].y);

        PORT_UPDATE(PORT_UPDATE_VIS_LOD_SECTORS, CWorldScan::ScanWorld(frustumTri, 5, ScanBigBuildingList));
    }
}

#ifdef PLATFORM_3DS
// Identify short-range non-LOD trees and double-sided foliage while excluding glass and lights.
static inline bool PortIsShortRangeNonLodFoliageImpl(const CEntity *pEntity, CBaseModelInfo *pModelInfo,
                                                     const CEntity *pLod, float baseLodDist)
{
    if (pLod != NULL || pEntity->m_nFlags.bIsBIGBuilding || baseLodDist > PORT_FLIGHT_FOLIAGE_MAX_LOD_DIST)
        return false;
    if (pModelInfo->GetDrawAdditive() || pModelInfo->GetDontWriteZBuffer())
        return false;
    if (!pModelInfo->GetDrawLast() && !pEntity->m_nFlags.bHasPreRenderEffects)
        return false;
    CAtomicModelInfo *pAtomic = pModelInfo->AsAtomicModelInfoPtr();
    if (pAtomic != NULL)
    {
        if (pAtomic->GetIsAnyTree())
            return true;
        if (pAtomic->GetIsCodeGlass() || pAtomic->GetIsArtistGlass() || pAtomic->GetIsTag() ||
            pAtomic->GetIsGarageDoor() || pAtomic->GetIsDisplayInWetOnly() || pAtomic->GetIsCrane())
            return false;
    }
    return pModelInfo->GetDrawLast() != 0 && !pModelInfo->GetIsBackFaceCulled();
}

bool CRenderer::PortIsShortRangeNonLodFoliage(const CEntity *pEntity, CBaseModelInfo *pModelInfo, const CEntity *pLod,
                                              float baseLodDist)
{
    return PortIsShortRangeNonLodFoliageImpl(pEntity, pModelInfo, pLod, baseLodDist);
}

float CRenderer::PortGetFlightFoliageAltScale()
{
    return gPortFlightFoliageAltScale;
}

float CRenderer::PortGetFlightFoliageFadeBlend()
{
    return gPortFlightFoliageFadeBlend;
}

void CRenderer::PortAddEntityToRenderList(CEntity *pEntity, CBaseModelInfo *pModelInfo, float dist)
{
    PORT_VIS_SCOPE(PORT_UPDATE_VIS_ADD);
    if (pModelInfo->GetHasBeenPreRendered())
        pModelInfo->SetHasBeenPreRendered(false);
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
    gPortVisAdded++;
#endif

    if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
    {
        if (pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE || gPortStaticView.visibleCount >= PORT_STATIC_VIEW_MAX_VISIBLE)
        {
            gPortStaticCaptureDirty = true;
        }
        else
        {
            const uint16_t idx = gPortStaticView.visibleCount++;
            gPortStaticView.visibleStatic[idx].entity = pEntity;
            gPortStaticView.visibleStatic[idx].modelInfo = pModelInfo;
            gPortStaticView.visibleStatic[idx].dist = dist;
            if (pEntity->m_nFlags.bDistanceFade)
                gPortStaticView.visibleFadeBits[idx >> 5] |= (1u << (idx & 31));
        }
    }

    if (pEntity->m_nFlags.bDistanceFade)
    {
        if (CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist))
            return;
        if (gPortStaticCapturing)
            gPortStaticCaptureDirty = true;
        // Drop flight-faded foliage cleanly on overflow instead of promoting it to opaque.
        if ((gPortFlightFoliageFadeBlend > 0.0f || gPortFlightFoliageAltScale < 1.0f) &&
            PortIsShortRangeNonLodFoliageImpl(pEntity, pModelInfo, pEntity->GetLod(),
                                              pModelInfo->GetLodDistanceUnscaled()))
            return;
    }
    else if (pEntity->m_nFlags.bDrawLast && CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist))
    {
        if (pEntity->m_nFlags.bDistanceFade)
            pEntity->m_nFlags.bDistanceFade = false;
        return;
    }

    if (pEntity->GetNumLodChildren() > 0 && !pEntity->m_nFlags.bUnderwater)
    {
        if (ms_nNoOfVisibleLods >= MAX_VISIBLE_LOD_PTRS)  // #5729: PC wrote past the list
        {
            if (gPortStaticCapturing)
                gPortStaticCaptureDirty = true;
            return;
        }
        ms_aVisibleLodPtrs[ms_nNoOfVisibleLods] = pEntity;
        ms_nNoOfVisibleLods++;
    }
    else
    {
        if (ms_nNoOfVisibleEntities >= MAX_VISIBLE_ENTITY_PTRS)  // #5729: PC wrote past the list
        {
            if (gPortStaticCapturing)
                gPortStaticCaptureDirty = true;
            return;
        }
        ms_aVisibleEntityPtrs[ms_nNoOfVisibleEntities] = pEntity;
        ms_nNoOfVisibleEntities++;
    }
}

void CRenderer::AddEntityToRenderList(CEntity *pEntity, float dist)
{
    PortAddEntityToRenderList(pEntity, CModelInfo::GetModelInfo(pEntity->GetModelIndex()), dist);
}
#else
void CRenderer::AddEntityToRenderList(CEntity *pEntity, float dist)
{
    PORT_VIS_SCOPE(PORT_UPDATE_VIS_ADD);
    CModelInfo::GetModelInfo(pEntity->GetModelIndex())->SetHasBeenPreRendered(false);
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
    gPortVisAdded++;
#endif

    if (pEntity->m_nFlags.bDistanceFade)
    {
        if (CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist))
            return;
    }
    else if (pEntity->m_nFlags.bDrawLast && CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist))
    {
        if (pEntity->m_nFlags.bDistanceFade)
            pEntity->m_nFlags.bDistanceFade = false;
        return;
    }

    if (pEntity->GetNumLodChildren() > 0 && !pEntity->m_nFlags.bUnderwater)
    {
        if (ms_nNoOfVisibleLods >= MAX_VISIBLE_LOD_PTRS)  // #5729: PC wrote past the list
            return;
        ms_aVisibleLodPtrs[ms_nNoOfVisibleLods] = pEntity;
        ms_nNoOfVisibleLods++;
    }
    else
    {
        if (ms_nNoOfVisibleEntities >= MAX_VISIBLE_ENTITY_PTRS)  // #5729: PC wrote past the list
            return;
        ms_aVisibleEntityPtrs[ms_nNoOfVisibleEntities] = pEntity;
        ms_nNoOfVisibleEntities++;
    }
}
#endif

#ifdef PLATFORM_3DS
enum PortScreenHint
{
    PORT_SCREEN_UNKNOWN,
    PORT_SCREEN_ON,
    PORT_SCREEN_OFF
};

// Shared map entity visibility path using squared distances and deferring sqrtf until needed.
CRenderer::VisibilityState CRenderer::PortSetupMapEntityVisibility(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                                                                   CEntity *pLod, float baseLodDist, float lodDist,
                                                                   float boundRadius, float distSq, float &inOutDist,
                                                                   bool &inOutHasDist, bool doStream, int screenHint)
{
    const bool bFlightFoliageActive = (gPortFlightFoliageFadeBlend > 0.0f || gPortFlightFoliageAltScale < 1.0f);
    const bool bShortFoliage =
        bFlightFoliageActive && PortIsShortRangeNonLodFoliageImpl(pEntity, pModelInfo, pLod, baseLodDist);
    if (bShortFoliage && PortFlightFoliageShouldCull((int)(gPortFlightFoliageAltScale * (float)MI_ALPHA_OPAQUE)))
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
        return CRenderer::ENTITY_INVISIBLE;
    }

    RwObject *pRwObject = pModelInfo->GetRwObject();
    float fadeDist = LOD_FADE_LENGTH;
    if (pLod == NULL && baseLodDist > 150.0f)
    {
        float capped = baseLodDist * TheCamera.LODDistMultiplier;
        if (capped > CRenderer::ms_fFarClipPlane)
            capped = CMaths::Min(capped, CRenderer::ms_fFarClipPlane + boundRadius);
        float lodDistUnscaled = CMaths::Min(baseLodDist, capped);
        if (lodDistUnscaled > 150.0f)
            fadeDist = (lodDistUnscaled * (1.0f / 15.0f)) + 10.0f;
    }

    if (CRenderer::ms_fFogDrawDist > 0.0f)
    {
        float fogDist = CRenderer::GetFogDrawDistance(pEntity, boundRadius);
        if (lodDist < fogDist)
            lodDist = fogDist;
        if (pEntity->m_nFlags.bIsProcObject)
            lodDist = CMaths::Min(lodDist, PROC_OBJECT_FADE_DIST);
    }

    if (bShortFoliage)
        fadeDist = PortFlightFoliageFadeWidth(fadeDist, lodDist, gPortFlightFoliageFadeBlend);

    const float innerLimit = lodDist + LOD_FADE_LENGTH - fadeDist;

    if (pRwObject == NULL)
    {
        gNeededNow = PortDistLessThan(distSq, inOutDist, inOutHasDist, innerLimit);
        if (pLod && pLod->GetNumLodChildren() > 1 && gNeededNow)
        {
            CRenderer::AddToLodRenderList(pEntity, PortEnsureDist(distSq, inOutDist, inOutHasDist));
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
            return CRenderer::ENTITY_STREAM_MODEL;
        }
    }
    else if (PortDistLessThan(distSq, inOutDist, inOutHasDist, innerLimit))
    {
        if (pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
            if (pEntity->GetRwObject() == NULL)
                return CRenderer::ENTITY_INVISIBLE;
        }
        if (!pEntity->m_nFlags.bIsVisible)
            return CRenderer::ENTITY_INVISIBLE;
        bool bOnScreen;
        if (screenHint == PORT_SCREEN_ON)
        {
            PortVisibilityOnScreen(true);
            bOnScreen = true;
        }
        else if (screenHint == PORT_SCREEN_OFF)
        {
            bOnScreen = false;
        }
        else
        {
            bOnScreen = pEntity->GetIsOnScreen();
        }
        if (bOnScreen)
        {
            if (!pEntity->IsEntityOccluded())
            {
                if (bShortFoliage && gPortFlightFoliageAltScale < 1.0f)
                {
                    const int foliageAlpha = PortFlightFoliageAlpha(0.0f, lodDist, fadeDist,
                                                                    gPortFlightFoliageAltScale, pModelInfo->GetAlpha());
                    if (PortFlightFoliageShouldCull(foliageAlpha))
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        return CRenderer::ENTITY_INVISIBLE;
                    }
                    if (!pEntity->m_nFlags.bDistanceFade)
                        pEntity->m_nFlags.bDistanceFade = true;
                }
                else if (pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE)
                {
                    if (!pEntity->m_nFlags.bDistanceFade)
                        pEntity->m_nFlags.bDistanceFade = true;
                }
                else if (pEntity->m_nFlags.bDistanceFade)
                {
                    pEntity->m_nFlags.bDistanceFade = false;
                }
                if (pLod)
                {
                    if (pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE)
                        PortAddLodChildRendered(pLod);
                    if (pLod->GetNumLodChildren() > 1)
                    {
                        CRenderer::AddToLodRenderList(pEntity, PortEnsureDist(distSq, inOutDist, inOutHasDist));
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                        return CRenderer::ENTITY_INVISIBLE;
                    }
                }
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                return CRenderer::ENTITY_VISIBLE;
            }
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
        }
        else
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
        }
        if (!pModelInfo->GetHasBeenPreRendered())
        {
            if (gPortStaticCapturing && pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE &&
                (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
            pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
        }
        if (pModelInfo->GetHasBeenPreRendered())
            pModelInfo->SetHasBeenPreRendered(false);
        return CRenderer::ENTITY_OFFSCREEN;
    }

    if (pEntity->m_nFlags.bDontStream)
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
        return CRenderer::ENTITY_INVISIBLE;
    }

    if (pRwObject && PortDistLessThan(distSq, inOutDist, inOutHasDist, lodDist + LOD_FADE_LENGTH))
    {
        if (pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
            if (pEntity->GetRwObject() == NULL)
                return CRenderer::ENTITY_INVISIBLE;
        }
        if (!pEntity->m_nFlags.bIsVisible)
            return CRenderer::ENTITY_INVISIBLE;
        bool bOnScreen;
        if (screenHint == PORT_SCREEN_ON)
        {
            PortVisibilityOnScreen(true);
            bOnScreen = true;
        }
        else if (screenHint == PORT_SCREEN_OFF)
        {
            bOnScreen = false;
        }
        else
        {
            bOnScreen = pEntity->GetIsOnScreen();
        }
        if (bOnScreen)
        {
            if (!pEntity->IsEntityOccluded())
            {
                const float fadeDistVal = PortEnsureDist(distSq, inOutDist, inOutHasDist);
                if (bShortFoliage)
                {
                    const int foliageAlpha = PortFlightFoliageAlpha(fadeDistVal, lodDist, fadeDist,
                                                                    gPortFlightFoliageAltScale, pModelInfo->GetAlpha());
                    if (PortFlightFoliageShouldCull(foliageAlpha))
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        return CRenderer::ENTITY_INVISIBLE;
                    }
                }
                if (!pEntity->m_nFlags.bDistanceFade)
                    pEntity->m_nFlags.bDistanceFade = true;
                if (pLod && pLod->GetNumLodChildren() > 1)
                {
                    CRenderer::AddToLodRenderList(pEntity, fadeDistVal);
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                    return CRenderer::ENTITY_INVISIBLE;
                }
                CRenderer::PortAddEntityToRenderList(pEntity, pModelInfo, fadeDistVal);
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                return CRenderer::ENTITY_INVISIBLE;
            }
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
        }
        else
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
        }
        if (!pModelInfo->GetHasBeenPreRendered())
        {
            if (gPortStaticCapturing && pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE &&
                (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
            pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
        }
        if (pModelInfo->GetHasBeenPreRendered())
            pModelInfo->SetHasBeenPreRendered(false);
        return CRenderer::ENTITY_INVISIBLE;
    }

    if (PortDistLessThan(distSq, inOutDist, inOutHasDist, lodDist + gPortVisFrameParams.streamMargin) && doStream &&
        pEntity->m_nFlags.bIsVisible)
    {
        if (pRwObject != NULL && pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
        }
        return CRenderer::ENTITY_STREAM_MODEL;
    }

    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
    return CRenderer::ENTITY_INVISIBLE;
}
#endif

// New (#5777): a traffic light's light is only registered while its pole is pre-rendered (CEntity::PreRender's
// DisplayActualLight), so it went out where the pole's draw range ended: the model's (CJ_TRAFFIC_LIGHT3 to 5's 60 m,
// trafficlight1's 64 m, MTraffic1 and 2's and vgsstriptlights1's 85 m) times TheCamera.LODDistMultiplier, 240-340 m at
// Draw Distance 4.0, or with DrawDistanceToFog where the thin pole is a few pixels in the fog (GetFogDrawDistance:
// 450-730 m on an 800 m far clip), short of its corona's range (CTrafficLights::GetCoronaRange: up to 1000 m). Past its
// draw range, a traffic light on screen and not occluded within its corona's range, whose model is loaded (for its 2d
// effects), shows its lights alone: CRenderer::PreRender calls DisplayActualLight for it, which registers its corona
// (dimmed by the fog, FogDims), its lit lens and its pool of light, each with its own range, without drawing the pole
#ifndef PLATFORM_3DS
void CRenderer::AddLightOnlyEntity(CEntity *pEntity, CBaseModelInfo *pModelInfo, float dist)
{
    if (!CTrafficLights::IsMITrafficLight(pEntity->GetModelIndex()) || !pEntity->m_nFlags.bIsVisible ||
        dist >= CTrafficLights::GetCoronaRange() || ms_nNoOfLightOnlyEntities >= MAX_LIGHT_ONLY_ENTITY_PTRS)
        return;
    if (pModelInfo->GetNum2dEffects() == 0 || !pEntity->GetIsOnScreen() || pEntity->IsEntityOccluded())
        return;
    ms_aLightOnlyEntityPtrs[ms_nNoOfLightOnlyEntities++] = pEntity;
}
#endif

CRenderer::VisibilityState CRenderer::SetupMapEntityVisibility(CEntity *pEntity, CBaseModelInfo *pModelInfo, float dist,
                                                               bool doStream)
{
    if (!pEntity->m_nFlags.bTunnelTransition)
    {
        if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
    }

#ifdef PLATFORM_3DS
    CEntity *pLod = pEntity->GetLod();
    float baseLodDist = pModelInfo->GetLodDistanceUnscaled();
    float lodDist = baseLodDist * TheCamera.LODDistMultiplier;
    float boundRadius = 0.0f;
    if (lodDist > ms_fFarClipPlane || ms_fFogDrawDist > 0.0f)
        boundRadius = pModelInfo->GetColModel().GetBoundRadius();
    if (lodDist > ms_fFarClipPlane)
        lodDist = CMaths::Min(lodDist, ms_fFarClipPlane + boundRadius);
    if (pLod == NULL && pEntity->m_nFlags.bIsBIGBuilding)
        lodDist *= ms_lowLodDistScale;
    float distCopy = dist;
    bool hasDist = true;
    return PortSetupMapEntityVisibility(pEntity, pModelInfo, pLod, baseLodDist, lodDist, boundRadius, dist * dist,
                                        distCopy, hasDist, doStream, PORT_SCREEN_UNKNOWN);
#else
    RwObject *pRwObject = pModelInfo->GetRwObject();
    CEntity *pLod = pEntity->GetLod();
    float fadeDist = LOD_FADE_LENGTH;
    float lodDist = pModelInfo->GetLodDistance();
    // Bound radii are non-negative, so skip loading collision bounds unless LOD exceeds far clip.
    if (lodDist > ms_fFarClipPlane)
        lodDist = CMaths::Min(lodDist, ms_fFarClipPlane + pModelInfo->GetColModel().GetBoundRadius());

    if (pLod == NULL)
    {
        float lodDistUnscaled = CMaths::Min(pModelInfo->GetLodDistanceUnscaled(), lodDist);
        if (lodDistUnscaled > 150.0f)
            fadeDist = (lodDistUnscaled * (1.0f / 15.0f)) + 10.0f;
        if (pEntity->m_nFlags.bIsBIGBuilding)
            lodDist *= ms_lowLodDistScale;
    }

    lodDist = GetMapEntityDrawDistance(pEntity, pModelInfo, lodDist);
    // #5782: with DrawDistanceToFog, a fade over FogFadePercent of the range
    fadeDist = GetMapEntityFadeLength(lodDist, fadeDist);

    if (pRwObject == NULL)
    {
        // #5782: not loaded, so it fades in once it is (FogFadeInMs)
        MarkEntityOutOfRange(pEntity);
        if (pLod && pLod->GetNumLodChildren() > 1 && dist + fadeDist - LOD_FADE_LENGTH < lodDist)
        {
            AddToLodRenderList(pEntity, dist);
            return ENTITY_STREAM_MODEL;
        }
    }
    else if (dist + fadeDist - LOD_FADE_LENGTH < lodDist)
    {
        if (pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (pEntity->GetRwObject() == NULL)
                return ENTITY_INVISIBLE;
        }
        if (!pEntity->m_nFlags.bIsVisible)
            return ENTITY_INVISIBLE;
        if (pEntity->GetIsOnScreen() && !pEntity->IsEntityOccluded())
        {
            // #5782: fading in (FogFadeInMs), it's drawn as while its model fades in: sorted, and its LOD stays
            UpdateEntityFadeIn(pEntity);
            NoteFarthestDrawn(pEntity, pModelInfo);  // #5781
            bool bOpaque = IsMapEntityOpaque(pEntity, pModelInfo);
            if (!bOpaque)
                pEntity->m_nFlags.bDistanceFade = true;
            else
                pEntity->m_nFlags.bDistanceFade = false;
            if (pLod)
            {
                if (bOpaque)
                    pLod->AddLodChildRendered();
                if (pLod->GetNumLodChildren() > 1)
                {
                    AddToLodRenderList(pEntity, dist);
                    return ENTITY_INVISIBLE;
                }
            }
            return ENTITY_VISIBLE;
        }
        else
        {
            if (!pModelInfo->GetHasBeenPreRendered())
                pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
            pModelInfo->SetHasBeenPreRendered(false);
            return ENTITY_OFFSCREEN;
        }
    }

    if (pEntity->m_nFlags.bDontStream)
        return ENTITY_INVISIBLE;

    if (pRwObject && dist - LOD_FADE_LENGTH < lodDist)
    {
        if (pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (pEntity->GetRwObject() == NULL)
                return ENTITY_INVISIBLE;
        }
        if (!pEntity->m_nFlags.bIsVisible)
            return ENTITY_INVISIBLE;
        else if (pEntity->GetIsOnScreen() && !pEntity->IsEntityOccluded())
        {
            UpdateEntityFadeIn(pEntity);  // #5782
            NoteFarthestDrawn(pEntity, pModelInfo);  // #5781
            pEntity->m_nFlags.bDistanceFade = true;
            if (pEntity->GetLod() && pEntity->GetLod()->GetNumLodChildren() > 1)
            {
                AddToLodRenderList(pEntity, dist);
                return ENTITY_INVISIBLE;
            }
            AddEntityToRenderList(pEntity, dist);
            return ENTITY_INVISIBLE;
        }
        else
        {
            if (!pModelInfo->GetHasBeenPreRendered())
                pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
            pModelInfo->SetHasBeenPreRendered(false);
            return ENTITY_INVISIBLE;
        }
    }

    // #5782: out of its range (or its model not loaded, above), so it fades in when it comes into it (FogFadeInMs)
    if (pRwObject)
    {
        MarkEntityOutOfRange(pEntity);
#ifndef PLATFORM_3DS
        AddLightOnlyEntity(pEntity, pModelInfo, dist);  // #5777
#endif
    }

    if (dist - (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f)) < lodDist && doStream && pEntity->m_nFlags.bIsVisible)
    {
        if (pEntity->GetRwObject() == NULL)
            pEntity->CreateRwObject();
        return ENTITY_STREAM_MODEL;
    }

    return ENTITY_INVISIBLE;
#endif
}

CRenderer::VisibilityState CRenderer::SetupEntityVisibility(CEntity *pEntity, float &dist)
{
    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
    CAtomicModelInfo *pAtomicModelInfo = pModelInfo->AsAtomicModelInfoPtr();
    int32 otherModel;
    bool doStream = true;
#ifdef PLATFORM_3DS
    gNeededNow = false;
#endif

    if (pEntity->GetIsTypeVehicle() && !pEntity->m_nFlags.bTunnelTransition)
    {
        if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
    }

    if (pAtomicModelInfo == NULL)
    {
        if (pModelInfo->GetModelType() != MI_TYPE_CLUMP && pModelInfo->GetModelType() != MI_TYPE_WEAPON)
        {
            if (FindPlayerVehicle() == pEntity)
            {
                if (gbFirstPersonRunThisFrame && CReplay::Mode != REPLAY_MODE_PLAYBACK)
                {
                    int32 lastCam = TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking;
                    if (FindPlayerVehicle()->GetBaseVehicleType() != VEHICLE_TYPE_BIKE ||
                        !((CBike *)FindPlayerVehicle())->m_nBikeFlags.bWheelieForCamera)
                    {
                        if (lastCam == LOOKING_FORWARD)
                            return ENTITY_OFFSCREEN;
                        if (pEntity->GetModelIndex() == MODEL_RHINO || pEntity->GetModelIndex() == MODEL_COACH ||
                            TheCamera.m_bInATunnelAndABigVehicle)
                            return ENTITY_OFFSCREEN;
                        if (lastCam == LOOKING_BEHIND &&
                            (((CVehicle *)pEntity)->pHandling->mFlags & MF_NO_1STPERSON_LOOKBEHIND))
                            return ENTITY_OFFSCREEN;
                        if (lastCam != LOOKING_BEHIND || ((CVehicle *)pEntity)->GetBaseVehicleType() != VEHICLE_TYPE_BOAT ||
                            pEntity->GetModelIndex() == MODEL_REEFER || pEntity->GetModelIndex() == MODEL_TROPIC ||
                            pEntity->GetModelIndex() == MODEL_PREDATOR || pEntity->GetModelIndex() == MODEL_SKIMMER)
                        {
                            m_pFirstPersonVehicle = pEntity;
                            return ENTITY_OFFSCREEN;
                        }
                    }
                }
            }

            if (pEntity->GetRwObject() == NULL)
                return ENTITY_INVISIBLE;
            if (!pEntity->m_nFlags.bIsVisible &&
                !(CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE && pEntity->GetModelIndex() == 0))
                return ENTITY_INVISIBLE;
            if (!pEntity->IsInCurrentArea() && pEntity->GetIsTypeVehicle())
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                return ENTITY_INVISIBLE;
            }
#ifdef PLATFORM_3DS
            if (!PortEntityOnScreen(pEntity))
#else
            if (!pEntity->GetIsOnScreen())
#endif
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                return ENTITY_OFFSCREEN;
            }
            if (pEntity->IsEntityOccluded())
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
                return ENTITY_OFFSCREEN;
            }
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
            if (pEntity->m_nFlags.bDrawLast)
            {
#ifdef PLATFORM_3DS
                if (pEntity->m_nFlags.bDistanceFade)
                    pEntity->m_nFlags.bDistanceFade = false;
#else
                pEntity->m_nFlags.bDistanceFade = false;
#endif
                AddEntityToRenderList(pEntity, (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude());
                return ENTITY_INVISIBLE;
            }
            return ENTITY_VISIBLE;
        }
    }
    else if (pModelInfo->GetModelType() == MI_TYPE_TIME)
    {
        CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
        otherModel = pTimeInfo->GetOtherTimeModel();
        if (!CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(), pTimeInfo->GetTimeOff()))
        {
            if (otherModel == -1 || CModelInfo::GetModelInfo(otherModel)->GetRwObject())
            {
                pEntity->DeleteRwObject();
                return ENTITY_INVISIBLE;
            }
#ifdef PLATFORM_3DS
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
#endif
            doStream = false;
        }
        else
        {
            if (otherModel != -1 && CModelInfo::GetModelInfo(otherModel)->GetRwObject())
                pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
        }
    }
    else if (pEntity->m_nFlags.bDontStream)
    {
        if (pEntity->GetRwObject() == NULL)
        {
#ifdef PLATFORM_3DS
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
#endif
            return ENTITY_INVISIBLE;
        }
        if (!pEntity->m_nFlags.bIsVisible &&
            !(CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE && pEntity->GetModelIndex() == 0))
            return ENTITY_INVISIBLE;
#ifdef PLATFORM_3DS
        if (!PortEntityOnScreen(pEntity))
#else
        if (!pEntity->GetIsOnScreen())
#endif
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
            return ENTITY_OFFSCREEN;
        }
        if (pEntity->IsEntityOccluded())
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
            return ENTITY_OFFSCREEN;
        }
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
        if (pEntity->m_nFlags.bDrawLast)
        {
#ifdef PLATFORM_3DS
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
#endif
            if (CVisibilityPlugins::InsertEntityIntoSortedList(
                    pEntity, (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude()))
            {
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
                gPortVisAdded++;
#endif
            }
#ifdef PLATFORM_3DS
            if (pEntity->m_nFlags.bDistanceFade)
                pEntity->m_nFlags.bDistanceFade = false;
#else
            pEntity->m_nFlags.bDistanceFade = false;
#endif
            return ENTITY_INVISIBLE;
        }
        return ENTITY_VISIBLE;
    }

    if (!pEntity->IsInCurrentArea())
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
        return ENTITY_INVISIBLE;
    }

    if (!pEntity->m_nFlags.bTunnelTransition)
    {
        if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
    }

    CVector distV;
    CEntity *pLod = pEntity->GetLod();
    if (pLod)
        distV = pLod->GetPosition();
    else
        distV = pEntity->GetPosition();
    distV -= ms_vecCameraPosition;

    float baseLodDist = pModelInfo->GetLodDistanceUnscaled();
    float rawLodDist = baseLodDist * TheCamera.LODDistMultiplier;
    float boundRadius = 0.0f;
    if (rawLodDist > ms_fFarClipPlane || ms_fFogDrawDist > 0.0f)
        boundRadius = pModelInfo->GetColModel().GetBoundRadius();
    float maxLodDist = rawLodDist;
    if (maxLodDist > ms_fFarClipPlane)
        maxLodDist = CMaths::Min(maxLodDist, ms_fFarClipPlane + boundRadius);
    if (pLod == NULL && pEntity->m_nFlags.bIsBIGBuilding)
        maxLodDist *= ms_lowLodDistScale;
    float maxDist = maxLodDist;
    if (!pEntity->m_nFlags.bDontStream)
    {
        if (doStream && pEntity->m_nFlags.bIsVisible)
        {
#ifdef PLATFORM_3DS
            maxDist += (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f)) + gStreamLead;
#else
            maxDist += (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f));
#endif
        }
        else if (pModelInfo->GetRwObject() != NULL)
        {
            maxDist += LOD_FADE_LENGTH;
        }
    }
    float distSq = distV.MagnitudeSqr();
    if (maxDist <= 0.0f || distSq >= (maxDist + 0.01f) * (maxDist + 0.01f))
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
        return ENTITY_INVISIBLE;
    }

#ifdef PLATFORM_3DS
    const bool bOnScreen = PortEntityOnScreen(pEntity);
    if (!bOnScreen)
    {
        if (pModelInfo->GetRwObject() == NULL && !(pLod && pLod->GetNumLodChildren() > 1))
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (pModelInfo->GetRwObject() != NULL && pEntity->GetRwObject() != NULL &&
            pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE && !pModelInfo->GetHasBeenPreRendered() &&
            !pEntity->m_nFlags.bHasPreRenderEffects && !CGlass::IsObjectGlass(pEntity))
        {
            float fadeRange = maxLodDist + LOD_FADE_LENGTH;
            if (distSq < fadeRange * fadeRange)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                return ENTITY_OFFSCREEN;
            }
        }
    }

    bool hasDist = false;
    if (distSq > ms_fSectorScanDist * ms_fSectorScanDist && ms_fSectorScanDist < rawLodDist)
    {
        dist = CMaths::Sqrt(distSq);
        hasDist = true;
        if (rawLodDist + LOD_FADE_LENGTH > dist)
            dist += rawLodDist - ms_fSectorScanDist;
    }

    VisibilityState rt = PortSetupMapEntityVisibility(pEntity, pModelInfo, pLod, baseLodDist, maxLodDist, boundRadius,
                                                      distSq, dist, hasDist, doStream,
                                                      bOnScreen ? PORT_SCREEN_ON : PORT_SCREEN_OFF);
    if (rt == ENTITY_STREAM_MODEL ||
        (rt == ENTITY_VISIBLE && (pEntity->m_nFlags.bDistanceFade || pEntity->m_nFlags.bDrawLast)))
        PortEnsureDist(distSq, dist, hasDist);
    return rt;
#else
    dist = CMaths::Sqrt(distSq);

    // An entity whose draw range goes past the near scan's edge fades out at the edge instead of being cut off there.
    // PC's edge is 300 m; #5729: the scan's own reach, ms_fSectorScanDist, which is 300 m up to a Draw Distance of 1.8
    if (dist > ms_fSectorScanDist)
    {
        if (ms_fSectorScanDist < rawLodDist && rawLodDist + LOD_FADE_LENGTH > dist)
            dist += rawLodDist - ms_fSectorScanDist;
    }

    return SetupMapEntityVisibility(pEntity, pModelInfo, dist, doStream);
#endif
}

CRenderer::VisibilityState CRenderer::SetupBigBuildingVisibility(CEntity *pEntity, float &dist)
{
    CLodAtomicModelInfo *pModelInfo = (CLodAtomicModelInfo *)CModelInfo::GetModelInfo(pEntity->GetModelIndex());
    int32 otherModel;
    bool doStream = true;

    if (!pEntity->IsInCurrentArea())
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
        return ENTITY_INVISIBLE;
    }

    if (pModelInfo->GetModelType() == MI_TYPE_TIME)
    {
        CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
        otherModel = pTimeInfo->GetOtherTimeModel();
        if (!CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(), pTimeInfo->GetTimeOff()))
        {
            if (otherModel == -1 || CModelInfo::GetModelInfo(otherModel)->GetRwObject())
            {
                pEntity->DeleteRwObject();
                return ENTITY_INVISIBLE;
            }
#ifdef PLATFORM_3DS
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
#endif
            doStream = false;
        }
        else
        {
            if (otherModel != -1 && CModelInfo::GetModelInfo(otherModel)->GetRwObject())
                pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
        }
    }
    else if (pModelInfo->GetModelType() == MI_TYPE_VEHICLE)
    {
#ifdef PLATFORM_3DS
        if (!(pEntity->GetRwObject() != NULL && pEntity->m_nFlags.bIsVisible && PortEntityOnScreen(pEntity)))
#else
        if (!pEntity->IsVisible())
#endif
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (pEntity->IsEntityOccluded())
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
            return ENTITY_INVISIBLE;
        }
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
        return ENTITY_VISIBLE;
    }

    CEntity *pLod = pEntity->GetLod();
    if (pEntity->HasLodChildBeenRendered())
    {
        CVector distV = pLod ? pLod->GetPosition() : pEntity->GetPosition();
        distV -= ms_vecCameraPosition;
        dist = distV.Magnitude();
        if (pLod)
        {
#ifdef PLATFORM_3DS
            PortAddLodChildRendered(pLod);
#else
            pLod->AddLodChildRendered();
#endif
        }
        if (pEntity->GetNumLodChildren() > 1)
            AddToLodRenderList(pEntity, dist);
        else
        {
#ifdef PLATFORM_3DS
            PortResetLodRenderedCounter(pEntity);
#else
            pEntity->ResetLodRenderedCounter();
#endif
        }
#ifdef PLATFORM_3DS
        if (pModelInfo->GetRwObject() != NULL && pEntity->GetRwObject() == NULL)
        {
            pEntity->CreateRwObject();
            if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
        }
#else
        if (pEntity->GetRwObject() == NULL)
            pEntity->CreateRwObject();
#endif
        return ENTITY_STREAM_MODEL;
    }

    if (!pEntity->m_nFlags.bTunnelTransition)
    {
        if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
        if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            return ENTITY_INVISIBLE;
        }
    }

    CVector distV = pLod ? pLod->GetPosition() : pEntity->GetPosition();
    distV -= ms_vecCameraPosition;

    float baseLodDist = pModelInfo->GetLodDistanceUnscaled();
    float rawLodDist = baseLodDist * TheCamera.LODDistMultiplier;
    float boundRadius = 0.0f;
    if (rawLodDist > ms_fFarClipPlane || ms_fFogDrawDist > 0.0f)
        boundRadius = pModelInfo->GetColModel().GetBoundRadius();
    float maxLodDist = rawLodDist;
    if (maxLodDist > ms_fFarClipPlane)
        maxLodDist = CMaths::Min(maxLodDist, ms_fFarClipPlane + boundRadius);
    if (pLod == NULL && pEntity->m_nFlags.bIsBIGBuilding)
        maxLodDist *= ms_lowLodDistScale;
    float maxDist = maxLodDist;
    if (!pEntity->m_nFlags.bDontStream)
    {
        if (doStream && pEntity->m_nFlags.bIsVisible)
        {
#ifdef PLATFORM_3DS
            maxDist += (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f)) + gStreamLead;
#else
            maxDist += (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f));
#endif
        }
        else if (pModelInfo->GetRwObject() != NULL)
        {
            maxDist += LOD_FADE_LENGTH;
        }
    }
    float distSq = distV.MagnitudeSqr();
    if (maxDist <= 0.0f || distSq >= (maxDist + 0.01f) * (maxDist + 0.01f))
    {
        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
        return ENTITY_INVISIBLE;
    }

#ifdef PLATFORM_3DS
    const bool bOnScreen = PortEntityOnScreen(pEntity);
    if (!bOnScreen)
    {
        if (pModelInfo->GetRwObject() == NULL && !(pLod && pLod->GetNumLodChildren() > 1))
        {
            if (pEntity->m_nFlags.bDontStream || !doStream || !pEntity->m_nFlags.bIsVisible)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                return ENTITY_INVISIBLE;
            }
        }
        else if (pModelInfo->GetRwObject() != NULL && pEntity->GetRwObject() != NULL &&
                 pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE && !pModelInfo->GetHasBeenPreRendered())
        {
            float fadeRange = maxLodDist + LOD_FADE_LENGTH;
            if (distSq < fadeRange * fadeRange)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                return ENTITY_OFFSCREEN;
            }
        }
    }

    bool hasDist = false;
    VisibilityState rt = PortSetupMapEntityVisibility(pEntity, pModelInfo, pLod, baseLodDist, maxLodDist, boundRadius,
                                                      distSq, dist, hasDist, doStream,
                                                      bOnScreen ? PORT_SCREEN_ON : PORT_SCREEN_OFF);
    if (rt == ENTITY_VISIBLE && pEntity->GetNumLodChildren() > 1)
    {
        if (pLod && pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE)
            PortAddLodChildRendered(pLod);
        AddToLodRenderList(pEntity, PortEnsureDist(distSq, dist, hasDist));
        return ENTITY_INVISIBLE;
    }
    if (rt == ENTITY_STREAM_MODEL ||
        (rt == ENTITY_VISIBLE && (pEntity->m_nFlags.bDistanceFade || pEntity->m_nFlags.bDrawLast)))
        PortEnsureDist(distSq, dist, hasDist);
    return rt;
#else
    dist = CMaths::Sqrt(distSq);

    VisibilityState rt = SetupMapEntityVisibility(pEntity, pModelInfo, dist, doStream);
    if (rt == ENTITY_VISIBLE && pEntity->GetNumLodChildren() > 1)
    {
        if (pLod && IsMapEntityOpaque(pEntity, pModelInfo))  // #5782: its fade in's alpha too
            pLod->AddLodChildRendered();
        AddToLodRenderList(pEntity, dist);
        return ENTITY_INVISIBLE;
    }
    return rt;
#endif
}

// libGTASA inlines this everywhere; its abstract DIE is flat, pSector declared first (1973) and pRSector next (1974),
// with GetRepeatSector inlined from 1976 and GetSector from 1989, inside the test's arm (1986:18, body rows 1990:16 one
// tab deeper). An r15c splice of this form into Android's file gives the same scopes and depths. ppPtrList's line is
// 1980; whether it is initialised there has no row
void CRenderer::ConstructPtrList(Int32 BlockX, Int32 BlockY)
{
    CSector *pSector;
    CRepeatSector *pRSector;

    pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);

    CPtrList **ppPtrList = (CPtrList **)PC_Scratch;

    if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_SECTORS_X && BlockY < NUM_SECTORS_Y)
    {
        pSector = &CWorld::GetSector(BlockX, BlockY);
        ppPtrList[0] = &pSector->GetOverlapBuildingPtrList();
        ppPtrList[1] = &pRSector->GetOverlapObjectPtrList();
        ppPtrList[2] = &pRSector->GetOverlapVehiclePtrList();
        ppPtrList[3] = &pRSector->GetOverlapPedPtrList();
        ppPtrList[4] = &pSector->GetOverlapDummyPtrList();
    }
    else
    {
        ppPtrList[0] = NULL;
        ppPtrList[1] = &pRSector->GetOverlapObjectPtrList();
        ppPtrList[2] = &pRSector->GetOverlapVehiclePtrList();
        ppPtrList[3] = &pRSector->GetOverlapPedPtrList();
        ppPtrList[4] = NULL;
    }
}

// Streaming ahead of a moving camera (#5721, #5705): sa.ini's [Game] StreamingLookAheadMs, how far ahead in time, 0 to
// 5000 (UserSettings.cpp's NamedKeys has the same default); 0 is PC's. Read once
#ifdef PLATFORM_3DS
#define STREAMING_LOOK_AHEAD_MS 0
#else
#define STREAMING_LOOK_AHEAD_MS 2000
#endif
static int32 ChosenLookAhead = -1;

static int32 GetLookAheadMs()
{
    if (ChosenLookAhead < 0)
    {
        // UserSettingsGetNamed checks the value (UserSettings.cpp's NamedKeys) and says on stderr when it can't take one
        char value[16];
        ChosenLookAhead = UserSettingsGetNamed("StreamingLookAheadMs", value, sizeof(value)) ? atoi(value)
                                                                                                : STREAMING_LOOK_AHEAD_MS;
    }
    return ChosenLookAhead;
}

// the point RequestModelsAhead scans round: where the camera will be (real name unknown: ours, #5721)
static CVector gvecAheadPosn;

// RequestModelsAhead's sector callback: as ScanSectorList_RequestModels, but for the map's entities within their draw
// range of the camera's place ahead, whose models aren't loaded, with streaming's own tests (StreamingDontDelete,
// DontStream, visible, the time of day: AddModelsToRequestList's ProcessEntitiesInSectorList). Real name unknown
static void ScanPtrList_RequestModelsAhead(CPtrList &ptrList)
{
    for (CPtrNode *pNode = ptrList.GetHeadPtr(); pNode; pNode = pNode->GetNextPtr())
    {
        CEntity *pEntity = (CEntity *)pNode->GetPtr();
        if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
            continue;
        pEntity->SetScanCode(CWorld::GetCurrentScanCode());
        if (CStreaming::HasModelLoaded(pEntity->GetModelIndex()) || pEntity->m_nFlags.bStreamingDontDelete ||
            pEntity->m_nFlags.bDontStream || !pEntity->m_nFlags.bIsVisible)
            continue;
        if (CRenderer::ShouldModelBeStreamed(pEntity, gvecAheadPosn, CRenderer::ms_fSectorScanDist))
            CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
    }
}

static void ScanSectorList_RequestModelsAhead(Int32 BlockX, Int32 BlockY)
{
    if (BlockX < 0 || BlockY < 0 || BlockX >= NUM_SECTORS_X || BlockY >= NUM_SECTORS_Y)
        return;
    CSector *pSector = &CWorld::GetSector(BlockX, BlockY);
    CRepeatSector *pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);
    ScanPtrList_RequestModelsAhead(pSector->GetOverlapBuildingPtrList());
    ScanPtrList_RequestModelsAhead(pSector->GetOverlapDummyPtrList());
    ScanPtrList_RequestModelsAhead(pRSector->GetOverlapObjectPtrList());
}

// New (#5721, #5705): PC asks for a model only once its entity is on screen in a sector ScanWorld scans (within 300 m
// of the camera, SECTOR_SCAN_DIST) and within 50 m of its draw range, so moving fast, a model was asked for a fraction
// of a second before it was drawn, and one with a draw range over 300 m not before it was due. This also asks for the
// models in view of where the camera will be StreamingLookAheadMs from now at its current speed: ScanWorld's sector
// triangle moved there, for entities within their draw range of that place. The speed is the camera's own (any
// vehicle, a cutscene's or a script's camera), from its movement over game time, smoothed, and taken as 0 after a
// jump (a cut or a teleport). Off (0), or standing, it does nothing, as PC
void CRenderer::RequestModelsAhead()
{
    static CVector lastPosn;
    static uint32 lastTime;
    static CVector velocity;
    CVector posn = TheCamera.GetPosition();
    uint32 time = CTimer::GetTimeInMilliseconds();
    uint32 elapsed = time - lastTime;
    int32 lookAhead = GetLookAheadMs();

    if (elapsed > 0 && elapsed < 1000)
    {
        CVector moved = (posn - lastPosn) / (elapsed / 1000.0f);
        // over 300 m/s is a cut or a teleport, not movement: the speed starts again from it
        if (moved.MagnitudeSqr() > 300.0f * 300.0f)
            velocity = CVector(0.0f, 0.0f, 0.0f);
        else
        {
            // about a quarter of a second's smoothing, at any frame rate
            float blend = CMaths::Min(1.0f, elapsed / 250.0f);
            velocity = velocity * (1.0f - blend) + moved * blend;
        }
    }
    else if (elapsed != 0)
        velocity = CVector(0.0f, 0.0f, 0.0f);
    lastPosn = posn;
    lastTime = time;

    if (lookAhead == 0 || CStreaming::IsStreamingDisabled() || CGame::currArea != AREA_MAIN_MAP)
        return;
    CVector ahead = velocity * (lookAhead / 1000.0f);
    // under 10 m ahead, what ScanWorld asks for already covers it
    if (ahead.MagnitudeSqr() < 10.0f * 10.0f)
        return;
    gvecAheadPosn = posn + ahead;

    // ScanWorld's triangle (the camera, then its frustum's four far corners at its near scan's reach), moved ahead
    const RwV2d *pVw = RwCameraGetViewWindow(TheCamera.m_pRwCamera);
    const float reach = ms_fSectorScanDist;  // #5729: SECTOR_SCAN_DIST up to a Draw Distance of 1.8
    RwV3d points[5] = {
        {0.0f, 0.0f, 0.0f},
        {-pVw->x * reach, pVw->y * reach, reach},
        {pVw->x * reach, pVw->y * reach, reach},
        {pVw->x * reach, -pVw->y * reach, reach},
        {-pVw->x * reach, -pVw->y * reach, reach},
    };
    RwV3dTransformPoints(points, points, 5, RwFrameGetMatrix(RwCameraGetFrame(TheCamera.m_pRwCamera)));
    RwV2d tri[5];
    for (int32 i = 0; i < 5; i++)
    {
        tri[i].x = WORLD_TO_SECTOR(points[i].x + ahead.x);
        tri[i].y = WORLD_TO_SECTOR(points[i].y + ahead.y);
    }
    CWorld::AdvanceCurrentScanCode();
    CWorldScan::ScanWorld(tri, 5, ScanSectorList_RequestModelsAhead);
}

// Streaming while flying high (#5704): sa.ini's [Game] SkyStreaming, 1 (none or one it can't read) or 0. Read once
static int32 ChosenSkyStreaming = -1;

static bool GetSkyStreaming()
{
    if (ChosenSkyStreaming < 0)
    {
        // UserSettingsGetNamed checks the value (UserSettings.cpp's NamedKeys) and says on stderr when it can't take one
        char value[16];
#ifdef PLATFORM_3DS
        ChosenSkyStreaming = UserSettingsGetNamed("SkyStreaming", value, sizeof(value)) ? atoi(value) : 0;
#else
        ChosenSkyStreaming = UserSettingsGetNamed("SkyStreaming", value, sizeof(value)) ? atoi(value) : 1;
#endif
    }
    return ChosenSkyStreaming != 0;
}

#ifdef PLATFORM_3DS
struct PortVisPass
{
    uint16_t ei;
    uint8_t origIdx;
    uint8_t fastRes;
    float lodDist;
    float distSq;
};

struct PortRendererAccess : public CRenderer
{
    static inline void RecordOffscreenFx(CEntity *pEntity, float distLimit)
    {
        const float diffX = ms_vecCameraPosition.x - pEntity->GetPosition().x;
        if (diffX > -distLimit && diffX < distLimit)
        {
            const float diffY = ms_vecCameraPosition.y - pEntity->GetPosition().y;
            if (diffY > -distLimit && diffY < distLimit)
            {
                if (ms_nNoOfInVisibleEntities < MAX_INVISIBLE_ENTITY_PTRS - 1)
                {
                    ms_aInVisibleEntityPtrs[ms_nNoOfInVisibleEntities++] = pEntity;
                    PortRecordStaticOffscreenFx(pEntity);
                }
                else if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                {
                    gPortStaticCaptureDirty = true;
                }
            }
        }
    }

    static void HandleNearCachedHit(const PortVisHotSphere &hs, const PortVisHotDist &hd, const PortVisMeta &m,
                                    PortVisFastResult fastRes, float cachedLodDist, float cachedDistSq,
                                    bool bPrioritySector, bool bRequestOnScreen, UInt16 nScanCode)
    {
        CEntity *pEntity = (CEntity *)m.entity;
        const uint16_t flags = m.Flags();
        if (!(flags & PORT_VIS_FLAG_SINGLE_SECTOR) && !PortSeenSetTryInsert(pEntity, nScanCode))
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
            return;
        }

        if (fastRes == PORT_VIS_FAST_TIME_OUT_OF_RANGE)
        {
            if (pEntity->GetRwObject() != NULL)
            {
                pEntity->DeleteRwObject();
                if (gPortStaticCapturing)
                    gPortStaticCaptureDirty = true;
            }
            return;
        }

        if (pEntity->m_nFlags.bOffscreen)
            pEntity->m_nFlags.bOffscreen = false;
        CEntity::PortSeedBoundSphere(pEntity, CVector(hs.cx, hs.cy, hs.cz), hs.r);
        PortVisibilityTest(true);
        PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_DECISIONS);

        const bool bKnownOnScreen = (fastRes == PORT_VIS_FAST_PASS_ON_SCREEN);
        CBaseModelInfo *pModelInfo = (CBaseModelInfo *)m.modelInfo;
        float distance = 0.0f;
        bool hasDist = false;
        VisibilityState visState;

        if (bKnownOnScreen)
        {
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, {
                gNeededNow = false;
                if (cachedDistSq > ms_fSectorScanDist * ms_fSectorScanDist)
                {
                    const float rawLodDist = hd.baseLodDist * gPortVisFrameParams.lodDistMult;
                    if (ms_fSectorScanDist < rawLodDist)
                    {
                        distance = CMaths::Sqrt(cachedDistSq);
                        hasDist = true;
                        if (rawLodDist + LOD_FADE_LENGTH > distance)
                            distance += rawLodDist - ms_fSectorScanDist;
                    }
                }
                visState = PortSetupMapEntityVisibility(pEntity, pModelInfo, (CEntity *)m.lod, hd.baseLodDist,
                                                        cachedLodDist, hs.r, cachedDistSq, distance, hasDist, true,
                                                        PORT_SCREEN_ON);
            });
        }
        else
        {
            hasDist = true;
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, visState = SetupEntityVisibility(pEntity, distance));
        }
        PortVisibilityTest(false);

        switch (visState)
        {
        case ENTITY_STREAM_MODEL:
            if (!gPortVisFrameParams.streamingDisabled && (bKnownOnScreen || PortEntityOnScreen(pEntity)) &&
                bRequestOnScreen)
            {
                bool bPriorityEntity = false;
                bool bSetPriority = false;
                bool bNeededNowHit = false;
                const bool bLoaded = CStreaming::HasModelLoaded(pEntity->GetModelIndex());
                if (bLoaded)
                {
                    bPriorityEntity = bPrioritySector;
                }
                else if (bPrioritySector || gNeededNow)
                {
                    if (!pEntity->IsEntityOccluded())
                    {
                        if (bPrioritySector)
                        {
                            bPriorityEntity = true;
                            bSetPriority = true;
                            m_loadingPriority = true;
                        }
                        if (gNeededNow)
                        {
                            bNeededNowHit = true;
                            PortStreamMissingInView();
                        }
                    }
                }
                const float reqDist = PortEnsureDist(cachedDistSq, distance, hasDist);
                const bool bWasUnloaded = (!bLoaded || pModelInfo->GetRwObject() == NULL);
                const uint8_t sflags = (uint8_t)((bWasUnloaded ? PORT_STATIC_STREAM_WAS_UNLOADED : 0u) |
                                                 (bSetPriority ? PORT_STATIC_STREAM_SET_PRIORITY : 0u) |
                                                 (bNeededNowHit ? PORT_STATIC_STREAM_NEEDED_NOW : 0u) |
                                                 (bPriorityEntity ? PORT_STATIC_STREAM_PRIORITY_ENTITY : 0u));
                PortRecordStaticStream(pEntity, pModelInfo, reqDist, sflags);
                if (bPriorityEntity || !m_loadingPriority || CStreaming::GetNumberModelsRequested() < 1)
                    PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                  CStreaming::RequestModelInView(pEntity->GetModelIndex(), reqDist));
            }
            break;
        case ENTITY_VISIBLE:
            if (pEntity->m_nFlags.bDistanceFade || pEntity->m_nFlags.bDrawLast)
                PortEnsureDist(cachedDistSq, distance, hasDist);
            PortAddEntityToRenderList(pEntity, pModelInfo, distance);
            break;
        case ENTITY_OFFSCREEN:
            if (!pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = true;
            if (pEntity->m_nFlags.bHasPreRenderEffects)
                RecordOffscreenFx(pEntity, 30.0f);
            break;
        default:
            break;
        }
        PORT_VIS_DECISION_END();
        CEntity::PortDecisionEnd();
    }

    static void ScanCachedNearList(const PortVisSectorSlot *pSlot, const PortVisHotDist *pHotDist,
                                   const PortVisHotSphere *pHotSphere, const PortVisMeta *pMeta,
                                   const uint8_t *pOrigIdx, bool bPrioritySector, bool bRequestOnScreen,
                                   UInt16 nScanCode, unsigned &nodes)
    {
        if (pSlot == NULL)
            return;
        const uint16_t count = pSlot->count;
        const uint16_t normalCount = pSlot->normalCount;
        nodes += count;

        if (normalCount == count)
        {
            if (gPortVisFrameParams.currArea != 0 || !gPortVisFrameParams.renderOutsideTunnels)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                return;
            }
            if (PortVisNormalPartitionOutOfRange(*pSlot, gPortVisFrameParams, false))
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                return;
            }
            uint8_t frustumMask = 0u;
            const PortVisFrustumClass frustumClass = gPortFrameFrustum.ClassifyAABB(*pSlot, frustumMask);
            if (frustumClass == PORT_VIS_FRUSTUM_OUTSIDE)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                return;
            }
            if (frustumClass == PORT_VIS_FRUSTUM_ALL_INSIDE)
            {
                for (uint16_t ei = 0; ei < normalCount; ei++)
                {
                    if (ei + 4 < normalCount)
                        __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                    float cachedLodDist = 0.0f;
                    float cachedDistSq = 0.0f;
                    const PortVisFastResult fastRes = PortVisScreenNearHotInside(
                        pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, cachedLodDist, cachedDistSq);
                    if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        continue;
                    }
                    HandleNearCachedHit(pHotSphere[ei], pHotDist[ei], pMeta[ei], fastRes, cachedLodDist, cachedDistSq,
                                        bPrioritySector, bRequestOnScreen, nScanCode);
                }
                return;
            }
            const PortMaskedFrustumPred maskedPred = {&gPortFrameFrustum.main, frustumMask};
            for (uint16_t ei = 0; ei < normalCount; ei++)
            {
                if (ei + 4 < normalCount)
                    __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                float cachedLodDist = 0.0f;
                float cachedDistSq = 0.0f;
                const PortVisFastResult fastRes =
                    gPortFrameFrustum.hasMirror
                        ? PortVisScreenNearHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, gPortFrameFrustum,
                                               cachedLodDist, cachedDistSq)
                        : PortVisScreenNearHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, maskedPred,
                                               cachedLodDist, cachedDistSq);
                if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                {
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                    continue;
                }
                if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
                {
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                    continue;
                }
                HandleNearCachedHit(pHotSphere[ei], pHotDist[ei], pMeta[ei], fastRes, cachedLodDist, cachedDistSq,
                                    bPrioritySector, bRequestOnScreen, nScanCode);
            }
            return;
        }

        PortVisPass hotPass[PORT_VIS_MAX_PARTITION_COUNT];
        uint16_t hotPassCount = 0;
        if (normalCount > 0)
        {
            uint8_t frustumMask = 0u;
            PortVisFrustumClass frustumClass = PORT_VIS_FRUSTUM_STRADDLED;
            if (gPortVisFrameParams.currArea != 0 || !gPortVisFrameParams.renderOutsideTunnels)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            }
            else if (PortVisNormalPartitionOutOfRange(*pSlot, gPortVisFrameParams, false))
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
            }
            else if ((frustumClass = gPortFrameFrustum.ClassifyAABB(*pSlot, frustumMask)) == PORT_VIS_FRUSTUM_OUTSIDE)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
            }
            else if (frustumClass == PORT_VIS_FRUSTUM_ALL_INSIDE)
            {
                for (uint16_t ei = 0; ei < normalCount; ei++)
                {
                    if (ei + 4 < normalCount)
                        __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                    float cachedLodDist = 0.0f;
                    float cachedDistSq = 0.0f;
                    const PortVisFastResult fastRes = PortVisScreenNearHotInside(
                        pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, cachedLodDist, cachedDistSq);
                    if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        continue;
                    }
                    PortVisPass &dst = hotPass[hotPassCount++];
                    dst.ei = ei;
                    dst.origIdx = pOrigIdx[ei];
                    dst.fastRes = (uint8_t)fastRes;
                    dst.lodDist = cachedLodDist;
                    dst.distSq = cachedDistSq;
                }
            }
            else
            {
                const PortMaskedFrustumPred maskedPred = {&gPortFrameFrustum.main, frustumMask};
                for (uint16_t ei = 0; ei < normalCount; ei++)
                {
                    if (ei + 4 < normalCount)
                        __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                    float cachedLodDist = 0.0f;
                    float cachedDistSq = 0.0f;
                    const PortVisFastResult fastRes =
                        gPortFrameFrustum.hasMirror
                            ? PortVisScreenNearHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, gPortFrameFrustum,
                                                   cachedLodDist, cachedDistSq)
                            : PortVisScreenNearHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, maskedPred,
                                                   cachedLodDist, cachedDistSq);
                    if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        continue;
                    }
                    if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                        continue;
                    }
                    PortVisPass &dst = hotPass[hotPassCount++];
                    dst.ei = ei;
                    dst.origIdx = pOrigIdx[ei];
                    dst.fastRes = (uint8_t)fastRes;
                    dst.lodDist = cachedLodDist;
                    dst.distSq = cachedDistSq;
                }
            }
        }

        uint16_t hi = 0;
        for (uint16_t si = normalCount; si < count; si++)
        {
            if (si + 4 < count)
                __builtin_prefetch(&pHotDist[si + 4], 0, 0);
            if (si + 2 < count)
                __builtin_prefetch(&pMeta[si + 2], 0, 0);
            const PortVisMeta &m = pMeta[si];
            if (!(m.Flags() & PORT_VIS_FLAG_SINGLE_SECTOR) && gPortVisSeenEntity.Contains(m.entity))
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            float cachedLodDist = 0.0f;
            float cachedDistSq = 0.0f;
            const PortVisFastResult fastRes =
                PortVisScreenNearEntry(pHotDist[si], pHotSphere[si], m, gPortVisFrameParams, gPortFrameFrustum,
                                       cachedLodDist, cachedDistSq);
            if (fastRes == PORT_VIS_FAST_REJECT_AREA_TUNNEL)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                continue;
            }
            if (fastRes == PORT_VIS_FAST_REJECT_DIST)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                continue;
            }
            if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                continue;
            }
            if (hi < hotPassCount)
            {
                const uint8_t slowOrig = pOrigIdx[si];
                while (hi < hotPassCount && hotPass[hi].origIdx < slowOrig)
                {
                    const PortVisPass &hp = hotPass[hi++];
                    HandleNearCachedHit(pHotSphere[hp.ei], pHotDist[hp.ei], pMeta[hp.ei], (PortVisFastResult)hp.fastRes,
                                        hp.lodDist, hp.distSq, bPrioritySector, bRequestOnScreen, nScanCode);
                }
            }
            HandleNearCachedHit(pHotSphere[si], pHotDist[si], m, fastRes, cachedLodDist, cachedDistSq, bPrioritySector,
                                bRequestOnScreen, nScanCode);
        }

        while (hi < hotPassCount)
        {
            const PortVisPass &hp = hotPass[hi++];
            HandleNearCachedHit(pHotSphere[hp.ei], pHotDist[hp.ei], pMeta[hp.ei], (PortVisFastResult)hp.fastRes,
                                hp.lodDist, hp.distSq, bPrioritySector, bRequestOnScreen, nScanCode);
        }
    }

    static void ScanDynamicObjectList(CPtrList &list, bool bPrioritySector, bool bRequestOnScreen, UInt16 nScanCode,
                                      unsigned &nodes)
    {
        CPtrNode *pNode = list.GetHeadPtr();
        while (pNode)
        {
            CEntity *pEntity = (CEntity *)pNode->GetPtr();
            pNode = pNode->GetNextPtr();
            if (pNode)
                __builtin_prefetch(pNode->GetPtr(), 0, 0);
            nodes++;

            if (pEntity->GetScanCode() == nScanCode)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            pEntity->SetScanCode(nScanCode);
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;

            float distance = 0.0f;
            VisibilityState visState;
            CEntity::PortDecisionBegin();
            PortVisibilityTest(true);
            PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_DECISIONS);
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, visState = SetupEntityVisibility(pEntity, distance));
            PortVisibilityTest(false);

            switch (visState)
            {
            case ENTITY_STREAM_MODEL:
                if (!gPortVisFrameParams.streamingDisabled && PortEntityOnScreen(pEntity) && bRequestOnScreen)
                {
                    bool bPriorityEntity = false;
                    if (CStreaming::HasModelLoaded(pEntity->GetModelIndex()))
                        bPriorityEntity = bPrioritySector;
                    else if (bPrioritySector || gNeededNow)
                    {
                        if (!pEntity->IsEntityOccluded())
                        {
                            if (bPrioritySector)
                            {
                                bPriorityEntity = true;
                                m_loadingPriority = true;
                            }
                            if (gNeededNow)
                                PortStreamMissingInView();
                        }
                    }
                    if (bPriorityEntity || !m_loadingPriority || CStreaming::GetNumberModelsRequested() < 1)
                        PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                      CStreaming::RequestModelInView(pEntity->GetModelIndex(), distance));
                }
                break;
            case ENTITY_VISIBLE:
                AddEntityToRenderList(pEntity, distance);
                break;
            case ENTITY_INVISIBLE:
                if (!CGlass::IsObjectGlass(pEntity))
                    break;
            case ENTITY_OFFSCREEN:
                if (!pEntity->m_nFlags.bOffscreen)
                    pEntity->m_nFlags.bOffscreen = true;
                if (pEntity->m_nFlags.bHasPreRenderEffects)
                    RecordOffscreenFx(pEntity, 30.0f);
                break;
            }
            PORT_VIS_DECISION_END();
            CEntity::PortDecisionEnd();
        }
    }

    // Inline vehicle visibility path skipping redundant CModelInfo lookup and virtual calls.
    static void ScanDynamicVehicleList(CPtrList &list, UInt16 nScanCode, unsigned &nodes)
    {
        CPtrNode *pNode = list.GetHeadPtr();
        while (pNode)
        {
            CEntity *pEntity = (CEntity *)pNode->GetPtr();
            pNode = pNode->GetNextPtr();
            if (pNode)
                __builtin_prefetch(pNode->GetPtr(), 0, 0);
            nodes++;

            if (pEntity->GetScanCode() == nScanCode)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            pEntity->SetScanCode(nScanCode);
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;

            CEntity::PortDecisionBegin();
            PortVisibilityTest(true);
            PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_DECISIONS);

            VisibilityState visState = ENTITY_INVISIBLE;
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, {
                bool bTunnelReject = false;
                if (!pEntity->m_nFlags.bTunnelTransition)
                {
                    if ((!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel) ||
                        (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel))
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                        bTunnelReject = true;
                    }
                }
                if (!bTunnelReject)
                {
                    bool bFirstPersonSkip = false;
                    if (gbFirstPersonRunThisFrame && CReplay::Mode != REPLAY_MODE_PLAYBACK &&
                        FindPlayerVehicle() == pEntity)
                    {
                        const int32 lastCam = TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking;
                        if (FindPlayerVehicle()->GetBaseVehicleType() != VEHICLE_TYPE_BIKE ||
                            !((CBike *)FindPlayerVehicle())->m_nBikeFlags.bWheelieForCamera)
                        {
                            if (lastCam == LOOKING_FORWARD || pEntity->GetModelIndex() == MODEL_RHINO ||
                                pEntity->GetModelIndex() == MODEL_COACH || TheCamera.m_bInATunnelAndABigVehicle ||
                                (lastCam == LOOKING_BEHIND &&
                                 (((CVehicle *)pEntity)->pHandling->mFlags & MF_NO_1STPERSON_LOOKBEHIND)))
                            {
                                visState = ENTITY_OFFSCREEN;
                                bFirstPersonSkip = true;
                            }
                            else if (lastCam != LOOKING_BEHIND ||
                                     ((CVehicle *)pEntity)->GetBaseVehicleType() != VEHICLE_TYPE_BOAT ||
                                     pEntity->GetModelIndex() == MODEL_REEFER ||
                                     pEntity->GetModelIndex() == MODEL_TROPIC ||
                                     pEntity->GetModelIndex() == MODEL_PREDATOR ||
                                     pEntity->GetModelIndex() == MODEL_SKIMMER)
                            {
                                m_pFirstPersonVehicle = pEntity;
                                visState = ENTITY_OFFSCREEN;
                                bFirstPersonSkip = true;
                            }
                        }
                    }

                    if (!bFirstPersonSkip && pEntity->GetRwObject() != NULL && pEntity->m_nFlags.bIsVisible)
                    {
                        if (!pEntity->IsInCurrentArea())
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                        }
                        else if (!PortEntityOnScreen(pEntity))
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                            visState = ENTITY_OFFSCREEN;
                        }
                        else if (pEntity->IsEntityOccluded())
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
                            visState = ENTITY_OFFSCREEN;
                        }
                        else
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                            if (pEntity->m_nFlags.bDrawLast)
                            {
                                if (pEntity->m_nFlags.bDistanceFade)
                                    pEntity->m_nFlags.bDistanceFade = false;
                                AddEntityToRenderList(pEntity,
                                                      (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude());
                            }
                            else
                            {
                                visState = ENTITY_VISIBLE;
                            }
                        }
                    }
                }
            });
            PortVisibilityTest(false);

            if (visState == ENTITY_VISIBLE)
            {
                const float dist = pEntity->m_nFlags.bDistanceFade
                                       ? (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude()
                                       : 0.0f;
                AddEntityToRenderList(pEntity, dist);
            }
            else if (visState == ENTITY_OFFSCREEN)
            {
                if (!pEntity->m_nFlags.bOffscreen)
                    pEntity->m_nFlags.bOffscreen = true;
                if (pEntity->m_nFlags.bHasPreRenderEffects)
                {
                    const float distLimit = ((CVehicle *)pEntity)->m_nVehicleFlags.bAlwaysSkidMarks ? 200.0f : 30.0f;
                    RecordOffscreenFx(pEntity, distLimit);
                }
            }
            PORT_VIS_DECISION_END();
            CEntity::PortDecisionEnd();
        }
    }

    // Inline ped visibility path skipping redundant CModelInfo lookup and virtual calls.
    static void ScanDynamicPedList(CPtrList &list, UInt16 nScanCode, unsigned &nodes)
    {
        CPtrNode *pNode = list.GetHeadPtr();
        while (pNode)
        {
            CEntity *pEntity = (CEntity *)pNode->GetPtr();
            pNode = pNode->GetNextPtr();
            if (pNode)
                __builtin_prefetch(pNode->GetPtr(), 0, 0);
            nodes++;

            if (pEntity->GetScanCode() == nScanCode)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            pEntity->SetScanCode(nScanCode);
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;

            CEntity::PortDecisionBegin();
            PortVisibilityTest(true);
            PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_DECISIONS);

            VisibilityState visState = ENTITY_INVISIBLE;
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, {
                if (pEntity->GetRwObject() != NULL &&
                    (pEntity->m_nFlags.bIsVisible ||
                     (CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE && pEntity->GetModelIndex() == 0)))
                {
                    if (!PortEntityOnScreen(pEntity))
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                        visState = ENTITY_OFFSCREEN;
                    }
                    else if (pEntity->IsEntityOccluded())
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_OCCLUDED_REJECT);
                        visState = ENTITY_OFFSCREEN;
                    }
                    else
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_ACCEPTED);
                        if (pEntity->m_nFlags.bDrawLast)
                        {
                            if (pEntity->m_nFlags.bDistanceFade)
                                pEntity->m_nFlags.bDistanceFade = false;
                            AddEntityToRenderList(pEntity, (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude());
                        }
                        else
                        {
                            visState = ENTITY_VISIBLE;
                        }
                    }
                }
            });
            PortVisibilityTest(false);

            if (visState == ENTITY_VISIBLE)
            {
                const float dist = pEntity->m_nFlags.bDistanceFade
                                       ? (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude()
                                       : 0.0f;
                AddEntityToRenderList(pEntity, dist);
            }
            else if (visState == ENTITY_OFFSCREEN)
            {
                if (!pEntity->m_nFlags.bOffscreen)
                    pEntity->m_nFlags.bOffscreen = true;
                if (pEntity->m_nFlags.bHasPreRenderEffects)
                    RecordOffscreenFx(pEntity, 30.0f);
            }
            PORT_VIS_DECISION_END();
            CEntity::PortDecisionEnd();
        }
    }

    static bool TryReplayStaticView(const PortStaticViewKey &nowKey)
    {
        if (!gPortStaticView.valid || !COcclusion::PortOcclusionSameViewAndNear() ||
            memcmp(&gPortStaticView.key, &nowKey, sizeof(PortStaticViewKey)) != 0)
            return false;

        for (uint16_t k = 0; k < gPortStaticView.visibleCount; k++)
        {
            const PortStaticVisEntry &e = gPortStaticView.visibleStatic[k];
            if (!e.entity->m_nFlags.bIsVisible || e.entity->GetRwObject() == NULL ||
                e.modelInfo->GetRwObject() == NULL || e.modelInfo->GetAlpha() != MI_ALPHA_OPAQUE)
            {
                gPortStaticView.valid = false;
                return false;
            }
        }
        for (uint16_t k = 0; k < gPortStaticView.streamCount; k++)
        {
            const PortStaticStreamEntry &e = gPortStaticView.streamStatic[k];
            const bool isUnloaded =
                !CStreaming::HasModelLoaded(e.entity->GetModelIndex()) || e.modelInfo->GetRwObject() == NULL;
            const bool wasUnloaded = (e.flags & PORT_STATIC_STREAM_WAS_UNLOADED) != 0;
            if (!e.entity->m_nFlags.bIsVisible || isUnloaded != wasUnloaded ||
                (!isUnloaded && e.entity->GetRwObject() == NULL))
            {
                gPortStaticView.valid = false;
                return false;
            }
        }
        for (uint16_t k = 0; k < gPortStaticView.offscreenFxCount; k++)
        {
            CEntity *pEntity = gPortStaticView.offscreenFxStatic[k];
            if (!pEntity->m_nFlags.bIsVisible || !pEntity->m_nFlags.bHasPreRenderEffects)
            {
                gPortStaticView.valid = false;
                return false;
            }
        }

        for (uint16_t k = 0; k < gPortStaticView.visibleCount; k++)
        {
            const PortStaticVisEntry &e = gPortStaticView.visibleStatic[k];
            if (e.entity->m_nFlags.bOffscreen)
                e.entity->m_nFlags.bOffscreen = false;
            const bool fade = (gPortStaticView.visibleFadeBits[k >> 5] & (1u << (k & 31))) != 0;
            if (e.entity->m_nFlags.bDistanceFade != fade)
                e.entity->m_nFlags.bDistanceFade = fade;
            PortAddEntityToRenderList(e.entity, e.modelInfo, e.dist);
        }
        for (uint16_t k = 0; k < gPortStaticView.offscreenFxCount; k++)
        {
            CEntity *pEntity = gPortStaticView.offscreenFxStatic[k];
            if (!pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = true;
            if (ms_nNoOfInVisibleEntities < MAX_INVISIBLE_ENTITY_PTRS - 1)
                ms_aInVisibleEntityPtrs[ms_nNoOfInVisibleEntities++] = pEntity;
        }
        if (!gPortVisFrameParams.streamingDisabled)
        {
            for (uint16_t k = 0; k < gPortStaticView.streamCount; k++)
            {
                const PortStaticStreamEntry &e = gPortStaticView.streamStatic[k];
                if (e.flags & PORT_STATIC_STREAM_IS_LOD)
                {
                    PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                  CStreaming::RequestModelInView(e.entity->GetModelIndex(), e.dist));
                }
                else
                {
                    const bool bPriorityEntity = (e.flags & PORT_STATIC_STREAM_PRIORITY_ENTITY) != 0;
                    if (e.flags & PORT_STATIC_STREAM_SET_PRIORITY)
                        m_loadingPriority = true;
                    if (e.flags & PORT_STATIC_STREAM_NEEDED_NOW)
                        PortStreamMissingInView();
                    if (bPriorityEntity || !m_loadingPriority || CStreaming::GetNumberModelsRequested() < 1)
                        PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                      CStreaming::RequestModelInView(e.entity->GetModelIndex(), e.dist));
                }
            }
        }

        const UInt16 nScanCode = CWorld::GetCurrentScanCode();
        const bool bSkyStreaming = GetSkyStreaming();
        unsigned nodes = 0;
        PORT_UPDATE(PORT_UPDATE_VIS_SECTORS, {
            PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_SECTORS, gPortStaticView.nearSectorCount);
            for (uint16_t si = 0; si < gPortStaticView.nearSectorCount; si++)
            {
                const bool bPrioritySector = (gPortStaticView.nearPriorityBits[si >> 5] & (1u << (si & 31))) != 0;
                const bool bRequestOnScreen = !ms_bInTheSky || (bPrioritySector && bSkyStreaming);
                CRepeatSector &rSector =
                    CWorld::GetRepeatSector(gPortStaticView.nearSectorX[si], gPortStaticView.nearSectorY[si]);
                ScanDynamicObjectList(rSector.GetOverlapObjectPtrList(), bPrioritySector, bRequestOnScreen, nScanCode,
                                      nodes);
                ScanDynamicVehicleList(rSector.GetOverlapVehiclePtrList(), nScanCode, nodes);
                ScanDynamicPedList(rSector.GetOverlapPedPtrList(), nScanCode, nodes);
            }
        });
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
        if (nodes)
            PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_NODES, nodes);
#endif
        return true;
    }

    static void HandleLodCachedHit(const PortVisHotSphere &hs, const PortVisHotDist &hd, const PortVisMeta &m,
                                   PortVisFastResult fastRes, float cachedLodDist, float cachedDistSq,
                                   bool bPrioritySector, UInt16 nScanCode)
    {
        CEntity *pEntity = (CEntity *)m.entity;
        const uint16_t flags = m.Flags();

        if (!(flags & PORT_VIS_FLAG_SINGLE_SECTOR) && !PortSeenSetTryInsert(pEntity, nScanCode))
        {
            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
            return;
        }

        if (fastRes == PORT_VIS_FAST_OFFSCREEN_PRIORITY && ms_fFogDrawDist <= 0.0f)
        {
            CBaseModelInfo *pModelInfo = (CBaseModelInfo *)m.modelInfo;
            if (pModelInfo->GetRwObject() != NULL)
            {
                const float fadeLimit = cachedLodDist + LOD_FADE_LENGTH;
                if (cachedDistSq < fadeLimit * fadeLimit)
                {
                    if (pEntity->GetRwObject() == NULL)
                    {
                        pEntity->CreateRwObject();
                        if (gPortStaticCapturing)
                            gPortStaticCaptureDirty = true;
                    }
                    if (pEntity->GetRwObject() != NULL && pEntity->m_nFlags.bIsVisible)
                    {
                        if (!pModelInfo->GetHasBeenPreRendered())
                        {
                            if (pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE)
                            {
                                if (gPortStaticCapturing)
                                    gPortStaticCaptureDirty = true;
                                pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
                            }
                        }
                        else
                        {
                            pModelInfo->SetHasBeenPreRendered(false);
                        }
                    }
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                    return;
                }
                const float streamLimit = cachedLodDist + gPortVisFrameParams.streamMargin;
                if (!pEntity->m_nFlags.bDontStream && pEntity->m_nFlags.bIsVisible &&
                    cachedDistSq < streamLimit * streamLimit)
                {
                    if (pEntity->GetRwObject() == NULL)
                    {
                        pEntity->CreateRwObject();
                        if (gPortStaticCapturing)
                            gPortStaticCaptureDirty = true;
                    }
                    bool bLoaded = false;
                    PORT_VIS_PART(
                        PORT_UPDATE_VIS_REQUEST,
                        CStreaming::PortRequestModelInViewWithStatus(pEntity->GetModelIndex(), cachedDistSq, bLoaded));
                    if (gPortStaticCapturing)
                    {
                        const uint8_t sflags =
                            (uint8_t)(PORT_STATIC_STREAM_IS_LOD | (!bLoaded ? PORT_STATIC_STREAM_WAS_UNLOADED : 0u));
                        PortRecordStaticStream(pEntity, pModelInfo, CMaths::Sqrt(cachedDistSq), sflags);
                    }
                }
                else
                {
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                }
                return;
            }
            const float streamLimit = cachedLodDist + gPortVisFrameParams.streamMargin;
            if (!pEntity->m_nFlags.bDontStream && pEntity->m_nFlags.bIsVisible &&
                cachedDistSq < streamLimit * streamLimit)
            {
                bool bLoaded = false;
                PORT_VIS_PART(
                    PORT_UPDATE_VIS_REQUEST,
                    CStreaming::PortRequestModelInViewWithStatus(pEntity->GetModelIndex(), cachedDistSq, bLoaded));
                if (gPortStaticCapturing)
                {
                    PortRecordStaticStream(pEntity, pModelInfo, CMaths::Sqrt(cachedDistSq),
                                           PORT_STATIC_STREAM_IS_LOD | PORT_STATIC_STREAM_WAS_UNLOADED);
                }
            }
            else
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
            }
            return;
        }

        if (fastRes == PORT_VIS_FAST_TIME_OUT_OF_RANGE)
        {
            if (pEntity->GetRwObject() != NULL)
            {
                pEntity->DeleteRwObject();
                if (gPortStaticCapturing)
                    gPortStaticCaptureDirty = true;
            }
            return;
        }

        CEntity::PortSeedBoundSphere(pEntity, CVector(hs.cx, hs.cy, hs.cz), hs.r);
        PortVisibilityTest(true);
        PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_LOD_DECISIONS);

        const bool bKnownOnScreen = (fastRes == PORT_VIS_FAST_PASS_ON_SCREEN);
        CBaseModelInfo *pModelInfo = (CBaseModelInfo *)m.modelInfo;
        float distance = 0.0f;
        bool hasDist = false;
        VisibilityState visState;

        if (bKnownOnScreen)
        {
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, {
                CEntity *pLod = (CEntity *)m.lod;
                visState = PortSetupMapEntityVisibility(pEntity, pModelInfo, pLod, hd.baseLodDist, cachedLodDist, hs.r,
                                                        cachedDistSq, distance, hasDist, true, PORT_SCREEN_ON);
                if (visState == ENTITY_VISIBLE && pEntity->GetNumLodChildren() > 1)
                {
                    if (pLod && pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE)
                        PortAddLodChildRendered(pLod);
                    AddToLodRenderList(pEntity, PortEnsureDist(cachedDistSq, distance, hasDist));
                    visState = ENTITY_INVISIBLE;
                }
            });
        }
        else
        {
            hasDist = true;
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, visState = SetupBigBuildingVisibility(pEntity, distance));
        }
        PortVisibilityTest(false);

        switch (visState)
        {
        case ENTITY_STREAM_MODEL:
            if (!gPortVisFrameParams.streamingDisabled &&
                (bPrioritySector || (GetBigBuildingsInView() && (bKnownOnScreen || PortEntityOnScreen(pEntity)))))
            {
                if (!hasDist && !gPortStaticCapturing)
                {
                    bool bLoaded = false;
                    PORT_VIS_PART(
                        PORT_UPDATE_VIS_REQUEST,
                        CStreaming::PortRequestModelInViewWithStatus(pEntity->GetModelIndex(), cachedDistSq, bLoaded));
                }
                else
                {
                    const float reqDist = PortEnsureDist(cachedDistSq, distance, hasDist);
                    const bool bWasUnloaded =
                        !CStreaming::HasModelLoaded(pEntity->GetModelIndex()) || pModelInfo->GetRwObject() == NULL;
                    PortRecordStaticStream(
                        pEntity, pModelInfo, reqDist,
                        (uint8_t)(PORT_STATIC_STREAM_IS_LOD | (bWasUnloaded ? PORT_STATIC_STREAM_WAS_UNLOADED : 0u)));
                    PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                  CStreaming::RequestModelInView(pEntity->GetModelIndex(), reqDist));
                }
            }
            break;
        case ENTITY_VISIBLE:
            if (pEntity->m_nFlags.bDistanceFade || pEntity->m_nFlags.bDrawLast)
                PortEnsureDist(cachedDistSq, distance, hasDist);
            PortAddEntityToRenderList(pEntity, pModelInfo, distance + 0.01f);
            if (pEntity->m_nFlags.bOffscreen)
                pEntity->m_nFlags.bOffscreen = false;
            break;
        default:
            break;
        }
        PORT_VIS_DECISION_END();
        CEntity::PortDecisionEnd();
    }

    static inline bool PortMatchesActivePtr(const void *entity, const void *const *ptrs, int count)
    {
        for (int i = 0; i < count; i++)
        {
            if (ptrs[i] == entity)
                return true;
        }
        return false;
    }

    static void ScanCachedLodList(const PortVisSectorSlot *pSlot, const PortVisHotDist *pHotDist,
                                  const PortVisHotSphere *pHotSphere, const PortVisMeta *pMeta,
                                  const uint8_t *pOrigIdx, Int32 blockX, Int32 blockY, bool bPrioritySector,
                                  UInt16 nScanCode, unsigned &nodes)
    {
        if (pSlot == NULL)
            return;
        const uint16_t count = pSlot->count;
        const uint16_t normalCount = pSlot->normalCount;
        nodes += count;

        const bool sectorMayHaveRendered = gPortLodRenderedBloom.SectorMayHaveRendered(blockX, blockY);
        const bool canWholeFrustumSkip = !(bPrioritySector && !gPortVisFrameParams.streamingDisabled);

        const int MAX_BLOCK_MATCHES = 16;
        const void *matchPtrs[MAX_BLOCK_MATCHES];
        int matchCount = 0;
        bool matchOverflow = false;
        if (normalCount > 0 && sectorMayHaveRendered && !gPortLodRenderedBloom.overflowed)
        {
            for (int i = 0; i < gPortLodRenderedBloom.trackedCount; i++)
            {
                const PortLodRenderedBloom::ActiveLod &a = gPortLodRenderedBloom.active[i];
                if (a.isNormalLod && blockX >= (int)a.minX && blockX <= (int)a.maxX && blockY >= (int)a.minY &&
                    blockY <= (int)a.maxY)
                {
                    if (matchCount < MAX_BLOCK_MATCHES)
                        matchPtrs[matchCount++] = a.lod;
                    else
                    {
                        matchOverflow = true;
                        break;
                    }
                }
            }
        }

        if (normalCount == count)
        {
            if (gPortVisFrameParams.currArea != 0)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                return;
            }
            const bool tunnelReject = !gPortVisFrameParams.renderOutsideTunnels;
            const bool sectorOut =
                !tunnelReject && PortVisNormalPartitionOutOfRange(*pSlot, gPortVisFrameParams, true);
            uint8_t frustumMask = 0u;
            PortVisFrustumClass frustumClass = PORT_VIS_FRUSTUM_STRADDLED;
            if (!tunnelReject && !sectorOut && canWholeFrustumSkip)
                frustumClass = gPortFrameFrustum.ClassifyAABB(*pSlot, frustumMask);
            const bool wholeReject =
                tunnelReject || sectorOut || (canWholeFrustumSkip && frustumClass == PORT_VIS_FRUSTUM_OUTSIDE);

            if (wholeReject)
            {
                if (!sectorMayHaveRendered || (!gPortLodRenderedBloom.overflowed && !matchOverflow && matchCount == 0))
                {
                    PORT_VIS_SCAN_COUNT(tunnelReject ? PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT
                                                     : (sectorOut ? PORT_VIS_SCAN_DIST_REJECT
                                                                  : PORT_VIS_SCAN_FRUSTUM_REJECT));
                    return;
                }
                if (!gPortLodRenderedBloom.overflowed && !matchOverflow)
                {
                    int found = 0;
                    for (uint16_t ei = 0; ei < normalCount; ei++)
                    {
                        if (ei + 2 < normalCount)
                            __builtin_prefetch(&pMeta[ei + 2], 0, 0);
                        if (PortMatchesActivePtr(pMeta[ei].entity, matchPtrs, matchCount))
                        {
                            HandleLodCachedHit(pHotSphere[ei], pHotDist[ei], pMeta[ei], PORT_VIS_FAST_FALLBACK, 0.0f,
                                               0.0f, bPrioritySector, nScanCode);
                            if (++found >= matchCount)
                                break;
                        }
                    }
                    return;
                }
            }

            if (!sectorMayHaveRendered || (!gPortLodRenderedBloom.overflowed && !matchOverflow && matchCount == 0))
            {
                if (canWholeFrustumSkip && frustumClass == PORT_VIS_FRUSTUM_ALL_INSIDE)
                {
                    for (uint16_t ei = 0; ei < normalCount; ei++)
                    {
                        if (ei + 4 < normalCount)
                            __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                        float cachedLodDist = 0.0f;
                        float cachedDistSq = 0.0f;
                        const PortVisFastResult fastRes = PortVisScreenLodHotInside(
                            pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, cachedLodDist, cachedDistSq);
                        if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                            continue;
                        }
                        HandleLodCachedHit(pHotSphere[ei], pHotDist[ei], pMeta[ei], fastRes, cachedLodDist,
                                           cachedDistSq, bPrioritySector, nScanCode);
                    }
                    return;
                }
                const bool useMasked = canWholeFrustumSkip && !gPortFrameFrustum.hasMirror;
                const PortMaskedFrustumPred maskedPred = {&gPortFrameFrustum.main, frustumMask};
                for (uint16_t ei = 0; ei < normalCount; ei++)
                {
                    if (ei + 4 < normalCount)
                        __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                    float cachedLodDist = 0.0f;
                    float cachedDistSq = 0.0f;
                    const PortVisFastResult fastRes =
                        useMasked ? PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                        bPrioritySector, maskedPred, cachedLodDist, cachedDistSq)
                                  : PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                        bPrioritySector, gPortFrameFrustum, cachedLodDist,
                                                        cachedDistSq);
                    if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                        continue;
                    }
                    if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
                    {
                        PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                        continue;
                    }
                    HandleLodCachedHit(pHotSphere[ei], pHotDist[ei], pMeta[ei], fastRes, cachedLodDist, cachedDistSq,
                                       bPrioritySector, nScanCode);
                }
                return;
            }
        }

        PortVisPass hotPass[PORT_VIS_MAX_PARTITION_COUNT];
        uint16_t hotPassCount = 0;
        if (normalCount > 0)
        {
            if (gPortVisFrameParams.currArea != 0)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
            }
            else
            {
                const bool tunnelReject = !gPortVisFrameParams.renderOutsideTunnels;
                const bool sectorOut =
                    !tunnelReject && PortVisNormalPartitionOutOfRange(*pSlot, gPortVisFrameParams, true);
                uint8_t frustumMask = 0u;
                PortVisFrustumClass frustumClass = PORT_VIS_FRUSTUM_STRADDLED;
                if (!tunnelReject && !sectorOut && canWholeFrustumSkip)
                    frustumClass = gPortFrameFrustum.ClassifyAABB(*pSlot, frustumMask);
                const bool wholeReject =
                    tunnelReject || sectorOut || (canWholeFrustumSkip && frustumClass == PORT_VIS_FRUSTUM_OUTSIDE);

                if (wholeReject)
                {
                    if (!sectorMayHaveRendered ||
                        (!gPortLodRenderedBloom.overflowed && !matchOverflow && matchCount == 0))
                    {
                        PORT_VIS_SCAN_COUNT(tunnelReject ? PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT
                                                         : (sectorOut ? PORT_VIS_SCAN_DIST_REJECT
                                                                      : PORT_VIS_SCAN_FRUSTUM_REJECT));
                    }
                    else if (!gPortLodRenderedBloom.overflowed && !matchOverflow)
                    {
                        int found = 0;
                        for (uint16_t ei = 0; ei < normalCount; ei++)
                        {
                            if (ei + 2 < normalCount)
                                __builtin_prefetch(&pMeta[ei + 2], 0, 0);
                            if (PortMatchesActivePtr(pMeta[ei].entity, matchPtrs, matchCount))
                            {
                                PortVisPass &dst = hotPass[hotPassCount++];
                                dst.ei = ei;
                                dst.origIdx = pOrigIdx[ei];
                                dst.fastRes = (uint8_t)PORT_VIS_FAST_FALLBACK;
                                dst.lodDist = 0.0f;
                                dst.distSq = 0.0f;
                                if (++found >= matchCount)
                                    break;
                            }
                        }
                    }
                    else
                    {
                        for (uint16_t ei = 0; ei < normalCount; ei++)
                        {
                            if (ei + 2 < normalCount)
                                __builtin_prefetch(&pMeta[ei + 2], 0, 0);
                            const PortVisMeta &m = pMeta[ei];
                            if ((m.Flags() & PORT_VIS_FLAG_HAS_LOD_CHILDREN) &&
                                gPortLodRenderedBloom.MayHaveRendered(m.entity) &&
                                gPortLodRenderedBloom.ContainsExact(m.entity))
                            {
                                PortVisPass &dst = hotPass[hotPassCount++];
                                dst.ei = ei;
                                dst.origIdx = pOrigIdx[ei];
                                dst.fastRes = (uint8_t)PORT_VIS_FAST_FALLBACK;
                                dst.lodDist = 0.0f;
                                dst.distSq = 0.0f;
                            }
                        }
                    }
                }
                else if (!sectorMayHaveRendered ||
                         (!gPortLodRenderedBloom.overflowed && !matchOverflow && matchCount == 0))
                {
                    if (canWholeFrustumSkip && frustumClass == PORT_VIS_FRUSTUM_ALL_INSIDE)
                    {
                        for (uint16_t ei = 0; ei < normalCount; ei++)
                        {
                            if (ei + 4 < normalCount)
                                __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                            float cachedLodDist = 0.0f;
                            float cachedDistSq = 0.0f;
                            const PortVisFastResult fastRes = PortVisScreenLodHotInside(
                                pHotDist[ei], pHotSphere[ei], gPortVisFrameParams, cachedLodDist, cachedDistSq);
                            if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                            {
                                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                                continue;
                            }
                            PortVisPass &dst = hotPass[hotPassCount++];
                            dst.ei = ei;
                            dst.origIdx = pOrigIdx[ei];
                            dst.fastRes = (uint8_t)fastRes;
                            dst.lodDist = cachedLodDist;
                            dst.distSq = cachedDistSq;
                        }
                    }
                    else
                    {
                        const bool useMasked = canWholeFrustumSkip && !gPortFrameFrustum.hasMirror;
                        const PortMaskedFrustumPred maskedPred = {&gPortFrameFrustum.main, frustumMask};
                        for (uint16_t ei = 0; ei < normalCount; ei++)
                        {
                            if (ei + 4 < normalCount)
                                __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                            float cachedLodDist = 0.0f;
                            float cachedDistSq = 0.0f;
                            const PortVisFastResult fastRes =
                                useMasked
                                    ? PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                          bPrioritySector, maskedPred, cachedLodDist, cachedDistSq)
                                    : PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                          bPrioritySector, gPortFrameFrustum, cachedLodDist,
                                                          cachedDistSq);
                            if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                            {
                                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                                continue;
                            }
                            if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
                            {
                                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                                continue;
                            }
                            PortVisPass &dst = hotPass[hotPassCount++];
                            dst.ei = ei;
                            dst.origIdx = pOrigIdx[ei];
                            dst.fastRes = (uint8_t)fastRes;
                            dst.lodDist = cachedLodDist;
                            dst.distSq = cachedDistSq;
                        }
                    }
                }
                else
                {
                    const bool useExactList = !gPortLodRenderedBloom.overflowed && !matchOverflow;
                    const bool useMasked = canWholeFrustumSkip && !gPortFrameFrustum.hasMirror;
                    const PortMaskedFrustumPred maskedPred = {&gPortFrameFrustum.main, frustumMask};
                    for (uint16_t ei = 0; ei < normalCount; ei++)
                    {
                        if (ei + 4 < normalCount)
                            __builtin_prefetch(&pHotDist[ei + 4], 0, 0);
                        if (ei + 2 < normalCount)
                            __builtin_prefetch(&pMeta[ei + 2], 0, 0);
                        const PortVisMeta &m = pMeta[ei];
                        const bool hitActive =
                            useExactList ? PortMatchesActivePtr(m.entity, matchPtrs, matchCount)
                                         : ((m.Flags() & PORT_VIS_FLAG_HAS_LOD_CHILDREN) &&
                                            gPortLodRenderedBloom.MayHaveRendered(m.entity) &&
                                            gPortLodRenderedBloom.ContainsExact(m.entity));
                        if (hitActive)
                        {
                            PortVisPass &dst = hotPass[hotPassCount++];
                            dst.ei = ei;
                            dst.origIdx = pOrigIdx[ei];
                            dst.fastRes = (uint8_t)PORT_VIS_FAST_FALLBACK;
                            dst.lodDist = 0.0f;
                            dst.distSq = 0.0f;
                            continue;
                        }
                        float cachedLodDist = 0.0f;
                        float cachedDistSq = 0.0f;
                        const PortVisFastResult fastRes =
                            (canWholeFrustumSkip && frustumClass == PORT_VIS_FRUSTUM_ALL_INSIDE)
                                ? PortVisScreenLodHotInside(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                            cachedLodDist, cachedDistSq)
                                : (useMasked ? PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                                   bPrioritySector, maskedPred, cachedLodDist,
                                                                   cachedDistSq)
                                             : PortVisScreenLodHot(pHotDist[ei], pHotSphere[ei], gPortVisFrameParams,
                                                                   bPrioritySector, gPortFrameFrustum, cachedLodDist,
                                                                   cachedDistSq));
                        if (fastRes == PORT_VIS_FAST_REJECT_DIST)
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                            continue;
                        }
                        if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
                        {
                            PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                            continue;
                        }
                        PortVisPass &dst = hotPass[hotPassCount++];
                        dst.ei = ei;
                        dst.origIdx = pOrigIdx[ei];
                        dst.fastRes = (uint8_t)fastRes;
                        dst.lodDist = cachedLodDist;
                        dst.distSq = cachedDistSq;
                    }
                }
            }
        }

        uint16_t hi = 0;
        for (uint16_t si = normalCount; si < count; si++)
        {
            if (si + 4 < count)
                __builtin_prefetch(&pHotDist[si + 4], 0, 0);
            if (si + 2 < count)
                __builtin_prefetch(&pMeta[si + 2], 0, 0);
            const PortVisMeta &m = pMeta[si];
            if (!(m.Flags() & PORT_VIS_FLAG_SINGLE_SECTOR) && gPortVisSeenEntity.Contains(m.entity))
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            float cachedLodDist = 0.0f;
            float cachedDistSq = 0.0f;
            const PortVisFastResult fastRes =
                PortVisScreenLodEntry(pHotDist[si], pHotSphere[si], m, gPortVisFrameParams, gPortLodRenderedBloom,
                                      bPrioritySector, gPortFrameFrustum, cachedLodDist, cachedDistSq);
            if (fastRes == PORT_VIS_FAST_REJECT_AREA_TUNNEL)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_AREA_OR_TUNNEL_REJECT);
                continue;
            }
            if (fastRes == PORT_VIS_FAST_REJECT_DIST)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_DIST_REJECT);
                continue;
            }
            if (fastRes == PORT_VIS_FAST_REJECT_FRUSTUM)
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_FRUSTUM_REJECT);
                continue;
            }
            if (hi < hotPassCount)
            {
                const uint8_t slowOrig = pOrigIdx[si];
                while (hi < hotPassCount && hotPass[hi].origIdx < slowOrig)
                {
                    const PortVisPass &hp = hotPass[hi++];
                    HandleLodCachedHit(pHotSphere[hp.ei], pHotDist[hp.ei], pMeta[hp.ei], (PortVisFastResult)hp.fastRes,
                                       hp.lodDist, hp.distSq, bPrioritySector, nScanCode);
                }
            }
            HandleLodCachedHit(pHotSphere[si], pHotDist[si], m, fastRes, cachedLodDist, cachedDistSq, bPrioritySector,
                               nScanCode);
        }

        while (hi < hotPassCount)
        {
            const PortVisPass &hp = hotPass[hi++];
            HandleLodCachedHit(pHotSphere[hp.ei], pHotDist[hp.ei], pMeta[hp.ei], (PortVisFastResult)hp.fastRes,
                               hp.lodDist, hp.distSq, bPrioritySector, nScanCode);
        }
    }
};

static bool PortTryReplayStaticView(const PortStaticViewKey &nowKey)
{
    return PortRendererAccess::TryReplayStaticView(nowKey);
}
#endif

void CRenderer::ScanSectorList(Int32 BlockX, Int32 BlockY)
{
    int32 i = NUM_SCAN_LISTS;
    float DiffX, DiffY;
    VisibilityState visState;
    CPtrNode *pNode;
    float distance;
    bool bPrioritySector = false;

    // WORLD_TO_SECTOR backwards, and half a sector on: the sector's centre
    float sectorCentreX = (BlockX - 60) * 50.0f + 25.0f;
    float sectorCentreY = (BlockY - 60) * 50.0f + 25.0f;
    float diffX = sectorCentreX - ms_vecCameraPosition.x;
    float diffY = sectorCentreY - ms_vecCameraPosition.y;
    float distSqr = diffX * diffX + diffY * diffY;
    PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_SECTORS, 1);

    if (distSqr < 10000.0f)
        bPrioritySector = true;
    else
    {
        // Equivalent to |LimitRadianAngle(atan2(-diffX, diffY) - ms_fCameraHeading)| < 0.36.
        static const float kCosPrioritySq = 0.87590283f;
        float dot = diffX * gCameraHeadingFwdX + diffY * gCameraHeadingFwdY;
        if (dot > 0.0f && dot * dot > kCosPrioritySq * distSqr)
            bPrioritySector = true;
    }

    // A fix of PC's pop-in when flying high (#5704, #5705): PC asked for no on-screen model at all while
    // ms_bInTheSky was set (the player in a vehicle more than 50 m over the ground and 10 m over the buildings, on the
    // main map), so anything without a LOD (trees, props) stayed blank until the plane came down: about 28 entities a
    // frame at every frame rate in a flight 80 m up. Now, unless sa.ini's SkyStreaming is 0, the priority sectors
    // (within 100 m, or within 0.36 rad of the camera's heading) still ask for theirs, with PC's occlusion and
    // m_loadingPriority as they were; the rest of the wide view still asks for nothing, as on PC
    bool bRequestOnScreen = !ms_bInTheSky || (bPrioritySector && GetSkyStreaming());

#ifdef PLATFORM_3DS
    if (gPortStaticCapturing)
    {
        if (gPortStaticView.nearSectorCount >= PORT_STATIC_VIEW_MAX_SECTORS)
        {
            gPortStaticCaptureDirty = true;
        }
        else
        {
            const uint16_t si = gPortStaticView.nearSectorCount++;
            gPortStaticView.nearSectorX[si] = (int16_t)BlockX;
            gPortStaticView.nearSectorY[si] = (int16_t)BlockY;
            if (bPrioritySector)
                gPortStaticView.nearPriorityBits[si >> 5] |= (1u << (si & 31));
        }
    }
#endif

    ConstructPtrList(BlockX, BlockY);

    CPtrList **ppPtrListArray = (CPtrList **)PC_Scratch;
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS) || defined(PLATFORM_3DS)
    unsigned nodes = 0;
#endif
#ifdef PLATFORM_3DS
    const UInt16 nScanCode = CWorld::GetCurrentScanCode();
#endif
    while (i--)
    {
        if (*ppPtrListArray != NULL)
        {
#ifdef PLATFORM_3DS
            if (i == NUM_SCAN_LISTS - 1)
            {
                const PortVisSectorSlot *pSlot = NULL;
                const PortVisHotDist *pHotDist = NULL;
                const PortVisHotSphere *pHotSphere = NULL;
                const PortVisMeta *pMeta = NULL;
                const uint8_t *pOrigIdx = NULL;
                if (PortGetVisCacheEnabled() &&
                    PortGetNearVisSector(BlockX, BlockY, **ppPtrListArray, pSlot, pHotDist, pHotSphere, pMeta,
                                         pOrigIdx))
                {
                    PortRendererAccess::ScanCachedNearList(pSlot, pHotDist, pHotSphere, pMeta, pOrigIdx,
                                                           bPrioritySector, bRequestOnScreen, nScanCode, nodes);
                    ppPtrListArray++;
                    continue;
                }
            }
            else if (i == 0)
            {
                const PortVisSectorSlot *pSlot = NULL;
                const PortVisHotDist *pHotDist = NULL;
                const PortVisHotSphere *pHotSphere = NULL;
                const PortVisMeta *pMeta = NULL;
                const uint8_t *pOrigIdx = NULL;
                if (PortGetVisCacheEnabled() &&
                    PortGetDummyVisSector(BlockX, BlockY, **ppPtrListArray, pSlot, pHotDist, pHotSphere, pMeta,
                                          pOrigIdx))
                {
                    PortRendererAccess::ScanCachedNearList(pSlot, pHotDist, pHotSphere, pMeta, pOrigIdx,
                                                           bPrioritySector, bRequestOnScreen, nScanCode, nodes);
                    ppPtrListArray++;
                    continue;
                }
            }
            else if (i == 3)
            {
                PortRendererAccess::ScanDynamicObjectList(**ppPtrListArray, bPrioritySector, bRequestOnScreen,
                                                          nScanCode, nodes);
                ppPtrListArray++;
                continue;
            }
            else if (i == 2)
            {
                PortRendererAccess::ScanDynamicVehicleList(**ppPtrListArray, nScanCode, nodes);
                ppPtrListArray++;
                continue;
            }
            else if (i == 1)
            {
                PortRendererAccess::ScanDynamicPedList(**ppPtrListArray, nScanCode, nodes);
                ppPtrListArray++;
                continue;
            }
#endif
            pNode = (*ppPtrListArray)->GetHeadPtr();
            while (pNode)
            {
                CEntity *pEntity = (CEntity *)pNode->GetPtr();
                pNode = pNode->GetNextPtr();
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS) || defined(PLATFORM_3DS)
                nodes++;
#endif

                if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
                {
                    PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                    continue;
                }
                pEntity->SetScanCode(CWorld::GetCurrentScanCode());
#ifdef PLATFORM_3DS
                if (pEntity->m_nFlags.bOffscreen)
                    pEntity->m_nFlags.bOffscreen = false;
#else
                pEntity->m_nFlags.bOffscreen = false;
#endif

#ifdef PLATFORM_3DS
                CEntity::PortDecisionBegin();
                PortVisibilityTest(true);
                PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_DECISIONS);
                PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, visState = SetupEntityVisibility(pEntity, distance));
                PortVisibilityTest(false);
#else
                visState = SetupEntityVisibility(pEntity, distance);
#endif
                switch (visState)
                {
                case ENTITY_STREAM_MODEL:
                    if (!CStreaming::IsStreamingDisabled() && pEntity->GetIsOnScreen() && bRequestOnScreen)
                    {
                        bool bPriorityEntity = false;
#ifdef PLATFORM_3DS
                        bool bSetPriority = false;
                        bool bNeededNowHit = false;
                        const bool bLoaded = CStreaming::HasModelLoaded(pEntity->GetModelIndex());
                        if (bLoaded)
                        {
                            bPriorityEntity = bPrioritySector;
                        }
                        else if (bPrioritySector || gNeededNow)
                        {
                            if (!pEntity->IsEntityOccluded())
                            {
                                if (bPrioritySector)
                                {
                                    bPriorityEntity = true;
                                    bSetPriority = true;
                                    m_loadingPriority = true;
                                }
                                if (gNeededNow)
                                {
                                    bNeededNowHit = true;
                                    PortStreamMissingInView();
                                }
                            }
                        }
                        if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                        {
                            CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
                            const bool bWasUnloaded = (!bLoaded || pModelInfo->GetRwObject() == NULL);
                            const uint8_t sflags = (uint8_t)((bWasUnloaded ? PORT_STATIC_STREAM_WAS_UNLOADED : 0u) |
                                                             (bSetPriority ? PORT_STATIC_STREAM_SET_PRIORITY : 0u) |
                                                             (bNeededNowHit ? PORT_STATIC_STREAM_NEEDED_NOW : 0u) |
                                                             (bPriorityEntity ? PORT_STATIC_STREAM_PRIORITY_ENTITY : 0u));
                            PortRecordStaticStream(pEntity, pModelInfo, distance, sflags);
                        }
#else
                        if (CStreaming::HasModelLoaded(pEntity->GetModelIndex()))
                            bPriorityEntity = bPrioritySector;
                        else
                        {
                            if (pEntity->IsEntityOccluded() == false)
                                bPriorityEntity = bPrioritySector;
                            if (bPriorityEntity)
                                m_loadingPriority = true;
                        }
#endif
                        if (bPriorityEntity || !m_loadingPriority || CStreaming::GetNumberModelsRequested() < 1)
#ifdef PLATFORM_3DS
                            // Prioritize streaming requests by camera distance for visible unloaded models.
                            PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                          CStreaming::RequestModelInView(pEntity->GetModelIndex(), distance));
#else
                            CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
#endif
                    }
                    break;
                case ENTITY_VISIBLE:
                    AddEntityToRenderList(pEntity, distance);
                    break;
                case ENTITY_INVISIBLE:
                    if (!CGlass::IsObjectGlass(pEntity))
                        break;
                case ENTITY_OFFSCREEN:
#ifdef PLATFORM_3DS
                    if (!pEntity->m_nFlags.bOffscreen)
                        pEntity->m_nFlags.bOffscreen = true;
#else
                    pEntity->m_nFlags.bOffscreen = true;
#endif
                    if (pEntity->m_nFlags.bHasPreRenderEffects)
                    {
                        float DistNotVisible;
                        DiffX = ms_vecCameraPosition.x - pEntity->GetPosition().x;
                        DistNotVisible = 30.0f;
                        if (pEntity->GetIsTypeVehicle() && ((CVehicle *)pEntity)->m_nVehicleFlags.bAlwaysSkidMarks)
                            DistNotVisible = 200.0f;
                        if (DiffX > -DistNotVisible && DiffX < DistNotVisible)
                        {
                            DiffY = ms_vecCameraPosition.y - pEntity->GetPosition().y;
                            if (DiffY > -DistNotVisible && DiffY < DistNotVisible)
                            {
                                if (ms_nNoOfInVisibleEntities < MAX_INVISIBLE_ENTITY_PTRS - 1)
                                {
                                    ms_aInVisibleEntityPtrs[ms_nNoOfInVisibleEntities] = pEntity;
                                    ms_nNoOfInVisibleEntities++;
#ifdef PLATFORM_3DS
                                    PortRecordStaticOffscreenFx(pEntity);
#endif
                                }
#ifdef PLATFORM_3DS
                                else if (gPortStaticCapturing &&
                                         (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                                {
                                    gPortStaticCaptureDirty = true;
                                }
#endif
                            }
                        }
                    }
                    break;
                }
                PORT_VIS_DECISION_END();
#ifdef PLATFORM_3DS
                CEntity::PortDecisionEnd();
#endif
            }
        }
        ppPtrListArray++;
    }
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
    if (nodes)
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_NODES, nodes);
#endif
}

// #5721: sa.ini's [Game] StreamingBigBuildingsInView, 1 (none or one it can't read) or 0 (PC's). Read once
static int32 ChosenBigBuildingsInView = -1;

static bool GetBigBuildingsInView()
{
    if (ChosenBigBuildingsInView < 0)
    {
        // UserSettingsGetNamed checks the value (UserSettings.cpp's NamedKeys) and says on stderr when it can't take one
        char value[16];
#ifdef PLATFORM_3DS
        ChosenBigBuildingsInView =
            UserSettingsGetNamed("StreamingBigBuildingsInView", value, sizeof(value)) ? atoi(value) : 0;
#else
        ChosenBigBuildingsInView =
            UserSettingsGetNamed("StreamingBigBuildingsInView", value, sizeof(value)) ? atoi(value) : 1;
#endif
    }
    return ChosenBigBuildingsInView != 0;
}

void CRenderer::ScanBigBuildingList(Int32 BlockX, Int32 BlockY)
{
    if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_LOD_SECTORS_X && BlockY < NUM_LOD_SECTORS_Y)
    {
        CPtrList *pList = &CWorld::GetLodPtrList(BlockX, BlockY);
        VisibilityState visState;
        CPtrNode *pNode = pList->GetHeadPtr();
        int32 time;  // unused: libGTASA's DWARF declares it here, with no location
        float distance;
        bool bPrioritySector = false;

        float sectorCentreX = LOD_SECTOR_TO_WORLD(BlockX) + 100.0f;
        float sectorCentreY = LOD_SECTOR_TO_WORLD(BlockY) + 100.0f;
        float diffX = sectorCentreX - ms_vecCameraPosition.x;
        float diffY = sectorCentreY - ms_vecCameraPosition.y;
        float distSqr = diffX * diffX + diffY * diffY;
        PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_LOD_SECTORS, 1);

        if (distSqr < 80000.0f)
            bPrioritySector = true;
        else
        {
            // Equivalent to |LimitRadianAngle(atan2(-diffX, diffY) - ms_fCameraHeading)| <= 0.7.
            static const float kCosLodPrioritySq = 0.58498359f;
            float dot = diffX * gCameraHeadingFwdX + diffY * gCameraHeadingFwdY;
            if (dot > 0.0f && dot * dot >= kCosLodPrioritySq * distSqr)
                bPrioritySector = true;
        }

#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS) || defined(PLATFORM_3DS)
        unsigned nodes = 0;
#endif
#ifdef PLATFORM_3DS
        const PortVisSectorSlot *pSlot = NULL;
        const PortVisHotDist *pHotDist = NULL;
        const PortVisHotSphere *pHotSphere = NULL;
        const PortVisMeta *pMeta = NULL;
        const uint8_t *pOrigIdx = NULL;
        if (PortGetVisCacheEnabled() &&
            PortGetLodVisSector(BlockX, BlockY, *pList, pSlot, pHotDist, pHotSphere, pMeta, pOrigIdx))
        {
            PortRendererAccess::ScanCachedLodList(pSlot, pHotDist, pHotSphere, pMeta, pOrigIdx, BlockX, BlockY,
                                                  bPrioritySector, CWorld::GetCurrentScanCode(), nodes);
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
            if (nodes)
                PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_LOD_NODES, nodes);
#endif
            return;
        }
#endif
        for (; pNode; pNode = pNode->GetNextPtr())
        {
            CEntity *pEntity = (CEntity *)pNode->GetPtr();
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS) || defined(PLATFORM_3DS)
            nodes++;
#endif
            if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
            {
                PORT_VIS_SCAN_COUNT(PORT_VIS_SCAN_CODE_SKIP);
                continue;
            }
            pEntity->SetScanCode(CWorld::GetCurrentScanCode());

#ifdef PLATFORM_3DS
            CEntity::PortDecisionBegin();
            PortVisibilityTest(true);
            PORT_VIS_DECISION(PORT_UPDATE_COUNT_VIS_LOD_DECISIONS);
            PORT_VIS_PART(PORT_UPDATE_VIS_DECIDE, visState = SetupBigBuildingVisibility(pEntity, distance));
            PortVisibilityTest(false);
#else
            visState = SetupBigBuildingVisibility(pEntity, distance);
#endif

            switch (visState)
            {
            case ENTITY_STREAM_MODEL:
                // A fix of PC's distant pop-in (#5721, #5705): PC asked for a big building's or a LOD's model only in a
                // priority sector (within 283 m, or within 0.7 rad of the camera's heading), so one in view further
                // off to the side stayed blank until the camera turned to it: in a 60 m/s drive through LS, buildings
                // 400-900 m away with no LOD were missing for up to 8 s, about 1.8 a frame. Now, unless sa.ini's
                // StreamingBigBuildingsInView is 0, one on screen is asked for wherever it is; with #5719's memory
                // budget it costs about 1 MB
                if (!CStreaming::IsStreamingDisabled() &&
                    (bPrioritySector || (GetBigBuildingsInView() && pEntity->GetIsOnScreen())))
                {
                    bool bPriorityEntity;  // unused: libGTASA's DWARF declares it here, with no location
#ifdef PLATFORM_3DS
                    if (gPortStaticCapturing && (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                    {
                        CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
                        const bool bWasUnloaded =
                            !CStreaming::HasModelLoaded(pEntity->GetModelIndex()) || pModelInfo->GetRwObject() == NULL;
                        PortRecordStaticStream(
                            pEntity, pModelInfo, distance,
                            (uint8_t)(PORT_STATIC_STREAM_IS_LOD |
                                      (bWasUnloaded ? PORT_STATIC_STREAM_WAS_UNLOADED : 0u)));
                    }
                    PORT_VIS_PART(PORT_UPDATE_VIS_REQUEST,
                                  CStreaming::RequestModelInView(pEntity->GetModelIndex(), distance));
#else
                    CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
#endif
                }
                break;
            case ENTITY_VISIBLE:
                AddEntityToRenderList(pEntity, distance + 0.01f);
#ifdef PLATFORM_3DS
                if (pEntity->m_nFlags.bOffscreen)
                    pEntity->m_nFlags.bOffscreen = false;
#else
                pEntity->m_nFlags.bOffscreen = false;
#endif
                break;
            }
            PORT_VIS_DECISION_END();
#ifdef PLATFORM_3DS
            CEntity::PortDecisionEnd();
#endif
        }
#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS)
        if (nodes)
            PORT_UPDATE_ADD(PORT_UPDATE_COUNT_VIS_LOD_NODES, nodes);
#endif
    }
}

void CRenderer::ScanSectorList_RequestModels(Int32 BlockX, Int32 BlockY)
{
    CSector *pSector;
    CRepeatSector *pRSector;

    if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_SECTORS_X && BlockY < NUM_SECTORS_Y)
    {
        pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);
        pSector = &CWorld::GetSector(BlockX, BlockY);

        ScanPtrList_RequestModels(pSector->GetOverlapBuildingPtrList());
        ScanPtrList_RequestModels(pSector->GetOverlapDummyPtrList());
        ScanPtrList_RequestModels(pRSector->GetOverlapObjectPtrList());
    }
}

void CRenderer::ScanPtrList_RequestModels(CPtrList &ptrList)
{
    CPtrNode *pNode = ptrList.GetHeadPtr();
    while (pNode)
    {
        CEntity *pEntity = (CEntity *)pNode->GetPtr();
        pNode = pNode->GetNextPtr();
        if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode())
        {
            pEntity->SetScanCode(CWorld::GetCurrentScanCode());
            if (ShouldModelBeStreamed(pEntity, ms_vecCameraPosition, ms_fFarClipPlane))
                CStreaming::RequestModel(pEntity->GetModelIndex(), gStreamingFlags);
        }
    }
}

void CRenderer::RequestObjectsInDirection(const CVector &posn, float heading, int32 flags)
{
    RwMatrix matrix;
    RwV3d xAxis = {1.0f, 0.0f, 0.0f};
    RwV3d zAxis = {0.0f, 0.0f, 1.0f};

    RwMatrixSetIdentityMacro(&matrix);
    RwMatrixRotate(&matrix, &xAxis, 90.0f, rwCOMBINEREPLACE);
    RwMatrixRotate(&matrix, &zAxis, RADTODEG(heading) + 180.0f, rwCOMBINEPOSTCONCAT);
    RwMatrixTranslate(&matrix, &posn, rwCOMBINEPOSTCONCAT);

    RequestObjectsInFrustum(&matrix, STRFLAG_LOADSCENE);
}

void CRenderer::RequestObjectsInFrustum(RwMatrix *pMatrix, int32 flags)
{
    const RwV2d *pVw = &TheCamera.m_pRwCamera->viewWindow;
    float farPlane = RwCameraGetFarClipPlane((RwCamera *)TheCamera);
    RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
        {0.0f, 0.0f, 0.0f},
        {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
        {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
    };
    RwV2d frustumTri[4];

    CWorld::AdvanceCurrentScanCode();

    if (pMatrix == NULL)
    {
        RwFrame *pFrame = RwCameraGetFrame(TheCamera.m_pRwCamera);
        pMatrix = RwFrameGetMatrix(pFrame);
    }

    ms_vecCameraPosition = *(CVector *)&pMatrix->pos;
    ms_fFarClipPlane = SECTOR_SCAN_DIST;
    gStreamingFlags = flags;

    if (pMatrix->at.z <= 0.0f)
    {
        *(CVector *)&frustumPoints[5] = CVector(frustumPoints[1]) * SECTOR_SCAN_DIST / farPlane;
        *(CVector *)&frustumPoints[6] = CVector(frustumPoints[2]) * SECTOR_SCAN_DIST / farPlane;
    }
    else
    {
        *(CVector *)&frustumPoints[5] = CVector(frustumPoints[4]) * SECTOR_SCAN_DIST / farPlane;
        *(CVector *)&frustumPoints[6] = CVector(frustumPoints[3]) * SECTOR_SCAN_DIST / farPlane;
    }

    RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS, pMatrix);

    uint32 camMode; // unused: libGTASA's DWARF declares it here (2513) with no location

    frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
    frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
    frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[5].x);
    frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[5].y);
    frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[6].x);
    frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[6].y);

    CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_RequestModels);
}

void CRenderer::ScanSectorList_ListModels(Int32 BlockX, Int32 BlockY)
{
    int32 i = NUM_SCAN_LISTS;
    CPtrNode *pNode;

    ConstructPtrList(BlockX, BlockY);

    CPtrList **ppPtrListArray = (CPtrList **)PC_Scratch;

    while (i--)
    {
        if (*ppPtrListArray)
        {
            for (pNode = (*ppPtrListArray)->GetHeadPtr(); pNode;)
            {
                CEntity *pEntity = (CEntity *)pNode->GetPtr();
                pNode = pNode->GetNextPtr();
                if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode())
                {
                    pEntity->SetScanCode(CWorld::GetCurrentScanCode());
                    if (pEntity->IsInCurrentArea())
                    {
                        *gpEntityList = pEntity;
                        gpEntityList++;
                    }
                }
            }
        }
        ppPtrListArray++;
    }
}

void CRenderer::ScanSectorList_ListModelsVisible(Int32 BlockX, Int32 BlockY)
{
    int32 i = NUM_SCAN_LISTS;
    CPtrNode *pNode;

    ConstructPtrList(BlockX, BlockY);

    CPtrList **ppPtrListArray = (CPtrList **)PC_Scratch;

    while (i--)
    {
        if (*ppPtrListArray)
        {
            pNode = (*ppPtrListArray)->GetHeadPtr();
            ppPtrListArray++;

            while (pNode)
            {
                CEntity *pEntity = (CEntity *)pNode->GetPtr();
                pNode = pNode->GetNextPtr();

                if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode())
                {
                    pEntity->SetScanCode(CWorld::GetCurrentScanCode());
                    if (pEntity->IsInCurrentArea() && pEntity->IsVisible())
                    {
                        *gpEntityList = pEntity;
                        gpEntityList++;
                    }
                }
            }
        }
    }
}

int32 CRenderer::GetObjectsInFrustum(CEntity **pEntityList, float farPlane, RwMatrix *pMatrix)
{
    const RwV2d *pVw = &TheCamera.m_pRwCamera->viewWindow;
    RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
        {0.0f, 0.0f, 0.0f},
        {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, pVw->y * farPlane, farPlane},
        {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
        {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
    };
    RwV2d frustumTri[4];

    CWorld::AdvanceCurrentScanCode();

    // libGTASA's pMatrix2 has no location before the test ([+d0,+d0) and [+10e,+132), r3): an r15c splice gives that
    // only with the copy in an else arm; Android's `RwMatrix *pMatrix2 = pMatrix;` adds [+a,+d0)
    RwMatrix *pMatrix2;

    if (pMatrix == NULL)
    {
        RwFrame *pFrame = RwCameraGetFrame(TheCamera.m_pRwCamera);
        pMatrix2 = RwFrameGetMatrix(pFrame);
    }
    else
        pMatrix2 = pMatrix;

    ms_vecCameraPosition = TheCamera.GetPosition();
    ms_fFarClipPlane = SECTOR_SCAN_DIST;

    if (pMatrix2->at.z > 0.0f)
    {
        frustumPoints[1] = frustumPoints[4];
        frustumPoints[2] = frustumPoints[3];
    }

    RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS, pMatrix2);

    frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
    frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
    frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[1].x);
    frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[1].y);
    frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[2].x);
    frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[2].y);

    gpEntityList = pEntityList;

    if (pMatrix)
        CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_ListModels);
    else
        CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_ListModelsVisible);

    return (int32)(gpEntityList - pEntityList);
}

bool CRenderer::ShouldModelBeStreamed(CEntity *pEntity, const CVector &posn, float farPlane)
{
    if (!pEntity->IsInCurrentArea())
        return false;

    CAtomicModelInfo *pModelInfo = (CAtomicModelInfo *)CModelInfo::GetModelInfo(pEntity->GetModelIndex());
    CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
    if (pTimeInfo && !CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(), pTimeInfo->GetTimeOff()))
        return false;

    CVector distV = pEntity->GetPosition();
    float dist;

    distV -= posn;
    dist = distV.Magnitude();
    if (dist > farPlane + pEntity->GetBoundRadius())
        return false;
    if (pModelInfo->GetLodDistance() > dist)
        return true;
    // #5729: as SetupMapEntityVisibility, with DrawDistanceToFog everything is drawn up to the far clip
    if (GetFogDrawDistance(pEntity, pModelInfo->GetColModel().GetBoundRadius()) > dist)
        return true;
    return false;
}

EntityInfo *CRenderer::GetLodRenderListBase()
{
    // #5729: a list of its own; PC's was in PC_Scratch from LOD_RENDER_LIST_START, room for 1021 entries (and on a
    // 64-bit build, with EntityInfo twice the size, its end was PC_Scratch's)
    static EntityInfo lodRenderList[MAX_LOD_RENDER_LIST];
    return lodRenderList;
}

EntityInfo *CRenderer::GetLodDontRenderListBase()
{
    return (EntityInfo *)PC_Scratch + LOD_DONT_RENDER_LIST_START;
}

void CRenderer::ResetLodRenderLists()
{
    ms_pLodRenderList = GetLodRenderListBase();
    ms_pLodDontRenderList = GetLodDontRenderListBase();
}

void CRenderer::AddToLodRenderList(CEntity *pEntity, float dist)
{
    if (ms_pLodRenderList >= GetLodRenderListBase() + MAX_LOD_RENDER_LIST)  // #5729: full
    {
#ifdef PLATFORM_3DS
        if (gPortStaticCapturing)
            gPortStaticCaptureDirty = true;
#endif
        return;
    }
    ms_pLodRenderList->pEntity = pEntity;
    ms_pLodRenderList->dist = dist;
    ms_pLodRenderList++;
}

void CRenderer::AddToLodDontRenderList(CEntity *pEntity, float dist)
{
    ms_pLodDontRenderList->pEntity = pEntity;
    ms_pLodDontRenderList->dist = dist;
    ms_pLodDontRenderList++;
}

void CRenderer::ProcessLodRenderLists()
{
    EntityInfo *pDoRenderList;
    CEntity *pEntity;
    CEntity *pLod;
    bool bAction;

    pDoRenderList = GetLodRenderListBase();
    while (pDoRenderList != ms_pLodRenderList)
    {
        PORT_VIS_COUNT(PORT_UPDATE_COUNT_VIS_LOD_LIST);
        pEntity = pDoRenderList->pEntity;
        if (pEntity)
        {
#ifdef PLATFORM_3DS
            if (gPortStaticCapturing && !(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy()))
                gPortStaticCaptureDirty = true;
#endif
            if (!pEntity->m_nFlags.bIsVisible)
            {
#ifdef PLATFORM_3DS
                if (gPortStaticCapturing)
                    gPortStaticCaptureDirty = true;
                PortResetLodRenderedCounter(pEntity);
#else
                pEntity->ResetLodRenderedCounter();
#endif
                pDoRenderList->pEntity = NULL;
            }
        }
        pDoRenderList++;
    }

    do
    {
        bAction = false;
        pDoRenderList = GetLodRenderListBase();
        while (pDoRenderList != ms_pLodRenderList)
        {
            pEntity = pDoRenderList->pEntity;
            if (pEntity)
            {
                if (pEntity->GetNumLodChildren() > 0 &&
                    pEntity->GetNumLodChildrenRendered() == pEntity->GetNumLodChildren())
                {
#ifdef PLATFORM_3DS
                    PortResetLodRenderedCounter(pEntity);
#else
                    pEntity->ResetLodRenderedCounter();
#endif
                    pDoRenderList->pEntity = NULL;
                    bAction = true;
                    pDoRenderList++;
                    continue;
                }

                pLod = pEntity->GetLod();
                if (pLod)
                {
                    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
                    // #5782: or fading in (FogFadeInMs)
                    if (!IsMapEntityOpaque(pEntity, pModelInfo) && pLod->CanLodChildRender() &&
                        pLod->m_nFlags.bDisplayedSuperLowLOD)
                    {
#ifdef PLATFORM_3DS
                        if (gPortStaticCapturing)
                            gPortStaticCaptureDirty = true;
                        PortResetLodRenderedCounter(pLod);
#else
                        pLod->ResetLodRenderedCounter();
#endif
                    }
                    if (pEntity->GetRwObject() == NULL)
                    {
#ifdef PLATFORM_3DS
                        if (gPortStaticCapturing)
                            gPortStaticCaptureDirty = true;
#endif
                        if (pLod->m_nFlags.bDisplayedSuperLowLOD)
                        {
#ifdef PLATFORM_3DS
                            PortSetLodChildCannotRender(pLod);
#else
                            pLod->SetLodChildCannotRender();
#endif
                        }
                        pDoRenderList->pEntity = NULL;
#ifdef PLATFORM_3DS
                        PortResetLodRenderedCounter(pEntity);
#else
                        pEntity->ResetLodRenderedCounter();
#endif
#ifdef PLATFORM_3DS
                        CStreaming::RequestModelInView(pEntity->GetModelIndex(), pDoRenderList->dist);
#else
                        CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
#endif
                    }
                }
            }
            pDoRenderList++;
        }
    } while (bAction);

    pDoRenderList = GetLodRenderListBase();
    while (pDoRenderList != ms_pLodRenderList)
    {
        pEntity = pDoRenderList->pEntity;
        if (pEntity)
        {
            if (pEntity->GetNumLodChildrenRendered() > 0)
            {
                pEntity->m_nFlags.bDisplayedSuperLowLOD = false;
#ifdef PLATFORM_3DS
                PortResetLodRenderedCounter(pEntity);
#else
                pEntity->ResetLodRenderedCounter();
#endif
                pDoRenderList->pEntity = NULL;
            }
        }
        pDoRenderList++;
    }

    pDoRenderList = GetLodRenderListBase();
    while (pDoRenderList != ms_pLodRenderList)
    {
        pEntity = pDoRenderList->pEntity;
        if (pEntity)
        {
            if (!pEntity->CanLodChildRender() || pEntity->GetNumLodChildrenRendered() == 0)
            {
                CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
                pEntity->m_nFlags.bDisplayedSuperLowLOD = true;
#ifdef PLATFORM_3DS
                if (pModelInfo->GetAlpha() != MI_ALPHA_OPAQUE)
                {
                    if (!pEntity->m_nFlags.bDistanceFade)
                        pEntity->m_nFlags.bDistanceFade = true;
                }
#else
                if (!IsMapEntityOpaque(pEntity, pModelInfo))  // #5782: or fading in (FogFadeInMs)
                {
                    pEntity->m_nFlags.bDistanceFade = true;
                }
#endif
#ifdef PLATFORM_3DS
                PortAddEntityToRenderList(pEntity, pModelInfo, pDoRenderList->dist);
#else
                AddEntityToRenderList(pEntity, pDoRenderList->dist);
#endif
            }
#ifdef PLATFORM_3DS
            PortResetLodRenderedCounter(pEntity);
#else
            pEntity->ResetLodRenderedCounter();
#endif
        }
        pDoRenderList++;
    }
}
