// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/Dummy.h"
#include "PedType.h" // ePedType, for SetPedType/GetPedType (Android's DummyPed.h includes it)

class CDummyPed : public CDummy {
public:
  CDummyPed();
  ~CDummyPed() override; // vtable 0
  // libGTASA's DWARF declares these (DummyPed.h:24, :25); no libGTASA unit
  // defines them
  void SetPedType(ePedType);
  ePedType GetPedType();
  // libGTASA's DWARF declares these (DummyPed.h:27, :28); no libGTASA unit
  // defines them
  void SetPedOccupation(uint32);
  uint32 GetPedOccupation();
};
