#include "settings_presets_3ds.h"

#include "vfx_settings_3ds.h"

#include <math.h>

namespace {

const float DRAW_DISTANCE_EPSILON = 0.0005f;
const float WORLD_SCALE_MIN = 0.30f;

// Single source-of-truth table for PC and PS2 Graphics and Gameplay presets.
const PortPresetTableRow kPresetTable[2] = {
    {
        PORT_PRESET_PC,
        "PC",
        {
            PORT_LIGHTING_PC,
            true,
            true,
            PORT_WORLD_SHADOW_ATLAS,
            true,
            true,
            true,
            true,
            PORT_SKY_CUT_FULL,
            PORT_FX_QUALITY_HIGH,
            PORT_DRAW_DISTANCE_PC_DEFAULT,
            PORT_MIP_FILTER_TRILINEAR,
            PORT_BOTTOM_MAP_RATE_FULL,
            PORT_FONT_EDGE_8WAY,
        },
        {
            PORT_WORLD_LIMITS_PC,
            100,
            100,
            false,
        },
    },
    {
        PORT_PRESET_PS2,
        "PS2",
        {
            PORT_LIGHTING_PS2,
            false,
            false,
            PORT_WORLD_SHADOW_OFF,
            false,
            false,
            false,
            false,
            PORT_SKY_CUT_REDUCED,
            PORT_FX_QUALITY_LOW,
            PORT_DRAW_DISTANCE_PS2,
            PORT_MIP_FILTER_BILINEAR,
            PORT_BOTTOM_MAP_RATE_6HZ,
            PORT_FONT_EDGE_4WAY,
        },
        {
            PORT_WORLD_LIMITS_PS2,
            70,
            80,
            true,
        },
    },
};

// PC and PS2 engine world-limit specifications matching the two game versions.
const PortWorldLimitsSpec kWorldLimitsTable[PORT_WORLD_LIMITS_COUNT] = {
    {45, 160.0f, 150.0f, 120.0f, 170.0f, 160.0f, 160.0f, 240.0f, 140, 110, 22, false, false, false, false},
    {30, 110.0f, 100.0f, 82.5f, 120.0f, 110.0f, 110.0f, 165.0f, 74, 70, 12, true, true, true, true},
};

PortGameplaySettings gLiveGameplay = {
    PORT_WORLD_LIMITS_PC,
    100,
    100,
    false,
};
int gBootWorldLimitsMode = PORT_WORLD_LIMITS_PC;
float gLiveDrawDistance = PORT_DRAW_DISTANCE_PC_DEFAULT;

bool FloatMatches(float a, float b)
{
    return fabsf(a - b) <= DRAW_DISTANCE_EPSILON;
}

bool GraphicsMatches(const PortGraphicsSettings &a, const PortGraphicsSettings &b)
{
    return a.lighting == b.lighting && a.shadows == b.shadows && a.realTimeShadow == b.realTimeShadow &&
           a.worldShadows == b.worldShadows && a.bloom == b.bloom && a.fragLighting == b.fragLighting &&
           a.matFxEnv == b.matFxEnv && a.heatHaze == b.heatHaze && a.skyCut == b.skyCut &&
           a.fxQuality == b.fxQuality && FloatMatches(a.drawDistance, b.drawDistance) &&
           a.mipFilter == b.mipFilter && a.bottomMapRate == b.bottomMapRate && a.fontEdgeWays == b.fontEdgeWays;
}

bool GameplayMatches(const PortGameplaySettings &a, const PortGameplaySettings &b)
{
    return a.worldLimits == b.worldLimits && a.pedDensity == b.pedDensity && a.vehicleDensity == b.vehicleDensity &&
           a.farStagger == b.farStagger;
}

}  // namespace

const PortPresetTableRow *PortSettingsPresetTable(int *outCount)
{
    if (outCount)
        *outCount = (int)(sizeof(kPresetTable) / sizeof(kPresetTable[0]));
    return kPresetTable;
}

const PortGraphicsSettings &PortSettingsGraphicsPresetRow(PortSettingsPreset preset)
{
    return preset == PORT_PRESET_PS2 ? kPresetTable[1].graphics : kPresetTable[0].graphics;
}

const PortGameplaySettings &PortSettingsGameplayPresetRow(PortSettingsPreset preset)
{
    return preset == PORT_PRESET_PS2 ? kPresetTable[1].gameplay : kPresetTable[0].gameplay;
}

void PortSettingsApplyGraphicsPreset(PortSettingsPreset preset, PortGraphicsSettings *out)
{
    if (!out)
        return;
    if (preset == PORT_PRESET_PC)
        *out = kPresetTable[0].graphics;
    else if (preset == PORT_PRESET_PS2)
        *out = kPresetTable[1].graphics;
}

void PortSettingsApplyGameplayPreset(PortSettingsPreset preset, PortGameplaySettings *out)
{
    if (!out)
        return;
    if (preset == PORT_PRESET_PC)
        *out = kPresetTable[0].gameplay;
    else if (preset == PORT_PRESET_PS2)
        *out = kPresetTable[1].gameplay;
}

PortSettingsPreset PortSettingsDetectGraphicsPreset(const PortGraphicsSettings &settings)
{
    PortGraphicsSettings clean = settings;
    PortSettingsSanitizeGraphics(&clean);
    for (size_t i = 0; i < sizeof(kPresetTable) / sizeof(kPresetTable[0]); i++) {
        if (GraphicsMatches(clean, kPresetTable[i].graphics))
            return kPresetTable[i].preset;
    }
    return PORT_PRESET_CUSTOM;
}

PortSettingsPreset PortSettingsDetectGameplayPreset(const PortGameplaySettings &settings)
{
    PortGameplaySettings clean = settings;
    PortSettingsSanitizeGameplay(&clean);
    for (size_t i = 0; i < sizeof(kPresetTable) / sizeof(kPresetTable[0]); i++) {
        if (GameplayMatches(clean, kPresetTable[i].gameplay))
            return kPresetTable[i].preset;
    }
    return PORT_PRESET_CUSTOM;
}

PortModelDefaults PortSettingsModelDefaults(PortConsoleModel model)
{
    PortModelDefaults defaults;
    defaults.model = model;
    if (model == PORT_CONSOLE_OLD_3DS) {
        defaults.graphicsPreset = PORT_PRESET_PS2;
        defaults.gameplayPreset = PORT_PRESET_PS2;
    } else {
        defaults.graphicsPreset = PORT_PRESET_PC;
        defaults.gameplayPreset = PORT_PRESET_PC;
    }
    return defaults;
}

void PortSettingsInitForModel(PortConsoleModel model, PortSettingsProfile *out)
{
    if (!out)
        return;
    const PortModelDefaults defaults = PortSettingsModelDefaults(model);
    PortSettingsApplyGraphicsPreset(defaults.graphicsPreset, &out->graphics);
    PortSettingsApplyGameplayPreset(defaults.gameplayPreset, &out->gameplay);
}

void PortSettingsInitLegacyBaseline(PortSettingsProfile *out)
{
    if (!out)
        return;
    out->graphics = kPresetTable[0].graphics;
    // Previous release left multi-caster world shadows disabled unless StencilShadows was enabled.
    out->graphics.worldShadows = PORT_WORLD_SHADOW_OFF;
    out->gameplay = kPresetTable[0].gameplay;
}

int PortSettingsSanitizeWorldShadows(int value)
{
    if (value == PORT_WORLD_SHADOW_ATLAS)
        return PORT_WORLD_SHADOW_ATLAS;
    if (value == PORT_WORLD_SHADOW_STENCIL)
        return PortVfxIsPs2Data() ? PORT_WORLD_SHADOW_ATLAS : PORT_WORLD_SHADOW_STENCIL;
    return PORT_WORLD_SHADOW_OFF;
}

int PortSettingsSanitizeSkyCut(int value)
{
    return value == PORT_SKY_CUT_REDUCED ? PORT_SKY_CUT_REDUCED : PORT_SKY_CUT_FULL;
}

int PortSettingsSanitizeFxQuality(int value)
{
    if (value < PORT_FX_QUALITY_LOW)
        return PORT_FX_QUALITY_LOW;
    if (value > PORT_FX_QUALITY_VERY_HIGH)
        return PORT_FX_QUALITY_VERY_HIGH;
    return value;
}

float PortSettingsSanitizeDrawDistance(float value)
{
    if (!(value >= PORT_DRAW_DISTANCE_MIN))
        return PORT_DRAW_DISTANCE_MIN;
    if (value > PORT_DRAW_DISTANCE_MAX)
        return PORT_DRAW_DISTANCE_MAX;
    return value;
}

int PortSettingsSanitizeMipFilter(int value)
{
    return value == PORT_MIP_FILTER_BILINEAR ? PORT_MIP_FILTER_BILINEAR : PORT_MIP_FILTER_TRILINEAR;
}

int PortSettingsSanitizeBottomMapRate(int value)
{
    return value == PORT_BOTTOM_MAP_RATE_6HZ ? PORT_BOTTOM_MAP_RATE_6HZ : PORT_BOTTOM_MAP_RATE_FULL;
}

int PortSettingsSanitizeFontEdgeWays(int value)
{
    return value == PORT_FONT_EDGE_4WAY ? PORT_FONT_EDGE_4WAY : PORT_FONT_EDGE_8WAY;
}

int PortSettingsSanitizeWorldLimits(int value)
{
    return value == PORT_WORLD_LIMITS_PS2 ? PORT_WORLD_LIMITS_PS2 : PORT_WORLD_LIMITS_PC;
}

int PortSettingsSanitizeDensity(int value)
{
    if (value < PORT_DENSITY_MIN)
        return PORT_DENSITY_MIN;
    if (value > PORT_DENSITY_MAX)
        return PORT_DENSITY_MAX;
    return value;
}

void PortSettingsSanitizeGraphics(PortGraphicsSettings *settings)
{
    if (!settings)
        return;
    settings->lighting = PortLightingSanitize(settings->lighting);
    settings->worldShadows = PortSettingsSanitizeWorldShadows(settings->worldShadows);
    settings->skyCut = PortSettingsSanitizeSkyCut(settings->skyCut);
    settings->fxQuality = PortSettingsSanitizeFxQuality(settings->fxQuality);
    settings->drawDistance = PortSettingsSanitizeDrawDistance(settings->drawDistance);
    settings->mipFilter = PortSettingsSanitizeMipFilter(settings->mipFilter);
    settings->bottomMapRate = PortSettingsSanitizeBottomMapRate(settings->bottomMapRate);
    settings->fontEdgeWays = PortSettingsSanitizeFontEdgeWays(settings->fontEdgeWays);
}

void PortSettingsSanitizeGameplay(PortGameplaySettings *settings)
{
    if (!settings)
        return;
    settings->worldLimits = PortSettingsSanitizeWorldLimits(settings->worldLimits);
    settings->pedDensity = PortSettingsSanitizeDensity(settings->pedDensity);
    settings->vehicleDensity = PortSettingsSanitizeDensity(settings->vehicleDensity);
}

float PortDrawDistanceWorldScale(float prefsLod)
{
    if (!(prefsLod < PORT_DRAW_DISTANCE_PC_MIN))
        return 1.0f;
    if (prefsLod <= PORT_DRAW_DISTANCE_PS2) {
        float scale = prefsLod / PORT_DRAW_DISTANCE_PC_DEFAULT;
        return scale < WORLD_SCALE_MIN ? WORLD_SCALE_MIN : scale;
    }
    const float t = (prefsLod - PORT_DRAW_DISTANCE_PS2) / (PORT_DRAW_DISTANCE_PC_MIN - PORT_DRAW_DISTANCE_PS2);
    return 0.50f + t * 0.50f;
}

const PortWorldLimitsSpec &PortSettingsWorldLimitsFor(int mode)
{
    return kWorldLimitsTable[PortSettingsSanitizeWorldLimits(mode)];
}

const PortWorldLimitsSpec &PortSettingsActiveWorldLimits()
{
    return kWorldLimitsTable[gLiveGameplay.worldLimits];
}

const PortWorldLimitsSpec &PortSettingsBootWorldLimits()
{
    return kWorldLimitsTable[gBootWorldLimitsMode];
}

void PortSettingsSetLiveGameplay(const PortGameplaySettings &gameplay, bool latchBoot)
{
    gLiveGameplay = gameplay;
    PortSettingsSanitizeGameplay(&gLiveGameplay);
    if (latchBoot)
        gBootWorldLimitsMode = gLiveGameplay.worldLimits;
}

const PortGameplaySettings &PortSettingsGetLiveGameplay()
{
    return gLiveGameplay;
}

int PortSettingsGetBootWorldLimitsMode()
{
    return gBootWorldLimitsMode;
}

bool PortSettingsGameplayNeedsRestart()
{
    return gLiveGameplay.worldLimits != gBootWorldLimitsMode;
}

float PortSettingsScalePeds(float count)
{
    if (gLiveGameplay.pedDensity >= PORT_DENSITY_MAX)
        return count;
    return count * (gLiveGameplay.pedDensity * 0.01f);
}

float PortSettingsScaleCars(float count)
{
    if (gLiveGameplay.vehicleDensity >= PORT_DENSITY_MAX)
        return count;
    return count * (gLiveGameplay.vehicleDensity * 0.01f);
}

bool PortSettingsFarStaggerActive()
{
    return gLiveGameplay.farStagger;
}

void PortSettingsSetLiveDrawDistance(float prefsLod)
{
    gLiveDrawDistance = PortSettingsSanitizeDrawDistance(prefsLod);
}

float PortSettingsGetLiveDrawDistance()
{
    return gLiveDrawDistance;
}

float PortSettingsGetLiveDrawDistanceWorldScale()
{
    return PortDrawDistanceWorldScale(gLiveDrawDistance);
}
