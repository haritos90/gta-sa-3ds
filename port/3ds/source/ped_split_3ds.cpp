#include "ped_split_3ds.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#ifdef GTASA_3DS_PED_SKIP_RUNTIME

#ifdef GTASA_3DS_PED_SKIP_CHECK
int portPedSkipMode = PORT_PED_SKIP_CHECK;
#else
int portPedSkipMode = PORT_PED_SKIP_ON;
#endif

unsigned portPedSkipMismatches[PORT_PED_SKIP_SITES];

namespace {

const unsigned MAX_LOGGED_MISMATCHES_PER_SITE = 32;
unsigned loggedMismatches[PORT_PED_SKIP_SITES];
PortPedSplitLogFn mismatchSink;

const char *const SKIP_SITE_NAMES[PORT_PED_SKIP_SITES] = {
    "fire", "acq", "pedCol", "killTask", "objCol", "attr", "sexy", "events", "buoy", "taskMgr", "lookAt"
};

const char *const SKIP_MODE_NAMES[3] = {"off", "on", "check"};

}  // namespace

void PortPedSkipSetMode(PortPedSkipMode mode)
{
    if (mode >= PORT_PED_SKIP_OFF && mode <= PORT_PED_SKIP_CHECK)
        portPedSkipMode = mode;
}

PortPedSkipMode PortPedSkipGetMode()
{
    return (PortPedSkipMode)portPedSkipMode;
}

void PortPedSkipSetMismatchSink(PortPedSplitLogFn sink)
{
    mismatchSink = sink;
}

void PortPedSkipMismatch(int site, const char *detail)
{
    if (site < 0 || site >= PORT_PED_SKIP_SITES)
        return;
    portPedSkipMismatches[site]++;
    if (mismatchSink && loggedMismatches[site] < MAX_LOGGED_MISMATCHES_PER_SITE) {
        loggedMismatches[site]++;
        char text[256];
        snprintf(text, sizeof(text), "%s %s", SKIP_SITE_NAMES[site], detail ? detail : "");
        mismatchSink("ped skip mismatch", text);
    }
}

unsigned PortPedSkipTotalMismatches()
{
    unsigned total = 0;
    for (int i = 0; i < PORT_PED_SKIP_SITES; i++)
        total += portPedSkipMismatches[i];
    return total;
}

void PortPedSkipResetMismatches()
{
    memset(portPedSkipMismatches, 0, sizeof(portPedSkipMismatches));
    memset(loggedMismatches, 0, sizeof(loggedMismatches));
}

const char *PortPedSkipModeName(PortPedSkipMode mode)
{
    if (mode >= PORT_PED_SKIP_OFF && mode <= PORT_PED_SKIP_CHECK)
        return SKIP_MODE_NAMES[mode];
    return "?";
}

#endif

#ifdef GTASA_3DS_PED_SPLIT_ACTIVE

bool portPedSplitTimed;
unsigned portPedSkipCalls[PORT_PED_SKIP_SITES];
unsigned portPedSkipHits[PORT_PED_SKIP_SITES];

namespace {

const char *const PART_NAMES[PORT_PED_PART_COUNT] = {
    "ctl",      "buoy",    "procFirst", "phys",     "vel",     "scanVeh", "scanPed",
    "vehCol",   "pedCol",  "objCol",    "acq",      "attr",    "fire",    "sexy",
    "scanRest", "events",  "tasks",     "rel",      "lookAt"
};

#ifndef GTASA_3DS_PED_SKIP_RUNTIME
const char *const SKIP_SITE_NAMES[PORT_PED_SKIP_SITES] = {
    "fire", "acq", "pedCol", "killTask", "objCol", "attr", "sexy", "events", "buoy", "taskMgr", "lookAt"
};
#endif

PortPedSplitTotals sample;
unsigned splitRandom = 0x9E3779B9u;
bool frameTimed;
int currentPart = -1;
unsigned long long since;
unsigned marks;
unsigned long long markCost;
bool calibrated;
unsigned startCalls[PORT_PED_SKIP_SITES];
unsigned startHits[PORT_PED_SKIP_SITES];
unsigned startMismatches[PORT_PED_SKIP_SITES];

unsigned long long Less(unsigned long long ticks, unsigned long long cost)
{
    return ticks > cost ? ticks - cost : 0;
}

void ChargeCurrent(unsigned long long now)
{
    if (currentPart >= 0 && currentPart < PORT_PED_PART_COUNT) {
        sample.partTicks[currentPart] += Less(now - since, markCost);
        marks++;
    }
    since = now;
}

void Calibrate()
{
    const int scopes = 32;
    PortPedSplitTotals kept = sample;
    const unsigned long long start = svcGetSystemTick();
    currentPart = -1;
    portPedSplitTimed = true;
    for (int i = 0; i < scopes; i++)
        PortPedSplitScope scope(PORT_PED_PART_CTL_OTHER);
    markCost = (svcGetSystemTick() - start) / (scopes * 2 + 1);
    portPedSplitTimed = false;
    currentPart = -1;
    sample = kept;
    marks = 0;
    calibrated = true;
}

unsigned long Us(unsigned long long ticks, unsigned frames)
{
    return frames ? (unsigned long)(ticks * 1000000ULL / SYSCLOCK_ARM11 / frames) : 0;
}

}  // namespace

const char *PortPedSplitPartName(int part)
{
    return part >= 0 && part < PORT_PED_PART_COUNT ? PART_NAMES[part] : "?";
}

const char *PortPedSkipSiteName(int site)
{
    return site >= 0 && site < PORT_PED_SKIP_SITES ? SKIP_SITE_NAMES[site] : "?";
}

void PortPedSplitFrameStart(bool allowTiming)
{
    memset(&sample, 0, sizeof(sample));
    // xorshift32 picks one timed frame in four without locking onto periodic scans
    splitRandom ^= splitRandom << 13;
    splitRandom ^= splitRandom >> 17;
    splitRandom ^= splitRandom << 5;
    frameTimed = allowTiming && (splitRandom % PORT_PED_SPLIT_EVERY == 0);
    if (frameTimed && !calibrated)
        Calibrate();
    portPedSplitTimed = frameTimed;
    currentPart = -1;
    marks = 0;
    sample.frames = 1;
    sample.timedFrames = frameTimed ? 1u : 0u;
    for (int i = 0; i < PORT_PED_SKIP_SITES; i++) {
        startCalls[i] = portPedSkipCalls[i];
        startHits[i] = portPedSkipHits[i];
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
        startMismatches[i] = portPedSkipMismatches[i];
#else
        startMismatches[i] = 0;
#endif
    }
}

void PortPedSplitFrameEnd(PortPedSplitTotals *into)
{
    if (portPedSplitTimed && currentPart >= 0) {
        ChargeCurrent(svcGetSystemTick());
        currentPart = -1;
    }
    portPedSplitTimed = false;
    sample.ownTicks = (unsigned long long)marks * markCost;
    for (int i = 0; i < PORT_PED_SKIP_SITES; i++) {
        sample.skipCalls[i] = portPedSkipCalls[i] - startCalls[i];
        sample.skipHits[i] = portPedSkipHits[i] - startHits[i];
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
        sample.skipMismatches[i] = portPedSkipMismatches[i] - startMismatches[i];
#else
        sample.skipMismatches[i] = 0;
#endif
    }
    if (into)
        *into = sample;
}

void PortPedSplitAdd(PortPedSplitTotals *into, const PortPedSplitTotals *from)
{
    into->frames += from->frames;
    into->timedFrames += from->timedFrames;
    into->peds += from->peds;
    into->ownTicks += from->ownTicks;
    for (int i = 0; i < PORT_PED_PART_COUNT; i++)
        into->partTicks[i] += from->partTicks[i];
    for (int i = 0; i < PORT_PED_SKIP_SITES; i++) {
        into->skipCalls[i] += from->skipCalls[i];
        into->skipHits[i] += from->skipHits[i];
        into->skipMismatches[i] += from->skipMismatches[i];
    }
}

void PortPedSplitCountPed()
{
    sample.peds++;
}

int PortPedSplitEnter(int next)
{
    if (!portPedSplitTimed || next < 0 || next >= PORT_PED_PART_COUNT)
        return -1;
    if (currentPart == next)
        return -1;
    const unsigned long long now = svcGetSystemTick();
    if (currentPart < 0) {
        currentPart = next;
        since = now;
        return PORT_PED_PART_COUNT;
    }
    const int previous = currentPart;
    ChargeCurrent(now);
    currentPart = next;
    return previous;
}

void PortPedSplitSwitch(int next)
{
    if (!portPedSplitTimed || next < 0 || next >= PORT_PED_PART_COUNT || currentPart == next)
        return;
    const unsigned long long now = svcGetSystemTick();
    ChargeCurrent(now);
    currentPart = next;
}

void PortPedSplitLeave(int previous)
{
    if (!portPedSplitTimed || previous < 0)
        return;
    if (previous < PORT_PED_PART_COUNT && currentPart == previous)
        return;
    const unsigned long long now = svcGetSystemTick();
    ChargeCurrent(now);
    currentPart = previous < PORT_PED_PART_COUNT ? previous : -1;
}

void PortPedSplitWrite(const PortPedSplitTotals *totals, const char *label, PortPedSplitLogFn report)
{
    if (!totals || !report || !totals->frames)
        return;
    const PortPedSplitTotals &t = *totals;
    unsigned totalCalls = 0;
    unsigned totalMismatches = 0;
    for (int i = 0; i < PORT_PED_SKIP_SITES; i++) {
        totalCalls += t.skipCalls[i];
        totalMismatches += t.skipMismatches[i];
    }
    if (!t.peds && !totalCalls)
        return;

    char detail[600];
    size_t size = sizeof(detail);
    int used = label ? snprintf(detail, size, "label=%s ", label) : 0;
    const unsigned long pedsTenths = (unsigned long)((unsigned long long)t.peds * 10 / t.frames);
    used += snprintf(detail + used, size - used, "n=%u timed=%u peds=%lu.%lu", t.frames, t.timedFrames,
                     pedsTenths / 10, pedsTenths % 10);
    for (int i = 0; i < PORT_PED_PART_COUNT && used > 0 && (size_t)used < size; i++)
        used += snprintf(detail + used, size - used, " %s=%lu", PART_NAMES[i], Us(t.partTicks[i], t.timedFrames));
    if (used > 0 && (size_t)used < size)
        snprintf(detail + used, size - used, " ovh=%lu", Us(t.ownTicks, t.frames));
    report(label ? "ped split snap" : "ped split", detail);

    used = label ? snprintf(detail, size, "label=%s ", label) : 0;
#ifdef GTASA_3DS_PED_SKIP_RUNTIME
    const char *modeName = PortPedSkipModeName(PortPedSkipGetMode());
#else
    const char *modeName = "on";
#endif
    used += snprintf(detail + used, size - used, "mode=%s n=%u mismatches=%u", modeName, t.frames, totalMismatches);
    for (int i = 0; i < PORT_PED_SKIP_SITES && used > 0 && (size_t)used < size; i++)
        used += snprintf(detail + used, size - used, " %s=%u/%u", SKIP_SITE_NAMES[i], t.skipCalls[i], t.skipHits[i]);
    report(label ? "ped skip snap" : "ped skip", detail);
}

#endif
