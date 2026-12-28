#pragma once

#include "AtomicModelInfo.h"

class CLodAtomicModelInfo : public CAtomicModelInfo {
protected:
  int16 numChildren;
  int16 numChildrenRendered;

public:
  CLodAtomicModelInfo() {
    numChildren = 0;
    numChildrenRendered = 0;
  }
  uint8 GetModelType() override { return MI_TYPE_LOD; }
  CLodAtomicModelInfo *AsLodAtomicModelInfoPtr() override { return this; }
  void Init() override;
  // AddLodChild to HasLodChildBeenRendered are declared as libGTASA's DWARF and
  // Android's header have them (LodAtomicModelInfo.h, after Init), without
  // bodies: no unit of libGTASA defines them, and this build has no code for
  // them
  void AddLodChild();
  int32 GetNumLodChildren();
  void AddLodChildRendered();
  void ResetLodRenderedCounter();
  bool HasLodChildBeenRendered();
};
