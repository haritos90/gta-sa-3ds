#include "references.h"
#include "../Objects/CutsceneObject.h"
#include "../Peds/PedGroup.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/copped.h"
#include "../Vehicles/Heli.h"
#include "Entity.h"
#include "Pools.h"
#include "player.h"

CReference *CReferences::pEmptyList;
CReference CReferences::aRefs[NUM_REFERENCES];

void CReferences::Init() {
  Int16 C;

  pEmptyList = &aRefs[0];

  for (C = 0; C < NUM_REFERENCES; C++) {
    aRefs[C].pNext = &aRefs[C] + 1;
    aRefs[C].ppReferenceAddress = nullptr;
  }

  aRefs[NUM_REFERENCES - 1].pNext = nullptr;
}

Int32 CReferences::ListSize(CReference *pListHead) {
  CReference *pRef = pListHead;
  Int32 Size = 0;

  while (pRef) {
    pRef = pRef->pNext;
    Size++;
  }

  return Size;
}

void CEntity::RegisterReference(CEntity **ppAddress) {
  if (GetIsTypeBuilding() && !m_nFlags.bIsTempBuilding &&
      !m_nFlags.bIsProcObject && !m_iplIndex)
    return;

  CReference *pRef, *pNewRef;

  pRef = pReferences;
  while (pRef) {
    if (pRef->ppReferenceAddress == (void **)ppAddress)
      return;
    pRef = pRef->pNext;
  }

  CEntity *pEntity;

  if (CReferences::pEmptyList == nullptr) {
    CPedPool &pedPool = CPools::GetPedPool();
    int32 i = pedPool.GetSize();
    while (i--) {
      pEntity = pedPool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  if (CReferences::pEmptyList == nullptr) {
    CVehiclePool &vehiclePool = CPools::GetVehiclePool();
    int32 i = vehiclePool.GetSize();
    while (i--) {
      pEntity = vehiclePool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  if (CReferences::pEmptyList == nullptr) {
    CObjectPool &objectPool = CPools::GetObjectPool();
    int32 i = objectPool.GetSize();
    while (i--) {
      pEntity = objectPool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  // the list's head copied before the test: with Android's test of pEmptyList
  // itself, the optimiser knows it's set after each loop's break and threads
  // the breaks past the test into the block (`retarget known` to line 114 in
  // the logging compiler's blocks lines), so cl saves ebx, esi and edi before
  // the first jne; the original's breaks go to the test, so its test wasn't the
  // global the breaks test
  pNewRef = CReferences::pEmptyList;
  if (pNewRef) {
    CReferences::pEmptyList = pNewRef->pNext;
    pNewRef->pNext = pReferences;
    pReferences = pNewRef;
    pNewRef->ppReferenceAddress = (void **)ppAddress;
  }
}

void CEntity::CleanUpOldReference(CEntity **ppAddress) {
  if (pReferences) {
    CReference *pRef, **ppOldRef;

    ppOldRef = &pReferences;
    pRef = pReferences;
    while (pRef) {
      if (pRef->ppReferenceAddress == (void **)ppAddress) {
        *ppOldRef = pRef->pNext;
        pRef->pNext = CReferences::pEmptyList;
        CReferences::pEmptyList = pRef;
        pRef->ppReferenceAddress = nullptr;
        return;
      }
      ppOldRef = &pRef->pNext;
      pRef = pRef->pNext;
    }
  }
}

void CEntity::ResolveReferences() {
  CReference *pRef, *pLastRef;

  for (pRef = pReferences; pRef; pRef = pRef->pNext) {
    if (*pRef->ppReferenceAddress == this)
      *pRef->ppReferenceAddress = nullptr;
  }

  pRef = pReferences;
  if (pRef) {
    pLastRef = pRef;
    pLastRef->ppReferenceAddress = nullptr;
    while (pLastRef->pNext) {
      pLastRef = pLastRef->pNext;
      pLastRef->ppReferenceAddress = nullptr;
    }
    pLastRef->pNext = CReferences::pEmptyList;
    CReferences::pEmptyList = pReferences;
    pReferences = nullptr;
  }
}

void CEntity::PruneReferences() {
  CReference *pRef, **ppRef, *pNextRef;

  pRef = pReferences;
  ppRef = &pReferences;
  while (pRef) {
    if (*pRef->ppReferenceAddress != this) {
      pNextRef = pRef->pNext;
      *ppRef = pNextRef;
      pRef->pNext = CReferences::pEmptyList;
      CReferences::pEmptyList = pRef;
      pRef->ppReferenceAddress = nullptr;
      pRef = pNextRef;
    } else {
      ppRef = &pRef->pNext;
      pRef = pRef->pNext;
    }
  }
}

void CReferences::RemoveReferencesToPlayer() {
  if (FindPlayerVehicle())
    FindPlayerVehicle()->ResolveReferences();

  if (FindPlayerPed()) {
    FindPlayerPed()->ResolveReferences();
    CPedGroups::ms_groups[FindPlayerPed()->GetPlayerData()->m_PlayerGroup]
        .GetGroupMembership()
        ->SetLeader(FindPlayerPed());
    CPedGroups::ms_groups[FindPlayerPed()->GetPlayerData()->m_PlayerGroup]
        .Process();
  }
}

void CReferences::PruneAllReferencesInWorld() {
  CPedPool &PedPool = CPools::GetPedPool();
  CPed *pPed;
  int32 i = PedPool.GetSize();
  while (i--) {
    pPed = PedPool.GetSlot(i);
    if (pPed)
      pPed->PruneReferences();
  }

  CVehiclePool &VehiclePool = CPools::GetVehiclePool();
  CVehicle *pVeh;
  i = VehiclePool.GetSize();
  while (i--) {
    pVeh = VehiclePool.GetSlot(i);
    if (pVeh)
      pVeh->PruneReferences();
  }

  CObjectPool &ObjectPool = CPools::GetObjectPool();
  CObject *pObj;
  i = ObjectPool.GetSize();
  while (i--) {
    pObj = ObjectPool.GetSlot(i);
    if (pObj)
      pObj->PruneReferences();
  }
}
