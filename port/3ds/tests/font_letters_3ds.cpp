// Host test: the game's font code draws letters 1:1, and equally wide in all five languages
// - a script menu row that is too wide for its column takes smaller letters
#include "Control/script.h"
#include "Core/FileLoader.h"
#include "Core/FileMgr.h"
#include "Core/Pad.h"
#include "Core/Timer.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/hud.h"
#include "FrontEnd/hud_colour.h"
#include "FrontEnd/menusystem.h"
#include "ModelInfo/VehicleModelInfo.h"
#include "Renderer/PadGlyphs.h"
#include "Renderer/Sprite.h"
#include "Renderer/sprite2d.h"
#include "Renderer/font.h"
#include "RwStuff/TxdStore.h"
#include "Text/messages.h"
#include "Text/text.h"
#include "pixel_font_3ds.h"
#include "ui_typography_3ds.h"
#include "view_aspect_3ds.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

void PortPixelFontSetTestTiers(const PortPixelFontTier tiers[PORT_PIXEL_FONT_TIER_COUNT], bool ready);

namespace {

int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAIL line %d: %s\n", __LINE__, #condition); failures++; } } while (0)

struct Quad {
    float x0;
    float x1;
    float y0;
    float y1;
    float u0;
    float u1;
    float v0;
    float v1;
    float height;
};

std::vector<Quad> quads;
bool frontend;
bool bottomPass;
int physicalWidth = 400;
char *menuText;

// Every ASCII letter, a few signs, and accented letters by their code in the text files.
char wordSample[] = "~r~A mmmmmmmmmmmm ~h~stays whole";
char rowSample[] = "Green Coat & Hat";
char sample[] = "The Quick Brown Fox Jumps Over 13 Lazy Dogs, Why Not? \x94\x9b\xa2\xae mW";

}  // namespace

// Stand-ins for the game around the font code
alignas(16) char gString[1024];
RsGlobalType RsGlobal;
CHudColours HudColour;
CMenuManager FrontEndMenuManager;
intro_text_line CTheScripts::IntroTextLines[NUM_INTRO_TEXT_LINES];
UInt16 CTheScripts::NumberOfIntroTextLinesThisFrame;
void *RwEngineInstance;
float CSprite2d::ms_fScreenXScale = 1.0f;
float CSprite2d::ms_fScreenXOffset = 0.0f;
float CSprite2d::ms_fScreenYScale = 1.0f;
float CSprite2d::ms_fScreenYOffset = 0.0f;

CMenuManager::CMenuManager() {}
CMenuManager::~CMenuManager() {}
void CMenuManager::DrawWindow(const CRect &, const char *, uint8, const CRGBA &, uint8, bool8) {}
CHudColours::CHudColours() {}
CRGBA CHudColours::GetRGB(uint8, uint8 alpha) { return CRGBA(255, 255, 255, alpha); }
CRGBA::CRGBA(UInt8 r, UInt8 g, UInt8 b, UInt8 a) { red = r, green = g, blue = b, alpha = a; }

char *CFileLoader::LoadLine(s_native) { return NULL; }
void CFileMgr::SetDir(const char *) {}
s_native CFileMgr::OpenFile(const char *, const char *) { return 0; }
int32 CFileMgr::CloseFile(s_native) { return 0; }
int32 CTxdStore::FindTxdSlot(const char *) { return 0; }
void CTxdStore::RemoveTxdSlot(int32) {}
UInt16 CMessages::GetGxtStringLength(char *text) { return (UInt16)strlen(text); }
void CMessages::InsertPlayerControlKeysInString(char *) {}
void CPadGlyphs::Shutdown() {}
float CPadGlyphs::Width(float) { return 0.0f; }
Int32 CPadGlyphs::GlyphOfToken(UInt8) { return -1; }
void CPadGlyphs::Draw(Int32, const CRect &, UInt8) {}
void CSprite::InitSpriteBuffer() {}
void CSprite::FlushSpriteBuffer() {}

CSprite2d::CSprite2d() : mpTexture(NULL) {}
CSprite2d::~CSprite2d() {}
void CSprite2d::Delete() {}
void CSprite2d::Draw(const CRect &, const CRGBA &) {}
void CSprite2d::DrawRect(const CRect &, const CRGBA &) {}
void CSprite2d::RenderVertexBuffer() {}
void CSprite2d::SetRenderState() {}
void CSprite2d::AddToBuffer(const CRect &rect, const CRGBA &, float u0, float v0, float u1, float, float, float v1,
                            float, float)
{
    Quad quad = {rect.left, rect.right, rect.top, rect.bottom, u0, u1, v0, v1, fabsf(rect.bottom - rect.top)};
    quads.push_back(quad);
}

// The menu's rows are drawn without input, so its pad, sounds and colours stay unused
bool CTimer::m_UserPause;
bool CTimer::m_CodePause;
CKeyboardState CPad::NewKeyState;
CKeyboardState CPad::OldKeyState;
CPad *CPad::GetPad(int32) { return NULL; }
bool CPad::GetAnaloguePadUp() { return false; }
bool CPad::GetAnaloguePadDown() { return false; }
bool CPad::GetAnaloguePadLeft() { return false; }
bool CPad::GetAnaloguePadRight() { return false; }
RwRGBA CVehicleModelInfo::ms_vehicleColourTable[NUM_VEHICLE_COLOURS];
bool CHud::GetHelpBox(CRect *) { return false; }
struct CAudioEngine {
    void ReportFrontendAudioEvent(int, float, float);
};
void CAudioEngine::ReportFrontendAudioEvent(int, float, float) {}
extern "C" {
CAudioEngine AudioEngine;
}
CText TheText;
CText::CText() {}
CText::~CText() {}
void CKeyArray::Unload() {}
void CData::Unload() {}
char *CText::Get(const char *) { return menuText; }
void CMessages::InsertNumberInString(char *text, Int32, Int32, Int32, Int32, Int32, Int32, char *out)
{
    strcpy(out, text);
}

int unicodeBindCalls;
bool unicodeReady = true;

bool PortHudFrontendActive() { return frontend; }
bool PortRenderIsBottomPass() { return bottomPass; }
int PortRenderPhysical2DWidth() { return physicalWidth; }
bool PortPixelFontReady() { return true; }
void PortPixelFontSetRenderState() {}
void PortPixelFontUnicodeInit() {}
bool PortPixelFontUnicodeReady() { return unicodeReady; }
void PortPixelFontUnicodeSetRenderState() { unicodeBindCalls++; }
void PortPixelFontShutdown() {}

namespace {

RwBool IgnoreRenderState(RwRenderState, void *) { return TRUE; }

bool Near(float value, float expected)
{
    return fabsf(value - expected) < 0.002f;
}

// The font's own letter widths, which text outside the baked sizes keeps.
struct FontWidths : CFont {
    static void Set(const uint8_t *widths)
    {
        for (int slot = 0; slot < PORT_PIXEL_FONT_GLYPH_COUNT; slot++)
            Size[FO_FONT_STYLE_STANDARD].x[slot] = widths[slot];
    }
};

// Bake letters of different widths from drawn stems, as the game bakes its first font.
void BakeLetters()
{
    const int size = 512;
    static uint8_t alpha[size * size];
    static uint8_t atlas[PORT_PIXEL_FONT_ATLAS_WIDTH * PORT_PIXEL_FONT_ATLAS_HEIGHT];
    static PortPixelFontTier tiers[PORT_PIXEL_FONT_TIER_COUNT];
    uint8_t widths[PORT_PIXEL_FONT_GLYPH_COUNT];
    for (int slot = 0; slot < PORT_PIXEL_FONT_GLYPH_COUNT; slot++) {
        const int right = 12 + slot % 5 * 4;
        widths[slot] = (uint8_t)(slot == 0 || slot == 63 ? 12 : right + 3);
        if (slot == 0 || slot == 63)
            continue;
        for (int y = 6; y <= 30; y++)
            for (int x = 3; x <= right; x++)
                if (x <= 8 || x > right - 6 || (y >= 16 && y <= 20))
                    alpha[((slot >> 4) * 40 + y) * size + (slot & 15) * 32 + x] = 255;
    }
    CHECK(PortPixelFontBakeFromFont1(alpha, size, size, widths, PORT_PIXEL_FONT_GLYPH_COUNT, 24, atlas, sizeof(atlas),
                                     tiers));
    PortPixelFontSetTestTiers(tiers, true);
    FontWidths::Set(widths);
}

// Return true for a letter on whole pixels, with one texel for each pixel.
bool WholeLetter(const Quad &quad, float left, float scale)
{
    const float texels = (quad.u1 - quad.u0) * (float)PORT_PIXEL_FONT_ATLAS_WIDTH;
    const float x = (quad.x0 - left) * scale;
    return Near((quad.x1 - quad.x0) * scale, texels) && Near(x, floorf(x + 0.5f));
}

struct Text {
    const char *name;
    bool menu;
    float scaleX;
    float scaleY;
};

const Text texts[] = {
    {"subtitle", false, HUD_SUBTITLE_SCALE_X, HUD_SUBTITLE_SCALE_Y},
    {"help box", false, HUD_HELP_SCALE_X, HUD_HELP_SCALE_Y},
    {"menu hint", true, 0.0f, 0.0f},
};

// Print the sample in one language, and return its width in physical pixels.
float PrintSample(const Text &text, int language, int edge)
{
    frontend = text.menu;
    FrontEndMenuManager.m_PrefsLanguage = (int8)language;
    CFont::InitPerFrame();
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetProportional(true);
    CFont::SetJustify(false);
    CFont::SetOrientation(FO_LEFT);
    CFont::SetWrapx(4000.0f);
    CFont::SetSlant(0.0f);
    CFont::SetDropShadowPosition(0);
    CFont::SetColor(CRGBA(255, 255, 255, 255));
    CFont::SetEdge((int8)edge);
    if (text.menu) {
        float x = 0.0f;
        float y = 0.0f;
        PortUiFrontendFontScale(PORT_UI_TIER_HINT_FOOTER, 400.0f, 240.0f, &x, &y);
        CFont::SetScaleLang(x, y);
    } else
        CFont::SetScaleLang(SCALE_HUD_X(text.scaleX), SCALE_HUD_Y(text.scaleY));
    quads.clear();
    CFont::PrintString(3.0f, 100.0f, sample);
    CFont::RenderFontBuffer();
    float left = 0.0f;
    float right = 400.0f;
    PortHudSqueezeRange(400.0f, 240.0f, frontend, &left, &right);
    return CFont::GetStringWidth(sample, true, false) * (float)physicalWidth / (right - left);
}

void CheckLetters(const Text &text, int edge)
{
    const float englishWidth = PrintSample(text, LANGUAGE_ENGLISH, edge);
    const std::vector<Quad> english = quads;
    CHECK(!english.empty());
    float left = 0.0f;
    float right = 400.0f;
    PortHudSqueezeRange(400.0f, 240.0f, frontend, &left, &right);
    const float scale = (float)physicalWidth / (right - left);
    for (int language = LANGUAGE_ENGLISH; language <= LANGUAGE_SPANISH; language++) {
        const float width = PrintSample(text, language, edge);
        CHECK(Near(width, englishWidth));
        CHECK(quads.size() == english.size());
        int squeezed = 0;
        int moved = 0;
        for (size_t i = 0; i < quads.size() && i < english.size(); i++) {
            const Quad &quad = quads[i];
            if (!WholeLetter(quad, left, scale))
                squeezed++;
            if (!Near(quad.x0, english[i].x0) || !Near(quad.x1, english[i].x1))
                moved++;
        }
        if (squeezed || moved) {
            printf("FAIL %s, language %d, %d pixels, edge %d: %d of %d letters squeezed, %d moved\n", text.name,
                   language, physicalWidth, edge, squeezed, (int)quads.size(), moved);
            failures++;
        }
    }
}

// The widest word decides how far a help box grows, and tokens beside it have no width.
void CheckWidestWord()
{
    PrintSample(texts[1], LANGUAGE_GERMAN, 0);
    char word[] = "mmmmmmmmmmmm";
    const float width = CFont::GetStringWidth(word, true, false);
    CHECK(width > 0.0f);
    CHECK(Near(CFont::PortGetWidestWord(wordSample), width));
    CHECK(Near(CFont::PortGetWidestWord(word), width));
    char last[] = "a mmmmmmmmmmmm";
    CHECK(Near(CFont::PortGetWidestWord(last), width));
    char glued[] = "a~n~mmmmmmmmmmmm~n~b";
    CHECK(Near(CFont::PortGetWidestWord(glued), width));
    char none[] = "";
    CHECK(CFont::PortGetWidestWord(none) == 0.0f);

    // A text wrapped at its widest word keeps that word on a line of its own.
    CFont::SetWrapx(3.0f + CFont::PortGetWidestWord(wordSample));
    CHECK(CFont::GetNumberLines(3.0f, 100.0f, wordSample) == 3);
}

// Draw a script menu of one row and return where its letters end in the column.
float DrawMenuRowText(char *text, float column)
{
    const float MENU_X = 40.0f;
    char label[] = "ROW";
    frontend = false;
    menuText = text;
    CFont::InitPerFrame();
    CFont::SetProportional(true);
    CFont::SetJustify(false);
    CFont::SetWrapx(4000.0f);
    CFont::SetSlant(0.0f);
    CFont::SetEdge(0);
    const uint8 menu =
        CMenuSystem::CreateNewMenu(MENU_TYPE_STANDARD, NULL, MENU_X, 40.0f, column, 1, false, false, FO_LEFT);
    CMenuSystem::InsertOneMenuItem(menu, 0, 0, label);
    quads.clear();
    CMenuSystem::Process(menu);
    CFont::RenderFontBuffer();
    CMenuSystem::SwitchOffMenu(menu);
    return quads.empty() ? 0.0f : quads.back().x1 - MENU_X - MENU_TEXT_X_OFFSET * HUD_MULT_X;
}

float DrawMenuRow(float column)
{
    return DrawMenuRowText(rowSample, column);
}

// Measure the width of a row at its normal, smaller, or condensed pixel font tier.
float MeasureMenuRowWidth(char *text, float share, bool condensed)
{
    CFont::SetScale(MENU_TEXT_SCALE * HUD_MULT_X * share, HUD_MULT_Y * share);
    if (condensed) {
        CFontDetails details = CFont::GetDetails();
        details.CondensedPixel = 1;
        CFont::SetDetails(details);
    }
    return CFont::GetStringWidth(text, true, false);
}

// Return the width of the row's text at a share of the menu's text size.
float MenuRowWidth(float share)
{
    return MeasureMenuRowWidth(rowSample, share, false);
}

int CountSqueezed()
{
    int squeezed = 0;
    for (size_t i = 0; i < quads.size(); i++)
        squeezed += !WholeLetter(quads[i], 0.0f, (float)physicalWidth / 400.0f);
    return squeezed;
}

// A row takes smaller letters in a narrow column, condensed letters when smaller ones overflow,
// and squeezed texture letters only where no pixel tier fits.
void CheckMenuRow()
{
    const float pixel = 400.0f / (float)physicalWidth;
    DrawMenuRow(300.0f);
    const std::vector<Quad> wide = quads;
    const float normal = MenuRowWidth(1.0f);
    const float smaller = MenuRowWidth(0.95f);
    const float condensed = MeasureMenuRowWidth(rowSample, 0.95f, true);
    CHECK(!wide.empty() && CountSqueezed() == 0);
    CHECK(smaller < normal);
    CHECK(condensed > 0.0f && condensed < smaller);

    // Rows that already fit the default pixel tier keep exact coordinates and texel UVs.
    DrawMenuRow(normal);
    CHECK(quads.size() == wide.size());
    for (size_t i = 0; i < quads.size() && i < wide.size(); i++) {
        CHECK(quads[i].x0 == wide[i].x0 && quads[i].x1 == wide[i].x1);
        CHECK(quads[i].y0 == wide[i].y0 && quads[i].y1 == wide[i].y1);
        CHECK(quads[i].u0 == wide[i].u0 && quads[i].u1 == wide[i].u1);
        CHECK(quads[i].v0 == wide[i].v0 && quads[i].v1 == wide[i].v1);
        CHECK(quads[i].height == wide[i].height);
    }

    // Rows that fit the smaller normal tier match its coordinates and UVs identically.
    DrawMenuRow(smaller);
    const std::vector<Quad> smallRef = quads;
    CHECK(!smallRef.empty() && CountSqueezed() == 0 && smallRef[0].height < wide[0].height);
    DrawMenuRow(normal - pixel);
    CHECK(quads.size() == smallRef.size());
    for (size_t i = 0; i < quads.size() && i < smallRef.size(); i++) {
        CHECK(quads[i].x0 == smallRef[i].x0 && quads[i].x1 == smallRef[i].x1);
        CHECK(quads[i].y0 == smallRef[i].y0 && quads[i].y1 == smallRef[i].y1);
        CHECK(quads[i].u0 == smallRef[i].u0 && quads[i].u1 == smallRef[i].u1);
        CHECK(quads[i].v0 == smallRef[i].v0 && quads[i].v1 == smallRef[i].v1);
    }

    // Rows too wide for the smaller tier stay sharp in the condensed tier with matching cap height.
    const float narrowCols[] = {smaller - pixel, condensed};
    for (int i = 0; i < 2; i++) {
        const float right = DrawMenuRow(narrowCols[i]);
        const int squeezed = CountSqueezed();
        if (squeezed || quads.size() != wide.size() || !Near(quads[0].height, smallRef[0].height) ||
            right > narrowCols[i] + 0.002f) {
            printf("FAIL condensed row, %d pixels: col %.1f (small %.1f, cond %.1f), %d squeezed, right %.1f\n",
                   physicalWidth, narrowCols[i], smaller, condensed, squeezed, right);
            failures++;
        }
        // Adjacent condensed glyphs within each pass (shadow and foreground) never overlap horizontally.
        const size_t half = quads.size() / 2;
        CHECK(quads.size() == half * 2);
        for (size_t g = 1; g < quads.size(); g++) {
            if (g != half)
                CHECK(quads[g].x0 >= quads[g - 1].x1 + pixel - 0.002f);
        }
    }

    // Columns narrower than the condensed tier still fall back cleanly to the texture font.
    CHECK(DrawMenuRow(condensed - pixel) <= condensed - pixel);
    CHECK(CountSqueezed() > 0);

    // State resets cleanly on SetScale so subsequent rows never inherit condensed mode.
    CFont::SetScale(MENU_TEXT_SCALE * HUD_MULT_X, HUD_MULT_Y);
    CHECK(CFont::GetDetails().CondensedPixel == 0);

    // Verify condensed tier keeps prices and accented names sharp in all five languages.
    char priceRow[] = "$1000";
    char euroPrice[] = "100 $";
    char accentRow[] = "Coup\x9b \x94t\x9b";
    char *rows[] = {priceRow, euroPrice, accentRow};
    for (int language = LANGUAGE_ENGLISH; language <= LANGUAGE_SPANISH; language++) {
        FrontEndMenuManager.m_PrefsLanguage = (int8)language;
        for (size_t r = 0; r < 3; r++) {
            const float rowSmall = MeasureMenuRowWidth(rows[r], 0.95f, false);
            const float rowCond = MeasureMenuRowWidth(rows[r], 0.95f, true);
            CHECK(rowCond > 0.0f && rowCond < rowSmall);
            const float right = DrawMenuRowText(rows[r], rowSmall - pixel);
            CHECK(CountSqueezed() == 0 && right <= rowSmall - pixel + 0.002f);
        }
    }
    FrontEndMenuManager.m_PrefsLanguage = LANGUAGE_ENGLISH;
}

// Verify 8-way font outline emits nine passes and preserves monospace pixel snapping.
void CheckOutlineAndMonospace()
{
    frontend = false;
    bottomPass = false;
    physicalWidth = 400;
    FrontEndMenuManager.m_PrefsLanguage = LANGUAGE_ENGLISH;

    char digits[] = "12:34";
    CFont::InitPerFrame();
    CFont::SetFontStyle(FO_FONT_STYLE_HEADING);
    CFont::SetProportional(false);
    CFont::SetJustify(false);
    CFont::SetOrientation(FO_LEFT);
    CFont::SetWrapx(400.0f);
    CFont::SetSlant(0.0f);
    CFont::SetDropShadowPosition(0);
    CFont::SetScale(0.5f, 1.0f);
    CFont::SetColor(CRGBA(255, 255, 255, 255));
    CFont::SetEdge(2);
    quads.clear();
    CFont::PrintString(20.0f, 30.0f, digits);
    CFont::RenderFontBuffer();
    CHECK(quads.size() == 5u * 9u);

    // Monospace glyphs snap consistently onto whole pixels.
    for (size_t i = 0; i < quads.size(); i++)
        CHECK(Near(quads[i].x0, floorf(quads[i].x0 + 0.5f)));
}

// Verify UTF-8 Extended-Latin and Cyrillic strings measure and emit Unicode atlas quads cleanly.
void CheckUnicodeUtf8Rendering()
{
    frontend = true;
    bottomPass = false;
    physicalWidth = 400;
    FrontEndMenuManager.m_PrefsLanguage = LANGUAGE_ENGLISH;

    char utf8Sample[] = "НАСТРОЙКИ / FRANÇAIS / ŻÓŁĆ / TÜRKÇE / ЇҐ";
    CFont::InitPerFrame();
    CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
    CFont::SetProportional(true);
    CFont::SetJustify(false);
    CFont::SetOrientation(FO_LEFT);
    CFont::SetWrapx(400.0f);
    CFont::SetSlant(0.0f);
    CFont::SetDropShadowPosition(0);
    CFont::SetScale(0.35f, 0.70f);
    CFont::SetColor(CRGBA(255, 255, 255, 255));
    CFont::SetEdge(0);

    const float width = CFont::GetStringWidth(utf8Sample, true, false);
    CHECK(width > 40.0f);

    quads.clear();
    unicodeBindCalls = 0;
    CFont::PrintString(10.0f, 40.0f, utf8Sample);
    CFont::RenderFontBuffer();
    CHECK(unicodeBindCalls > 0);
    CHECK(quads.size() >= 30u);
    for (size_t i = 0; i < quads.size(); i++) {
        CHECK(quads[i].x1 > quads[i].x0);
        CHECK(quads[i].height > 0.0f);
    }

    // Western European UTF-8 letters covered by foreign_table stay on native font slots.
    char latin1Sample[] = "FRAN\xC3\x87" "AIS / \xC3\x84NDERN / GR\xC3\x81" "FICO / \xC3\x89" "CLAIRAGE / L\xC3\x8DMITES";
    quads.clear();
    unicodeBindCalls = 0;
    CFont::SetScale(0.45f, 0.90f);
    CFont::PrintString(10.0f, 80.0f, latin1Sample);
    CFont::RenderFontBuffer();
    CHECK(unicodeBindCalls == 0);
    CHECK(quads.size() >= 35u);

    // Body/menu scales select the bold Unicode atlas half; tiny scales stay on regular.
    PortPixelFontQuadCoords qRegular;
    PortPixelFontQuadCoords qBold;
    CHECK(PortPixelFontComputeUnicodeQuad(0x041Fu, 10.0f, 20.0f, 0.25f, 0.48f, true, false, 1.0f, 1.0f, 0.0f,
                                          &qRegular));
    CHECK(PortPixelFontComputeUnicodeQuad(0x041Fu, 10.0f, 20.0f, 0.32f, 0.62f, true, false, 1.0f, 1.0f, 0.0f, &qBold));
    CHECK(qBold.v0 > qRegular.v0);
    CHECK((qBold.x1 - qBold.x0) > (qRegular.x1 - qRegular.x0));

    // When the Unicode atlas fails to initialize, rendering skips binding it without crashing.
    unicodeReady = false;
    quads.clear();
    unicodeBindCalls = 0;
    CFont::SetScale(0.35f, 0.70f);
    CFont::PrintString(10.0f, 40.0f, utf8Sample);
    CFont::RenderFontBuffer();
    CHECK(unicodeBindCalls == 0);
    unicodeReady = true;
}

void CheckMsgClampUtf8()
{
    // Standalone EFIGS single-byte accented characters (0x80..0xB1) must remain intact.
    CHECK(PortMsgClampUtf8("Caf\x9a", 4) == 4);
    CHECK(PortMsgClampUtf8("\x80", 1) == 1);
    CHECK(PortMsgClampUtf8("\x94\x9b\xa2\xae", 4) == 4);
    CHECK(PortMsgClampUtf8("abc\xb1", 4) == 4);
    CHECK(PortMsgClampUtf8("a\xC3\xA9\x94", 4) == 4);
    // Complete UTF-8 sequences must remain intact.
    CHECK(PortMsgClampUtf8("a\xC3\xA9", 3) == 3);
    CHECK(PortMsgClampUtf8("a\xE2\x80\x94", 4) == 4);
    CHECK(PortMsgClampUtf8("a\xF0\x9F\x98\x80", 5) == 5);
    // Truncated trailing UTF-8 sequences must be stripped to their lead byte.
    CHECK(PortMsgClampUtf8("a\xC3", 2) == 1);
    CHECK(PortMsgClampUtf8("a\xE2\x80", 3) == 1);
    CHECK(PortMsgClampUtf8("a\xF0\x9F\x98", 4) == 1);
    CHECK(PortMsgClampUtf8("\xE2\x80", 2) == 0);
    CHECK(PortMsgClampUtf8("", 0) == 0);
}

}  // namespace

int main()
{
    static RwGlobals engine;
    engine.dOpenDevice.fpRenderStateSet = IgnoreRenderState;
    RwEngineInstance = &engine;
    RsGlobal.screenWidth = 400;
    RsGlobal.screenHeight = 240;
    BakeLetters();
    CheckMsgClampUtf8();

    for (int layout = 0; layout < 2; layout++) {
        PortHudLayoutSetMode(layout);
        for (physicalWidth = 400; physicalWidth <= 800; physicalWidth += 400)
            for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
                for (int edge = 0; edge < 2; edge++)
                    CheckLetters(texts[i], edge);
        for (physicalWidth = 400; physicalWidth <= 800; physicalWidth += 400) {
            CheckWidestWord();
            CheckMenuRow();
        }
    }
    CheckOutlineAndMonospace();
    CheckUnicodeUtf8Rendering();

    if (failures)
        return 1;
    printf("PASS font letters\n");
    return 0;
}
