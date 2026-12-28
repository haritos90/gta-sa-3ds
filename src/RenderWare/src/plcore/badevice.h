#pragma once

#include <rwcore.h>

/* functions (defined in badevice.c) */
RwUInt32 _rwGetNumEngineInstances(void);

RwBool _rwDeviceSystemRequest(RwDevice *device, RwInt32 requestID, void *pOut,
                              void *pInOut, RwInt32 numIn);
