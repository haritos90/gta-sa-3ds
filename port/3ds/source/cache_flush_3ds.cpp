#include "cache_flush_3ds.h"

#include <3ds.h>
#include <stdint.h>

namespace {

#ifdef GTASA_3DS_TEST_HARNESS
volatile int flushMode = PORT_FLUSH_DIRECT;
#endif
// Permanently latched after any failed kernel flush so service IPC takes over safely.
volatile int directFailed = 0;

}  // namespace

bool PortFlushDirectActive()
{
#ifdef GTASA_3DS_TEST_HARNESS
    if (__atomic_load_n(&flushMode, __ATOMIC_RELAXED) != PORT_FLUSH_DIRECT)
        return false;
#endif
    return !envIsHomebrew() && !__atomic_load_n(&directFailed, __ATOMIC_ACQUIRE);
}

void PortFlushDataCache(const void *addr, size_t size, bool forDsp)
{
    if (!addr || !size)
        return;
    if (PortFlushDirectActive()) {
        Result result = svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)(uintptr_t)addr, (u32)size);
        if (R_SUCCEEDED(result))
            return;
        __atomic_store_n(&directFailed, 1, __ATOMIC_RELEASE);
    }
    if (forDsp)
        DSP_FlushDataCache(addr, (u32)size);
    else
        GSPGPU_FlushDataCache(addr, (u32)size);
}

#ifdef GTASA_3DS_TEST_HARNESS
void PortFlushSetMode(int mode)
{
    __atomic_store_n(&flushMode, mode == PORT_FLUSH_SERVICE ? PORT_FLUSH_SERVICE : PORT_FLUSH_DIRECT, __ATOMIC_RELEASE);
}

int PortFlushGetMode()
{
    return __atomic_load_n(&flushMode, __ATOMIC_ACQUIRE);
}
#endif

#ifndef __3DS__
void PortFlushResetHost()
{
#ifdef GTASA_3DS_TEST_HARNESS
    __atomic_store_n(&flushMode, PORT_FLUSH_DIRECT, __ATOMIC_RELEASE);
#endif
    __atomic_store_n(&directFailed, 0, __ATOMIC_RELEASE);
}
#endif
