#include "cpu_clock_3ds.h"

#include <stdio.h>
#include <string.h>

#ifdef __3DS__
#include "ctru_abi_3ds.h"
#include "diagnostics_3ds.h"
#include "diagnostics_screen_3ds.h"
#endif

namespace {

// Base ARM11 system tick frequency used by svcGetSystemTick on all 3DS models.
const uint64_t ARM11_SYSCLOCK_HZ = 268111856ULL;
// Tight-loop iteration count giving roughly 15 us at 804 MHz and 46 us at 268 MHz.
const uint32_t CPU_PROBE_ITERATIONS = 384u;

PortCpuClockInfo currentInfo;
#ifdef __3DS__
bool reportReady;

void FormatScreenSummary(const PortCpuClockInfo &info, char *out, unsigned size)
{
    const char *hw = !info.new3dsKnown ? "3DS" : info.isNew3ds ? "New 3DS" : "Old 3DS";
    if (info.probe.status == PORT_CPU_CLOCK_VERIFIED) {
        if (info.isNew3ds && info.oldMode)
            snprintf(out, size, "%s, %lu MHz OLD ok", hw, (unsigned long)info.probe.classifiedMhz);
        else
            snprintf(out, size, "%s, %lu MHz verified", hw, (unsigned long)info.probe.classifiedMhz);
    } else if (info.probe.status == PORT_CPU_CLOCK_MISMATCH) {
        snprintf(out, size, "%s, %s got %lu MHz!", hw, info.oldMode ? "OLD" : "NEW",
                 (unsigned long)info.probe.classifiedMhz);
    } else {
        const unsigned long nominal = info.oldMode ? 268UL : 804UL;
        if (info.isNew3ds && info.oldMode)
            snprintf(out, size, "%s, %lu MHz OLD unverified", hw, nominal);
        else
            snprintf(out, size, "%s, %lu MHz unverified", hw, nominal);
    }
}

void EmitReport(const PortCpuClockInfo &info)
{
    char detail[192];
    PortCpuClockFormatDetail(info, detail, sizeof(detail));
    PortDiagEvent("cpu clock", detail);

    char summary[48];
    FormatScreenSummary(info, summary, sizeof(summary));
    PortDiagScreenText(PORT_TEXT_CPU, summary);
}
#endif

}  // namespace

uint32_t PortCpuClockMeasureMhz(uint32_t cycles, uint64_t ticks)
{
    if (cycles == 0u || ticks == 0u)
        return 0u;
    const uint64_t hz = ((uint64_t)cycles * ARM11_SYSCLOCK_HZ) / ticks;
    const uint64_t mhz = (hz + 500000ULL) / 1000000ULL;
    if (mhz > 0xFFFFFFFFULL)
        return 0xFFFFFFFFu;
    return (uint32_t)mhz;
}

uint32_t PortCpuClockClassifyMhz(uint32_t measuredMhz)
{
    if (measuredMhz >= 180u && measuredMhz <= 380u)
        return 268u;
    if (measuredMhz >= 430u && measuredMhz <= 630u)
        return 536u;
    if (measuredMhz >= 650u && measuredMhz <= 980u)
        return 804u;
    return 0u;
}

PortCpuClockProbe PortCpuClockEvaluate(uint32_t cycles, uint64_t ticks, bool targetOld, bool ptmOk)
{
    PortCpuClockProbe probe;
    probe.cycles = cycles;
    probe.ticks = ticks;
    probe.measuredMhz = PortCpuClockMeasureMhz(cycles, ticks);
    probe.classifiedMhz = PortCpuClockClassifyMhz(probe.measuredMhz);
    if (probe.classifiedMhz == 0u) {
        probe.status = PORT_CPU_CLOCK_UNVERIFIED;
        return probe;
    }
    const uint32_t expectedMhz = targetOld ? 268u : 804u;
    if (probe.classifiedMhz != expectedMhz)
        probe.status = PORT_CPU_CLOCK_MISMATCH;
    else if (!ptmOk)
        probe.status = PORT_CPU_CLOCK_UNVERIFIED;
    else
        probe.status = PORT_CPU_CLOCK_VERIFIED;
    return probe;
}

void PortCpuClockFormatDetail(const PortCpuClockInfo &info, char *out, unsigned size)
{
    if (!out || size == 0u)
        return;
    const char *hw = !info.new3dsKnown ? "unknown" : info.isNew3ds ? "new3ds" : "old3ds";
    const char *status = info.probe.status == PORT_CPU_CLOCK_VERIFIED   ? "verified"
                         : info.probe.status == PORT_CPU_CLOCK_MISMATCH ? "mismatch"
                                                                        : "unverified";
    snprintf(out, size,
             "mode=%s hw=%s ptmInit=0x%08lx ptmCpu=0x%08lx cycles=%lu ticks=%llu mhz=%lu class=%lu status=%s",
             info.oldMode ? "old" : "new", hw, (unsigned long)(uint32_t)info.ptmInitResult,
             (unsigned long)(uint32_t)info.ptmConfigResult, (unsigned long)info.probe.cycles,
             (unsigned long long)info.probe.ticks, (unsigned long)info.probe.measuredMhz,
             (unsigned long)info.probe.classifiedMhz, status);
}

void PortCpuClockApply(bool oldMode)
{
    PortCpuClockInfo info;
    memset(&info, 0, sizeof(info));
#ifdef __3DS__
    int new3dsKnown = 0;
    int isNew3ds = 0;
    int32_t ptmInitRes = 0;
    int32_t ptmCfgRes = 0;
    PortCtruConfigureCpuClock(oldMode ? 1 : 0, &new3dsKnown, &isNew3ds, &ptmInitRes, &ptmCfgRes);
    info.new3dsKnown = new3dsKnown != 0;
    info.isNew3ds = isNew3ds != 0;
    info.oldMode = oldMode || (info.new3dsKnown && !info.isNew3ds);
    info.ptmInitResult = ptmInitRes;
    info.ptmConfigResult = ptmCfgRes;
    const bool ptmOk = (info.new3dsKnown && !info.isNew3ds) || (ptmInitRes >= 0 && ptmCfgRes >= 0);
    info.ptmApplied = ptmOk;

    uint32_t cycles = 0u;
    const uint64_t ticks = PortCtruProbeCpuTicks(CPU_PROBE_ITERATIONS, &cycles);
    info.probe = PortCpuClockEvaluate(cycles, ticks, info.oldMode, ptmOk);
    currentInfo = info;
    if (reportReady)
        EmitReport(currentInfo);
#else
    info.oldMode = oldMode;
    info.probe = PortCpuClockEvaluate(0u, 0u, oldMode, false);
    currentInfo = info;
#endif
}

void PortCpuClockReport()
{
#ifdef __3DS__
    reportReady = true;
    EmitReport(currentInfo);
#endif
}

bool PortCpuClockIsOldMode()
{
    return currentInfo.oldMode;
}

uint32_t PortCpuClockVerifiedMhz()
{
    return currentInfo.probe.status == PORT_CPU_CLOCK_VERIFIED ? currentInfo.probe.classifiedMhz : 0u;
}

uint32_t PortCpuClockMeasuredMhz()
{
    return currentInfo.probe.measuredMhz;
}

uint32_t PortCpuClockClassifiedMhz()
{
    return currentInfo.probe.classifiedMhz;
}

PortCpuClockStatus PortCpuClockGetStatus()
{
    return currentInfo.probe.status;
}

bool PortCpuClockIsNew3dsHardware()
{
    return currentInfo.new3dsKnown && currentInfo.isNew3ds;
}

const PortCpuClockInfo &PortCpuClockGetInfo()
{
    return currentInfo;
}
