#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAEPoliceScannerAudioEntity;
class CAESound;
class CVector;

typedef struct {
  short BankID;
  short SoundID;
} tScannerSlot;

// a report's slots, each sound in a scanner bank slot of its own
// (SND_BANK_SLOT_SCANNER_INSTRUCTION on). Real name unknown: Android has the
// literal
#define AE_PS_NUM_SLOTS 5 // real name unknown

class CAEPoliceScannerAudioEntity : public CAEAudioEntity {
  static uint32 s_NextNewScannerDialogueTime;
  static Bool8 s_bScannerDisabled;
  static Int16 s_nScannerPlaybackState;
  static CAEPoliceScannerAudioEntity *s_pPSControlling;
  static tScannerSlot s_ScannerSlotFirst[AE_PS_NUM_SLOTS];
  static tScannerSlot s_ScannerSlotSecond[AE_PS_NUM_SLOTS];
  static Int16 s_SlotState[AE_PS_NUM_SLOTS];
  static tScannerSlot *s_pCurrentSlots;
  static uint32 s_nPlaybackStartTime;
  static uint32 s_nAbortPlaybackTime;
  static Bool8 s_bStoppingScanner;
  static Int16 s_nSectionPlaying;
  static CAESound *s_pSound;
  static float s_fVolumeOffset;

public:
  CAEPoliceScannerAudioEntity() {}
  ~CAEPoliceScannerAudioEntity();
  static void StaticInitialise();
  static void Service();
  static void Reset();
  static void DisableScanner(Bool8 bCurtail, Bool8 bInstantCurtail);
  static void EnableScanner();
  static void StopScanner(Bool8 bInstantStop);
  void AddAudioEvent(tAudioEvent AudioEvent, int CrimeType,
                     const CVector &vPosition);
  virtual void UpdateParameters(CAESound *pSound, Int16 PlayTime); // vtable 0
private:
  static void PopulateScannerDialogueLists(tScannerSlot *pScannerSlotFirst,
                                           tScannerSlot *pScannerSlotSecond);
  static Bool8 CanWePlayNewScannerDialogue();
  static void LoadSlots();
  static void FinishedPlayingScannerDialogue();
  void PlayPoliceScannerDialogue(tScannerSlot *pCrimeSlots,
                                 tScannerSlot *pLastSeenSlots);
  void PlayLoadedDialogue();
  void PrepSlots();
};
