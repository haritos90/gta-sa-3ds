#pragma once

#include <rwcore.h>

/* What the driver's units share of its device globals. Android's
   driver/common/barwtyp.h, where libGTASA's DWARF declares RwRwDeviceGlobals;
   the units that read dgGGlobals include it, as Android's baintogl, baim2dgl
   and barstate do */

/* The driver's globals (dgGGlobals, unk_c9bcc0, 8 bytes in the SDK's
   d3d9device.obj): the camera between rwD3D9CameraBeginUpdate and
   rwD3D9CameraEndUpdate, and the memory functions D3D9System's
   rwDEVICESYSTEMREGISTER is given */
typedef struct RwRwDeviceGlobals RwRwDeviceGlobals;

struct RwRwDeviceGlobals {
  RwCamera *curCamera;
  RwMemoryFunctions *memFuncs;
};

/* What a driver's standard function table holds (libGTASA's DWARF declares it
 * here too) */
typedef struct RwStandard RwStandard;

struct RwStandard {
  RwInt32 nStandard;
  RwStandardFunc fpStandard;
};

/* defined in d3d9device.c */
extern RwRwDeviceGlobals dgGGlobals;
