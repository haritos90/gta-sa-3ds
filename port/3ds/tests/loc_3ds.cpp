#include "loc_3ds.h"
#include "pixel_font_3ds.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <set>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            g_failures++;                                                                                              \
        }                                                                                                              \
    } while (0)

std::vector<std::string> ExtractPrintfSpecifiers(const char *text)
{
    std::vector<std::string> specs;
    if (!text)
        return specs;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] != '%')
            continue;
        if (text[i + 1] == '%') {
            i++;
            continue;
        }
        std::string spec = "%";
        size_t j = i + 1;
        while (text[j] && (text[j] == '-' || text[j] == '+' || text[j] == '0' || text[j] == '#')) {
            spec.push_back(text[j]);
            j++;
        }
        while (text[j] >= '0' && text[j] <= '9') {
            spec.push_back(text[j]);
            j++;
        }
        if (text[j] == '.') {
            spec.push_back(text[j++]);
            while (text[j] >= '0' && text[j] <= '9')
                spec.push_back(text[j++]);
        }
        while (text[j] == 'l' || text[j] == 'h' || text[j] == 'z') {
            spec.push_back(text[j]);
            j++;
        }
        const char conv = text[j];
        if (conv == 's' || conv == 'd' || conv == 'i' || conv == 'u' || conv == 'x' || conv == 'X' || conv == 'f' ||
            conv == 'c') {
            spec.push_back(conv);
            specs.push_back(spec);
            i = j;
        }
    }
    return specs;
}

void ResetLocState()
{
    PortLocSetTestMaskedBuiltIn(-1, NULL);
    PortLocClearOverrides();
    PortLocSetOverrideDir("");
    PortLocSyncGameLanguage(0);
    PortLocSetPreference(PORT_LOC_PREF_AUTO);
}

void TestBuiltInCoverageAndIntegrity()
{
    ResetLocState();
    const int keyCount = PortLocKeyCount();
    CHECK(keyCount >= 200);

    std::set<std::string> seenKeys;
    int perLangCount[PORT_LOC_LANGUAGE_COUNT];
    memset(perLangCount, 0, sizeof(perLangCount));

    for (int i = 0; i < keyCount; i++) {
        const char *key = PortLocKeyName(i);
        CHECK(key != NULL && key[0] != '\0');
        if (!key || !key[0])
            continue;

        // Every symbolic key must be unique.
        const bool inserted = seenKeys.insert(key).second;
        if (!inserted)
            fprintf(stderr, "Duplicate localization key: %s\n", key);
        CHECK(inserted);

        // 100% English coverage: non-empty and never left as raw symbolic key.
        const char *en = PortLocBuiltIn(PORT_LOC_EN, i);
        CHECK(en != NULL && en[0] != '\0');
        if (en)
            CHECK(strcmp(en, key) != 0);
        const std::vector<std::string> enSpecs = ExtractPrintfSpecifiers(en);

        for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
            const char *val = PortLocBuiltIn((PortLocLanguage)lang, i);
            CHECK(val != NULL && val[0] != '\0');
            const char *byKey = PortLocBuiltInByKey((PortLocLanguage)lang, key);
            CHECK(byKey == val);
            if (val && val[0])
                perLangCount[lang]++;

            // Format placeholders must match English verbatim in type and order.
            const std::vector<std::string> langSpecs = ExtractPrintfSpecifiers(val);
            if (langSpecs != enSpecs) {
                fprintf(stderr, "Format mismatch key=%s lang=%s\n", key, PortLocLanguageCode((PortLocLanguage)lang));
                g_failures++;
            }

            // Never use ambiguous "C-PAD" shorthand that collides with C-Stick terminology.
            if (val && (strstr(val, "C-PAD") != NULL || strstr(val, "C-Pad") != NULL)) {
                fprintf(stderr, "Ambiguous C-PAD terminology in key=%s lang=%s\n", key,
                        PortLocLanguageCode((PortLocLanguage)lang));
                g_failures++;
            }

            // Every '~' token delimiter must be paired so font token scanning never overruns.
            if (val) {
                int tildeCount = 0;
                for (const char *p = val; *p != '\0'; p++) {
                    if (*p == '~')
                        tildeCount++;
                }
                if ((tildeCount % 2) != 0) {
                    fprintf(stderr, "Unpaired '~' token delimiter (%d) in key=%s lang=%s\n", tildeCount, key,
                            PortLocLanguageCode((PortLocLanguage)lang));
                    g_failures++;
                }
            }
        }
    }

    for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++)
        CHECK(perLangCount[lang] == keyCount);

    CHECK(strcmp(PortLocKeyName(-1), "") == 0);
    CHECK(strcmp(PortLocKeyName(keyCount), "") == 0);
    CHECK(strcmp(PortLocBuiltIn(PORT_LOC_EN, -1), "") == 0);
    CHECK(strcmp(PortLocBuiltIn((PortLocLanguage)99, 0), "") == 0);
    CHECK(strcmp(PortLocBuiltInByKey(PORT_LOC_EN, "no.such.key"), "") == 0);
}

void TestFallbackChain()
{
    ResetLocState();
    const char *key = "menu.title.options";
    const char *enVal = PortLocBuiltInByKey(PORT_LOC_EN, key);
    const char *ruVal = PortLocBuiltInByKey(PORT_LOC_RU, key);
    CHECK(enVal != NULL && ruVal != NULL && strcmp(enVal, ruVal) != 0);

    // Level 2: built-in active language.
    PortLocSetPreference(PORT_LOC_PREF_RU);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_RU);
    CHECK(strcmp(PortLocGet(key), ruVal) == 0);

    // Level 1: external override takes precedence over active built-in.
    const char *ruOverride = "menu.title.options = ПАРАМЕТРЫ\n";
    CHECK(PortLocLoadOverridesFromMemory(ruOverride, strlen(ruOverride)));
    CHECK(PortLocOverrideCount() == 1);
    CHECK(strcmp(PortLocGet(key), "ПАРАМЕТРЫ") == 0);

    // Mask active built-in: override still takes precedence over English fallback.
    PortLocSetTestMaskedBuiltIn(PORT_LOC_RU, key);
    CHECK(strcmp(PortLocGet(key), "ПАРАМЕТРЫ") == 0);

    // Level 3: clear override while active built-in is masked -> built-in English fallback.
    PortLocClearOverrides();
    CHECK(strcmp(PortLocGet(key), enVal) == 0);

    // Level 4: mask English built-in when English is active -> symbolic key itself.
    PortLocSetPreference(PORT_LOC_PREF_EN);
    PortLocSetTestMaskedBuiltIn(PORT_LOC_EN, key);
    CHECK(strcmp(PortLocGet(key), key) == 0);

    // Unknown symbolic key returns itself; NULL or empty returns "".
    PortLocSetTestMaskedBuiltIn(-1, NULL);
    CHECK(strcmp(PortLocGet("future.settings.key"), "future.settings.key") == 0);
    CHECK(strcmp(PortLocGet(""), "") == 0);
    CHECK(strcmp(PortLocGet(NULL), "") == 0);
}

void TestUtf8DecoderAndGxtSafety()
{
    uint32_t cp = 0;

    // 1-byte ASCII.
    CHECK(PortPixelFontDecodeUtf8("A", &cp) == 1 && cp == 'A');
    CHECK(PortPixelFontDecodeUtf8("", &cp) == 0 && cp == 0);

    // 2-byte Extended-Latin and Cyrillic.
    CHECK(PortPixelFontDecodeUtf8("\xC3\x89", &cp) == 2 && cp == 0x00C9u);  // É
    CHECK(PortPixelFontDecodeUtf8("\xC5\x81", &cp) == 2 && cp == 0x0141u);  // Ł
    CHECK(PortPixelFontDecodeUtf8("\xC4\x9E", &cp) == 2 && cp == 0x011Eu);  // Ğ
    CHECK(PortPixelFontDecodeUtf8("\xD0\xAF", &cp) == 2 && cp == 0x042Fu);  // Я
    CHECK(PortPixelFontDecodeUtf8("\xD1\x97", &cp) == 2 && cp == 0x0457u);  // ї
    CHECK(PortPixelFontDecodeUtf8("\xD2\x90", &cp) == 2 && cp == 0x0490u);  // Ґ

    // 3-byte punctuation.
    CHECK(PortPixelFontDecodeUtf8("\xE2\x80\x94", &cp) == 3 && cp == 0x2014u);  // —
    CHECK(PortPixelFontDecodeUtf8("\xE2\x82\xAC", &cp) == 3 && cp == 0x20ACu);  // €
    CHECK(PortPixelFontDecodeUtf8("\xE2\x84\x96", &cp) == 3 && cp == 0x2116u);  // №

    // 4-byte valid codepoint.
    CHECK(PortPixelFontDecodeUtf8("\xF0\x9F\x98\x80", &cp) == 4 && cp == 0x1F600u);

    // Invalid sequences must be rejected (return 0).
    CHECK(PortPixelFontDecodeUtf8("\xC0\xAF", &cp) == 0);          // overlong 2-byte
    CHECK(PortPixelFontDecodeUtf8("\xC1\xBF", &cp) == 0);          // overlong 2-byte
    CHECK(PortPixelFontDecodeUtf8("\xE0\x80\xAF", &cp) == 0);      // overlong 3-byte
    CHECK(PortPixelFontDecodeUtf8("\xED\xA0\x80", &cp) == 0);      // UTF-16 surrogate
    CHECK(PortPixelFontDecodeUtf8("\xF4\x90\x80\x80", &cp) == 0);  // > U+10FFFF
    CHECK(PortPixelFontDecodeUtf8("\xC3", &cp) == 0);              // truncated 2-byte
    CHECK(PortPixelFontDecodeUtf8("\xE2\x80", &cp) == 0);          // truncated 3-byte
    CHECK(PortPixelFontDecodeUtf8("\x80", &cp) == 0);              // lone continuation

    // Single-byte GTA SA GXT codes 0x80..0xBB must never decode as UTF-8.
    for (unsigned b = 0x80u; b <= 0xBBu; b++) {
        char buf[3] = {(char)b, (char)0x90u, '\0'};
        CHECK(PortPixelFontDecodeUtf8(buf, &cp) == 0);
    }
}

void TestUnicodeAtlasAndCompleteGlyphCoverage()
{
    const size_t atlasBytes =
        (size_t)PORT_PIXEL_FONT_UNICODE_ATLAS_WIDTH * (size_t)PORT_PIXEL_FONT_UNICODE_ATLAS_HEIGHT;
    std::vector<uint8_t> atlas(atlasBytes, 0);
    const int glyphCount = PortPixelFontUnicodeGlyphCount();
    CHECK(glyphCount >= 180);

    std::vector<PortPixelFontUnicodeGlyph> glyphs((size_t)glyphCount);
    int outCount = 0;
    CHECK(PortPixelFontBakeUnicodeAtlas(&atlas[0], atlasBytes, &glyphs[0], glyphCount, &outCount));
    CHECK(outCount == glyphCount);

    // Verify strictly ascending codepoints, valid atlas bounds, no overlaps, and visible ink.
    std::vector<uint8_t> occupancy(atlasBytes, 0);
    for (int i = 0; i < outCount; i++) {
        const PortPixelFontUnicodeGlyph &g = glyphs[(size_t)i];
        CHECK(PortPixelFontUnicodeGlyphCodepoint(i) == g.codepoint);
        CHECK(PortPixelFontHasUnicodeGlyph(g.codepoint));
        if (i > 0)
            CHECK(glyphs[(size_t)(i - 1)].codepoint < g.codepoint);

        CHECK(g.advance >= g.width);
        CHECK(g.atlasX + g.width <= PORT_PIXEL_FONT_UNICODE_ATLAS_WIDTH);
        CHECK(g.atlasY + g.height <= PORT_PIXEL_FONT_UNICODE_ATLAS_HEIGHT);

        float adv = PortPixelFontUnicodeAdvanceLogical(g.codepoint, 0.35f, 0.65f, true, 0, false, 1.0f);
        CHECK(adv > 0.0f);

        if (g.codepoint == 0x00A0u) {
            CHECK(g.width == 0 && g.height == 0 && g.advance > 0);
            PortPixelFontQuadCoords quad;
            CHECK(!PortPixelFontComputeUnicodeQuad(g.codepoint, 10.0f, 20.0f, 0.35f, 0.65f, true, false, 1.0f, 1.0f,
                                                   0.0f, &quad));
            continue;
        }

        CHECK(g.width > 0 && g.height > 0);
        int inkPixels = 0;
        for (int y = 0; y < (int)g.height; y++) {
            for (int x = 0; x < (int)g.width; x++) {
                const size_t pos =
                    (size_t)(g.atlasY + y) * (size_t)PORT_PIXEL_FONT_UNICODE_ATLAS_WIDTH + (size_t)(g.atlasX + x);
                CHECK(occupancy[pos] == 0);
                occupancy[pos] = 1;
                if (atlas[pos] != 0)
                    inkPixels++;
            }
        }
        CHECK(inkPixels > 0);

        PortPixelFontQuadCoords quad;
        CHECK(PortPixelFontComputeUnicodeQuad(g.codepoint, 10.0f, 20.0f, 0.35f, 0.65f, true, false, 1.0f, 1.0f, 0.0f,
                                              &quad));
        CHECK(quad.x1 > quad.x0 && quad.y1 > quad.y0);
        CHECK(quad.u0 >= 0.0f && quad.u1 <= 1.0f && quad.u0 < quad.u1);
        CHECK(quad.v0 >= 0.0f && quad.v1 <= 1.0f && quad.v0 < quad.v1);
    }

    // Explicitly verify required Extended-Latin and Cyrillic ranges exist.
    for (uint32_t cp = 0x00C0u; cp <= 0x00FFu; cp++) {
        if (cp == 0x00D7u || cp == 0x00F7u)
            continue;
        CHECK(PortPixelFontHasUnicodeGlyph(cp));
    }
    const uint32_t polishTurkish[] = {
        0x0104u, 0x0105u, 0x0106u, 0x0107u, 0x0118u, 0x0119u, 0x0141u, 0x0142u, 0x0143u, 0x0144u, 0x015Au, 0x015Bu,
        0x0179u, 0x017Au, 0x017Bu, 0x017Cu, 0x011Eu, 0x011Fu, 0x0130u, 0x0131u, 0x015Eu, 0x015Fu,
    };
    for (size_t i = 0; i < sizeof(polishTurkish) / sizeof(polishTurkish[0]); i++)
        CHECK(PortPixelFontHasUnicodeGlyph(polishTurkish[i]));

    for (uint32_t cp = 0x0410u; cp <= 0x044Fu; cp++)
        CHECK(PortPixelFontHasUnicodeGlyph(cp));
    const uint32_t extraCyrillic[] = {0x0401u, 0x0451u, 0x0404u, 0x0454u, 0x0406u, 0x0456u,
                                      0x0407u, 0x0457u, 0x0490u, 0x0491u};
    for (size_t i = 0; i < sizeof(extraCyrillic) / sizeof(extraCyrillic[0]); i++)
        CHECK(PortPixelFontHasUnicodeGlyph(extraCyrillic[i]));

    // Exhaustive zero-tofu audit across EVERY built-in string in ALL 10 languages.
    std::set<uint32_t> usedNonAscii;
    const int keyCount = PortLocKeyCount();
    for (int lang = 0; lang < PORT_LOC_LANGUAGE_COUNT; lang++) {
        for (int i = 0; i < keyCount; i++) {
            const char *s = PortLocBuiltIn((PortLocLanguage)lang, i);
            CHECK(s != NULL);
            if (!s)
                continue;
            const char *p = s;
            while (*p) {
                const unsigned char ch = (unsigned char)*p;
                if (ch < 0x80u) {
                    p++;
                    continue;
                }
                uint32_t cp = 0;
                const int step = PortPixelFontDecodeUtf8(p, &cp);
                if (step <= 0) {
                    fprintf(stderr, "Invalid UTF-8 in key=%s lang=%s byte=0x%02X\n", PortLocKeyName(i),
                            PortLocLanguageCode((PortLocLanguage)lang), (unsigned)ch);
                    g_failures++;
                    break;
                }
                usedNonAscii.insert(cp);
                if (!PortPixelFontHasUnicodeGlyph(cp)) {
                    fprintf(stderr, "Missing Unicode glyph U+%04X in key=%s lang=%s\n", (unsigned)cp,
                            PortLocKeyName(i), PortLocLanguageCode((PortLocLanguage)lang));
                    g_failures++;
                }
                p += step;
            }
        }
    }
    CHECK(usedNonAscii.size() >= 80);
    printf("Verified %d keys x %d languages, %u distinct non-ASCII codepoints, 100%% glyph coverage (%d glyphs in atlas)\n",
           keyCount, (int)PORT_LOC_LANGUAGE_COUNT, (unsigned)usedNonAscii.size(), glyphCount);
}

void TestIniOverrideParsingAndFiles()
{
    ResetLocState();
    PortLocSetPreference(PORT_LOC_PREF_FR);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_FR);

    // UTF-8 BOM + comments + section header + malformed lines + CRLF + escapes + duplicate key + empty erase.
    const char *ini =
        "\xEF\xBB\xBF"
        "# Hash comment\r\n"
        "; Semicolon comment\n"
        "[Overrides]\r\n"
        "\n"
        "malformed_line_without_equals\r\n"
        "=missing_key\n"
        "  menu.title.options = PREMIER  \r\n"
        "menu.title.options = OPTIONS PERSO\r\n"
        "common.back = RETOUR\\nLIGNE\\\\2\n"
        "common.close = TEMP\n"
        "common.close =   \n"
        "custom.override.only = Bonjour café\n";

    CHECK(PortLocLoadOverridesFromMemory(ini, strlen(ini)));
    CHECK(PortLocOverrideCount() == 3);

    // Duplicate key uses last value; trailing spaces trimmed.
    CHECK(strcmp(PortLocGet("menu.title.options"), "OPTIONS PERSO") == 0);
    // Unescaped \n and \\ preserved.
    CHECK(strcmp(PortLocGet("common.back"), "RETOUR\nLIGNE\\2") == 0);
    // Empty override erases earlier entry and falls back to active French built-in.
    CHECK(strcmp(PortLocGet("common.close"), PortLocBuiltInByKey(PORT_LOC_FR, "common.close")) == 0);
    // Custom key only in override works.
    CHECK(strcmp(PortLocGet("custom.override.only"), "Bonjour café") == 0);
    // Non-overridden key falls back to built-in French.
    CHECK(strcmp(PortLocGet("menu.title.audio"), PortLocBuiltInByKey(PORT_LOC_FR, "menu.title.audio")) == 0);

    // Real SD-style file override loading and automatic reload on language switch.
    char dirTmpl[] = "/tmp/gtasa_portloc_XXXXXX";
    char *tmpDir = mkdtemp(dirTmpl);
    CHECK(tmpDir != NULL);
    if (!tmpDir)
        return;

    const std::string ruPath = std::string(tmpDir) + "/ru.ini";
    const std::string ptPath = std::string(tmpDir) + "/pt-br.ini";
    {
        FILE *f = fopen(ruPath.c_str(), "wb");
        CHECK(f != NULL);
        if (f) {
            const char *body = "\xEF\xBB\xBF# Russian override\nmenu.title.cheats=СЕКРЕТЫ\n";
            fwrite(body, 1, strlen(body), f);
            fclose(f);
        }
    }
    {
        FILE *f = fopen(ptPath.c_str(), "wb");
        CHECK(f != NULL);
        if (f) {
            const char *body = "; Brazilian Portuguese override\r\nmenu.title.cheats = CÓDIGOS\r\n";
            fwrite(body, 1, strlen(body), f);
            fclose(f);
        }
    }

    PortLocClearOverrides();
    PortLocSetOverrideDir(tmpDir);
    CHECK(strcmp(PortLocGetOverrideDir(), tmpDir) == 0);

    // Switch to Russian -> loads ru.ini automatically.
    const uint32_t rev0 = PortLocRevision();
    PortLocSetPreference(PORT_LOC_PREF_RU);
    CHECK(PortLocRevision() > rev0);
    CHECK(strcmp(PortLocGet("menu.title.cheats"), "СЕКРЕТЫ") == 0);
    CHECK(strcmp(PortLocGet("menu.title.options"), PortLocBuiltInByKey(PORT_LOC_RU, "menu.title.options")) == 0);

    // Switch to pt-br -> loads pt-br.ini automatically.
    PortLocSetPreference(PORT_LOC_PREF_PT_BR);
    CHECK(strcmp(PortLocGet("menu.title.cheats"), "CÓDIGOS") == 0);
    CHECK(strcmp(PortLocGet("menu.title.options"), PortLocBuiltInByKey(PORT_LOC_PT_BR, "menu.title.options")) == 0);

    // Switch to Polish (no pl.ini) -> clears previous overrides and uses built-in Polish.
    PortLocSetPreference(PORT_LOC_PREF_PL);
    CHECK(PortLocOverrideCount() == 0);
    CHECK(strcmp(PortLocGet("menu.title.cheats"), PortLocBuiltInByKey(PORT_LOC_PL, "menu.title.cheats")) == 0);

    unlink(ruPath.c_str());
    unlink(ptPath.c_str());
    rmdir(tmpDir);
}

void TestPreferenceAndGameLanguageSync()
{
    ResetLocState();
    CHECK(PortLocGetPreference() == PORT_LOC_PREF_AUTO);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_EN);

    // AUTO tracks game language indices 0..4 (en, fr, de, it, es).
    PortLocSyncGameLanguage(1);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_FR);
    PortLocSyncGameLanguage(2);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_DE);
    PortLocSyncGameLanguage(3);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_IT);
    PortLocSyncGameLanguage(4);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_ES);
    PortLocSyncGameLanguage(99);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_EN);

    // Explicit preference overrides game language sync.
    PortLocSetPreference(PORT_LOC_PREF_UK);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_UK);
    PortLocSyncGameLanguage(1);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_UK);

    // Returning to AUTO restores the synced game language.
    PortLocSetPreference(PORT_LOC_PREF_AUTO);
    CHECK(PortLocGetActiveLanguage() == PORT_LOC_FR);

    // Parse & serialize round-trip for every preference plus aliases.
    for (int p = 0; p < PORT_LOC_PREF_COUNT; p++) {
        const char *code = PortLocPreferenceCode((PortLocPreference)p);
        CHECK(code != NULL && code[0] != '\0');
        PortLocPreference parsed = PORT_LOC_PREF_AUTO;
        CHECK(PortLocParsePreference(code, &parsed));
        CHECK(parsed == (PortLocPreference)p);
        const char *label = PortLocPreferenceLabel((PortLocPreference)p);
        CHECK(label != NULL && label[0] != '\0');
    }
    PortLocPreference parsed = PORT_LOC_PREF_AUTO;
    CHECK(PortLocParsePreference("PT_BR", &parsed) && parsed == PORT_LOC_PREF_PT_BR);
    CHECK(PortLocParsePreference("pt-BR", &parsed) && parsed == PORT_LOC_PREF_PT_BR);
    CHECK(PortLocParsePreference("RU", &parsed) && parsed == PORT_LOC_PREF_RU);
    CHECK(!PortLocParsePreference("invalid", &parsed));
    CHECK(!PortLocParsePreference(NULL, &parsed));

    // Cycle wraps cleanly in both directions.
    PortLocSetPreference(PORT_LOC_PREF_AUTO);
    PortLocCyclePreference(-1);
    CHECK(PortLocGetPreference() == PORT_LOC_PREF_TR);
    PortLocCyclePreference(1);
    CHECK(PortLocGetPreference() == PORT_LOC_PREF_AUTO);
}

}  // namespace

int main()
{
    TestBuiltInCoverageAndIntegrity();
    TestFallbackChain();
    TestUtf8DecoderAndGxtSafety();
    TestUnicodeAtlasAndCompleteGlyphCoverage();
    TestIniOverrideParsingAndFiles();
    TestPreferenceAndGameLanguageSync();

    if (g_failures != 0) {
        fprintf(stderr, "loc_3ds_test FAILED with %d failure(s)\n", g_failures);
        return 1;
    }
    printf("PASS loc_3ds\n");
    return 0;
}
