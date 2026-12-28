#ifndef SKIND3D9INSTANCE_H
#define SKIND3D9INSTANCE_H

#include <rphanim.h>
#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in skind3d9instance.c) that other files use, not in the
 * SDK's headers */
RwResEntry *_rxD3D9SkinInstance(RpAtomic *atomic, void *owner,
                                RwResEntry **resEntryPoint,
                                RpMeshHeader *meshHeader);
void _rpD3D9SkinGeometryReinstance(RpAtomic *atomic,
                                   RxD3D9ResEntryHeader *resEntryHeader,
                                   RpHAnimHierarchy *hierarchy,
                                   RwUInt32 lockedSinceLastInst);
RwBool _rpD3D9SkinAtomicCreateVertexBuffer(RpAtomic *atomic,
                                           RxD3D9ResEntryHeader *resEntryHeader,
                                           RwBool hasHierarchy);

#endif
