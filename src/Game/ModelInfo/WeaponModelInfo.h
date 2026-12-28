// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "ClumpModelInfo.h"

// SetClump's ambient light on the gun flash's material. Real name unknown:
// Android has the literal
#define WEAPON_FLASH_AMBIENT 16.0f // real name unknown

class CWeaponModelInfo : public CClumpModelInfo {
  int32 m_weaponInfo;

public:
  CWeaponModelInfo() {}
  void Init() override;                                    // vtable 7
  uint8 GetModelType() override { return MI_TYPE_WEAPON; } // vtable 5
  void SetClump(RpClump *pClump) override;                 // vtable 17
  void SetWeaponInfo(int weapon) { m_weaponInfo = weapon; }
  int GetWeaponInfo() const { return m_weaponInfo; }
};
