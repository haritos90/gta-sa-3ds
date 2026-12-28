#pragma once

#include "../Core/dma.h"

struct ColData {
  uint8 m_nSurfaceType;
  uint8 m_nPieceType;
  uint8 m_lighting;
};

// m_lighting of a volume made in code: full day and night (ColTriangle.h has
// the byte's layout). Here, where CColSphere's and CColBox's Set see it. Real
// name unknown: Android has the literal
#define COL_LIGHTING_FULL 0xff // real name unknown
