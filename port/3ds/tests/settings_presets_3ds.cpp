#include "data_root_3ds.h"
#include "settings_ini_3ds.h"
#include "settings_presets_3ds.h"
#include "vfx_settings_3ds.h"
#include "../source/persistence_3ds.h"
#include "Core/UserSettings.h"

#include <windows.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>

namespace {

int failures = 0;
std::string testDir;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                            \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

bool Near(float a, float b, float eps = 0.0005f)
{
    return fabsf(a - b) <= eps;
}

bool WriteTextFile(const std::string &path, const std::string &text)
{
    FILE *file = fopen(path.c_str(), "wb");
    if (!file)
        return false;
    bool ok = fwrite(text.data(), 1, text.size(), file) == text.size();
    return fclose(file) == 0 && ok;
}

void RemoveTempFiles(const std::string &dir)
{
    const char *names[] = {"sa.ini", "sa.ini.tmp", "sa.ini.bak", "sa.ini.new", "gta_sa.set", "settings.ini"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        unlink((dir + "/" + names[i]).c_str());
    rmdir(dir.c_str());
}

void CheckPresetTableAndRoundTrip()
{
    int count = 0;
    const PortPresetTableRow *rows = PortSettingsPresetTable(&count);
    CHECK(rows != NULL);
    CHECK(count == 2);
    CHECK(rows[0].preset == PORT_PRESET_PC);
    CHECK(strcmp(rows[0].name, "PC") == 0);
    CHECK(rows[1].preset == PORT_PRESET_PS2);
    CHECK(strcmp(rows[1].name, "PS2") == 0);

    // Verify PC reference row values.
    const PortGraphicsSettings &pcGfx = rows[0].graphics;
    CHECK(pcGfx.lighting == PORT_LIGHTING_PC);
    CHECK(pcGfx.shadows == true);
    CHECK(pcGfx.realTimeShadow == true);
    CHECK(pcGfx.worldShadows == PORT_WORLD_SHADOW_ATLAS);
    CHECK(pcGfx.bloom == true);
    CHECK(pcGfx.fragLighting == true);
    CHECK(pcGfx.matFxEnv == true);
    CHECK(pcGfx.heatHaze == true);
    CHECK(pcGfx.skyCut == PORT_SKY_CUT_FULL);
    CHECK(pcGfx.fxQuality == PORT_FX_QUALITY_HIGH);
    CHECK(Near(pcGfx.drawDistance, 1.2f));
    CHECK(pcGfx.mipFilter == PORT_MIP_FILTER_TRILINEAR);
    CHECK(pcGfx.bottomMapRate == PORT_BOTTOM_MAP_RATE_FULL);
    CHECK(pcGfx.fontEdgeWays == PORT_FONT_EDGE_8WAY);

    const PortGameplaySettings &pcGame = rows[0].gameplay;
    CHECK(pcGame.worldLimits == PORT_WORLD_LIMITS_PC);
    CHECK(pcGame.pedDensity == 100);
    CHECK(pcGame.vehicleDensity == 100);
    CHECK(pcGame.farStagger == false);

    // Verify PS2 reference row values.
    const PortGraphicsSettings &ps2Gfx = rows[1].graphics;
    CHECK(ps2Gfx.lighting == PORT_LIGHTING_PS2);
    CHECK(ps2Gfx.shadows == false);
    CHECK(ps2Gfx.realTimeShadow == false);
    CHECK(ps2Gfx.worldShadows == PORT_WORLD_SHADOW_OFF);
    CHECK(ps2Gfx.bloom == false);
    CHECK(ps2Gfx.fragLighting == false);
    CHECK(ps2Gfx.matFxEnv == false);
    CHECK(ps2Gfx.heatHaze == false);
    CHECK(ps2Gfx.skyCut == PORT_SKY_CUT_REDUCED);
    CHECK(ps2Gfx.fxQuality == PORT_FX_QUALITY_LOW);
    CHECK(Near(ps2Gfx.drawDistance, 0.60f));
    CHECK(ps2Gfx.mipFilter == PORT_MIP_FILTER_BILINEAR);
    CHECK(ps2Gfx.bottomMapRate == PORT_BOTTOM_MAP_RATE_6HZ);
    CHECK(ps2Gfx.fontEdgeWays == PORT_FONT_EDGE_4WAY);

    const PortGameplaySettings &ps2Game = rows[1].gameplay;
    CHECK(ps2Game.worldLimits == PORT_WORLD_LIMITS_PS2);
    CHECK(ps2Game.pedDensity == 70);
    CHECK(ps2Game.vehicleDensity == 80);
    CHECK(ps2Game.farStagger == true);

    // Apply and detect round-trip for PC, PS2, and Custom no-op.
    PortGraphicsSettings gfx;
    PortSettingsApplyGraphicsPreset(PORT_PRESET_PC, &gfx);
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_PC);

    // Custom mixing: PS2 Lighting on top of PC graphics must not clobber any other field.
    gfx.lighting = PORT_LIGHTING_PS2;
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_CUSTOM);
    CHECK(gfx.shadows == true && gfx.realTimeShadow == true && gfx.worldShadows == PORT_WORLD_SHADOW_ATLAS);
    CHECK(gfx.bloom == true && gfx.fragLighting == true && gfx.matFxEnv == true && gfx.heatHaze == true);
    CHECK(gfx.skyCut == PORT_SKY_CUT_FULL && gfx.fxQuality == PORT_FX_QUALITY_HIGH && Near(gfx.drawDistance, 1.2f));
    CHECK(gfx.mipFilter == PORT_MIP_FILTER_TRILINEAR && gfx.bottomMapRate == PORT_BOTTOM_MAP_RATE_FULL);
    CHECK(gfx.fontEdgeWays == PORT_FONT_EDGE_8WAY);

    // Applying Custom is a no-op that leaves mixed rows intact.
    PortSettingsApplyGraphicsPreset(PORT_PRESET_CUSTOM, &gfx);
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_CUSTOM);
    CHECK(gfx.lighting == PORT_LIGHTING_PS2 && gfx.worldShadows == PORT_WORLD_SHADOW_ATLAS);

    // Restoring lighting transitions back to PC cleanly.
    gfx.lighting = PORT_LIGHTING_PC;
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_PC);

    PortSettingsApplyGraphicsPreset(PORT_PRESET_PS2, &gfx);
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_PS2);

    // Mutating every Graphics row individually from PC must transition detection to Custom.
    for (int field = 0; field < 14; field++) {
        PortGraphicsSettings mixed;
        PortSettingsApplyGraphicsPreset(PORT_PRESET_PC, &mixed);
        switch (field) {
        case 0: mixed.lighting = PORT_LIGHTING_PS2; break;
        case 1: mixed.shadows = false; break;
        case 2: mixed.realTimeShadow = false; break;
        case 3: mixed.worldShadows = PORT_WORLD_SHADOW_OFF; break;
        case 4: mixed.bloom = false; break;
        case 5: mixed.fragLighting = false; break;
        case 6: mixed.matFxEnv = false; break;
        case 7: mixed.heatHaze = false; break;
        case 8: mixed.skyCut = PORT_SKY_CUT_REDUCED; break;
        case 9: mixed.fxQuality = PORT_FX_QUALITY_VERY_HIGH; break;
        case 10: mixed.drawDistance = 1.8f; break;
        case 11: mixed.mipFilter = PORT_MIP_FILTER_BILINEAR; break;
        case 12: mixed.bottomMapRate = PORT_BOTTOM_MAP_RATE_6HZ; break;
        case 13: mixed.fontEdgeWays = PORT_FONT_EDGE_4WAY; break;
        }
        CHECK(PortSettingsDetectGraphicsPreset(mixed) == PORT_PRESET_CUSTOM);
    }

    // Legacy stencil mode also reports Custom rather than PC or PS2.
    PortSettingsApplyGraphicsPreset(PORT_PRESET_PC, &gfx);
    gfx.worldShadows = PORT_WORLD_SHADOW_STENCIL;
    CHECK(PortSettingsDetectGraphicsPreset(gfx) == PORT_PRESET_CUSTOM);

    // Gameplay preset apply/detect and per-row Custom transitions.
    PortGameplaySettings game;
    PortSettingsApplyGameplayPreset(PORT_PRESET_PC, &game);
    CHECK(PortSettingsDetectGameplayPreset(game) == PORT_PRESET_PC);
    PortSettingsApplyGameplayPreset(PORT_PRESET_PS2, &game);
    CHECK(PortSettingsDetectGameplayPreset(game) == PORT_PRESET_PS2);

    for (int field = 0; field < 4; field++) {
        PortGameplaySettings mixed;
        PortSettingsApplyGameplayPreset(PORT_PRESET_PC, &mixed);
        switch (field) {
        case 0: mixed.worldLimits = PORT_WORLD_LIMITS_PS2; break;
        case 1: mixed.pedDensity = 75; break;
        case 2: mixed.vehicleDensity = 85; break;
        case 3: mixed.farStagger = true; break;
        }
        CHECK(PortSettingsDetectGameplayPreset(mixed) == PORT_PRESET_CUSTOM);
        PortSettingsApplyGameplayPreset(PORT_PRESET_CUSTOM, &mixed);
        CHECK(PortSettingsDetectGameplayPreset(mixed) == PORT_PRESET_CUSTOM);
    }
}

void CheckUncappedDrawDistanceAndWorldScale()
{
    // Draw distance must preserve values > 1.0 (100%) up to 1.8 and reduced values down to 0.50.
    CHECK(Near(PortSettingsSanitizeDrawDistance(0.50f), 0.50f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(0.60f), 0.60f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(0.925f), 0.925f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(1.2f), 1.2f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(1.5f), 1.5f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(1.8f), 1.8f));
    CHECK(Near(PortSettingsSanitizeDrawDistance(0.10f), PORT_DRAW_DISTANCE_MIN));
    CHECK(Near(PortSettingsSanitizeDrawDistance(5.0f), PORT_DRAW_DISTANCE_MAX));
    const float nanVal = 0.0f / 0.0f;
    CHECK(Near(PortSettingsSanitizeDrawDistance(nanVal), PORT_DRAW_DISTANCE_MIN));

    // World far-clip/streaming scale stays 1.0 across the full PC range (>= 0.925) and scales smoothly below.
    CHECK(Near(PortDrawDistanceWorldScale(1.8f), 1.0f));
    CHECK(Near(PortDrawDistanceWorldScale(1.2f), 1.0f));
    CHECK(Near(PortDrawDistanceWorldScale(1.0f), 1.0f));
    CHECK(Near(PortDrawDistanceWorldScale(0.925f), 1.0f));
    CHECK(Near(PortDrawDistanceWorldScale(0.7625f), 0.75f));
    CHECK(Near(PortDrawDistanceWorldScale(0.60f), 0.50f));
    CHECK(Near(PortDrawDistanceWorldScale(0.50f), 0.50f / 1.2f));

    // Verify UserSettings MenuSettingsWrite/MenuSettingsRead round-trips both 0.50 and uncapped 1.80.
    const float testLods[] = {0.50f, 0.60f, 0.77f, 0.925f, 1.2f, 1.55f, 1.8f};
    for (size_t i = 0; i < sizeof(testLods) / sizeof(testLods[0]); i++) {
        CIniDocument doc;
        doc.AddSkeleton();
        CMenuSettings written;
        memset(&written, 0, sizeof(written));
        written.mouseAccel = 0.0025f;
        written.sfxVolume = 48;
        written.musicVolume = 40;
        written.brightness = 256;
        written.antiAliasing = 1;
        written.fxQuality = PORT_FX_QUALITY_HIGH;
        written.lod = testLods[i];
        MenuSettingsWrite(written, doc);

        CMenuSettings readBack;
        memset(&readBack, 0, sizeof(readBack));
        readBack.lod = 1.0f;
        CHECK(MenuSettingsRead(doc, &readBack));
        CHECK(Near(readBack.lod, testLods[i], 0.0001f));
    }
}

void CheckConsoleModelFirstBootDefaults()
{
    const PortModelDefaults n3dsDefaults = PortSettingsModelDefaults(PORT_CONSOLE_NEW_3DS);
    CHECK(n3dsDefaults.graphicsPreset == PORT_PRESET_PC);
    CHECK(n3dsDefaults.gameplayPreset == PORT_PRESET_PC);

    const PortModelDefaults o3dsDefaults = PortSettingsModelDefaults(PORT_CONSOLE_OLD_3DS);
    CHECK(o3dsDefaults.graphicsPreset == PORT_PRESET_PS2);
    CHECK(o3dsDefaults.gameplayPreset == PORT_PRESET_PS2);

    // Fresh folder without sa.ini must report UserSettingsLoadedExisting() == false.
    char dirBuf[] = "/tmp/gtasa-3ds-presets-first-XXXXXX";
    CHECK(mkdtemp(dirBuf) != NULL);
    testDir = dirBuf;
    UserSettingsSetFolder(testDir.c_str());

    CHECK(!UserSettingsLoadedExisting());

    PortSettingsProfile newBoot;
    PortSettingsLoadFromIni(UserSettings(), UserSettingsLoadedExisting(), PORT_CONSOLE_NEW_3DS, NULL, &newBoot);
    CHECK(PortSettingsDetectGraphicsPreset(newBoot.graphics) == PORT_PRESET_PC);
    CHECK(PortSettingsDetectGameplayPreset(newBoot.gameplay) == PORT_PRESET_PC);
    CHECK(Near(newBoot.graphics.drawDistance, 1.2f));
    CHECK(newBoot.graphics.worldShadows == PORT_WORLD_SHADOW_ATLAS);

    PortSettingsProfile oldBoot;
    PortSettingsLoadFromIni(UserSettings(), UserSettingsLoadedExisting(), PORT_CONSOLE_OLD_3DS, NULL, &oldBoot);
    CHECK(PortSettingsDetectGraphicsPreset(oldBoot.graphics) == PORT_PRESET_PS2);
    CHECK(PortSettingsDetectGameplayPreset(oldBoot.gameplay) == PORT_PRESET_PS2);
    CHECK(Near(oldBoot.graphics.drawDistance, 0.60f));
    CHECK(oldBoot.graphics.worldShadows == PORT_WORLD_SHADOW_OFF);
    CHECK(oldBoot.gameplay.worldLimits == PORT_WORLD_LIMITS_PS2);
    CHECK(oldBoot.gameplay.pedDensity == 70);
    CHECK(oldBoot.gameplay.vehicleDensity == 80);
    CHECK(oldBoot.gameplay.farStagger == true);

    // Save an Old 3DS user's override (PC graphics + PS2 lighting + DrawDistance 1.8 + PC gameplay) and reload.
    PortSettingsProfile savedOverride;
    PortSettingsApplyGraphicsPreset(PORT_PRESET_PC, &savedOverride.graphics);
    savedOverride.graphics.lighting = PORT_LIGHTING_PS2;
    savedOverride.graphics.drawDistance = 1.8f;
    PortSettingsApplyGameplayPreset(PORT_PRESET_PC, &savedOverride.gameplay);
    PortSettingsWriteToIni(savedOverride, &UserSettings(), NULL);
    UserSettingsMarkChanged();
    CHECK(UserSettingsSave());

    // Reload from disk on Old 3DS: saved choices must override first-boot defaults completely.
    UserSettingsSetFolder(testDir.c_str());
    CHECK(UserSettingsLoadedExisting());

    PortSettingsProfile reloadedOnOld;
    PortSettingsLoadFromIni(UserSettings(), UserSettingsLoadedExisting(), PORT_CONSOLE_OLD_3DS, NULL, &reloadedOnOld);
    CHECK(PortSettingsDetectGraphicsPreset(reloadedOnOld.graphics) == PORT_PRESET_CUSTOM);
    CHECK(PortSettingsDetectGameplayPreset(reloadedOnOld.gameplay) == PORT_PRESET_PC);
    CHECK(reloadedOnOld.graphics.lighting == PORT_LIGHTING_PS2);
    CHECK(Near(reloadedOnOld.graphics.drawDistance, 1.8f));
    CHECK(reloadedOnOld.graphics.worldShadows == PORT_WORLD_SHADOW_ATLAS);
    CHECK(reloadedOnOld.graphics.bloom == true);
    CHECK(reloadedOnOld.gameplay.worldLimits == PORT_WORLD_LIMITS_PC);
    CHECK(reloadedOnOld.gameplay.pedDensity == 100);
    CHECK(reloadedOnOld.gameplay.farStagger == false);

    // Save PS2/PS2 choices on New 3DS and verify New 3DS never overrides them back to PC.
    PortSettingsProfile ps2Choice;
    PortSettingsInitForModel(PORT_CONSOLE_OLD_3DS, &ps2Choice);
    PortSettingsWriteToIni(ps2Choice, &UserSettings(), NULL);
    UserSettingsMarkChanged();
    CHECK(UserSettingsSave());

    UserSettingsSetFolder(testDir.c_str());
    CHECK(UserSettingsLoadedExisting());

    PortSettingsProfile reloadedOnNew;
    PortSettingsLoadFromIni(UserSettings(), UserSettingsLoadedExisting(), PORT_CONSOLE_NEW_3DS, NULL, &reloadedOnNew);
    CHECK(PortSettingsDetectGraphicsPreset(reloadedOnNew.graphics) == PORT_PRESET_PS2);
    CHECK(PortSettingsDetectGameplayPreset(reloadedOnNew.gameplay) == PORT_PRESET_PS2);
    CHECK(Near(reloadedOnNew.graphics.drawDistance, 0.60f));
    CHECK(reloadedOnNew.gameplay.worldLimits == PORT_WORLD_LIMITS_PS2);

    RemoveTempFiles(testDir);
}

void CheckLegacyReleaseCarryOver()
{
    char dirBuf[] = "/tmp/gtasa-3ds-presets-legacy-XXXXXX";
    CHECK(mkdtemp(dirBuf) != NULL);
    testDir = dirBuf;

    // Fixture 1: realistic previous-release sa.ini with DrawDistance > 100% and mixed toggles.
    const std::string legacyMixedIni =
        "[Display]\n"
        "FrameLimit=30\n"
        "Brightness=256\n"
        "MipMapping=1\n"
        "VisualFXQuality=2\n"
        "DrawDistance=1.8\n"
        "Subtitles=1\n"
        "HUD=1\n"
        "RadarMode=0\n"
        "\n"
        "[Audio]\n"
        "SFXVolume=48\n"
        "RadioVolume=32\n"
        "\n"
        "[Controls]\n"
        "CirclePadSensitivity=115\n"
        "\n"
        "[Game]\n"
        "Language=English\n"
        "\n"
        "[Port]\n"
        "FpsCounter=1\n"
        "Stereo3D=0\n"
        "Top2DMode=1\n"
        "Lighting=1\n"
        "Bloom=1\n"
        "Shadows=1\n"
        "RealTimeShadow=1\n"
        "FragLighting=1\n"
        "StencilShadows=0\n"
        "MatFxEnv=1\n"
        "HqTextures=0\n"
        "GpuSkinning=1\n"
        "BottomScreen=2\n"
        "TopHud=1\n";

    CHECK(WriteTextFile(testDir + "/sa.ini", legacyMixedIni));
    UserSettingsSetFolder(testDir.c_str());
    CHECK(UserSettingsLoadedExisting());

    CMenuSettings menu;
    memset(&menu, 0, sizeof(menu));
    menu.lod = PORT_DRAW_DISTANCE_PC_DEFAULT;
    menu.fxQuality = PORT_FX_QUALITY_HIGH;
    CHECK(MenuSettingsRead(UserSettings(), &menu));
    CHECK(Near(menu.lod, 1.8f));
    CHECK(menu.fxQuality == PORT_FX_QUALITY_HIGH);

    // Even if booted on Old 3DS hardware, an existing previous-release sa.ini keeps 100% identical effective values.
    PortSettingsProfile carried;
    PortSettingsLoadFromIni(UserSettings(), UserSettingsLoadedExisting(), PORT_CONSOLE_OLD_3DS, &menu, &carried);
    CHECK(carried.graphics.lighting == PORT_LIGHTING_PS2);
    CHECK(carried.graphics.shadows == true);
    CHECK(carried.graphics.realTimeShadow == true);
    CHECK(carried.graphics.worldShadows == PORT_WORLD_SHADOW_OFF);
    CHECK(carried.graphics.bloom == true);
    CHECK(carried.graphics.fragLighting == true);
    CHECK(carried.graphics.matFxEnv == true);
    CHECK(carried.graphics.heatHaze == true);
    CHECK(carried.graphics.skyCut == PORT_SKY_CUT_FULL);
    CHECK(carried.graphics.fxQuality == PORT_FX_QUALITY_HIGH);
    CHECK(Near(carried.graphics.drawDistance, 1.8f));
    CHECK(carried.graphics.mipFilter == PORT_MIP_FILTER_TRILINEAR);
    CHECK(carried.graphics.bottomMapRate == PORT_BOTTOM_MAP_RATE_FULL);
    CHECK(carried.graphics.fontEdgeWays == PORT_FONT_EDGE_8WAY);

    CHECK(carried.gameplay.worldLimits == PORT_WORLD_LIMITS_PC);
    CHECK(carried.gameplay.pedDensity == 100);
    CHECK(carried.gameplay.vehicleDensity == 100);
    CHECK(carried.gameplay.farStagger == false);

    CHECK(PortSettingsDetectGraphicsPreset(carried.graphics) == PORT_PRESET_CUSTOM);
    CHECK(PortSettingsDetectGameplayPreset(carried.gameplay) == PORT_PRESET_PC);

    // Verify unrelated audio/HUD/port keys stay intact and legacy Top2DMode=1 migrates to 2 (800x240).
    std::string val;
    CHECK(UserSettingsGet("Port", "BottomScreen", &val) && val == "2");
    CHECK(UserSettingsGet("Port", "Top2DMode", &val) && val == "2");
    CHECK(UserSettingsGet("Port", "FpsCounter", &val) && val == "1");
    CHECK(UserSettingsGet("Controls", "CirclePadSensitivity", &val) && val == "115");

    // Fixture 2: legacy sa.ini matching PC reference values (StencilShadows=1 maps to Atlas).
    const std::string legacyPcIni =
        "[Display]\n"
        "VisualFXQuality=2\n"
        "DrawDistance=1.2\n"
        "\n"
        "[Port]\n"
        "Lighting=0\n"
        "Bloom=1\n"
        "Shadows=1\n"
        "RealTimeShadow=1\n"
        "FragLighting=1\n"
        "StencilShadows=1\n"
        "MatFxEnv=1\n";

    CHECK(WriteTextFile(testDir + "/sa.ini", legacyPcIni));
    UserSettingsSetFolder(testDir.c_str());
    CHECK(UserSettingsLoadedExisting());

    PortSettingsProfile carriedPc;
    PortSettingsLoadFromIni(UserSettings(), true, PORT_CONSOLE_OLD_3DS, NULL, &carriedPc);
    CHECK(carriedPc.graphics.worldShadows == PORT_WORLD_SHADOW_ATLAS);
    CHECK(Near(carriedPc.graphics.drawDistance, 1.2f));
    CHECK(PortSettingsDetectGraphicsPreset(carriedPc.graphics) == PORT_PRESET_PC);
    CHECK(PortSettingsDetectGameplayPreset(carriedPc.gameplay) == PORT_PRESET_PC);

    // Fixture 3: explicit WorldShadows=2 overrides StencilShadows=1 as legacy stencil.
    const std::string stencilIni =
        "[Display]\n"
        "VisualFXQuality=2\n"
        "DrawDistance=1.2\n"
        "\n"
        "[Port]\n"
        "WorldShadows=2\n"
        "StencilShadows=1\n";

    CHECK(WriteTextFile(testDir + "/sa.ini", stencilIni));
    UserSettingsSetFolder(testDir.c_str());

    PortSettingsProfile carriedStencil;
    PortSettingsLoadFromIni(UserSettings(), true, PORT_CONSOLE_NEW_3DS, NULL, &carriedStencil);
    CHECK(carriedStencil.graphics.worldShadows == PORT_WORLD_SHADOW_STENCIL);
    CHECK(PortSettingsDetectGraphicsPreset(carriedStencil.graphics) == PORT_PRESET_CUSTOM);

    // Explicit WorldShadows=2 in sa.ini clamps to Shadow Atlas on PS2 data.
    PortDataSetActive(true);
    PortSettingsProfile clampedPs2Stencil;
    PortSettingsLoadFromIni(UserSettings(), true, PORT_CONSOLE_NEW_3DS, NULL, &clampedPs2Stencil);
    CHECK(clampedPs2Stencil.graphics.worldShadows == PORT_WORLD_SHADOW_ATLAS);
    PortDataSetActive(false);

    RemoveTempFiles(testDir);
}

void CheckRuntimeSyncAndBootLatching()
{
    // Hardware Old-model limits flag must not override explicit user SkyCut selection once synced.
    PortVfxSetOldModelLimits(true);

    PortSettingsProfile pc;
    PortSettingsInitForModel(PORT_CONSOLE_NEW_3DS, &pc);
    PortSettingsSyncVfxAndGameplay(pc, true);

    CHECK(!PortVfxGetPs2Lighting());
    CHECK(PortVfxGetShadows());
    CHECK(PortVfxGetRealTimeShadow());
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_ATLAS);
    CHECK(PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());
    CHECK(PortVfxGetBloom());
    CHECK(PortVfxGetFragLighting());
    CHECK(PortVfxGetMatFxEnv());
    CHECK(PortVfxGetHeatHaze());
    CHECK(!PortVfxSkyCutActive());
    CHECK(!PortVfxGetBilinearMip());
    CHECK(Near(PortSettingsGetLiveDrawDistance(), 1.2f));
    CHECK(Near(PortSettingsGetLiveDrawDistanceWorldScale(), 1.0f));

    CHECK(PortSettingsBootWorldLimits().pedSlots == 140);
    CHECK(PortSettingsBootWorldLimits().vehicleSlots == 110);
    CHECK(PortSettingsBootWorldLimits().carKinds == 22);
    CHECK(PortSettingsActiveWorldLimits().randomCars == 45);
    CHECK(!PortSettingsGameplayNeedsRestart());
    CHECK(!PortSettingsFarStaggerActive());
    CHECK(Near(PortSettingsScalePeds(20.0f), 20.0f));
    CHECK(Near(PortSettingsScaleCars(10.0f), 10.0f));

    // Switching live gameplay to PS2 without re-latching boot freezes pool sizes and flags restart needed.
    PortSettingsProfile ps2;
    PortSettingsInitForModel(PORT_CONSOLE_OLD_3DS, &ps2);
    PortSettingsSyncVfxAndGameplay(ps2, false);

    CHECK(PortVfxGetPs2Lighting());
    CHECK(!PortVfxGetShadows());
    CHECK(!PortVfxGetRealTimeShadow());
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_OFF);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());
    CHECK(!PortVfxGetBloom());
    CHECK(!PortVfxGetFragLighting());
    CHECK(!PortVfxGetMatFxEnv());
    CHECK(!PortVfxGetHeatHaze());
    CHECK(PortVfxSkyCutActive());
    CHECK(PortVfxGetBilinearMip());
    CHECK(Near(PortSettingsGetLiveDrawDistance(), 0.60f));
    CHECK(Near(PortSettingsGetLiveDrawDistanceWorldScale(), 0.50f));

    CHECK(PortSettingsBootWorldLimits().pedSlots == 140);
    CHECK(PortSettingsBootWorldLimits().vehicleSlots == 110);
    CHECK(PortSettingsActiveWorldLimits().randomCars == 30);
    CHECK(PortSettingsActiveWorldLimits().ps2FarClip);
    CHECK(PortSettingsActiveWorldLimits().ps2VisDist);
    CHECK(PortSettingsGameplayNeedsRestart());
    CHECK(PortSettingsFarStaggerActive());
    CHECK(Near(PortSettingsScalePeds(20.0f), 14.0f));
    CHECK(Near(PortSettingsScaleCars(10.0f), 8.0f));

    // Legacy stencil shadow mode wires legacy stencil without shadow atlas on PC data.
    PortSettingsProfile stencil = pc;
    stencil.graphics.worldShadows = PORT_WORLD_SHADOW_STENCIL;
    PortSettingsSyncVfxAndGameplay(stencil, true);
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_STENCIL);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(PortVfxUseLegacyStencilShadows());
    CHECK(!PortSettingsGameplayNeedsRestart());

    // Active PS2 data clamps legacy stencil shadows to Shadow Atlas while Off and Atlas stay intact.
    PortDataSetActive(true);
    CHECK(PortVfxIsPs2Data());
    CHECK(PortSettingsSanitizeWorldShadows(PORT_WORLD_SHADOW_OFF) == PORT_WORLD_SHADOW_OFF);
    CHECK(PortSettingsSanitizeWorldShadows(PORT_WORLD_SHADOW_ATLAS) == PORT_WORLD_SHADOW_ATLAS);
    CHECK(PortSettingsSanitizeWorldShadows(PORT_WORLD_SHADOW_STENCIL) == PORT_WORLD_SHADOW_ATLAS);
    CHECK(!PortVfxUseLegacyStencilShadows());
    CHECK(PortVfxUseShadowAtlas());
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_ATLAS);
    PortSettingsSyncVfxAndGameplay(stencil, true);
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_ATLAS);
    CHECK(PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());
    PortVfxSetWorldShadowMode(PORT_WORLD_SHADOW_OFF);
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_OFF);
    CHECK(!PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());
    PortDataSetActive(false);

    // Detected PS2 data set also clamps stencil shadows even on a non-PS2 root folder.
    PortVfxSetPs2DataSet(true);
    CHECK(PortSettingsSanitizeWorldShadows(PORT_WORLD_SHADOW_STENCIL) == PORT_WORLD_SHADOW_ATLAS);
    PortVfxSetWorldShadowMode(PORT_WORLD_SHADOW_STENCIL);
    CHECK(PortVfxGetWorldShadowMode() == PORT_WORLD_SHADOW_ATLAS);
    CHECK(PortVfxUseShadowAtlas());
    CHECK(!PortVfxUseLegacyStencilShadows());
    PortVfxSetPs2DataSet(false);
    CHECK(PortSettingsSanitizeWorldShadows(PORT_WORLD_SHADOW_STENCIL) == PORT_WORLD_SHADOW_STENCIL);

    PortVfxSetOldModelLimits(false);
}

}  // namespace

const char *PortUserDirectory() { return testDir.c_str(); }
const char *PortGameUserDirectory() { return testDir.c_str(); }
char *InitUserDirectories() { return (char *)testDir.c_str(); }
bool UserSettingsHeld() { return false; }
void PortDiagEvent(const char *, const char *) {}
void PortDiagFailure(const char *, const char *, int) {}

extern "C" size_t SettingsTestRead(void *data, size_t size, size_t count, FILE *file)
{
    return fread(data, size, count, file);
}

extern "C" BOOL WINAPI MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags)
{
    if (!(flags & MOVEFILE_REPLACE_EXISTING) && access(to, F_OK) == 0)
        return FALSE;
    return PortPersistReplace(from, to, (flags & MOVEFILE_WRITE_THROUGH) != 0) ? TRUE : FALSE;
}

int main()
{
    CheckPresetTableAndRoundTrip();
    CheckUncappedDrawDistanceAndWorldScale();
    CheckConsoleModelFirstBootDefaults();
    CheckLegacyReleaseCarryOver();
    CheckRuntimeSyncAndBootLatching();

    if (failures) {
        fprintf(stderr, "settings_presets_3ds_test: %d failed\n", failures);
        return 1;
    }
    printf("settings_presets_3ds_test: ok\n");
    return 0;
}
