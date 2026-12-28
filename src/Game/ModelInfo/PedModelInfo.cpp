#include "PedModelInfo.h"
#include "../Animation/AnimManagerData.h"
#include "../Core/Game.h"
#include "../Core/General.h"
#include "../Core/SurfaceTable.h"
#include "../Renderer/HierarchyIds.h"
#include "../RwStuff/handy.h"
#include <rphanim.h>

#include "../RwStuff/NodeNamePlugin.h"

#include "../RwStuff/VisibilityPlugins.h"

RwObjectNameIdAssocation CPedModelInfo::m_pPedIds[] = {
    {"Smid", PED_TORSO, 0},
    {"Shead", PED_HEAD, 0},
    {"Supperarml", PED_UPPERARML, 0},
    {"Supperarmr", PED_UPPERARMR, 0},
    {"SLhand", PED_HANDL, 0},
    {"SRhand", PED_HANDR, 0},
    {"Supperlegl", PED_UPPERLEGL, 0},
    {"Supperlegr", PED_UPPERLEGR, 0},
    {"Sfootl", PED_FOOTL, 0},
    {"Sfootr", PED_FOOTR, 0},
    {"Slowerlegl", PED_KNEEL, 0},
    {"Slowerlegr", PED_KNEER, 0},
    {NULL, 0, 0},
};

colModelNodeInfo CPedModelInfo::m_pColNodeInfos[] = {
    {NULL, BONETAG_HEAD, PED_SPHERE_HEAD, 0.05f, 0.0f, 0.0f, 0.15f},
    {NULL, BONETAG_SPINE1, PED_SPHERE_CHEST, 0.2f, 0.0f, 0.0f, 0.2f},
    {NULL, BONETAG_SPINE1, PED_SPHERE_CHEST, 0.0f, 0.0f, 0.0f, 0.2f},
    {NULL, BONETAG_SPINE, PED_SPHERE_MIDSECTION, -0.1f, 0.0f, 0.0f, 0.2f},
    {NULL, BONETAG_L_UPPERARM, PED_SPHERE_UPPERARM_L, 0.06f, 0.0f, 0.0f, 0.14f},
    {NULL, BONETAG_R_UPPERARM, PED_SPHERE_UPPERARM_R, 0.06f, 0.0f, 0.0f, 0.14f},
    {NULL, BONETAG_L_FOREARM, PED_SPHERE_UPPERARM_L, 0.05f, 0.0f, 0.0f, 0.14f},
    {NULL, BONETAG_R_FOREARM, PED_SPHERE_UPPERARM_R, 0.05f, 0.0f, 0.0f, 0.14f},
    {NULL, BONETAG_L_CALF, PED_SPHERE_LEG_L, -0.1f, 0.0f, 0.0f, 0.18f},
    {NULL, BONETAG_R_CALF, PED_SPHERE_LEG_R, -0.1f, 0.0f, 0.0f, 0.18f},
    {NULL, BONETAG_L_FOOT, PED_SPHERE_LEG_L, -0.18f, 0.0f, 0.0f, 0.16f},
    {NULL, BONETAG_R_FOOT, PED_SPHERE_LEG_R, -0.18f, 0.0f, 0.0f, 0.16f},
};

void CPedModelInfo::DeleteRwObject()
{
    CClumpModelInfo::DeleteRwObject();
    delete m_pHitColModel;
    m_pHitColModel = NULL;
}

RpAtomic *GetAtomicListCB(RpAtomic *pAtomic, void *pData)
{
    **(RpAtomic ***)pData = pAtomic;
    (*(RpAtomic ***)pData)++;
    return pAtomic;
}

RpAtomic *AttachAtomicsFromListCB(RpAtomic *pAtomic, void *pData)
{
    RwFrame *pFrame = RpAtomicGetFrame(pAtomic);
    RpAtomic *pLowAtomic = **(RpAtomic ***)pData;
    RpClump *pClump = RpAtomicGetClump(pAtomic);
    RpClump *pOldClump = RpAtomicGetClump(pLowAtomic);

    RpAtomicSetFrame(pLowAtomic, pFrame);
    RpClumpRemoveAtomic(pOldClump, pLowAtomic);
    RpClumpAddAtomic(pClump, pLowAtomic);

    (*(RpAtomic ***)pData)++;

    return pAtomic;
}

RpAtomic *CountAtomicsCB(RpAtomic *pAtomic, void *pData)
{
    (*(int32 *)pData)++;
    return pAtomic;
}

RwFrame *FindPedFrameFromNameCB(RwFrame *pFrame, void *pData)
{
    if (CGeneral::faststricmp(((RwObjectNameAssoc *)pData)->pName + 1, GetFrameNodeName(pFrame) + 1) == 0)
    {
        ((RwObjectNameAssoc *)pData)->pObject = (RwObject *)pFrame;
        return NULL;
    }

    RwFrameForAllChildren(pFrame, FindPedFrameFromNameCB, pData);
    // the rows can't tell `!= NULL` from a bare pointer test here (sel2)
    if (((RwObjectNameAssoc *)pData)->pObject != NULL)
        return NULL;
    return pFrame;
}

RwObject *FindHeadRadiusCB(RwObject *object, void *data)
{
    float *pFloat = (float *)data;

    *pFloat = RpAtomicGetBoundingSphere((RpAtomic *)object)->radius;

    return NULL;
}

void CPedModelInfo::CreateHitColModelSkinned(RpClump *pClump)
{
    RpHAnimHierarchy *pHierarchy = GetAnimHierarchyFromSkinClump(pClump);
    RwMatrix *pMatrix;
    CColModel *pColModel = new CColModel;
    CColSphere *pColSpheres;
    CVector zero;
    CVector posn;
    int32 nBone = -1;  // unused

    RwMatrix *pInvertMatrix = CGame::m_pWorkingMatrix1;
    RwMatrix *pResultantMatrix = CGame::m_pWorkingMatrix2;

    pColModel->AllocateData(NUM_PED_COL_SPHERES, 0, 0, 0, 0, false);

    RwMatrixInvert(pInvertMatrix, RwFrameGetMatrix(RpClumpGetFrame(pClump)));

    pColSpheres = pColModel->m_pColData->m_pSphereArray;

    for (int32 i = 0; i < NUM_PED_COL_SPHERES; i++)
    {
        posn.x = m_pColNodeInfos[i].xOffset;
        posn.y = m_pColNodeInfos[i].yOffset;
        posn.z = m_pColNodeInfos[i].zOffset;

        *pResultantMatrix = *pInvertMatrix;

        pMatrix = &RpHAnimHierarchyGetMatrixArray(pHierarchy)[RpHAnimIDGetIndex(pHierarchy, m_pColNodeInfos[i].boneId)];

        RwMatrixTransform(pResultantMatrix, pMatrix, rwCOMBINEPRECONCAT);

        RwV3dTransformPoints(&posn, &posn, 1, pResultantMatrix);

        pColSpheres[i].m_vecCentre = posn;
        pColSpheres[i].m_fRadius = m_pColNodeInfos[i].fRadius;

        pColSpheres[i].m_data.m_nSurfaceType = SURFACE_TYPE_PED;
        pColSpheres[i].m_data.m_nPieceType = m_pColNodeInfos[i].nPieceType;
    }

    pColModel->GetBoundSphere().Set(PED_HIT_COL_BOUND_RADIUS, CVector(0.0f, 0.0f, 0.0f));
    pColModel->GetBoundBox().Set(CVector(-PED_HIT_COL_HALF_WIDTH, -PED_HIT_COL_HALF_WIDTH, -PED_HIT_COL_HALF_HEIGHT),
                                 CVector(PED_HIT_COL_HALF_WIDTH, PED_HIT_COL_HALF_WIDTH, PED_HIT_COL_HALF_HEIGHT));
    pColModel->m_level = LEVEL_GENERIC;
    m_pHitColModel = pColModel;
}

CColModel *CPedModelInfo::AnimatePedColModelSkinned(RpClump *pClump)
{
    if (m_pHitColModel == NULL)
    {
        CreateHitColModelSkinned(pClump);
        return m_pHitColModel;
    }

    CCollisionData *pHitColData = m_pHitColModel->GetCollisionData();
    RpHAnimHierarchy *pHierarchy = GetAnimHierarchyFromSkinClump(pClump);
    RwMatrix *pMatrix;
    CVector zero(0.0f, 0.0f, 0.0f);
    CVector posn;
    int32 nBone = -1;

    RwMatrix *pInvertMatrix = CGame::m_pWorkingMatrix1;
    RwMatrix *pResultantMatrix = CGame::m_pWorkingMatrix2;

    RwMatrixInvert(pInvertMatrix, RwFrameGetMatrix(RpClumpGetFrame(pClump)));

    for (int32 i = 0; i < NUM_PED_COL_SPHERES; i++)
    {
        posn.x = m_pColNodeInfos[i].xOffset;
        posn.y = m_pColNodeInfos[i].yOffset;
        posn.z = m_pColNodeInfos[i].zOffset;

        *pResultantMatrix = *pInvertMatrix;

        pMatrix = &RpHAnimHierarchyGetMatrixArray(pHierarchy)[RpHAnimIDGetIndex(pHierarchy, m_pColNodeInfos[i].boneId)];

        RwMatrixTransform(pResultantMatrix, pMatrix, rwCOMBINEPRECONCAT);

        RwV3dTransformPoints(&posn, &posn, 1, pResultantMatrix);

        pHitColData->m_pSphereArray[i].m_vecCentre = posn;
    }

    posn = zero;
    *pResultantMatrix = *pInvertMatrix;
    nBone = RpHAnimIDGetIndex(pHierarchy, BONETAG_SPINE1);
    pMatrix = &RpHAnimHierarchyGetMatrixArray(pHierarchy)[nBone];
    RwMatrixTransform(pResultantMatrix, pMatrix, rwCOMBINEPRECONCAT);

    RwV3dTransformPoints(&posn, &posn, 1, pResultantMatrix);

    m_pHitColModel->GetBoundSphere().Set(PED_HIT_COL_BOUND_RADIUS, posn);
    m_pHitColModel->GetBoundBox().Set(
        posn - CVector(PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE),
        posn + CVector(PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE));

    return m_pHitColModel;
}

CColModel *CPedModelInfo::AnimatePedColModelSkinnedWorld(RpClump *pClump)
{
    if (m_pHitColModel == NULL)
    {
        CreateHitColModelSkinned(pClump);
    }

    CCollisionData *pHitColData = m_pHitColModel->GetCollisionData();
    RpHAnimHierarchy *pHierarchy = GetAnimHierarchyFromSkinClump(pClump);
    RwMatrix *pMatrix;
    CVector zero(0.0f, 0.0f, 0.0f);
    CVector posn;
    int32 nBone = -1;

    for (int32 i = 0; i < NUM_PED_COL_SPHERES; i++)
    {
        posn.x = m_pColNodeInfos[i].xOffset;
        posn.y = m_pColNodeInfos[i].yOffset;
        posn.z = m_pColNodeInfos[i].zOffset;

        pMatrix = &RpHAnimHierarchyGetMatrixArray(pHierarchy)[RpHAnimIDGetIndex(pHierarchy, m_pColNodeInfos[i].boneId)];

        RwV3dTransformPoints(&posn, &posn, 1, pMatrix);

        pHitColData->m_pSphereArray[i].m_vecCentre = posn;
    }

    posn = zero;
    nBone = RpHAnimIDGetIndex(pHierarchy, BONETAG_SPINE1);
    pMatrix = &RpHAnimHierarchyGetMatrixArray(pHierarchy)[nBone];

    RwV3dTransformPoints(&posn, &posn, 1, pMatrix);

    m_pHitColModel->GetBoundSphere().Set(PED_HIT_COL_BOUND_RADIUS, posn);
    m_pHitColModel->GetBoundBox().Set(
        posn - CVector(PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE),
        posn + CVector(PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE, PED_ANIM_HIT_COL_HALF_SIZE));

    return m_pHitColModel;
}

void CPedModelInfo::IncrementVoice()
{
    if (m_FirstVoice < 0 || m_LastVoice < 0)
    {
        m_NextVoice = -1;
        return;
    }

    m_NextVoice++;
    if (m_NextVoice > m_LastVoice || m_NextVoice < m_FirstVoice)
        m_NextVoice = m_FirstVoice;
}

void CPedModelInfo::SetClump(RpClump *pClump)
{
    CClumpModelInfo::SetClump(pClump);
    SetFrameIds(m_pPedIds);
    if (m_pHitColModel == NULL)
        CreateHitColModelSkinned(pClump);

    RpClumpForAllAtomics((RpClump *)m_pRwObject, SetAtomicRendererCB, (void *)CVisibilityPlugins::RenderPedCB);

    RpHAnimHierarchy *pHierarchy = GETANIMHIERARCHYFROMCLUMP(pClump);
}
