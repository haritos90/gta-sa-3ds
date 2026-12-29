#ifndef GTASA_3DS_SUSPEND_H
#define GTASA_3DS_SUSPEND_H

#include <stdint.h>

// Coordinates HOME Menu and sleep quiescing across port background workers.

#if defined(__3DS__) || defined(GTASA_3DS_SUSPEND_TEST)
void PortSuspendInit();
void PortSuspendShutdown();
void PortSuspendMoveToFront(void);
void PortSuspendPrepareHome();
// Reads the system's requests; false once the game is asked to close.
bool PortSuspendPumpApt();
// Marks a load, which can neither be left half done nor be torn down:
// - on a close request the workers rest, the settings are written and end() leaves the process
void PortSuspendBeginLoad(void (*end)());
void PortSuspendEndLoad();
// Answers HOME, the lid and POWER between two steps of a load; does nothing outside one.
void PortSuspendPumpLoad();
bool PortSuspendOnResumeFrame();
uint32_t PortSuspendResumeGeneration(void);
void PortSuspendOnExit();
bool PortSuspendActive();
bool PortSuspendExiting();
#else
static inline void PortSuspendInit() {}
static inline void PortSuspendShutdown() {}
static inline void PortSuspendMoveToFront(void) {}
static inline void PortSuspendPrepareHome() {}
static inline bool PortSuspendPumpApt() { return true; }
static inline void PortSuspendBeginLoad(void (*)()) {}
static inline void PortSuspendEndLoad() {}
static inline void PortSuspendPumpLoad() {}
static inline bool PortSuspendOnResumeFrame() { return false; }
static inline uint32_t PortSuspendResumeGeneration(void) { return 0; }
static inline void PortSuspendOnExit() {}
static inline bool PortSuspendActive() { return false; }
static inline bool PortSuspendExiting() { return false; }
#endif

// Subsystem suspend and resume hooks called in strict dependency order.
void PortClockSuspend();
void PortClockResume();
void PortAudioSuspend();
void PortAudioResume();
void PortStreamThreadSuspend();
void PortStreamThreadResume();
void PortSmoothFadeSuspend();
void PortSmoothFadeResume();
void PortCdStreamSuspend();
void PortCdStreamResume();
void PortGeoCacheSuspend();
void PortGeoCacheResume();
void PortTexCacheGenerateSuspend(void);
void PortTexCacheGenerateResume(void);
void PortPlayerCacheSuspend();
void PortSettingsSuspend();
void PortUpdateSuspend();
void PortSkinSuspend();
void PortSkinResume();
void PortRenderSuspend(bool isHomeSuspend);
void PortRenderOnResumeFrame();
void PortDiagSuspend();
void PortDiagResume();
void PortGammaSuspend();
void PortGammaOnResumeFrame();

#endif
