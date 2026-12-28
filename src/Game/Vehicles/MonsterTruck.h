#pragma once

#include "../Core/dma.h"
#include "Automobile.h"

class CColModel;
class CColPoint;
class CEntity;

// 0x99c bytes
class CMonsterTruck : public CAutomobile {
public:
  float m_aBigTyreCompression[MAX_WHEELS]; // 0x988
  float m_fWheelRadius;                    // 0x998
  static float DUMPER_COL_ANGLEMULT;
  CMonsterTruck(int, UInt8);
  virtual ~CMonsterTruck();                                    // vtable 0
  virtual void SetupSuspensionLines();                         // vtable 48
  virtual void ResetSuspension();                              // vtable 67
  virtual void ProcessControl();                               // vtable 10
  virtual void ProcessControlCollisionCheck(bool bDoMovement); // vtable 23
  virtual void ProcessSuspension();                            // vtable 70
  virtual void PreRender();                                    // vtable 17
  virtual bool SetUpWheelColModel(CColModel *pColModel) {
    return false;
  } // vtable 43
  virtual bool BurstTyre(uint8 nWheelPieceType, bool bApplyForce) {
    return false;
  } // vtable 44
  void ExtendSuspension();

protected:
  virtual int32 ProcessEntityCollision(CEntity *pEntity,
                                       CColPoint *aColPoints); // vtable 22
};
