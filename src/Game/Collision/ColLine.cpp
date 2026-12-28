#include "ColLine.h"

CColLine::CColLine(const CVector &vecStart, const CVector &vecEnd) {
  m_vecStart = vecStart;
  m_vecEnd = vecEnd;
}

void CColLine::Set(const CVector &vecStart, const CVector &vecEnd) {
  m_vecStart = vecStart;
  m_vecEnd = vecEnd;
}
