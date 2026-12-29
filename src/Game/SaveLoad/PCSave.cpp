#include "pcsave.h"
#include "GenericGameStorage.h"
#include "../Core/FileMgr.h"
#include "../Renderer/font.h"
#include "../Text/messages.h"
#include "../Text/text.h"
#include <stdio.h>
#include <string.h>
// the original's file works out Camera.h and handlingMgr.h's constants at startup (851c30-851cd0, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

// InitUserDirectories, not in Android: PC calls it where Android calls CFileMgr::SetDirMyDocuments
#include "../win/osw.h"
#ifdef PLATFORM_3DS
#include "paths_public_3ds.h"
#include "save_slot_cache_3ds.h"
#include <errno.h>
#include <sys/stat.h>
#endif

C_PcSave PcSaveHelper;
// in .bss here, where Android initialises it to "GTASAsf"
char DefaultPCSaveFileName[MAX_PATH];
char TopLineEmptyFile[27] = "THIS FILE IS NOT VALID YET";
#ifdef PLATFORM_3DS
// Cache slot metadata across menu visits to avoid redundant SD card checksum reads.
static PortSaveSlotCache s_slotCache;
static_assert(NUM_SAVE_SLOTS == PORT_SAVE_SLOT_MAX_SLOTS, "save slot cache slot count mismatch");
static_assert(SAVE_FILE_NAME_LENGTH == PORT_SAVE_SLOT_MAX_NAME_LEN, "save slot cache name size mismatch");
static_assert(SAVE_SLOT_DATE_LENGTH == PORT_SAVE_SLOT_MAX_DATE_LEN, "save slot cache date size mismatch");
// A slot of the last listing may hold a save that could not be read.
static bool s_slotUnread;
// Run backup recovery on the first listing and after any failed save.
static bool s_recoveryPending = true;

// Returns false only for a slot without a file; a failed answer leaves size and time at zero.
static bool SlotFileMayExist(const char *pFileName, struct stat *pStat)
{
    memset(pStat, 0, sizeof(*pStat));
    errno = 0;
    if (PortStatPath(pFileName, pStat))
        return S_ISREG(pStat->st_mode);
    if (errno == ENOENT)
        return false;
    memset(pStat, 0, sizeof(*pStat));
    return true;
}
#endif

// The numbers left bare in this file (#4452) are Android's literals too: TopLineEmptyFile's size (its text and NUL),
// DeleteSlot's unused 300000 (the DWARF's constant) and the months 1 to 12 of the save's date, each with its MONTHn key

// (fix) PC's sprintf calls here wrote the user's folder and a slot's name into MAX_PATH buffers unbounded: a folder near
// MAX_PATH long ran past them. Each is bounded (a name cut short is a file that won't open, which the menu reports)
void C_PcSave::SetSaveDirectory(const char *pDirName)
{
    snprintf(DefaultPCSaveFileName, sizeof(DefaultPCSaveFileName), "%s\\%s", pDirName, "GTASAsf");
}

Int8 C_PcSave::SaveSlot(int8 SlotNum)
{
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
    // Refused before the game heals the player and moves its clock for a save.
    if (PortTestSaveRefused("save", SlotNum))
        return SAVE_NOT_SUCCESS_WRITE_ERR;
#endif
#ifdef PLATFORM_3DS
    PortSaveSlotCacheInvalidate(&s_slotCache, SlotNum);
#endif
    CGenericGameStorage::MakeValidSaveName(SlotNum);
    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;
    InitUserDirectories();
    CGenericGameStorage::DoGameSpecificStuffBeforeSave();

    if (CGenericGameStorage::GenericSave(0))
        return NO_ERR_SUCCESS;

#ifdef PLATFORM_3DS
    s_recoveryPending = true;
#endif
    return SAVE_NOT_SUCCESS_WRITE_ERR;
}

void C_PcSave::GenerateGameFilename(int SlotIndex, char *pString)
{
    snprintf(pString, MAX_PATH, "%s%i%s", DefaultPCSaveFileName, SlotIndex + 1, ".b");  // callers' are MAX_PATH long
}

bool C_PcSave::DeleteSlot(int8 SlotNumber)
{
#if defined(PLATFORM_3DS) && defined(GTASA_3DS_TEST_HARNESS)
    if (PortTestSaveRefused("delete", SlotNumber))
        return false;
#endif
#ifdef PLATFORM_3DS
    PortSaveSlotCacheInvalidate(&s_slotCache, SlotNumber);
#endif
    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;

    char FileToUse[MAX_PATH];
    s_native FileHandle = 0;
    int AmountWritten = 0;  // AmountWritten, AmountToGo unused: libGTASA's DWARF (452 const 0, 453 const 300000)
    int AmountToGo = 300000;

    snprintf(FileToUse, sizeof(FileToUse), "%s%i.b", DefaultPCSaveFileName, SlotNumber + 1);

    DeleteFileA(FileToUse);
#ifdef PLATFORM_3DS
    PortPersistRemoveSidecars(FileToUse);
#endif

    FileHandle = CFileMgr::OpenFile(FileToUse, "rb");
    if (FileHandle)
    {
        CFileMgr::CloseFile(FileHandle);
        return false;
    }

    return true;
}

// the file's out-of-line copies of GetSlotPC (619020) and GetSlotFileNamePC (619030) show it used them, but not where:
// they're used here for every ms_Slots write and ms_SlotFileName access, which compile the same as the arrays.
// GetSlotPC is libGTASA's (GenericGameStorage.h:202, returning int32 *), which Android's text never calls
void C_PcSave::PopulateSlotInfo()
{
    char FileToOpen[MAX_PATH];
    char SaveDateTime[SAVE_SLOT_DATE_LENGTH];
    int SlotIndex;
    s_native FileHandle = 0;
    const char *MonthName = "???";
    bool FileDataNotCorrupt = true;  // unused: libGTASA's DWARF (202, const 1)
    char *TempCorruptedMessage;  // the original's DWARF names it and declares it here
    CSimpleVariablesSaveStructure slotData;

    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;

    for (SlotIndex = 0; SlotIndex < NUM_SAVE_SLOTS; SlotIndex++)
    {
        *CGenericGameStorage::GetSlotPC(SlotIndex) = SLOT_FREE;
        CGenericGameStorage::GetSlotFileNamePC(SlotIndex)[0] = 0;
        CGenericGameStorage::ms_SlotSaveDate[SlotIndex][0] = 0;
    }

#ifdef PLATFORM_3DS
    bool recoveredUserFiles = false;
    if (s_recoveryPending)
    {
        recoveredUserFiles = true;
        if (PortPersistRecoverUserFiles())
            s_recoveryPending = false;
    }
    s_slotUnread = s_recoveryPending;
#endif
    for (SlotIndex = 0; SlotIndex < NUM_SAVE_SLOTS; SlotIndex++)
    {
        GenerateGameFilename(SlotIndex, FileToOpen);

#ifdef PLATFORM_3DS
        struct stat slotStat;
        bool slotExists = SlotFileMayExist(FileToOpen, &slotStat);
        if (!slotExists && !recoveredUserFiles)
        {
            // Recover stranded .bak files if an earlier save failed between renames.
            recoveredUserFiles = true;
            if (!PortPersistRecoverUserFiles())
            {
                s_recoveryPending = true;
                s_slotUnread = true;
            }
            slotExists = SlotFileMayExist(FileToOpen, &slotStat);
        }
        if (!slotExists)
        {
            char slotPath[MAX_PATH];
            snprintf(slotPath, sizeof(slotPath), "%s/GTASAsf%d.b", PortGameUserDirectory(), SlotIndex + 1);
            if (PortPersistOnlyBackup(slotPath))
            {
                // Keep stranded backups unreadable instead of offering the slot as free.
                *CGenericGameStorage::GetSlotPC(SlotIndex) = SLOT_FILLED;
                s_recoveryPending = true;
                s_slotUnread = true;
                PortSaveSlotCacheInvalidate(&s_slotCache, SlotIndex);
                continue;
            }
            *CGenericGameStorage::GetSlotPC(SlotIndex) = SLOT_FREE;
            CGenericGameStorage::GetSlotFileNamePC(SlotIndex)[0] = 0;
            CGenericGameStorage::ms_SlotSaveDate[SlotIndex][0] = 0;
            PortSaveSlotCacheInvalidate(&s_slotCache, SlotIndex);
            continue;
        }
        unsigned long long slotSize = (unsigned long long)slotStat.st_size;
        long long slotMtime = (long long)slotStat.st_mtime;
        if (PortSaveSlotCacheMatches(&s_slotCache, SlotIndex, true, slotSize, slotMtime))
        {
            int cachedState = SLOT_FREE;
            if (PortSaveSlotCacheLoad(&s_slotCache, SlotIndex, &cachedState,
                                      CGenericGameStorage::GetSlotFileNamePC(SlotIndex), SAVE_FILE_NAME_LENGTH,
                                      CGenericGameStorage::ms_SlotSaveDate[SlotIndex], SAVE_SLOT_DATE_LENGTH))
            {
                *CGenericGameStorage::GetSlotPC(SlotIndex) = cachedState;
                continue;
            }
        }
        bool headerRead = false;
#endif

        FileHandle = CFileMgr::OpenFile(FileToOpen, "rb");

        if (FileHandle)
        {
            // past the first block's tag ("BLOCK")
            CFileMgr::Seek(FileHandle, SAVE_BLOCK_TAG_LENGTH, 0);
            // (fix) PC took slotData as read even when the file was shorter (an empty file from a save on a full
            // disk): its mission name and date were whatever the stack held. A short file's are empty, so the slot is
            // listed, and CheckDataNotCorrupt below marks it corrupted
            if (CFileMgr::Read(FileHandle, (char *)&slotData, sizeof(slotData)) != (int32)sizeof(slotData))
                memset(&slotData, 0, sizeof(slotData));
#ifdef PLATFORM_3DS
            else
                headerRead = true;
#endif
            if (strncmp((char *)slotData.m_MissionName, TopLineEmptyFile, sizeof(TopLineEmptyFile) - 1) != 0)
            {
                *CGenericGameStorage::GetSlotPC(SlotIndex) = SLOT_FILLED;
                memcpy(CGenericGameStorage::GetSlotFileNamePC(SlotIndex), slotData.m_MissionName,
                       SAVE_MISSION_NAME_LENGTH * sizeof(GxtChar));
                CGenericGameStorage::GetSlotFileNamePC(SlotIndex)[SAVE_MISSION_NAME_LENGTH] = 0;
            }
            CFileMgr::CloseFile(FileHandle);
        }
#ifdef PLATFORM_3DS
        else
            // The slot has a file, so a save must not be offered this place as free.
            *CGenericGameStorage::GetSlotPC(SlotIndex) = SLOT_FILLED;
#endif

        if (CGenericGameStorage::GetSlot(SlotIndex) == SLOT_FILLED)
        {
#ifdef PLATFORM_3DS
            // Without its header the slot has no name to show, whatever the check says.
            if (!headerRead || !CGenericGameStorage::CheckDataNotCorrupt(SlotIndex, FileToOpen))
#else
            if (!CGenericGameStorage::CheckDataNotCorrupt(SlotIndex, FileToOpen))
#endif
            {
                // Android's text nests the Get call as the first argument, but the DWARF has this variable: cl evaluates
                // arguments right to left, and the original calls Get before any push
                TempCorruptedMessage = TheText.Get("FEC_SLC");
                CMessages::InsertNumberInString(TempCorruptedMessage, SlotIndex + 1, -1, -1, -1, -1, -1,
                                                CGenericGameStorage::GetSlotFileNamePC(SlotIndex));
            }
            else
            {
                // the original's own copy: it copies the 16-byte SYSTEMTIME into a frame slot of its own before the
                // switch (reading slotData's in place is 287 bytes off). PC-only code: the DWARF's body is Android's
                SYSTEMTIME SaveTime = slotData.m_SaveTime;
                MonthName = "???";
                switch (SaveTime.wMonth)
                {
                case 1:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH1"));
                    break;
                case 2:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH2"));
                    break;
                case 3:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH3"));
                    break;
                case 4:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH4"));
                    break;
                case 5:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH5"));
                    break;
                case 6:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH6"));
                    break;
                case 7:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH7"));
                    break;
                case 8:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH8"));
                    break;
                case 9:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH9"));
                    break;
                case 10:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH10"));
                    break;
                case 11:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH11"));
                    break;
                case 12:
                    MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH12"));
                    break;
                default:
                    MonthName = "???";
                    break;
                }
                if (!MonthName)
                    MonthName = "???";
                snprintf(SaveDateTime, SAVE_SLOT_DATE_LENGTH, "%02d %s %04d %02d:%02d:%02d", SaveTime.wDay, MonthName,
                         SaveTime.wYear, SaveTime.wHour, SaveTime.wMinute, SaveTime.wSecond);
                AsciiToGxtChar(SaveDateTime, CGenericGameStorage::ms_SlotSaveDate[SlotIndex]);
            }
        }

#ifdef PLATFORM_3DS
        // Only a result from the whole file is remembered, since a failed read may pass.
        if (headerRead && PcSaveHelper.ErrorCode == NO_ERR_SUCCESS && CGenericGameStorage::ms_FileSize == slotSize)
        {
            PortSaveSlotCacheStore(&s_slotCache, SlotIndex, true, slotSize, slotMtime,
                                   CGenericGameStorage::GetSlot(SlotIndex),
                                   CGenericGameStorage::GetSlotFileNamePC(SlotIndex),
                                   CGenericGameStorage::ms_SlotSaveDate[SlotIndex]);
        }
        else
        {
            PortSaveSlotCacheInvalidate(&s_slotCache, SlotIndex);
            s_slotUnread = true;
        }
#endif
    }
}

#ifdef PLATFORM_3DS
void C_PcSave::RetryUnreadSlots()
{
    if (s_slotUnread)
        PopulateSlotInfo();
}
#endif
