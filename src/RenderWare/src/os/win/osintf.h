#pragma once

#include <rwcore.h>

/* functions (defined in osintf.c) that other files use, not in the SDK's
 * headers */
RwBool _rwpathisabsolute(const RwChar *path);
