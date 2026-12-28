#ifndef GTASA_3DS_SETTINGS_PRESETS_H
#define GTASA_3DS_SETTINGS_PRESETS_H

#include <stddef.h>
#include <stdint.h>

// Console hardware class detected once at startup for first-boot preset selection.
enum PortConsoleModel {
    PORT_CONSOLE_OLD_3DS = 0,
    PORT_CONSOLE_NEW_3DS = 1,
};

// User-selectable preset axis value for graphics and gameplay groups.
enum PortSettingsPreset {
    PORT_PRESET_PC = 0,
    PORT_PRESET_PS2 = 1,
    PORT_PRESET_CUSTOM = 2,
};

// Multi-caster shadow method for nearby world entities.
enum PortWorldShadowMode {
    PORT_WORLD_SHADOW_OFF = 0,
    PORT_WORLD_SHADOW_ATLAS = 1,
    PORT_WORLD_SHADOW_STENCIL = 2,
    PORT_WORLD_SHADOW_COUNT = 3,
};

// Ground-level sky and point-light fog rendering budget mode.
enum PortSkyCutMode {
    PORT_SKY_CUT_FULL = 0,
    PORT_SKY_CUT_REDUCED = 1,
    PORT_SKY_CUT_COUNT = 2,
};

// Texture mipmap interpolation filter selection.
enum PortMipFilterMode {
    PORT_MIP_FILTER_TRILINEAR = 0,
    PORT_MIP_FILTER_BILINEAR = 1,
    PORT_MIP_FILTER_COUNT = 2,
};

// Moving bottom-screen map redraw rate in hertz (0 means uncapped full rate).
enum PortBottomMapRate {
    PORT_BOTTOM_MAP_RATE_FULL = 0,
    PORT_BOTTOM_MAP_RATE_6HZ = 6,
};

// Text outline sampling directions around each glyph.
enum PortFontEdgeMode {
    PORT_FONT_EDGE_8WAY = 8,
    PORT_FONT_EDGE_4WAY = 4,
};

// Traffic, entity pool, far-clip, and visibility limit set.
enum PortWorldLimitsMode {
    PORT_WORLD_LIMITS_PC = 0,
    PORT_WORLD_LIMITS_PS2 = 1,
    PORT_WORLD_LIMITS_COUNT = 2,
};

// Draw distance bounds in sa.ini units; upper bound stays uncapped above 1.0 (100%).
static const float PORT_DRAW_DISTANCE_MIN = 0.50f;
static const float PORT_DRAW_DISTANCE_PS2 = 0.60f;
static const float PORT_DRAW_DISTANCE_PC_MIN = 0.925f;
static const float PORT_DRAW_DISTANCE_PC_DEFAULT = 1.2f;
static const float PORT_DRAW_DISTANCE_MAX = 1.8f;

// Visual FX quality indices matching FxQuality_e.
static const int PORT_FX_QUALITY_LOW = 0;
static const int PORT_FX_QUALITY_MEDIUM = 1;
static const int PORT_FX_QUALITY_HIGH = 2;
static const int PORT_FX_QUALITY_VERY_HIGH = 3;

// Population density percentage bounds and step size.
static const int PORT_DENSITY_MIN = 0;
static const int PORT_DENSITY_MAX = 100;
static const int PORT_DENSITY_STEP = 5;

// Every setting owned by the Graphics preset axis.
struct PortGraphicsSettings {
    int lighting;
    bool shadows;
    bool realTimeShadow;
    int worldShadows;
    bool bloom;
    bool fragLighting;
    bool matFxEnv;
    bool heatHaze;
    int skyCut;
    int fxQuality;
    float drawDistance;
    int mipFilter;
    int bottomMapRate;
    int fontEdgeWays;
};

// Every setting owned by the Gameplay preset axis.
struct PortGameplaySettings {
    int worldLimits;
    int pedDensity;
    int vehicleDensity;
    bool farStagger;
};

// Single source-of-truth preset row pairing Graphics and Gameplay definitions.
struct PortPresetTableRow {
    PortSettingsPreset preset;
    const char *name;
    PortGraphicsSettings graphics;
    PortGameplaySettings gameplay;
};

// Complete Graphics and Gameplay profile pair.
struct PortSettingsProfile {
    PortGraphicsSettings graphics;
    PortGameplaySettings gameplay;
};

// Starting preset choices for a console hardware model on first launch.
struct PortModelDefaults {
    PortConsoleModel model;
    PortSettingsPreset graphicsPreset;
    PortSettingsPreset gameplayPreset;
};

// Engine world-limit constants selected by the PC or PS2 gameplay limits mode.
struct PortWorldLimitsSpec {
    int randomCars;
    float carAhead;
    float carInView;
    float carFromCamera;
    float carRemoved;
    float emergencyCar;
    float parkedCar;
    float parkedBoat;
    int pedSlots;
    int vehicleSlots;
    int carKinds;
    bool busyRule;
    bool discTable;
    bool ps2FarClip;
    bool ps2VisDist;
};

// Return the single preset table (PC and PS2 rows) and optionally its row count.
const PortPresetTableRow *PortSettingsPresetTable(int *outCount);
const PortGraphicsSettings &PortSettingsGraphicsPresetRow(PortSettingsPreset preset);
const PortGameplaySettings &PortSettingsGameplayPresetRow(PortSettingsPreset preset);

// Apply all rows owned by a named preset; Custom leaves the target unchanged.
void PortSettingsApplyGraphicsPreset(PortSettingsPreset preset, PortGraphicsSettings *out);
void PortSettingsApplyGameplayPreset(PortSettingsPreset preset, PortGameplaySettings *out);

// Detect whether current settings match the PC row, PS2 row, or Custom.
PortSettingsPreset PortSettingsDetectGraphicsPreset(const PortGraphicsSettings &settings);
PortSettingsPreset PortSettingsDetectGameplayPreset(const PortGameplaySettings &settings);

// Resolve first-boot defaults for a console hardware model.
PortModelDefaults PortSettingsModelDefaults(PortConsoleModel model);
void PortSettingsInitForModel(PortConsoleModel model, PortSettingsProfile *out);

// Populate exact previous-release fallback defaults for absent keys during settings carry-over.
void PortSettingsInitLegacyBaseline(PortSettingsProfile *out);

// Sanitize individual setting values into valid ranges without capping draw distance at 1.0.
int PortSettingsSanitizeWorldShadows(int value);
int PortSettingsSanitizeSkyCut(int value);
int PortSettingsSanitizeFxQuality(int value);
float PortSettingsSanitizeDrawDistance(float value);
int PortSettingsSanitizeMipFilter(int value);
int PortSettingsSanitizeBottomMapRate(int value);
int PortSettingsSanitizeFontEdgeWays(int value);
int PortSettingsSanitizeWorldLimits(int value);
int PortSettingsSanitizeDensity(int value);
void PortSettingsSanitizeGraphics(PortGraphicsSettings *settings);
void PortSettingsSanitizeGameplay(PortGameplaySettings *settings);

// Compute continuous far-clip and streaming-radius scale from m_PrefsLOD:
// - values at or above stock PC minimum (0.925) keep full 1.0x world range
// - values below 0.925 scale smoothly down to 0.50x at 0.60 and proportionally below
float PortDrawDistanceWorldScale(float prefsLod);

// Return world-limit constants for a given mode, active live mode, or boot-frozen mode.
const PortWorldLimitsSpec &PortSettingsWorldLimitsFor(int mode);
const PortWorldLimitsSpec &PortSettingsActiveWorldLimits();
const PortWorldLimitsSpec &PortSettingsBootWorldLimits();

// Update live gameplay runtime state; latchBoot freezes pool and car-kind limits at startup.
void PortSettingsSetLiveGameplay(const PortGameplaySettings &gameplay, bool latchBoot);
const PortGameplaySettings &PortSettingsGetLiveGameplay();
int PortSettingsGetBootWorldLimitsMode();
bool PortSettingsGameplayNeedsRestart();

// Scale ambient pedestrian and vehicle caps without mutating script-visible density multipliers.
float PortSettingsScalePeds(float count);
float PortSettingsScaleCars(float count);
bool PortSettingsFarStaggerActive();

// Update and query the live world far-clip/streaming scale derived from m_PrefsLOD.
void PortSettingsSetLiveDrawDistance(float prefsLod);
float PortSettingsGetLiveDrawDistance();
float PortSettingsGetLiveDrawDistanceWorldScale();

#endif
