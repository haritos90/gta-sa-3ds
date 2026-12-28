// The two players' pads (#5954): not PC's. PC read one pad, the first
// player's, and kept one set of pad settings. The PlayStation 2's two-player
// games need a second, so each player has the same set: the pad's bindings
// (the joypad column of Controller Setup's controls), the six inversions,
// Vibration and Stick Sensitivity. The first player's are PC's own, where they
// always were (ControlsManager, CMenuManager's m_PrefsJoy* and
// m_PrefsUseVibration, sa.ini's [Controls] and [Bindings]), with Stick
// Sensitivity's new [Controls] StickSensitivity; the second player's are kept
// here and in sa.ini's [Player2] and [Player2Bindings]. The keyboard and the
// mouse are always the first player's.
//
// Which pad is whose is win/PadDevices.cpp's: every pad is the first
// player's, but the one that starts a two-player game at its pickup, which is
// the second player's until the game ends.
#pragma once

#include "controllerconfig.h"

// Stick Sensitivity: percent, the right stick's deflection (the camera, on
// foot and in a vehicle, and the aim) scaled by it, within the stick's range
#define STICK_SENSITIVITY_LOWEST 50
#define STICK_SENSITIVITY_HIGHEST 200
#define STICK_SENSITIVITY_STEP 10
#define STICK_SENSITIVITY_DEFAULT 100 // PC's: the stick as it is
// the least time between two changes of the first player's control method
#define CONTROL_METHOD_HOLD_MS 500

struct CPlayerPadSettings {
  bool8 InvertLeftX, InvertLeftY, InvertRightX, InvertRightY;
  bool8 InvertLeftAxis, InvertRightAxis;
  bool8 Vibration;
  Int32 StickSensitivity;
};

class CPlayerPads {
public:
  // the second player's settings, and the first player's Stick Sensitivity
  // (the rest of the first player's are PC's own)
  static CPlayerPadSettings PlayerTwo;
  static Int32 PlayerOneStickSensitivity;
  // the second player's bindings, a whole table as ControlsManager's, of which
  // only the joypad column is used (the keys' and the mouse's are always
  // empty)
  static CControllerConfig PlayerTwoBindings[NUM_OF_CONTROLLER_ACTIONS]
                                            [MAX_WAYS_OF_CONTROL];

  // sa.ini's, once the first player's controls are read (LoadSavedControls);
  // a sa.ini without them gets the defaults: PC's joypad bindings
  // (InitDefaultControlConfigJoyPad), nothing inverted, the pad shaking, the
  // stick as it is
  static void Load();
  // into sa.ini, with the menu's settings (CMenuManager::SaveSettings)
  static void Save();
  // Controller Setup's player (0 or 1): with the second chosen, his settings
  // are swapped into the first player's places, where the menu's rows read and
  // change them, and back when the first is chosen again, the menu leaves
  // Controller Setup's pages or closes. The keyboard's and the mouse's
  // bindings are put away meanwhile, and the joypad is the control method
  static void ShowInMenu(Int32 Player);
  static Int32 MenuPlayer() { return ms_MenuPlayer; }
  // whether the menu's screen is one of Controller Setup's, where its player
  // stays chosen (CMenuManager::Process lets it go elsewhere)
  static bool IsControllerScreen(Int32 Screen);
  // the defaults of the player shown (Controller Setup's Restore Defaults)
  static void SetDefaultsOfMenuPlayer();

  // A pad's Stick Sensitivity (CPad 0 the first player's, 1 the second's)
  // applied to its right stick, before CPad::Update takes the state
  static void ScaleRightStick(Int32 PadNum, CControllerState &State);
  // the second player's bindings swapped with ControlsManager's (twice puts
  // them back): his pad's buttons are mapped with his own
  static void SwapBindings();

  // The first player's control method, once a frame after the pads are read
  // (CPad::UpdatePads): the device he used last (CPadGlyphs::PadUsedLast), as
  // Configuration's row did, which is gone (the user's choice): a pad gives the
  // pad's camera and lock-on (CCamera::m_bUseMouse3rdPerson off), a key or the
  // mouse the mouse's camera and free aim. It changes on a real input only
  // (a button, a stick past half, the mouse moved), not while the target or aim
  // button is held (the aim isn't dropped: it changes once it's let go), and
  // not within CONTROL_METHOD_HOLD_MS of the last change, so touching both
  // doesn't flip it back and forth
  static void UpdatePlayerOneControlMethod();

  // the prompts for the second player (#5954): while set, a `~k~~ACTION~`
  // token is his pad's button, from his bindings, drawn in his pad's family
  static bool ms_bPromptsForPlayerTwo;

private:
  static Int32 ms_MenuPlayer;
};
