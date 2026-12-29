#pragma once

#include <stddef.h>
#include <windows.h>

// PC's is an IStream, for the DirectShow decoders, with a Win32 file: 0x28
// bytes, with what Android has at m_pHeader not here
// final: deleted as itself (its destructor isn't virtual)
class CAEDataStream final : public IStream {
  HANDLE m_File;        // 0x04
  char *m_pFileName;    // 0x08
  bool m_bInitialised;  // 0x0c
  unsigned int m_cur;   // 0x10
  unsigned int m_start; // 0x14
  unsigned int m_size;  // 0x18

public:
  // public, which Android's isn't: the decoders' GetStreamID read it
  // themselves, as the original has no copy of GetID (each call would leave
  // one)
  int m_ID; // 0x1c

private:
  bool m_bEncrypted; // 0x20
  long m_cRefs;      // 0x24

public:
  CAEDataStream(int ID, char *pFileName, int start, int size, bool bEncrypted);
  ~CAEDataStream();
  size_t FillBuffer(void *dest, size_t destSize);
  long GetCurrentPosition();
  int Seek(long pos, int whence);
  void Close();
  bool Initialise();
  int GetID() { return m_ID; }
  unsigned int GetStart() const { return m_start; }
  unsigned int GetSize() const { return m_size; }
#ifdef PLATFORM_3DS
  void SetEncrypted(bool encrypted) { m_bEncrypted = encrypted; }
  bool IsEncrypted() const { return m_bEncrypted; }
#endif
  // libGTASA's DWARF declares this (AEDataStream.h:43); no libGTASA unit
  // defines it
  void SetStartOffset(unsigned long);

  // The eight E_NOTIMPL methods are written in the class: the original has
  // their copies right after the destructor and ahead of ??_G (4dc4d0-4dc540),
  // the place cl 13 gives the inline virtuals of the vtable the destructor
  // stores, where out-of-line definitions would come at their own place, ahead
  // of ISequentialStream() (fitted from the original's copy run, as this is
  // PC-only)
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,
                                           void **ppvObject) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  HRESULT STDMETHODCALLTYPE Read(void *pv, ULONG cb, ULONG *pcbRead) override;
  HRESULT STDMETHODCALLTYPE Write(const void *pv, ULONG cb,
                                  ULONG *pcbWritten) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin,
                                 ULARGE_INTEGER *plibNewPosition) override;
  HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER libNewSize) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE CopyTo(IStream *pstm, ULARGE_INTEGER cb,
                                   ULARGE_INTEGER *pcbRead,
                                   ULARGE_INTEGER *pcbWritten) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Commit(DWORD grfCommitFlags) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER libOffset,
                                       ULARGE_INTEGER cb,
                                       DWORD dwLockType) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER libOffset,
                                         ULARGE_INTEGER cb,
                                         DWORD dwLockType) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Stat(STATSTG *pstatstg, DWORD grfStatFlag) override;
  HRESULT STDMETHODCALLTYPE Clone(IStream **ppstm) override {
    return E_NOTIMPL;
  }
};
