#pragma once

#include <rwcore.h>

/* functions (defined in resmem.c) */
RwBool _rwResHeapInit(void *resHeap, RwUInt32 size);

RwBool _rwResHeapClose(void *resHeap);

void _rwResHeapFree(void *memory);

void *_rwResHeapAlloc(void *resHeap, RwUInt32 size);

void *_rwResHeapCalloc(void *resHeap, RwUInt32 num, RwUInt32 size);

void *_rwResHeapRealloc(void *memory, RwUInt32 size);

RwBool _rwResHeapGetStats(void *resHeap, RwUInt32 *totalAllocated,
                          RwUInt32 *totalFree, RwUInt32 *largestAllocated,
                          RwUInt32 *largestFree, RwUInt32 *smallestAllocated,
                          RwUInt32 *smallestFree);
