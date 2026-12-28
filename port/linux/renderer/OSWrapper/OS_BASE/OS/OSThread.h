// Partial: declarations are added as decompiled units need them.
#pragma once

using OSThreadHandle = void *;

enum OSThreadPriority {
  OSTP_LOW,
  OSTP_NORMAL,
  OSTP_HIGH,
  OSTP_MAX,
};

using OSThreadFunction = unsigned int (*)(void *);

// defined in OS_AND/ANDThread.cpp; this header declaring them is unconfirmed
OSThreadHandle OS_ThreadLaunch(OSThreadFunction function, void *functionData,
                               unsigned int processorAffinity,
                               const char *threadName, int joinable,
                               OSThreadPriority priority);
void OS_ThreadClose(OSThreadHandle thread);
void OS_ThreadWait(OSThreadHandle untilFinished);
// defined in Android/OSWrapperInt.cpp; this header declaring them is
// unconfirmed
void OS_ThreadMakeCurrent();
void OS_ThreadUnmakeCurrent();
void OS_ThreadSetValue(void *value);
// defined in OS_AND/ANDTiming.cpp
void OS_ThreadSleep(int uS);
