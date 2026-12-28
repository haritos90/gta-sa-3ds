#include <rwcore.h>

#include "babinary.h"
#include "baerr.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/batkbin.c#1 $";

/* The _rwPluginRegistry stream functions' declarations come from rwplcore.h */

RwInt32
_rwPluginRegistryAddPluginStream(RwPluginRegistry *reg, RwUInt32 pluginID,
                                 RwPluginDataChunkReadCallBack readCB,
                                 RwPluginDataChunkWriteCallBack writeCB,
                                 RwPluginDataChunkGetSizeCallBack getSizeCB) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (entry->pluginID == pluginID) {
      break;
    }

    entry = entry->nextRegEntry;
  }

  if (!entry) {
    return -1;
  }

  entry->readCB = readCB;
  entry->writeCB = writeCB;
  entry->getSizeCB = getSizeCB;

  return entry->offset;
}

RwInt32
_rwPluginRegistryAddPlgnStrmlwysCB(RwPluginRegistry *reg, RwUInt32 pluginID,
                                   RwPluginDataChunkAlwaysCallBack alwaysCB) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (entry->pluginID == pluginID) {
      break;
    }

    entry = entry->nextRegEntry;
  }

  if (!entry) {
    return -1;
  }

  entry->alwaysCB = alwaysCB;

  return entry->offset;
}

RwInt32
_rwPluginRegistryAddPlgnStrmRightsCB(RwPluginRegistry *reg, RwUInt32 pluginID,
                                     RwPluginDataChunkRightsCallBack rightsCB) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (entry->pluginID == pluginID) {
      break;
    }

    entry = entry->nextRegEntry;
  }

  if (!entry) {
    return -1;
  }

  entry->rightsCB = rightsCB;

  return entry->offset;
}

/* Android also sets a ChunkError global when the extension chunk is missing; PC
 * has no such store */
const RwPluginRegistry *
_rwPluginRegistryReadDataChunks(const RwPluginRegistry *reg, RwStream *stream,
                                void *object) {
  RwUInt32 length, version;

  if (!RwStreamFindChunk(stream, rwID_EXTENSION, &length, &version)) {
    return NULL;
  }

  if ((version >= rwLIBRARYBASEVERSION) &&
      (version <= rwLIBRARYCURRENTVERSION)) {
    {
      RwPluginRegEntry *entry;

      while (length > 0) {
        RwUInt32 readType, readLength;

        if (!_rwStreamReadChunkHeader(stream, &readType, &readLength, NULL,
                                      NULL)) {
          return NULL;
        }

        entry = reg->firstRegEntry;
        while (entry) {
          if (entry->pluginID == readType) {
            break;
          }

          entry = entry->nextRegEntry;
        }

        if (entry && entry->readCB) {
          if (!entry->readCB(stream, readLength, object, entry->offset,
                             entry->size)) {
            return NULL;
          }
        } else {
          if (!RwStreamSkip(stream, readLength)) {
            return NULL;
          }
        }

        length -= readLength + rwCHUNKHEADERSIZE;
      }

      entry = reg->firstRegEntry;
      while (entry) {
        if (entry->alwaysCB) {
          if (!entry->alwaysCB(object, entry->offset, entry->size)) {
            return NULL;
          }
        }

        entry = entry->nextRegEntry;
      }
    }

    return reg;
  }

  RWERRORCORE((E_RW_BADVERSION));
  return NULL;
}

const RwPluginRegistry *
_rwPluginRegistryInvokeRights(const RwPluginRegistry *reg, RwUInt32 id,
                              void *obj, RwUInt32 extraData) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (entry->pluginID == id) {
      if (entry->rightsCB) {
        if (!entry->rightsCB(obj, entry->offset, entry->size, extraData)) {
          return NULL;
        }

        return reg;
      }

      return NULL;
    }

    entry = entry->nextRegEntry;
  }

  return NULL;
}

RwInt32 _rwPluginRegistryGetSize(const RwPluginRegistry *reg,
                                 const void *object) {
  RwInt32 size = 0;
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    RwInt32 thisSize;

    if (entry->getSizeCB) {
      thisSize = entry->getSizeCB(object, entry->offset, entry->size);

      if (thisSize > 0) {
        size += (thisSize + rwCHUNKHEADERSIZE);
      }
    }

    entry = entry->nextRegEntry;
  }

  return size;
}

const RwPluginRegistry *
_rwPluginRegistryWriteDataChunks(const RwPluginRegistry *reg, RwStream *stream,
                                 const void *object) {
  RwPluginRegEntry *entry;

  if (!RwStreamWriteChunkHeader(stream, rwID_EXTENSION,
                                _rwPluginRegistryGetSize(reg, object))) {
    return NULL;
  }

  entry = reg->firstRegEntry;
  while (entry) {
    if (entry->getSizeCB && entry->writeCB) {
      RwInt32 size = entry->getSizeCB(object, entry->offset, entry->size);

      if (size > 0) {
        if (!RwStreamWriteChunkHeader(stream, entry->pluginID, size)) {
          return NULL;
        }

        if (!entry->writeCB(stream, size, object, entry->offset, entry->size)) {
          return NULL;
        }
      }
    }

    entry = entry->nextRegEntry;
  }

  return reg;
}

const RwPluginRegistry *
_rwPluginRegistrySkipDataChunks(const RwPluginRegistry *reg, RwStream *stream) {
  RwUInt32 length;

  if (!RwStreamFindChunk(stream, rwID_EXTENSION, &length, NULL)) {
    return NULL;
  }

  while (length > 0) {
    RwUInt32 readLength;

    if (!_rwStreamReadChunkHeader(stream, NULL, &readLength, NULL, NULL)) {
      return NULL;
    }

    if (!RwStreamSkip(stream, readLength)) {
      return NULL;
    }

    length -= readLength + rwCHUNKHEADERSIZE;
  }

  return reg;
}
