// Partial: declarations are added as decompiled units need them.
#pragma once

#include <stddef.h>

class CPed;
class CVector;

class CAccident {
public:
  CPed *m_pInjuredPed;
  bool m_bBeingDealtWith;
  bool m_bHealed;
  // PC builds CAccidentManager's array with these: its ctor passes both to the
  // eh vector constructor iterator (56ce30), so the default constructor is
  // 56cde0 and the empty destructor nullsub_31 (56cdf0)
  CAccident()
      : m_pInjuredPed(nullptr), m_bBeingDealtWith(false), m_bHealed(false) {}
  ~CAccident() {}
  CAccident(CPed *pInjuredPed)
      : m_pInjuredPed(pInjuredPed), m_bBeingDealtWith(false), m_bHealed(false) {
  }
  bool IsFree() const;
};

class CAccidentManager {
  friend CAccidentManager *GetAccidentManager();

  // the DWARF's anonymous enum in the class (accident.h:49)
  enum {
    MAX_NUM_ACCIDENTS = 16,
  };

  CAccident m_accidents[MAX_NUM_ACCIDENTS];

public:
  ~CAccidentManager();
  void ReportAccident(CPed *pInjuredPed);
  CAccident *GetNearestFreeAccident(const CVector &vPos,
                                    bool bCorpseMustHaveHead);
  CAccident *GetNearestFreeAccidentExceptThisOne(const CVector &vPos,
                                                 CAccident *exclude,
                                                 bool bCorpseMustHaveHead);
  int ComputeNoOfFreeAccidents() const;

private:
  CAccidentManager();
};

CAccidentManager *GetAccidentManager();
