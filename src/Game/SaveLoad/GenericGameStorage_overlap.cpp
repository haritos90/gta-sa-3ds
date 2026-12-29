// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (850620-8506c0, #383)
#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../Audio/AERadioTrackManager.h"
#include "../Buildings/IplStore.h"
#include "../Control/cheat.h"
#include "../Control/entryexits.h"
#include "../Control/gamelogic.h"
#include "../Control/gangwars.h"
#include "../Control/garages.h"
#include "../Control/pathfind.h"
#include "../Control/pickups.h"
#include "../Control/restart.h"
#include "../Control/script.h"
#include "../Control/setpieces.h"
#include "../Control/shopping.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../Core/Camera.h"
#include "../Core/FileMgr.h"
#include "../Core/General.h"
#include "../Core/KeyGen.h"
#include "../Core/Pad.h"
#include "../Core/Pools.h"
#include "../Core/Stats.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Core/zones.h"
#include "../FrontEnd/Radar.h"
#include "../Peds/Gangs.h"
#include "../Peds/PedType.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/specialfx.h"
#include "../Text/Utf8.h"
#include "../Text/text.h"
#include "../Vehicles/cargen.h"
#include "GenericGameStorage.h"
#ifndef PLATFORM_3DS
#include "SaveTranslation.h"
#endif
#include "pcsave.h"
#include <new>
#include <stdio.h>
#include <string.h>
#ifdef PLATFORM_3DS
#include "../Control/commands.h"
#include "../Core/Clock.h"
#include "../Core/Game.h"
#include "../Core/TimeCycle.h"
#include "../Renderer/weather.h"
#include "bottom_ui_3ds.h"
#include "memory_3ds.h"
#include "mission_retry_3ds.h"
#include "paths_public_3ds.h"
#ifdef __3DS__
#include "startup_3ds.h"
#endif
#include <errno.h>
#include <unistd.h>
#endif

// PC's save is always this long (198 KB), the checksum in its last 4 bytes. Our
// name, not the original's
#define SAVE_FILE_SIZE 0x31800

// (fix) PC wrote a save straight over the slot's file: OpenFileForWriting
// emptied it ("wb") before a byte of the new save was written. A save cut short
// (the game killed or crashing, the power gone, a full disk) left a short file
// the menu shows as corrupted, and the slot's old save was lost with it. The
// new save is written to a file of its own beside the slot's, which replaces it
// only once it is whole; one cut short leaves the old save as it was. The file
// itself is PC's, byte for byte. Our name
static char SaveTempName[MAX_PATH + 4];
#ifdef PLATFORM_3DS
static_assert(PORT_MISSION_RETRY_SAVE_BYTES == SAVE_FILE_SIZE,
              "mission retry payload size must match SAVE_FILE_SIZE");
static bool s_SaveFileForWriting = false;
static bool s_SavingMissionRetry = false;
static uint32_t *s_pRetryWriteCrc = nullptr;
static UInt32 s_FileBaseOffset = 0;
bool g_bPortLoadScriptCalledFade = false;
static const int SAVE_READ_ATTEMPTS = 4;
static const unsigned SAVE_READ_RETRY_US = 25000;

extern const char *PortGameUserDirectory();

struct ActiveLoadStreamRefs {
  s_native *pFileHandle;
  UInt32 *pFilePos;
  UInt32 *pFileSize;
  uint8 **ppWorkBuffer;
  uint32 *pWorkBufferPos;
  uint32 *pWorkBufferSize;
  bool *pFailed;
};

static ActiveLoadStreamRefs s_ActiveLoadStream = {};
static bool s_HasPreLoadMissionPack = false;
static uint8 s_PreLoadMissionPack = 0;
static bool s_ConsumePrecheckResult = false;
static int s_CachedPrecheckResult = 0;

static const int PORT_SCRIPT_HEADER_OK = 0;
static const int PORT_SCRIPT_HEADER_MISSING = 1;
static const int PORT_SCRIPT_HEADER_MALFORMED = 2;
static const int PORT_SCRIPT_HEADER_IO_ERROR = 3;

static const int PORT_BLOCK_SCRIPTS_PRECHECK_OK = 0;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_SKIPPED = 1;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_MISSING_PACK = 2;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET = 3;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR = 4;
static const int PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT = 5;

// Uses the block held back for emergencies when a full heap has no room for the
// work buffer:
// - CloseFile takes the block back once the buffer is gone
static uint8 *NewWorkBuffer() {
  uint8 *pBuffer = new (std::nothrow) uint8[SAVE_WORK_BUFFER_SIZE + 1];
  if (pBuffer == NULL && PortMemoryReserveRelease())
    pBuffer = new (std::nothrow) uint8[SAVE_WORK_BUFFER_SIZE + 1];
  return pBuffer;
}

static bool IsMissionRetryStarterMatching(const PortMissionRetryHeader &header,
                                          CRunningScript **ppOutStarter,
                                          UInt32 *pOutLoadedPcOffset) {
  if (header.missionId >= NUM_MULTI_SCRIPTS || header.seekPosition == 0 ||
      header.seekPosition !=
          (uint32_t)CTheScripts::MultiScriptArray[header.missionId]
              .StartOfScriptIndex)
    return false;

  const UInt32 loadedPcOffset =
      CTheScripts::SavedScriptOffsetToLoaded(header.starterThreadPcOffset);
  if (loadedPcOffset > SIZE_MAIN_SCRIPT - sizeof(Int16))
    return false;

  const UInt8 *pOp = CTheScripts::ScriptSpace + loadedPcOffset;
  const Int16 opcode =
      (Int16)(((UInt16)pOp[0] | ((UInt16)pOp[1] << 8)) & COMMAND_ID_MASK);
  if (opcode != COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL)
    return false;

  UInt8 *expectedBase = nullptr;
  if (header.starterThreadBaseOffset != PORT_MISSION_RETRY_BASE_OFFSET_NULL) {
    if (header.starterThreadBaseOffset >= SIZE_SCRIPT_SPACE)
      return false;
    expectedBase = CTheScripts::ScriptSpace + header.starterThreadBaseOffset;
  }

  if (header.starterThreadIndex >= NUM_SCRIPTS)
    return false;

  CRunningScript *pStarter = &CTheScripts::ScriptsArray[header.starterThreadIndex];
  if (!pStarter->bActive || pStarter->bIsThisAStreamedScript ||
      pStarter->ScriptBrainType != -1 ||
      memcmp(pStarter->ScriptName, header.starterThreadName,
             SCRIPT_TEXT_LABEL_LENGTH) != 0 ||
      pStarter->BaseAddressOfThisScript != expectedBase)
    return false;

  if (ppOutStarter)
    *ppOutStarter = pStarter;
  if (pOutLoadedPcOffset)
    *pOutLoadedPcOffset = loadedPcOffset;
  return true;
}

static bool RewindMissionRetryStarter(const PortMissionRetryHeader &header) {
  CRunningScript *pStarter = nullptr;
  UInt32 loadedPcOffset = 0;
  if (!IsMissionRetryStarterMatching(header, &pStarter, &loadedPcOffset))
    return false;

  pStarter->PCPointer = CTheScripts::ScriptSpace + loadedPcOffset;
  pStarter->ActivateTime = 0;
  pStarter->bActive = TRUE;
  return true;
}

bool CGenericGameStorage::IsSavingMissionRetry() {
  return s_SavingMissionRetry;
}

static_assert(sizeof(script_brain_struct) == 20,
              "script_brain_struct save size must remain 20 bytes");
static_assert(sizeof(connect_lods_objects) == 8,
              "connect_lods_objects save size must remain 8 bytes");
static_assert(sizeof(anim_group_attached_to_char) == 20,
              "anim_group_attached_to_char save size must remain 20 bytes");

// Fixed byte span in BLOCK_SCRIPTS between global variables and the five header fields.
static const UInt32 kSavedScriptTablesBytes =
    NUM_SCRIPT_BRAINS * (UInt32)sizeof(script_brain_struct) +
    (UInt32)sizeof(CTheScripts::OnAMissionFlag) +
    (UInt32)sizeof(CTheScripts::LastMissionPassedTime) +
    NUM_BUILDING_SWAPS * ((UInt32)sizeof(UInt32) + (UInt32)sizeof(UInt32) +
                          (UInt32)sizeof(Int32) + (UInt32)sizeof(Int32)) +
    NUM_INVISIBILITY_SETTINGS *
        ((UInt32)sizeof(UInt32) + (UInt32)sizeof(UInt32)) +
    NUM_VEHICLE_MODELS_BLOCKED_BY_SCRIPT * (UInt32)sizeof(Int32) +
    NUM_CONNECT_LODS_OBJECTS * (UInt32)sizeof(connect_lods_objects) +
    NUM_ATTACHED_ANIM_GROUPS * (UInt32)sizeof(anim_group_attached_to_char) +
    (UInt32)sizeof(CTheScripts::bUsingAMultiScriptFile) +
    (UInt32)sizeof(CTheScripts::bPlayerHasMetDebbieHarry);

static_assert(kSavedScriptTablesBytes == 2290,
              "BLOCK_SCRIPTS fixed table span must remain 2290 bytes");

static bool ReadExactSaveBytes(s_native file, UInt32 offset, void *pDst,
                               int32 size) {
  for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
    if (attempt > 1) {
      FILE *stream = (FILE *)((u_native)file << 1);
      clearerr(stream);
#ifdef __3DS__
      PortReadBufferedClearEof(stream);
#endif
      usleep(SAVE_READ_RETRY_US);
    }
    if (CFileMgr::Seek(file, (int32)offset, SEEK_SET) != 0)
      continue;
    int32 got = CFileMgr::Read(file, (char *)pDst, size);
    if (!CFileMgr::GetErrorReadWrite(file) && got == size)
      return true;
  }
  return false;
}

struct ExpectedScriptHeader {
  Int32 globalsBytes;
  UInt32 mainSize;
  UInt32 largestMissionSize;
  Int16 numMissions;
  Int16 numExclusiveMissions;
  UInt32 largestMissionLocals;
};

static int BuildScriptFilePath(uint8 missionPack, char *outPath,
                               size_t outSize) {
  if (!outPath || outSize == 0)
    return PORT_SCRIPT_HEADER_IO_ERROR;
  const char *baseDir =
      (missionPack == 0) ? CFileMgr::GetRootDirectory()
                         : PortGameUserDirectory();
  if (!baseDir || !baseDir[0])
    return PORT_SCRIPT_HEADER_MISSING;

  const size_t baseLen = strlen(baseDir);
  const bool hasSep =
      baseDir[baseLen - 1] == '/' || baseDir[baseLen - 1] == '\\';
  int written = 0;
  if (missionPack == 0) {
    written = snprintf(outPath, outSize,
                       hasSep ? "%sdata/script/main.scm"
                              : "%s/data/script/main.scm",
                       baseDir);
  } else {
    written = snprintf(outPath, outSize,
                       hasSep ? "%sMPACK/MPACK%u/SCR.SCM"
                              : "%s/MPACK/MPACK%u/SCR.SCM",
                       baseDir, (unsigned)missionPack);
  }
  return (written > 0 && (size_t)written < outSize)
             ? PORT_SCRIPT_HEADER_OK
             : PORT_SCRIPT_HEADER_IO_ERROR;
}

extern "C" int PortBuildScriptFilePath(uint8 missionPack, char *outPath,
                                       size_t outSize) {
  return BuildScriptFilePath(missionPack, outPath, outSize);
}

// Walk a script file's header segments on disk without mutating CTheScripts globals.
static int ReadMainScriptHeaderFromDisk(uint8 missionPack,
                                        ExpectedScriptHeader *pOut) {
  if (!pOut)
    return PORT_SCRIPT_HEADER_MALFORMED;

  char scmPath[FILEMGR_DIR_NAME_SIZE + 48];
  const int pathStatus =
      BuildScriptFilePath(missionPack, scmPath, sizeof(scmPath));
  if (pathStatus != PORT_SCRIPT_HEADER_OK)
    return pathStatus;

  s_native file = 0;
  int lastErrno = 0;
  for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
    errno = 0;
    file = CFileMgr::OpenFile(scmPath, "rb");
    lastErrno = errno;
    if (file != 0 || lastErrno == ENOENT || lastErrno == ENOTDIR ||
        attempt == SAVE_READ_ATTEMPTS)
      break;
    usleep(SAVE_READ_RETRY_US);
  }
  if (file == 0) {
    return (lastErrno == ENOENT || lastErrno == ENOTDIR)
               ? PORT_SCRIPT_HEADER_MISSING
               : PORT_SCRIPT_HEADER_IO_ERROR;
  }

  const int32 totalSize = CFileMgr::GetTotalSize(file);
  if (totalSize < 0) {
    CFileMgr::CloseFile(file);
    return PORT_SCRIPT_HEADER_IO_ERROR;
  }
  if (totalSize < 7) {
    CFileMgr::CloseFile(file);
    return PORT_SCRIPT_HEADER_MALFORMED;
  }
  const UInt32 fileBytes = (UInt32)totalSize;

  UInt32 offset = 0;
  Int32 expectedGlobals = 0;
  UInt32 multiScriptOffset = 0;
  UInt32 multiScriptEnd = 0;
  for (Int32 segment = 0; segment < NUM_MAIN_SCRIPT_HEADER_SEGMENTS;
       segment++) {
    if (offset + 7u > fileBytes || offset + 7u > SIZE_MAIN_SCRIPT) {
      CFileMgr::CloseFile(file);
      return PORT_SCRIPT_HEADER_MALFORMED;
    }
    uint8 jumpHeader[7];
    if (!ReadExactSaveBytes(file, offset, jumpHeader,
                            (int32)sizeof(jumpHeader))) {
      CFileMgr::CloseFile(file);
      return PORT_SCRIPT_HEADER_IO_ERROR;
    }
    if (jumpHeader[0] != 0x02u || jumpHeader[1] != 0x00u ||
        jumpHeader[2] != 0x01u) {
      CFileMgr::CloseFile(file);
      return PORT_SCRIPT_HEADER_MALFORMED;
    }
    Int32 jumpTo = 0;
    memcpy(&jumpTo, &jumpHeader[3], sizeof(jumpTo));
    if (jumpTo <= (Int32)offset || jumpTo >= SIZE_MAIN_SCRIPT ||
        (UInt32)jumpTo > fileBytes) {
      CFileMgr::CloseFile(file);
      return PORT_SCRIPT_HEADER_MALFORMED;
    }
    if (segment == 0) {
      expectedGlobals = jumpTo;
    } else if (segment == 2) {
      multiScriptOffset = offset;
      multiScriptEnd = (UInt32)jumpTo;
    }
    offset = (UInt32)jumpTo;
  }

  const UInt32 fieldsOffset = multiScriptOffset + 8u;
  if (fieldsOffset + 16u > multiScriptEnd || fieldsOffset + 16u > fileBytes ||
      fieldsOffset + 16u > SIZE_MAIN_SCRIPT) {
    CFileMgr::CloseFile(file);
    return PORT_SCRIPT_HEADER_MALFORMED;
  }
  uint8 fields[16];
  if (!ReadExactSaveBytes(file, fieldsOffset, fields, (int32)sizeof(fields))) {
    CFileMgr::CloseFile(file);
    return PORT_SCRIPT_HEADER_IO_ERROR;
  }
  CFileMgr::CloseFile(file);

  pOut->globalsBytes = expectedGlobals;
  memcpy(&pOut->mainSize, &fields[0], sizeof(pOut->mainSize));
  memcpy(&pOut->largestMissionSize, &fields[4],
         sizeof(pOut->largestMissionSize));
  memcpy(&pOut->numMissions, &fields[8], sizeof(pOut->numMissions));
  memcpy(&pOut->numExclusiveMissions, &fields[10],
         sizeof(pOut->numExclusiveMissions));
  memcpy(&pOut->largestMissionLocals, &fields[12],
         sizeof(pOut->largestMissionLocals));
  return (pOut->mainSize > 0) ? PORT_SCRIPT_HEADER_OK
                              : PORT_SCRIPT_HEADER_MALFORMED;
}

extern "C" int PortReadMainScriptHeaderFromDisk(
    uint8 missionPack, Int32 *pGlobalsBytes, UInt32 *pMainSize,
    UInt32 *pLargestMissionSize, Int16 *pNumMissions,
    Int16 *pNumExclusiveMissions, UInt32 *pLargestMissionLocals) {
  ExpectedScriptHeader header;
  memset(&header, 0, sizeof(header));
  const int status = ReadMainScriptHeaderFromDisk(missionPack, &header);
  if (status == PORT_SCRIPT_HEADER_OK) {
    if (pGlobalsBytes)
      *pGlobalsBytes = header.globalsBytes;
    if (pMainSize)
      *pMainSize = header.mainSize;
    if (pLargestMissionSize)
      *pLargestMissionSize = header.largestMissionSize;
    if (pNumMissions)
      *pNumMissions = header.numMissions;
    if (pNumExclusiveMissions)
      *pNumExclusiveMissions = header.numExclusiveMissions;
    if (pLargestMissionLocals)
      *pLargestMissionLocals = header.largestMissionLocals;
  }
  return status;
}

static int ResolveExpectedScriptHeader(uint8 targetMissionPack,
                                       uint8 loadedMissionPack,
                                       ExpectedScriptHeader *pOut) {
  if (!pOut)
    return PORT_SCRIPT_HEADER_MALFORMED;
  if (CTheScripts::MainScriptSize != 0 &&
      loadedMissionPack == targetMissionPack) {
    pOut->globalsBytes = CTheScripts::GetExpectedGlobalVariablesSize();
    pOut->mainSize = CTheScripts::MainScriptSize;
    pOut->largestMissionSize = CTheScripts::LargestMissionScriptSize;
    pOut->numMissions = CTheScripts::NumberOfMissionScripts;
    pOut->numExclusiveMissions = CTheScripts::NumberOfExclusiveMissionScripts;
    pOut->largestMissionLocals =
        CTheScripts::LargestNumberOfMissionScriptLocalVariables;
    return PORT_SCRIPT_HEADER_OK;
  }
  return ReadMainScriptHeaderFromDisk(targetMissionPack, pOut);
}

static bool CompareSavedScriptHeaderBytes(Int32 savedGlobalsBytes,
                                          const uint8 headerBytes[16],
                                          const ExpectedScriptHeader &expected) {
  UInt32 savedMainSize = 0;
  UInt32 savedLargestMissionSize = 0;
  Int16 savedNumMissions = 0;
  Int16 savedNumExclusiveMissions = 0;
  UInt32 savedLargestMissionLocals = 0;
  memcpy(&savedMainSize, &headerBytes[0], sizeof(savedMainSize));
  memcpy(&savedLargestMissionSize, &headerBytes[4],
         sizeof(savedLargestMissionSize));
  memcpy(&savedNumMissions, &headerBytes[8], sizeof(savedNumMissions));
  memcpy(&savedNumExclusiveMissions, &headerBytes[10],
         sizeof(savedNumExclusiveMissions));
  memcpy(&savedLargestMissionLocals, &headerBytes[12],
         sizeof(savedLargestMissionLocals));

  return savedGlobalsBytes == expected.globalsBytes &&
         savedMainSize == expected.mainSize &&
         savedLargestMissionSize == expected.largestMissionSize &&
         savedNumMissions == expected.numMissions &&
         savedNumExclusiveMissions == expected.numExclusiveMissions &&
         savedLargestMissionLocals == expected.largestMissionLocals;
}

enum ActiveLoadPeekStatus {
  ACTIVE_LOAD_PEEK_OK = 0,
  ACTIVE_LOAD_PEEK_TRUNCATED,
  ACTIVE_LOAD_PEEK_IO_ERROR,
};

// Peek upcoming bytes from the active load stream without moving its read cursor.
static ActiveLoadPeekStatus PeekActiveLoadStreamBytes(UInt32 relativeOffset,
                                                      void *pDst, UInt32 size) {
  if (size == 0)
    return ACTIVE_LOAD_PEEK_OK;
  if (!pDst || !s_ActiveLoadStream.pFileHandle ||
      !s_ActiveLoadStream.pFilePos || !s_ActiveLoadStream.pFileSize ||
      !s_ActiveLoadStream.ppWorkBuffer || !s_ActiveLoadStream.pWorkBufferPos ||
      !s_ActiveLoadStream.pWorkBufferSize || !s_ActiveLoadStream.pFailed)
    return ACTIVE_LOAD_PEEK_IO_ERROR;

  if (*s_ActiveLoadStream.pFailed)
    return ACTIVE_LOAD_PEEK_IO_ERROR;

  const s_native file = *s_ActiveLoadStream.pFileHandle;
  const UInt32 filePos = *s_ActiveLoadStream.pFilePos;
  const UInt32 fileSize = *s_ActiveLoadStream.pFileSize;
  const uint8 *workBuf = *s_ActiveLoadStream.ppWorkBuffer;
  const UInt32 workBufPos = *s_ActiveLoadStream.pWorkBufferPos;
  const UInt32 workBufSize = *s_ActiveLoadStream.pWorkBufferSize;

  if (file == 0 || workBuf == nullptr || workBufPos > workBufSize)
    return ACTIVE_LOAD_PEEK_IO_ERROR;

  const UInt32 bufferedUnread = workBufSize - workBufPos;
  if (bufferedUnread > filePos)
    return ACTIVE_LOAD_PEEK_IO_ERROR;

  const UInt32 baseLogicalOffset = filePos - bufferedUnread;
  if (baseLogicalOffset > fileSize ||
      relativeOffset > fileSize - baseLogicalOffset)
    return ACTIVE_LOAD_PEEK_TRUNCATED;

  const UInt32 targetLogicalOffset = baseLogicalOffset + relativeOffset;
  if (size > fileSize - targetLogicalOffset || size > (UInt32)0x7FFFFFFFu)
    return ACTIVE_LOAD_PEEK_TRUNCATED;

  if (filePos >= workBufSize && workBufSize > 0) {
    const UInt32 chunkStart = filePos - workBufSize;
    if (targetLogicalOffset >= chunkStart && targetLogicalOffset <= filePos &&
        size <= filePos - targetLogicalOffset) {
      memcpy(pDst, workBuf + (targetLogicalOffset - chunkStart), size);
      return ACTIVE_LOAD_PEEK_OK;
    }
  }

  if (s_FileBaseOffset > (UInt32)0x7FFFFFFFu - targetLogicalOffset ||
      s_FileBaseOffset > (UInt32)0x7FFFFFFFu - filePos)
    return ACTIVE_LOAD_PEEK_IO_ERROR;

  const bool readOk = ReadExactSaveBytes(
      file, s_FileBaseOffset + targetLogicalOffset, pDst, (int32)size);
  FILE *stream = (FILE *)((u_native)file << 1);
  clearerr(stream);
#ifdef __3DS__
  PortReadBufferedClearEof(stream);
#endif
  const bool seekOk =
      CFileMgr::Seek(file, (int32)(s_FileBaseOffset + filePos), SEEK_SET) == 0;
  if (!readOk || !seekOk)
    return ACTIVE_LOAD_PEEK_IO_ERROR;
  return ACTIVE_LOAD_PEEK_OK;
}

extern "C" int PortPrecheckActiveBlockScriptsHeader(uint8 targetMissionPack) {
  if (s_ConsumePrecheckResult) {
    s_ConsumePrecheckResult = false;
    return s_CachedPrecheckResult;
  }

  const uint8 loadedMissionPack =
      s_HasPreLoadMissionPack ? s_PreLoadMissionPack : CGame::bMissionPackGame;

  ExpectedScriptHeader expected;
  const int headerStatus = ResolveExpectedScriptHeader(
      targetMissionPack, loadedMissionPack, &expected);
  if (headerStatus == PORT_SCRIPT_HEADER_IO_ERROR)
    return PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR;
  if (headerStatus != PORT_SCRIPT_HEADER_OK) {
    if (targetMissionPack != 0) {
      return (headerStatus == PORT_SCRIPT_HEADER_MALFORMED)
                 ? PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR
                 : PORT_BLOCK_SCRIPTS_PRECHECK_MISSING_PACK;
    }
    return (headerStatus == PORT_SCRIPT_HEADER_MALFORMED)
               ? PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR
               : PORT_BLOCK_SCRIPTS_PRECHECK_SKIPPED;
  }

  Int32 savedGlobalsBytes = 0;
  ActiveLoadPeekStatus peekStatus = PeekActiveLoadStreamBytes(
      0, &savedGlobalsBytes, (UInt32)sizeof(savedGlobalsBytes));
  if (peekStatus == ACTIVE_LOAD_PEEK_TRUNCATED)
    return PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT;
  if (peekStatus == ACTIVE_LOAD_PEEK_IO_ERROR)
    return PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR;

  if (savedGlobalsBytes < 0)
    return PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT;
  if (savedGlobalsBytes != expected.globalsBytes)
    return PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET;

  const UInt32 savedGlobalsU32 = (UInt32)savedGlobalsBytes;
  const UInt32 fixedPrefix = (UInt32)sizeof(Int32) + kSavedScriptTablesBytes;
  if (savedGlobalsU32 > (UInt32)0xFFFFFFFFu - fixedPrefix)
    return PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT;

  const UInt32 headerRelativeOffset = fixedPrefix + savedGlobalsU32;
  uint8 headerBytes[16];
  peekStatus = PeekActiveLoadStreamBytes(headerRelativeOffset, headerBytes,
                                         (UInt32)sizeof(headerBytes));
  if (peekStatus == ACTIVE_LOAD_PEEK_TRUNCATED)
    return PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT;
  if (peekStatus == ACTIVE_LOAD_PEEK_IO_ERROR)
    return PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR;

  if (!CompareSavedScriptHeaderBytes(savedGlobalsBytes, headerBytes, expected))
    return PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET;

  return PORT_BLOCK_SCRIPTS_PRECHECK_OK;
}

// Verify BLOCK_SCRIPTS header fields match the active or target script before clearing world state.
static bool CheckSavedScriptMatchesLoaded(const char *fileName) {
  s_native file = 0;
  for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
    errno = 0;
    file = CFileMgr::OpenFile(fileName, "rb");
    if (file != 0 || errno == ENOENT || errno == ENOTDIR ||
        attempt == SAVE_READ_ATTEMPTS)
      break;
    usleep(SAVE_READ_RETRY_US);
  }
  if (file == 0) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }

  const int32 totalSize = CFileMgr::GetTotalSize(file);
  const UInt32 scriptGlobalsOffset =
      SAVE_BLOCK_TAG_LENGTH + (UInt32)sizeof(CSimpleVariablesSaveStructure) +
      SAVE_BLOCK_TAG_LENGTH;
  if (totalSize < 0) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  if ((UInt32)totalSize < scriptGlobalsOffset + (UInt32)sizeof(Int32)) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }

  char tag[SAVE_BLOCK_TAG_LENGTH];
  if (!ReadExactSaveBytes(file, 0, tag, SAVE_BLOCK_TAG_LENGTH)) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  if (memcmp(tag, "BLOCK", SAVE_BLOCK_TAG_LENGTH) != 0) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }

  CSimpleVariablesSaveStructure simpleVars;
  if (!ReadExactSaveBytes(file, SAVE_BLOCK_TAG_LENGTH, &simpleVars,
                          (int32)sizeof(simpleVars))) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }

  const UInt32 scriptTagOffset =
      SAVE_BLOCK_TAG_LENGTH + (UInt32)sizeof(CSimpleVariablesSaveStructure);
  if (!ReadExactSaveBytes(file, scriptTagOffset, tag, SAVE_BLOCK_TAG_LENGTH)) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  if (memcmp(tag, "BLOCK", SAVE_BLOCK_TAG_LENGTH) != 0) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }

  Int32 savedGlobalsBytes = 0;
  if (!ReadExactSaveBytes(file, scriptGlobalsOffset, &savedGlobalsBytes,
                          (int32)sizeof(savedGlobalsBytes))) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }

  ExpectedScriptHeader expected;
  const uint8 targetMissionPack = simpleVars.m_MissionPackGame;
  const int headerStatus = ResolveExpectedScriptHeader(
      targetMissionPack, CGame::bMissionPackGame, &expected);
  if (headerStatus == PORT_SCRIPT_HEADER_IO_ERROR ||
      headerStatus == PORT_SCRIPT_HEADER_MALFORMED) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  if (headerStatus != PORT_SCRIPT_HEADER_OK) {
    CFileMgr::CloseFile(file);
    if (targetMissionPack != 0) {
      PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
      return false;
    }
    return true;
  }

  if (savedGlobalsBytes < 0) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }
  if (savedGlobalsBytes != expected.globalsBytes) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    return false;
  }

  const UInt32 savedGlobalsU32 = (UInt32)savedGlobalsBytes;
  const UInt32 headerFieldBytes = 16u;
  if (savedGlobalsU32 > (UInt32)totalSize ||
      (UInt32)totalSize - savedGlobalsU32 <
          scriptGlobalsOffset + (UInt32)sizeof(Int32) +
              kSavedScriptTablesBytes + headerFieldBytes) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }

  const UInt32 headerOffset = scriptGlobalsOffset + (UInt32)sizeof(Int32) +
                              savedGlobalsU32 + kSavedScriptTablesBytes;
  uint8 headerBytes[16];
  if (!ReadExactSaveBytes(file, headerOffset, headerBytes,
                          (int32)sizeof(headerBytes))) {
    CFileMgr::CloseFile(file);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  CFileMgr::CloseFile(file);

  if (!CompareSavedScriptHeaderBytes(savedGlobalsBytes, headerBytes,
                                     expected)) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
    return false;
  }

  return true;
}
#endif

// the slot's file replaced by the whole new one, or (whole false: the save
// failed) the new one thrown away. Our name
static bool FinishSaveFile(bool whole, const char *slotFileName) {
  if (whole && MoveFileExA(SaveTempName, slotFileName,
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return true;

  DeleteFileA(SaveTempName);
  return false;
}

static void MakeSaveNameSave(char *pName);

#ifdef PLATFORM_3DS
bool CGenericGameStorage::WriteAllSaveBlocks() {
  CSimpleVariablesSaveStructure simpleVars;

  for (int32 block = 0; block < BLOCK_NUMBLOCKS; block++) {
    if (!SaveDataToWorkBuffer(ms_BlockTagName, SAVE_BLOCK_TAG_LENGTH))
      return false;

    switch (block) {
    case BLOCK_SIMPLE_VARIABLES:
      simpleVars.Construct();
      ms_bFailed = !SaveDataToWorkBuffer(&simpleVars, sizeof(simpleVars));
      break;
    case BLOCK_SCRIPTS:
      CTheScripts::Save();
      break;
    case BLOCK_POOLS:
      CPools::Save();
      break;
    case BLOCK_GARAGES:
      CGarages::Save();
      break;
    case BLOCK_GAMELOGIC:
      CGameLogic::Save();
      break;
    case BLOCK_PATHS:
      ThePaths.Save();
      break;
    case BLOCK_PICKUPS:
      CPickups::Save();
      break;
    case BLOCK_PHONEINFO:
      break;
    case BLOCK_RESTART:
      CRestart::Save();
      break;
    case BLOCK_RADAR:
      CRadar::Save();
      break;
    case BLOCK_ZONES:
      CTheZones::Save();
      break;
    case BLOCK_GANGS:
      CGangs::Save();
      break;
    case BLOCK_CARGENERATORS:
      CTheCarGenerators::Save();
      break;
    case BLOCK_PEDGENERATORS:
      break;
    case BLOCK_AUDIOSCRIPTOBJECT:
      break;
    case BLOCK_PLAYERINFO:
      CWorld::Players[CWorld::PlayerInFocus].Save();
      break;
    case BLOCK_STATS:
      CStats::Save();
      break;
    case BLOCK_SETPIECES:
      CSetPieces::Save();
      break;
    case BLOCK_STREAMING:
      CStreaming::Save();
      break;
    case BLOCK_PEDTYPE:
      CPedType::Save();
      break;
    case BLOCK_TAGS:
      CTagManager::Save();
      break;
    case BLOCK_IPLS:
      CIplStore::Save();
      break;
    case BLOCK_SHOPPING:
      CShopping::Save();
      break;
    case BLOCK_GANGWARS:
      CGangWars::Save();
      break;
    case BLOCK_STUNTJUMPS:
      CStuntJumpManager::Save();
      break;
    case BLOCK_ENTRYEXIT:
      CEntryExitManager::Save();
      break;
    case BLOCK_RADIO:
      CAERadioTrackManager::Save();
      break;
    case BLOCK_USER_3DMARKERS:
      C3dMarkers::SaveUser3dMarkers();
      break;
    }

    if (ms_bFailed)
      return false;
  }

  return true;
}

bool CGenericGameStorage::SaveMissionRetrySnapshot(
    const PortMissionRetryMeta &meta) {
  char targetPath[MAX_PATH];
  char tmpPath[MAX_PATH + 8];
  if (!PortMissionRetryBuildPath(targetPath, sizeof(targetPath)) ||
      !PortMissionRetryBuildTempPath(tmpPath, sizeof(tmpPath))) {
    return false;
  }

  const Int8 savedErrorCode = PcSaveHelper.GetErrorCode();
  ms_bFailed = false;
  s_SaveFileForWriting = false;
  s_FileBaseOffset = 0;
  s_pRetryWriteCrc = nullptr;

  ms_FileHandle = CFileMgr::OpenFile(tmpPath, "wb");
  if (ms_FileHandle == 0) {
    PcSaveHelper.SetErrorCode(savedErrorCode);
    return false;
  }

  if (ms_WorkBuffer == nullptr)
    ms_WorkBuffer = NewWorkBuffer();
  if (ms_WorkBuffer == nullptr) {
    CloseFile();
    unlink(tmpPath);
    PcSaveHelper.SetErrorCode(savedErrorCode);
    return false;
  }

  // Reserve the 64-byte header at offset 0 before streaming save blocks.
  PortMissionRetryHeader header;
  memset(&header, 0, sizeof(header));
  if (CFileMgr::Write(ms_FileHandle, (char *)&header, sizeof(header)) !=
      (int32)sizeof(header)) {
    ms_bFailed = true;
    CloseFile();
    unlink(tmpPath);
    PcSaveHelper.SetErrorCode(savedErrorCode);
    return false;
  }

  s_SaveFileForWriting = true;
  ms_FilePos = 0;
  ms_WorkBufferPos = 0;
  ms_CheckSum = 0;

  uint32_t payloadCrc = PortMissionRetryCrc32Init();
  s_pRetryWriteCrc = &payloadCrc;

  const Int32 savedKillsSinceCheckpoint =
      CStats::StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT];
  const Int32 savedTotalLegitKills =
      CStats::StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT];
  Int32 savedFavoriteRadioStations[sizeof(CStats::FavoriteRadioStationList) /
                                   sizeof(CStats::FavoriteRadioStationList[0])];
  memcpy(savedFavoriteRadioStations, CStats::FavoriteRadioStationList,
         sizeof(savedFavoriteRadioStations));

  s_SavingMissionRetry = true;
  bool ok = WriteAllSaveBlocks();
  s_SavingMissionRetry = false;

  // Restore live kill and radio stats mutated during CStats::Save().
  CStats::StatTypesInt[KILLS_SINCE_LAST_CHECKPOINT - FIRST_INT_STAT] =
      savedKillsSinceCheckpoint;
  CStats::StatTypesInt[TOTAL_LEGITIMATE_KILLS - FIRST_INT_STAT] =
      savedTotalLegitKills;
  memcpy(CStats::FavoriteRadioStationList, savedFavoriteRadioStations,
         sizeof(CStats::FavoriteRadioStationList));

  const int32 paddingEnd = SAVE_FILE_SIZE - SAVE_CHECKSUM_SIZE;
  while (ok && (int32)(ms_FilePos + ms_WorkBufferPos) < paddingEnd) {
    int diff = paddingEnd - (int32)(ms_FilePos + ms_WorkBufferPos);
    if (ms_WorkBufferPos + diff >= SAVE_WORK_BUFFER_SIZE) {
      memset(ms_WorkBuffer + ms_WorkBufferPos, 0,
             SAVE_WORK_BUFFER_SIZE - ms_WorkBufferPos);
      ms_WorkBufferPos = SAVE_WORK_BUFFER_SIZE;
      if (!SaveWorkBuffer(false))
        ok = false;
    } else {
      memset(ms_WorkBuffer + ms_WorkBufferPos, 0, (size_t)diff);
      ms_WorkBufferPos += diff;
      break;
    }
  }

  if (ok && !SaveWorkBuffer(true))
    ok = false;

  s_pRetryWriteCrc = nullptr;

  if (ok && (ms_FilePos != SAVE_FILE_SIZE || ms_FileHandle == 0))
    ok = false;

  if (ok) {
    payloadCrc = PortMissionRetryCrc32Finish(payloadCrc);
    PortMissionRetryFillHeader(&header, meta, ms_FilePos, payloadCrc);
    if (CFileMgr::Seek(ms_FileHandle, 0, SEEK_SET) != 0 ||
        CFileMgr::Write(ms_FileHandle, (char *)&header, sizeof(header)) !=
            (int32)sizeof(header) ||
        CFileMgr::GetErrorReadWrite(ms_FileHandle)) {
      ms_bFailed = true;
      ok = false;
    }
  }

  const bool closeOk = CloseFile();
  PcSaveHelper.SetErrorCode(savedErrorCode);

  if (!ok || !closeOk || !PortPersistReplace(tmpPath, targetPath, true)) {
    unlink(tmpPath);
    return false;
  }
  return true;
}

bool CGenericGameStorage::OpenMissionRetryForReading(
    PortMissionRetryHeader *pHeader) {
  char retryPath[MAX_PATH];
  if (!PortMissionRetryBuildPath(retryPath, sizeof(retryPath)))
    return false;
  if (!PortMissionRetryValidateFile(retryPath, SAVE_FILE_SIZE, pHeader)) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
    return false;
  }

  ms_FileHandle = 0;
  for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
    errno = 0;
    ms_FileHandle = CFileMgr::OpenFile(retryPath, "rb");
    if (ms_FileHandle != 0 || errno == ENOENT || errno == ENOTDIR ||
        attempt == SAVE_READ_ATTEMPTS)
      break;
    usleep(SAVE_READ_RETRY_US);
  }
  if (ms_FileHandle == 0) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }

  s_SaveFileForWriting = false;
  s_FileBaseOffset = (UInt32)sizeof(PortMissionRetryHeader);
  if (CFileMgr::Seek(ms_FileHandle, (int32)s_FileBaseOffset, SEEK_SET) != 0) {
    CloseFile();
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }

  ms_FileSize = pHeader->saveBytes;
  ms_FilePos = 0;
  ms_WorkBufferPos = ms_WorkBufferSize = SAVE_WORK_BUFFER_SIZE;

  if (ms_WorkBuffer == nullptr)
    ms_WorkBuffer = NewWorkBuffer();
  if (ms_WorkBuffer == nullptr) {
    CloseFile();
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }

  s_ActiveLoadStream.pFileHandle = &ms_FileHandle;
  s_ActiveLoadStream.pFilePos = &ms_FilePos;
  s_ActiveLoadStream.pFileSize = &ms_FileSize;
  s_ActiveLoadStream.ppWorkBuffer = &ms_WorkBuffer;
  s_ActiveLoadStream.pWorkBufferPos = &ms_WorkBufferPos;
  s_ActiveLoadStream.pWorkBufferSize = &ms_WorkBufferSize;
  s_ActiveLoadStream.pFailed = &ms_bFailed;

  return true;
}
#endif

// The end is `if (!bCloseSuccess) return false;` with FixPadsAfterSave after
// it: Android's line table (libGTASA.so) has the test at line 392 and
// FixPadsAfterSave at 395 with one indent, outside the test. Written as `if
// (bCloseSuccess) { FixPadsAfterSave(); return true; } return false;` cl kept
// the wrong copy of the ms_bFailed exit.
bool CGenericGameStorage::GenericSave(int SlotNum) {
#ifndef PLATFORM_3DS
  CSimpleVariablesSaveStructure simpleVars;
#endif

  ms_bFailed = false;

#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
  // Every save is written here, so this covers any caller.
  if (PortTestSaveRefused("write", -1))
    return false;
#endif

  if (!OpenFileForWriting())
    return false;

  ms_CheckSum = 0;
#ifndef PLATFORM_3DS
  SaveTranslation::BeginSave(); // #5949: the PS2 asset set's saves
#endif

#ifdef PLATFORM_3DS
  if (!WriteAllSaveBlocks()) {
    CloseFile();
    FinishSaveFile(false, ms_ValidSaveName);
    return false;
  }
#else
  for (int32 block = 0; block < BLOCK_NUMBLOCKS; block++) {
    if (!SaveDataToWorkBuffer(ms_BlockTagName, SAVE_BLOCK_TAG_LENGTH)) {
      CloseFile();
      FinishSaveFile(false, ms_ValidSaveName);
      return false;
    }

    switch (block) {
    case BLOCK_SIMPLE_VARIABLES:
      simpleVars.Construct();
      SaveTranslation::Stamp(&simpleVars, sizeof(simpleVars)); // #5949
      ms_bFailed = !SaveDataToWorkBuffer(&simpleVars, sizeof(simpleVars));
      break;
    case BLOCK_SCRIPTS:
      CTheScripts::Save();
      break;
    case BLOCK_POOLS:
      CPools::Save();
      break;
    case BLOCK_GARAGES:
      CGarages::Save();
      break;
    case BLOCK_GAMELOGIC:
      CGameLogic::Save();
      break;
    case BLOCK_PATHS:
      ThePaths.Save();
      break;
    case BLOCK_PICKUPS:
      CPickups::Save();
      break;
    case BLOCK_PHONEINFO:
      break;
    case BLOCK_RESTART:
      CRestart::Save();
      break;
    case BLOCK_RADAR:
      CRadar::Save();
      break;
    case BLOCK_ZONES:
      CTheZones::Save();
      break;
    case BLOCK_GANGS:
      CGangs::Save();
      break;
    case BLOCK_CARGENERATORS:
      CTheCarGenerators::Save();
      break;
    case BLOCK_PEDGENERATORS:
      break;
    case BLOCK_AUDIOSCRIPTOBJECT:
      break;
    case BLOCK_PLAYERINFO:
      CWorld::Players[CWorld::PlayerInFocus].Save();
      break;
    case BLOCK_STATS:
      CStats::Save();
      break;
    case BLOCK_SETPIECES:
      CSetPieces::Save();
      break;
    case BLOCK_STREAMING:
      CStreaming::Save();
      break;
    case BLOCK_PEDTYPE:
      CPedType::Save();
      break;
    case BLOCK_TAGS:
      CTagManager::Save();
      break;
    case BLOCK_IPLS:
      CIplStore::Save();
      break;
    case BLOCK_SHOPPING:
      CShopping::Save();
      break;
    case BLOCK_GANGWARS:
      CGangWars::Save();
      break;
    case BLOCK_STUNTJUMPS:
      CStuntJumpManager::Save();
      break;
    case BLOCK_ENTRYEXIT:
      CEntryExitManager::Save();
      break;
    case BLOCK_RADIO:
      CAERadioTrackManager::Save();
      break;
    case BLOCK_USER_3DMARKERS:
      C3dMarkers::SaveUser3dMarkers();
      break;
    }

    if (ms_bFailed) {
      CloseFile();
      FinishSaveFile(false, ms_ValidSaveName);
      return false;
    }
  }
#endif

  int32 paddingEnd = SAVE_FILE_SIZE - SAVE_CHECKSUM_SIZE;
#ifndef PLATFORM_3DS
  // #5949: with the PS2 asset set, the record of what PC's form left out goes
  // at the padding's end, right before the checksum (SaveTranslation.h); PC's
  // exe and builds with PC's files read no further than the last block
  std::vector<uint8_t> extension = SaveTranslation::EndSave();
  if ((int32)(ms_FilePos + ms_WorkBufferPos) + (int32)extension.size() >
      paddingEnd) {
    if (!extension.empty())
      PortLogWarn("saves: the PS2 map's record (%d bytes) doesn't fit the "
                  "save's padding, and isn't kept (#5949)\n",
                  (int)extension.size());
    extension.clear();
  }
  paddingEnd -= (int32)extension.size();
#endif

  // PC pads a save to SAVE_FILE_SIZE, writing out whole work buffers until the
  // rest fits in this one
  while ((int32)(ms_FilePos + ms_WorkBufferPos) < paddingEnd) {
    int diff = paddingEnd - (int32)(ms_FilePos + ms_WorkBufferPos);
    if (ms_WorkBufferPos + diff >= SAVE_WORK_BUFFER_SIZE) {
      ms_WorkBufferPos = SAVE_WORK_BUFFER_SIZE;
      if (!SaveWorkBuffer(false)) {
        CloseFile();
        FinishSaveFile(false, ms_ValidSaveName);
        return false;
      }
    } else {
      ms_WorkBufferPos += diff;
      break;
    }
  }

#ifndef PLATFORM_3DS
  if (!extension.empty() &&
      !SaveDataToWorkBuffer(extension.data(), (int32)extension.size())) {
    CloseFile();
    FinishSaveFile(false, ms_ValidSaveName);
    return false;
  }
#endif

  if (!SaveWorkBuffer(true)) {
    CloseFile();
    FinishSaveFile(false, ms_ValidSaveName);
    return false;
  }

  bool bCloseSuccess = CloseFile();

  strncpy(ms_SaveFileNameJustSaved, ms_ValidSaveName, MAX_PATH - 1);

  // (fix) the slot's file replaced by the new save, now that it's whole
  // (SaveTempName above)
  if (!FinishSaveFile(bCloseSuccess, ms_ValidSaveName))
    return false;

#ifdef PLATFORM_3DS
  // Discard any prior mission retry checkpoint once the player saves manually.
  PortMissionRetryClearSnapshot();
#endif

  CPad::FixPadsAfterSave();
  return true;
}

bool CGenericGameStorage::GenericLoad(bool &bWrongVersion) {
  CSimpleVariablesSaveStructure simpleVarsCurrent, simpleVarsToLoad;
  uint32 versionNum;

  bWrongVersion = false;
  ms_bFailed = false;
#ifdef PLATFORM_3DS
  PcSaveHelper.SetErrorCode(NO_ERR_SUCCESS);
  PortMissionRetryHeader retryHeader;
  memset(&retryHeader, 0, sizeof(retryHeader));
  const bool isMissionRetry = PortMissionRetryConsumeLoadPending();
  bool haveDeferredSimpleVars = false;
  bool simpleVarsApplied = false;
#endif

  ms_CheckSum = 0;

#ifndef PLATFORM_3DS
  CCheat::ResetCheats();
#endif

#ifdef PLATFORM_3DS
  if (isMissionRetry) {
    if (!OpenMissionRetryForReading(&retryHeader)) {
      PortMissionRetryClearSnapshot();
      return false;
    }
    if (!PortMissionRetryHeaderMatchesExpected(retryHeader)) {
      CloseFile();
      PortMissionRetryClearSnapshot();
      return false;
    }
  } else if (!OpenFileForReading(nullptr, 0)) {
    return false;
  }
#else
  if (!OpenFileForReading(nullptr, 0))
    return false;
#endif

#ifndef PLATFORM_3DS
  // #5949: with the PS2 asset set, the record the save kept, if it has one
  SaveTranslation::BeginLoad(ms_LoadFileName,
                             sizeof(CSimpleVariablesSaveStructure));
#endif

  ms_bLoading = true;

  char tag[SAVE_BLOCK_TAG_LENGTH];

  for (int32 block = 0; block < BLOCK_NUMBLOCKS; block++) {
    if (!LoadDataFromWorkBuffer(tag, SAVE_BLOCK_TAG_LENGTH)) {
      CloseFile();
#ifdef PLATFORM_3DS
      ms_bLoading = false;
      if (isMissionRetry)
        PortMissionRetryClearSnapshot();
#endif
      return false;
    }

    if (CGeneral::faststrncmp(tag, ms_BlockTagName, SAVE_BLOCK_TAG_LENGTH) !=
        0) {
      if (block > 0)
        ReportError((eBlocks)(block - 1), SLERROR_SYNC);
      // the simple variables are already applied: put the running game's back
#ifdef PLATFORM_3DS
      if (block == BLOCK_SIMPLE_VARIABLES + 1 && simpleVarsApplied)
        simpleVarsCurrent.Extract(versionNum);
#else
      if (block == BLOCK_SIMPLE_VARIABLES + 1)
        simpleVarsCurrent.Extract(versionNum);
#endif
      CloseFile();
      ms_bLoading = false;
#ifdef PLATFORM_3DS
      if (isMissionRetry)
        PortMissionRetryClearSnapshot();
#endif
      return false;
    }

    switch (block) {
    case BLOCK_SIMPLE_VARIABLES:
      simpleVarsCurrent.Construct();
      ms_bFailed =
          !LoadDataFromWorkBuffer(&simpleVarsToLoad, sizeof(simpleVarsToLoad));
      if (!ms_bFailed) {
#ifdef PLATFORM_3DS
        haveDeferredSimpleVars = true;
#else
        simpleVarsToLoad.Extract(versionNum);
#endif
        // PC checks no version: the key is made and thrown away, and
        // bWrongVersion stays false
        GetCurrentVersionNumber();
      }
      break;
    case BLOCK_SCRIPTS:
#ifdef PLATFORM_3DS
    {
      const uint8 savedMissionPackGame = CGame::bMissionPackGame;
      const uint8 targetMissionPack =
          haveDeferredSimpleVars ? simpleVarsToLoad.m_MissionPackGame
                                 : savedMissionPackGame;
      s_PreLoadMissionPack = savedMissionPackGame;
      s_HasPreLoadMissionPack = true;
      s_ConsumePrecheckResult = false;

      const int precheck =
          PortPrecheckActiveBlockScriptsHeader(targetMissionPack);
      if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_WRONG_DATA_SET) {
        s_HasPreLoadMissionPack = false;
        PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRONG_DATA_SET);
        ms_bFailed = true;
        break;
      }
      if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_IO_ERROR) {
        s_HasPreLoadMissionPack = false;
        PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
        ms_bFailed = true;
        break;
      }
      if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_CORRUPT) {
        s_HasPreLoadMissionPack = false;
        PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
        ms_bFailed = true;
        break;
      }

      if (precheck == PORT_BLOCK_SCRIPTS_PRECHECK_OK ||
          precheck == PORT_BLOCK_SCRIPTS_PRECHECK_MISSING_PACK ||
          precheck == PORT_BLOCK_SCRIPTS_PRECHECK_SKIPPED) {
        s_CachedPrecheckResult = precheck;
        s_ConsumePrecheckResult = true;
      }

      CGame::bMissionPackGame = targetMissionPack;
      CTheScripts::Load();
      s_ConsumePrecheckResult = false;
      s_HasPreLoadMissionPack = false;

      if (!ms_bFailed && isMissionRetry &&
          !RewindMissionRetryStarter(retryHeader))
        ms_bFailed = true;

      if (ms_bFailed) {
        if (CGame::bMissionPackGame == targetMissionPack)
          CGame::bMissionPackGame = savedMissionPackGame;
        break;
      }

      if (haveDeferredSimpleVars) {
        // Validate simple-variable bounds before clearing live cheats.
        if (simpleVarsToLoad.m_GameClockHours >= CLOCK_HOURS_PER_DAY ||
            simpleVarsToLoad.m_GameClockMinutes >= CLOCK_MINUTES_PER_HOUR ||
            simpleVarsToLoad.m_StoredGameClockHours >= CLOCK_HOURS_PER_DAY ||
            simpleVarsToLoad.m_StoredGameClockMinutes >=
                CLOCK_MINUTES_PER_HOUR ||
            simpleVarsToLoad.m_OldWeatherType >= WEATHER_LAST ||
            simpleVarsToLoad.m_NewWeatherType >= WEATHER_LAST ||
            ((Int16)simpleVarsToLoad.m_ForcedWeatherType >= WEATHER_LAST ||
             (Int16)simpleVarsToLoad.m_ForcedWeatherType < -1) ||
            (UInt32)simpleVarsToLoad.m_ExtraColour >= NUM_TIMECYCLE_HOURS ||
            (UInt32)simpleVarsToLoad.m_ExtraColourWeatherType >= WEATHER_LAST ||
            simpleVarsToLoad.m_PedZoom < ZOOM_ONE ||
            simpleVarsToLoad.m_PedZoom > ZOOM_THREE) {
          ms_bFailed = true;
          if (CGame::bMissionPackGame == targetMissionPack)
            CGame::bMissionPackGame = savedMissionPackGame;
          break;
        }
        CCheat::ResetCheats();
        simpleVarsToLoad.Extract(versionNum);
        haveDeferredSimpleVars = false;
        simpleVarsApplied = !ms_bFailed;
      }
    }
#else
      CTheScripts::Load();
#endif
      break;
    case BLOCK_POOLS:
      if (CPools::Load())
        CTheScripts::DoScriptSetupAfterPoolsHaveLoaded();
      break;
    case BLOCK_GARAGES:
      CGarages::Load();
      break;
    case BLOCK_GAMELOGIC:
      CGameLogic::Load();
      break;
    case BLOCK_PATHS:
      ThePaths.Load();
      break;
    case BLOCK_PICKUPS:
      CPickups::Load();
      break;
    case BLOCK_PHONEINFO:
      break;
    case BLOCK_RESTART:
      CRestart::Load();
      break;
    case BLOCK_RADAR:
      CRadar::Load();
      break;
    case BLOCK_ZONES:
      CTheZones::Load();
      break;
    case BLOCK_GANGS:
      CGangs::Load();
      break;
    case BLOCK_CARGENERATORS:
      CTheCarGenerators::Load();
      break;
    case BLOCK_PEDGENERATORS:
      break;
    case BLOCK_AUDIOSCRIPTOBJECT:
      break;
    case BLOCK_PLAYERINFO:
      CWorld::Players[CWorld::PlayerInFocus].Load();
      break;
    case BLOCK_STATS:
      CStats::Load();
      break;
    case BLOCK_SETPIECES:
      CSetPieces::Load();
      break;
    case BLOCK_STREAMING:
      CStreaming::Load();
      break;
    case BLOCK_PEDTYPE:
      CPedType::Load();
      break;
    case BLOCK_TAGS:
      CTagManager::Load();
      break;
    case BLOCK_IPLS:
      CIplStore::Load();
      break;
    case BLOCK_SHOPPING:
      CShopping::Load();
      break;
    case BLOCK_GANGWARS:
      CGangWars::Load();
      break;
    case BLOCK_STUNTJUMPS:
      CStuntJumpManager::Load();
      break;
    case BLOCK_ENTRYEXIT:
      CEntryExitManager::Load();
      break;
    case BLOCK_RADIO:
      CAERadioTrackManager::Load();
      break;
    case BLOCK_USER_3DMARKERS:
      C3dMarkers::LoadUser3dMarkers();
      break;
    }

    if (ms_bFailed) {
      ReportError((eBlocks)block, SLERROR_LOAD);
#ifdef PLATFORM_3DS
      if (PcSaveHelper.GetErrorCode() == LOAD_NOT_SUCCESS_WRONG_DATA_SET) {
        bWrongVersion = true;
        if (simpleVarsApplied) {
          CCheat::ResetCheats();
          simpleVarsCurrent.Extract(versionNum);
        }
      }
#endif
      CloseFile();
      ms_bLoading = false;
#ifdef PLATFORM_3DS
      if (isMissionRetry)
        PortMissionRetryClearSnapshot();
#endif
      return false;
    }
  }

  ms_bLoading = false;
#ifndef PLATFORM_3DS
  SaveTranslation::EndLoad(); // #5949
#endif

  if (!CloseFile()) {
#ifdef PLATFORM_3DS
    if (isMissionRetry)
      PortMissionRetryClearSnapshot();
#endif
    return false;
  }

#ifdef PLATFORM_3DS
  if (isMissionRetry)
    PortMissionRetryMarkJustRelaunched(retryHeader.missionId);
#endif

#ifdef PLATFORM_3DS
  g_bPortLoadScriptCalledFade = false;
#endif
  DoGameSpecificStuffAfterSucessLoad();

#ifdef PLATFORM_3DS
  if (isMissionRetry) {
    // Clear replay state if the starter did not stay parked on its launch opcode.
    if (PortMissionRetryIsReplaying()) {
      CRunningScript *pStarter = nullptr;
      UInt32 loadedPcOffset = 0;
      if (!IsMissionRetryStarterMatching(retryHeader, &pStarter,
                                         &loadedPcOffset) ||
          pStarter->PCPointer != CTheScripts::ScriptSpace + loadedPcOffset) {
        PortMissionRetryConsumeReplayLaunch(0xFFFFFFFFu);
      }
    }
    // Let the relaunched mission control its own intro fade immediately.
    JustLoadedDontFadeInYet = false;
    StillToFadeOut = false;
    if ((retryHeader.flags & PORT_MISSION_RETRY_FLAG_WAS_FADED_OUT) == 0 &&
        !CTheScripts::bScriptHasFadedOut && !g_bPortLoadScriptCalledFade) {
      TheCamera.Fade(0.0f, CCamera::FADE_IN);
    }
    PortBottomUiFollowPlayer();
  }
#endif

  return true;
}

// The numbers left bare in this file (#4452) are Android's literals too:
// ReportError's and GetCurrentVersionNumber's text buffers (40, 100), the test
// that a block read is a whole number of 4 bytes (Android's align4bytes),
// MakeValidSaveName's room for ".b" and its NUL (MAX_PATH - 3), and the
// GTA_PORT static_asserts' sizes, PC's as its saves have them
void CGenericGameStorage::ReportError(eBlocks block, eSaveLoadError error) {
  char blockName[40];
  char message[100];
#ifdef PLATFORM_3DS
  blockName[0] = '\0';
#endif

  switch (block) {
  case BLOCK_SIMPLE_VARIABLES:
    strcpy(blockName, "SIMPLE_VARIABLES");
    break;
  case BLOCK_SCRIPTS:
    strcpy(blockName, "SCRIPTS");
    break;
  case BLOCK_POOLS:
    strcpy(blockName, "POOLS");
    break;
  case BLOCK_GARAGES:
    strcpy(blockName, "GARAGES");
    break;
  case BLOCK_GAMELOGIC:
    strcpy(blockName, "GAMELOGIC");
    break;
  case BLOCK_PATHS:
    strcpy(blockName, "PATHS");
    break;
  case BLOCK_PICKUPS:
    strcpy(blockName, "PICKUPS");
    break;
  case BLOCK_PHONEINFO:
    strcpy(blockName, "PHONEINFO");
    break;
  case BLOCK_RESTART:
    strcpy(blockName, "RESTART");
    break;
  case BLOCK_RADAR:
    strcpy(blockName, "RADAR");
    break;
  case BLOCK_ZONES:
    strcpy(blockName, "ZONES");
    break;
  case BLOCK_GANGS:
    strcpy(blockName, "GANGS");
    break;
  case BLOCK_CARGENERATORS:
    strcpy(blockName, "CAR GENERATORS");
    break;
  case BLOCK_PEDGENERATORS:
    strcpy(blockName, "PED GENERATORS");
    break;
  case BLOCK_AUDIOSCRIPTOBJECT:
    strcpy(blockName, "AUDIO SCRIPT OBJECT");
    break;
  case BLOCK_PLAYERINFO:
    strcpy(blockName, "PLAYERINFO");
    break;
  case BLOCK_STATS:
    strcpy(blockName, "STATS");
    break;
  case BLOCK_SETPIECES:
    strcpy(blockName, "SET PIECES");
    break;
  case BLOCK_STREAMING:
    strcpy(blockName, "STREAMING");
    break;
  case BLOCK_PEDTYPE:
    strcpy(blockName, "PED TYPES");
    break;
  case BLOCK_TAGS:
    strcpy(blockName, "TAGS");
    break;
  case BLOCK_IPLS:
    strcpy(blockName, "IPLS");
    break;
  case BLOCK_SHOPPING:
    strcpy(blockName, "SHOPPING");
    break;
  case BLOCK_GANGWARS:
    strcpy(blockName, "GANGWARS");
    break;
  case BLOCK_STUNTJUMPS:
    strcpy(blockName, "STUNTJUMPS");
    break;
#ifdef PLATFORM_3DS
  case BLOCK_ENTRYEXIT:
    strcpy(blockName, "ENTRYEXIT");
    break;
  case BLOCK_RADIO:
    strcpy(blockName, "RADIO");
    break;
#endif
  case BLOCK_USER_3DMARKERS:
    strcpy(blockName, "USER3DMARKERS");
    break;
  default:
    break;
  }

  // the message is built but never shown; BLOCK_ENTRYEXIT and BLOCK_RADIO have
  // no case, so blockName stays uninitialised for them the original's: saving
  // errors say "Loading sync error" and sync errors "Saving error"
  switch (error) {
  case SLERROR_SAVE:
    sprintf(message, "Loading sync error: %s", blockName);
    break;
  case SLERROR_LOAD:
    sprintf(message, "Loading error: %s", blockName);
    break;
  case SLERROR_SYNC:
    sprintf(message, "Saving error: %s", blockName);
    break;
  }
}

bool CGenericGameStorage::SaveDataToWorkBuffer(void *pData, int32 SizeOfData) {
  if (ms_bFailed)
    return false;

  if (SizeOfData <= 0)
    return true;

  uint8 *src = (uint8 *)pData;
  while (SizeOfData > 0) {
    int32 bufferSpaceLeft = SAVE_WORK_BUFFER_SIZE - (int32)ms_WorkBufferPos;
    if (SizeOfData <= bufferSpaceLeft) {
      memcpy(&ms_WorkBuffer[ms_WorkBufferPos], src, (size_t)SizeOfData);
      ms_WorkBufferPos += (uint32)SizeOfData;
      break;
    }
    if (bufferSpaceLeft > 0) {
      memcpy(&ms_WorkBuffer[ms_WorkBufferPos], src, (size_t)bufferSpaceLeft);
      ms_WorkBufferPos += (uint32)bufferSpaceLeft;
      src += bufferSpaceLeft;
      SizeOfData -= bufferSpaceLeft;
    }
    if (!SaveWorkBuffer(false))
      return false;
  }

  return true;
}

bool CGenericGameStorage::SaveWorkBuffer(bool bWithChecksum) {
  if (ms_bFailed)
    return false;

  if (!ms_WorkBuffer || !ms_FileHandle) {
    ms_bFailed = true;
    return false;
  }

  if (ms_WorkBufferPos > 0) {
    if (bWithChecksum &&
        ms_WorkBufferPos > SAVE_WORK_BUFFER_SIZE - SAVE_CHECKSUM_SIZE) {
      // Flush before summing so the recursive call sums these bytes once.
      if (!SaveWorkBuffer(false))
        return false;
    }

    for (int32 i = 0; (uint32)i < ms_WorkBufferPos; i++)
      ms_CheckSum += ms_WorkBuffer[i];

    if (bWithChecksum) {
      *(UInt32 *)&ms_WorkBuffer[ms_WorkBufferPos] = ms_CheckSum;
      ms_WorkBufferPos += SAVE_CHECKSUM_SIZE;
    }

#ifdef PLATFORM_3DS
    if (s_pRetryWriteCrc)
      *s_pRetryWriteCrc = PortMissionRetryCrc32Update(
          *s_pRetryWriteCrc, ms_WorkBuffer, ms_WorkBufferPos);
#endif
    int32 amountWritten =
        CFileMgr::Write(ms_FileHandle, (char *)ms_WorkBuffer, ms_WorkBufferPos);

    if (CFileMgr::GetErrorReadWrite(ms_FileHandle) ||
        (uint32)amountWritten != ms_WorkBufferPos) {
#ifdef PLATFORM_3DS
      const bool isRetryWrite = (s_pRetryWriteCrc != nullptr);
#endif
      // the load codes, on the save path too
      PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_WRITE_ERR);
      if (!CloseFile())
        PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_CLOSE_ERR);

#ifdef PLATFORM_3DS
      if (!isRetryWrite)
#endif
        strncpy(ms_SaveFileNameJustSaved, ms_ValidSaveName, MAX_PATH - 1);
      ms_bFailed = true;
      return false;
    }

    ms_FilePos += ms_WorkBufferPos;
    ms_WorkBufferPos = 0;
  }

  return true;
}

bool CGenericGameStorage::LoadDataFromWorkBuffer(void *pData,
                                                 int32 SizeOfData) {
  if (ms_bFailed)
    return false;

  if (SizeOfData <= 0)
    return true;

  if (ms_WorkBufferPos + SizeOfData > ms_WorkBufferSize) {
    // A memory-safety fix of PC's own code (#4427, saveA): PC takes what's left
    // of the work buffer as its whole size, SAVE_WORK_BUFFER_SIZE. The file's
    // last piece is shorter (a save is 202,752 bytes, 3 pieces and 49,152), so
    // a read past the file's end, which a count from a broken save asks for,
    // called itself with the same size forever (a stack overflow); and a read
    // longer than a piece copied past the work buffer. What's left is the
    // piece's own size here, a longer read goes on piece by piece, and the end
    // of the file fails the load
    int32 bufferSpaceLeft = ms_WorkBufferSize - ms_WorkBufferPos;

    if (!LoadDataFromWorkBuffer(pData, bufferSpaceLeft))
      return false;

    SizeOfData -= bufferSpaceLeft;
    pData = (uint8 *)pData + bufferSpaceLeft;

    if (!LoadWorkBuffer()) {
      ms_bFailed = true;
      return false;
    }
    return LoadDataFromWorkBuffer(pData, SizeOfData);
  }

  memcpy(pData, &ms_WorkBuffer[ms_WorkBufferPos], SizeOfData);
  ms_WorkBufferPos += SizeOfData;

  return true;
}

bool CGenericGameStorage::LoadWorkBuffer() {
  if (ms_bFailed)
    return false;

  if (!ms_WorkBuffer || !ms_FileHandle) {
    ms_bFailed = true;
    return false;
  }

  UInt32 SizeOfData;

  if (ms_FilePos + SAVE_WORK_BUFFER_SIZE > ms_FileSize)
    SizeOfData = ms_FileSize - ms_FilePos;
  else
    SizeOfData = SAVE_WORK_BUFFER_SIZE;

  if (SizeOfData <= 0)
    return false;

  // Android's align4bytes
  if (SizeOfData != ((SizeOfData + 3) & ~3))
    return false;

  {
#ifdef PLATFORM_3DS
    // Retry transient card read failures after rewinding to the chunk start.
    int32 AmountRead = 0;
    bool readOk = false;
    for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
      if (attempt > 1) {
        FILE *stream = (FILE *)((u_native)ms_FileHandle << 1);
        clearerr(stream);
#ifdef __3DS__
        PortReadBufferedClearEof(stream);
#endif
        usleep(SAVE_READ_RETRY_US);
        if (CFileMgr::Seek(ms_FileHandle, (int32)(s_FileBaseOffset + ms_FilePos),
                           SEEK_SET))
          continue;
      }
      AmountRead =
          CFileMgr::Read(ms_FileHandle, (char *)ms_WorkBuffer, SizeOfData);
      if (!CFileMgr::GetErrorReadWrite(ms_FileHandle) &&
          AmountRead == (int32)SizeOfData) {
        readOk = true;
        break;
      }
    }
    if (!readOk)
#else
    int32 AmountRead =
        CFileMgr::Read(ms_FileHandle, (char *)ms_WorkBuffer, SizeOfData);

    if (CFileMgr::GetErrorReadWrite(ms_FileHandle) ||
        (UInt32)AmountRead != SizeOfData)
#endif
    {
      PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
      if (!CloseFile())
        PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_CLOSE_ERR);

      ms_bFailed = true;
      return false;
    }
  }

  ms_FilePos += SizeOfData;
  ms_WorkBufferSize = SizeOfData;
  ms_WorkBufferPos = 0;

  return true;
}

bool CGenericGameStorage::OpenFileForReading(char *FileName,
                                             UInt32 SlotNumber) {
  if (FileName) {
    // (fix) bounded: SAVE_FILE_NAME_LENGTH
    strncpy(ms_LoadFileName, FileName, sizeof(ms_LoadFileName) - 1);
    ms_LoadFileName[sizeof(ms_LoadFileName) - 1] = '\0';
    snprintf(ms_LoadFileNameWithPath, sizeof(ms_LoadFileNameWithPath), "%s%i%s",
             DefaultPCSaveFileName, SlotNumber + 1, ".b");
  }

#ifdef PLATFORM_3DS
  ms_FileHandle = 0;
  for (int attempt = 1; attempt <= SAVE_READ_ATTEMPTS; attempt++) {
    errno = 0;
    ms_FileHandle = CFileMgr::OpenFile(ms_LoadFileName, "rb");
    if (ms_FileHandle != 0 || errno == ENOENT || errno == ENOTDIR ||
        attempt == SAVE_READ_ATTEMPTS)
      break;
    usleep(SAVE_READ_RETRY_US);
  }
#else
  ms_FileHandle = CFileMgr::OpenFile(ms_LoadFileName, "rb");
#endif

  if (ms_FileHandle == 0) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }
#ifdef PLATFORM_3DS
  s_SaveFileForWriting = false;
  s_FileBaseOffset = 0;
  s_pRetryWriteCrc = nullptr;
#endif

  const int32 fileSize = CFileMgr::GetTotalSize(ms_FileHandle);
  if (fileSize < 0) {
    CloseFile();
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_READ_ERR);
    return false;
  }
  ms_FileSize = (UInt32)fileSize;

  ms_FilePos = 0;
  ms_WorkBufferPos = ms_WorkBufferSize = SAVE_WORK_BUFFER_SIZE;

  if (ms_WorkBuffer == nullptr)
#ifdef PLATFORM_3DS
    ms_WorkBuffer = NewWorkBuffer();
#else
    ms_WorkBuffer = new (std::nothrow) uint8[SAVE_WORK_BUFFER_SIZE + 1];
#endif
  if (ms_WorkBuffer == nullptr) {
    CloseFile();
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }

#ifdef PLATFORM_3DS
  s_ActiveLoadStream.pFileHandle = &ms_FileHandle;
  s_ActiveLoadStream.pFilePos = &ms_FilePos;
  s_ActiveLoadStream.pFileSize = &ms_FileSize;
  s_ActiveLoadStream.ppWorkBuffer = &ms_WorkBuffer;
  s_ActiveLoadStream.pWorkBufferPos = &ms_WorkBufferPos;
  s_ActiveLoadStream.pWorkBufferSize = &ms_WorkBufferSize;
  s_ActiveLoadStream.pFailed = &ms_bFailed;
#endif

  return true;
}

bool CGenericGameStorage::OpenFileForWriting() {
  // (fix) PC opened the slot's own file: the save goes to a file beside it
  // first (SaveTempName above)
  snprintf(SaveTempName, sizeof(SaveTempName), "%s.tmp", ms_ValidSaveName);
#ifdef PLATFORM_3DS
  s_SaveFileForWriting = false;
  s_FileBaseOffset = 0;
  s_pRetryWriteCrc = nullptr;
#endif
  ms_FileHandle = CFileMgr::OpenFile(SaveTempName, "wb");
  if (ms_FileHandle == 0) {
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }

  ms_FilePos = 0;
  ms_WorkBufferPos = 0;

  if (ms_WorkBuffer == nullptr)
#ifdef PLATFORM_3DS
    ms_WorkBuffer = NewWorkBuffer();
#else
    ms_WorkBuffer = new (std::nothrow) uint8[SAVE_WORK_BUFFER_SIZE + 1];
#endif
  if (ms_WorkBuffer == nullptr) {
    CloseFile();
    DeleteFileA(SaveTempName);
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_OPEN_ERR);
    return false;
  }
#ifdef PLATFORM_3DS
  s_SaveFileForWriting = true;
#endif

  return true;
}

bool CGenericGameStorage::CloseFile() {
  if (ms_WorkBuffer) {
    delete[] ms_WorkBuffer;
    ms_WorkBuffer = nullptr;
  }
#ifdef PLATFORM_3DS
  PortMemoryReserveRefill();
#endif

  // (fix) PC closed ms_FileHandle again when a failed write or read had closed
  // it already: SaveWorkBuffer and LoadWorkBuffer close the file on an error,
  // then GenericSave and GenericLoad close it on their way out. A save to a
  // full disk closed the same FILE twice, which frees it twice (glibc aborts
  // the game). The handle is cleared once closed, and closing it again does
  // nothing
  if (ms_FileHandle == 0) {
#ifdef PLATFORM_3DS
    s_SaveFileForWriting = false;
    s_FileBaseOffset = 0;
    s_pRetryWriteCrc = nullptr;
#endif
    return true;
  }

  s_native file = ms_FileHandle;
  ms_FileHandle = 0;
#ifdef PLATFORM_3DS
  bool wasWriting = s_SaveFileForWriting;
  s_SaveFileForWriting = false;
  s_FileBaseOffset = 0;
  s_pRetryWriteCrc = nullptr;
  if (wasWriting) {
    FILE *fp = (FILE *)((u_native)file << 1);
    const bool hadError = ms_bFailed || ferror(fp);
    if (!hadError) {
      // Flush stdio buffers and sync SD storage while the write descriptor is
      // open.
      bool flushOk = fflush(fp) == 0;
      bool syncOk = flushOk && fsync(fileno(fp)) == 0;
      bool closeOk = CFileMgr::CloseFile(file) == 0;
      return flushOk && syncOk && closeOk;
    }
    CFileMgr::CloseFile(file);
    return false;
  }
#endif

  if (CFileMgr::CloseFile(file) != 0)
    return false;
  return true;
}

bool CGenericGameStorage::CheckSlotDataValid(int SlotNumber) {
  char fileName[MAX_PATH];

  PcSaveHelper.GenerateGameFilename(SlotNumber, fileName);

  if (CheckDataNotCorrupt(SlotNumber, fileName)) {
#ifdef PLATFORM_3DS
    if (!CheckSavedScriptMatchesLoaded(fileName))
      return false;
#endif
    CStreaming::DeleteAllRwObjects();
    return true;
  }

#ifdef PLATFORM_3DS
  // Preserve open or read failures instead of reporting a good save as corrupt.
  if (PcSaveHelper.GetErrorCode() == NO_ERR_SUCCESS)
    PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
#else
  PcSaveHelper.SetErrorCode(LOAD_NOT_SUCCESS_FILE_CORRUPT);
#endif
  return false;
}

static void MakeSaveNameSave(char *pName) {
  while (*pName != '\0' && *pName != '\n') {
    if (*pName == '?')
      *pName = ' ';
    pName++;
  }
}

void CGenericGameStorage::MakeValidSaveName(int SlotNumber) {
  char BuildSaveName[MAX_PATH];

  BuildSaveName[0] = '\0';

  snprintf(BuildSaveName, sizeof(BuildSaveName), "%s%i", DefaultPCSaveFileName,
           SlotNumber + 1); // (fix) bounded

  if (strlen(BuildSaveName) >= MAX_PATH - 3)
    BuildSaveName[MAX_PATH - 3] = '\0';

  strcat(BuildSaveName, ".b");

  strcpy(ms_ValidSaveName, BuildSaveName);

  MakeSaveNameSave(ms_ValidSaveName);
}

// #5738: the slot's row in the list (PC's ms_SlotFileName[SlotNumber]), checked
// first if it hasn't been, as GetSavedGameDateAndTime
char *CGenericGameStorage::GetNameOfSavedGame(int SlotNumber) {
  static char NoName[1];
  CSaveSlotInfo *pSave = FindSaveSlot(SlotNumber);
  if (!pSave)
    return NoName;
  PcSaveHelper.CheckSlot(pSave);
  return pSave->Name;
}

// #5865: a GXT key's characters, as the tables' keys are written (gxt.py)
static bool IsTextKey(const char *pKey) {
  int32 n = 0;
  for (; n < 8 && pKey[n]; n++) {
    char c = pKey[n];
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
          (c >= '0' && c <= '9') || c == '_'))
      return false;
  }
  return n > 0 && n < 8;
}

static_assert(
    sizeof(((CSimpleVariablesSaveStructure *)nullptr)->m_MissionName) ==
        SAVE_MISSION_NAME_SIZE,
    "the save's name is m_MissionName's bytes");

void CGenericGameStorage::MakeSaveMissionName(char *pName, const char *pKey) {
  memset(pName, 0, SAVE_MISSION_NAME_SIZE);
  strncpy(pName, pKey, 7);
  memcpy(&pName[SAVE_NAME_KEY_TAG_OFFSET], SAVE_NAME_KEY_TAG,
         sizeof(SAVE_NAME_KEY_TAG));
}

#ifdef PLATFORM_3DS
static bool IsValidUtf8String(const char *pText) {
  const uint8 *p = (const uint8 *)pText;
  while (*p) {
    const uint32 c = p[0];
    if (c < 0x80) {
      p++;
      continue;
    }
    int32 length = 0;
    uint32 cp = 0;
    if ((c & 0xE0) == 0xC0) {
      length = 2;
      cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
      length = 3;
      cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
      length = 4;
      cp = c & 0x07;
    } else {
      return false;
    }
    for (int32 i = 1; i < length; i++) {
      if ((p[i] & 0xC0) != 0x80)
        return false;
      cp = (cp << 6) | (p[i] & 0x3F);
    }
    if ((length == 2 && cp < 0x80) || (length == 3 && cp < 0x800) ||
        (length == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
        (cp >= 0xD800 && cp <= 0xDFFF))
      return false;
    p += length;
  }
  return true;
}

static void CopyTruncatedUtf8(const char *pSrc, char *pOut, int32 Size,
                              int32 maxChars, const char *pSuffix) {
  const int32 suffixLen = (int32)strlen(pSuffix);
  const int32 maxBytes = Size - 1 - suffixLen;
  if (maxBytes <= 0) {
    snprintf(pOut, Size, "%s", pSuffix);
    return;
  }
  int32 chars = 0;
  int32 outBytes = 0;
  const char *p = pSrc;
  while (*p && chars < maxChars) {
    const char *next = p;
    Utf8Next(next);
    const int32 charBytes = (int32)(next - p);
    if (outBytes + charBytes > maxBytes)
      break;
    memcpy(pOut + outBytes, p, (size_t)charBytes);
    outBytes += charBytes;
    p = next;
    chars++;
  }
  if (suffixLen > 0)
    memcpy(pOut + outBytes, pSuffix, (size_t)suffixLen);
  pOut[outBytes + suffixLen] = '\0';
}
#endif

void CGenericGameStorage::SaveMissionNameText(const char *pName, char *pOut,
                                              int32 Size) {
#ifdef PLATFORM_3DS
  if (!pOut || Size <= 0)
    return;
#endif
  if (memcmp(&pName[SAVE_NAME_KEY_TAG_OFFSET], SAVE_NAME_KEY_TAG,
             sizeof(SAVE_NAME_KEY_TAG)) == 0 &&
      IsTextKey(pName)) {
    char key[8];
    memcpy(key, pName, sizeof(key));
    const char *pText = TheText.Get(key);
    if (pText == GxtErrorString || pText[0] == 0) {
      // no such text (a table that isn't loaded): the key
      snprintf(pOut, Size, "%s", key);
      return;
    }
#ifdef PLATFORM_3DS
    const char *pSource = pText;
    char utf8Buf[128];
    if (!IsValidUtf8String(pText)) {
      GxtTextToUtf8(pText, utf8Buf, (int32)sizeof(utf8Buf));
      pSource = utf8Buf;
    }
    int32 characters = 0;
    for (const char *p = pText; *p && characters <= 22;) {
      if (pSource == pText)
        Utf8Next(p);
      else
        p++;
      characters++;
    }
    const bool truncated = characters > 22;
    CopyTruncatedUtf8(pSource, pOut, Size, truncated ? 18 : characters,
                      truncated ? "..." : "");
    return;
#else
    // as PC cut a name for the slot's line: more than 22 characters, 18 and
    // "..."
    int32 characters = 0;
    for (const char *p = pText; *p; Utf8Next(p))
      characters++;
    int32 keep = characters > 22 ? 18 : characters;
    const char *p = pText;
    for (int32 i = 0; i < keep; i++)
      Utf8Next(p);
    int32 bytes = (int32)(p - pText);
    snprintf(pOut, Size, "%.*s%s", bytes, pText, characters > 22 ? "..." : "");
    return;
#endif
  }
  // PC's text, a byte a character: its 24 characters (PC's slot read that
  // many), as UTF-8
  char text[SAVE_MISSION_NAME_LENGTH + 1];
  memcpy(text, pName, SAVE_MISSION_NAME_LENGTH);
  text[SAVE_MISSION_NAME_LENGTH] = 0;
  GxtTextToUtf8(text, pOut, Size);
}

uint32 CGenericGameStorage::GetCurrentVersionNumber() {
  char versionStr[40];

  // PC's version is the key of the build's date and time: the original used
  // __DATE__ and __TIME__, and these literals are the original build's values
  // (no redefinition of the macros or other system for them; maintainer, #3296,
  // closing #775)
  sprintf(versionStr, "%s%s", "Apr 28 2005", "10:28:55");

  return CKeyGen::GetKey(versionStr);
}

bool CGenericGameStorage::CheckDataNotCorrupt(int SlotNumber, char *FileName) {
  int32 OurCheckSum = 0;
  int32 RealCheckSum;
  int32 i;
  bool bFailed = false;

  ms_bFailed = false;
#ifdef PLATFORM_3DS
  // An error left by another slot says nothing about this one.
  PcSaveHelper.SetErrorCode(NO_ERR_SUCCESS);
#endif

  if (!OpenFileForReading(FileName, SlotNumber))
    return false;

  while (LoadWorkBuffer()) {
    for (i = 0; (uint32)i < ms_WorkBufferSize; i++)
      OurCheckSum += ms_WorkBuffer[i];
  }

  if (PcSaveHelper.GetErrorCode() != NO_ERR_SUCCESS)
    bFailed = true;

  // the file's last four bytes are the checksum of all the bytes before them:
  // take them out of the sum. (fix) PC tested only the last buffer's size,
  // which OpenFileForReading sets to a whole buffer before any read: a file
  // with nothing in it (an empty or not 4-byte aligned first buffer: a save
  // made on a full disk by PC's exe, which emptied the slot's file before
  // writing) read no buffer, and its "checksum" was compared with whatever the
  // fresh work buffer held. Zeroed memory passed, so the menu listed the empty
  // file as a good save and loading it started a new game. A file of which no
  // buffer was read is corrupted
  if (ms_FilePos == 0 || ms_WorkBufferSize < SAVE_CHECKSUM_SIZE)
    bFailed = true;

  if (bFailed) {
    CloseFile();
    return false;
  }

  RealCheckSum =
      *(int32 *)&ms_WorkBuffer[ms_WorkBufferSize - SAVE_CHECKSUM_SIZE];

  for (i = 1; i <= SAVE_CHECKSUM_SIZE; i++)
    OurCheckSum -= ms_WorkBuffer[ms_WorkBufferSize - i];

  CloseFile();

  if (OurCheckSum == RealCheckSum)
    return true;
  return false;
}

// the ports read and write PC's saves (#4421, #4468): the simple variables open
// each one, with a SYSTEMTIME at 0x11e (16 bytes of WORDs; a platform layer
// that defines its own must keep that)
static_assert(sizeof(SYSTEMTIME) == 0x10,
              "SYSTEMTIME is 0x10 bytes in PC's saves");
static_assert(sizeof(CSimpleVariablesSaveStructure) == 0x138,
              "CSimpleVariablesSaveStructure is 0x138 bytes in PC's saves");
