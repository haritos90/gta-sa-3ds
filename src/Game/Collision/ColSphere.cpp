#include "ColSphere.h"
#include "../Core/General.h"
#include "../Maths/Maths.h"

void CSphere::Set(float fRadius, const CVector &vecCentre) {
  m_fRadius = fRadius;
  m_vecCentre = vecCentre;
}

void CColSphere::Set(float fRadius, const CVector &vecCentre,
                     uint8 nSurfaceType, uint8 nPieceType, uint8 nLighting) {
  m_fRadius = fRadius;
  m_vecCentre = vecCentre;

  m_data.m_nSurfaceType = nSurfaceType;
  m_data.m_nPieceType = nPieceType;
  m_data.m_lighting = nLighting;
}

void CColDisk::Set(float fRadius, const CVector &vecCentre,
                   const CVector &vecThickness, float fThickness,
                   uint8 nSurfaceType, uint8 nPieceType, uint8 nLighting) {
  m_fRadius = fRadius;
  m_vecCentre = vecCentre;
  m_vecThickness = vecThickness;
  m_fThickness = fThickness;

  m_data.m_nSurfaceType = nSurfaceType;
  m_data.m_nPieceType = nPieceType;
  m_data.m_lighting = nLighting;
}

bool CColSphere::IntersectRay(const CVector &v, const CVector &w, CVector &v1,
                              CVector &v2) const {
  const CVector &p = m_vecCentre;
  const float r = m_fRadius;

  const CVector vp = v - p;

  const float a = 1.0f;
  const float b = 2.0f * DotProduct(vp, w);
  const float c = vp.MagnitudeSqr() - r * r;

  float tMinus;
  float tPlus;

  if (!CGeneral::SolveQuadratic(a, b, c, tMinus, tPlus))
    return false;

  v1 = v + w * tMinus;
  v2 = v + w * tPlus;

  return true;
}

bool CColSphere::IntersectPoint(const CVector &v) const {
  CVector vDiff;
  vDiff.FromSubtract(m_vecCentre, v);

  return vDiff.MagnitudeSqr() < m_fRadius * m_fRadius;
}

// the result is a flag that starts false: the original holds false in a
// register from the start, where returning the comparison gives two returns.
// Locals as libGTASA's DWARF has them (vDiff, d2, r2, bFlag = const 0,
// ColSphere.cpp 115-120); an r15c compile of this form gives its DWARF and
// bytes
bool CColSphere::IntersectSphere(const CColSphere &otherSphere) const {
  CVector vDiff;
  vDiff.FromSubtract(m_vecCentre, otherSphere.m_vecCentre);

  const float d2 = vDiff.MagnitudeSqr();
  const float r2 =
      (m_fRadius + otherSphere.m_fRadius) * (m_fRadius + otherSphere.m_fRadius);

  bool bFlag = false;
  if (d2 < r2)
    bFlag = true;

  return bFlag;
}

bool CColSphere::IntersectEdge(const CVector &start, const CVector &end,
                               CVector &v1, CVector &v2) const {
  const CVector &p = m_vecCentre;
  const float r = m_fRadius;

  CVector vp;
  vp.FromSubtract(start, p);

  CVector w;
  w.FromSubtract(end, start);

  const float l = w.Magnitude();
  w.Normalise();

  const float a = 1.0f;
  const float b = 2.0f * DotProduct(vp, w);
  const float c = vp.MagnitudeSqr() - r * r;

  const float alpha = b * b - 4.0f * a * c;
  if (alpha < 0.0f)
    return false;
  else {
    const float beta = CMaths::Sqrt(alpha);
    const float tPlus = (-b + beta) / (2.0f * a);
    const float tMinus = (-b - beta) / (2.0f * a);

    if (tMinus > l || tPlus < 0.0f)
      return false;

    v2 = end;
    if (tPlus < l) {
      v2 = w;
      v2 *= tPlus;
      v2.FromAdd(start, v2);
    }

    v1 = start;
    if (tMinus > 0.0f) {
      v1 = w;
      v1 *= tMinus;
      v1.FromAdd(start, v1);
    }

    return true;
  }
}
