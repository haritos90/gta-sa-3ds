// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "Object.h"

// 0x17c bytes, CObject's size: CProjectile adds no members
class CProjectile : public CObject {
public:
  CProjectile(int32 nModelIndex);
  ~CProjectile() override; // vtable 0
};
