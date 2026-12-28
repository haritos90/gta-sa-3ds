#pragma once

#include "../Collision/ColPoint.h"
#include "../Core/dma.h"
#include "Automobile.h"

class CColPoint;
class CEntity;
class CVector;
class CVehicle;

// m_fSupportExtension for a trailer that needs no supports (the baggage
// trailers): NoSupportRequired. Real name unknown: Android has the literal
#define TRAILER_NO_SUPPORTS (-1000.0f) // real name unknown
// a trailer's two supports and its col lines: the four wheels' (MAX_WHEELS),
// then the left support's and the right's. Real names unknown: Android has the
// literals
#define NUM_TRAILER_SUPPORTS 2       // real name unknown
#define TRAILER_SUPPORT_LINE_LEFT 4  // real name unknown
#define TRAILER_SUPPORT_LINE_RIGHT 5 // real name unknown
#define NUM_TRAILER_LINES 6          // real name unknown
// ScanForTowLink's search for a vehicle to hitch to: its radius around the tow
// hitch and the most entities it takes. Real names unknown: Android has the
// literals
#define TRAILER_TOW_SCAN_RANGE 10.0f     // real name unknown
#define TRAILER_TOW_SCAN_MAX_ENTITIES 16 // real name unknown

// 0x9f4 bytes
class CTrailer : public CAutomobile {
public:
  CColPoint m_aSupportColPoints[NUM_TRAILER_SUPPORTS]; // 0x988
  float m_aSupportRatios[NUM_TRAILER_SUPPORTS];        // 0x9e0
  float m_fSupportStartZ;                              // 0x9e8
  float m_fSupportExtension;                           // 0x9ec
  float m_fSupportMinRatio;                            // 0x9f0
  static float m_fTrailerSuspensionForce;
  static float m_fTrailerDampingForce;
  CTrailer(int, UInt8);
  ~CTrailer() override;                            // vtable 0
  void SetupSuspensionLines() override;            // vtable 48
  void ProcessControl() override;                  // vtable 10
  bool ProcessAI(uint32 &nProcContFlags) override; // vtable 66
  void ProcessSuspension() override;               // vtable 70
  void PreRender() override;                       // vtable 17
  void ResetSuspension() override;                 // vtable 67
  bool GetTowHitchPos(CVector &vecResult, bool bGenericPosOk,
                      CVehicle *pVeh) override; // vtable 59
  bool GetTowBarPos(CVector &vecResult, bool bGenericPosOk,
                    CVehicle *pVeh) override;                       // vtable 60
  bool SetTowLink(CVehicle *pTractor, bool bWarpPosition) override; // vtable 61
  bool BreakTowLink() override;                                     // vtable 62
  void ScanForTowLink();
  // out of line here (6d0af0, among CAEVehicleAudioEntity's):
  // CVehicle::UpdateTrailerLink calls it
  bool NoSupportRequired() {
    if (m_fSupportExtension == TRAILER_NO_SUPPORTS)
      return true;
    return false;
  }

protected:
  int32 ProcessEntityCollision(CEntity *pEntity,
                               CColPoint *aColPoints) override; // vtable 22
};
