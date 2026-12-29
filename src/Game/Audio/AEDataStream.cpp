#include "AEDataStream.h"
#include "AEStreamTransformer.h"
#include <limits.h>
#include <stdint.h>
#if defined(PLATFORM_3DS) && defined(__3DS__)
#include "audio_stats_3ds.h"
#endif

CAEStreamTransformer AEStreamTransformer;

// First, as libGTASA defines it (AEDataStream.cpp:17, FillBuffer :46):
// IUnknown's implicit constructor then comes out at its slot, ahead of
// FillBuffer, as the original's 4dc1b0 does, and the constructor waits for it
// (4dc620)
CAEDataStream::CAEDataStream(int ID, char *file, int start, int size,
                             bool encrypted)
    : m_pFileName(file), m_bInitialised(false), m_cur(0), m_start(start),
      m_size(size), m_ID(ID), m_bEncrypted(encrypted), m_cRefs(1) {}

// Second, as libGTASA defines it (AEDataStream.cpp:31): it inlines Close,
// defined later, so it waits a round and comes out after ISequentialStream(),
// with its vtable's in-class methods and ??_G (4dc480-4dc550); Release, which
// inlines
// ??_G, then waits one more and comes after IStream() (4dc5a0, 4dc5b0)
CAEDataStream::~CAEDataStream() {
  if (m_bInitialised)
    Close();

  if (m_pFileName) {
    delete[] m_pFileName;
    m_pFileName = nullptr;
  }
}

size_t CAEDataStream::FillBuffer(void *dest, size_t destSize) {
  DWORD dwBytes = 0;

#ifdef PLATFORM_3DS
  // PC's wraps and reads the pack's rest
  const uint64_t endPos = (uint64_t)m_start + (uint64_t)m_size;
  const uint64_t rem =
      (uint64_t)m_cur < endPos ? endPos - (uint64_t)m_cur : 0ULL;
  const uint64_t capped = (uint64_t)destSize < rem ? (uint64_t)destSize : rem;
  DWORD toRead =
      capped > (uint64_t)UINT32_MAX ? (DWORD)UINT32_MAX : (DWORD)capped;
#else
  DWORD toRead = MIN((DWORD)destSize, m_cur - m_size - m_start);
#endif

  {
#if defined(PLATFORM_3DS) && defined(__3DS__)
    PortAudioStreamReadScope audioReadScope;
#endif
    if (!ReadFile(m_File, dest, toRead, &dwBytes, nullptr))
      GetLastError();
  }

  if (m_bEncrypted)
    AEStreamTransformer.TransformBuffer(dest, dwBytes, m_cur);

  m_cur += dwBytes;

  return dwBytes;
}

long CAEDataStream::GetCurrentPosition() {
  return SetFilePointer(m_File, 0, nullptr, FILE_CURRENT) - m_start;
}

int CAEDataStream::Seek(long pos, int whence) {
#ifdef PLATFORM_3DS
  const int64_t maxTarget = (int64_t)INT_MAX < (int64_t)LONG_MAX
                                ? (int64_t)INT_MAX
                                : (int64_t)LONG_MAX;
  if ((int64_t)m_start > maxTarget)
    return -1;
  int64_t target = 0;
  switch (whence) {
  case FILE_BEGIN:
    if (pos < 0 || (int64_t)pos > maxTarget - (int64_t)m_start)
      return -1;
    target = (int64_t)m_start + (int64_t)pos;
    break;
  case FILE_CURRENT:
    if ((pos > 0 && (int64_t)pos > maxTarget - (int64_t)m_cur) ||
        (pos < 0 && (int64_t)pos < (int64_t)m_start - (int64_t)m_cur))
      return -1;
    target = (int64_t)m_cur + (int64_t)pos;
    whence = FILE_BEGIN;
    break;
  case FILE_END: {
    const int64_t endPos = (int64_t)m_start + (int64_t)m_size;
    if ((int64_t)pos < endPos - maxTarget ||
        (int64_t)pos > endPos - (int64_t)m_start)
      return -1;
    target = endPos - (int64_t)pos;
    whence = FILE_BEGIN;
    break;
  }
  default:
    return -1;
  }
  if (target < (int64_t)m_start || target > maxTarget)
    return -1;
  pos = (long)target;
#else
  switch (whence) {
  case FILE_BEGIN:
    pos += m_start;
    break;
  case FILE_END:
    pos = m_size + m_start - pos;
    whence = FILE_BEGIN;
    break;
  }
#endif

#if defined(PLATFORM_3DS) && defined(__3DS__)
  PortAudioStreamReadScope audioReadScope;
#endif
  DWORD nextCur = SetFilePointer(m_File, pos, nullptr, whence);
  if (nextCur == INVALID_FILE_SIZE)
    return -1;
#ifdef PLATFORM_3DS
  if (nextCur < m_start)
    return -1;
  const uint64_t rel = (uint64_t)nextCur - (uint64_t)m_start;
  if (rel > (uint64_t)INT_MAX)
    return -1;
#endif
  m_cur = nextCur;

  return (int)(m_cur - m_start);
}

void CAEDataStream::Close() {
  m_bInitialised = false;
  CloseHandle(m_File);
}

bool CAEDataStream::Initialise() {
  if (m_bInitialised)
    return true;

  bool ret = false;

#if defined(PLATFORM_3DS) && defined(__3DS__)
  PortAudioStreamReadScope audioReadScope;
#endif
  m_File = CreateFileA(m_pFileName, GENERIC_READ, FILE_SHARE_READ, nullptr,
                       OPEN_EXISTING, 0, nullptr);

  if (m_File != INVALID_HANDLE_VALUE) {
    if (m_size == 0 && m_start == 0) {
      DWORD fileSize = GetFileSize(m_File, nullptr);
      if (fileSize != INVALID_FILE_SIZE)
        m_size = fileSize;
    }
    if (Seek(0, FILE_BEGIN) >= 0) {
      ret = true;
      m_bInitialised = true;
    } else {
      CloseHandle(m_File);
      m_File = INVALID_HANDLE_VALUE;
    }
  }

  return ret;
}

HRESULT CAEDataStream::Read(void *pv, ULONG cb, ULONG *pcbRead) {
  *pcbRead = (ULONG)FillBuffer(pv, cb);
  return S_OK;
}

HRESULT CAEDataStream::Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin,
                            ULARGE_INTEGER *plibNewPosition) {
  int pos = Seek(dlibMove.LowPart, dwOrigin);

  if (plibNewPosition) {
    memset(plibNewPosition, 0, sizeof(ULARGE_INTEGER));
    plibNewPosition->LowPart = pos;
  }

  return S_OK;
}

HRESULT CAEDataStream::Stat(STATSTG *pstatstg, DWORD grfStatFlag) {
  if (pstatstg == nullptr || grfStatFlag != STATFLAG_NONAME)
    return E_INVALIDARG;

  DWORD size = GetFileSize(m_File, nullptr);

  if (size == INVALID_FILE_SIZE)
    return HRESULT_FROM_WIN32(GetLastError());

  memset(pstatstg, 0, sizeof(STATSTG));
  pstatstg->type = STGTY_STREAM;
  pstatstg->cbSize.LowPart = size;

  return S_OK;
}

HRESULT CAEDataStream::QueryInterface(REFIID riid, void **ppvObject) {
  if (IID_IUnknown == riid || IID_IStream == riid) {
    *ppvObject = this;
    AddRef();
    return S_OK;
  }

  return E_NOINTERFACE;
}

ULONG CAEDataStream::AddRef() { return InterlockedIncrement(&m_cRefs); }

ULONG CAEDataStream::Release() {
  if (InterlockedDecrement(&m_cRefs) == 0) {
    delete this;
    return 0;
  }

  // 0xbad: a marker where COM's Release returns the count left (meant only for
  // tests); no name is known (#4452)
  return 0xbad;
}
