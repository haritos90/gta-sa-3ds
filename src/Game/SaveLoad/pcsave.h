// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

// the error codes (anonymous in the DWARF, PCSave.h:20)
enum {
  NO_ERR_SUCCESS,
  SAVE_NOT_SUCCESS_OPEN_ERR,
  SAVE_NOT_SUCCESS_WRITE_ERR,
  SAVE_NOT_SUCCESS_CLOSE_ERR,
  LOAD_NOT_SUCCESS_OPEN_ERR,
  LOAD_NOT_SUCCESS_READ_ERR,
  LOAD_NOT_SUCCESS_CLOSE_ERR,
  LOAD_NOT_SUCCESS_FILE_CORRUPT,
  DELETE_NOT_SUCCESS_OPEN_ERR,
  DELETE_NOT_SUCCESS_WRITE_ERR,
  DELETE_NOT_SUCCESS_CLOSE_ERR,
  LOAD_NOT_SUCCESS_WRITE_ERR,
#ifdef PLATFORM_3DS
  LOAD_NOT_SUCCESS_WRONG_DATA_SET,
#endif
};

struct CSaveSlotInfo;

class C_PcSave {
  int ErrorCode;

public:
  C_PcSave() : ErrorCode(0) {}
  // PC's has no QuickSave argument (ret 4). #5738: SaveSlot and DeleteSlot take
  // any slot (PC's an int8)
  Int8 SaveSlot(int32 SlotNum);
  void PopulateSlotInfo();
#ifdef PLATFORM_3DS
  // Lists the slots again when the last listing could not read one of them.
  void RetryUnreadSlots();
  // Drops cached slot strings so the next listing rebuilds localized labels.
  void InvalidateSlotCache();
#endif
  bool DeleteSlot(int32 SlotNumber);
  // #5738: a listed save's checksum and date, once, when its row is first drawn
  // (PC's in PopulateSlotInfo)
  void CheckSlot(CSaveSlotInfo *pSave);
  static void SetSaveDirectory(const char *pDirName);
  int GetErrorCode() { return ErrorCode; }
  void SetErrorCode(int err) { ErrorCode = err; }
  void GenerateGameFilename(int SlotIndex, char *pString);
};

// defined in PCSave.cpp
extern C_PcSave PcSaveHelper;
// #4452: MAX_PATH bytes (PCSave.cpp's name; windows.h isn't included here), and
// "THIS FILE IS NOT VALID YET" with its terminator
extern char DefaultPCSaveFileName[260];
extern char TopLineEmptyFile[27];
