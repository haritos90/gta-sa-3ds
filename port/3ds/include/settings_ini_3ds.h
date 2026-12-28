#ifndef GTASA_3DS_SETTINGS_INI_H
#define GTASA_3DS_SETTINGS_INI_H

#include "settings_presets_3ds.h"

class CIniDocument;
struct CMenuSettings;

// Load Graphics and Gameplay settings from sa.ini with console-model first-boot defaults:
// - when hasExistingSettings is false, applies model defaults (New 3DS -> PC/PC, Old 3DS -> PS2/PS2)
// - when hasExistingSettings is true, preserves all saved values (including DrawDistance > 1.0)
//   and uses previous-release fallbacks for newly added keys without overriding user choices
void PortSettingsLoadFromIni(const CIniDocument &doc, bool hasExistingSettings, PortConsoleModel model,
                             const CMenuSettings *menuSettings, PortSettingsProfile *out);

// Persist all Graphics and Gameplay preset-owned keys into sa.ini and optional CMenuSettings.
void PortSettingsWriteToIni(const PortSettingsProfile &profile, CIniDocument *doc, CMenuSettings *menuSettings);

// Apply non-UI runtime visual and gameplay state from a loaded profile.
void PortSettingsSyncVfxAndGameplay(const PortSettingsProfile &profile, bool latchBoot);

#endif
