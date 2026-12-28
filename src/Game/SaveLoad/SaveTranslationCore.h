#pragma once

// #5949: the save translation layer's tables and its extension record, with
// nothing of the game in them, so that the tests can run them on their own
// (port/linux/tests/save_translation.cpp). SaveTranslation.h is the game's
// side.
//
// A save is always PC's form on disk. With the PS2 asset set, the running
// game's models, IPL slots and static buildings are the PS2's: each is turned
// into PC's by its identity (a model by its name; a building or a dummy of the
// text IPLs by its model's name and position) and back. What PC's data has no
// equal for is left out of PC's form and kept in the extension record, which is
// written in the save's padding and read back only by a game with the PS2 set.

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <unordered_map>
#include <vector>

// a name known by its index in one of the two sets (PC's or the running
// game's): a model's (by id) or an IPL slot's (by slot); names compared in
// upper case, as CKeyGen's keys are
class SaveNameTable {
public:
  void Clear();
  void Set(int32_t index, const std::string &name);
  // the index of a name, or -1
  int32_t Find(const std::string &name) const;
  // the name at an index, or ""
  const std::string &Name(int32_t index) const;
  size_t Size() const { return names.size(); }

private:
  std::vector<std::string> names;
  std::unordered_map<std::string, int32_t> indices;
};

// a building or a dummy of the text IPLs: its model's name and its position in
// 1/8 m (the text IPLs' positions, which both sets write with the same digits)
struct SaveIdentity {
  std::string model;
  int32_t x, y, z;

  static SaveIdentity Make(const std::string &model, float x, float y, float z);
  std::string Key() const;
};

// the identities of a pool's static entities, by pool index
class SaveIdentityTable {
public:
  void Clear();
  void Set(int32_t index, const SaveIdentity &identity);
  // the index of an identity, or -1; a position up to 1/2 m off is taken
  // when there's no exact one, the nearest of the same model
  int32_t Find(const SaveIdentity &identity) const;
  // false when the index has no static entity
  bool Get(int32_t index, SaveIdentity *pIdentity) const;
  size_t Size() const { return valid.size(); }

private:
  std::vector<SaveIdentity> identities;
  std::vector<bool> valid;
  std::unordered_map<std::string, int32_t> exact;
  std::unordered_multimap<std::string, int32_t> byModel;
};

// both sets' tables: PC's (pc*) and the running game's (run*)
struct SaveTranslationTables {
  SaveNameTable pcModels, runModels;
  SaveNameTable pcIpls, runIpls;
  SaveIdentityTable pcBuildings, runBuildings;
  SaveIdentityTable pcDummies, runDummies;

  // the running game's index of something saved in PC's form, and back; -1
  // when the other set has no equal
  int32_t ModelToPc(int32_t index) const;
  int32_t ModelFromPc(int32_t index) const;
  int32_t IplToPc(int32_t index) const;
  int32_t IplFromPc(int32_t index) const;
  int32_t BuildingToPc(int32_t index) const;
  int32_t BuildingFromPc(int32_t index) const;
  int32_t DummyToPc(int32_t index) const;
  int32_t DummyFromPc(int32_t index) const;

  // PC's side from assets/data/pc-map.txt (tools/ps2-tables.py: its model,
  // ipl, building and dummy lines); each model's draw distance, by its name in
  // upper case, into pDistances when given. False when it has no model
  bool LoadPcMap(const char *pText, size_t size,
                 std::unordered_map<std::string, float> *pDistances);
};

// the extension record: the running game's values that PC's form left out, by
// block, kind and slot
struct SaveExtensionEntry {
  uint8_t block;
  uint8_t kind;
  int32_t slot;
  std::vector<uint8_t> data;
};

class SaveExtension {
public:
  // its kinds (the blocks' own)
  enum Kind : uint8_t {
    OBJECT = 1,    // POOLS: an object (pool index, model, CObjectSaveStructure)
    PICKUP = 2,    // PICKUPS: a pickup's CPickupSerialize
    BRAIN = 3,     // SCRIPTS: an object brain's model (int16)
    SWAP = 4,      // SCRIPTS: a building swap (type, index, new, old: int32s)
    INVISIBLE = 5, // SCRIPTS: an invisibility setting (type, index: int32s)
    STREAMING = 6, // STREAMING: a resource's flags (uint8)
    IPL = 7,       // IPLS: a slot's loaded flag (uint8)
  };

  void Clear();
  void Add(uint8_t block, uint8_t kind, int32_t slot, const void *pData,
           size_t size);
  const SaveExtensionEntry *Find(uint8_t block, uint8_t kind,
                                 int32_t slot) const;
  const std::vector<SaveExtensionEntry> &Entries() const { return entries; }
  bool Empty() const { return entries.empty(); }

  // the record as it's written at the end of the save's padding: the entries,
  // then the trailer (the entries' size, the CRC-32 of the save's first block,
  // the tag), which ends right before the save's checksum. stamp is the CRC-32
  // of the save's SIMPLE_VARIABLES structure (with the time of the save), so a
  // save written again by any other build (PC's, main's) leaves a record that
  // no longer fits it, which is then ignored
  std::vector<uint8_t> Encode(uint32_t stamp) const;
  // the record at the end of pFile (size bytes, the checksum's 4 last), if
  // there's one and it fits stamp; false (and no entries) otherwise
  bool Decode(const uint8_t *pFile, size_t size, uint32_t stamp);

  static uint32_t Crc32(const void *pData, size_t size);

private:
  std::vector<SaveExtensionEntry> entries;
};

// the tag at the record's end
#define SAVE_EXTENSION_TAG "PS2X"
// its trailer: the entries' size, the stamp, the tag
#define SAVE_EXTENSION_TRAILER_SIZE 12
