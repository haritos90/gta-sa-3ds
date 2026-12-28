#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in baworobj.c), not in the SDK's headers */
RwBool _rpLightTieDestroy(RpLightTie *tie);

RwBool _rpTieDestroy(RpTie *tie);

/* functions (defined in baworobj.c) that other files use, not in the SDK's
 * headers */
RwBool _rpWorldObjRegisterExtensions(void);
