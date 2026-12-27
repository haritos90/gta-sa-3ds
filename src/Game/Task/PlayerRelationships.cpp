#include "PlayerRelationships.h"
#include "TaskTypes.h"
#include "../Peds/Ped.h"
#include "../Peds/PedIntelligence.h"
#include <stddef.h>
// the original's file works out Camera.h and handlingMgr.h's constants at startup (851cf0-851d90, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

CPlayerRelationshipRecorder *GetPlayerRelationshipRecorder()
{
    static CPlayerRelationshipRecorder *pRecorder;

    if (pRecorder == NULL)
        pRecorder = new CPlayerRelationshipRecorder;

    return pRecorder;
}

CPlayerRelationshipRecorder::CPlayerRelationshipRecorder()
{
    Flush();
}

CPlayerRelationshipRecorder::~CPlayerRelationshipRecorder()
{
    Flush();
}

void CPlayerRelationshipRecorder::Flush()
{
    int i;
    for (i = 0; i < MAX_PLAYER_RELATIONSHIPS; i++)
    {
        m_records[i].m_pPed = NULL;
        m_records[i].m_iType = 0;
    }
}

void CPlayerRelationshipRecorder::ClearRelationshipWithPlayer(const CPed *pPed)
{
#ifdef PLATFORM_3DS
    // AddRelationship never populates m_records, so the table is permanently empty.
    return;
#endif
    int i;
    for (i = 0; i < MAX_PLAYER_RELATIONSHIPS; i++)
    {
        if (m_records[i].m_pPed == pPed)
        {
            m_records[i].m_pPed = NULL;
            m_records[i].m_iType = 0;
            return;
        }
    }
}

void CPlayerRelationshipRecorder::AddRelationship(const CPed *pPed, const int iType)
{
    int i;
    for (i = 0; i < MAX_PLAYER_RELATIONSHIPS; i++)
    {
        if (m_records[i].m_pPed)
        {
            m_records[i].m_pPed = pPed;
            m_records[i].m_iType = iType;
        }
        return;
    }
}

uint8 CPlayerRelationshipRecorder::GetRelationshipWithPlayer(const CPed *pPed) const
{
    uint8 iType = 0;
    int i;

    for (i = 0; i < MAX_PLAYER_RELATIONSHIPS; i++)
    {
        if (m_records[i].m_pPed == pPed)
        {
            iType = m_records[i].m_iType;
            break;
        }
    }

    return iType;
}

void CPlayerRelationshipRecorder::RecordRelationshipWithPlayer(const CPed *pPed)
{
#ifdef PLATFORM_3DS
    // AddRelationship never writes entries into m_records, making this per-ped scan dead work.
    return;
#endif
    ClearRelationshipWithPlayer(pPed);

    const CTask *pTaskActive = pPed->GetPedIntelligence()->GetTaskActive();
    if (pTaskActive == NULL)
        return;

    bool bIsKillPedTask = false;
    bool bIsKillPlayerTask = false;
    CTaskCategories::IsKillPedTask(pTaskActive, bIsKillPedTask, bIsKillPlayerTask);
    if (bIsKillPlayerTask)
    {
        AddRelationship(pPed, PLAYER_RELATIONSHIP_KILL_OR_FOLLOW);
        return;
    }

    bool bIsFollowPedTask = false;
    bool bIsFollowPlayerTask = false;
    CTaskCategories::IsFollowPedTask(pTaskActive, bIsFollowPedTask, bIsFollowPlayerTask);
    if (bIsFollowPlayerTask)
    {
        AddRelationship(pPed, PLAYER_RELATIONSHIP_KILL_OR_FOLLOW);
        return;
    }

    bool bIsFleePedTask = false;
    bool bIsFleePlayerTask = false;
    // the original asks IsKillPedTask again here, not IsFleePedTask
    CTaskCategories::IsKillPedTask(pTaskActive, bIsFleePedTask, bIsFleePlayerTask);
    if (bIsFleePlayerTask)
    {
        AddRelationship(pPed, PLAYER_RELATIONSHIP_FLEE);
    }
}
