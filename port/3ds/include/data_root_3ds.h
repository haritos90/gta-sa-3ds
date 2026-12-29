#ifndef GTASA_3DS_DATA_ROOT_H
#define GTASA_3DS_DATA_ROOT_H

#include <stddef.h>

// Card folder of the game data, caches, logs and user files.
// - a build that names its own folder installs beside the standard one
#ifdef GTASA_3DS_ROOT
#define GTASA_3DS_SEPARATE_ROOT 1
#else
#define GTASA_3DS_ROOT "/3ds/gtasa"
#endif

#define GTASA_3DS_ROOT_PATH "sdmc:" GTASA_3DS_ROOT
#define GTASA_3DS_USER_PATH GTASA_3DS_ROOT_PATH "/user"
#define GTASA_3DS_PS2_ROOT "/3ds/gtasa-ps2"
#define GTASA_3DS_PS2_ROOT_PATH "sdmc:" GTASA_3DS_PS2_ROOT
#define GTASA_3DS_PS2_USER_PATH GTASA_3DS_PS2_ROOT_PATH "/user"
#define GTASA_3DS_LAUNCHER_INI_PATH "sdmc:/3ds/gtasa-launcher.ini"

enum PortDataRootChoice {
    PORT_DATA_CHOICE_NONE = 0,
    PORT_DATA_CHOICE_PC = 1,
    PORT_DATA_CHOICE_PS2 = 2,
};

enum PortDataRootResolution {
    PORT_DATA_RES_SELECTED = 0,
    PORT_DATA_RES_PICKER_REQUIRED = 1,
    PORT_DATA_RES_NONE_AVAILABLE = 2,
};

struct PortDataLauncherConfig {
    PortDataRootChoice remembered;
    PortDataRootChoice oneShot;
};

// Return active SD data root paths, always pinned on separate-root builds.
const char *PortDataRoot();
const char *PortDataRootPath();
const char *PortDataUserPath();
bool PortDataIsPs2();
bool PortDataBothAvailable();
bool PortDataHasPc();
bool PortDataHasPs2();

// Verify that a folder holds both models/gta3.img and data/gta.dat case-insensitively.
bool PortDataRootFolderValid(const char *rootPath);

// Probe SD folders and launcher INI without creating files on single-folder cards.
PortDataRootResolution PortDataResolveBoot(bool holdPicker);

// Switch active edition in memory; ignored on separate-root builds.
void PortDataSetActive(bool isPs2);

// Read and update the shared launcher INI used on dual-edition cards.
bool PortDataLoadLauncherConfig(PortDataLauncherConfig *out);
bool PortDataSaveRememberedChoice(PortDataRootChoice choice);
bool PortDataWriteOneShotChoice(PortDataRootChoice choice);
PortDataRootChoice PortDataGetRememberedChoice();

// Reset cached runtime data-root state between isolated host test cases.
void PortDataResetForTest();

#endif
