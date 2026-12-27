#ifndef GTASA_3DS_CACHE_FLUSH_H
#define GTASA_3DS_CACHE_FLUSH_H

#include <stddef.h>

enum PortFlushMode {
    PORT_FLUSH_SERVICE = 0,
    PORT_FLUSH_DIRECT = 1
};

// Flush CPU data cache lines to RAM via direct kernel SVC or GSP/DSP service IPC.
void PortFlushDataCache(const void *addr, size_t size, bool forDsp);
// Return true when direct kernel data-cache flushes are permitted and enabled.
bool PortFlushDirectActive();

#ifdef GTASA_3DS_TEST_HARNESS
void PortFlushSetMode(int mode);
int PortFlushGetMode();
#endif

#ifndef __3DS__
void PortFlushResetHost();
#endif

#endif
