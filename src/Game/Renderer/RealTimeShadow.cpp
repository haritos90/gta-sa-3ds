#include "RealTimeShadow.h"
#include "color.h"
#include "Shadows.h"
#include "../Core/Camera.h"
#include "../Core/Physical.h"
#include "../Core/TimeCycle.h"
#include "../Core/World.h"
#include "../Maths/Maths.h"
#include "../Peds/Ped.h"
#include "../Peds/PedIntelligence.h"
#include "../Effects/fx.h"
#include "../RwStuff/handy.h"
#include "../Vehicles/Vehicle.h"
#include "../Weapons/Weapon.h"
#include <rphanim.h>
#ifdef PLATFORM_3DS
#include <rpskin.h>
#endif
#include "../Animation/AnimManagerData.h"
#include "../Peds/PedIK.h"
#include "../Task/TaskJumpFall.h"
#include "../Weapons/WeaponInfo.h"
#include <stdlib.h>
#ifdef PLATFORM_3DS
#include "../Collision/ColModel.h"
#include "../Core/player.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "update_stage_3ds.h"
#include "fx_fill_3ds.h"
#include "render_hooks_3ds.h"
#include "shadow_atlas_3ds.h"
#include "sharp_shadow_3ds.h"
#include "vfx_settings_3ds.h"
#else
#define PORT_UPDATE_PART(stage, statement) statement
#endif

CRealTimeShadowManager g_realTimeShadowMan;

// The file's .data (8d5208-8d5218), PC-only: nothing reads any of them, so they keep the file's linkage, or cl would
// drop them. real names unknown: named from their place (was unk_8d5208, unk_8d520c, unk_8d5210, unk_8d5214)
RwInt32 gRealTimeShadowUnused1 = 1;
float fRealTimeShadowUnused2 = 130.0f;
float fRealTimeShadowUnused3 = 0.8f;
RwInt32 gRealTimeShadowUnused4 = 1;

// The float literals left bare in this file are tuning (forces, speeds, distances, times, scales) and arithmetic, most
// used once with no meaning beyond it. Android's RealTimeShadow.cpp has 19 of their 21 values as literals too, and no
// name is known for them, so they stay numbers (#4452).
// Its ints are Android's literals too: the shadow raster's quads of 4 vertices (vx[3] the last), white with full alpha,
// the gradient's start and end colours (128, 64) and the 32-bit image depth

CShadowCamera::CShadowCamera()
{
    m_pShadowCamera = NULL;
    m_pShadowTexture = NULL;
}

CShadowCamera::~CShadowCamera()
{
    Destroy();
}

RwCamera *CShadowCamera::Create(RwInt32 res)
{
    const int size = 1 << res;

    m_pShadowCamera = RwCameraCreate();
    if (m_pShadowCamera)
    {
        RwCameraSetFrame(m_pShadowCamera, RwFrameCreate());
        if (RwCameraGetFrame(m_pShadowCamera))
        {
            RwRaster *raster;
            raster = RwRasterCreate(size, size, 0, rwRASTERTYPECAMERATEXTURE);

            // libGTASA's Destroy(); return NULL; is a line-0 row (copies merged): one per failure, in the four-line gaps
            // after the raster and texture tests
            if (!raster)
            {
                Destroy();
                return NULL;
            }
            RwCameraSetRaster(m_pShadowCamera, raster);

            m_pShadowTexture = RwTextureCreate(raster);
            if (!m_pShadowTexture)
            {
                Destroy();
                return NULL;
            }
            RwTextureSetAddressing(m_pShadowTexture, rwTEXTUREADDRESSCLAMP);
            RwTextureSetFilterMode(m_pShadowTexture, rwFILTERLINEAR);

            RwCameraSetProjection(m_pShadowCamera, rwPARALLEL);

            return m_pShadowCamera;
        }
    }

    Destroy();

    return NULL;
}

void CShadowCamera::Destroy()
{
    if (m_pShadowCamera)
    {
        RwFrame *frame = RwCameraGetFrame(m_pShadowCamera);
        if (frame)
        {
            RwCameraSetFrame(m_pShadowCamera, NULL);
            RwFrameDestroy(frame);
        }

        RwRaster *raster = RwCameraGetRaster(m_pShadowCamera);
        if (raster)
        {
            RwCameraSetRaster(m_pShadowCamera, NULL);
            RwRasterDestroy(raster);
        }

        if (m_pShadowTexture)
        {
            RwTextureSetRaster(m_pShadowTexture, NULL);
            RwTextureDestroy(m_pShadowTexture);
            m_pShadowTexture = NULL;
        }

        RwCameraDestroy(m_pShadowCamera);
        m_pShadowCamera = NULL;
    }
}

void CShadowCamera::ReInitRasters()
{
    if (!m_pShadowCamera)
        return;

    RwRaster *pRaster = RwCameraGetRaster(m_pShadowCamera);

    int32 size = RwRasterGetWidth(pRaster);

    RwCameraSetRaster(m_pShadowCamera, NULL);
    RwRasterDestroy(pRaster);

    RwRaster *pNewRaster;
    pNewRaster = RwRasterCreate(size, size, 0, rwRASTERTYPECAMERATEXTURE);

    RwCameraSetRaster(m_pShadowCamera, pNewRaster);
    RwTextureSetRaster(m_pShadowTexture, pNewRaster);
}

RwCamera *CShadowCamera::SetFrustum(RwReal objectRadius)
{
    RwCameraSetFarClipPlane(m_pShadowCamera, 2.0f * objectRadius);
    RwCameraSetNearClipPlane(m_pShadowCamera, objectRadius * 0.001f);

    RwV2d vw;
    vw.x = objectRadius;
    vw.y = objectRadius;

    RwCameraSetViewWindow(m_pShadowCamera, &vw);

    return m_pShadowCamera;
}

RwCamera *CShadowCamera::SetLight(RpLight *light)
{
    RwFrame *camFrame = RwCameraGetFrame(m_pShadowCamera);
    RwFrame *lightFrame = RpLightGetFrame(light);
    RwMatrix *camMatrix = RwFrameGetMatrix(camFrame);
    RwMatrix *lightMatrix = RwFrameGetMatrix(lightFrame);

    camMatrix->right = lightMatrix->right;
    camMatrix->up = lightMatrix->up;
    camMatrix->at = lightMatrix->at;

    RwMatrixUpdate(camMatrix);
    RwFrameUpdateObjects(camFrame);

    return m_pShadowCamera;
}

RwCamera *CShadowCamera::SetCenter(RwV3d *center)
{
    RwFrame *camFrame = RwCameraGetFrame(m_pShadowCamera);
    RwMatrix *camMatrix = RwFrameGetMatrix(camFrame);

    // the original's DWARF declares camPos (RealTimeShadow.cpp:203, no location), and its line table has the copy's
    // `=` at 205:13, `*camPos = *center;`'s column; Android writes camMatrix->pos twice, which swaps two registers here
    RwV3d *camPos = &camMatrix->pos;
    *camPos = *center;
    RwV3dIncrementScaled(camPos, &camMatrix->at, -0.5f * RwCameraGetFarClipPlane(m_pShadowCamera));

    RwMatrixUpdate(camMatrix);
    RwFrameUpdateObjects(camFrame);
    RwFrameOrthoNormalize(camFrame);

    return m_pShadowCamera;
}

static RpAtomic *ShCamStdClumpRenderCB(RpAtomic *pAtomic, void *pData)
{
    RpAtomicCallBackRender pOldCB = RpAtomicGetRenderCallBack(pAtomic);
    RpAtomicSetRenderCallBack(pAtomic, AtomicDefaultRenderCallBack);
    RpAtomicRender(pAtomic);
    RpAtomicSetRenderCallBack(pAtomic, pOldCB);

    return pAtomic;
}

// Fix from SilentPatch (MIT, by Silent): draws one atomic of a ped's weapon into the shadow as the ped's own atomics
// are drawn, without textures or lighting. The geometry's flags are changed only once it's instanced, since a geometry
// first instanced with them off would stay so. An atomic that isn't drawn (the gun flash between shots) is skipped
static RpAtomic *ShCamWeaponRenderCB(RpAtomic *pAtomic, void *pData)
{
    if (!(RpAtomicGetFlags(pAtomic) & rpATOMICRENDER))
        return pAtomic;

    RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
    if (pGeometry->repEntry)
    {
        const RwUInt32 oldFlags = RpGeometryGetFlags(pGeometry);
        RpGeometrySetFlags(pGeometry, oldFlags & ~(rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYNORMALS |
                                                   rpGEOMETRYLIGHT | rpGEOMETRYMODULATEMATERIALCOLOR |
                                                   rpGEOMETRYTEXTURED2));
        AtomicDefaultRenderCallBack(pAtomic);
        RpGeometrySetFlags(pGeometry, oldFlags);
    }
    else
        AtomicDefaultRenderCallBack(pAtomic);

    return pAtomic;
}

// Fix from SilentPatch (MIT, by Silent): a ped's shadow has the weapon in its hand (both, with twin pistols) and the
// jetpack on its back. PC's shadow camera draws only the ped's own clump. The weapon is placed on its bone as
// CVisibilityPlugins::RenderWeaponPedsForPC places it, and drawn when CPed::Render would draw it
static void RenderPedWeaponAndJetPackForShadow(CPed *pPed)
{
    bool bRenderWeapon = !pPed->GetPlayerData() || pPed->GetPlayerData()->m_bRenderWeapon;
    if (pPed->m_pWeaponClump && bRenderWeapon &&
        (!pPed->m_nPhysicalFlags.bIsInWater || !pPed->GetPedIntelligence()->GetTaskSwim()) &&
        !pPed->GetPedIntelligence()->GetTaskHold(false))
    {
        const bool bParachute = pPed->GetWeapon()->GetWeaponType() == WEAPONTYPE_PARACHUTE;
        RpHAnimHierarchy *pHierarchy = GetAnimHierarchyFromSkinClump((RpClump *)pPed->m_pRwObject);
        RwFrame *pWeaponFrame = RpClumpGetFrame(pPed->m_pWeaponClump);
        RwMatrix *pWeaponMatrix = RwFrameGetMatrix(pWeaponFrame);

        *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(
            pHierarchy)[RpHAnimIDGetIndex(pHierarchy, bParachute ? BONETAG_SPINE1 : BONETAG_R_HAND)];
        if (bParachute)
        {
            static RwV3d parachuteOffset = {0.1f, -0.15f, 0.0f};
            RwMatrixTranslate(pWeaponMatrix, &parachuteOffset, rwCOMBINEPRECONCAT);
            RwMatrixRotate(pWeaponMatrix, &CPedIK::YaxisIK, 90.0f, rwCOMBINEPRECONCAT);
        }
        RwFrameUpdateObjects(pWeaponFrame);
        RpClumpForAllAtomics(pPed->m_pWeaponClump, ShCamWeaponRenderCB, NULL);

        if (CWeaponInfo::GetWeaponInfo(pPed->GetWeapon()->GetWeaponType(), pPed->GetWeaponSkill())
                ->IsWeaponFlagSet(WEAPONINFO_TWIN_PISTOL))
        {
            *pWeaponMatrix = RpHAnimHierarchyGetMatrixArray(pHierarchy)[RpHAnimIDGetIndex(pHierarchy, BONETAG_L_HAND)];
            static RwV3d axis = {1.0f, 0.0f, 0.0f};
            RwMatrixRotate(pWeaponMatrix, &axis, 180.0f, rwCOMBINEPRECONCAT);
            static RwV3d trans = {0.04f, -0.05f, 0.0f};
            RwMatrixTranslate(pWeaponMatrix, &trans, rwCOMBINEPRECONCAT);
            RwFrameUpdateObjects(pWeaponFrame);
            RpClumpForAllAtomics(pPed->m_pWeaponClump, ShCamWeaponRenderCB, NULL);
        }
    }

    if (pPed->GetPedIntelligence()->GetTaskJetPack())
        pPed->GetPedIntelligence()->GetTaskJetPack()->RenderJetPack(pPed);
}

#ifdef PLATFORM_3DS
// Return the open-ride bike, BMX, or quadbike currently ridden by the player ped.
static CVehicle *GetPlayerOpenRideVehicle(CPed *pPed)
{
    if (!pPed || pPed->GetPedType() != PEDTYPE_PLAYER1)
        return NULL;
    if (!pPed->m_nPedFlags.bInVehicle || !pPed->m_pMyVehicle || !pPed->m_pMyVehicle->GetRwObject())
        return NULL;
    const int32 vehType = pPed->m_pMyVehicle->GetVehicleType();
    if (vehType == VEHICLE_TYPE_BMX || vehType == VEHICLE_TYPE_BIKE || vehType == VEHICLE_TYPE_QUADBIKE)
        return pPed->m_pMyVehicle;
    return NULL;
}

static bool IsVehicleVloAtomic(RpAtomic *pAtomic)
{
    RpAtomicCallBackRender cb = RpAtomicGetRenderCallBack(pAtomic);
    return cb == CVisibilityPlugins::RenderVehicleReallyLowDetailCB ||
           cb == CVisibilityPlugins::RenderVehicleReallyLowDetailCB_BigVehicle ||
           cb == CVisibilityPlugins::RenderVehicleLoDetailCB_Boat;
}

static void RenderSingleVehicleAtomicForShadow(RpAtomic *pAtomic)
{
    RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
    if (!pGeometry)
        return;
    RxPipeline *pOldPipe = pAtomic->pipeline;
    if (pGeometry->repEntry)
        pAtomic->pipeline = NULL;
    AtomicDefaultRenderCallBack(pAtomic);
    pAtomic->pipeline = pOldPipe;
}

static RpAtomic *FindVehicleVloAtomicCB(RpAtomic *pAtomic, void *pData)
{
    if ((RpAtomicGetFlags(pAtomic) & rpATOMICRENDER) && IsVehicleVloAtomic(pAtomic) && RpAtomicGetGeometry(pAtomic))
    {
        *(RpAtomic **)pData = pAtomic;
        return NULL;
    }
    return pAtomic;
}

static RpAtomic *RenderVehicleNonVloAtomicCB(RpAtomic *pAtomic, void *pData)
{
    (void)pData;
    if ((RpAtomicGetFlags(pAtomic) & rpATOMICRENDER) && !IsVehicleVloAtomic(pAtomic))
        RenderSingleVehicleAtomicForShadow(pAtomic);
    return pAtomic;
}

// Render a vehicle silhouette using its low-detail shell when preferred or visible component atomics.
static void RenderVehicleForShadow(CVehicle *pVehicle, bool preferVlo)
{
    if (!pVehicle || !pVehicle->GetRwObject())
        return;
    RpClump *pClump = (RpClump *)pVehicle->GetRwObject();
    if (preferVlo)
    {
        RpAtomic *pVlo = NULL;
        RpClumpForAllAtomics(pClump, FindVehicleVloAtomicCB, &pVlo);
        if (pVlo)
        {
            RenderSingleVehicleAtomicForShadow(pVlo);
            return;
        }
    }
    RpClumpForAllAtomics(pClump, RenderVehicleNonVloAtomicCB, NULL);
}

static void RenderShadowEntity3ds(CPhysical *pPhysical, CVehicle *pMountedBike, bool preferVlo)
{
    if (!pPhysical || !pPhysical->GetRwObject())
        return;
    RwObject *pObj = pPhysical->GetRwObject();
    const RwUInt32 objType = RwObjectGetType(pObj);
    if (pPhysical->GetIsTypeVehicle() && objType == rpCLUMP)
    {
        RenderVehicleForShadow((CVehicle *)pPhysical, preferVlo);
        return;
    }
    if (objType == rpCLUMP)
    {
        RpClump *pClump = (RpClump *)pObj;
        RpAtomic *pFirst = GetFirstAtomic(pClump);
        RpGeometry *pGeometry = pFirst ? RpAtomicGetGeometry(pFirst) : NULL;
        RwUInt32 oldFlags = 0;
        if (pGeometry)
        {
            oldFlags = RpGeometryGetFlags(pGeometry);
            RwUInt32 flags = oldFlags & ~(rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYLIGHT |
                                          rpGEOMETRYMODULATEMATERIALCOLOR | rpGEOMETRYTEXTURED2);
            RpGeometrySetFlags(pGeometry, flags);
        }
        RpClumpForAllAtomics(pClump, ShCamStdClumpRenderCB, NULL);
        if (pPhysical->GetIsTypePed())
            RenderPedWeaponAndJetPackForShadow((CPed *)pPhysical);
        if (pGeometry)
            RpGeometrySetFlags(pGeometry, oldFlags);
        if (pMountedBike)
            RenderVehicleForShadow(pMountedBike, false);
    }
    else if (objType == rpATOMIC)
    {
        RpAtomic *pAtomic = (RpAtomic *)pObj;
        RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
        RwUInt32 oldFlags = 0;
        if (pGeometry)
        {
            oldFlags = RpGeometryGetFlags(pGeometry);
            RwUInt32 flags = oldFlags & ~(rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYNORMALS | rpGEOMETRYLIGHT |
                                          rpGEOMETRYMODULATEMATERIALCOLOR | rpGEOMETRYTEXTURED2);
            RpGeometrySetFlags(pGeometry, flags);
        }
        RpAtomicCallBackRender pOldCB = RpAtomicGetRenderCallBack(pAtomic);
        RpAtomicSetRenderCallBack(pAtomic, AtomicDefaultRenderCallBack);
        RpAtomicRender(pAtomic);
        RpAtomicSetRenderCallBack(pAtomic, pOldCB);
        if (pGeometry)
            RpGeometrySetFlags(pGeometry, oldFlags);
    }
}
#endif

RwCamera *CShadowCamera::Update(RpClump *pClump, CPed *pPed)
{
    // RV: libGTASA declares bgColor as a CRGBA (DWARF line 259, in mobile's Update(RpClump *, bool, CPed *); Android's
    // CRGBA bgColor(255, 255, 255, 0)); declared so, it calls PC's out-of-line CRGBA::CRGBA(r, g, b, a) (7170c0), and
    // PC's function makes no such call, so PC's source didn't have it
    RwRGBA bgColor;
#ifdef PLATFORM_3DS
    // Clear black directly and draw solid white silhouette pixels to eliminate InvertRaster.
    bgColor.red = 0;
    bgColor.green = 0;
    bgColor.blue = 0;
#else
    bgColor.red = 255;
    bgColor.green = 255;
    bgColor.blue = 255;
#endif
    bgColor.alpha = 0;

    RwCameraClear(m_pShadowCamera, &bgColor, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);

    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
#ifdef PLATFORM_3DS
        // Reset render state so HUD draws from the previous frame do not corrupt shadows.
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void *)rwALPHATESTFUNCTIONALWAYS);
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
#endif
        RpGeometry *pGeometry = RpAtomicGetGeometry(GetFirstAtomic(pClump));

        RwUInt32 flags, oldFlags;
        flags = oldFlags = RpGeometryGetFlags(pGeometry);

        flags &= ~(rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYLIGHT | rpGEOMETRYMODULATEMATERIALCOLOR |
                   rpGEOMETRYTEXTURED2);

        RpGeometrySetFlags(pGeometry, flags);

        RpClumpForAllAtomics(pClump, ShCamStdClumpRenderCB, NULL);
        if (pPed)
            RenderPedWeaponAndJetPackForShadow(pPed);

        RpGeometrySetFlags(pGeometry, oldFlags);

#ifdef PLATFORM_3DS
        if (CVehicle *pMountedBike = GetPlayerOpenRideVehicle(pPed))
            RenderVehicleForShadow(pMountedBike, false);
#else
        InvertRaster();
#endif

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return m_pShadowCamera;
}

RwCamera *CShadowCamera::Update(RpAtomic *pAtomic)
{
    // RV: as the RpClump overload's bgColor (here DWARF line 356): PC's function makes no call to CRGBA::CRGBA (7170c0)
    RwRGBA bgColor;
#ifdef PLATFORM_3DS
    bgColor.red = 0;
    bgColor.green = 0;
    bgColor.blue = 0;
#else
    bgColor.red = 255;
    bgColor.green = 255;
    bgColor.blue = 255;
#endif
    bgColor.alpha = 0;

    RwCameraClear(m_pShadowCamera, &bgColor, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);

    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
#ifdef PLATFORM_3DS
        // Reset render state so HUD draws from the previous frame do not corrupt shadows.
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void *)rwALPHATESTFUNCTIONALWAYS);
        RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
#endif
        RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);

        RwUInt32 flags, oldFlags;
        flags = oldFlags = RpGeometryGetFlags(pGeometry);
        flags &= ~(rpGEOMETRYTEXTURED | rpGEOMETRYPRELIT | rpGEOMETRYNORMALS | rpGEOMETRYLIGHT |
                   rpGEOMETRYMODULATEMATERIALCOLOR | rpGEOMETRYTEXTURED2);

        RpGeometrySetFlags(pGeometry, flags);

        RpAtomicCallBackRender pOldCB = RpAtomicGetRenderCallBack(pAtomic);
        RpAtomicSetRenderCallBack(pAtomic, AtomicDefaultRenderCallBack);
        RpAtomicRender(pAtomic);
        RpAtomicSetRenderCallBack(pAtomic, pOldCB);

        RpGeometrySetFlags(pGeometry, oldFlags);

#ifndef PLATFORM_3DS
        InvertRaster();
#endif

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return m_pShadowCamera;
}

void CShadowCamera::InvertRaster()
{
    RwRaster *camRas = RwCameraGetRaster(m_pShadowCamera);
    RwReal crw = (RwReal)RwRasterGetWidth(camRas);
    RwReal crh = (RwReal)RwRasterGetHeight(camRas);

    RwReal recipZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    RwIm2DVertex vx[4];
    RwIm2DVertexSetScreenX(&vx[0], 0.0f);
    RwIm2DVertexSetScreenY(&vx[0], 0.0f);
    RwIm2DVertexSetScreenZ(&vx[0], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&vx[0], recipZ);
    RwIm2DVertexSetIntRGBA(&vx[0], 255, 255, 255, 255);

    RwIm2DVertexSetScreenX(&vx[1], 0.0f);
    RwIm2DVertexSetScreenY(&vx[1], crh);
    RwIm2DVertexSetScreenZ(&vx[1], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&vx[1], recipZ);
    RwIm2DVertexSetIntRGBA(&vx[1], 255, 255, 255, 255);

    RwIm2DVertexSetScreenX(&vx[2], crw);
    RwIm2DVertexSetScreenY(&vx[2], 0.0f);
    RwIm2DVertexSetScreenZ(&vx[2], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&vx[2], recipZ);
    RwIm2DVertexSetIntRGBA(&vx[2], 255, 255, 255, 255);

    RwIm2DVertexSetScreenX(&vx[3], crw);
    RwIm2DVertexSetScreenY(&vx[3], crh);
    RwIm2DVertexSetScreenZ(&vx[3], RwIm2DGetNearScreenZ());
    RwIm2DVertexSetRecipCameraZ(&vx[3], recipZ);
    RwIm2DVertexSetIntRGBA(&vx[3], 255, 255, 255, 255);

    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)NULL);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDINVDESTCOLOR);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);

    RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, vx, 4);

    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
}

// PC's differs from Android's: the two colours are statics (8d5218, 8d521c), the step is (end - start) / Height added
// each line, the lines stop short of Height and the right end is at Width - 1
RwRaster *CShadowCamera::MakeGradientRaster()
{
    if (!m_pShadowCamera)
        return NULL;

    RwIm2DVertex vertex[2];
    RwIm2DVertex *v0 = &vertex[0];
    RwIm2DVertex *v1 = &vertex[1];

    const float RecipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);
    const float VertZ = RwIm2DGetNearScreenZ();

    RwRaster *pRaster = GetRwRenderRaster();
    const int Width = RwRasterGetWidth(pRaster);
    const int Height = RwRasterGetHeight(pRaster);

    if (Height < 1)
        return NULL;

#ifdef PLATFORM_3DS
    // Build the shadow gradient ramp directly in linear RAM to avoid consuming VRAM.
    (void)v0;
    (void)v1;
    (void)RecipCamZ;
    (void)VertZ;
    RwRaster *pLinear = RwRasterCreate(Width, Height, 32, rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
    if (!pLinear)
        return pRaster;
    RwUInt8 *pPixels = RwRasterLock(pLinear, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH);
    if (!pPixels)
    {
        RwRasterDestroy(pLinear);
        return pRaster;
    }
    const float startColor = 128.0f;
    const float endColor = 64.0f;
    const float stepColor = (endColor - startColor) / Height;
    float currColor = startColor;
    for (int y = 0; y < Height; y++)
    {
        const RwUInt8 col = (RwUInt8)currColor;
        RwUInt8 *row = pPixels + y * RwRasterGetStride(pLinear);
        for (int x = 0; x < Width; x++)
        {
            row[x * 4 + 0] = col;
            row[x * 4 + 1] = col;
            row[x * 4 + 2] = col;
            row[x * 4 + 3] = col;
        }
        currColor += stepColor;
    }
    RwRasterUnlock(pLinear);
    RwCameraSetRaster(m_pShadowCamera, pLinear);
    if (m_pShadowTexture)
        RwTextureSetRaster(m_pShadowTexture, pLinear);
    RwRasterDestroy(pRaster);
    return pLinear;
#else
    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)NULL);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDINVDESTCOLOR);
        RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEFLAT);

        static int startColor = 128;
        static int endColor = 64;

        const float stepColor = (float)(endColor - startColor) / Height;

        float currColor = startColor;

        for (int y = 0; y < Height; y++)
        {
            const int col = currColor;

            RwIm2DVertexSetScreenX(v0, 0.0f);
            RwIm2DVertexSetScreenY(v0, y);
            RwIm2DVertexSetScreenZ(v0, VertZ);
            RwIm2DVertexSetRecipCameraZ(v0, RecipCamZ);
            RwIm2DVertexSetIntRGBA(v0, col, col, col, col);

            RwIm2DVertexSetScreenX(v1, Width - 1);
            RwIm2DVertexSetScreenY(v1, y);
            RwIm2DVertexSetScreenZ(v1, VertZ);
            RwIm2DVertexSetRecipCameraZ(v1, RecipCamZ);
            RwIm2DVertexSetIntRGBA(v1, col, col, col, col);

            RwIm2DRenderLine_BUGFIX(vertex, 2, 0, 1);

            currColor += stepColor;
        }

        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEGOURAUD);

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return pRaster;
#endif
}

void CShadowCamera::ApplyAlphaMapToRaster()
{
    RwRaster *pRaster = GetRwRenderRaster();

    if (pRaster)
    {
        int32 x = RwRasterGetWidth(pRaster);
        int32 y = RwRasterGetHeight(pRaster);

        RwImage *pImage = RwImageCreate(x, y, 32);
        if (pImage)
        {
            RwImageAllocatePixels(pImage);
            InvertRaster();
            RwImageSetFromRaster(pImage, pRaster);
            RwImageMakeMask(pImage);

            RwRasterSetFromImage(pRaster, pImage);
            RwImageDestroy(pImage);
        }
    }
}

RwRaster *CShadowCamera::ShadowRasterRender(RwV2d *_vx)
{
    RwV2d vx[2];
    vx[0].x = 0.83f;
    vx[0].y = 0.02f;
    vx[1].x = 0.98f;
    vx[1].y = 0.17f;

    if (_vx)
    {
        vx[0] = _vx[0];
        vx[1] = _vx[1];
    }

    RwCamera *camera = RwCameraGetCurrentCamera();

    RwRaster *camRas = RwCameraGetRaster(camera);
    RwReal crw = (RwReal)RwRasterGetWidth(camRas);
    RwReal crh = (RwReal)RwRasterGetHeight(camRas);

    RwReal recipCamZ = 1.0f / RwCameraGetNearClipPlane(camera);

    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)GetRwRenderRaster());

    // the products are the call's arguments, over three lines: libGTASA has two on each of 551 and 552 (13 columns
    // apart) and RwIm2DGetNearScreenZ() on 553, where Android's four `*=` statements would put them on four lines
    Im2DRenderQuad(vx[0].x * crw, vx[0].y * crh,
                   vx[1].x * crw, vx[1].y * crh,
                   RwIm2DGetNearScreenZ(), recipCamZ, 0.0f);

    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);

    return camRas;
}

RwRaster *CShadowCamera::GetRwRenderRaster()
{
    return RwCameraGetRaster(m_pShadowCamera);
}

RwTexture *CShadowCamera::GetRwRenderTexture()
{
    return m_pShadowTexture;
}

// Android's name; 0.0f there, D3D9's half texel here. cl reads it from .rdata (872670) rather than folding it
#ifdef PLATFORM_3DS
// Use zero UV offset because PICA200 centers texels at half-pixels.
const float TEXELOFFSET = 0.0f;
#else
const float TEXELOFFSET = 0.5f;
#endif

#ifdef PLATFORM_3DS
// Halve the silhouette and soften its edge in one pass, as far as PC does in nine:
// - four copies, each shifted by a texel to one corner, add up at a quarter of the light each
RwRaster *CShadowCamera::RasterResample(RwRaster *pSourceRaster)
{
    if (!m_pShadowCamera)
        return NULL;

    static const RwImVertexIndex corners[6] = {0, 2, 1, 1, 2, 3};
    RwRaster *destRaster = GetRwRenderRaster();
    const float size = (float)RwRasterGetWidth(destRaster);
    const float texel = 1.0f / RwRasterGetWidth(pSourceRaster);
    const float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    RwIm2DVertex vertices[PORT_SHARP_SHADOW_COPIES * 4];
    RwImVertexIndex indices[PORT_SHARP_SHADOW_COPIES * 6];
    for (int32 copy = 0; copy < PORT_SHARP_SHADOW_COPIES; copy++)
    {
        float shiftU, shiftV;
        PortSharpShadowCopyOffset(copy, &shiftU, &shiftV);
        for (int32 i = 0; i < 4; i++)
        {
            RwIm2DVertex *vertex = &vertices[copy * 4 + i];
            const float right = (float)(i & 1);
            const float bottom = (float)(i >> 1);
            RwIm2DVertexSetScreenX(vertex, size * right);
            RwIm2DVertexSetScreenY(vertex, size * bottom);
            RwIm2DVertexSetScreenZ(vertex, RwIm2DGetNearScreenZ());
            RwIm2DVertexSetRecipCameraZ(vertex, recipCamZ);
            RwIm2DVertexSetU(vertex, right + shiftU * texel, recipCamZ);
            RwIm2DVertexSetV(vertex, bottom + shiftV * texel, recipCamZ);
            RwIm2DVertexSetIntRGBA(vertex, PORT_SHARP_SHADOW_COPY_SHADE, PORT_SHARP_SHADOW_COPY_SHADE,
                                   PORT_SHARP_SHADOW_COPY_SHADE, 255);
        }
        for (int32 i = 0; i < 6; i++)
            indices[copy * 6 + i] = copy * 4 + corners[i];
    }

    // Offscreen passes leave the outermost texels alone, so these have to be cleared.
    RwRGBA black = {0, 0, 0, 0};
    RwCameraClear(m_pShadowCamera, &black, rwCAMERACLEARIMAGE);
    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)pSourceRaster);

        RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, vertices, PORT_SHARP_SHADOW_COPIES * 4, indices,
                                     PORT_SHARP_SHADOW_COPIES * 6);

        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return destRaster;
}
#else
RwRaster *CShadowCamera::RasterResample(RwRaster *pSourceRaster)
{
    if (!m_pShadowCamera)
        return NULL;

    RwRaster *destRaster = GetRwRenderRaster();

    float size = (float)RwRasterGetWidth(destRaster);
    float uvOffset = TEXELOFFSET / size;
    float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)pSourceRaster);

        Im2DRenderQuad(0.0f, 0.0f, size, size, RwIm2DGetNearScreenZ(), recipCamZ, uvOffset);

        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return destRaster;
}
#endif

RwRaster *CShadowCamera::RasterBlur(RwRaster *pSourceRaster, int numPass)
{
    if (m_pShadowCamera == NULL)
        return NULL;

    RwRaster *destRaster = RwCameraGetRaster(m_pShadowCamera);
    float size = (float)RwRasterGetWidth(pSourceRaster);
    float texel = 1.0f / size;
    float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    for (int32 i = 0; i < numPass; i++)
    {
        RwCameraSetRaster(m_pShadowCamera, destRaster);

        if (RwCameraBeginUpdate(m_pShadowCamera))
        {
            if (i == 0)
            {
                RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
                RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);
                RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
                RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
            }

            RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)pSourceRaster);

            Im2DRenderQuad(0.0f, 0.0f, size, size, RwIm2DGetNearScreenZ(), recipCamZ, (TEXELOFFSET + 0.5f) * texel);

            RwCameraEndUpdate(m_pShadowCamera);
        }

        RwCameraSetRaster(m_pShadowCamera, pSourceRaster);

        if (RwCameraBeginUpdate(m_pShadowCamera))
        {
            RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)destRaster);

            Im2DRenderQuad(0.0f, 0.0f, size, size, RwIm2DGetNearScreenZ(), recipCamZ, (TEXELOFFSET - 0.5f) * texel);

            if (i == numPass - 1)
            {
                RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
                RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
                RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
            }

            RwCameraEndUpdate(m_pShadowCamera);
        }
    }

    RwCameraSetRaster(m_pShadowCamera, destRaster);

    return pSourceRaster;
}

RwRaster *CShadowCamera::RasterGradient(RwRaster *pSourceRaster)
{
    RwRaster *shadowRaster = pSourceRaster;
    RwRaster *gradientRaster = GetRwRenderRaster();

    float size = (float)RwRasterGetWidth(pSourceRaster);
    float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    RwCameraSetRaster(m_pShadowCamera, pSourceRaster);

    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDZERO);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDSRCCOLOR);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)gradientRaster);

        Im2DRenderQuad(0.0f, 0.0f, size, size, RwIm2DGetNearScreenZ(), recipCamZ, 0.0f);

        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
        RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);

        RwCameraEndUpdate(m_pShadowCamera);
    }

    RwCameraSetRaster(m_pShadowCamera, gradientRaster);

    return shadowRaster;
}

// From the binary: Android's has another shape, four quads drawn with no camera update, which faults here as nothing's being rendered to.
// Each vertex is set in full (position, depth, colour, then its 1/z), and the indices only after them
RwRaster *CShadowCamera::DrawOutlineBorder(const RwRGBA &color)
{
    RwRaster *pRaster = RwCameraGetRaster(m_pShadowCamera);
    const float size = (float)RwRasterGetWidth(pRaster) - 1.0f;
    const float screenZ = RwIm2DGetNearScreenZ();
    const float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_pShadowCamera);

    RwIm2DVertex verts[4];

    RwIm2DVertexSetScreenX(&verts[0], 0.0f);
    RwIm2DVertexSetScreenY(&verts[0], 0.0f);
    RwIm2DVertexSetScreenZ(&verts[0], screenZ);
    RwIm2DVertexSetIntRGBA(&verts[0], color.red, color.green, color.blue, color.alpha);
    RwIm2DVertexSetRecipCameraZ(&verts[0], recipCamZ);

    RwIm2DVertexSetScreenX(&verts[1], size);
    RwIm2DVertexSetScreenY(&verts[1], 0.0f);
    RwIm2DVertexSetScreenZ(&verts[1], screenZ);
    RwIm2DVertexSetIntRGBA(&verts[1], color.red, color.green, color.blue, color.alpha);
    RwIm2DVertexSetRecipCameraZ(&verts[1], recipCamZ);

    RwIm2DVertexSetScreenX(&verts[2], size);
    RwIm2DVertexSetScreenY(&verts[2], size);
    RwIm2DVertexSetScreenZ(&verts[2], screenZ);
    RwIm2DVertexSetIntRGBA(&verts[2], color.red, color.green, color.blue, color.alpha);
    RwIm2DVertexSetRecipCameraZ(&verts[2], recipCamZ);

    RwIm2DVertexSetScreenX(&verts[3], 0.0f);
    RwIm2DVertexSetScreenY(&verts[3], size);
    RwIm2DVertexSetScreenZ(&verts[3], screenZ);
    RwIm2DVertexSetIntRGBA(&verts[3], color.red, color.green, color.blue, color.alpha);
    RwIm2DVertexSetRecipCameraZ(&verts[3], recipCamZ);

    RwImVertexIndex indices[5] = {0, 1, 2, 3, 0};

    if (RwCameraBeginUpdate(m_pShadowCamera))
    {
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)NULL);

        RwIm2DRenderIndexedPrimitive_BUGFIX(rwPRIMTYPEPOLYLINE, verts, 4, indices, 5);

        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);

        RwCameraEndUpdate(m_pShadowCamera);
    }

    return pRaster;
}

CRealTimeShadow::CRealTimeShadow()
{
    m_pPhysical = NULL;
    m_rpObjectType = -1;
    m_pDirectionalLight = NULL;
    m_nNumBlurPass = 0;
    m_bAAResample = false;
    m_bGradientDistDisappear = false;
    m_usedThisFrame = false;
    m_fadeVal = 0;
#ifdef PLATFORM_3DS
    m_bAtlasSlot = false;
    m_bUseTiltedProj = false;
    m_bUniformShade = false;
    m_atlasSlotIndex = -1;
    m_vecQuadCenter.x = 0.0f;
    m_vecQuadCenter.y = 0.0f;
    m_vecQuadForward.x = 0.0f;
    m_vecQuadForward.y = 0.0f;
    m_vecQuadSide.x = 0.0f;
    m_vecQuadSide.y = 0.0f;
    m_fUvMinU = 0.0f;
    m_fUvMinV = 0.0f;
    m_fUvMaxU = 1.0f;
    m_fUvMaxV = 1.0f;
    m_pAtlasTexture = NULL;
#endif
}

CRealTimeShadow::~CRealTimeShadow()
{
    Destroy();
}

bool CRealTimeShadow::Create(bool bResampleRaster, int NumBlurPass, bool bGradientDistDisappear)
{
    m_pDirectionalLight = RpLightCreate(rpLIGHTDIRECTIONAL);
    if (!m_pDirectionalLight)
        return false;

    RwRGBAReal color;
    color.blue = 0.8f;
    color.green = 0.8f;
    color.red = 0.8f;
    color.alpha = 0.0f;
    RpLightSetColor(m_pDirectionalLight, &color);

    RpLightSetFrame(m_pDirectionalLight, RwFrameCreate());

#ifdef PLATFORM_3DS
    const bool newModel = !PortVfxGetOldModelLimits();
    if (!m_ShadowCamera.Create(PortSharpShadowSilRes(newModel)))
#else
    if (!m_ShadowCamera.Create(REALTIME_SHADOW_CAMERA_RES))
#endif
    {
        Destroy();
        return false;
    }

    m_nNumBlurPass = NumBlurPass;
    m_bAAResample = bResampleRaster;
    m_bGradientDistDisappear = bGradientDistDisappear;

#ifdef PLATFORM_3DS
    if (m_bAAResample && !m_ResampleCamera.Create(PortSharpShadowSoftRes(newModel)))
#else
    if (m_bAAResample && !m_ResampleCamera.Create(REALTIME_SHADOW_RESAMPLE_RES))
#endif
    {
        Destroy();
        return false;
    }

    m_ShadowCamera.SetLight(m_pDirectionalLight);

    return true;
}

#ifdef PLATFORM_3DS
// Create a lightweight shadow slot backed only by a directional light for shared atlas rendering.
bool CRealTimeShadow::CreateAtlasSlot()
{
    m_pDirectionalLight = RpLightCreate(rpLIGHTDIRECTIONAL);
    if (!m_pDirectionalLight)
        return false;

    RwRGBAReal color;
    color.blue = 0.8f;
    color.green = 0.8f;
    color.red = 0.8f;
    color.alpha = 0.0f;
    RpLightSetColor(m_pDirectionalLight, &color);
    RpLightSetFrame(m_pDirectionalLight, RwFrameCreate());

    m_bAtlasSlot = true;
    m_bAAResample = false;
    m_nNumBlurPass = 0;
    m_bGradientDistDisappear = false;
    return RpLightGetFrame(m_pDirectionalLight) != NULL;
}

RwFrame *CRealTimeShadow::SetLightBasis(const float right[3], const float up[3], const float at[3], bool bUpdateCamera)
{
    RwFrame *pFrame = m_pDirectionalLight ? RpLightGetFrame(m_pDirectionalLight) : NULL;
    if (!pFrame)
        return NULL;

    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    pMatrix->right.x = right[0];
    pMatrix->right.y = right[1];
    pMatrix->right.z = right[2];
    pMatrix->up.x = up[0];
    pMatrix->up.y = up[1];
    pMatrix->up.z = up[2];
    pMatrix->at.x = at[0];
    pMatrix->at.y = at[1];
    pMatrix->at.z = at[2];
    RwMatrixUpdate(pMatrix);
    RwFrameUpdateObjects(pFrame);

    if (bUpdateCamera && m_ShadowCamera.GetRwCamera())
        m_ShadowCamera.SetLight(m_pDirectionalLight);

    return pFrame;
}
#endif

bool CRealTimeShadow::SetShadowedObject(CPhysical *pPhysical)
{
    m_pPhysical = pPhysical;
#ifdef PLATFORM_3DS
    m_bUseTiltedProj = false;
    m_bUniformShade = false;
    m_atlasSlotIndex = -1;
    m_pAtlasTexture = NULL;
#endif
    RwObject *pShadowedObject = pPhysical->GetRwObject();

    if (pShadowedObject == NULL)
        return false;

    m_rpObjectType = RwObjectGetType(pShadowedObject);

    if (m_rpObjectType <= 0 || m_rpObjectType > rpCLUMP)
    {
#ifdef PLATFORM_3DS
        if (m_bAtlasSlot)
        {
            m_pPhysical = NULL;
            m_rpObjectType = -1;
            return false;
        }
#endif
        Destroy();
        return false;
    }

#ifdef PLATFORM_3DS
    if (pPhysical->GetIsTypeVehicle())
    {
        CVehicle *pVeh = (CVehicle *)pPhysical;
        const CColModel &col = pVeh->GetColModel();
        const CVector &off = col.GetBoundOffset();
        m_ClumpBoundingSphere.center.x = off.x;
        m_ClumpBoundingSphere.center.y = off.y;
        m_ClumpBoundingSphere.center.z = off.z;
        m_ClumpBoundingSphere.radius = col.GetBoundRadius();
        if (m_ClumpBoundingSphere.radius < 1.0f)
            m_ClumpBoundingSphere.radius = 1.0f;
        const CVector worldCenter = pVeh->GetMatrix() * off;
        m_ClumpWorldBoundingSphere.center.x = worldCenter.x;
        m_ClumpWorldBoundingSphere.center.y = worldCenter.y;
        m_ClumpWorldBoundingSphere.center.z = worldCenter.z;
        m_ClumpWorldBoundingSphere.radius = m_ClumpBoundingSphere.radius;
    }
    else
#endif
    switch (m_rpObjectType)
    {
    case rpCLUMP:
    {
        RpClump *pClump = (RpClump *)pShadowedObject;
        RpClumpGetBoundingSphere(pClump, &m_ClumpBoundingSphere, true);

        m_ClumpWorldBoundingSphere.radius = m_ClumpBoundingSphere.radius;
        RwV3dTransformPoints(&m_ClumpWorldBoundingSphere.center, &m_ClumpBoundingSphere.center, 1,
                             RwFrameGetMatrix(RpClumpGetFrame(pClump)));
    }
    break;
    case rpATOMIC:
    {
        RpAtomic *pAtomic = (RpAtomic *)pShadowedObject;
        m_ClumpBoundingSphere = *RpAtomicGetBoundingSphere(pAtomic);

        m_ClumpWorldBoundingSphere.radius = m_ClumpBoundingSphere.radius;
        RwV3dTransformPoints(&m_ClumpWorldBoundingSphere.center, &m_ClumpBoundingSphere.center, 1,
                             RwFrameGetMatrix(RpAtomicGetFrame(pAtomic)));
    }
    break;
    }

#ifdef PLATFORM_3DS
    if (m_ShadowCamera.GetRwCamera())
    {
        m_ShadowCamera.SetFrustum(1.1f * m_ClumpBoundingSphere.radius);
        m_ShadowCamera.SetCenter(&m_ClumpWorldBoundingSphere.center);
    }
#else
    m_ShadowCamera.SetFrustum(1.1f * m_ClumpBoundingSphere.radius);
    m_ShadowCamera.SetCenter(&m_ClumpWorldBoundingSphere.center);
#endif

    return true;
}

RwFrame *CRealTimeShadow::SetLightProperties(float Azimuth, float Elevation, bool bUpdateCamera)
{
    const RwV3d Xaxis = {1.0f, 0.0f, 0.0f};
    const RwV3d Yaxis = {0.0f, 1.0f, 0.0f};

    RwFrame *pFrame = RpLightGetFrame(m_pDirectionalLight);
    if (!pFrame)
        return NULL;

    RwFrameRotate(pFrame, &Yaxis, Azimuth, rwCOMBINEREPLACE);
    RwFrameRotate(pFrame, &Xaxis, -90.0f, rwCOMBINEPOSTCONCAT);

#ifdef PLATFORM_3DS
    if (bUpdateCamera && m_ShadowCamera.GetRwCamera())
#else
    if (bUpdateCamera)
#endif
        m_ShadowCamera.SetLight(m_pDirectionalLight);

    return pFrame;
}

void CRealTimeShadow::Destroy()
{
    m_ShadowCamera.Destroy();
    m_ResampleCamera.Destroy();

    m_pPhysical = NULL;
    m_rpObjectType = -1;
#ifdef PLATFORM_3DS
    m_bAtlasSlot = false;
    m_bUseTiltedProj = false;
    m_bUniformShade = false;
    m_atlasSlotIndex = -1;
    m_pAtlasTexture = NULL;
#endif

    if (m_pDirectionalLight)
    {
        RwFrame *frame = RpLightGetFrame(m_pDirectionalLight);
        RpLightSetFrame(m_pDirectionalLight, NULL);
        RwFrameDestroy(frame);
        RpLightDestroy(m_pDirectionalLight);
        m_pDirectionalLight = NULL;
    }
}

CShadowCamera *CRealTimeShadow::GetShadowCamera()
{
    return &m_ShadowCamera;
}

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_UPDATE_PARTS)
static unsigned CountFrameObjects(RwFrame *frame)
{
    unsigned objects = 0;
    RwLLLink *end = rwLinkListGetTerminator(&frame->objectList);
    for (RwLLLink *link = rwLinkListGetFirstLLLink(&frame->objectList); link != end; link = rwLLLinkGetNext(link))
        objects++;
    return objects;
}

// Count dirty frames, LTM rebuilds, and synced objects matching basync traversal.
static void CountSyncFrames(RwFrame *frame, RwInt32 flags, bool ltm, unsigned *counts)
{
    for (; frame; frame = frame->next)
    {
        RwInt32 accumulated = flags | rwObjectGetPrivateFlags(frame);
        counts[1]++;
        if (ltm && (accumulated & rwFRAMEPRIVATESUBTREESYNCLTM))
            counts[2]++;
        counts[3] += CountFrameObjects(frame);
        CountSyncFrames(frame->child, accumulated, ltm, counts);
    }
}

static RpAtomic *FrameAtomic(RwFrame *frame, bool siblings)
{
    for (; frame; frame = siblings ? frame->next : NULL)
    {
        RwLLLink *end = rwLinkListGetTerminator(&frame->objectList);
        for (RwLLLink *link = rwLinkListGetFirstLLLink(&frame->objectList); link != end; link = rwLLLinkGetNext(link))
        {
            RwObject *object = (RwObject *)rwLLLinkGetData(link, RwObjectHasFrame, lFrame);
            if (RwObjectGetType(object) == rpATOMIC)
                return (RpAtomic *)object;
        }
        RpAtomic *atomic = FrameAtomic(frame->child, true);
        if (atomic)
            return atomic;
    }
    return NULL;
}

// Skinned clump, other clump, lone atomic, none
static int RootKind(RwFrame *root)
{
    RpAtomic *atomic = FrameAtomic(root, false);
    if (!atomic)
        return 3;
    if (RpAtomicGetGeometry(atomic) && RpSkinGeometryGetSkin(RpAtomicGetGeometry(atomic)))
        return 0;
    return RpAtomicGetClump(atomic) ? 1 : 2;
}

static void CountDirtyFrames()
{
    unsigned counts[4] = {0, 0, 0, 0};
    RwLLLink *end = rwLinkListGetTerminator(&RWSRCGLOBAL(dirtyFrameList));
    for (RwLLLink *link = rwLinkListGetFirstLLLink(&RWSRCGLOBAL(dirtyFrameList)); link != end;
         link = rwLLLinkGetNext(link))
    {
        RwFrame *root = rwLLLinkGetData(link, RwFrame, inDirtyListLink);
        RwInt32 flags = rwObjectGetPrivateFlags(root);
        unsigned before[3] = {counts[0], counts[1], counts[2]};
        counts[0]++;
        counts[1]++;
        counts[3] += CountFrameObjects(root);
        CountSyncFrames(root->child, flags & rwFRAMEPRIVATESUBTREESYNCLTM,
                        (flags & rwFRAMEPRIVATEHIERARCHYSYNCLTM) != 0, counts);
        int kind = PORT_UPDATE_COUNT_SYNC_KIND_FIRST + RootKind(root) * 3;
        for (int i = 0; i < 3; i++)
            PORT_UPDATE_PART_ADD(kind + i, counts[i] - before[i]);
    }
    PORT_UPDATE_PART_ADD(PORT_UPDATE_COUNT_SYNC_ROOTS, counts[0]);
    PORT_UPDATE_PART_ADD(PORT_UPDATE_COUNT_SYNC_FRAMES, counts[1]);
    PORT_UPDATE_PART_ADD(PORT_UPDATE_COUNT_SYNC_LTMS, counts[2]);
    PORT_UPDATE_PART_ADD(PORT_UPDATE_COUNT_SYNC_OBJECTS, counts[3]);
}
#endif

#ifdef PLATFORM_3DS
// Sync bounds, sun-aligned light orientation, and ground projection quad before rendering.
bool CRealTimeShadow::PrepareFrame3ds(bool updateOwnCamera, float *outFrustum, RwV3d *outCenter,
                                      CVehicle **outMountedBike)
{
    *outMountedBike = NULL;
    if (!m_pPhysical || !m_pPhysical->GetRwObject())
        return false;

    const CVector &sunToSkyVec = CTimeCycle::m_VectorToSun[CTimeCycle::m_CurrentStoredValue];
    const float sunToSky[3] = {sunToSkyVec.x, sunToSkyVec.y, sunToSkyVec.z};

    if (m_pPhysical->GetIsTypeVehicle())
    {
        CVehicle *pVeh = (CVehicle *)m_pPhysical;
        const CColModel &col = pVeh->GetColModel();
        const CVector worldCenter = pVeh->GetMatrix() * col.GetBoundOffset();
        float radius = col.GetBoundRadius();
        if (radius < 1.0f)
            radius = 1.0f;

        m_ClumpWorldBoundingSphere.center.x = worldCenter.x;
        m_ClumpWorldBoundingSphere.center.y = worldCenter.y;
        m_ClumpWorldBoundingSphere.center.z = worldCenter.z;
        m_ClumpWorldBoundingSphere.radius = radius;

        const float centerArr[3] = {worldCenter.x, worldCenter.y, worldCenter.z};
        const float groundZ = pVeh->GetPosition().z + col.GetBoundBoxMin().z;
        const float heightAboveGround = worldCenter.z - groundZ;
        float right[3], up[3], at[3], quadCenter[2], quadFwd[2], quadSide[2], frustumRadius;
        PortShadowTiltedBasisAndQuad(sunToSky, centerArr, radius, heightAboveGround, right, up, at, quadCenter, quadFwd,
                                     quadSide, &frustumRadius);
        SetLightBasis(right, up, at, updateOwnCamera);
        m_bUseTiltedProj = true;
        m_bUniformShade = true;
        m_vecQuadCenter.x = quadCenter[0];
        m_vecQuadCenter.y = quadCenter[1];
        m_vecQuadForward.x = quadFwd[0];
        m_vecQuadForward.y = quadFwd[1];
        m_vecQuadSide.x = quadSide[0];
        m_vecQuadSide.y = quadSide[1];
        *outFrustum = frustumRadius;
        *outCenter = m_ClumpWorldBoundingSphere.center;
        return true;
    }

    RwObject *pObj = m_pPhysical->GetRwObject();
    const RwUInt32 objType = RwObjectGetType(pObj);
    RwFrame *pFrame = (objType == rpCLUMP) ? RpClumpGetFrame((RpClump *)pObj) : RpAtomicGetFrame((RpAtomic *)pObj);
    RwV3d pedWorldCenter;
    RwV3dTransformPoints(&pedWorldCenter, &m_ClumpBoundingSphere.center, 1, RwFrameGetMatrix(pFrame));

    CVehicle *pBike = m_pPhysical->GetIsTypePed() ? GetPlayerOpenRideVehicle((CPed *)m_pPhysical) : NULL;
    if (pBike)
    {
        const CColModel &bikeCol = pBike->GetColModel();
        const CVector bikeCenter = pBike->GetMatrix() * bikeCol.GetBoundOffset();
        float bikeRadius = bikeCol.GetBoundRadius();
        if (bikeRadius < 1.0f)
            bikeRadius = 1.0f;

        const float pedArr[3] = {pedWorldCenter.x, pedWorldCenter.y, pedWorldCenter.z};
        const float bikeArr[3] = {bikeCenter.x, bikeCenter.y, bikeCenter.z};
        float combinedCenter[3];
        float combinedRadius;
        PortShadowCombineSpheres(pedArr, m_ClumpBoundingSphere.radius, bikeArr, bikeRadius, combinedCenter,
                                 &combinedRadius);

        m_ClumpWorldBoundingSphere.center.x = combinedCenter[0];
        m_ClumpWorldBoundingSphere.center.y = combinedCenter[1];
        m_ClumpWorldBoundingSphere.center.z = combinedCenter[2];
        m_ClumpWorldBoundingSphere.radius = combinedRadius;

        const float groundZ = pBike->GetPosition().z + bikeCol.GetBoundBoxMin().z;
        const float heightAboveGround = combinedCenter[2] - groundZ;
        float right[3], up[3], at[3], quadCenter[2], quadFwd[2], quadSide[2], frustumRadius;
        PortShadowTiltedBasisAndQuad(sunToSky, combinedCenter, combinedRadius, heightAboveGround, right, up, at,
                                     quadCenter, quadFwd, quadSide, &frustumRadius);
        SetLightBasis(right, up, at, updateOwnCamera);
        m_bUseTiltedProj = true;
        m_bUniformShade = true;
        m_vecQuadCenter.x = quadCenter[0];
        m_vecQuadCenter.y = quadCenter[1];
        m_vecQuadForward.x = quadFwd[0];
        m_vecQuadForward.y = quadFwd[1];
        m_vecQuadSide.x = quadSide[0];
        m_vecQuadSide.y = quadSide[1];
        *outFrustum = frustumRadius;
        *outCenter = m_ClumpWorldBoundingSphere.center;
        *outMountedBike = pBike;
        return true;
    }

    m_ClumpWorldBoundingSphere.center = pedWorldCenter;
    m_ClumpWorldBoundingSphere.radius = m_ClumpBoundingSphere.radius;
    m_bUseTiltedProj = false;
    m_bUniformShade = false;
    const CVector negSun = -sunToSkyVec;
    const float azimuth = RADTODEG(CMaths::ATan2(negSun.x, negSun.y));
    const float elevation = RADTODEG(CMaths::ATan2(negSun.y, negSun.z));
    SetLightProperties(azimuth, -elevation, updateOwnCamera);
    *outFrustum = 1.1f * m_ClumpBoundingSphere.radius;
    *outCenter = pedWorldCenter;
    return true;
}
#endif

RwTexture *CRealTimeShadow::Update()
{
#ifdef PLATFORM_3DS
    float frustumRadius = 1.1f * m_ClumpBoundingSphere.radius;
    RwV3d center = m_ClumpWorldBoundingSphere.center;
    CVehicle *pMountedBike = NULL;
    if (!PrepareFrame3ds(true, &frustumRadius, &center, &pMountedBike))
        return GetShadowRwTexture();

    m_atlasSlotIndex = -1;
    m_pAtlasTexture = NULL;
    m_fUvMinU = 0.0f;
    m_fUvMinV = 0.0f;
    m_fUvMaxU = 1.0f;
    m_fUvMaxV = 1.0f;
    m_ShadowCamera.SetFrustum(frustumRadius);
    m_ShadowCamera.SetCenter(&center);
#else
    switch (m_rpObjectType)
    {
    case rpCLUMP:
    {
        RpAtomic *pAtomic = (RpAtomic *)m_pPhysical->GetRwObject();
        RwFrame *frame = RpAtomicGetFrame(pAtomic);
        RwMatrix *matrix = RwFrameGetMatrix(frame);
        RwV3dTransformPoints(&m_ClumpWorldBoundingSphere.center, &m_ClumpBoundingSphere.center, 1, matrix);
    }
    break;
    case rpATOMIC:
    {
        RpAtomic *pAtomic = (RpAtomic *)m_pPhysical->GetRwObject();
        RwFrame *frame = RpAtomicGetFrame(pAtomic);
        RwMatrix *matrix = RwFrameGetMatrix(frame);
        RwV3dTransformPoints(&m_ClumpWorldBoundingSphere.center, &m_ClumpBoundingSphere.center, 1, matrix);
    }
    break;
    }

    m_ShadowCamera.SetCenter(&m_ClumpWorldBoundingSphere.center);
#endif

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_UPDATE_PARTS)
    // Flush dirty frames before RwCameraBeginUpdate so shadow-pass frame sync timing stays separate.
    CountDirtyFrames();
    PORT_UPDATE_PART(PORT_UPDATE_SHADOW_SYNC, _rwFrameSyncDirty());
    bool begunBefore = PortUpdateFrameBegun();
#endif
    switch (m_rpObjectType)
    {
    case rpCLUMP:
        // Fix from SilentPatch (MIT, by Silent): a ped's weapon and jetpack are drawn into its shadow too
        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_DRAW,
                         m_ShadowCamera.Update((RpClump *)m_pPhysical->GetRwObject(),
                                               m_pPhysical->GetIsTypePed() ? (CPed *)m_pPhysical : NULL));
        break;
    case rpATOMIC:
        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_DRAW, m_ShadowCamera.Update((RpAtomic *)m_pPhysical->GetRwObject()));
        break;
    }

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_UPDATE_PARTS)
    PortUpdateShadowDrawn(begunBefore);
#endif
    RwRaster *shadowRaster = m_ShadowCamera.GetRwRenderRaster();

    if (m_bAAResample)
        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_RESAMPLE, shadowRaster = m_ResampleCamera.RasterResample(shadowRaster));

    if (m_nNumBlurPass > 0)
        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_BLUR,
                         shadowRaster = g_realTimeShadowMan.m_IPCameraMB.RasterBlur(shadowRaster, m_nNumBlurPass));

    if (m_bGradientDistDisappear)
        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_GRADIENT, g_realTimeShadowMan.m_IPCameraGradient.RasterGradient(shadowRaster));

    return GetShadowRwTexture();
}

RwTexture *CRealTimeShadow::GetShadowRwTexture()
{
#ifdef PLATFORM_3DS
    if (m_pAtlasTexture)
        return m_pAtlasTexture;
#endif
    if (m_bAAResample)
        return m_ResampleCamera.GetRwRenderTexture();

    return m_ShadowCamera.GetRwRenderTexture();
}

void CRealTimeShadow::DrawBorderAroundTexture(const RwRGBA &borderColor)
{
    if (m_bAAResample)
        m_ResampleCamera.DrawOutlineBorder(borderColor);
    else
        m_ShadowCamera.DrawOutlineBorder(borderColor);
}

void CRealTimeShadow::Render(int32 shadowNum, float ShadowStrength)
{
    int32 xPos = shadowNum % 4;
    int32 yPos = shadowNum / 4;

    RwV2d vx[2];
    vx[0].x = xPos * 0.2f + 0.02f;
    vx[0].y = yPos * 0.2f + 0.02f;
    vx[1].x = xPos * 0.2f + 0.22f;
    vx[1].y = yPos * 0.2f + 0.22f;

    if (m_bAAResample)
        m_ResampleCamera.ShadowRasterRender(vx);
    else
        m_ShadowCamera.ShadowRasterRender(vx);
}

RwBool Im2DRenderQuad(RwReal x1, RwReal y1, RwReal x2, RwReal y2, RwReal z, RwReal recipCamZ, RwReal uvOffset)
{
    RwIm2DVertex vx[4];

    RwIm2DVertexSetScreenX(&vx[0], x1);
    RwIm2DVertexSetScreenY(&vx[0], y1);
    RwIm2DVertexSetScreenZ(&vx[0], z);
    RwIm2DVertexSetIntRGBA(&vx[0], 255, 255, 255, 255);
    RwIm2DVertexSetRecipCameraZ(&vx[0], recipCamZ);
    RwIm2DVertexSetU(&vx[0], uvOffset, recipCamZ);
    RwIm2DVertexSetV(&vx[0], uvOffset, recipCamZ);

    RwIm2DVertexSetScreenX(&vx[1], x1);
    RwIm2DVertexSetScreenY(&vx[1], y2);
    RwIm2DVertexSetScreenZ(&vx[1], z);
    RwIm2DVertexSetIntRGBA(&vx[1], 255, 255, 255, 255);
    RwIm2DVertexSetRecipCameraZ(&vx[1], recipCamZ);
    RwIm2DVertexSetU(&vx[1], uvOffset, recipCamZ);
    RwIm2DVertexSetV(&vx[1], 1.0f + uvOffset, recipCamZ);

    RwIm2DVertexSetScreenX(&vx[2], x2);
    RwIm2DVertexSetScreenY(&vx[2], y1);
    RwIm2DVertexSetScreenZ(&vx[2], z);
    RwIm2DVertexSetIntRGBA(&vx[2], 255, 255, 255, 255);
    RwIm2DVertexSetRecipCameraZ(&vx[2], recipCamZ);
    RwIm2DVertexSetU(&vx[2], 1.0f + uvOffset, recipCamZ);
    RwIm2DVertexSetV(&vx[2], uvOffset, recipCamZ);

    RwIm2DVertexSetScreenX(&vx[3], x2);
    RwIm2DVertexSetScreenY(&vx[3], y2);
    RwIm2DVertexSetScreenZ(&vx[3], z);
    RwIm2DVertexSetIntRGBA(&vx[3], 255, 255, 255, 255);
    RwIm2DVertexSetRecipCameraZ(&vx[3], recipCamZ);
    RwIm2DVertexSetU(&vx[3], 1.0f + uvOffset, recipCamZ);
    RwIm2DVertexSetV(&vx[3], 1.0f + uvOffset, recipCamZ);

    RwIm2DRenderPrimitive_BUGFIX(rwPRIMTYPETRISTRIP, vx, 4);

    return TRUE;
}

CRealTimeShadowManager::CRealTimeShadowManager()
{
    m_initialised = false;
    m_needReinit = false;
#ifdef PLATFORM_3DS
    m_bAtlasNewModel = false;
    m_bStandaloneNewModel = false;
    m_nNumAtlasCandidates = 0;
#endif

    for (int32 i = 0; i < MAX_NUM_REALTIME_SHADOWS; i++)
    {
        m_pRealTimeShadows[i] = NULL;
    }
}

CRealTimeShadowManager::~CRealTimeShadowManager()
{
}

void CRealTimeShadowManager::Init()
{
    if (m_initialised)
        return;

#ifdef PLATFORM_3DS
    const bool newModel = !PortVfxGetOldModelLimits();
    // Allocate slot 0 for standalone mode and lightweight slots 1..5 for the shared atlas.
    m_pRealTimeShadows[0] = new CRealTimeShadow;
    m_pRealTimeShadows[0]->Create(true, 0, false);
    PortRenderMarkOffscreenTarget(m_pRealTimeShadows[0]->m_ShadowCamera.GetRwRenderRaster(), true);
    PortRenderMarkOffscreenTarget(m_pRealTimeShadows[0]->m_ResampleCamera.GetRwRenderRaster(), false);
    m_bStandaloneNewModel = newModel;

    for (int32 i = 1; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++)
    {
        m_pRealTimeShadows[i] = new CRealTimeShadow;
        m_pRealTimeShadows[i]->CreateAtlasSlot();
    }

    if (m_AtlasSilCamera.Create(PortShadowAtlasSilRes(newModel)))
        PortRenderMarkOffscreenTarget(m_AtlasSilCamera.GetRwRenderRaster(), true);
    if (m_AtlasSoftCamera.Create(PortShadowAtlasSoftRes(newModel)))
        PortRenderMarkOffscreenTarget(m_AtlasSoftCamera.GetRwRenderRaster(), false);
    m_bAtlasNewModel = newModel;
    m_nNumAtlasCandidates = 0;
#else
    for (int32 i = 0; i < MAX_NUM_REALTIME_SHADOWS; i++)
    {
        m_pRealTimeShadows[i] = new CRealTimeShadow;
        m_pRealTimeShadows[i]->Create(true, REALTIME_SHADOW_BLUR_PASSES, true);
    }

    m_IPCameraMB.Create(REALTIME_SHADOW_RESAMPLE_RES);
    m_IPCameraGradient.Create(REALTIME_SHADOW_RESAMPLE_RES);

    m_IPCameraGradient.MakeGradientRaster();
#endif
    m_initialised = true;
}

void CRealTimeShadowManager::Exit()
{
    if (m_initialised)
    {
        for (int32 i = 0; i < MAX_NUM_REALTIME_SHADOWS; i++)
        {
            delete m_pRealTimeShadows[i];
            m_pRealTimeShadows[i] = NULL;
        }

        m_IPCameraMB.Destroy();
        m_IPCameraGradient.Destroy();
#ifdef PLATFORM_3DS
        m_AtlasSilCamera.Destroy();
        m_AtlasSoftCamera.Destroy();
        m_nNumAtlasCandidates = 0;
#endif
        m_initialised = false;
    }
}

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
static bool s_softShadow = true;

void PortSharpShadowSetSoft(bool soft)
{
    s_softShadow = soft;
}
#endif

#ifdef PLATFORM_3DS
void CRealTimeShadowManager::RegisterAtlasCandidate(CPhysical *pPhysical, float distSqr, float radius, bool isVehicle,
                                                    bool isPlayerVehicle)
{
    if (!m_initialised || !pPhysical || !pPhysical->GetRwObject())
        return;
    for (int32 i = 0; i < m_nNumAtlasCandidates; i++)
    {
        if (m_pAtlasCandEntities[i] == pPhysical)
        {
            if (distSqr < m_aAtlasCandidates[i].distSqr)
                m_aAtlasCandidates[i].distSqr = distSqr;
            m_aAtlasCandidates[i].isPlayerVehicle = m_aAtlasCandidates[i].isPlayerVehicle || isPlayerVehicle;
            return;
        }
    }
    if (m_nNumAtlasCandidates >= PORT_MAX_ATLAS_CANDIDATES)
        return;
    const int32 idx = m_nNumAtlasCandidates++;
    m_pAtlasCandEntities[idx] = pPhysical;
    m_aAtlasCandidates[idx].id = idx;
    m_aAtlasCandidates[idx].distSqr = distSqr;
    m_aAtlasCandidates[idx].radius = radius;
    m_aAtlasCandidates[idx].isVehicle = isVehicle;
    m_aAtlasCandidates[idx].isPlayerVehicle = isPlayerVehicle;
    m_aAtlasCandidates[idx].alreadyActive = (pPhysical->m_pRealTimeShadow != NULL);
}

void CRealTimeShadowManager::ClearAtlasCandidates()
{
    m_nNumAtlasCandidates = 0;
}

void CRealTimeShadowManager::ReleaseStandaloneTargets3ds()
{
    CRealTimeShadow *pSlot0 = m_pRealTimeShadows[0];
    if (!pSlot0)
        return;
    if (pSlot0->m_ShadowCamera.GetRwCamera())
        PortRenderReleaseOffscreenTarget(pSlot0->m_ShadowCamera.GetRwRenderRaster());
    if (pSlot0->m_ResampleCamera.GetRwCamera())
        PortRenderReleaseOffscreenTarget(pSlot0->m_ResampleCamera.GetRwRenderRaster());
}

void CRealTimeShadowManager::ReleaseAtlasTargets3ds()
{
    if (m_AtlasSilCamera.GetRwCamera())
        PortRenderReleaseOffscreenTarget(m_AtlasSilCamera.GetRwRenderRaster());
    if (m_AtlasSoftCamera.GetRwCamera())
        PortRenderReleaseOffscreenTarget(m_AtlasSoftCamera.GetRwRenderRaster());
}

void CRealTimeShadowManager::EnsureStandaloneTargets3ds(bool newModel)
{
    CRealTimeShadow *pSlot0 = m_pRealTimeShadows[0];
    if (!pSlot0 || (m_bStandaloneNewModel == newModel && pSlot0->m_ShadowCamera.GetRwCamera()))
        return;
    if (pSlot0->m_pPhysical)
        ReturnRealTimeShadow(pSlot0);
    ReleaseStandaloneTargets3ds();
    pSlot0->Destroy();
    pSlot0->Create(true, 0, false);
    if (pSlot0->m_ShadowCamera.GetRwCamera())
        PortRenderMarkOffscreenTarget(pSlot0->m_ShadowCamera.GetRwRenderRaster(), true);
    if (pSlot0->m_ResampleCamera.GetRwCamera())
        PortRenderMarkOffscreenTarget(pSlot0->m_ResampleCamera.GetRwRenderRaster(), false);
    m_bStandaloneNewModel = newModel;
}

void CRealTimeShadowManager::EnsureAtlasTargets3ds(bool newModel)
{
    if (m_bAtlasNewModel == newModel && m_AtlasSilCamera.GetRwCamera() && m_AtlasSoftCamera.GetRwCamera())
        return;
    for (int32 i = 0; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++)
    {
        if (m_pRealTimeShadows[i])
        {
            m_pRealTimeShadows[i]->m_pAtlasTexture = NULL;
            m_pRealTimeShadows[i]->m_atlasSlotIndex = -1;
        }
    }
    ReleaseAtlasTargets3ds();
    m_AtlasSilCamera.Destroy();
    m_AtlasSoftCamera.Destroy();
    if (m_AtlasSilCamera.Create(PortShadowAtlasSilRes(newModel)))
        PortRenderMarkOffscreenTarget(m_AtlasSilCamera.GetRwRenderRaster(), true);
    if (m_AtlasSoftCamera.Create(PortShadowAtlasSoftRes(newModel)))
        PortRenderMarkOffscreenTarget(m_AtlasSoftCamera.GetRwRenderRaster(), false);
    m_bAtlasNewModel = newModel;
}
#endif

void CRealTimeShadowManager::Update()
{
#ifdef PLATFORM_3DS
    PortFxClassScope portFxClass(PORT_FX_GROUND);
#endif
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_UPDATE_PARTS)
    // Flush and profile pending dirty frame syncs before shadow updates begin.
    CountDirtyFrames();
    PORT_UPDATE_PART(PORT_UPDATE_SHADOW_SYNC, _rwFrameSyncDirty());
#endif
    if (m_initialised && m_needReinit)
    {
        ReInit();
        m_needReinit = false;
    }

#ifdef PLATFORM_3DS
    if (!m_initialised)
    {
        ClearAtlasCandidates();
        return;
    }

    const bool useAtlas = PortVfxUseShadowAtlas();
    const bool useSingle = PortVfxGetRealTimeShadow();
    if (!useAtlas && !useSingle)
    {
        for (int32 i = 0; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++)
        {
            if (m_pRealTimeShadows[i])
            {
                if (m_pRealTimeShadows[i]->m_pPhysical)
                    ReturnRealTimeShadow(m_pRealTimeShadows[i]);
                m_pRealTimeShadows[i]->m_usedThisFrame = false;
            }
        }
        ReleaseStandaloneTargets3ds();
        ReleaseAtlasTargets3ds();
        if (m_IPCameraMB.GetRwCamera())
            PortRenderReleaseOffscreenTarget(m_IPCameraMB.GetRwRenderRaster());
        ClearAtlasCandidates();
        return;
    }

    const bool wantNewModel = !PortVfxGetOldModelLimits();
    if (useAtlas)
        EnsureAtlasTargets3ds(wantNewModel);

    if (useAtlas && m_AtlasSilCamera.GetRwCamera() && m_AtlasSoftCamera.GetRwCamera())
    {
        const bool atlasNewModel = m_bAtlasNewModel;
        // Keep standalone slot 0 VRAM released while the shared atlas is resident.
        ReleaseStandaloneTargets3ds();

        if (CTimeCycle::GetShadowStrength() == 0)
        {
            for (int32 i = 1; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++)
            {
                if (m_pRealTimeShadows[i] && m_pRealTimeShadows[i]->m_pPhysical)
                    ReturnRealTimeShadow(m_pRealTimeShadows[i]);
            }
            if (m_pRealTimeShadows[0])
                m_pRealTimeShadows[0]->m_usedThisFrame = false;
            ClearAtlasCandidates();
            return;
        }

        const int32 maxSlots =
            PortRenderStereoActive() ? PORT_SHADOW_ATLAS_STEREO_SLOTS : PORT_SHADOW_ATLAS_MAX_SLOTS;
        const int32 maxExtra = maxSlots - 1;
        int selectedIndices[PORT_SHADOW_ATLAS_MAX_SLOTS];
        const int numSelected =
            PortShadowAtlasSelectSlots(m_aAtlasCandidates, m_nNumAtlasCandidates, maxExtra, selectedIndices);

        bool keepSlot[PORT_SHADOW_ATLAS_MAX_SLOTS];
        bool candAssigned[PORT_SHADOW_ATLAS_MAX_SLOTS];
        bool justAssigned[PORT_SHADOW_ATLAS_MAX_SLOTS];
        for (int32 s = 0; s < PORT_SHADOW_ATLAS_MAX_SLOTS; s++)
        {
            keepSlot[s] = false;
            candAssigned[s] = false;
            justAssigned[s] = false;
        }

        for (int k = 0; k < numSelected; k++)
        {
            CPhysical *pEnt = m_pAtlasCandEntities[selectedIndices[k]];
            if (!pEnt || !pEnt->GetRwObject())
            {
                candAssigned[k] = true;
                continue;
            }
            for (int32 s = 1; s < maxSlots; s++)
            {
                if (m_pRealTimeShadows[s] && m_pRealTimeShadows[s]->m_pPhysical == pEnt)
                {
                    keepSlot[s] = true;
                    candAssigned[k] = true;
                    m_pRealTimeShadows[s]->m_usedThisFrame = true;
                    break;
                }
            }
        }

        for (int32 s = 1; s < PORT_SHADOW_ATLAS_MAX_SLOTS; s++)
        {
            if (m_pRealTimeShadows[s] && m_pRealTimeShadows[s]->m_pPhysical && !keepSlot[s])
                ReturnRealTimeShadow(m_pRealTimeShadows[s]);
        }

        for (int k = 0; k < numSelected; k++)
        {
            if (candAssigned[k])
                continue;
            CPhysical *pEnt = m_pAtlasCandEntities[selectedIndices[k]];
            if (!pEnt || !pEnt->GetRwObject() || pEnt->m_pRealTimeShadow != NULL)
                continue;
            for (int32 s = 1; s < maxSlots; s++)
            {
                CRealTimeShadow *pSlot = m_pRealTimeShadows[s];
                if (pSlot && pSlot->m_pPhysical == NULL)
                {
                    if (pSlot->SetShadowedObject(pEnt))
                    {
                        pEnt->m_pRealTimeShadow = pSlot;
                        pSlot->m_usedThisFrame = true;
                        pSlot->m_fadeVal = 0;
                        justAssigned[s] = true;
                    }
                    break;
                }
            }
        }

        // Update slot 0 (player ped) and extra slots' fade states before drawing active tiles.
        if (m_pRealTimeShadows[0] && m_pRealTimeShadows[0]->m_pPhysical)
        {
            CRealTimeShadow *pSlot0 = m_pRealTimeShadows[0];
            if (!PortVfxGetRealTimeShadow())
            {
                ReturnRealTimeShadow(pSlot0);
            }
            else
            {
                if (pSlot0->m_usedThisFrame)
                    pSlot0->m_fadeVal = pSlot0->m_fadeVal + REALTIME_SHADOW_FADE_STEP < REALTIME_SHADOW_FADE_MAX
                                            ? pSlot0->m_fadeVal + REALTIME_SHADOW_FADE_STEP
                                            : REALTIME_SHADOW_FADE_MAX;
                else
                    pSlot0->m_fadeVal = pSlot0->m_fadeVal - REALTIME_SHADOW_FADE_STEP > 0
                                            ? pSlot0->m_fadeVal - REALTIME_SHADOW_FADE_STEP
                                            : 0;
                if (pSlot0->m_fadeVal == 0)
                    ReturnRealTimeShadow(pSlot0);
            }
        }

        for (int32 s = 1; s < maxSlots; s++)
        {
            CRealTimeShadow *pSlot = m_pRealTimeShadows[s];
            if (pSlot && pSlot->m_pPhysical && !justAssigned[s])
                pSlot->m_fadeVal = REALTIME_SHADOW_FADE_MAX;
        }

        int32 activeSlots[PORT_SHADOW_ATLAS_MAX_SLOTS];
        float slotFrustum[PORT_SHADOW_ATLAS_MAX_SLOTS];
        RwV3d slotCenter[PORT_SHADOW_ATLAS_MAX_SLOTS];
        CVehicle *slotBike[PORT_SHADOW_ATLAS_MAX_SLOTS];
        int32 numActive = 0;

        for (int32 s = 0; s < maxSlots; s++)
        {
            CRealTimeShadow *pSlot = m_pRealTimeShadows[s];
            if (!pSlot || !pSlot->m_pPhysical || pSlot->m_fadeVal <= 0)
                continue;
            if (!pSlot->PrepareFrame3ds(false, &slotFrustum[s], &slotCenter[s], &slotBike[s]))
                continue;
            activeSlots[numActive++] = s;
        }

        if (numActive > 0)
        {
#ifdef GTASA_3DS_TEST_HARNESS
            const bool softActive = s_softShadow;
#else
            const bool softActive = true;
#endif
#ifdef GTASA_3DS_UPDATE_PARTS
            CountDirtyFrames();
            PORT_UPDATE_PART(PORT_UPDATE_SHADOW_SYNC, _rwFrameSyncDirty());
            bool begunBefore = PortUpdateFrameBegun();
#endif
            // Pass 1: draw every active caster into its atlas silhouette tile in one split.
            RwRGBA black = {0, 0, 0, 0};
            RwCameraClear(m_AtlasSilCamera.GetRwCamera(), &black, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
            if (RwCameraBeginUpdate(m_AtlasSilCamera.GetRwCamera()))
            {
                RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
                RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
                RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
                RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
                RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
                RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void *)rwALPHATESTFUNCTIONALWAYS);
                RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
                RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
                RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDZERO);

                CVehicle *pPlayerVeh = FindPlayerVehicle();
                for (int32 a = 0; a < numActive; a++)
                {
                    const int32 s = activeSlots[a];
                    CRealTimeShadow *pSlot = m_pRealTimeShadows[s];
                    const PortShadowAtlasTile tile = PortShadowAtlasGetTileForModel(s, atlasNewModel);
                    m_AtlasSilCamera.SetLight(pSlot->m_pDirectionalLight);
                    m_AtlasSilCamera.SetFrustum(slotFrustum[s]);
                    m_AtlasSilCamera.SetCenter(&slotCenter[s]);
                    PortRenderSetOffscreenTile(m_AtlasSilCamera.GetRwCamera(), tile.silX, tile.silY, tile.silSize,
                                               tile.silSize);
                    const bool preferVlo =
                        pSlot->m_pPhysical->GetIsTypeVehicle() && ((CVehicle *)pSlot->m_pPhysical != pPlayerVeh);
                    PORT_UPDATE_PART(PORT_UPDATE_SHADOW_DRAW,
                                     RenderShadowEntity3ds(pSlot->m_pPhysical, slotBike[s], preferVlo));
                }
                PortRenderClearOffscreenTile();
                RwCameraEndUpdate(m_AtlasSilCamera.GetRwCamera());
            }
#ifdef GTASA_3DS_UPDATE_PARTS
            PortUpdateShadowDrawn(begunBefore);
#endif

            // Pass 2: soften all active atlas tiles into the soft shadow atlas in one split.
            if (softActive)
            {
                static const RwImVertexIndex corners[6] = {0, 2, 1, 1, 2, 3};
                RwRaster *pSilRaster = m_AtlasSilCamera.GetRwRenderRaster();
                const float invSil = 1.0f / (float)PortShadowAtlasSilSize(atlasNewModel);
                const float recipCamZ = 1.0f / RwCameraGetNearClipPlane(m_AtlasSoftCamera.GetRwCamera());
                const float screenZ = RwIm2DGetNearScreenZ();

                RwCameraClear(m_AtlasSoftCamera.GetRwCamera(), &black, rwCAMERACLEARIMAGE);
                if (RwCameraBeginUpdate(m_AtlasSoftCamera.GetRwCamera()))
                {
                    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
                    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
                    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
                    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
                    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
                    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)pSilRaster);

                    for (int32 a = 0; a < numActive; a++)
                    {
                        const int32 s = activeSlots[a];
                        const PortShadowAtlasTile tile = PortShadowAtlasGetTileForModel(s, atlasNewModel);
                        PortRenderSetOffscreenScissor(tile.softX + 1, tile.softY + 1, tile.softX + tile.softSize - 1,
                                                      tile.softY + tile.softSize - 1);

                        const float uBase = (float)tile.silX * invSil;
                        const float vBase = (float)tile.silY * invSil;
                        const float uvSpan = (float)tile.silSize * invSil;
                        RwIm2DVertex vertices[PORT_SHARP_SHADOW_COPIES * 4];
                        RwImVertexIndex indices[PORT_SHARP_SHADOW_COPIES * 6];
                        for (int32 copy = 0; copy < PORT_SHARP_SHADOW_COPIES; copy++)
                        {
                            float shiftU, shiftV;
                            PortSharpShadowCopyOffset(copy, &shiftU, &shiftV);
                            for (int32 i = 0; i < 4; i++)
                            {
                                RwIm2DVertex *vertex = &vertices[copy * 4 + i];
                                const float right = (float)(i & 1);
                                const float bottom = (float)(i >> 1);
                                RwIm2DVertexSetScreenX(vertex, (float)tile.softX + (float)tile.softSize * right);
                                RwIm2DVertexSetScreenY(vertex, (float)tile.softY + (float)tile.softSize * bottom);
                                RwIm2DVertexSetScreenZ(vertex, screenZ);
                                RwIm2DVertexSetRecipCameraZ(vertex, recipCamZ);
                                RwIm2DVertexSetU(vertex, uBase + right * uvSpan + shiftU * invSil, recipCamZ);
                                RwIm2DVertexSetV(vertex, vBase + bottom * uvSpan + shiftV * invSil, recipCamZ);
                                RwIm2DVertexSetIntRGBA(vertex, PORT_SHARP_SHADOW_COPY_SHADE,
                                                       PORT_SHARP_SHADOW_COPY_SHADE, PORT_SHARP_SHADOW_COPY_SHADE, 255);
                            }
                            for (int32 i = 0; i < 6; i++)
                                indices[copy * 6 + i] = (RwImVertexIndex)(copy * 4 + corners[i]);
                        }
                        PORT_UPDATE_PART(PORT_UPDATE_SHADOW_RESAMPLE,
                                         RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, vertices,
                                                                      PORT_SHARP_SHADOW_COPIES * 4, indices,
                                                                      PORT_SHARP_SHADOW_COPIES * 6));
                    }

                    PortRenderClearOffscreenTile();
                    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
                    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
                    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
                    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
                    RwCameraEndUpdate(m_AtlasSoftCamera.GetRwCamera());
                }
            }

            RwTexture *pAtlasTex =
                softActive ? m_AtlasSoftCamera.GetRwRenderTexture() : m_AtlasSilCamera.GetRwRenderTexture();
            for (int32 a = 0; a < numActive; a++)
            {
                const int32 s = activeSlots[a];
                CRealTimeShadow *pSlot = m_pRealTimeShadows[s];
                pSlot->m_atlasSlotIndex = (int8)s;
                pSlot->m_pAtlasTexture = pAtlasTex;
                PortShadowAtlasTileUvRectForModel(s, softActive, atlasNewModel, &pSlot->m_fUvMinU, &pSlot->m_fUvMinV,
                                                  &pSlot->m_fUvMaxU, &pSlot->m_fUvMaxV);
                CShadows::StoreRealTimeShadow(pSlot->m_pPhysical,
                                              CTimeCycle::m_fShadowDisplacementX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowDisplacementY[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowFrontX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowFrontY[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowSideX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowSideY[CTimeCycle::m_CurrentStoredValue]);
            }
        }

        for (int32 s = 0; s < PORT_SHADOW_ATLAS_MAX_SLOTS; s++)
        {
            if (m_pRealTimeShadows[s])
                m_pRealTimeShadows[s]->m_usedThisFrame = false;
        }
        ClearAtlasCandidates();
        return;
    }

    // Standalone single-slot mode (player ped + optional mounted bike, active in mono and stereo).
    for (int32 i = 1; i < PORT_SHADOW_ATLAS_MAX_SLOTS; i++)
    {
        if (m_pRealTimeShadows[i] && m_pRealTimeShadows[i]->m_pPhysical)
            ReturnRealTimeShadow(m_pRealTimeShadows[i]);
    }
    ReleaseAtlasTargets3ds();
    ClearAtlasCandidates();
    EnsureStandaloneTargets3ds(wantNewModel);

    if (CTimeCycle::GetShadowStrength() == 0)
    {
        if (m_pRealTimeShadows[0])
            m_pRealTimeShadows[0]->m_usedThisFrame = false;
        return;
    }
    const int32 numShadows = 1;
#ifdef GTASA_3DS_TEST_HARNESS
    if (m_pRealTimeShadows[0])
        m_pRealTimeShadows[0]->m_bAAResample = s_softShadow;
#endif
#else
    const int32 numShadows = MAX_NUM_REALTIME_SHADOWS;
#endif

    for (int32 i = 0; i < numShadows; i++)
    {
        if (m_pRealTimeShadows[i] && m_pRealTimeShadows[i]->m_pPhysical)
        {
            if (m_pRealTimeShadows[i]->m_usedThisFrame)
                m_pRealTimeShadows[i]->m_fadeVal =
                    m_pRealTimeShadows[i]->m_fadeVal + REALTIME_SHADOW_FADE_STEP < REALTIME_SHADOW_FADE_MAX
                        ? m_pRealTimeShadows[i]->m_fadeVal + REALTIME_SHADOW_FADE_STEP
                        : REALTIME_SHADOW_FADE_MAX;
            else
                m_pRealTimeShadows[i]->m_fadeVal =
                    m_pRealTimeShadows[i]->m_fadeVal - REALTIME_SHADOW_FADE_STEP > 0
                        ? m_pRealTimeShadows[i]->m_fadeVal - REALTIME_SHADOW_FADE_STEP
                        : 0;

            if (m_pRealTimeShadows[i]->m_fadeVal == 0)
            {
                ReturnRealTimeShadow(m_pRealTimeShadows[i]);
            }
            else
            {
                m_pRealTimeShadows[i]->Update();
                CShadows::StoreRealTimeShadow(m_pRealTimeShadows[i]->m_pPhysical,
                                              CTimeCycle::m_fShadowDisplacementX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowDisplacementY[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowFrontX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowFrontY[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowSideX[CTimeCycle::m_CurrentStoredValue],
                                              CTimeCycle::m_fShadowSideY[CTimeCycle::m_CurrentStoredValue]);
            }
        }
    }

    for (int32 i = 0; i < numShadows; i++)
    {
        if (m_pRealTimeShadows[i])
            m_pRealTimeShadows[i]->m_usedThisFrame = false;
    }
}

void CRealTimeShadowManager::ReInit()
{
    for (int32 i = 0; i < MAX_NUM_REALTIME_SHADOWS; i++)
    {
        if (!m_pRealTimeShadows[i])
            continue;
        m_pRealTimeShadows[i]->m_ShadowCamera.ReInitRasters();
        m_pRealTimeShadows[i]->m_ResampleCamera.ReInitRasters();
#ifdef PLATFORM_3DS
        if (m_pRealTimeShadows[i]->m_ShadowCamera.GetRwCamera())
            PortRenderMarkOffscreenTarget(m_pRealTimeShadows[i]->m_ShadowCamera.GetRwRenderRaster(), true);
        if (m_pRealTimeShadows[i]->m_ResampleCamera.GetRwCamera())
            PortRenderMarkOffscreenTarget(m_pRealTimeShadows[i]->m_ResampleCamera.GetRwRenderRaster(), false);
#endif
    }

#ifdef PLATFORM_3DS
    if (m_AtlasSilCamera.GetRwCamera())
    {
        m_AtlasSilCamera.ReInitRasters();
        PortRenderMarkOffscreenTarget(m_AtlasSilCamera.GetRwRenderRaster(), true);
    }
    if (m_AtlasSoftCamera.GetRwCamera())
    {
        m_AtlasSoftCamera.ReInitRasters();
        PortRenderMarkOffscreenTarget(m_AtlasSoftCamera.GetRwRenderRaster(), false);
    }
#endif

    m_IPCameraMB.ReInitRasters();
#ifdef PLATFORM_3DS
    if (m_IPCameraMB.GetRwCamera())
        PortRenderMarkOffscreenTarget(m_IPCameraMB.GetRwRenderRaster(), false);
#endif
    if (m_IPCameraGradient.GetRwCamera())
    {
        m_IPCameraGradient.ReInitRasters();
        m_IPCameraGradient.MakeGradientRaster();
    }
}

void CRealTimeShadowManager::DoShadowThisFrame(CPhysical *pPhysical)
{
#ifdef PLATFORM_3DS
    // Keep slot 0 reserved for the focused player in mono and stereo whenever enabled.
    if (!PortVfxGetRealTimeShadow() || !pPhysical->GetIsTypePed() ||
        pPhysical != (CPhysical *)CWorld::Players[CWorld::PlayerInFocus].pPed)
        return;
    if (pPhysical->m_pRealTimeShadow)
        pPhysical->m_pRealTimeShadow->m_usedThisFrame = true;
    else
        GetRealTimeShadow(pPhysical);
    return;
#else
    bool8 isPlayer = false;
    if (pPhysical->GetIsTypePed())
        isPlayer = ((CPed *)pPhysical)->GetPedType() == PEDTYPE_PLAYER1;

    if (g_fx.GetFxQuality() == FX_QUALITY_VERY_HIGH || (g_fx.GetFxQuality() == FX_QUALITY_HIGH && isPlayer))
    {
        if (pPhysical->m_pRealTimeShadow)
            pPhysical->m_pRealTimeShadow->m_usedThisFrame = true;
        else
            GetRealTimeShadow(pPhysical);
    }
#endif
}

CRealTimeShadow *CRealTimeShadowManager::GetRealTimeShadow(CPhysical *pPhysical)
{
    CRealTimeShadow *pRealTimeShadow = NULL;
    bool8 shadowsAllowed = true;
    bool8 isPlayer = false;
    if (pPhysical->GetIsTypePed())
        isPlayer = ((CPed *)pPhysical)->GetPedType() == PEDTYPE_PLAYER1;

    if (!isPlayer)
    {
        CPed *pPlayerPed = (CPed *)CWorld::Players[CWorld::PlayerInFocus].pPed;
        CVehicle *pVehicle = pPlayerPed->m_pMyVehicle;
        if (pPlayerPed->m_nPedFlags.bInVehicle && pVehicle && pVehicle->m_vecMoveSpeed.MagnitudeSqr() > 0.09f)
            shadowsAllowed = false;
    }

    if (m_initialised && shadowsAllowed)
    {
        if (isPlayer)
        {
            pRealTimeShadow = m_pRealTimeShadows[0];
        }
        else
        {
            for (int i = 1; i < MAX_NUM_REALTIME_SHADOWS; i++)
            {
                if (m_pRealTimeShadows[i] && m_pRealTimeShadows[i]->m_pPhysical == NULL)
                    pRealTimeShadow = m_pRealTimeShadows[i];
            }
        }

        if (pRealTimeShadow)
        {
            pRealTimeShadow->SetShadowedObject(pPhysical);
            pPhysical->m_pRealTimeShadow = pRealTimeShadow;
            pRealTimeShadow->m_usedThisFrame = true;
            pRealTimeShadow->m_fadeVal = 0;
        }
    }

    return pRealTimeShadow;
}

void CRealTimeShadowManager::ReturnRealTimeShadow(CRealTimeShadow *pRealTimeShadow)
{
    bool8 isPlayer = false;  // unused: libGTASA's DWARF (1512, const 0)

#ifdef PLATFORM_3DS
    if (m_initialised && pRealTimeShadow)
    {
        CPhysical *pPhysical = pRealTimeShadow->m_pPhysical;
        if (pPhysical)
        {
            pPhysical->m_pRealTimeShadow = NULL;
            for (int32 i = 0; i < m_nNumAtlasCandidates; i++)
            {
                if (m_pAtlasCandEntities[i] == pPhysical)
                    m_pAtlasCandEntities[i] = NULL;
            }
        }
        pRealTimeShadow->m_pPhysical = NULL;
        pRealTimeShadow->m_usedThisFrame = false;
        pRealTimeShadow->m_fadeVal = 0;
        pRealTimeShadow->m_pAtlasTexture = NULL;
        pRealTimeShadow->m_atlasSlotIndex = -1;
        pRealTimeShadow->m_bUseTiltedProj = false;
        pRealTimeShadow->m_bUniformShade = false;
    }
#else
    if (m_initialised)
    {
        pRealTimeShadow->m_pPhysical->m_pRealTimeShadow = NULL;
        pRealTimeShadow->m_pPhysical = NULL;
    }
#endif
}

