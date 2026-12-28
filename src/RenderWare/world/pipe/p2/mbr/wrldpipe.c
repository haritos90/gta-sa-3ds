#include "wrldpipe.h"

#include <rpworld.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@@@(#)$Id: //RenderWare/RW36Active/rwsdk/world/pipe/p2/d3d9/wrldpipe.c#1 "
    "$";

/* The D3D9 world pipelines (the SDK's world/pipe/p2/d3d9/wrldpipe.c,
   rpworld.lib's wrldpipe.obj, which has the game's bytes except for
   _rpCreatePlatformMaterialPipelines and _rpDestroyPlatformMaterialPipelines).
   Android's is the OpenGL one, so only RenderWare's names carry over: function
   and global names are the SDK object's symbols, and the bodies come from the
   asm. The SDK's headers don't have the dynamic geometry list's entry, so its
   type's name is ours */

/* defined in the D3D9 driver */
#include "../../../../driver/d3d9/D3D9lights.h"
#include "../../../../driver/d3d9/d3d9usage.h"
#include "../../../../driver/d3d9/d3d9vertexshader.h"

/* One geometry whose vertices are rebuilt by D3D9WorldRestoreCallback after the
 * device is lost */
typedef struct rpD3D9DynamicGeometryEntry rpD3D9DynamicGeometryEntry;

struct rpD3D9DynamicGeometryEntry {
  RpGeometry *geometry;
  rpD3D9DynamicGeometryEntry *next;
};

#define WRLDPIPE_MEMHINT (rwMEMHINTDUR_EVENT | rwID_WORLDPIPEMODULE)

/* the dynamic geometries' free list: entries per block, and their alignment */
#define WRLDPIPE_DYNAMICGEOMETRYBLOCKSIZE 128 /* real name unknown */
#define WRLDPIPE_DYNAMICGEOMETRYALIGNMENT 4   /* real name unknown */

/* the restore callback that was set before this one, which
 * D3D9WorldRestoreCallback calls first */
static rwD3D9DeviceRestoreCallBack D3D9OldRestoreDeviceCallback;
/* Set to NULL: the original's .bss has the two after
   D3D9OldRestoreDeviceCallback, in this order (c92520, c92524), which VC6 gives
   only to statics with an initialiser (symptom 2026-11-19-2241) */
static rpD3D9DynamicGeometryEntry *D3D9DynamicGeometry = NULL;
static RwFreeList *D3D9DynamicGeometryFreeList = NULL;

void _rpD3D9AddDynamicGeometry(RpGeometry *geometry) {
  rpD3D9DynamicGeometryEntry *entry;

  entry = D3D9DynamicGeometry;
  while (entry != NULL) {
    if (entry->geometry == geometry) {
      return;
    }

    entry = entry->next;
  }

  if (D3D9DynamicGeometryFreeList == NULL) {
    D3D9DynamicGeometryFreeList = RwFreeListCreate(
        sizeof(rpD3D9DynamicGeometryEntry), WRLDPIPE_DYNAMICGEOMETRYBLOCKSIZE,
        WRLDPIPE_DYNAMICGEOMETRYALIGNMENT, WRLDPIPE_MEMHINT);
  }

  entry = (rpD3D9DynamicGeometryEntry *)RwFreeListAlloc(
      D3D9DynamicGeometryFreeList, WRLDPIPE_MEMHINT);

  entry->geometry = geometry;
  entry->next = D3D9DynamicGeometry;

  D3D9DynamicGeometry = entry;
}

/* The head in a local gives the original's registers: with D3D9DynamicGeometry
   read for both the start and the test, VC6 keeps them the other way round (12
   bytes) */
void _rpD3D9RemoveDynamicGeometry(RpGeometry *geometry) {
  rpD3D9DynamicGeometryEntry *head = D3D9DynamicGeometry;
  rpD3D9DynamicGeometryEntry *prev = NULL;
  rpD3D9DynamicGeometryEntry *entry = head;

  while (entry != NULL) {
    if (entry->geometry == geometry) {
      if (entry == head) {
        D3D9DynamicGeometry = entry->next;
      } else {
        prev->next = entry->next;
      }

      entry->geometry = NULL;

      RwFreeListFree(D3D9DynamicGeometryFreeList, entry);

      return;
    }

    prev = entry;
    entry = entry->next;
  }
}

static void D3D9WorldRestoreCallback(void);

RwBool _rxWorldDevicePluginAttach(void) {
  RwBool result;

  result = (_rpD3D9LightPluginAttach() && _rpD3D9UsageFlagPluginAttach());

  D3D9OldRestoreDeviceCallback = _rwD3D9DeviceGetRestoreCallback();
  _rwD3D9DeviceSetRestoreCallback(D3D9WorldRestoreCallback);

  return result;
}

static void D3D9WorldRestoreCallback(void) {
  rpD3D9DynamicGeometryEntry *entry;

  if (D3D9OldRestoreDeviceCallback != NULL) {
    D3D9OldRestoreDeviceCallback();
  }

  entry = D3D9DynamicGeometry;
  while (entry != NULL) {
    entry->geometry->lockedSinceLastInst = rpGEOMETRYLOCKALL;

    entry = entry->next;
  }
}

RwBool _rpCreatePlatformMaterialPipelines(void) { return TRUE; }

void _rpDestroyPlatformMaterialPipelines(void) {}

RwBool _rpCreatePlatformWorldSectorPipelines(void) {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();
  if (pipe != NULL) {
    RxLockedPipe *lpipe;

    pipe->pluginId = rwID_WORLDPLUGIN;

    lpipe = RxPipelineLock(pipe);
    if (lpipe != NULL) {
      lpipe = RxLockedPipeAddFragment(
          lpipe, NULL, RxNodeDefinitionGetD3D9WorldSectorAllInOne(), NULL);

      lpipe = RxLockedPipeUnlock(lpipe);
      if (lpipe != NULL) {
        RXPIPELINEGLOBAL(platformWorldSectorPipeline) = pipe;

        RpWorldSetDefaultSectorPipeline(pipe);

        return TRUE;
      }
    }

    _rxPipelineDestroy(pipe);
  }

  return FALSE;
}

void _rpDestroyPlatformWorldSectorPipelines(void) {
  RpWorldSetDefaultSectorPipeline(NULL);

  if (RXPIPELINEGLOBAL(platformWorldSectorPipeline) != NULL) {
    _rxPipelineDestroy(RXPIPELINEGLOBAL(platformWorldSectorPipeline));

    RXPIPELINEGLOBAL(platformWorldSectorPipeline) = NULL;
  }
}

RwBool _rpCreatePlatformAtomicPipelines(void) {
  RxPipeline *pipe;

  pipe = RxPipelineCreate();
  if (pipe != NULL) {
    RxLockedPipe *lpipe;

    pipe->pluginId = rwID_WORLDPLUGIN;

    lpipe = RxPipelineLock(pipe);
    if (lpipe != NULL) {
      lpipe = RxLockedPipeAddFragment(
          lpipe, NULL, RxNodeDefinitionGetD3D9AtomicAllInOne(), NULL);

      lpipe = RxLockedPipeUnlock(lpipe);
      if (lpipe != NULL) {
        RXPIPELINEGLOBAL(platformAtomicPipeline) = pipe;

        RpAtomicSetDefaultPipeline(pipe);

        if (_rwD3D9LightsOpen()) {
          _rpD3D9VertexShaderCacheOpen();

          return TRUE;
        }
      }
    }

    _rxPipelineDestroy(pipe);
  }

  return FALSE;
}

void _rpDestroyPlatformAtomicPipelines(void) {
  rpD3D9DynamicGeometryEntry *entry;

  entry = D3D9DynamicGeometry;
  if (entry != NULL) {
    do {
      entry->geometry = NULL;

      RwFreeListFree(D3D9DynamicGeometryFreeList, entry);

      entry = entry->next;
    } while (entry != NULL);

    D3D9DynamicGeometry = NULL;
  }

  if (D3D9DynamicGeometryFreeList != NULL) {
    RwFreeListDestroy(D3D9DynamicGeometryFreeList);
    D3D9DynamicGeometryFreeList = NULL;
  }

  _rpD3D9VertexShaderCachePurge();

  _rwD3D9LightsClose();

  RpAtomicSetDefaultPipeline(NULL);

  if (RXPIPELINEGLOBAL(platformAtomicPipeline) != NULL) {
    _rxPipelineDestroy(RXPIPELINEGLOBAL(platformAtomicPipeline));

    RXPIPELINEGLOBAL(platformAtomicPipeline) = NULL;
  }
}
