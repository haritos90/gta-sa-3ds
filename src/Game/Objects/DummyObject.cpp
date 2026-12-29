#include "DummyObject.h"
#include "../Buildings/IplStore.h"
#include "../Control/script.h"
#include "Object.h"
// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (84faa0-84fb40, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"
#ifdef PLATFORM_3DS
#include "../Core/Renderer.h"
#include "../Core/World.h"
#endif

CDummyObject::CDummyObject() {}

CDummyObject::CDummyObject(CObject *pObject) {
  SetModelIndexNoCreate(pObject->GetModelIndex());

  if (pObject->m_pRwObject)
    AttachToRwObject(pObject->GetRwObject(), true);
  pObject->DetachFromRwObject();

  SetIplIndex(pObject->GetIplIndex());
  SetAreaCode(pObject->GetAreaCode());

  CIplStore::IncludeEntity(GetIplIndex(), this);
}

CDummyObject::~CDummyObject() {}

CObject *CDummyObject::CreateObject() {
  m_nFlags.bImBeingRendered = true;
  CObject *pObject = CObject::Create(this);
  m_nFlags.bImBeingRendered = false;

  if (pObject == nullptr)
    return nullptr;

  // brain type 1: an object's script brain
  CTheScripts::ScriptsForBrains.CheckIfNewEntityNeedsScript(pObject, 1,
                                                            nullptr);

  m_nFlags.bIsVisible = false;
  m_nFlags.bUsesCollision = false;

  CEntity *pOldLod = GetLod();
  pObject->SetLod(pOldLod);
  SetLod(nullptr);
#ifdef PLATFORM_3DS
  if (pOldLod != nullptr)
    CRenderer::PortInvalidateDummySector(SECTOR_FROM_COORD(GetPosition().x),
                                         SECTOR_FROM_COORD(GetPosition().y));
#endif

  return pObject;
}

void CDummyObject::UpdateFromObject(CObject *pObject) {
  m_nFlags.bIsVisible = true;
  m_nFlags.bUsesCollision = true;

  pObject->m_nFlags.bImBeingRendered = true;
  AttachToRwObject(pObject->GetRwObject(), false);
  pObject->m_nFlags.bImBeingRendered = false;

  UpdateRwMatrix();

  pObject->DetachFromRwObject();

  if (pObject->GetIplIndex() > 0 &&
      CIplStore::IsIgnored(pObject->GetIplIndex())) {
    m_nFlags.bRenderDamaged = pObject->m_nFlags.bRenderDamaged;
    m_nFlags.bIsVisible = pObject->m_nFlags.bIsVisible;
    m_nFlags.bUsesCollision = pObject->m_nFlags.bUsesCollision;
  }

  CEntity *pOldLod = GetLod();
  CEntity *pNewLod = pObject->GetLod();
  SetLod(pNewLod);
  pObject->SetLod(nullptr);
#ifdef PLATFORM_3DS
  if (pOldLod != pNewLod)
    CRenderer::PortInvalidateDummySector(SECTOR_FROM_COORD(GetPosition().x),
                                         SECTOR_FROM_COORD(GetPosition().y));
#endif
}
