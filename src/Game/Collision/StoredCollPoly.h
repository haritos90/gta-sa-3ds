#pragma once

#include "../Maths/Vector.h"

// 0x2c bytes: CVehicle's two are 0x2c apart, each with its lighting at 0x28
class CStoredCollPoly {
public:
  CVector V1;
  CVector V2;
  CVector V3;
  bool bValidPolyStored;
  uint32 lighting;
};
