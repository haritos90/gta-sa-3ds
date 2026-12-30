#include "control_map_3ds.h"
#include "../source/persistence_3ds.h"
#include "../source/input_3ds.h"
#include "free_camera_3ds.h"
#include "gyro_3ds.h"
#include "vfx_settings_3ds.h"
#include "UserSettings.h"
#include "platform/platform.h"

#include <windows.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

const size_t SAVE_SIZE = 0x31800;
int failures;
const char *userDirectory;
bool menuOpen;
int settingsWrites;

// How a read of the settings file ends after its first block, for the next faultedReads reads.
enum ReadFault { READ_CUT_SHORT, READ_ERROR };
ReadFault readFault;
int faultedReads;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

std::string Path(const char *name)
{
    return std::string(userDirectory) + "/" + name;
}

bool WriteWholeFile(const std::string &path, const void *data, size_t size)
{
    FILE *file = fopen(path.c_str(), "wb");
    if (!file)
        return false;
    bool ok = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && ok;
}

bool ReadWholeFile(const std::string &path, std::vector<unsigned char> *data)
{
    FILE *file = fopen(path.c_str(), "rb");
    if (!file)
        return false;
    bool ok = fseek(file, 0, SEEK_END) == 0;
    long size = ok ? ftell(file) : -1;
    ok = size >= 0 && fseek(file, 0, SEEK_SET) == 0;
    if (ok) {
        data->resize((size_t)size);
        ok = fread(&(*data)[0], 1, (size_t)size, file) == (size_t)size;
    }
    return fclose(file) == 0 && ok;
}

std::vector<unsigned char> MakeSave(unsigned seed)
{
    std::vector<unsigned char> data(SAVE_SIZE);
    for (size_t i = 0; i < SAVE_SIZE; i++)
        data[i] = (unsigned char)(seed + i * 37 + i / 251);
    memcpy(&data[0], "BLOCK", 5);

    uint32_t checksum = 0;
    for (size_t i = 0; i < SAVE_SIZE - 4; i++)
        checksum += data[i];
    for (size_t i = 0; i < 4; i++)
        data[SAVE_SIZE - 4 + i] = (unsigned char)(checksum >> (i * 8));
    return data;
}

bool ValidSave(const std::vector<unsigned char> &data)
{
    if (data.size() != SAVE_SIZE || memcmp(&data[0], "BLOCK", 5) != 0)
        return false;
    uint32_t checksum = 0;
    for (size_t i = 0; i < SAVE_SIZE - 4; i++)
        checksum += data[i];
    uint32_t stored = 0;
    for (size_t i = 0; i < 4; i++)
        stored |= (uint32_t)data[SAVE_SIZE - 4 + i] << (i * 8);
    return checksum == stored;
}

void CheckSave(const std::string &path, const std::vector<unsigned char> &expected)
{
    std::vector<unsigned char> loaded;
    CHECK(ReadWholeFile(path, &loaded));
    CHECK(ValidSave(loaded));
    CHECK(loaded == expected);
}

bool RunChild(const char *program, const char *mode)
{
    pid_t child = fork();
    if (child == 0) {
        execl(program, program, mode, userDirectory, (char *)NULL);
        _exit(127);
    }
    if (child < 0)
        return false;
    int status = 0;
    return waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

Port3dsControlMap RemappedControls()
{
    Port3dsControlMap map = Port3dsDefaultControlMap();
    Port3dsAssignResult result;
    Port3dsAssignInput(&map, PORT3DS_SET_ON_FOOT, PORT3DS_FUNCTION_CROUCH, PORT3DS_BUTTON_SELECT, &result);
    Port3dsAssignInput(&map, PORT3DS_SET_IN_VEHICLE, PORT3DS_FUNCTION_FIRE, PORT3DS_BUTTON_X | PORT3DS_BUTTON_Y,
                       &result);
    Port3dsSetStickPreset(&map, PORT3DS_STICKS_SWAPPED);
    // Inverted on foot alone.
    map.inverted[PORT3DS_AXIS_CAMERA_Y] = 1 << PORT3DS_SET_ON_FOOT;
    return map;
}

int SettingsChild(const char *mode)
{
    if (strcmp(mode, "--settings-legacy-import") == 0) {
        char fxaa[8] = {0};
        int bottomScreen = -1;
        int stereo = -1;
        bool ok = PortSettingsGetString("GTA:San Andreas", "FXAA", fxaa, sizeof(fxaa));
        ok = PortSettingsGetInt("GTA:San Andreas", "BottomScreen", &bottomScreen) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "Stereo3D", &stereo) && ok;
        if (!ok || strcmp(fxaa, "1") != 0 || bottomScreen != 2 || stereo != 1) {
            fprintf(stderr, "legacy import failed: FXAA=%s BottomScreen=%d Stereo3D=%d\n", fxaa, bottomScreen, stereo);
            return 1;
        }
        PortSettingsSetInt("GTA:San Andreas", "FrameLimit", 20);
        return 0;
    }

    if (strcmp(mode, "--settings-write") == 0) {
        PortSettingsSetString("GTA:San Andreas", "FXAA", "1");
        PortSettingsSetInt("GTA:San Andreas", "FrameLimit", 20);
        PortSettingsSetInt("GTA:San Andreas", "BottomScreen", 2);
        return 0;
    }

    if (strcmp(mode, "--settings-controls-write") == 0) {
        PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 75);
        PortSettingsSetInt("GTA:San Andreas", "CStickSensitivity", 280);
        PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 25);
        PortSettingsSetInt("GTA:San Andreas", "StickCurve", PORT_3DS_STICK_CURVE_FINE);
        PortSettingsSetInt("GTA:San Andreas", "VehicleCamera", PORT_VEHICLE_CAMERA_FREE_TURRET);
        PortSettingsSetInt("GTA:San Andreas", "FootCamera", PORT_FOOT_CAMERA_FREE);
        PortSettingsSetInt("GTA:San Andreas", "SwapCStickDpad", 1);
        PortSettingsSetInt("GTA:San Andreas", "CirclePadPro", 1);
        PortSettingsSetInt("GTA:San Andreas", "TouchDebounce", 5);
        PortSettingsSetInt("GTA:San Andreas", "GyroAim", PORT_GYRO_ON_FOOT);
        PortSettingsSetInt("GTA:San Andreas", "GyroSensitivityPercent", 150);
        PortSettingsSetInt("GTA:San Andreas", "GyroLockBreak", PORT_GYRO_LOCK_BREAK_LARGE);
        PortSettingsSetString("GTA:San Andreas", "GyroBias", "-167,-118,-237");
        char text[PORT3DS_CONTROL_MAP_TEXT];
        if (!Port3dsEncodeControlMap(RemappedControls(), text, sizeof(text)))
            return 1;
        PortSettingsSetString("GTA:San Andreas", "ControlMap", text);
        return 0;
    }

    if (strcmp(mode, "--settings-controls-read") == 0) {
        int cpadSens = 0;
        int cstickSens = 0;
        int cstickDeadzone = 0;
        int stickCurve = -1;
        int gyroAim = -1;
        int gyroSens = 0;
        bool ok = PortSettingsGetInt("GTA:San Andreas", "CirclePadSensitivity", &cpadSens);
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickSensitivity", &cstickSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickDeadzone", &cstickDeadzone) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "StickCurve", &stickCurve) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroAim", &gyroAim) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroSensitivityPercent", &gyroSens) && ok;
        int lockBreak = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroLockBreak", &lockBreak) && ok;
        int vehicleCamera = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "VehicleCamera", &vehicleCamera) && ok;
        int footCamera = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "FootCamera", &footCamera) && ok;
        int swapCStickDpad = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "SwapCStickDpad", &swapCStickDpad) && ok;
        int circlePadPro = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "CirclePadPro", &circlePadPro) && ok;
        int touchDebounce = -1;
        ok = PortSettingsGetInt("GTA:San Andreas", "TouchDebounce", &touchDebounce) && ok;
        ok = vehicleCamera == PORT_VEHICLE_CAMERA_FREE_TURRET && footCamera == PORT_FOOT_CAMERA_FREE &&
             swapCStickDpad == 1 && circlePadPro == 1 && touchDebounce == 5 && ok;
        char gyroBias[48] = {0};
        ok = PortSettingsGetString("GTA:San Andreas", "GyroBias", gyroBias, sizeof(gyroBias)) && ok;
        if (!ok || cpadSens != 75 || cstickSens != 280 || cstickDeadzone != 25 ||
            stickCurve != PORT_3DS_STICK_CURVE_FINE || gyroAim != PORT_GYRO_ON_FOOT || gyroSens != 150 ||
            lockBreak != PORT_GYRO_LOCK_BREAK_LARGE || strcmp(gyroBias, "-167,-118,-237") != 0) {
            fprintf(stderr,
                    "controls reload failed: cpad=%d sens=%d dz=%d curve=%d gyro=%d gsens=%d lock=%d gbias=%s\n",
                    cpadSens, cstickSens, cstickDeadzone, stickCurve, gyroAim, gyroSens, lockBreak, gyroBias);
            return 1;
        }
        char text[PORT3DS_CONTROL_MAP_TEXT] = "";
        Port3dsControlMap map;
        const Port3dsControlMap expected = RemappedControls();
        if (!PortSettingsGetString("GTA:San Andreas", "ControlMap", text, sizeof(text)) ||
            !Port3dsDecodeControlMap(text, &map) || memcmp(&map, &expected, sizeof(map)) != 0) {
            fprintf(stderr, "control map reload failed: %s\n", text);
            return 1;
        }
        return 0;
    }

    // The argument is KEY=VALUE, with none for a stored text that is refused.
    if (strncmp(mode, "--settings-choice=", 18) == 0) {
        const std::string argument = mode + 18;
        const std::string key = argument.substr(0, argument.find('='));
        const std::string expected = argument.substr(key.size() + 1);
        int value = -1;
        const bool read = PortSettingsGetInt("GTA:San Andreas", key.c_str(), &value);
        if (expected == "none" ? read : !read || value != atoi(expected.c_str())) {
            fprintf(stderr, "stored %s: expected %s, read=%d value=%d\n", key.c_str(), expected.c_str(), read ? 1 : 0,
                    value);
            return 1;
        }
        return 0;
    }

    // The argument is the lighting that a start with the stored settings uses.
    if (strncmp(mode, "--settings-lighting=", 20) == 0) {
        int value = PORT_LIGHTING_PC;
        if (!PortSettingsGetInt("GTA:San Andreas", "Lighting", &value))
            value = PORT_LIGHTING_PC;
        if (PortLightingSanitize(value) != atoi(mode + 20)) {
            fprintf(stderr, "stored lighting: expected %s, value=%d\n", mode + 20, value);
            return 1;
        }
        return 0;
    }

    if (strncmp(mode, "--settings-lighting-write=", 26) == 0) {
        PortSettingsSetInt("GTA:San Andreas", "Lighting", atoi(mode + 26));
        return 0;
    }

    if (strcmp(mode, "--settings-start") == 0) {
        UserSettingsFillDefaults();
        return UserSettingsSave() ? 0 : 1;
    }

    if (strcmp(mode, "--settings-control-map-invalid") == 0) {
        char text[PORT3DS_CONTROL_MAP_TEXT] = "";
        Port3dsControlMap map;
        if (!PortSettingsGetString("GTA:San Andreas", "ControlMap", text, sizeof(text)) ||
            Port3dsDecodeControlMap(text, &map) ||
            memcmp(&map, &Port3dsDefaultControlMap(), sizeof(map)) != 0) {
            fprintf(stderr, "invalid control map accepted: %s\n", text);
            return 1;
        }
        return 0;
    }

    if (strcmp(mode, "--settings-controls-clamp-low") == 0) {
        int cpadSens = 0;
        int cstickSens = 0;
        int cstickDeadzone = 0;
        int stickCurve = 99;
        int gyroAim = PORT_GYRO_OFF;
        int gyroSens = 0;
        int lockBreak = -1;
        bool ok = PortSettingsGetInt("GTA:San Andreas", "CirclePadSensitivity", &cpadSens);
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickSensitivity", &cstickSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickDeadzone", &cstickDeadzone) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "StickCurve", &stickCurve) && ok;
        bool gyroRead = PortSettingsGetInt("GTA:San Andreas", "GyroAim", &gyroAim);
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroSensitivityPercent", &gyroSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroLockBreak", &lockBreak) && ok;
        if (!ok || gyroRead || cpadSens != PORT_3DS_CPAD_SENS_MIN || cstickSens != PORT_3DS_CSTICK_SENS_MIN ||
            cstickDeadzone != PORT_3DS_CSTICK_DEADZONE_MIN || stickCurve != PORT_3DS_STICK_CURVE_LINEAR ||
            gyroAim != PORT_GYRO_OFF || PortGyroSanitizeSensitivity(gyroSens) != PORT_GYRO_SENS_MIN ||
            lockBreak != PORT_GYRO_LOCK_BREAK_OFF) {
            fprintf(stderr, "controls low clamp failed: cpad=%d sens=%d dz=%d curve=%d gyroRead=%d gsens=%d lock=%d\n",
                    cpadSens, cstickSens, cstickDeadzone, stickCurve, gyroRead ? 1 : 0, gyroSens, lockBreak);
            return 1;
        }
        return 0;
    }

    if (strcmp(mode, "--settings-controls-clamp-high") == 0) {
        int cpadSens = 0;
        int cstickSens = 0;
        int cstickDeadzone = 0;
        int stickCurve = 0;
        int gyroSens = 0;
        int lockBreak = 0;
        bool ok = PortSettingsGetInt("GTA:San Andreas", "CirclePadSensitivity", &cpadSens);
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickSensitivity", &cstickSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickDeadzone", &cstickDeadzone) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "StickCurve", &stickCurve) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroSensitivityPercent", &gyroSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroLockBreak", &lockBreak) && ok;
        if (!ok || cpadSens != PORT_3DS_CPAD_SENS_MAX || cstickSens != PORT_3DS_CSTICK_SENS_MAX ||
            cstickDeadzone != PORT_3DS_CSTICK_DEADZONE_MAX || stickCurve != PORT_3DS_STICK_CURVE_FINE ||
            gyroSens != PORT_GYRO_SENS_MAX || lockBreak != PORT_GYRO_LOCK_BREAK_LARGE) {
            fprintf(stderr, "controls high clamp failed: cpad=%d sens=%d dz=%d curve=%d gsens=%d lock=%d\n", cpadSens,
                    cstickSens, cstickDeadzone, stickCurve, gyroSens, lockBreak);
            return 1;
        }
        return 0;
    }

    if (strcmp(mode, "--settings-controls-defaults") == 0) {
        UserSettingsFillDefaults();
        UserSettingsSave();
        int cpadSens = 0;
        int cstickSens = 0;
        int cstickDeadzone = 0;
        int stickCurve = -1;
        int gyroAim = -1;
        int gyroSens = 0;
        bool ok = PortSettingsGetInt("GTA:San Andreas", "CirclePadSensitivity", &cpadSens);
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickSensitivity", &cstickSens) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "CStickDeadzone", &cstickDeadzone) && ok;
        ok = PortSettingsGetInt("GTA:San Andreas", "StickCurve", &stickCurve) && ok;
        bool gyroRead = PortSettingsGetInt("GTA:San Andreas", "GyroAim", &gyroAim);
        ok = PortSettingsGetInt("GTA:San Andreas", "GyroSensitivityPercent", &gyroSens) && ok;
        if (!ok || gyroRead || cpadSens != PORT_3DS_CPAD_SENS_DEFAULT ||
            cstickSens != PORT_3DS_CSTICK_SENS_DEFAULT || cstickDeadzone != PORT_3DS_CSTICK_DEADZONE_DEFAULT ||
            stickCurve != PORT_3DS_STICK_CURVE_DEFAULT || gyroSens != PORT_GYRO_SENS_DEFAULT) {
            fprintf(stderr, "controls defaults failed: cpad=%d sens=%d dz=%d curve=%d gyroRead=%d gsens=%d\n",
                    cpadSens, cstickSens, cstickDeadzone, stickCurve, gyroRead ? 1 : 0, gyroSens);
            return 1;
        }
        return 0;
    }

    if (strcmp(mode, "--settings-bad-recover") == 0) {
        char fxaa[8] = {0};
        if (PortSettingsGetString("GTA:San Andreas", "FXAA", fxaa, sizeof(fxaa))) {
            fprintf(stderr, "corrupt sa.ini should not return FXAA=%s\n", fxaa);
            return 1;
        }
        PortSettingsSetString("GTA:San Andreas", "FXAA", "1");
        PortSettingsSetInt("GTA:San Andreas", "FrameLimit", 20);
        PortSettingsSetInt("GTA:San Andreas", "BottomScreen", 2);
        return 0;
    }

    char fxaa[8] = {0};
    int frameLimit = 0;
    int bottomScreen = -1;
    bool ok = PortSettingsGetString("GTA:San Andreas", "FXAA", fxaa, sizeof(fxaa));
    ok = PortSettingsGetInt("GTA:San Andreas", "FrameLimit", &frameLimit) && ok;
    ok = PortSettingsGetInt("GTA:San Andreas", "BottomScreen", &bottomScreen) && ok;
    if (!ok || strcmp(fxaa, "1") != 0 || frameLimit != 20 || bottomScreen != 2) {
        fprintf(stderr, "settings reload failed: FXAA=%s FrameLimit=%d BottomScreen=%d\n", fxaa, frameLimit,
                bottomScreen);
        return 1;
    }
    return 0;
}

void CheckSettings(const char *program)
{
    CHECK(IsUserSettingsFrameLimit(30));
    CHECK(IsUserSettingsFrameLimit(20));
    {
        std::vector<CLegacySetting> legacy;
        CLegacySetting fl;
        fl.name = "FrameLimit";
        fl.value = "20";
        legacy.push_back(fl);
        CSetFile setFile;
        memset(&setFile, 0, sizeof(setFile));
        setFile.exists = true;
        setFile.menuValid = true;
        setFile.frameLimiter = false;
        CIniDocument doc;
        UserSettingsImport(legacy, setFile, &doc);
        std::string importedLimit;
        CHECK(doc.Get("Display", "FrameLimit", &importedLimit) && importedLimit == "20");
    }

    std::string target = Path("sa.ini");
    std::string temporary = target + ".tmp";
    std::string backup = target + ".bak";
    std::string legacyPath = Path("settings.ini");

    const char legacyText[] = "[GTA:San Andreas]\nFXAA=1\nBottomScreen=2\nStereo3D=1\n";
    CHECK(WriteWholeFile(legacyPath, legacyText, sizeof(legacyText) - 1));
    CHECK(RunChild(program, "--settings-legacy-import"));
    CHECK(access(target.c_str(), F_OK) == 0);
    CHECK(access(temporary.c_str(), F_OK) != 0);
    CHECK(access(backup.c_str(), F_OK) != 0);
    CHECK(access((target + ".new").c_str(), F_OK) != 0);

    const char ignoredLegacy[] = "[GTA:San Andreas]\nFXAA=0\nBottomScreen=0\n";
    CHECK(WriteWholeFile(legacyPath, ignoredLegacy, sizeof(ignoredLegacy) - 1));
    CHECK(RunChild(program, "--settings-read"));

    unlink(target.c_str());
    unlink(legacyPath.c_str());

    CHECK(RunChild(program, "--settings-write"));
    CHECK(RunChild(program, "--settings-read"));

    CHECK(access(temporary.c_str(), F_OK) != 0);
    CHECK(access(backup.c_str(), F_OK) != 0);
    CHECK(access((target + ".new").c_str(), F_OK) != 0);

    CHECK(WriteWholeFile(temporary, "partial", 7));
    CHECK(PortPersistRecover(target.c_str()));
    CHECK(RunChild(program, "--settings-read"));
    CHECK(access(temporary.c_str(), F_OK) != 0);

    CHECK(rename(target.c_str(), backup.c_str()) == 0);
    CHECK(WriteWholeFile(temporary, "partial", 7));
    PortPersistRecoverUserFiles();
    CHECK(RunChild(program, "--settings-read"));
    CHECK(access(backup.c_str(), F_OK) != 0);
    CHECK(access(temporary.c_str(), F_OK) != 0);

    const unsigned char badBytes[4] = {0x00, 0xff, 0xfe, 0x01};
    CHECK(WriteWholeFile(target, badBytes, sizeof(badBytes)));
    CHECK(RunChild(program, "--settings-bad-recover"));
    std::vector<unsigned char> savedBad;
    CHECK(ReadWholeFile(target + ".bad", &savedBad));
    CHECK(savedBad.size() == sizeof(badBytes) && memcmp(&savedBad[0], badBytes, sizeof(badBytes)) == 0);
    CHECK(access((target + ".bad.bak").c_str(), F_OK) != 0);
    CHECK(RunChild(program, "--settings-read"));
}

void CheckHeldSettings()
{
    std::string target = Path("sa.ini");
    std::string value;
    UserSettingsSetFolder(userDirectory);
    PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 25);
    CHECK(UserSettingsSave());

    // A slider held for 35 steps in the menu is written once, when the menu closes.
    menuOpen = true;
    settingsWrites = 0;
    for (int step = 1; step <= 35; step++)
        PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 25 + step);
    int level = 0;
    CHECK(PortSettingsGetInt("GTA:San Andreas", "CirclePadSensitivity", &level) && level == 60);
    menuOpen = false;
    CHECK(UserSettingsSave());
    printf("settings writes for 35 slider steps: %d\n", settingsWrites);
    CHECK(settingsWrites == 1);

    // A save that marks the settings changed writes nothing while every value is the same.
    settingsWrites = 0;
    UserSettingsMarkChanged();
    CHECK(UserSettingsSave());
    menuOpen = true;
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 30);
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 15);
    CHECK(UserSettingsSave());
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 20);
    CHECK(settingsWrites == 1);

    // Leaving a page, a suspend and an exit save from inside the menu.
    settingsWrites = 0;
    CHECK(UserSettingsSave());
    CHECK(settingsWrites == 1);
    menuOpen = false;

    // Outside the menu a change is written at once.
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 35);
    CHECK(settingsWrites == 2);

    std::vector<unsigned char> raw;
    CHECK(ReadWholeFile(target, &raw));
    CIniDocument written;
    written.Parse(std::string((const char *)&raw[0], raw.size()));
    CHECK(written.Get("Controls", "CirclePadSensitivity", &value) && value == "60");
    CHECK(written.Get("Controls", "CStickDeadzone", &value) && value == "35");

    // A failed write keeps the change for the next save.
    CHECK(!UserSettingsSaveFailed());
    CHECK(mkdir((target + ".tmp").c_str(), 0755) == 0);
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 40);
    CHECK(settingsWrites == 2);
    CHECK(UserSettingsSaveFailed());
    CHECK(rmdir((target + ".tmp").c_str()) == 0);
    CHECK(UserSettingsSave());
    CHECK(settingsWrites == 3);
    CHECK(!UserSettingsSaveFailed());

    // A change taken back after a failed write leaves nothing to report.
    CHECK(mkdir((target + ".tmp").c_str(), 0755) == 0);
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 35);
    CHECK(UserSettingsSaveFailed());
    PortSettingsSetInt("GTA:San Andreas", "CStickDeadzone", 40);
    CHECK(!UserSettingsSaveFailed());
    CHECK(rmdir((target + ".tmp").c_str()) == 0);
    unlink(target.c_str());
}

bool SameBytes(const std::string &path, const std::string &expected)
{
    std::vector<unsigned char> data;
    return ReadWholeFile(path, &data) && data.size() == expected.size() &&
           memcmp(&data[0], expected.data(), expected.size()) == 0;
}

// Start with a stored file whose reads fail, and return whether its settings arrived.
bool StartWithReadFault(const std::string &stored, ReadFault fault, int reads)
{
    CHECK(WriteWholeFile(Path("sa.ini"), stored.data(), stored.size()));
    UserSettingsSetFolder(userDirectory);
    readFault = fault;
    faultedReads = reads;
    std::string value;
    const bool arrived = UserSettingsGet("Controls", "CirclePadSensitivity", &value) && value == "60";
    faultedReads = 0;
    return arrived;
}

void CheckNewSettingsBesideUnread(const std::string &kept, const std::string &stored)
{
    // The unread file is moved only when there is something new to write.
    CHECK(SameBytes(Path("sa.ini"), stored));
    PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 75);
    CHECK(!UserSettingsSaveFailed());
    CHECK(SameBytes(kept, stored));
    std::string value;
    UserSettingsSetFolder(userDirectory);
    CHECK(UserSettingsGet("Controls", "CirclePadSensitivity", &value) && value == "75");
}

void CheckUnreadSettings()
{
    const std::string target = Path("sa.ini");
    const std::string bad = target + ".bad";
    std::string stored = "[Controls]\nCirclePadSensitivity=60\n";
    while (stored.size() < 9000)
        stored += "; a line the player wrote\n";
    std::string second = stored + "; another one\n";
    unlink(bad.c_str());

    // Every read fails: the defaults are used, and the old file stays under another name.
    CHECK(!StartWithReadFault(stored, READ_CUT_SHORT, 1000));
    CheckNewSettingsBesideUnread(bad, stored);
    // The next failure does not replace what the first one kept.
    CHECK(!StartWithReadFault(second, READ_ERROR, 1000));
    CheckNewSettingsBesideUnread(bad + "2", second);
    CHECK(SameBytes(bad, stored));
    CHECK(unlink(bad.c_str()) == 0 && unlink((bad + "2").c_str()) == 0);

    // The file cannot even be opened.
    CHECK(WriteWholeFile(target, stored.data(), stored.size()));
    UserSettingsSetFolder(userDirectory);
    struct rlimit files, none;
    CHECK(getrlimit(RLIMIT_NOFILE, &files) == 0);
    none = files;
    none.rlim_cur = 0;
    CHECK(setrlimit(RLIMIT_NOFILE, &none) == 0);
    std::string value;
    const bool opened = UserSettingsGet("Controls", "CirclePadSensitivity", &value);
    CHECK(setrlimit(RLIMIT_NOFILE, &files) == 0);
    CHECK(!opened);
    CheckNewSettingsBesideUnread(bad, stored);
    CHECK(unlink(bad.c_str()) == 0);

    // A fault that passes costs a few tries and nothing else.
    CHECK(StartWithReadFault(stored, READ_CUT_SHORT, 1));
    CHECK(StartWithReadFault(stored, READ_ERROR, 2));
    CHECK(UserSettingsSave());
    CHECK(SameBytes(target, stored));
    CHECK(access(bad.c_str(), F_OK) != 0);

    // The old file cannot be moved: it stays in place, and the failed write is reported.
    CHECK(!StartWithReadFault(stored, READ_ERROR, 1000));
    for (int i = 1; i <= 9; i++) {
        const std::string taken = i > 1 ? bad + (char)('0' + i) : bad;
        CHECK(WriteWholeFile(taken, "earlier", 7));
    }
    PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 75);
    CHECK(UserSettingsSaveFailed());
    CHECK(SameBytes(target, stored));
    CHECK(access((target + ".tmp").c_str(), F_OK) != 0);
    for (int i = 1; i <= 9; i++) {
        const std::string taken = i > 1 ? bad + (char)('0' + i) : bad;
        CHECK(SameBytes(taken, "earlier") && unlink(taken.c_str()) == 0);
    }
    CHECK(UserSettingsSave());
    CHECK(!UserSettingsSaveFailed());
    CHECK(SameBytes(bad, stored));
    CHECK(unlink(bad.c_str()) == 0);

    // A replacement cut off by a power loss, whose backup could not be put back at the start.
    CHECK(WriteWholeFile(target + ".bak", stored.data(), stored.size()) && unlink(target.c_str()) == 0);
    UserSettingsSetFolder(userDirectory);
    PortSettingsSetInt("GTA:San Andreas", "CirclePadSensitivity", 75);
    CHECK(UserSettingsSaveFailed());
    CHECK(access(target.c_str(), F_OK) != 0);
    PortPersistRecoverUserFiles();
    CHECK(SameBytes(target, stored));
    unlink(target.c_str());
}

void CheckGalleryAndControlsSettings(const char *program)
{
    // Verify gallery photo setting defaults to true and round-trips both states cleanly.
    {
        CIniDocument emptyDoc;
        emptyDoc.AddSkeleton();
        CMenuSettings defSettings;
        memset(&defSettings, 0, sizeof(defSettings));
        defSettings.savePhotos = true;
        CHECK(!MenuSettingsRead(emptyDoc, &defSettings));
        CHECK(defSettings.savePhotos);

        defSettings.mouseAccel = 0.000625f;
        defSettings.lod = 1.2f;
        defSettings.antiAliasing = 1;
        defSettings.savePhotos = false;
        CIniDocument docFalse;
        docFalse.AddSkeleton();
        MenuSettingsWrite(defSettings, docFalse);
        std::string serializedFalse = docFalse.Write();
        CIniDocument parsedFalse;
        parsedFalse.Parse(serializedFalse);
        CMenuSettings readFalse;
        memset(&readFalse, 0, sizeof(readFalse));
        readFalse.savePhotos = true;
        CHECK(MenuSettingsRead(parsedFalse, &readFalse));
        CHECK(!readFalse.savePhotos);

        defSettings.savePhotos = true;
        CIniDocument docTrue;
        docTrue.AddSkeleton();
        MenuSettingsWrite(defSettings, docTrue);
        std::string serializedTrue = docTrue.Write();
        CIniDocument parsedTrue;
        parsedTrue.Parse(serializedTrue);
        CMenuSettings readTrue;
        memset(&readTrue, 0, sizeof(readTrue));
        readTrue.savePhotos = false;
        CHECK(MenuSettingsRead(parsedTrue, &readTrue));
        CHECK(readTrue.savePhotos);

        // Out-of-range gallery flag preserves the caller default.
        CIniDocument docBad;
        docBad.Parse("[Game]\nSavePhotosToGallery=7\n");
        CMenuSettings readBad;
        memset(&readBad, 0, sizeof(readBad));
        readBad.savePhotos = true;
        CHECK(MenuSettingsRead(docBad, &readBad));
        CHECK(readBad.savePhotos);
    }

    // Verify all 3DS control settings map into the [Controls] section.
    const char *controlKeys[] = {
        "CirclePadSensitivity", "CStickSensitivity", "CStickDeadzone", "StickCurve", "GyroAim",
        "GyroSensitivityPercent", "GyroLockBreak", "GyroBias", "VehicleCamera", "FootCamera",
        "SwapCStickDpad", "CirclePadPro", "TouchDebounce", "ControlMap",
    };
    for (size_t i = 0; i < sizeof(controlKeys) / sizeof(controlKeys[0]); i++) {
        const char *section = NULL;
        const char *key = NULL;
        bool inverted = true;
        UserSettingsNamedKey(controlKeys[i], &section, &key, &inverted);
        CHECK(section != NULL && strcmp(section, "Controls") == 0);
        CHECK(key != NULL && strcmp(key, controlKeys[i]) == 0);
        CHECK(!inverted);
    }

    CHECK(PortGyroSanitizeMode(7) == PORT_GYRO_OFF && PortGyroSanitizeMode(-1) == PORT_GYRO_OFF);
    // The stored one keeps the meaning it had when it was the only value beside off.
    CHECK(PortGyroSanitizeMode(1) == PORT_GYRO_FOOT_AND_TURRETS);
    CHECK(PortGyroSanitizeMode(2) == PORT_GYRO_ON_FOOT);
    CHECK(PortGyroSanitizeSensitivity(0) == PORT_GYRO_SENS_MIN);
    CHECK(PortGyroSanitizeSensitivity(999) == PORT_GYRO_SENS_MAX);

    std::string target = Path("sa.ini");
    unlink(target.c_str());

    // Verify default values are filled under [Controls] on first save.
    CHECK(RunChild(program, "--settings-controls-defaults"));
    {
        std::vector<unsigned char> raw;
        CHECK(ReadWholeFile(target, &raw));
        std::string text((const char *)&raw[0], raw.size());
        CIniDocument doc;
        doc.Parse(text);
        std::string val;
        CHECK(doc.Get("Controls", "CirclePadSensitivity", &val) && val == "100");
        CHECK(doc.Get("Controls", "CStickSensitivity", &val) && val == "100");
        CHECK(doc.Get("Controls", "CStickDeadzone", &val) && val == "15");
        CHECK(doc.Get("Controls", "StickCurve", &val) && val == "1");
        CHECK(doc.Get("Controls", "VehicleCamera", &val) && val == "0");
        CHECK(doc.Get("Controls", "FootCamera", &val) && val == "0");
        CHECK(doc.Get("Controls", "SwapCStickDpad", &val) && val == "0");
        CHECK(doc.Get("Controls", "CirclePadPro", &val) && val == "0");
        CHECK(doc.Get("Controls", "TouchDebounce", &val) && val == "2");
        // Model-dependent defaults remain absent until the user chooses a value.
        CHECK(!doc.Has("Controls", "GyroAim"));
        CHECK(doc.Get("Controls", "GyroSensitivityPercent", &val) && val == "50");
        CHECK(doc.Get("Controls", "GyroLockBreak", &val) && val == "2");
        // No bias is written until one has been learned.
        CHECK(!doc.Has("Controls", "GyroBias"));
        CHECK(!doc.Has("Controls", "ControlMap"));
    }

    // Explicit GyroAim value is preserved when defaults are filled and saved.
    const char explicitGyroIni[] = "[Controls]\nGyroAim=2\n";
    CHECK(WriteWholeFile(target, explicitGyroIni, sizeof(explicitGyroIni) - 1));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=GyroAim=2"));

    // Verify round-trip write and reload across processes.
    CHECK(RunChild(program, "--settings-controls-write"));
    CHECK(RunChild(program, "--settings-controls-read"));

    // Verify a damaged control map falls back to the default layout.
    const char badMapIni[] = "[Controls]\nControlMap=1:AACDEFGHIJKLMNOPQ:0123:0000\n";
    CHECK(WriteWholeFile(target, badMapIni, sizeof(badMapIni) - 1));
    CHECK(RunChild(program, "--settings-control-map-invalid"));

    // Verify every value of these settings is read back as stored, and anything else is refused.
    static const char *const choiceKeys[] = {"GyroAim", "VehicleCamera"};
    static const char *const choiceValues[][2] = {{"0", "0"},    {"1", "1"},      {"2", "2"},  {"3", "none"},
                                                  {"-1", "none"}, {"on", "none"}, {"", "none"}};
    for (size_t i = 0; i < sizeof(choiceKeys) / sizeof(choiceKeys[0]); i++) {
        for (size_t j = 0; j < sizeof(choiceValues) / sizeof(choiceValues[0]); j++) {
            const std::string key = std::string(choiceKeys[i]) + "=";
            const std::string ini = "[Controls]\n" + key + choiceValues[j][0] + "\n";
            CHECK(WriteWholeFile(target, ini.c_str(), ini.size()));
            CHECK(RunChild(program, ("--settings-choice=" + key + choiceValues[j][1]).c_str()));
        }
    }
    static const char *const footValues[][2] = {{"0", "0"}, {"1", "1"}, {"2", "none"}, {"-1", "none"}};
    for (size_t i = 0; i < sizeof(footValues) / sizeof(footValues[0]); i++) {
        const std::string ini = std::string("[Controls]\nFootCamera=") + footValues[i][0] + "\n";
        CHECK(WriteWholeFile(target, ini.c_str(), ini.size()));
        CHECK(RunChild(program, (std::string("--settings-choice=FootCamera=") + footValues[i][1]).c_str()));
        const std::string swapIni = std::string("[Controls]\nSwapCStickDpad=") + footValues[i][0] + "\n";
        CHECK(WriteWholeFile(target, swapIni.c_str(), swapIni.size()));
        CHECK(RunChild(program, (std::string("--settings-choice=SwapCStickDpad=") + footValues[i][1]).c_str()));
        const std::string cppIni = std::string("[Controls]\nCirclePadPro=") + footValues[i][0] + "\n";
        CHECK(WriteWholeFile(target, cppIni.c_str(), cppIni.size()));
        CHECK(RunChild(program, (std::string("--settings-choice=CirclePadPro=") + footValues[i][1]).c_str()));
    }

    // Verify the older gyroscope sensitivity is taken over once, as a level from 1 to 10 or as a percentage.
    static const int olderValues[][2] = {{1, 10},   {2, 20},   {3, 30},   {4, 40},    {5, 50},    {6, 60},
                                         {7, 70},   {8, 80},   {9, 90},   {10, 100},  {25, 25},   {30, 30},
                                         {55, 55},  {100, 100}, {195, 195}, {300, 300}, {0, 25},   {999, 300}};
    for (size_t i = 0; i < sizeof(olderValues) / sizeof(olderValues[0]); i++) {
        char older[64];
        char expected[64];
        snprintf(older, sizeof(older), "[Controls]\nGyroAim=1\nGyroSensitivity=%d\n", olderValues[i][0]);
        snprintf(expected, sizeof(expected), "--settings-choice=GyroSensitivityPercent=%d", olderValues[i][1]);
        CHECK(WriteWholeFile(target, older, strlen(older)));
        CHECK(RunChild(program, expected));
        // The first start fills the missing defaults and saves, and later ones read the new key.
        CHECK(RunChild(program, "--settings-start"));
        CHECK(RunChild(program, expected));
        CHECK(RunChild(program, "--settings-start"));
        CHECK(RunChild(program, expected));
    }
    // Ten percent under the new key stays ten percent, whatever the older key says.
    static const char *const bothKeys[] = {"[Controls]\nGyroSensitivityPercent=10\n",
                                           "[Controls]\nGyroSensitivityPercent=10\nGyroSensitivity=5\n"};
    for (size_t i = 0; i < sizeof(bothKeys) / sizeof(bothKeys[0]); i++) {
        CHECK(WriteWholeFile(target, bothKeys[i], strlen(bothKeys[i])));
        CHECK(RunChild(program, "--settings-start"));
        CHECK(RunChild(program, "--settings-choice=GyroSensitivityPercent=10"));
    }
    // An older value that is no number leaves the default.
    const char olderText[] = "[Controls]\nGyroSensitivity=fast\n";
    CHECK(WriteWholeFile(target, olderText, sizeof(olderText) - 1));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=GyroSensitivityPercent=50"));

    // Verify low out-of-range values clamp and invalid GyroAim falls back to default.
    const char lowIni[] =
        "[Controls]\nCirclePadSensitivity=5\nCStickSensitivity=10\nCStickDeadzone=0\n"
        "StickCurve=-3\nGyroAim=7\nGyroSensitivityPercent=0\nGyroLockBreak=-1\n";
    CHECK(WriteWholeFile(target, lowIni, sizeof(lowIni) - 1));
    CHECK(RunChild(program, "--settings-controls-clamp-low"));

    // Verify high out-of-range values clamp cleanly to their maximum bounds.
    const char highIni[] =
        "[Controls]\nCirclePadSensitivity=999\nCStickSensitivity=999\nCStickDeadzone=80\n"
        "StickCurve=9\nGyroSensitivityPercent=999\nGyroLockBreak=9\n";
    CHECK(WriteWholeFile(target, highIni, sizeof(highIni) - 1));
    CHECK(RunChild(program, "--settings-controls-clamp-high"));
}

void CheckLightingSetting(const char *program)
{
    const std::string target = Path("sa.ini");
    unlink(target.c_str());
    CHECK(RunChild(program, "--settings-lighting=0"));

    // Both values survive a restart, under the section of the other picture settings.
    CHECK(RunChild(program, "--settings-lighting-write=1"));
    CHECK(RunChild(program, "--settings-lighting=1"));
    std::vector<unsigned char> raw;
    CHECK(ReadWholeFile(target, &raw));
    CIniDocument written;
    written.Parse(std::string((const char *)&raw[0], raw.size()));
    std::string value;
    CHECK(written.Get("Port", "Lighting", &value) && value == "1");
    CHECK(RunChild(program, "--settings-lighting-write=0"));
    CHECK(RunChild(program, "--settings-lighting=0"));

    // Every value but the known ones means the PC lighting.
    static const char *const stored[][2] = {{"0", "0"}, {"1", "1"}, {"2", "0"}, {"-1", "0"}, {"PS2", "0"}, {"", "0"}};
    for (size_t i = 0; i < sizeof(stored) / sizeof(stored[0]); i++) {
        const std::string ini = std::string("[Port]\nLighting=") + stored[i][0] + "\n";
        CHECK(WriteWholeFile(target, ini.c_str(), ini.size()));
        CHECK(RunChild(program, (std::string("--settings-lighting=") + stored[i][1]).c_str()));
    }
    unlink(target.c_str());
}

// Extract the default integer stated in a key comment clause ending at "the default".
bool CommentNamedDefault(const std::string &comment, std::string *outNumber)
{
    size_t pos = comment.find("the default");
    if (pos == std::string::npos)
        return false;
    size_t scan = pos;
    if (scan > 0 && comment[scan - 1] == '(')
        scan--;
    size_t clauseStart = 0;
    for (size_t i = scan; i > 0; i--) {
        char c = comment[i - 1];
        if (c == ',' || c == ';' || c == '(' || (c == ':' && i < comment.size() && comment[i] == ' ')) {
            clauseStart = i;
            break;
        }
    }
    for (size_t i = clauseStart; i < pos; i++) {
        if (comment[i] >= '0' && comment[i] <= '9') {
            size_t end = i;
            while (end < pos && comment[end] >= '0' && comment[end] <= '9')
                end++;
            *outNumber = comment.substr(i, end - i);
            return true;
        }
    }
    return false;
}

void CheckPortSettingsAndComments(const char *program)
{
    const std::string target = Path("sa.ini");
    unlink(target.c_str());

    // First start writes every 3DS default, omits dead desktop keys, and matches its comments.
    CHECK(RunChild(program, "--settings-start"));
    std::vector<unsigned char> raw;
    CHECK(ReadWholeFile(target, &raw));
    std::string text((const char *)&raw[0], raw.size());
    CHECK(text.find("docs/settings.md") == std::string::npos);
    CHECK(text.find("(not settings)") == std::string::npos);
    CHECK(text.find("intro movie") == std::string::npos);

    CIniDocument doc;
    doc.Parse(text);
    CHECK(!doc.Has("Display", "MenuStyle"));
    CHECK(!doc.Has("Game", "StreamingMemoryMB"));
    CHECK(!doc.Has("Game", "DiscordPresence"));

    static const char *const portDefaults[][2] = {
        {"Lighting", "0"},       {"Bloom", "1"},          {"Shadows", "1"},          {"RealTimeShadow", "1"},
        {"StencilShadows", "0"}, {"FragLighting", "1"},   {"MatFxEnv", "1"},         {"HqTextures", "0"},
        {"GpuSkinning", "1"},    {"Stereo3D", "0"},       {"Top2DMode", "0"},        {"TopHud", "0"},
        {"BottomBrightness", "16"}, {"FpsCounter", "0"},  {"BannerPreset", "0"},
    };
    for (size_t i = 0; i < sizeof(portDefaults) / sizeof(portDefaults[0]); i++) {
        const char *section = NULL;
        const char *key = NULL;
        bool inverted = true;
        UserSettingsNamedKey(portDefaults[i][0], &section, &key, &inverted);
        CHECK(section != NULL && strcmp(section, "Port") == 0);
        CHECK(key != NULL && strcmp(key, portDefaults[i][0]) == 0 && !inverted);
        std::string val;
        CHECK(doc.Get("Port", portDefaults[i][0], &val) && val == portDefaults[i][1]);
    }
    // BottomScreen resolves per console model at runtime, so first save leaves it absent.
    {
        const char *section = NULL;
        const char *key = NULL;
        bool inverted = true;
        UserSettingsNamedKey("BottomScreen", &section, &key, &inverted);
        CHECK(section != NULL && strcmp(section, "Port") == 0);
        CHECK(key != NULL && strcmp(key, "BottomScreen") == 0 && !inverted);
        CHECK(!doc.Has("Port", "BottomScreen"));
    }

    // Verify every written key whose comment names a default states the exact same value.
    std::string prevComment;
    int checkedDefaults = 0;
    size_t lineStart = 0;
    while (lineStart < text.size()) {
        size_t lineEnd = text.find('\n', lineStart);
        if (lineEnd == std::string::npos)
            lineEnd = text.size();
        std::string line = text.substr(lineStart, lineEnd - lineStart);
        lineStart = lineEnd + 1;
        if (line.empty()) {
            prevComment.clear();
            continue;
        }
        if (line[0] == ';') {
            prevComment = line;
            continue;
        }
        if (line[0] == '[') {
            prevComment.clear();
            continue;
        }
        size_t eq = line.find('=');
        if (eq != std::string::npos && !prevComment.empty()) {
            std::string val = line.substr(eq + 1);
            std::string commentDefault;
            if (CommentNamedDefault(prevComment, &commentDefault)) {
                CHECK(commentDefault == val);
                checkedDefaults++;
            }
        }
        prevComment.clear();
    }
    CHECK(checkedDefaults >= 30);

    // Existing 1.0.1 [Port] values survive load and rewrite intact alongside new comments.
    static const char *const existingPort[][2] = {
        {"Lighting", "1"},       {"Bloom", "0"},           {"Shadows", "0"},       {"RealTimeShadow", "0"},
        {"StencilShadows", "1"}, {"FragLighting", "0"},    {"MatFxEnv", "0"},      {"HqTextures", "1"},
        {"GpuSkinning", "0"},    {"Stereo3D", "1"},        {"Top2DMode", "2"},     {"TopHud", "2"},
        {"BottomScreen", "4"},   {"BottomBrightness", "9"}, {"FpsCounter", "1"},  {"BannerPreset", "3"},
    };
    std::string oldIni = "[Port]\n";
    for (size_t i = 0; i < sizeof(existingPort) / sizeof(existingPort[0]); i++)
        oldIni += std::string(existingPort[i][0]) + "=" + existingPort[i][1] + "\n";
    CHECK(WriteWholeFile(target, oldIni.data(), oldIni.size()));
    CHECK(RunChild(program, "--settings-start"));
    for (size_t i = 0; i < sizeof(existingPort) / sizeof(existingPort[0]); i++) {
        std::string arg = std::string("--settings-choice=") + existingPort[i][0] + "=" + existingPort[i][1];
        CHECK(RunChild(program, arg.c_str()));
    }

    // Legacy Top2DMode=1 (2x AA) automatically migrates to 2 (800x240 wide) on load and rewrite.
    const char legacyTop2dIni[] = "[Port]\nTop2DMode=1\n";
    CHECK(WriteWholeFile(target, legacyTop2dIni, sizeof(legacyTop2dIni) - 1));
    CHECK(RunChild(program, "--settings-choice=Top2DMode=2"));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=Top2DMode=2"));
    std::vector<unsigned char> migratedRaw;
    CHECK(ReadWholeFile(target, &migratedRaw));
    CIniDocument migratedDoc;
    migratedDoc.Parse(std::string((const char *)&migratedRaw[0], migratedRaw.size()));
    std::string migratedTop2d;
    CHECK(migratedDoc.Get("Port", "Top2DMode", &migratedTop2d) && migratedTop2d == "2");

    // Clamping and range checks match frontend_3ds.cpp validation rules.
    const char rangeIni[] =
        "[Port]\nBottomBrightness=99\nBottomScreen=9\nTopHud=5\nTop2DMode=7\nLighting=3\nBannerPreset=9\n";
    CHECK(WriteWholeFile(target, rangeIni, sizeof(rangeIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomBrightness=16"));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=none"));
    CHECK(RunChild(program, "--settings-choice=TopHud=none"));
    CHECK(RunChild(program, "--settings-choice=Top2DMode=none"));
    CHECK(RunChild(program, "--settings-choice=Lighting=none"));
    CHECK(RunChild(program, "--settings-choice=BannerPreset=none"));

    const char old3dsBottomIni[] = "[Port]\nBottomScreen=5\n";
    CHECK(WriteWholeFile(target, old3dsBottomIni, sizeof(old3dsBottomIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=5"));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=5"));
    const char shoulderBottomIni[] = "[Port]\nBottomScreen=6\n";
    CHECK(WriteWholeFile(target, shoulderBottomIni, sizeof(shoulderBottomIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=6"));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=6"));
    const char outOfRangeBottomIni[] = "[Port]\nBottomScreen=7\n";
    CHECK(WriteWholeFile(target, outOfRangeBottomIni, sizeof(outOfRangeBottomIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=none"));
    const char negativeBottomIni[] = "[Port]\nBottomScreen=-1\n";
    CHECK(WriteWholeFile(target, negativeBottomIni, sizeof(negativeBottomIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomScreen=none"));

    const char lowBrightIni[] = "[Port]\nBottomBrightness=-5\n";
    CHECK(WriteWholeFile(target, lowBrightIni, sizeof(lowBrightIni) - 1));
    CHECK(RunChild(program, "--settings-choice=BottomBrightness=0"));

    // Legacy UpdateChannel lines from older sa.ini files are ignored cleanly without breaking load.
    const char legacyUpdateIni[] = "[Port]\nUpdateChannel=0\nFpsCounter=1\n";
    CHECK(WriteWholeFile(target, legacyUpdateIni, sizeof(legacyUpdateIni) - 1));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=FpsCounter=1"));

    const char cppOnIni[] = "[Controls]\nCirclePadPro=1\n";
    CHECK(WriteWholeFile(target, cppOnIni, sizeof(cppOnIni) - 1));
    CHECK(RunChild(program, "--settings-start"));
    CHECK(RunChild(program, "--settings-choice=CirclePadPro=1"));
    const char cppBadIni[] = "[Controls]\nCirclePadPro=on\n";
    CHECK(WriteWholeFile(target, cppBadIni, sizeof(cppBadIni) - 1));
    CHECK(RunChild(program, "--settings-choice=CirclePadPro=none"));

    static const char *const touchDebounceValues[][2] = {
        {"0", "0"}, {"2", "2"}, {"11", "11"}, {"12", "none"}, {"-1", "none"}, {"on", "none"}, {"", "none"},
    };
    for (size_t i = 0; i < sizeof(touchDebounceValues) / sizeof(touchDebounceValues[0]); i++) {
        const std::string ini = std::string("[Controls]\nTouchDebounce=") + touchDebounceValues[i][0] + "\n";
        CHECK(WriteWholeFile(target, ini.c_str(), ini.size()));
        CHECK(RunChild(program, (std::string("--settings-choice=TouchDebounce=") + touchDebounceValues[i][1]).c_str()));
    }

    unlink(target.c_str());
}

void CheckSaves()
{
    std::string target = Path("GTASAsf1.b");
    std::string temporary = target + ".tmp";
    std::string backup = target + ".bak";
    std::vector<unsigned char> first = MakeSave(3);
    std::vector<unsigned char> second = MakeSave(79);
    std::vector<unsigned char> third = MakeSave(151);

    CHECK(WriteWholeFile(temporary, &first[0], first.size()));
    CHECK(PortPersistReplace(temporary.c_str(), target.c_str(), true));
    CheckSave(target, first);

    CHECK(WriteWholeFile(temporary, &second[0], second.size()));
    CHECK(PortPersistReplace(temporary.c_str(), target.c_str(), true));
    CheckSave(target, second);
    CHECK(access(temporary.c_str(), F_OK) != 0);
    CHECK(access(backup.c_str(), F_OK) != 0);

    CHECK(WriteWholeFile(temporary, &third[0], 4096));
    CHECK(PortPersistRecover(target.c_str()));
    CheckSave(target, second);
    CHECK(access(temporary.c_str(), F_OK) != 0);

    CHECK(rename(target.c_str(), backup.c_str()) == 0);
    CHECK(WriteWholeFile(temporary, &third[0], 4096));
    PortPersistRecoverUserFiles();
    CheckSave(target, second);
    CHECK(access(backup.c_str(), F_OK) != 0);
    CHECK(access(temporary.c_str(), F_OK) != 0);

    CHECK(WriteWholeFile(temporary, &third[0], third.size()));
    CHECK(rename(target.c_str(), backup.c_str()) == 0);
    CHECK(rename(temporary.c_str(), target.c_str()) == 0);
    CHECK(PortPersistRecover(target.c_str()));
    CheckSave(target, third);
    CHECK(access(backup.c_str(), F_OK) != 0);

    CHECK(!PortPersistReplace(temporary.c_str(), target.c_str(), true));
    CheckSave(target, third);

    std::string empty = Path("GTASAsf2.b");
    std::string emptyTemporary = empty + ".tmp";
    CHECK(WriteWholeFile(emptyTemporary, &first[0], 4096));
    CHECK(PortPersistRecover(empty.c_str()));
    CHECK(access(empty.c_str(), F_OK) != 0);
    CHECK(access(emptyTemporary.c_str(), F_OK) != 0);
}

void CleanUp()
{
    const char *names[] = {"sa.ini", "gta_sa.set", "settings.ini"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        std::string path = Path(names[i]);
        unlink(path.c_str());
        unlink((path + ".tmp").c_str());
        unlink((path + ".bak").c_str());
        unlink((path + ".new").c_str());
        unlink((path + ".bad").c_str());
        unlink((path + ".bad.bak").c_str());
    }
    for (int slot = 1; slot <= 8; slot++) {
        char name[32];
        snprintf(name, sizeof(name), "GTASAsf%d.b", slot);
        std::string path = Path(name);
        unlink(path.c_str());
        unlink((path + ".tmp").c_str());
        unlink((path + ".bak").c_str());
    }
    CHECK(rmdir(userDirectory) == 0);
}

}  // namespace

const char *PortUserDirectory()
{
    return userDirectory;
}

const char *PortGameUserDirectory()
{
    return userDirectory;
}

char *InitUserDirectories()
{
    return (char *)userDirectory;
}

bool UserSettingsHeld()
{
    return menuOpen;
}

void PortDiagEvent(const char *, const char *) {}

void PortDiagFailure(const char *operation, const char *path, int error)
{
    fprintf(stderr, "diagnostic: %s failed errno=%d path=%s\n", operation, error, path);
}

// Stand in for fread in the settings loader, so that a read can stop after its first block.
extern "C" size_t SettingsTestRead(void *data, size_t size, size_t count, FILE *file)
{
    static bool firstBlockRead;
    if (faultedReads > 0 && firstBlockRead) {
        faultedReads--;
        firstBlockRead = false;
        // A write to a stream opened for reading leaves its error flag set.
        if (readFault == READ_ERROR)
            CHECK(fputc(0, file) == EOF && ferror(file));
        return 0;
    }
    const size_t length = fread(data, size, count, file);
    firstBlockRead = length > 0;
    return length;
}

extern "C" BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags)
{
    if (!(flags & MOVEFILE_REPLACE_EXISTING) && access(to, F_OK) == 0)
        return FALSE;
    if (!PortPersistReplace(from, to, (flags & MOVEFILE_WRITE_THROUGH) != 0))
        return FALSE;
    settingsWrites++;
    return TRUE;
}

int main(int argc, char **argv)
{
    if (argc == 3) {
        userDirectory = argv[2];
        return SettingsChild(argv[1]);
    }

    char directory[] = "/tmp/gtasa-3ds-persistence-XXXXXX";
    if (!mkdtemp(directory)) {
        perror("persistence test directory");
        return 1;
    }
    userDirectory = directory;

    CheckSettings(argv[0]);
    CheckHeldSettings();
    CheckLightingSetting(argv[0]);
    CheckPortSettingsAndComments(argv[0]);
    CheckUnreadSettings();
    CheckGalleryAndControlsSettings(argv[0]);
    CheckSaves();
    CleanUp();

    if (failures) {
        fprintf(stderr, "persistence_test: %d failed\n", failures);
        return 1;
    }
    printf("persistence_test: ok\n");
    return 0;
}
