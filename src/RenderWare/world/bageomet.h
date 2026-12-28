#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in bageomet.c) that other files use, not in the SDK's
 * headers */
void *_rpGeometryOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpGeometryClose(void *instance, RwInt32 offset, RwInt32 size);
RwPluginRegEntry *_rpGeometryGetTKListFirstRegEntry(void);
