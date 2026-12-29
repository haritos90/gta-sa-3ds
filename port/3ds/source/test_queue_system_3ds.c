// Built with -fshort-enums -fno-lto to match libctru's enum ABI.
#ifdef GTASA_3DS_TEST_HARNESS
#include "test_queue_3ds.h"

#include <3ds.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(__ARM_SIZEOF_MINIMAL_ENUM == 1, "test_queue_system_3ds requires -fshort-enums");

#ifndef GTASA_3DS_CIA_UNIQUE_ID
#error "GTASA_3DS_CIA_UNIQUE_ID must be defined for test_queue_system_3ds.c"
#endif

static const uint32_t MAX_INSTALLED_TITLES = 4096u;

static void SetReason(char *reason, size_t reasonSize, const char *text)
{
    if (reason && reasonSize)
        snprintf(reason, reasonSize, "%s", text ? text : "");
}

// Verify this process runs as our installed CIA under a registered HOME Menu.
static int CheckInstalledCiaContext(u64 *outOwnTid, char *reason, size_t reasonSize)
{
    u64 ownTid = 0;
    const u64 expectedTid = 0x0004000000000000ULL | ((u64)GTASA_3DS_CIA_UNIQUE_ID << 8);
    Result res = APT_GetProgramID(&ownTid);
    if (R_FAILED(res)) {
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "APT_GetProgramID failed 0x%08lX", (unsigned long)res);
        return 0;
    }
    if (ownTid != expectedTid) {
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "not installed CIA tid=%016llX expected=%016llX",
                     (unsigned long long)ownTid, (unsigned long long)expectedTid);
        return 0;
    }

    APT_AppletPos outPos = APTPOS_NONE;
    NS_APPID reqAppId = APPID_NONE;
    NS_APPID menuAppId = APPID_NONE;
    NS_APPID activeAppId = APPID_NONE;
    res = APT_GetAppletManInfo(APTPOS_NONE, &outPos, &reqAppId, &menuAppId, &activeAppId);
    if (R_FAILED(res) || menuAppId == APPID_NONE) {
        SetReason(reason, reasonSize, "HOME Menu applet id unavailable");
        return 0;
    }

    bool registered = false;
    res = APT_IsRegistered(menuAppId, &registered);
    if (R_FAILED(res) || !registered) {
        SetReason(reason, reasonSize, "HOME Menu not registered");
        return 0;
    }

    if (outOwnTid)
        *outOwnTid = ownTid;
    return 1;
}

static int CheckTitleInstalled(uint64_t targetTid, uint8_t media, char *reason, size_t reasonSize)
{
    FS_MediaType mediaType = (media == PORT_TEST_QUEUE_MEDIA_NAND) ? MEDIATYPE_NAND : MEDIATYPE_SD;
    Result res = amInit();
    if (R_FAILED(res)) {
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "amInit failed 0x%08lX", (unsigned long)res);
        return 0;
    }

    u32 count = 0;
    res = AM_GetTitleCount(mediaType, &count);
    if (R_FAILED(res) || count == 0 || count > MAX_INSTALLED_TITLES) {
        amExit();
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "AM_GetTitleCount res=0x%08lX count=%lu",
                     (unsigned long)res, (unsigned long)count);
        return 0;
    }

    u64 *ids = (u64 *)malloc((size_t)count * sizeof(u64));
    if (!ids) {
        amExit();
        SetReason(reason, reasonSize, "out of memory listing installed titles");
        return 0;
    }

    u32 readCount = 0;
    res = AM_GetTitleList(&readCount, mediaType, count, ids);
    int found = 0;
    if (R_SUCCEEDED(res)) {
        for (u32 i = 0; i < readCount; i++) {
            if (ids[i] == targetTid) {
                found = 1;
                break;
            }
        }
    }
    free(ids);
    amExit();

    if (R_FAILED(res)) {
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "AM_GetTitleList failed 0x%08lX", (unsigned long)res);
        return 0;
    }
    if (!found) {
        if (reason && reasonSize)
            snprintf(reason, reasonSize, "target %016llX not installed on media=%u",
                     (unsigned long long)targetTid, (unsigned)media);
        return 0;
    }
    return 1;
}

int PortTestQueueArmSelfRestart(char *reason, size_t reasonSize)
{
    u64 ownTid = 0;
    if (!CheckInstalledCiaContext(&ownTid, reason, reasonSize))
        return 0;
    aptSetChainloaderToSelf();
    SetReason(reason, reasonSize, "armed");
    return 1;
}

int PortTestQueueArmReturn(uint64_t targetTid, uint8_t media, char *reason, size_t reasonSize)
{
    u64 ownTid = 0;
    if (!CheckInstalledCiaContext(&ownTid, reason, reasonSize))
        return 0;
    if ((targetTid >> 32) != 0x00040000ULL) {
        SetReason(reason, reasonSize, "return title is not an application");
        return 0;
    }
    if (targetTid == ownTid) {
        SetReason(reason, reasonSize, "return title matches running application");
        return 0;
    }
    if (media != PORT_TEST_QUEUE_MEDIA_NAND && media != PORT_TEST_QUEUE_MEDIA_SD) {
        SetReason(reason, reasonSize, "return media must be NAND or SD");
        return 0;
    }
    if (!CheckTitleInstalled(targetTid, media, reason, reasonSize))
        return 0;

    aptSetChainloader(targetTid, media);
    SetReason(reason, reasonSize, "armed");
    return 1;
}

int PortTestQueueReceiveCallerTid(uint64_t *outTid)
{
    if (outTid)
        *outTid = 0;
    u8 param[0x300];
    u8 hmac[0x20];
    u64 sender = 0;
    bool received = false;
    Result res = APT_ReceiveDeliverArg(param, sizeof(param), hmac, &sender, &received);
    if (R_FAILED(res) || !received || sender == 0)
        return 0;
    if ((sender >> 32) != 0x00040000ULL)
        return 0;
    u64 ownTid = 0;
    if (R_SUCCEEDED(APT_GetProgramID(&ownTid)) && sender == ownTid)
        return 0;
    if (outTid)
        *outTid = sender;
    return 1;
}
#endif
