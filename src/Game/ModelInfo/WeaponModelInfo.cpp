#include "WeaponModelInfo.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/handy.h"
#include "../Vehicles/Vehicle.h"
#include "../Weapons/WeaponInfo.h"

void CWeaponModelInfo::Init() {
  CClumpModelInfo::Init();
  m_weaponInfo = WEAPONTYPE_UNARMED;
}

void CWeaponModelInfo::SetClump(RpClump *pClump) {
  CClumpModelInfo::SetClump(pClump);
  RpClumpForAllAtomics(pClump, SetAtomicRendererCB,
                       (void *)CVisibilityPlugins::RenderWeaponCB);

  RwFrame *pFlashFrame = GetFrameFromName(pClump, "gunflash");
  if (pFlashFrame) {
    RpAtomic *pFlashAtomic = (RpAtomic *)GetFirstObject(pFlashFrame);
    if (pFlashAtomic) {
      CVehicle::SetComponentAtomicAlpha(pFlashAtomic, 0);
      rwObjectSetFlags(pFlashAtomic, 0);

      RpGeometry *pGeom = RpAtomicGetGeometry(pFlashAtomic);
      RpMaterial *pMat = RpGeometryGetMaterial(pGeom, 0);
      pMat->surfaceProps.ambient = WEAPON_FLASH_AMBIENT;
    }
  }
}
