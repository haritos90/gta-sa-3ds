#ifndef GTASA_3DS_HEAP_RESCUE_H
#define GTASA_3DS_HEAP_RESCUE_H

#include <stddef.h>
#include <stdint.h>

// Handles a failed allocation whose caller is a PortMemoryNeed other than OPTIONAL:
// - frees what this thread may free here, and tries again after each freed file
// - a RETRIED caller that still finds no memory gets NULL
// - any other caller then gets the reserve, or the game ends with a message
void *PortHeapShort(size_t size, uint32_t need);
// Once a frame: shows the message for a waiting worker and logs failures that callers handled.
void PortHeapPoll();
// Returns true once after a rescue, so the heap guard runs in the next frame.
bool PortHeapGuardDue();

// Removes one loaded file that nothing uses; returns false when none is left.
typedef bool (*PortHeapEvictOne)(void *);

// Sets what a failed allocation may evict while one file or model is built; main thread only:
// - NULL evicts nothing, for a copy that the game can do without
// - an outer PortHeapRequiredScope does not reach inside, so a load there may fail
class PortHeapEvictScope
{
public:
    explicit PortHeapEvictScope(PortHeapEvictOne evictOne);
    ~PortHeapEvictScope();

private:
    PortHeapEvictOne previous;
    unsigned int previousRequired;
    uint32_t previousFailures;
    bool previousRefused;
};

// Returns true when a request made since the innermost evict scope opened got no memory:
// - a size that no sound file needs is left out, since a damaged file can ask for it
bool PortHeapLoadShort();

// Treats RETRIED callers as REQUIRED; main thread only:
// - for code that uses cloned models without a check
// - eviction stops unless the caller holds no unreferenced model, as in a file conversion
// - an inactive scope changes nothing
class PortHeapRequiredScope
{
public:
    explicit PortHeapRequiredScope(bool mayEvict = false, bool isActive = true);
    ~PortHeapRequiredScope();

private:
    bool evicts;
    bool active;
};

#endif
