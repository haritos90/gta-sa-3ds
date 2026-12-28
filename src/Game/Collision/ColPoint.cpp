#include "ColPoint.h"

CColPoint &CColPoint::operator=(const CColPoint &p) {
  m_vecPosition = p.m_vecPosition;
  m_vecNormal = p.m_vecNormal;

  m_dataA = p.m_dataA;
  m_dataB = p.m_dataB;

  m_fDepth = p.m_fDepth;

  return *this;
}
