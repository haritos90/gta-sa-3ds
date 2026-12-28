#include "ColBox.h"

void CBox::Set(const CVector &vecMin, const CVector &vecMax) {
  m_vecMin = vecMin;
  m_vecMax = vecMax;
}

void CBox::Recalc() {
  if (m_vecMin.x > m_vecMax.x) {
    const float tmp = m_vecMin.x;
    m_vecMin.x = m_vecMax.x;
    m_vecMax.x = tmp;
  }

  if (m_vecMin.y > m_vecMax.y) {
    const float tmp = m_vecMin.y;
    m_vecMin.y = m_vecMax.y;
    m_vecMax.y = tmp;
  }

  if (m_vecMin.z > m_vecMax.z) {
    const float tmp = m_vecMin.z;
    m_vecMin.z = m_vecMax.z;
    m_vecMax.z = tmp;
  }
}

void CColBox::Set(const CVector &vecMin, const CVector &vecMax,
                  uint8 nSurfaceType, uint8 nPieceType, uint8 nLighting) {
  m_vecMin = vecMin;
  m_vecMax = vecMax;

  m_data.m_nSurfaceType = nSurfaceType;
  m_data.m_nPieceType = nPieceType;
  m_data.m_lighting = nLighting;
}

CColBox &CColBox::operator=(const CColBox &s) {
  m_vecMin = s.m_vecMin;
  m_vecMax = s.m_vecMax;

  m_data = s.m_data;

  return *this;
}
