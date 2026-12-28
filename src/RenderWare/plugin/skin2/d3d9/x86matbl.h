#pragma once

#include <rphanim.h>
#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in x86matbl.c) that other files use, not in the SDK's
 * headers */
RwMatrix *_rpSkinPrepareAtomicMatrix(RpAtomic *atomic, RpSkin *skin,
                                     RpHAnimHierarchy *hierarchy);
