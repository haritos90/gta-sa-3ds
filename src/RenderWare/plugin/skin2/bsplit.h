#ifndef BSPLIT_H
#define BSPLIT_H

#include "skin.h"

/* _rpSkinGetMeshBoneRemapIndices, _rpSkinGetMeshBoneRLECount,
   _rpSkinGetMeshBoneRLE, _rpSkinSplitDataCreate and _rpSkinSplitDataDestroy are
   declared in rpskin.h */

extern RwStream *_rpSkinSplitDataStreamWrite(RwStream *stream,
                                             const RpSkin *skin);

extern RwStream *_rpSkinSplitDataStreamRead(RwStream *stream, RpSkin *skin);

extern RwStream *_rpSkinSplitDataStreamReadBounded(RwStream *stream,
                                                   RpSkin *skin,
                                                   RwUInt32 maxBytes);

extern RwInt32 _rpSkinSplitDataStreamGetSize(const RpSkin *skin);

#endif /* BSPLIT_H */
