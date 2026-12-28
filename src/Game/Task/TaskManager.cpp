#include "TaskManager.h"
#include "Task.h"
// the original's file works out Camera.h and handlingMgr.h's constants at startup (852a90-852b30, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"
#ifdef PLATFORM_3DS
#include "ped_split_3ds.h"
#include <stdio.h>
#endif

CTaskManager::CTaskManager(CPed *pPed)
    : m_pPed(pPed)
{
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        m_tasks[i] = NULL;
    }
    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        m_tasksSecondary[i] = NULL;
    }
#ifdef PLATFORM_3DS
    m_nPrimaryMask = 0;
    m_nSecondaryMask = 0;
#endif
}

CTaskManager::~CTaskManager()
{
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        delete m_tasks[i];
        m_tasks[i] = NULL;
    }
    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        delete m_tasksSecondary[i];
        m_tasksSecondary[i] = NULL;
    }
#ifdef PLATFORM_3DS
    m_nPrimaryMask = 0;
    m_nSecondaryMask = 0;
#endif
}

void CTaskManager::SetTask(CTask *pTask, const int iPriority, const bool bForceNewTask)
{
    if (!pTask && m_tasks[iPriority])
    {
        delete m_tasks[iPriority];
        m_tasks[iPriority] = NULL;
#ifdef PLATFORM_3DS
        m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
#endif
    }
    else if (m_tasks[iPriority] != pTask)
    {
        delete m_tasks[iPriority];
        m_tasks[iPriority] = pTask;
        AddSubTasks(pTask);

        if (m_tasks[iPriority])
        {
            CTask *pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
            if (!pSimplestTask->IsSimpleTask())
            {
                delete m_tasks[iPriority];
                m_tasks[iPriority] = NULL;
            }
        }
#ifdef PLATFORM_3DS
        m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, m_tasks[iPriority] != NULL);
#endif
    }
}

CTask *CTaskManager::GetActiveTask() const
{
#ifdef PLATFORM_3DS
    if (!m_nPrimaryMask)
        return NULL;
    return m_tasks[__builtin_ctz((unsigned int)m_nPrimaryMask)];
#else
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        if (m_tasks[i])
        {
            return m_tasks[i];
        }
    }
    return NULL;
#endif
}

CTask *CTaskManager::GetSimplestActiveTask() const
{
    return GetSimplestTask(GetActiveTask());
}

CTask *CTaskManager::GetSimplestTask(const int iPriority) const
{
    return GetSimplestTask(m_tasks[iPriority]);
}

CTask *CTaskManager::FindActiveTaskByType(const int iTaskType) const
{
    CTask *pTaskOfType = NULL;
    CTask *pTask;
    pTask = GetActiveTask();

    while (pTask && !pTaskOfType)
    {
        if (pTask->GetTaskType() == iTaskType)
        {
            pTaskOfType = pTask;
        }
        pTask = pTask->GetSubTask();
    }

    if (pTaskOfType)
    {
        return pTaskOfType;
    }

    for (int i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        pTask = m_tasksSecondary[i];
        while (pTask && !pTaskOfType)
        {
            if (pTask->GetTaskType() == iTaskType)
            {
                pTaskOfType = pTask;
            }
            pTask = pTask->GetSubTask();
        }
    }

    return pTaskOfType;
}

CTask *CTaskManager::FindTaskByType(const int iPriority, const int iTaskType) const
{
    CTask *pTaskOfType = NULL;
    CTask *pTask;

    pTask = m_tasks[iPriority];
    while (pTask && !pTaskOfType)
    {
        if (pTask->GetTaskType() == iTaskType)
        {
            pTaskOfType = pTask;
        }
        pTask = pTask->GetSubTask();
    }

    return pTaskOfType;
}

void CTaskManager::SetTaskSecondary(CTask *pTaskSecondary, const int iType)
{
    if (m_tasksSecondary[iType] != pTaskSecondary)
    {
        delete m_tasksSecondary[iType];
        m_tasksSecondary[iType] = pTaskSecondary;
        AddSubTasks(pTaskSecondary);

        if (m_tasksSecondary[iType])
        {
            CTask *pSimplestTask = GetSimplestTask(m_tasksSecondary[iType]);
            if (!pSimplestTask->IsSimpleTask())
            {
                delete m_tasksSecondary[iType];
                m_tasksSecondary[iType] = NULL;
            }
        }
#ifdef PLATFORM_3DS
        m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, iType, m_tasksSecondary[iType] != NULL);
#endif
    }
}

CTask *CTaskManager::GetTaskSecondary(const int iType) const
{
    return m_tasksSecondary[iType];
}

bool CTaskManager::HasTaskSecondary(const CTask *pTaskSecondary) const
{
    bool b = false;
    int i;
    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        if (pTaskSecondary == m_tasksSecondary[i])
        {
            b = true;
            break;
        }
    }
    return b;
}

void CTaskManager::ClearTaskEventResponse()
{
    if (m_tasks[TASK_PRIORITY_EVENT_RESPONSE_TEMP])
    {
        SetTask(NULL, TASK_PRIORITY_EVENT_RESPONSE_TEMP, false);
    }
    else if (m_tasks[TASK_PRIORITY_EVENT_RESPONSE_NONTEMP])
    {
        SetTask(NULL, TASK_PRIORITY_EVENT_RESPONSE_NONTEMP, false);
    }
}

void CTaskManager::AddSubTasks(CTask *pTask)
{
    while (pTask && !pTask->IsSimpleTask())
    {
        CTaskComplex *pComplexTask = (CTaskComplex *)pTask;
        CTask *pSubTask = pComplexTask->CreateFirstSubTask(m_pPed);
        if (pSubTask)
        {
            pComplexTask->SetSubTask(pSubTask);
        }
        else
        {
            SetNextSubTask(pComplexTask->GetParent());
        }
        pTask = pSubTask;
    }
}

void CTaskManager::ManageTasks()
{
    int i;
    CTask *pSimplestTask;
    int iPriority = -1;
#ifdef PLATFORM_3DS
    const bool bUseSkip = PortPedSkipEnabled();
    const bool bCheckSkip = PortPedSkipCheck();
#endif

#ifdef PLATFORM_3DS
    if (m_nPrimaryMask)
        iPriority = __builtin_ctz((unsigned int)m_nPrimaryMask);
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
    if (bCheckSkip)
    {
        const uint8 actualPrimary = PortPedSecondaryComputeMask((const void *const *)m_tasks, TASK_PRIORITY_MAX);
        if (actualPrimary != m_nPrimaryMask)
        {
            char detail[64];
            snprintf(detail, sizeof(detail), "pri-mask cached=%u actual=%u", (unsigned)m_nPrimaryMask,
                     (unsigned)actualPrimary);
            PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, detail);
        }
    }
#endif
#else
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        if (m_tasks[i])
        {
            iPriority = i;
            break;
        }
    }
#endif

    if (iPriority > -1)
    {
#ifdef PLATFORM_3DS
        if (bUseSkip)
        {
            CTask *pRoot = m_tasks[iPriority];
            const bool bSimpleRoot = pRoot->IsSimpleTask();
            pSimplestTask = bSimpleRoot ? pRoot : GetSimplestTask(pRoot);
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
            if (bCheckSkip && bSimpleRoot)
            {
                CTask *pStock = GetSimplestTask(pRoot);
                if (pStock != pSimplestTask)
                    PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, "primary-root-simplest");
            }
#endif
            if (!pSimplestTask->IsSimpleTask())
            {
                delete m_tasks[iPriority];
                m_tasks[iPriority] = NULL;
                m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
                return;
            }

            int iAttempts = 0;
            bool bFoundSimpleTaskThatIsntFinished = false;
            while (!bFoundSimpleTaskThatIsntFinished)
            {
                iAttempts++;
                if (iAttempts > TASKMANAGER_MAX_SIMPLEST_TASK_TRIES)
                {
                    bFoundSimpleTaskThatIsntFinished = true;
                }

                CTask *pCurRoot = m_tasks[iPriority];
                CTask *pLeaf = pCurRoot->IsSimpleTask() ? pCurRoot : ParentsControlChildrenLeaf(pCurRoot);
                if (pLeaf && m_tasks[iPriority] == pCurRoot)
                {
                    pSimplestTask = pLeaf;
                    PORT_PED_SKIP_COUNT(PORT_PED_SKIP_TASK_MGR, true);
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
                    if (bCheckSkip)
                    {
                        CTask *pStock = GetSimplestTask(m_tasks[iPriority]);
                        if (pStock != pSimplestTask || !pStock->IsSimpleTask())
                            PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, "primary-leaf-simplest");
                    }
#endif
                }
                else
                {
                    PORT_PED_SKIP_COUNT(PORT_PED_SKIP_TASK_MGR, false);
                    pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
                    if (!pSimplestTask->IsSimpleTask())
                    {
                        SetNextSubTask(pSimplestTask->GetParent());
                        pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
                        if (!pSimplestTask->IsSimpleTask())
                        {
                            delete m_tasks[iPriority];
                            m_tasks[iPriority] = NULL;
                            m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
                            break;
                        }
                    }
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
                    if (bCheckSkip)
                    {
                        CTask *pStock = GetSimplestTask(m_tasks[iPriority]);
                        if (pStock != pSimplestTask)
                            PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, "primary-post-simplest");
                    }
#endif
                }

                if (((CTaskSimple *)pSimplestTask)->ProcessPed(m_pPed))
                {
                    SetNextSubTask(pSimplestTask->GetParent());
                    if (!m_tasks[iPriority]->GetSubTask())
                    {
                        delete m_tasks[iPriority];
                        m_tasks[iPriority] = NULL;
                        m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
                        break;
                    }
                }
                else
                {
                    bFoundSimpleTaskThatIsntFinished = true;
                }
            }
        }
        else
#endif
        {
            pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
            if (!pSimplestTask->IsSimpleTask())
            {
                delete m_tasks[iPriority];
                m_tasks[iPriority] = NULL;
#ifdef PLATFORM_3DS
                m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
#endif
                return;
            }

            int iAttempts = 0;
            bool bFoundSimpleTaskThatIsntFinished = false;
            while (!bFoundSimpleTaskThatIsntFinished)
            {
                iAttempts++;
                if (iAttempts > TASKMANAGER_MAX_SIMPLEST_TASK_TRIES)
                {
                    bFoundSimpleTaskThatIsntFinished = true;
                }

                ParentsControlChildren(m_tasks[iPriority]);

                pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
                if (!pSimplestTask->IsSimpleTask())
                {
                    SetNextSubTask(pSimplestTask->GetParent());
                    pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
                    if (!pSimplestTask->IsSimpleTask())
                    {
                        delete m_tasks[iPriority];
                        m_tasks[iPriority] = NULL;
#ifdef PLATFORM_3DS
                        m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
#endif
                        break;
                    }
                }

                pSimplestTask = GetSimplestTask(m_tasks[iPriority]);
                if (((CTaskSimple *)pSimplestTask)->ProcessPed(m_pPed))
                {
                    SetNextSubTask(pSimplestTask->GetParent());
                    if (!m_tasks[iPriority]->GetSubTask())
                    {
                        delete m_tasks[iPriority];
                        m_tasks[iPriority] = NULL;
#ifdef PLATFORM_3DS
                        m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, iPriority, false);
#endif
                        break;
                    }
                }
                else
                {
                    bFoundSimpleTaskThatIsntFinished = true;
                }
            }
        }
    }

#ifdef PLATFORM_3DS
    if (bUseSkip)
    {
        const bool bSecondaryEmpty = (m_nSecondaryMask == 0);
        PORT_PED_SKIP_COUNT(PORT_PED_SKIP_TASK_MGR, bSecondaryEmpty);
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
        if (bCheckSkip)
        {
            const uint8 actualMask =
                PortPedSecondaryComputeMask((const void *const *)m_tasksSecondary, TASK_SECONDARY_MAX);
            if (actualMask != m_nSecondaryMask)
            {
                char detail[64];
                snprintf(detail, sizeof(detail), "sec-mask cached=%u actual=%u", (unsigned)m_nSecondaryMask,
                         (unsigned)actualMask);
                PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, detail);
            }
        }
#endif
        if (bSecondaryEmpty && !bCheckSkip)
            return;
    }
#endif

    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        CTask *pTaskSecondary = m_tasksSecondary[i];
        if (pTaskSecondary)
        {
            bool bFoundSimpleTaskThatIsntFinished = false;
            while (!bFoundSimpleTaskThatIsntFinished)
            {
#ifdef PLATFORM_3DS
                if (bUseSkip)
                {
                    CTask *pLeaf =
                        pTaskSecondary->IsSimpleTask() ? pTaskSecondary : ParentsControlChildrenLeaf(pTaskSecondary);
                    if (pLeaf)
                    {
                        pSimplestTask = pLeaf;
                        PORT_PED_SKIP_COUNT(PORT_PED_SKIP_TASK_MGR, true);
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
                        if (bCheckSkip)
                        {
                            CTask *pStock = GetSimplestTask(pTaskSecondary);
                            if (pStock != pSimplestTask || !pStock->IsSimpleTask())
                                PortPedSkipMismatch(PORT_PED_SKIP_TASK_MGR, "secondary-leaf-simplest");
                        }
#endif
                    }
                    else
                    {
                        PORT_PED_SKIP_COUNT(PORT_PED_SKIP_TASK_MGR, false);
                        pSimplestTask = GetSimplestTask(pTaskSecondary);
                    }
                    if (!pSimplestTask->IsSimpleTask())
                    {
                        delete pTaskSecondary;
                        m_tasksSecondary[i] = NULL;
                        m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, i, false);
                        bFoundSimpleTaskThatIsntFinished = true;
                    }
                    else
                    {
                        if (((CTaskSimple *)pSimplestTask)->ProcessPed(m_pPed))
                        {
                            SetNextSubTask(pSimplestTask->GetParent());
                            if (!pTaskSecondary->GetSubTask())
                            {
                                delete pTaskSecondary;
                                m_tasksSecondary[i] = NULL;
                                m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, i, false);
                                bFoundSimpleTaskThatIsntFinished = true;
                            }
                        }
                        else
                        {
                            bFoundSimpleTaskThatIsntFinished = true;
                        }
                    }
                    continue;
                }
#endif
                ParentsControlChildren(pTaskSecondary);

                pSimplestTask = GetSimplestTask(pTaskSecondary);
                if (!pSimplestTask->IsSimpleTask())
                {
                    delete pTaskSecondary;
                    m_tasksSecondary[i] = NULL;
#ifdef PLATFORM_3DS
                    m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, i, false);
#endif
                    bFoundSimpleTaskThatIsntFinished = true;
                }
                else
                {
                    pSimplestTask = GetSimplestTask(pTaskSecondary);
                    if (((CTaskSimple *)pSimplestTask)->ProcessPed(m_pPed))
                    {
                        SetNextSubTask(pSimplestTask->GetParent());
                        if (!pTaskSecondary->GetSubTask())
                        {
                            delete pTaskSecondary;
                            m_tasksSecondary[i] = NULL;
#ifdef PLATFORM_3DS
                            m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, i, false);
#endif
                            bFoundSimpleTaskThatIsntFinished = true;
                        }
                    }
                    else
                    {
                        bFoundSimpleTaskThatIsntFinished = true;
                    }
                }
            }
        }
    }
}

void CTaskManager::Flush()
{
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        delete m_tasks[i];
        m_tasks[i] = NULL;
    }
    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        delete m_tasksSecondary[i];
        m_tasksSecondary[i] = NULL;
    }
#ifdef PLATFORM_3DS
    m_nPrimaryMask = 0;
    m_nSecondaryMask = 0;
#endif
}

void CTaskManager::FlushImmediately()
{
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        if (m_tasks[i])
        {
            if (m_tasks[i]->MakeAbortable(m_pPed, CTask::ABORT_PRIORITY_IMMEDIATE, NULL))
            {
                delete m_tasks[i];
                m_tasks[i] = NULL;
#ifdef PLATFORM_3DS
                m_nPrimaryMask = PortPedSecondaryUpdateMask(m_nPrimaryMask, i, false);
#endif
            }
        }
    }
    for (i = 0; i < TASK_SECONDARY_MAX; i++)
    {
        if (m_tasksSecondary[i])
        {
            if (m_tasksSecondary[i]->MakeAbortable(m_pPed, CTask::ABORT_PRIORITY_IMMEDIATE, NULL))
            {
                delete m_tasksSecondary[i];
                m_tasksSecondary[i] = NULL;
#ifdef PLATFORM_3DS
                m_nSecondaryMask = PortPedSecondaryUpdateMask(m_nSecondaryMask, i, false);
#endif
            }
        }
    }
}

void CTaskManager::SetNextSubTask(CTask *pTask)
{
    if (pTask == NULL)
        return;

    CTaskComplex *pComplexTask = (CTaskComplex *)pTask;
    CTask *pSubTask = pComplexTask->CreateNextSubTask(m_pPed);

    if (pSubTask)
    {
        pComplexTask->SetSubTask(pSubTask);
        AddSubTasks(pSubTask);
    }
    else
    {
        pComplexTask->SetSubTask(NULL);
        SetNextSubTask(pComplexTask->GetParent());
    }
}

CTask *CTaskManager::GetSimplestTask(CTask *pTask)
{
    CTask *pSimplestTask = NULL;
    while (pTask)
    {
        pSimplestTask = pTask;
        pTask = pTask->GetSubTask();
    }
    return pSimplestTask;
}

void CTaskManager::ParentsControlChildren(CTask *pTask)
{
    if (pTask == NULL)
        return;

    if (pTask->IsSimpleTask())
        return;

    CTaskComplex *pComplexTask = (CTaskComplex *)pTask;
    CTask *pOldSubTask = pComplexTask->GetSubTask();
    CTask *pNewSubTask = pComplexTask->ControlSubTask(m_pPed);

    if (pOldSubTask != pNewSubTask)
    {
        pOldSubTask->MakeAbortable(m_pPed, CTask::ABORT_PRIORITY_URGENT, NULL);
        pComplexTask->SetSubTask(pNewSubTask);
        AddSubTasks(pNewSubTask);
    }
    else
    {
        ParentsControlChildren(pComplexTask->GetSubTask());
    }
}

#ifdef PLATFORM_3DS
CTask *CTaskManager::ParentsControlChildrenLeaf(CTask *pTask)
{
    while (pTask && !pTask->IsSimpleTask())
    {
        CTaskComplex *pComplexTask = (CTaskComplex *)pTask;
        CTask *pOldSubTask = pComplexTask->GetSubTask();
        CTask *pNewSubTask = pComplexTask->ControlSubTask(m_pPed);

        if (pOldSubTask != pNewSubTask)
        {
            pOldSubTask->MakeAbortable(m_pPed, CTask::ABORT_PRIORITY_URGENT, NULL);
            pComplexTask->SetSubTask(pNewSubTask);
            AddSubTasks(pNewSubTask);
            return NULL;
        }
        pTask = pComplexTask->GetSubTask();
    }
    return pTask;
}
#endif

void CTaskManager::StopTimers(const CEvent *pEvent)
{
#ifdef PLATFORM_3DS
    unsigned int mask = m_nPrimaryMask;
    while (mask)
    {
        const int i = __builtin_ctz(mask);
        mask &= mask - 1u;
        m_tasks[i]->StopTimer(pEvent);
    }
#else
    int i;
    for (i = 0; i < TASK_PRIORITY_MAX; i++)
    {
        CTask *pTask = m_tasks[i];
        if (pTask)
        {
            pTask->StopTimer(pEvent);
        }
    }
#endif
}
