#pragma once

#include <rwcore.h>

/* functions (defined in cpuext.c) that other files use, not in the SDK's
 * headers */
RwBool _rwCPUHaveMMX(void);
RwBool _rwCPUHaveSSE(void);
RwBool _rwCPUHaveSSE2(void);
RwBool _rwCPUHave3DNow(void);
