#include <rwcore.h>

#include <string.h>

/* The SDK's rwgrp.obj (rwcore.lib, stamped 48 build 9044) has the same bytes as
   the game. Android has no rwgrp, so this comes from the asm, with the names
   from the SDK's header and its object's symbols */

/* the module's globals are just its free list */
#define RWCHUNKGROUPFREELIST                                                   \
  (*RWPLUGINOFFSET(RwFreeList *, RwEngineInstance,                             \
                   chunkGroupModule.globalsOffset))

static RwModuleInfo chunkGroupModule;

static RwInt32 _rwChunkGroupFListBlockSize =
    16; /* a free list's default block size */
static RwInt32 _rwChunkGroupFListPreallocBlocks = 1;
static RwFreeList _rwChunkGroupFList;

void *_rwChunkGroupOpen(void *instance, RwInt32 offset, RwInt32 size) {
  chunkGroupModule.globalsOffset = offset;

  RWCHUNKGROUPFREELIST = RwFreeListCreateAndPreallocateSpace(
      sizeof(RwChunkGroup), _rwChunkGroupFListBlockSize, sizeof(RwInt32),
      _rwChunkGroupFListPreallocBlocks, &_rwChunkGroupFList,
      rwMEMHINTDUR_GLOBAL | rwID_CHUNKGROUPMODULE);
  if (!RWCHUNKGROUPFREELIST) {
    return NULL;
  }

  chunkGroupModule.numInstances++;

  return instance;
}

void *_rwChunkGroupClose(void *instance, RwInt32 offset, RwInt32 size) {
  if (RWCHUNKGROUPFREELIST) {
    RwFreeListDestroy(RWCHUNKGROUPFREELIST);
  }

  chunkGroupModule.numInstances--;

  return instance;
}

void RwChunkGroupSetFreeListCreateParams(RwInt32 blockSize,
                                         RwInt32 numBlocksToPrealloc) {
  _rwChunkGroupFListBlockSize = blockSize;
  _rwChunkGroupFListPreallocBlocks = numBlocksToPrealloc;
}

RwChunkGroup *RwChunkGroupCreate(void) {
  RwChunkGroup *grp;

  grp = (RwChunkGroup *)RwFreeListAlloc(
      RWCHUNKGROUPFREELIST, rwMEMHINTDUR_EVENT | rwID_CHUNKGROUPMODULE);
  if (grp) {
    memset(grp, 0, sizeof(RwChunkGroup));
  }

  return grp;
}

RwBool RwChunkGroupDestroy(RwChunkGroup *grp) {
  if (grp) {
    RwFreeListFree(RWCHUNKGROUPFREELIST, grp);
  }

  return TRUE;
}

RwChunkGroup *RwChunkGroupBeginStreamRead(RwStream *stream) {
  RwChunkGroup *grp;
  RwInt32 version;

  grp = RwChunkGroupCreate();
  if (grp) {
    if (RwStreamReadInt32(stream, &version, sizeof(RwInt32)) != stream ||
        _rwStringStreamFindAndRead(grp->name, stream) != grp->name) {
      RwChunkGroupDestroy(grp);
      return NULL;
    }
  }

  return grp;
}

RwChunkGroup *RwChunkGroupEndStreamRead(RwChunkGroup *grp, RwStream *stream) {
  return grp;
}

const RwChunkGroup *RwChunkGroupBeginStreamWrite(const RwChunkGroup *grp,
                                                 RwStream *stream) {
  RwUInt32 size;
  RwInt32 version;

  size = RwChunkGroupStreamGetSize(grp);
  if (RwStreamWriteChunkHeader(stream, rwID_CHUNKGROUPSTART, size) != stream) {
    return NULL;
  }

  version = rwCHUNKGROUPVERSION;
  if (RwStreamWriteInt32(stream, &version, sizeof(RwInt32)) != stream) {
    return NULL;
  }

  if (_rwStringStreamWrite(grp->name, stream) != grp->name) {
    return NULL;
  }

  return grp;
}

const RwChunkGroup *RwChunkGroupEndStreamWrite(const RwChunkGroup *grp,
                                               RwStream *stream) {
  if (RwStreamWriteChunkHeader(stream, rwID_CHUNKGROUPEND, 0) != stream) {
    return NULL;
  }

  return grp;
}

RwUInt32 RwChunkGroupStreamGetSize(const RwChunkGroup *grp) {
  return _rwStringStreamGetSize(grp->name) + rwCHUNKHEADERSIZE +
         sizeof(RwInt32);
}

RwChunkGroup *RwChunkGroupSetName(RwChunkGroup *grp, const RwChar *name) {
  if (name) {
    if ((RwInt32)rwstrlen(name) >= rwCHUNKGROUPMAXNAME) {
      return NULL;
    }

    rwstrcpy(grp->name, name);
  } else {
    grp->name[0] = '\0';
  }

  return grp;
}
