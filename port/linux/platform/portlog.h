/* The ports' log (#5733): what the port's code and src/'s port-side code write
   on stderr, written by a thread of its own, so that no game thread (the main
   one, the renderer's, the streaming and audio ones) waits on stderr's write().

   - A call formats its text where it is, with vsnprintf (so the text is exactly
   what fprintf(stderr, ...) wrote), and queues it: fmtlog's queue
   (thirdparty/fmtlog-2.3.0), one per thread that logs, 256 KB each. The log's
   thread takes the lines from them in the order they were logged, across
   threads, and writes them on stderr as they are (no header, no newline added)
   and to the log file (PortLogSetFile). It wakes every 10 ms.
   - A full queue (a flood faster than the thread writes, or a stderr nobody
   reads) drops the line and counts it; the log says "log: N lines dropped" when
   it can write again. Nothing waits.
   - PortLogFlush writes everything logged before it, before it returns:
   psFatalErrorMessage, the quit, the hang and crash reports call it, so that
   nothing is lost and their own text comes after the log's. PortLogCrashDrain
   is for a signal's handler: it waits for the log's thread, with only atomics
   and a sleep.
   - Before the log's thread starts (the first call starts it) and after it
   stops (at exit), a call writes on stderr at once, as before.

   The level is the line's: PortLogError, PortLogWarn and PortLogInfo, all
   written by default; $GTASA_PORT_LOG_LEVEL (error, warn, info, debug, off)
   chooses the lowest written. C and C++98 alike: the game's units are gnu++98,
   and RenderWare's C. docs/linux-port.md#the-log */
#ifndef GTASA_PORT_LOG_H
#define GTASA_PORT_LOG_H

#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__) || defined(__clang__)
#define PORT_LOG_PRINTF(fmtIndex, firstArg)                                    \
  __attribute__((__format__(__printf__, fmtIndex, firstArg)))
#else
#define PORT_LOG_PRINTF(fmtIndex, firstArg)
#endif

enum PortLogLevel {
  PORT_LOG_DEBUG = 0,
  PORT_LOG_INFO = 1,
  PORT_LOG_WARN = 2,
  PORT_LOG_ERROR = 3
};

void PortLog(int level, const char *format, ...) PORT_LOG_PRINTF(2, 3);
void PortLogV(int level, const char *format, va_list args);
void PortLogDebug(const char *format, ...) PORT_LOG_PRINTF(1, 2);
void PortLogInfo(const char *format, ...) PORT_LOG_PRINTF(1, 2);
void PortLogWarn(const char *format, ...) PORT_LOG_PRINTF(1, 2);
void PortLogError(const char *format, ...) PORT_LOG_PRINTF(1, 2);

/* everything logged before this call is written (stderr and the file) when it
   returns; it waits up to 2 s for a log thread that doesn't answer (one that
   crashed while writing) */
void PortLogFlush(void);
/* in a signal's handler: wait up to timeoutMs for the log's thread to have
   written every line queued before the call; only atomics and nanosleep (Sleep
   on Windows). Returns whether it did */
int PortLogCrashDrain(unsigned timeoutMs);
/* the log file: from now on each line goes there too, after the lines logged
   since the start (the first 64 KB, kept in memory until this call); NULL or ""
   closes it and drops those. UserSettings.cpp calls it once sa.ini is read:
   gta_sa.log next to it with [Game] LogFile=1, none with 0 (the default) */
void PortLogSetFile(const char *path);
/* the lines dropped for a full queue since the start */
unsigned long PortLogDropped(void);

#ifdef __cplusplus
}
#endif

#endif
