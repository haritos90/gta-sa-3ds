#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in babinwor.c) that other files use, not in the SDK's
 * headers */
void *_rpBinaryWorldOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpBinaryWorldClose(void *instance, RwInt32 offset, RwInt32 size);
RwStream *_rpReadWorldRights(RwStream *s, RwInt32 len, void *obj, RwInt32 off,
                             RwInt32 size);
RwStream *_rpWriteWorldRights(RwStream *s, RwInt32 len, const void *obj,
                              RwInt32 off, RwInt32 size);
RwInt32 _rpSizeWorldRights(const void *obj, RwInt32 off, RwInt32 size);
RwStream *_rpReadSectRights(RwStream *s, RwInt32 len, void *obj, RwInt32 off,
                            RwInt32 size);
RwStream *_rpWriteSectRights(RwStream *s, RwInt32 len, const void *obj,
                             RwInt32 off, RwInt32 size);
RwInt32 _rpSizeSectRights(const void *obj, RwInt32 off, RwInt32 size);
