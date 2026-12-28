#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in bapipew.c) that other files use, not in the SDK's
 * headers */
RwBool _rpWorldPipelineOpen(void);
void _rpWorldPipelineClose(void);
RwBool _rpWorldPipeAttach(void);
