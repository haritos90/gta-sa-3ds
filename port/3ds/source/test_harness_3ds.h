#ifndef GTASA_3DS_TEST_HARNESS_H
#define GTASA_3DS_TEST_HARNESS_H

#include <rwcore.h>

#include "input_3ds.h"

class CRunningScript;

// Control held this many consecutive gameplay frames counts as lasting.
const int PORT_CONTROL_FRAMES = 60;

// Platform helpers in osw_3ds.cpp used by both runtime startup and the test harness.
void PortRequestExit(const char *reason);
void PortResetInputChordState();
void PortDescribeScales(bool startup = false);
CRunningScript *PortScriptedCutsceneScript();

#ifdef GTASA_3DS_TEST_HARNESS
void PortTestHarnessInit();
void PortTestHarnessOnPlayingStart();
void PortTestHarnessTickPlaying();
void PortTestHarnessApplyInput(Port3dsInputState *input, bool *outSkipPress);
// Replace touch keys with scripted touch; returns false when no script controls touch.
bool PortTestHarnessApplyTouch(int *x, int *y, unsigned touchKey, uint32_t *down, uint32_t *held, uint32_t *up);
// True while an input script drives the pad without the stored control map.
bool PortTestHarnessDefaultLayout();
// Log what the pad does at every change while a script drives the stored control map.
void PortTestHarnessLogControls(int set, unsigned buttons, const Port3dsMappedState &mapped);
// Percentage of the C-Stick, which a script can set for its run.
int PortTestHarnessCStickSensitivity(int persisted);
int PortTestHarnessBottomScreenMode(int persisted);
int PortTestHarnessTopHudMode(int persisted);
// True while a script hides the top screen HUD for a shot.
bool PortTestHudHidden();
// True while a text about to be printed on the top screen is left out of a shot.
bool PortTestTextsHidden();
// True while the help box and a script's own drawing are left out of a shot too.
bool PortTestOverlaysHidden();
// Draw the script's cue and its countdown over the finished top screen picture.
void PortTestDrawCue();
bool PortTestHarnessNewGameActive();
bool PortTestHarnessShouldAutoStartNewGame();
bool PortTestControlLogged();
bool PortTestSkipEnabled();
void PortTestHarnessShutdown();
// Count a load of the game and its reads of the system's requests; false when a script asks to close.
void PortTestLoadBegin();
bool PortTestLoadPump();
void PortTestLoadEnd();
// Note that the next read of the system's requests is the one that opens a frame.
void PortTestFrameRead();
// Read the requests outside a load for the script; false once it has closed the game.
bool PortTestPlayPump();
int PortTestSnapFrames();
void PortPostEffectsNoteFilter(RwRGBA col1, RwRGBA col2);
void PortTestDrawIm2DLines();
void PortEtc1Bench();
void PortTestCameraUpdate();
void PortTestTrafficUpdate();
bool PortTestTrafficOff();
#else
static inline void PortTestHarnessInit()
{
    PortDescribeScales(true);
}
static inline void PortTestHarnessOnPlayingStart() {}
static inline void PortTestHarnessTickPlaying() {}
static inline void PortTestHarnessApplyInput(Port3dsInputState *, bool *outSkipPress)
{
    if (outSkipPress)
        *outSkipPress = false;
}
static inline bool PortTestHarnessApplyTouch(int *, int *, unsigned, uint32_t *, uint32_t *, uint32_t *)
{
    return false;
}
static inline bool PortTestHarnessDefaultLayout()
{
    return false;
}
static inline void PortTestHarnessLogControls(int, unsigned, const Port3dsMappedState &) {}
static inline int PortTestHarnessCStickSensitivity(int persisted)
{
    return persisted;
}
static inline int PortTestHarnessBottomScreenMode(int persisted)
{
    return persisted;
}
static inline int PortTestHarnessTopHudMode(int persisted)
{
    return persisted;
}
static inline bool PortTestHudHidden()
{
    return false;
}
static inline bool PortTestTextsHidden()
{
    return false;
}
static inline bool PortTestOverlaysHidden()
{
    return false;
}
static inline bool PortTestHarnessNewGameActive()
{
    return false;
}
static inline bool PortTestHarnessShouldAutoStartNewGame()
{
    return false;
}
static inline bool PortTestControlLogged()
{
    return false;
}
static inline bool PortTestSkipEnabled()
{
    return false;
}
static inline void PortTestHarnessShutdown() {}
static inline void PortTestFrameRead() {}
static inline int PortTestSnapFrames()
{
    return -1;
}
static inline void PortPostEffectsNoteFilter(RwRGBA, RwRGBA) {}
static inline void PortTestDrawIm2DLines() {}
#endif

#endif
