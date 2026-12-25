#ifndef GTASA_3DS_HEAP_MODEL_H
#define GTASA_3DS_HEAP_MODEL_H

#include <stddef.h>
#include <stdint.h>

// A small heap behind the real rescue code, for tests of game functions that allocate:
// - an allocation takes its size from the free bytes, and nothing gives them back
struct HeapModel {
    size_t freeBytes;
    size_t reserveBytes;
    // Loaded files that nothing uses, and the size of each
    int unusedFiles;
    size_t fileBytes;
    int evictions;
    // Allocations that got no memory in the end
    int refused;
};
extern HeapModel heapModel;

// What the out of memory message throws, since the game does not go on after it
struct HeapModelGameEnded {
};

// Starts with the reserve in place
void HeapModelReset(size_t freeBytes, int unusedFiles, size_t fileBytes);
bool HeapModelEvict(void *);

#endif
