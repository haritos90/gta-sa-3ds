#pragma once

#include "../Maths/Vector.h"
#include "dma.h"

class CRange3D {
  CVector m_vecTopLeft;
  CVector m_vecBotRight;

public:
  CRange3D();
  CRange3D(CVector, CVector);
  ~CRange3D();
  void SetTopLeft(CVector);
  CVector GetTopLeft();
  void SetBotRight(CVector);
  CVector GetBotRight();
  bool IsInRange(CVector vecCoord);
  CVector GetRandomPointInRange();
  void DebugShowRange(int32 nColour);
};
