#ifndef GTASA_3DS_CPU_CLOCK_H
#define GTASA_3DS_CPU_CLOCK_H

#include <stdint.h>

// Verification outcome of the deterministic ARM11 tight-loop clock probe.
enum PortCpuClockStatus {
    PORT_CPU_CLOCK_UNVERIFIED = 0,
    PORT_CPU_CLOCK_VERIFIED = 1,
    PORT_CPU_CLOCK_MISMATCH = 2
};

// Raw and classified output from a single physical clock probe run.
struct PortCpuClockProbe {
    uint32_t cycles;
    uint64_t ticks;
    uint32_t measuredMhz;
    uint32_t classifiedMhz;
    PortCpuClockStatus status;
};

// Live ARM11 CPU clock mode, PTM service status, and last probe result.
struct PortCpuClockInfo {
    bool oldMode;
    bool isNew3ds;
    bool new3dsKnown;
    bool ptmApplied;
    int32_t ptmInitResult;
    int32_t ptmConfigResult;
    PortCpuClockProbe probe;
};

// Compute rounded MHz from loop cycle count and elapsed 268.11 MHz system ticks.
uint32_t PortCpuClockMeasureMhz(uint32_t cycles, uint64_t ticks);
// Classify measured MHz into 268, 536, 804, or 0 outside known ARM11 bands.
uint32_t PortCpuClockClassifyMhz(uint32_t measuredMhz);
// Evaluate a tight-loop probe against the target clock mode and PTM result.
PortCpuClockProbe PortCpuClockEvaluate(uint32_t cycles, uint64_t ticks, bool targetOld, bool ptmOk);
// Format the CPU clock diagnostic log payload into out.
void PortCpuClockFormatDetail(const PortCpuClockInfo &info, char *out, unsigned size);

// Apply Old 3DS (268 MHz) or New 3DS (804 MHz) clock mode and probe physical MHz.
void PortCpuClockApply(bool oldMode);
// Log the initial boot clock probe and enable logging for runtime mode switches.
void PortCpuClockReport();

// Live runtime getters for active mode, verified MHz, and hardware detection.
bool PortCpuClockIsOldMode();
// Verified physical ARM11 clock in MHz (268 or 804), or 0 if unverified or host.
uint32_t PortCpuClockVerifiedMhz();
uint32_t PortCpuClockMeasuredMhz();
uint32_t PortCpuClockClassifiedMhz();
PortCpuClockStatus PortCpuClockGetStatus();
bool PortCpuClockIsNew3dsHardware();
const PortCpuClockInfo &PortCpuClockGetInfo();

#endif
