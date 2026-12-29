#include "SaveTranslationCore.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// #5949: the save translation layer's tables and extension record
// (SaveTranslationCore.h).

namespace {

std::string Upper(const std::string &name) {
  std::string upper = name;
  for (char &c : upper)
    if (c >= 'a' && c <= 'z')
      c = (char)(c - 'a' + 'A');
  return upper;
}

void Put32(std::vector<uint8_t> &out, uint32_t value) {
  for (int i = 0; i < 4; i++)
    out.push_back((uint8_t)(value >> (i * 8)));
}

uint32_t Get32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}

const std::string kNoName;
const int32_t kMaxTableIndex = 65536;

} // namespace

void SaveNameTable::Clear() {
  names.clear();
  indices.clear();
}

void SaveNameTable::Set(int32_t index, const std::string &name) {
  if (index < 0 || index >= kMaxTableIndex || name.empty())
    return;
  if ((size_t)index >= names.size())
    names.resize((size_t)index + 1);
  names[(size_t)index] = Upper(name);
  // the first index a name has is kept (a name listed twice is an error of the
  // data: the game's GetModelInfo finds the first too)
  indices.emplace(names[(size_t)index], index);
}

int32_t SaveNameTable::Find(const std::string &name) const {
  auto found = indices.find(Upper(name));
  return found == indices.end() ? -1 : found->second;
}

const std::string &SaveNameTable::Name(int32_t index) const {
  if (index < 0 || (size_t)index >= names.size())
    return kNoName;
  return names[(size_t)index];
}

SaveIdentity SaveIdentity::Make(const std::string &model, float x, float y,
                                float z) {
  SaveIdentity identity;
  identity.model = Upper(model);
  identity.x = (int32_t)lroundf(x * 8.0f);
  identity.y = (int32_t)lroundf(y * 8.0f);
  identity.z = (int32_t)lroundf(z * 8.0f);
  return identity;
}

std::string SaveIdentity::Key() const {
  return model + ":" + std::to_string(x) + ":" + std::to_string(y) + ":" +
         std::to_string(z);
}

void SaveIdentityTable::Clear() {
  identities.clear();
  valid.clear();
  exact.clear();
  byModel.clear();
}

void SaveIdentityTable::Set(int32_t index, const SaveIdentity &identity) {
  if (index < 0 || index >= kMaxTableIndex)
    return;
  if ((size_t)index >= identities.size()) {
    identities.resize((size_t)index + 1);
    valid.resize((size_t)index + 1, false);
  }
  identities[(size_t)index] = identity;
  valid[(size_t)index] = true;
  exact.emplace(identity.Key(), index);
  byModel.emplace(identity.model, index);
}

int32_t SaveIdentityTable::Find(const SaveIdentity &identity) const {
  auto found = exact.find(identity.Key());
  if (found != exact.end())
    return found->second;
  // the nearest of the same model, up to 1/2 m (4 eighths) off on each axis
  int32_t best = -1;
  int64_t bestDistance = 0;
  auto range = byModel.equal_range(identity.model);
  for (auto it = range.first; it != range.second; ++it) {
    const SaveIdentity &other = identities[(size_t)it->second];
    int64_t dx = other.x - identity.x, dy = other.y - identity.y,
            dz = other.z - identity.z;
    if (llabs(dx) > 4 || llabs(dy) > 4 || llabs(dz) > 4)
      continue;
    int64_t distance = dx * dx + dy * dy + dz * dz;
    if (best < 0 || distance < bestDistance) {
      best = it->second;
      bestDistance = distance;
    }
  }
  return best;
}

bool SaveIdentityTable::Get(int32_t index, SaveIdentity *pIdentity) const {
  if (index < 0 || (size_t)index >= valid.size() || !valid[(size_t)index])
    return false;
  *pIdentity = identities[(size_t)index];
  return true;
}

namespace {

int32_t ByName(const SaveNameTable &from, const SaveNameTable &to,
               int32_t index) {
  const std::string &name = from.Name(index);
  return name.empty() ? -1 : to.Find(name);
}

int32_t ByIdentity(const SaveIdentityTable &from, const SaveIdentityTable &to,
                   int32_t index) {
  SaveIdentity identity;
  return from.Get(index, &identity) ? to.Find(identity) : -1;
}

} // namespace

// a model id neither set names (none, or a number the game makes no model of)
// is left as it is
int32_t SaveTranslationTables::ModelToPc(int32_t index) const {
  return runModels.Name(index).empty() ? index
                                       : ByName(runModels, pcModels, index);
}
int32_t SaveTranslationTables::ModelFromPc(int32_t index) const {
  return pcModels.Name(index).empty() ? index
                                      : ByName(pcModels, runModels, index);
}
int32_t SaveTranslationTables::IplToPc(int32_t index) const {
  return ByName(runIpls, pcIpls, index);
}
int32_t SaveTranslationTables::IplFromPc(int32_t index) const {
  return ByName(pcIpls, runIpls, index);
}
int32_t SaveTranslationTables::BuildingToPc(int32_t index) const {
  return ByIdentity(runBuildings, pcBuildings, index);
}
int32_t SaveTranslationTables::BuildingFromPc(int32_t index) const {
  return ByIdentity(pcBuildings, runBuildings, index);
}
int32_t SaveTranslationTables::DummyToPc(int32_t index) const {
  return ByIdentity(runDummies, pcDummies, index);
}
int32_t SaveTranslationTables::DummyFromPc(int32_t index) const {
  return ByIdentity(pcDummies, runDummies, index);
}

bool SaveTranslationTables::LoadPcMap(
    const char *pText, size_t size,
    std::unordered_map<std::string, float> *pDistances) {
  pcModels.Clear();
  pcIpls.Clear();
  pcBuildings.Clear();
  pcDummies.Clear();
  size_t models = 0;
  const char *p = pText, *end = pText + size;
  while (p < end) {
    const char *eol = (const char *)memchr(p, '\n', (size_t)(end - p));
    if (eol == nullptr)
      eol = end;
    std::string line(p, (size_t)(eol - p));
    p = eol + 1;
    char kind[16], name[64], a[32];
    int index;
    float x, y, z;
    if (line.empty() || line[0] == '#')
      continue;
    if (sscanf(line.c_str(), "%15s %d %63s", kind, &index, name) != 3)
      continue;
    if (!strcmp(kind, "model")) {
      pcModels.Set(index, name);
      models++;
      if (pDistances && sscanf(line.c_str(), "%*s %*d %*s %31s", a) == 1 &&
          strcmp(a, "-") != 0)
        (*pDistances)[pcModels.Name(index)] = (float)atof(a);
    } else if (!strcmp(kind, "ipl")) {
      pcIpls.Set(index, name);
    } else if ((!strcmp(kind, "building") || !strcmp(kind, "dummy")) &&
               sscanf(line.c_str(), "%*s %*d %*s %f %f %f", &x, &y, &z) == 3) {
      (kind[0] == 'b' ? pcBuildings : pcDummies)
          .Set(index, SaveIdentity::Make(name, x, y, z));
    }
  }
  return models != 0;
}

void SaveExtension::Clear() { entries.clear(); }

void SaveExtension::Add(uint8_t block, uint8_t kind, int32_t slot,
                        const void *pData, size_t size) {
  SaveExtensionEntry entry;
  entry.block = block;
  entry.kind = kind;
  entry.slot = slot;
  entry.data.assign((const uint8_t *)pData, (const uint8_t *)pData + size);
  entries.push_back(entry);
}

const SaveExtensionEntry *SaveExtension::Find(uint8_t block, uint8_t kind,
                                              int32_t slot) const {
  for (const SaveExtensionEntry &entry : entries)
    if (entry.block == block && entry.kind == kind && entry.slot == slot)
      return &entry;
  return nullptr;
}

// an entry: block, kind, a 16-bit size, the slot, the data
std::vector<uint8_t> SaveExtension::Encode(uint32_t stamp) const {
  std::vector<uint8_t> out;
  for (const SaveExtensionEntry &entry : entries) {
    if (entry.data.size() > 0xffff)
      continue;
    out.push_back(entry.block);
    out.push_back(entry.kind);
    out.push_back((uint8_t)entry.data.size());
    out.push_back((uint8_t)(entry.data.size() >> 8));
    Put32(out, (uint32_t)entry.slot);
    out.insert(out.end(), entry.data.begin(), entry.data.end());
  }
  uint32_t size = (uint32_t)out.size();
  Put32(out, size);
  Put32(out, stamp);
  const char tag[] = SAVE_EXTENSION_TAG;
  out.insert(out.end(), tag, tag + 4);
  return out;
}

bool SaveExtension::Decode(const uint8_t *pFile, size_t size, uint32_t stamp) {
  entries.clear();
  // the trailer ends where the checksum starts
  if (pFile == nullptr || size < 4 + SAVE_EXTENSION_TRAILER_SIZE)
    return false;
  const uint8_t *pTrailer = pFile + size - 4 - SAVE_EXTENSION_TRAILER_SIZE;
  if (memcmp(pTrailer + 8, SAVE_EXTENSION_TAG, 4) != 0 ||
      Get32(pTrailer + 4) != stamp)
    return false;
  uint32_t length = Get32(pTrailer);
  if (length > (size_t)(pTrailer - pFile))
    return false;
  const uint8_t *p = pTrailer - length;
  while (p < pTrailer) {
    if (pTrailer - p < 8) {
      entries.clear();
      return false;
    }
    SaveExtensionEntry entry;
    entry.block = p[0];
    entry.kind = p[1];
    size_t dataSize = (size_t)p[2] | (size_t)p[3] << 8;
    entry.slot = (int32_t)Get32(p + 4);
    p += 8;
    if ((size_t)(pTrailer - p) < dataSize) {
      entries.clear();
      return false;
    }
    entry.data.assign(p, p + dataSize);
    p += dataSize;
    entries.push_back(entry);
  }
  return true;
}

uint32_t SaveExtension::Crc32(const void *pData, size_t size) {
  uint32_t crc = 0xffffffffu;
  const uint8_t *p = (const uint8_t *)pData;
  for (size_t i = 0; i < size; i++) {
    crc ^= p[i];
    for (int bit = 0; bit < 8; bit++)
      crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
