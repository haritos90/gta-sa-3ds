#pragma once

#include <rwcore.h>

/* functions (defined in rwgrp.c) that other files use, not in the SDK's headers
 */
void *_rwChunkGroupOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwChunkGroupClose(void *instance, RwInt32 offset, RwInt32 size);
