#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "ColData.h"

class CColBox;
class CVector;

class CBox {
public:
  CVector m_vecMin;
  CVector m_vecMax;
  void Set(const CVector &vecMin, const CVector &vecMax);
  void Recalc();
};

class CColBox : public CBox {
public:
  ColData m_data;
  void Set(const CVector &vecMin, const CVector &vecMax, uint8 nSurfaceType,
           uint8 nPieceType, uint8 nLighting);
  CColBox() = default;
  CColBox(const CColBox &) = default;
  CColBox &operator=(const CColBox &s);
};
