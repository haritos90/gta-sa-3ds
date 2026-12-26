// Host test of the text file loaders with files that end too early
#include "Text/text.h"

#include "Core/FileMgr.h"
#include "Core/Game.h"
#include "Core/KeyGen.h"
#include "Core/Timer.h"
#include "FrontEnd/Frontend.h"
#include "Text/messages.h"
#include "skeleton/platform.h"

#include <stdio.h>
#include <string.h>
#include <string>

CMenuManager FrontEndMenuManager;

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

// A loader that turns forever at the end of a file makes far more reads than this.
const int READS_MAX = 1000;
// One that turns forever over a whole file asks for the pack far more often than this.
const int PACK_CHECKS_MAX = 100;

struct FatalMessage {};
struct EndlessRead {};

std::string file;
std::string packFile;
// Contents of the file opened last
const std::string *opened = &file;
int packChecks;
size_t position;
int readsPastEnd;
std::string message;

void AddNumber(std::string *to, UInt32 number)
{
    for (int i = 0; i < 4; i++)
        *to += (char)(number >> (8 * i));
}

// A key chunk and a text chunk with one entry
std::string Table(const char *key, const char *text)
{
    std::string table = "TKEY";
    AddNumber(&table, 8);
    AddNumber(&table, 0);
    AddNumber(&table, CKeyGen::GetUppercaseKey(key));
    table += "TDAT";
    AddNumber(&table, strlen(text) + 1);
    return table + std::string(text, strlen(text) + 1);
}

std::string Name(const char *name)
{
    char field[MISSION_TEXT_NAME_LENGTH] = "";
    strncpy(field, name, sizeof(field) - 1);
    return std::string(field, sizeof(field));
}

const size_t TABLES_AT = GXT_HEADER_SIZE + sizeof(ChunkHeader) + 2 * sizeof(MissionTextOffset);

std::string WholeFile(size_t *missionAt)
{
    const std::string base = Table("BASE", "base text");
    *missionAt = TABLES_AT + base.size();
    std::string whole("\x04\x00\x08\x00TABL", 8);
    AddNumber(&whole, 2 * sizeof(MissionTextOffset));
    whole += Name("MAIN");
    AddNumber(&whole, TABLES_AT);
    whole += Name("SWEET1");
    AddNumber(&whole, *missionAt);
    return whole + base + Name("SWEET1") + Table("MISSION", "mission text");
}

enum Outcome { OUTCOME_LOADED, OUTCOME_MESSAGE, OUTCOME_ENDLESS };

// Load a language file, and a mission's text from it when a name is given.
Outcome Load(const std::string &content, const char *mission)
{
    static CText text;
    file = content;
    message.clear();
    try {
        text.Load(false);
        if (mission) {
            char name[] = "SWEET1";
            text.LoadMissionText(name);
        }
    } catch (const FatalMessage &) {
        return OUTCOME_MESSAGE;
    } catch (const EndlessRead &) {
        return OUTCOME_ENDLESS;
    }
    CHECK(!strcmp(text.Get("BASE"), "base text"));
    CHECK(!strcmp(text.Get("MISSION"), mission ? "mission text" : ""));
    return OUTCOME_LOADED;
}

void TestCutFiles()
{
    size_t missionAt;
    const std::string whole = WholeFile(&missionAt);
    CHECK(Load(whole, NULL) == OUTCOME_LOADED);
    CHECK(Load(whole, "SWEET1") == OUTCOME_LOADED);

    // Every length from an empty file to one that lacks the last byte of the texts used in play
    for (size_t length = 0; length < missionAt; length++) {
        if (Load(whole.substr(0, length), NULL) != OUTCOME_MESSAGE) {
            printf("FAIL: no message for a file of %d bytes\n", (int)length);
            failures++;
        }
        CHECK(message.find("AMERICAN.GXT") != std::string::npos);
    }
    // A cut in a mission's table shows up when that mission starts
    for (size_t length = missionAt; length < whole.size(); length++) {
        CHECK(Load(whole.substr(0, length), NULL) == OUTCOME_LOADED);
        if (Load(whole.substr(0, length), "SWEET1") != OUTCOME_MESSAGE) {
            printf("FAIL: no message for a mission in a file of %d bytes\n", (int)length);
            failures++;
        }
        CHECK(message.find("AMERICAN.GXT") != std::string::npos);
    }
}

// Start a mission pack: the language file is whole, the pack's own text file is as given.
Outcome LoadPack(const std::string &content)
{
    static CText text;
    size_t missionAt;
    file = WholeFile(&missionAt);
    packFile = content;
    packChecks = 0;
    message.clear();
    CGame::bMissionPackGame = 3;
    Outcome outcome = OUTCOME_LOADED;
    try {
        text.Load(false);
        CHECK(!strcmp(text.Get("BASE"), "base text"));
        CHECK(!strcmp(text.Get("PACK"), "pack text"));
    } catch (const FatalMessage &) {
        outcome = OUTCOME_MESSAGE;
    } catch (const EndlessRead &) {
        outcome = OUTCOME_ENDLESS;
    }
    CGame::bMissionPackGame = 0;
    return outcome;
}

void TestCutPackFiles()
{
    // An unknown chunk before the texts is skipped, wherever the file ends
    std::string whole("\x04\x00\x08\x00XTRA", 8);
    AddNumber(&whole, 6);
    whole += "unused" + Table("PACK", "pack text");
    CHECK(LoadPack(whole) == OUTCOME_LOADED);
    CHECK(packChecks == 1 && message.empty());

    for (size_t length = 0; length < whole.size(); length++) {
        const Outcome outcome = LoadPack(whole.substr(0, length));
        if (outcome != OUTCOME_MESSAGE) {
            printf("FAIL: %s for a mission pack's file of %d bytes\n",
                   outcome == OUTCOME_ENDLESS ? "endless load" : "no message", (int)length);
            failures++;
        }
        CHECK(message.find("MPACK3") != std::string::npos && message.find("TEXT.GXT") != std::string::npos);
    }
}

void TestLanguages()
{
    static const char *const names[] = {"AMERICAN.GXT", "FRENCH.GXT", "GERMAN.GXT", "ITALIAN.GXT", "SPANISH.GXT"};
    for (int language = LANGUAGE_ENGLISH; language <= LANGUAGE_SPANISH; language++) {
        FrontEndMenuManager.m_PrefsLanguage = language;
        CHECK(Load("\x04", NULL) == OUTCOME_MESSAGE);
        CHECK(message.find(names[language]) != std::string::npos);
    }
    FrontEndMenuManager.m_PrefsLanguage = LANGUAGE_ENGLISH;
}

}  // namespace

CSprite2d::CSprite2d() {}
CSprite2d::~CSprite2d() {}
CMenuManager::CMenuManager() { m_PrefsLanguage = LANGUAGE_ENGLISH; }
CMenuManager::~CMenuManager() {}
bool8 CMenuManager::CheckMissionPackValidMenu()
{
    if (++packChecks > PACK_CHECKS_MAX)
        throw EndlessRead();
    return true;
}
uint8 CGame::bMissionPackGame;
CQueuedMessage CMessages::BIGMessages[NUM_BIG_MESSAGE_ROWS][MAX_NUM_BIG_MESSAGES];
void CMessages::ClearAllMessagesDisplayedByGame(bool8) {}
void CMessages::GxtStringCopy(char *, char *, UInt16) {}
void CTimer::Suspend() {}
void CTimer::Resume() {}
void psFatalErrorMessage(const char *text)
{
    message = text;
    throw FatalMessage();
}

void CFileMgr::SetDir(const char *) {}
bool CFileMgr::SetDirMyDocuments() { return true; }
s_native CFileMgr::OpenFile(const char *name, const char *)
{
    opened = strstr(name, "MPACK") ? &packFile : &file;
    position = 0;
    readsPastEnd = 0;
    return 1;
}
int32 CFileMgr::CloseFile(s_native) { return 0; }
bool CFileMgr::Seek(s_native, int32 offset, int32 origin)
{
    position = origin == SEEK_CUR ? position + offset : offset;
    return false;
}
int32 CFileMgr::Read(s_native, char *data, int32 size)
{
    const size_t left = position < opened->size() ? opened->size() - position : 0;
    const size_t count = left < (size_t)size ? left : size;
    if (!count && ++readsPastEnd > READS_MAX)
        throw EndlessRead();
    memcpy(data, opened->data() + position, count);
    position += count;
    return (int32)count;
}

int main()
{
    TestCutFiles();
    TestCutPackFiles();
    TestLanguages();
    if (!failures)
        printf("text_files_3ds: ok\n");
    return failures ? 1 : 0;
}
