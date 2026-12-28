#include "PS2Assets.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../SaveLoad/SaveTranslationCore.h"
#include "../skeleton/platform.h" // psFatalErrorMessage
#include "FileMgr.h"
#include "PS2Disc.h"
#include "PS2DiscFiles.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>
#include <vector>
#ifndef _WIN32
#include <dirent.h>
#endif

// #5949: the PS2 asset set (PS2Assets.h).

namespace {

bool decided = false;
bool inUse = false;
std::string pcMap;
bool pcMapRead = false;

// the map's folder, whose files are the PS2's but for kKeptMapFiles
const char kMapFolder[] = "DATA\\MAPS\\";
// the map's files kept as PC's (their names, any folder): the occlusion, the
// tunnels and the audio zones. seabed.ipl is read as it is (the PS2's and PC's
// instances are the same) with the PS2's eight time cycle boxes left out
const char *const kKeptMapFiles[] = {
    "OCCLUSF.IPL", "OCCLUVEG.IPL", "OCCLULA.IPL",  "OCCLUINT.IPL",
    "OCCLU.IPL",   "TUNNELS.IPL",  "AUDIOZON.IPL", "SEABED.IPL",
};

// a name in upper case with backslashes, without the spaces gta.dat's lines
// end with (LoadLine's)
std::string Upper(const char *pText) {
  std::string text = pText;
  while (!text.empty() && text[text.size() - 1] == ' ')
    text.erase(text.size() - 1);
  for (char &c : text) {
    if (c >= 'a' && c <= 'z')
      c = (char)(c - 'a' + 'A');
    if (c == '/')
      c = '\\';
  }
  return text;
}

const char *BaseName(const char *pName) {
  const char *pBase = pName + strlen(pName);
  while (pBase > pName && pBase[-1] != '\\' && pBase[-1] != '/')
    pBase--;
  return pBase;
}

bool IsKept(const char *pName) {
  std::string base = Upper(BaseName(pName));
  for (const char *pKept : kKeptMapFiles)
    if (base == pKept)
      return true;
  return false;
}

bool IsMapFile(const char *pName) {
  return Upper(pName).compare(0, sizeof(kMapFolder) - 1, kMapFolder) == 0 &&
         !IsKept(pName);
}

// the files a game path may be: on a case-sensitive file system a folder can
// hold PC's LAn.IDE beside the disc's LAN.IDE, and each is a candidate
std::vector<std::string> Candidates(const char *pPath) {
  char buffer[1024];
  std::string full = PS2DiscGamePath(pPath, buffer, sizeof(buffer));
  std::vector<std::string> found;
#ifdef _WIN32
  found.push_back(full);
#else
  for (char &c : full)
    if (c == '\\')
      c = '/';
  // each folder of the path matched in any case, then every name of the last
  // folder that's the file's in any case
  std::string folder = !full.empty() && full[0] == '/' ? "/" : "";
  size_t start = folder.size();
  std::vector<std::string> parts;
  for (size_t i = start; i <= full.size(); i++) {
    if (i == full.size() || full[i] == '/') {
      if (i > start)
        parts.push_back(full.substr(start, i - start));
      start = i + 1;
    }
  }
  // every folder of the path in any case (a copy of the disc's DATA\MAPS\LA
  // beside PC's data\maps\LA makes two), then every name in them that's the
  // file's in any case
  std::vector<std::string> folders(1, folder);
  for (size_t p = 0; p < parts.size(); p++) {
    std::string wanted = Upper(parts[p].c_str());
    std::vector<std::string> next;
    for (const std::string &in : folders) {
      DIR *dir = opendir(in.empty() ? "." : in.c_str());
      if (dir == nullptr)
        continue;
      struct dirent *entry;
      while ((entry = readdir(dir)) != nullptr) {
        if (Upper(entry->d_name) != wanted)
          continue;
        if (p + 1 == parts.size())
          found.push_back(in + entry->d_name);
        else
          next.push_back(in + entry->d_name + "/");
      }
      closedir(dir);
    }
    folders = next;
  }
#endif
  return found;
}

// whether one of a path's candidates is the disc's file; the one taken
bool FindDiscFile(const PS2DiscFile &file, std::string *pTaken) {
  for (const std::string &candidate : Candidates(file.pPath)) {
    uint8_t digest[20];
    if (PS2DiscFileSha1(candidate.c_str(), digest) &&
        memcmp(digest, file.sha1, sizeof(digest)) == 0) {
      *pTaken = candidate;
      return true;
    }
  }
  return false;
}

void Stop(const std::string &why) {
  PortLogError("PS2 files: %s (#5949)\n", why.c_str());
  psFatalErrorMessage(why.c_str());
}

void Decide() {
  if (decided)
    return;
  decided = true;

  char buffer[1024];
  bool gtaIntIsPs2 = PS2DiscImageIs(
      PS2DiscGamePath("MODELS\\GTA_INT.IMG", buffer, sizeof(buffer)),
      PS2DISC_GTA_INT_SIZE, PS2DISC_GTA_INT_ENTRIES, kPS2DiscGtaIntSha1);

  if (!PS2DiscIsReady()) {
    // PC's map: none of its files may be the disc's alone, whose ids would
    // name other models in PC's gta3.img
    std::string ps2Files;
    if (gtaIntIsPs2)
      ps2Files += " models\\gta_int.img";
    for (const PS2DiscFile &file : kPS2DiscFiles) {
      std::string taken;
      if (file.differsFromPc && !file.keptAsPc &&
          Candidates(file.pPath).size() == 1 && FindDiscFile(file, &taken))
        ps2Files += std::string(" ") + file.pPath;
    }
    if (!ps2Files.empty())
      Stop(
          "models\\gta3.img is PC's, but these are the PS2 disc's:" + ps2Files +
          ". Copy the PS2's gta3.img too, or put PC's files back "
          "(docs/ps2-files.md)");
    return;
  }

  // the PS2's map: all of it
  std::string missing;
  int count = 0;
  if (!gtaIntIsPs2) {
    missing += " models\\gta_int.img";
    count++;
  }
  for (const PS2DiscFile &file : kPS2DiscFiles) {
    std::string taken;
    if (FindDiscFile(file, &taken)) {
      if (file.keptAsPc && file.differsFromPc)
        PortLogWarn("PS2 files: %s is the PS2 disc's, where the PS2 asset "
                    "set keeps PC's (docs/ps2-files.md, #5949)\n",
                    file.pPath);
      else if (!file.keptAsPc)
        PS2DiscChoose(file.pPath, taken.c_str());
    } else if (!file.keptAsPc) {
      if (count++ < 8)
        missing += std::string(" ") + file.pPath;
    }
  }
  if (count != 0) {
    char more[64] = "";
    if (count > 8)
      snprintf(more, sizeof(more), " and %d more", count - 8);
    Stop("models\\gta3.img is the PS2 disc's, but these aren't:" + missing +
         more +
         ". Copy them from your disc too, or put PC's gta3.img back "
         "(docs/ps2-files.md)");
    return;
  }
  inUse = true;
  PortLogInfo("PS2 assets: the PS2 disc's map, models and textures, PC's "
              "script and texts (#5949)\n");
}

} // namespace

bool PS2AssetsInUse() {
  Decide();
  return inUse;
}

const char *PS2AssetsName(const char *pName, char *pBuffer, size_t size) {
  if (pName == nullptr || !PS2AssetsInUse() || !IsMapFile(pName))
    return pName;
  snprintf(pBuffer, size, "%s%s", PS2DISC_PREFIX, pName);
  return pBuffer;
}

bool PS2AssetsSkipTimeCycleBoxes(const char *pFilename) {
  return PS2AssetsInUse() && Upper(BaseName(pFilename)) == "SEABED.IPL";
}

const char *PS2AssetsPcMap(size_t *pSize) {
  if (!pcMapRead) {
    pcMapRead = true;
    char buffer[1024];
    // through CFileMgr, whose fopen is the port's (PS2Disc.cpp)
    s_native file = CFileMgr::OpenFile(
        PS2DiscGamePath("DATA\\PC-MAP.TXT", buffer, sizeof(buffer)), "rb");
    if (file > 0) {
      static char block[16384];
      for (;;) {
        int32 got = CFileMgr::Read(file, block, sizeof(block));
        if (got <= 0)
          break;
        pcMap.append(block, (size_t)got);
        if (got < (int32)sizeof(block))
          break;
      }
      CFileMgr::CloseFile(file);
    }
  }
  *pSize = pcMap.size();
  return pcMap.c_str();
}

void PS2AssetsApplyPcDrawDistances() {
  if (!PS2AssetsInUse())
    return;
  size_t size;
  const char *pText = PS2AssetsPcMap(&size);
  SaveTranslationTables tables;
  std::unordered_map<std::string, float> distances;
  if (!tables.LoadPcMap(pText, size, &distances)) {
    PortLogWarn("PS2 assets: no data\\pc-map.txt in the game's folder: the "
                "PS2's draw distances are kept (#5949)\n");
    return;
  }
  int raised = 0;
  for (const auto &entry : distances) {
    int32 index;
    CBaseModelInfo *pModelInfo =
        CModelInfo::GetModelInfo(entry.first.c_str(), &index);
    if (pModelInfo != nullptr &&
        pModelInfo->GetLodDistanceUnscaled() < entry.second) {
      pModelInfo->SetLodDistance(entry.second);
      raised++;
    }
  }
  PortLogInfo("PS2 assets: %d of the PS2's models take PC's longer draw "
              "distance (#5949)\n",
              raised);
}
