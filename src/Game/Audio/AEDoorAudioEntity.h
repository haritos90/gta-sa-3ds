// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "AEAudioEntity.h"
#include "AEBasicDefinitions.h"

class CAESound;
class CPhysical;
class CVector;

// CAEDoorAudioEntity's times in ms: the gap since the garage door's last event
// before it clanks again on starting to move, the longest a garage door's loop
// plays before it counts as fully open or closed, and the gap between an
// entry/exit door's sounds. GARAGE_DOOR_CLANK_FREQUENCY is the clank's lower
// pitch when the door starts opening or finishes closing. Real names unknown:
// Android has the literals
#define GARAGE_DOOR_CLANK_GAP_MS 300      // real name unknown
#define GARAGE_DOOR_MAX_MOVE_MS 10000     // real name unknown
#define ENTRY_EXIT_DOOR_SOUND_GAP_MS 4000 // real name unknown
#define GARAGE_DOOR_CLANK_FREQUENCY 0.79f // real name unknown

class CAEDoorAudioEntity : public CAEAudioEntity {
  UInt32 m_nLastGarageDoorEventTimeMs;
  UInt32 m_nLastEntryExitDoorEventTimeMs;
  float m_fDoorTurnSpeedLastFrame;

public:
  CAEDoorAudioEntity() {
    m_nLastGarageDoorEventTimeMs = 0;
    m_nLastEntryExitDoorEventTimeMs = 0;
    m_fDoorTurnSpeedLastFrame = 0.0f;
  }
  ~CAEDoorAudioEntity() {}
  static void StaticInitialise();
  void Reset();
  void AddAudioEvent(tAudioEvent AudioEvent, CVector &vPosition,
                     float fVolumeOffsetdB, float fFrequencyScaling);
  void AddAudioEvent(tAudioEvent AudioEvent, CPhysical *pPhysical);
  void UpdateParameters(CAESound *pSound, Int16 PlayTime) override;

private:
  void PlayDoorSound(short SoundID, tAudioEvent AudioEvent, CVector &vPosition,
                     float fVolumeOffsetdB, float fFrequencyScaling);
};
