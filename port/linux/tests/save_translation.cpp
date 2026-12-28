// #5949: the save translation layer's tables and extension record
// (src/Game/SaveLoad/SaveTranslationCore.h), with no game files: models and
// IPL slots by name, static buildings by model and position, the round trip
// of each, what has no equal, and the extension record written in a save's
// padding and read back only when it fits the save.
#include "SaveLoad/SaveTranslationCore.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

int main() {
  SaveTranslationTables t;
  // the same names at other ids (as the PS2's Light_box1 is 15022 and PC's
  // 18102), one name each set's only, and the vehicles' ids that both share
  t.pcModels.Set(18102, "Light_box1");
  t.runModels.Set(15022, "LIGHT_BOX1");
  t.pcModels.Set(17971, "hub_grnd_alpha"); // PC's only
  t.runModels.Set(6770, "lae2_ps2only");   // the PS2's only
  t.pcModels.Set(409, "stretch");
  t.runModels.Set(409, "stretch");

  CHECK(t.ModelToPc(15022) == 18102);
  CHECK(t.ModelFromPc(18102) == 15022);
  CHECK(t.ModelToPc(409) == 409 && t.ModelFromPc(409) == 409);
  CHECK(t.ModelToPc(6770) == -1);    // left out of PC's form
  CHECK(t.ModelFromPc(17971) == -1); // skipped in a PS2 game
  // a number neither set names is left as it is
  CHECK(t.ModelToPc(-1) == -1 && t.ModelToPc(99999) == 99999);
  // every name both have goes there and back
  CHECK(t.ModelFromPc(t.ModelToPc(15022)) == 15022);

  t.pcIpls.Set(0, "generic");
  t.pcIpls.Set(5, "lae2_stream0");
  t.runIpls.Set(0, "generic");
  t.runIpls.Set(9, "LAE2_STREAM0");
  t.runIpls.Set(10, "lae2_stream7"); // the PS2's split
  CHECK(t.IplToPc(9) == 5 && t.IplFromPc(5) == 9);
  CHECK(t.IplToPc(10) == -1);

  // a static building at the same place in both, another 0.3 m off in the
  // PS2's text, one only PC has
  t.pcBuildings.Set(100, SaveIdentity::Make("Hubhole1_SFSe", -2049.1714f,
                                            250.3193f, 34.4770f));
  t.runBuildings.Set(87, SaveIdentity::Make("HUBHOLE1_SFSE", -2049.1714f,
                                            250.3193f, 34.4770f));
  t.pcBuildings.Set(101, SaveIdentity::Make("grove1", 10.0f, 20.0f, 3.0f));
  t.runBuildings.Set(88, SaveIdentity::Make("grove1", 10.3f, 20.0f, 3.0f));
  t.pcBuildings.Set(102, SaveIdentity::Make("pconly", 1.0f, 2.0f, 3.0f));
  t.runBuildings.Set(89, SaveIdentity::Make("grove1", 50.0f, 20.0f, 3.0f));
  CHECK(t.BuildingToPc(87) == 100 && t.BuildingFromPc(100) == 87);
  CHECK(t.BuildingToPc(88) == 101 && t.BuildingFromPc(101) == 88);
  CHECK(t.BuildingFromPc(102) == -1);
  CHECK(t.BuildingToPc(89) == -1); // the same model, too far
  CHECK(t.BuildingToPc(5) == -1);  // no static building there

  // the extension record at the end of a save's padding
  SaveExtension extension;
  const int16_t model = 6770;
  const uint8_t flags = 0x12;
  extension.Add(1, SaveExtension::BRAIN, 3, &model, sizeof(model));
  extension.Add(18, SaveExtension::STREAMING, 21000, &flags, sizeof(flags));
  std::vector<uint8_t> record = extension.Encode(0x12345678u);

  std::vector<uint8_t> file(0x31800, 0xcd);
  memcpy(&file[file.size() - 4 - record.size()], record.data(), record.size());
  SaveExtension read;
  CHECK(read.Decode(file.data(), file.size(), 0x12345678u));
  CHECK(read.Entries().size() == 2);
  const SaveExtensionEntry *pBrain = read.Find(1, SaveExtension::BRAIN, 3);
  CHECK(pBrain != nullptr && pBrain->data.size() == sizeof(model) &&
        memcmp(pBrain->data.data(), &model, sizeof(model)) == 0);
  const SaveExtensionEntry *pFlags =
      read.Find(18, SaveExtension::STREAMING, 21000);
  CHECK(pFlags != nullptr && pFlags->data.size() == 1 &&
        pFlags->data[0] == flags);
  CHECK(read.Find(1, SaveExtension::BRAIN, 4) == nullptr);

  // a save written again by another build (another time of the save) keeps
  // the old record in its padding: it doesn't fit, and isn't read
  CHECK(!read.Decode(file.data(), file.size(), 0x12345679u));
  CHECK(read.Empty());
  // a save with none (PC's), and a broken record, have none
  std::vector<uint8_t> plain(0x31800, 0);
  CHECK(!read.Decode(plain.data(), plain.size(), 0x12345678u));
  std::vector<uint8_t> broken = file;
  broken[broken.size() - 4 - SAVE_EXTENSION_TRAILER_SIZE] = 0xff; // its size
  broken[broken.size() - 4 - SAVE_EXTENSION_TRAILER_SIZE + 1] = 0xff;
  broken[broken.size() - 4 - SAVE_EXTENSION_TRAILER_SIZE + 2] = 0xff;
  CHECK(!read.Decode(broken.data(), broken.size(), 0x12345678u));
  // an empty record is still a record
  SaveExtension empty;
  std::vector<uint8_t> emptyRecord = empty.Encode(7u);
  CHECK(emptyRecord.size() == SAVE_EXTENSION_TRAILER_SIZE);

  CHECK(SaveExtension::Crc32("123456789", 9) == 0xcbf43926u);

  if (failures)
    fprintf(stderr, "save_translation: %d failures\n", failures);
  else
    printf("save_translation: ok\n");
  return failures ? 1 : 0;
}
