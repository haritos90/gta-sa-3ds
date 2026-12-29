#ifndef GTASA_3DS_HEAP_SPLIT_H
#define GTASA_3DS_HEAP_SPLIT_H

#include "memory_3ds.h"

// Full-grant heap minimum adds a 1 MiB margin above the logical budget and main stack.
#define GTASA_3DS_HEAP_MARGIN (1024 * 1024)
#define GTASA_3DS_FULL_HEAP_MIN (GTASA_3DS_HEAP_BUDGET + GTASA_3DS_MAIN_STACK_SIZE + GTASA_3DS_HEAP_MARGIN)

// Compact extended-memory minimums for 80 MiB application mode:
// - 38 MiB heap covers base allocations, main stack, and compact streaming headroom
// - 24 MiB linear floor covers trimmed fixed buffers, geometry, spare, and texture pool
// - 30 MiB reduced linear target holds linear steady once heap grows above 38 MiB
#define GTASA_3DS_HEAP_MIN (38 * 1024 * 1024)
#define GTASA_3DS_LINEAR_MIN (24 * 1024 * 1024)
#define GTASA_3DS_REDUCED_LINEAR_TARGET (30 * 1024 * 1024)

// Reserves subtracted from linear and heap sizes before sizing dynamic pools:
// - full reserves cover full-grant geometry, transient ring, framebuffers, audio, and heap overhead
// - compact reserves reflect trimmed transient ring, absent far replay buffers, and compact pools
#define GTASA_3DS_LINEAR_RESERVE (18 * 1024 * 1024)
#define GTASA_3DS_COMPACT_LINEAR_RESERVE (12 * 1024 * 1024)
#define GTASA_3DS_HEAP_RESERVE (28 * 1024 * 1024)
#define GTASA_3DS_COMPACT_HEAP_RESERVE (25 * 1024 * 1024)
// Native ADPCM audio cuts PS2 heap usage by over 6 MiB, freeing room for models.
#define GTASA_3DS_PS2_HEAP_RESERVE (22 * 1024 * 1024)
#define GTASA_3DS_PS2_TEXTURE_BUDGET (26 * 1024 * 1024)
#define GTASA_3DS_PS2_STREAMING_MEMORY_BUDGET (28 * 1024 * 1024)

// Message-only start: gfx, bottom console, main stack.
#define GTASA_3DS_SCREEN_HEAP (4 * 1024 * 1024)
#define GTASA_3DS_SCREEN_LINEAR (2 * 1024 * 1024)

enum PortHeapMode {
    PORT_HEAP_FULL,
    PORT_HEAP_REDUCED,
    PORT_HEAP_INSUFFICIENT,
    PORT_HEAP_TOO_SMALL
};

struct PortHeapSplit {
    unsigned int granted;
    unsigned int required;
    unsigned int heap;
    unsigned int linear;
    PortHeapMode mode;
    unsigned int texture;
    unsigned int streaming;
};

// granted: memory left after the image is committed.
PortHeapSplit PortHeapSplitForGrant(unsigned int granted);
// Effective linear and heap reserves applied for a given split size.
unsigned int PortHeapLinearReserve(unsigned int linear);
unsigned int PortHeapHeapReserve(unsigned int heap);
// Recompute texture and streaming pool budgets under custom caps after subtracting reserves.
void PortHeapSplitSetCaps(PortHeapSplit *split, unsigned int textureCap, unsigned int streamingCap);
void PortHeapSplitSetCapsForDataSet(PortHeapSplit *split, unsigned int textureCap, unsigned int streamingCap,
                                    bool isPs2);
// Apply the PS2 full-grant pool split (26 MiB texture, 28 MiB streaming); leaves reduced grants unchanged.
void PortHeapSplitApplyPs2FullGrant(PortHeapSplit *split);
const char *PortHeapModeName(PortHeapMode mode);

// Defined in heap_grant_3ds.cpp.
// Parse custom texture and streaming caps (1 to 64 MiB each), rejecting negatives and trailing tokens.
bool PortHeapGrantParseMemoryCaps(const char *text, unsigned int *texOut, unsigned int *streamOut);
// Re-apply full-grant PS2 pool budgets and custom memory caps after PS2 assets are detected.
void PortHeapGrantRebalancePs2Full();
// Report returns false when the grant is below the minimum.
bool PortHeapGrantReport();
void PortHeapGrantHalt();
// Live runtime getters for enforced memory ceiling and allocated heap sizes.
unsigned int PortHeapGrantLimitBytes();
unsigned int PortHeapGrantLimitMib();
unsigned int PortHeapGrantGrantedKib();
unsigned int PortHeapGrantHeapKib();
unsigned int PortHeapGrantLinearKib();
PortHeapMode PortHeapGrantMode();

#endif
