#pragma once

#include "../Core/dma.h"
#include "Ped.h"

class CEmergencyPed : public CPed {
public:
  CEmergencyPed(uint32, uint32);
  ~CEmergencyPed() override;      // vtable 0
  void ProcessControl() override; // vtable 10
  void MedicAI();
  void FiremanAI();
  bool InRange(CPed *pInjuredPed);
};
