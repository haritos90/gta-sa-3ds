#ifndef GTASA_3DS_DIAG_HUD_H
#define GTASA_3DS_DIAG_HUD_H

#include <stddef.h>
#include <stdint.h>

#include "cpu_clock_3ds.h"

// Runtime telemetry snapshot formatted for the top-screen diagnostic HUD overlay.
struct PortDiagHudSnapshot {
    float fps;
    float frameMs;
    bool cpuOldMode;
    uint32_t measuredMhz;
    uint32_t classifiedMhz;
    PortCpuClockStatus clockStatus;
    bool coreOldMode;
    unsigned int ramLimitMib;
    unsigned int grantedKib;
};

// Format the compact top-screen diagnostic HUD line using uppercase font-safe glyphs.
void PortDiagHudFormat(const PortDiagHudSnapshot &snapshot, char *out, size_t outSize);

// Collect live runtime CPU, core, and memory grant getters and format the HUD line.
void PortDiagHudFormatLive(float fps, float frameMs, char *out, size_t outSize);

#endif
