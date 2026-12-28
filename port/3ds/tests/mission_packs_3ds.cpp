// Host test for mission pack list scanning bounds and file cleanup.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef uint8_t bool8;
typedef uint8_t uint8;
typedef int32_t int32;
typedef intptr_t s_native;

static int failures;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL line %d: %s\n", __LINE__, #cond);                                                             \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

enum { NUM_MISSION_PACKS = 25 };

static char gString[256];
static const char *s_packFiles[NUM_MISSION_PACKS];
static size_t s_packLengths[NUM_MISSION_PACKS];
static int s_openCount;
static int s_closeCount;
static int s_shortReadAfter = -1;
static int s_readCount;

struct FakeFile {
    const char *data;
    size_t len;
    size_t pos;
};
static FakeFile s_slots[4];
static int s_nextSlot;

struct CMenuManager {
    struct MissionPackStruct {
        uint8 id;
        char name[260];
    };
    MissionPackStruct MissionPack[NUM_MISSION_PACKS];
    unsigned char canary[64];
};

static bool PortStatPath(const char *path, struct stat *info)
{
    if (strcmp(path, "MPACK") != 0)
        return false;
    memset(info, 0, sizeof(*info));
    info->st_mode = S_IFDIR;
    return true;
}

struct CFileMgr {
    static bool SetDirMyDocuments() { return true; }
    static s_native OpenFile(const char *name, const char *)
    {
        int idx = -1;
        if (sscanf(name, "MPACK//MPACK%d//MPACK.DAT", &idx) != 1 || idx < 0 || idx >= NUM_MISSION_PACKS)
            return 0;
        if (!s_packFiles[idx])
            return 0;
        s_openCount++;
        FakeFile &f = s_slots[s_nextSlot & 3];
        s_nextSlot++;
        f.data = s_packFiles[idx];
        f.len = s_packLengths[idx];
        f.pos = 0;
        return (s_native)&f;
    }
    static int32 GetTotalSize(s_native fid) { return (int32)((FakeFile *)fid)->len; }
    static int32 Read(s_native fid, char *buf, int32 size)
    {
        FakeFile *f = (FakeFile *)fid;
        if (s_shortReadAfter >= 0 && s_readCount >= s_shortReadAfter)
            return 0;
        if (f->pos >= f->len)
            return 0;
        size_t avail = f->len - f->pos;
        size_t take = (size_t)size < avail ? (size_t)size : avail;
        memcpy(buf, f->data + f->pos, take);
        f->pos += take;
        s_readCount++;
        return (int32)take;
    }
    static int32 CloseFile(s_native)
    {
        s_closeCount++;
        return 0;
    }
};

#include "mission_packs_source.inc"

static void Reset()
{
    memset(s_packFiles, 0, sizeof(s_packFiles));
    memset(s_packLengths, 0, sizeof(s_packLengths));
    s_openCount = 0;
    s_closeCount = 0;
    s_shortReadAfter = -1;
    s_readCount = 0;
}

static bool CanaryIntact(const CMenuManager &menu)
{
    for (size_t i = 0; i < sizeof(menu.canary); i++) {
        if (menu.canary[i] != 0xA5)
            return false;
    }
    return true;
}

int main()
{
    // Case 1: One file containing 28 packs stops at 25 without touching canary bytes.
    Reset();
    char singleBuf[2048];
    size_t pos = 0;
    for (int i = 0; i < 28; i++)
        pos += (size_t)snprintf(singleBuf + pos, sizeof(singleBuf) - pos, "%d#Pack%d#\n", i + 1, i + 1);
    s_packFiles[0] = singleBuf;
    s_packLengths[0] = pos;

    CMenuManager menu;
    memset(&menu, 0, sizeof(menu));
    memset(menu.canary, 0xA5, sizeof(menu.canary));
    CHECK(PortFrontendScanMissionPacks(&menu));
    CHECK(CanaryIntact(menu));
    CHECK(s_openCount == 1 && s_closeCount == 1);
    CHECK(menu.MissionPack[0].id == 1 && strcmp(menu.MissionPack[0].name, "Pack1") == 0);
    CHECK(menu.MissionPack[24].id == 25 && strcmp(menu.MissionPack[24].name, "Pack25") == 0);

    // Case 2: 25 files with 2 packs each stop after 25 packs and close every opened file.
    Reset();
    char pairBuf[NUM_MISSION_PACKS][64];
    for (int i = 0; i < NUM_MISSION_PACKS; i++) {
        s_packLengths[i] =
            (size_t)snprintf(pairBuf[i], sizeof(pairBuf[i]), "%d#File%dA#%d#File%dB#", i * 2 + 1, i, i * 2 + 2, i);
        s_packFiles[i] = pairBuf[i];
    }
    memset(&menu, 0, sizeof(menu));
    memset(menu.canary, 0xA5, sizeof(menu.canary));
    CHECK(PortFrontendScanMissionPacks(&menu));
    CHECK(CanaryIntact(menu));
    CHECK(s_openCount == s_closeCount);
    CHECK(s_openCount == 13);
    CHECK(menu.MissionPack[24].id == 25 && strcmp(menu.MissionPack[24].name, "File12A") == 0);

    // Case 3: Name exceeding 255 bytes is clamped cleanly without wrapping or overflowing.
    Reset();
    char longBuf[400];
    memcpy(longBuf, "7#", 2);
    memset(longBuf + 2, 'Z', 300);
    longBuf[302] = '#';
    longBuf[303] = '\0';
    s_packFiles[0] = longBuf;
    s_packLengths[0] = 303;
    memset(&menu, 0, sizeof(menu));
    memset(menu.canary, 0xA5, sizeof(menu.canary));
    CHECK(PortFrontendScanMissionPacks(&menu));
    CHECK(CanaryIntact(menu));
    CHECK(menu.MissionPack[0].id == 7);
    CHECK(strlen(menu.MissionPack[0].name) == 255);
    CHECK(s_openCount == 1 && s_closeCount == 1);

    // Case 4: Short read stops scanning immediately and closes the file.
    Reset();
    s_packFiles[0] = "9#Half#";
    s_packLengths[0] = 7;
    s_shortReadAfter = 3;
    memset(&menu, 0, sizeof(menu));
    memset(menu.canary, 0xA5, sizeof(menu.canary));
    CHECK(PortFrontendScanMissionPacks(&menu));
    CHECK(CanaryIntact(menu));
    CHECK(s_openCount == 1 && s_closeCount == 1);
    CHECK(menu.MissionPack[0].id == 9 && menu.MissionPack[0].name[0] == '\0');

    if (failures) {
        printf("mission_packs_3ds: %d failed\n", failures);
        return 1;
    }
    printf("mission_packs_3ds: ok\n");
    return 0;
}
