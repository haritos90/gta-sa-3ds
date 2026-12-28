// Partial: declarations are added as decompiled units need them.
#pragma once

#include "Ped.h"

// 0x7c4 bytes, the ped pool's stride: the ped pool's storage is sized by
// CCopPed (Pools.h)
enum eCopType {
  COPTYPE_NORMAL,
  COPTYPE_MOTORCYCLE,
  COPTYPE_SWAT,
  COPTYPE_HELI_SWAT,
  COPTYPE_FBI,
  COPTYPE_ARMY,
  COPTYPE_MIAMIVICE,
  COPTYPE_RURAL,
};

// the criminals a cop chases at once (m_aCriminalsImAfter). Real name unknown:
// Android has the literal
#define NUM_COP_CRIMINALS 5 // real name unknown

class CCopPed : public CPed {
public:
  bool m_bRoadBlockCop;       // 0x79c
  bool m_bRemoveIfNonVisible; // 0x79d
  int32 m_CopType;            // 0x7a0
  Int32 m_nStuckCounter;      // 0x7a4
protected:
  CCopPed *m_pPartner;                          // 0x7a8
  CPed *m_aCriminalsImAfter[NUM_COP_CRIMINALS]; // 0x7ac
  bool m_bIAmDriver;                            // 0x7c0

public:
  CCopPed(eCopType);
  ~CCopPed() override;            // vtable 0
  void ProcessControl() override; // vtable 10
  void SetIAmDriver(bool b) { m_bIAmDriver = b; }
  bool IAmDriver() { return m_bIAmDriver; }
  void SetPartner(CCopPed *pPed);
  CCopPed *GetPartner() { return m_pPartner; }
  CPed *GetCriminalToKill(int32 i) { return m_aCriminalsImAfter[i]; }
  int32 AddCriminalToKill(CPed *pCriminal);
  void RemoveCriminalToKill(CPed *pCriminal, int32 i);
  void ClearCriminalsToKill();
};
