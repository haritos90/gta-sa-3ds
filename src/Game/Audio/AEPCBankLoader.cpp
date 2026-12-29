// PC's bank loader file, named after libGTASA's AEPCBankLoader.cpp: that unit
// and AEPCTrackLoader.cpp are PC-only, with no code and only the C library's
// types in their DWARF. The original's objects are in case-insensitive
// alphabetical order within a folder, code and .rdata alike. This object's code
// (4dfb10-4e0930) and strings (85f118-85f178) sit between
// AEGlobalWeaponAudioEntity.cpp's and AEPedAudioEntity.cpp's, where those two
// units sort, and AEBankLoader.cpp's own slot, after AEAudioUtility.cpp's, is
// empty. The one object interleaves what Android splits between
// AEBankLoader.cpp and AEMP3BankLoader.cpp, so all those functions are here, in
// the original's order (#3751, docs/symptoms/2026-11-22-0700-*). The class
// names are Android's, as PC's aren't known: the PC units have no code, and the
// exe names no loader class.
#include <stdio.h>
#include <string.h>

#include "../Core/FileMgr.h"
#include "../IOP/cdstream/CdStream.h"
#include "../RwStuff/MemoryMgr.h"
#include "../skeleton/platform.h" // psFatalErrorMessage (#5713)
#include "AEAudioUtility.h"
#include "AEMP3BankLoader.h"
#ifdef PLATFORM_3DS
#include "AEPS2Adpcm.h"
#include "diag_hooks_3ds.h"
#endif

// Retry ceiling and cooldown cap prevent heap pressure from jamming bank
// loading.
#define BANK_REQUEST_MAX_RETRIES 16
#define BANK_REQUEST_MAX_COOLDOWN 30
#define BANK_MAX_SLOTS 60

static UInt32 s_FailedRequestCount = 0;
static Int16 *s_PendingCountPtr = NULL;
#ifdef PLATFORM_3DS
static const int VC_DIRTY_WORDS = (AE_NUM_VIRTUAL_CHANNELS + 31) / 32;
static const UInt32 VC_DIRTY_LAST_MASK =
    ((AE_NUM_VIRTUAL_CHANNELS & 31) == 0)
        ? ~0u
        : ((1u << (AE_NUM_VIRTUAL_CHANNELS & 31)) - 1u);
static UInt32 s_VirtualChannelDirtyBits[VC_DIRTY_WORDS];
static bool s_VirtualChannelsAllDirty = true;
static bool s_VirtualChannelOutputsChanged = true;
static UInt32 s_BankSlotGen[BANK_MAX_SLOTS];

static void BumpBankSlotGeneration(Int16 BankSlotID) {
  if (BankSlotID >= 0 && BankSlotID < BANK_MAX_SLOTS) {
    s_BankSlotGen[BankSlotID]++;
    if (!s_BankSlotGen[BankSlotID])
      s_BankSlotGen[BankSlotID] = 1u;
  }
}

static void BumpAllBankSlotGenerations() {
  for (int i = 0; i < BANK_MAX_SLOTS; i++)
    BumpBankSlotGeneration((Int16)i);
}

UInt32 AEBankLoaderGetSlotGeneration(Int16 BankSlotID) {
  if (BankSlotID < 0 || BankSlotID >= BANK_MAX_SLOTS)
    return 0u;
  return s_BankSlotGen[BankSlotID];
}

void AEBankLoaderMarkVirtualChannelDirty(UInt16 VirtualChannel) {
  if (VirtualChannel < AE_NUM_VIRTUAL_CHANNELS)
    s_VirtualChannelDirtyBits[VirtualChannel >> 5] |=
        (1u << (VirtualChannel & 31));
}

void AEBankLoaderMarkAllVirtualChannelsDirty() {
  s_VirtualChannelsAllDirty = true;
  s_VirtualChannelOutputsChanged = true;
}

bool AEBankLoaderTakeVirtualChannelChanges() {
  bool changed = s_VirtualChannelOutputsChanged;
  s_VirtualChannelOutputsChanged = false;
  return changed;
}
#endif

UInt32 AEBankLoaderGetFailedRequestCount() { return s_FailedRequestCount; }

bool AEBankLoaderHasPendingRequests() {
  return s_PendingCountPtr != NULL && *s_PendingCountPtr > 0;
}

static UInt8 BankRequestBackoff(UInt8 Retries) {
  unsigned int Shift = Retries > 5 ? 5 : Retries;
  unsigned int Delay = 1u << Shift;
  return Delay > BANK_REQUEST_MAX_COOLDOWN ? BANK_REQUEST_MAX_COOLDOWN
                                           : (UInt8)Delay;
}

// The numbers left bare in this file (#4452): a lone sound's first 4 sectors,
// the headroom's hundredths, the sectors' >> 11 (CDSTREAM_SECTOR_SIZE's 2048,
// as shifts) and the pak file name's buffer

CAEMP3BankLoader::CAEMP3BankLoader() {
  m_pBankSlotData = NULL;
  m_pBankLookupData = NULL;
  m_pSfxPakLookupData = NULL;
  m_nBankSlotCount = 0;
  m_nBankCount = 0;
  m_nSfxPakCount = 0;
  m_lastBankSlotLoaded = 0;
  m_bInitialised = false;
  m_nBankBufferSize = 0;
  m_pBankBuffer = NULL;
  m_pPakFileHandles = NULL;
  m_nStreamChannel = BANK_CDSTREAM_CHANNEL;
  m_AllocFailCount = 0;
  m_StreamFailCount = 0;
#ifdef PLATFORM_3DS
  m_pReadScratch = NULL;
  m_nReadScratchSize = 0;
  m_bReadScratchInUse = false;
#endif
  for (int i = 0; i < BANK_MAX_SLOTS; i++)
    m_aBankSlotSounds[i] = -1;
  s_PendingCountPtr = &m_nNumRequests;
  InitialiseBankRequests();
}

CAEMP3BankLoader::~CAEMP3BankLoader() {
  if (s_PendingCountPtr == &m_nNumRequests)
    s_PendingCountPtr = NULL;
#ifdef PLATFORM_3DS
  // Drain pending audio bank stream reads before freeing backing read buffers.
  CdStreamSync(m_nStreamChannel);
  for (int i = 0; i < BANK_MAX_REQUESTS; i++) {
    if (m_aRequests[i].pBuffer) {
      ReleaseReadBuffer(m_aRequests[i].pBuffer);
      m_aRequests[i].pBuffer = NULL;
    }
  }
  if (m_pReadScratch) {
    CMemoryMgr::Free(m_pReadScratch);
    m_pReadScratch = NULL;
    m_nReadScratchSize = 0;
    m_bReadScratchInUse = false;
  }
  BumpAllBankSlotGenerations();
#endif
  delete[] m_pBankSlotData;
  if (m_pBankBuffer)
    CMemoryMgr::Free(m_pBankBuffer);
  delete[] m_pBankLookupData;
  delete[] m_pPakFileHandles;
}

void CAEBankLoader::InitialiseBankRequests() {
  for (int i = 0; i < BANK_MAX_REQUESTS; i++) {
    m_aRequests[i].Bank = -1;
    m_aRequests[i].BankSlot = -1;
    m_aRequests[i].Sound = -1;
    m_aRequests[i].pBankSlot = nullptr;
    m_aRequests[i].pBuffer = nullptr;
    m_aRequests[i].pData = nullptr;
    m_aRequests[i].Status = BANK_REQUEST_FREE;
    m_RequestRetries[i] = 0;
    m_RequestCooldown[i] = 0;
  }

  m_nOldestRequest = 0;
  m_nNumRequests = 0;
  m_nNextRequest = 0;
  m_AllocFailCount = 0;
  m_StreamFailCount = 0;
  s_FailedRequestCount = 0;
#ifdef PLATFORM_3DS
  m_bReadScratchInUse = false;
  for (int i = 0; i < BANK_MAX_SLOTS; i++)
    MarkSoundGivenUp(-1, -1, i);
  BumpAllBankSlotGenerations();
  AEBankLoaderMarkAllVirtualChannelsDirty();
#endif
}

void CAEBankLoader::ReleaseReadBuffer(void *pBuffer) {
  if (!pBuffer)
    return;
#ifdef PLATFORM_3DS
  if (pBuffer == m_pReadScratch) {
    m_bReadScratchInUse = false;
    return;
  }
#endif
  CMemoryMgr::Free(pBuffer);
}

void CAEBankLoader::ReleaseBankRequest(int Index) {
  tBankRequest *pRequest = &m_aRequests[Index];
  ReleaseReadBuffer(pRequest->pBuffer);
  pRequest->Bank = -1;
  pRequest->BankSlot = -1;
  pRequest->Sound = -1;
  pRequest->pBankSlot = NULL;
  pRequest->pBuffer = NULL;
  pRequest->pData = NULL;
  pRequest->Status = BANK_REQUEST_FREE;
  m_RequestRetries[Index] = 0;
  m_RequestCooldown[Index] = 0;
  if (m_nNumRequests > 0)
    m_nNumRequests--;
  if (m_nOldestRequest == Index)
    m_nOldestRequest = (m_nOldestRequest + 1) % BANK_MAX_REQUESTS;
}

// Drop a request for good after repeated read failures or invalid data.
void CAEBankLoader::GiveUpBankRequest(int Index) {
  s_FailedRequestCount++;
#ifdef PLATFORM_3DS
  MarkSoundGivenUp(m_aRequests[Index].Bank, m_aRequests[Index].Sound,
                   m_aRequests[Index].BankSlot);
#endif
  ReleaseBankRequest(Index);
}

#ifdef PLATFORM_3DS
void CAEBankLoader::MarkSoundGivenUp(Int16 BankID, Int16 SoundID,
                                     Int16 BankSlotID) {
  if (BankSlotID < 0 || BankSlotID >= BANK_MAX_SLOTS)
    return;
  m_GivenUpBank[BankSlotID] = BankID;
  m_GivenUpSound[BankSlotID] = SoundID;
  m_GivenUpSeen[BankSlotID] = false;
}

bool CAEBankLoader::IsSoundGivenUp(Int16 BankID, Int16 SoundID,
                                   Int16 BankSlotID) const {
  return BankID >= 0 && BankSlotID >= 0 && BankSlotID < BANK_MAX_SLOTS &&
         m_GivenUpBank[BankSlotID] == BankID &&
         m_GivenUpSound[BankSlotID] == SoundID;
}
#endif

int CAEBankLoader::FindFreeRequestSlot() {
  for (int Offset = 0; Offset < BANK_MAX_REQUESTS; Offset++) {
    int Index = (m_nNextRequest + Offset) % BANK_MAX_REQUESTS;
    if (m_aRequests[Index].Status == BANK_REQUEST_FREE)
      return Index;
  }
  return -1;
}

void CAEBankLoader::HandleBankRequestFailure(int Index, int32 RetryStatus,
                                             Bool8 bAllocFailure,
                                             UInt32 Bytes) {
  tBankRequest *pRequest = &m_aRequests[Index];
  ReleaseReadBuffer(pRequest->pBuffer);
  pRequest->pBuffer = NULL;
  pRequest->pData = NULL;

  m_RequestRetries[Index]++;

  if (bAllocFailure) {
    m_AllocFailCount++;
#ifdef PLATFORM_3DS
    if ((m_AllocFailCount & (m_AllocFailCount - 1)) == 0) {
      char Detail[128];
      snprintf(
          Detail, sizeof(Detail),
          "alloc failed count=%u bank=%d slot=%d sound=%d bytes=%u retry=%u",
          (unsigned int)m_AllocFailCount, (int)pRequest->Bank,
          (int)pRequest->BankSlot, (int)pRequest->Sound, (unsigned int)Bytes,
          (unsigned int)m_RequestRetries[Index]);
      PortDiagEvent("audio bank", Detail);
    }
#else
    (void)Bytes;
#endif
  } else {
    m_StreamFailCount++;
#ifdef PLATFORM_3DS
    if ((m_StreamFailCount & (m_StreamFailCount - 1)) == 0) {
      char Detail[128];
      snprintf(Detail, sizeof(Detail),
               "stream failed count=%u bank=%d slot=%d sound=%d retry=%u",
               (unsigned int)m_StreamFailCount, (int)pRequest->Bank,
               (int)pRequest->BankSlot, (int)pRequest->Sound,
               (unsigned int)m_RequestRetries[Index]);
      PortDiagEvent("audio bank", Detail);
    }
#endif
  }

  if (m_RequestRetries[Index] >= BANK_REQUEST_MAX_RETRIES) {
#ifdef PLATFORM_3DS
    char Detail[128];
    snprintf(Detail, sizeof(Detail),
             "request cancelled bank=%d slot=%d sound=%d retries=%u",
             (int)pRequest->Bank, (int)pRequest->BankSlot, (int)pRequest->Sound,
             (unsigned int)m_RequestRetries[Index]);
    PortDiagEvent("audio bank", Detail);
#endif
    GiveUpBankRequest(Index);
    return;
  }

  pRequest->Status = RetryStatus;
  m_RequestCooldown[Index] = BankRequestBackoff(m_RequestRetries[Index]);
}

Bool8 CAEBankLoader::StartBankRequestRead(int Index, UInt32 NumSectors,
                                          int32 NextStatus,
                                          int &ChannelStatus) {
  tBankRequest *pRequest = &m_aRequests[Index];
  int32 RetryStatus = pRequest->Status;

  if (!pRequest->pBankSlot || !m_pBankBuffer || pRequest->BankSlot < 0 ||
      pRequest->BankSlot >= m_nBankSlotCount ||
      pRequest->BankSlot >= BANK_MAX_SLOTS ||
      pRequest->PackFile >= m_nSfxPakCount || NumSectors == 0 ||
      NumSectors > (0x7fffffffu >> 11)) {
#ifdef PLATFORM_3DS
    char Detail[128];
    snprintf(Detail, sizeof(Detail),
             "invalid request bank=%d slot=%d sound=%d sectors=%u",
             (int)pRequest->Bank, (int)pRequest->BankSlot, (int)pRequest->Sound,
             (unsigned int)NumSectors);
    PortDiagEvent("audio bank", Detail);
#endif
    GiveUpBankRequest(Index);
    return false;
  }

  UInt32 Sector = pRequest->Offset >> 11;
  UInt32 AllocBytes = NumSectors << 11;
  void *pBuffer = NULL;
#ifdef PLATFORM_3DS
  // Reuse the startup scratch buffer so normal reads avoid large heap
  // allocations.
  if (!m_bReadScratchInUse && m_pReadScratch &&
      AllocBytes <= m_nReadScratchSize) {
    pBuffer = m_pReadScratch;
    m_bReadScratchInUse = true;
  } else
#endif
  {
    pBuffer = CMemoryMgr::Malloc(AllocBytes, MEMORY_MAY_FAIL);
  }
  if (!pBuffer) {
    pRequest->pBuffer = NULL;
    pRequest->pData = NULL;
    HandleBankRequestFailure(Index, RetryStatus, true, AllocBytes);
    return false;
  }

  UInt32 Posn = (UInt32)m_pPakFileHandles[pRequest->PackFile] |
                (Sector & CDSTREAM_SECTOR_MASK);
  if (!CdStreamRead(m_nStreamChannel, pBuffer, Posn, NumSectors)) {
    ReleaseReadBuffer(pBuffer);
    pRequest->pBuffer = NULL;
    pRequest->pData = NULL;
    HandleBankRequestFailure(Index, RetryStatus, false, AllocBytes);
    if (CdStreamGetStatus(m_nStreamChannel) != 0)
      ChannelStatus = CDSTREAM_STATUS_READING;
    return false;
  }

  pRequest->pBuffer = pBuffer;
  pRequest->pData = (char *)pBuffer + (pRequest->Offset - (Sector << 11));
  pRequest->Status = NextStatus;
  // Keep counting retries: a card reports most failures after the read has
  // started.
  m_RequestCooldown[Index] = 0;
  ChannelStatus = CDSTREAM_STATUS_READING;
  return true;
}

void CAEBankLoader::CalculateBankSlotAddresses() {
  UInt32 Address = 0;

  for (int i = 0; i < m_nBankSlotCount; i++) {
    m_pBankSlotData[i].SRAMAddress = Address;
    if (m_pBankSlotData[i].NumBytes > 0xffffffffu - Address)
      Address = 0xffffffffu;
    else
      Address += m_pBankSlotData[i].NumBytes;
  }
}

Bool8 CAEBankLoader::LoadBankLookupFile() {
  UInt32 dwBytesRead;
  int32 dwFileSize;
  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\BANKLKUP.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);

  if (dwFileSize <= 0) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  UInt32 count = (UInt32)dwFileSize / (UInt32)sizeof(tBankLookup);
  if (count == 0 || count > 32767u) {
    CFileMgr::CloseFile(hFile);
    m_nBankCount = 0;
    return false;
  }
  m_nBankCount = (Int16)count;
  m_pBankLookupData = new tBankLookup[m_nBankCount];
  if (m_pBankLookupData == NULL) {
    CFileMgr::CloseFile(hFile);
    m_nBankCount = 0;
    return false;
  }

  UInt32 dwExpectedBytes =
      (UInt32)m_nBankCount * (UInt32)sizeof(tBankLookup);
  dwBytesRead =
      CFileMgr::Read(hFile, (char *)m_pBankLookupData, dwExpectedBytes);

  if (dwExpectedBytes != dwBytesRead) {
    delete[] m_pBankLookupData;
    m_pBankLookupData = nullptr;
    m_nBankCount = 0;
    CFileMgr::CloseFile(hFile);
    return false;
  }

  CFileMgr::CloseFile(hFile);

  return true;
}

Bool8 CAEBankLoader::LoadSFXPakLookupFile() {
  UInt32 dwBytesRead;
  int32 dwFileSize;
  char Filename[128];

  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\PAKFILES.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);
  if (dwFileSize <= 0) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  UInt32 count = (UInt32)dwFileSize / (UInt32)sizeof(tSfxPackFile);
  if (count == 0 || count > 256u) {
    CFileMgr::CloseFile(hFile);
    m_nSfxPakCount = 0;
    return false;
  }
  m_nSfxPakCount = (Int16)count;
  m_pSfxPakLookupData = new tSfxPackFile[m_nSfxPakCount];
  if (m_pSfxPakLookupData == NULL) {
    CFileMgr::CloseFile(hFile);
    m_nSfxPakCount = 0;
    return false;
  }

  UInt32 dwExpectedBytes =
      (UInt32)m_nSfxPakCount * (UInt32)sizeof(tSfxPackFile);
  dwBytesRead =
      CFileMgr::Read(hFile, (char *)m_pSfxPakLookupData, dwExpectedBytes);

  CFileMgr::CloseFile(hFile);

  if (dwExpectedBytes != dwBytesRead) {
    delete[] m_pSfxPakLookupData;
    m_pSfxPakLookupData = nullptr;
    m_nSfxPakCount = 0;
    return false;
  }

  m_pPakFileHandles = new int32[m_nSfxPakCount];
  if (m_pPakFileHandles == NULL) {
    delete[] m_pSfxPakLookupData;
    m_pSfxPakLookupData = NULL;
    m_nSfxPakCount = 0;
    return false;
  }

  for (int i = 0; i < m_nSfxPakCount; i++) {
    snprintf(Filename, sizeof(Filename), "AUDIO\\SFX\\%.9s",
             m_pSfxPakLookupData[i].BaseFilename);
    m_pPakFileHandles[i] = CdStreamOpen(Filename, false);
    // Fix (#5713): a pak that can't be opened is an error. PC kept
    // CdStreamOpen's 0 as its handle, so its banks were read from the first
    // image's offsets (CdStreamOpen now returns -1 for a failure, CdStream.h)
    if (m_pPakFileHandles[i] == -1) {
      char text[512];
      snprintf(text, sizeof(text),
               "The game's sound file %s can't be opened (is it "
               "missing?).\n\nCheck the game's files (or copy "
               "them again).",
               Filename);
      psFatalErrorMessage(text);
    }
  }

  delete[] m_pSfxPakLookupData;
  m_pSfxPakLookupData = nullptr;

  return true;
}

char *CAEBankLoader::GetBankSlotBuffer(UInt16 BankSlotID, UInt32 *pNumBytes) {
  if (!m_bInitialised)
    return nullptr;

  if (BankSlotID >= m_nBankSlotCount || !m_pBankSlotData || !m_pBankBuffer) {
    if (pNumBytes)
      *pNumBytes = 0;
    return nullptr;
  }

  const tBankSlot &slot = m_pBankSlotData[BankSlotID];
  if (slot.SRAMAddress > m_nBankBufferSize ||
      slot.NumBytes > m_nBankBufferSize - slot.SRAMAddress) {
    if (pNumBytes)
      *pNumBytes = 0;
    return nullptr;
  }

  if (pNumBytes)
    *pNumBytes = slot.NumBytes;
  return slot.SRAMAddress + m_pBankBuffer;
}

void CAEBankLoader::readAudioStreams() {
  // A fix of PC's own race (#4677, GTA_FIXES: docs/decompiling.md): the
  // requests share one CD stream channel, and PC asks for its status again at
  // each request, in slot order. Two requests for the same bank slot can then
  // end in the wrong order: the loading tune's half, asked for first (slot 5,
  // request 4), waits in state 3 for the channel while the weapons bank
  // (request 13) reads; that read ends between request 4's look and request
  // 13's, so the bank is copied first and the tune's half after it, over the
  // slot's Bank. CAudioEngine::InitialisePostLoading then waits for the weapons
  // bank for good (4 of 14 headless x86-64 loads of a save; PC has the same
  // race, rarer at its speed). Here the channel's status is read once per pass
  // and is busy after a read starts in it, and the requests are served oldest
  // first (from the next free one, m_nNextRequest, round the ring), so a slot's
  // requests end in the order they were made.
  int ChannelStatus = CdStreamGetStatus(m_nStreamChannel);
  bool SlotPending[BANK_MAX_SLOTS];
  memset(SlotPending, 0, sizeof(SlotPending));

  for (int Age = 0; Age < BANK_MAX_REQUESTS; Age++) {
    int i = (m_nNextRequest + Age) % BANK_MAX_REQUESTS;
    tBankRequest *pRequest = &m_aRequests[i];

    switch (pRequest->Status) {
    case BANK_REQUEST_READING_SOUND:
      if (ChannelStatus == CDSTREAM_STATUS_READ_ERROR) {
        Int16 BankSlot = pRequest->BankSlot;
        HandleBankRequestFailure(i, BANK_REQUEST_WAITING_SOUND, false, 0);
        if (pRequest->Status != BANK_REQUEST_FREE && BankSlot >= 0 &&
            BankSlot < BANK_MAX_SLOTS)
          SlotPending[BankSlot] = true;
      } else if (ChannelStatus == 0) {
        if (!pRequest->pBuffer || !pRequest->pData || !pRequest->pBankSlot ||
            !m_pBankBuffer || pRequest->BankSlot < 0 ||
            pRequest->BankSlot >= m_nBankSlotCount ||
            pRequest->BankSlot >= BANK_MAX_SLOTS || pRequest->Sound < 0 ||
            pRequest->Sound >= SFX_BANK_MAX_SOUNDS ||
            pRequest->NumBytes > pRequest->pBankSlot->NumBytes ||
            pRequest->NumBytes > m_nBankBufferSize ||
            pRequest->pBankSlot->SRAMAddress >
                m_nBankBufferSize - pRequest->NumBytes) {
#ifdef PLATFORM_3DS
          char Detail[128];
          snprintf(Detail, sizeof(Detail),
                   "guarded sound copy bank=%d slot=%d sound=%d",
                   (int)pRequest->Bank, (int)pRequest->BankSlot,
                   (int)pRequest->Sound);
          PortDiagEvent("audio bank", Detail);
#endif
          GiveUpBankRequest(i);
          break;
        }

        memcpy(pRequest->pBankSlot->SRAMAddress + m_pBankBuffer,
               pRequest->pData, pRequest->NumBytes);
        m_pBankSlotData[pRequest->BankSlot].Bank = pRequest->Bank;
        m_pBankSlotData[pRequest->BankSlot].Sounds[pRequest->Sound].BankOffset =
            0;
        m_pBankSlotData[pRequest->BankSlot]
            .Sounds[(pRequest->Sound + 1) % SFX_BANK_MAX_SOUNDS]
            .BankOffset = pRequest->NumBytes;
        m_aBankSlotSounds[pRequest->BankSlot] = pRequest->Sound;
#ifdef PLATFORM_3DS
        MarkSoundGivenUp(-1, -1, pRequest->BankSlot);
        BumpBankSlotGeneration(pRequest->BankSlot);
        AEBankLoaderMarkAllVirtualChannelsDirty();
#endif
        ReleaseBankRequest(i);
      } else if (pRequest->BankSlot >= 0 &&
                 pRequest->BankSlot < BANK_MAX_SLOTS) {
        SlotPending[pRequest->BankSlot] = true;
      }
      break;
    case BANK_REQUEST_READING:
      if (ChannelStatus == CDSTREAM_STATUS_READ_ERROR) {
        Int16 BankSlot = pRequest->BankSlot;
        HandleBankRequestFailure(i, BANK_REQUEST_WAITING, false, 0);
        if (pRequest->Status != BANK_REQUEST_FREE && BankSlot >= 0 &&
            BankSlot < BANK_MAX_SLOTS)
          SlotPending[BankSlot] = true;
      } else if (ChannelStatus == 0) {
        if (!pRequest->pBuffer || !pRequest->pData || !pRequest->pBankSlot ||
            !m_pBankBuffer || pRequest->BankSlot < 0 ||
            pRequest->BankSlot >= m_nBankSlotCount ||
            pRequest->BankSlot >= BANK_MAX_SLOTS) {
#ifdef PLATFORM_3DS
          char Detail[128];
          snprintf(Detail, sizeof(Detail),
                   "guarded bank copy bank=%d slot=%d sound=%d",
                   (int)pRequest->Bank, (int)pRequest->BankSlot,
                   (int)pRequest->Sound);
          PortDiagEvent("audio bank", Detail);
#endif
          GiveUpBankRequest(i);
          break;
        }

        if (pRequest->Sound == -1) {
          if (pRequest->NumBytes > pRequest->pBankSlot->NumBytes ||
              pRequest->NumBytes > m_nBankBufferSize ||
              pRequest->pBankSlot->SRAMAddress >
                  m_nBankBufferSize - pRequest->NumBytes) {
#ifdef PLATFORM_3DS
            char Detail[128];
            snprintf(Detail, sizeof(Detail),
                     "guarded bank size bank=%d slot=%d bytes=%u",
                     (int)pRequest->Bank, (int)pRequest->BankSlot,
                     (unsigned int)pRequest->NumBytes);
            PortDiagEvent("audio bank", Detail);
#endif
            GiveUpBankRequest(i);
            break;
          }
          memcpy(pRequest->pBankSlot->SRAMAddress + m_pBankBuffer,
                 pRequest->pData + sizeof(tBankHeader), pRequest->NumBytes);
          memcpy(m_pBankSlotData[pRequest->BankSlot].Sounds,
                 ((tBankHeader *)pRequest->pData)->Sounds,
                 sizeof(tSound) * SFX_BANK_MAX_SOUNDS);
          m_pBankSlotData[pRequest->BankSlot].Bank = pRequest->Bank;
          Int16 numSounds = ((tBankHeader *)pRequest->pData)->NumSounds;
          if (numSounds < 0)
            numSounds = 0;
          else if (numSounds > SFX_BANK_MAX_SOUNDS)
            numSounds = SFX_BANK_MAX_SOUNDS;
          m_pBankSlotData[pRequest->BankSlot].NumSounds = numSounds;
          m_aBankSlotSounds[pRequest->BankSlot] = -1;
#ifdef PLATFORM_3DS
          MarkSoundGivenUp(-1, -1, pRequest->BankSlot);
          BumpBankSlotGeneration(pRequest->BankSlot);
          AEBankLoaderMarkAllVirtualChannelsDirty();
#endif
          ReleaseBankRequest(i);
        } else {
          if (pRequest->Bank < 0 || pRequest->Bank >= m_nBankCount ||
              pRequest->Sound < 0 || pRequest->Sound >= SFX_BANK_MAX_SOUNDS ||
              pRequest->PackFile >= m_nSfxPakCount) {
            GiveUpBankRequest(i);
            break;
          }

          tBankHeader *pHeader = (tBankHeader *)pRequest->pData;
          if (pHeader->NumSounds <= 0 ||
              pHeader->NumSounds > SFX_BANK_MAX_SOUNDS ||
              pRequest->Sound >= pHeader->NumSounds) {
            GiveUpBankRequest(i);
            break;
          }
          tSound *pSound = &pHeader->Sounds[pRequest->Sound];
          UInt32 BankNumBytes = m_pBankLookupData[pRequest->Bank].NumBytes;
          UInt32 EndOffset;

          if (pRequest->Sound < pHeader->NumSounds - 1 &&
              pRequest->Sound + 1 < SFX_BANK_MAX_SOUNDS)
            EndOffset = (UInt32)pHeader->Sounds[pRequest->Sound + 1].BankOffset;
          else
            EndOffset = BankNumBytes;

          if (pSound->BankOffset < 0 ||
              EndOffset < (UInt32)pSound->BankOffset ||
              EndOffset > BankNumBytes) {
            GiveUpBankRequest(i);
            break;
          }

          UInt32 soundOffset = (UInt32)pSound->BankOffset;
          if (soundOffset > 0xffffffffu - (UInt32)sizeof(tBankHeader) ||
              pRequest->Offset >
                  0xffffffffu - (soundOffset + (UInt32)sizeof(tBankHeader))) {
            GiveUpBankRequest(i);
            break;
          }

          memcpy(m_pBankSlotData[pRequest->BankSlot].Sounds, pHeader->Sounds,
                 sizeof(tSound) * SFX_BANK_MAX_SOUNDS);
          m_pBankSlotData[pRequest->BankSlot].Bank = -1;
          m_pBankSlotData[pRequest->BankSlot].NumSounds = -1;
          m_aBankSlotSounds[pRequest->BankSlot] = -1;
#ifdef PLATFORM_3DS
          BumpBankSlotGeneration(pRequest->BankSlot);
          AEBankLoaderMarkAllVirtualChannelsDirty();
#endif

          pRequest->NumBytes = EndOffset - soundOffset;
          pRequest->Offset += soundOffset + (UInt32)sizeof(tBankHeader);

          // Release the header buffer before starting the sound payload stream
          // read.
          ReleaseReadBuffer(pRequest->pBuffer);
          pRequest->pBuffer = NULL;
          pRequest->pData = NULL;
          pRequest->Status = BANK_REQUEST_WAITING_SOUND;
          m_RequestRetries[i] = 0;
          m_RequestCooldown[i] = 0;

          Int16 BankSlot = pRequest->BankSlot;
          UInt32 NumSectors = (pRequest->NumBytes >> 11) + 2;
          StartBankRequestRead(i, NumSectors, BANK_REQUEST_READING_SOUND,
                               ChannelStatus);
          if (pRequest->Status != BANK_REQUEST_FREE && BankSlot >= 0 &&
              BankSlot < BANK_MAX_SLOTS)
            SlotPending[BankSlot] = true;
        }
      } else if (pRequest->BankSlot >= 0 &&
                 pRequest->BankSlot < BANK_MAX_SLOTS) {
        SlotPending[pRequest->BankSlot] = true;
      }
      break;
    case BANK_REQUEST_WAITING_SOUND: {
      Int16 BankSlot = pRequest->BankSlot;
      bool bSlotBlocked =
          BankSlot >= 0 && BankSlot < BANK_MAX_SLOTS && SlotPending[BankSlot];
      if (!bSlotBlocked) {
        if (m_RequestCooldown[i] > 0)
          m_RequestCooldown[i]--;
        else if (ChannelStatus == 0) {
          UInt32 NumSectors = (pRequest->NumBytes >> 11) + 2;
          StartBankRequestRead(i, NumSectors, BANK_REQUEST_READING_SOUND,
                               ChannelStatus);
        }
      }
      if (pRequest->Status != BANK_REQUEST_FREE && BankSlot >= 0 &&
          BankSlot < BANK_MAX_SLOTS)
        SlotPending[BankSlot] = true;
      break;
    }
    case BANK_REQUEST_WAITING: {
      Int16 BankSlot = pRequest->BankSlot;
      bool bSlotBlocked =
          BankSlot >= 0 && BankSlot < BANK_MAX_SLOTS && SlotPending[BankSlot];
      if (!bSlotBlocked) {
        if (m_RequestCooldown[i] > 0)
          m_RequestCooldown[i]--;
        else if (ChannelStatus == 0) {
          UInt32 NumSectors;

          if (pRequest->Sound == -1) {
            if (pRequest->NumBytes > 0x7fffffffu - sizeof(tBankHeader))
              NumSectors = 0;
            else
              NumSectors =
                  ((pRequest->NumBytes + sizeof(tBankHeader)) >> 11) + 2;
          } else
            NumSectors = 4; // a lone sound's header and its first sectors

          StartBankRequestRead(i, NumSectors, BANK_REQUEST_READING,
                               ChannelStatus);
        }
      }
      if (pRequest->Status != BANK_REQUEST_FREE && BankSlot >= 0 &&
          BankSlot < BANK_MAX_SLOTS)
        SlotPending[BankSlot] = true;
      break;
    }
    }
  }
}

tBankLookup *CAEBankLoader::GetBankLookup(UInt16 BankID) {
  if (!m_bInitialised)
    return nullptr;

  if (BankID >= m_nBankCount)
    return nullptr;

  return &m_pBankLookupData[BankID];
}

float CAEBankLoader::GetSoundHeadroom(UInt16 SoundID, Int16 BankSlotID) {
  if (!m_bInitialised || BankSlotID < 0 || BankSlotID >= m_nBankSlotCount ||
      SoundID >= SFX_BANK_MAX_SOUNDS)
    return 0.0f;

  return m_pBankSlotData[BankSlotID].Sounds[SoundID].Headroom /
         100.0f; // stored in hundredths of a dB
}

Bool8 CAEMP3BankLoader::IsSoundBankLoaded(UInt16 BankID, Int16 BankSlotID) {
  if (!m_bInitialised || BankSlotID < 0 || BankSlotID >= m_nBankSlotCount)
    return false;

  return m_pBankSlotData[BankSlotID].Bank == BankID;
}

bool CAEMP3BankLoader::GetSoundBankLoadingStatus(UInt16 BankID,
                                                 Int16 BankSlotID) {
  if (!m_bInitialised || BankSlotID < 0 || BankSlotID >= m_nBankSlotCount)
    return false;

#ifdef PLATFORM_3DS
  if (IsSoundGivenUp(BankID, -1, BankSlotID)) {
    m_GivenUpSeen[BankSlotID] = true;
    return true;
  }
#endif
  return IsSoundBankLoaded(BankID, BankSlotID);
}

void *CAEMP3BankLoader::GetSoundBuffer(UInt16 SoundID, Int16 BankSlotID,
                                       UInt32 *pNumBytes, UInt16 *pFrequency) {
  if (!m_bInitialised || BankSlotID < 0 || BankSlotID >= m_nBankSlotCount ||
      BankSlotID >= BANK_MAX_SLOTS || SoundID >= SFX_BANK_MAX_SOUNDS)
    return nullptr;

  short Bank = m_pBankSlotData[BankSlotID].Bank;

  if (Bank < 0 || Bank >= m_nBankCount ||
      (m_pBankSlotData[BankSlotID].NumSounds != -1 &&
       m_pBankSlotData[BankSlotID].NumSounds <= SoundID) ||
      (m_pBankSlotData[BankSlotID].NumSounds == -1 &&
       m_aBankSlotSounds[BankSlotID] != SoundID))
    return nullptr;

  const tBankSlot &slot = m_pBankSlotData[BankSlotID];
  const int rawStart = slot.Sounds[SoundID].BankOffset;
  UInt32 endOffset;
  if ((SoundID < SFX_BANK_MAX_SOUNDS && slot.NumSounds == -1) ||
      (SoundID < SFX_BANK_MAX_SOUNDS - 1 && SoundID < slot.NumSounds - 1)) {
    const int rawEnd =
        slot.Sounds[(SoundID + 1) % SFX_BANK_MAX_SOUNDS].BankOffset;
    if (rawEnd < 0)
      return nullptr;
    endOffset = (UInt32)rawEnd;
  } else {
    endOffset = m_pBankLookupData[Bank].NumBytes;
  }

  if (rawStart < 0 || endOffset < (UInt32)rawStart ||
      endOffset > slot.NumBytes || !m_pBankBuffer ||
      slot.SRAMAddress > m_nBankBufferSize ||
      endOffset > m_nBankBufferSize - slot.SRAMAddress)
    return nullptr;

  const UInt32 startOffset = (UInt32)rawStart;
  *pNumBytes = endOffset - startOffset;
  *pFrequency = slot.Sounds[SoundID].Frequency;

  return startOffset + slot.SRAMAddress + m_pBankBuffer;
}

int CAEMP3BankLoader::GetLoopOffset(UInt16 SoundID, Int16 BankSlotID) {
  if (!m_bInitialised || BankSlotID < 0 || BankSlotID >= m_nBankSlotCount ||
      SoundID >= SFX_BANK_MAX_SOUNDS)
    return -1;

  return m_pBankSlotData[BankSlotID].Sounds[SoundID].LoopStartOffset;
}

Bool8 CAEMP3BankLoader::IsSoundLoaded(UInt16 BankID, UInt16 SoundID,
                                      Int16 BankSlotID) {
  if (m_bInitialised && BankSlotID >= 0 && BankSlotID < m_nBankSlotCount &&
      BankSlotID < BANK_MAX_SLOTS &&
      m_pBankSlotData[BankSlotID].Bank == BankID &&
      m_aBankSlotSounds[BankSlotID] == SoundID)
    return true;

  return false;
}

UInt8 CAEMP3BankLoader::GetSoundLoadingStatus(UInt16 BankID, UInt16 SoundID,
                                              Int16 BankSlotID) {
  if (IsSoundLoaded(BankID, SoundID, BankSlotID))
    return 1;
#ifdef PLATFORM_3DS
  // A waiting script goes on without a sound that cannot be read.
  if (IsSoundGivenUp(BankID, SoundID, BankSlotID)) {
    m_GivenUpSeen[BankSlotID] = true;
    return 1;
  }
#endif

  return 0;
}

#ifdef PLATFORM_3DS
// Whether a read of the sound is still queued or running, also between two
// tries
Bool8 CAEMP3BankLoader::IsSoundRequested(UInt16 BankID, UInt16 SoundID,
                                         Int16 BankSlotID) const {
  for (int i = 0; i < BANK_MAX_REQUESTS; i++) {
    if (m_aRequests[i].Sound == SoundID && m_aRequests[i].Bank == BankID &&
        m_aRequests[i].BankSlot == BankSlotID)
      return true;
  }
  if (IsSoundGivenUp(BankID, SoundID, BankSlotID))
    m_GivenUpSeen[BankSlotID] = true;
  return false;
}
#endif

void CAEBankLoader::UpdateVirtualChannels(tVirtualChannelSettings *pSettings,
                                          Int16 *pSoundLengths,
                                          Int16 *pLoopTimes) {
#ifdef PLATFORM_3DS
  // Recompute only virtual channels whose settings or backing bank changed
  // since last pass.
  if (s_VirtualChannelsAllDirty) {
    for (int w = 0; w < VC_DIRTY_WORDS - 1; w++)
      s_VirtualChannelDirtyBits[w] = ~0u;
    s_VirtualChannelDirtyBits[VC_DIRTY_WORDS - 1] = VC_DIRTY_LAST_MASK;
    s_VirtualChannelsAllDirty = false;
  }

  for (int w = 0; w < VC_DIRTY_WORDS; w++) {
    UInt32 bits = s_VirtualChannelDirtyBits[w];
    if (!bits)
      continue;
    s_VirtualChannelDirtyBits[w] = 0u;
    s_VirtualChannelOutputsChanged = true;
    const int base = w << 5;

    while (bits) {
      const int bit = __builtin_ctz(bits);
      bits &= bits - 1u;
      const int VirtualChannel = base + bit;
      const short curBankSlot = pSettings->BankSlotIDs[VirtualChannel];

      if (curBankSlot >= 0 && curBankSlot < m_nBankSlotCount &&
          curBankSlot < BANK_MAX_SLOTS) {
        const short curSound = pSettings->SoundIDs[VirtualChannel];
        if (curSound >= 0 && curSound < SFX_BANK_MAX_SOUNDS) {
          const tBankSlot &slot = m_pBankSlotData[curBankSlot];
          const short Bank = slot.Bank;
          if (Bank >= 0 && Bank < m_nBankCount) {
            const short NumSounds = slot.NumSounds;
            if (NumSounds >= 0
                    ? curSound < NumSounds
                    : curSound == m_aBankSlotSounds[curBankSlot]) {
              const tSound &sound = slot.Sounds[curSound];
              const int rawStart = sound.BankOffset;
              UInt32 uEnd = 0;
              bool validRange = rawStart >= 0;
              if (curSound == NumSounds - 1 ||
                  (NumSounds > 0 && curSound == SFX_BANK_MAX_SOUNDS - 1)) {
                uEnd = m_pBankLookupData[Bank].NumBytes;
              } else {
                const int rawEnd =
                    slot.Sounds[(curSound + 1) % SFX_BANK_MAX_SOUNDS].BankOffset;
                if (rawEnd < 0)
                  validRange = false;
                else
                  uEnd = (UInt32)rawEnd;
              }
              if (validRange && uEnd >= (UInt32)rawStart &&
                  uEnd <= slot.NumBytes &&
                  uEnd - (UInt32)rawStart <= 0x7fffffffu) {
                UInt32 uRawBytes = uEnd - (UInt32)rawStart;
                int LoopStartOffset = sound.LoopStartOffset;
                const bool adpcmSfx = AEPS2AudioUsesAdpcmSfx();
                if (adpcmSfx && m_pBankBuffer &&
                    slot.SRAMAddress <= m_nBankBufferSize &&
                    uEnd <= m_nBankBufferSize - slot.SRAMAddress) {
                  const uint8_t *adpcmSrc =
                      (const uint8_t *)(m_pBankBuffer + slot.SRAMAddress +
                                        (UInt32)rawStart);
                  size_t adpcmLen = (size_t)uRawBytes;
                  if (AEPS2StripSilentAdpcmLeadIn(&adpcmSrc, &adpcmLen,
                                                  &LoopStartOffset))
                    uRawBytes = (UInt32)adpcmLen;
                }
                UInt32 uSoundBytes = uRawBytes;
                if (adpcmSfx) {
                  const size_t pcmBytes = AEPS2AdpcmToPcmBytes(uRawBytes);
                  if (pcmBytes == 0u || pcmBytes > 0xFFFFFFFFu) {
                    pSoundLengths[VirtualChannel] = -1;
                    pLoopTimes[VirtualChannel] = -1;
                    continue;
                  }
                  uSoundBytes = (UInt32)pcmBytes;
                }
                const Int16 SoundLength =
                    (Int16)CAEAudioUtility::ConvertFromBytesToMS(
                        uSoundBytes, sound.Frequency, 1);
                Int16 LoopStartTime = (Int16)-1;
                if (adpcmSfx) {
                  if (LoopStartOffset >= 0) {
                    const UInt32 alignedLoop = (UInt32)LoopStartOffset & ~15u;
                    if (alignedLoop < uRawBytes) {
                      const size_t loopBytes =
                          AEPS2AdpcmToPcmBytes((size_t)alignedLoop);
                      if (!(loopBytes == 0u && alignedLoop >= 16u) &&
                          loopBytes < (size_t)uSoundBytes) {
                        LoopStartTime =
                            (Int16)CAEAudioUtility::ConvertFromBytesToMS(
                                (UInt32)loopBytes, sound.Frequency, 1);
                      }
                    }
                  }
                } else if (LoopStartOffset >= 0 &&
                           (UInt32)LoopStartOffset <= uSoundBytes / 2u) {
                  const UInt32 loopBytes = (UInt32)LoopStartOffset * 2u;
                  LoopStartTime =
                      (Int16)CAEAudioUtility::ConvertFromBytesToMS(
                          loopBytes, sound.Frequency, 1);
                }
                pSoundLengths[VirtualChannel] = SoundLength;
                pLoopTimes[VirtualChannel] = LoopStartTime;
                continue;
              }
            }
          }
        }
      }

      pSoundLengths[VirtualChannel] = -1;
      pLoopTimes[VirtualChannel] = -1;
    }
  }
  return;
#endif

  for (int VirtualChannel = 0; VirtualChannel < AE_NUM_VIRTUAL_CHANNELS;
       VirtualChannel++) {
    short curBankSlot = pSettings->BankSlotIDs[VirtualChannel];

    if (curBankSlot >= 0) {
      short curSound = pSettings->SoundIDs[VirtualChannel];

      if (curSound >= 0) {
        short Bank = m_pBankSlotData[curBankSlot].Bank;

        if (Bank != -1) {
          short NumSounds = m_pBankSlotData[curBankSlot].NumSounds;

          if (curSound < NumSounds || NumSounds < 0) {
            int SoundBytes;
            if (curSound == NumSounds - 1)
              SoundBytes =
                  m_pBankLookupData[Bank].NumBytes -
                  m_pBankSlotData[curBankSlot].Sounds[curSound].BankOffset;
            else
              SoundBytes =
                  m_pBankSlotData[curBankSlot].Sounds[curSound + 1].BankOffset -
                  m_pBankSlotData[curBankSlot].Sounds[curSound].BankOffset;
            Int16 SoundLength = CAEAudioUtility::ConvertFromBytesToMS(
                SoundBytes,
                m_pBankSlotData[curBankSlot].Sounds[curSound].Frequency, 1);
            Int16 LoopStartTime;

            int LoopStartOffset =
                m_pBankSlotData[pSettings->BankSlotIDs[VirtualChannel]]
                    .Sounds[pSettings->SoundIDs[VirtualChannel]]
                    .LoopStartOffset;

            if (LoopStartOffset == -1)
              LoopStartTime = -1;
            else {
              LoopStartOffset *= 2;
              LoopStartTime = CAEAudioUtility::ConvertFromBytesToMS(
                  LoopStartOffset,
                  m_pBankSlotData[pSettings->BankSlotIDs[VirtualChannel]]
                      .Sounds[pSettings->SoundIDs[VirtualChannel]]
                      .Frequency,
                  1);
            }

            pSoundLengths[VirtualChannel] = SoundLength;
            pLoopTimes[VirtualChannel] = LoopStartTime;
            continue;
          }
        }
      }
    }

    pSoundLengths[VirtualChannel] = -1;
    pLoopTimes[VirtualChannel] = -1;
  }
}

Bool8 CAEBankLoader::LoadBankSlotFile() {
  UInt32 dwBytesRead;
  int32 dwFileSize;

  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\BANKSLOT.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);

  if (dwFileSize <= 2) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  if (CFileMgr::Read(hFile, (char *)&m_nBankSlotCount,
                     sizeof(m_nBankSlotCount)) !=
      (int32)sizeof(m_nBankSlotCount)) {
    CFileMgr::CloseFile(hFile);
    m_nBankSlotCount = 0;
    return false;
  }

  // BankSlot.dat has its slots (a file with none would index slot -1 below)
  if (m_nBankSlotCount <= 0 || m_nBankSlotCount > BANK_MAX_SLOTS) {
    CFileMgr::CloseFile(hFile);
    m_nBankSlotCount = 0;
    return false;
  }

  UInt32 dwExpectedBytes = (UInt32)m_nBankSlotCount * (UInt32)sizeof(tBankSlot);
  if ((UInt32)(dwFileSize - 2) < dwExpectedBytes) {
    CFileMgr::CloseFile(hFile);
    m_nBankSlotCount = 0;
    return false;
  }

  m_pBankSlotData = new tBankSlot[m_nBankSlotCount];

  if (m_pBankSlotData == nullptr) {
    CFileMgr::CloseFile(hFile);
    m_nBankSlotCount = 0;
    return false;
  }

  dwBytesRead = CFileMgr::Read(hFile, (char *)m_pBankSlotData, dwExpectedBytes);

  if (dwExpectedBytes != dwBytesRead) {
    CFileMgr::CloseFile(hFile);
    delete[] m_pBankSlotData;
    m_pBankSlotData = nullptr;
    m_nBankSlotCount = 0;
    return false;
  }

  CFileMgr::CloseFile(hFile);

  UInt32 totalBytes = 0;
  for (int i = 0; i < m_nBankSlotCount; i++) {
    if (m_pBankSlotData[i].NumBytes > 0xffffffffu - totalBytes) {
      delete[] m_pBankSlotData;
      m_pBankSlotData = NULL;
      m_nBankSlotCount = 0;
      m_nBankBufferSize = 0;
      return false;
    }
    totalBytes += m_pBankSlotData[i].NumBytes;
  }
  if (totalBytes == 0) {
    delete[] m_pBankSlotData;
    m_pBankSlotData = NULL;
    m_nBankSlotCount = 0;
    m_nBankBufferSize = 0;
    return false;
  }

  CalculateBankSlotAddresses();

  m_nBankBufferSize = totalBytes;
  m_pBankBuffer =
      (char *)CMemoryMgr::Malloc(m_nBankBufferSize, MEMORY_MAY_FAIL);
  if (m_pBankBuffer == NULL) {
    delete[] m_pBankSlotData;
    m_pBankSlotData = NULL;
    m_nBankSlotCount = 0;
    m_nBankBufferSize = 0;
    return false;
  }

  return true;
}

void CAEMP3BankLoader::LoadSoundBank(UInt16 BankID, Int16 BankSlotID) {
  if (!m_bInitialised)
    return;

  if (BankID >= m_nBankCount || BankSlotID < 0 ||
      BankSlotID >= m_nBankSlotCount || BankSlotID >= BANK_MAX_SLOTS)
    return;

  if (IsSoundBankLoaded(BankID, BankSlotID))
    return;

  // PC only (Android's LoadRequest asks HasLoadTask instead). Written as a
  // `for`, the block after it is common enough for cl to inline GetBankLookup
  // (weighted 56 against inlT 74), where the original calls it (4e06dd). This
  // `while` and a `do`/`while` both keep the call and give the original's
  // bytes. LoadSound's loop is written the same way, and there a `for` gives
  // the same bytes too.
  int i = 0;
  while (i < BANK_MAX_REQUESTS) {
    if (m_aRequests[i].Bank == BankID &&
        m_aRequests[i].BankSlot == BankSlotID && m_aRequests[i].Sound == -1)
      return;
    i++;
  }

  tBankLookup *pLookup = GetBankLookup(BankID);
  if (!pLookup)
    return;

  int Slot = FindFreeRequestSlot();
  if (Slot < 0) {
#ifdef PLATFORM_3DS
    s_FailedRequestCount++;
    MarkSoundGivenUp(BankID, -1, BankSlotID);
#endif
    return;
  }

  m_aRequests[Slot].Bank = BankID;
  m_aRequests[Slot].BankSlot = BankSlotID;
  m_aRequests[Slot].Sound = -1;
  m_aRequests[Slot].pBankSlot = &m_pBankSlotData[BankSlotID];
  m_aRequests[Slot].PackFile = pLookup->PackFile;
  m_aRequests[Slot].Offset = pLookup->FileOffset;
  m_aRequests[Slot].NumBytes = pLookup->NumBytes;
  m_aRequests[Slot].pBuffer = NULL;
  m_aRequests[Slot].pData = NULL;
  m_aRequests[Slot].Status = BANK_REQUEST_WAITING;
  m_RequestRetries[Slot] = 0;
  m_RequestCooldown[Slot] = 0;
  m_nNumRequests++;
  m_nNextRequest = (Slot + 1) % BANK_MAX_REQUESTS;
#ifdef PLATFORM_3DS
  if (IsSoundGivenUp(BankID, -1, BankSlotID))
    MarkSoundGivenUp(-1, -1, BankSlotID);
#endif
}

void CAEMP3BankLoader::LoadSound(UInt16 BankID, UInt16 SoundID,
                                 Int16 BankSlotID) {
  if (!m_bInitialised)
    return;

  if (SoundID >= SFX_BANK_MAX_SOUNDS || BankID >= m_nBankCount ||
      BankSlotID < 0 || BankSlotID >= m_nBankSlotCount ||
      BankSlotID >= BANK_MAX_SLOTS)
    return;

  if (IsSoundLoaded(BankID, SoundID, BankSlotID))
    return;

  int i = 0;
  while (i < BANK_MAX_REQUESTS) {
    if (m_aRequests[i].Sound == SoundID && m_aRequests[i].Bank == BankID &&
        m_aRequests[i].BankSlot == BankSlotID)
      return;
    i++;
  }

#ifdef PLATFORM_3DS
  // Hold an unseen give-up mark so polling callers exit instead of retrying
  // forever.
  if (IsSoundGivenUp(BankID, SoundID, BankSlotID) && !m_GivenUpSeen[BankSlotID])
    return;
#endif

  tBankLookup *pLookup = GetBankLookup(BankID);
  if (!pLookup)
    return;

  int Slot = FindFreeRequestSlot();
  if (Slot < 0) {
#ifdef PLATFORM_3DS
    s_FailedRequestCount++;
    MarkSoundGivenUp(BankID, SoundID, BankSlotID);
#endif
    return;
  }

  m_aRequests[Slot].Bank = BankID;
  m_aRequests[Slot].BankSlot = BankSlotID;
  m_aRequests[Slot].Sound = SoundID;
  m_aRequests[Slot].pBankSlot = &m_pBankSlotData[BankSlotID];
  m_aRequests[Slot].PackFile = pLookup->PackFile;
  m_aRequests[Slot].Offset = pLookup->FileOffset;
  m_aRequests[Slot].NumBytes = 0;
  m_aRequests[Slot].pBuffer = NULL;
  m_aRequests[Slot].pData = NULL;
  m_aRequests[Slot].Status = BANK_REQUEST_WAITING;
  m_RequestRetries[Slot] = 0;
  m_RequestCooldown[Slot] = 0;
  m_nNumRequests++;
  m_nNextRequest = (Slot + 1) % BANK_MAX_REQUESTS;
#ifdef PLATFORM_3DS
  if (IsSoundGivenUp(BankID, SoundID, BankSlotID))
    MarkSoundGivenUp(-1, -1, BankSlotID);
#endif
}

Bool8 CAEBankLoader::Initialise() {
  InitialiseBankRequests();

  if (!LoadBankSlotFile())
    return false;

  if (!LoadBankLookupFile())
    return false;

  if (!LoadSFXPakLookupFile())
    return false;

#ifdef PLATFORM_3DS
  if (!m_pReadScratch) {
    m_pReadScratch =
        CMemoryMgr::Malloc(BANK_READ_SCRATCH_BYTES, MEMORY_MAY_FAIL);
    if (m_pReadScratch) {
      m_nReadScratchSize = BANK_READ_SCRATCH_BYTES;
      m_bReadScratchInUse = false;
    }
  }
#endif

  m_bInitialised = true;

  return true;
}
