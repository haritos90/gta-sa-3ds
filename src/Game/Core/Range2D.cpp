// Nothing calls these: they sit between QuadTree.cpp's code and Range3D.cpp's,
// where Android's file order puts this file As Android's, but with ABS where
// Android has fabsf: the ranges are worked out with fcom and fchs, not fabs
#include "Range2D.h"
#include "../Maths/Maths.h"
#include "../Maths/Vector.h"
#include <stdlib.h>

CRange2D::CRange2D(CVector2D vec2DTopLeft, CVector2D vec2DBotRight) {
  m_vec2DTopLeft = vec2DTopLeft;
  m_vec2DBotRight = vec2DBotRight;
}

CRange2D::~CRange2D() {}

bool CRange2D::IsInRange(CVector2D vec2DCoord) {
  if (vec2DCoord.x > m_vec2DTopLeft.x && vec2DCoord.x < m_vec2DBotRight.x &&
      vec2DCoord.y > m_vec2DTopLeft.y && vec2DCoord.y < m_vec2DBotRight.y)
    return true;
  return false;
}

CVector2D CRange2D::GetRandomPointInRange() {
  int32 nRandomRangeX, nRandomRangeY;

  nRandomRangeX = (int32)ABS(m_vec2DBotRight.x - m_vec2DTopLeft.x);
  nRandomRangeY = (int32)ABS(m_vec2DBotRight.y - m_vec2DTopLeft.y);

  CVector2D vec2DRandomPoint;

  vec2DRandomPoint.x = m_vec2DTopLeft.x + rand() % nRandomRangeX;
  vec2DRandomPoint.y = m_vec2DTopLeft.y + rand() % nRandomRangeY;

  return vec2DRandomPoint;
}

void CRange2D::DebugShowRange(float fRangeZ, int32 nColour) {}
