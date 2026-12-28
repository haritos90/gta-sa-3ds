#pragma once

#include <rwcore.h>

/* Partial: declarations are added as decompiled units need them (Android's
 * baim3d.h). rwImmediGlobals and its pools are rwcore.h's */

/* defined in baim3d.c */
extern RwModuleInfo _rwIm3DModule;
extern rwImmediGlobals *_rwIm3DGlobals;

/* RenderWare's (a macro) */
#define RWIM3DGLOBAL(var)                                                      \
  (RWPLUGINOFFSET(rwImmediGlobals, RwEngineInstance,                           \
                  _rwIm3DModule.globalsOffset)                                 \
       ->var)

/* functions (defined in baim3d.c); the public ones are rwcore.h's */
void *_rwIm3DClose(void *instance, RwInt32 offset, RwInt32 size);
void *_rwIm3DOpen(void *instance, RwInt32 offset, RwInt32 size);
