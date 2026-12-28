// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "Bike.h"

class CAnimBlendAssociation;
class CColModel;
class CEntity;
class CPed;

// 0x838 bytes
class CBmx : public CBike {
public:
  float m_fControlJump;     // 0x814
  float m_fControlPedaling; // 0x818
  float m_fSprintLeanAngle; // 0x81c
  float m_fCrankAngle;      // 0x820
  float m_fPedalAngleL;     // 0x824
  float m_fPedalAngleR;     // 0x828
  float m_fMidWheelDistY;   // 0x82c
  float m_fMidWheelFracY;   // 0x830
  bool m_bIsFreewheeling;   // 0x834
  CBmx(int, UInt8);
  ~CBmx() override;                                // vtable 0
  void ProcessControl() override;                  // vtable 10
  bool ProcessAI(uint32 &nProcContFlags) override; // vtable 66
  void ProcessDrivingAnims(CPed *pPed,
                           bool8 playRadioAnim) override; // vtable 46
  void ProcessBunnyHop();
  static void LaunchBunnyHopCB(CAnimBlendAssociation *pAnim, void *pData);
  void GetFrameOffset(float &fZOffset, float &fAngleOffset);
  void PreRender() override;                                  // vtable 17
  float FindWheelWidth(bool bRear) override { return 0.07f; } // vtable 63
  bool SetUpWheelColModel(CColModel *pColModel) override {
    return false;
  } // vtable 43
  bool BurstTyre(uint8 nWheelPieceType, bool bApplyForce) override {
    return false;
  } // vtable 44
  void BlowUpCar(CEntity *pCulprit, Bool8 bInACutscene) override {} // vtable 41
};
