// PC's stream track loader file, named after libGTASA's PC-only, code-less
// AEPCTrackLoader.cpp. Its code (4e0930-4e0e80) and .rdata (85f178-85f1cc) come
// right after AEPCBankLoader.cpp's, where that unit sorts among the folder's
// objects
// (#3751, docs/symptoms/2026-11-22-0700-*). The class keeps this tree's name,
// as PC's isn't known: Android's build has CAEMP3TrackLoader in its place.
#include "../Core/FileMgr.h"
#include "../RwStuff/MemoryMgr.h"
#include "AEDataStream.h"
#include "AETrackLoader.h"
// not in Android's, but the original's file works out Camera.h's and
// handlingMgr.h's constants at startup (84c600-84c6a0, #383): their 0.005, 3.6
// and 50 at 85f178 come right before this file's strings, after
// AEPCBankLoader.cpp's
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

// getDvdGamePath
#include "../win/osw.h"
#include <limits.h>

// The numbers left bare in this file (#4452): the file names' room past the
// pack's base name (47 and 21 characters, for the folders, the extension and
// the terminator)

CAETrackLoader::CAETrackLoader()
    : m_bInitialised(false), m_numTracks(0), m_numPacks(0),
      m_pTrackLookupTable(nullptr), m_pStreamPackTable(nullptr),
      m_bStreamsOnDvd(false), m_pDvdGamePath(nullptr) {}

CAETrackLoader::~CAETrackLoader() {
  if (m_pTrackLookupTable)
    CMemoryMgr::Free(m_pTrackLookupTable);
  if (m_pStreamPackTable)
    CMemoryMgr::Free(m_pStreamPackTable);

  if (m_pDvdGamePath)
    delete[] m_pDvdGamePath;
}

// Android's order from here (its AEMP3TrackLoader.cpp: Initialise,
// LoadStreamPackTable, LoadTrackLookupTable, GetDataStream), then PC's own two.
// cl emits them in the original's order (4e0930-4e0d20), as Initialise and
// GetDataStream wait to the end: GetDataStream's `delete stream`, the unit's
// first, holds it for CAEDataStream's scalar deleting destructor, and
// ReadTrackHeader's then doesn't (#3751). In address order, ReadTrackHeader was
// the one held, and the object asked for lstrcatA before lstrcpyA (the IAT's
// last 2 slots)
bool CAETrackLoader::Initialise() {
  if (!LoadStreamPackTable())
    return false;

  if (!LoadTrackLookupTable())
    return false;

  m_bStreamsOnDvd = false;

  char *fileName = new char[lstrlenA(m_pStreamPackTable->BaseFilename) + 47];

  lstrcpyA(fileName, "AUDIO\\STREAMS\\");
  lstrcatA(fileName, m_pStreamPackTable->BaseFilename);

  s_native hFile = CFileMgr::OpenFile(fileName, "r");

  bool bFound = false;

  if (hFile > 0) {
    m_bStreamsOnDvd = false;
    CFileMgr::CloseFile(hFile);
    bFound = true;
  } else {
    m_pDvdGamePath = getDvdGamePath();

    if (m_pDvdGamePath) {
      lstrcpyA(fileName, m_pDvdGamePath);
      lstrcatA(fileName, "AUDIO\\STREAMS\\");
      lstrcatA(fileName, m_pStreamPackTable->BaseFilename);

      hFile = CFileMgr::OpenFile(fileName, "r");

      if (hFile > 0) {
        m_bStreamsOnDvd = true;
        CFileMgr::CloseFile(hFile);
        bFound = true;
      }
    }
  }

  if (bFound) {
    delete[] fileName;

    m_bInitialised = true;

    return true;
  }

  delete[] fileName;

  return false;
}

bool CAETrackLoader::LoadStreamPackTable() {
  DWORD dwSize, dwRead = 0;
  HANDLE file =
      CreateFileA("AUDIO\\CONFIG\\STRMPAKS.DAT", GENERIC_READ, FILE_SHARE_READ,
                  nullptr, OPEN_EXISTING, 0, nullptr);

  if (file == INVALID_HANDLE_VALUE)
    return false;

  dwSize = GetFileSize(file, nullptr);
  if (dwSize == 0 || dwSize == INVALID_FILE_SIZE) {
    CloseHandle(file);
    return false;
  }

  m_pStreamPackTable =
      (tStreamPackFile *)CMemoryMgr::Malloc(dwSize, MEMORY_MAY_FAIL);
  if (!m_pStreamPackTable) {
    CloseHandle(file);
    return false;
  }

  if (!ReadFile(file, m_pStreamPackTable, dwSize, &dwRead, nullptr) ||
      dwRead != dwSize) {
    CMemoryMgr::Free(m_pStreamPackTable);
    m_pStreamPackTable = nullptr;
    CloseHandle(file);
    return false;
  }

  CloseHandle(file);

  m_numPacks = dwSize / sizeof(tStreamPackFile);

  return true;
}

bool CAETrackLoader::LoadTrackLookupTable() {
  DWORD dwRead = 0;
  HANDLE file =
      CreateFileA("AUDIO\\CONFIG\\TRAKLKUP.DAT", GENERIC_READ, FILE_SHARE_READ,
                  nullptr, OPEN_EXISTING, 0, nullptr);

  if (file == INVALID_HANDLE_VALUE)
    return false;

  DWORD dwSize = GetFileSize(file, nullptr);
  if (dwSize == 0 || dwSize == INVALID_FILE_SIZE) {
    CloseHandle(file);
    return false;
  }

  m_pTrackLookupTable =
      (tTrackLookup *)CMemoryMgr::Malloc(dwSize, MEMORY_MAY_FAIL);
  if (!m_pTrackLookupTable) {
    CloseHandle(file);
    return false;
  }

  if (!ReadFile(file, m_pTrackLookupTable, dwSize, &dwRead, nullptr) ||
      dwRead != dwSize) {
    CMemoryMgr::Free(m_pTrackLookupTable);
    m_pTrackLookupTable = nullptr;
    CloseHandle(file);
    return false;
  }

  m_numTracks = dwSize / sizeof(tTrackLookup);

  CloseHandle(file);

  return true;
}

CAEDataStream *CAETrackLoader::GetDataStream(unsigned int TrackID) {
  char *fileName;

  if (TrackID >= m_numTracks)
    return nullptr;

  if (m_pTrackLookupTable[TrackID].PackFile >= m_numPacks)
    return nullptr;

  const unsigned int fileOffset = m_pTrackLookupTable[TrackID].FileOffset;
  if (fileOffset > UINT_MAX - (unsigned int)sizeof(tTrackHeader))
    return nullptr;

#ifdef PLATFORM_3DS
  if (m_pTrackLookupTable[TrackID].NumBytes == 0u)
    return nullptr;
#endif

  unsigned int size;

  // A fix of PC's own bug (#4427). This runs on the stream thread
  // (CAEStreamThread::Service), and PC's opens the pack by a path relative to
  // the process's current folder, after a CFileMgr::SetDir("") of its own. The
  // current folder is one for the whole process (Windows' SetCurrentDirectory
  // as much as chdir), and the game's thread moves it for its own loads
  // (LOAD_MISSION_TEXT's TEXT, the decision makers' data\decision\allowed,
  // DATA, the user folder). If it moved between that SetDir and the open, the
  // open failed: the stream thread marks the track invalid, and
  // GetTrackPlayTime gives STREAM_STATUS_NO_TRACK until the next track opens. A
  // track waiting to stop then never sees STREAM_STATUS_STOPPED, and
  // CAudioEngine::PreloadCutsceneTrack, which waits for the ambience track to
  // stop (or the radio, or a cutscene track to stop or load), spun for good: a
  // mission's LOAD_CUTSCENE froze the game. The other way round, the SetDir
  // took the game's thread back to the game's folder in the middle of its load.
  // Here the pack is opened by its full path (the DVD's already is), and the
  // current folder is left alone
  if (m_bStreamsOnDvd)
    size = lstrlenA(m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile]
                        .BaseFilename) +
           lstrlenA(m_pDvdGamePath) + 21;
  else
    size = lstrlenA(m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile]
                        .BaseFilename) +
           lstrlenA(CFileMgr::GetRootDirectory()) + 21;

  fileName = new char[size];

  if (m_bStreamsOnDvd)
    lstrcpyA(fileName, m_pDvdGamePath);
  else
    lstrcpyA(fileName, CFileMgr::GetRootDirectory());
  lstrcatA(fileName, "AUDIO\\STREAMS\\");

  lstrcatA(
      fileName,
      m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile].BaseFilename);

#ifdef PLATFORM_3DS
  const unsigned int payloadOffset =
      fileOffset + (unsigned int)sizeof(tTrackHeader);
  CAEDataStream *stream = new CAEDataStream(
      TrackID, fileName, (int)payloadOffset,
      (int)m_pTrackLookupTable[TrackID].NumBytes, false);

  if (!stream->Initialise()) {
    delete stream;
    return nullptr;
  }

  // Sniff raw payload magic so encryption matches P2AD or encrypted Vorbis.
  bool isP2ad = false;
  if (m_pTrackLookupTable[TrackID].NumBytes >= 4u) {
    unsigned char magic[4];
    if (stream->FillBuffer(magic, sizeof(magic)) == sizeof(magic) &&
        magic[0] == 'P' && magic[1] == '2' && magic[2] == 'A' &&
        magic[3] == 'D') {
      isP2ad = true;
    }
    if (stream->Seek(0, FILE_BEGIN) < 0) {
      delete stream;
      return nullptr;
    }
  }
  stream->SetEncrypted(!isP2ad);
#else
  CAEDataStream *stream = new CAEDataStream(
      TrackID, fileName, fileOffset + (unsigned int)sizeof(tTrackHeader),
      m_pTrackLookupTable[TrackID].NumBytes, true);

  if (!stream->Initialise()) {
    if (stream)
      delete stream;

    stream = nullptr;
  }
#endif

  return stream;
}

tTrackHeader *CAETrackLoader::ReadTrackHeader(unsigned int TrackID) {
  char *fileName;

  if (TrackID >= m_numTracks)
    return nullptr;

  if (m_pTrackLookupTable[TrackID].PackFile >= m_numPacks)
    return nullptr;

  const unsigned int fileOffset = m_pTrackLookupTable[TrackID].FileOffset;
  if (fileOffset > UINT_MAX - (unsigned int)sizeof(tTrackHeader))
    return nullptr;

  int size;

  if (m_bStreamsOnDvd)
    size = lstrlenA(m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile]
                        .BaseFilename) +
           lstrlenA(m_pDvdGamePath) + 21;
  else
    size = lstrlenA(m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile]
                        .BaseFilename) +
           21;

  fileName = new char[size];

  if (m_bStreamsOnDvd) {
    lstrcpyA(fileName, m_pDvdGamePath);
    lstrcatA(fileName, "AUDIO\\STREAMS\\");
  } else
    lstrcpyA(fileName, "AUDIO\\STREAMS\\");

  lstrcatA(
      fileName,
      m_pStreamPackTable[m_pTrackLookupTable[TrackID].PackFile].BaseFilename);

#ifdef PLATFORM_3DS
  const unsigned int numBytes = m_pTrackLookupTable[TrackID].NumBytes;
  const bool canPeekMagic =
      numBytes >= 4u &&
      fileOffset <= UINT_MAX - (unsigned int)sizeof(tTrackHeader) - 4u;
  const unsigned int readSize =
      (unsigned int)sizeof(tTrackHeader) + (canPeekMagic ? 4u : 0u);
  CAEDataStream *stream = new CAEDataStream(TrackID, fileName, (int)fileOffset,
                                            (int)readSize, false);

  if (!stream->Initialise()) {
    delete stream;
    return nullptr;
  }

  // Match header decryption to the raw payload magic immediately after it.
  bool isP2ad = false;
  if (canPeekMagic &&
      stream->Seek((long)sizeof(tTrackHeader), FILE_BEGIN) >= 0) {
    unsigned char magic[4];
    if (stream->FillBuffer(magic, sizeof(magic)) == sizeof(magic) &&
        magic[0] == 'P' && magic[1] == '2' && magic[2] == 'A' &&
        magic[3] == 'D') {
      isP2ad = true;
    }
  }
  if (stream->Seek(0, FILE_BEGIN) < 0) {
    delete stream;
    return nullptr;
  }
  stream->SetEncrypted(!isP2ad);
#else
  const unsigned int readSize = m_pTrackLookupTable[TrackID].NumBytes;
  CAEDataStream *stream =
      new CAEDataStream(TrackID, fileName, fileOffset, readSize, true);

  if (!stream->Initialise()) {
    delete stream;
    return nullptr;
  }
#endif

  tTrackHeader *header = new tTrackHeader;
  memset(header, 0, sizeof(tTrackHeader));
  const size_t got = stream->FillBuffer(header, sizeof(tTrackHeader));

  delete stream;

  if (got != sizeof(tTrackHeader)) {
    delete header;
    return nullptr;
  }

  return header;
}

bool CAETrackLoader::isCurrentAudioStreamAvailable() {
  char fileName[MAX_PATH];

  m_pDvdGamePath = getDvdGamePath();

  if (m_pDvdGamePath) {
    lstrcpyA(fileName, m_pDvdGamePath);
    lstrcatA(fileName, "AUDIO\\STREAMS\\");
    lstrcatA(fileName, m_pStreamPackTable->BaseFilename);

    s_native hFile = CFileMgr::OpenFile(fileName, "r");

    if (hFile > 0) {
      m_bStreamsOnDvd = true;
      CFileMgr::CloseFile(hFile);
    } else
      m_bStreamsOnDvd = false;
  } else
    m_bStreamsOnDvd = false;

  return m_bStreamsOnDvd;
}
