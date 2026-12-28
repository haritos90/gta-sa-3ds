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
  virtual ~CTrailer();                            // vtable 0
  virtual void SetupSuspensionLines();            // vtable 48
  virtual void ProcessControl();                  // vtable 10
  virtual bool ProcessAI(uint32 &nProcContFlags); // vtable 66
  virtual void ProcessSuspension();               // vtable 70
  virtual void PreRender();                       // vtable 17
  virtual void ResetSuspension();                 // vtable 67
  virtual bool GetTowHitchPos(CVector &vecResult, bool bGenericPosOk,
                              CVehicle *pVeh); // vtable 59
  virtual bool GetTowBarPos(CVector &vecResult, bool bGenericPosOk,
                            CVehicle *pVeh);                       // vtable 60
  virtual bool SetTowLink(CVehicle *pTractor, bool bWarpPosition); // vtable 61
  virtual bool BreakTowLink();                                     // vtable 62
  void ScanForTowLink();
  // out of line here (6d0af0, among CAEVehicleAudioEntity's):
  // CVehicle::UpdateTrailerLink calls it
  bool NoSupportRequired() {
    if (m_fSupportExtension == TRAILER_NO_SUPPORTS)
      return true;
    return false;
  }

protected:
  virtual int32 ProcessEntityCollision(CEntity *pEntity,
                                       CColPoint *aColPoints); // vtable 22
};
