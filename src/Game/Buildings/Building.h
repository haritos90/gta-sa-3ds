// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/Entity.h"
#include "../Core/dma.h"
#include <stddef.h>

// 0x38 bytes, the building pool's stride (CPool<CBuilding>::New): no members of
// its own
class CBuilding : public CEntity {
public:
  CBuilding();
  static void *operator new(size_t nSize);
  static void operator delete(void *pVoid);
  void ReplaceWithNewModel(int32 index);
};

class CAnimatedBuilding : public CBuilding {
public:
  CAnimatedBuilding() {}
  void ProcessControl() override {}                               // vtable 10
  void ProcessCollision() override { SetIsInSafePosition(true); } // vtable 11
  void PreRender() override;                                      // vtable 17
};

// Building.cpp's: whether a building pointer points at a live building in its
// pool
bool IsBuildingPointerValid(CBuilding *pBuilding);
