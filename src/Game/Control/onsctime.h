#pragma once

#include "../Core/dma.h"

// COnscreenTimer's clocks and counters, their text keys and display strings,
// and a countdown's default beeping. Real names unknown: Android has the
// literals
#define NUM_ONSCREEN_TIMERS 1       // real name unknown
#define NUM_ONSCREEN_COUNTERS 4     // real name unknown
#define ONSCREEN_TEXT_KEY_LENGTH 10 // real name unknown
#define ONSCREEN_STRING_LENGTH 42   // real name unknown
#define ONSCREEN_TIMER_BEEP_SECS                                               \
  12 // real name unknown: a countdown beeps under this many seconds left

// COnscreenCounterEntry's CounterDisplayMethod (Android's)
enum {
  COUNTER_DISPLAY_NUMBER,
  COUNTER_DISPLAY_BAR,
  COUNTER_DISPLAY_NUMBER_NUMBER,
};

class COnscreenCounterEntry {
public:
  UInt32 CounterIndex;
  UInt32 CounterIndex2;
  Char CounterTextKey[ONSCREEN_TEXT_KEY_LENGTH];
  UInt16 CounterDisplayMethod;
  char CounterString[ONSCREEN_STRING_LENGTH];
  Bool8 Counter;
  Bool8 bFlashWhenFirstDisplayed;

private:
  uint8 iColour_id;

public:
  void ProcessForDisplayCounter(UInt16 CounterDisplayMethod);
  uint8 GetColourID() { return iColour_id; }
  void SetColourID(uint8 iCol_id);
};

class COnscreenTimerEntry {
public:
  UInt32 ClockIndex;
  Char ClockTextKey[ONSCREEN_TEXT_KEY_LENGTH];
  char ClockString[ONSCREEN_STRING_LENGTH];
  bool Clock;
  bool bCountDown;
  UInt32 SecsToStartBeeping;
  void ProcessForDisplayClock();
  void Process();
};

class COnscreenTimer {
public:
  COnscreenTimerEntry TimerEntry[NUM_ONSCREEN_TIMERS];
  COnscreenCounterEntry CounterEntry[NUM_ONSCREEN_COUNTERS];
  Bool8 ClockOrCountersToDisplay;
  Bool8 FreezeTimers;
  void Init();
  void ProcessForDisplay();
  void Process();
  void AddClock(UInt32 NewClockIndex, Char *pTextKey, bool bCountdown);
  void AddCounter(UInt32 NewCounterIndex, UInt16 DisplayMethod, Char *pTextKey,
                  UInt16 CounterSlot);
  void AddCounterCounter(UInt32 NewCounterIndex1, UInt32 NewCounterIndex2,
                         Char *pTextKey, UInt16 CounterSlot);
  void ClearClock(UInt32 ClockIndex);
  void ClearCounter(UInt32 CounterIndex);
  void SetCounterFlashWhenFirstDisplayed(UInt32 CounterIndex, Bool8 bFlash);
  void SetClockBeepCountdownSecs(UInt32 TimerIndex, UInt32 Secs);
  void SetCounterColourID(UInt32 CounterIndex, uint8 ColourID);
};
