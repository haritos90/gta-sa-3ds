// Host tests for the one card folder that holds the game data, caches, logs and user files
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
#ifdef GTASA_3DS_SEPARATE_ROOT
const std::string EXPECTED = "/3ds/satwo";
#else
const std::string EXPECTED = STANDARD;
#endif
// The name of a streaming file, which holds the texture cache path
const size_t STREAMING_NAME_BYTES = 40;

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

void TestEveryPathIsBelowTheFolder()
{
    const std::string card = "sdmc:" + EXPECTED;
    CHECK(GTASA_3DS_ROOT == EXPECTED);
    CHECK(GTASA_3DS_ROOT_PATH == card);
    CHECK(PortGameUserDirectory() == card + "/user");
    CHECK(PortUserDirectory() == card + "/user");
    CHECK(GTASA_3DS_COLCACHE_DIR == card + "/cache");
    CHECK(GTASA_3DS_COLCACHE_PATH == card + "/cache/collision.cache");
    CHECK(GTASA_3DS_PLAYERCACHE_PARENT == card + "/cache");
    CHECK(GTASA_3DS_PLAYERCACHE_DIR == card + "/cache/player");
}

void TestTheStandardFolderFillsTheStreamingName()
{
    CHECK(("sdmc:" + STANDARD + "/texcache/textures.cache").size() + 1 == STREAMING_NAME_BYTES);
    CHECK(EXPECTED.size() <= STANDARD.size());
}

// The game enters its folder and makes its user folders there and nowhere else.
void TestFoldersOnTheCard()
{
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

    mkdir((root + "/models").c_str(), 0755);
    mkdir((root + "/data").c_str(), 0755);
    WriteEmpty(root + "/models/gta3.img");
    WriteEmpty(root + "/data/gta.dat");
    CHECK(PortSelectDataDirectory(NULL, NULL));
    CHECK(Exists("models/gta3.img"));

    CHECK(chdir("/") == 0);
    CHECK(system(("rm -rf " + std::string(folder)).c_str()) == 0);
}

// Help texts and localized prompts name the folder of this build, never another.
void TestTextsNameTheFolder()
{
    int named = 0;
    for (int item = PORT_MENU_ITEM_NONE; item <= PORT_MENU_ITEM_BACK_GENERIC; item++) {
        PortBottomMenuDescription description;
        PortBottomDescribeMenuOption((PortBottomMenuItemId)item, true, false, &description);
        const char *body = description.hasContent ? description.body : "";
        named += strstr(body, (EXPECTED + "/").c_str()) != NULL;
        CHECK(EXPECTED == STANDARD || strstr(body, STANDARD.c_str()) == NULL);
    }
    CHECK(named == 6);

    const char *const pathKeys[] = {
        "menu.text.user_tracks_sub", "desc.display.gallery", "desc.audio.user_tracks",
        "desc.user.auto_scan",       "desc.user.scan",       "desc.screen.language",
        "desc.port_language",
    };
    for (size_t k = 0; k < sizeof(pathKeys) / sizeof(pathKeys[0]); k++) {
        for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
            const char *text = PortLocBuiltInByKey((PortLocLanguage)lang, pathKeys[k]);
            CHECK(text != NULL);
            if (!text)
                continue;
            CHECK(strstr(text, (EXPECTED + "/").c_str()) != NULL);
            CHECK(EXPECTED == STANDARD || strstr(text, STANDARD.c_str()) == NULL);
        }
    }
}

}  // namespace

void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}
void PortDiagReport(const char *, const char *) {}

int main()
{
    TestEveryPathIsBelowTheFolder();
    TestTheStandardFolderFillsTheStreamingName();
    TestFoldersOnTheCard();
    TestTextsNameTheFolder();
    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("PASS\n");
    return 0;
}
