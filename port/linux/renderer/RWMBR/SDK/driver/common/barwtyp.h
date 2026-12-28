// Partial: from the DWARF; declarations are added as decompiled units need
// them.
#pragma once

#include "../../os/mbr/ostypes.h"
#include "../../src/bacamera.h"
#include "../../src/plcore/badevice.h"
#include "../../src/plcore/bamemory.h"

typedef struct RwRwDeviceGlobals RwRwDeviceGlobals;

struct RwRwDeviceGlobals {
  RwCamera *curCamera;
  RwMemoryFunctions *memFuncs;
};

typedef struct RwStandard RwStandard;

struct RwStandard {
  RwInt32 nStandard;
  RwStandardFunc fpStandard;
};

// defined in mbr/baintogl.cpp
extern "C" RwRwDeviceGlobals dgGGlobals;

// the driver's memory functions (macros, not in the DWARF; the names are
// unconfirmed). PC: RenderWare 3.6's take a memory hint as well
#define RwDriverMalloc(_s)                                                     \
  (dgGGlobals.memFuncs->rwmalloc((_s), rwMEMHINTDUR_EVENT | rwID_DRIVERMODULE))
#define RwDriverFree(_p) (dgGGlobals.memFuncs->rwfree(_p))
#define RwDriverRealloc(_p, _s)                                                \
  (dgGGlobals.memFuncs->rwrealloc((_p), (_s),                                  \
                                  rwMEMHINTDUR_EVENT | rwID_DRIVERMODULE))
