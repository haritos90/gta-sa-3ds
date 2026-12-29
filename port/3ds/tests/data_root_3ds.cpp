// Host tests for runtime PC/PS2 data-root resolution, launcher INI persistence, and separate-root pinning.
#include "bottom_ui_state_3ds.h"
#include "colcache_3ds.h"
#include "data_root_3ds.h"
#include "diagnostics_3ds.h"
#include "loc_3ds.h"
#include "paths_3ds.h"
#include "platform/platform.h"
#include "playercache_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

namespace {

int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

const std::string STANDARD = "/3ds/gtasa";
const std::string PS2_ROOT = "/3ds/gtasa-ps2";
#ifdef GTASA_3DS_SEPARATE_ROOT
const std::string EXPECTED = "/3ds/satwo";
#else
const std::string EXPECTED = STANDARD;
#endif
// The name of a streaming file on 3DS holds up to 64 bytes including terminator.
const size_t STREAMING_NAME_BYTES = 64;
const size_t MAX_SEPARATE_ROOT_LEN = 24;

bool Exists(const std::string &path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0;
}

void WriteEmpty(const std::string &path)
{
    FILE *file = fopen(path.c_str(), "wb");
    CHECK(file != NULL);
    if (file)
        fclose(file);
}

void CreateValidDataRoot(const std::string &rootDir, bool mixedCase)
{
    mkdir(rootDir.c_str(), 0755);
    const std::string models = rootDir + (mixedCase ? "/MODELS" : "/models");
    const std::string data = rootDir + (mixedCase ? "/Data" : "/data");
    mkdir(models.c_str(), 0755);
    mkdir(data.c_str(), 0755);
    WriteEmpty(models + (mixedCase ? "/GTA3.IMG" : "/gta3.img"));
    WriteEmpty(data + (mixedCase ? "/GTA.DAT" : "/gta.dat"));
}

void TestEveryPathIsBelowTheFolder()
{
    PortDataResetForTest();
    const std::string card = "sdmc:" + EXPECTED;
    CHECK(GTASA_3DS_ROOT == EXPECTED);
    CHECK(GTASA_3DS_ROOT_PATH == card);
    CHECK(std::string(PortDataRoot()) == EXPECTED);
    CHECK(std::string(PortDataRootPath()) == card);
    CHECK(std::string(PortDataUserPath()) == card + "/user");
    CHECK(PortGameUserDirectory() == card + "/user");
    CHECK(PortUserDirectory() == card + "/user");
    CHECK(GTASA_3DS_COLCACHE_DIR == card + "/cache");
    CHECK(GTASA_3DS_COLCACHE_PATH == card + "/cache/collision.cache");
    CHECK(std::string(PortColCacheDir()) == card + "/cache");
    CHECK(std::string(PortColCachePath()) == card + "/cache/collision.cache");
    CHECK(GTASA_3DS_PLAYERCACHE_PARENT == card + "/cache");
    CHECK(GTASA_3DS_PLAYERCACHE_DIR == card + "/cache/player");
    CHECK(std::string(PortPlayerCacheParent()) == card + "/cache");
    CHECK(std::string(PortPlayerCacheDir()) == card + "/cache/player");
}

void TestStreamingNameFitsPs2AndSeparateCaches()
{
    const std::string ps2TexCache = "sdmc:" + PS2_ROOT + "/texcache/textures.cache";
    const std::string ps2GeoCache = "sdmc:" + PS2_ROOT + "/cache/geometry.cache";
    CHECK(ps2TexCache.size() + 1 == 44);
    CHECK(ps2GeoCache.size() + 1 == 41);
    CHECK(ps2TexCache.size() + 1 <= STREAMING_NAME_BYTES);
    CHECK(ps2GeoCache.size() + 1 <= STREAMING_NAME_BYTES);
    CHECK(EXPECTED.size() <= MAX_SEPARATE_ROOT_LEN);
    CHECK(strlen("sdmc:") + MAX_SEPARATE_ROOT_LEN + strlen("/texcache/textures.cache") + 1 <= STREAMING_NAME_BYTES);
}

// The game enters its folder and makes its user folders there and nowhere else.
void TestFoldersOnTheCard()
{
    PortDataResetForTest();
    char folder[] = "/tmp/data-root-XXXXXX";
    CHECK(mkdtemp(folder) != NULL);
    CHECK(chdir(folder) == 0);
    const std::string card = std::string(folder) + "/sdmc:";
    const std::string root = card + EXPECTED;
    mkdir(card.c_str(), 0755);
    mkdir((card + "/3ds").c_str(), 0755);
    CHECK(!PortSelectDataDirectory(NULL, NULL));

    mkdir(root.c_str(), 0755);
    PortMakeUserDirectories();
    CHECK(Exists(root + "/user/Gallery"));
    CHECK(Exists(root + "/user/User Tracks"));
    CHECK(EXPECTED == STANDARD || !Exists(card + STANDARD));

    CreateValidDataRoot(root, false);
    CHECK(PortSelectDataDirectory(NULL, NULL));
    CHECK(Exists("models/gta3.img"));

    CHECK(chdir("/") == 0);
    CHECK(system(("rm -rf " + std::string(folder)).c_str()) == 0);
}

// Verify localization and bottom-UI descriptions name the active root folder across all languages.
void CheckTextsForActiveRoot(const std::string &expectedRoot, const std::string &otherRoot)
{
    int named = 0;
    for (int item = PORT_MENU_ITEM_NONE; item <= PORT_MENU_ITEM_BACK_GENERIC; item++) {
        PortBottomMenuDescription description;
        PortBottomDescribeMenuOption((PortBottomMenuItemId)item, true, false, &description);
        const char *body = description.hasContent ? description.body : "";
        named += strstr(body, (expectedRoot + "/").c_str()) != NULL;
        CHECK(otherRoot.empty() || strstr(body, (otherRoot + "/").c_str()) == NULL);
    }
    CHECK(named == 5);

    const char *const pathKeys[] = {
        "menu.text.user_tracks_sub", "desc.display.gallery", "desc.audio.user_tracks",
        "desc.user.auto_scan",       "desc.user.scan",       "desc.screen.language",
    };
    for (size_t k = 0; k < sizeof(pathKeys) / sizeof(pathKeys[0]); k++) {
        for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
            const char *builtIn = PortLocBuiltInByKey((PortLocLanguage)lang, pathKeys[k]);
            const char *resolved = PortLocGetForLanguage((PortLocLanguage)lang, pathKeys[k]);
            CHECK(builtIn != NULL && resolved != NULL);
            if (!builtIn || !resolved)
                continue;
            CHECK(strstr(builtIn, (expectedRoot + "/").c_str()) != NULL);
            CHECK(strstr(resolved, (expectedRoot + "/").c_str()) != NULL);
            CHECK(otherRoot.empty() || strstr(builtIn, (otherRoot + "/").c_str()) == NULL);
            CHECK(otherRoot.empty() || strstr(resolved, (otherRoot + "/").c_str()) == NULL);
        }
    }
}

void TestTextsNameTheFolder()
{
    PortDataResetForTest();
    PortLocRefreshDataRoot();
    CheckTextsForActiveRoot(EXPECTED, EXPECTED == STANDARD ? "" : STANDARD);
}

void TestRuntimeBootResolution()
{
    char folder[] = "/tmp/data-root-boot-XXXXXX";
    CHECK(mkdtemp(folder) != NULL);
    CHECK(chdir(folder) == 0);
    const std::string card = std::string(folder) + "/sdmc:";
    const std::string launcherIni = card + "/3ds/gtasa-launcher.ini";
    mkdir(card.c_str(), 0755);
    mkdir((card + "/3ds").c_str(), 0755);

#ifdef GTASA_3DS_SEPARATE_ROOT
    // Separate-root builds stay strictly pinned even when both standard PC and PS2 folders exist.
    CreateValidDataRoot(card + STANDARD, false);
    CreateValidDataRoot(card + PS2_ROOT, false);
    PortDataResetForTest();
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_NONE_AVAILABLE);
    CHECK(!PortDataBothAvailable());
    CHECK(!PortDataIsPs2());
    CHECK(std::string(PortDataRoot()) == EXPECTED);

    CreateValidDataRoot(card + EXPECTED, false);
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(PortDataResolveBoot(true) == PORT_DATA_RES_SELECTED);
    PortDataSetActive(true);
    CHECK(!PortDataIsPs2());
    CHECK(std::string(PortDataRoot()) == EXPECTED);
    CHECK(!PortDataSaveRememberedChoice(PORT_DATA_CHOICE_PS2));
    CHECK(!PortDataWriteOneShotChoice(PORT_DATA_CHOICE_PS2));
    CHECK(!Exists(launcherIni));
#else
    // Case 1: Neither folder valid -> missing data, no launcher INI created.
    PortDataResetForTest();
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_NONE_AVAILABLE);
    CHECK(!PortDataBothAvailable());
    CHECK(!Exists(launcherIni));

    // Case 2: PC-only folder -> auto-selects PC, zero picker, zero launcher INI, zero PS2 folder.
    CreateValidDataRoot(card + STANDARD, false);
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(!PortDataIsPs2());
    CHECK(!PortDataBothAvailable());
    CHECK(std::string(PortDataRoot()) == STANDARD);
    CHECK(std::string(PortDataUserPath()) == "sdmc:" + STANDARD + "/user");
    CHECK(!Exists(launcherIni));
    CHECK(!Exists(card + PS2_ROOT));

    // Case 3: PS2-only folder (mixed case) -> auto-selects PS2, zero picker, zero PC folder touched.
    CHECK(system(("rm -rf " + card + STANDARD).c_str()) == 0);
    CreateValidDataRoot(card + PS2_ROOT, true);
    PortDataResetForTest();
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(PortDataIsPs2());
    CHECK(!PortDataBothAvailable());
    CHECK(std::string(PortDataRoot()) == PS2_ROOT);
    CHECK(std::string(PortDataRootPath()) == "sdmc:" + PS2_ROOT);
    CHECK(std::string(PortDataUserPath()) == "sdmc:" + PS2_ROOT + "/user");
    CHECK(std::string(PortColCacheDir()) == "sdmc:" + PS2_ROOT + "/cache");
    CHECK(std::string(PortColCachePath()) == "sdmc:" + PS2_ROOT + "/cache/collision.cache");
    CHECK(std::string(PortPlayerCacheParent()) == "sdmc:" + PS2_ROOT + "/cache");
    CHECK(std::string(PortPlayerCacheDir()) == "sdmc:" + PS2_ROOT + "/cache/player");
    CHECK(!Exists(launcherIni));
    CHECK(!Exists(card + STANDARD));

    // User directories and localized strings must reflect /3ds/gtasa-ps2 without touching /3ds/gtasa.
    PortMakeUserDirectories();
    CHECK(Exists(card + PS2_ROOT + "/user/Gallery"));
    CHECK(Exists(card + PS2_ROOT + "/user/User Tracks"));
    CHECK(!Exists(card + STANDARD));
    PortLocRefreshDataRoot();
    CheckTextsForActiveRoot(PS2_ROOT, STANDARD);
    CHECK(PortSelectDataDirectory(NULL, NULL));
    CHECK(chdir(folder) == 0);

    // Case 4: Both PC and PS2 folders exist -> picker required until remembered or one-shot.
    CreateValidDataRoot(card + STANDARD, false);
    PortDataResetForTest();
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_PICKER_REQUIRED);
    CHECK(PortDataBothAvailable());
    CHECK(!Exists(launcherIni));

    // Saving Remembered=ps2 auto-boots PS2 on subsequent launches.
    CHECK(PortDataSaveRememberedChoice(PORT_DATA_CHOICE_PS2));
    CHECK(Exists(launcherIni));
    CHECK(PortDataGetRememberedChoice() == PORT_DATA_CHOICE_PS2);

    // PortDataGetRememberedChoice serves the cached value without re-reading disk until reloaded.
    CHECK(unlink(launcherIni.c_str()) == 0);
    CHECK(!Exists(launcherIni));
    CHECK(PortDataGetRememberedChoice() == PORT_DATA_CHOICE_PS2);
    PortDataLauncherConfig reloadedCfg;
    CHECK(!PortDataLoadLauncherConfig(&reloadedCfg));
    CHECK(reloadedCfg.remembered == PORT_DATA_CHOICE_NONE);
    CHECK(PortDataGetRememberedChoice() == PORT_DATA_CHOICE_NONE);
    CHECK(PortDataSaveRememberedChoice(PORT_DATA_CHOICE_PS2));
    CHECK(PortDataGetRememberedChoice() == PORT_DATA_CHOICE_PS2);

    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(PortDataIsPs2());
    CHECK(std::string(PortDataRoot()) == PS2_ROOT);

    // Holding L/SELECT forces the boot picker open even with Remembered=ps2 set.
    CHECK(PortDataResolveBoot(true) == PORT_DATA_RES_PICKER_REQUIRED);
    CHECK(PortDataIsPs2());

    // OneShot=pc overrides Remembered=ps2 once, clears OneShot, and preserves Remembered=ps2.
    CHECK(PortDataWriteOneShotChoice(PORT_DATA_CHOICE_PC));
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(!PortDataIsPs2());
    CHECK(std::string(PortDataRoot()) == STANDARD);
    PortDataLauncherConfig cfg;
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.oneShot == PORT_DATA_CHOICE_NONE);
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2);

    // Next normal boot returns to Remembered=ps2.
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(PortDataIsPs2());

    // Atomic .bak recovery restores gtasa-launcher.ini if power was lost mid-replace.
    const std::string launcherBak = launcherIni + ".bak";
    const std::string launcherTmp = launcherIni + ".tmp";
    CHECK(rename(launcherIni.c_str(), launcherBak.c_str()) == 0);
    CHECK(!Exists(launcherIni) && Exists(launcherBak));
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2 && cfg.oneShot == PORT_DATA_CHOICE_NONE);
    CHECK(Exists(launcherIni) && !Exists(launcherBak));

    // Stale .bak beside an intact .ini is pruned without overwriting live config.
    {
        FILE *bakFile = fopen(launcherBak.c_str(), "wb");
        CHECK(bakFile != NULL);
        if (bakFile) {
            fputs("[Launcher]\nRemembered=pc\n", bakFile);
            fclose(bakFile);
        }
    }
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2);
    CHECK(!Exists(launcherBak));

    // Write failure preserves the existing launcher INI and cached choice untouched.
    CHECK(mkdir(launcherTmp.c_str(), 0755) == 0);
    CHECK(!PortDataWriteOneShotChoice(PORT_DATA_CHOICE_PC));
    CHECK(!PortDataSaveRememberedChoice(PORT_DATA_CHOICE_PC));
    CHECK(PortDataGetRememberedChoice() == PORT_DATA_CHOICE_PS2);
    CHECK(rmdir(launcherTmp.c_str()) == 0);
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2 && cfg.oneShot == PORT_DATA_CHOICE_NONE);

    // Failed OneShot clear never locks out the boot picker when holdPicker is pressed.
    CHECK(PortDataWriteOneShotChoice(PORT_DATA_CHOICE_PC));
    CHECK(mkdir(launcherTmp.c_str(), 0755) == 0);
    CHECK(PortDataResolveBoot(true) == PORT_DATA_RES_PICKER_REQUIRED);
    CHECK(PortDataIsPs2());
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_SELECTED);
    CHECK(!PortDataIsPs2());
    CHECK(PortDataResolveBoot(true) == PORT_DATA_RES_PICKER_REQUIRED);
    CHECK(rmdir(launcherTmp.c_str()) == 0);
    CHECK(PortDataResolveBoot(true) == PORT_DATA_RES_PICKER_REQUIRED);
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.oneShot == PORT_DATA_CHOICE_NONE && cfg.remembered == PORT_DATA_CHOICE_PS2);

    // Long lines (>255 bytes) and unrelated sections never spoof [Launcher] keys.
    {
        FILE *iniFile = fopen(launcherIni.c_str(), "wb");
        CHECK(iniFile != NULL);
        if (iniFile) {
            std::string longComment = "; " + std::string(300, 'x') + "Remembered=pc\n";
            std::string longSection = "[Other" + std::string(300, 'y') + "]\n";
            fputs("[Other]\nRemembered=pc\nOneShot=pc\n", iniFile);
            fputs("[Launcher]\n", iniFile);
            fputs(longComment.c_str(), iniFile);
            fputs("Remembered=ps2\n", iniFile);
            fputs(longSection.c_str(), iniFile);
            fputs("Remembered=pc\nOneShot=pc\n", iniFile);
            fputs("[Extra]\nRemembered=pc\nOneShot=pc\n", iniFile);
            fclose(iniFile);
        }
    }
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2 && cfg.oneShot == PORT_DATA_CHOICE_NONE);

    // Distinct cache path helpers return stable non-aliased pointers across calls.
    PortDataSetActive(true);
    const char *colPath = PortColCachePath();
    const char *playerDir = PortPlayerCacheDir();
    const char *rootPath = PortDataRootPath();
    const char *userPath = PortDataUserPath();
    CHECK(colPath != playerDir && colPath != rootPath && colPath != userPath);
    CHECK(strcmp(colPath, ("sdmc:" + PS2_ROOT + "/cache/collision.cache").c_str()) == 0);
    CHECK(strcmp(playerDir, ("sdmc:" + PS2_ROOT + "/cache/player").c_str()) == 0);
    CHECK(strcmp(rootPath, ("sdmc:" + PS2_ROOT).c_str()) == 0);
    CHECK(strcmp(userPath, ("sdmc:" + PS2_ROOT + "/user").c_str()) == 0);

    // Read-only directory falls back to reading .bak directly when recovery rename fails.
    CHECK(rename(launcherIni.c_str(), launcherBak.c_str()) == 0);
    const std::string dir3ds = card + "/3ds";
    if (geteuid() != 0) {
        CHECK(chmod(dir3ds.c_str(), 0555) == 0);
        CHECK(PortDataLoadLauncherConfig(&cfg));
        CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2 && cfg.oneShot == PORT_DATA_CHOICE_NONE);
        CHECK(!Exists(launcherIni) && Exists(launcherBak));
        CHECK(chmod(dir3ds.c_str(), 0755) == 0);
    }
    CHECK(PortDataLoadLauncherConfig(&cfg));
    CHECK(cfg.remembered == PORT_DATA_CHOICE_PS2 && Exists(launcherIni) && !Exists(launcherBak));

    // Clearing both keys fails without deleting .ini when removing .bak fails.
    CHECK(mkdir(launcherBak.c_str(), 0755) == 0);
    CHECK(!PortDataSaveRememberedChoice(PORT_DATA_CHOICE_NONE));
    CHECK(Exists(launcherIni) && PortDataGetRememberedChoice() == PORT_DATA_CHOICE_PS2);
    CHECK(rmdir(launcherBak.c_str()) == 0);

    // Clearing Remembered removes gtasa-launcher.ini and shows picker again.
    CHECK(PortDataSaveRememberedChoice(PORT_DATA_CHOICE_NONE));
    CHECK(!Exists(launcherIni));
    CHECK(PortDataResolveBoot(false) == PORT_DATA_RES_PICKER_REQUIRED);

    // Restore PC root before returning.
    PortDataResetForTest();
    PortLocRefreshDataRoot();
#endif

    CHECK(chdir("/") == 0);
    CHECK(system(("rm -rf " + std::string(folder)).c_str()) == 0);
}

}  // namespace

void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
void PortDiagReport(const char *, const char *) {}

int main()
{
    TestEveryPathIsBelowTheFolder();
    TestStreamingNameFitsPs2AndSeparateCaches();
    TestFoldersOnTheCard();
    TestTextsNameTheFolder();
    TestRuntimeBootResolution();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("PASS\n");
    return 0;
}
