#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in basector.c) that other files use, not in the SDK's
 * headers */
void *_rpSectorOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpSectorClose(void *instance, RwInt32 offset, RwInt32 size);
