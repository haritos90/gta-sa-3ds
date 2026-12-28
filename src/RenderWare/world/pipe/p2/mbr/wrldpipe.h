#pragma once

#include <rwcore.h>

/* functions (defined in wrldpipe.c) */
RwBool _rxWorldDevicePluginAttach(void);

/* functions (defined in wrldpipe.c) that other files use, not in the SDK's
 * headers */
RwBool _rpCreatePlatformMaterialPipelines(void);
RwBool _rpCreatePlatformAtomicPipelines(void);
RwBool _rpCreatePlatformWorldSectorPipelines(void);
void _rpDestroyPlatformMaterialPipelines(void);
void _rpDestroyPlatformAtomicPipelines(void);
void _rpDestroyPlatformWorldSectorPipelines(void);
