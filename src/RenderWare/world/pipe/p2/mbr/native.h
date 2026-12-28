#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in native.c) that other files use, not in the SDK's
 * headers */
RwStream *_rpGeometryNativeWrite(RwStream *stream, const RpGeometry *geometry);
RpGeometry *_rpGeometryNativeRead(RwStream *stream, RpGeometry *geometry);
RwInt32 _rpGeometryNativeSize(const RpGeometry *geometry);
RwStream *_rpWorldSectorNativeWrite(RwStream *stream,
                                    const RpWorldSector *sector);
RpWorldSector *_rpWorldSectorNativeRead(RwStream *stream,
                                        RpWorldSector *sector);
RwInt32 _rpWorldSectorNativeSize(const RpWorldSector *sector);
