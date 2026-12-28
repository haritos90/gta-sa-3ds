#pragma once

#include "../Core/dma.h"
#include "Ped.h"

class CEmergencyPed : public CPed {
public:
  CEmergencyPed(uint32, uint32);
  virtual ~CEmergencyPed();      // vtable 0
  virtual void ProcessControl(); // vtable 10
  void MedicAI();
  void FiremanAI();
  bool InRange(CPed *pInjuredPed);
};
