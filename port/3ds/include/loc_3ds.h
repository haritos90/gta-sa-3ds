#ifndef GTASA_3DS_LOC_H
#define GTASA_3DS_LOC_H

#include <stddef.h>
#include <stdint.h>

// Supported built-in localization languages for port-added UI strings.
enum PortLocLanguage {
    PORT_LOC_EN = 0,
    PORT_LOC_FR,
    PORT_LOC_DE,
    PORT_LOC_IT,
    PORT_LOC_ES,
    PORT_LOC_RU,
    PORT_LOC_UK,
    PORT_LOC_PT_BR,
    PORT_LOC_PL,
    PORT_LOC_TR,
    PORT_LOC_LANGUAGE_COUNT
};

// Persisted user preference: follow the game GXT language or select an explicit port language.
enum PortLocPreference {
    PORT_LOC_PREF_AUTO = 0,
    PORT_LOC_PREF_EN,
    PORT_LOC_PREF_FR,
    PORT_LOC_PREF_DE,
    PORT_LOC_PREF_IT,
    PORT_LOC_PREF_ES,
    PORT_LOC_PREF_RU,
    PORT_LOC_PREF_UK,
    PORT_LOC_PREF_PT_BR,
    PORT_LOC_PREF_PL,
    PORT_LOC_PREF_TR,
    PORT_LOC_PREF_COUNT
};

// Resolve a symbolic key: external override -> active built-in -> English built-in -> key itself.
const char *PortLocGet(const char *key);

// Resolve a symbolic key for a specific language with fallback to English and the key itself.
const char *PortLocGetForLanguage(PortLocLanguage lang, const char *key);

// Preference management and game-language synchronization.
void PortLocSetPreference(PortLocPreference pref);
PortLocPreference PortLocGetPreference();
void PortLocCyclePreference(int delta);
bool PortLocParsePreference(const char *code, PortLocPreference *out);
const char *PortLocPreferenceCode(PortLocPreference pref);
const char *PortLocPreferenceLabel(PortLocPreference pref);

// Sync the game GXT language index (0..4 -> en..es) used when preference is AUTO.
void PortLocSyncGameLanguage(int gameLanguage);
PortLocLanguage PortLocGetActiveLanguage();
const char *PortLocLanguageCode(PortLocLanguage lang);

// Monotonic counter incremented whenever active language or external overrides change.
uint32_t PortLocRevision();

// External override files (<dir>/<code>.ini, default lang/ inside the card folder on 3DS).
void PortLocSetOverrideDir(const char *dir);
const char *PortLocGetOverrideDir();
void PortLocRefreshDataRoot();
bool PortLocLoadOverrideFile(const char *path);
bool PortLocLoadOverridesFromMemory(const char *data, size_t len);
void PortLocClearOverrides();
void PortLocReloadOverrides();
int PortLocOverrideCount();

// Introspection helpers for validation and automated tests.
int PortLocKeyCount();
const char *PortLocKeyName(int index);
const char *PortLocBuiltIn(PortLocLanguage lang, int index);
const char *PortLocBuiltInByKey(PortLocLanguage lang, const char *key);

#ifdef GTASA_3DS_HOST_TEST
// Simulate an untranslated built-in entry for a language to test English fallback.
void PortLocSetTestMaskedBuiltIn(int lang, const char *key);
#endif

#endif
