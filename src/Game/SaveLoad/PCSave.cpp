#include "pcsave.h"
#include "GenericGameStorage.h"
#include "../Core/FileMgr.h"
#include "../Renderer/font.h"
#include "../Text/messages.h"
#include "../Text/text.h"
#include <ctype.h>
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
static_assert(SAVE_FILE_NAME_LENGTH == PORT_SAVE_SLOT_MAX_NAME_LEN, "save slot cache name size mismatch");
static_assert(SAVE_SLOT_DATE_LENGTH == PORT_SAVE_SLOT_MAX_DATE_LEN, "save slot cache date size mismatch");
static_assert(sizeof(SYSTEMTIME) == PORT_SAVE_SLOT_SAVE_TIME_WORDS * sizeof(unsigned short),
              "save slot cache save time size mismatch");
// A slot of the last listing may hold a save that could not be read.
static bool s_slotUnread;
// Run backup recovery on the first listing and after any failed save.
static bool s_recoveryPending = true;

// Returns false only for a slot without a regular file; sets *pStatOk when stat succeeded.
static bool SlotFileMayExist(const char *pFileName, struct stat *pStat, bool *pStatOk)
{
    memset(pStat, 0, sizeof(*pStat));
    if (pStatOk)
        *pStatOk = false;
    errno = 0;
    if (PortStatPath(pFileName, pStat))
    {
        if (pStatOk)
            *pStatOk = true;
        return S_ISREG(pStat->st_mode);
    }
    if (errno == ENOENT)
        return false;
    memset(pStat, 0, sizeof(*pStat));
    return true;
}

static bool HasSuffixNoCase(const char *pName, size_t Len, const char *pSuffix)
{
    if (Len < 4)
        return false;
    for (size_t i = 0; i < 4; i++)
    {
        if (tolower((unsigned char)pName[Len - 4 + i]) != tolower((unsigned char)pSuffix[i]))
            return false;
    }
    return true;
}

static bool ReadSlotHeader(const char *pFileName, CSimpleVariablesSaveStructure *pData)
{
    s_native FileHandle = CFileMgr::OpenFile(pFileName, "rb");
    if (!FileHandle)
        return false;
    CFileMgr::Seek(FileHandle, SAVE_BLOCK_TAG_LENGTH, 0);
    bool ReadOk = CFileMgr::Read(FileHandle, (char *)pData, sizeof(*pData)) == (int32)sizeof(*pData);
    CFileMgr::CloseFile(FileHandle);
    if (!ReadOk)
        memset(pData, 0, sizeof(*pData));
    return ReadOk;
}

static void CopyMissionName(char *pDst, const char *pSrc)
{
    memcpy(pDst, pSrc, SAVE_MISSION_NAME_LENGTH * sizeof(GxtChar));
    pDst[SAVE_MISSION_NAME_LENGTH] = 0;
}

static void PackSaveTime(unsigned short Out[PORT_SAVE_SLOT_SAVE_TIME_WORDS], const SYSTEMTIME &SaveTime)
{
    memcpy(Out, &SaveTime, sizeof(SaveTime));
}

static void UnpackSaveTime(SYSTEMTIME *pOut, const unsigned short In[PORT_SAVE_SLOT_SAVE_TIME_WORDS])
{
    memcpy(pOut, In, sizeof(*pOut));
}

static void FormatCorruptedName(int32 Slot, char *pOutName)
{
    char *TempCorruptedMessage = TheText.Get("FEC_SLC");
    CMessages::InsertNumberInString(TempCorruptedMessage, Slot + 1, -1, -1, -1, -1, -1, pOutName);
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

// #5738: any slot, where PC took an int8 (eight slots)
Int8 C_PcSave::SaveSlot(int32 SlotNum)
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

// #5738: any slot, where PC took an int8 (eight slots)
bool C_PcSave::DeleteSlot(int32 SlotNumber)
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

// #5738: a save file's slot from its name, GTASAsf<n>.b (any case, n from 1 with no leading 0, GenerateGameFilename's
// form): n - 1, or -1 for any other name
static int32 SaveFileSlot(const char *pName)
{
    const char *pPrefix = "GTASAsf";
    while (*pPrefix)
    {
        if (tolower((unsigned char)*pName++) != tolower((unsigned char)*pPrefix++))
            return -1;
    }
    if (*pName < '1' || *pName > '9')
        return -1;
    int32 Number = 0;
    for (int32 Digits = 0; *pName >= '0' && *pName <= '9'; Digits++)
    {
        if (Digits == 9)
            return -1;
        Number = Number * 10 + (*pName++ - '0');
    }
    if (pName[0] != '.' || tolower((unsigned char)pName[1]) != 'b' || pName[2] != '\0')
        return -1;
    return Number - 1;
}

#ifdef PLATFORM_3DS
static bool IsSaveSidecarName(const char *pName)
{
    size_t Len = strlen(pName);
    if (Len <= 4 || (!HasSuffixNoCase(pName, Len, ".bak") && !HasSuffixNoCase(pName, Len, ".tmp")))
        return false;
    char BaseName[MAX_PATH];
    if (Len - 4 >= sizeof(BaseName))
        return false;
    memcpy(BaseName, pName, Len - 4);
    BaseName[Len - 4] = '\0';
    return SaveFileSlot(BaseName) >= 0;
}
#endif

// #5738 (the user's request, 2026-12-17: "We should support an infinite amount of saves"): PC tried GTASAsf1.b to
// GTASAsf8.b, each into its row of ms_Slots, ms_SlotFileName and ms_SlotSaveDate, and tested every filled one's
// checksum, reading the whole file. Now the user folder is listed once for every GTASAsf<n>.b (so gaps, only sf3 and
// sf12, list as they are), only each file's simple variables are read (its mission name and when it was saved), and
// the list is put in its order (CGenericGameStorage::SortSaveList). The checksum and the date's text are CheckSlot's,
// for a save once its row is first drawn: 500 saves are about 100 MB, which PC's way read each time the menu opened
void C_PcSave::PopulateSlotInfo()
{
    char FileToOpen[MAX_PATH];
    char Pattern[MAX_PATH];
    s_native FileHandle = 0;
    CSimpleVariablesSaveStructure slotData;
    WIN32_FIND_DATAA FindData;

    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;
    CGenericGameStorage::ClearSaveList();

#ifdef PLATFORM_3DS
    bool recoveredUserFiles = false;
    if (s_recoveryPending)
    {
        s_recoveryPending = false;
        recoveredUserFiles = true;
        PortPersistRecoverUserFiles();
    }
    s_slotUnread = false;

    snprintf(Pattern, sizeof(Pattern), "%s*.b*", DefaultPCSaveFileName);
    for (int Pass = 0; Pass < 2; Pass++)
    {
        HANDLE Find = FindFirstFileA(Pattern, &FindData);
        if (Find == INVALID_HANDLE_VALUE)
        {
            if (!recoveredUserFiles)
            {
                recoveredUserFiles = true;
                PortPersistRecoverUserFiles();
                continue;
            }
            return;
        }
        bool sawSidecar = false;
        do
        {
            if (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                continue;
            if (!recoveredUserFiles && IsSaveSidecarName(FindData.cFileName))
            {
                sawSidecar = true;
                continue;
            }
            int32 SlotIndex = SaveFileSlot(FindData.cFileName);
            // one save a number: a folder that matches names without case (the ports') may have two spellings of one
            if (SlotIndex < 0 || CGenericGameStorage::FindSaveSlot(SlotIndex))
                continue;

            GenerateGameFilename(SlotIndex, FileToOpen);
            struct stat slotStat;
            bool statOk = false;
            bool slotExists = SlotFileMayExist(FileToOpen, &slotStat, &statOk);
            int statErr = errno;
            if (!slotExists && !recoveredUserFiles && statErr == ENOENT)
            {
                // Recover stranded .bak files if an earlier save failed between renames.
                recoveredUserFiles = true;
                PortPersistRecoverUserFiles();
                slotExists = SlotFileMayExist(FileToOpen, &slotStat, &statOk);
            }
            if (!slotExists)
                continue;

            CGenericGameStorage::NoteSaveFile(SlotIndex);
            unsigned long long slotSize = (unsigned long long)slotStat.st_size;
            long long slotMtime = (long long)slotStat.st_mtime;

            // Reuse cached slot headers and checked rows when file stat metadata matches.
            if (statOk && PortSaveSlotCacheMatches(&s_slotCache, SlotIndex, true, slotSize, slotMtime))
            {
                int cachedState = SLOT_FILLED;
                char cachedName[SAVE_FILE_NAME_LENGTH];
                char cachedDate[SAVE_SLOT_DATE_LENGTH];
                unsigned short cachedTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
                bool cachedHeaderValid = false;
                bool cachedChecked = false;
                if (PortSaveSlotCacheLoad(&s_slotCache, SlotIndex, &cachedState, cachedName, sizeof(cachedName),
                                          cachedDate, sizeof(cachedDate), cachedTime, &cachedHeaderValid,
                                          &cachedChecked) &&
                    cachedHeaderValid)
                {
                    if (cachedState != SLOT_FREE)
                    {
                        CSaveSlotInfo *pSave = CGenericGameStorage::AddSaveToList(SlotIndex);
                        pSave->State = cachedState;
                        memcpy(pSave->Name, cachedName, sizeof(pSave->Name));
                        UnpackSaveTime(&pSave->SaveTime, cachedTime);
                        if (cachedChecked)
                        {
                            memcpy(pSave->Date, cachedDate, sizeof(pSave->Date));
                            pSave->bChecked = true;
                        }
                    }
                    continue;
                }
            }

            FileHandle = CFileMgr::OpenFile(FileToOpen, "rb");
            if (!FileHandle && !recoveredUserFiles)
            {
                recoveredUserFiles = true;
                PortPersistRecoverUserFiles();
                FileHandle = CFileMgr::OpenFile(FileToOpen, "rb");
                if (FileHandle && !statOk)
                {
                    SlotFileMayExist(FileToOpen, &slotStat, &statOk);
                    slotSize = (unsigned long long)slotStat.st_size;
                    slotMtime = (long long)slotStat.st_mtime;
                }
            }
            if (!FileHandle)
            {
                // Keep the file visible in the list so it is never offered as a free slot.
                CGenericGameStorage::AddSaveToList(SlotIndex);
                PortSaveSlotCacheInvalidate(&s_slotCache, SlotIndex);
                s_slotUnread = true;
                continue;
            }

            // past the first block's tag ("BLOCK")
            CFileMgr::Seek(FileHandle, SAVE_BLOCK_TAG_LENGTH, 0);
            bool headerRead = false;
            // (fix) PC took slotData as read even when the file was shorter (an empty file from a save on a full
            // disk): its mission name and date were whatever the stack held. A short file's are empty, so the slot is
            // listed, and CheckSlot's CheckDataNotCorrupt marks it corrupted
            if (CFileMgr::Read(FileHandle, (char *)&slotData, sizeof(slotData)) != (int32)sizeof(slotData))
                memset(&slotData, 0, sizeof(slotData));
            else
                headerRead = true;
            CFileMgr::CloseFile(FileHandle);

            if (headerRead && strncmp((char *)slotData.m_MissionName, TopLineEmptyFile, sizeof(TopLineEmptyFile) - 1) == 0)
            {
                if (statOk)
                    PortSaveSlotCacheStore(&s_slotCache, SlotIndex, true, slotSize, slotMtime, SLOT_FREE, "", "", NULL,
                                           true, true);
                continue;
            }

            CSaveSlotInfo *pSave = CGenericGameStorage::AddSaveToList(SlotIndex);
            CopyMissionName(pSave->Name, (char *)slotData.m_MissionName);
            pSave->SaveTime = slotData.m_SaveTime;
            if (headerRead && statOk)
            {
                unsigned short saveTimeWords[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
                PackSaveTime(saveTimeWords, pSave->SaveTime);
                PortSaveSlotCacheStore(&s_slotCache, SlotIndex, true, slotSize, slotMtime, SLOT_FILLED, pSave->Name, "",
                                       saveTimeWords, true, false);
            }
            else
            {
                PortSaveSlotCacheInvalidate(&s_slotCache, SlotIndex);
                if (!headerRead &&
                    (!statOk || slotSize >= (unsigned long long)(SAVE_BLOCK_TAG_LENGTH + sizeof(slotData))))
                    s_slotUnread = true;
            }
        } while (FindNextFileA(Find, &FindData));
        FindClose(Find);

        if (sawSidecar && !recoveredUserFiles)
        {
            recoveredUserFiles = true;
            PortPersistRecoverUserFiles();
            CGenericGameStorage::ClearSaveList();
            s_slotUnread = false;
            continue;
        }
        break;
    }
#else
    snprintf(Pattern, sizeof(Pattern), "%s*.b", DefaultPCSaveFileName);
    HANDLE Find = FindFirstFileA(Pattern, &FindData);
    if (Find == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        int32 SlotIndex = SaveFileSlot(FindData.cFileName);
        // one save a number: a folder that matches names without case (the ports') may have two spellings of one
        if (SlotIndex < 0 || CGenericGameStorage::FindSaveSlot(SlotIndex))
            continue;
        CGenericGameStorage::NoteSaveFile(SlotIndex);

        GenerateGameFilename(SlotIndex, FileToOpen);
        FileHandle = CFileMgr::OpenFile(FileToOpen, "rb");
        if (FileHandle)
        {
            // past the first block's tag ("BLOCK")
            CFileMgr::Seek(FileHandle, SAVE_BLOCK_TAG_LENGTH, 0);
            // (fix) PC took slotData as read even when the file was shorter (an empty file from a save on a full
            // disk): its mission name and date were whatever the stack held. A short file's are empty, so the slot is
            // listed, and CheckSlot's CheckDataNotCorrupt marks it corrupted
            if (CFileMgr::Read(FileHandle, (char *)&slotData, sizeof(slotData)) != (int32)sizeof(slotData))
                memset(&slotData, 0, sizeof(slotData));
            if (strncmp((char *)slotData.m_MissionName, TopLineEmptyFile, sizeof(TopLineEmptyFile) - 1) != 0)
            {
                CSaveSlotInfo *pSave = CGenericGameStorage::AddSaveToList(SlotIndex);
                CopyMissionName(pSave->Name, (char *)slotData.m_MissionName);
                pSave->SaveTime = slotData.m_SaveTime;
            }
            CFileMgr::CloseFile(FileHandle);
        }
    } while (FindNextFileA(Find, &FindData));
    FindClose(Find);
#endif

    CGenericGameStorage::SortSaveList();
}

// #5738: PC's PopulateSlotInfo's second half, for one save, once (pSave->bChecked): the whole file's checksum, then the
// date and time its row shows, or FEC_SLC's text in place of its name if it's corrupted (PC's: the slot stays
// SLOT_FILLED, and loading it says so). It runs when the row is first drawn, so what a load in progress keeps is
// kept: the file names CheckSlotDataValid set for GenericLoad, and the error code a failed load or save left for its
// message. Each check starts with no error, where PC's checks shared one: a read error in one slot marked every slot
// after it corrupted
void C_PcSave::CheckSlot(CSaveSlotInfo *pSave)
{
    if (!pSave || pSave->bChecked)
        return;

    char FileToOpen[MAX_PATH];
    char SaveDateTime[SAVE_SLOT_DATE_LENGTH];
    char LoadFileName[SAVE_FILE_NAME_LENGTH];
    char LoadFileNameWithPath[SAVE_FILE_NAME_LENGTH];
    const char *MonthName = "???";
    int SavedErrorCode = ErrorCode;

    memcpy(LoadFileName, CGenericGameStorage::ms_LoadFileName, sizeof(LoadFileName));
    memcpy(LoadFileNameWithPath, CGenericGameStorage::ms_LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
    ErrorCode = NO_ERR_SUCCESS;

    GenerateGameFilename(pSave->Slot, FileToOpen);
#ifdef PLATFORM_3DS
    struct stat slotStat;
    bool statOk = false;
    bool slotExists = SlotFileMayExist(FileToOpen, &slotStat, &statOk);
    unsigned long long slotSize = (unsigned long long)slotStat.st_size;
    long long slotMtime = (long long)slotStat.st_mtime;

    if (!slotExists)
    {
        FormatCorruptedName(pSave->Slot, pSave->Name);
        pSave->Date[0] = '\0';
        PortSaveSlotCacheInvalidate(&s_slotCache, pSave->Slot);
        s_slotUnread = true;
        memcpy(CGenericGameStorage::ms_LoadFileName, LoadFileName, sizeof(LoadFileName));
        memcpy(CGenericGameStorage::ms_LoadFileNameWithPath, LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
        ErrorCode = SavedErrorCode;
        return;
    }

    bool haveCachedHeader = false;
    if (statOk && PortSaveSlotCacheMatches(&s_slotCache, pSave->Slot, true, slotSize, slotMtime))
    {
        int cachedState = SLOT_FILLED;
        char cachedName[SAVE_FILE_NAME_LENGTH];
        char cachedDate[SAVE_SLOT_DATE_LENGTH];
        unsigned short cachedTime[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
        bool cachedHeaderValid = false;
        bool cachedChecked = false;
        if (PortSaveSlotCacheLoad(&s_slotCache, pSave->Slot, &cachedState, cachedName, sizeof(cachedName), cachedDate,
                                  sizeof(cachedDate), cachedTime, &cachedHeaderValid, &cachedChecked))
        {
            if (cachedChecked)
            {
                pSave->State = cachedState;
                memcpy(pSave->Name, cachedName, sizeof(pSave->Name));
                memcpy(pSave->Date, cachedDate, sizeof(pSave->Date));
                UnpackSaveTime(&pSave->SaveTime, cachedTime);
                pSave->bChecked = true;
                memcpy(CGenericGameStorage::ms_LoadFileName, LoadFileName, sizeof(LoadFileName));
                memcpy(CGenericGameStorage::ms_LoadFileNameWithPath, LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
                ErrorCode = SavedErrorCode;
                return;
            }
            if (cachedHeaderValid)
            {
                memcpy(pSave->Name, cachedName, sizeof(pSave->Name));
                UnpackSaveTime(&pSave->SaveTime, cachedTime);
                haveCachedHeader = true;
            }
        }
    }

    bool headerRead = haveCachedHeader;
    bool headerTruncated = false;
    if (!headerRead)
    {
        CSimpleVariablesSaveStructure slotData;
        if (ReadSlotHeader(FileToOpen, &slotData))
        {
            CopyMissionName(pSave->Name, (char *)slotData.m_MissionName);
            pSave->SaveTime = slotData.m_SaveTime;
            headerRead = true;
            if (statOk)
            {
                unsigned short saveTimeWords[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
                PackSaveTime(saveTimeWords, pSave->SaveTime);
                PortSaveSlotCacheStore(&s_slotCache, pSave->Slot, true, slotSize, slotMtime, pSave->State, pSave->Name,
                                       "", saveTimeWords, true, false);
            }
        }
        else if (statOk && slotSize < (unsigned long long)(SAVE_BLOCK_TAG_LENGTH + sizeof(slotData)))
        {
            headerTruncated = true;
        }
    }

    // Without its header the slot has no name to show, whatever the check says.
    bool checkOk = headerRead && CGenericGameStorage::CheckDataNotCorrupt(pSave->Slot, FileToOpen);
    bool readComplete =
        statOk && ((headerTruncated && !headerRead) ||
                   (headerRead && ErrorCode == NO_ERR_SUCCESS && CGenericGameStorage::ms_FileSize == slotSize));

    if (!checkOk)
    {
        FormatCorruptedName(pSave->Slot, pSave->Name);
        pSave->Date[0] = '\0';
        if (readComplete)
        {
            unsigned short saveTimeWords[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
            PackSaveTime(saveTimeWords, pSave->SaveTime);
            pSave->bChecked = true;
            PortSaveSlotCacheStore(&s_slotCache, pSave->Slot, true, slotSize, slotMtime, pSave->State, pSave->Name, "",
                                   saveTimeWords, true, true);
        }
        else
        {
            if (!headerRead)
                PortSaveSlotCacheInvalidate(&s_slotCache, pSave->Slot);
            s_slotUnread = true;
        }
    }
    else
    {
        SYSTEMTIME SaveTime = pSave->SaveTime;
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
        if (MonthName == NULL)
            MonthName = "???";
        snprintf(SaveDateTime, SAVE_SLOT_DATE_LENGTH, "%02d %s %04d %02d:%02d:%02d", SaveTime.wDay, MonthName,
                 SaveTime.wYear, SaveTime.wHour, SaveTime.wMinute, SaveTime.wSecond);
        AsciiToGxtChar(SaveDateTime, pSave->Date);

        if (readComplete)
        {
            unsigned short saveTimeWords[PORT_SAVE_SLOT_SAVE_TIME_WORDS];
            PackSaveTime(saveTimeWords, pSave->SaveTime);
            pSave->bChecked = true;
            PortSaveSlotCacheStore(&s_slotCache, pSave->Slot, true, slotSize, slotMtime, pSave->State, pSave->Name,
                                   pSave->Date, saveTimeWords, true, true);
        }
        else
        {
            s_slotUnread = true;
        }
    }
#else
    pSave->bChecked = true;
    if (!CGenericGameStorage::CheckDataNotCorrupt(pSave->Slot, FileToOpen))
    {
        // Android's text nests the Get call as the first argument, but the DWARF has this variable: cl evaluates
        // arguments right to left, and the original calls Get before any push
        FormatCorruptedName(pSave->Slot, pSave->Name);
    }
    else
    {
        SYSTEMTIME SaveTime = pSave->SaveTime;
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
        // (fix) a month outside 1-12 (a save whose header is damaged but whose checksum holds) left MonthName NULL for
        // sprintf's %s
        if (MonthName == NULL)
            MonthName = "???";
        snprintf(SaveDateTime, SAVE_SLOT_DATE_LENGTH, "%02d %s %04d %02d:%02d:%02d", SaveTime.wDay, MonthName,
                 SaveTime.wYear, SaveTime.wHour, SaveTime.wMinute, SaveTime.wSecond);
        AsciiToGxtChar(SaveDateTime, pSave->Date);
    }
#endif

    memcpy(CGenericGameStorage::ms_LoadFileName, LoadFileName, sizeof(LoadFileName));
    memcpy(CGenericGameStorage::ms_LoadFileNameWithPath, LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
    ErrorCode = SavedErrorCode;
}

#ifdef PLATFORM_3DS
void C_PcSave::RetryUnreadSlots()
{
    if (s_slotUnread)
        PopulateSlotInfo();
}

void C_PcSave::InvalidateSlotCache()
{
    PortSaveSlotCacheInvalidateAll(&s_slotCache);
    s_slotUnread = true;
}
#endif
