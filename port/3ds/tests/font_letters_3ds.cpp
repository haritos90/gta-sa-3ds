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
    float u0;
    float u1;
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

CMenuManager::CMenuManager() {}
CMenuManager::~CMenuManager() {}
void CMenuManager::DrawWindow(const CRect &, char *, uint8, CRGBA, uint8, uint8) {}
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
void CSprite2d::AddToBuffer(const CRect &rect, const CRGBA &, float u0, float, float u1, float, float, float, float,
                            float)
{
    Quad quad = {rect.left, rect.right, u0, u1, fabsf(rect.bottom - rect.top)};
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

bool PortHudFrontendActive() { return frontend; }
bool PortRenderIsBottomPass() { return bottomPass; }
int PortRenderPhysical2DWidth() { return physicalWidth; }
bool PortPixelFontReady() { return true; }
void PortPixelFontSetRenderState() {}
void PortPixelFontUnicodeInit() {}
bool PortPixelFontUnicodeReady() { return false; }
void PortPixelFontUnicodeSetRenderState() {}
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
float DrawMenuRow(float column)
{
    const float MENU_X = 40.0f;
    char label[] = "ROW";
    frontend = false;
    menuText = rowSample;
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

// Return the width of the row's text at a share of the menu's text size.
float MenuRowWidth(float share)
{
    CFont::SetScale(MENU_TEXT_SCALE * HUD_MULT_X * share, HUD_MULT_Y * share);
    return CFont::GetStringWidth(rowSample, true, false);
}

int CountSqueezed()
{
    int squeezed = 0;
    for (size_t i = 0; i < quads.size(); i++)
        squeezed += !WholeLetter(quads[i], 0.0f, (float)physicalWidth / 400.0f);
    return squeezed;
}

// A row takes smaller letters in a narrow column, and squeezed ones only where none fit.
void CheckMenuRow()
{
    const float pixel = 400.0f / (float)physicalWidth;
    DrawMenuRow(300.0f);
    const std::vector<Quad> wide = quads;
    const float normal = MenuRowWidth(1.0f);
    const float smaller = MenuRowWidth(0.95f);
    CHECK(!wide.empty() && CountSqueezed() == 0);
    CHECK(smaller < normal);

    DrawMenuRow(normal);
    CHECK(quads.size() == wide.size());
    for (size_t i = 0; i < quads.size() && i < wide.size(); i++)
        CHECK(quads[i].x0 == wide[i].x0 && quads[i].x1 == wide[i].x1 && quads[i].height == wide[i].height);

    const float columns[] = {normal - pixel, smaller};
    for (int i = 0; i < 2; i++) {
        const float right = DrawMenuRow(columns[i]);
        const int squeezed = CountSqueezed();
        if (squeezed || quads.size() != wide.size() || quads[0].height >= wide[0].height || right > columns[i]) {
            printf("FAIL menu row, %d pixels: a column %.1f of %.1f wide, %d of %d letters squeezed, %.1f wide\n",
                   physicalWidth, columns[i], normal, squeezed, (int)quads.size(), right);
            failures++;
        }
    }

    CFont::SetScale(MENU_TEXT_SCALE * HUD_MULT_X * 0.95f, HUD_MULT_Y * 0.95f);
    CFontDetails condDetails = CFont::GetDetails();
    condDetails.CondensedPixel = 1;
    CFont::SetDetails(condDetails);
    const float condensed = CFont::GetStringWidth(rowSample, true, false);
    CHECK(condensed > 0.0f && condensed < smaller);
    CHECK(DrawMenuRow(smaller - pixel) <= smaller - pixel);
    CHECK(CountSqueezed() == 0);
    CHECK(DrawMenuRow(condensed - pixel) <= condensed - pixel);
    CHECK(CountSqueezed() > 0);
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

    if (failures)
        return 1;
    printf("PASS font letters\n");
    return 0;
}
