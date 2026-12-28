#pragma once

#include <rwcore.h>

/* Partial: what babinary.c's users need that the SDK headers don't declare
 * (Android's babinary.h) */

RwBool _rwStreamReadChunkHeader(RwStream *stream, RwUInt32 *type,
                                RwUInt32 *length, RwUInt32 *version,
                                RwUInt32 *buildNum);
