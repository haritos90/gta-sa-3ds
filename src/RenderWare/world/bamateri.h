#pragma once

#include <rpworld.h>
#include <rwcore.h>

/* the module's engine globals (Android's, and libGTASA's DWARF declares them
 * here): not in the SDK's headers */
typedef struct rpMaterialGlobals rpMaterialGlobals;

struct rpMaterialGlobals {
  RwFreeList *matFreeList;
};

/* functions (defined in bamateri.c) that other files use, not in the SDK's
 * headers */
void _rpMaterialSetDefaultSurfaceProperties(
    const RwSurfaceProperties *surfaceProps);
void *_rpMaterialOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rpMaterialClose(void *instance, RwInt32 offset, RwInt32 size);
RwStream *_rpReadMaterialRights(RwStream *s, RwInt32 len, void *obj,
                                RwInt32 off, RwInt32 size);
RwStream *_rpWriteMaterialRights(RwStream *s, RwInt32 len, const void *obj,
                                 RwInt32 off, RwInt32 size);
RwInt32 _rpSizeMaterialRights(const void *obj, RwInt32 off, RwInt32 size);
