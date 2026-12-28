// The pads' own button glyphs in the prompts (#5634): PadGlyphs.h says what and
// why. Not PC's code.
#include "PadGlyphs.h"

#include <rwcore.h>
#include <stdio.h>
#include <stdlib.h>

#include "../../../port/linux/platform/pads.h"
#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../Core/Pad.h"
#ifndef PLATFORM_3DS
#include "../Core/PlayerPads.h"
#endif
#include "../Maths/Rect.h"
#include "../RwStuff/TxdLoad.h"
#include "../RwStuff/TxdStore.h"
#include "../win/osw.h"
#include "../win/win.h"
#include "sprite2d.h"

namespace {
// each family's texture in models/padbtns.txd (tools/pad-glyphs.py's FAMILIES),
// by PortPadFamily
const char *const familyTextures[PORT_PAD_FAMILIES] = {
    nullptr, "generic", "xbox360", "xboxone", "ps3",
    "ps4",   "ps5",     "switch",  "joycon",
};
const int TEXTURE_COLUMNS =
    8; // a family's texture: 8 x 4 cells of 64 x 64 pixels, 512 x 256
const int TEXTURE_ROWS = 4;

CSprite2d familySprites[PORT_PAD_FAMILIES];
bool loaded;

// the controller diagrams (#5680, tools/pad-glyphs.py's DIAGRAMS): one per kind
// of pad, by family
enum {
  DIAGRAM_PLAYSTATION,
  DIAGRAM_XBOX,
  DIAGRAM_SWITCH,
  DIAGRAM_GENERIC,
  NUM_DIAGRAMS
};
const char *const diagramTextures[NUM_DIAGRAMS] = {
    "diag_playstation", "diag_xbox", "diag_switch", "diag_generic"};
CSprite2d diagramSprites[NUM_DIAGRAMS];
// models/padbtns.txd, read on its own: not in a CTxdStore slot (#5974). A slot
// numbers every texture dictionary after it one higher, and CStreaming::Init2
// marks it loaded, so the flags a save's STREAMING block keeps for each
// dictionary would no longer be PC 1.0's (an old save's on the neighbouring
// dictionary, a new save's shifted for PC's exe and older builds)
RwTexDictionary *glyphsTxd;

bool padPrompts; // a pad was used last, not the keyboard or mouse
// a pad of the first player's was used last, glyphs or not (#5954: the prompts
// name his device by what he used, not by Configuration's control method)
bool padUsedLast;
Int32 lastFamily = PORT_PAD_FAMILY_NONE; // the family of the pad last used

// The family of the first player's pad (#5954): the first pad, but in a
// two-player game the one the second player didn't take (PadDevices.cpp's
// PlayerOnePad), or none when he took the only one and the first player has
// the keyboard and the mouse alone. Outside a two-player game it's the first
// pad's, as it always was
Int32 PlayerOnePadFamily() {
#ifdef PLATFORM_3DS
  return PORT_PAD_FAMILY_NONE;
#else
  Int32 pad = PlayerOnePad();
  return pad >= 0 ? PortPadFamily(pad) : PORT_PAD_FAMILY_NONE;
#endif
}

// the family the glyphs are drawn from: the pad last used, else the first
// player's pad's, else the generic set
Int32 DrawFamily() {
  if (lastFamily != PORT_PAD_FAMILY_NONE)
    return lastFamily;
  Int32 family = PlayerOnePadFamily();
  return family != PORT_PAD_FAMILY_NONE ? family : PORT_PAD_FAMILY_GENERIC;
}

void MakeToken(Int32 Glyph, char *pToken) {
  pToken[0] = '~';
  pToken[1] = (char)(PAD_GLYPH_TOKEN_FIRST + Glyph);
  pToken[2] = '~';
  pToken[3] = 0;
}

// the glyph of a pad's joypad button (1 to 16), or -1 (the first pad's, but
// for the second player's prompts, #5954)
Int32 GlyphOfJoyButton(Int32 JoyButton, Int32 Pad = 0) {
  if (JoyButton == NO_JOYBUTTONS)
    return -1;
  // PortPadButton's first 16 are the glyphs' first 16, in the same order
  Int32 button = PortPadButtonOf(Pad, JoyButton - 1);
  return button == PORT_PAD_BUTTON_NONE ? -1 : button;
}

// The pad the second player's prompts are drawn for (#5954): his, once a
// two-player game is on; before it (the pickup's text, which asks for his
// start on the pad he'll use) the second pad, else the first
Int32 PlayerTwoPromptPad() {
#ifdef PLATFORM_3DS
  return 0;
#else
  if (PlayerTwoPad() >= 0)
    return PlayerTwoPad();
  return PortPadFamily(1) != PORT_PAD_FAMILY_NONE ? 1 : 0;
#endif
}

// The moves that are a pad's sticks rather than its buttons: PC's joypad
// bindings have none for them (the sticks aren't bindable), so their key tokens
// named the keyboard's keys whatever the pad
Int32 StickGlyphOfAction(e_ControllerAction Action) {
  switch (Action) {
  case GO_FORWARD:
  case VEHICLE_STEER_UP: // a plane's or bike's nose down: the left stick
                         // forward
    return PAD_GLYPH_LSTICK_UP;
  case GO_BACK:
  case VEHICLE_STEER_DOWN:
    return PAD_GLYPH_LSTICK_DOWN;
  case GO_LEFT:
  case VEHICLE_STEER_LEFT:
    return PAD_GLYPH_LSTICK_LEFT;
  case GO_RIGHT:
  case VEHICLE_STEER_RIGHT:
    return PAD_GLYPH_LSTICK_RIGHT;
  // the turret (the Rhino's, the fire truck's water cannon) and the
  // first-person look are the right stick's
  case VEHICLE_TURRETLEFT:
  case PED_1RST_PERSON_LOOK_LEFT:
    return PAD_GLYPH_RSTICK_LEFT;
  case VEHICLE_TURRETRIGHT:
  case PED_1RST_PERSON_LOOK_RIGHT:
    return PAD_GLYPH_RSTICK_RIGHT;
  case VEHICLE_TURRETUP:
  case PED_1RST_PERSON_LOOK_UP:
    return PAD_GLYPH_RSTICK_UP;
  case VEHICLE_TURRETDOWN:
  case PED_1RST_PERSON_LOOK_DOWN:
    return PAD_GLYPH_RSTICK_DOWN;
  default:
    return -1;
  }
}

// a pad axis pushed past half its travel this frame (CapturePad's DIJOYSTATE2,
// -JOYSTICK_AXIS_RANGE to +)
bool AxisPushed(LONG Now, LONG Before) {
  const LONG half = JOYSTICK_AXIS_RANGE / 2;
  return (Now > half || Now < -half) && !(Before > half || Before < -half);
}
} // namespace

void CPadGlyphs::Initialise() {
  // Not there: PC's text names, as before (CTxdStore::LoadTxd by name waits for
  // the file forever)
  RwStream *pStream =
      RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, "MODELS\\PADBTNS.TXD");
  if (pStream == nullptr) {
    PortLogInfo("pad glyphs: no models/padbtns.txd (the release's data files "
                "have it): the pads' buttons are "
                "named as PC names them\n");
    return;
  }
  if (RwStreamFindChunk(pStream, rwID_TEXDICTIONARY, nullptr, nullptr))
    glyphsTxd = RwTexDictionaryGtaStreamRead(pStream);
  RwStreamClose(pStream, nullptr);
  if (glyphsTxd == nullptr) {
    PortLogWarn("pad glyphs: models/padbtns.txd couldn't be read: the pads' "
                "buttons are named as PC names them\n");
    return;
  }
  CTxdStore::PushCurrentTxd();
  RwTexDictionarySetCurrent(glyphsTxd);
  loaded = true;
  for (Int32 family = PORT_PAD_FAMILY_GENERIC; family < PORT_PAD_FAMILIES;
       family++) {
    familySprites[family].SetTexture((char *)familyTextures[family]);
    if (familySprites[family].mpTexture == nullptr) {
      PortLogInfo("pad glyphs: models/padbtns.txd has no texture %s\n",
                  familyTextures[family]);
      loaded = false;
    }
  }
  // the diagrams: a padbtns.txd from before #5680 has none, and the Controller
  // page then has no picture
  for (Int32 diagram = 0; diagram < NUM_DIAGRAMS; diagram++)
    diagramSprites[diagram].SetTexture((char *)diagramTextures[diagram]);
  CTxdStore::PopCurrentTxd();
}

void CPadGlyphs::Shutdown() {
  for (Int32 family = 0; family < PORT_PAD_FAMILIES; family++)
    familySprites[family].Delete();
  for (Int32 diagram = 0; diagram < NUM_DIAGRAMS; diagram++)
    diagramSprites[diagram].Delete();
  if (glyphsTxd != nullptr)
    RwTexDictionaryDestroy(glyphsTxd);
  glyphsTxd = nullptr;
  loaded = false;
}

void CPadGlyphs::UpdatePromptDevice() {
#ifdef PLATFORM_3DS
  return;
#else
  const DIJOYSTATE2 &now = ControlsManager.m_NewJoyState;
  const DIJOYSTATE2 &before = ControlsManager.m_OldJoyState;
  bool pad = false;
  for (int button = 0;
       button < (int)(sizeof(now.rgbButtons) / sizeof(now.rgbButtons[0]));
       button++) {
    if ((now.rgbButtons[button] & PAD_DI_BUTTON_DOWN) &&
        !(before.rgbButtons[button] & PAD_DI_BUTTON_DOWN))
      pad = true;
  }
  if (AxisPushed(now.lX, before.lX) || AxisPushed(now.lY, before.lY) ||
      AxisPushed(now.lZ, before.lZ) || AxisPushed(now.lRz, before.lRz) ||
      AxisPushed(now.lRx, before.lRx) || AxisPushed(now.lRy, before.lRy))
    pad = true;
  if (now.rgdwPOV[0] != before.rgdwPOV[0] &&
      (now.rgdwPOV[0] & 0xffff) != 0xffff)
    pad = true;

  bool keyboardMouse = false;
  const Int16 *newKeys = (const Int16 *)&CPad::NewKeyState;
  const Int16 *oldKeys = (const Int16 *)&CPad::OldKeyState;
  for (size_t i = 0; i < sizeof(CKeyboardState) / sizeof(Int16); i++) {
    if (newKeys[i] && !oldKeys[i])
      keyboardMouse = true;
  }
  const CMouseControllerState &mouse = CPad::NewMouseControllerState;
  const CMouseControllerState &mouseBefore = CPad::OldMouseControllerState;
  if ((mouse.m_bLeftButton && !mouseBefore.m_bLeftButton) ||
      (mouse.m_bRightButton && !mouseBefore.m_bRightButton) ||
      (mouse.m_bMiddleButton && !mouseBefore.m_bMiddleButton) ||
      mouse.m_bWheelMovedUp || mouse.m_bWheelMovedDown ||
      mouse.m_bMsFirstXButton || mouse.m_bMsSecondXButton)
    keyboardMouse = true;
  // the mouse moved, by more than a hand resting on it moves it
  if (abs((int)mouse.m_AmountMoved.x) + abs((int)mouse.m_AmountMoved.y) > 3)
    keyboardMouse = true;

  if (pad) {
    padUsedLast = PlayerOnePad() >= 0;
    Int32 family = PlayerOnePadFamily();
    bool prompts = family != PORT_PAD_FAMILY_NONE;
    if (prompts && (!padPrompts || family != lastFamily))
      PortLogInfo("pad glyphs: prompts for the pad (%s)\n",
                  familyTextures[family]);
    if (prompts)
      lastFamily = family;
    padPrompts = prompts;
  } else if (keyboardMouse && padUsedLast && !padPrompts) {
    padUsedLast = false;
  } else if (keyboardMouse && padPrompts) {
    padUsedLast = false;
    PortLogInfo("pad glyphs: prompts for the keyboard and mouse\n");
    padPrompts = false;
  }
#endif
}

bool CPadGlyphs::GetPromptToken(e_ControllerAction Action, char *pToken) {
#ifndef PLATFORM_3DS
  // the second player's (#5954): his pad's button, from his bindings, drawn
  // in his pad's family whatever the first player used last (a token past the
  // glyphs: Draw takes it so)
  if (CPlayerPads::ms_bPromptsForPlayerTwo) {
    Int32 pad = PlayerTwoPromptPad();
    if (!loaded || PortPadFamily(pad) == PORT_PAD_FAMILY_NONE)
      return false;
    Int32 glyph = GlyphOfJoyButton(
        CPlayerPads::PlayerTwoBindings[Action][JOY_STICK].m_uiActionInitiator,
        pad);
    if (glyph < 0)
      glyph = StickGlyphOfAction(Action);
    if (glyph < 0)
      return false;
    MakeToken(glyph + NUM_PAD_GLYPHS, pToken);
    return true;
  }
#endif
  // the first player's pad (#5954: in a two-player game the one he kept, or
  // none, and then his prompts are the keys' and the mouse's)
  if (!loaded || !padPrompts || PlayerOnePadFamily() == PORT_PAD_FAMILY_NONE)
    return false;
  Int32 glyph =
      GlyphOfJoyButton(ControlsManager.ConfigurationForAction[Action][JOY_STICK]
                           .m_uiActionInitiator,
#ifdef PLATFORM_3DS
                       0);
#else
                       PlayerOnePad());
#endif
  if (glyph < 0)
    glyph = StickGlyphOfAction(Action);
  if (glyph < 0)
    return false;
  MakeToken(glyph, pToken);
  return true;
}

bool CPadGlyphs::GetJoyButtonToken(Int32 JoyButton, char *pToken) {
  if (!loaded)
    return false;
  Int32 glyph = GlyphOfJoyButton(JoyButton);
  if (glyph < 0)
    return false;
  MakeToken(glyph, pToken);
  return true;
}

bool CPadGlyphs::PadUsedLast() {
#ifdef PLATFORM_3DS
  return padUsedLast;
#else
  return padUsedLast && PlayerOnePad() >= 0;
#endif
}

bool CPadGlyphs::PadPromptsActive() {
  return loaded && padPrompts && PlayerOnePadFamily() != PORT_PAD_FAMILY_NONE;
}

void CPadGlyphs::GetGlyphToken(Int32 Glyph, char *pToken) {
  MakeToken(Glyph, pToken);
}

Int32 CPadGlyphs::GlyphOfToken(UInt8 Character) {
  // the second player's glyphs follow the first player's (#5954)
  if (!loaded || Character < PAD_GLYPH_TOKEN_FIRST ||
      Character >= PAD_GLYPH_TOKEN_FIRST + 2 * NUM_PAD_GLYPHS)
    return -1;
  return Character - PAD_GLYPH_TOKEN_FIRST;
}

float CPadGlyphs::Width(float ScaleY) {
  const float PAD_GLYPH_SIZE =
      17.0f; // CFont's BUTTON_SPRITE_BOTTOM - BUTTON_SPRITE_TOP
  // narrowed by the x scale over the y scale (HUD Scale scales both alike), so
  // square on the screen
  return ScaleY * PAD_GLYPH_SIZE * CSprite2d::ms_fScreenYScale /
         CSprite2d::ms_fScreenXScale;
}

void CPadGlyphs::Draw(Int32 Glyph, const CRect &Rect, UInt8 Alpha) {
  Int32 family = DrawFamily();
  // a second player's glyph (#5954): his pad's family
  if (Glyph >= NUM_PAD_GLYPHS && Glyph < 2 * NUM_PAD_GLYPHS) {
    Glyph -= NUM_PAD_GLYPHS;
    Int32 two = PortPadFamily(PlayerTwoPromptPad());
    family = two != PORT_PAD_FAMILY_NONE ? two : PORT_PAD_FAMILY_GENERIC;
  }
  CSprite2d &sprite = familySprites[family];
  if (!loaded || sprite.mpTexture == nullptr || Glyph < 0 ||
      Glyph >= NUM_PAD_GLYPHS)
    return;
  // the text drawn so far first, so that it doesn't land over the glyph (it's
  // buffered, the glyph isn't)
  CSprite2d::RenderVertexBuffer();
  float u0 = (float)(Glyph % TEXTURE_COLUMNS) / TEXTURE_COLUMNS;
  float v0 = (float)(Glyph / TEXTURE_COLUMNS) / TEXTURE_ROWS;
  float u1 = u0 + 1.0f / TEXTURE_COLUMNS;
  float v1 = v0 + 1.0f / TEXTURE_ROWS;
  // the texture's mips, so that the menus' small text gets a clean glyph too
  RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEARMIPLINEAR);
  sprite.Draw(Rect, CRGBA(255, 255, 255, Alpha), u0, v0, u1, v0, u0, v1, u1,
              v1);
  RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
}

bool CPadGlyphs::DrawDiagram(const CRect &Rect, UInt8 Alpha) {
  Int32 diagram;
  switch (DrawFamily()) {
  case PORT_PAD_FAMILY_PS3:
  case PORT_PAD_FAMILY_PS4:
  case PORT_PAD_FAMILY_PS5:
    diagram = DIAGRAM_PLAYSTATION;
    break;
  case PORT_PAD_FAMILY_XBOX360:
  case PORT_PAD_FAMILY_XBOXONE:
    diagram = DIAGRAM_XBOX;
    break;
  case PORT_PAD_FAMILY_SWITCH:
  case PORT_PAD_FAMILY_JOYCON:
    diagram = DIAGRAM_SWITCH;
    break;
  default:
    diagram = DIAGRAM_GENERIC;
    break;
  }
  CSprite2d &sprite = diagramSprites[diagram];
  if (!loaded || sprite.mpTexture == nullptr)
    return false;
  CSprite2d::RenderVertexBuffer();
  RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEARMIPLINEAR);
  sprite.Draw(Rect, CRGBA(255, 255, 255, Alpha));
  RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void *)rwFILTERLINEAR);
  return true;
}

Int32 CPadGlyphs::JoyButtonOfGlyph(Int32 Glyph) {
  for (Int32 joy = JOYBUTTON_ONE; joy <= JOYBUTTON_SIXTEEN; joy++) {
    if (GlyphOfJoyButton(joy) == Glyph)
      return joy;
  }
  // no game controller: pads_sdl2.cpp's table, JOY1 to JOY16 (B, A, X, Y, the
  // triggers, the shoulders, Back, the sticks pressed, Start, the d-pad up,
  // right, down and left)
  static const Int32 Defaults[] = {
      PAD_GLYPH_FACE_B,       PAD_GLYPH_FACE_A,       PAD_GLYPH_FACE_X,
      PAD_GLYPH_FACE_Y,       PAD_GLYPH_LTRIGGER,     PAD_GLYPH_RTRIGGER,
      PAD_GLYPH_LSHOULDER,    PAD_GLYPH_RSHOULDER,    PAD_GLYPH_BACK,
      PAD_GLYPH_LSTICK_PRESS, PAD_GLYPH_RSTICK_PRESS, PAD_GLYPH_START,
      PAD_GLYPH_DPAD_UP,      PAD_GLYPH_DPAD_RIGHT,   PAD_GLYPH_DPAD_DOWN,
      PAD_GLYPH_DPAD_LEFT};
  if (PortPadFamily(0) == PORT_PAD_FAMILY_NONE) {
    for (Int32 i = 0; i < 16; i++) {
      if (Defaults[i] == Glyph)
        return JOYBUTTON_ONE + i;
    }
  }
  return NO_JOYBUTTONS;
}
