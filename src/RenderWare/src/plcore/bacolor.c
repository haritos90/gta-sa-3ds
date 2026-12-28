#include <rwcore.h>

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/bacolor.c#1 $";

/* The SDK's bacolor.obj (rwcore.lib, stamped 48 build 9044) has the same bytes
 * as the game. Android's (bacolor.cpp) */

static RwModuleInfo colorModule;

void *_rwColorOpen(void *instance, RwInt32 offset, RwInt32 size) {
  colorModule.numInstances++;

  return instance;
}

void *_rwColorClose(void *instance, RwInt32 offset, RwInt32 size) {
  colorModule.numInstances--;

  return instance;
}
