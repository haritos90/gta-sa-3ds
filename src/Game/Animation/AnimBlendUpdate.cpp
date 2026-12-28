// AnimBlendNode.h first: the original's layout places it there, as its AnimBlendUpdate.obj has
// CAnimBlendNode::GetAssociation's copy (4d12b0) ahead of all the others, Quaternion.h's run (4d12c0-4d1320) and
// AnimBlendAssociation.h's GetAnimHierarchy (4d1360) among them
#include "AnimBlendNode.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "AnimManager.h"
#include "RpAnimBlend.h"
#include "../Maths/Quaternion.h"
#include "../Maths/Vector.h"
#include "../RwStuff/handy.h"
#include "../Task/TaskAnims.h"
// the original's file works out Camera.h and handlingMgr.h's constants at startup (84bef0-84bf90, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

// The numbers left bare in this file (#4452): the root keyframe's height adjustment between -0.8f and -0.4f (its
// 2.5f and 2.0f), as Android has them

void CAnimBlendAssociation::UpdateTimeStep(float fTimeStep, float oneOverTotalTime)
{
    if (IsFlagSet(ABA_FLAG_ISPLAYING))
    {
        float timeScale;
        if (!IsFlagSet(ABA_FLAG_ISSYNCRONISED))
            timeScale = m_fSpeed;
        else
            timeScale = m_pAnimBlendHierarchy->GetTotalTime() * oneOverTotalTime;

        m_fTimeStep = timeScale * fTimeStep;
    }
}

bool CAnimBlendAssociation::UpdateTime(float fTimeStep, float oneOverTotalTime)
{
    if (IsFlagSet(ABA_FLAG_ISPLAYING))
    {
        if (m_fCurrentTime >= m_pAnimBlendHierarchy->GetTotalTime())
        {
            ClearFlag(ABA_FLAG_ISPLAYING);
            return true;
        }

        m_fCurrentTime += m_fTimeStep;
        if (m_fCurrentTime >= m_pAnimBlendHierarchy->GetTotalTime())
        {
            if (IsFlagSet(ABA_FLAG_ISLOOPED))
                m_fCurrentTime -= m_pAnimBlendHierarchy->GetTotalTime();
            else
            {
                m_fCurrentTime = m_pAnimBlendHierarchy->GetTotalTime();
                if (IsFlagSet(ABA_FLAG_ISFINISHAUTOREMOVE))
                {
                    SetFlag(ABA_FLAG_ISBLENDAUTOREMOVE);
                    m_fBlendDelta = -ANIM_FINISHED_BLEND_OUT_DELTA;
                }
                if (m_cbType == ABCB_FINISH)
                {
                    m_cbType = ABCB_NONE;
                    m_cb(this, m_pCBData);
                    SetFinishCallback(CDefaultAnimCallback::DefaultAnimCB, NULL);
                }
            }
        }
    }
    return true;
}

bool CAnimBlendAssociation::UpdateBlend(float fTimeStep)
{
    // The DWARF puts fBlendStep in a block that ends before the final return (+0xa..+0xa8 without the return's
    // +0x8a..+0x90): the clamp's store then branches out of it to its own return.
    {
        float fBlendStep = m_fBlendDelta * fTimeStep;
        m_fBlendAmount += fBlendStep;

        if (m_fBlendAmount <= 0.0f && m_fBlendDelta < 0.0f)
        {
            m_fBlendAmount = 0.0f;
            if (m_fBlendDelta < 0.0f)
                m_fBlendDelta = 0.0f;
            if (IsFlagSet(ABA_FLAG_ISBLENDAUTOREMOVE))
            {
                if (m_cbType == ABCB_DELETE || m_cbType == ABCB_FINISH)
                {
                    m_cb(this, m_pCBData);
                    if (m_cbType == ABCB_DELETE)
                        SetDeleteCallback(CDefaultAnimCallback::DefaultAnimCB, NULL);
                    else
                        SetFinishCallback(CDefaultAnimCallback::DefaultAnimCB, NULL);
                }
                delete this;
                return false;
            }
        }

        if (m_fBlendAmount > 1.0f)
        {
            m_fBlendAmount = 1.0f;
            if (m_fBlendDelta > 0.0f)
                m_fBlendDelta = 0.0f;
        }
    }
    return true;
}

// the most associations RpAnimBlendClumpUpdateAnimations blends at once, its node arrays' list ending in a NULL. Real
// name unknown: Android has the literal
#define MAX_BLENDED_ANIMATIONS 12  // real name unknown

struct AnimBlendUpdateData
{
    int32 includePartial;
    CAnimBlendNode *apAnimBlendNodeArrays[MAX_BLENDED_ANIMATIONS];
#ifdef PLATFORM_3DS
    uint32 partialMask;
    int32 partialIndices[MAX_BLENDED_ANIMATIONS];
    float partialAmounts[MAX_BLENDED_ANIMATIONS];
    int32 partialCount;
    uint32 partialUser3Mask;
#endif
};

static CAnimBlendClumpData *gpAnimBlendClump;

static void FrameUpdateCallBackSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackOffscreen(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWithVelocityExtractionSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWith3dVelocityExtractionSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackCompressedSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWithVelocityExtractionCompressedSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackNonSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWithVelocityExtractionNonSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWith3dVelocityExtractionNonSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackCompressedNonSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void FrameUpdateCallBackWithVelocityExtractionCompressedNonSkinned(AnimBlendFrameData *pFrameData, void *pData);
static void RpAnimBlendNodeUpdateKeyframes(AnimBlendFrameData *pFrameData, AnimBlendUpdateData *pAnimBlendUpdateData,
                                           int32 numBones);

#ifdef PLATFORM_3DS
// Update all skinned bones directly without per-bone indirect callback overhead.
static void PortUpdateSkinnedBonesDirect(CAnimBlendClumpData *pAnimBlendClump, AnimBlendUpdateData *pData,
                                         int32 numAssoc, int32 count)
{
    if (count <= 0)
        return;

    AnimBlendFrameData *pFrames = pAnimBlendClump->GetFrameDataArray();
    const bool bHasVel = (pAnimBlendClump->GetVelocityPtr() != NULL);

    // Handle bone 0 first because velocity extraction lives on the root bone.
    if (bHasVel && (pFrames[0].Flags & ANIMFRAME_VELOCITY_EXTRACTION))
    {
        if (pFrames[0].Flags & ANIMFRAME_VELOCITY_EXTRACTION_3D)
            FrameUpdateCallBackWith3dVelocityExtractionSkinned(&pFrames[0], pData);
        else
            FrameUpdateCallBackWithVelocityExtractionSkinned(&pFrames[0], pData);
    }
    else
        FrameUpdateCallBackSkinned(&pFrames[0], pData);

    if (count <= 1)
        return;

    // Specialize the single non-partial association case to skip dot products and per-bone normalise.
    if (numAssoc == 1 && !pData->apAnimBlendNodeArrays[0]->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
    {
        CAnimBlendNode *pNode = pData->apAnimBlendNodeArrays[0];
        CAnimBlendAssociation *pAssoc = pNode->GetAssociation();
        const float blendAmount = pAssoc->GetBlendAmount();
        const bool bFullBlend = (blendAmount == 1.0f);
        const float invBlend = (!bFullBlend && blendAmount > 0.0f) ? (1.0f / blendAmount) : 1.0f;
        const float oneMinusBlend = 1.0f - blendAmount;
        const float blendSqr = blendAmount * blendAmount;

        for (int32 i = 1; i < count; i++, pNode++)
        {
            AnimBlendFrameData *pFD = &pFrames[i];
            if (bHasVel && (pFD->Flags & ANIMFRAME_VELOCITY_EXTRACTION))
            {
                pData->apAnimBlendNodeArrays[0] = pNode;
                if (pFD->Flags & ANIMFRAME_VELOCITY_EXTRACTION_3D)
                    FrameUpdateCallBackWith3dVelocityExtractionSkinned(pFD, pData);
                else
                    FrameUpdateCallBackWithVelocityExtractionSkinned(pFD, pData);
                continue;
            }

            RpHAnimBlendInterpFrame *pStdKeyFrame = pFD->pStdKeyFrame;
            CAnimBlendSequence *pSeq = pNode->GetSequence();
            if (!pSeq)
            {
                if (!(pFD->Flags & ANIMFRAME_IGNORE_ROTATION))
                {
                    pStdKeyFrame->q.imag.x = 0.0f;
                    pStdKeyFrame->q.imag.y = 0.0f;
                    pStdKeyFrame->q.imag.z = 0.0f;
                    pStdKeyFrame->q.real = 1.0f;
                }
                if (!(pFD->Flags & ANIMFRAME_IGNORE_TRANSLATION))
                    pStdKeyFrame->t = pFD->posn;
                continue;
            }

            // Single-keyframe sequences hold a constant pose with no time-step interpolation needed.
            if (pSeq->GetNumKeyFrames() == 1)
            {
                const CAnimBlendKeyFrame &kf = pSeq->GetKeyFrame(0);
                if (!(pFD->Flags & ANIMFRAME_IGNORE_ROTATION))
                {
                    if (blendAmount > 0.0f && pSeq->IsFlagSet(ABS_FLAG_HASROTATION))
                    {
                        pStdKeyFrame->q.imag.x = kf.m_quatRotation.v[0];
                        pStdKeyFrame->q.imag.y = kf.m_quatRotation.v[1];
                        pStdKeyFrame->q.imag.z = kf.m_quatRotation.v[2];
                        pStdKeyFrame->q.real = kf.m_quatRotation.v[3];
                    }
                    else
                    {
                        pStdKeyFrame->q.imag.x = 0.0f;
                        pStdKeyFrame->q.imag.y = 0.0f;
                        pStdKeyFrame->q.imag.z = 0.0f;
                        pStdKeyFrame->q.real = 1.0f;
                    }
                }
                if (!(pFD->Flags & ANIMFRAME_IGNORE_TRANSLATION))
                {
                    if (blendAmount > 0.0f && pSeq->IsFlagSet(ABS_FLAG_HASTRANSLATION))
                    {
                        if (bFullBlend)
                        {
                            pStdKeyFrame->t.x = kf.m_vecTranslation.x;
                            pStdKeyFrame->t.y = kf.m_vecTranslation.y;
                            pStdKeyFrame->t.z = kf.m_vecTranslation.z;
                        }
                        else
                        {
                            pStdKeyFrame->t.x = kf.m_vecTranslation.x * blendSqr + pFD->posn.x * oneMinusBlend;
                            pStdKeyFrame->t.y = kf.m_vecTranslation.y * blendSqr + pFD->posn.y * oneMinusBlend;
                            pStdKeyFrame->t.z = kf.m_vecTranslation.z * blendSqr + pFD->posn.z * oneMinusBlend;
                        }
                    }
                    else
                        pStdKeyFrame->t = pFD->posn;
                }
                continue;
            }

            CVector vec;
            CQuaternion quat;
            pNode->Update(vec, quat, 1.0f);

            if (!(pFD->Flags & ANIMFRAME_IGNORE_ROTATION))
            {
                if (blendAmount > 0.0f && pSeq->IsFlagSet(ABS_FLAG_HASROTATION))
                {
                    if (bFullBlend)
                    {
                        pStdKeyFrame->q.imag.x = quat.x;
                        pStdKeyFrame->q.imag.y = quat.y;
                        pStdKeyFrame->q.imag.z = quat.z;
                        pStdKeyFrame->q.real = quat.w;
                    }
                    else
                    {
                        pStdKeyFrame->q.imag.x = quat.x * invBlend;
                        pStdKeyFrame->q.imag.y = quat.y * invBlend;
                        pStdKeyFrame->q.imag.z = quat.z * invBlend;
                        pStdKeyFrame->q.real = quat.w * invBlend;
                    }
                }
                else
                {
                    pStdKeyFrame->q.imag.x = 0.0f;
                    pStdKeyFrame->q.imag.y = 0.0f;
                    pStdKeyFrame->q.imag.z = 0.0f;
                    pStdKeyFrame->q.real = 1.0f;
                }
            }

            if (!(pFD->Flags & ANIMFRAME_IGNORE_TRANSLATION))
            {
                if (pSeq->IsFlagSet(ABS_FLAG_HASTRANSLATION))
                {
                    if (bFullBlend)
                    {
                        pStdKeyFrame->t.x = vec.x;
                        pStdKeyFrame->t.y = vec.y;
                        pStdKeyFrame->t.z = vec.z;
                    }
                    else
                    {
                        pStdKeyFrame->t.x = vec.x * blendAmount + oneMinusBlend * pFD->posn.x;
                        pStdKeyFrame->t.y = vec.y * blendAmount + oneMinusBlend * pFD->posn.y;
                        pStdKeyFrame->t.z = vec.z * blendAmount + oneMinusBlend * pFD->posn.z;
                    }
                }
                else
                    pStdKeyFrame->t = pFD->posn;
            }
        }
        pData->apAnimBlendNodeArrays[0] = pNode;
        return;
    }

    for (int32 i = 1; i < count; i++)
        FrameUpdateCallBackSkinned(&pFrames[i], pData);
}
#endif

void RpAnimBlendClumpUpdateAnimations(RpClump *pClump, float fTimeStep, bool bOnScreen)
{
    AnimBlendUpdateData animBlendUpdateData;
    CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);
    CAnimBlendAssociation *pAssociation;
    int32 index;
    float averageTime = 0.0f;
    float blendSum = 0.0f;
    uint32 nodeAddr = 0;  // nodeAddr, addr unused: libGTASA's DWARF (270, 271, const 0)
    uint32 addr = 0;

    gpAnimBlendClump = pAnimBlendClump;

    ListLink *pList = pAnimBlendClump->GetList()->pNext;
    if (pList == NULL)
        return;

    animBlendUpdateData.includePartial = FALSE;
#ifdef PLATFORM_3DS
    animBlendUpdateData.partialMask = 0u;
    animBlendUpdateData.partialCount = 0;
    animBlendUpdateData.partialUser3Mask = 0u;
#endif
    index = 0;

    do
    {
        pAssociation = ANIMBLENDASSOC_FROM_LINK(pList);
        pList = pList->pNext;

        if (pAssociation->UpdateBlend(fTimeStep))
        {
            if (pAssociation->GetAnimHierarchy()->GetAnimSequences())
            {
                CAnimManager::UncompressAnimation(pAssociation->GetAnimHierarchy());
                if (index < MAX_BLENDED_ANIMATIONS - 1)
                {
#ifdef PLATFORM_3DS
                    if (pAssociation->IsFlagSet(ABA_FLAG_ISPARTIAL))
                    {
                        animBlendUpdateData.partialMask |= (1u << index);
                        animBlendUpdateData.partialIndices[animBlendUpdateData.partialCount] = index;
                        animBlendUpdateData.partialAmounts[animBlendUpdateData.partialCount] =
                            pAssociation->GetBlendAmount();
                        if (pAssociation->IsFlagSet(ABA_FLAG_USER3))
                            animBlendUpdateData.partialUser3Mask |= (1u << index);
                        animBlendUpdateData.partialCount++;
                    }
#endif
                    animBlendUpdateData.apAnimBlendNodeArrays[index++] = pAssociation->GetNode(0);
                }
                if (pAssociation->IsFlagSet(ABA_FLAG_ISSYNCRONISED))
                {
                    averageTime +=
                        pAssociation->GetTotalTime() / pAssociation->GetSpeed() * pAssociation->GetBlendAmount();
                    blendSum += pAssociation->GetBlendAmount();
                }
                else
                    animBlendUpdateData.includePartial = TRUE;
            }
        }
    } while (pList);

    const float oneOverAverageTime = (averageTime == 0.0f) ? 1.0f : (blendSum / averageTime);
    for (pList = pAnimBlendClump->m_list.pNext; pList; pList = pList->pNext)
    {
        pAssociation = ANIMBLENDASSOC_FROM_LINK(pList);
        pAssociation->UpdateTimeStep(fTimeStep, oneOverAverageTime);
    }

    animBlendUpdateData.apAnimBlendNodeArrays[index] = NULL;

    pAnimBlendClump->GetFrameDataArray()[0].Flags |= ANIMFRAME_UPDATED;
    bool bWasntOnScreen = (pAnimBlendClump->GetFrameDataArray()[0].Flags & ANIMFRAME_UPDATED_OFFSCREEN) != 0;
    const int32 count = pAnimBlendClump->GetNumberOfBones();

    const bool bCompressed = (pAnimBlendClump->GetFrameDataArray()[0].Flags & ANIMFRAME_COMPRESSED) != 0;
    if (bCompressed)
    {
        if (IsClumpSkinned(pClump))
            pAnimBlendClump->ForAllFrames(FrameUpdateCallBackCompressedSkinned, &animBlendUpdateData);
        else
            pAnimBlendClump->ForAllFrames(FrameUpdateCallBackCompressedNonSkinned, &animBlendUpdateData);
    }
    else if (bOnScreen)
    {
        if (bWasntOnScreen)
            RpAnimBlendNodeUpdateKeyframes(pAnimBlendClump->GetFrameDataArray(), &animBlendUpdateData, count);

        if (IsClumpSkinned(pClump))
        {
#ifdef PLATFORM_3DS
            PortUpdateSkinnedBonesDirect(pAnimBlendClump, &animBlendUpdateData, index, count);
#else
            pAnimBlendClump->ForAllFrames(FrameUpdateCallBackSkinned, &animBlendUpdateData);
#endif
        }
        else
            pAnimBlendClump->ForAllFrames(FrameUpdateCallBackNonSkinned, &animBlendUpdateData);
        pAnimBlendClump->GetFrameDataArray()[0].Flags &= ~ANIMFRAME_UPDATED_OFFSCREEN;
    }
    else
    {
#ifdef PLATFORM_3DS
        if (pAnimBlendClump->GetVelocityPtr())
        {
            AnimBlendFrameData *pFrames = pAnimBlendClump->GetFrameDataArray();
            for (int32 i = 0; i < count; i++)
            {
                if (pFrames[i].Flags & ANIMFRAME_VELOCITY_EXTRACTION)
                    FrameUpdateCallBackWithVelocityExtractionSkinned(&pFrames[i], &animBlendUpdateData);
            }
        }
#else
        pAnimBlendClump->ForAllFrames(FrameUpdateCallBackOffscreen, &animBlendUpdateData);
#endif
        pAnimBlendClump->GetFrameDataArray()[0].Flags |= ANIMFRAME_UPDATED_OFFSCREEN;
    }

    for (pList = pAnimBlendClump->m_list.pNext; pList; pList = pList->pNext)
    {
        ANIMBLENDASSOC_FROM_LINK(pList)->UpdateTime(fTimeStep, oneOverAverageTime);
    }

#ifdef PLATFORM_3DS
    if (bOnScreen || bCompressed)
        RwFrameUpdateObjects(RpClumpGetFrame(pClump));
#else
    RwFrameUpdateObjects(RpClumpGetFrame(pClump));
#endif
}

static void RpAnimBlendNodeUpdateKeyframes(AnimBlendFrameData *pFrameData, AnimBlendUpdateData *pAnimBlendUpdateData,
                                           int32 numBones)
{
    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;

    while (*ppAnimBlendNode)
    {
        CAnimBlendAssociation *pAssoc = (*ppAnimBlendNode)->GetAssociation();
        for (int32 i = 0; i < numBones; i++)
        {
            if (!(pFrameData[i].Flags & ANIMFRAME_VELOCITY_EXTRACTION) || !gpAnimBlendClump->GetVelocityPtr())
            {
                CAnimBlendNode *pNode = *ppAnimBlendNode + i;
                if (pNode->GetSequence())
                    pNode->FindKeyFrame(pAssoc->GetCurrentTime());
            }
        }
        ppAnimBlendNode++;
    }
}

static void FrameUpdateCallBackSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    if ((pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION) && gpAnimBlendClump->GetVelocityPtr())
    {
        if (pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION_3D)
            FrameUpdateCallBackWith3dVelocityExtractionSkinned(pFrameData, pData);
        else
            FrameUpdateCallBackWithVelocityExtractionSkinned(pFrameData, pData);
        return;
    }

    AnimBlendUpdateData *pAnimBlendUpdateData = (AnimBlendUpdateData *)pData;
    RpHAnimBlendInterpFrame *pStdKeyFrame = pFrameData->pStdKeyFrame;
    CVector tempTrans(0.0f, 0.0f, 0.0f), vec;
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f), quat;
    float blendWithTrans = 0.0f;
    float partialBlend = 0.0f;

    if (pAnimBlendUpdateData->includePartial)
    {
#ifdef PLATFORM_3DS
        for (int32 p = 0; p < pAnimBlendUpdateData->partialCount; p++)
        {
            const int32 slot = pAnimBlendUpdateData->partialIndices[p];
            if (pAnimBlendUpdateData->apAnimBlendNodeArrays[slot]->GetSequence())
                partialBlend += pAnimBlendUpdateData->partialAmounts[p];
        }
#else
        CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        } while (*++ppAnimBlendNode);
#endif
    }

    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence())
        {
            (*ppAnimBlendNode)->Update(vec, quat, 1.0f - partialBlend);
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                blendWithTrans += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
            if (DotProduct(tempQuat, quat) < 0.0f)
                tempQuat -= quat;
            else
                tempQuat += quat;
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        tempQuat.Normalise();
        pStdKeyFrame->q.imag.x = tempQuat.x;
        pStdKeyFrame->q.imag.y = tempQuat.y;
        pStdKeyFrame->q.imag.z = tempQuat.z;
        pStdKeyFrame->q.real = tempQuat.w;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
#ifdef PLATFORM_3DS
        if (blendWithTrans == 0.0f)
            pStdKeyFrame->t = pFrameData->posn;
        else
        {
            pStdKeyFrame->t = tempTrans * blendWithTrans;
            pStdKeyFrame->t.x += (1.0f - blendWithTrans) * pFrameData->posn.x;
            pStdKeyFrame->t.y += (1.0f - blendWithTrans) * pFrameData->posn.y;
            pStdKeyFrame->t.z += (1.0f - blendWithTrans) * pFrameData->posn.z;
        }
#else
        pStdKeyFrame->t = tempTrans * blendWithTrans;
        pStdKeyFrame->t.x += (1.0f - blendWithTrans) * pFrameData->posn.x;
        pStdKeyFrame->t.y += (1.0f - blendWithTrans) * pFrameData->posn.y;
        pStdKeyFrame->t.z += (1.0f - blendWithTrans) * pFrameData->posn.z;
#endif
    }
}

static void FrameUpdateCallBackOffscreen(AnimBlendFrameData *pFrameData, void *pData)
{
    if ((pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION) && gpAnimBlendClump->GetVelocityPtr())
        FrameUpdateCallBackWithVelocityExtractionSkinned(pFrameData, pData);
}

static void FrameUpdateCallBackWithVelocityExtractionSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    RpHAnimBlendInterpFrame *pStdKeyFrame = pFrameData->pStdKeyFrame;
    AnimBlendUpdateData *pAnimBlendUpdateData = (AnimBlendUpdateData *)pData;
    CVector translationBefore(0.0f, 0.0f, 0.0f), translationAfter(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CVector vec(0.0f, 0.0f, 0.0f), tempTrans;
    CQuaternion quat(0.0f, 0.0f, 0.0f, 0.0f), tempQuat;
    bool hasLooped = false;
    float partialBlend = 0.0f;

    if (pAnimBlendUpdateData->includePartial)
    {
#ifdef PLATFORM_3DS
        for (int32 p = 0; p < pAnimBlendUpdateData->partialCount; p++)
        {
            const int32 slot = pAnimBlendUpdateData->partialIndices[p];
            if (!(pAnimBlendUpdateData->partialUser3Mask & (1u << slot)) &&
                pAnimBlendUpdateData->apAnimBlendNodeArrays[slot]->GetSequence())
                partialBlend += pAnimBlendUpdateData->partialAmounts[p];
        }
#else
        CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence())
            {
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL) &&
                    !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_USER3))
                    partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
        } while (*++ppAnimBlendNode);
#endif
    }

    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_IGNORE_ROOT_TRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslation(tempTrans, 1.0f - partialBlend);
            translationBefore.y += tempTrans.y;
            if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                translationBefore.x += tempTrans.x;
        }
    } while (*++ppAnimBlendNode);

    ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->Update(tempTrans, tempQuat, 1.0f - partialBlend);
            if (DotProduct(quat, tempQuat) < 0.0f)
                quat -= tempQuat;
            else
                quat += tempQuat;

            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
                !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_IGNORE_ROOT_TRANSLATION))
            {
                vec += tempTrans;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter.y += tempTrans.y;
                    if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                        translationAfter.x += tempTrans.x;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslation(tempTrans, 1.0f - partialBlend);
                        endTrans.y += tempTrans.y;
                        if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                            endTrans.x += tempTrans.x;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        quat.Normalise();
        pStdKeyFrame->q.imag.x = quat.x;
        pStdKeyFrame->q.imag.y = quat.y;
        pStdKeyFrame->q.imag.z = quat.z;
        pStdKeyFrame->q.real = quat.w;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        gpAnimBlendClump->GetVelocityPtr()[0] = translationAfter.x - translationBefore.x;
        gpAnimBlendClump->GetVelocityPtr()[1] = translationAfter.y - translationBefore.y;
        if (hasLooped)
        {
            gpAnimBlendClump->GetVelocityPtr()[0] += endTrans.x;
            gpAnimBlendClump->GetVelocityPtr()[1] += endTrans.y;
        }

        vec.x -= translationAfter.x;
        vec.y -= translationAfter.y;

        pStdKeyFrame->t = vec;

        // The original's `test ah, 5; jnp` is this negated test (`>=` gives `test ah, 1; jne`), and it reads t.z where
        // Android reads vec.z; the arms' shared `fadd/fstp` is cross-jumping's `merge sunk` after register allocation
        if (!(pStdKeyFrame->t.z < -0.8f))
        {
            if (pStdKeyFrame->t.z < -0.4f)
                pStdKeyFrame->t.z += (pStdKeyFrame->t.z * 2.5f + 2.0f) * pFrameData->posn.z;
            else
                pStdKeyFrame->t.z += pFrameData->posn.z;
        }
        pStdKeyFrame->t.x += pFrameData->posn.x;
        pStdKeyFrame->t.y += pFrameData->posn.y;
    }
}

static void FrameUpdateCallBackWith3dVelocityExtractionSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    AnimBlendUpdateData *pAnimBlendUpdateData = (AnimBlendUpdateData *)pData;
    RpHAnimBlendInterpFrame *pStdKeyFrame = pFrameData->pStdKeyFrame;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector translationBefore(0.0f, 0.0f, 0.0f), translationAfter(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CVector vec(0.0f, 0.0f, 0.0f), tempTrans;
    CQuaternion quat(0.0f, 0.0f, 0.0f, 0.0f), tempQuat;
    bool hasLooped = false;

    if (pAnimBlendUpdateData->includePartial)
    {
#ifdef PLATFORM_3DS
        for (int32 p = 0; p < pAnimBlendUpdateData->partialCount; p++)
        {
            const int32 slot = pAnimBlendUpdateData->partialIndices[p];
            if (!(pAnimBlendUpdateData->partialUser3Mask & (1u << slot)) &&
                pAnimBlendUpdateData->apAnimBlendNodeArrays[slot]->GetSequence())
                partialBlend += pAnimBlendUpdateData->partialAmounts[p];
        }
#else
        CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence())
            {
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL) &&
                    !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_USER3))
                    partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
        } while (*++ppAnimBlendNode);
#endif
    }

    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslation(tempTrans, 1.0f - partialBlend);
            translationBefore += tempTrans;
        }
    } while (*++ppAnimBlendNode);

    ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->Update(tempTrans, tempQuat, 1.0f - partialBlend);
            quat += tempQuat;
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                vec += tempTrans;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter += tempTrans;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslation(tempTrans, 1.0f - partialBlend);
                        endTrans += tempTrans;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        quat.Normalise();
        pStdKeyFrame->q.imag.x = quat.x;
        pStdKeyFrame->q.imag.y = quat.y;
        pStdKeyFrame->q.imag.z = quat.z;
        pStdKeyFrame->q.real = quat.w;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        RwV3d &OutPosition = pStdKeyFrame->t;

        *(CVector *)gpAnimBlendClump->GetVelocityPtr() = translationAfter - translationBefore;
        if (hasLooped)
            *(CVector *)gpAnimBlendClump->GetVelocityPtr() += endTrans;

        vec -= translationAfter;
        OutPosition = vec;
        OutPosition.x += pFrameData->posn.x;
        OutPosition.y += pFrameData->posn.y;
        OutPosition.z += pFrameData->posn.z;
    }
}

static void FrameUpdateCallBackCompressedSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    if ((pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION) && gpAnimBlendClump->GetVelocityPtr())
    {
        FrameUpdateCallBackWithVelocityExtractionCompressedSkinned(pFrameData, pData);
        return;
    }

    AnimBlendUpdateData *pAnimBlendUpdateData = (AnimBlendUpdateData *)pData;
    RpHAnimBlendInterpFrame *pStdKeyFrame = pFrameData->pStdKeyFrame;
    CVector tempTrans(0.0f, 0.0f, 0.0f), vec;
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f), quat;
    float blendWithTrans = 0.0f;
    float partialBlend = 0.0f;

    if (pAnimBlendUpdateData->includePartial)
    {
#ifdef PLATFORM_3DS
        for (int32 p = 0; p < pAnimBlendUpdateData->partialCount; p++)
        {
            const int32 slot = pAnimBlendUpdateData->partialIndices[p];
            if (pAnimBlendUpdateData->apAnimBlendNodeArrays[slot]->GetSequence())
                partialBlend += pAnimBlendUpdateData->partialAmounts[p];
        }
#else
        CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        } while (*++ppAnimBlendNode);
#endif
    }

    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence())
        {
            (*ppAnimBlendNode)->UpdateCompressed(vec, quat, 1.0f - partialBlend);
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                blendWithTrans += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
            if (DotProduct(tempQuat, quat) < 0.0f)
                tempQuat -= quat;
            else
                tempQuat += quat;
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        tempQuat.Normalise();
        pStdKeyFrame->q.imag.x = tempQuat.x;
        pStdKeyFrame->q.imag.y = tempQuat.y;
        pStdKeyFrame->q.imag.z = tempQuat.z;
        pStdKeyFrame->q.real = tempQuat.w;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
#ifdef PLATFORM_3DS
        if (blendWithTrans == 0.0f)
            pStdKeyFrame->t = pFrameData->posn;
        else
        {
            pStdKeyFrame->t = tempTrans * blendWithTrans;
            pStdKeyFrame->t.x += (1.0f - blendWithTrans) * pFrameData->posn.x;
            pStdKeyFrame->t.y += (1.0f - blendWithTrans) * pFrameData->posn.y;
            pStdKeyFrame->t.z += (1.0f - blendWithTrans) * pFrameData->posn.z;
        }
#else
        pStdKeyFrame->t = tempTrans * blendWithTrans;
        pStdKeyFrame->t.x += (1.0f - blendWithTrans) * pFrameData->posn.x;
        pStdKeyFrame->t.y += (1.0f - blendWithTrans) * pFrameData->posn.y;
        pStdKeyFrame->t.z += (1.0f - blendWithTrans) * pFrameData->posn.z;
#endif
    }
}

static void FrameUpdateCallBackWithVelocityExtractionCompressedSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    AnimBlendUpdateData *pAnimBlendUpdateData = (AnimBlendUpdateData *)pData;
    RpHAnimBlendInterpFrame *pStdKeyFrame = pFrameData->pStdKeyFrame;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector translationBefore(0.0f, 0.0f, 0.0f), translationAfter(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CVector vec(0.0f, 0.0f, 0.0f), tempTrans;
    CQuaternion quat(0.0f, 0.0f, 0.0f, 0.0f), tempQuat;
    bool hasLooped = false;

    if (pAnimBlendUpdateData->includePartial)
    {
        CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        } while (*++ppAnimBlendNode);
    }

    CAnimBlendNode **ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslationCompressed(tempTrans, 1.0f - partialBlend);
            translationBefore += tempTrans;
        }
    } while (*++ppAnimBlendNode);

    ppAnimBlendNode = pAnimBlendUpdateData->apAnimBlendNodeArrays;
    do
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->UpdateCompressed(tempTrans, tempQuat, 1.0f - partialBlend);
            quat += tempQuat;
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                vec += tempTrans;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter += tempTrans;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslationCompressed(tempTrans, 1.0f - partialBlend);
                        endTrans += tempTrans;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        quat.Normalise();
        pStdKeyFrame->q.imag.x = quat.x;
        pStdKeyFrame->q.imag.y = quat.y;
        pStdKeyFrame->q.imag.z = quat.z;
        pStdKeyFrame->q.real = quat.w;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        RwV3d &OutPosition = pStdKeyFrame->t;

        *(CVector *)gpAnimBlendClump->GetVelocityPtr() = translationAfter - translationBefore;
        if (hasLooped)
            *(CVector *)gpAnimBlendClump->GetVelocityPtr() += endTrans;

        vec -= translationAfter;
        OutPosition = vec;
        OutPosition.x += pFrameData->posn.x;
        OutPosition.y += pFrameData->posn.y;
        OutPosition.z += pFrameData->posn.z;
    }
}

static void FrameUpdateCallBackNonSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    if ((pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION) && gpAnimBlendClump->GetVelocityPtr())
    {
        if (pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION_3D)
            FrameUpdateCallBackWith3dVelocityExtractionNonSkinned(pFrameData, pData);
        else
            FrameUpdateCallBackWithVelocityExtractionNonSkinned(pFrameData, pData);
        return;
    }

    RwFrame *pFrame = pFrameData->pFrame;
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    CAnimBlendNode **ppAnimBlendNode;
    bool partial = false;
    float partialBlend = 0.0f;
    // The DWARF's names and order: vec and quat take each node's output (vec has the stack slot, quat
    // shares one with the inlined velocity function's tempQuat), tempTrans and tempQuat are the zero-initialised sums
    // (the inlined CQuaternion constructor's call line is tempQuat's declaration). The velocity functions use the
    // same names.
    CVector vec;
    CQuaternion quat;
    CVector tempTrans(0.0f, 0.0f, 0.0f);
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f);
    float blendWithTrans = 0.0f;

    if (((AnimBlendUpdateData *)pData)->includePartial)
    {
        for (ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays; *ppAnimBlendNode;
             ppAnimBlendNode++)
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        }
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    while (*ppAnimBlendNode)
    {
        if ((*ppAnimBlendNode)->GetSequence())
        {
            (*ppAnimBlendNode)->Update(vec, quat, 1.0f - partialBlend);
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                blendWithTrans += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
            tempQuat += quat;
        }
        ++*ppAnimBlendNode;
        ppAnimBlendNode++;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        RwMatrixSetIdentityMacro(pMatrix);
        tempQuat.Normalise();
        tempQuat.Get(pMatrix);
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        *RwMatrixGetPos(pMatrix) = tempTrans;
        pMatrix->pos.x += pFrameData->posn.x * (1.0f - blendWithTrans);
        pMatrix->pos.y += pFrameData->posn.y * (1.0f - blendWithTrans);
        pMatrix->pos.z += pFrameData->posn.z * (1.0f - blendWithTrans);
    }

    RwMatrixUpdate(pMatrix);
}

static void FrameUpdateCallBackWithVelocityExtractionNonSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    RwFrame *pFrame = pFrameData->pFrame;
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    CAnimBlendNode **ppAnimBlendNode;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector translationBefore(0.0f, 0.0f, 0.0f);
    CVector translationAfter(0.0f, 0.0f, 0.0f);
    CVector tempTrans(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f);
    CVector vec;
    CQuaternion quat;
    bool hasLooped = false;

    if (((AnimBlendUpdateData *)pData)->includePartial)
    {
        for (ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays; *ppAnimBlendNode;
             ppAnimBlendNode++)
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        }
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    while (*ppAnimBlendNode)
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_IGNORE_ROOT_TRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslation(vec, 1.0f - partialBlend);
            translationBefore.y += vec.y;
            if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                translationBefore.x += vec.x;
        }
        ppAnimBlendNode++;
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    while (*ppAnimBlendNode)
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->Update(vec, quat, 1.0f - partialBlend);
            tempQuat += quat;
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
                !(*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_IGNORE_ROOT_TRANSLATION))
            {
                tempTrans += vec;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter.y += vec.y;
                    if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                        translationAfter.x += vec.x;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslation(vec, 1.0f - partialBlend);
                        endTrans.y += vec.y;
                        if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTXVELOCITY))
                            endTrans.x += vec.x;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
        ppAnimBlendNode++;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        RwMatrixSetIdentityMacro(pMatrix);
        tempQuat.Normalise();
        tempQuat.Get(pMatrix);
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        gpAnimBlendClump->GetVelocityPtr()[0] = translationAfter.x - translationBefore.x;
        gpAnimBlendClump->GetVelocityPtr()[1] = translationAfter.y - translationBefore.y;
        if (hasLooped)
        {
            gpAnimBlendClump->GetVelocityPtr()[0] += endTrans.x;
            gpAnimBlendClump->GetVelocityPtr()[1] += endTrans.y;
        }

        tempTrans.x -= translationAfter.x;
        tempTrans.y -= translationAfter.y;
        *RwMatrixGetPos(pMatrix) = tempTrans;
    }

    RwMatrixUpdate(pMatrix);
}

static void FrameUpdateCallBackWith3dVelocityExtractionNonSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    RwFrame *pFrame = pFrameData->pFrame;
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    CAnimBlendNode **ppAnimBlendNode;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector translationBefore(0.0f, 0.0f, 0.0f);
    CVector translationAfter(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CVector tempTrans(0.0f, 0.0f, 0.0f);
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f);
    CVector vec;
    CQuaternion quat;
    bool hasLooped = false;

    if (((AnimBlendUpdateData *)pData)->includePartial)
    {
        ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        } while (*++ppAnimBlendNode);
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslation(vec, 1.0f - partialBlend);
            translationBefore += vec;
        }
    } while (*++ppAnimBlendNode);

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    do
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->Update(vec, quat, 1.0f - partialBlend);
            tempQuat += quat;
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter += vec;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslation(vec, 1.0f - partialBlend);
                        endTrans += vec;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        RwMatrixSetIdentityMacro(pMatrix);
        tempQuat.Normalise();
        tempQuat.Get(pMatrix);
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        *(CVector *)gpAnimBlendClump->GetVelocityPtr() = translationAfter - translationBefore;
        if (hasLooped)
            *(CVector *)gpAnimBlendClump->GetVelocityPtr() += endTrans;

        tempTrans -= translationAfter;
        *RwMatrixGetPos(pMatrix) = tempTrans;
        pMatrix->pos.x += pFrameData->posn.x;
        pMatrix->pos.y += pFrameData->posn.y;
        pMatrix->pos.z += pFrameData->posn.z;
    }

    RwMatrixUpdate(pMatrix);
}

static void FrameUpdateCallBackCompressedNonSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    if ((pFrameData->Flags & ANIMFRAME_VELOCITY_EXTRACTION) && gpAnimBlendClump->GetVelocityPtr())
    {
        FrameUpdateCallBackWithVelocityExtractionCompressedNonSkinned(pFrameData, pData);
        return;
    }

    RwFrame *pFrame = pFrameData->pFrame;
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    CAnimBlendNode **ppAnimBlendNode;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector vec;
    CQuaternion quat;
    CVector tempTrans(0.0f, 0.0f, 0.0f);
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f);
    float blendWithTrans = 0.0f;

    if (((AnimBlendUpdateData *)pData)->includePartial)
    {
        for (ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays; *ppAnimBlendNode;
             ppAnimBlendNode++)
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        }
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    while (*ppAnimBlendNode)
    {
        if ((*ppAnimBlendNode)->GetSequence())
        {
            (*ppAnimBlendNode)->UpdateCompressed(vec, quat, 1.0f - partialBlend);
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                blendWithTrans += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
            }
            tempQuat += quat;
        }
        ++*ppAnimBlendNode;
        ppAnimBlendNode++;
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        RwMatrixSetIdentityMacro(pMatrix);
        tempQuat.Normalise();
        tempQuat.Get(pMatrix);
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        *RwMatrixGetPos(pMatrix) = tempTrans;
        pMatrix->pos.x += pFrameData->posn.x * (1.0f - blendWithTrans);
        pMatrix->pos.y += pFrameData->posn.y * (1.0f - blendWithTrans);
        pMatrix->pos.z += pFrameData->posn.z * (1.0f - blendWithTrans);
    }

    RwMatrixUpdate(pMatrix);
}

static void FrameUpdateCallBackWithVelocityExtractionCompressedNonSkinned(AnimBlendFrameData *pFrameData, void *pData)
{
    RwFrame *pFrame = pFrameData->pFrame;
    RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);
    CAnimBlendNode **ppAnimBlendNode;
    bool partial = false;
    float partialBlend = 0.0f;
    CVector translationBefore(0.0f, 0.0f, 0.0f);
    CVector translationAfter(0.0f, 0.0f, 0.0f);
    CVector endTrans(0.0f, 0.0f, 0.0f);
    CVector tempTrans(0.0f, 0.0f, 0.0f);
    CQuaternion tempQuat(0.0f, 0.0f, 0.0f, 0.0f);
    CVector vec;
    CQuaternion quat;
    bool hasLooped = false;

    if (((AnimBlendUpdateData *)pData)->includePartial)
    {
        ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
        do
        {
            if ((*ppAnimBlendNode)->GetSequence() &&
                (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_ISPARTIAL))
                partialBlend += (*ppAnimBlendNode)->GetAssociation()->GetBlendAmount();
        } while (*++ppAnimBlendNode);
    }

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    do
    {
        if ((*ppAnimBlendNode)->GetSequence() &&
            (*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION) &&
            (*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
        {
            (*ppAnimBlendNode)->GetCurrentTranslationCompressed(vec, 1.0f - partialBlend);
            translationBefore += vec;
        }
    } while (*++ppAnimBlendNode);

    ppAnimBlendNode = ((AnimBlendUpdateData *)pData)->apAnimBlendNodeArrays;
    do
    {
        bool animHasLooped = false;
        if ((*ppAnimBlendNode)->GetSequence())
        {
            animHasLooped = (*ppAnimBlendNode)->UpdateCompressed(vec, quat, 1.0f - partialBlend);
            tempQuat += quat;
            if ((*ppAnimBlendNode)->GetSequence()->IsFlagSet(ABS_FLAG_HASTRANSLATION))
            {
                tempTrans += vec;
                if ((*ppAnimBlendNode)->GetAssociation()->IsFlagSet(ABA_FLAG_CANEXTRACTVELOCITY))
                {
                    translationAfter += vec;
                    hasLooped |= animHasLooped;
                    if (animHasLooped)
                    {
                        (*ppAnimBlendNode)->GetEndTranslationCompressed(vec, 1.0f - partialBlend);
                        endTrans += vec;
                    }
                }
            }
        }
        ++*ppAnimBlendNode;
    } while (*++ppAnimBlendNode);

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_ROTATION))
    {
        RwMatrixSetIdentityMacro(pMatrix);
        tempQuat.Normalise();
        tempQuat.Get(pMatrix);
    }

    if (!(pFrameData->Flags & ANIMFRAME_IGNORE_TRANSLATION))
    {
        *(CVector *)gpAnimBlendClump->GetVelocityPtr() = translationAfter - translationBefore;
        if (hasLooped)
            *(CVector *)gpAnimBlendClump->GetVelocityPtr() += endTrans;

        tempTrans -= translationAfter;
        *RwMatrixGetPos(pMatrix) = tempTrans;
        pMatrix->pos.x += pFrameData->posn.x;
        pMatrix->pos.y += pFrameData->posn.y;
        pMatrix->pos.z += pFrameData->posn.z;
    }

    RwMatrixUpdate(pMatrix);
}

CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *pClump)
{
    CAnimBlendClumpData *pAnimBlendClump = RPANIMBLENDCLUMPDATAPTR(pClump);

    if (RpAnimBlendClumpIsInitialized(pClump))
    {
        if (pAnimBlendClump->m_list.pNext)
            return ANIMBLENDASSOC_FROM_LINK(pAnimBlendClump->m_list.pNext);
    }
    return NULL;
}
