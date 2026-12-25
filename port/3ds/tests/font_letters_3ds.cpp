// Host test: the game's font code draws letters 1:1, and equally wide in all five languages
#include "Control/script.h"
#include "Core/FileLoader.h"
#include "Core/FileMgr.h"
#include "FrontEnd/Frontend.h"
#include "FrontEnd/hud.h"
#include "FrontEnd/hud_colour.h"
#include "Renderer/PadGlyphs.h"
#include "Renderer/Sprite.h"
#include "Renderer/Sprite2d.h"
#include "Renderer/font.h"
#include "RwStuff/TxdStore.h"
#include "Text/messages.h"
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
};

std::vector<Quad> quads;
bool frontend;
bool bottomPass;
int physicalWidth = 400;

// Every ASCII letter, a few signs, and accented letters by their code in the text files.
char wordSample[] = "~r~A mmmmmmmmmmmm ~h~stays whole";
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
    Quad quad = {rect.left, rect.right, u0, u1};
    quads.push_back(quad);
}

bool PortHudFrontendActive() { return frontend; }
bool PortRenderIsBottomPass() { return bottomPass; }
int PortRenderPhysical2DWidth() { return physicalWidth; }
bool PortPixelFontReady() { return true; }
void PortPixelFontSetRenderState() {}
void PortPixelFontShutdown() {}

namespace {

RwBool IgnoreRenderState(RwRenderState, void *) { return TRUE; }

bool Near(float value, float expected)
{
    return fabsf(value - expected) < 0.002f;
}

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
            const float texels = (quad.u1 - quad.u0) * (float)PORT_PIXEL_FONT_ATLAS_WIDTH;
            const float x = (quad.x0 - left) * scale;
            if (!Near((quad.x1 - quad.x0) * scale, texels) || !Near(x, floorf(x + 0.5f)))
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

}  // namespace

int main()
{
    static RwGlobals engine;
    engine.dOpenDevice.fpRenderStateSet = IgnoreRenderState;
    RwEngineInstance = &engine;
    RsGlobal.screenWidth = 400;
    RsGlobal.screenHeight = 240;
    BakeLetters();

    for (int layout = 0; layout < 2; layout++) {
        PortHudLayoutSetMode(layout);
        for (physicalWidth = 400; physicalWidth <= 800; physicalWidth += 400)
            for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
                for (int edge = 0; edge < 2; edge++)
                    CheckLetters(texts[i], edge);
        for (physicalWidth = 400; physicalWidth <= 800; physicalWidth += 400)
            CheckWidestWord();
    }

    if (failures)
        return 1;
    printf("PASS font letters\n");
    return 0;
}
