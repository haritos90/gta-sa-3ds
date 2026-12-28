#pragma once

#include <rwcore.h>

/* functions (defined in baresour.c) that other files use, not in the SDK's
 * headers */
void *_rwResourcesOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwResourcesClose(void *instance, RwInt32 offset, RwInt32 size);
