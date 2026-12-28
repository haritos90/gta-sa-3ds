// Partial: declarations are added as decompiled units need them.
#pragma once

#include "dma.h"

using u_char = unsigned char;

// GetKeyDown's and the like's use_mode: the DWARF's anonymous enum
// (PS2Keyboard.h:232)
enum {
  KEYBOARD_MODE_STANDARD,
  KEYBOARD_MODE_LEVELS,
  KEYBOARD_MODE_CONTROLLER,
  KEYBOARD_MODE_OVERRIDE,
  KEYBOARD_MODE_VARCONSOLE,
};

class CPCKeyboard {
public:
  uint8 CurrentKeyboardMode;

  static bool8 ms_bDebugOn;

  u_char KeyToAscii(u_char keyboardKey, int shift, int numLock);
  bool8 GetKeyJustDown(uint16 key_code, uint8 use_mode, const char *usage);
  bool8 GetKeyDown(uint16 key_code, uint8 use_mode, const char *usage);
  bool8 GetKeyJustUp(uint16, uint8, char *);
  bool8 GetKeyUp(uint16, uint8, char *);
  u_char GetCurrentKeyPressed(uint8 use_mode);
};

extern CPCKeyboard PS2Keyboard;
