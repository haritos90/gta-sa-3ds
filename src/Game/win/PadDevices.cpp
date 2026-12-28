// What the Windows exes and the Linux and macOS ports share around PC's pad
// devices (#4427, pad1), on SDL2's game controllers
// (port/linux/platform/pads.h): finding the pads again when one is plugged in
// or unplugged, and playing CPad's shake on the pad's motors. Neither is PC's:
// PC finds its pads once, in WinMain, and never plays the shake.
#include "../../../port/linux/platform/pads.h"
#include "../Control/gamelogic.h"
#include "../Core/FileMgr.h"
#include "../Core/Pad.h"
#include "../Core/PlayerPads.h"
#include "../Core/Timer.h"
#include "../Core/controllerconfig.h"
#include "../FrontEnd/Frontend.h"
#include "../skeleton/skeleton.h"
#include "osw.h"
#include "win.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PSDINPUT ((LPDIRECTINPUT8A)PSGLOBAL(pDirectInput))

// ---- hot-plug (#4641; the ports' first, the Windows exes' since pad1) ----

// What WinMain does after diPadInit, for the joypad's bindings: sa.ini's
// (#5664; gta_sa.set's before), as LoadSavedControls reads them. Only the
// JOY_STICK column is taken from the file (the keys and the mouse stay as they
// are now); a file with no joypad binding at all (saved while no pad was
// plugged in) leaves InitDefaultControlConfigJoyPad's defaults.
static void ReloadSavedPadBindings() {
  static CControllerConfig now[NUM_OF_CONTROLLER_ACTIONS][MAX_WAYS_OF_CONTROL];
  memcpy(now, ControlsManager.ConfigurationForAction, sizeof(now));

  bool loaded =
      ReadBindingsFromUserSettings(ControlsManager.ConfigurationForAction) > 0;

  int saved = 0;
  for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
    if (ControlsManager.ConfigurationForAction[action][JOY_STICK]
            .m_uiActionInitiator != NO_JOYBUTTONS)
      saved++;
  }
  if (!loaded || !saved) {
    memcpy(ControlsManager.ConfigurationForAction, now, sizeof(now));
  } else {
    for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
      for (int type = KEYBOARD; type < MAX_WAYS_OF_CONTROL; type++) {
        if (type != JOY_STICK)
          ControlsManager.ConfigurationForAction[action][type] =
              now[action][type];
      }
    }
  }
  PortLogInfo("pads: %s\n", saved && loaded
                                ? "the joypad bindings saved in sa.ini"
                                : "the default joypad bindings");
}

void ReenumeratePads() {
  if (!PSDINPUT)
    return;
  LPDIRECTINPUTDEVICE8A *slots[] = {
      (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(pJoy1Device),
      (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(pJoy2Device)};
  for (int i = 0; i < 2; i++) {
    if (*slots[i]) {
      (*slots[i])->Unacquire();
      (*slots[i])->Release();
      *slots[i] = nullptr;
    }
  }
  nPadsEnumerated = 0;
  diPadInit();
  ReloadSavedPadBindings();

  // nothing held over from a pad that's gone: its buttons as released, its POV
  // centred
  memset(&ControlsManager.m_OldJoyState, 0,
         sizeof(ControlsManager.m_OldJoyState));
  memset(&ControlsManager.m_NewJoyState, 0,
         sizeof(ControlsManager.m_NewJoyState));
  for (int i = 0; i < 4; i++)
    ControlsManager.m_OldJoyState.rgdwPOV[i] =
        ControlsManager.m_NewJoyState.rgdwPOV[i] = 0xffffffff;
  CPad::GetPad(0)->Clear(false, true);
  CPad::GetPad(1)->Clear(false, true);
  PortLogInfo("pads: %d attached\n", (PSGLOBAL(pJoy1Device) != nullptr) +
                                         (PSGLOBAL(pJoy2Device) != nullptr));
}

// ---- the second player's pad (#5954) ----

// Not PC's, which read only the first pad (CapturePad(0)) and gave CPad 1 no
// input at all, so the PlayStation 2's two-player games couldn't be played:
// their pickup (CPickup::Update's PICKUP_2P) waits for a press on CPad 1, and
// the second player's ped (CPlayerPed::GetPadFromPlayer) reads it.
//
// Every pad is the first player's, with the keyboard and the mouse, as on PC.
// Outside a two-player game the pads (the two DirectInput finds, diPadEnum's
// order) are also watched for the second player's start: his Sprint button
// (his bindings' PED_SPRINT, PC's ✕/A by default), which the pickup's text
// asks for. A press of it is a press on CPad 1 for the pickup, and the pad
// that pressed it last is the one the game takes: once a two-player game is
// on, that pad is the second player's, read into CPad 1 with his settings
// (CPlayerPads), and the first player has the other pad, or the keyboard and
// the mouse alone. When the game ends every pad is the first player's again.
// As the PlayStation 2 does (CPad::Update's bPadNotConnected), the second
// player's pad going away during a game pauses it: the menu opens.
namespace {

const Int32 NO_PAD = -1;
const UInt32 START_PRESS_KEPT_MS = 5000; // a press older than this starts none

Int32 ClaimedPad = NO_PAD;    // the second player's, while a game is on
Int32 StartPressPad = NO_PAD; // the pad that pressed his start last
UInt32 StartPressTime;
bool StartButtonWasDown[2];
bool ClaimedPadWasThere;

LPDIRECTINPUTDEVICE8A PadDevice(Int32 Pad) {
  if (Pad == 0)
    return (LPDIRECTINPUTDEVICE8A)PSGLOBAL(pJoy1Device);
  if (Pad == 1)
    return (LPDIRECTINPUTDEVICE8A)PSGLOBAL(pJoy2Device);
  return nullptr;
}

// the pad's state now, as CapturePad reads it
bool ReadPad(Int32 Pad, DIJOYSTATE2 *State) {
  LPDIRECTINPUTDEVICE8A Device = PadDevice(Pad);
  if (!Device)
    return false;
  HRESULT hr = Device->Poll();
  if (FAILED(hr)) {
    hr = Device->Acquire();
    while (hr == DIERR_INPUTLOST)
      hr = Device->Acquire();
    if (SUCCEEDED(hr))
      hr = Device->Poll();
  }
  return SUCCEEDED(hr) &&
         SUCCEEDED(Device->GetDeviceState(sizeof(DIJOYSTATE2), State));
}

// the second player's start: his Sprint button (1 to 16), from his bindings
Int32 StartButton() {
  return (Int32)CPlayerPads::PlayerTwoBindings[PED_SPRINT][JOY_STICK]
      .m_uiActionInitiator;
}

// the sticks and the POV hat into State, as CapturePad does, with Settings'
// inversions
void MapSticks(const DIJOYSTATE2 &Pad, Int32 Device,
               const CPlayerPadSettings &Settings, CControllerState &To) {
  float X1 = Pad.lX * 0.0005f, Y1 = Pad.lY * 0.0005f, X2 = 0.0f, Y2 = 0.0f;
  if (LOWORD(Pad.rgdwPOV[0]) != 0xffff) {
    float Angle = Pad.rgdwPOV[0] * 0.01f * 0.017453292f;
    X1 = sinf(Angle);
    Y1 = -cosf(Angle);
  }
  if (AllValidWinJoys.JoyStickNum[Device].bZRotPresent &&
      AllValidWinJoys.JoyStickNum[Device].bZAxisPresent) {
    X2 = Pad.lZ * 0.0005f;
    Y2 = Pad.lRz * 0.0005f;
  }
  if (fabs(X1) > 0.3f) {
    if (Settings.InvertLeftX)
      X1 = -X1;
    (Settings.InvertLeftAxis ? To.LeftStickY : To.LeftStickX) =
        (Int16)(X1 * PAD_STICK_RANGE);
  }
  if (fabs(Y1) > 0.3f) {
    if (Settings.InvertLeftY)
      Y1 = -Y1;
    (Settings.InvertLeftAxis ? To.LeftStickX : To.LeftStickY) =
        (Int16)(Y1 * PAD_STICK_RANGE);
  }
  if (fabs(X2) > 0.3f) {
    if (Settings.InvertRightX)
      X2 = -X2;
    (Settings.InvertRightAxis ? To.RightStickY : To.RightStickX) =
        (Int16)(X2 * PAD_STICK_RANGE);
  }
  if (fabs(Y2) > 0.3f) {
    if (Settings.InvertRightY)
      Y2 = -Y2;
    (Settings.InvertRightAxis ? To.RightStickX : To.RightStickY) =
        (Int16)(Y2 * PAD_STICK_RANGE);
  }
}

} // namespace

Int32 PlayerOnePad() {
  if (ClaimedPad == NO_PAD)
    return 0;
  // the other pad, if there is one
  Int32 Other = ClaimedPad == 0 ? 1 : 0;
  return PadDevice(Other) ? Other : NO_PAD;
}

Int32 PlayerTwoPad() { return ClaimedPad; }

void CapturePlayerTwoPad() {
  bool Coop = CGameLogic::IsCoopGameGoingOn();
  UInt32 Now = CTimer::GetTimeInMilliseconds();

  if (!Coop) {
    if (ClaimedPad != NO_PAD) {
      PortLogInfo("pads: the two-player game is over: pad %d is the first "
                  "player's again\n",
                  (int)ClaimedPad + 1);
      ClaimedPad = NO_PAD;
      // CapturePad's states are the first pad's again
      ControlsManager.m_bJoyJustInitialised = true;
    }
    // the second player's start, on any pad
    Int32 Button = StartButton();
    for (Int32 Pad = 0; Pad < 2; Pad++) {
      DIJOYSTATE2 State;
      bool Down = Button > NO_JOYBUTTONS && Button <= JOYBUTTON_SIXTEEN &&
                  ReadPad(Pad, &State) &&
                  (State.rgbButtons[Button - 1] & 0x80) != 0;
      if (Down && !StartButtonWasDown[Pad] &&
          !FrontEndMenuManager.m_bMenuActive) {
        StartPressPad = Pad;
        StartPressTime = Now;
        CPad::GetPad(1)->LastTimeTouched = Now;
      }
      StartButtonWasDown[Pad] = Down;
    }
    return;
  }

  if (ClaimedPad == NO_PAD) {
    // the pad that pressed the start, or for a game started otherwise (a
    // script's) the second pad, else the only one
    if (StartPressPad != NO_PAD && PadDevice(StartPressPad) &&
        Now - StartPressTime < START_PRESS_KEPT_MS)
      ClaimedPad = StartPressPad;
    else
      ClaimedPad = PadDevice(1) ? 1 : 0;
    StartPressPad = NO_PAD;
    ClaimedPadWasThere = true;
    ControlsManager.m_bJoyJustInitialised = true;
    if (PlayerOnePad() == NO_PAD)
      PortLogInfo("pads: pad %d is the second player's; the first player has "
                  "the keyboard and the mouse\n",
                  (int)ClaimedPad + 1);
    else
      PortLogInfo("pads: pad %d is the second player's, pad %d the first's\n",
                  (int)ClaimedPad + 1, (int)PlayerOnePad() + 1);
  }

  DIJOYSTATE2 State;
  if (!ReadPad(ClaimedPad, &State)) {
    if (ClaimedPadWasThere && !FrontEndMenuManager.m_bMenuActive) {
      PortLogInfo("pads: the second player's pad went away: the game pauses\n");
      FrontEndMenuManager.m_bWantsToOpenMenu = true;
    }
    ClaimedPadWasThere = false;
    return;
  }
  ClaimedPadWasThere = true;

  // the menu shows the second player's settings in the first player's places
  // while it's open: the game is paused, and the pad drives nothing
  if (FrontEndMenuManager.m_bMenuActive)
    return;
  CControllerState &To = CPad::GetPad(1)->PCTempJoyState;
  MapSticks(State, ClaimedPad, CPlayerPads::PlayerTwo, To);
  ControlsManager.AffectPadTwoFromJoyButtons(State, To);
}

// ---- the shake ----

// PC's CPad keeps the PlayStation 2's shake: StartShake (a car's crash, a gun's
// recoil, an explosion, the lightning, a script's) sets ShakeDur, in
// milliseconds, and ShakeFreq, its strength from 0 to 255, while PC's own
// switch, CMenuManager's m_PrefsUseVibration, is on (StartShake,
// StartShake_Distance and StartShake_Train test it). PC sets it true in
// CMenuManager's constructor and has no menu row for it and doesn't save it
// (the PlayStation 2's controller menu had the row), so it's always on. Nothing
// on PC reads the shake back: a DirectInput pad never shook. Here a new shake
// (a longer one than what's left, or another strength) starts the pad's motors
// for its duration, both at ShakeFreq's strength, and ShakeDur counts down in
// real time, as the PlayStation 2's did a frame at a time, so a StartShake that
// comes while one plays compares with what's left of it. The motors stop when
// it's over, and while the menu is open. CPad 0 shakes the first pad, CPad 1
// the second, as they're read (diPadEnum's order)
// the pad CPad i's shake plays on (#5954): CPad 1's is the second player's
// pad (none outside a two-player game), CPad 0's the first player's
static int ShakeDevice(int i) {
  return i == 1 ? PlayerTwoPad() : PlayerOnePad();
}

void ProcessPadShake() {
  static RwUInt32 lastTime;
  static Int16 left[2]; // ShakeDur after the last count down: one above it is a
                        // new shake
  static UInt8 playing[2]; // the strength the motors were started at, or 0 when
                           // they're still
  RwUInt32 now = RsTimer();
  RwUInt32 elapsed = lastTime ? now - lastTime : 0;
  lastTime = now;
  // the menu open, or Controller Setup's Vibration row turned off while a shake
  // plays: the motors stop
  bool menu = FrontEndMenuManager.m_bMenuActive != 0 ||
              !FrontEndMenuManager.m_PrefsUseVibration;

  for (int i = 0; i < 2; i++) {
    CPad *pad = CPad::GetPad(i);
    // the second player's own Vibration (#5954); the first player's is PC's
    // m_PrefsUseVibration, which StartShake tests
    bool off = i == 1 && !CPlayerPads::PlayerTwo.Vibration;
    if (pad->ShakeDur > 0 && pad->ShakeFreq && !menu && !off) {
      if (pad->ShakeFreq != playing[i] || pad->ShakeDur > left[i]) {
        unsigned short strength = (unsigned short)(pad->ShakeFreq * 257);
        PortPadRumble(ShakeDevice(i), strength, strength,
                      (unsigned)pad->ShakeDur);
        playing[i] = pad->ShakeFreq;
      }
      Int32 remaining = (Int32)pad->ShakeDur - (Int32)elapsed;
      pad->ShakeDur = (Int16)(remaining > 0 ? remaining : 0);
      left[i] = pad->ShakeDur;
      if (pad->ShakeDur > 0)
        continue;
    }
    if (playing[i]) {
      PortPadRumble(ShakeDevice(i), 0, 0, 0);
      playing[i] = 0;
    }
    left[i] = 0;
  }
}
