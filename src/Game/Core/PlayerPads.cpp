// The two players' pads (#5954): PlayerPads.h says what this is. Not PC's.
#include "PlayerPads.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/Menus.h"
#include "../Renderer/PadGlyphs.h"
#include "Camera.h"
#include "Pad.h"
#include "Timer.h"
#include "UserSettings.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <stdio.h>
#include <string.h>
#include <string>

bool ReadRegistryNumber(
    const char *name,
    int32 *value); // osw.cpp's (osw_linux.cpp's): a REG_SZ or a REG_DWORD
LONG WriteRegistryString(const char *name,
                         const char *value); // osw.cpp's (osw_linux.cpp's)

CPlayerPadSettings CPlayerPads::PlayerTwo = {
    false, false, false, false, false, false, true, STICK_SENSITIVITY_DEFAULT};
Int32 CPlayerPads::PlayerOneStickSensitivity = STICK_SENSITIVITY_DEFAULT;
CControllerConfig CPlayerPads::PlayerTwoBindings[NUM_OF_CONTROLLER_ACTIONS]
                                                [MAX_WAYS_OF_CONTROL];
bool CPlayerPads::ms_bPromptsForPlayerTwo;
Int32 CPlayerPads::ms_MenuPlayer;

namespace {

// the first player's control method while the menu shows the second player's
// settings (his are always the joypad's)
Int8 SavedControlMethod;

// sa.ini's names of the second player's settings (UserSettings.cpp's
// NamedKeys): [Player2]'s keys
const char *const PlayerTwoInvertNames[6] = {
    "Player2InvertPadLeftX",    "Player2InvertPadLeftY",
    "Player2InvertPadRightX",   "Player2InvertPadRightY",
    "Player2InvertPadLeftAxis", "Player2InvertPadRightAxis"};

bool8 *InvertOf(CPlayerPadSettings &Settings, int i) {
  bool8 *Fields[6] = {&Settings.InvertLeftX,    &Settings.InvertLeftY,
                      &Settings.InvertRightX,   &Settings.InvertRightY,
                      &Settings.InvertLeftAxis, &Settings.InvertRightAxis};
  return Fields[i];
}

Int32 ReadNumber(const char *Name, Int32 Default, Int32 Lowest, Int32 Highest) {
  int32 Value = Default;
  if (!ReadRegistryNumber(Name, &Value) || Value < Lowest || Value > Highest)
    Value = Default;
  return Value;
}

void WriteNumber(const char *Name, Int32 Value) {
  char Text[16];
  sprintf(Text, "%d", (int)Value);
  WriteRegistryString(Name, Text);
}

// PC's joypad bindings (InitDefaultControlConfigJoyPad, a pad of 16 buttons)
// as a table of their own, the keys' and the mouse's empty
void DefaultPlayerTwoBindings(CControllerConfig (*Table)[MAX_WAYS_OF_CONTROL]) {
  static CControllerConfig Saved[NUM_OF_CONTROLLER_ACTIONS]
                                [MAX_WAYS_OF_CONTROL];
  memcpy(Saved, ControlsManager.ConfigurationForAction, sizeof(Saved));
  bool JustInitialised = ControlsManager.m_bJoyJustInitialised;
  for (int Action = 0; Action < NUM_OF_CONTROLLER_ACTIONS; Action++)
    for (int Way = KEYBOARD; Way < MAX_WAYS_OF_CONTROL; Way++)
      ControlsManager.ClearSettingsAssociatedWithAction(
          (e_ControllerAction)Action, (eControllerType)Way);
  ControlsManager.InitDefaultControlConfigJoyPad(JOYBUTTON_SIXTEEN);
  memcpy(Table, ControlsManager.ConfigurationForAction,
         sizeof(ControlsManager.ConfigurationForAction));
  memcpy(ControlsManager.ConfigurationForAction, Saved, sizeof(Saved));
  ControlsManager.m_bJoyJustInitialised = JustInitialised;
  for (int Action = 0; Action < NUM_OF_CONTROLLER_ACTIONS; Action++)
    for (int Way = KEYBOARD; Way < MAX_WAYS_OF_CONTROL; Way++)
      if (Way != JOY_STICK) {
        Table[Action][Way].m_uiActionInitiator =
            Way == MOUSE ? (UInt32)NO_BUTTON : (UInt32)rsNULL;
        Table[Action][Way].m_uiSetOrder = NO_ORDER_SET;
      }
}

void SwapSettingsWithMenu() {
  CMenuManager &Menu = FrontEndMenuManager;
  CPlayerPadSettings &Two = CPlayerPads::PlayerTwo;
  bool Live[6] = {
      Menu.m_PrefsJoyLeftXInvert,    Menu.m_PrefsJoyLeftYInvert,
      Menu.m_PrefsJoyRightXInvert,   Menu.m_PrefsJoyRightYInvert,
      Menu.m_PrefsJoyLeftAxisInvert, Menu.m_PrefsJoyRightAxisInvert};
  Menu.m_PrefsJoyLeftXInvert = Two.InvertLeftX;
  Menu.m_PrefsJoyLeftYInvert = Two.InvertLeftY;
  Menu.m_PrefsJoyRightXInvert = Two.InvertRightX;
  Menu.m_PrefsJoyRightYInvert = Two.InvertRightY;
  Menu.m_PrefsJoyLeftAxisInvert = Two.InvertLeftAxis;
  Menu.m_PrefsJoyRightAxisInvert = Two.InvertRightAxis;
  for (int i = 0; i < 6; i++)
    *InvertOf(Two, i) = Live[i];
  bool8 Vibration = Menu.m_PrefsUseVibration;
  Menu.m_PrefsUseVibration = Two.Vibration;
  Two.Vibration = Vibration;
  Int32 Sensitivity = CPlayerPads::PlayerOneStickSensitivity;
  CPlayerPads::PlayerOneStickSensitivity = Two.StickSensitivity;
  Two.StickSensitivity = Sensitivity;
  CPlayerPads::SwapBindings();
}

} // namespace

void CPlayerPads::Load() {
  PlayerOneStickSensitivity =
      ReadNumber("StickSensitivity", STICK_SENSITIVITY_DEFAULT,
                 STICK_SENSITIVITY_LOWEST, STICK_SENSITIVITY_HIGHEST);
  for (int i = 0; i < 6; i++)
    *InvertOf(PlayerTwo, i) = ReadNumber(PlayerTwoInvertNames[i], 0, 0, 1) != 0;
  PlayerTwo.Vibration = ReadNumber("Player2Vibration", 1, 0, 1) != 0;
  PlayerTwo.StickSensitivity =
      ReadNumber("Player2StickSensitivity", STICK_SENSITIVITY_DEFAULT,
                 STICK_SENSITIVITY_LOWEST, STICK_SENSITIVITY_HIGHEST);

  DefaultPlayerTwoBindings(PlayerTwoBindings);
  int Read = 0;
  for (int Action = 0; Action < NUM_OF_CONTROLLER_ACTIONS; Action++) {
    std::string Text, Error;
    if (!UserSettingsGet("Player2Bindings", UserSettingsActionNames[Action],
                         &Text))
      continue;
    unsigned Initiator[MAX_WAYS_OF_CONTROL], Order[MAX_WAYS_OF_CONTROL];
    if (!ParseBindings(Text.c_str(), Initiator, Order, &Error)) {
      PortLogInfo("sa.ini: [Player2Bindings] %s=%s: %s; its default is used\n",
                  UserSettingsActionNames[Action], Text.c_str(), Error.c_str());
      continue;
    }
    // the pad's only: a key or a mouse button is the first player's
    PlayerTwoBindings[Action][JOY_STICK].m_uiActionInitiator =
        Initiator[JOY_STICK];
    PlayerTwoBindings[Action][JOY_STICK].m_uiSetOrder =
        Initiator[JOY_STICK] != NO_JOYBUTTONS ? FIRST : NO_ORDER_SET;
    Read++;
  }
  PortLogInfo("pads: the second player's settings (%s bindings)\n",
              Read ? "sa.ini's" : "the default");
}

void CPlayerPads::Save() {
  // the menu's second player's settings are in the first player's places:
  // those are saved by the caller after ShowInMenu(0)
  WriteNumber("StickSensitivity", PlayerOneStickSensitivity);
  for (int i = 0; i < 6; i++)
    WriteNumber(PlayerTwoInvertNames[i], *InvertOf(PlayerTwo, i) ? 1 : 0);
  WriteNumber("Player2Vibration", PlayerTwo.Vibration ? 1 : 0);
  WriteNumber("Player2StickSensitivity", PlayerTwo.StickSensitivity);
  for (int Action = 0; Action < NUM_OF_CONTROLLER_ACTIONS; Action++) {
    unsigned Initiator[MAX_WAYS_OF_CONTROL], Order[MAX_WAYS_OF_CONTROL];
    for (int Way = KEYBOARD; Way < MAX_WAYS_OF_CONTROL; Way++) {
      Initiator[Way] = Way == JOY_STICK
                           ? PlayerTwoBindings[Action][Way].m_uiActionInitiator
                       : Way == MOUSE ? (unsigned)NO_BUTTON
                                      : (unsigned)rsNULL;
      Order[Way] = Way == JOY_STICK && Initiator[Way] != NO_JOYBUTTONS
                       ? (unsigned)FIRST
                       : (unsigned)NO_ORDER_SET;
    }
    UserSettingsSet("Player2Bindings", UserSettingsActionNames[Action],
                    FormatBindings(Initiator, Order));
  }
}

void CPlayerPads::ShowInMenu(Int32 Player) {
  if (Player == ms_MenuPlayer)
    return;
  SwapSettingsWithMenu();
  if (Player == 1) {
    SavedControlMethod = FrontEndMenuManager.m_ControlMethod;
    FrontEndMenuManager.m_ControlMethod = CONTROL_METHOD_JOYPAD;
  } else {
    FrontEndMenuManager.m_ControlMethod = SavedControlMethod;
  }
  ms_MenuPlayer = Player;
}

bool CPlayerPads::IsControllerScreen(Int32 Screen) {
  return Screen == SCR_CONTROLLER_CONFIG_PC || Screen == SCR_REDEFINE_CHOICE ||
         Screen == SCR_CONTROLLER_REDEFINE ||
         Screen == SCR_CONTROLLER_JOYPADSETTINGS ||
         Screen == SCR_DEFAULT_CONTROLS;
}

void CPlayerPads::SetDefaultsOfMenuPlayer() {
  CMenuManager &Menu = FrontEndMenuManager;
  if (ms_MenuPlayer == 1) {
    // the second player's, in the first player's places
    Menu.m_PrefsJoyLeftXInvert = Menu.m_PrefsJoyLeftYInvert = false;
    Menu.m_PrefsJoyRightXInvert = Menu.m_PrefsJoyRightYInvert = false;
    Menu.m_PrefsJoyLeftAxisInvert = Menu.m_PrefsJoyRightAxisInvert = false;
    Menu.m_PrefsUseVibration = true;
    PlayerOneStickSensitivity = STICK_SENSITIVITY_DEFAULT;
    DefaultPlayerTwoBindings(ControlsManager.ConfigurationForAction);
  } else {
    PlayerOneStickSensitivity = STICK_SENSITIVITY_DEFAULT;
  }
}

void CPlayerPads::ScaleRightStick(Int32 PadNum, CControllerState &State) {
  Int32 Sensitivity =
      PadNum == 1 ? PlayerTwo.StickSensitivity : PlayerOneStickSensitivity;
  // the menu shows the second player's: the first player's are in his places
  // (the game is paused meanwhile)
  if (ms_MenuPlayer == 1)
    Sensitivity =
        PadNum == 1 ? PlayerOneStickSensitivity : PlayerTwo.StickSensitivity;
  if (Sensitivity == STICK_SENSITIVITY_DEFAULT)
    return;
  Int16 *Axes[2] = {&State.RightStickX, &State.RightStickY};
  for (Int16 *Axis : Axes) {
    Int32 Value = *Axis * Sensitivity / 100;
    if (Value > (Int32)PAD_STICK_RANGE)
      Value = (Int32)PAD_STICK_RANGE;
    if (Value < -(Int32)PAD_STICK_RANGE)
      Value = -(Int32)PAD_STICK_RANGE;
    *Axis = (Int16)Value;
  }
}

void CPlayerPads::SwapBindings() {
  static CControllerConfig Temp[NUM_OF_CONTROLLER_ACTIONS][MAX_WAYS_OF_CONTROL];
  memcpy(Temp, ControlsManager.ConfigurationForAction, sizeof(Temp));
  memcpy(ControlsManager.ConfigurationForAction, PlayerTwoBindings,
         sizeof(Temp));
  memcpy(PlayerTwoBindings, Temp, sizeof(Temp));
}

void CPlayerPads::UpdatePlayerOneControlMethod() {
  static UInt32 LastChange;
  // the menu shows the second player's settings in the first player's places
  // (his method is the joypad's): left as it is meanwhile
  if (ms_MenuPlayer == 1)
    return;
  CMenuManager &Menu = FrontEndMenuManager;
  Int8 Want = CPadGlyphs::PadUsedLast() ? CONTROL_METHOD_JOYPAD
                                        : CONTROL_METHOD_MOUSE_KEYBOARD;
  if (Want == Menu.m_ControlMethod)
    return;
  UInt32 Now = CTimer::GetCurrentTimeInPauseMode();
  if (LastChange != 0 && Now - LastChange < CONTROL_METHOD_HOLD_MS)
    return;
  // not in the middle of an aim: the lock-on or the free aim it has stays
  // until the target button is let go
  if (!Menu.m_bMenuActive && CPad::GetPad(0)->GetTarget())
    return;
  Menu.m_ControlMethod = Want;
  CCamera::m_bUseMouse3rdPerson = Want == CONTROL_METHOD_MOUSE_KEYBOARD;
  LastChange = Now;
  PortLogInfo("controls: the %s\n", Want == CONTROL_METHOD_JOYPAD
                                        ? "pad's camera and aim"
                                        : "mouse's camera and aim");
}
