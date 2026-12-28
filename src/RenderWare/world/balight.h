#pragma once

#include <rpworld.h>
#include <rwcore.h>

typedef struct rpLightGlobals rpLightGlobals;

struct rpLightGlobals {
  RwFreeList *lightFreeList;
};

/* the module functions (defined in balight.c) */
void *_rpLightClose(void *instance, RwInt32 offset, RwInt32 size);

void *_rpLightOpen(void *instance, RwInt32 offset, RwInt32 size);
