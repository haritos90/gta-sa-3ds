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
  ~CMonsterTruck() override;                                    // vtable 0
  void SetupSuspensionLines() override;                         // vtable 48
  void ResetSuspension() override;                              // vtable 67
  void ProcessControl() override;                               // vtable 10
  void ProcessControlCollisionCheck(bool bDoMovement) override; // vtable 23
  void ProcessSuspension() override;                            // vtable 70
  void PreRender() override;                                    // vtable 17
  bool SetUpWheelColModel(CColModel *pColModel) override {
    return false;
  } // vtable 43
  bool BurstTyre(uint8 nWheelPieceType, bool bApplyForce) override {
    return false;
  } // vtable 44
  void ExtendSuspension();

protected:
  int32 ProcessEntityCollision(CEntity *pEntity,
                               CColPoint *aColPoints) override; // vtable 22
};
