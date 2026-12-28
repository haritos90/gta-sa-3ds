#pragma once

#include "../Core/dma.h"

class CBaseModelInfo;

// the model indices the accelerator's file holds: name Android's port's, not
// the original's (unconfirmed)
#define NUM_MODEL_INFO_IDS 20550
#define MODEL_INFO_ACCEL_FILENAME_LENGTH                                       \
  20 // real name unknown: m_FileName, Begin's file name

// Speeds up the model lookups by name while the game's data loads: the first
// run records each lookup's model index, in order, to a file (EndOfLoadPhase);
// later runs read them back
class CModelInfoAccelerator {
  uint16 *m_pArrayModelInfoIds;
  uint16 m_nModelInfosAdded;
  char m_FileName[MODEL_INFO_ACCEL_FILENAME_LENGTH];
  bool m_bHasRun;
  bool m_bFileFound;
  void AllocModelInfoIds();
  void FreeModelInfoIds();
  bool GetModelInfoIdFile();
  void EndOfLoadPhase();
  void AddModelInfoId(uint16 id);

public:
  CModelInfoAccelerator();
  ~CModelInfoAccelerator();
  void Init();
  void Begin(char *pFileName);
  void End(char *pFileName);
  uint16 GetNextModelInfoId();
};
