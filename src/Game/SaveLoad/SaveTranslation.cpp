#include "SaveTranslation.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../Buildings/Building.h"
#include "../Buildings/IplStore.h"
#include "../Control/script.h"
#include "../Core/Dummy.h"
#include "../Core/FileLoader.h"
#include "../Core/FileMgr.h"
#include "../Core/PS2Assets.h"
#include "../Core/Pools.h"
#include "../Renderer/Streaming.h"

#include <string.h>
#include <string>
#include <unordered_map>

// #5949: the save translation layer, the game's side (SaveTranslation.h).

namespace {

bool tablesLoaded = false;
bool testTables = false; // UseTestTables
bool pcMapLoaded = false;
SaveTranslationTables tables;
SaveExtension record; // what this save keeps (BeginSave)
SaveExtension loaded; // what the save being loaded kept (BeginLoad)
uint32_t stamp = 0;
int skippedCount = 0;

// the running game's model names, from its own IDEs (the model infos keep only
// their names' keys): default.dat's and gta.dat's, as LoadLevel loads them
void ReadRunModels(const char *pDatFile) {
  s_native dat = CFileMgr::OpenFile(pDatFile, "r");
  if (dat <= 0)
    return;
  std::vector<std::string> ides;
  char *pLine;
  while ((pLine = CFileLoader::LoadLine(dat)) != nullptr)
    if (!strncmp(pLine, "IDE ", 4))
      ides.push_back(pLine + 4);
  CFileMgr::CloseFile(dat);

  for (const std::string &ide : ides) {
    char name[64];
    s_native file = CFileMgr::OpenFile(
        PS2AssetsName(ide.c_str(), name, sizeof(name)), "rb");
    if (file <= 0)
      continue;
    bool models = false, inSection = false;
    while ((pLine = CFileLoader::LoadLine(file)) != nullptr) {
      if (LINE_IS_EMPTY_OR_COMMENT(pLine))
        continue;
      if (!inSection) {
        inSection = true;
        models = !strncmp(pLine, "objs", 4) || !strncmp(pLine, "tobj", 4) ||
                 !strncmp(pLine, "anim", 4) || !strncmp(pLine, "weap", 4) ||
                 !strncmp(pLine, "hier", 4) || !strncmp(pLine, "cars", 4) ||
                 !strncmp(pLine, "peds", 4);
        continue;
      }
      if (!strncmp(pLine, "end", 3)) {
        inSection = false;
        continue;
      }
      int id;
      char model[32];
      if (models && sscanf(pLine, "%d %31s", &id, model) == 2 &&
          tables.runModels.Name(id).empty())
        tables.runModels.Set(id, model);
    }
    CFileMgr::CloseFile(file);
  }
}

void LoadTables() {
  if (tablesLoaded)
    return;
  tablesLoaded = true;
  size_t size;
  const char *pText = PS2AssetsPcMap(&size);
  pcMapLoaded = tables.LoadPcMap(pText, size, nullptr);
  if (!pcMapLoaded)
    PortLogError(
        "saves: no data\\pc-map.txt in the game's folder: what a save "
        "holds of the PS2's map is kept only for a game with the PS2's "
        "files (#5949)\n");
  ReadRunModels("DATA\\DEFAULT.DAT");
  ReadRunModels("DATA\\GTA.DAT");
}

// the running game's IPL slots and its text IPLs' buildings and dummies, as
// they are now; a swapped building by the model it had (the swap's old one)
void ReadRunWorld() {
  if (testTables)
    return;
  tables.runIpls.Clear();
  tables.runBuildings.Clear();
  tables.runDummies.Clear();
  for (int32 i = 0; i < CIplStore::ms_pPool->GetSize(); i++) {
    IplDef *pIplDef = CIplStore::ms_pPool->GetSlot(i);
    if (pIplDef)
      tables.runIpls.Set(i, pIplDef->name);
  }
  std::unordered_map<const CEntity *, int32> swapped;
  for (int32 i = 0; i < NUM_BUILDING_SWAPS; i++)
    if (CTheScripts::BuildingSwapArray[i].pBuilding)
      swapped[CTheScripts::BuildingSwapArray[i].pBuilding] =
          CTheScripts::BuildingSwapArray[i].OldModelIndex;
  CBuildingPool &buildings = CPools::GetBuildingPool();
  for (int32 i = 0; i < buildings.GetSize(); i++) {
    CBuilding *pBuilding = buildings.GetSlot(i);
    if (pBuilding == nullptr || pBuilding->GetIplIndex() != 0)
      continue;
    auto found = swapped.find(pBuilding);
    int32 model = found != swapped.end() ? found->second
                                         : (int32)pBuilding->GetModelIndex();
    const CVector &position = pBuilding->GetPosition();
    tables.runBuildings.Set(i, SaveIdentity::Make(tables.runModels.Name(model),
                                                  position.x, position.y,
                                                  position.z));
  }
  CDummyPool &dummies = CPools::GetDummyPool();
  for (int32 i = 0; i < dummies.GetSize(); i++) {
    CDummy *pDummy = dummies.GetSlot(i);
    if (pDummy == nullptr || pDummy->GetIplIndex() != 0)
      continue;
    const CVector &position = pDummy->GetPosition();
    tables.runDummies.Set(
        i, SaveIdentity::Make(tables.runModels.Name(pDummy->GetModelIndex()),
                              position.x, position.y, position.z));
  }
}

} // namespace

namespace SaveTranslation {

bool Active() { return testTables || PS2AssetsInUse(); }

bool UseTestTables(const char *pPcText, size_t pcSize, const char *pRunText,
                   size_t runSize) {
  SaveTranslationTables run;
  if (!tables.LoadPcMap(pPcText, pcSize, nullptr) ||
      !run.LoadPcMap(pRunText, runSize, nullptr))
    return false;
  tables.runModels = run.pcModels;
  tables.runIpls = run.pcIpls;
  tablesLoaded = pcMapLoaded = testTables = true;
  return true;
}

void BeginSave() {
  record.Clear();
  stamp = 0;
  skippedCount = 0;
  if (!Active())
    return;
  LoadTables();
  ReadRunWorld();
}

void Stamp(const void *pSimpleVariables, size_t size) {
  stamp = SaveExtension::Crc32(pSimpleVariables, size);
}

std::vector<uint8_t> EndSave() {
  if (!Active())
    return std::vector<uint8_t>();
  if (skippedCount)
    PortLogInfo("saves: %d of the PS2 map's entries have no equal in PC's: "
                "PC's form leaves them out, the record at the save's end keeps "
                "them (#5949)\n",
                skippedCount);
  return record.Encode(stamp);
}

void BeginLoad(const char *pFilename, size_t simpleVariablesSize) {
  loaded.Clear();
  skippedCount = 0;
  if (!Active())
    return;
  LoadTables();
  ReadRunWorld();
  // the whole file: its SIMPLE_VARIABLES structure (after the first tag) for
  // the stamp, its end for the record
  s_native file = CFileMgr::OpenFile(pFilename, "rb");
  if (file <= 0)
    return;
  const int32 fileSize = CFileMgr::GetTotalSize(file);
  const int32 maxFileSize = 16 * 1024 * 1024;
  if (fileSize <= 0 || fileSize > maxFileSize) {
    CFileMgr::CloseFile(file);
    return;
  }
  std::vector<uint8_t> data((size_t)fileSize);
  bool read = !data.empty() &&
              CFileMgr::Read(file, (char *)data.data(), (int32)data.size()) ==
                  (int32)data.size();
  CFileMgr::CloseFile(file);
  const size_t tag = 5; // "BLOCK"
  if (!read || data.size() < tag + simpleVariablesSize)
    return;
  uint32_t fileStamp =
      SaveExtension::Crc32(data.data() + tag, simpleVariablesSize);
  if (loaded.Decode(data.data(), data.size(), fileStamp))
    PortLogInfo("saves: the save's record of the PS2 map has %d entries "
                "(#5949)\n",
                (int)loaded.Entries().size());
}

void EndLoad() {
  if (Active() && skippedCount)
    PortLogInfo("saves: %d of the save's entries have no equal in the PS2's "
                "map and were skipped (#5949)\n",
                skippedCount);
  loaded.Clear();
}

int32 ModelToPc(int32 index) {
  return Active() ? tables.ModelToPc(index) : index;
}
int32 ModelFromPc(int32 index) {
  return Active() ? tables.ModelFromPc(index) : index;
}
int32 IplToPc(int32 index) { return Active() ? tables.IplToPc(index) : index; }
int32 IplFromPc(int32 index) {
  return Active() ? tables.IplFromPc(index) : index;
}
int32 BuildingToPc(int32 index) {
  return Active() ? tables.BuildingToPc(index) : index;
}
int32 BuildingFromPc(int32 index) {
  return Active() ? tables.BuildingFromPc(index) : index;
}
int32 DummyToPc(int32 index) {
  return Active() ? tables.DummyToPc(index) : index;
}
int32 DummyFromPc(int32 index) {
  return Active() ? tables.DummyFromPc(index) : index;
}

namespace {

int32 Resource(int32 index, bool toPc) {
  if (!Active())
    return index;
  if (index >= 0 && index < RESOURCE_ID_TXD) {
    int32 model = toPc ? tables.ModelToPc(index) : tables.ModelFromPc(index);
    return model < 0 ? -1 : model;
  }
  if (index >= RESOURCE_ID_IPL && index < RESOURCE_ID_DAT) {
    int32 slot = toPc ? tables.IplToPc(index - RESOURCE_ID_IPL)
                      : tables.IplFromPc(index - RESOURCE_ID_IPL);
    return slot < 0 || slot >= RESOURCE_ID_DAT - RESOURCE_ID_IPL
               ? -1
               : RESOURCE_ID_IPL + slot;
  }
  if ((index >= RESOURCE_ID_TXD && index < RESOURCE_ID_IPL) ||
      (index >= RESOURCE_ID_IFP && index < RESOURCE_ID_RRR))
    return -1;
  return index;
}

} // namespace

int32 ResourceToPc(int32 index) { return Resource(index, true); }
int32 ResourceFromPc(int32 index) { return Resource(index, false); }

void Keep(uint8 block, uint8 kind, int32 slot, const void *pData, size_t size) {
  record.Add(block, kind, slot, pData, size);
}

const SaveExtensionEntry *Kept(uint8 block, uint8 kind, int32 slot) {
  return loaded.Find(block, kind, slot);
}

const std::vector<SaveExtensionEntry> &AllKept() { return loaded.Entries(); }

void Skipped(const char *pWhat, int32 value) {
  if (skippedCount++ < 20)
    PortLogInfo("saves: %s %d has no equal in the other set's map, left out "
                "(#5949)\n",
                pWhat, (int)value);
}

} // namespace SaveTranslation
