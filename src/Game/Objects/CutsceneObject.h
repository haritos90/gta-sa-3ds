// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Vector.h"
#include "Object.h"

// FixCutsceneVehiclePipe's cutscene vehicles that take the vehicle pipeline.
// Real name unknown: Android has the literal
#define NUM_WANTED_CS_VEHICLES 6 // real name unknown

// 0x19c bytes, the object pool's stride: the object pool's storage is sized by
// CCutsceneObject (Pools.h)
class CCutsceneObject : public CObject {
  union {
    int32 m_boneIndex;
    RwFrame *m_pFrame;
  }; // 0x17c
  CCutsceneObject *m_pObj; // 0x180
  CVector m_vecInitialPos; // 0x184
  CVector m_vecAddPos;     // 0x190
public:
  CCutsceneObject();
  ~CCutsceneObject() override;               // vtable 0
  void SetModelIndex(uint32 index) override; // vtable 5
  void ProcessControl() override;            // vtable 10
  // the bodies are from their inlined copies
  // (CCutsceneMgr::AttachObjectToFrame, AttachObjectToBone,
  // SetupCutsceneToStart)
  // PC clears m_pObj first, where Android sets m_pFrame first
  void AttachToFrame(RwFrame *pFrame) {
    m_pObj = nullptr;
    m_pFrame = pFrame;
  }
  void AttachToBone(CCutsceneObject *pObj, uint32 boneIndex) {
    m_pObj = pObj;
    m_pFrame = nullptr; // 64-bit: the whole union, so m_pFrame reads the bone's
                        // index as PC's 32-bit union does
    m_boneIndex = boneIndex;
  }
  bool IsAttachedToMatrix() { return m_pFrame != nullptr; }
  void PreRender() override; // vtable 17
  void SetInitialPos(CVector &r_vecPos) { m_vecInitialPos = r_vecPos; }
  bool SetupLighting() override;            // vtable 19
  void RemoveLighting(bool reset) override; // vtable 20
};
