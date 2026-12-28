// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "Object.h"
#include <rwcore.h>

class CPed;

// 0x18c bytes: CTaskSimplePlayHandSignalAnim::StartAnim allocates it with
// CObject::operator new(0x18c)
class CHandObject : public CObject {
private:
  CPed *m_pOwner;        // 0x17c
  int32 m_boneIndex;     // 0x180
  RwTexture *m_pTexture; // 0x184
  bool8 m_firstFrame;    // 0x188

public:
  CHandObject(int32, CPed *, bool);
  void ProcessControl() override; // vtable 10
  void PreRender() override;      // vtable 17
  void Render() override;         // vtable 18
};
