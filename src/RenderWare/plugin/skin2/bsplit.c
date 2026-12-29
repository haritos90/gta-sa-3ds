#include <stdint.h>
#include <string.h>

#include "bsplit.h"
#include "skin.h"

RwUInt8 *_rpSkinGetMeshBoneRemapIndices(RpSkin *skin) {
  return skin->skinSplitData.matrixRemapIndices;
}

RwUInt8 *_rpSkinGetMeshBoneRLECount(RpSkin *skin) {
  return skin->skinSplitData.meshRLECount;
}

RwUInt8 *_rpSkinGetMeshBoneRLE(RpSkin *skin) {
  return skin->skinSplitData.meshRLE;
}

RpSkin *_rpSkinSplitDataCreate(RpSkin *skin, RwUInt32 boneLimit,
                               RwUInt32 numMatrices, RwUInt32 numMeshes,
                               RwUInt32 numRLE) {
  SkinSplitData *skinSplitData;
  RwUInt64 size64;
  RwUInt32 size;

  skinSplitData = &skin->skinSplitData;

  _rpSkinSplitDataDestroy(skin);

  /* one buffer: the matrix remap indices, then two bytes per mesh (the RLE
   * counts) and two per RLE entry */
  size64 = (RwUInt64)sizeof(RwUInt8) *
           ((RwUInt64)numMatrices +
            ((RwUInt64)numMeshes + (RwUInt64)numRLE) * 2);
  if (size64 > (RwUInt64)0x7FFFFFFFu || size64 > (RwUInt64)SIZE_MAX)
    return NULL;
  size = (RwUInt32)size64;
  skinSplitData->matrixRemapIndices =
      (RwUInt8 *)RwMalloc(size, rwID_SKINPLUGIN | rwMEMHINTDUR_EVENT);
  if (skinSplitData->matrixRemapIndices == NULL)
    return NULL;

  memset(skinSplitData->matrixRemapIndices, 0, size);

  skinSplitData->boneLimit = boneLimit;
  skinSplitData->numMeshes = numMeshes;
  skinSplitData->numRLE = numRLE;
  skinSplitData->meshRLECount = &skinSplitData->matrixRemapIndices[numMatrices];
  skinSplitData->meshRLE = &skinSplitData->meshRLECount[numMeshes * 2];

  return skin;
}

RwBool _rpSkinSplitDataDestroy(RpSkin *skin) {
  SkinSplitData *skinSplitData;

  skinSplitData = &skin->skinSplitData;

  if (skinSplitData->matrixRemapIndices)
    RwFree(skinSplitData->matrixRemapIndices);

  skinSplitData->boneLimit = 0;
  skinSplitData->numMeshes = 0;
  skinSplitData->numRLE = 0;
  skinSplitData->matrixRemapIndices = NULL;
  skinSplitData->meshRLECount = NULL;
  skinSplitData->meshRLE = NULL;

  return TRUE;
}

RwStream *_rpSkinSplitDataStreamWrite(RwStream *stream, const RpSkin *skin) {
  RwInt32 streamSize;
  const SkinSplitData *skinSplitData;

  skinSplitData = &skin->skinSplitData;

  if (!RwStreamWriteInt32(stream, (const RwInt32 *)&skinSplitData->boneLimit,
                          sizeof(RwInt32)))
    return NULL;

  if (!RwStreamWriteInt32(stream, (const RwInt32 *)&skinSplitData->numMeshes,
                          sizeof(RwInt32)))
    return NULL;

  if (!RwStreamWriteInt32(stream, (const RwInt32 *)&skinSplitData->numRLE,
                          sizeof(RwInt32)))
    return NULL;

  /* Android tests skinSplitData->numMeshes; the original reads it from the skin
   */
  if (skin->skinSplitData.numMeshes > 0) {
    streamSize = skin->boneData.numBones +
                 (skinSplitData->numMeshes + skinSplitData->numRLE) * 2;
    if (!RwStreamWrite(stream, skinSplitData->matrixRemapIndices, streamSize))
      return NULL;
  }

  return stream;
}

RwStream *_rpSkinSplitDataStreamReadBounded(RwStream *stream, RpSkin *skin,
                                            RwUInt32 maxBytes) {
  RwInt32 streamSize = 0, numMeshes = 0, numRLE = 0, boneLimit = 0;
  RwUInt64 headerBytes = (RwUInt64)sizeof(RwInt32) * 3;
  SkinSplitData *skinSplitData;

  if ((RwUInt64)maxBytes < headerBytes)
    return NULL;

  skinSplitData = &skin->skinSplitData;

  if (RwStreamRead(stream, &boneLimit, sizeof(RwInt32)) != sizeof(RwInt32))
    return NULL;
  RwMemNative32(&boneLimit, sizeof(RwInt32));

  if (RwStreamRead(stream, &numMeshes, sizeof(RwInt32)) != sizeof(RwInt32))
    return NULL;
  RwMemNative32(&numMeshes, sizeof(RwInt32));

  if (RwStreamRead(stream, &numRLE, sizeof(RwInt32)) != sizeof(RwInt32))
    return NULL;
  RwMemNative32(&numRLE, sizeof(RwInt32));

  if (numMeshes > 0) {
    RwUInt64 totalSize;

    if (numRLE < 0 || boneLimit < 0)
      return NULL;

    totalSize = (RwUInt64)skin->boneData.numBones +
                ((RwUInt64)(RwUInt32)numMeshes + (RwUInt64)(RwUInt32)numRLE) * 2;
    if (totalSize > (RwUInt64)0x7FFFFFFF ||
        totalSize > (RwUInt64)maxBytes - headerBytes)
      return NULL;

    if (stream->type == rwSTREAMMEMORY &&
        (stream->Type.memory.position > stream->Type.memory.nSize ||
         totalSize > (RwUInt64)(stream->Type.memory.nSize -
                                stream->Type.memory.position)))
      return NULL;

    if (!_rpSkinSplitDataCreate(skin, boneLimit, skin->boneData.numBones,
                                numMeshes, numRLE))
      return NULL;

    streamSize = (RwInt32)totalSize;
    if (RwStreamRead(stream, skinSplitData->matrixRemapIndices,
                     (RwUInt32)streamSize) != (RwUInt32)streamSize) {
      /* A fix of PC's own bug (#4427): PC freed the split data's address,
         inside the skin's free-list block, rather than its buffer, so a skinned
         DFF whose split data can't be read corrupted the heap (the C library
         aborts on it). The buffer is freed and the split data cleared, and the
         load fails as before */
      _rpSkinSplitDataDestroy(skin);
      return NULL;
    }
  }

  return stream;
}

RwStream *_rpSkinSplitDataStreamRead(RwStream *stream, RpSkin *skin) {
  return _rpSkinSplitDataStreamReadBounded(stream, skin, 0xFFFFFFFFu);
}

RwInt32 _rpSkinSplitDataStreamGetSize(const RpSkin *skin) {
  RwUInt32 streamSize;

  streamSize = sizeof(RwInt32) * 3; /* the split data's three ints */

  if (skin->skinSplitData.numMeshes > 0)
    streamSize +=
        skin->boneData.numBones +
        (skin->skinSplitData.numMeshes + skin->skinSplitData.numRLE) * 2;

  return streamSize;
}
