#pragma once

#include "../Core/dma.h"
#include "Ped.h"
#include "PedType.h"

class CCivilianPed : public CPed {
public:
  CCivilianPed(ePedType, UInt32);
  ~CCivilianPed() override;       // vtable 0
  void ProcessControl() override; // vtable 10
};
