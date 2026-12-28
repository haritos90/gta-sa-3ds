#pragma once

#include "../Core/dma.h"
#include "SaveTranslationCore.h"

#include <stddef.h>
#include <vector>

// #5949: the save translation layer, the game's side (SaveTranslationCore.h
// has the tables and the record). A save is always PC's form on disk. With the
// PS2 asset set in use (PS2Assets.h), what the save holds of the map is turned
// into PC's as it's written and back as it's read:
// - a model id by the model's name (PC's from assets' data\pc-map.txt, the
//   running game's from its own IDEs);
// - an IPL slot by its name;
// - a building or a dummy of the text IPLs by its model and position.
// Whatever has no equal in PC's map is left out of PC's form, said in the log,
// and kept in the extension record at the end of the save's padding, which only
// a game with the PS2 set reads (and only while it still fits the save). With
// PC's files, nothing changes: every function gives back what it's given.
namespace SaveTranslation {

// whether saves are translated (the PS2 asset set in use)
bool Active();

// the save round trip's test with no game files (SaveRoundTrip.cpp,
// tools/save-roundtrip.py codec --ps2): translation on, with PC's side from
// pc-map.txt's text and the running game's from tests/saves/ps2-map.txt's (the
// same format); false if either has no model
bool UseTestTables(const char *pPcText, size_t pcSize, const char *pRunText,
                   size_t runSize);

// GenericSave's: before the blocks (the record emptied, the running game's
// tables made), the SIMPLE_VARIABLES structure written (the record's stamp),
// and after the blocks (the record to write at the end of the padding; empty
// with PC's files)
void BeginSave();
void Stamp(const void *pSimpleVariables, size_t size);
std::vector<uint8_t> EndSave();

// GenericLoad's: before the blocks, with the save's file and the size of its
// SIMPLE_VARIABLES structure (the record read, if the save has one that fits
// it), and after them
void BeginLoad(const char *pFilename, size_t simpleVariablesSize);
void EndLoad();

// the running game's ids and indices as PC's (ToPc) and back (FromPc); -1 when
// the other set has no equal. Identity with PC's files
int32 ModelToPc(int32 index);
int32 ModelFromPc(int32 index);
int32 IplToPc(int32 index);
int32 IplFromPc(int32 index);
int32 BuildingToPc(int32 index);
int32 BuildingFromPc(int32 index);
int32 DummyToPc(int32 index);
int32 DummyFromPc(int32 index);
// a streaming resource (CStreaming's index): models and IPLs as above; the
// other kinds that both sets number alike (nodes, car recordings, the
// script's) as they are; texture dictionaries, collision files and animation
// blocks, which the sets number by their images, have no equal
int32 ResourceToPc(int32 index);
int32 ResourceFromPc(int32 index);

// the record: a value of the running game's, kept for a game with the PS2 set
void Keep(uint8 block, uint8 kind, int32 slot, const void *pData, size_t size);
// what the save's record kept (BeginLoad), or nullptr
const SaveExtensionEntry *Kept(uint8 block, uint8 kind, int32 slot);
const std::vector<SaveExtensionEntry> &AllKept();

// the log's line for something left out of a save or skipped in a load
void Skipped(const char *pWhat, int32 value);

} // namespace SaveTranslation
