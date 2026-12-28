#include "batkreg.h"

#include "badevice.h"
#include "baerr.h"
#include "bamemory.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/batkreg.c#2 $";

static RwFreeList toolkitRegEntriesSpace;
static RwFreeList *toolkitRegEntries;
/* In the order of Android's batkreg.h, and set to 0: the original's .bss has
   the two after the free list's, in this order (c9a6e8, c9a6ec), which VC6
   gives only to statics with an initialiser (symptom 2026-11-19-2241) */
static RwPluginRegistry **toolkitNonFLRegList = NULL;
static RwUInt32 numRegToolkits = 0;

static RwInt32 _rwPluginRegFreeListBlockSize =
    64; /* a free list's default block size */
static RwInt32 _rwPluginRegListPreallocBlocks = 1;

static void rwDestroyEntry(void *object, void *freelist);
static void *PluginDefaultConstructor(void *object, RwInt32 offsetInObject,
                                      RwInt32 sizeInObject);
static void *PluginDefaultDestructor(void *object, RwInt32 offsetInObject,
                                     RwInt32 sizeInObject);
static void *PluginDefaultCopy(void *dstObject, const void *srcObject,
                               RwInt32 offsetInObject, RwInt32 sizeInObject);

RwBool _rwPluginRegistryOpen(void) {
  toolkitRegEntries = RwFreeListCreateAndPreallocateSpace(
      sizeof(RwPluginRegEntry), _rwPluginRegFreeListBlockSize, sizeof(void *),
      _rwPluginRegListPreallocBlocks, &toolkitRegEntriesSpace,
      rwMEMHINTDUR_GLOBAL);
  if (!toolkitRegEntries) {
    return FALSE;
  }

  numRegToolkits = 0;

  return TRUE;
}

RwBool _rwPluginRegistryClose(void) {
  if (toolkitRegEntries) {
    RwFreeListForAllUsed(toolkitRegEntries, rwDestroyEntry, toolkitRegEntries);

    if (RWSRCGLOBAL(memoryAlloc) != _rwFreeListAllocReal) {
      RwUInt32 i;

      for (i = 0; i < numRegToolkits; i++) {
        RwPluginRegEntry *entry = toolkitNonFLRegList[i]->firstRegEntry;
        RwPluginRegistry *parentReg;

        if (entry) {
          parentReg = entry->parentRegistry;

          while (entry) {
            RwPluginRegEntry *nextEntry = entry->nextRegEntry;

            RwFreeListFree(NULL, entry);
            entry = nextEntry;
          }

          if (parentReg && parentReg->firstRegEntry) {
            parentReg->sizeOfStruct = parentReg->origSizeOfStruct;
            parentReg->firstRegEntry = NULL;
            parentReg->lastRegEntry = NULL;
          }
        }
      }

      if (toolkitNonFLRegList) {
        RwFree(toolkitNonFLRegList);
        toolkitNonFLRegList = NULL;
      }
    }

    RwFreeListDestroy(toolkitRegEntries);
    toolkitRegEntries = NULL;
  }

  return TRUE;
}

static void rwDestroyEntry(void *object, void *freelist) {
  RwPluginRegEntry *entry = (RwPluginRegEntry *)object;

  if (entry->parentRegistry->firstRegEntry) {
    entry->parentRegistry->sizeOfStruct =
        entry->parentRegistry->origSizeOfStruct;
    entry->parentRegistry->firstRegEntry = NULL;
    entry->parentRegistry->lastRegEntry = NULL;
  }

  RwFreeListFree((RwFreeList *)freelist, object);
}

RwBool _rwPluginRegistrySetStaticPluginsSize(RwPluginRegistry *reg,
                                             RwInt32 size) {
  if (reg->sizeOfStruct == reg->origSizeOfStruct) {
    if (reg->maxSizeOfStruct > 0) {
      if (size < reg->maxSizeOfStruct) {
        reg->maxSizeOfStruct = reg->sizeOfStruct + size;
      }
    } else {
      reg->maxSizeOfStruct = reg->sizeOfStruct + size;
    }

    reg->staticAlloc = TRUE;

    return TRUE;
  }

  return FALSE;
}

RwInt32 _rwPluginRegistryGetPluginOffset(const RwPluginRegistry *reg,
                                         RwUInt32 pluginID) {
  const RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (entry->pluginID == pluginID) {
      return entry->offset;
    }

    entry = entry->nextRegEntry;
  }

  return -1;
}

/* The first test nests the rest, as VC6 then shares its return -1 with the
 * later ones, as the original does */
RwInt32 _rwPluginRegistryAddPlugin(RwPluginRegistry *reg, RwInt32 size,
                                   RwUInt32 pluginID,
                                   RwPluginObjectConstructor constructCB,
                                   RwPluginObjectDestructor destructCB,
                                   RwPluginObjectCopy copyCB) {
  RwPluginRegEntry *entry;
  RwInt32 newStructSize;
  /* plugin data is aligned to a pointer's size */
  int unatsize = sizeof(void *);

  if (toolkitRegEntries) {
    if (_rwGetNumEngineInstances()) {
      RWERRORCORE((E_RW_PLUGININIT));
      return -1;
    }

    if (RWSRCGLOBAL(memoryAlloc) != _rwFreeListAllocReal) {
      RwUInt32 i;

      for (i = 0; i < numRegToolkits; i++) {
        if (reg == toolkitNonFLRegList[i]) {
          break;
        }
      }

      if (numRegToolkits == i) {
        RwPluginRegistry **newRegistryList;
        RwUInt32 j;

        newRegistryList = (RwPluginRegistry **)RwMalloc(
            sizeof(RwPluginRegistry *) * (numRegToolkits + 1),
            rwMEMHINTDUR_GLOBAL);

        j = 0;

        if (toolkitNonFLRegList) {
          for (j = 0; j < numRegToolkits; j++) {
            newRegistryList[j] = toolkitNonFLRegList[j];
          }

          RwFree(toolkitNonFLRegList);
          toolkitNonFLRegList = NULL;
        }

        newRegistryList[j] = reg;
        toolkitNonFLRegList = newRegistryList;
        numRegToolkits++;
      }
    }

    entry = reg->firstRegEntry;
    while (entry) {
      if (entry->pluginID == pluginID) {
        RWERRORCORE((E_RW_PLUGININIT));
        return entry->offset;
      }

      entry = entry->nextRegEntry;
    }

    newStructSize =
        reg->sizeOfStruct + ((size + unatsize - 1) & ~(unatsize - 1));
    if (reg->maxSizeOfStruct && newStructSize > reg->maxSizeOfStruct) {
      return -1;
    }

    entry = (RwPluginRegEntry *)RwFreeListAlloc(toolkitRegEntries,
                                                rwMEMHINTDUR_GLOBAL);
    if (!entry) {
      return -1;
    }

    entry->offset = reg->sizeOfStruct;
    reg->sizeOfStruct = newStructSize;

    entry->size = size;
    entry->pluginID = pluginID;
    entry->readCB = NULL;
    entry->writeCB = NULL;
    entry->getSizeCB = NULL;
    entry->alwaysCB = NULL;
    entry->rightsCB = NULL;
    entry->constructCB = constructCB ? constructCB : PluginDefaultConstructor;
    entry->destructCB = destructCB ? destructCB : PluginDefaultDestructor;
    entry->copyCB = copyCB ? copyCB : PluginDefaultCopy;
    entry->errStrCB = NULL;
    entry->nextRegEntry = NULL;
    entry->prevRegEntry = NULL;
    entry->parentRegistry = reg;

    if (!reg->firstRegEntry) {
      reg->firstRegEntry = entry;
    } else {
      reg->lastRegEntry->nextRegEntry = entry;
      entry->prevRegEntry = reg->lastRegEntry;
    }

    reg->lastRegEntry = entry;

    return entry->offset;
  }

  return -1;
}

static void *PluginDefaultConstructor(void *object, RwInt32 offsetInObject,
                                      RwInt32 sizeInObject) {
  return object;
}

static void *PluginDefaultDestructor(void *object, RwInt32 offsetInObject,
                                     RwInt32 sizeInObject) {
  return object;
}

static void *PluginDefaultCopy(void *dstObject, const void *srcObject,
                               RwInt32 offsetInObject, RwInt32 sizeInObject) {
  return dstObject;
}

const RwPluginRegistry *_rwPluginRegistryInitObject(const RwPluginRegistry *reg,
                                                    void *object) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    if (!entry->constructCB(object, entry->offset, entry->size)) {
      entry = entry->prevRegEntry;

      while (entry) {
        entry->destructCB(object, entry->offset, entry->size);
        entry = entry->prevRegEntry;
      }

      return NULL;
    }

    entry = entry->nextRegEntry;
  }

  return reg;
}

const RwPluginRegistry *
_rwPluginRegistryDeInitObject(const RwPluginRegistry *reg, void *object) {
  RwPluginRegEntry *entry = reg->lastRegEntry;

  while (entry) {
    const RwPluginObjectDestructor destructCB = entry->destructCB;
    const RwInt32 offsetInObject = entry->offset;
    const RwInt32 sizeInObject = entry->size;

    destructCB(object, offsetInObject, sizeInObject);
    entry = entry->prevRegEntry;
  }

  return reg;
}

const RwPluginRegistry *_rwPluginRegistryCopyObject(const RwPluginRegistry *reg,
                                                    void *dstObject,
                                                    const void *srcObject) {
  RwPluginRegEntry *entry = reg->firstRegEntry;

  while (entry) {
    entry->copyCB(dstObject, srcObject, entry->offset, entry->size);
    entry = entry->nextRegEntry;
  }

  return reg;
}

void RwPluginRegistrySetFreeListCreateParams(RwInt32 blockSize,
                                             RwInt32 numBlocksToPrealloc) {
  _rwPluginRegFreeListBlockSize = blockSize;
  _rwPluginRegListPreallocBlocks = numBlocksToPrealloc;
}
