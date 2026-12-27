#ifndef GTASA_3DS_PED_SPLIT_H
#define GTASA_3DS_PED_SPLIT_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Runtime mode for pedestrian and event-scan skip optimizations in test builds:
// - off: run the full stock path at every skip site
// - on: take the fast skip path when its precondition holds
// - check: verify every skip against the stock path and log any difference
enum PortPedSkipMode {
    PORT_PED_SKIP_OFF = 0,
    PORT_PED_SKIP_ON = 1,
    PORT_PED_SKIP_CHECK = 2
};

// Individual skip sites tracked for hit-rate reporting and comparison verification.
enum PortPedSkipSite {
    // CNearbyFireScanner::ScanForNearbyFires when no active fires exist
    PORT_PED_SKIP_FIRE,
    // CPedAcquaintanceScanner::FindClosestAcquaintance precomputed mask test
    PORT_PED_SKIP_ACQUAINTANCE,
    // CPedPotentialCollisionScanner distance pre-test before dot and sphere edge check
    PORT_PED_SKIP_PED_COLL,
    // CEventScanner::ScanForEvents guard before FindTaskByType(TASK_COMPLEX_KILL_PED_ON_FOOT)
    PORT_PED_SKIP_KILL_TASK,
    // CObjectPotentialCollisionScanner empty repeat-sector pre-check
    PORT_PED_SKIP_OBJ_COLL,
    // CAttractorScanner per-sector building ped-attractor bitset skip
    PORT_PED_SKIP_ATTRACTOR,
    // CSexyPedScanner fast exit when no nearby civilian female ped exists
    PORT_PED_SKIP_SEXY_PED,
    // CEventHandler::HandleEvents idle fast return
    PORT_PED_SKIP_HANDLE_EVENTS,
    // CPed::ProcessBuoyancy dry-land sector ceiling fast skip
    PORT_PED_SKIP_BUOYANCY,
    // CTaskManager::ManageTasks cached simplest task and empty secondary loop skip
    PORT_PED_SKIP_TASK_MGR,
    // CPedIntelligence::LookAtInterestingEntities empty interesting-entity fast exit
    PORT_PED_SKIP_LOOK_AT,
    PORT_PED_SKIP_SITES
};

// Exclusive timing parts splitting ctlPed, pedScan, and pedAi by function:
// - skip counts are kept on every frame
// - parts are timed in one timed frame of PORT_PED_SPLIT_EVERY, picked at random
enum PortPedSplitPart {
    // CPed::ProcessControl outside the named sub-parts below
    PORT_PED_PART_CTL_OTHER,
    // CPed::ProcessBuoyancy
    PORT_PED_PART_BUOYANCY,
    // CPedIntelligence::ProcessFirst
    PORT_PED_PART_PROC_FIRST,
    // CPhysical::ProcessControl or CPhysical::SkipPhysics
    PORT_PED_PART_PHYSICS,
    // CalculateNewVelocity, UpdatePosition, SetMoveAnim
    PORT_PED_PART_VELOCITY,
    // CVehicleScanner::ScanForVehiclesInRange
    PORT_PED_PART_SCAN_VEH,
    // CPedScanner::ScanForPedsInRange
    PORT_PED_PART_SCAN_PED,
    // CVehiclePotentialCollisionScanner::ScanForVehiclePotentialCollisionEvents
    PORT_PED_PART_SCAN_VEH_COL,
    // CPedPotentialCollisionScanner::ScanForPedPotentialCollisionEvents
    PORT_PED_PART_SCAN_PED_COL,
    // CObjectPotentialCollisionScanner::ScanForObjectPotentialCollisionEvents
    PORT_PED_PART_SCAN_OBJ_COL,
    // CPedAcquaintanceScanner::ScanForPedAcquaintanceEvents
    PORT_PED_PART_SCAN_ACQ,
    // CAttractorScanner::ScanForAttractorsInRange
    PORT_PED_PART_SCAN_ATTR,
    // CNearbyFireScanner::ScanForNearbyFires
    PORT_PED_PART_SCAN_FIRE,
    // CSexyPedScanner::ScanForSexyPedEvents
    PORT_PED_PART_SCAN_SEXY,
    // Remainder of CEventScanner::ScanForEvents (mental state, in-air, fire, kill task, escalator)
    PORT_PED_PART_SCAN_REST,
    // CEventHandler::HandleEvents
    PORT_PED_PART_HANDLE_EVENTS,
    // CTaskManager::ManageTasks
    PORT_PED_PART_MANAGE_TASKS,
    // CPlayerRelationshipRecorder::RecordRelationshipWithPlayer
    PORT_PED_PART_REL_REC,
    // CPedIntelligence::LookAtInterestingEntities
    PORT_PED_PART_LOOK_AT,
    PORT_PED_PART_COUNT
};

const unsigned PORT_PED_SPLIT_EVERY = 4;

// World sector grid dimensions matching CWorld (120 x 120 sectors of 50 m).
const int PORT_PED_SECTORS_X = 120;
const int PORT_PED_SECTORS_Y = 120;
const int PORT_PED_SECTOR_COUNT = PORT_PED_SECTORS_X * PORT_PED_SECTORS_Y;
const int PORT_PED_SECTOR_WORDS = (PORT_PED_SECTOR_COUNT + 31) / 32;

// Sentinel heights for the per-sector water ceiling grid.
const int16_t PORT_PED_WATER_NO_CELL = -32768;
const int16_t PORT_PED_WATER_UNBOUNDED = 32767;

// Build combined ped-type acquaintance bitmask before scanning nearby peds.
static inline uint32_t PortPedAcqBuildMask(const uint32_t acq[5], int exclusiveType, uint32_t copFlag)
{
    if (exclusiveType == -1)
        return acq[0] | acq[1] | acq[2] | acq[3] | acq[4] | copFlag;
    if (exclusiveType >= 0 && exclusiveType < 5)
        return acq[exclusiveType];
    return 0u;
}

// Fast check whether another ped type can match the precomputed mask or riots.
static inline bool PortPedAcqMayMatch(uint32_t activeMask, uint32_t otherPedFlag, bool laRiotsActive)
{
    return (activeMask & otherPedFlag) != 0u || laRiotsActive;
}

// Distance pre-test matching CPedPotentialCollisionScanner's strict comparison (false on NaN).
static inline bool PortPedCollWithinBest(float distSqr, float bestDistSqr)
{
    return distSqr < bestDistSqr;
}

// Lazy per-sector bitset tracking whether any building in a sector has an active ped-attractor effect.
struct PortSectorAttractorMap {
    uint32_t valid[PORT_PED_SECTOR_WORDS];
    uint32_t hasAttractor[PORT_PED_SECTOR_WORDS];

    void ClearAll()
    {
        memset(valid, 0, sizeof(valid));
        memset(hasAttractor, 0, sizeof(hasAttractor));
    }

    void InvalidateSector(int x, int y)
    {
        if (x < 0 || x >= PORT_PED_SECTORS_X || y < 0 || y >= PORT_PED_SECTORS_Y)
            return;
        const int idx = y * PORT_PED_SECTORS_X + x;
        valid[idx >> 5] &= ~(1u << (idx & 31));
    }

    bool IsValid(int x, int y) const
    {
        if (x < 0 || x >= PORT_PED_SECTORS_X || y < 0 || y >= PORT_PED_SECTORS_Y)
            return false;
        const int idx = y * PORT_PED_SECTORS_X + x;
        return (valid[idx >> 5] & (1u << (idx & 31))) != 0u;
    }

    bool HasAttractor(int x, int y) const
    {
        if (x < 0 || x >= PORT_PED_SECTORS_X || y < 0 || y >= PORT_PED_SECTORS_Y)
            return true;
        const int idx = y * PORT_PED_SECTORS_X + x;
        return (hasAttractor[idx >> 5] & (1u << (idx & 31))) != 0u;
    }

    void SetSector(int x, int y, bool has)
    {
        if (x < 0 || x >= PORT_PED_SECTORS_X || y < 0 || y >= PORT_PED_SECTORS_Y)
            return;
        const int idx = y * PORT_PED_SECTORS_X + x;
        const uint32_t bit = 1u << (idx & 31);
        valid[idx >> 5] |= bit;
        if (has)
            hasAttractor[idx >> 5] |= bit;
        else
            hasAttractor[idx >> 5] &= ~bit;
    }
};

// Idle predicate for CEventHandler::HandleEvents when no event or response state is active.
static inline bool PortPedEventsIdle(int queuedEvents, bool hasEventResponseTask, bool hasPendingResponseTask,
                                     bool hasStoredEvent, bool hasAbortedTask, bool hasActiveEvent,
                                     bool hasPassiveEvent)
{
    return queuedEvents == 0 && !hasEventResponseTask && !hasPendingResponseTask && !hasStoredEvent &&
           !hasAbortedTask && !hasActiveEvent && !hasPassiveEvent;
}

// Compute conservative integer Z ceiling above which a ped cannot touch a water polygon at |wavyness| <= 1.
static inline int16_t PortPedComputeWaterCeiling(float maxZ, float maxBigWave, float maxSmallWave)
{
    const float absBig = fabsf(maxBigWave);
    const float absSmall = fabsf(maxSmallWave);
    // Max wave offset (2.0 * big + 1.5 * small) plus 1.0 m ped foot offset and 1.0 m safety margin.
    const float top = maxZ + (2.0f * absBig + 1.5f * absSmall) + 2.0f;
    if (!(top <= 32766.0f))
        return PORT_PED_WATER_UNBOUNDED;
    if (top < -32767.0f)
        return -32767;
    return (int16_t)ceilf(top);
}

// Conservative dry-land predicate for CPed::ProcessBuoyancy inside world bounds [-3000, 3000).
static inline bool PortPedIsDryForBuoyancy(float x, float y, float z, float wavyness, bool inWater,
                                           bool forceFullCheck, bool hasSwimTask, int16_t cellCeiling)
{
    if (inWater || forceFullCheck || hasSwimTask)
        return false;
    if (!(x >= -3000.0f && x < 3000.0f && y >= -3000.0f && y < 3000.0f))
        return false;
    if (cellCeiling == PORT_PED_WATER_NO_CELL)
        return true;
    if (cellCeiling == PORT_PED_WATER_UNBOUNDED)
        return false;
    if (!(wavyness >= -1.0f && wavyness <= 1.0f))
        return false;
    return z > (float)cellCeiling;
}

// Maintain and verify the 6-bit active secondary task mask in CTaskManager.
static inline uint8_t PortPedSecondaryUpdateMask(uint8_t mask, int slot, bool present)
{
    if (slot < 0 || slot >= 6)
        return mask;
    const uint8_t bit = (uint8_t)(1u << slot);
    return present ? (uint8_t)(mask | bit) : (uint8_t)(mask & ~bit);
}

static inline uint8_t PortPedSecondaryComputeMask(const void *const *slots, int count)
{
    uint8_t mask = 0;
    for (int i = 0; i < count && i < 6; i++)
        if (slots[i] != NULL)
            mask = (uint8_t)(mask | (1u << i));
    return mask;
}

// Snapshot compared by verification mode to prove a skip leaves simulation state identical.
struct PortPedSkipCheckSnapshot {
    int eventCount;
    int eventTypes[16];
    int timerStart;
    int timerDuration;
    uint8_t timerActive;
    uint8_t timerStopped;
    unsigned int flags;
    const void *entity;
    unsigned int randSeed;
};

static inline bool PortPedSkipSnapshotsEqual(const PortPedSkipCheckSnapshot &a, const PortPedSkipCheckSnapshot &b)
{
    if (a.eventCount != b.eventCount || a.timerStart != b.timerStart || a.timerDuration != b.timerDuration ||
        a.timerActive != b.timerActive || a.timerStopped != b.timerStopped || a.flags != b.flags ||
        a.entity != b.entity || a.randSeed != b.randSeed)
        return false;
    const int n = a.eventCount < 16 ? a.eventCount : 16;
    for (int i = 0; i < n; i++)
        if (a.eventTypes[i] != b.eventTypes[i])
            return false;
    return true;
}

// Building attractor sector cache invalidation hooks defined in PedIntelligence.cpp.
#ifdef PLATFORM_3DS
void PortAttractorSectorInvalidate(int x, int y);
void PortAttractorSectorInvalidateAll();
#endif

struct PortPedSplitTotals {
    unsigned frames;
    unsigned timedFrames;
    unsigned peds;
    unsigned long long ownTicks;
    // Ticks of timed frames, less the calibrated cost of taking them
    unsigned long long partTicks[PORT_PED_PART_COUNT];
    // Counts across every frame
    unsigned skipCalls[PORT_PED_SKIP_SITES];
    unsigned skipHits[PORT_PED_SKIP_SITES];
    unsigned skipMismatches[PORT_PED_SKIP_SITES];
};

typedef void (*PortPedSplitLogFn)(const char *event, const char *detail);

#if (defined(GTASA_3DS_COUNTERS) && defined(GTASA_3DS_UPDATE_STAGES)) || defined(GTASA_3DS_FRAME_ACCOUNTS) ||          \
    defined(GTASA_3DS_PED_SPLIT)
#define GTASA_3DS_PED_SPLIT_ACTIVE 1
#endif

#if defined(GTASA_3DS_TEST_HARNESS) || defined(GTASA_3DS_PED_SKIP_CHECK)
#define GTASA_3DS_PED_SKIP_RUNTIME 1
#endif

#ifdef GTASA_3DS_PED_SKIP_RUNTIME

extern int portPedSkipMode;
extern unsigned portPedSkipMismatches[PORT_PED_SKIP_SITES];

static inline bool PortPedSkipEnabled()
{
    return portPedSkipMode != PORT_PED_SKIP_OFF;
}

static inline bool PortPedSkipCheck()
{
    return portPedSkipMode == PORT_PED_SKIP_CHECK;
}

void PortPedSkipSetMode(PortPedSkipMode mode);
PortPedSkipMode PortPedSkipGetMode();
void PortPedSkipSetMismatchSink(PortPedSplitLogFn sink);
void PortPedSkipMismatch(int site, const char *detail);
unsigned PortPedSkipTotalMismatches();
void PortPedSkipResetMismatches();
const char *PortPedSkipModeName(PortPedSkipMode mode);

#else

static inline bool PortPedSkipEnabled()
{
    return true;
}

static inline bool PortPedSkipCheck()
{
    return false;
}

static inline void PortPedSkipSetMode(PortPedSkipMode) {}
static inline PortPedSkipMode PortPedSkipGetMode() { return PORT_PED_SKIP_ON; }
static inline void PortPedSkipSetMismatchSink(PortPedSplitLogFn) {}
static inline void PortPedSkipMismatch(int, const char *) {}
static inline unsigned PortPedSkipTotalMismatches() { return 0; }
static inline void PortPedSkipResetMismatches() {}

#endif

#ifdef GTASA_3DS_PED_SPLIT_ACTIVE

extern bool portPedSplitTimed;
extern unsigned portPedSkipCalls[PORT_PED_SKIP_SITES];
extern unsigned portPedSkipHits[PORT_PED_SKIP_SITES];

void PortPedSplitFrameStart(bool allowTiming);
void PortPedSplitFrameEnd(PortPedSplitTotals *into);
void PortPedSplitAdd(PortPedSplitTotals *into, const PortPedSplitTotals *from);
void PortPedSplitWrite(const PortPedSplitTotals *totals, const char *label, PortPedSplitLogFn report);
const char *PortPedSplitPartName(int part);
const char *PortPedSkipSiteName(int site);
void PortPedSplitCountPed();
// Returns -1 when untimed, PORT_PED_PART_COUNT for outermost scope, or previous part index.
int PortPedSplitEnter(int part);
void PortPedSplitSwitch(int next);
void PortPedSplitLeave(int previous);

class PortPedSplitScope {
public:
    explicit PortPedSplitScope(int part) : previous(portPedSplitTimed ? PortPedSplitEnter(part) : -1) {}
    void Go(int next)
    {
        if (previous >= 0)
            PortPedSplitSwitch(next);
    }
    ~PortPedSplitScope()
    {
        if (previous >= 0)
            PortPedSplitLeave(previous);
    }

private:
    int previous;
    PortPedSplitScope(const PortPedSplitScope &);
    PortPedSplitScope &operator=(const PortPedSplitScope &);
};

#define PORT_PED_SPLIT_PED()                                                                                           \
    PortPedSplitCountPed();                                                                                            \
    PortPedSplitScope portPedSplitRoot(PORT_PED_PART_CTL_OTHER)
#define PORT_PED_SPLIT_SCOPE(part) PortPedSplitScope portPedSplitScope(part)
#define PORT_PED_SPLIT_GO(part) portPedSplitScope.Go(part)
#define PORT_PED_SPLIT_PART(part, statement)                                                                           \
    do {                                                                                                               \
        PortPedSplitScope portPedSplitStmt(part);                                                                      \
        statement;                                                                                                     \
    } while (0)
#define PORT_PED_SKIP_COUNT(site, skipped)                                                                             \
    do {                                                                                                               \
        portPedSkipCalls[site]++;                                                                                      \
        if (skipped)                                                                                                   \
            portPedSkipHits[site]++;                                                                                   \
    } while (0)

#else

#define PORT_PED_SPLIT_PED()
#define PORT_PED_SPLIT_SCOPE(part)
#define PORT_PED_SPLIT_GO(part)
#define PORT_PED_SPLIT_PART(part, statement) statement
#define PORT_PED_SKIP_COUNT(site, skipped) do { (void)(skipped); } while (0)

#endif

#endif
