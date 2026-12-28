// Host test that the start scan of the player's music lists the folders without a request for each file
#include <3ds.h>
#include <windows.h>

#include "Audio/AEAudioUtility.h"
#include "Audio/AEDataStream.h"
#include "Audio/AEStreamThread.h"
#include "Audio/AEUserRadioTrackManager.h"
#include "Audio/AEVorbisDecoder.h"
#include "Core/FileMgr.h"
#include "Core/Timer.h"
#include "FrontEnd/Frontend.h"
#include "RwStuff/MemoryMgr.h"
#include "audio_stats_3ds.h"
#include "memory_3ds.h"
#include "paths_3ds.h"
#include "threads_3ds.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

// The compatibility header sends both through the port's own path search
#undef fopen
#undef mkdir

namespace {

int failures;
int statCalls;
char userFolder[128];
char lastEvent[128];

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

std::string UserPath(const char *name)
{
    return std::string(userFolder) + "/" + name;
}

void WriteUserFile(const char *name)
{
    FILE *file = fopen(UserPath(name).c_str(), "wb");
    CHECK(file != NULL);
    if (file) {
        fwrite("abc", 1, 3, file);
        fclose(file);
    }
}

std::string ReadUserFile(const char *name)
{
    std::string text;
    FILE *file = fopen(UserPath(name).c_str(), "rb");
    if (file) {
        for (int c; (c = fgetc(file)) != EOF;)
            text += (char)c;
        fclose(file);
    }
    return text;
}

}  // namespace

// Counts what the port's file layer asks the card for
extern "C" int stat(const char *path, struct stat *info)
{
    statCalls++;
    return fstatat(AT_FDCWD, path, info, 0);
}

// Stand-ins for the engine and libctru
CMenuManager FrontEndMenuManager;
CMenuManager::CMenuManager() {}
CMenuManager::~CMenuManager() {}
CSprite2d::CSprite2d() {}
CSprite2d::~CSprite2d() {}
uint32 CTimer::m_snTimeInMilliseconds;
char CFileMgr::ms_rootDirName[FILEMGR_DIR_NAME_SIZE];
void *CMemoryMgr::Malloc(size_t size, uint32) { return malloc(size); }
void CMemoryMgr::Free(void *memory) { free(memory); }
char *InitUserDirectories() { return userFolder; }
bool CFileMgr::SetDirMyDocuments() { return true; }
void CFileMgr::SetDir(const char *) {}
s_native CFileMgr::OpenFile(const char *path, const char *mode)
{
    return (s_native)PortOpenPath(path, mode);
}
int32 CFileMgr::Read(s_native id, char *data, int32 size) { return (int32)fread(data, 1, size, (FILE *)id); }
int32 CFileMgr::Write(s_native id, const char *data, int32 size) { return (int32)fwrite(data, 1, size, (FILE *)id); }
bool CFileMgr::Seek(s_native id, int32 offset, int32 origin) { return fseek((FILE *)id, offset, origin) != 0; }
int32 CFileMgr::CloseFile(s_native id) { return fclose((FILE *)id); }
int32 CFileMgr::GetTotalSize(s_native id)
{
    FILE *file = (FILE *)id;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    return (int32)size;
}

bool PortStreamOpenCancelled() { return false; }

Int32 CAEAudioUtility::GetRandomNumberInRange(Int32 from, Int32) { return from; }

CAEDataStream::CAEDataStream(int, char *, int, int, bool) {}
CAEDataStream::~CAEDataStream() {}
bool CAEDataStream::Initialise() { return false; }
size_t CAEDataStream::FillBuffer(void *, size_t) { return 0; }
long CAEDataStream::GetCurrentPosition() { return 0; }
int CAEDataStream::Seek(long, int) { return 0; }
HRESULT CAEDataStream::Read(void *, ULONG, ULONG *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Seek(LARGE_INTEGER, DWORD, ULARGE_INTEGER *) { return E_NOTIMPL; }
HRESULT CAEDataStream::Stat(STATSTG *, DWORD) { return E_NOTIMPL; }
HRESULT CAEDataStream::QueryInterface(REFIID, void **) { return E_NOINTERFACE; }
ULONG CAEDataStream::AddRef() { return 1; }
ULONG CAEDataStream::Release() { return 0; }

CAEVorbisDecoder::CAEVorbisDecoder(CAEDataStream *stream, bool) : CAEStreamingDecoder(stream) {}
CAEVorbisDecoder::~CAEVorbisDecoder() {}
bool CAEVorbisDecoder::Initialise() { return false; }
long CAEVorbisDecoder::FillBuffer(void *, unsigned long) { return 0; }
long CAEVorbisDecoder::GetStreamLengthMs() { return 0; }
long CAEVorbisDecoder::GetStreamPlayTimeMs() { return 0; }
void CAEVorbisDecoder::SetCursor(unsigned long) {}
long CAEVorbisDecoder::GetSampleRate() { return 0; }
int CAEVorbisDecoder::GetStreamID() { return 0; }

std::string ResolvePath(const char *path)
{
    std::string resolved(path);
    for (size_t i = 0; i < resolved.size(); i++) {
        if (resolved[i] == '\\')
            resolved[i] = '/';
    }
    return resolved;
}
FILE *PortOpenPath(const char *path, const char *mode) { return fopen(ResolvePath(path).c_str(), mode); }
FILE *gtasa_fopen(const char *path, const char *mode) { return PortOpenPath(path, mode); }
bool PortPersistReplace(const char *from, const char *to, bool) { return rename(from, to) == 0; }
bool PortTestCore0Requested() { return false; }
void PortDiagEvent(const char *event, const char *detail)
{
    if (strcmp(event, "user tracks") == 0)
        snprintf(lastEvent, sizeof(lastEvent), "%s", detail);
}
void PortDiagFailure(const char *, const char *, int) {}
Thread PortThreadCreate(PortThread, ThreadFunc, void *, size_t, int, bool, PortWorkerStackWatermark *) { return NULL; }
Thread PortThreadCreateCore3Only(PortThread, ThreadFunc, void *, size_t, int, bool, PortWorkerStackWatermark *)
{
    return NULL;
}
bool PortThreadsIsOldCoreMode() { return true; }
bool PortThreadRetire(Thread) { return true; }
void PortThreadReap(Thread) {}

extern "C" {
HRESULT WINAPI CoInitialize(LPVOID) { return S_OK; }
void WINAPI CoUninitialize(void) {}
unsigned long long PortAudioWaitBegin(void) { return 0; }
void PortAudioWaitEnd(PortAudioWaitPlace, unsigned long long, uint32_t) {}
void PortUserTrackStreamLock() {}
void PortUserTrackStreamUnlock() {}
void PortWaitStreamIdle() {}
int PortMemoryWorkerStackAlloc(size_t) { return 0; }
void PortMemoryWorkerStackFree(size_t) {}
void PortMemoryWorkerStackPrepare(PortWorkerStackWatermark *, size_t) {}
void PortMemoryWorkerStackCancel(PortWorkerStackWatermark *) {}
size_t PortMemoryWorkerStackLeave(PortWorkerStackWatermark *) { return 0; }
Thread threadCreate(ThreadFunc, void *, size_t, int, int, bool) { return NULL; }
Thread threadGetCurrent() { return NULL; }
Handle threadGetHandle(Thread) { return 0; }
void threadExit(int) {}
Result svcSetThreadPriority(Handle, s32) { return 0; }
void svcSleepThread(int64_t) {}
u64 svcGetSystemTick() { return 0; }
u64 osGetTime() { return 0; }
osTimeRef_s osGetTimeRef()
{
    osTimeRef_s ref = {0, 0, 0, 0};
    return ref;
}
Result APT_CheckNew3DS(bool *out)
{
    *out = true;
    return 0;
}
void LightLock_Init(LightLock *lock) { *lock = 0; }
void LightLock_Lock(LightLock *) {}
void LightLock_Unlock(LightLock *) {}
void RecursiveLock_Init(RecursiveLock *) {}
void RecursiveLock_Lock(RecursiveLock *) {}
void RecursiveLock_Unlock(RecursiveLock *) {}
void CondVar_Init(CondVar *) {}
void CondVar_Wait(CondVar *, LightLock *) {}
int CondVar_WaitTimeout(CondVar *, LightLock *, s64) { return 0; }
void CondVar_WakeUp(CondVar *, s32) {}
void CondVar_Broadcast(CondVar *) {}
}

int main()
{
    snprintf(userFolder, sizeof(userFolder), "/tmp/gtasa-3ds-autoscan-%ld", (long)getpid());
    const std::string music = UserPath("User Tracks");
    const std::string album = UserPath("User Tracks/Album");
    CHECK(mkdir(userFolder, 0755) == 0);
    CHECK(mkdir(music.c_str(), 0755) == 0);
    CHECK(mkdir(album.c_str(), 0755) == 0);
    static const char *const files[] = {"User Tracks/zeta.ogg", "User Tracks/Alpha.MP3", "User Tracks/cover.jpg",
                                        "User Tracks/Album/two.wav", "User Tracks/Album/One.mp3"};
    for (int i = 0; i < 5; i++)
        WriteUserFile(files[i]);

    // The two index files are looked at, no track is
    CHECK(AEUserRadioTrackManager.SyncAutoScanIfChanged());
    printf("first start: %d requests, %s\n", statCalls, lastEvent);
    CHECK(statCalls <= 2);
    CHECK(strcmp(lastEvent, "auto-scan updated (4 tracks)") == 0);

    // Tracks are numbered by name, a folder in its place among the files
    const std::string listed = ReadUserFile("sa-ufiles.dat");
    const std::string root = std::string(userFolder) + "\\User Tracks\\\\";
    CHECK(listed == root + "Album\\One.mp3" + root + "Album\\two.wav" + root + "Alpha.MP3" + root + "zeta.ogg");
    CHECK(ReadUserFile("sa-utrax.dat").size() == 4 * 12);

    statCalls = 0;
    CHECK(!AEUserRadioTrackManager.SyncAutoScanIfChanged());
    printf("next start: %d requests, %s\n", statCalls, lastEvent);
    CHECK(statCalls <= 2);
    CHECK(strcmp(lastEvent, "auto-scan up to date (4 tracks)") == 0);

    for (int i = 0; i < 5; i++)
        unlink(UserPath(files[i]).c_str());
    unlink(UserPath("sa-ufiles.dat").c_str());
    unlink(UserPath("sa-utrax.dat").c_str());
    rmdir(album.c_str());
    rmdir(music.c_str());
    rmdir(userFolder);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
