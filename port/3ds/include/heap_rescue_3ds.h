#ifndef GTASA_3DS_HEAP_RESCUE_H
#define GTASA_3DS_HEAP_RESCUE_H

#include <stddef.h>
#include <stdint.h>

// Handles a failed allocation whose caller is a PortMemoryNeed other than OPTIONAL:
// - frees what this thread may free here, then allocates exactly once more
// - a second failure of a RETRIED caller returns NULL
// - a second failure of any other caller ends the game with a message
void *PortHeapShort(size_t size, uint32_t need);
// Once a frame: shows the message for a waiting worker and logs failures that callers handled.
void PortHeapPoll();
// Returns true once after a rescue, so the heap guard runs in the next frame.
bool PortHeapGuardDue();

// Removes one loaded file that nothing uses; returns false when none is left.
typedef bool (*PortHeapEvictOne)(void *);

// Allows eviction for a failed allocation while a streamed file is converted; main thread only.
class PortHeapEvictScope
{
public:
    explicit PortHeapEvictScope(PortHeapEvictOne evictOne);
    ~PortHeapEvictScope();

private:
    PortHeapEvictOne previous;
    uint32_t previousFailures;
    bool previousRefused;
};

// Returns true when a request made since the innermost evict scope opened got no memory:
// - a size that no sound file needs is left out, since a damaged file can ask for it
bool PortHeapLoadShort();

// Treats RETRIED callers as REQUIRED; main thread only:
// - for code that uses cloned models without a check
// - eviction stops unless the caller holds no unreferenced model, as in a file conversion
class PortHeapRequiredScope
{
public:
    explicit PortHeapRequiredScope(bool mayEvict = false);
    ~PortHeapRequiredScope();

private:
    bool evicts;
};

#endif
