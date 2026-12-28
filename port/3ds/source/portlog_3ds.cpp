#include "../../linux/platform/portlog.h"

#include <stdarg.h>
#include <stdio.h>

// Write port log messages straight to stderr without extra queue threads.
extern "C" void PortLogV(int level, const char *format, va_list args)
{
    (void)level;
    if (!format)
        return;
    vfprintf(stderr, format, args);
}

extern "C" void PortLog(int level, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    PortLogV(level, format, args);
    va_end(args);
}

extern "C" void PortLogDebug(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    PortLogV(PORT_LOG_DEBUG, format, args);
    va_end(args);
}

extern "C" void PortLogInfo(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    PortLogV(PORT_LOG_INFO, format, args);
    va_end(args);
}

extern "C" void PortLogWarn(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    PortLogV(PORT_LOG_WARN, format, args);
    va_end(args);
}

extern "C" void PortLogError(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    PortLogV(PORT_LOG_ERROR, format, args);
    va_end(args);
}

extern "C" void PortLogFlush(void)
{
}

extern "C" int PortLogCrashDrain(unsigned timeoutMs)
{
    (void)timeoutMs;
    return 1;
}

extern "C" void PortLogSetFile(const char *path)
{
    (void)path;
}

extern "C" unsigned long PortLogDropped(void)
{
    return 0;
}
