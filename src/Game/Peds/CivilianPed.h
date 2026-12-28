#pragma once

#include "../Core/dma.h"
#include "Ped.h"
#include "PedType.h"

class CCivilianPed : public CPed {
public:
  CCivilianPed(ePedType, UInt32);
  virtual ~CCivilianPed();       // vtable 0
  virtual void ProcessControl(); // vtable 10
};
