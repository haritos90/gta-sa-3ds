#include "baerr.h"

/* The file's RCS id, which the exe holds with these bytes */
static const char rcsid[] =
    "@@(#)$Id: //RenderWare/RW36Active/rwsdk/src/plcore/baerr.c#1 $";

#define RWERRORGLOBAL(var)                                                     \
  (RWPLUGINOFFSET(rwErrorGlobals, RwEngineInstance, errorModule.globalsOffset) \
       ->var)

/* the bit that marks the core's error codes (errcore.def's, from E_RW_NOERROR =
 * 0x80000000 in rwplcore.h) */
#define rwERRORCORECODEBIT 0x80000000 /* real name unknown */

static RwModuleInfo errorModule;

void *_rwErrorOpen(void *instance, RwInt32 offset, RwInt32 size) {
  errorModule.globalsOffset = offset;
  errorModule.numInstances++;

  RWERRORGLOBAL(errorCode.pluginID) = 0;
  RWERRORGLOBAL(errorCode.errorCode) = E_RW_NOERROR;

  return instance;
}

void *_rwErrorClose(void *instance, RwInt32 offset, RwInt32 size) {
  errorModule.numInstances--;

  return instance;
}

RwError *RwErrorSet(RwError *code) {
  /* only the first error is kept, until RwErrorGet clears it. A code with the
     top bit set is the core's (plugin ID 0): the game tests the bit itself
     (test with 0x80000000), not errorCode < 0 as Android does */
  if (RWERRORGLOBAL(errorCode.pluginID) == 0) {
    if (RWERRORGLOBAL(errorCode.errorCode) == E_RW_NOERROR) {
      if (code->errorCode & rwERRORCORECODEBIT) {
        RWERRORGLOBAL(errorCode.pluginID) = 0;
      } else {
        RWERRORGLOBAL(errorCode.pluginID) = code->pluginID;
      }

      RWERRORGLOBAL(errorCode.errorCode) = code->errorCode;
    }
  }

  return code;
}

RwError *RwErrorGet(RwError *code) {
  *code = RWERRORGLOBAL(errorCode);

  RWERRORGLOBAL(errorCode.pluginID) = 0;
  RWERRORGLOBAL(errorCode.errorCode) = E_RW_NOERROR;

  return code;
}

/* this build keeps only the code, not its arguments */
RwInt32 _rwerror(RwInt32 code, ...) { return code; }
