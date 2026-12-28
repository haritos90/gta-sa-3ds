#ifndef SKIND3D9PLAIN_H
#define SKIND3D9PLAIN_H

#include <rpskin.h>
#include <rpworld.h>
#include <rwcore.h>

/* functions (defined in skind3d9plain.c) that other files use, not in the SDK's
   headers. The pipelines' create and attach, which rpskin.c calls, are
   Android's mbr/skinmbrmatfx.h's (its OpenGL counterpart) */
extern RwBool _rpSkinPipelinesCreate(RwUInt32 pipes);
extern RpAtomic *_rpSkinPipelinesAttach(RpAtomic *atomic, RpSkinType type);
RwBool _rwD3D9SkinNeedsAManagedVertexBuffer(
    const RpAtomic *atomic, const RxD3D9ResEntryHeader *resEntryHeader);
RwBool _rwD3D9SkinUseVertexShader(const RpAtomic *atomic);

#endif
