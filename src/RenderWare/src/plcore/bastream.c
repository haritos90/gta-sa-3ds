#include "bastream.h"

#include "baerr.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

/* Android's (balibtyp.h): the file functions go through RwEngineInstance */
#define RwFopen(_name, _mode) (RWSRCGLOBAL(fileFuncs).rwfopen(_name, _mode))
#define RwFclose(_fptr) (RWSRCGLOBAL(fileFuncs).rwfclose(_fptr))
#define RwFread(_addr, _size, _count, _fptr)                                   \
  (RWSRCGLOBAL(fileFuncs).rwfread(_addr, _size, _count, _fptr))
#define RwFwrite(_addr, _size, _count, _fptr)                                  \
  (RWSRCGLOBAL(fileFuncs).rwfwrite(_addr, _size, _count, _fptr))
#define RwFeof(_fptr) (RWSRCGLOBAL(fileFuncs).rwfeof(_fptr))
#define RwFseek(_fptr, _offset, _origin)                                       \
  (RWSRCGLOBAL(fileFuncs).rwfseek(_fptr, _offset, _origin))
#define RwFtell(_fptr) (RWSRCGLOBAL(fileFuncs).rwftell(_fptr))

/* The SDK's bastream.obj (rwcore.lib, stamped 48 build 9044) has the same bytes
   as the game, so the differences in the drafts below are that compiler's
   against cl 13.00.9466 */

#define RWSTREAMGLOBAL(var)                                                    \
  (RWPLUGINOFFSET(rwStreamGlobals, RwEngineInstance,                           \
                  streamModule.globalsOffset)                                  \
       ->var)

/* A pointer the file functions take without const (libGTASA's DWARF declares it
   in bastream.cpp; Android's bastream.h has it) */
typedef union _rwvoidptr _rwvoidptr;

union _rwvoidptr {
  const void *constvoidptr;
  void *voidptr;
};

static RwModuleInfo streamModule;

static RwInt32 _rwStreamFreeListBlockSize =
    16; /* a free list's default block size */
static RwInt32 _rwStreamFreeListPreallocBlocks = 1;
static RwFreeList _rwStreamFreeList;

void RwStreamSetFreeListCreateParams(RwInt32 blockSize,
                                     RwInt32 numBlocksToPrealloc) {
  _rwStreamFreeListBlockSize = blockSize;
  _rwStreamFreeListPreallocBlocks = numBlocksToPrealloc;
}

void *_rwStreamModuleOpen(void *instance, RwInt32 offset, RwInt32 size) {
  streamModule.globalsOffset = offset;

  RWSTREAMGLOBAL(streamFreeList) = RwFreeListCreateAndPreallocateSpace(
      sizeof(RwStream), _rwStreamFreeListBlockSize, sizeof(RwUInt32),
      _rwStreamFreeListPreallocBlocks, &_rwStreamFreeList,
      rwID_STREAMMODULE | rwMEMHINTDUR_GLOBAL);
  if (!RWSTREAMGLOBAL(streamFreeList)) {
    return NULL;
  }

  streamModule.numInstances++;

  return instance;
}

void *_rwStreamModuleClose(void *instance, RwInt32 offset, RwInt32 size) {
  if (RWSTREAMGLOBAL(streamFreeList)) {
    RwFreeListDestroy(RWSTREAMGLOBAL(streamFreeList));
  }

  streamModule.numInstances--;

  return instance;
}

static RwStream *StreamFileInitialize(RwStream *stream, const void *pData) {
  _rwvoidptr voidptr;

  /* the file functions take a non-const pointer */
  voidptr.constvoidptr = pData;

  /* RwFtell fails on a handle that isn't an open file */
  if (RwFtell(voidptr.voidptr) == -1) {
    return NULL;
  }

  stream->Type.file.fpFile = voidptr.voidptr;

  return stream;
}

/* The result NULL at its declaration and set only once the file is open, and
   StreamMemoryInitialize's set in each case and returned once (Android starts
   it at stream and sets NULL in the default case): RwStreamOpen, which inlines
   both, keeps it in esi and clears it at the start of each case as the original
   does only this way */
static RwStream *StreamFileNameInitialize(RwStream *stream,
                                          RwStreamAccessType accessType,
                                          const void *pData) {
  RwStream *result = NULL;
  void *fp;
  const RwChar *cpFile = (const RwChar *)pData;

  switch (accessType) {
  case rwSTREAMREAD:
    fp = RwFopen(cpFile, "rb");
    break;
  case rwSTREAMWRITE:
    fp = RwFopen(cpFile, "wb");
    break;
  case rwSTREAMAPPEND:
    fp = RwFopen(cpFile, "ab");
    break;
  default:
    RWERRORCORE((E_RW_INVSTREAMACCESSTYPE));
    fp = NULL;
    break;
  }

  if (fp) {
    stream->Type.file.fpFile = fp;
    result = stream;
  } else {
    /* PC's says which file it couldn't open, where Android's returns NULL
     * without a word */
    RWERRORCORE((E_RW_BADOPEN, cpFile));
  }

  return result;
}

static RwStream *StreamMemoryInitialize(RwStream *stream,
                                        RwStreamAccessType accessType,
                                        const void *pData) {
  const RwMemory *mepMem = (const RwMemory *)pData;
  RwStream *result = NULL;

  switch (accessType) {
  case rwSTREAMREAD:
    stream->Type.memory.position = 0;
    stream->Type.memory.nSize = mepMem->length;
    stream->Type.memory.memBlock = mepMem->start;
    result = stream;
    break;
  case rwSTREAMWRITE:
    /* the block is allocated on the first write */
    stream->Type.memory.position = 0;
    stream->Type.memory.nSize = 0;
    stream->Type.memory.memBlock = NULL;
    result = stream;
    break;
  case rwSTREAMAPPEND:
    stream->Type.memory.position = mepMem->length;
    stream->Type.memory.nSize = mepMem->length;
    stream->Type.memory.memBlock = mepMem->start;
    result = stream;
    break;
  default:
    RWERRORCORE((E_RW_INVSTREAMACCESSTYPE));
    break;
  }

  return result;
}

static RwStream *StreamCustomInitialize(RwStream *stream, const void *pData) {
  memcpy(&stream->Type.custom, pData, sizeof(RwStreamCustom));

  return stream;
}

RwStream *_rwStreamInitialize(RwStream *stream, RwBool rwOwned,
                              RwStreamType type, RwStreamAccessType accessType,
                              const void *pData) {
  /* Android's text sets it to NULL in the default case instead, which doesn't
     match under VC6. libGTASA's line table has this form: the cases' calls are
     on lines 403, 407, 411 and 415 and the default's RWERROR on 419
     (`case:`, the call, `break;` and a blank line each), the function's closing
     brace on 424, so the default has only the error and its break, with the
     switch's brace and a blank line before the return. The DWARF also gives
     each helper its own result local (rwnull) */
  RwStream *result = NULL;

  if (!stream) {
    return NULL;
  }

  stream->type = type;
  stream->accessType = accessType;
  stream->rwOwned = rwOwned;

  switch (type) {
  case rwSTREAMFILE:
    result = StreamFileInitialize(stream, pData);
    break;
  case rwSTREAMFILENAME:
    result = StreamFileNameInitialize(stream, accessType, pData);
    break;
  case rwSTREAMMEMORY:
    result = StreamMemoryInitialize(stream, accessType, pData);
    break;
  case rwSTREAMCUSTOM:
    result = StreamCustomInitialize(stream, pData);
    break;
  default:
    RWERRORCORE((E_RW_INVSTREAMTYPE));
    break;
  }

  return result;
}

RwUInt32 RwStreamRead(RwStream *stream, void *buffer, RwUInt32 length) {
  switch (stream->type) {
  case rwSTREAMFILE:
  case rwSTREAMFILENAME: {
    void *fp = stream->Type.file.fpFile;
    RwUInt32 nBytesRead = (RwUInt32)RwFread(buffer, 1, length, fp);

    if (nBytesRead != length) {
      if (RwFeof(fp)) {
        RWERRORCORE((E_RW_ENDOFSTREAM));
      } else {
        RWERRORCORE((E_RW_READ));
      }
    }

    return nBytesRead;
  }
  case rwSTREAMMEMORY: {
    RwStreamMemory *smpMem = &stream->Type.memory;

    if (smpMem->position > smpMem->nSize) {
      smpMem->position = smpMem->nSize;
      RWERRORCORE((E_RW_ENDOFSTREAM));
      return 0;
    }

    /* a short read: only what's left */
    if (length > (smpMem->nSize - smpMem->position)) {
      length = smpMem->nSize - smpMem->position;
      RWERRORCORE((E_RW_ENDOFSTREAM));
    }

    memcpy(buffer, smpMem->memBlock + smpMem->position, length);
    smpMem->position += length;

    return length;
  }
  case rwSTREAMCUSTOM:
    return stream->Type.custom.sfnread(stream->Type.custom.data, buffer,
                                       length);
  default:
    RWERRORCORE((E_RW_INVSTREAMTYPE));
    return 0;
  }
}

RwStream *RwStreamWrite(RwStream *stream, const void *buffer, RwUInt32 length) {
  switch (stream->type) {
  case rwSTREAMFILE:
  case rwSTREAMFILENAME: {
    void *fp = stream->Type.file.fpFile;
    RwUInt32 nBytesWritten = (RwUInt32)RwFwrite(buffer, 1, length, fp);

    if (nBytesWritten != length) {
      RWERRORCORE((E_RW_WRITE));
      return NULL;
    }

    return stream;
  }
  case rwSTREAMMEMORY: {
    RwStreamMemory *smpMem = &stream->Type.memory;

    if (!smpMem->memBlock) {
      smpMem->memBlock = (RwUInt8 *)RwMalloc(
          rwSTREAMSTACKSIZE, rwID_STREAMMODULE | rwMEMHINTDUR_EVENT);
      if (!smpMem->memBlock) {
        RWERRORCORE((E_RW_NOMEM, rwSTREAMSTACKSIZE));
        return NULL;
      }

      smpMem->nSize = rwSTREAMSTACKSIZE;
    }

    /* grow the block by at least rwSTREAMSTACKSIZE */
    if ((smpMem->nSize - smpMem->position) < length) {
      RwUInt32 nAllocSize = (length < rwSTREAMSTACKSIZE)
                                ? smpMem->nSize + rwSTREAMSTACKSIZE
                                : smpMem->nSize + length;
      void *pData = RwRealloc(smpMem->memBlock, nAllocSize,
                              rwID_STREAMMODULE | rwMEMHINTDUR_EVENT |
                                  rwMEMHINTFLAG_RESIZABLE);

      if (!pData) {
        RWERRORCORE((E_RW_NOMEM, nAllocSize - smpMem->nSize));
        return NULL;
      }

      smpMem->memBlock = (RwUInt8 *)pData;
      smpMem->nSize = nAllocSize;
    }

    memcpy(smpMem->memBlock + smpMem->position, buffer, length);
    smpMem->position += length;

    return stream;
  }
  case rwSTREAMCUSTOM:
    if (!stream->Type.custom.sfnwrite(stream->Type.custom.data, buffer,
                                      length)) {
      return NULL;
    }

    return stream;
  default:
    RWERRORCORE((E_RW_INVSTREAMTYPE));
    return NULL;
  }
}

/* The file case keeps its result in a local, returned once: VC6 then saves edi
   only in that case, as the original does (with a return in each branch it
   pushes edi on entry) */
RwStream *RwStreamSkip(RwStream *stream, RwUInt32 offset) {
  if (offset == 0) {
    return stream;
  }

  switch (stream->type) {
  case rwSTREAMFILE:
  case rwSTREAMFILENAME: {
    void *fp = stream->Type.file.fpFile;
    RwStream *result;

    if ((unsigned long)offset > (unsigned long)LONG_MAX) {
      return NULL;
    }

    if (RwFseek(fp, (long)offset, SEEK_CUR)) {
      if (RwFeof(fp)) {
        RWERRORCORE((E_RW_ENDOFSTREAM));
      }

      result = NULL;
    } else {
      result = stream;
    }

    return result;
  }
  case rwSTREAMMEMORY: {
    RwStreamMemory *smpMem = &stream->Type.memory;

    if (smpMem->position > smpMem->nSize ||
        offset > smpMem->nSize - smpMem->position) {
      smpMem->position = smpMem->nSize;
      RWERRORCORE((E_RW_ENDOFSTREAM));
      return NULL;
    }

    smpMem->position += offset;

    return stream;
  }
  case rwSTREAMCUSTOM:
    if (!stream->Type.custom.sfnskip(stream->Type.custom.data, offset)) {
      return NULL;
    }

    return stream;
  default:
    RWERRORCORE((E_RW_INVSTREAMTYPE));
    return NULL;
  }
}

RwBool RwStreamClose(RwStream *stream, void *pData) {
  RwBool result;

  switch (stream->type) {
  case rwSTREAMFILE:
    result = TRUE;
    break;
  case rwSTREAMFILENAME:
    result = (RwFclose(stream->Type.file.fpFile) == 0);
    break;
  case rwSTREAMMEMORY: {
    RwMemory *mepMem = (RwMemory *)pData;

    if (stream->accessType != rwSTREAMREAD) {
      if (mepMem) {
        mepMem->start = stream->Type.memory.memBlock;
        mepMem->length = stream->Type.memory.position;
      }
    }

    result = TRUE;
    break;
  }
  case rwSTREAMCUSTOM:
    if (stream->Type.custom.sfnclose) {
      stream->Type.custom.sfnclose(stream->Type.custom.data);
    }

    result = TRUE;
    break;
  default:
    RWERRORCORE((E_RW_INVSTREAMTYPE));
    return FALSE;
  }

  if (stream->rwOwned) {
    RwFreeListFree(RWSTREAMGLOBAL(streamFreeList), stream);
  }

  return result;
}

RwStream *RwStreamOpen(RwStreamType type, RwStreamAccessType accessType,
                       const void *pData) {
  RwStream *stream = (RwStream *)RwFreeListAlloc(
      RWSTREAMGLOBAL(streamFreeList), rwID_STREAMMODULE | rwMEMHINTDUR_EVENT);

  /* one return, as libGTASA's has it (its epilogue on bastream.cpp 884's return
   * row, and r4, the stream, set to NULL in the failure arm) */
  if (!_rwStreamInitialize(stream, TRUE, type, accessType, pData)) {
    RwFreeListFree(RWSTREAMGLOBAL(streamFreeList), stream);
    stream = NULL;
  }

  return stream;
}
