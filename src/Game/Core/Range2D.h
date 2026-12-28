#pragma once

#include "../Maths/Vector2D.h"
#include "dma.h"

class CRange2D {
  CVector2D m_vec2DTopLeft;
  CVector2D m_vec2DBotRight;

public:
  CRange2D(CVector2D, CVector2D);
  ~CRange2D();
  void SetTopLeft(CVector2D);
  CVector2D GetTopLeft();
  void SetBotRight(CVector2D);
  CVector2D GetBotRight();
  bool IsInRange(CVector2D vec2DCoord);
  CVector2D GetRandomPointInRange();
  void DebugShowRange(float fRangeZ, int32 nColour);
};
