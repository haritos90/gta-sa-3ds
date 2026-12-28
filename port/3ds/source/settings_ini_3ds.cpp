#include "settings_ini_3ds.h"

#include "Core/UserSettings.h"
#include "vfx_settings_3ds.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace {

bool ParseIniInt(const CIniDocument &doc, const char *section, const char *key, long *out)
{
    std::string text;
    if (!doc.Get(section, key, &text) || text.empty())
        return false;
    char *end = NULL;
    errno = 0;
    long value = strtol(text.c_str(), &end, 10);
    if (*end != '\0' || errno != 0)
        return false;
    *out = value;
    return true;
}

bool ParseIniFloat(const CIniDocument &doc, const char *section, const char *key, float *out)
{
    std::string text;
    if (!doc.Get(section, key, &text) || text.empty())
        return false;
    char *end = NULL;
    double value = strtod(text.c_str(), &end);
    if (*end != '\0' || value - value != 0.0)
        return false;
    *out = (float)value;
    return true;
}

void ReadPortBool(const CIniDocument &doc, const char *key, bool *out)
{
    long value = 0;
    if (ParseIniInt(doc, "Port", key, &value))
        *out = value != 0;
}

std::string FormatInt(int value)
{
    char buf[32];
    sprintf(buf, "%d", value);
    return buf;
}

std::string FormatFloat(float value)
{
    char buf[64];
    for (int digits = 6; digits <= 9; digits++) {
        sprintf(buf, "%.*g", digits, (double)value);
        if ((float)strtod(buf, NULL) == value)
            break;
    }
    return buf;
}

}  // namespace

void PortSettingsLoadFromIni(const CIniDocument &doc, bool hasExistingSettings, PortConsoleModel model,
                             const CMenuSettings *menuSettings, PortSettingsProfile *out)
{
    if (!out)
        return;

    if (!hasExistingSettings) {
        PortSettingsInitForModel(model, out);
        return;
    }

    // Start from exact previous-release fallback values so omitted new keys keep identical behavior.
    PortSettingsInitLegacyBaseline(out);

    if (menuSettings) {
        out->graphics.drawDistance = PortSettingsSanitizeDrawDistance(menuSettings->lod);
        out->graphics.fxQuality = PortSettingsSanitizeFxQuality(menuSettings->fxQuality);
    } else {
        float drawDist = out->graphics.drawDistance;
        if (ParseIniFloat(doc, "Display", "DrawDistance", &drawDist) &&
            drawDist >= PORT_DRAW_DISTANCE_MIN - 0.0001f && drawDist <= PORT_DRAW_DISTANCE_MAX + 0.0001f) {
            out->graphics.drawDistance = PortSettingsSanitizeDrawDistance(drawDist);
        }
        long fxQuality = out->graphics.fxQuality;
        if (ParseIniInt(doc, "Display", "VisualFXQuality", &fxQuality) &&
            fxQuality >= PORT_FX_QUALITY_LOW && fxQuality <= PORT_FX_QUALITY_VERY_HIGH) {
            out->graphics.fxQuality = (int)fxQuality;
        }
    }

    long value = 0;
    if (ParseIniInt(doc, "Port", "Lighting", &value))
        out->graphics.lighting = PortLightingSanitize((int)value);

    ReadPortBool(doc, "Shadows", &out->graphics.shadows);
    ReadPortBool(doc, "RealTimeShadow", &out->graphics.realTimeShadow);

    // Prefer WorldShadows when present; otherwise carry over legacy StencilShadows cleanly.
    if (ParseIniInt(doc, "Port", "WorldShadows", &value)) {
        out->graphics.worldShadows = PortSettingsSanitizeWorldShadows((int)value);
    } else if (ParseIniInt(doc, "Port", "StencilShadows", &value)) {
        out->graphics.worldShadows = value != 0 ? PORT_WORLD_SHADOW_ATLAS : PORT_WORLD_SHADOW_OFF;
    }

    ReadPortBool(doc, "Bloom", &out->graphics.bloom);
    ReadPortBool(doc, "FragLighting", &out->graphics.fragLighting);
    ReadPortBool(doc, "MatFxEnv", &out->graphics.matFxEnv);
    ReadPortBool(doc, "HeatHaze", &out->graphics.heatHaze);

    if (ParseIniInt(doc, "Port", "SkyCut", &value))
        out->graphics.skyCut = PortSettingsSanitizeSkyCut((int)value);
    if (ParseIniInt(doc, "Port", "MipFilter", &value))
        out->graphics.mipFilter = PortSettingsSanitizeMipFilter((int)value);
    if (ParseIniInt(doc, "Port", "BottomMapRate", &value))
        out->graphics.bottomMapRate = PortSettingsSanitizeBottomMapRate((int)value);
    if (ParseIniInt(doc, "Port", "FontOutline", &value))
        out->graphics.fontEdgeWays = PortSettingsSanitizeFontEdgeWays((int)value);

    if (ParseIniInt(doc, "Port", "WorldLimits", &value))
        out->gameplay.worldLimits = PortSettingsSanitizeWorldLimits((int)value);
    if (ParseIniInt(doc, "Port", "PedDensity", &value))
        out->gameplay.pedDensity = PortSettingsSanitizeDensity((int)value);
    if (ParseIniInt(doc, "Port", "VehicleDensity", &value))
        out->gameplay.vehicleDensity = PortSettingsSanitizeDensity((int)value);
    ReadPortBool(doc, "FarStagger", &out->gameplay.farStagger);

    PortSettingsSanitizeGraphics(&out->graphics);
    PortSettingsSanitizeGameplay(&out->gameplay);
}

void PortSettingsWriteToIni(const PortSettingsProfile &profile, CIniDocument *doc, CMenuSettings *menuSettings)
{
    PortSettingsProfile clean = profile;
    PortSettingsSanitizeGraphics(&clean.graphics);
    PortSettingsSanitizeGameplay(&clean.gameplay);

    if (menuSettings) {
        menuSettings->lod = clean.graphics.drawDistance;
        menuSettings->fxQuality = clean.graphics.fxQuality;
    }

    if (!doc)
        return;

    doc->Set("Display", "DrawDistance", FormatFloat(clean.graphics.drawDistance));
    doc->Set("Display", "VisualFXQuality", FormatInt(clean.graphics.fxQuality));

    doc->Set("Port", "Lighting", FormatInt(clean.graphics.lighting));
    doc->Set("Port", "Shadows", clean.graphics.shadows ? "1" : "0");
    doc->Set("Port", "RealTimeShadow", clean.graphics.realTimeShadow ? "1" : "0");
    doc->Set("Port", "WorldShadows", FormatInt(clean.graphics.worldShadows));
    doc->Set("Port", "StencilShadows", clean.graphics.worldShadows != PORT_WORLD_SHADOW_OFF ? "1" : "0");
    doc->Set("Port", "Bloom", clean.graphics.bloom ? "1" : "0");
    doc->Set("Port", "FragLighting", clean.graphics.fragLighting ? "1" : "0");
    doc->Set("Port", "MatFxEnv", clean.graphics.matFxEnv ? "1" : "0");
    doc->Set("Port", "HeatHaze", clean.graphics.heatHaze ? "1" : "0");
    doc->Set("Port", "SkyCut", FormatInt(clean.graphics.skyCut));
    doc->Set("Port", "MipFilter", FormatInt(clean.graphics.mipFilter));
    doc->Set("Port", "BottomMapRate", FormatInt(clean.graphics.bottomMapRate));
    doc->Set("Port", "FontOutline", FormatInt(clean.graphics.fontEdgeWays));

    doc->Set("Port", "WorldLimits", FormatInt(clean.gameplay.worldLimits));
    doc->Set("Port", "PedDensity", FormatInt(clean.gameplay.pedDensity));
    doc->Set("Port", "VehicleDensity", FormatInt(clean.gameplay.vehicleDensity));
    doc->Set("Port", "FarStagger", clean.gameplay.farStagger ? "1" : "0");
}

void PortSettingsSyncVfxAndGameplay(const PortSettingsProfile &profile, bool latchBoot)
{
    PortSettingsProfile clean = profile;
    PortSettingsSanitizeGraphics(&clean.graphics);
    PortSettingsSanitizeGameplay(&clean.gameplay);

    PortVfxSetPs2Lighting(clean.graphics.lighting == PORT_LIGHTING_PS2);
    PortVfxSetShadows(clean.graphics.shadows);
    PortVfxSetRealTimeShadow(clean.graphics.realTimeShadow);
    PortVfxSetWorldShadowMode(clean.graphics.worldShadows);
    PortVfxSetBloom(clean.graphics.bloom);
    PortVfxSetFragLighting(clean.graphics.fragLighting);
    PortVfxSetMatFxEnv(clean.graphics.matFxEnv);
    PortVfxSetHeatHaze(clean.graphics.heatHaze);
    PortVfxSetSkyCutOverride(clean.graphics.skyCut == PORT_SKY_CUT_REDUCED ? 1 : 0);
    PortVfxSetBilinearMip(clean.graphics.mipFilter == PORT_MIP_FILTER_BILINEAR);

    PortSettingsSetLiveDrawDistance(clean.graphics.drawDistance);
    PortSettingsSetLiveGameplay(clean.gameplay, latchBoot);
}
