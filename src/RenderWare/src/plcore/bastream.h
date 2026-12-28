#pragma once

#include <rwcore.h>

/* RwStream, RwMemory and the public functions come from rwcore.h. These are
 * Android's (bastream.h) */

typedef struct rwStreamGlobals rwStreamGlobals;

struct rwStreamGlobals {
  RwFreeList *streamFreeList;
};

/* functions (defined in bastream.c) */
void *_rwStreamModuleOpen(void *instance, RwInt32 offset, RwInt32 size);

void *_rwStreamModuleClose(void *instance, RwInt32 offset, RwInt32 size);
