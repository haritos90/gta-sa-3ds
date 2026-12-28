// Partial: declarations are added as decompiled units need them.
#pragma once

#include "IOPAudioRPC.h"
#include "../Core/dma.h"

// Android's AEBankLoader.h (its name, unconfirmed): the most sounds a bank holds
#define SFX_BANK_MAX_SOUNDS 400
// the bank and sound load requests queued at once, a ring (m_aRequests). Real name unknown: Android has the literal
#define BANK_MAX_REQUESTS 50  // real name unknown
// a request's Status: free, waiting for the stream channel, reading the bank (or the sound's header) and reading a lone
// sound's data. Real names unknown: Android's loader reads its banks another way
#define BANK_REQUEST_FREE 0  // real name unknown
#define BANK_REQUEST_WAITING 1  // real name unknown
#define BANK_REQUEST_READING 2  // real name unknown
#define BANK_REQUEST_READING_SOUND 3  // real name unknown
// Waiting to allocate or queue lone sound payload after header read.
#define BANK_REQUEST_WAITING_SOUND 4
// the CdStream channel the bank loader reads on (m_nStreamChannel). Real name unknown: Android's
// loader reads its banks another way
#define BANK_CDSTREAM_CHANNEL 4  // real name unknown
#ifdef PLATFORM_3DS
// Reusable startup scratch buffer size covering typical SFX bank stream reads.
#define BANK_READ_SCRATCH_BYTES (256u * 1024u)
#endif

typedef struct
{
    int BankOffset;
    int LoopStartOffset;
    unsigned short Frequency;
    short Headroom;
} tSound;

typedef struct
{
    unsigned int SRAMAddress;
    unsigned int NumBytes;
    int LoadSemaID;
    int PlaySemaID;
    short Bank;
    short NumSounds;
    tSound Sounds[SFX_BANK_MAX_SOUNDS];
} tBankSlot;

typedef struct
{
    unsigned char PackFile;
    unsigned int FileOffset;
    unsigned int NumBytes;
} tBankLookup;

typedef struct
{
    char BaseFilename[9];  // #4452: 8 characters and the terminator, as Android has it
    unsigned int FileCopyLSNs[10];  // #4452: the copies' disc sectors, as Android has them
} tSfxPackFile;

typedef struct
{
    tBankSlot *pBankSlot;
    UInt32 Offset;
    UInt32 NumBytes;
    char *pData;
    void *pBuffer;
    int32 Status;
    Int16 Bank;
    Int16 BankSlot;
    Int16 Sound;
    UInt8 PackFile;
} tBankRequest;

typedef struct
{
    Int16 NumSounds;
    tSound Sounds[SFX_BANK_MAX_SOUNDS];
} tBankHeader;

// Android's loader reads its banks another way, so what's past m_bInitialised comes from this binary, with invented
// names.
class CAEBankLoader
{
protected:
    tBankSlot *m_pBankSlotData;
    tBankLookup *m_pBankLookupData;
    tSfxPackFile *m_pSfxPakLookupData;
    Int16 m_nBankSlotCount;
    Int16 m_nBankCount;
    Int16 m_nSfxPakCount;
    Int16 m_lastBankSlotLoaded;
    Bool8 m_bInitialised;
    // real name unknown: named from its use in CAEBankLoader::LoadBankSlotFile, the bytes all the bank slots take, the
    // last slot's SRAMAddress and NumBytes (was field_18)
    UInt32 m_nBankBufferSize;
    // real name unknown: named from its use in CAEBankLoader::LoadBankSlotFile, which allocates it, and
    // readAudioStreams, which copies the banks into it at their slots' SRAMAddress (was field_1c)
    char *m_pBankBuffer;
    // real name unknown: named from its use in CAEBankLoader::LoadSFXPakLookupFile, each pak file's CdStreamOpen
    // handle, which readAudioStreams reads from (was field_20)
    int32 *m_pPakFileHandles;
    // real name unknown: named from its use in CAEMP3BankLoader::LoadSoundBank and LoadSound, which queue them, and
    // CAEBankLoader::readAudioStreams, which serves them (was field_24)
    tBankRequest m_aRequests[BANK_MAX_REQUESTS];
    // real name unknown: named from its use in CAEBankLoader::readAudioStreams, the ring's oldest request, moved on
    // when it finishes (was field_664)
    Int16 m_nOldestRequest;
    // real name unknown: named from its use in CAEMP3BankLoader::LoadSoundBank, LoadSound and
    // CAEBankLoader::readAudioStreams, the requests queued (was field_666)
    Int16 m_nNumRequests;
    // real name unknown: named from its use in CAEMP3BankLoader::LoadSoundBank and LoadSound, the ring's slot the next
    // request goes in (was field_668)
    Int16 m_nNextRequest;
    // real name unknown: named from its use in CAEBankLoader::readAudioStreams, the CdStream channel it reads on
    // (BANK_CDSTREAM_CHANNEL; was field_66a)
    Int16 m_nStreamChannel;
    // real name unknown: named from its use in CAEBankLoader::readAudioStreams and CAEMP3BankLoader::IsSoundLoaded, the
    // lone sound a bank slot has loaded, -1 for a whole bank (was field_66c). A bank slot's: 60 from the 0x6e4 bytes
    // CAEAudioHardware::Initialise allocates
    Int16 m_aBankSlotSounds[60];
    UInt8 m_RequestRetries[BANK_MAX_REQUESTS];
    UInt8 m_RequestCooldown[BANK_MAX_REQUESTS];
    UInt32 m_AllocFailCount;
    UInt32 m_StreamFailCount;
#ifdef PLATFORM_3DS
    void *m_pReadScratch;
    UInt32 m_nReadScratchSize;
    Bool8 m_bReadScratchInUse;
    // Per bank slot, the last sound given up; scripts stop waiting for it.
    Int16 m_GivenUpBank[60];
    Int16 m_GivenUpSound[60];
    mutable Bool8 m_GivenUpSeen[60];
#endif

public:
    Bool8 Initialise();
    void readAudioStreams();
    // real name unknown: named from what it does: a bank slot's buffer and size (was sub_4DFDE0)
    char *GetBankSlotBuffer(UInt16 BankSlotID, UInt32 *pNumBytes);
    float GetSoundHeadroom(UInt16 SoundID, Int16 BankSlotID);
    void UpdateVirtualChannels(tVirtualChannelSettings *pSettings, Int16 *pSoundLengths, Int16 *pLoopTimes);

protected:
    tBankLookup *GetBankLookup(UInt16 BankID);
    Bool8 LoadBankSlotFile();
    Bool8 LoadBankLookupFile();
    Bool8 LoadSFXPakLookupFile();
    // real name unknown: named from what it does: empties the 50 bank requests (was sub_4dfb60)
    void InitialiseBankRequests();
    // real name unknown: named from what it does: lays the bank slots out in SRAMAddress order (was sub_4dfba0)
    void CalculateBankSlotAddresses();
    void ReleaseBankRequest(int Index);
    void GiveUpBankRequest(int Index);
#ifdef PLATFORM_3DS
    void MarkSoundGivenUp(Int16 BankID, Int16 SoundID, Int16 BankSlotID);
    bool IsSoundGivenUp(Int16 BankID, Int16 SoundID, Int16 BankSlotID) const;
#endif
    void ReleaseReadBuffer(void *pBuffer);
    int FindFreeRequestSlot();
    Bool8 StartBankRequestRead(int Index, UInt32 NumSectors, int32 NextStatus, int &ChannelStatus);
    void HandleBankRequestFailure(int Index, int32 RetryStatus, Bool8 bAllocFailure, UInt32 Bytes);
};
