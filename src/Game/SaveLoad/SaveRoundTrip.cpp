// The save round trip (#5854): `gta_sa --save-roundtrip <save> <folder>`, the
// save format's check that needs no game files, so that every build in CI runs
// it (tools/save-roundtrip.py, docs/saves.md). Not PC's: a test of PC's own
// Save and Load functions.
//
// Each block of the save that a game with nothing loaded can read and write
// (RoundTripBlocks below: the ones whose Load and Save touch only their own
// state, no model, no pool of the world, no main.scm) is loaded by its own Load
// function from the save's bytes, then written again by its own Save function,
// into <folder>/block-<n>.bin. The tool compares those with what main's build
// wrote (tests/saves/roundtrip.txt): a change of a saved structure or of how a
// block is read or written shows as a block that differs. The bit-fields'
// places are tested first (CSaveLayoutCheck::CheckBits). <folder>/report.txt
// says what was done; the exit status is 0 if every block was read whole and
// written.
#include "../Audio/AERadioTrackManager.h"
#include "../Buildings/IplStore.h"
#include "../Control/entryexits.h"
#include "../Control/gamelogic.h"
#include "../Control/gangwars.h"
#include "../Control/garages.h"
#include "../Control/pathfind.h"
#include "../Control/pickups.h"
#include "../Control/restart.h"
#include "../Control/setpieces.h"
#include "../Control/shopping.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../Core/FileMgr.h"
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
#include "../Vehicles/cargen.h"
#include "GenericGameStorage.h"
#include "SaveTranslation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

// the blocks loaded and saved with no game files (eBlocks): the others need the
// world's pools and models, main.scm, the streaming's files or the IPLs' data
// loaded first, which only a game started on its files has (docs/saves.md)
static const int RoundTripBlocks[] = {
    CGenericGameStorage::BLOCK_GARAGES,
    CGenericGameStorage::BLOCK_GAMELOGIC,
    CGenericGameStorage::BLOCK_PATHS,
    CGenericGameStorage::BLOCK_PICKUPS,
    CGenericGameStorage::BLOCK_RESTART,
    CGenericGameStorage::BLOCK_ZONES,
    CGenericGameStorage::BLOCK_GANGS,
    CGenericGameStorage::BLOCK_CARGENERATORS,
    CGenericGameStorage::BLOCK_PLAYERINFO,
    CGenericGameStorage::BLOCK_STATS,
    CGenericGameStorage::BLOCK_SETPIECES,
    CGenericGameStorage::BLOCK_STREAMING,
    CGenericGameStorage::BLOCK_TAGS,
    CGenericGameStorage::BLOCK_SHOPPING,
    CGenericGameStorage::BLOCK_GANGWARS,
    CGenericGameStorage::BLOCK_RADIO,
    CGenericGameStorage::BLOCK_USER_3DMARKERS,
};

// a block's Load (bLoad) or Save, as GenericLoad and GenericSave call them;
// false for a block not in RoundTripBlocks
static bool LoadOrSaveBlock(int block, bool bLoad) {
  switch (block) {
  case CGenericGameStorage::BLOCK_GARAGES:
    bLoad ? CGarages::Load() : CGarages::Save();
    return true;
  case CGenericGameStorage::BLOCK_GAMELOGIC:
    bLoad ? CGameLogic::Load() : CGameLogic::Save();
    return true;
  case CGenericGameStorage::BLOCK_PATHS:
    bLoad ? ThePaths.Load() : ThePaths.Save();
    return true;
  case CGenericGameStorage::BLOCK_PICKUPS:
    bLoad ? CPickups::Load() : CPickups::Save();
    return true;
  case CGenericGameStorage::BLOCK_PLAYERINFO:
    bLoad ? CWorld::Players[CWorld::PlayerInFocus].Load()
          : CWorld::Players[CWorld::PlayerInFocus].Save();
    return true;
  case CGenericGameStorage::BLOCK_STREAMING:
    bLoad ? CStreaming::Load() : CStreaming::Save();
    return true;
  case CGenericGameStorage::BLOCK_TAGS:
    bLoad ? CTagManager::Load() : CTagManager::Save();
    return true;
  case CGenericGameStorage::BLOCK_IPLS:
    bLoad ? CIplStore::Load() : CIplStore::Save();
    return true;
  case CGenericGameStorage::BLOCK_SHOPPING:
    bLoad ? CShopping::Load() : CShopping::Save();
    return true;
  case CGenericGameStorage::BLOCK_ENTRYEXIT:
    bLoad ? CEntryExitManager::Load() : CEntryExitManager::Save();
    return true;
  case CGenericGameStorage::BLOCK_RESTART:
    bLoad ? CRestart::Load() : CRestart::Save();
    return true;
  case CGenericGameStorage::BLOCK_RADAR:
    bLoad ? CRadar::Load() : CRadar::Save();
    return true;
  case CGenericGameStorage::BLOCK_ZONES:
    bLoad ? CTheZones::Load() : CTheZones::Save();
    return true;
  case CGenericGameStorage::BLOCK_GANGS:
    bLoad ? CGangs::Load() : CGangs::Save();
    return true;
  case CGenericGameStorage::BLOCK_CARGENERATORS:
    bLoad ? CTheCarGenerators::Load() : CTheCarGenerators::Save();
    return true;
  case CGenericGameStorage::BLOCK_STATS:
    bLoad ? CStats::Load() : CStats::Save();
    return true;
  case CGenericGameStorage::BLOCK_SETPIECES:
    bLoad ? CSetPieces::Load() : CSetPieces::Save();
    return true;
  case CGenericGameStorage::BLOCK_PEDTYPE:
    bLoad ? CPedType::Load() : CPedType::Save();
    return true;
  case CGenericGameStorage::BLOCK_GANGWARS:
    bLoad ? CGangWars::Load() : CGangWars::Save();
    return true;
  case CGenericGameStorage::BLOCK_STUNTJUMPS:
    bLoad ? CStuntJumpManager::Load() : CStuntJumpManager::Save();
    return true;
  case CGenericGameStorage::BLOCK_RADIO:
    bLoad ? CAERadioTrackManager::Load() : CAERadioTrackManager::Save();
    return true;
  case CGenericGameStorage::BLOCK_USER_3DMARKERS:
    bLoad ? C3dMarkers::LoadUser3dMarkers() : C3dMarkers::SaveUser3dMarkers();
    return true;
  }
  return false;
}

// where the tag of each block is in the save: the first after the block before
// it (a block's own bytes could hold "BLOCK", but the reference saves' don't,
// and a block read whole is checked against the next tag's place)
static bool FindBlockTags(const uint8 *pSave, int32 Size, const char *pTag,
                          int32 *pStarts) {
  int32 from = 0;
  for (int32 block = 0; block < CGenericGameStorage::BLOCK_NUMBLOCKS; block++) {
    int32 at = from;
    while (at + SAVE_BLOCK_TAG_LENGTH <= Size &&
           memcmp(&pSave[at], pTag, SAVE_BLOCK_TAG_LENGTH) != 0)
      at++;
    if (at + SAVE_BLOCK_TAG_LENGTH > Size)
      return false;
    pStarts[block] = at;
    from = at + SAVE_BLOCK_TAG_LENGTH;
  }
  // the last block ends where the padding starts: the bytes before the checksum
  // are 0 from there
  pStarts[CGenericGameStorage::BLOCK_NUMBLOCKS] = Size - SAVE_CHECKSUM_SIZE;
  return true;
}

int CGenericGameStorage::RunSaveRoundTrip(const char *pSaveFile,
                                          const char *pOutFolder) {
  char path[SAVE_FILE_NAME_LENGTH + 32];
  snprintf(path, sizeof(path), "%s/report.txt", pOutFolder);
  FILE *report = fopen(path, "w");
  if (report == nullptr) {
    fprintf(stderr, "save round trip: can't write %s\n", path);
    return 2;
  }
  setvbuf(report, nullptr, _IONBF,
          0); // what was done before a crash stays in it
  int failed = 0;

  // the world's pools, empty: blocks that test an index against a pool's size
  // (CTheCarGenerators::Load, the radar's blips) have one to test
  CPools::Initialise();

  // #5949: $GTASA_SAVE_TRANSLATION_TABLES "<pc-map.txt>;<ps2-map.txt>": the
  // blocks read and written as a game with the PS2 asset set reads and writes
  // them (SaveTranslation.h), PC's form turned into the PS2's and back, which
  // must give the save's bytes again (tools/save-roundtrip.py codec --ps2)
  if (const char *pTables = getenv("GTASA_SAVE_TRANSLATION_TABLES")) {
    std::string pcFile = pTables, ps2File;
    size_t split = pcFile.find(';');
    if (split != std::string::npos) {
      ps2File = pcFile.substr(split + 1);
      pcFile.resize(split);
    }
    auto readAll = [](const std::string &name) {
      std::string text;
      FILE *tableFile = fopen(name.c_str(), "rb");
      if (tableFile != nullptr) {
        char block[16384];
        for (;;) {
          size_t got = fread(block, 1, sizeof(block), tableFile);
          text.append(block, got);
          if (got < sizeof(block))
            break;
        }
        fclose(tableFile);
      }
      return text;
    };
    std::string pcText = readAll(pcFile), ps2Text = readAll(ps2File);
    bool used = SaveTranslation::UseTestTables(pcText.c_str(), pcText.size(),
                                               ps2Text.c_str(), ps2Text.size());
    fprintf(report, "translation: %s\n",
            used ? "PC's form as the PS2's and back" : "tables not read");
    if (!used)
      failed++;
  }

  int misplaced = CSaveLayoutCheck::CheckBits();
  fprintf(report, "bit-fields: %s\n", misplaced ? "misplaced" : "ok");
  if (misplaced)
    failed++;

  // the whole save, its checksum (the sum of the bytes before it) checked
  // (stdio, not CFileMgr: its sizes go through RenderWare's file interface,
  // which isn't started)
  FILE *file = fopen(pSaveFile, "rb");
  if (file == nullptr) {
    fprintf(report, "can't open %s\n", pSaveFile);
    fclose(report);
    return 2;
  }
  fseek(file, 0, SEEK_END);
  int32 size = (int32)ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8 *pSave = new uint8[size > 0 ? size : 1];
  int32 got = size > 0 ? (int32)fread(pSave, 1, size, file) : 0;
  fclose(file);
  UInt32 sum = 0;
  for (int32 i = 0; i < size - SAVE_CHECKSUM_SIZE; i++)
    sum += pSave[i];
  UInt32 stored = 0;
  if (size >= SAVE_CHECKSUM_SIZE)
    memcpy(&stored, &pSave[size - SAVE_CHECKSUM_SIZE], sizeof(stored));
  int32 starts[BLOCK_NUMBLOCKS + 1];
  if (got != size || size < SAVE_CHECKSUM_SIZE || sum != stored ||
      !FindBlockTags(pSave, size, ms_BlockTagName, starts)) {
    fprintf(report,
            "%s: not a whole save (size %d, checksum %08x, stored %08x)\n",
            pSaveFile, size, sum, stored);
    fclose(report);
    delete[] pSave;
    return 1;
  }

  for (size_t n = 0; n < sizeof(RoundTripBlocks) / sizeof(RoundTripBlocks[0]);
       n++) {
    int block = RoundTripBlocks[n];
    int32 start = starts[block] + SAVE_BLOCK_TAG_LENGTH;
    int32 length = starts[block + 1] - start;
    fprintf(report, "block %d (%d bytes at %d): ", block, length, start);

    // loaded from the block's bytes alone: a read past them fails as the end of
    // a save does (LoadWorkBuffer)
    ms_bFailed = false;
    ms_bLoading = true;
    ms_WorkBuffer = new uint8[length + 1];
    memcpy(ms_WorkBuffer, &pSave[start], length);
    ms_WorkBufferSize = length;
    ms_WorkBufferPos = 0;
    ms_FileSize = ms_FilePos = length;
    ms_FileHandle = 0;
    LoadOrSaveBlock(block, true);
    ms_bLoading = false;
    bool readFailed = ms_bFailed;
    UInt32 read = ms_WorkBufferPos;
    delete[] ms_WorkBuffer;
    ms_WorkBuffer = nullptr;
    // the last block is followed by the padding to the file's size, not by a
    // tag: whatever GenericSave's work buffer held (PC's save loop), which
    // nothing reads
    bool whole = read == (UInt32)length ||
                 (block == BLOCK_NUMBLOCKS - 1 && read <= (UInt32)length);

    // written again by its Save, as GenericSave writes it
    snprintf(path, sizeof(path), "%s/block-%02d.bin", pOutFolder, block);
    ms_bFailed = false;
    ms_FileHandle = CFileMgr::OpenFile(path, "wb");
    ms_WorkBuffer = new uint8[SAVE_WORK_BUFFER_SIZE + 1];
    ms_WorkBufferPos = 0;
    ms_FilePos = 0;
    ms_CheckSum = 0;
    if (ms_FileHandle != 0) {
      LoadOrSaveBlock(block, false);
      SaveWorkBuffer(false);
    }
    bool writeFailed = ms_FileHandle == 0 || ms_bFailed;
    UInt32 written = ms_FilePos;
    CloseFile();

    fprintf(report, "read %u%s%s, written %u%s\n", read,
            readFailed ? " (failed)" : "",
            whole ? "" : " (not the whole block)", written,
            writeFailed ? " (failed)" : "");
    if (readFailed || !whole || writeFailed)
      failed++;
  }

  // #5865 (docs/saves.md): the save's name as the save list shows it (its
  // CSimpleVariablesSaveStructure's m_MissionName, at 4 in its block), and a
  // name written now, its bytes and what the list shows for it with no text
  // table loaded (the key)
  {
    const char *pName = (const char *)&pSave[starts[BLOCK_SIMPLE_VARIABLES] +
                                             SAVE_BLOCK_TAG_LENGTH + 4];
    char text[256];
    SaveMissionNameText(pName, text, sizeof(text));
    fprintf(report, "name: %s\n", text);
    char made[SAVE_MISSION_NAME_SIZE];
    MakeSaveMissionName(made, "INTRO1");
    fprintf(report, "new name:");
    for (int32 i = 0; i < SAVE_MISSION_NAME_SIZE; i++)
      fprintf(report, " %02x", (uint8)made[i]);
    fprintf(report, "\n");
    SaveMissionNameText(made, text, sizeof(text));
    fprintf(report, "new name shows: %s\n", text);
    // an older save's name with PC's font codes: Spanish's "Peña" (ñ 0xae)
    char old[SAVE_MISSION_NAME_SIZE] = "Pe\xae"
                                       "a";
    SaveMissionNameText(old, text, sizeof(text));
    fprintf(report, "old name shows: %s\n", text);
  }

  fprintf(report, "%s\n", failed ? "failed" : "done");
  fclose(report);
  delete[] pSave;
  return failed ? 1 : 0;
}
