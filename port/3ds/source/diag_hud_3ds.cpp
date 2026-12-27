#include "diag_hud_3ds.h"

#include <stdio.h>

#ifdef __3DS__
#include "heap_split_3ds.h"
#include "threads_3ds.h"
#endif

namespace {

float ClampDisplayValue(float value)
{
    if (!(value >= 0.0f))
        return 0.0f;
    if (value > 999.9f)
        return 999.9f;
    return value;
}

}  // namespace

void PortDiagHudFormat(const PortDiagHudSnapshot &snapshot, char *out, size_t outSize)
{
    if (!out || outSize == 0)
        return;

    const float fps = ClampDisplayValue(snapshot.fps);
    const float frameMs = ClampDisplayValue(snapshot.frameMs);
    const char *cpuTag = snapshot.cpuOldMode ? "OLD" : "NEW";
    const unsigned int nominalMhz = snapshot.cpuOldMode ? 268u : 804u;
    const bool verified = snapshot.clockStatus == PORT_CPU_CLOCK_VERIFIED && snapshot.classifiedMhz != 0u;
    const unsigned int shownMhz = snapshot.classifiedMhz != 0u ? (unsigned int)snapshot.classifiedMhz : nominalMhz;
    const char *mhzSuffix = verified ? "M" : "M(?)";
    const char coreChar = snapshot.coreOldMode ? 'O' : 'N';
    unsigned int ramMib = snapshot.ramLimitMib;
    if (ramMib == 0u && snapshot.grantedKib > 0u)
        ramMib = (snapshot.grantedKib + 512u) / 1024u;

    if (ramMib > 0u) {
        snprintf(out, outSize, "%.1f FPS %.1fMS %s %u%s %c %uM", (double)fps, (double)frameMs, cpuTag, shownMhz,
                 mhzSuffix, coreChar, ramMib);
    } else {
        snprintf(out, outSize, "%.1f FPS %.1fMS %s %u%s %c ?M", (double)fps, (double)frameMs, cpuTag, shownMhz,
                 mhzSuffix, coreChar);
    }
}

void PortDiagHudFormatLive(float fps, float frameMs, char *out, size_t outSize)
{
    const PortCpuClockInfo &clock = PortCpuClockGetInfo();
    PortDiagHudSnapshot snapshot;
    snapshot.fps = fps;
    snapshot.frameMs = frameMs;
    snapshot.cpuOldMode = clock.oldMode;
    snapshot.measuredMhz = clock.probe.measuredMhz;
    snapshot.classifiedMhz = clock.probe.classifiedMhz;
    snapshot.clockStatus = clock.probe.status;
#ifdef __3DS__
    snapshot.coreOldMode = PortThreadsIsOldCoreMode();
    snapshot.ramLimitMib = PortHeapGrantLimitMib();
    snapshot.grantedKib = PortHeapGrantGrantedKib();
#else
    snapshot.coreOldMode = false;
    snapshot.ramLimitMib = 0u;
    snapshot.grantedKib = 0u;
#endif
    PortDiagHudFormat(snapshot, out, outSize);
}
