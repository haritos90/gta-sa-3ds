#pragma once

#include "../Core/dma.h"
#include "Automobile.h"
#include "handlingMgr.h"

class CPed;

// 0x9bc bytes
class CQuadBike : public CAutomobile {
public:
  tBikeHandlingData *pBikeHandling; // 0x988
  CRideAnimData RideAnimData;       // 0x98c
  float m_fSwingArmLength;          // 0x9a8
  float m_fForkYOffset;             // 0x9ac
  float m_fForkZOffset;             // 0x9b0
  float m_fSteerAngleTan;           // 0x9b4
  UInt8 bWheelieForCamera : 1;      // 0x9b8
  CQuadBike(int, UInt8);
  ~CQuadBike() override;                             // vtable 0
  void SetupSuspensionLines() override;              // vtable 48
  void ResetSuspension() override;                   // vtable 67
  void ProcessControl() override;                    // vtable 10
  bool ProcessAI(uint32 &nProcContFlags) override;   // vtable 66
  void ProcessControlInputs(uint8 CtrlNum) override; // vtable 24
  void ProcessSuspension() override;                 // vtable 70
  void ProcessDrivingAnims(CPed *pPed,
                           bool8 playRadioAnim) override; // vtable 46
  CRideAnimData *GetRideAnimData() override {
    return &RideAnimData;
  } // vtable 47
  void PreRender() override;            // vtable 17
  void Fix() override;                  // vtable 50
  void SetupDamageAfterLoad() override; // vtable 51
};
