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
  virtual ~CQuadBike();                             // vtable 0
  virtual void SetupSuspensionLines();              // vtable 48
  virtual void ResetSuspension();                   // vtable 67
  virtual void ProcessControl();                    // vtable 10
  virtual bool ProcessAI(uint32 &nProcContFlags);   // vtable 66
  virtual void ProcessControlInputs(uint8 CtrlNum); // vtable 24
  virtual void ProcessSuspension();                 // vtable 70
  virtual void ProcessDrivingAnims(CPed *pPed,
                                   bool8 playRadioAnim); // vtable 46
  virtual CRideAnimData *GetRideAnimData() {
    return &RideAnimData;
  } // vtable 47
  virtual void PreRender();            // vtable 17
  virtual void Fix();                  // vtable 50
  virtual void SetupDamageAfterLoad(); // vtable 51
};
