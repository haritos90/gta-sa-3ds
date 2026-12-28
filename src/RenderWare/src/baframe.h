#pragma once

#include <rwcore.h>

/* Partial: declarations are added as decompiled units need them (Android's
 * baframe.h). RwFrame is rwcore.h's */

typedef struct rwFrameGlobals rwFrameGlobals;

struct rwFrameGlobals {
  RwFreeList *frames;
};

/* RenderWare's (macros) */
#define RwFrameGetRootMacro(_f) ((_f)->root)

#define rwMatrixInitializeIdentity(m, t)                                       \
  {                                                                            \
    (m)->right.x = (m)->up.y = (m)->at.z = (RwReal)((1.0));                    \
    (m)->right.y = (m)->right.z = (m)->up.x = (RwReal)((0.0));                 \
    (m)->up.z = (m)->at.x = (m)->at.y = (RwReal)((0.0));                       \
    (m)->pos.x = (m)->pos.y = (m)->pos.z = (RwReal)((0.0));                    \
    rwMatrixSetFlags((m), (t) | rwMATRIXINTERNALIDENTITY);                     \
  }

/* defined in baframe.c */
extern RwPluginRegistry frameTKList;

/* functions (defined in baframe.c) that rwcore.h doesn't declare (it has
   _rwFrameInit, _rwFrameCloneAndLinkClones and _rwFramePurgeClone) */
void *_rwFrameOpen(void *instance, RwInt32 offset, RwInt32 size);
void *_rwFrameClose(void *instance, RwInt32 offset, RwInt32 size);
void _rwFrameInternalDeInit(RwFrame *frame);
RwInt32 _rwFrameSetStaticPluginsSize(RwInt32 size);
